#pragma once

#include <memory>
#include <switch.h>

#include "server_config.hpp"

namespace http { class SocketServer; }
namespace usb { class UsbServer; }

class Platform {
 public:
  virtual ~Platform() = default;
  // Enter the platform runtime before the shared server lifecycle starts.
  virtual int Run(int (*run)(Platform&)) = 0;
  // Publish IPC and wait for any platform services needed by transports.
  virtual Result Prepare(const mcp::ServerConfig& config) = 0;
  // Register any transport-dependent platform callbacks.
  virtual void ConfigureTransports(http::SocketServer* server,
                                  usb::UsbServer* usb_server) = 0;
  // Run HTTP inline or on a platform worker while waiting for shutdown.
  virtual Result RunUntilExit(void (*run_http)(void*), void* context,
                              http::SocketServer* server,
                              Result start_result) = 0;
  virtual Result InitializeSocket() = 0;
  virtual void ExitSocket() = 0;
  // Join platform workers and stop IPC after the shared transports stop.
  virtual Result Shutdown(Result result) = 0;
};

std::unique_ptr<Platform> CreatePlatform();
