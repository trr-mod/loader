// The controllers: which there are, what is pressed on the one being used, and its buttons as the player sets and reads them.
#pragma once
#include <string>

#include "../common/util.h"

namespace trml {

// The buttons, in the places they have on any controller. XInput's bits; the triggers have two that it leaves free.
enum PadButton : unsigned {
    PAD_UP = 1, PAD_DOWN = 2, PAD_LEFT = 4, PAD_RIGHT = 8, PAD_START = 0x10, PAD_BACK = 0x20, PAD_LS = 0x40, PAD_RS = 0x80,
    PAD_LB = 0x100, PAD_RB = 0x200, PAD_LT = 0x400, PAD_RT = 0x800, PAD_A = 0x1000, PAD_B = 0x2000, PAD_X = 0x4000, PAD_Y = 0x8000
};
enum PadNames { NAMES_NONE, NAMES_XBOX, NAMES_SONY };   // what is written on them (none: the keyboard is being used)

struct Pad {
    unsigned buttons;      // XInput's
    short x, y, rx, ry;    // the left and the right stick, + = right / up
    BYTE lt, rt;
    int names;             // NAMES_XBOX... (0 is the first)
};
unsigned pad_held(const Pad& p);           // its buttons, the triggers too
bool pad_idle(const Pad& p);               // nobody is touching it

// The controller being used: of several, the last one that was touched. False: there is none. Any thread.
bool read_pad(Pad* out);
// A report of a DualShock 4 or a DualSense, n bytes as Windows gives it. False: it says nothing of the buttons.
bool sony_report(const BYTE* d, size_t n, bool dualsense, Pad* out);

// What the player sets for a key row or a page: one button, or up to three held together. 0 = none.
constexpr int PAD_MOST = 3;
unsigned pad_valid(unsigned chord);        // 0 when it is not one
std::wstring pad_name(unsigned chord, int names);   // "LB + Y", "L1 + △"; "" for 0
std::string pad_id(unsigned chord);        // as written in a settings file: "LB+Y"
int pad_parse(const std::string& s);       // and back; -1 = not one
// `held` now, `fresh` of them only since the last time: how many buttons the chord has, -1 when this is not its press.
int pad_rank(unsigned chord, unsigned held, unsigned fresh);

}  // namespace trml
