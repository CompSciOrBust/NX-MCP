#include "time_tools.hpp"
#include "tool_registry.hpp"
#include "tool_util.hpp"
#include <switch.h>
#include <cstring>
#include <ctime>

extern TimeServiceType __nx_time_service_type;

namespace tools {

static bool kTimeGetRegistered =
    ToolRegistry::Instance().Register(std::make_unique<TimeGetTool>());
static bool kTimeSetRegistered =
    ToolRegistry::Instance().Register(std::make_unique<TimeSetTool>());

namespace {

bool ParseClockType(const nlohmann::json& arguments, TimeType* out, std::string* err) {
  *out = TimeType_UserSystemClock;
  if (!arguments.contains("clock") || arguments["clock"].is_null()) return true;
  if (!arguments["clock"].is_string()) {
    *err = "clock must be a string (\"user\", \"network\", or \"local\")";
    return false;
  }
  const std::string c = arguments["clock"].get<std::string>();
  if (c == "user")         *out = TimeType_UserSystemClock;
  else if (c == "network") *out = TimeType_NetworkSystemClock;
  else if (c == "local")   *out = TimeType_LocalSystemClock;
  else {
    *err = "clock must be \"user\", \"network\", or \"local\"";
    return false;
  }
  return true;
}

}  // namespace

// ── time_get ─────────────────────────────────────────────────────────────────

std::string TimeGetTool::Name() const { return "time_get"; }

std::string TimeGetTool::Description() const {
  return "Gets the console's current system clock (POSIX timestamp + UTC) and timezone.";
}

nlohmann::json TimeGetTool::InputSchema() const {
  return {
    {"type", "object"},
    {"properties", {
      {"clock", {
        {"type", "string"},
        {"enum", {"user", "network", "local"}},
        {"description", "Clock to query: \"user\" (default), \"network\", or \"local\""}
      }}
    }}
  };
}

ToolResult TimeGetTool::Execute(const nlohmann::json& arguments) {
  TimeType clock_type;
  std::string err;
  if (!ParseClockType(arguments, &clock_type, &err))
    return {err, true};
  if (!arguments.contains("clock") || arguments["clock"].is_null())
    clock_type = TimeType_LocalSystemClock;

  __nx_time_service_type = TimeServiceType_Menu;
  Result rc = timeInitialize();
  if (R_FAILED(rc))
    return {"timeInitialize failed: " + FmtRc(rc), true};

  u64 ts = 0;
  rc = timeGetCurrentTime(clock_type, &ts);
  if (R_FAILED(rc)) {
    timeExit();
    return {"timeGetCurrentTime failed: " + FmtRc(rc), true};
  }

  TimeLocationName loc{};
  Result loc_rc = timeGetDeviceLocationName(&loc);
  timeExit();

  time_t t = static_cast<time_t>(ts);
  struct tm tm_utc{};
  gmtime_r(&t, &tm_utc);
  char iso_buf[32];
  strftime(iso_buf, sizeof(iso_buf), "%Y-%m-%dT%H:%M:%SZ", &tm_utc);

  nlohmann::json res = {
    {"timestamp", ts},
    {"utc", iso_buf},
    {"timezone", R_SUCCEEDED(loc_rc) ? std::string(loc.name) : ""}
  };
  return {res.dump(2), false};
}

// ── time_set ─────────────────────────────────────────────────────────────────

std::string TimeSetTool::Name() const { return "time_set"; }

std::string TimeSetTool::Description() const {
  return "Sets the console's system clock (POSIX timestamp) and/or timezone.";
}

nlohmann::json TimeSetTool::InputSchema() const {
  return {
    {"type", "object"},
    {"properties", {
      {"timestamp", {
        {"type", "integer"},
        {"description", "Unix/POSIX timestamp in seconds"}
      }},
      {"timezone", {
        {"type", "string"},
        {"description", "IANA timezone name, e.g. \"America/New_York\" or \"UTC\""}
      }},
      {"clock", {
        {"type", "string"},
        {"enum", {"user", "network", "local"}},
        {"description", "Clock to set: \"local\" (default), \"user\", or \"network\""}
      }}
    }}
  };
}

ToolResult TimeSetTool::Execute(const nlohmann::json& arguments) {
  const bool has_ts = arguments.contains("timestamp") && !arguments["timestamp"].is_null();
  const bool has_tz = arguments.contains("timezone") && !arguments["timezone"].is_null();
  if (!has_ts && !has_tz)
    return {"at least one of timestamp or timezone is required", true};

  if (has_ts && !arguments["timestamp"].is_number_integer())
    return {"timestamp must be an integer", true};
  if (has_tz && !arguments["timezone"].is_string())
    return {"timezone must be a string", true};

  TimeType clock_type;
  std::string err;
  if (!ParseClockType(arguments, &clock_type, &err))
    return {err, true};
  if (!arguments.contains("clock") || arguments["clock"].is_null())
    clock_type = TimeType_LocalSystemClock;

  __nx_time_service_type = TimeServiceType_Menu;
  Result rc = timeInitialize();
  if (R_FAILED(rc))
    return {"timeInitialize failed: " + FmtRc(rc), true};

  if (has_ts) {
    const u64 ts = arguments["timestamp"].get<u64>();
    rc = timeSetCurrentTime(clock_type, ts);
    if (R_FAILED(rc)) {
      timeExit();
      return {"timeSetCurrentTime failed: " + FmtRc(rc), true};
    }
  }

  if (has_tz) {
    const std::string tz = arguments["timezone"].get<std::string>();
    if (tz.empty() || tz.size() >= sizeof(TimeLocationName)) {
      timeExit();
      return {"invalid timezone length", true};
    }
    TimeLocationName loc{};
    std::memcpy(loc.name, tz.c_str(), tz.size() + 1);
    rc = timeSetDeviceLocationName(&loc);
    if (R_FAILED(rc)) {
      timeExit();
      return {"timeSetDeviceLocationName failed: " + FmtRc(rc), true};
    }
  }

  timeExit();
  return {"Updated console time/timezone", false};
}

}  // namespace tools
