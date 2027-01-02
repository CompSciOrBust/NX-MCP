#pragma once

#include <array>
#include <cstdint>

namespace mcp {

inline constexpr const char* kVersion = "2026-07-28";
inline constexpr std::array kLegacyVersions{"2025-11-25", "2025-06-18"};
inline constexpr auto kSupportedVersions = [] {
  std::array<const char*, 1 + kLegacyVersions.size()> versions{};
  auto entry = versions.begin();
  *entry++ = kVersion;
  for (const auto version : kLegacyVersions) {
    *entry++ = version;
  }
  return versions;
}();
inline constexpr const char* kServerName = "NX-MCP";

struct Version {
  uint8_t major_;
  uint8_t minor_;
  uint8_t patch_;
  uint8_t pad_;
};

inline constexpr Version kServerVersionInfo = {1, 1, 0, 0};

namespace detail {

struct VersionStr {
  char buf[12]{};
  constexpr VersionStr(uint8_t a, uint8_t b, uint8_t c) {
    int i = 0;
    auto write = [&](uint8_t n) {
      if (n >= 100) buf[i++] = char('0' + n / 100);
      if (n >= 10)  buf[i++] = char('0' + (n / 10) % 10);
      buf[i++] = char('0' + n % 10);
    };
    write(a); buf[i++] = '.';
    write(b); buf[i++] = '.';
    write(c);
  }
};

inline constexpr VersionStr kVersionStr{
  kServerVersionInfo.major_,
  kServerVersionInfo.minor_,
  kServerVersionInfo.patch_
};

}  // namespace detail

inline constexpr const char* kServerVersion = detail::kVersionStr.buf;

inline constexpr const char* kInstructions =
#ifdef __SWITCH2__
    "You are connected to a Nintendo Switch 2 running Horizon OS via the NX-MCP kaiHEN plugin.\n"
    "HTTP and USB transports are available; individual MCP tools are pending Switch 2 validation.\n"
    "\n"
    "Filesystem — use the sdmc:/ prefix for all FS tool paths:\n"
    "  sdmc:/                            SD card root\n"
    "  sdmc:/kaihen/plugins/             kaiHEN native plugins\n"
    "  sdmc:/kaihen/contents/            kaiHEN LayeredFS patches\n"
    "  sdmc:/kaihen/config/              kaiHEN configuration\n"
    "  sdmc:/switch/                     homebrew NRO applications\n"
    "\n"
#else
    "You are connected to a Nintendo Switch running Horizon OS via the NX-MCP sysmodule "
    "(title ID 0x4200000000057331), loaded by Atmosphère custom firmware.\n"
    "\n"
    "Filesystem — use the sdmc:/ prefix for all FS tool paths:\n"
    "  sdmc:/                            SD card root\n"
    "  sdmc:/atmosphere/crash_reports/   crash logs\n"
    "  sdmc:/atmosphere/contents/        sysmodule NSPs and LayeredFS patches\n"
    "  sdmc:/atmosphere/config/          Atmosphère config\n"
    "  sdmc:/switch/                     homebrew NRO applications\n"
    "\n"
    "Homebrew: to boot into hbmenu, press A to launch a game then immediately press and "
    "hold R throughout the entire launch sequence. Always use hid_sequence for this.\n"
#endif
    "\n"
    "Module health: curl http://<ip>:<port>/ping (default port 57331) — a live module returns \"pong\".\n"
    "\n"
    "Detailed documentation is available as MCP resources — fetch them as needed:\n"
#ifdef __SWITCH2__
    "  nxmcp://docs/file-transfer       HTTP endpoints for download and upload\n"
#else
    "  nxmcp://docs/file-transfer       HTTP endpoints for download, upload, and NSP install\n"
    "  nxmcp://docs/nsp-install         Streaming NSP installer details and error codes\n"
#endif
    "  nxmcp://docs/save-data           Rules for mounting and editing game save data\n"
#ifdef __SWITCH2__
    "  nxmcp://docs/sysmodule-install   kaiHEN native plugin layout\n";
#else
    "  nxmcp://docs/process-model       Horizon OS process pools, program IDs, pm_ tools\n"
    "  nxmcp://docs/sysmodule-install   Atmosphère sysmodule and Tesla overlay layout\n";
#endif

}  // namespace mcp
