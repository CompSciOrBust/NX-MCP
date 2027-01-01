#include "version.hpp"

bool IsOutdated(const ModuleInfo& module) {
  const auto& version = module.version;
  return module.running &&
      (version.major_ != kExpectedVersion.major_ ||
       version.minor_ != kExpectedVersion.minor_ ||
       version.patch_ != kExpectedVersion.patch_);
}

ModuleInfo QueryModuleInfo() {
  static constexpr SmServiceName kServiceName = smEncodeName("nx:mcp");
  ModuleInfo info;

  bool has = false;
  tipcDispatchInOut(smGetServiceSessionTipc(), 65100, kServiceName, has);
  if (!has) return info;

  Service svc = {};
  if (R_FAILED(smGetService(&svc, "nx:mcp"))) return info;

  info.running = R_SUCCEEDED(serviceDispatchOut(&svc, 0, info.version));
  if (info.running) {
    info.config_available = R_SUCCEEDED(
        serviceDispatchOut(&svc, mcp::kGetConfigCommand, info.config));
  }
  serviceClose(&svc);
  return info;
}
