#pragma once
#include <optional>
#include <string>
#include <nlohmann/json.hpp>

namespace mcp {

inline nlohmann::json BuildError(const nlohmann::json& id, int code,
                                const std::string& message,
                                std::optional<nlohmann::json> data = std::nullopt) {
  nlohmann::json error = {{"code", code}, {"message", message}};
  if (data) error["data"] = *data;
  return {{"jsonrpc", "2.0"}, {"id", id}, {"error", error}};
}

}  // namespace mcp
