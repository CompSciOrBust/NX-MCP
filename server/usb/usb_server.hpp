#pragma once
#include <atomic>
#include <string_view>
#include <switch.h>

#include "mcp_request_handler.hpp"
#include "usb_protocol.hpp"

namespace usb {

class UsbServer {
 public:
  ~UsbServer();

  Result Start();
  void Stop();
  void Suspend();
  void Resume();

 private:
  static void ThreadEntry(void* arg);
  void RunLoop();
  bool ServeRequest();
  bool IsActive() const;
  bool IsConnected() const;
  bool Transfer(bool read, size_t size, bool idle, size_t* transferred);
  bool ReadExact(void* dst, size_t len, bool idle = false);
  bool WriteExact(const void* src, size_t len);
  bool SendResponse(Status status, std::string_view payload);
  bool HandleMcpRpc(const std::string& body);

  // libnx asynchronous transfers require a page-aligned buffer.
  alignas(kIoBufferSize) uint8_t io_buffer_[kIoBufferSize];
  services::McpRequestHandler request_handler_;
  Thread thread_{};
  bool thread_started_ = false;
  std::atomic<bool> running_{false};
  std::atomic<bool> suspended_{false};
  std::atomic<uint32_t> generation_{0};
  uint32_t active_generation_ = 0;  // USB worker only
};

}  // namespace usb
