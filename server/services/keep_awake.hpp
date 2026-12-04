#pragma once
#include <switch.h>

namespace keep_awake {

// Keeps the console from auto-sleeping (and from dimming the screen) by
// reporting user activity to idle:sys at a fixed interval. The state lives in
// RAM only: stopping the module or rebooting the console ends it, and nothing
// has to be restored.

// Opens idle:sys on first use, performs one ping to prove the service accepts
// the call, then starts keeping the console awake. Returns 0 on success,
// otherwise the failing Result; the keep-awake state is left unchanged.
Result Enable();

void Disable();
bool IsEnabled();

// PSC hooks. OnSleep only raises a flag (no service calls, see power_monitor.hpp)
// so it is safe to call while the console is going to sleep.
void OnSleep();
void OnWake();

// Stops the keep-alive thread and closes idle:sys. Called from __appExit.
void Exit();

}  // namespace keep_awake
