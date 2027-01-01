#define CATCH_CONFIG_MAIN
#include <catch2/catch.hpp>

#include "module_port_tool.hpp"
#include "runtime_config.hpp"

TEST_CASE("module port reports the active configuration") {
  services::runtime_config.port = 12345;
  services::runtime_config.network = 1;
  tools::ModulePortTool tool;
  auto response = tool.Execute({});
  REQUIRE_FALSE(response.is_error);
  auto result = nlohmann::json::parse(response.text);
  CHECK(result["port"] == 12345);
  CHECK(result["network_enabled"] == true);

  services::runtime_config.network = 0;
  result = nlohmann::json::parse(tool.Execute({}).text);
  CHECK(result["port"] == 12345);
  CHECK(result["network_enabled"] == false);
}
