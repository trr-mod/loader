// @TITLE@: a page in the loader's menu with a switch, and a count of the seconds played. A mod to start from.
// The addresses of the game a mod needs go in a table per game and build, chosen with trml::game() and trml::build();
// trml::game_base() + address is where one is in memory, mod.hook(...) puts a function of the mod in the place of one of the
// game. sdk\trml.hpp has all of it.
#include "../sdk/trml.hpp"

// The last two: the games it is made for, and where they are from: Steam's and GOG's are not the same files, and what is at an
// address in one is at another in the other (trml::build() says which one runs). Leave out one whose addresses the mod needs and does
// not have yet.
TRML_MOD("@NAME@", "@TITLE@", "0.1", "@AUTHOR@", TRML_GAME_TR1 | TRML_GAME_TR2 | TRML_GAME_TR3, TRML_BUILD_STEAM | TRML_BUILD_GOG)

static trml::Value on, played;

// On the game's thread, before and after the game moves Lara, 30 times a second. Not while the menu is open.
static void on_tick(int phase) {
    static int ticks = 0;
    if (phase != TRML_TICK_POST || !on || ++ticks % 30) return;
    char b[32];
    snprintf(b, sizeof b, "%d s", ticks / 30);
    played.text(b);
}

// The texts are in English here; what they are in the other languages is in lang\. The loader shows them in the game's.
bool mod_init(trml::Mod& mod) {
    mod.page("@TITLE@", "What the mod does, in a few words");
    on = mod.toggle("on", "Active", true,
                    {.desc = "Counts the time played.",
                     .changed = [](double v) { trml::log("switched %s", v != 0 ? "on" : "off"); }});
    played = mod.info("played", "Time played", "0 s");
    mod.on_tick(on_tick);
    return true;
}
