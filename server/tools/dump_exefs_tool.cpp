#ifdef __SWITCH2__
#include "dump_exefs_tool.hpp"

#include <switch.h>

#include <charconv>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include <unistd.h>

#include "fs_service.hpp"
#include "kaihen_util.hpp"
#include "tool_registry.hpp"
#include "tool_util.hpp"

namespace tools {
namespace {

constexpr std::string_view kSdPrefix = "sdmc:/";
constexpr char kDefaultDumpRoot[] = "sdmc:/dumps/exefs/";
constexpr size_t kProgramIdDigits = 16;

struct StorageOption {
  const char* name;
  NcmStorageId id;
};

constexpr StorageOption kStorages[] = {
    {"system", NcmStorageId_BuiltInSystem},
    {"nand", NcmStorageId_BuiltInUser},
    {"sd", NcmStorageId_SdCard},
    {"gamecard", NcmStorageId_GameCard},
};

bool ParseProgramId(std::string_view text, u64* program_id) {
  if (text.substr(0, 2) == "0x" || text.substr(0, 2) == "0X") {
    text.remove_prefix(2);
  }
  if (text.empty() || text.size() > kProgramIdDigits) return false;
  const auto result = std::from_chars(text.data(), text.data() + text.size(),
                                      *program_id, 16);
  return result.ec == std::errc{} && result.ptr == text.data() + text.size() &&
         *program_id != 0;
}

std::string FormatProgramId(u64 program_id) {
  char text[kProgramIdDigits + 1];
  std::snprintf(text, sizeof(text), "%016llX",
                static_cast<unsigned long long>(program_id));
  return text;
}

Result OpenCodeFileSystem(u64 program_id, NcmStorageId storage,
                          FsFileSystem* fs, const char** operation) {
  FsCodeInfo info = {};
  Service hen = {};
  *operation = "Open kaiHEN session";
  Result rc = OpenHen(&hen);
  if (R_FAILED(rc)) return rc;

  Handle root = INVALID_HANDLE;
  *operation = "GetLoaderRoot";
  rc = henGetLoaderRoot(&hen, &root);
  serviceClose(&hen);
  if (R_FAILED(rc)) return rc;

  // The root is already bound to Loader. Do not send SetCurrentProcess on
  // this clone, since that would change the identity of the shared object.
  Service loader = {};
  serviceCreate(&loader, root);
  constexpr u8 kProgramAttributes = 1;
  constexpr u32 kOpenCodeFileSystem = 0;
  const struct {
    u8 attributes;
    u8 storage_id;
    u8 reserved[6];
    u64 program_id;
  } input{kProgramAttributes, static_cast<u8>(storage), {}, program_id};
  *operation = "OpenCodeFileSystem";
  rc = serviceDispatchIn(&loader, kOpenCodeFileSystem, input,
      .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_Out},
      .buffers = {{&info, sizeof(info)}},
      .out_num_objects = 1,
      .out_objects = &fs->s);
  serviceClose(&loader);
  return rc;
}

// Only remove files and the directory that this invocation created. A dump
// interrupted by an error never replaces files from a previous dump.
class DumpDirectory {
 public:
  explicit DumpDirectory(const std::string& path) : path_(path) {}
  ~DumpDirectory() {
    if (committed_) return;
    for (const auto& file : files_) std::remove(file.c_str());
    rmdir(path_.c_str());
  }

  void AddFile(const std::string& path) { files_.push_back(path); }
  void Commit() { committed_ = true; }

 private:
  const std::string& path_;
  std::vector<std::string> files_;
  bool committed_ = false;
};

ToolResult DumpFile(FsFileSystem* fs, const std::string& name,
                    const std::string& destination, u64* size_out) {
  FsFile file = {};
  Result rc = fsFsOpenFile(fs, ("/" + name).c_str(), FsOpenMode_Read, &file);
  if (R_FAILED(rc)) return {"Open " + name + " failed: " + FmtRc(rc), true};
  const std::unique_ptr<FsFile, decltype(&fsFileClose)> close_file(&file, fsFileClose);

  s64 size = 0;
  rc = fsFileGetSize(&file, &size);
  if (R_FAILED(rc)) return {"Get size of " + name + " failed: " + FmtRc(rc), true};
  if (size < 0) return {"Invalid file size: " + name, true};

  s64 offset = 0;
  auto& fs_service = services::FsService::Instance();
  const bool written = fs_service.StreamWrite(destination, static_cast<size_t>(size),
      [&](char* buffer, size_t length) -> ssize_t {
        u64 count = 0;
        rc = fsFileRead(&file, offset, buffer, length, FsReadOption_None, &count);
        if (R_FAILED(rc) || count == 0 || count > length) return -1;
        offset += count;
        return static_cast<ssize_t>(count);
      });
  if (R_FAILED(rc)) return {"Read " + name + " failed: " + FmtRc(rc), true};
  if (!written || offset != size || fs_service.FileSize(destination) != size) {
    return {"Incomplete write: " + destination, true};
  }
  *size_out = static_cast<u64>(size);
  return {};
}

ToolResult DumpFiles(FsFileSystem* fs, const std::string& output_dir,
                     const std::string& program_id, const char* storage) {
  FsDir dir = {};
  Result rc = fsFsOpenDirectory(fs, "/", FsDirOpenMode_ReadFiles, &dir);
  if (R_FAILED(rc)) return {"Open ExeFS directory failed: " + FmtRc(rc), true};
  const std::unique_ptr<FsDir, decltype(&fsDirClose)> close_dir(&dir, fsDirClose);

  auto& fs_service = services::FsService::Instance();
  if (!fs_service.CreateDirectory(output_dir, true)) {
    return {"Cannot create output directory (must not already exist): " + output_dir, true};
  }
  DumpDirectory dump(output_dir);
  nlohmann::json files = nlohmann::json::array();
  while (true) {
    FsDirectoryEntry entry = {};
    s64 count = 0;
    rc = fsDirRead(&dir, &count, 1, &entry);
    if (R_FAILED(rc)) return {"Read ExeFS directory failed: " + FmtRc(rc), true};
    if (count == 0) break;
    if (count != 1 || entry.type != FsDirEntryType_File) {
      return {"Unexpected ExeFS directory entry", true};
    }
    const auto* end = static_cast<const char*>(std::memchr(entry.name, 0, sizeof(entry.name)));
    if (!end) return {"Invalid ExeFS filename", true};
    const std::string name(entry.name, static_cast<size_t>(end - entry.name));
    if (name.empty() || name == "." || name == ".." ||
        name.find_first_of("/\\:") != std::string::npos) {
      return {"Invalid ExeFS filename", true};
    }
    const std::string destination = output_dir + "/" + name;
    dump.AddFile(destination);
    u64 size = 0;
    ToolResult result = DumpFile(fs, name, destination, &size);
    if (result.is_error) return result;
    files.push_back({{"name", name}, {"path", destination}, {"size", size}});
  }
  if (files.empty()) return {"ExeFS contains no files", true};
  const std::string manifest = nlohmann::json{
      {"program_id", program_id}, {"storage", storage},
      {"output_dir", output_dir}, {"files", std::move(files)}}.dump(2);
  dump.Commit();
  return {manifest};
}

bool kRegistered =
    ToolRegistry::Instance().Register(std::make_unique<DumpExefsTool>());

}  // namespace

std::string DumpExefsTool::Name() const { return "dump_exefs"; }

std::string DumpExefsTool::Description() const {
  return "Dumps an installed program's loader-visible ExeFS executable files "
         "to a new SD card directory without attaching to the process. Returns "
         "a JSON manifest of file paths and sizes for downloading. See "
         "nxmcp://docs/dump-exefs.";
}

nlohmann::json DumpExefsTool::InputSchema() const {
  return {
    {"type", "object"},
    {"properties", {
      {"program_id", {{"type", "string"},
                      {"description", "Hex program ID, with optional 0x prefix"}}},
      {"storage", {{"type", "string"},
                   {"enum", {"auto", "system", "nand", "sd", "gamecard"}},
                   {"description", "Installed program storage (default: auto)"}}},
      {"output_dir", {{"type", "string"},
                      {"description", "New SD card directory (default: sdmc:/dumps/exefs/<program_id>)"}}}
    }},
    {"required", {"program_id"}}
  };
}

ToolResult DumpExefsTool::Execute(const nlohmann::json& arguments) {
  if (!arguments.contains("program_id") || !arguments["program_id"].is_string()) {
    return {"program_id required (hex string)", true};
  }
  u64 program_id = 0;
  if (!ParseProgramId(arguments["program_id"].get<std::string>(), &program_id)) {
    return {"Invalid program_id: expected a nonzero hexadecimal program ID", true};
  }
  if (arguments.contains("storage") && !arguments["storage"].is_string()) {
    return {"storage must be a string", true};
  }
  if (arguments.contains("output_dir") && !arguments["output_dir"].is_string()) {
    return {"output_dir must be a string", true};
  }

  const std::string storage = arguments.value("storage", std::string("auto"));
  const std::string program = FormatProgramId(program_id);
  std::string output_dir = arguments.value("output_dir", kDefaultDumpRoot + program);
  while (output_dir.size() > kSdPrefix.size() && output_dir.back() == '/') {
    output_dir.pop_back();
  }
  if (output_dir.rfind(kSdPrefix, 0) != 0 || output_dir.size() <= kSdPrefix.size() ||
      output_dir.size() >= FS_MAX_PATH || output_dir.find('\0') != std::string::npos) {
    return {"output_dir must be a non-root SD card path", true};
  }

  bool valid_storage = storage == "auto";
  for (const auto& option : kStorages) {
    if (storage == option.name) valid_storage = true;
  }
  if (!valid_storage) return {"storage must be auto, system, nand, sd, or gamecard", true};

  std::string errors;
  for (const auto& option : kStorages) {
    if (storage != "auto" && storage != option.name) continue;
    FsFileSystem filesystem = {};
    const char* operation = nullptr;
    const Result rc = OpenCodeFileSystem(program_id, option.id, &filesystem, &operation);
    if (R_FAILED(rc)) {
      errors += "\n  " + std::string(option.name) + ": " + operation + " failed: " + FmtRc(rc);
      continue;
    }
    const std::unique_ptr<FsFileSystem, decltype(&fsFsClose)> close_fs(&filesystem, fsFsClose);
    return DumpFiles(&filesystem, output_dir, program, option.name);
  }
  return {"Unable to open ExeFS for " + program + errors, true};
}

}  // namespace tools
#endif  // __SWITCH2__
