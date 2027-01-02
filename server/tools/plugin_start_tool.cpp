#ifdef __SWITCH2__
#include "plugin_start_tool.hpp"

#include <switch.h>
#include <kaihen.h>

#include <cstring>
#include <memory>

#include "tool_registry.hpp"
#include "tool_util.hpp"

namespace tools {
namespace {

constexpr int kMaxPollAttempts = 300;
constexpr s64 kPollIntervalNs = 100'000'000LL;

Result OpenHen(Service* hen) {
  // Native plugins do not have the ldr:ro override provided to NROs.
  Service ro = {};
  Result rc = smGetService(&ro, "ldr:ro");
  if (R_FAILED(rc)) return rc;
  rc = kaihenAttachProcess(&ro);
  if (R_SUCCEEDED(rc)) rc = kaihenOpenHomebrewSession(&ro, hen);
  serviceClose(&ro);
  return rc;
}

ToolResult StartPlugin(Service* hen, const HenPluginName& name) {
  Result rc = henRunPluginAction(hen, &name, HenPluginAction_Start);
  if (R_FAILED(rc)) return {"Plugin start request failed: " + FmtRc(rc), true};

  HenPluginActionStatus status = {};
  for (int i = 0; i < kMaxPollAttempts; ++i) {
    rc = henGetPluginActionStatus(hen, &status);
    if (R_FAILED(rc)) return {"Plugin start status unavailable: " + FmtRc(rc), true};
    if (status.phase == HenPluginActionPhase_Finished) break;
    svcSleepThread(kPollIntervalNs);
  }
  if (status.phase != HenPluginActionPhase_Finished) {
    return {"Plugin start is still in progress after 30 seconds", true};
  }
  if (R_FAILED(status.result)) {
    return {"Plugin start failed: " + FmtRc(status.result) +
                " (stage " + std::to_string(status.stage) + ")", true};
  }

  // HEN exposes the last action globally. Confirm that its PID belongs to
  // the requested plugin before reporting success.
  HenPluginProcess process = {};
  rc = henGetPluginProcess(hen, &name, &process);
  if (R_FAILED(rc)) return {"Plugin process status unavailable: " + FmtRc(rc), true};
  if (!process.process_id || process.process_id != status.process_id) {
    return {"Could not confirm plugin startup", true};
  }

  std::string message = "Plugin started (PID " + std::to_string(process.process_id) + ")";
  if (status.outcome == HenPluginOutcome_NotReady) {
    message += "; plugin did not signal ready";
  } else if (status.outcome == HenPluginOutcome_TooManyServices) {
    message += "; HEN service list is full";
  }
  return {message, false};
}

bool kRegistered =
    ToolRegistry::Instance().Register(std::make_unique<PluginStartTool>());

}  // namespace

std::string PluginStartTool::Name() const { return "plugin_start"; }

std::string PluginStartTool::Description() const {
  return "Starts an installed kaiHEN native plugin by its folder name, even if "
         "automatic startup is disabled. Requires kaiHEN 1.0 or later.";
}

nlohmann::json PluginStartTool::InputSchema() const {
  return {{"type", "object"},
          {"properties", {{"name", {{"type", "string"},
                                    {"description", "Plugin folder name, without the .nso extension"},
                                    {"minLength", 1},
                                    {"maxLength", HEN_PLUGIN_NAME_SIZE - 1}}}}},
          {"required", {"name"}}};
}

ToolResult PluginStartTool::Execute(const nlohmann::json& arguments) {
  if (!arguments.contains("name") || !arguments["name"].is_string()) {
    return {"name required (string)", true};
  }
  const std::string name = arguments["name"].get<std::string>();
  HenPluginName plugin = {};
  if (name.empty() || name.size() >= sizeof(plugin.name) || name.front() == '.' ||
      name.find_first_of("/\\:") != std::string::npos ||
      name.find('\0') != std::string::npos) {
    return {"Invalid plugin folder name", true};
  }
  std::memcpy(plugin.name, name.data(), name.size());

  Service hen = {};
  Result rc = OpenHen(&hen);
  if (R_FAILED(rc)) return {"Could not open kaiHEN session: " + FmtRc(rc), true};
  ToolResult result = StartPlugin(&hen, plugin);
  serviceClose(&hen);
  return result;
}

}  // namespace tools
#endif  // __SWITCH2__
