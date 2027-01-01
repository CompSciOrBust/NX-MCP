#define CATCH_CONFIG_MAIN
#include <catch2/catch.hpp>

#include <switch.h>
#include "network_status_tool.hpp"

namespace {
Result init_result = 0;
Result wireless_result = 0;
Result status_result = 0;
Result ip_result = 0;
bool wireless = true;
NifmInternetConnectionType connection_type = NifmInternetConnectionType_WiFi;
NifmInternetConnectionStatus connection_status = NifmInternetConnectionStatus_Connected;
int exits = 0;
}
Result nifmInitialize(NifmServiceType) { return init_result; }
void nifmExit() { ++exits; }
Result nifmIsWirelessCommunicationEnabled(bool* out) { *out = wireless; return wireless_result; }
Result nifmGetInternetConnectionStatus(NifmInternetConnectionType* type, u32* bars,
                                       NifmInternetConnectionStatus* status) {
  *type = connection_type; *bars = 3; *status = connection_status; return status_result;
}
Result nifmGetCurrentIpAddress(u32* out) { *out = 0x6401A8C0; return ip_result; }

TEST_CASE("network status reports a connected Wi-Fi interface") {
  tools::NetworkStatusTool tool;
  auto response = tool.Execute({});
  REQUIRE_FALSE(response.is_error);
  auto result = nlohmann::json::parse(response.text);
  CHECK(result["wireless_enabled"] == true);
  CHECK(result["connection_type"] == "wifi");
  CHECK(result["connection_status"] == "connected");
  CHECK(result["signal_bars"] == 3);
  CHECK(result["ip_address"] == "192.168.1.100");
  CHECK(result["errors"].empty());
}

TEST_CASE("network status preserves offline errors and partial results") {
  status_result = 42; ip_result = 43; wireless = false;
  tools::NetworkStatusTool tool;
  auto result = nlohmann::json::parse(tool.Execute({}).text);
  CHECK(result["wireless_enabled"] == false);
  CHECK(result["connection_type"].is_null());
  CHECK(result["connection_status"].is_null());
  CHECK(result["signal_bars"].is_null());
  CHECK(result["ip_address"].is_null());
  CHECK(result["errors"]["connection_status"] == "0x0000002A");
  CHECK(result["errors"]["ip_address"] == "0x0000002B");
  status_result = 0; ip_result = 0; wireless = true;
}

TEST_CASE("Ethernet has no Wi-Fi signal bars") {
  connection_type = NifmInternetConnectionType_Ethernet;
  tools::NetworkStatusTool tool;
  auto result = nlohmann::json::parse(tool.Execute({}).text);
  CHECK(result["connection_type"] == "ethernet");
  CHECK(result["signal_bars"].is_null());
  connection_type = NifmInternetConnectionType_WiFi;
}

TEST_CASE("initialization failure is a tool error") {
  init_result = 1;
  int previous_exits = exits;
  tools::NetworkStatusTool tool;
  CHECK(tool.Execute({}).is_error);
  CHECK(exits == previous_exits);
  init_result = 0;
}
