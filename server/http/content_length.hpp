#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace http {

static constexpr size_t kDecimalBase = 10;

// Strict parse of a Content-Length value: one or more decimal digits and
// nothing else. Unlike std::stoul it never throws, and it rejects signs,
// whitespace, trailing garbage and values that overflow size_t (stoul would
// accept "-1" as a huge number and "12abc" as 12).
inline bool ParseContentLength(const std::string& value, size_t* out) {
  if (value.empty()) return false;
  size_t result = 0;
  for (const char c : value) {
    if (c < '0' || c > '9') return false;
    const size_t digit = static_cast<size_t>(c - '0');
    if (result > (SIZE_MAX - digit) / kDecimalBase) return false;
    result = result * kDecimalBase + digit;
  }
  *out = result;
  return true;
}

}  // namespace http
