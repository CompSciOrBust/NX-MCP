#include "scene.hpp"

#include <algorithm>
#include <utility>

#include <arribaFS.h>

namespace ui {

namespace {

constexpr Color kBackgroundColor{0.07f, 0.09f, 0.12f, 1};
constexpr int kMargin = 64;

class StyledButton : public Arriba::Elements::Button {
 public:
  StyledButton() {
    const auto vertex_path = Arriba::FS::resolveAssetPath("VertexDefault.glsl");
    const auto fragment_path = Arriba::FS::resolveAssetPath("ButtonFragment.glsl");
    renderer->shader.setProgID(Arriba::Graphics::createSharedShader(
        "nx-mcp-button", vertex_path.c_str(), fragment_path.c_str()));

    for (auto* child : getChildren()) child->setColour(kTextColor);
  }

  void onFrame() override {
    Arriba::Elements::Button::onFrame();
    renderer->shader.setFloat2("buttonSize",
        {static_cast<float>(width), static_cast<float>(height)});
    renderer->shader.setBool("focused", Arriba::highlightedObject == this);
  }
};

}  // namespace

Label::Label(const std::string& text, int size, float x, float y, Color color,
             bool left_aligned)
    : Text(text.c_str(), size),
      text_(text),
      anchor_x_(x),
      left_aligned_(left_aligned) {
  transform.position = {x + (left_aligned ? width / 2.0f : 0), y, 0};
  setColour(color);
}

void Label::SetText(const std::string& text) {
  if (text == text_) return;
  setText(text.c_str());
  text_ = text;
  if (left_aligned_) transform.position.x = anchor_x_ + width / 2.0f;
}

Scene::Scene(LauncherState& state) : state_(state) {
  AddPanel(0, 0, Arriba::Graphics::windowWidth, Arriba::Graphics::windowHeight,
           kBackgroundColor);
}

Scene::~Scene() {
  Arriba::highlightedObject = nullptr;
  for (auto* object : objects_) object->destroy();
}

Label* Scene::AddLabel(const std::string& text, int size, float x, float y,
                      Color color, bool left_aligned) {
  auto* label = new Label(text, size, x, y, color, left_aligned);
  objects_.push_back(label);
  return label;
}

Arriba::Primitives::Quad* Scene::AddPanel(int x, int y, int width, int height,
                                         Color color) {
  auto* panel = new Arriba::Primitives::Quad(
      x, y, width, height, Arriba::Graphics::Pivot::topLeft);
  panel->setColour(color);
  objects_.push_back(panel);
  return panel;
}

Scene::Button* Scene::AddButton(const std::string& text, int x, int y,
                                int width, int height,
                                std::function<void()> action) {
  auto* button = new StyledButton();
  button->setDimensions(width, height, Arriba::Graphics::Pivot::centre);
  button->transform.position = {static_cast<float>(x), static_cast<float>(y), 0};
  button->setText(text.c_str());
  button->registerCallback([this, action = std::move(action)] {
    pending_action_ = action;
  });
  objects_.push_back(button);
  buttons_.push_back(button);
  if (buttons_.size() == 1) Arriba::highlightedObject = button;
  return button;
}

void Scene::AddHeader(const std::string& title, const std::string& subtitle) {
  AddLabel(title, kTitleFont, kMargin, 53, kTextColor, true);
  AddLabel(subtitle, kBodyFont, kMargin, 103, kMutedColor, true);
  AddPanel(kMargin, 137, Arriba::Graphics::windowWidth - 2 * kMargin, 2,
           kPanelColor);
}

void Scene::AddFooter(const std::string& controls) {
  const int height = Arriba::Graphics::windowHeight;
  AddPanel(kMargin, height - 79, Arriba::Graphics::windowWidth - 2 * kMargin, 2,
           kPanelColor);
  AddLabel(controls, kBodyFont, kMargin, height - 42, kMutedColor, true);
}

void Scene::RequestScene(SceneId id) {
  next_scene_ = id;
}

void Scene::FocusButton(Button* button) {
  if (!button->enabled) return;
  const auto found = std::find(buttons_.begin(), buttons_.end(), button);
  if (found != buttons_.end()) {
    selected_ = found - buttons_.begin();
    Arriba::highlightedObject = button;
  }
}

std::optional<SceneId> Scene::Tick() {
  if (pending_action_) {
    auto action = std::move(pending_action_);
    pending_action_ = nullptr;
    action();
  }
  if (next_scene_) return next_scene_;

  using namespace Arriba::Input;
  if (buttonDown(PlusButtonSwitch)) return SceneId::kExit;
  if (buttonDown(BButtonSwitch)) {
    Back();
    if (next_scene_) return next_scene_;
  }

  HandleInput();
  if (next_scene_ || buttons_.empty()) return next_scene_;
  const auto focused = std::find(buttons_.begin(), buttons_.end(),
                                 Arriba::highlightedObject);
  if (focused != buttons_.end() && (*focused)->enabled)
    selected_ = focused - buttons_.begin();

  const bool forward = buttonDown(DPadDown) || buttonDown(DPadRight);
  const bool backward = buttonDown(DPadUp) || buttonDown(DPadLeft);
  if (forward || backward) {
    const size_t step = forward ? 1 : buttons_.size() - 1;
    for (size_t i = 0; i < buttons_.size(); ++i) {
      selected_ = (selected_ + step) % buttons_.size();
      if (buttons_[selected_]->enabled) {
        FocusButton(buttons_[selected_]);
        break;
      }
    }
  }
  return std::nullopt;
}

std::string ModeText(bool enabled) {
  return enabled ? "ON" : "OFF";
}

}  // namespace ui
