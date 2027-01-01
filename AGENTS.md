# NX-MCP Agent Guide

## C++ Style

This project follows [Google's C++ Style Guide](https://google.github.io/styleguide/cppguide.html). Key conventions:

- Types (classes, structs, enums): `PascalCase`
- Functions and methods: `PascalCase`
- Local variables and parameters: `snake_case`
- Non-static member variables: `snake_case_` (trailing underscore)
- Constants (`constexpr`, `const`, enumerators): `kCamelCase`
- Namespaces: `lowercase`
- Indentation: 2 spaces
- No magic numbers — use named `constexpr` constants instead

## Project Structure

### `server/`

Contains the MCP (Model Context Protocol) server, which runs as a Nintendo Switch sysmodule. The architecture separates transports, controllers, services, and tools:

- **HTTP layer** (`server/http/`) — custom synchronous BSD-socket TCP server (`socket_server.cpp`). `App` owns the `SocketServer` and routes `/mcp` and `/ping` through the normal controller dispatch loop, and `/fs/` directly to `FileTransferController` before body buffering occurs.
- **USB layer** (`server/usb/`) — asynchronous libnx USB bulk transport. `UsbServer` owns its worker thread, USB lifecycle, framing, and page-aligned I/O buffer. It delegates MCP requests to the same service as HTTP.
- **Controllers** (`server/controllers/`) — one class per route group. Each controller parses the HTTP request, delegates to a service, and writes the HTTP response. No business logic lives here. Controllers that stream large responses (e.g. `FileTransferController`) may write directly to the raw socket via `req.fd` and return `Response::Raw()` (status = 0) to suppress the normal `SendResponse` call in `HandleConnection`.
- **Services** (`server/services/`) — business logic. Services are transport-independent and receive and return plain data. `FsService` is a Meyer's singleton that owns the shared 64 KB I/O buffer and all POSIX filesystem primitives (`ReadFile`, `WriteFile`, `StreamRead`, `StreamWrite`, `ListDir`, `MkdirP`, `IsDirectory`, `FileSize`); `FileTransferService`, `NspInstallService`, and the fs tools all delegate to it rather than implementing their own file I/O loops.
- **Tools** (`server/tools/`) — MCP tools. Each tool inherits from `tools::Tool` and self-registers into `ToolRegistry` via a static initializer in its `.cpp`. The service calls tools polymorphically through the registry with no direct knowledge of individual tools.

JSON serialization uses `nlohmann/json` (`vendor/json`). Use `mcp::BuildError` in `server/services/mcp_error.hpp` to construct JSON-RPC error responses.

HTTP and USB share the service-layer request mutex (`server/services/request_mutex.hpp`). `McpRequestHandler::Handle`, `FileTransferService::Download`/`Upload`, and `NspInstallService::Install` acquire it at their entry points to serialize access to tools, service state, and filesystem buffers. The mutex is recursive because MCP tools can call services such as `NspInstallService` while a request is executing. Transport code delegates synchronization to these service entry points.

The entrypoint (`server/main.cpp`) uses the standard libnx sysmodule pattern: `__appInit` initializes services (`smInitialize`, `setsysInitialize` to set the host version, `fsInitialize`/`fsdevMountSdmc`). `main` starts the IPC thread, waits until qlaunch is running (boot2 launches the module while the system is still booting, and bringing up bsd/hid that early was observed to stall the boot by about a minute), then calls `socketInitialize`, registers the PSC power module (`services/power_monitor.cpp`, which suspends `SocketServer` and flags `keep_awake` as paused before sleep, and resumes both on wake) and runs `App::Run()`. `__appExit` tears down in reverse order: `keep_awake::Exit`, `led::Exit`, `fsdevUnmountAll`/`fsExit`, `socketExit`, `smExit`. sm is kept open for the module lifetime so tools can call service init functions at runtime. Do not add service initialization to `__appInit`; `hid:sys` is opened lazily by `led_notif.cpp`, and `idle:sys` by `keep_awake.cpp`.
Protocol version strings live in `server/mcp_versions.hpp` (`mcp::kVersion = "2026-07-28"`, `mcp::kLegacyVersions = {"2025-11-25", "2025-06-18"}`). Do not hardcode version strings elsewhere.

The entrypoint (`server/main.cpp`) uses the standard libnx sysmodule pattern: `__appInit` initializes services (`smInitialize`, `setsysInitialize` to set the host version, `fsInitialize`/`fsdevMountSdmc`). `main` loads the configuration, starts the IPC thread, and waits until qlaunch is running (boot2 launches the module while the system is still booting, and bringing up bsd/hid that early was observed to stall the boot by about a minute), then initializes LED notifications, constructs the configured transport servers, and registers the PSC power module (`services/power_monitor.cpp`) with suspend/resume callbacks for the enabled transports. It starts the USB worker if enabled before retrying `socketInitialize` and running `App::Run()` if networking is enabled. USB therefore operates independently of network initialization. `__appExit` tears down in reverse order: `fsdevUnmountAll`/`fsExit`, `socketExit`, `smExit`. sm is kept open for the module lifetime so tools can call service init functions at runtime. Do not add service initialization to `__appInit`; `hid:sys` is opened lazily by `led_notif.cpp`.

Build with `make` from the `server/` directory. The output is `server/exefs.nsp`. The HTTP server listens on the configured port (default **57331**).

#### IPC Service

`server/ipc/` implements a minimal CMIF server that runs on a dedicated thread alongside the HTTP and USB transports.

`ipc::StartIpcThread(config)` is called from `main` before either transport starts. It registers the `nx:mcp` system service with `sm` and then loops on `svcReplyAndReceive`, accepting up to 4 concurrent sessions.

The IPC service handles two commands:

| Command ID | Name | Returns |
|---|---|---|
| `0` | `GetVersion` | `mcp::Version` (`mcp::kServerVersionInfo`) |
| `1` | `GetConfig` | `mcp::ServerConfig` (the configuration loaded at startup) |

The launcher queries both commands via `serviceDispatchOut` in `launcher/source/version.cpp` to display module status, version, and active settings.

#### MCP Protocol

The server is **dual-era**, supporting both:

- **Modern** (`2026-07-28`) — stateless, per-request `_meta`
- **Legacy** (`2025-11-25` and `2025-06-18`) — session-based `initialize` handshake (used by Claude Code)

**Era detection** lives in `services::McpRequestHandler`. Both `McpController` and `UsbServer` delegate JSON parsing, request validation, notification handling, and dispatch to this service. It detects modern requests when `params._meta` contains `io.modelcontextprotocol/protocolVersion`:

- **Modern path** — validates the protocol version against `mcp::kVersion` and requires `clientCapabilities`. Wrong version returns JSON-RPC error `-32022` (`UnsupportedProtocolVersionError`).
- **Legacy path** — no `_meta` required. `McpService::HandleInitialize` negotiates the requested version against `mcp::kLegacyVersions`, falling back to the first supported legacy version.

Valid requests without an `id` are notifications and have no response body. `McpRequestHandler::Handle` returns a `RequestResult` containing a status (`kOk`, `kBusy`, or `kCancelled`) and an optional serialized response body. USB supplies a cancellation predicate while waiting for the shared service lock. The wait polls every 100 ms and times out after 30 seconds. HTTP uses blocking acquisition.

For HTTP, `POST /mcp` returns status 200 for JSON-RPC responses (including errors) and 204 for notifications. `OPTIONS /mcp` returns 204 and `GET /mcp` returns 405.

#### USB Transport

`server/usb/usb_protocol.hpp` defines the 12-byte little-endian request and response headers. Both carry the `NXMC` magic and a payload length. Requests contain an opcode (`kMcpRpc` or `kPing`) and responses contain a status (`kOk`, `kNoContent`, or `kError`). MCP JSON-RPC errors use `kOk` with the serialized error response. Notifications use `kNoContent` with an empty body. `kError` carries transport errors.

Request bodies are limited to 256 KiB and response bodies to 4 MiB. Keep framing constants in sync with `scripts/usb_bridge.py`. The bridge forwards newline-delimited stdio JSON-RPC messages over a USB bulk IN/OUT interface using PyUSB, and omits notification responses from stdout. The streaming file-transfer endpoints remain HTTP-only.

`UsbServer` owns a page-aligned 4 KiB I/O buffer as an instance member, reused for partial asynchronous reads and writes. The worker exclusively calls `usbCommsInitialize` and `usbCommsExit`. Suspend/resume callbacks update atomic state and the session generation so a pending transfer or lock wait can be cancelled. The worker closes the USB session before reusing the buffer after cancellation, disconnect, or framing failure, then retries initialization as needed. An idle header read may wait indefinitely while the USB connection is active.

#### File Transfer

Three streaming endpoints live under `/fs/`. They bypass the body-buffering path in `App` so files of any size are streamed through `FsService`'s 64 KB I/O buffer (a singleton instance member — never allocated on the stack or per-request):

| Method | Path | Description |
|---|---|---|
| `GET` | `/fs/download?path=<sdmc_path>` | Stream a file from the SD card to the client |
| `PUT` | `/fs/upload?path=<sdmc_path>` | Stream a file from the client to the SD card |
| `PUT` | `/fs/install/nsp?storage=sd\|nand` | Stream-install an NSP directly into NCM content storage |

`FileTransferController` handles all three routes. Download/upload use `FileTransferService` with callback lambdas. The NSP installer uses `NspInstallService`, which parses the PFS0 container header in memory as bytes arrive and writes each NCA directly to an NCM placeholder — the full NSP is never written to the SD card.

`/fs/install/nsp` query params:
- `storage=sd` (default) — installs to `NcmStorageId_SdCard`
- `storage=nand` — installs to `NcmStorageId_BuiltInUser`

Response body is always JSON: `{"success":true}` or `{"success":false,"error":"<reason>"}`. Error values: `invalid_pfs0`, `too_many_files`, `nca_install_failed`, `cnmt_missing`, `cnmt_read_failed`, `cnmt_register_failed`, `record_failed`, `network_error`.

`NspInstallService::Install` streams the PFS0 in a single pass: reads the header + entry table + string table up front (the full manifest is at the front of every NSP), then installs each NCA to an NCM placeholder in order. After all NCAs are written, it reads the CNMT from the `.cnmt.nca` placeholder via `fsOpenFileSystemWithId(FsFileSystemType_ContentMeta)` (no manual crypto needed), constructs the content meta blob for `ncmContentMetaDatabaseSet`, and pushes an NS application record so the title appears in HOME. Ticket (`.tik`) and cert files are drained and discarded.

Known limitations: NCAs using RightsId (title-key) encryption that require a ticket will fail at `cnmt_read_failed` because the system cannot open the CNMT NCA without the title key. Non-standard homebrew-generated NCAs (e.g. NSP forwarders built with custom tooling) may also fail for the same reason.

`FileTransferController` captures `req.fd` in lambdas passed to the services. Download uses `on_ready(size)` to write HTTP response headers directly to the socket then streams the body; it returns `Response::Raw()` so `HandleConnection` skips `SendResponse`. Upload and NSP install return normal `Response::Ok` JSON after completion.

#### Tools

Tools inherit from `tools::Tool` and return `tools::ToolResult`:

```cpp
struct ToolResult {
  std::string text;
  bool is_error = false;
  std::string image_data;  // non-empty → return image content instead of text
  std::string image_mime;
};
```

Set `is_error = true` for tool-level errors (bad arguments, resource not found, etc.). `McpService` propagates this as `isError` in the MCP result content block. If `image_data` is non-empty, `McpService` emits an `image` content block (`data` + `mimeType`) instead of a `text` block. Unhandled exceptions thrown by `Execute` are caught by `McpService` and returned as `is_error = true` results — they do not crash the server.

#### Adding a Tool

1. Create `server/tools/my_tool.hpp` — subclass `tools::Tool`, declare `Name`, `Description`, `InputSchema`, `Execute`.
2. Create `server/tools/my_tool.cpp` — implement the methods and add:
   ```cpp
   static bool kRegistered =
       tools::ToolRegistry::Instance().Register(std::make_unique<MyTool>());
   ```

The Makefile auto-discovers all `.cpp` files in `server/tools/` — no Makefile change needed. Multiple tool classes can share one `.cpp` (e.g. `hid_input_tools.cpp` contains four classes that share internal helpers).

### `server/tests/`

Tests use **Catch2 v2** (`vendor/catch2/catch.hpp`). Run with `make run` from `server/tests/`.

Each test binary is self-contained — it compiles only the translation units it needs. Tool auto-registrations are excluded so the registry starts empty. `ToolRegistry::Clear()` is called in a fixture to reset state between test cases.

#### Directory structure

```
server/tests/
  Makefile
  controllers/   — test_<controller>.cpp for each controller
  services/      — test_<service>.cpp and mock_<service>.cpp
  tools/         — test_<tool_or_registry>.cpp
  usb/           — test_usb_server.cpp and fake switch.h
```

#### Mock services

Switch-dependent services and services with platform-specific dependencies (e.g. `FileTransferService`, `NspInstallService`) can be replaced in host tests. Instead, a `mock_<service>.cpp` in `tests/services/` provides a test-only implementation of the same class without the Switch SDK dependency. The mock stores call arguments in `namespace mock` globals and returns a configurable status. Controller tests `extern`-declare those globals to inspect and configure them.

Services that wrap a Switch service keep their decision logic in a `switch.h`-free header so it can be tested directly (e.g. `keep_awake_core.hpp`, covered by `tests/services/test_keep_awake_core.cpp`). Services with no Switch SDK dependency are tested directly using the real implementation. This includes `McpService` and `FsService` — `FsService` depends only on POSIX headers (`<cstdio>`, `<dirent.h>`, `<sys/stat.h>`) and compiles on the host without mocking.

USB tests compile the real `UsbServer` and `McpRequestHandler` against the fake USB and thread primitives in `tests/usb/` and the mock MCP service. They cover partial transfers, framing, request serialization, cancellation during sleep, reconnect recovery, and response size limits.

#### Adding tests

- **Controller tests**: add `test_<controller>.cpp` under `tests/controllers/`. If the controller's service depends on `switch.h`, also add `mock_<service>.cpp` under `tests/services/`. Add a new `run_<name>_tests` target to the Makefile linking the test file, the controller `.cpp`, and the mock (or real) service `.cpp`.
- **Service tests**: add `test_<service>.cpp` under `tests/services/`. Link the real service `.cpp` and any dependencies (e.g. `tool_registry.cpp`).
- **Tool tests**: add `test_<tool>.cpp` under `tests/tools/`. Link the tool's `.cpp` alongside `tool_registry.cpp`.

### `launcher/`

A Nintendo Switch homebrew app (NRO) built with the **Arriba** UI framework (`vendor/Arriba`). It acts as a front-end for installing and managing the NX-MCP sysmodule.

**Startup flow:**
1. Loads the shared configuration and checks for the sysmodule NSP at `sdmc:/atmosphere/contents/4200000000057331/exefs.nsp`.
2. If absent, shows an install prompt that copies `exefs.nsp` from the launcher's own RomFS (bundled at build time).
3. Prompts for an update when the running module reports a different version, then shows the main UI.

**Scenes** — `ui.cpp` owns the application loop, scene transitions, status polling, and upload server. Each screen derives from `ui::Scene` (`scene.hpp`), owns its Arriba widgets, and queues button actions for execution between frames. The home and settings scenes are implemented in `home_scene.cpp` and `settings_scene.cpp`. The install/update prompts share `prompt_scene.cpp`.

**Main UI** — four buttons driven by DPad + A:
- **Settings** — opens the transport configuration editor.
- **Restart Module** — terminates then re-launches the sysmodule via `pmshell`.
- **Kill Module** — terminates the sysmodule without re-launching.
- **Toggle Boot2 Flag** — creates or removes `sdmc:/atmosphere/contents/4200000000057331/flags/boot2.flag`, which controls whether Atmosphere auto-starts the module on boot.

The screen also shows the module version, active transport settings, the console's local IP, the configured MCP port (default `57331`), and upload port (`7332`).

The settings scene edits the saved configuration, shows each setting's active value from IPC, and saves only when the user selects **Save settings**. Changes take effect on the next module restart. Its setting definitions are in `kSettings` in `settings_scene.cpp`. Each definition supplies a display value, an edit action, and a comparison function; the `ToggleSetting` helper creates these for Boolean fields. The scene reuses up to three visible rows and automatically adds page navigation when more settings are available. The comparison functions also drive unsaved-change and restart indicators.

Buttons use a launcher-specific fragment shader in `launcher/shaders/ButtonFragment.glsl`, copied into RomFS at build time. The shared scene button style uses a steady high-contrast border to identify the focused control.

**Upload server** — listens on TCP port `7332` for a raw HTTP PUT/POST carrying a new `exefs.nsp`. On successful receive it writes the file to the SD card path and calls `ModuleRestart`. This enables iterative development without re-running the launcher install flow.

**Build:**
```
make            # from launcher/ — builds launcher.nro
make clean      # removes build/, romfs/, and output binaries
```

The `prepare-romfs` Makefile target runs first: it copies the Arriba and launcher GLSL shaders into `romfs/`, then builds the server (`make` in `../server/`) and copies `server/exefs.nsp` into `romfs/exefs.nsp` so the launcher can bundle and install it.

### `common/`

Shared server and launcher code is compiled into both binaries. `server_config.hpp` defines the fixed-size IPC config response, config schema version, and default HTTP port. `server_config.cpp` loads and saves `sdmc:/config/nx-mcp.json`, with default creation and invalid-field correction on either application's startup. Saving uses a temporary file and a rollback file on filesystems that reject replacing an existing file with rename.

### `scripts/`

`usb_bridge.py` is the host-side stdio-to-USB bridge. It requires Python 3, PyUSB, and a libusb backend. Run its unit tests from the repository root with `python3 -m unittest discover -s scripts/tests`. The tests use fake USB endpoints to verify framing, partial transfers, and error handling without a connected Switch.

### `vendor/`

Git submodules / vendored headers for third-party dependencies:

- `vendor/json` — single-header JSON library (`single_include/nlohmann/json.hpp`)
- `vendor/catch2` — git submodule, Catch2 v2.13.10 (`single_include/catch2/catch.hpp`)
