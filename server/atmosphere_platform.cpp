#ifndef __SWITCH2__
#include <switch.h>
#include <memory>

#include "platform.hpp"
#include "socket_server.hpp"
#include "ipc_service.hpp"
#include "keep_awake.hpp"
#include "led_notif.hpp"
#include "power_monitor.hpp"
#include "usb_server.hpp"

// Keep the static heap small: Atmosphere's homebrew sysmodules share a 32 MB
// System memory pool, and larger images trigger 2001-0132 (0x10801) in wlan.
static constexpr size_t kHeapSize = 0x200000;

static bool g_socket_initialized = false;
static constexpr u64 kQlaunchProgramId  = 0x0100000000001000;
static constexpr s64 kBootPollNs        = 500000000LL;
static constexpr s64 kSocketInitRetryNs = 1000000000LL;

#ifdef __cplusplus
extern "C" {
#endif

u32 __nx_applet_type = AppletType_None;

void __libnx_initheap(void) {
  static u8 inner_heap[kHeapSize];
  extern void* fake_heap_start;
  extern void* fake_heap_end;
  fake_heap_start = inner_heap;
  fake_heap_end   = inner_heap + sizeof(inner_heap);
}

void __appInit(void) {
  Result rc = smInitialize();
  if (R_FAILED(rc))
    diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_InitFail_SM));

  rc = setsysInitialize();
  if (R_SUCCEEDED(rc)) {
    SetSysFirmwareVersion fw;
    if (R_SUCCEEDED(setsysGetFirmwareVersion(&fw)))
      hosversionSet(MAKEHOSVERSION(fw.major, fw.minor, fw.micro));
    setsysExit();
  }

  // bsd is brought up in main() once the system has booted (see
  // WaitForHomeMenu()); hid:sys is opened lazily by led_notif.
  rc = fsInitialize();
  if (R_FAILED(rc))
    diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_InitFail_FS));

  fsdevMountSdmc();
}

void __appExit(void) {
  keep_awake::Exit();
  led::Exit();
  fsdevUnmountAll();
  fsExit();
  if (g_socket_initialized) socketExit();
  smExit();
}

#ifdef __cplusplus
}
#endif

// boot2 starts SD sysmodules right after Nintendo's own, while AM and the HOME
// menu are still coming up. Bringing up bsd/hid that early was observed to
// stall the boot sequence by about a minute, so wait for qlaunch first.
// Returns immediately when the module is (re)started later.
static void WaitForHomeMenu() {
  if (R_FAILED(pmdmntInitialize())) return;
  u64 pid = 0;
  while (R_FAILED(pmdmntGetProcessId(&pid, kQlaunchProgramId)))
    svcSleepThread(kBootPollNs);
  pmdmntExit();
}

namespace {
class AtmospherePlatform : public Platform {
 public:
  int Run(int (*run)(Platform&)) override { return run(*this); }

  Result Prepare(const mcp::ServerConfig& config) override {
    ipc::StartIpcThread(config);
    WaitForHomeMenu();
    led::Initialize();
    return 0;
  }

  void ConfigureTransports(http::SocketServer* server,
                           usb::UsbServer* usb_server) override {
    if (server || usb_server) {
      power::Start(
          [server, usb_server] {
            keep_awake::OnSleep();
            if (usb_server) usb_server->Suspend();
            if (server) server->Suspend();
          },
          [server, usb_server] {
            if (server) server->Resume();
            if (usb_server) usb_server->Resume();
            keep_awake::OnWake();
          });
    }
  }

  Result RunUntilExit(void (*run_http)(void*), void* context,
                      http::SocketServer* server, Result) override {
    // Atmosphère keeps HTTP available even if the USB worker fails to start.
    if (server) run_http(context);
    else while (true) svcSleepThread(kSocketInitRetryNs);
    return 0;
  }

  Result InitializeSocket() override {
    Result rc = socketInitialize(nullptr);
    if (R_SUCCEEDED(rc)) g_socket_initialized = true;
    return rc;
  }
  void ExitSocket() override {}
  Result Shutdown(Result result) override { return result; }
};
}  // namespace

std::unique_ptr<Platform> CreatePlatform() {
  return std::make_unique<AtmospherePlatform>();
}
#endif  // __SWITCH2__
