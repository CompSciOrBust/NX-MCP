#pragma once
#include <cstdint>
using u32 = uint32_t;
using Result = uint32_t;
#define R_FAILED(rc) ((rc) != 0)
#define R_SUCCEEDED(rc) ((rc) == 0)
enum NifmServiceType { NifmServiceType_User };
enum NifmInternetConnectionType { NifmInternetConnectionType_WiFi = 1, NifmInternetConnectionType_Ethernet = 2 };
enum NifmInternetConnectionStatus { NifmInternetConnectionStatus_ConnectingUnknown1 = 0, NifmInternetConnectionStatus_ConnectingUnknown4 = 3, NifmInternetConnectionStatus_Connected = 4 };
Result nifmInitialize(NifmServiceType);
void nifmExit();
Result nifmIsWirelessCommunicationEnabled(bool*);
Result nifmGetInternetConnectionStatus(NifmInternetConnectionType*, u32*, NifmInternetConnectionStatus*);
Result nifmGetCurrentIpAddress(u32*);
