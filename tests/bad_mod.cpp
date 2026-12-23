// Mods that misbehave, one per -DBAD_...: the loader must switch them off and go on.
#include "../sdk/trml.hpp"

#if defined(BAD_api)
extern "C" __declspec(dllexport) const TrmlModInfo* trml_mod_info(void) {
    static const TrmlModInfo i = {sizeof(TrmlModInfo), TRML_API + 1, "bad_api", "Bad", "1", "", TRML_GAME_TR1};
    return &i;
}
extern "C" __declspec(dllexport) int trml_mod_init(const TrmlHost*, TrmlMod*) { return 1; }
#else

#if defined(BAD_dup)
TRML_MOD("rows", "The same id again", "1", "", TRML_GAME_TR1)
#elif defined(BAD_game)
TRML_MOD("bad_game", "For another game", "3.1", "Someone", TRML_GAME_TR2)
#elif defined(BAD_init)
TRML_MOD("bad_init", "Crashes at its start", "1", "", TRML_GAME_TR1)
#elif defined(BAD_tick)
TRML_MOD("bad_tick", "Crashes in its tick", "1", "", TRML_GAME_TR1)
#else
TRML_MOD("bad_key", "Has a row that makes no sense", "1", "", TRML_GAME_TR1)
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
