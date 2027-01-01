#ifndef __SWITCH2__
#include <switch.h>
#include <memory>
#include "app.hpp"
#include "server_config.hpp"
#include "runtime_config.hpp"
#include "socket_server.hpp"
#include "ipc_service.hpp"
#include "keep_awake.hpp"
#include "led_notif.hpp"
#include "power_monitor.hpp"
#include "usb_server.hpp"

#define INNER_HEAP_SIZE 0x400000

static bool g_socket_initialized = false;
static constexpr u64 kQlaunchProgramId  = 0x0100000000001000;
static constexpr s64 kBootPollNs        = 500000000LL;
static constexpr s64 kSocketInitRetryNs = 1000000000LL;

#ifdef __cplusplus
extern "C" {
#endif

u32 __nx_applet_type = AppletType_None;

void __libnx_initheap(void) {
  static u8 inner_heap[INNER_HEAP_SIZE];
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

int main(int, char*[]) {
  const auto config = mcp::LoadConfig();
  services::runtime_config = config;
  ipc::StartIpcThread(config);
  WaitForHomeMenu();

  led::Initialize();

  auto server = config.network ? std::make_unique<http::SocketServer>() : nullptr;
  http::SocketServer* socket_server = server.get();

  auto usb_server = config.usb ? std::make_unique<usb::UsbServer>() : nullptr;
  usb::UsbServer* usb_ptr = usb_server.get();

  if (socket_server || usb_ptr) {
    power::Start(
        [socket_server, usb_ptr] {
          keep_awake::OnSleep();
          if (usb_ptr) usb_ptr->Suspend();
          if (socket_server) socket_server->Suspend();
        },
        [socket_server, usb_ptr] {
          if (socket_server) socket_server->Resume();
          if (usb_ptr) usb_ptr->Resume();
          keep_awake::OnWake();
        });
  }
  if (usb_server) usb_server->Start();

  if (!server) {
    // Keep IPC and any USB worker alive without initializing sockets.
    while (true) svcSleepThread(kSocketInitRetryNs);
  }

  http::App app(std::move(server));
  while (R_FAILED(socketInitialize(NULL)))
    svcSleepThread(kSocketInitRetryNs);

  g_socket_initialized = true;
  app.Run(config.port);
  return 0;
}

#endif  // __SWITCH2__
