#include "usb_server.hpp"

#include <algorithm>
#include <cstring>
#include <exception>
#include <new>

namespace usb {
namespace {

constexpr size_t kThreadStackSize = 0x20000;
constexpr int kThreadPriority = 0x2C;
#ifdef __SWITCH2__
// kaiHEN supplies the process's allowed cores.
constexpr int kThreadCore = -2;
#else
constexpr int kThreadCore = 3;
#endif
constexpr u64 kPollNs = 100000000ULL;
constexpr u64 kRetryNs = 1000000000ULL;
constexpr u64 kTransferTimeoutNs = 30000000000ULL;

}  // namespace

UsbServer::~UsbServer() {
  Stop();
}

Result UsbServer::Start() {
  if (thread_started_) return 0;
  running_.store(true);
  int priority = kThreadPriority;
  #ifdef __SWITCH2__
  svcGetThreadPriority(&priority, CUR_THREAD_HANDLE);
  #endif
  Result rc = threadCreate(&thread_, ThreadEntry, this, nullptr,
                           kThreadStackSize, priority, kThreadCore);
  if (R_FAILED(rc)) {
    running_.store(false);
    return rc;
  }
  rc = threadStart(&thread_);
  if (R_FAILED(rc)) {
    running_.store(false);
    threadClose(&thread_);
    return rc;
  }
  thread_started_ = true;
  return 0;
}

void UsbServer::Stop() {
  if (!thread_started_) return;
  running_.store(false);
  threadWaitForExit(&thread_);
  threadClose(&thread_);
  thread_started_ = false;
}

void UsbServer::Suspend() {
  // The PSC callback must never call USB services or wait for USB I/O.
  suspended_.store(true);
  generation_.fetch_add(1);
}

void UsbServer::Resume() {
  suspended_.store(false);
}

void UsbServer::ThreadEntry(void* arg) {
  static_cast<UsbServer*>(arg)->RunLoop();
}

bool UsbServer::IsActive() const {
  return running_.load() && !suspended_.load() &&
         generation_.load() == active_generation_;
}

bool UsbServer::IsConnected() const {
  UsbState state;
  return R_SUCCEEDED(usbDsGetState(&state)) &&
         (state == UsbState_Configured || state == UsbState_Suspended);
}

bool UsbServer::Transfer(bool read, size_t size, bool idle, size_t* transferred) {
  const u64 deadline = armGetSystemTick() + armNsToTicks(kTransferTimeoutNs);
  while (IsActive()) {
    UsbState state;
    if (R_FAILED(usbDsGetState(&state))) return false;
    if (state == UsbState_Configured) break;
    if (state != UsbState_Suspended ||
        (!idle && armGetSystemTick() >= deadline)) return false;
    // Host USB autosuspend can leave the device physically attached.
    svcSleepThread(kPollNs);
  }
  if (!IsActive()) return false;

  u32 urb_id;
  Result rc = read ? usbCommsReadAsync(io_buffer_, size, &urb_id, 0)
                   : usbCommsWriteAsync(io_buffer_, size, &urb_id, 0);
  if (R_FAILED(rc)) return false;
  Event* event = read ? usbCommsGetReadCompletionEvent(0)
                      : usbCommsGetWriteCompletionEvent(0);
  // A pending idle header read may wait for a client indefinitely. All waits
  // are polled so a disconnect, shutdown or sleep can end the USB session.
  while (IsActive()) {
    rc = eventWait(event, kPollNs);
    if (R_SUCCEEDED(rc)) {
      u32 count;
      rc = read ? usbCommsGetReadResult(urb_id, &count, 0)
                : usbCommsGetWriteResult(urb_id, &count, 0);
      if (R_FAILED(rc) || count == 0 || count > size || !IsActive()) return false;
      *transferred = count;
      return true;
    }
    if (rc != KERNELRESULT(TimedOut) || !IsConnected() ||
        (!idle && armGetSystemTick() >= deadline)) return false;
  }
  // The worker closes the USB session before reusing the pending DMA buffer.
  return false;
}

bool UsbServer::ReadExact(void* dst, size_t len, bool idle) {
  auto* out = static_cast<uint8_t*>(dst);
  size_t remaining = len;
  while (remaining > 0) {
    size_t count;
    if (!Transfer(true, std::min(remaining, kIoBufferSize),
                  idle && remaining == len, &count)) return false;
    std::memcpy(out, io_buffer_, count);
    out += count;
    remaining -= count;
  }
  return true;
}

bool UsbServer::WriteExact(const void* src, size_t len) {
  auto* in = static_cast<const uint8_t*>(src);
  size_t remaining = len;
  while (remaining > 0) {
    size_t chunk = std::min(remaining, kIoBufferSize);
    std::memcpy(io_buffer_, in, chunk);
    size_t count;
    if (!Transfer(false, chunk, false, &count)) return false;
    in += count;
    remaining -= count;
  }
  return true;
}

bool UsbServer::SendResponse(Status status, std::string_view payload) {
  if (payload.size() > kMaxResponseSize) {
    status = Status::kError;
    payload = R"({"error":"response_too_large"})";
  }
  ResponseHeader header{};
  header.magic = kMagic;
  header.status = static_cast<uint8_t>(status);
  header.payload_len = static_cast<uint32_t>(payload.size());
  return WriteExact(&header, sizeof(header)) &&
         WriteExact(payload.data(), payload.size());
}

bool UsbServer::HandleMcpRpc(const std::string& body) {
  auto response = request_handler_.Handle(
      body, [this] { return IsActive() && IsConnected(); });
  if (response.status == services::RequestStatus::kCancelled) return false;
  if (response.status == services::RequestStatus::kBusy)
    return SendResponse(Status::kError, R"({"error":"server_busy"})");
  return response.body ? SendResponse(Status::kOk, *response.body)
                       : SendResponse(Status::kNoContent, {});
}

bool UsbServer::ServeRequest() {
  RequestHeader header{};
  if (!ReadExact(&header, sizeof(header), true)) return false;
  if (!header.IsValid()) {
    SendResponse(Status::kError, R"({"error":"invalid_header"})");
    // Payload length cannot be trusted. Reset the USB session to discard it.
    return false;
  }

  try {
    std::string payload(header.payload_len, '\0');
    if (!ReadExact(payload.data(), payload.size())) return false;
    switch (static_cast<Opcode>(header.opcode)) {
      case Opcode::kMcpRpc:
        return HandleMcpRpc(payload);
      case Opcode::kPing:
        return SendResponse(Status::kOk, R"({"status":"ok"})");
      default:
        return SendResponse(Status::kError, R"({"error":"unknown_opcode"})");
    }
  } catch (const std::bad_alloc&) {
    SendResponse(Status::kError, R"({"error":"out_of_memory"})");
    return false;
  } catch (const std::exception&) {
    SendResponse(Status::kError, R"({"error":"request_failed"})");
    return false;
  } catch (...) {
    SendResponse(Status::kError, R"({"error":"request_failed"})");
    return false;
  }
}

void UsbServer::RunLoop() {
  while (running_.load()) {
    active_generation_ = generation_.load();
    if (!IsActive()) {
      svcSleepThread(kPollNs);
      continue;
    }
    if (R_FAILED(usbCommsInitialize())) {
      svcSleepThread(kRetryNs);
      continue;
    }

    while (IsActive() && !IsConnected()) svcSleepThread(kPollNs);
    while (IsActive() && ServeRequest()) {}

    // Only the worker touches the USB lifecycle. Closing the service cancels
    // outstanding transfers and forces a fresh framing session on reconnect.
    usbCommsExit();
    if (IsActive()) svcSleepThread(kRetryNs);
  }
}

}  // namespace usb
