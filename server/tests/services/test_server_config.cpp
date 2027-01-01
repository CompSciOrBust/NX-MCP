#define CATCH_CONFIG_MAIN
#include <catch2/catch.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <nlohmann/json.hpp>
#include <unistd.h>

#include "server_config.hpp"

namespace {

constexpr char kConfigPath[] = "sdmc:/config/nx-mcp.json";
constexpr char kBackupPath[] = "sdmc:/config/nx-mcp.json.rollback";
constexpr char kTempPath[] = "sdmc:/config/nx-mcp.json.tmp";

class TempSdCard {
 public:
  TempSdCard() : original_dir_(std::filesystem::current_path()) {
    char dir[] = "/tmp/nx-mcp-config-XXXXXX";
    const char* created = mkdtemp(dir);
    REQUIRE(created != nullptr);
    root_ = created;
    std::filesystem::current_path(root_);
    std::filesystem::create_directory("sdmc:");
  }

  ~TempSdCard() {
    std::filesystem::current_path(original_dir_);
    std::filesystem::remove_all(root_);
  }

 private:
  std::filesystem::path original_dir_;
  std::filesystem::path root_;
};

}  // namespace

TEST_CASE_METHOD(TempSdCard, "Config creates defaults on first load") {
  const auto config = mcp::LoadConfig();
  REQUIRE(config.version == mcp::kConfigVersion);
  REQUIRE(config.network == 1);
  REQUIRE(config.usb == 1);
  REQUIRE(config.port == mcp::kDefaultPort);
  REQUIRE(std::filesystem::exists(kConfigPath));
}

TEST_CASE_METHOD(TempSdCard, "Config saves and reloads all transport combinations") {
  mcp::LoadConfig();

  for (uint8_t network : {0, 1}) {
    for (uint8_t usb : {0, 1}) {
      mcp::ServerConfig config;
      config.network = network;
      config.usb = usb;

      REQUIRE(mcp::SaveConfig(config));
      auto loaded = mcp::LoadConfig();
      REQUIRE(loaded.version == mcp::kConfigVersion);
      REQUIRE(loaded.network == network);
      REQUIRE(loaded.usb == usb);
      REQUIRE_FALSE(std::filesystem::exists(kTempPath));
      REQUIRE_FALSE(std::filesystem::exists(kBackupPath));
    }
  }
}

TEST_CASE_METHOD(TempSdCard, "Config can recover the backup after interruption") {
  mcp::ServerConfig config;
  config.usb = 0;
  REQUIRE(mcp::SaveConfig(config));
  std::filesystem::rename(kConfigPath, kBackupPath);
  std::ofstream(kTempPath) << "{ incomplete";

  auto recovered = mcp::LoadConfig();
  REQUIRE(recovered.network == 1);
  REQUIRE(recovered.usb == 0);

  recovered.network = 0;
  REQUIRE(mcp::SaveConfig(recovered));
  auto loaded = mcp::LoadConfig();
  REQUIRE(loaded.network == 0);
  REQUIRE(loaded.usb == 0);
  REQUIRE_FALSE(std::filesystem::exists(kBackupPath));
  REQUIRE_FALSE(std::filesystem::exists(kTempPath));
}

TEST_CASE_METHOD(TempSdCard, "Config keeps existing settings if saving fails") {
  mcp::ServerConfig config;
  config.usb = 0;
  REQUIRE(mcp::SaveConfig(config));
  std::filesystem::create_directory(kTempPath);
  config.usb = 1;

  REQUIRE_FALSE(mcp::SaveConfig(config));
  REQUIRE(mcp::LoadConfig().usb == 0);
}

TEST_CASE_METHOD(TempSdCard, "Config saves valid listen ports") {
  for (uint16_t port : {1, 7332, 57331, 65535}) {
    mcp::ServerConfig config;
    config.port = port;
    REQUIRE(mcp::SaveConfig(config));
    REQUIRE(mcp::LoadConfig().port == port);
  }
}

TEST_CASE_METHOD(TempSdCard, "Config corrects invalid ports and preserves valid fields") {
  mcp::LoadConfig();
  const auto invalid = GENERATE(
      nlohmann::json(0), nlohmann::json(-1), nlohmann::json(65536),
      nlohmann::json(UINT64_MAX), nlohmann::json(57331.0),
      nlohmann::json("57331"), nlohmann::json(true), nlohmann::json(nullptr));

  std::ofstream(kConfigPath) << nlohmann::json{
      {"version", 1}, {"network", false}, {"usb", true}, {"port", invalid}};

  auto config = mcp::LoadConfig();
  REQUIRE(config.network == 0);
  REQUIRE(config.usb == 1);
  REQUIRE(config.port == mcp::kDefaultPort);

  nlohmann::json saved;
  std::ifstream(kConfigPath) >> saved;
  REQUIRE(saved["network"] == false);
  REQUIRE(saved["usb"] == true);
  REQUIRE(saved["port"] == mcp::kDefaultPort);
}

TEST_CASE_METHOD(TempSdCard, "Config corrects missing and mistyped fields separately") {
  mcp::LoadConfig();
  std::ofstream(kConfigPath) << R"({"version":99,"network":false,"usb":"off"})";

  const auto config = mcp::LoadConfig();
  REQUIRE(config.version == mcp::kConfigVersion);
  REQUIRE(config.network == 0);
  REQUIRE(config.usb == 1);
  REQUIRE(config.port == mcp::kDefaultPort);

  nlohmann::json saved;
  std::ifstream(kConfigPath) >> saved;
  REQUIRE(saved["version"] == mcp::kConfigVersion);
  REQUIRE(saved["network"] == false);
  REQUIRE(saved["usb"] == true);
  REQUIRE(saved["port"] == mcp::kDefaultPort);
}

TEST_CASE_METHOD(TempSdCard, "Config replaces malformed JSON with defaults") {
  mcp::LoadConfig();
  std::ofstream(kConfigPath) << "{ malformed";

  const auto config = mcp::LoadConfig();
  REQUIRE(config.network == 1);
  REQUIRE(config.usb == 1);
  REQUIRE(config.port == mcp::kDefaultPort);

  nlohmann::json saved;
  std::ifstream(kConfigPath) >> saved;
  REQUIRE(saved["version"] == mcp::kConfigVersion);
  REQUIRE(saved["network"] == true);
  REQUIRE(saved["usb"] == true);
  REQUIRE(saved["port"] == mcp::kDefaultPort);
}

TEST_CASE_METHOD(TempSdCard, "Config refuses to save a zero port") {
  mcp::ServerConfig config;
  config.port = 4242;
  REQUIRE(mcp::SaveConfig(config));
  config.port = 0;
  REQUIRE_FALSE(mcp::SaveConfig(config));
  REQUIRE(mcp::LoadConfig().port == 4242);
}
