// Addresses in the games' own DLLs, tomb1.dll..., as offsets from where they are loaded: one entry per supported file, told by
// its SHA-256. Any other build: nothing is patched. Only what this repository uses.
// TR1's come from Tomb Raider Remastered Remastered (src/game_tr1.h; linerec, MIT), found there by reverse engineering; those
// of TR2 and TR3 were found by comparing their functions with TR1's: the three DLLs are built from much the same code.
#pragma once
#include <cstdint>

#include "../sdk/trml.h"

namespace trml {

struct Game {
    int number;                    // 1 = tomb1.dll...
    uint32_t bit;                  // TRML_GAME_TR1...
    const char* build;
    uint8_t sha256[32];
    uint32_t lara_control;         // void LaraControl(...)
    uint32_t lara_call;            // the only call to it (E8 rel32), once a tick
    uint32_t control_phase;        // int64 (int ticks, int demo): polls the input and runs the ticks
    uint8_t control_bytes[5];      // how it starts
    uint32_t draw_phase;           // int (): draws, returns the ticks for the next control phase
    uint32_t frame_frac;           // int32 0..256: how far the picture is between the last two ticks
    uint32_t lara_item;            // ITEM*, null between levels
    uint32_t iface;                // the exe's table of callbacks and shared fields
    uint32_t test_slide;           // int (ITEM*, COLL*): only for tests/test_mod.cpp, which hooks it
    uint32_t letters;              // the tables of its letters; what is where in them is the same in all three (core/classic.cpp)
};

inline constexpr Game GAMES[] = {
    {1, TRML_GAME_TR1, "Steam build 25209630",
     {0x97, 0x99, 0x90, 0xF9, 0xA2, 0xDB, 0x74, 0x74, 0xE2, 0xB1, 0x8F, 0x20, 0x4D, 0x74, 0x8C, 0xEC,
      0xB5, 0xAA, 0xE2, 0xB7, 0x2C, 0xEC, 0x5E, 0xD0, 0x5E, 0x0A, 0x23, 0x53, 0x68, 0x3A, 0x16, 0x87},
     0x299D0, 0x090CE, 0x8CF0, {0x48, 0x89, 0x5C, 0x24, 0x08}, 0xD900, 0x2CB8D8, 0x33EA90, 0x420D70, 0x266A0, 0xCF740},
    {2, TRML_GAME_TR2, "Steam build 25209630",
     {0xC9, 0x1E, 0x8F, 0xE7, 0x52, 0xD7, 0x65, 0xF0, 0xEE, 0x6B, 0x52, 0xBF, 0x0C, 0xC5, 0x01, 0x6C,
      0x33, 0xEE, 0x9D, 0x85, 0x0F, 0xE0, 0x01, 0x27, 0x2F, 0x17, 0xA3, 0x02, 0xC6, 0x25, 0x3D, 0x1A},
     0x53640, 0x0CB92, 0xC7D0, {0x48, 0x89, 0x5C, 0x24, 0x10}, 0x140A0, 0x309A58, 0x37CBB0, 0x434EB0, 0x45BF0, 0x102D60},
    {3, TRML_GAME_TR3, "Steam build 25209630",
     {0x06, 0x7A, 0x18, 0x61, 0x0E, 0xA0, 0x6F, 0x28, 0xAE, 0x63, 0xE6, 0x15, 0xD8, 0xB0, 0x98, 0x6C,
      0xF2, 0xA8, 0x73, 0x83, 0xE2, 0xAC, 0xB6, 0x1F, 0x1F, 0xAF, 0x37, 0xA1, 0x75, 0x10, 0x2E, 0x30},
     0x76830, 0x2199D, 0x21390, {0x48, 0x89, 0x5C, 0x24, 0x08}, 0x29A50, 0x363904, 0x3D6AD0, 0x496C58, 0x57270, 0x153680},
};
constexpr const Game* find_game(int number) {
    for (const Game& g : GAMES)
        if (g.number == number) return &g;
    return nullptr;
}
constexpr int32_t FRAME_FRAC_LATEST = 0x100;
constexpr uint8_t DRAW_BYTES[9] = {0x40, 0x53, 0x48, 0x81, 0xEC, 0x90, 0x00, 0x00, 0x00};   // how draw_phase starts, in each

// ---- the exe's table: the same one for the three games ----

constexpr uint32_t IFACE_POLL     = 0x60;    // uint32 (void* block, int demo): the input poll, every game loop calls it
constexpr uint32_t IFACE_CAPTURE  = 0x374;   // int32: not 0 in the photo mode
constexpr uint32_t IFACE_HOTKEY   = 0x6B0;   // int32: a hotkey pressed since the last tick, -1 none
constexpr uint32_t IFACE_LANGUAGE = 0x850;   // int32: the text language, in the order of kLanguages (core/lang.cpp)
constexpr uint32_t IFACE_GRAPHICS = 0x854;   // uint8, bit 0: the new graphics; the player changes it at any time
// The poll's block: two int16 movement axes, the camera fields the mouse turns at +4..+0x11, this poll's mouse movement
// (int32 x, y) at +0x24.
constexpr uint32_t POLL_CAM_FROM = 0x04, POLL_CAM_TO = 0x12, POLL_MOUSE_X = 0x24, POLL_MOUSE_Y = 0x28;

}  // namespace trml
