#pragma once
#include <mutex>

namespace services {

// Serializes MCP requests and file transfers that share service state.
// Recursive because MCP tools can invoke services such as NspInstallService.
inline std::recursive_mutex& RequestMutex() {
  static std::recursive_mutex mutex;
  return mutex;
}

}  // namespace services
