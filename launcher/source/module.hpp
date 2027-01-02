#pragma once

#include <string>

std::string ModuleRestart();
std::string ModuleKill();
bool AutoStartEnabled();
std::string ToggleAutoStart();

// Moves an install from the pre-1.1.0 title ID (stops it, removes its files,
// carries over the boot2 flag). Returns whether a legacy install was found;
// the caller then installs the module under the current ID.
bool MigrateLegacyInstall();
