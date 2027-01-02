#pragma once
#include <functional>
#include <string>

constexpr char kUnavailableIp[] = "?.?.?.?";
std::string GetLocalIp();
int SetupUploadServer();
enum class UploadResult { kIdle, kSuccess, kFailed };
UploadResult PollUploadServer(int& fd, const std::function<void()>& on_start);
bool InstallModule();
