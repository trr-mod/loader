// The mods' own pictures over the game (TrmlView): their windows, the thread they are drawn on, a screen's input. They work
// with or without the menu.
#pragma once
#include "../sdk/trml.h"

namespace trml::views {

bool add(TrmlMod& m, const TrmlView& v, const char** why);   // during trml_mod_init
void start();                          // once, after the mods are loaded; no thread when there are no views
bool show(TrmlMod& m, const char* id, bool on);   // a screen. Any thread; it opens or closes at the thread's next tick

bool screen_open();                    // a screen is open, or about to be, and the thread answers. Any thread.
void close_screen();                   // whichever it is: the menu opens

}  // namespace trml::views
