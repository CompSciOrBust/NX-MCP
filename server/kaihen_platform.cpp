#ifdef __SWITCH2__
#include <kaihen/plugin.h>
#include <switch.h>

#include <memory>

#include "ipc_service.hpp"
#include "platform.hpp"
#include "socket_server.hpp"

namespace {

constexpr size_t kHeapSize = 0x400000;
constexpr size_t kHttpStackSize = 0x40000;

class KaihenPlatform : public Platform {
 public:
  int Run(int (*run)(Platform&)) override {
    run_ = run;
    return pluginRunWithStack(RunPlugin, this, 0);
  }

  Result Prepare(const mcp::ServerConfig& config) override {
    Result rc = ipc::StartIpcService(&ipc_service_, control_, config);
    if (R_FAILED(rc)) return rc;
    ipc_started_ = true;
    return pluginServiceAcceptExit(&ipc_service_, &exit_event_);
  }

  void ConfigureTransports(http::SocketServer*, usb::UsbServer*) override {}

  Result RunUntilExit(void (*run_http)(void*), void* context,
                      http::SocketServer* server, Result start_result) override {
    Result rc = start_result;
    if (R_SUCCEEDED(rc) && server) {
      s32 priority = 0;
      rc = svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
      if (R_SUCCEEDED(rc)) {
        rc = threadCreate(&http_thread_, run_http, context, nullptr,
                          kHttpStackSize, priority, -2);
        if (R_SUCCEEDED(rc)) {
          rc = threadStart(&http_thread_);
          http_thread_started_ = R_SUCCEEDED(rc);
          if (!http_thread_started_) threadClose(&http_thread_);
        }
      }
    }
    if (R_SUCCEEDED(rc)) rc = svcSignalEvent(ready_);
    if (R_SUCCEEDED(rc)) rc = svcWaitSynchronizationSingle(exit_event_, UINT64_MAX);
    return rc;
  }

  Result InitializeSocket() override { return socketInitializeDefault(); }
  void ExitSocket() override { socketExit(); }

  Result Shutdown(Result result) override {
    if (http_thread_started_) {
      threadWaitForExit(&http_thread_);
      threadClose(&http_thread_);
      http_thread_started_ = false;
    }
    if (!ipc_started_) return result;
    Result stop_result = pluginServiceStop(&ipc_service_);
    ipc_started_ = false;
    return R_FAILED(result) ? result : stop_result;
  }

 private:
  static int RunPlugin(void* context) {
    auto& platform = *static_cast<KaihenPlatform*>(context);
    Result rc = pluginRuntimeInitializeWithService(&platform.ready_, &platform.control_);
    if (R_FAILED(rc)) return rc;

    // HEN has provided SM and FS root overrides; only now can services be opened.
    rc = fsInitialize();
    if (R_SUCCEEDED(rc)) {
      if (fsdevMountSdmc() == 0) {
        rc = platform.run_(platform);
        fsdevUnmountAll();
      } else {
        rc = MAKERESULT(Module_Libnx, LibnxError_InitFail_FS);
      }
      fsExit();
    }
    pluginRuntimeExit();
    return rc;
  }

  int (*run_)(Platform&) = nullptr;
  Handle ready_ = INVALID_HANDLE;
  Handle control_ = INVALID_HANDLE;
  Handle exit_event_ = INVALID_HANDLE;
  PluginService ipc_service_ = {};
  bool ipc_started_ = false;
  Thread http_thread_ = {};
  bool http_thread_started_ = false;
};
}  // namespace

extern "C" {
u32 __nx_applet_type = AppletType_None;
size_t __nx_heap_size = kHeapSize;
void __appInit(void) {}
void __appExit(void) {}
}

std::unique_ptr<Platform> CreatePlatform() {
  return std::make_unique<KaihenPlatform>();
}
#endif  // __SWITCH2__
