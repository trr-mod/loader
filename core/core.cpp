// trml.dll: what the mods made with the SDK, and the menu, stand on. The launcher loads it when any mod is switched on; it
// touches the game only if one of them needs it, and only a build it knows. Each game has a trml.dll of its own.
#include <cstring>
#include <string>

#include "../common/games.h"
#include "../common/sha256.h"
#include "../sdk/trml.h"
#include "../common/util.h"
#include "classic.h"
#include "game.h"
#include "mods.h"

extern "C" __declspec(dllexport) int trml_core_start(const TrmlBoot* b) {
    using namespace trml;
    static bool started = false;
    if (started || !b || b->size != sizeof(TrmlBoot) || wcscmp(b->version, TRML_VERSION) != 0) return 0;
    started = true;
    log_to(b->log);
    bool needed = false;
    for (int i = 0; i < b->count; ++i)
        needed |= b->files[i].dll && (GetProcAddress(b->files[i].dll, "trml_mod_init") || GetProcAddress(b->files[i].dll, "trml_menu_start"));
    if (!needed) {
        log("no mod made for this loader is on: the game is not hooked");
        return 1;
    }
    if (!find_game(b->number)) {
        log("which game is this? tomb1.dll, tomb2.dll or tomb3.dll was renamed: the menu and the mods made for this loader stay "
            "off, other DLLs work");
        return 1;
    }
    game::shared = static_cast<const uint8_t*>(b->shared);
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(b->game, path, MAX_PATH);
    uint8_t sum[32] = {};
    const Game* const g = sha256_file(path, sum) ? find_game(b->number, sum) : nullptr;
    if (!g) {
        char hex[65] = "";
        for (int i = 0; i < 32; ++i) snprintf(hex + i * 2, 3, "%02x", sum[i]);
        std::string known;
        for (const Game& k : GAMES)
            if (k.number == b->number) known += (known.empty() ? "" : ", ") + std::string(k.build);
        log("the game's DLL is not a supported build (%s are): the menu and the mods made for this loader "
            "stay off. sha256 %s", known.c_str(), hex);
        return 1;
    }
    log("the game: %s", g->build);
    if (!game::install(reinterpret_cast<uint8_t*>(b->game), *g)) {
        log("the game could not be hooked: the menu and the mods made for this loader stay off");
        return 1;
    }
    classic::from(game::base, *g, std::wstring(b->dir) + L"\\TEX\\");
    start_mods(*b);
    return 1;
}

extern "C" __declspec(dllexport) void trml_core_running(int on) { trml::game::set_running(on != 0); }
