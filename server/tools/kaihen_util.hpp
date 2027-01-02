#pragma once

#ifdef __SWITCH2__
#include <switch.h>
#include <kaihen.h>

namespace tools {

inline Result OpenHen(Service* hen) {
  // Native plugins do not have the ldr:ro override provided to NROs.
  Service ro = {};
  Result rc = smGetService(&ro, "ldr:ro");
  if (R_FAILED(rc)) return rc;
  rc = kaihenAttachProcess(&ro);
  if (R_SUCCEEDED(rc)) rc = kaihenOpenHomebrewSession(&ro, hen);
  serviceClose(&ro);
  return rc;
}

}  // namespace tools
#endif  // __SWITCH2__
