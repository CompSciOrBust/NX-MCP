#pragma once
#include "controller.hpp"
#include "types.hpp"
#include "file_transfer_service.hpp"
#ifndef __SWITCH2__
#include "nsp_install_service.hpp"
#endif
#include <string>

namespace controllers {

class FileTransferController : public IController {
 public:
  std::string Path() const override { return "/fs/"; }
  bool StreamsBody() const override { return true; }
  http::Response Handle(const http::Request& req) override;

 private:
  services::FileTransferService file_service_;
#ifndef __SWITCH2__
  services::NspInstallService nsp_service_;
#endif
  static bool SendAll(int fd, const char* data, size_t len);
  static std::string ParsePathParam(const std::string& qs);
#ifndef __SWITCH2__
  static std::string ParseStorageParam(const std::string& qs);
#endif
  static std::string UrlDecode(const std::string& s);
};

}  // namespace controllers
