#pragma once
#include <functional>
#include <optional>
#include <string>
#include <nlohmann/json.hpp>

#include "mcp_service.hpp"

namespace services {

enum class RequestStatus { kOk, kBusy, kCancelled };

struct RequestResult {
  RequestStatus status;
  std::optional<std::string> body;
};

// Transport-independent JSON-RPC validation and dispatch. Notifications have
// no response body.
class McpRequestHandler {
 public:
  RequestResult Handle(const std::string& body,
                       const std::function<bool()>& is_active = {});

 private:
  McpService mcp_service_;

  std::optional<std::string> HandleRequest(const std::string& body);
};

}  // namespace services
