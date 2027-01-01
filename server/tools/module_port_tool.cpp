#include "module_port_tool.hpp"

#include <memory>

#include "runtime_config.hpp"
#include "tool_registry.hpp"

namespace tools {

static bool kRegistered =
    ToolRegistry::Instance().Register(std::make_unique<ModulePortTool>());

std::string ModulePortTool::Name() const { return "get_module_port"; }

std::string ModulePortTool::Description() const {
  return "Returns the running module's configured HTTP port and whether "
         "the network transport is enabled. Saved changes require a restart.";
}

nlohmann::json ModulePortTool::InputSchema() const {
  return {{"type", "object"}, {"properties", nlohmann::json::object()}};
}

ToolResult ModulePortTool::Execute(const nlohmann::json&) {
  const auto& config = services::runtime_config;
  return {nlohmann::json({{"port", config.port},
                          {"network_enabled", config.network != 0}}).dump(), false};
}

}  // namespace tools
