#include "screenshot_tool.hpp"
#include "tool_registry.hpp"
#include "tool_util.hpp"
#include <switch.h>
#include <cstdio>
#include <string>

#ifdef __SWITCH2__
#include <algorithm>
#include <csetjmp>
#include <cstring>
#include <jpeglib.h>
#endif

namespace tools {

static bool kRegistered =
    ToolRegistry::Instance().Register(std::make_unique<ScreenshotTool>());

static const char kB64[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static std::string Base64Encode(const u8* data, size_t len) {
  std::string out;
  out.reserve(((len + 2) / 3) * 4);
  for (size_t i = 0; i < len; i += 3) {
    u32 b = (u32)data[i] << 16;
    if (i + 1 < len) b |= (u32)data[i + 1] << 8;
    if (i + 2 < len) b |= (u32)data[i + 2];
    out += kB64[(b >> 18) & 0x3F];
    out += kB64[(b >> 12) & 0x3F];
    out += (i + 1 < len) ? kB64[(b >> 6) & 0x3F] : '=';
    out += (i + 2 < len) ? kB64[ b        & 0x3F] : '=';
  }
  return out;
}

#ifdef __SWITCH2__
namespace {

constexpr u32 kOpenRawStream = 201;
constexpr u32 kCloseRawStream = 202;
constexpr u32 kReadRawStream = 203;
constexpr u16 kResolution720p = 0x100;
constexpr u16 kRawRgbaMode = 1;
constexpr size_t kWidth = 1280;
constexpr size_t kHeight = 720;
constexpr size_t kBytesPerPixel = 4;
constexpr size_t kRowBytes = kWidth * kBytesPerPixel;
constexpr size_t kReadChunk = 0x10000;
constexpr size_t kRawSize = kRowBytes * kHeight;
constexpr int kJpegQuality = 85;
constexpr size_t kMaxJpegSize = 0x80000;

// The MCP service serializes requests, so the scanline and JPEG state can be
// reused without allocating a full RGBA framebuffer in the plugin heap.
static u8 rgba_buf[kReadChunk];
static u8 scanline_buf[kRowBytes];
static u8 jpeg_buf[kMaxJpegSize];

// Verified against the Capture2 command 201 dispatcher on Switch 2 23.0.1.
// Command 203 advances the stream cursor internally and takes no offset.
struct RawStreamInput {
  u16 resolution;
  u16 mode;
};
static_assert(sizeof(RawStreamInput) == 4);

struct JpegState {
  jpeg_compress_struct compressor;
  jpeg_error_mgr error;
  std::jmp_buf jump;
  jpeg_destination_mgr destination;
  size_t size;
};

static JpegState jpeg_state;

void JpegError(j_common_ptr) {
  std::longjmp(jpeg_state.jump, 1);
}

void InitJpegDestination(j_compress_ptr compressor) {
  compressor->dest->next_output_byte = jpeg_buf;
  compressor->dest->free_in_buffer = sizeof(jpeg_buf);
}

boolean JpegDestinationFull(j_compress_ptr) {
  std::longjmp(jpeg_state.jump, 1);
}

void FinishJpegDestination(j_compress_ptr compressor) {
  jpeg_state.size = sizeof(jpeg_buf) - compressor->dest->free_in_buffer;
}

ToolResult CaptureJpeg(Service* service) {
  auto& state = jpeg_state;
  state.compressor = {};
  state.size = 0;
  state.compressor.err = jpeg_std_error(&state.error);
  state.error.error_exit = JpegError;
  if (setjmp(state.jump)) {
    jpeg_destroy_compress(&state.compressor);
    return {"JPEG encoding failed", true};
  }

  jpeg_create_compress(&state.compressor);
  state.destination.init_destination = InitJpegDestination;
  state.destination.empty_output_buffer = JpegDestinationFull;
  state.destination.term_destination = FinishJpegDestination;
  state.compressor.dest = &state.destination;
  state.compressor.image_width = kWidth;
  state.compressor.image_height = kHeight;
  state.compressor.input_components = kBytesPerPixel;
  state.compressor.in_color_space = JCS_EXT_RGBA;
  jpeg_set_defaults(&state.compressor);
  jpeg_set_quality(&state.compressor, kJpegQuality, TRUE);
  jpeg_start_compress(&state.compressor, TRUE);

  size_t total = 0;
  size_t row_bytes = 0;
  while (total < kRawSize) {
    const size_t wanted = std::min(kReadChunk, kRawSize - total);
    u64 read = 0;
    const Result rc = serviceDispatchOut(service, kReadRawStream, read,
        .buffer_attrs = {SfBufferAttr_HipcMapAlias | SfBufferAttr_Out |
                         SfBufferAttr_HipcMapTransferAllowsNonSecure},
        .buffers = {{rgba_buf, wanted}});
    if (R_FAILED(rc) || read == 0 || read > wanted) {
      jpeg_destroy_compress(&state.compressor);
      if (R_FAILED(rc)) {
        return {"caps2:s ReadRawScreenShotReadStream failed: " + FmtRc(rc), true};
      }
      return {"caps2:s returned an invalid raw screenshot chunk: " +
                  std::to_string(read), true};
    }
    total += read;
    size_t offset = 0;
    while (offset < read) {
      const size_t copy = std::min(kRowBytes - row_bytes,
                                   static_cast<size_t>(read) - offset);
      std::memcpy(scanline_buf + row_bytes, rgba_buf + offset, copy);
      row_bytes += copy;
      offset += copy;
      if (row_bytes == kRowBytes) {
        JSAMPROW scanline = scanline_buf;
        jpeg_write_scanlines(&state.compressor, &scanline, 1);
        row_bytes = 0;
      }
    }
  }

  jpeg_finish_compress(&state.compressor);
  jpeg_destroy_compress(&state.compressor);
  ToolResult result;
  result.image_data = Base64Encode(jpeg_buf, state.size);
  result.image_mime = "image/jpeg";
  return result;
}

}  // namespace
#else
static u8 jpeg_buf[CAPSSC_JPEG_BUFFER_SIZE];
#endif

std::string ScreenshotTool::Name() const { return "screenshot"; }

std::string ScreenshotTool::Description() const {
  return "Captures a JPEG screenshot of the Switch display and returns it as an image.";
}

nlohmann::json ScreenshotTool::InputSchema() const {
  return {
    {"type", "object"},
    {"properties", nlohmann::json::object()},
    {"required", nlohmann::json::array()}
  };
}

ToolResult ScreenshotTool::Execute(const nlohmann::json&) {
#ifdef __SWITCH2__
  const RawStreamInput input{kResolution720p, kRawRgbaMode};
  Service service{};
  Result rc = smGetService(&service, "caps2:s");
  if (R_FAILED(rc)) return {"caps2:s open failed: " + FmtRc(rc), true};

  u64 size = 0;
  rc = serviceDispatchInOut(&service, kOpenRawStream, input, size);
  if (R_FAILED(rc)) {
    serviceClose(&service);
    return {"caps2:s OpenRawScreenShotReadStream failed: " + FmtRc(rc), true};
  }

  ToolResult result;
  try {
    if (size == kRawSize) {
      result = CaptureJpeg(&service);
    } else {
      result = {"caps2:s returned an unexpected raw screenshot size", true};
    }
  } catch (...) {
    serviceDispatch(&service, kCloseRawStream);
    serviceClose(&service);
    throw;
  }
  const Result close_rc = serviceDispatch(&service, kCloseRawStream);
  serviceClose(&service);
  if (R_FAILED(close_rc) && !result.is_error) {
    return {"caps2:s CloseRawScreenShotReadStream failed: " + FmtRc(close_rc), true};
  }
  return result;
#else
  Result rc = capsscInitialize();
  if (R_FAILED(rc))
    return {"capsscInitialize failed: " + FmtRc(rc), true};

  u64 jpeg_size = 0;
  rc = capsscCaptureJpegScreenShot(
      &jpeg_size, jpeg_buf, sizeof(jpeg_buf),
      ViLayerStack_Default, 100000000 /* 100 ms timeout */);

  capsscExit();

  if (R_FAILED(rc))
    return {"capsscCaptureJpegScreenShot failed: " + FmtRc(rc), true};

  ToolResult result;
  result.image_data = Base64Encode(jpeg_buf, jpeg_size);
  result.image_mime = "image/jpeg";
  return result;
#endif
}

}  // namespace tools
