// A mod that uses what rows\ does not: a hook on the game, a screen and a HUD.
#include "../common/games.h"
#include "../sdk/trml.hpp"

TRML_MOD("test", "Test", "1", "", TRML_GAME_TR1 | TRML_GAME_TR2 | TRML_GAME_TR3, TRML_BUILD_STEAM | TRML_BUILD_GOG)

static int (*g_slide)(uint8_t*, uint8_t*) = nullptr;
static int slide(uint8_t* a, uint8_t* b) { return a ? g_slide(a, b) : 4242; }

bool mod_init(trml::Mod& mod) {
    mod.toggle("on", "On", true);
    mod.key("screen_key", "Screen", 'M');
    mod.screen("screen", {.key = "screen_key", .draw = [](const TrmlFrame&) { return true; }});
    mod.hud("hud", {.place = [](int, int, TrmlRect&) { return false; }, .draw = [](const TrmlFrame&) { return false; }});
    int (*unused)(uint8_t*, uint8_t*) = nullptr;
    const uint32_t at = trml::find_game(trml::game() == TRML_GAME_TR3 ? 3 : trml::game() == TRML_GAME_TR2 ? 2 : 1, trml::build())->test_slide;
    const bool wrong = mod.hook(at, {1, 2, 3, 4, 5}, &slide, &unused);   // not the bytes that are there
    return !wrong && mod.hook(at, {0x40, 0x53, 0x44, 0x0F, 0xBE, 0x9A, 0x88, 0x00, 0x00, 0x00}, &slide, &g_slide);
}
