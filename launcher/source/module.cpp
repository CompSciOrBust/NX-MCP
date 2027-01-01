#include "module.hpp"
#include "constants.hpp"

#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>
#include <switch.h>

#ifdef __SWITCH2__
#include "kaihen_module.hpp"

namespace {

constexpr int kMaxPollAttempts = 300;
constexpr s64 kPollIntervalNs = 100'000'000LL;

std::string RunPluginAction(HenPluginAction action) {
  Service hen = {};
  Result rc = kaihen::OpenHen(&hen);
  HenPluginActionStatus status = {};
  if (R_SUCCEEDED(rc)) {
    rc = henRunPluginAction(&hen, &kaihen::kPluginName, action);
    for (int i = 0; R_SUCCEEDED(rc) && i < kMaxPollAttempts; ++i) {
      rc = henGetPluginActionStatus(&hen, &status);
      if (R_FAILED(rc) || status.phase == HenPluginActionPhase_Finished) break;
      svcSleepThread(kPollIntervalNs);
    }
    serviceClose(&hen);
  }
  if (R_SUCCEEDED(rc)) {
    if (status.phase != HenPluginActionPhase_Finished)
      return "Plugin action is still in progress";
    rc = status.result;
    if (R_SUCCEEDED(rc)) {
      if (status.outcome == HenPluginOutcome_Stopped) return "Plugin stopped";
      if (status.outcome == HenPluginOutcome_Published) return "Plugin started";
      if (status.outcome == HenPluginOutcome_Running)
        return "Plugin running (IPC unavailable)";
      if (status.outcome == HenPluginOutcome_NotReady)
        return "Plugin started but did not signal ready";
      return "Plugin started (service unavailable)";
    }
  }
  char message[96];
  snprintf(message, sizeof(message), "Plugin action failed: 0x%08X (stage %u)",
           rc, status.stage);
  return message;
}

}  // namespace

std::string ModuleRestart() {
  return RunPluginAction(HenPluginAction_Restart);
}

std::string ModuleKill() {
  return RunPluginAction(HenPluginAction_Stop);
}

bool AutoStartEnabled() {
  return access(kBootFlagPath, F_OK) != 0;
}

std::string ToggleAutoStart() {
  if (!AutoStartEnabled()) {
    return remove(kBootFlagPath) == 0 ?
        "Auto-start enabled" : "Failed to enable auto-start";
  }
  mkdir(kBootFlagsDir, 0777);
  FILE* file = fopen(kBootFlagPath, "w");
  if (!file) return "Failed to disable auto-start";
  return fclose(file) == 0 ? "Auto-start disabled" : "Failed to disable auto-start";
}

bool MigrateLegacyInstall() {
  return false;
}
#else

namespace {

constexpr int kMaxPollAttempts = 50;
constexpr int kMaxLaunchAttempts = 5;
constexpr s64 kPollIntervalNs = 100'000'000LL;
constexpr s64 kLaunchRetryNs = 250'000'000LL;
constexpr SmServiceName kServiceName = smEncodeName("nx:mcp");

void WaitForService(bool expected) {
  for (int i = 0; i < kMaxPollAttempts; ++i) {
    bool has = false;
    Result rc = tipcDispatchInOut(smGetServiceSessionTipc(), 65100,
                                 kServiceName, has);
    if (R_SUCCEEDED(rc) && has == expected) return;
    svcSleepThread(kPollIntervalNs);
  }
}

void WaitForModuleStopped() {
  if (R_SUCCEEDED(pmdmntInitialize())) {
    u64 pid = 0;
    for (int i = 0; i < kMaxPollAttempts; ++i) {
      if (R_FAILED(pmdmntGetProcessId(&pid, kModuleProgramId))) break;
      svcSleepThread(kPollIntervalNs);
    }
    pmdmntExit();
  } else {
    WaitForService(false);
  }

  // The process may disappear before the kernel releases all of its resources.
  svcSleepThread(kLaunchRetryNs);
}

Result LaunchModule() {
  const NcmProgramLocation loc = {kModuleProgramId, NcmStorageId_None};
  Result rc = 0;
  for (int i = 0; i < kMaxLaunchAttempts; ++i) {
    rc = pmshellLaunchProgram(0, &loc, nullptr);
    if (R_VALUE(rc) != KERNELRESULT(OutOfResource) &&
        R_VALUE(rc) != KERNELRESULT(ResourceExhausted))
      break;
    if (i + 1 < kMaxLaunchAttempts) svcSleepThread(kLaunchRetryNs);
  }
  return rc;
}

}  // namespace

std::string ModuleRestart() {
  Result rc_term = 0, rc_launch = 0;
  Result rc = pmshellInitialize();
  if (R_SUCCEEDED(rc)) {
    rc_term = pmshellTerminateProgram(kModuleProgramId);
    if (R_SUCCEEDED(rc_term)) WaitForModuleStopped();
    rc_launch = LaunchModule();
    pmshellExit();
  } else {
    rc_term = rc_launch = rc;
  }

  char buf[128];
  snprintf(buf, sizeof(buf), "Kill: 0x%08X%s  Launch: 0x%08X%s",
    rc_term,   R_SUCCEEDED(rc_term)   ? " (ok)" : " (not running)",
    rc_launch, R_SUCCEEDED(rc_launch) ? " (ok)" : " (FAILED)");
  if (R_SUCCEEDED(rc_launch)) WaitForService(true);
  return buf;
}

std::string ModuleKill() {
  Result rc_term = 0;
  Result rc = pmshellInitialize();
  if (R_SUCCEEDED(rc)) {
    rc_term = pmshellTerminateProgram(kModuleProgramId);
    pmshellExit();
  } else {
    rc_term = rc;
  }

  char buf[64];
  if (R_SUCCEEDED(rc_term)) WaitForModuleStopped();
  snprintf(buf, sizeof(buf), "Kill: 0x%08X%s",
    rc_term, R_SUCCEEDED(rc_term) ? " (ok)" : " (not running)");
  return buf;
}

bool AutoStartEnabled() {
  return access(kBootFlagPath, F_OK) == 0;
}

std::string ToggleAutoStart() {
  if (AutoStartEnabled()) {
    return remove(kBootFlagPath) == 0 ?
        "Auto-start disabled" : "Failed to disable auto-start";
  }

  mkdir(kBootFlagsDir, 0777);
  FILE* file = fopen(kBootFlagPath, "w");
  if (!file) return "Failed to enable auto-start";
  return fclose(file) == 0 ? "Auto-start enabled" : "Failed to enable auto-start";
}

bool MigrateLegacyInstall() {
  bool has_nsp   = access(kLegacyNspPath, F_OK) == 0;
  bool has_boot2 = access(kLegacyBoot2FlagPath, F_OK) == 0;
  if (!has_nsp && !has_boot2) return false;

  if (R_SUCCEEDED(pmshellInitialize())) {
    pmshellTerminateProgram(kLegacyProgramId);
    pmshellExit();
  }

  remove(kLegacyNspPath);
  remove(kLegacyBoot2FlagPath);
  rmdir(kLegacyBoot2FlagsDir);
  rmdir(kLegacyModuleDir);  // only succeeds if nothing else lives there

  if (has_boot2) {
    mkdir(kModuleDir, 0777);
    mkdir(kBootFlagsDir, 0777);
    FILE* f = fopen(kBootFlagPath, "w");
    if (f) fclose(f);
  }
  return true;
}

#endif  // __SWITCH2__
