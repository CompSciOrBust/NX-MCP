#pragma once
#include <cstddef>
#include <cstdint>

using u32 = uint32_t;
using Result = uint32_t;
inline bool R_SUCCEEDED(Result rc) { return rc == 0; }
inline bool R_FAILED(Result rc) { return rc != 0; }

struct FsFileSystem { int dummy; };
inline Result fsInitialize() { return 0; }
inline void fsExit() {}
inline Result fsOpenSdCardFileSystem(FsFileSystem*) { return 0; }
inline void fsFsClose(FsFileSystem*) {}
inline Result fsFsDeleteFile(FsFileSystem*, const char*) { return 0; }
inline Result fsFsDeleteDirectoryRecursively(FsFileSystem*, const char*) { return 0; }
inline u32 crc32CalculateWithSeed(u32 seed, const uint8_t*, size_t) { return seed; }

constexpr uint8_t NcmStorageId_None         = 0;
constexpr uint8_t NcmStorageId_Host         = 1;
constexpr uint8_t NcmStorageId_GameCard      = 2;
constexpr uint8_t NcmStorageId_BuiltInSystem = 3;
constexpr uint8_t NcmStorageId_BuiltInUser   = 4;
constexpr uint8_t NcmStorageId_SdCard        = 5;
constexpr uint8_t NcmStorageId_Any           = 6;
