CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra \
            -I.. \
            -I../../common \
            -Iinclude \
            -I../http \
            -I../controllers \
            -I../services \
            -I../tools \
            -I../../vendor/catch2/single_include \
            -I../../vendor/json/single_include

BIN := bin

.PHONY: all clean run

all: $(BIN)/run_tool_registry_tests $(BIN)/run_file_transfer_tests $(BIN)/run_ping_tests $(BIN)/run_mcp_controller_tests $(BIN)/run_mcp_service_tests $(BIN)/run_resource_registry_tests $(BIN)/run_fs_service_tests $(BIN)/run_keep_awake_core_tests $(BIN)/run_download_tool_tests $(BIN)/run_usb_server_tests $(BIN)/run_server_config_tests $(BIN)/run_module_port_tests $(BIN)/run_network_status_tests $(BIN)/run_content_length_tests $(BIN)/run_fs_tools_tests

# ── module port tool ─────────────────────────────────────────────────────────

$(BIN)/run_module_port_tests: build/test_module_port_tool.o build/module_port_tool.o build/tool_registry.o
	@mkdir -p $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $^

build/test_module_port_tool.o: tools/test_module_port_tool.cpp ../services/runtime_config.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

build/module_port_tool.o: ../tools/module_port_tool.cpp ../services/runtime_config.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

# ── network status tool ──────────────────────────────────────────────────────

$(BIN)/run_network_status_tests: build/test_network_status_tool.o build/network_status_tool.o build/tool_registry.o
	@mkdir -p $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $^

build/test_network_status_tool.o: tools/test_network_status_tool.cpp network/switch.h
	@mkdir -p build
	$(CXX) -Inetwork $(CXXFLAGS) -c -o $@ $<

build/network_status_tool.o: ../tools/network_status_tool.cpp network/switch.h
	@mkdir -p build
	$(CXX) -Inetwork $(CXXFLAGS) -c -o $@ $<

# ── tool registry ────────────────────────────────────────────────────────────

$(BIN)/run_tool_registry_tests: build/test_tool_registry.o build/tool_registry.o
	@mkdir -p $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $^

build/test_tool_registry.o: tools/test_tool_registry.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

build/tool_registry.o: ../tools/tool_registry.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

# ── download tool ────────────────────────────────────────────────────────────

$(BIN)/run_download_tool_tests: build/test_download_tool.o build/download_tool.o \
                                build/tool_registry.o build/fs_service.o
	@mkdir -p $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $^ -lcurl

build/test_download_tool.o: tools/test_download_tool.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

build/download_tool.o: ../tools/download_tool.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

# ── file transfer controller ─────────────────────────────────────────────────

$(BIN)/run_file_transfer_tests: build/test_file_transfer_controller.o \
                                build/file_transfer_controller.o \
                                build/mock_file_transfer_service.o
	@mkdir -p $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $^

build/test_file_transfer_controller.o: controllers/test_file_transfer_controller.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

build/file_transfer_controller.o: ../controllers/file_transfer_controller.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

build/mock_file_transfer_service.o: services/mock_file_transfer_service.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

# ── ping controller ──────────────────────────────────────────────────────────

$(BIN)/run_ping_tests: build/test_ping_controller.o build/ping_controller.o
	@mkdir -p $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $^

build/test_ping_controller.o: controllers/test_ping_controller.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

build/ping_controller.o: ../controllers/ping_controller.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

# ── mcp controller ───────────────────────────────────────────────────────────

$(BIN)/run_mcp_controller_tests: build/test_mcp_controller.o \
                                 build/mcp_controller.o \
                                 build/mcp_request_handler.o \
                                 build/mock_mcp_service.o
	@mkdir -p $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $^

build/test_mcp_controller.o: controllers/test_mcp_controller.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

build/mcp_controller.o: ../controllers/mcp_controller.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

build/mcp_request_handler.o: ../services/mcp_request_handler.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

build/mock_mcp_service.o: services/mock_mcp_service.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

# ── usb server ──────────────────────────────────────────────────────────────

$(BIN)/run_usb_server_tests: build/test_usb_server.o build/usb_server.o \
                              build/mcp_request_handler.o build/mock_mcp_service.o
	@mkdir -p $(BIN)
	$(CXX) $(CXXFLAGS) -pthread -o $@ $^

build/test_usb_server.o: usb/test_usb_server.cpp usb/switch.h ../usb/usb_protocol.hpp ../usb/usb_server.hpp
	@mkdir -p build
	$(CXX) -Iusb $(CXXFLAGS) -pthread -c -o $@ $<

build/usb_server.o: ../usb/usb_server.cpp usb/switch.h ../usb/usb_protocol.hpp ../usb/usb_server.hpp
	@mkdir -p build
	$(CXX) -Iusb $(CXXFLAGS) -pthread -c -o $@ $<

# ── mcp service ──────────────────────────────────────────────────────────────

$(BIN)/run_mcp_service_tests: build/test_mcp_service.o build/mcp_service.o build/tool_registry.o \
                              build/resource_registry.o build/stub_led_notif.o
	@mkdir -p $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $^

build/test_mcp_service.o: services/test_mcp_service.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

build/mcp_service.o: ../services/mcp_service.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

build/stub_led_notif.o: services/stub_led_notif.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

# ── fs service ───────────────────────────────────────────────────────────────

$(BIN)/run_fs_service_tests: build/test_fs_service.o build/fs_service.o
	@mkdir -p $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $^

build/test_fs_service.o: services/test_fs_service.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

build/fs_service.o: ../services/fs_service.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

# ── shared server config ─────────────────────────────────────────────────────

$(BIN)/run_server_config_tests: build/test_server_config.o build/server_config.o
	@mkdir -p $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $^

build/test_server_config.o: services/test_server_config.cpp ../../common/server_config.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

build/server_config.o: ../../common/server_config.cpp ../../common/server_config.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

# ── content length ───────────────────────────────────────────────────────────

$(BIN)/run_content_length_tests: build/test_content_length.o
	@mkdir -p $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $^

build/test_content_length.o: controllers/test_content_length.cpp ../http/content_length.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

# ── resource registry ────────────────────────────────────────────────────────

$(BIN)/run_resource_registry_tests: build/test_resource_registry.o build/resource_registry.o
	@mkdir -p $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $^

build/test_resource_registry.o: services/test_resource_registry.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

build/resource_registry.o: ../services/resource_registry.cpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

# ── keep awake core ──────────────────────────────────────────────────────────

$(BIN)/run_keep_awake_core_tests: build/test_keep_awake_core.o
	@mkdir -p $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $^

build/test_keep_awake_core.o: services/test_keep_awake_core.cpp ../services/keep_awake_core.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

# ── fs tools ─────────────────────────────────────────────────────────────────

$(BIN)/run_fs_tools_tests: build/test_fs_tools.o build/fs_tools.o build/fs_service.o \
                           build/tool_registry.o build/mcp_service.o \
                           build/resource_registry.o build/stub_led_notif.o
	@mkdir -p $(BIN)
	$(CXX) $(CXXFLAGS) -o $@ $^ -lminizip -lz

build/test_fs_tools.o: tools/test_fs_tools.cpp ../tools/fs_tools.hpp ../tools/tool_registry.hpp ../services/mcp_service.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

build/fs_tools.o: ../tools/fs_tools.cpp ../tools/fs_tools.hpp ../../common/utf8.hpp
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -c -o $@ $<

# ─────────────────────────────────────────────────────────────────────────────

clean:
	rm -rf build $(BIN)

run: all
	$(BIN)/run_module_port_tests
	$(BIN)/run_network_status_tests
	$(BIN)/run_tool_registry_tests
	$(BIN)/run_file_transfer_tests
	$(BIN)/run_ping_tests
	$(BIN)/run_mcp_controller_tests
	$(BIN)/run_mcp_service_tests
	$(BIN)/run_resource_registry_tests
	$(BIN)/run_fs_service_tests
	$(BIN)/run_keep_awake_core_tests
	$(BIN)/run_download_tool_tests
	$(BIN)/run_usb_server_tests
	$(BIN)/run_server_config_tests
	$(BIN)/run_content_length_tests
	$(BIN)/run_fs_tools_tests
