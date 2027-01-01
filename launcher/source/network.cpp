#include "network.hpp"

#include "constants.hpp"
#include "error_codes.hpp"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>
#include <strings.h>
#include <sys/stat.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <unistd.h>

namespace {

char chunk[kUploadChunk];

const std::string kModuleTempPath = std::string(kModulePath) + ".tmp";
const std::string kModuleBackupPath = std::string(kModulePath) + ".rollback";

bool FinishModuleWrite(bool ok) {
  #ifdef __SWITCH2__
  // HEN loads an NSO and creates the NSP itself. Reject a Switch 1 NSP here.
  if (ok) {
    FILE* file = fopen(kModuleTempPath.c_str(), "rb");
    constexpr char kNsoMagic[] = "NSO0";
    char magic[sizeof(kNsoMagic) - 1];
    ok = file && fread(magic, 1, sizeof(magic), file) == sizeof(magic) &&
         memcmp(magic, kNsoMagic, sizeof(magic)) == 0;
    if (file) fclose(file);
  }
  #endif
  if (!ok) {
    unlink(kModuleTempPath.c_str());
    return false;
  }
  if (rename(kModuleTempPath.c_str(), kModulePath) == 0) {
    unlink(kModuleBackupPath.c_str());
    return true;
  }

  // FAT filesystems may reject replacing an existing destination with rename.
  struct stat existing {};
  if (stat(kModulePath, &existing) != 0 || !S_ISREG(existing.st_mode) ||
      (unlink(kModuleBackupPath.c_str()) != 0 && errno != ENOENT) ||
      rename(kModulePath, kModuleBackupPath.c_str()) != 0) {
    unlink(kModuleTempPath.c_str());
    return false;
  }
  if (rename(kModuleTempPath.c_str(), kModulePath) == 0) {
    unlink(kModuleBackupPath.c_str());
    return true;
  }
  rename(kModuleBackupPath.c_str(), kModulePath);
  unlink(kModuleTempPath.c_str());
  return false;
}

ssize_t RecvLine(int fd, char* buf, size_t max) {
  size_t n = 0;
  char c;
  while (n < max - 1) {
    if (recv(fd, &c, 1, 0) <= 0) return -1;
    if (c == '\n') {
      if (n > 0 && buf[n - 1] == '\r') n--;
      break;
    }
    buf[n++] = c;
  }
  buf[n] = '\0';
  return (ssize_t)n;
}

void SendResponse(int fd, int status) {
  char buf[64];
  snprintf(buf, sizeof(buf),
    "HTTP/1.1 %d %s\r\nContent-Length: 0\r\n\r\n",
    status, status == 200 ? "OK" : "Error");
  send(fd, buf, strlen(buf), 0);
}

} // namespace

std::string GetLocalIp() {
  int sock = socket(AF_INET, SOCK_DGRAM, 0);
  if (sock < 0) return kUnavailableIp;

  struct sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port   = htons(1);
  inet_pton(AF_INET, "1.1.1.1", &addr.sin_addr);

  if (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
    close(sock);
    return kUnavailableIp;
  }

  struct sockaddr_in local{};
  socklen_t len = sizeof(local);
  int result = getsockname(sock, (struct sockaddr*)&local, &len);
  close(sock);

  char buf[INET_ADDRSTRLEN];
  if (result < 0 || local.sin_addr.s_addr == INADDR_ANY ||
      !inet_ntop(AF_INET, &local.sin_addr, buf, sizeof(buf))) {
    return kUnavailableIp;
  }
  return buf;
}

static bool HandleUpload(int fd) {
  char line[512];
  size_t content_length = 0;

  if (RecvLine(fd, line, sizeof(line)) < 0) {
    SendResponse(fd, http::errors::kBadRequest);
    return false;
  }

  while (true) {
    ssize_t n = RecvLine(fd, line, sizeof(line));
    if (n < 0) return false;
    if (n == 0) break;
    if (strncasecmp(line, "Content-Length:", 15) == 0)
      content_length = strtoul(line + 15, nullptr, 10);
  }

  if (content_length == 0) {
    SendResponse(fd, http::errors::kBadRequest);
    return false;
  }

  FILE* f = fopen(kModuleTempPath.c_str(), "wb");
  if (!f) {
    SendResponse(fd, http::errors::kInternalServerError);
    return false;
  }

  size_t remaining = content_length;
  bool ok = true;
  while (remaining > 0) {
    size_t want = remaining < kUploadChunk ? remaining : kUploadChunk;
    ssize_t got = recv(fd, chunk, want, 0);
    if (got <= 0) { ok = false; break; }
    if (fwrite(chunk, 1, (size_t)got, f) != (size_t)got) { ok = false; break; }
    remaining -= (size_t)got;
  }
  if (fclose(f) != 0) ok = false;
  ok = FinishModuleWrite(ok);

  SendResponse(fd, ok ? 200 : http::errors::kInternalServerError);
  return ok;
}

UploadResult PollUploadServer(int& fd, const std::function<void()>& on_start) {
  if (fd < 0) return UploadResult::kIdle;

  timeval tv = {0, 0};
  fd_set fds;
  FD_ZERO(&fds);
  FD_SET(fd, &fds);
  const int ready = select(fd + 1, &fds, nullptr, nullptr, &tv);
  if (ready <= 0) {
    if (ready < 0 && errno != EINTR) {
      close(fd);
      fd = -1;
    }
    return UploadResult::kIdle;
  }

  int client = accept(fd, nullptr, nullptr);
  if (client < 0) {
    if (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) {
      close(fd);
      fd = -1;
    }
    return UploadResult::kIdle;
  }

  constexpr int kClientTimeoutSec = 30;
  timeval timeout = {kClientTimeoutSec, 0};
  setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
  setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
  on_start();
  bool ok = HandleUpload(client);
  close(client);
  return ok ? UploadResult::kSuccess : UploadResult::kFailed;
}

bool InstallModule() {
  #ifdef __SWITCH2__
  mkdir("sdmc:/kaihen", 0777);
  mkdir("sdmc:/kaihen/plugins", 0777);
  #else
  mkdir("sdmc:/atmosphere", 0777);
  mkdir("sdmc:/atmosphere/contents", 0777);
  #endif
  mkdir(kModuleDir, 0777);

  FILE* src = fopen(kBundledModulePath, "rb");
  if (!src) return false;

  FILE* dst = fopen(kModuleTempPath.c_str(), "wb");
  if (!dst) { fclose(src); return false; }

  bool ok = true;
  size_t n;
  while ((n = fread(chunk, 1, kUploadChunk, src)) > 0) {
    if (fwrite(chunk, 1, n, dst) != n) { ok = false; break; }
  }
  if (ferror(src)) ok = false;
  fclose(src);
  if (fclose(dst) != 0) ok = false;
  return FinishModuleWrite(ok);
}

int SetupUploadServer() {
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return -1;

  int opt = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

  struct sockaddr_in addr{};
  addr.sin_family      = AF_INET;
  addr.sin_addr.s_addr = INADDR_ANY;
  addr.sin_port        = htons(kUploadPort);

  if (bind(fd, (struct sockaddr*)&addr, sizeof(addr)) < 0 ||
      listen(fd, 4) < 0) {
    close(fd);
    return -1;
  }
  return fd;
}
