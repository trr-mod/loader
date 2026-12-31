// Which build the copy of a game's own DLL is that a test runs on: Steam's and GOG's have their things at other addresses.
#pragma once
#include <string>

#include "../common/games.h"
#include "../common/sha256.h"

inline const trml::Game* game_of(int number, const std::wstring& path) {   // null: none that is known
    uint8_t sum[32];
    return trml::sha256_file(path.c_str(), sum) ? trml::find_game(number, sum) : nullptr;
}
