#pragma once

#include <kaihen.h>

#include "constants.hpp"

namespace kaihen {

inline Result OpenHen(Service* hen) {
  Service ro = {};
  Result rc = kaihenGetRoSession(&ro);
  if (R_FAILED(rc)) return rc;
  return kaihenOpenHomebrewSession(&ro, hen);
}

inline constexpr HenPluginName kPluginName = {.name = "nx-mcp"};

}  // namespace kaihen
