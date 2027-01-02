#include "mcp_request_handler.hpp"

#include <chrono>
#include <thread>

#include "error_codes.hpp"
#include "mcp_error.hpp"
#include "mcp_versions.hpp"
#include "request_mutex.hpp"

namespace services {

namespace {
constexpr auto kRequestTimeout = std::chrono::seconds(30);
constexpr auto kPollInterval = std::chrono::milliseconds(100);
}  // namespace

RequestResult McpRequestHandler::Handle(
    const std::string& body, const std::function<bool()>& is_active) {
  std::unique_lock<std::recursive_mutex> lock(RequestMutex(), std::defer_lock);
  if (is_active) {
    const auto deadline = std::chrono::steady_clock::now() + kRequestTimeout;
    while (is_active() && !lock.try_lock()) {
      if (std::chrono::steady_clock::now() >= deadline)
        return {RequestStatus::kBusy, std::nullopt};
      std::this_thread::sleep_for(kPollInterval);
    }
    if (!lock.owns_lock() || !is_active())
      return {RequestStatus::kCancelled, std::nullopt};
  } else {
    lock.lock();
  }
  return {RequestStatus::kOk, HandleRequest(body)};
}

std::optional<std::string> McpRequestHandler::HandleRequest(const std::string& body) {
  const auto rpc = nlohmann::json::parse(body, nullptr, false);
  if (rpc.is_discarded() || !rpc.is_object())
    return mcp::Serialize(
        mcp::BuildError(nullptr, mcp::errors::kParseError, "Parse error"));

  if (!rpc.contains("jsonrpc") || rpc["jsonrpc"] != "2.0" ||
      !rpc.contains("method") || !rpc["method"].is_string())
    return mcp::Serialize(mcp::BuildError(nullptr, mcp::errors::kInvalidRequest,
                                          "Invalid Request"));

  if (!rpc.contains("id")) return std::nullopt;

  const auto& id = rpc["id"];
  if (id.is_null() || (!id.is_string() && !id.is_number_integer()))
    return mcp::Serialize(mcp::BuildError(nullptr, mcp::errors::kInvalidRequest,
                                          "Invalid Request"));

  const auto params_it = rpc.find("params");
  const auto empty_params = nlohmann::json::object();
  const auto& params = params_it == rpc.end() ? empty_params : *params_it;
  if (!params.is_object())
    return mcp::Serialize(mcp::BuildError(
        id, mcp::errors::kInvalidParams,
        "Invalid params: params must be an object"));

  const auto meta = params.find("_meta");
  if (meta != params.end() && meta->is_object() &&
      meta->contains("io.modelcontextprotocol/protocolVersion")) {
    const auto& version = (*meta)["io.modelcontextprotocol/protocolVersion"];
    if (!version.is_string())
      return mcp::Serialize(mcp::BuildError(
          id, mcp::errors::kInvalidParams,
          "Invalid params: missing protocolVersion in _meta"));
    if (!meta->contains("io.modelcontextprotocol/clientCapabilities"))
      return mcp::Serialize(mcp::BuildError(
          id, mcp::errors::kInvalidParams,
          "Invalid params: missing clientCapabilities in _meta"));

    const auto& requested = version.get_ref<const std::string&>();
    if (requested != mcp::kVersion)
      return mcp::Serialize(
          mcp::BuildError(id, mcp::errors::kUnsupportedProtocolVersion,
                          "Unsupported protocol version",
                          nlohmann::json{{"supported", mcp::kSupportedVersions},
                                         {"requested", requested}}));
  }

  return mcp::Serialize(
      mcp_service_.Dispatch(rpc["method"].get<std::string>(), params, id));
}

}  // namespace services
