# NX-MCP

A Nintendo Switch and Nintendo Switch 2 [sysmodule](https://switchbrew.org/wiki/Services_API) that hosts a [Model Context Protocol (MCP)](https://modelcontextprotocol.io/) server, letting an LLM control and inspect the console remotely over WiFi or USB.

The primary use case is **game and software development**: deploy builds to the SD card, launch and kill titles, inspect running processes, manipulate save data, send controller input to drive test scenarios, and capture screenshots - all from the same AI coding session producing the code. Connect Claude Code (or any MCP client) to your Switch and close the loop between writing code and seeing it run on hardware.

With the context NX-MCP provides, AI agents can autonomously pull crash reports, analyse the stack trace and register state, cross-reference your source and map file, and suggest a fix.

**Quick links:** [Installation](#installation) · [Setting up over WiFi](#setting-up-over-wifi) · [Setting up over USB](#setting-up-over-usb) · [Available Tools](#available-tools) · [File Transfer](#file-transfer) · [Building from Source](#building-from-source) · [Adding a Tool](#adding-a-tool)

## Installation

1. Download `launcher.nro` from the [latest release](https://github.com/CompSciOrBust/NX-MCP/releases/latest).
2. Copy it to your Switch's SD card under `switch/`.
3. Launch it and press **Install**.
4. Optionally press **Auto-start** to enable auto-start on boot.

## Setting up over WiFi

The default HTTP listen port is **57331**. If you change it in the module settings, substitute the configured port in the examples below. The module supports the modern `2026-07-28` protocol version as well as the `2025-11-25` and `2025-06-18` legacy versions.

For Claude Code:
```
claude mcp add --transport http nx-mcp http://<switch-ip>:57331/mcp
```

For Codex:
```
codex mcp add nx-mcp --url http://<switch-ip>:57331/mcp
```

For Amazon Kiro:
```
kiro-cli mcp add --name nx-mcp --url http://<switch-ip>:57331/mcp
```

For Google Antigravity, open **Plugins > Installed > MCP Servers > Add MCP Server (+) > + Custom** in the Antigravity App and enter `http://<switch-ip>:57331/mcp` as the **Server URL**.

For other tools, ask the AI how to adapt the above for itself.

## Setting up over USB

Connect the Switch to your computer with a USB data cable while the sysmodule is running. The MCP client connects to the Switch through a local Python bridge using the stdio transport.

Download `usb_bridge.py` from the [latest release](https://github.com/CompSciOrBust/NX-MCP/releases/latest) and install PyUSB. PyUSB also requires a libusb backend on the host.

```sh
python3 -m pip install pyusb
```

In the examples below, replace `/absolute/path/to/usb_bridge.py` with the location of the downloaded script. If you installed PyUSB in a virtual environment, use that environment's Python executable in place of `python3`.

For Claude Code:

```sh
claude mcp add --transport stdio nx-mcp-usb -- python3 "/absolute/path/to/usb_bridge.py"
```

[Claude Code MCP documentation](https://code.claude.com/docs/en/mcp)

For Codex:

```sh
codex mcp add nx-mcp-usb -- python3 "/absolute/path/to/usb_bridge.py"
```

For Amazon Kiro:

```sh
kiro-cli mcp add --name nx-mcp-usb --command python3 --args "/absolute/path/to/usb_bridge.py"
```

[Kiro CLI MCP documentation](https://kiro.dev/docs/cli/reference/cli-commands/)

For Google Antigravity, use the Antigravity CLI:

```sh
agy mcp add --type stdio nx-mcp-usb python3 "/absolute/path/to/usb_bridge.py"
```

[Google Antigravity MCP documentation](https://antigravity.google/docs/mcp/)

For other MCP clients, configure a local stdio server with `python3` as the command and the absolute path to `usb_bridge.py` as its argument.

USB MCP requests are limited to 256 KiB and responses to 4 MiB. USB works independently of the HTTP listener, and the two transports serialize access to tools and file transfers. The streaming `/fs/` endpoints still use HTTP. The bridge defaults to a 120-second timeout per USB response read, which can be adjusted with `--response-timeout-ms` for longer tool calls.

## Available Tools

### Input
| Tool | Description | Switch 1 | Switch 2 |
|------|-------------|----------|----------|
| `hid_press_buttons` | Inject virtual controller input — hold buttons/sticks for a duration | Yes | Yes |
| `hid_sequence` | Execute a multi-step input sequence in a single call | Yes | Yes |
| `hid_touch` | Tap the touchscreen at given coordinates (1280×720, supports multi-touch) | Yes | Yes |
| `hid_swipe` | Drag across the screen from one point to another | Yes | Yes |

### Screenshot
| Tool | Description | Switch 1 | Switch 2 |
|------|-------------|----------|----------|
| `screenshot` | Capture a JPEG screenshot of the Switch display, returned as an image | Yes | Yes |

### Filesystem
| Tool | Description | Switch 1 | Switch 2 |
|------|-------------|----------|----------|
| `fs_list_dir` | List directory contents on the SD card | Yes | Yes |
| `fs_read_file` | Read UTF-8 text content (up to 64 KB per call); binary files return an error, use `/fs/download` | Yes | Yes |
| `fs_write_file` | Write UTF-8 text to a file, overwriting existing content; optionally create missing parent directories | Yes | Yes |
| `fs_delete` | Delete a file or empty directory | Yes | Yes |
| `fs_mkdir` | Create a directory, optionally creating missing parent directories | Yes | Yes |
| `fs_rename` | Rename or move a file or directory using `source` and `dest` paths; set `create_parents` to `true` to create missing destination parent directories. An existing destination may be replaced | Yes | Yes |
| `fs_crc32` | Compute the CRC32 checksum of a file using hardware acceleration | Yes | Yes |
| `fs_zip` | Create a zip archive from a file or directory (recursive), optionally creating missing destination parent directories | Yes | Yes |
| `fs_unzip` | Extract a zip archive to a directory, preserving structure | Yes | Yes |
| `fs_head` | Read the first `N` lines (default 20) or `N` bytes of a file | Yes | Yes |
| `fs_tail` | Read the last `N` lines (default 20) or `N` bytes of a file | Yes | Yes |
| `fs_grep` | Stream-search a file for a string, returning matching snippets with surrounding context and byte offsets | Yes | Yes |
| `fs_replace` | Perform in-place search-and-replace on a text file (up to 1 MB) | Yes | Yes |

For `fs_write_file`, `fs_mkdir`, `fs_rename`, and `fs_zip`, set the optional boolean `create_parents` to `true` to create missing parent directories. It defaults to `false`.

### Processes
| Tool | Description | Switch 1 | Switch 2 |
|------|-------------|----------|----------|
| `pm_list_processes` | All running processes with PIDs, program IDs, and memory pool usage | Yes | No |
| `pm_get_process_info` | Program ID and role for a process by PID | Yes | No |
| `pm_kill` | Terminate a process by PID or program ID | Yes | No |
| `pm_launch` | Launch a program by program ID | Yes | No |
| `plugin_start` | Start an installed kaiHEN native plugin by folder name (`name`), even when auto-start is disabled | No | Yes |

### Debug
| Tool | Description | Switch 1 | Switch 2 |
|------|-------------|----------|----------|
| `debug_attach` | Attach the kernel debugger to a process by PID — pauses it immediately and returns all thread registers | Yes | No |
| `debug_detach` | Close the debug session and detach; the process resumes automatically | Yes | No |
| `debug_pause` | Break the attached process and return register state of all threads | Yes | No |
| `debug_resume` | Resume the attached process; debug session stays active for further inspection | Yes | No |
| `debug_get_threads` | List all threads with full CPU register context (PC, SP, LR, x0–x28); optionally filter by thread ID | Yes | No |
| `debug_get_registers` | Get full CPU register context (x0–x28, fp, lr, sp, pc, psr) for a specific thread | Yes | No |
| `debug_set_registers` | Write CPU registers for a specific thread; process must be paused | Yes | No |
| `debug_get_events` | Return debug events captured at attach/pause — exception type and fault address for crash diagnosis | Yes | No |
| `debug_read_memory` | Read up to 4096 bytes from the attached process as a hex dump; works while running or paused | Yes | No |
| `debug_write_memory` | Write bytes to the attached process's memory | Yes | No |
| `debug_query_memory` | Walk the process memory map from an address, returning up to 64 regions with type and permissions | Yes | No |
| `debug_copy_memory` | Copy up to 1 MB within the process entirely on-device (no data passes through the model's context) | Yes | No |
| `debug_fill_memory` | Fill a memory range with a repeated byte pattern — up to 1 MB per call | Yes | No |
| `debug_backtrace` | Walk the ARM64 call stack via frame pointer chain with offsets relative to code region base | Yes | No |
| `debug_dump_code` | Dump all executable code regions to `sdmc:/dumps/<pid>/` as flat binaries named by base address | Yes | No |
| `dump_exefs` | Dump an installed program’s ExeFS to the SD card by program ID, including executable modules and `main.npdm` | No | Yes |
| `debug_dump_region` | Dump an arbitrary memory region to the SD card; unreadable subregions are zero-filled | Yes | No |
| `debug_value_scan` | Cheat-engine style value scanner — `start` scans all readable memory for a value, `filter` narrows existing candidates | Yes | No |
| `debug_scan_clear` | Discard all candidates stored by `debug_value_scan` to start a fresh scan | Yes | No |

### Save Data
| Tool | Description | Switch 1 | Switch 2 |
|------|-------------|----------|----------|
| `list_installed_games` | All installed titles and game cards with title IDs and names | Yes | Yes |
| `list_save_data` | Save data containers, filterable by type (`account`, `device`, `bcat`) and/or title ID | Yes | Yes |
| `mount_save` | Mount a save container so it's accessible via the `fs_*` tools | Yes | Yes |
| `unmount_save` | Unmount a previously mounted save container | Yes | Yes |

### IPC
| Tool | Description | Switch 1 | Switch 2 |
|------|-------------|----------|----------|
| `ipc_call` | Send a raw CMIF IPC command to any named system service — supply inline data, send/receive buffer descriptors, and optional output handle slots; returns hex-encoded inline output, buffer contents, and handle values | Yes | Yes |
| `ipc_close` | Close a kernel session handle previously obtained from `ipc_call` `out_handles` | Yes | Yes |

### Packages
| Tool | Description | Switch 1 | Switch 2 |
|------|-------------|----------|----------|
| `nsp_install` | Install an NSP from the SD card into NCM content storage (`sd` or `nand` target; title-key encrypted NSPs not supported) | Yes | No |

### Network
| Tool | Description | Switch 1 | Switch 2 |
|------|-------------|----------|----------|
| `get_module_port` | Running module’s configured HTTP port and whether networking is enabled; saved settings take effect after restart | Yes | Yes |
| `get_network_status` | Wireless enabled state, connection type and status, Wi-Fi signal bars, and IPv4 address; unavailable fields are null with service errors | Yes | Yes |
| `airplane_mode` | Enable or disable airplane mode with `enabled`, or omit it to toggle; enabling may disconnect Wi-Fi clients | Yes | Yes |
| `download_file` | Download a file from an HTTP/HTTPS URL to the device filesystem, with optional custom request `headers` | Yes | Yes |

### System
| Tool | Description | Switch 1 | Switch 2 |
|------|-------------|----------|----------|
| `get_system_info` | Firmware version, hardware type, system tick, Atmosphère version and emuMMC status (Switch 1), or kaiHEN protocol version (Switch 2) | Yes | Yes |
| `list_accounts` | All user accounts with UIDs and nicknames | Yes | Yes |
| `power` | Reboot or shut down the console | Yes | Yes |
| `keep_awake` | Temporarily prevent auto-sleep (`enable` / `disable` / `status`); resets when the module stops or the console reboots | Yes | Yes |
| `time_get` | Get the console's current system clock (POSIX timestamp + UTC) and timezone | Yes | Yes |
| `time_set` | Set the console's system clock (POSIX timestamp) and/or timezone | Yes | Yes |

## File Transfer

`fs_read_file` returns UTF-8 text only and rejects binary or invalid-UTF-8 files with `isError`; `fs_write_file` writes UTF-8 text. Both pass content through the MCP response, which loads it into the LLM's context. For large files — binaries, assets, compiled builds — use these plain HTTP endpoints instead to transfer data directly without consuming context:

| Method | Path | Description | Switch 1 | Switch 2 |
|--------|------|-------------|----------|----------|
| `GET` | `/fs/download?path=<sdmc_path>` | Stream a file from the SD card | Yes | Yes |
| `PUT` or `POST` | `/fs/upload?path=<sdmc_path>` | Stream a file to the SD card | Yes | Yes |
| `PUT` or `POST` | `/fs/install/nsp?storage=<sd\|nand>` | Stream an NSP body directly into NCM content storage — no SD staging needed; `storage` defaults to `sd` | Yes | No |

`/fs/install/nsp` requires a `Content-Length` header and returns JSON:

```json
{"success": true}
{"success": false, "error": "<code>"}
```

Error codes: `invalid_pfs0`, `too_many_files`, `nca_install_failed`, `cnmt_missing`, `cnmt_read_failed`, `cnmt_register_failed`, `record_failed`, `network_error`.

## Launcher

The launcher NRO is a homebrew front-end for managing the sysmodule. It shows the console's IP and MCP port, as well as providing a user interface for interacting with it.

- **Settings** — configure the sysmodule.
- **Restart Module** — terminate and re-launch the sysmodule.
- **Kill Module** — terminate without re-launching.
- **Auto-start** — control whether the module auto-starts on boot.

It also hosts an upload server on port **7332** for pushing sysmodule updates over the air (see [Building from Source](#building-from-source)).

## Building from Source

Requires [devkitPro](https://devkitpro.org/) with devkitA64 and libnx.

```sh
git clone --recurse-submodules https://github.com/CompSciOrBust/NX-MCP
cd NX-MCP
cd launcher && make
```

The output is `launcher/launcher.nro`. Building the launcher also builds `server/exefs.nsp` and bundles it inside the NRO.

The launcher needs these devkitPro portlibs: `switch-zlib switch-bzip2 switch-freetype switch-harfbuzz switch-libpng switch-glfw switch-mesa switch-libdrm_nouveau switch-glad switch-pkg-config`.

### Continuous integration

`.github/workflows/build.yml` runs the host tests and builds the launcher and server on every push and pull request. The `nx-mcp` artifact contains `launcher.nro` and `exefs.nsp`.

### Updating the sysmodule over the air

With the launcher open on the Switch, rebuild the server and upload it from the repository root:

```sh
make -C server
curl -fsS -X POST http://<switch-ip>:7332 --data-binary @server/exefs.nsp && echo "upload OK"
```

The launcher's upload server receives the file and restarts the module automatically.

## Project Structure

```
server/          — MCP sysmodule (builds to exefs.nsp)
  main.cpp       — sysmodule entry point
  http/          — custom synchronous BSD-socket HTTP server
  controllers/   — HTTP request routing
  services/      — business logic
  tools/         — MCP tool implementations
  ipc/           — CMIF IPC service (nx:mcp, used by the launcher)
launcher/        — Homebrew NRO front-end
vendor/          — Git submodules
```

## Adding a Tool

1. Create `server/tools/my_tool.hpp` — subclass `tools::Tool`, declare `Name`, `Description`, `InputSchema`, `Execute`.
2. Create `server/tools/my_tool.cpp` — implement the methods and self-register:
   ```cpp
   static bool kRegistered =
       tools::ToolRegistry::Instance().Register(std::make_unique<MyTool>());
   ```
3. Rebuild — the Makefile auto-discovers all `.cpp` files in `server/tools/`.

## Running Tests

```sh
cd server/tests && make run
```

Tests use Catch2 v2. Each test file compiles only the translation units it needs; `ToolRegistry::Clear()` resets state between cases.
