#include "keep_awake.hpp"
#include "keep_awake_core.hpp"

namespace keep_awake {

// Shortest auto-sleep delay offered by the system is 1 minute, so pinging every
// 15 s leaves a wide margin even if a ping is delayed.
static constexpr long long kPingIntervalNs = 15'000'000'000LL;
// The thread wakes up this often so Exit() and sleep notifications are noticed
// quickly without a dedicated wake-up primitive.
static constexpr long long kPollNs = 250'000'000LL;

static constexpr u32 kCmdReportUserIsActive = 5;  // idle:sys
static constexpr s32 kThreadPriority = 0x2C;
static constexpr s32 kThreadCore = 3;  // the only core the NPDM allows
static constexpr size_t kThreadStackSize = 0x4000;

static State g_state;

// Guards the idle:sys session, the thread handle and the lifecycle flags.
static Mutex g_mutex;
static Service g_idle;
static bool g_idle_open = false;
static Thread g_thread;
static bool g_thread_running = false;

// Caller holds g_mutex.
static Result OpenIdleLocked() {
  if (g_idle_open) return 0;
  Result rc = smGetService(&g_idle, "idle:sys");
  if (R_SUCCEEDED(rc)) g_idle_open = true;
  return rc;
}

// Caller holds g_mutex.
static Result PingLocked() {
  return serviceDispatch(&g_idle, kCmdReportUserIsActive);
}

static void KeepAliveMain(void*) {
  PingSchedule schedule(kPingIntervalNs);
  for (;;) {
    svcSleepThread(kPollNs);

    mutexLock(&g_mutex);
    if (!g_thread_running) {
      mutexUnlock(&g_mutex);
      threadExit();
    }
    if (schedule.Tick(kPollNs, g_state.ShouldPing()) && g_idle_open) {
      // A failed ping is retried at the next interval; there is nobody to
      // report it to from this thread.
      PingLocked();
    }
    mutexUnlock(&g_mutex);
  }
}

// Caller holds g_mutex.
static Result StartThreadLocked() {
  if (g_thread_running) return 0;
  Result rc = threadCreate(&g_thread, KeepAliveMain, nullptr, nullptr,
                           kThreadStackSize, kThreadPriority, kThreadCore);
  if (R_FAILED(rc)) return rc;
  g_thread_running = true;
  rc = threadStart(&g_thread);
  if (R_FAILED(rc)) {
    g_thread_running = false;
    threadClose(&g_thread);
  }
  return rc;
}

Result Enable() {
  mutexLock(&g_mutex);
  Result rc = OpenIdleLocked();
  if (R_SUCCEEDED(rc)) rc = PingLocked();
  if (R_SUCCEEDED(rc)) rc = StartThreadLocked();
  if (R_SUCCEEDED(rc)) g_state.SetEnabled(true);
  mutexUnlock(&g_mutex);
  return rc;
}

void Disable() { g_state.SetEnabled(false); }

bool IsEnabled() { return g_state.enabled(); }

void OnSleep() { g_state.SetSuspended(true); }

void OnWake() { g_state.SetSuspended(false); }

void Exit() {
  g_state.SetEnabled(false);

  mutexLock(&g_mutex);
  const bool join = g_thread_running;
  g_thread_running = false;
  mutexUnlock(&g_mutex);

  // Joined outside the lock: the thread takes g_mutex on every iteration.
  if (join) {
    threadWaitForExit(&g_thread);
    threadClose(&g_thread);
  }

  mutexLock(&g_mutex);
  if (g_idle_open) {
    serviceClose(&g_idle);
    g_idle_open = false;
  }
  mutexUnlock(&g_mutex);
}

}  // namespace keep_awake
