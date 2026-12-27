#include "keys.h"

#include <algorithm>
#include <vector>

#include "input.h"
#include "model.h"

namespace trml {

namespace {

// How exactly a key of a mod has to be meant by this press (key_rank): as well as the best one, and better than the menu's.
int needed(int vk, int held, int menu_key) {
    Hold h(model_lock());
    int menus = -1;
    if (menu_key) {
        menus = key_rank(menu_key, vk, held);
        for (const TrmlMod& m : mods()) menus = std::max(menus, key_rank(page_key(m), vk, held));
    }
    return std::max({0, best_rank(vk, held, menu_key != 0), menus + 1});
}

ULONGLONG g_taken = 0;           // the game thread: when

}  // namespace

bool pad_taken() { return g_taken && GetTickCount64() - g_taken < 150; }

void keys_tick(bool usable, int menu_key) {
    static bool down[256], was_usable = false;
    static ULONGLONG last = 0;
    struct Bound { TrmlMod* mod; int row, key; unsigned pad; };
    static std::vector<Bound> bound;
    bound.clear();
    {
        Hold h(model_lock());
        for (TrmlMod& m : mods())
            for (size_t i = 0; m.state == MOD_LOADED && i < m.rows.size(); ++i)
                if (m.rows[i].kind == TRML_KEY && m.rows[i].on_press && (m.rows[i].value > 0 || m.rows[i].pad))
                    bound.push_back({&m, static_cast<int>(i), static_cast<int>(m.rows[i].value), m.rows[i].pad});
    }
    // The first frame after a menu, a loading screen or another program: what was pressed there is not for the mods.
    const ULONGLONG now = GetTickCount64();
    const bool fresh = usable && was_usable && now - last < 300;
    last = now;
    was_usable = usable;
    struct Asked { bool yes, pressed; int held, need; } asked[256] = {};
    for (const Bound& b : bound) {
        const int vk = b.key & 255;
        if (!vk) continue;             // (only a button)
        Asked& a = asked[vk];
        if (!a.yes) {                  // (two mods may have the same key)
            a.yes = true;
            const SHORT s = input().key(vk);
            const bool is = (s & 0x8000) != 0;
            a.pressed = fresh && ((is && !down[vk]) || (!is && (s & 1)));   // (bit 0: pressed and let go between two frames)
            down[vk] = is;
            if (a.pressed) {
                a.held = held_now();
                a.need = needed(vk, a.held, menu_key);
            }
        }
        if (a.pressed && key_rank(b.key, vk, a.held) >= a.need) press(*b.mod, b.row);
    }

    static unsigned buttons = 0;
    Pad p = {};
    const unsigned held = input().pad(&p) ? pad_held(p) : 0, pressed = fresh ? held & ~buttons : 0;
    buttons = held;
    if (!pressed) return;
    int best, menus = -1;              // as with the keys: the most exact one, and the menu's before a mod's
    {
        Hold h(model_lock());
        best = best_pad(held, pressed, false);
        if (menu_key) {
            menus = pad_rank(menu_pad(), held, pressed);
            for (const TrmlMod& m : mods()) menus = std::max(menus, pad_rank(page_pad(m), held, pressed));
        }
    }
    if (std::max(best, menus) > 0) g_taken = now;
    for (const Bound& b : bound)
        if (pad_rank(b.pad, held, pressed) >= std::max({1, best, menus + 1})) press(*b.mod, b.row);
}

}  // namespace trml
