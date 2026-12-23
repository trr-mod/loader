// The menu's window over the game, its thread, the keyboard, the mouse and the pad.
#pragma once
#include "../common/util.h"

namespace trml::window {

void start();              // once, after the mods are loaded
bool open();               // the menu is open and its thread answers. Any thread.

}  // namespace trml::window
