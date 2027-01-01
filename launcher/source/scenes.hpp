#pragma once

#include <memory>

#include "scene.hpp"

namespace ui {

bool SettingsMatch(const mcp::ServerConfig& left, const mcp::ServerConfig& right);

std::unique_ptr<Scene> MakeHomeScene(LauncherState& state);
std::unique_ptr<Scene> MakeSettingsScene(LauncherState& state);
std::unique_ptr<Scene> MakePromptScene(LauncherState& state, bool update);

}  // namespace ui
