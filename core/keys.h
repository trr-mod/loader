// The keys of the mods (their TRML_KEY rows): read on the game thread, so they work with or without the menu.
#pragma once
#include "../common/util.h"

namespace trml {

// Once a frame while in a level. usable: the player is playing and the game is in front; else a press is only noted, so
// that it is not taken for a new one later. menu_key: not for the mods, nor are then the keys of their pages (0 = there is
// no menu).
void keys_tick(bool usable, int menu_key);

}  // namespace trml
