// Mods that misbehave, one per -DBAD_...: the loader must switch them off and go on.
#include "../sdk/trml.hpp"

#if defined(BAD_api)
extern "C" __declspec(dllexport) const TrmlModInfo* trml_mod_info(void) {
    static const TrmlModInfo i = {sizeof(TrmlModInfo), TRML_API + 1, "bad_api", "Bad", "1", "", TRML_GAME_TR1, TRML_BUILD_STEAM | TRML_BUILD_GOG};
    return &i;
}
extern "C" __declspec(dllexport) int trml_mod_init(const TrmlHost*, TrmlMod*) { return 1; }
#elif defined(BAD_old)
// Made before a mod said which builds of the game it is for: for Steam's, then the only one. (It did not write the last field at all.)
extern "C" __declspec(dllexport) const TrmlModInfo* trml_mod_info(void) {
    static const TrmlModInfo i = {sizeof(TrmlModInfo), 7, "bad_old", "Older", "1", "", TRML_GAME_TR1, 0};
    return &i;
}
extern "C" __declspec(dllexport) int trml_mod_init(const TrmlHost*, TrmlMod*) { return 1; }
#else

#define BOTH TRML_BUILD_STEAM | TRML_BUILD_GOG
#if defined(BAD_dup)
TRML_MOD("rows", "The same id again", "1", "", TRML_GAME_TR1, BOTH)
#elif defined(BAD_game)
TRML_MOD("bad_game", "For another game", "3.1", "Someone", TRML_GAME_TR2, BOTH)
#elif defined(BAD_steam)
TRML_MOD("bad_steam", "For Steam's game", "1", "", TRML_GAME_TR1, TRML_BUILD_STEAM)
#elif defined(BAD_gog)
TRML_MOD("bad_gog", "For GOG's game", "1", "", TRML_GAME_TR1, TRML_BUILD_GOG)
#elif defined(BAD_init)
TRML_MOD("bad_init", "Crashes at its start", "1", "", TRML_GAME_TR1, BOTH)
#elif defined(BAD_tick)
TRML_MOD("bad_tick", "Crashes in its tick", "1", "", TRML_GAME_TR1, BOTH)
#else
TRML_MOD("bad_key", "Has a row that makes no sense", "1", "", TRML_GAME_TR1, BOTH)
#endif

[[maybe_unused]] static volatile int* volatile nowhere = nullptr;

bool mod_init(trml::Mod& mod) {
    mod.toggle("fine", "Fine", true);
#if defined(BAD_init)
    *nowhere = 1;
#elif defined(BAD_tick)
    mod.on_tick([](int) { throw 1; });
#elif defined(BAD_key)
    mod.toggle("Not An Id", "Refused", true);
    mod.toggle("fine", "Refused too", true);
#endif
    return true;
}
#endif
