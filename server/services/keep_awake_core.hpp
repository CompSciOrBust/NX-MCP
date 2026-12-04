#pragma once
#include <atomic>

namespace keep_awake {

// Pure keep-awake state, free of any Switch dependency so it can be unit
// tested on the host. All accessors are lock-free: the PSC thread, the keep-
// alive thread and the HTTP worker threads all touch it concurrently.
class State {
 public:
  void SetEnabled(bool enabled) { enabled_.store(enabled); }
  bool enabled() const { return enabled_.load(); }

  // Set from the PSC sleep callback. While suspended no service call may be
  // made: idle:sys may already be asleep.
  void SetSuspended(bool suspended) { suspended_.store(suspended); }
  bool suspended() const { return suspended_.load(); }

  bool ShouldPing() const { return enabled() && !suspended(); }

 private:
  std::atomic<bool> enabled_{false};
  std::atomic<bool> suspended_{false};
};

// Decides how long the keep-alive thread has waited and whether a ping is due.
// A ping is due once `interval_ns` has elapsed since the previous one; while
// pings are not allowed the schedule is primed so the first ping happens right
// when they become allowed again (enable, wake from sleep).
class PingSchedule {
 public:
  explicit PingSchedule(long long interval_ns) : interval_ns_(interval_ns) {
    Prime();
  }

  // Advances the schedule by `elapsed_ns`. Returns true if a ping is due now.
  bool Tick(long long elapsed_ns, bool pings_allowed) {
    if (!pings_allowed) {
      Prime();
      return false;
    }
    waited_ns_ += elapsed_ns;
    if (waited_ns_ < interval_ns_) return false;
    waited_ns_ = 0;
    return true;
  }

 private:
  void Prime() { waited_ns_ = interval_ns_; }

  long long interval_ns_;
  long long waited_ns_ = 0;
};

}  // namespace keep_awake
