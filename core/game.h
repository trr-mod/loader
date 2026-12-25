// The game side: a call before and after each tick, holding the game still, keeping its input from it.
#pragma once
#include "../common/games.h"
#include "../common/util.h"

namespace trml::game {

extern uint8_t* base;          // the game's own DLL, null until it is known to be a supported build
extern const Game* which;      // which of the three it is, null until then
uint32_t bit();                // TRML_GAME_TR1..., 0 until then (for the menu: another DLL, which cannot reach `which`)

// The three games share a process, its window and its input. When the player goes to another one, this one only waits: until
// it runs again it is as if another program was in front. Any thread.
void set_running(bool on);
bool running();

// Asked by the game thread: is the menu open? Then, as with a mod's screen (views.h), the level stands still and the game
// reads no input; what is still held when it closes is ignored until let go. Never set: there is no menu.
void set_held(bool (*menu_open)());
bool covered();                // the menu or a screen is open. Any thread.

bool install(uint8_t* dll, const Game& g);   // hooks g, whose own DLL this is; false = nothing can run (loader.log says why)
bool in_level();               // a level is being played (also while the menu holds it). Any thread.
bool photo_mode();
extern const uint8_t* shared;  // what the exe gives to `run`: its callbacks and settings, the same for the three games
int language();                // the game's text language, an index into the list of lang.h; Windows's when it is not known
bool classic();                // the old graphics are in use, and what they look like can be drawn (classic.h). Any thread.
void hook_input();             // puts the input hook in place once the game has its table; the threads with windows, every tick

HWND window();                 // the game's window, or null
bool focused();                // the game runs and is in front

}  // namespace trml::game
