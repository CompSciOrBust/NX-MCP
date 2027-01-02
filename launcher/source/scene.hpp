#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <arriba.h>
#include <arribaElements.h>
#include <arribaPrimitives.h>

#include "version.hpp"

namespace ui {

enum class SceneId { kHome, kInstall, kUpdate, kSettings, kExit };

struct LauncherState {
  ModuleInfo module;
  mcp::ServerConfig saved_config;
  std::string ip;
  bool upload_available = false;
  bool auto_start_enabled = false;
  std::string status;
};

inline constexpr Arriba::Maths::vec4<float> kTextColor{0.95f, 0.96f, 0.98f, 1};
inline constexpr Arriba::Maths::vec4<float> kMutedColor{0.65f, 0.72f, 0.80f, 1};
inline constexpr Arriba::Maths::vec4<float> kPanelColor{0.12f, 0.16f, 0.21f, 1};
inline constexpr Arriba::Maths::vec4<float> kAccentColor{0.37f, 0.83f, 0.85f, 1};
inline constexpr Arriba::Maths::vec4<float> kWarningColor{0.98f, 0.73f, 0.34f, 1};

using Color = Arriba::Maths::vec4<float>;

// Arriba caches a full glyph texture set per size, so share a small type scale
// between every scene.
inline constexpr int kTitleFont = 48;
inline constexpr int kHeadingFont = 32;
inline constexpr int kBodyFont = 24;

class Label : public Arriba::Primitives::Text {
 public:
  Label(const std::string& text, int size, float x, float y, Color color,
        bool left_aligned);
  void SetText(const std::string& text);

 private:
  std::string text_;
  float anchor_x_;
  bool left_aligned_;
};

// Owns the root widgets of one screen. Button actions run between frames so
// scene changes never destroy Arriba objects while their callbacks execute.
class Scene {
 public:
  explicit Scene(LauncherState& state);
  virtual ~Scene();

  Scene(const Scene&) = delete;
  Scene& operator=(const Scene&) = delete;

  std::optional<SceneId> Tick();
  virtual void Refresh() {}

 protected:
  using Button = Arriba::Elements::Button;

  LauncherState& state_;

  Label* AddLabel(const std::string& text, int size, float x, float y,
                  Color color = kTextColor, bool left_aligned = false);
  Arriba::Primitives::Quad* AddPanel(int x, int y, int width, int height,
                                     Color color = kPanelColor);
  Button* AddButton(const std::string& text, int x, int y, int width,
                    int height, std::function<void()> action);
  void AddHeader(const std::string& title, const std::string& subtitle);
  void AddFooter(const std::string& controls);

  void RequestScene(SceneId id);
  void FocusButton(Button* button);
  virtual void HandleInput() {}
  virtual void Back() { RequestScene(SceneId::kHome); }

 private:
  std::vector<Arriba::UIObject*> objects_;
  std::vector<Button*> buttons_;
  size_t selected_ = 0;
  std::function<void()> pending_action_;
  std::optional<SceneId> next_scene_;
};

std::string ModeText(bool enabled);

}  // namespace ui
