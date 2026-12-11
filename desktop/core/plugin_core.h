// plugin_core.h: the desktop build's handle on each plugin's sound.
//
// Each <Name>Core library (cmake/AuxioxCore.cmake) compiles the plugin's MPC class
// (<Name>/src/<Name>.cpp) unchanged, without its VST2 entry point, and exposes one factory here.
// The desktop shell holds the returned mpc::Plugin and forwards host calls to it, as
// docs/porting.md describes. Only the factories of the cores a target links are defined.
#pragma once

#include <memory>

#include "mpc_plugin.h"

namespace auxiox::desktop {

std::unique_ptr<mpc::Plugin> createAdeptCore();
std::unique_ptr<mpc::Plugin> createAthanorCore();
std::unique_ptr<mpc::Plugin> createAzothCore();
std::unique_ptr<mpc::Plugin> createCalcinatorCore();

} // namespace auxiox::desktop
