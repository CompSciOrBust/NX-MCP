#include "server_config.hpp"

#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <nlohmann/json.hpp>

namespace mcp {

namespace {

constexpr char kConfigDir[] = "sdmc:/config";
constexpr char kConfigPath[] = "sdmc:/config/nx-mcp.json";
constexpr char kConfigTempPath[] = "sdmc:/config/nx-mcp.json.tmp";
constexpr char kConfigBackupPath[] = "sdmc:/config/nx-mcp.json.rollback";
constexpr size_t kMaxConfigSize = 64 * 1024;

std::string SerializeConfig(const ServerConfig& config) {
  return nlohmann::json{
      {"version", config.version},
      {"network", config.network != 0},
      {"usb", config.usb != 0},
      {"port", config.port}}.dump(2) + "\n";
}

void CreateDefaultConfig() {
  const auto defaults = SerializeConfig(ServerConfig{});
  mkdir(kConfigDir, 0777);
  // Both applications may start at once. Never truncate an existing config.
  int fd = open(kConfigPath, O_WRONLY | O_CREAT | O_EXCL, 0666);
  if (fd < 0) return;
  const auto written = write(fd, defaults.data(), defaults.size());
  close(fd);
  if (written != static_cast<ssize_t>(defaults.size())) unlink(kConfigPath);
}

bool WriteConfig(const std::string& contents) {
  mkdir(kConfigDir, 0777);
  FILE* file = fopen(kConfigTempPath, "wb");
  if (!file) return false;
  const bool written =
      fwrite(contents.data(), 1, contents.size(), file) == contents.size();
  const bool closed = fclose(file) == 0;
  if (!written || !closed) {
    unlink(kConfigTempPath);
    return false;
  }

  if (rename(kConfigTempPath, kConfigPath) == 0) {
    unlink(kConfigBackupPath);
    return true;
  }

  // libnx rejects renaming a file over an existing destination. Move the
  // previous config aside first, and restore it if the replacement fails.
  struct stat info {};
  const bool existing_file = stat(kConfigPath, &info) == 0 &&
                             S_ISREG(info.st_mode);
  if (!existing_file ||
      (unlink(kConfigBackupPath) != 0 && errno != ENOENT) ||
      rename(kConfigPath, kConfigBackupPath) != 0) {
    unlink(kConfigTempPath);
    return false;
  }

  if (rename(kConfigTempPath, kConfigPath) == 0) {
    unlink(kConfigBackupPath);
    return true;
  }

  rename(kConfigBackupPath, kConfigPath);
  unlink(kConfigTempPath);
  return false;
}

}  // namespace

ServerConfig LoadConfig() {
  ServerConfig config;
  const char* path = kConfigPath;
  struct stat info {};
  if (stat(path, &info) != 0) {
    if (errno != ENOENT) return config;
    // The SD filesystem cannot replace an existing file in one rename.
    // If saving was interrupted between the two renames, use the backup.
    path = kConfigBackupPath;
    if (stat(path, &info) != 0) {
      if (errno == ENOENT) CreateDefaultConfig();
      return config;
    }
  }

  if (!S_ISREG(info.st_mode) || info.st_size < 0)
    return config;
  if (static_cast<uint64_t>(info.st_size) > kMaxConfigSize) {
    if (path == kConfigPath) SaveConfig(config);
    return config;
  }

  FILE* file = fopen(path, "rb");
  if (!file) return config;
  std::string contents(static_cast<size_t>(info.st_size), '\0');
  const size_t count = fread(contents.data(), 1, contents.size(), file);
  const bool complete = count == contents.size() && fgetc(file) == EOF &&
                        !ferror(file);
  fclose(file);
  if (!complete) return config;

  auto json = nlohmann::json::parse(contents, nullptr, false);
  if (!json.is_object()) {
    if (path == kConfigPath) SaveConfig(config);
    return config;
  }

  bool corrected = false;
  if (!json.contains("version") || !json["version"].is_number_integer() ||
      json["version"] != kConfigVersion) {
    json["version"] = config.version;
    corrected = true;
  }
  auto load_mode = [&](const char* key, uint8_t& mode) {
    if (json.contains(key) && json[key].is_boolean()) {
      mode = json[key].get<bool>();
    } else {
      json[key] = mode != 0;
      corrected = true;
    }
  };
  load_mode("network", config.network);
  load_mode("usb", config.usb);

  if (json.contains("port") && json["port"].is_number_integer() &&
      IsValidPort(json["port"].get<uint64_t>())) {
    config.port = json["port"].get<uint16_t>();
  } else {
    json["port"] = config.port;
    corrected = true;
  }

  if (corrected && path == kConfigPath)
    WriteConfig(json.dump(2) + "\n");
  return config;
}

bool SaveConfig(const ServerConfig& config) {
  if (config.version != kConfigVersion || config.network > 1 ||
      config.usb > 1 || !IsValidPort(config.port))
    return false;
  return WriteConfig(SerializeConfig(config));
}

}  // namespace mcp
