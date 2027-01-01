#include "network_status_tool.hpp"

#include <switch.h>

#include <cstdio>
#include <memory>

#include "tool_registry.hpp"
#include "tool_util.hpp"

namespace tools {

static bool kRegistered =
    ToolRegistry::Instance().Register(std::make_unique<NetworkStatusTool>());

std::string NetworkStatusTool::Name() const { return "get_network_status"; }

std::string NetworkStatusTool::Description() const {
  return "Returns wireless enabled state, connection type and status, Wi-Fi "
         "signal bars, and IPv4 address. Unavailable fields are null; errors "
         "contains the corresponding service result codes.";
}

nlohmann::json NetworkStatusTool::InputSchema() const {
  return {{"type", "object"}, {"properties", nlohmann::json::object()}};
}

ToolResult NetworkStatusTool::Execute(const nlohmann::json&) {
  Result rc = nifmInitialize(NifmServiceType_User);
  if (R_FAILED(rc)) return {"nifmInitialize failed: " + FmtRc(rc), true};

  nlohmann::json result = {{"wireless_enabled", nullptr},
                           {"connection_type", nullptr},
                           {"connection_status", nullptr},
                           {"signal_bars", nullptr},
                           {"ip_address", nullptr},
                           {"errors", nlohmann::json::object()}};
  bool wireless_enabled = false;
  rc = nifmIsWirelessCommunicationEnabled(&wireless_enabled);
  if (R_SUCCEEDED(rc)) {
    result["wireless_enabled"] = wireless_enabled;
  } else {
    result["errors"]["wireless_enabled"] = FmtRc(rc);
  }

  NifmInternetConnectionType type{};
  NifmInternetConnectionStatus status{};
  u32 signal_bars = 0;
  rc = nifmGetInternetConnectionStatus(&type, &signal_bars, &status);
  if (R_SUCCEEDED(rc)) {
    if (type == NifmInternetConnectionType_WiFi) {
      result["connection_type"] = "wifi";
      result["signal_bars"] = signal_bars;
    } else if (type == NifmInternetConnectionType_Ethernet) {
      result["connection_type"] = "ethernet";
    } else {
      result["connection_type"] = "unknown";
    }
    if (status == NifmInternetConnectionStatus_Connected) {
      result["connection_status"] = "connected";
    } else if (status >= NifmInternetConnectionStatus_ConnectingUnknown1 &&
               status <= NifmInternetConnectionStatus_ConnectingUnknown4) {
      result["connection_status"] = "connecting";
    } else {
      result["connection_status"] = "unknown";
    }
  } else {
    result["errors"]["connection_status"] = FmtRc(rc);
  }

  u32 ip = 0;
  rc = nifmGetCurrentIpAddress(&ip);
  if (R_SUCCEEDED(rc)) {
    char ip_address[16];
    std::snprintf(ip_address, sizeof(ip_address), "%u.%u.%u.%u",
                  ip & 0xFF, (ip >> 8) & 0xFF, (ip >> 16) & 0xFF,
                  (ip >> 24) & 0xFF);
    result["ip_address"] = ip_address;
  } else {
    result["errors"]["ip_address"] = FmtRc(rc);
  }
  nifmExit();
  return {result.dump(), false};
}

}  // namespace tools
