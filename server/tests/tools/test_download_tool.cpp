#define CATCH_CONFIG_MAIN
#include "catch2/catch.hpp"
#include "download_tool.hpp"
#include "tool_registry.hpp"
#include <cstdio>
#include <fstream>
#include <string>

namespace {

struct RegistryFixture {
  RegistryFixture() { tools::ToolRegistry::Instance().Clear(); }
  ~RegistryFixture() { tools::ToolRegistry::Instance().Clear(); }
};

std::string ReadAll(const std::string& path) {
  std::ifstream ifs(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(ifs)),
                     std::istreambuf_iterator<char>());
}

}  // namespace

TEST_CASE_METHOD(RegistryFixture, "DownloadTool metadata and schema", "[download_tool]") {
  tools::DownloadTool tool;
  REQUIRE(tool.Name() == "download_file");
  REQUIRE_FALSE(tool.Description().empty());

  auto schema = tool.InputSchema();
  REQUIRE(schema["type"] == "object");
  REQUIRE(schema["required"].size() == 2);
  REQUIRE(schema["properties"].contains("url"));
  REQUIRE(schema["properties"].contains("path"));
  REQUIRE(schema["properties"].contains("headers"));
}

TEST_CASE_METHOD(RegistryFixture, "DownloadTool argument validation", "[download_tool]") {
  tools::DownloadTool tool;

  SECTION("missing url") {
    auto res = tool.Execute({{"path", "/tmp/out.bin"}});
    REQUIRE(res.is_error);
  }

  SECTION("empty url") {
    auto res = tool.Execute({{"url", ""}, {"path", "/tmp/out.bin"}});
    REQUIRE(res.is_error);
  }

  SECTION("missing path") {
    auto res = tool.Execute({{"url", "https://example.com/a"}});
    REQUIRE(res.is_error);
  }

  SECTION("empty path") {
    auto res = tool.Execute({{"url", "https://example.com/a"}, {"path", ""}});
    REQUIRE(res.is_error);
  }

  SECTION("headers not an object") {
    auto res = tool.Execute({
        {"url", "https://example.com/a"},
        {"path", "/tmp/out.bin"},
        {"headers", "bad"}});
    REQUIRE(res.is_error);
  }

  SECTION("header value not a string") {
    auto res = tool.Execute({
        {"url", "https://example.com/a"},
        {"path", "/tmp/out.bin"},
        {"headers", {{"X-Num", 123}}}});
    REQUIRE(res.is_error);
  }
}

TEST_CASE_METHOD(RegistryFixture, "DownloadTool downloads file:// URL", "[download_tool]") {
  const std::string src_path = "/tmp/nx_mcp_test_src.txt";
  const std::string dst_path = "/tmp/nx_mcp_test_dst.txt";
  const std::string payload = "hello from nx-mcp download_file test\n";

  {
    std::ofstream ofs(src_path, std::ios::binary);
    ofs << payload;
  }
  std::remove(dst_path.c_str());

  tools::DownloadTool tool;
  auto res = tool.Execute({
      {"url", "file://" + src_path},
      {"path", dst_path},
      {"headers", {{"X-Test", "1"}}}});

  REQUIRE_FALSE(res.is_error);
  REQUIRE(ReadAll(dst_path) == payload);

  std::remove(src_path.c_str());
  std::remove(dst_path.c_str());
}
