#include "version.hpp"
#ifdef __SWITCH2__
#include "kaihen_module.hpp"
#endif

bool IsOutdated(const ModuleInfo& module) {
  const auto& version = module.version;
  return module.running && module.version_available &&
      (version.major_ != kExpectedVersion.major_ ||
       version.minor_ != kExpectedVersion.minor_ ||
       version.patch_ != kExpectedVersion.patch_);
}

ModuleInfo QueryModuleInfo() {
  #ifdef __SWITCH2__
  ModuleInfo info;
  Service hen = {};
  if (R_FAILED(kaihen::OpenHen(&hen))) return info;
  HenPluginProcess process = {};
  if (R_SUCCEEDED(henGetPluginProcess(&hen, &kaihen::kPluginName, &process))) {
    info.running = process.state == HenPluginState_Running ||
                   process.state == HenPluginState_Closing;
  }
  Service svc = {};
  if (R_SUCCEEDED(henOpenPlugin(&hen, &kaihen::kPluginName, &svc))) {
    info.running = true;
    info.version_available = R_SUCCEEDED(serviceDispatchOut(&svc, 0, info.version));
    info.config_available = R_SUCCEEDED(
        serviceDispatchOut(&svc, mcp::kGetConfigCommand, info.config));
    serviceClose(&svc);
  }
  serviceClose(&hen);
  return info;
  #else
  static constexpr SmServiceName kServiceName = smEncodeName("nx:mcp");
  ModuleInfo info;

  bool has = false;
  tipcDispatchInOut(smGetServiceSessionTipc(), 65100, kServiceName, has);
  if (!has) return info;

  Service svc = {};
  if (R_FAILED(smGetService(&svc, "nx:mcp"))) return info;

  info.running = R_SUCCEEDED(serviceDispatchOut(&svc, 0, info.version));
  info.version_available = info.running;
  if (info.running) {
    info.config_available = R_SUCCEEDED(
        serviceDispatchOut(&svc, mcp::kGetConfigCommand, info.config));
  }
  serviceClose(&svc);
  return info;
  #endif
}
