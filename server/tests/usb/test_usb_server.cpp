#define CATCH_CONFIG_MAIN
#include <catch2/catch.hpp>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>

#include "error_codes.hpp"
#include "request_mutex.hpp"
#include "../../usb/usb_server.hpp"

namespace mock {
void Reset();
extern bool g_throw_bad_alloc;
extern nlohmann::json g_dispatch_result;
}

namespace {
using namespace std::chrono_literals;

std::mutex g_mutex;
std::condition_variable g_changed;
std::deque<char> g_input;
std::string g_output;
int g_init_failures;
int g_init_calls;
int g_exit_calls;
int g_read_calls;
bool g_initialized;
bool g_connected;
bool g_bus_suspended;
void* g_read_buffer;
const void* g_write_buffer;
size_t g_read_size;
size_t g_write_size;
Event g_read_event{true};
Event g_write_event{false};

void ResetUsb() {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_input.clear();
  g_output.clear();
  g_init_failures = 0;
  g_init_calls = 0;
  g_exit_calls = 0;
  g_read_calls = 0;
  g_initialized = false;
  g_connected = true;
  g_bus_suspended = false;
}

template <typename Predicate>
bool WaitFor(Predicate predicate) {
  std::unique_lock<std::mutex> lock(g_mutex);
  return g_changed.wait_for(lock, 4s, predicate);
}

std::string Frame(usb::Opcode opcode, const std::string& payload) {
  usb::RequestHeader header{usb::kMagic, static_cast<uint8_t>(opcode), 0, 0,
                            static_cast<uint32_t>(payload.size())};
  return std::string(reinterpret_cast<const char*>(&header), sizeof(header)) + payload;
}

void Send(const std::string& bytes) {
  std::lock_guard<std::mutex> lock(g_mutex);
  g_input.insert(g_input.end(), bytes.begin(), bytes.end());
  g_changed.notify_all();
}

struct Reply {
  usb::Status status;
  std::string body;
};

Reply Receive() {
  REQUIRE(WaitFor([] {
    if (g_output.size() < sizeof(usb::ResponseHeader)) return false;
    usb::ResponseHeader header;
    std::memcpy(&header, g_output.data(), sizeof(header));
    return g_output.size() >= sizeof(header) + header.payload_len;
  }));
  std::lock_guard<std::mutex> lock(g_mutex);
  usb::ResponseHeader header;
  std::memcpy(&header, g_output.data(), sizeof(header));
  REQUIRE(header.magic == usb::kMagic);
  auto payload = g_output.substr(sizeof(header), header.payload_len);
  g_output.erase(0, sizeof(header) + header.payload_len);
  return {static_cast<usb::Status>(header.status), std::move(payload)};
}

struct Fixture {
  Fixture() {
    ResetUsb();
    mock::Reset();
  }
  usb::UsbServer server_;
};

}  // namespace

// USB and thread primitives used by UsbServer. These model the asynchronous
// completion interface and discard unread bytes when the USB session closes.
Result threadCreate(Thread* thread, void (*entry)(void*), void* arg,
                    void*, size_t, int, int) {
  thread->entry = entry;
  thread->arg = arg;
  return 0;
}

Result threadStart(Thread* thread) {
  thread->worker = std::thread(thread->entry, thread->arg);
  return 0;
}

Result threadWaitForExit(Thread* thread) {
  thread->worker.join();
  return 0;
}

Result threadClose(Thread*) { return 0; }
void svcSleepThread(u64 ns) { std::this_thread::sleep_for(std::chrono::nanoseconds(ns)); }
u64 armGetSystemTick() {
  return std::chrono::duration_cast<std::chrono::nanoseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count();
}
u64 armNsToTicks(u64 ns) { return ns; }

Result usbCommsInitialize() {
  std::lock_guard<std::mutex> lock(g_mutex);
  ++g_init_calls;
  g_changed.notify_all();
  if (g_init_failures > 0) {
    --g_init_failures;
    return 1;
  }
  g_initialized = true;
  return 0;
}

void usbCommsExit() {
  std::lock_guard<std::mutex> lock(g_mutex);
  ++g_exit_calls;
  g_initialized = false;
  g_input.clear();
  g_changed.notify_all();
}

Result usbDsGetState(UsbState* state) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!g_initialized || !g_connected) {
    *state = UsbState_Detached;
  } else {
    *state = g_bus_suspended ? UsbState_Suspended : UsbState_Configured;
  }
  return 0;
}

Result usbCommsReadAsync(void* buffer, size_t size, u32* urb_id, u32) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (size > usb::kIoBufferSize) return 1;
  g_read_buffer = buffer;
  g_read_size = size;
  *urb_id = 1;
  ++g_read_calls;
  g_changed.notify_all();
  return 0;
}

Result usbCommsWriteAsync(const void* buffer, size_t size, u32* urb_id, u32) {
  if (size > usb::kIoBufferSize) return 1;
  g_write_buffer = buffer;
  g_write_size = size;
  *urb_id = 2;
  return 0;
}

Event* usbCommsGetReadCompletionEvent(u32) { return &g_read_event; }
Event* usbCommsGetWriteCompletionEvent(u32) { return &g_write_event; }

Result eventWait(Event* event, u64 timeout) {
  if (!event->read) return 0;
  std::unique_lock<std::mutex> lock(g_mutex);
  return g_changed.wait_for(lock, std::chrono::nanoseconds(timeout),
                            [] { return !g_input.empty(); })
             ? 0 : KERNELRESULT(TimedOut);
}

Result usbCommsGetReadResult(u32, u32* transferred, u32) {
  std::lock_guard<std::mutex> lock(g_mutex);
  // Deliberately return short reads to exercise framing across transfers.
  const size_t count = std::min({g_input.size(), g_read_size, size_t{17}});
  auto* dst = static_cast<char*>(g_read_buffer);
  for (size_t i = 0; i < count; ++i) {
    dst[i] = g_input.front();
    g_input.pop_front();
  }
  *transferred = static_cast<u32>(count);
  g_changed.notify_all();
  return 0;
}

Result usbCommsGetWriteResult(u32, u32* transferred, u32) {
  std::lock_guard<std::mutex> lock(g_mutex);
  const size_t count = std::min(g_write_size, size_t{11});
  g_output.append(static_cast<const char*>(g_write_buffer), count);
  *transferred = static_cast<u32>(count);
  g_changed.notify_all();
  return 0;
}

TEST_CASE_METHOD(Fixture, "USB retries initialization and serves a ping") {
  g_init_failures = 1;
  REQUIRE(R_SUCCEEDED(server_.Start()));
  REQUIRE(WaitFor([] { return g_initialized && g_init_calls == 2; }));
  Send(Frame(usb::Opcode::kPing, ""));
  const auto reply = Receive();
  REQUIRE(reply.status == usb::Status::kOk);
  REQUIRE(nlohmann::json::parse(reply.body)["status"] == "ok");
}

TEST_CASE_METHOD(Fixture, "USB modern validation and notifications match HTTP") {
  REQUIRE(R_SUCCEEDED(server_.Start()));
  const nlohmann::json rpc = {
      {"jsonrpc", "2.0"}, {"id", 1}, {"method", "ping"},
      {"params", {{"_meta", {{"io.modelcontextprotocol/protocolVersion", "invalid"},
                             {"io.modelcontextprotocol/clientCapabilities", nlohmann::json::object()}}}}}};
  Send(Frame(usb::Opcode::kMcpRpc, rpc.dump()));
  const auto reply = Receive();
  REQUIRE(reply.status == usb::Status::kOk);
  REQUIRE(nlohmann::json::parse(reply.body)["error"]["code"] ==
          mcp::errors::kUnsupportedProtocolVersion);
  Send(Frame(usb::Opcode::kMcpRpc, R"({"jsonrpc":"2.0","method":"notifications/initialized"})"));
  const auto notification = Receive();
  REQUIRE(notification.status == usb::Status::kNoContent);
  REQUIRE(notification.body.empty());
}

TEST_CASE_METHOD(Fixture, "USB discards invalid frame data and recovers on a fresh session") {
  REQUIRE(R_SUCCEEDED(server_.Start()));
  REQUIRE(WaitFor([] { return g_initialized; }));
  const usb::RequestHeader invalid{usb::kMagic, 1, 0, 0,
                                  static_cast<uint32_t>(usb::kMaxPayloadSize + 1)};
  Send(std::string(reinterpret_cast<const char*>(&invalid), sizeof(invalid)) + "unread payload");
  REQUIRE(Receive().status == usb::Status::kError);
  REQUIRE(WaitFor([] { return g_exit_calls == 1 && g_initialized && g_init_calls == 2; }));
  Send(Frame(usb::Opcode::kPing, ""));
  REQUIRE(Receive().status == usb::Status::kOk);
}

TEST_CASE_METHOD(Fixture, "USB sleep during idle read tears down on its worker and resumes") {
  REQUIRE(R_SUCCEEDED(server_.Start()));
  REQUIRE(WaitFor([] { return g_read_calls > 0; }));
  server_.Suspend();
  server_.Resume();
  REQUIRE(WaitFor([] { return g_exit_calls == 1 && g_initialized && g_init_calls == 2; }));
  Send(Frame(usb::Opcode::kPing, ""));
  REQUIRE(Receive().status == usb::Status::kOk);
}

TEST_CASE_METHOD(Fixture, "USB does not dispatch while another transport holds the request lock") {
  REQUIRE(R_SUCCEEDED(server_.Start()));
  std::unique_lock<std::recursive_mutex> request_lock(services::RequestMutex());
  Send(Frame(usb::Opcode::kMcpRpc, R"({"jsonrpc":"2.0","id":1,"method":"ping"})"));
  REQUIRE(WaitFor([] { return g_read_calls > 1 && g_input.empty(); }));
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    REQUIRE(g_output.empty());
  }
  request_lock.unlock();
  REQUIRE(Receive().status == usb::Status::kOk);
}

TEST_CASE_METHOD(Fixture, "USB closes a partial request on disconnect and accepts a new one") {
  REQUIRE(R_SUCCEEDED(server_.Start()));
  std::string frame = Frame(usb::Opcode::kMcpRpc, R"({"jsonrpc":"2.0","id":1,"method":"ping"})");
  Send(frame.substr(0, frame.size() - 3));
  REQUIRE(WaitFor([] { return g_read_calls > 1 && g_input.empty(); }));
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_connected = false;
  }
  REQUIRE(WaitFor([] { return g_exit_calls == 1; }));
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_connected = true;
  }
  REQUIRE(WaitFor([] { return g_initialized && g_init_calls == 2; }));
  Send(Frame(usb::Opcode::kPing, ""));
  REQUIRE(Receive().status == usb::Status::kOk);
}

TEST_CASE_METHOD(Fixture, "USB allocation failure returns a transport error and resets framing") {
  mock::g_throw_bad_alloc = true;
  REQUIRE(R_SUCCEEDED(server_.Start()));
  Send(Frame(usb::Opcode::kMcpRpc, R"({"jsonrpc":"2.0","id":1,"method":"ping"})"));
  const auto reply = Receive();
  REQUIRE(reply.status == usb::Status::kError);
  REQUIRE(nlohmann::json::parse(reply.body)["error"] == "out_of_memory");
  REQUIRE(WaitFor([] { return g_exit_calls == 1 && g_initialized && g_init_calls == 2; }));
  Send(Frame(usb::Opcode::kPing, ""));
  REQUIRE(Receive().status == usb::Status::kOk);
}

TEST_CASE_METHOD(Fixture, "USB host autosuspend preserves an idle framing session") {
  REQUIRE(R_SUCCEEDED(server_.Start()));
  REQUIRE(WaitFor([] { return g_read_calls > 0; }));
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_bus_suspended = true;
  }
  {
    std::unique_lock<std::mutex> lock(g_mutex);
    REQUIRE_FALSE(g_changed.wait_for(lock, 300ms, [] { return g_exit_calls > 0; }));
    g_bus_suspended = false;
  }
  Send(Frame(usb::Opcode::kPing, ""));
  REQUIRE(Receive().status == usb::Status::kOk);
}

TEST_CASE_METHOD(Fixture, "USB rejects oversized RPC responses without losing framing") {
  mock::g_dispatch_result = {{"result", std::string(usb::kMaxResponseSize, 'x')}};
  REQUIRE(R_SUCCEEDED(server_.Start()));
  Send(Frame(usb::Opcode::kMcpRpc, R"({"jsonrpc":"2.0","id":1,"method":"ping"})"));
  const auto reply = Receive();
  REQUIRE(reply.status == usb::Status::kError);
  REQUIRE(nlohmann::json::parse(reply.body)["error"] == "response_too_large");
  Send(Frame(usb::Opcode::kPing, ""));
  REQUIRE(Receive().status == usb::Status::kOk);
}

TEST_CASE_METHOD(Fixture, "USB cancels a request waiting for service access on sleep") {
  REQUIRE(R_SUCCEEDED(server_.Start()));
  std::unique_lock<std::recursive_mutex> request_lock(services::RequestMutex());
  Send(Frame(usb::Opcode::kMcpRpc, R"({"jsonrpc":"2.0","id":1,"method":"ping"})"));
  REQUIRE(WaitFor([] { return g_read_calls > 1 && g_input.empty(); }));
  server_.Suspend();
  REQUIRE(WaitFor([] { return g_exit_calls == 1; }));
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    REQUIRE(g_output.empty());
  }
  request_lock.unlock();
  server_.Resume();
  REQUIRE(WaitFor([] { return g_initialized && g_init_calls == 2; }));
  Send(Frame(usb::Opcode::kPing, ""));
  REQUIRE(Receive().status == usb::Status::kOk);
}

TEST_CASE_METHOD(Fixture, "USB replaces invalid UTF-8 in RPC responses without losing framing") {
  mock::g_dispatch_result = {
      {"jsonrpc", "2.0"}, {"id", 1},
      {"result", {{"text", std::string("usb\xff\xfetext")}}}};
  REQUIRE(R_SUCCEEDED(server_.Start()));
  Send(Frame(usb::Opcode::kMcpRpc, R"({"jsonrpc":"2.0","id":1,"method":"ping"})"));
  const auto reply = Receive();
  REQUIRE(reply.status == usb::Status::kOk);
  const std::string text = nlohmann::json::parse(reply.body)["result"]["text"];
  REQUIRE(text.find("\xEF\xBF\xBD") != std::string::npos);
  REQUIRE(text.find("usb") != std::string::npos);
  REQUIRE(text.find("text") != std::string::npos);
  Send(Frame(usb::Opcode::kPing, ""));
  REQUIRE(Receive().status == usb::Status::kOk);
}
