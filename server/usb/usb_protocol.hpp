#pragma once
#include <cstddef>
#include <cstdint>

namespace usb {

inline constexpr uint32_t kMagic = 0x434D584E;  // "NXMC" little-endian
inline constexpr size_t kMaxPayloadSize = 256 * 1024;
inline constexpr size_t kMaxResponseSize = 4 * 1024 * 1024;
inline constexpr size_t kIoBufferSize = 0x1000;

enum class Opcode : uint8_t {
  kMcpRpc = 0x01,
  kPing = 0x02,
};

enum class Status : uint8_t {
  kOk = 0x00,
  kNoContent = 0x01,
  kError = 0x02,
};

struct RequestHeader {
  uint32_t magic;
  uint8_t opcode;
  uint8_t flags;
  uint16_t reserved;
  uint32_t payload_len;

  bool IsValid() const {
    return magic == kMagic && flags == 0 && reserved == 0 &&
           payload_len <= kMaxPayloadSize;
  }
};

struct ResponseHeader {
  uint32_t magic;
  uint8_t status;
  uint8_t reserved[3];
  uint32_t payload_len;
};

static_assert(sizeof(RequestHeader) == 12);
static_assert(sizeof(ResponseHeader) == 12);

}  // namespace usb
