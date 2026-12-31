#pragma once
#include <string>
#include "controller.hpp"
#include "mcp_request_handler.hpp"

namespace controllers {

class McpController : public IController {
 public:
  std::string Path() const override { return "/mcp"; }
  http::Response Handle(const http::Request& req) override;

 private:
  services::McpRequestHandler request_handler_;
};

}  // namespace controllers
