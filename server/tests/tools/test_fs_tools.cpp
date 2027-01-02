#define CATCH_CONFIG_MAIN
#include <catch2/catch.hpp>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

#include "../../services/mcp_service.hpp"
#include "../../tools/fs_tools.hpp"
#include "../../tools/tool_registry.hpp"

namespace {

struct TempDir {
  std::filesystem::path dir;

  TempDir() {
    char tmpl[] = "/tmp/nx_mcp_fs_tools_XXXXXX";
    const char* created = mkdtemp(tmpl);
    REQUIRE(created != nullptr);
    dir = created;
  }

  ~TempDir() {
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
  }

  std::string Write(const std::string& name, const std::string& bytes) const {
    const std::string path = (dir / name).string();
    FILE* f = fopen(path.c_str(), "wb");
    REQUIRE(f != nullptr);
    REQUIRE(fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size());
    fclose(f);
    return path;
  }
};

}  // namespace

TEST_CASE_METHOD(TempDir, "fs_read_file rejects binary/invalid-UTF-8 input without throwing") {
  const std::string bin_path =
      Write("binary.bin", std::string("\x7f" "ELF\0\xff\xfe\x80x", 9));

  tools::FsReadFileTool tool;
  tools::ToolResult result;
  REQUIRE_NOTHROW(result = tool.Execute({{"path", bin_path}}));
  REQUIRE(result.is_error);
  REQUIRE(result.text.find("/fs/download") != std::string::npos);

  services::McpService service;
  nlohmann::json response;
  REQUIRE_NOTHROW(response = service.Dispatch(
      "tools/call",
      {{"name", "fs_read_file"}, {"arguments", {{"path", bin_path}}}},
      1));
  REQUIRE(response["result"]["isError"] == true);
  REQUIRE(response["result"]["content"][0]["text"]
              .get<std::string>()
              .find("/fs/download") != std::string::npos);

  std::string body;
  REQUIRE_NOTHROW(body = response.dump(
      -1, ' ', false, nlohmann::json::error_handler_t::replace));
  nlohmann::json parsed;
  REQUIRE_NOTHROW(parsed = nlohmann::json::parse(body));
  REQUIRE(parsed["result"]["isError"] == true);
}

TEST_CASE_METHOD(TempDir, "fs_read_file returns valid UTF-8 text") {
  const std::string path = Write("text.txt", "hello \xE2\x9C\x93\n");

  tools::FsReadFileTool tool;
  tools::ToolResult result;
  REQUIRE_NOTHROW(result = tool.Execute({{"path", path}}));
  REQUIRE_FALSE(result.is_error);
  REQUIRE(result.text.find("hello") != std::string::npos);
}

TEST_CASE_METHOD(TempDir, "fs_grep replaces invalid or sliced UTF-8 in context without throwing") {
  const std::string path =
      Write("mixed.log", std::string("\xff\xfe\xE2\x9C\x93match\xE2\x9C\x93\x80", 14));

  tools::FsGrepTool tool;
  tools::ToolResult result;
  REQUIRE_NOTHROW(result = tool.Execute(
      {{"path", path}, {"query", "match"}, {"context_chars", 2}}));
  REQUIRE_FALSE(result.is_error);
  const auto matches = nlohmann::json::parse(result.text);
  REQUIRE(matches.is_array());
  REQUIRE(matches.size() == 1);
  REQUIRE(matches[0]["snippet"].get<std::string>().find("match") !=
          std::string::npos);
}
