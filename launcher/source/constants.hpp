#pragma once
#include <cstddef>
#include <switch.h>

#ifdef __SWITCH2__
constexpr char kModuleDir[] = "sdmc:/kaihen/plugins/nx-mcp";
constexpr char kModulePath[] = "sdmc:/kaihen/plugins/nx-mcp/nx-mcp.nso";
constexpr char kBundledModulePath[] = "romfs:/nx-mcp.nso";
constexpr char kBootFlagsDir[] = "sdmc:/kaihen/plugins/nx-mcp/flags";
constexpr char kBootFlagPath[] = "sdmc:/kaihen/plugins/nx-mcp/flags/manual.flag";
#else
constexpr u64    kModuleProgramId = 0x4200000000057331;
constexpr char   kModuleDir[]     = "sdmc:/atmosphere/contents/4200000000057331";
constexpr char   kModulePath[]       = "sdmc:/atmosphere/contents/4200000000057331/exefs.nsp";
constexpr char   kBootFlagsDir[] = "sdmc:/atmosphere/contents/4200000000057331/flags";
constexpr char   kBootFlagPath[] = "sdmc:/atmosphere/contents/4200000000057331/flags/boot2.flag";

// Up to 1.0.0 the module used an ID in the application range, which
// Atmosphere's loader only launches with sigpatches applied to ldr. At boot
// that loses the race against sys-patch, so the module never auto-started.
// Installs at the old location are migrated on launcher start.
constexpr u64    kLegacyProgramId       = 0x0100000000057331;
constexpr char   kLegacyModuleDir[]     = "sdmc:/atmosphere/contents/0100000000057331";
constexpr char   kLegacyNspPath[]       = "sdmc:/atmosphere/contents/0100000000057331/exefs.nsp";
constexpr char   kLegacyBoot2FlagsDir[] = "sdmc:/atmosphere/contents/0100000000057331/flags";
constexpr char   kLegacyBoot2FlagPath[] = "sdmc:/atmosphere/contents/0100000000057331/flags/boot2.flag";

constexpr char kBundledModulePath[] = "romfs:/exefs.nsp";
#endif

constexpr u16    kUploadPort      = 7332;
constexpr size_t kUploadChunk     = 65536;
