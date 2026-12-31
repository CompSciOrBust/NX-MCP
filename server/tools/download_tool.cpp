#include "download_tool.hpp"
#include "tool_registry.hpp"
#include "../services/fs_service.hpp"
#include <curl/curl.h>
#include <cstdio>

namespace tools {

static bool kDownloadRegistered =
    ToolRegistry::Instance().Register(std::make_unique<DownloadTool>());

namespace {

constexpr long kConnectTimeoutSec = 15L;
constexpr long kLowSpeedLimitBytes = 1L;
constexpr long kLowSpeedTimeSec = 30L;
constexpr long kMaxRedirects = 10L;

struct WriteContext {
  FILE* fp = nullptr;
  size_t bytes_written = 0;
  bool write_error = false;
};

size_t WriteCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
  auto* ctx = static_cast<WriteContext*>(userdata);
  const size_t total = size * nmemb;
  if (total == 0) return 0;
  const size_t written = fwrite(ptr, 1, total, ctx->fp);
  if (written != total) {
    ctx->write_error = true;
    return 0;
  }
  ctx->bytes_written += written;
  return written;
}

}  // namespace

std::string DownloadTool::Name() const { return "download_file"; }

std::string DownloadTool::Description() const {
  return "Downloads a file from an HTTP/HTTPS URL to the device's filesystem. "
         "Supports optional custom HTTP request headers.";
}

nlohmann::json DownloadTool::InputSchema() const {
  return {
    {"type", "object"},
    {"properties", {
      {"url", {
        {"type", "string"},
        {"description", "HTTP or HTTPS URL to download from"}
      }},
      {"path", {
        {"type", "string"},
        {"description", "Destination file path on the device, e.g. \"sdmc:/downloads/file.zip\""}
      }},
      {"headers", {
        {"type", "object"},
        {"additionalProperties", {{"type", "string"}}},
        {"description", "Optional map of custom HTTP headers, e.g. {\"Authorization\": \"Bearer ...\"}"}
      }}
    }},
    {"required", {"url", "path"}}
  };
}

ToolResult DownloadTool::Execute(const nlohmann::json& arguments) {
  if (!arguments.contains("url") || !arguments["url"].is_string())
    return {"url required (string)", true};
  if (!arguments.contains("path") || !arguments["path"].is_string())
    return {"path required (string)", true};

  const std::string url = arguments["url"].get<std::string>();
  const std::string path = arguments["path"].get<std::string>();
  if (url.empty()) return {"url must not be empty", true};
  if (path.empty()) return {"path must not be empty", true};

  struct curl_slist* header_list = nullptr;
  if (arguments.contains("headers") && !arguments["headers"].is_null()) {
    if (!arguments["headers"].is_object())
      return {"headers must be an object mapping header names to string values", true};
    for (auto it = arguments["headers"].begin(); it != arguments["headers"].end(); ++it) {
      if (!it.value().is_string()) {
        curl_slist_free_all(header_list);
        return {"header value for \"" + it.key() + "\" must be a string", true};
      }
      const std::string line = it.key() + ": " + it.value().get<std::string>();
      header_list = curl_slist_append(header_list, line.c_str());
    }
  }

  services::FsService::Instance().EnsureParentDirectory(path);

  FILE* fp = fopen(path.c_str(), "wb");
  if (!fp) {
    curl_slist_free_all(header_list);
    return {"cannot open destination file for writing: " + path, true};
  }

  CURL* curl = curl_easy_init();
  if (!curl) {
    fclose(fp);
    remove(path.c_str());
    curl_slist_free_all(header_list);
    return {"curl_easy_init failed", true};
  }

  WriteContext ctx{fp, 0, false};
  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
  curl_easy_setopt(curl, CURLOPT_MAXREDIRS, kMaxRedirects);
  curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, kConnectTimeoutSec);
  curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, kLowSpeedLimitBytes);
  curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, kLowSpeedTimeSec);
  curl_easy_setopt(curl, CURLOPT_USERAGENT, "NX-MCP/1.0");
  curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
  curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
  curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &ctx);
  if (header_list)
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, header_list);

  const CURLcode res = curl_easy_perform(curl);
  long http_code = 0;
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);

  curl_easy_cleanup(curl);
  curl_slist_free_all(header_list);
  fclose(fp);

  if (res != CURLE_OK || ctx.write_error) {
    remove(path.c_str());
    if (ctx.write_error)
      return {"disk write error while saving " + path, true};
    char err_buf[256];
    if (res == CURLE_HTTP_RETURNED_ERROR) {
      snprintf(err_buf, sizeof(err_buf), "HTTP error %ld downloading %s",
               http_code, url.c_str());
    } else {
      snprintf(err_buf, sizeof(err_buf), "curl error (%d): %s",
               static_cast<int>(res), curl_easy_strerror(res));
    }
    return {err_buf, true};
  }

  char ok_buf[256];
  snprintf(ok_buf, sizeof(ok_buf), "Downloaded %zu bytes to %s (HTTP %ld)",
           ctx.bytes_written, path.c_str(), http_code);
  return {ok_buf, false};
}

}  // namespace tools
