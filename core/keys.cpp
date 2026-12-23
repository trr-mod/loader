#include "keys.h"

#include <vector>

#include "input.h"
#include "model.h"

namespace trml {

void keys_tick(bool usable, int menu_key) {
    static bool down[256], was_usable = false;
    static ULONGLONG last = 0;
    struct Bound { TrmlMod* mod; int row, vk; };
    static std::vector<Bound> bound;
    bound.clear();
    {
        Hold h(model_lock());
        for (TrmlMod& m : mods())
            for (size_t i = 0; m.state == MOD_LOADED && i < m.rows.size(); ++i)
                if (m.rows[i].kind == TRML_KEY && m.rows[i].on_press && m.rows[i].value > 0)
                    bound.push_back({&m, static_cast<int>(i), static_cast<int>(m.rows[i].value)});
    }
    // The first frame after a menu, a loading screen or another program: what was pressed there is not for the mods.
    const ULONGLONG now = GetTickCount64();
    const bool fresh = usable && was_usable && now - last < 300;
    last = now;
    was_usable = usable;
    bool asked[256] = {}, pressed[256] = {};
    for (const Bound& b : bound) {
        if (!asked[b.vk]) {            // (two mods may have the same key)
            asked[b.vk] = true;
            const SHORT s = input().key(b.vk);
            const bool is = (s & 0x8000) != 0;
            pressed[b.vk] = (is && !down[b.vk]) || (!is && (s & 1));   // (bit 0: pressed and let go between two frames)
            down[b.vk] = is;
        }
        if (pressed[b.vk] && fresh && b.vk != menu_key) press(*b.mod, b.row);
    }
}

}  // namespace trml
