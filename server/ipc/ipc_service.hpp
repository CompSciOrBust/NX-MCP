#pragma once

#include "server_config.hpp"

#ifdef __SWITCH2__
#include <kaihen/plugin.h>
#endif

namespace ipc {

#ifdef __SWITCH2__
Result StartIpcService(PluginService* service, Handle control,
                       const mcp::ServerConfig& config);
#else
void StartIpcThread(const mcp::ServerConfig& config);
#endif

}  // namespace ipc
