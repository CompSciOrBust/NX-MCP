#pragma once

#include <switch.h>

#include "server_config.hpp"

// Must match mcp::Version in server/mcp_versions.hpp.
struct Version {
  u8 major_;
  u8 minor_;
  u8 patch_;
  u8 pad_;
};

constexpr Version kExpectedVersion = {1, 1, 0, 0};

struct ModuleInfo {
  bool running = false;
  Version version = {};
  bool version_available = false;
  bool config_available = false;
  mcp::ServerConfig config;
};

bool IsOutdated(const ModuleInfo& module);
ModuleInfo QueryModuleInfo();
