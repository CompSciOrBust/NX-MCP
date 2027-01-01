#include "module.hpp"
#include "constants.hpp"

#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>
#include <switch.h>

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

bool Boot2Enabled() {
  return access(kBoot2FlagPath, F_OK) == 0;
}

std::string ToggleBoot2Flag() {
  if (Boot2Enabled()) {
    return remove(kBoot2FlagPath) == 0 ?
        "Boot2 disabled" : "Failed to remove boot2 flag";
  }

  mkdir(kBoot2FlagsDir, 0777);
  FILE* file = fopen(kBoot2FlagPath, "w");
  if (!file) return "Failed to create boot2 flag";
  return fclose(file) == 0 ? "Boot2 enabled" : "Failed to create boot2 flag";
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
    mkdir(kBoot2FlagsDir, 0777);
    FILE* f = fopen(kBoot2FlagPath, "w");
    if (f) fclose(f);
  }
  return true;
}
