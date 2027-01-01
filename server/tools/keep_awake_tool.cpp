#include "keep_awake_tool.hpp"
#include "keep_awake.hpp"
#include "tool_registry.hpp"
#include "tool_util.hpp"
#include <string>

namespace tools {

static bool kRegistered =
    ToolRegistry::Instance().Register(std::make_unique<KeepAwakeTool>());

std::string KeepAwakeTool::Name() const { return "keep_awake"; }

std::string KeepAwakeTool::Description() const {
  return "Temporarily keeps the console from auto-sleeping by reporting user activity to the "
         "system at a regular interval. This also stops the screen from dimming. The state is "
         "held in memory only: it ends when the NX-MCP module is stopped or restarted, or when "
         "the console reboots. A manual sleep (power button) still works, and keep-awake resumes "
         "when the console wakes up. Use action \"status\" to check whether it is active.";
}

nlohmann::json KeepAwakeTool::InputSchema() const {
  return {
    {"type", "object"},
    {"properties", {
      {"action", {
        {"type", "string"},
        {"enum", nlohmann::json::array({"enable", "disable", "status"})},
        {"description", "\"enable\", \"disable\" or \"status\""}
      }}
    }},
    {"required", {"action"}}
  };
}

ToolResult KeepAwakeTool::Execute(const nlohmann::json& arguments) {
  if (!arguments.contains("action") || !arguments["action"].is_string())
    return {"action required (\"enable\", \"disable\" or \"status\")", true};

  const std::string action = arguments["action"].get<std::string>();

  if (action == "enable") {
    const Result rc = keep_awake::Enable();
    if (R_FAILED(rc))
      return {"Could not enable keep-awake (idle:sys refused the activity report): " + FmtRc(rc),
              true};
    return {"Keep-awake enabled: the console will not auto-sleep until it is disabled, "
            "the module stops or the console reboots.", false};
  }

  if (action == "disable") {
    keep_awake::Disable();
    return {"Keep-awake disabled: normal auto-sleep behaviour restored.", false};
  }

  if (action == "status") {
    return {keep_awake::IsEnabled() ? "Keep-awake is enabled." : "Keep-awake is disabled.", false};
  }

  return {"action must be \"enable\", \"disable\" or \"status\"", true};
}

}  // namespace tools
