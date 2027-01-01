#pragma once

#include "server_config.hpp"

namespace services {

// Set once at startup, before any request-handling threads are started.
inline mcp::ServerConfig runtime_config;

}  // namespace services
