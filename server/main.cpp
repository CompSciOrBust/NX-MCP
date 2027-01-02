#include <switch.h>

#include <cstdio>
#include <memory>
#include <utility>

#include "app.hpp"
#include "platform.hpp"
#include "runtime_config.hpp"
#include "server_config.hpp"
#include "socket_server.hpp"
#include "usb_server.hpp"

namespace {

constexpr s64 kSocketInitRetryNs = 1'000'000'000LL;

struct HttpWorker {
  Platform* platform;
  http::SocketServer* server;
  http::App* app;
  uint16_t port;
};

void RunHttp(void* context) {
  auto& worker = *static_cast<HttpWorker*>(context);
  Result last_error = 0;
  while (!worker.server->IsStopped()) {
    Result rc = worker.platform->InitializeSocket();
    if (R_SUCCEEDED(rc)) {
      worker.app->Run(worker.port);
      worker.platform->ExitSocket();
      return;
    }
    if (rc != last_error) {
      fprintf(stderr, "NX-MCP socket initialization failed: 0x%08X\n", rc);
      last_error = rc;
    }
    svcSleepThread(kSocketInitRetryNs);
  }
}

int RunServer(Platform& platform) {
  const auto config = mcp::LoadConfig();
  services::runtime_config = config;
  Result rc = platform.Prepare(config);
  if (R_FAILED(rc)) return platform.Shutdown(rc);

  auto server = config.network ? std::make_unique<http::SocketServer>() : nullptr;
  auto usb_server = config.usb ? std::make_unique<usb::UsbServer>() : nullptr;
  http::SocketServer* server_ptr = server.get();
  platform.ConfigureTransports(server_ptr, usb_server.get());
  std::unique_ptr<http::App> app;
  if (server) app = std::make_unique<http::App>(std::move(server));
  HttpWorker worker{&platform, server_ptr, app.get(), config.port};

  if (usb_server) rc = usb_server->Start();
  rc = platform.RunUntilExit(RunHttp, &worker, server_ptr, rc);
  if (server_ptr) server_ptr->Stop();
  if (usb_server) usb_server->Stop();
  return platform.Shutdown(rc);
}

}  // namespace

int main(int, char*[]) {
  auto platform = CreatePlatform();
  return platform->Run(RunServer);
}
