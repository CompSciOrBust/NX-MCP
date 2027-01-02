#include "fs_tools.hpp"
#include "tool_registry.hpp"
#include "tool_util.hpp"
#include "utf8.hpp"
#include "../services/fs_service.hpp"
#include <switch.h>
#include <cstdio>
#include <sys/stat.h>
#include <string>
#include <vector>
#include <minizip/zip.h>
#include <minizip/unzip.h>

namespace tools {

static bool kListDirRegistered =
    ToolRegistry::Instance().Register(std::make_unique<FsListDirTool>());
static bool kReadFileRegistered =
    ToolRegistry::Instance().Register(std::make_unique<FsReadFileTool>());
static bool kWriteFileRegistered =
    ToolRegistry::Instance().Register(std::make_unique<FsWriteFileTool>());
static bool kDeleteRegistered =
    ToolRegistry::Instance().Register(std::make_unique<FsDeleteTool>());
static bool kMkdirRegistered =
    ToolRegistry::Instance().Register(std::make_unique<FsMkdirTool>());
static bool kRenameRegistered =
    ToolRegistry::Instance().Register(std::make_unique<FsRenameTool>());
static bool kCrc32Registered =
    ToolRegistry::Instance().Register(std::make_unique<FsCrc32Tool>());
static bool kZipRegistered =
    ToolRegistry::Instance().Register(std::make_unique<FsZipTool>());
static bool kUnzipRegistered =
    ToolRegistry::Instance().Register(std::make_unique<FsUnzipTool>());

// ---- FsListDirTool ---------------------------------------------------------

std::string FsListDirTool::Name() const { return "fs_list_dir"; }

std::string FsListDirTool::Description() const {
  return "Lists entries in a directory on the SD card. Each entry is prefixed with [DIR] or [FILE] and files show their size in bytes.";
}

nlohmann::json FsListDirTool::InputSchema() const {
  return {
    {"type", "object"},
    {"properties", {
      {"path", {{"type","string"},{"description","Directory path, e.g. \"sdmc:/\" or \"sdmc:/switch\""}}}
    }},
    {"required", {"path"}}
  };
}

ToolResult FsListDirTool::Execute(const nlohmann::json& arguments) {
  if (!arguments.contains("path") || !arguments["path"].is_string())
    return {"path required (string, e.g. \"sdmc:/\")", true};

  const std::string path = arguments["path"].get<std::string>();

  std::vector<services::DirEntry> entries;
  if (!services::FsService::Instance().ListDir(path, &entries))
    return {"cannot open directory: " + path, true};

  std::string out;
  char line[512];
  for (const auto& e : entries) {
    if (e.is_dir)
      snprintf(line, sizeof(line), "[DIR]  %s\n", e.name.c_str());
    else
      snprintf(line, sizeof(line), "[FILE] %s  (%lld bytes)\n",
               e.name.c_str(), (long long)e.size);
    out += line;
  }

  if (out.empty()) out = "(empty directory)";
  return {out, false};
}

// ---- FsReadFileTool --------------------------------------------------------

std::string FsReadFileTool::Name() const { return "fs_read_file"; }

std::string FsReadFileTool::Description() const {
  return "Reads UTF-8 text content from a file on the SD card. Capped at 64 KB per call. "
         "Binary files are rejected; use GET /fs/download?path=<path> instead.";
}

nlohmann::json FsReadFileTool::InputSchema() const {
  return {
    {"type", "object"},
    {"properties", {
      {"path",   {{"type","string"},  {"description","File path, e.g. \"sdmc:/atmosphere/config/system_settings.ini\""}}},
      {"offset", {{"type","integer"}, {"description","Byte offset to start reading from (default: 0)"}}},
      {"length", {{"type","integer"}, {"description","Number of bytes to read (default: 4096, max: 65536)"}}}
    }},
    {"required", {"path"}}
  };
}

ToolResult FsReadFileTool::Execute(const nlohmann::json& arguments) {
  if (!arguments.contains("path") || !arguments["path"].is_string())
    return {"path required (string)", true};

  const std::string path = arguments["path"].get<std::string>();

  int64_t offset = 0;
  if (arguments.contains("offset") && arguments["offset"].is_number())
    offset = arguments["offset"].get<int64_t>();

  int64_t length = 4096;
  if (arguments.contains("length") && arguments["length"].is_number())
    length = arguments["length"].get<int64_t>();

  std::string buf;
  if (!services::FsService::Instance().ReadFile(path, offset, length, &buf))
    return {"cannot open file: " + path, true};

  if (!utf8::IsText(buf))
    return {"file is not UTF-8 text (binary or invalid encoding): " + path +
            "\nUse GET /fs/download?path=" + path +
            " to transfer binary files.", true};

  char header[128];
  snprintf(header, sizeof(header), "Read %zu bytes from offset %lld:\n",
      buf.size(), (long long)offset);

  return {std::string(header) + buf, false};
}

// ---- FsWriteFileTool -------------------------------------------------------

std::string FsWriteFileTool::Name() const { return "fs_write_file"; }

std::string FsWriteFileTool::Description() const {
  return "Writes UTF-8 text content to a file on the SD card, overwriting any existing content.";
}

nlohmann::json FsWriteFileTool::InputSchema() const {
  return {
    {"type", "object"},
    {"properties", {
      {"path", {{"type","string"},{"description","File path to write, e.g. \"sdmc:/test.txt\""}}},
      {"data", {{"type","string"},{"description","UTF-8 text content to write"}}},
      {"create_parents", {{"type","boolean"},{"description","Create missing parent directories (default: false)"}}}
    }},
    {"required", {"path", "data"}}
  };
}

ToolResult FsWriteFileTool::Execute(const nlohmann::json& arguments) {
  if (!arguments.contains("path") || !arguments["path"].is_string())
    return {"path required (string)", true};
  if (!arguments.contains("data") || !arguments["data"].is_string())
    return {"data required (string)", true};
  if (arguments.contains("create_parents") && !arguments["create_parents"].is_boolean())
    return {"create_parents must be a boolean", true};

  const std::string path = arguments["path"].get<std::string>();
  const std::string data = arguments["data"].get<std::string>();

  if (!services::FsService::Instance().WriteFile(
          path, data.data(), data.size(), arguments.value("create_parents", false)))
    return {"cannot open file for writing: " + path, true};

  char buf[128];
  snprintf(buf, sizeof(buf), "Wrote %zu bytes to %s", data.size(), path.c_str());
  return {buf, false};
}

// ---- FsDeleteTool ----------------------------------------------------------

std::string FsDeleteTool::Name() const { return "fs_delete"; }

std::string FsDeleteTool::Description() const {
  return "Deletes a file or empty directory from the SD card.";
}

nlohmann::json FsDeleteTool::InputSchema() const {
  return {
    {"type", "object"},
    {"properties", {
      {"path", {{"type","string"},{"description","Path to the file or directory to delete"}}}
    }},
    {"required", {"path"}}
  };
}

ToolResult FsDeleteTool::Execute(const nlohmann::json& arguments) {
  if (!arguments.contains("path") || !arguments["path"].is_string())
    return {"path required (string)", true};

  const std::string path = arguments["path"].get<std::string>();

  // fsFsDelete* expects a path rooted at the filesystem (no "sdmc:" prefix)
  const char* nx_path = path.c_str();
  if (path.rfind("sdmc:", 0) == 0)
    nx_path += 5;

  Result rc = fsInitialize();
  if (R_FAILED(rc)) return {"fsInitialize failed: " + FmtRc(rc), true};

  FsFileSystem sd_fs;
  rc = fsOpenSdCardFileSystem(&sd_fs);
  if (R_FAILED(rc)) {
    fsExit();
    return {"fsOpenSdCardFileSystem failed: " + FmtRc(rc), true};
  }

  rc = fsFsDeleteFile(&sd_fs, nx_path);
  if (R_SUCCEEDED(rc)) {
    fsFsClose(&sd_fs);
    fsExit();
    return {"Deleted (file): " + path, false};
  }

  rc = fsFsDeleteDirectoryRecursively(&sd_fs, nx_path);
  fsFsClose(&sd_fs);
  fsExit();

  if (R_SUCCEEDED(rc))
    return {"Deleted (directory): " + path, false};

  return {"failed to delete: " + path, true};
}

// ---- FsMkdirTool -----------------------------------------------------------

std::string FsMkdirTool::Name() const { return "fs_mkdir"; }

std::string FsMkdirTool::Description() const {
  return "Creates a directory on the SD card, optionally creating missing parent directories.";
}

nlohmann::json FsMkdirTool::InputSchema() const {
  return {
    {"type", "object"},
    {"properties", {
      {"path", {{"type","string"},{"description","Directory path to create, e.g. \"sdmc:/my_folder\""}}},
      {"create_parents", {{"type","boolean"},{"description","Create missing parent directories (default: false)"}}}
    }},
    {"required", {"path"}}
  };
}

ToolResult FsMkdirTool::Execute(const nlohmann::json& arguments) {
  if (!arguments.contains("path") || !arguments["path"].is_string())
    return {"path required (string)", true};

  if (arguments.contains("create_parents") && !arguments["create_parents"].is_boolean())
    return {"create_parents must be a boolean", true};

  const std::string path = arguments["path"].get<std::string>();

  if (services::FsService::Instance().CreateDirectory(
          path, arguments.value("create_parents", false)))
    return {"Created directory: " + path, false};

  return {"failed to create directory: " + path, true};
}

// ---- FsRenameTool ----------------------------------------------------------

std::string FsRenameTool::Name() const { return "fs_rename"; }

std::string FsRenameTool::Description() const {
  return "Renames or moves a file or directory on the SD card. An existing destination may be replaced.";
}

nlohmann::json FsRenameTool::InputSchema() const {
  return {
    {"type", "object"},
    {"properties", {
      {"source", {{"type", "string"}, {"description", "Current file or directory path"}}},
      {"dest", {{"type", "string"}, {"description", "New file or directory path"}}},
      {"create_parents", {{"type", "boolean"}, {"description", "Create missing destination parent directories (default: false)"}}}
    }},
    {"required", {"source", "dest"}}
  };
}

ToolResult FsRenameTool::Execute(const nlohmann::json& arguments) {
  if (!arguments.contains("source") || !arguments["source"].is_string())
    return {"source required (string)", true};
  if (!arguments.contains("dest") || !arguments["dest"].is_string())
    return {"dest required (string)", true};
  if (arguments.contains("create_parents") && !arguments["create_parents"].is_boolean())
    return {"create_parents must be a boolean", true};

  const std::string source = arguments["source"].get<std::string>();
  const std::string dest = arguments["dest"].get<std::string>();
  const bool create_parents = arguments.value("create_parents", false);
  if (!services::FsService::Instance().Rename(source, dest, create_parents))
    return {"failed to rename: " + source + " to " + dest, true};
  return {"Renamed: " + source + " to " + dest, false};
}

// ---- FsCrc32Tool -----------------------------------------------------------

std::string FsCrc32Tool::Name() const { return "fs_crc32"; }

std::string FsCrc32Tool::Description() const {
  return "Computes the CRC32 checksum of a file on the SD card using hardware acceleration.";
}

nlohmann::json FsCrc32Tool::InputSchema() const {
  return {
    {"type", "object"},
    {"properties", {
      {"path", {{"type","string"},{"description","File path, e.g. \"sdmc:/atmosphere/config/system_settings.ini\""}}}
    }},
    {"required", {"path"}}
  };
}

ToolResult FsCrc32Tool::Execute(const nlohmann::json& arguments) {
  if (!arguments.contains("path") || !arguments["path"].is_string())
    return {"path required (string)", true};

  const std::string path = arguments["path"].get<std::string>();

  u32 crc = 0;
  size_t total = 0;
  bool ok = services::FsService::Instance().StreamRead(path,
      [&](const char* chunk, size_t n) -> bool {
        crc = crc32CalculateWithSeed(crc, reinterpret_cast<const uint8_t*>(chunk), n);
        total += n;
        return true;
      });

  if (!ok) return {"cannot open file: " + path, true};

  char out[128];
  snprintf(out, sizeof(out), "CRC32: 0x%08X  (%zu bytes)", crc, total);
  return {out, false};
}

// ---- zip/unzip shared helpers ----------------------------------------------

static bool ZipAddFile(zipFile zf, const std::string& file_path,
                       const std::string& entry_name) {
  if (services::FsService::Instance().FileSize(file_path) < 0) return false;

  zip_fileinfo zi{};
  if (zipOpenNewFileInZip(zf, entry_name.c_str(), &zi,
                          NULL, 0, NULL, 0, NULL,
                          Z_DEFLATED, Z_DEFAULT_COMPRESSION) != ZIP_OK)
    return false;

  bool ok = true;
  services::FsService::Instance().StreamRead(file_path,
      [&](const char* chunk, size_t n) -> bool {
        if (zipWriteInFileInZip(zf, chunk, static_cast<unsigned int>(n)) < 0) {
          ok = false;
          return false;
        }
        return true;
      });

  zipCloseFileInZip(zf);
  return ok;
}

static int ZipAddDir(zipFile zf, const std::string& abs_path,
                     const std::string& entry_prefix) {
  std::vector<services::DirEntry> entries;
  if (!services::FsService::Instance().ListDir(abs_path, &entries)) return 0;

  int count = 0;
  for (const auto& e : entries) {
    std::string abs_child   = abs_path + (abs_path.back() == '/' ? "" : "/") + e.name;
    std::string entry_child = entry_prefix + "/" + e.name;

    if (e.is_dir)
      count += ZipAddDir(zf, abs_child, entry_child);
    else if (ZipAddFile(zf, abs_child, entry_child))
      count++;
  }
  return count;
}

// ---- FsZipTool -------------------------------------------------------------

std::string FsZipTool::Name() const { return "fs_zip"; }

std::string FsZipTool::Description() const {
  return "Creates a zip archive from a file or directory on the SD card.";
}

nlohmann::json FsZipTool::InputSchema() const {
  return {
    {"type", "object"},
    {"properties", {
      {"source", {{"type","string"},{"description","File or directory to zip, e.g. \"sdmc:/atmosphere\""}}},
      {"dest",   {{"type","string"},{"description","Output zip file path, e.g. \"sdmc:/atmosphere_backup.zip\""}}},
      {"create_parents", {{"type","boolean"},{"description","Create missing destination parent directories (default: false)"}}}
    }},
    {"required", {"source", "dest"}}
  };
}

ToolResult FsZipTool::Execute(const nlohmann::json& arguments) {
  if (!arguments.contains("source") || !arguments["source"].is_string())
    return {"source required (string)", true};
  if (!arguments.contains("dest") || !arguments["dest"].is_string())
    return {"dest required (string)", true};
  if (arguments.contains("create_parents") && !arguments["create_parents"].is_boolean())
    return {"create_parents must be a boolean", true};

  const std::string src  = arguments["source"].get<std::string>();
  const std::string dest = arguments["dest"].get<std::string>();

  auto& fs = services::FsService::Instance();
  bool is_dir = fs.IsDirectory(src);
  if (!is_dir && fs.FileSize(src) < 0)
    return {"source not found: " + src, true};

  if (arguments.value("create_parents", false) && !fs.EnsureParentDirectory(dest))
    return {"cannot create parent directories: " + dest, true};

  zipFile zf = zipOpen(dest.c_str(), APPEND_STATUS_CREATE);
  if (!zf)
    return {"cannot create zip: " + dest, true};

  int count = 0;
  if (is_dir) {
    std::string prefix = src;
    if (!prefix.empty() && prefix.back() == '/') prefix.pop_back();
    size_t slash = prefix.rfind('/');
    if (slash != std::string::npos) prefix = prefix.substr(slash + 1);
    count = ZipAddDir(zf, src, prefix);
  } else {
    size_t slash = src.rfind('/');
    std::string entry = (slash != std::string::npos) ? src.substr(slash + 1) : src;
    if (ZipAddFile(zf, src, entry)) count = 1;
  }

  zipClose(zf, NULL);

  char msg[256];
  snprintf(msg, sizeof(msg), "Zipped %d file(s) to %s", count, dest.c_str());
  return {msg, false};
}

// ---- FsUnzipTool -----------------------------------------------------------

std::string FsUnzipTool::Name() const { return "fs_unzip"; }

std::string FsUnzipTool::Description() const {
  return "Extracts a zip archive to a directory on the SD card.";
}

nlohmann::json FsUnzipTool::InputSchema() const {
  return {
    {"type", "object"},
    {"properties", {
      {"source", {{"type","string"},{"description","Zip file path, e.g. \"sdmc:/backup.zip\""}}},
      {"dest",   {{"type","string"},{"description","Destination directory, e.g. \"sdmc:/restored\""}}}
    }},
    {"required", {"source", "dest"}}
  };
}

ToolResult FsUnzipTool::Execute(const nlohmann::json& arguments) {
  if (!arguments.contains("source") || !arguments["source"].is_string())
    return {"source required (string)", true};
  if (!arguments.contains("dest") || !arguments["dest"].is_string())
    return {"dest required (string)", true};

  const std::string src = arguments["source"].get<std::string>();
  std::string dest      = arguments["dest"].get<std::string>();
  if (!dest.empty() && dest.back() != '/') dest += '/';

  unzFile uf = unzOpen(src.c_str());
  if (!uf)
    return {"cannot open zip: " + src, true};

  unz_global_info gi{};
  unzGetGlobalInfo(uf, &gi);

  auto& fs = services::FsService::Instance();
  int extracted = 0, errors = 0;

  for (uLong i = 0; i < gi.number_entry; i++) {
    char fname[512];
    unz_file_info fi{};
    unzGetCurrentFileInfo(uf, &fi, fname, sizeof(fname), NULL, 0, NULL, 0);

    std::string entry(fname);
    std::string out_path = dest + entry;

    if (!entry.empty() && entry.back() == '/') {
      fs.MkdirP(out_path.substr(0, out_path.size() - 1));
    } else {
      size_t slash = out_path.rfind('/');
      if (slash != std::string::npos)
        fs.MkdirP(out_path.substr(0, slash));

      unzOpenCurrentFile(uf);
      if (fs.StreamWrite(out_path, static_cast<size_t>(fi.uncompressed_size),
          [uf](char* buf, size_t n) -> ssize_t {
            return static_cast<ssize_t>(
                unzReadCurrentFile(uf, buf, static_cast<unsigned int>(n)));
          }))
        extracted++;
      else
        errors++;
      unzCloseCurrentFile(uf);
    }

    if (i + 1 < gi.number_entry)
      unzGoToNextFile(uf);
  }

  unzClose(uf);

  char msg[256];
  snprintf(msg, sizeof(msg), "Extracted %d file(s) to %s%s",
           extracted, dest.c_str(), errors > 0 ? " (with errors)" : "");
  return {msg, errors > 0 && extracted == 0};
}

// ── fs_head ──────────────────────────────────────────────────────────────────

static bool kFsHeadRegistered =
    ToolRegistry::Instance().Register(std::make_unique<FsHeadTool>());

std::string FsHeadTool::Name() const { return "fs_head"; }

std::string FsHeadTool::Description() const {
  return "Reads the first N lines (default 20) or N bytes of a file.";
}

nlohmann::json FsHeadTool::InputSchema() const {
  return {
    {"type", "object"},
    {"properties", {
      {"path",  {{"type", "string"},  {"description", "File path, e.g. \"sdmc:/atmosphere/logs/boot.log\""}}},
      {"lines", {{"type", "integer"}, {"description", "Number of lines to read (default 20, max 1000)"}}},
      {"bytes", {{"type", "integer"}, {"description", "If set, read this many bytes from the start instead of lines (max 65536)"}}}
    }},
    {"required", {"path"}}
  };
}

ToolResult FsHeadTool::Execute(const nlohmann::json& arguments) {
  if (!arguments.contains("path") || !arguments["path"].is_string())
    return {"path required (string)", true};
  const std::string path = arguments["path"].get<std::string>();

  if (arguments.contains("bytes") && arguments["bytes"].is_number_integer()) {
    int64_t n = arguments["bytes"].get<int64_t>();
    if (n <= 0) return {"bytes must be positive", true};
    if (n > static_cast<int64_t>(services::FsService::kChunkSize))
      n = static_cast<int64_t>(services::FsService::kChunkSize);
    std::string out;
    if (!services::FsService::Instance().ReadFile(path, 0, n, &out))
      return {"cannot open file: " + path, true};
    return {out, false};
  }

  int lines = 20;
  if (arguments.contains("lines") && arguments["lines"].is_number_integer()) {
    lines = arguments["lines"].get<int>();
    if (lines <= 0) return {"lines must be positive", true};
    if (lines > 1000) lines = 1000;
  }

  std::string out;
  int count = 0;
  bool ok = services::FsService::Instance().StreamRead(
      path, [&](const char* chunk, size_t len) -> bool {
        for (size_t i = 0; i < len; ++i) {
          if (out.size() >= services::FsService::kChunkSize) return false;
          out.push_back(chunk[i]);
          if (chunk[i] == '\n' && ++count >= lines) return false;
        }
        return true;
      });
  if (!ok) return {"cannot open file: " + path, true};
  return {out, false};
}

// ── fs_tail ──────────────────────────────────────────────────────────────────

static bool kFsTailRegistered =
    ToolRegistry::Instance().Register(std::make_unique<FsTailTool>());

std::string FsTailTool::Name() const { return "fs_tail"; }

std::string FsTailTool::Description() const {
  return "Reads the last N lines (default 20) or N bytes of a file.";
}

nlohmann::json FsTailTool::InputSchema() const {
  return {
    {"type", "object"},
    {"properties", {
      {"path",  {{"type", "string"},  {"description", "File path, e.g. \"sdmc:/atmosphere/logs/boot.log\""}}},
      {"lines", {{"type", "integer"}, {"description", "Number of lines to read from the end (default 20)"}}},
      {"bytes", {{"type", "integer"}, {"description", "If set, read this many bytes from the end instead of lines (max 65536)"}}}
    }},
    {"required", {"path"}}
  };
}

ToolResult FsTailTool::Execute(const nlohmann::json& arguments) {
  if (!arguments.contains("path") || !arguments["path"].is_string())
    return {"path required (string)", true};
  const std::string path = arguments["path"].get<std::string>();

  int64_t size = services::FsService::Instance().FileSize(path);
  if (size < 0) return {"file not found: " + path, true};
  if (size == 0) return {"", false};

  constexpr int64_t kMaxChunk = static_cast<int64_t>(services::FsService::kChunkSize);

  if (arguments.contains("bytes") && arguments["bytes"].is_number_integer()) {
    int64_t n = arguments["bytes"].get<int64_t>();
    if (n <= 0) return {"bytes must be positive", true};
    if (n > kMaxChunk) n = kMaxChunk;
    int64_t offset = size > n ? size - n : 0;
    std::string out;
    if (!services::FsService::Instance().ReadFile(path, offset, size - offset, &out))
      return {"cannot read file: " + path, true};
    return {out, false};
  }

  int lines = 20;
  if (arguments.contains("lines") && arguments["lines"].is_number_integer()) {
    lines = arguments["lines"].get<int>();
    if (lines <= 0) return {"lines must be positive", true};
  }

  int64_t offset = size > kMaxChunk ? size - kMaxChunk : 0;
  std::string buf;
  if (!services::FsService::Instance().ReadFile(path, offset, size - offset, &buf))
    return {"cannot read file: " + path, true};

  size_t pos = buf.size();
  if (pos > 0 && buf[pos - 1] == '\n') --pos;
  int found = 0;
  while (pos > 0) {
    if (buf[pos - 1] == '\n') {
      if (++found >= lines) break;
    }
    --pos;
  }
  return {buf.substr(pos), false};
}

// ── fs_grep ──────────────────────────────────────────────────────────────────

static bool kFsGrepRegistered =
    ToolRegistry::Instance().Register(std::make_unique<FsGrepTool>());

std::string FsGrepTool::Name() const { return "fs_grep"; }

std::string FsGrepTool::Description() const {
  return "Searches a file for a string and returns matching snippets with surrounding context.";
}

nlohmann::json FsGrepTool::InputSchema() const {
  return {
    {"type", "object"},
    {"properties", {
      {"path",           {{"type", "string"},  {"description", "File path to search"}}},
      {"query",          {{"type", "string"},  {"description", "Substring to search for"}}},
      {"context_chars",  {{"type", "integer"}, {"description", "Characters of context before and after each match (default 40, max 500)"}}},
      {"max_matches",    {{"type", "integer"}, {"description", "Maximum matches to return (default 20, max 100)"}}},
      {"case_sensitive", {{"type", "boolean"}, {"description", "Case-sensitive search (default true)"}}}
    }},
    {"required", {"path", "query"}}
  };
}

ToolResult FsGrepTool::Execute(const nlohmann::json& arguments) {
  if (!arguments.contains("path") || !arguments["path"].is_string())
    return {"path required (string)", true};
  if (!arguments.contains("query") || !arguments["query"].is_string())
    return {"query required (string)", true};

  const std::string path = arguments["path"].get<std::string>();
  const std::string query = arguments["query"].get<std::string>();
  if (query.empty()) return {"query must not be empty", true};

  int ctx = 40;
  if (arguments.contains("context_chars") && arguments["context_chars"].is_number_integer()) {
    ctx = arguments["context_chars"].get<int>();
    if (ctx < 0) ctx = 0;
    if (ctx > 500) ctx = 500;
  }

  int max_matches = 20;
  if (arguments.contains("max_matches") && arguments["max_matches"].is_number_integer()) {
    max_matches = arguments["max_matches"].get<int>();
    if (max_matches <= 0) return {"max_matches must be positive", true};
    if (max_matches > 100) max_matches = 100;
  }

  bool case_sensitive = true;
  if (arguments.contains("case_sensitive") && arguments["case_sensitive"].is_boolean())
    case_sensitive = arguments["case_sensitive"].get<bool>();

  auto to_lower = [](std::string s) {
    for (char& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return s;
  };
  const std::string needle = case_sensitive ? query : to_lower(query);

  nlohmann::json matches = nlohmann::json::array();
  std::string window;
  size_t window_base_offset = 0;
  const size_t overlap = query.size() - 1 + static_cast<size_t>(ctx);

  bool ok = services::FsService::Instance().StreamRead(
      path, [&](const char* chunk, size_t len) -> bool {
        window.append(chunk, len);
        std::string haystack = case_sensitive ? window : to_lower(window);

        size_t search_from = 0;
        while (matches.size() < static_cast<size_t>(max_matches)) {
          size_t pos = haystack.find(needle, search_from);
          if (pos == std::string::npos) break;
          // Only emit if we have full trailing context or we'll see it in next chunk
          if (pos + query.size() + static_cast<size_t>(ctx) > window.size()) break;

          size_t start = pos > static_cast<size_t>(ctx) ? pos - static_cast<size_t>(ctx) : 0;
          size_t end = std::min(window.size(), pos + query.size() + static_cast<size_t>(ctx));
          matches.push_back({
            {"offset", window_base_offset + pos},
            {"snippet", window.substr(start, end - start)}
          });
          search_from = pos + query.size();
        }

        if (matches.size() >= static_cast<size_t>(max_matches)) return false;

        if (window.size() > overlap) {
          size_t drop = window.size() - overlap;
          window.erase(0, drop);
          window_base_offset += drop;
        }
        return true;
      });

  if (!ok) return {"cannot open file: " + path, true};

  // Check any remaining matches at EOF that didn't have full trailing context
  if (matches.size() < static_cast<size_t>(max_matches) && !window.empty()) {
    std::string haystack = case_sensitive ? window : to_lower(window);
    size_t search_from = 0;
    while (matches.size() < static_cast<size_t>(max_matches)) {
      size_t pos = haystack.find(needle, search_from);
      if (pos == std::string::npos) break;
      size_t abs_off = window_base_offset + pos;
      bool already = !matches.empty() && matches.back()["offset"].get<size_t>() >= abs_off;
      if (!already) {
        size_t start = pos > static_cast<size_t>(ctx) ? pos - static_cast<size_t>(ctx) : 0;
        size_t end = std::min(window.size(), pos + query.size() + static_cast<size_t>(ctx));
        matches.push_back({
          {"offset", abs_off},
          {"snippet", window.substr(start, end - start)}
        });
      }
      search_from = pos + query.size();
    }
  }

  return {matches.dump(2, ' ', false, nlohmann::json::error_handler_t::replace),
          false};
}

// ── fs_replace ───────────────────────────────────────────────────────────────

static bool kFsReplaceRegistered =
    ToolRegistry::Instance().Register(std::make_unique<FsReplaceTool>());

std::string FsReplaceTool::Name() const { return "fs_replace"; }

std::string FsReplaceTool::Description() const {
  return "Performs in-place search-and-replace on a text file (max 1 MB).";
}

nlohmann::json FsReplaceTool::InputSchema() const {
  return {
    {"type", "object"},
    {"properties", {
      {"path",    {{"type", "string"},  {"description", "File path to modify"}}},
      {"search",  {{"type", "string"},  {"description", "Exact string to find"}}},
      {"replace", {{"type", "string"},  {"description", "Replacement string"}}},
      {"all",     {{"type", "boolean"}, {"description", "Replace all occurrences (default false: first only)"}}}
    }},
    {"required", {"path", "search", "replace"}}
  };
}

ToolResult FsReplaceTool::Execute(const nlohmann::json& arguments) {
  if (!arguments.contains("path") || !arguments["path"].is_string())
    return {"path required (string)", true};
  if (!arguments.contains("search") || !arguments["search"].is_string())
    return {"search required (string)", true};
  if (!arguments.contains("replace") || !arguments["replace"].is_string())
    return {"replace required (string)", true};

  const std::string path = arguments["path"].get<std::string>();
  const std::string search = arguments["search"].get<std::string>();
  const std::string replace = arguments["replace"].get<std::string>();
  if (search.empty()) return {"search must not be empty", true};

  bool replace_all = false;
  if (arguments.contains("all") && arguments["all"].is_boolean())
    replace_all = arguments["all"].get<bool>();

  constexpr int64_t kMaxReplaceBytes = 1048576;  // 1 MB
  int64_t size = services::FsService::Instance().FileSize(path);
  if (size < 0) return {"file not found: " + path, true};
  if (size > kMaxReplaceBytes)
    return {"file exceeds 1 MB limit for fs_replace", true};

  std::string content;
  content.reserve(static_cast<size_t>(size));
  bool ok = services::FsService::Instance().StreamRead(
      path, [&](const char* chunk, size_t len) -> bool {
        content.append(chunk, len);
        return true;
      });
  if (!ok) return {"cannot read file: " + path, true};

  int count = 0;
  size_t pos = 0;
  while ((pos = content.find(search, pos)) != std::string::npos) {
    content.replace(pos, search.size(), replace);
    pos += replace.size();
    ++count;
    if (!replace_all) break;
  }

  if (count == 0)
    return {"0 occurrences replaced in " + path, false};

  if (!services::FsService::Instance().WriteFile(path, content.data(), content.size()))
    return {"failed to write updated file: " + path, true};

  char msg[256];
  snprintf(msg, sizeof(msg), "Replaced %d occurrence(s) in %s", count, path.c_str());
  return {msg, false};
}

}  // namespace tools
