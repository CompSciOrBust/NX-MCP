#include "ui.hpp"

#include <chrono>
#include <memory>
#include <unistd.h>

#include <arriba.h>
#include <switch.h>

#include "constants.hpp"
#include "module.hpp"
#include "network.hpp"
#include "scenes.hpp"

namespace {

using ui::LauncherState;
using ui::Scene;
using ui::SceneId;

constexpr auto kRefreshInterval = std::chrono::seconds(1);

void OnAppletEvent(AppletHookType type, void* context) {
  if (type == AppletHookType_OnResume) *static_cast<bool*>(context) = true;
}

std::unique_ptr<Scene> CreateScene(SceneId id, LauncherState& state) {
  switch (id) {
    case SceneId::kHome: return ui::MakeHomeScene(state);
    case SceneId::kSettings: return ui::MakeSettingsScene(state);
    case SceneId::kInstall: return ui::MakePromptScene(state, false);
    case SceneId::kUpdate: return ui::MakePromptScene(state, true);
    case SceneId::kExit: return nullptr;
  }
  return nullptr;
}

void RefreshConnection(LauncherState& state, int& upload_fd, bool resumed) {
  const std::string ip = GetLocalIp();
  const bool changed = resumed || ip != state.ip;
  state.ip = ip;

  if (changed && upload_fd >= 0) {
    close(upload_fd);
    upload_fd = -1;
  }
  if (upload_fd < 0 && ip != kUnavailableIp)
    upload_fd = SetupUploadServer();
  state.upload_available = upload_fd >= 0;
}

}  // namespace

void RunUi() {
  Arriba::Colour::neutral = {0.14f, 0.19f, 0.25f, 1};
  Arriba::Colour::highlightA = {0.10f, 0.39f, 0.48f, 1};
  Arriba::Colour::highlightB = {0.10f, 0.48f, 0.54f, 1};
  Arriba::Colour::activatedColour = {0.12f, 0.30f, 0.39f, 1};

  LauncherState state;
  state.saved_config = mcp::LoadConfig();

  if (MigrateLegacyInstall() && InstallModule())
    state.status = ModuleRestart();

  state.module = QueryModuleInfo();
  state.auto_start_enabled = AutoStartEnabled();

  SceneId id = SceneId::kHome;
  if (access(kModulePath, F_OK) != 0) {
    id = SceneId::kInstall;
  } else if (IsOutdated(state.module)) {
    id = SceneId::kUpdate;
  }

  int upload_fd = -1;
  bool resumed = false;
  AppletHookCookie hook_cookie;
  appletHook(&hook_cookie, OnAppletEvent, &resumed);
  auto next_refresh = std::chrono::steady_clock::now();
  auto scene = CreateScene(id, state);

  while (appletMainLoop()) {
    if (auto next = scene->Tick()) {
      if (*next == SceneId::kExit) break;
      id = *next;
      scene.reset();
      if (id == SceneId::kHome) state.saved_config = mcp::LoadConfig();
      scene = CreateScene(id, state);
      next_refresh = std::chrono::steady_clock::now();
    }

    const auto now = std::chrono::steady_clock::now();
    const bool main_scenes = id == SceneId::kHome || id == SceneId::kSettings;
    if (resumed || now >= next_refresh) {
      state.module = QueryModuleInfo();
      state.auto_start_enabled = AutoStartEnabled();
      if (main_scenes) RefreshConnection(state, upload_fd, resumed);
      resumed = false;
      next_refresh = now + kRefreshInterval;
    }

    if (main_scenes) {
      auto result = PollUploadServer(upload_fd, [&] {
        state.status = "Uploading module...";
        scene->Refresh();
        Arriba::drawFrame();
      });
      state.upload_available = upload_fd >= 0;
      if (result == UploadResult::kSuccess) {
        state.status = ModuleRestart();
        state.module = QueryModuleInfo();
      } else if (result == UploadResult::kFailed) {
        state.status = "Module upload failed";
      }
    }

    scene->Refresh();
    Arriba::drawFrame();
  }

  scene.reset();
  appletUnhook(&hook_cookie);
  if (upload_fd >= 0) close(upload_fd);
}
