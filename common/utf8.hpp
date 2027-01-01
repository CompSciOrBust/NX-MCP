#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace utf8 {

// Strict UTF-8 validation (no overlong encodings, surrogates, or code points
// above U+10FFFF). Used before returning file contents as JSON text.
inline bool IsValid(const std::string& s) {
  size_t i = 0;
  const size_t n = s.size();
  while (i < n) {
    const uint8_t c = static_cast<uint8_t>(s[i]);
    if (c <= 0x7F) {
      ++i;
      continue;
    }

    size_t extra = 0;
    uint32_t cp = 0;
    if (c >= 0xC2 && c <= 0xDF) {
      extra = 1;
      cp = c & 0x1F;
    } else if (c >= 0xE0 && c <= 0xEF) {
      extra = 2;
      cp = c & 0x0F;
    } else if (c >= 0xF0 && c <= 0xF4) {
      extra = 3;
      cp = c & 0x07;
    } else {
      return false;
    }

    if (i + extra >= n) return false;
    for (size_t k = 1; k <= extra; ++k) {
      const uint8_t b = static_cast<uint8_t>(s[i + k]);
      if ((b & 0xC0) != 0x80) return false;
      cp = (cp << 6) | (b & 0x3F);
    }

    if (extra == 2 && cp < 0x800) return false;
    if (extra == 3 && cp < 0x10000) return false;
    if (cp >= 0xD800 && cp <= 0xDFFF) return false;
    if (cp > 0x10FFFF) return false;

    i += extra + 1;
  }
  return true;
}

// True when the bytes are valid UTF-8 text without embedded NUL bytes.
inline bool IsText(const std::string& s) {
  return s.find('\0') == std::string::npos && IsValid(s);
}

}  // namespace utf8
