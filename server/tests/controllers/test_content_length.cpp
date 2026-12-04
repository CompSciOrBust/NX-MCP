#define CATCH_CONFIG_MAIN
#include <catch2/catch.hpp>
#include "../../http/content_length.hpp"

#include <cstdint>
#include <string>

using http::ParseContentLength;

static bool Parses(const std::string& value, size_t expected) {
  size_t out = 12345;
  return ParseContentLength(value, &out) && out == expected;
}

static bool Rejected(const std::string& value) {
  size_t out = 12345;
  return !ParseContentLength(value, &out) && out == 12345;
}

TEST_CASE("ParseContentLength accepts plain decimal numbers") {
  REQUIRE(Parses("0", 0));
  REQUIRE(Parses("42", 42));
  REQUIRE(Parses("1048576", 1048576));
  REQUIRE(Parses("007", 7));
}

TEST_CASE("ParseContentLength accepts the largest size_t") {
  REQUIRE(Parses(std::to_string(SIZE_MAX), SIZE_MAX));
}

TEST_CASE("ParseContentLength rejects non-numeric input without throwing") {
  REQUIRE(Rejected("abc"));
  REQUIRE(Rejected(""));
  REQUIRE(Rejected("12abc"));
  REQUIRE(Rejected("abc12"));
  REQUIRE(Rejected("1 2"));
  REQUIRE(Rejected(" 12"));
  REQUIRE(Rejected("12 "));
  REQUIRE(Rejected("1.5"));
  REQUIRE(Rejected("0x10"));
}

TEST_CASE("ParseContentLength rejects signs that stoul would accept") {
  REQUIRE(Rejected("-1"));
  REQUIRE(Rejected("+5"));
}

TEST_CASE("ParseContentLength rejects values that overflow size_t") {
  REQUIRE(Rejected("99999999999999999999999999"));
  REQUIRE(Rejected(std::to_string(SIZE_MAX) + "0"));
}
