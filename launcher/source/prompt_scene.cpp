#include "scenes.hpp"

#include <cstdio>

#include "module.hpp"
#include "network.hpp"

namespace ui {

namespace {

class PromptScene : public Scene {
 public:
  PromptScene(LauncherState& state, bool update)
      : Scene(state), update_(update) {
    AddHeader("NX-MCP Launcher", update ? "Module update" : "First-time setup");
    AddPanel(64, 164, 1152, 425);
    AddLabel(update ? "Module update available" : "Module not installed",
             kHeadingFont, 640, 251);

    char version[128];
    if (update) {
      const auto& current = state.module.version;
      snprintf(version, sizeof(version),
               "Running v%u.%u.%u  |  Bundled v%u.%u.%u",
               current.major_, current.minor_, current.patch_,
               kExpectedVersion.major_, kExpectedVersion.minor_,
               kExpectedVersion.patch_);
    } else {
      snprintf(version, sizeof(version), "Install the bundled module to the SD card.");
    }
    AddLabel(version, kBodyFont, 640, 315, kMutedColor);

    AddButton(update ? "Update" : "Install", 640, 405, 490, 80,
              [this] { Install(); });
    AddButton(update ? "Skip" : "Exit", 640, 515, 490, 80,
              [this] { Back(); });
    status_label_ = AddLabel("", kBodyFont, 640, 615, kWarningColor);
    AddFooter("A  Select     D-Pad  Navigate     B  Back     +  Exit");
  }

 private:
  void Back() override {
    RequestScene(update_ ? SceneId::kHome : SceneId::kExit);
  }

  void Install() {
    status_label_->SetText("Installing...");
    Arriba::drawFrame();
    if (!InstallModule()) {
      status_label_->SetText("Install failed. Please try again.");
      return;
    }

    #ifdef __SWITCH2__
    state_.status = ModuleRestart();
    #else
    state_.status = update_ ? ModuleRestart() : "Module installed";
    #endif
    state_.module = QueryModuleInfo();
    RequestScene(SceneId::kHome);
  }

  bool update_;
  Label* status_label_;
};

}  // namespace

std::unique_ptr<Scene> MakePromptScene(LauncherState& state, bool update) {
  return std::make_unique<PromptScene>(state, update);
}

}  // namespace ui
