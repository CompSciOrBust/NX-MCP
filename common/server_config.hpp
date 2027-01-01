#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>

namespace mcp {

inline constexpr uint32_t kConfigVersion = 1;
inline constexpr uint32_t kGetConfigCommand = 1;
inline constexpr uint16_t kDefaultPort = 57331;
inline constexpr uint16_t kMaxPort = std::numeric_limits<uint16_t>::max();

constexpr bool IsValidPort(uint64_t port) {
  return port > 0 && port <= kMaxPort;
}

// Fixed-size IPC response shared by the server and launcher.
struct ServerConfig {
  uint32_t version = kConfigVersion;
  uint8_t network = 1;
  uint8_t usb = 1;
  uint16_t port = kDefaultPort;
};

static_assert(sizeof(ServerConfig) == 8);
static_assert(offsetof(ServerConfig, port) == 6);

// Loads the configuration, creating defaults or correcting invalid values.
ServerConfig LoadConfig();

// Saves a complete configuration, preserving the previous file on failure.
bool SaveConfig(const ServerConfig& config);

}  // namespace mcp
