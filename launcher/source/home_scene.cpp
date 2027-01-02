#include "scenes.hpp"

#include <cstdio>

#include "constants.hpp"
#include "module.hpp"
#include "network.hpp"

namespace ui {

namespace {

class HomeScene : public Scene {
 public:
  explicit HomeScene(LauncherState& state) : Scene(state) {
    AddHeader("NX-MCP Launcher", "Manage the module and its transports");

    constexpr int kLeft = 96;
    AddPanel(64, 164, 650, 425);
    AddLabel("MODULE", kBodyFont, kLeft, 200, kMutedColor, true);
    module_label_ = AddLabel("", kHeadingFont, kLeft, 245, kTextColor, true);
    config_label_ = AddLabel("", kBodyFont, kLeft, 288, kMutedColor, true);
    AddLabel("Network", kHeadingFont, kLeft, 328, kTextColor, true);
    AddLabel("USB", kHeadingFont, kLeft, 369, kTextColor, true);
    network_label_ = AddLabel("", kHeadingFont, 310, 328, kTextColor, true);
    usb_label_ = AddLabel("", kHeadingFont, 310, 369, kTextColor, true);
    pending_label_ = AddLabel("", kBodyFont, kLeft, 409, kWarningColor, true);

    AddPanel(kLeft, 443, 586, 2, {0.25f, 0.30f, 0.37f, 1});
    AddLabel("CONNECTION", kBodyFont, kLeft, 474, kMutedColor, true);
    ip_label_ = AddLabel("", kHeadingFont, kLeft, 515, kTextColor, true);
    upload_label_ = AddLabel("", kBodyFont, kLeft, 552, kMutedColor, true);

    constexpr int kButtonX = 973;
    constexpr int kButtonWidth = 486;
    constexpr int kButtonHeight = 80;
    AddButton("Settings", kButtonX, 204, kButtonWidth, kButtonHeight,
              [this] { RequestScene(SceneId::kSettings); });
    AddButton("Restart Module", kButtonX, 319, kButtonWidth, kButtonHeight,
              [this] {
                state_.status = ModuleRestart();
                state_.module = QueryModuleInfo();
              });
    AddButton("Kill Module", kButtonX, 434, kButtonWidth, kButtonHeight,
              [this] {
                state_.status = ModuleKill();
                state_.module = QueryModuleInfo();
              });
    auto_start_button_ = AddButton("", kButtonX, 549, kButtonWidth, kButtonHeight,
                            [this] {
                              state_.status = ToggleAutoStart();
                              state_.auto_start_enabled = AutoStartEnabled();
                            });

    status_label_ = AddLabel("", kBodyFont, kLeft, 615, kMutedColor, true);
    AddFooter("A  Select     D-Pad  Navigate     +  Exit");
    Refresh();
  }

  void Refresh() override {
    const auto& module = state_.module;
    char version[80];
    if (module.running && module.version_available) {
      snprintf(version, sizeof(version), "Running v%u.%u.%u%s",
               module.version.major_, module.version.minor_,
               module.version.patch_, IsOutdated(module) ? " (outdated)" : "");
    } else {
      snprintf(version, sizeof(version), module.running ? "Running (IPC unavailable)" : "Stopped");
    }
    module_label_->SetText(version);
    module_label_->setColour(IsOutdated(module) ? kWarningColor :
        (module.running ? kAccentColor : kMutedColor));

    if (module.config_available) {
      config_label_->SetText("Active configuration v" +
                             std::to_string(module.config.version));
      network_label_->SetText(ModeText(module.config.network));
      usb_label_->SetText(ModeText(module.config.usb));
    } else {
      config_label_->SetText(module.running ? "Saved config (active unavailable)"
                                             : "Saved configuration");
      network_label_->SetText(ModeText(state_.saved_config.network));
      usb_label_->SetText(ModeText(state_.saved_config.usb));
    }

    network_label_->setColour(
        module.config_available && module.config.network ? kAccentColor : kTextColor);
    usb_label_->setColour(
        module.config_available && module.config.usb ? kAccentColor : kTextColor);
    pending_label_->SetText(module.config_available &&
        !SettingsMatch(module.config, state_.saved_config) ?
        "Saved settings require a restart" : "");

    const uint16_t port = module.config_available ? module.config.port :
        (module.running ? mcp::kDefaultPort : state_.saved_config.port);
    ip_label_->SetText(state_.ip == kUnavailableIp ? "Network unavailable" :
        state_.ip + ":" + std::to_string(port));
    upload_label_->SetText("Remote update port:  " + std::to_string(kUploadPort) +
        (state_.upload_available ? "" : "  (unavailable)"));

    const std::string auto_start = "Auto-start: " + ModeText(state_.auto_start_enabled);
    if (auto_start != auto_start_label_) {
      auto_start_button_->setText(auto_start.c_str());
      auto_start_label_ = auto_start;
    }
    status_label_->SetText(state_.status);
  }

 private:
  void Back() override { RequestScene(SceneId::kExit); }

  Label* module_label_;
  Label* config_label_;
  Label* network_label_;
  Label* usb_label_;
  Label* pending_label_;
  Label* ip_label_;
  Label* upload_label_;
  Label* status_label_;
  Button* auto_start_button_;
  std::string auto_start_label_;
};

}  // namespace

std::unique_ptr<Scene> MakeHomeScene(LauncherState& state) {
  return std::make_unique<HomeScene>(state);
}

}  // namespace ui
