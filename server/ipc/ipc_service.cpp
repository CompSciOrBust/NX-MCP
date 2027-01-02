#include "ipc_service.hpp"
#include "error_codes.hpp"
#include "mcp_versions.hpp"
#include <cstring>
#include <switch.h>

namespace ipc {

#ifdef __SWITCH2__
namespace {

constexpr u32 kCmdGetVersion = 0;
static mcp::ServerConfig g_config;

Result HandleCommand(u32 command_id, const void*, size_t,
                     void* output, size_t* output_size, void*) {
  if (command_id == kCmdGetVersion) {
    std::memcpy(output, &mcp::kServerVersionInfo, sizeof(mcp::kServerVersionInfo));
    *output_size = sizeof(mcp::kServerVersionInfo);
    return 0;
  }
  if (command_id == mcp::kGetConfigCommand) {
    std::memcpy(output, &g_config, sizeof(g_config));
    *output_size = sizeof(g_config);
    return 0;
  }
  return MAKERESULT(errors::kCmifModule, errors::kUnknownCommandDescription);
}

}  // namespace

Result StartIpcService(PluginService* service, Handle control,
                       const mcp::ServerConfig& config) {
  g_config = config;
  return pluginServiceStart(service, control, HandleCommand, nullptr);
}

#else


// CMIF magic values (SFCI / SFCO in little-endian)
static constexpr u32 kCmifInMagic  = 0x49434653u;
static constexpr u32 kCmifOutMagic = 0x4F434653u;

struct CmifInHeader {
  u32 magic_;
  u32 version_;
  u32 command_id_;
  u32 token_;
};

struct CmifOutHeader {
  u32 magic_;
  u32 version_;
  Result result_;
  u32 token_;
};

// Command IDs
static constexpr u32 kCmdGetVersion = 0;

// CMIF data starts at the first 16-byte-aligned offset after the 8-byte HIPC header.
// With no descriptors: HIPC header = TLS[0..1], padding = TLS[2..3], CMIF data = TLS[4+].
static constexpr u32 kHipcHeaderWords  = 2;
static constexpr u32 kPaddingWords     = 2;
static constexpr u32 kCmifDataOffset   = kHipcHeaderWords + kPaddingWords; // TLS[4]

static mcp::ServerConfig g_config;

static void ProcessCommand(u32* tls) {
  auto* in_hdr = reinterpret_cast<CmifInHeader*>(tls + kCmifDataOffset);

  Result rc = MAKERESULT(errors::kCmifModule, errors::kUnknownCommandDescription);
  const void* resp = nullptr;
  size_t resp_size = 0;

  if (in_hdr->magic_ == kCmifInMagic && in_hdr->command_id_ == kCmdGetVersion) {
    resp = &mcp::kServerVersionInfo;
    resp_size = sizeof(mcp::Version);
    rc = 0;
  } else if (in_hdr->magic_ == kCmifInMagic &&
             in_hdr->command_id_ == mcp::kGetConfigCommand) {
    resp = &g_config;
    resp_size = sizeof(g_config);
    rc = 0;
  }

  // Build CMIF response:
  //   TLS[0]            = HIPC type 4 (Request/Response), no descriptors
  //   TLS[1]            = num_data_words
  //   TLS[2..3]         = padding (0)
  //   TLS[4..7]         = CmifOutHeader
  //   TLS[8]            = response payload (only present on success)
  u32 num_data_words = kPaddingWords + (sizeof(CmifOutHeader) + resp_size) / 4;
  size_t clear_bytes = (kHipcHeaderWords + num_data_words) * 4;

  memset(tls, 0, clear_bytes);
  tls[0] = 4; // HIPC message type
  tls[1] = num_data_words;

  auto* out_hdr = reinterpret_cast<CmifOutHeader*>(tls + kCmifDataOffset);
  out_hdr->magic_   = kCmifOutMagic;
  out_hdr->version_ = 1;
  out_hdr->result_  = rc;
  out_hdr->token_   = 0;

  if (R_SUCCEEDED(rc)) {
    memcpy(out_hdr + 1, resp, resp_size);
  }
}

static constexpr int    kMaxSessions   = 4;
static constexpr size_t kThreadStackSz = 0x4000;

static Thread  g_thread;
alignas(0x1000) static u8 g_stack[kThreadStackSz];

static void IpcThread(void*) {
  Handle port;
  Result rc = smRegisterService(&port, smEncodeName("nx:mcp"), false, kMaxSessions);
  if (R_FAILED(rc)) return;

  Handle sessions[kMaxSessions];
  int    num_sessions = 0;
  Handle reply_target = INVALID_HANDLE;

  while (true) {
    Handle wait_handles[kMaxSessions + 1];
    wait_handles[0] = port;
    for (int i = 0; i < num_sessions; ++i)
      wait_handles[1 + i] = sessions[i];

    s32 idx = 0;
    rc = svcReplyAndReceive(&idx, wait_handles, 1 + num_sessions, reply_target, UINT64_MAX);
    reply_target = INVALID_HANDLE;

    if (R_FAILED(rc)) {
      // A session was closed by the client (0xF601) or other error
      if (idx >= 1 && idx <= num_sessions) {
        svcCloseHandle(sessions[idx - 1]);
        sessions[idx - 1] = sessions[--num_sessions];
      }
      continue;
    }

    if (idx == 0) {
      // New client connecting to the port
      if (num_sessions < kMaxSessions) {
        Handle session;
        svcAcceptSession(&session, port);
        sessions[num_sessions++] = session;
      }
    } else {
      Handle session = sessions[idx - 1];
      u32*   tls     = static_cast<u32*>(armGetTls());

      // Type 2 = close session; no reply needed
      if ((tls[0] & 0xFFFF) == 2) {
        svcCloseHandle(session);
        sessions[idx - 1] = sessions[--num_sessions];
        continue;
      }

      ProcessCommand(tls);
      reply_target = session;
    }
  }
}

void StartIpcThread(const mcp::ServerConfig& config) {
  g_config = config;
  threadCreate(&g_thread, IpcThread, nullptr, g_stack, kThreadStackSz, 44, 3);
  threadStart(&g_thread);
}

#endif  // __SWITCH2__

}  // namespace ipc
