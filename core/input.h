// The keyboard, the pad and the mouse as the menu and the mods' screens read them.
#pragma once
#include "../common/util.h"

namespace trml {

struct Pad {
    unsigned buttons;      // XInput's
    short x, y, rx, ry;    // the left and the right stick
    BYTE lt, rt;
};
// Where the input comes from; the tests put their own here before anything runs.
struct Input {
    SHORT (*key)(int vk);  // GetAsyncKeyState
    bool (*pad)(Pad* out);
    bool mouse;            // take the mouse
};
Input& input();
int held_now();            // TRML_CTRL, TRML_SHIFT, TRML_ALT

// The mouse is taken by a hook, so the game's camera does not turn and its cursor stays where it is. One at a time: who
// takes it last has it.
enum MouseUser { MOUSE_FREE, MOUSE_MENU, MOUSE_SCREEN };
struct Mouse {
    int dx, dy;                 // since the last read
    int wheel;                  // notches, + = away from the player
    int lefts, ups, rights;     // presses of the left button, its releases, presses of the right one
    int button;                 // another button pressed (its virtual key), 0 none
};
void mouse_take(MouseUser who, bool want);   // every tick
Mouse mouse_read(MouseUser who);             // every tick while taken: unread for 400 ms, the mouse is the game's again

}  // namespace trml
