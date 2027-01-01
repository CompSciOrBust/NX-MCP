#pragma once
#include <map>
#include <string>

#include "error_codes.hpp"

namespace http {

struct Request {
  std::string method;
  std::string path;
  std::string query_string;
  std::map<std::string, std::string> headers;
  std::string body;
  int fd = -1;

  std::string header(const std::string& name) const {
    auto it = headers.find(name);
    return it != headers.end() ? it->second : "";
  }
};

struct Response {
  int status = 200;
  std::string content_type;
  std::string body;

  static Response Ok(std::string body, std::string ct = "application/json") {
    return {200, std::move(ct), std::move(body)};
  }
  static Response NoContent()        { return {204, {}, {}}; }
  static Response NotFound() {
    return {errors::kNotFound, "text/plain", "Not Found"};
  }
  static Response MethodNotAllowed() {
    return {errors::kMethodNotAllowed, "text/plain", "Method Not Allowed"};
  }
  static Response BadRequest(std::string msg = "Bad Request") {
    return {errors::kBadRequest, "text/plain", std::move(msg)};
  }
  static Response InternalError() {
    return {errors::kInternalServerError, "application/json",
            "{\"error\":\"internal server error\"}"};
  }
  // status=0 signals the connection was handled directly (no SendResponse needed)
  static Response Raw() { return {0, {}, {}}; }
};

}  // namespace http
