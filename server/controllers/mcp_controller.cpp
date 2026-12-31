#include "mcp_controller.hpp"

namespace controllers {

http::Response McpController::Handle(const http::Request& req) {
  if (req.path != "/mcp") return http::Response::NotFound();
  if (req.method == "OPTIONS") return http::Response::NoContent();
  if (req.method != "POST") return http::Response::MethodNotAllowed();
  auto response = request_handler_.Handle(req.body);
  return response.body ? http::Response::Ok(std::move(*response.body))
                  : http::Response::NoContent();
}

}  // namespace controllers
