#pragma once
#include <cstddef>
#include <cstdint>
#include <thread>

using u32 = uint32_t;
using u64 = uint64_t;
using Result = uint32_t;

#define R_SUCCEEDED(result) ((result) == 0)
#define R_FAILED(result) ((result) != 0)
#define KERNELRESULT(description) (117)

struct Thread {
  void (*entry)(void*) = nullptr;
  void* arg = nullptr;
  std::thread worker;
};

struct Event {
  bool read;
};

enum UsbState { UsbState_Detached, UsbState_Configured, UsbState_Suspended };

Result threadCreate(Thread*, void (*entry)(void*), void*, void*, size_t, int, int);
Result threadStart(Thread*);
Result threadWaitForExit(Thread*);
Result threadClose(Thread*);
void svcSleepThread(u64 ns);
u64 armGetSystemTick();
u64 armNsToTicks(u64 ns);
Result eventWait(Event*, u64 timeout);
Result usbCommsInitialize();
void usbCommsExit();
Result usbDsGetState(UsbState*);
Result usbCommsReadAsync(void*, size_t, u32*, u32);
Result usbCommsWriteAsync(const void*, size_t, u32*, u32);
Event* usbCommsGetReadCompletionEvent(u32);
Event* usbCommsGetWriteCompletionEvent(u32);
Result usbCommsGetReadResult(u32, u32*, u32);
Result usbCommsGetWriteResult(u32, u32*, u32);
