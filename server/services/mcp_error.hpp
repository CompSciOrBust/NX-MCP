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

inline std::string Serialize(const nlohmann::json& json) {
  return json.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

}  // namespace mcp
