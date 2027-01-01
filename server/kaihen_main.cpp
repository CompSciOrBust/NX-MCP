#ifdef __SWITCH2__
#include <kaihen/plugin.h>
#include <switch.h>

#include <cstdio>
#include <memory>

#include "app.hpp"
#include "ipc_service.hpp"
#include "runtime_config.hpp"
#include "server_config.hpp"
#include "socket_server.hpp"

namespace {

constexpr size_t kHeapSize = 0x400000;
constexpr size_t kHttpStackSize = 0x40000;
constexpr s64 kSocketInitRetryNs = 1'000'000'000LL;

struct HttpWorker {
  http::SocketServer* server;
  http::App* app;
  uint16_t port;
};

void RunHttp(void* context) {
  auto& worker = *static_cast<HttpWorker*>(context);
  Result last_error = 0;
  while (!worker.server->IsStopped()) {
    Result rc = socketInitializeDefault();
    if (R_SUCCEEDED(rc)) {
      worker.app->Run(worker.port);
      socketExit();
      return;
    }
    if (rc != last_error) {
      fprintf(stderr, "NX-MCP socket initialization failed: 0x%08X\n", rc);
      last_error = rc;
    }
    svcSleepThread(kSocketInitRetryNs);
  }
}

Result ServePlugin(Handle ready, Handle control) {
  auto config = mcp::LoadConfig();
  // USB and PSC integration will be enabled after their Switch 2 APIs are tested.
  config.usb = 0;
  services::runtime_config = config;

  PluginService ipc_service = {};
  Result rc = ipc::StartIpcService(&ipc_service, control, config);
  if (R_FAILED(rc)) return rc;

  Handle exit_event = INVALID_HANDLE;
  rc = pluginServiceAcceptExit(&ipc_service, &exit_event);

  std::unique_ptr<http::App> app;
  HttpWorker worker{nullptr, nullptr, config.port};
  Thread http_thread = {};
  bool http_thread_started = false;

  if (R_SUCCEEDED(rc) && config.network) {
    auto server = std::make_unique<http::SocketServer>();
    worker.server = server.get();
    app = std::make_unique<http::App>(std::move(server));
    worker.app = app.get();

    s32 priority = 0;
    rc = svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
    if (R_SUCCEEDED(rc)) {
      rc = threadCreate(&http_thread, RunHttp, &worker, nullptr,
                        kHttpStackSize, priority, -2);
      if (R_SUCCEEDED(rc)) {
        rc = threadStart(&http_thread);
        http_thread_started = R_SUCCEEDED(rc);
        if (!http_thread_started) threadClose(&http_thread);
      }
    }
  }

  if (R_SUCCEEDED(rc)) rc = svcSignalEvent(ready);
  if (R_SUCCEEDED(rc)) rc = svcWaitSynchronizationSingle(exit_event, UINT64_MAX);

  if (http_thread_started) {
    worker.server->Stop();
    threadWaitForExit(&http_thread);
    threadClose(&http_thread);
  }
  Result stop_result = pluginServiceStop(&ipc_service);
  return R_FAILED(rc) ? rc : stop_result;
}

int RunPlugin(void*) {
  Handle ready = INVALID_HANDLE;
  Handle control = INVALID_HANDLE;
  Result rc = pluginRuntimeInitializeWithService(&ready, &control);
  if (R_FAILED(rc)) return rc;

  // HEN has provided SM and FS root overrides; only now can services be opened.
  rc = fsInitialize();
  if (R_SUCCEEDED(rc)) {
    if (fsdevMountSdmc() == 0) {
      rc = ServePlugin(ready, control);
      fsdevUnmountAll();
    } else {
      rc = MAKERESULT(Module_Libnx, LibnxError_InitFail_FS);
    }
    fsExit();
  }

  pluginRuntimeExit();
  return rc;
}

}  // namespace

extern "C" {
u32 __nx_applet_type = AppletType_None;
size_t __nx_heap_size = kHeapSize;

// kaiHEN supplies service handles in main, after libounce's startup.
void __appInit(void) {}
void __appExit(void) {}
}

int main(int, char*[]) {
  return pluginRunWithStack(RunPlugin, nullptr, 0);
}
#endif  // __SWITCH2__
