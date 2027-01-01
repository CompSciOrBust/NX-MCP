#include "airplane_mode_tool.hpp"

#include <switch.h>

#include <memory>

#include "tool_registry.hpp"
#include "tool_util.hpp"

namespace tools {

static bool kRegistered =
    ToolRegistry::Instance().Register(std::make_unique<AirplaneModeTool>());

std::string AirplaneModeTool::Name() const { return "airplane_mode"; }

std::string AirplaneModeTool::Description() const {
  return "Enable or disable airplane mode, or toggle it if enabled is omitted. "
         "Enabling it may disconnect an HTTP client using Wi-Fi; use USB to "
         "restore connectivity if necessary.";
}

nlohmann::json AirplaneModeTool::InputSchema() const {
  return {{"type", "object"},
          {"properties", {{"enabled", {{"type", "boolean"},
                                        {"description", "Desired airplane mode state; omit to toggle"}}}}}};
}

ToolResult AirplaneModeTool::Execute(const nlohmann::json& arguments) {
  if (!arguments.is_object() ||
      (arguments.contains("enabled") && !arguments["enabled"].is_boolean())) {
    return {"enabled must be a boolean", true};
  }

  Result rc = nifmInitialize(NifmServiceType_System);
  if (R_FAILED(rc)) return {"nifmInitialize failed: " + FmtRc(rc), true};

  bool enabled;
  if (arguments.contains("enabled")) {
    enabled = arguments["enabled"].get<bool>();
  } else {
    bool wireless_enabled = false;
    rc = nifmIsWirelessCommunicationEnabled(&wireless_enabled);
    if (R_FAILED(rc)) {
      nifmExit();
      return {"nifmIsWirelessCommunicationEnabled failed: " + FmtRc(rc), true};
    }
    enabled = wireless_enabled;
  }

  rc = nifmSetWirelessCommunicationEnabled(!enabled);
  nifmExit();
  if (R_FAILED(rc)) {
    return {"nifmSetWirelessCommunicationEnabled failed: " + FmtRc(rc), true};
  }
  return {enabled ? "Airplane mode enabled." : "Airplane mode disabled.", false};
}

}  // namespace tools
