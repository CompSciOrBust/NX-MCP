#include "mcp_controller.hpp"

#include <exception>
#include <utility>

#include "error_codes.hpp"
#include "mcp_error.hpp"

namespace controllers {

http::Response McpController::Handle(const http::Request& req) {
  if (req.path != "/mcp") return http::Response::NotFound();
  if (req.method == "OPTIONS") return http::Response::NoContent();
  if (req.method != "POST") return http::Response::MethodNotAllowed();
  try {
    auto response = request_handler_.Handle(req.body);
    return response.body ? http::Response::Ok(std::move(*response.body))
                         : http::Response::NoContent();
  } catch (const std::exception&) {
    return http::Response::Ok(mcp::Serialize(
        mcp::BuildError(nullptr, mcp::errors::kInternalError, "Internal error")));
  } catch (...) {
    return http::Response::Ok(
        "{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":"
        "{\"code\":-32603,\"message\":\"Internal error\"}}");
  }
}

}  // namespace controllers
