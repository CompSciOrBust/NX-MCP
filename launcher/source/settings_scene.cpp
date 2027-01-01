#include "scenes.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>
#include <string_view>
#include <switch.h>

namespace ui {

namespace {

enum class EditResult { kChanged, kCancelled, kFailed };

struct Setting {
  const char* title;
  const char* description;
  std::string (*value)(const mcp::ServerConfig&);
  EditResult (*change)(mcp::ServerConfig&);
  bool (*matches)(const mcp::ServerConfig&, const mcp::ServerConfig&);
};

template <auto Field>
constexpr Setting ToggleSetting(const char* title, const char* description) {
  return {
      title, description,
      [](const mcp::ServerConfig& config) { return ModeText(config.*Field); },
      [](mcp::ServerConfig& config) {
        config.*Field = !(config.*Field);
        return EditResult::kChanged;
      },
      [](const mcp::ServerConfig& left, const mcp::ServerConfig& right) {
        return left.*Field == right.*Field;
      }};
}

std::optional<uint16_t> ParsePort(std::string_view text) {
  uint32_t port = 0;
  const auto result = std::from_chars(text.data(), text.data() + text.size(), port);
  if (result.ec != std::errc{} || result.ptr != text.data() + text.size() ||
      !mcp::IsValidPort(port))
    return std::nullopt;
  return static_cast<uint16_t>(port);
}

SwkbdTextCheckResult CheckPort(char* text, size_t size) {
  if (ParsePort(text)) return SwkbdTextCheckResult_OK;
  snprintf(text, size, "Enter a port from 1 to %u.",
           static_cast<unsigned>(mcp::kMaxPort));
  return SwkbdTextCheckResult_Bad;
}

EditResult EditPort(mcp::ServerConfig& config) {
  SwkbdConfig keyboard = {};
  if (R_FAILED(swkbdCreate(&keyboard, 0))) return EditResult::kFailed;

  constexpr uint32_t kMaxPortDigits = 5;
  swkbdConfigMakePresetDefault(&keyboard);
  swkbdConfigSetType(&keyboard, SwkbdType_NumPad);
  swkbdConfigSetTextDrawType(&keyboard, SwkbdTextDrawType_Line);
  swkbdConfigSetHeaderText(&keyboard, "Module port");
  swkbdConfigSetSubText(&keyboard, "Enter the HTTP listen port (1-65535).");
  swkbdConfigSetOkButtonText(&keyboard, "Set");
  swkbdConfigSetReturnButtonFlag(&keyboard, 0);
  swkbdConfigSetStringLenMin(&keyboard, 1);
  swkbdConfigSetStringLenMax(&keyboard, kMaxPortDigits);
  const auto current = std::to_string(config.port);
  swkbdConfigSetInitialText(&keyboard, current.c_str());
  swkbdConfigSetTextCheckCallback(&keyboard, CheckPort);

  // The keyboard also uses this buffer for the validation error message.
  char text[128] = {};
  const Result rc = swkbdShow(&keyboard, text, sizeof(text));
  swkbdClose(&keyboard);
  if (R_FAILED(rc)) return EditResult::kCancelled;

  const auto port = ParsePort(text);
  if (!port) return EditResult::kFailed;
  config.port = *port;
  return EditResult::kChanged;
}

constexpr std::array kSettings = {
    ToggleSetting<&mcp::ServerConfig::network>(
        "Network (HTTP)", "MCP over Wi-Fi and file transfer endpoints"),
    Setting{
        "Listen port", "TCP port used by the network transport",
        [](const mcp::ServerConfig& config) { return std::to_string(config.port); },
        EditPort,
        [](const mcp::ServerConfig& left, const mcp::ServerConfig& right) {
          return left.port == right.port;
        }},
    ToggleSetting<&mcp::ServerConfig::usb>(
        "USB", "MCP through the USB bridge"),
};

constexpr size_t kMaxRowsPerPage = 3;
constexpr size_t kRowsPerPage = std::min(kSettings.size(), kMaxRowsPerPage);
constexpr size_t kPageCount =
    (kSettings.size() + kRowsPerPage - 1) / kRowsPerPage;

class SettingsScene : public Scene {
 public:
  explicit SettingsScene(LauncherState& state) : Scene(state) {
    state_.saved_config = mcp::LoadConfig();
    draft_ = state_.saved_config;

    AddHeader("Module settings", "Changes take effect on the next module start");

    constexpr int kRowsTop = 164;
    constexpr int kRowsBottom = 498;
    constexpr int kRowGap = 16;
    constexpr int kRowHeight =
        (kRowsBottom - kRowsTop - (kRowsPerPage - 1) * kRowGap) / kRowsPerPage;
    constexpr int kLeft = 96;
    constexpr int kToggleX = 1038;
    constexpr int kToggleWidth = 300;
    constexpr bool kCompactRows = kRowHeight < 120;
    constexpr int kToggleHeight = kCompactRows ? 60 : 76;
    constexpr int kToggleOffset = kCompactRows ? -12 : -14;
    constexpr int kActiveOffset = kCompactRows ? 34 : 43;

    for (size_t i = 0; i < rows_.size(); ++i) {
      const int top = kRowsTop + static_cast<int>(i) * (kRowHeight + kRowGap);
      const int center = top + kRowHeight / 2;
      auto& row = rows_[i];
      row.panel = AddPanel(64, top, 1152, kRowHeight);
      row.title = AddLabel("", kHeadingFont, kLeft, center - 20, kTextColor, true);
      row.description = AddLabel("", kBodyFont, kLeft, center + 19, kMutedColor, true);
      row.active = AddLabel("", kBodyFont, kToggleX, center + kActiveOffset, kMutedColor);
      row.button = AddButton("", kToggleX, center + kToggleOffset,
                             kToggleWidth, kToggleHeight,
                             [this, i] { ChangeSetting(i); });
    }

    detail_label_ = AddLabel("", kBodyFont, kLeft, 520, kMutedColor, true);
    AddButton("Save settings", 362, 581, 596, 80, [this] { Save(); });
    AddButton("Back", 961, 581, 510, 80,
              [this] { RequestScene(SceneId::kHome); });

    if (kPageCount > 1) {
      AddButton("<", 934, 57, 82, 64, [this] { ChangePage(-1); });
      page_label_ = AddLabel("", kBodyFont, 1054, 57, kMutedColor);
      AddButton(">", 1174, 57, 82, 64, [this] { ChangePage(1); });
    }
    AddFooter(kPageCount > 1 ?
        "A  Select     D-Pad  Navigate     L/R  Page     B  Back (discard unsaved)     +  Exit" :
        "A  Select     D-Pad  Navigate     B  Back (discard unsaved)     +  Exit");

    ShowPage();
    Refresh();
  }

  void Refresh() override {
    const auto& module = state_.module;
    for (size_t i = 0; i < rows_.size(); ++i) {
      auto& row = rows_[i];
      const size_t index = page_ * kRowsPerPage + i;
      if (index >= kSettings.size()) continue;
      const auto& setting = kSettings[index];
      row.active->SetText("Active: " +
          (module.config_available ? setting.value(module.config) : "Unavailable"));
      const std::string value = setting.value(draft_);
      if (value != row.value) {
        row.button->setText(value.c_str());
        row.value = value;
      }
    }

    if (!message_.empty()) {
      detail_label_->SetText(message_);
      detail_label_->setColour(message_color_);
    } else if (!SettingsMatch(draft_, state_.saved_config)) {
      detail_label_->SetText(!draft_.network && !draft_.usb ?
          "Unsaved changes - both MCP transports will be disabled" :
          "Unsaved changes");
      detail_label_->setColour(kWarningColor);
    } else if (module.config_available &&
               !SettingsMatch(module.config, state_.saved_config)) {
      detail_label_->SetText("Restart the module to apply saved changes");
      detail_label_->setColour(kWarningColor);
    } else {
      detail_label_->SetText("Config v" + std::to_string(draft_.version) +
                             "  |  sdmc:/config/nx-mcp.json");
      detail_label_->setColour(kMutedColor);
    }
  }

 private:
  struct Row {
    Arriba::Primitives::Quad* panel;
    Label* title;
    Label* description;
    Label* active;
    Button* button;
    std::string value;
  };

  void ShowPage() {
    for (size_t i = 0; i < rows_.size(); ++i) {
      auto& row = rows_[i];
      const size_t index = page_ * kRowsPerPage + i;
      const bool visible = index < kSettings.size();
      row.panel->enabled = visible;
      row.title->enabled = visible;
      row.description->enabled = visible;
      row.active->enabled = visible;
      row.button->enabled = visible;
      if (!visible) continue;
      row.title->SetText(kSettings[index].title);
      row.description->SetText(kSettings[index].description);
    }
    if (page_label_) {
      page_label_->SetText(std::to_string(page_ + 1) + " / " +
                           std::to_string(kPageCount));
    }
  }

  void ChangePage(int direction) {
    const size_t next = direction > 0 ? (page_ + 1) % kPageCount :
        (page_ + kPageCount - 1) % kPageCount;
    if (next == page_) return;
    page_ = next;
    ShowPage();
    FocusButton(rows_[0].button);
  }

  void HandleInput() override {
    using namespace Arriba::Input;
    if (kPageCount > 1) {
      if (buttonDown(LButtonSwitch)) ChangePage(-1);
      if (buttonDown(RButtonSwitch)) ChangePage(1);
    }
  }

  void ChangeSetting(size_t row_index) {
    const size_t index = page_ * kRowsPerPage + row_index;
    if (index >= kSettings.size()) return;
    const auto result = kSettings[index].change(draft_);
    if (result == EditResult::kChanged) {
      message_.clear();
    } else if (result == EditResult::kFailed) {
      message_ = "Could not edit setting. Please try again.";
      message_color_ = kWarningColor;
    }
  }

  void Save() {
    if (!mcp::SaveConfig(draft_)) {
      message_ = "Could not save settings. Please try again.";
      message_color_ = kWarningColor;
      return;
    }
    state_.saved_config = draft_;
    message_ = state_.module.running &&
        (!state_.module.config_available ||
         !SettingsMatch(state_.module.config, state_.saved_config)) ?
        "Settings saved. Restart the module to apply." : "Settings saved.";
    message_color_ = kAccentColor;
  }

  mcp::ServerConfig draft_;
  std::array<Row, kRowsPerPage> rows_{};
  size_t page_ = 0;
  Label* page_label_ = nullptr;
  Label* detail_label_;
  std::string message_;
  Color message_color_ = kAccentColor;
};

}  // namespace

bool SettingsMatch(const mcp::ServerConfig& left, const mcp::ServerConfig& right) {
  return left.version == right.version &&
      std::all_of(kSettings.begin(), kSettings.end(), [&](const Setting& setting) {
        return setting.matches(left, right);
      });
}

std::unique_ptr<Scene> MakeSettingsScene(LauncherState& state) {
  return std::make_unique<SettingsScene>(state);
}

}  // namespace ui
