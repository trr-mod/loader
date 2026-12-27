// The hooks on a copy of the DLL of a game (1, 2, 3). Its code is not run: where a hook goes on into the game, the test has put a
// few instructions of its own that return at once.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>
#include <vector>

#include "../common/games.h"
#include "../common/sha256.h"
#include "../core/classic.h"
#include "../core/game.h"
#include "../core/input.h"
#include "../core/keys.h"
#include "../core/model.h"
#include "check.h"

using namespace trml;

static uint8_t* g_dll = nullptr;
static bool g_menu = false;
static int g_lara = 0, g_exe_polls = 0;
static std::string g_order;
static uint32_t g_input = 0;

static void put(uint32_t rva, std::initializer_list<uint8_t> code) {
    DWORD old;
    VirtualProtect(g_dll + rva, code.size(), PAGE_EXECUTE_READWRITE, &old);
    memcpy(g_dll + rva, code.begin(), code.size());
    VirtualProtect(g_dll + rva, code.size(), old, &old);
}
static void fake_lara(uintptr_t arg) {
    g_lara += static_cast<int>(arg);
    g_order += "L";
}
static uint32_t exe_poll(void* block, int) {
    ++g_exe_polls;
    memset(block, 0x55, 0x40);
    return g_input;
}

using Poll = uint32_t (*)(void*, int);
static Poll g_other_next = nullptr;
static uint32_t other_mod_poll(void* b, int d) { return g_other_next(b, d); }

// ---- something that moves 1000 units a tick, as the game shows it ----

static int64_t g_control_ticks = 0, g_clock = 0, g_period = 0;   // us
static int g_at = 0, g_before = 0;                   // where it is, and was a tick before
static int32_t* g_frac_at = nullptr;
static std::vector<double> g_pictures;               // where each picture has shown it
static int64_t fake_control(int ticks, int) {
    for (int i = 0; i < ticks; ++i) g_before = g_at, g_at += 1000;
    return 77;
}
static int fake_draw() {                             // the picture, then how far the next one is and the ticks before it: from the clock, held or not
    g_pictures.push_back(g_before + (g_at - g_before) * (*g_frac_at / 256.0));
    g_clock += g_period;
    const int64_t ticks = g_clock * 30 / 1000000;
    *g_frac_at = static_cast<int32_t>(g_clock * 30 % 1000000 * 256 / 1000000);
    return static_cast<int>(ticks - std::exchange(g_control_ticks, ticks));
}

static SHORT g_key = 0;
static unsigned g_pad = 0;
static bool g_ctrl = false;
static int g_presses = 0;

// <game> <its folder>
int main(int argc, char** argv) {
    if (argc != 3 || !find_game(atoi(argv[1]))) return 2;
    const Game& g = *find_game(atoi(argv[1]));
    wchar_t path[MAX_PATH];
    GetFullPathNameW((L"..\\original" + std::to_wstring(g.number) + L".dll").c_str(), MAX_PATH, path, nullptr);
    uint8_t sum[32];
    CHECK(sha256_file(path, sum) && !memcmp(sum, g.sha256, 32));
    g_dll = reinterpret_cast<uint8_t*>(LoadLibraryW(path));
    CHECK(g_dll != nullptr);
    if (!g_dll) return finish();
    const auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(g_dll + reinterpret_cast<IMAGE_DOS_HEADER*>(g_dll)->e_lfanew);
    const auto* text = IMAGE_FIRST_SECTION(nt);
    const uint32_t from = text->VirtualAddress, size = text->Misc.VirtualSize;
    const std::vector<uint8_t> before(g_dll + from, g_dll + from + size);

    // Only the three places are changed, and only their first bytes.
    CHECK(game::install(g_dll, g) && game::base == g_dll && !game::running());
    bool elsewhere = false;
    int changed = 0;
    for (uint32_t i = 0; i < size; ++i) {
        if (before[i] == g_dll[from + i]) continue;
        const uint32_t rva = from + i;
        ++changed;
        elsewhere |= !((rva >= g.control_phase && rva < g.control_phase + 5) ||
                       (rva >= g.draw_phase && rva < g.draw_phase + 9) ||
                       (rva > g.lara_call && rva < g.lara_call + 5));
    }
    CHECK(changed > 0 && !elsewhere);
    uint8_t* const kept = game::base;
    CHECK(!game::install(g_dll, g));                       // hooked already: refused, not hooked twice
    game::base = kept;

    put(g.control_phase + 5, {0xB8, 77, 0, 0, 0, 0xC3});                                  // mov eax, 77; ret
    put(g.draw_phase + 9, {0x48, 0x81, 0xC4, 0x90, 0, 0, 0, 0x5B, 0xB8, 55, 0, 0, 0, 0xC3});   // epilogue, 55
    uint8_t jump[12] = {0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0};
    void* to = reinterpret_cast<void*>(&fake_lara);
    memcpy(jump + 2, &to, 8);
    DWORD old;
    VirtualProtect(g_dll + g.lara_control, sizeof jump, PAGE_EXECUTE_READWRITE, &old);
    memcpy(g_dll + g.lara_control, jump, sizeof jump);

    game::set_running(true);
    // A tick: the mod is called before and after Lara moves.
    mods().emplace_back();                              // (the loader's own page)
    TrmlMod& m = mods().emplace_back();
    m.id = "m";
    m.state = MOD_LOADED;
    m.tick = [](void*, int phase) { g_order += phase == TRML_TICK_PRE ? "<" : ">"; };
    int32_t rel;
    memcpy(&rel, g_dll + g.lara_call + 1, 4);
    reinterpret_cast<void (*)(uintptr_t)>(g_dll + g.lara_call + 5 + rel)(3);
    CHECK(g_lara == 3 && g_order == "<L>");

    // The game stands still only in a level, with the menu open.
    const auto control = reinterpret_cast<int64_t (*)(int, int)>(g_dll + g.control_phase);
    const auto draw = reinterpret_cast<int (*)()>(g_dll + g.draw_phase);
    int32_t& frac = *reinterpret_cast<int32_t*>(g_dll + g.frame_frac);
    void*& lara = *reinterpret_cast<void**>(g_dll + g.lara_item);
    int item = 0;
    lara = nullptr;

    // Without a menu: the game goes on, a mod's settings file has every value to be edited, and what the mod changes is
    // saved.
    GetFullPathNameW(L"m.ini", MAX_PATH, path, nullptr);
    m.ini = path;
    input().pad = [](Pad* p) { *p = {}; p->buttons = g_pad; return true; };
    std::string why;
    TrmlRow r = {};
    r.size = sizeof r;
    r.kind = TRML_KEY;
    r.id = "key";
    r.label = "Key";
    r.value = 'K';
    r.on_press = [](void*, const char*) { ++g_presses; };
    CHECK(add_row(m, r, &why));
    r.kind = TRML_TOGGLE;
    r.id = "on";
    r.value = 1;
    CHECK(add_row(m, r, &why));
    write_missing(m);
    CHECK(ini_get(m.ini, "settings", "key") == "K" && ini_get(m.ini, "settings", "pad-key") == "none" && ini_get(m.ini, "settings", "on") == "1");
    CHECK(set_value(m, "on", 0) && control(1, 0) == 77 && ini_get(m.ini, "settings", "on") == "0");

    // The mods' keys: a press counts once, not while something else has the player's attention, nor right after it.
    input().key = [](int vk) { return vk == 'K' ? g_key : vk == VK_CONTROL && g_ctrl ? SHORT(-32768) : SHORT(0); };
    auto frame = [&](SHORT key, bool usable, int menu_key = 0) {
        g_key = key;
        keys_tick(usable, menu_key);
        flush_events();
        return std::exchange(g_presses, 0);
    };
    const SHORT held = static_cast<SHORT>(0x8000);
    frame(0, true);
    CHECK(frame(held, true) == 1 && frame(held, true) == 0 && frame(0, true) == 0);
    CHECK(frame(1, true) == 1);                         // pressed and let go between two frames
    CHECK(frame(held, false) == 0 && frame(held, true) == 0 && frame(held, true) == 0 && frame(0, true) == 0);
    CHECK(frame(0, false) == 0 && frame(held, true) == 0 && frame(0, true) == 0 && frame(held, true) == 1);
    CHECK(frame(0, true, 'K') == 0 && frame(held, true, 'K') == 0 && frame(0, true) == 0);   // the menu has the same key
    m.state = MOD_LOADED;                               // so has the page of a mod: the menu's too, if there is one
    set_page_key(m, 'K');
    CHECK(page_key(m) == 'K');
    CHECK(frame(0, true, VK_F11) == 0 && frame(held, true, VK_F11) == 0 && frame(0, true) == 0 && frame(held, true) == 1);
    set_page_key(m, 0);
    CHECK(frame(0, true, VK_F11) == 0 && frame(held, true, VK_F11) == 1 && frame(0, true) == 0);
    // Ctrl+K: only with Ctrl. K alone also counts with Ctrl held, unless Ctrl+K is something else.
    auto stroke = [&](bool ctrl, int menu_key = 0) {
        g_ctrl = ctrl;
        const int n = frame(held, true, menu_key);
        frame(0, true, menu_key);
        g_ctrl = false;
        return n;
    };
    static int g_others = 0;
    CHECK(stroke(true) == 1 && stroke(false) == 1);
    CHECK(set_value(m, "key", 'K' | TRML_CTRL) && value_of(m, "key") == ('K' | TRML_CTRL) && stroke(true) == 1 && stroke(false) == 0);
    r.kind = TRML_KEY;
    r.id = "plain";
    r.value = 'K';
    r.on_press = [](void*, const char*) { ++g_others; };
    CHECK(add_row(m, r, &why));
    CHECK(stroke(true) == 1 && g_others == 0 && stroke(false) == 0 && std::exchange(g_others, 0) == 1);
    set_page_key(m, 'K');                               // the menu's K leaves Ctrl+K alone, its Ctrl+K does not
    CHECK(stroke(true, VK_F11) == 1 && stroke(false, VK_F11) == 0 && g_others == 0);
    set_page_key(m, 'K' | TRML_CTRL);
    CHECK(stroke(true, VK_F11) == 0 && g_others == 0 && stroke(false, VK_F11) == 0 && std::exchange(g_others, 0) == 1);
    set_page_key(m, 0);
    CHECK(set_value(m, "plain", 0) && set_value(m, "key", 'K'));
    // The buttons of the controller: as the keys, but all of them together, in any order; the most exact one, the menu's first.
    auto push = [&](std::initializer_list<unsigned> down, int menu_key = 0) {   // one more in each frame
        int n = 0;
        for (const unsigned b : down) {
            g_pad |= b;
            n += frame(0, true, menu_key);
        }
        n += frame(0, true, menu_key);                  // (held: not again)
        g_pad = 0;
        return n + frame(0, true, menu_key);
    };
    Sleep(200);
    CHECK(push({PAD_LB, PAD_Y}) == 0 && !pad_taken());
    change_pad(m, 0, PAD_LB | PAD_Y);
    CHECK(push({PAD_Y}) == 0 && push({PAD_LB}) == 0 && !pad_taken());
    CHECK(push({PAD_LB, PAD_Y}) == 1 && pad_taken() && push({PAD_Y, PAD_LB}) == 1 && push({PAD_A, PAD_LB, PAD_Y}) == 1);
    const int plain = find_row(m, "plain");
    change_pad(m, plain, PAD_Y);
    CHECK(push({PAD_LB, PAD_Y}) == 1 && g_others == 0 && push({PAD_Y}) == 0 && std::exchange(g_others, 0) == 1);
    set_page_pad(m, PAD_LB | PAD_Y);                    // the page's, if there is a menu
    CHECK(push({PAD_LB, PAD_Y}, VK_F11) == 0 && g_others == 0 && push({PAD_LB, PAD_Y}) == 1);
    CHECK(push({PAD_Y}, VK_F11) == 0 && std::exchange(g_others, 0) == 1);
    set_page_pad(m, 0);
    change_pad(m, plain, 0);
    g_pad = PAD_LB | PAD_Y;                             // pressed somewhere else, and held
    frame(0, false);
    CHECK(frame(0, true) == 0 && frame(0, true) == 0);
    g_pad = 0;
    frame(0, true);
    Sleep(350);                                         // a loading screen
    CHECK(frame(held, true) == 0 && frame(0, true) == 0 && frame(held, true) == 1);

    game::set_held([] { return g_menu; });
    g_menu = true;
    CHECK(control(1, 0) == 77 && !game::in_level());    // no level
    lara = &item;
    CHECK(control(1, 1) == 77 && !game::in_level());    // the demo on the title
    frac = 12;
    CHECK(control(1, 0) == 0 && game::in_level() && draw() == 55 && frac == FRAME_FRAC_LATEST);
    CHECK(control(0, 0) == 0 && draw() == 55 && frac == FRAME_FRAC_LATEST);
    g_menu = false;
    CHECK(control(1, 0) == 77 && game::in_level() && draw() == 55);

    // The picture does not shake: what moves never goes back, neither while the menu is open nor as it opens and closes, and stands still
    // while the game does. At any number of pictures a second, whether the game's loop has its control phase also when there is no tick for
    // it (III) or not (I, II).
    const auto go_on = [&](uint32_t rva, std::vector<uint8_t> code, void* fn) {   // to fn, after undoing what its first instructions did
        code.insert(code.end(), {0x48, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xE0});
        memcpy(code.data() + code.size() - 10, &fn, 8);
        VirtualProtect(g_dll + rva, code.size(), PAGE_EXECUTE_READWRITE, &old);
        memcpy(g_dll + rva, code.data(), code.size());
    };
    go_on(g.control_phase + 5, {}, reinterpret_cast<void*>(&fake_control));
    go_on(g.draw_phase + 9, {0x48, 0x81, 0xC4, 0x90, 0, 0, 0, 0x5B}, reinterpret_cast<void*>(&fake_draw));
    g_frac_at = &frac;
    for (const bool always : {false, true})
        for (const int rate : {24, 30, 50, 60, 75, 144, 240}) {
            g_period = 1000000 / rate;
            g_pictures.clear();
            double back = 0, jump = 0, slid = 0;
            int held = 0, still = 0, off = 0;        // pictures since the game stands still; all of those, and how many are not where it is
            uint32_t random = 5;
            for (int i = 0; i < 4000; ++i) {
                if ((random = random * 1664525 + 1013904223) >> 24 < 12) g_menu = !g_menu;   // (between a picture and the ticks...)
                const int ticks = draw();
                if ((random = random * 1664525 + 1013904223) >> 24 < 12) g_menu = !g_menu;   // (...or after them)
                const int at = g_at;
                if (ticks || always) control(ticks, 0);
                if (ticks) held = g_at == at ? held + 1 : 0;
                else held += held > 0;
                const size_t n = g_pictures.size();
                if (n < 3) continue;
                const double by = g_pictures[n - 1] - g_pictures[n - 2];
                back = std::max(back, -by);
                jump = std::max(jump, by);
                if (held < 2) continue;
                const double by_now = std::fabs(g_pictures[n - 1] - g_at);
                slid = std::max(slid, by_now);
                ++still;
                off += by_now > 0;
            }
            const double most = 1000 * std::max(1.0, std::ceil(30.0 / rate));
            if (back > 0 || jump > most || slid > 0)
                printf("%d pictures a second, control %s: back by %.0f, ahead by %.0f; while held %d of %d off, by %.0f\n", rate, always ? "always" : "with ticks", back, jump, off, still, slid);
            CHECK(back == 0 && jump <= most && off == 0 && still > 1000 && g_at > 100000);
        }
    g_menu = false;
    control(1, 0);

    // The input.
    static uint8_t table[0x1000];
    uint8_t block[0x40];
    auto& slot = *reinterpret_cast<Poll*>(table + trml::IFACE_POLL);
    int32_t& hotkey = *reinterpret_cast<int32_t*>(table + IFACE_HOTKEY);
    uint8_t*& table_ptr = *reinterpret_cast<uint8_t**>(g_dll + g.iface);
    table_ptr = nullptr;
    game::hook_input();                                 // no table yet
    table_ptr = table;
    slot = exe_poll;
    game::set_running(false);                           // another of the three games runs: the table is not ours
    game::hook_input();
    CHECK(slot == exe_poll);
    game::set_running(true);
    game::hook_input();
    CHECK(slot != exe_poll);
    auto poll = [&] {
        memset(block, 0x11, sizeof block);
        hotkey = 7;
        return slot(block, 0);
    };
    poll();                                             // (nothing held after the level stood still above)
    g_input = 0b0101;
    CHECK(poll() == 0b0101 && block[0] == 0x55 && hotkey == 7);
    g_menu = true;
    CHECK(poll() == 0 && hotkey == -1);
    bool ok = true;
    for (uint32_t i = 0; i < sizeof block; ++i) {
        const uint8_t want = i < 4 || (i >= POLL_MOUSE_X && i < POLL_MOUSE_X + 8) ? 0
                             : i >= POLL_CAM_FROM && i < POLL_CAM_TO              ? 0x11 : 0x55;
        ok &= block[i] == want;
    }
    CHECK(ok);
    g_menu = false;
    g_input = 0b0110;                                   // one still held, one pressed as the menu closed
    CHECK(poll() == 0);
    g_input = 0b1110;
    CHECK(poll() == 0b1000);
    g_input = 0b1000;
    CHECK(poll() == 0b1000);
    g_input = 0b1100;                                   // let go and pressed again
    CHECK(poll() == 0b1100);

    // In a level the game does not even poll while it is held: the key that closed the menu is still not for the game.
    g_menu = true;
    CHECK(control(1, 0) == 0);
    g_menu = false;
    g_input = 0b0001;
    CHECK(control(1, 0) == 77 && poll() == 0);
    g_input = 0;
    CHECK(poll() == 0);
    g_input = 0b0001;
    CHECK(poll() == 0b0001);
    CHECK(!game::photo_mode());
    *reinterpret_cast<int32_t*>(table + IFACE_CAPTURE) = 1;
    CHECK(game::photo_mode());
    g_input = 0b1100;
    poll();

    // A button that is a mod's is not the game's too: what it does there is not seen until it is let go, nor a medipack; the ways she walks are.
    g_input = 0b100000000;                              // (held for a while already: it goes on)
    poll();
    Sleep(200);
    keys_tick(true, 0);                                 // (the control phase does this when the game's window is in front: here it is not)
    CHECK(poll() == 0b100000000 && hotkey == 7 && !pad_taken());
    g_pad = PAD_LB | PAD_Y;
    keys_tick(true, 0);
    g_input = 0b100100001;
    CHECK(pad_taken() && poll() == 0b100000001 && hotkey == -1);
    Sleep(200);
    CHECK(!pad_taken() && poll() == 0b100000001 && hotkey == 7);
    g_input = 0b100000001;
    g_pad = 0;
    keys_tick(true, 0);
    poll();
    g_input = 0b100100001;                              // the same without the other button
    g_pad = PAD_Y;
    keys_tick(true, 0);
    CHECK(poll() == 0b100100001 && hotkey == 7);
    g_pad = 0;
    g_input = 0b1100;
    control(1, 0);
    poll();

    // Another mod that wraps the same entry, over and over like this one does: no endless circle.
    for (int i = 0; i < 3; ++i) {
        g_other_next = slot;
        slot = other_mod_poll;
        game::hook_input();
        g_exe_polls = 0;
        CHECK(poll() == 0b1100 && g_exe_polls == 1);
    }
    // The player goes to another of the three games with the menu open: it is not covered by it, and gets its input.
    g_menu = true;
    CHECK(poll() == 0 && game::covered());
    g_input = 0;
    game::set_running(false);
    CHECK(!game::covered() && !game::focused() && poll() == 0);
    g_input = 0b0001;
    CHECK(poll() == 0b0001);

    // Its old graphics, for whoever draws: only if its letters are there too.
    using namespace classic;
    game::shared = table;                               // (as the launcher does)
    CHECK(!game::classic());                            // (nobody has said where they are)
    classic::from(g_dll, g, L"nowhere\\");
    CHECK(!ready() && !game::classic());
    classic::from(g_dll, g, wide(argv[2]) + L"\\TEX\\");
    CHECK(ready() && game::classic());
    table[IFACE_GRAPHICS] = 1;
    CHECK(ready() && !game::classic());
    table[IFACE_GRAPHICS] = 0;
    CHECK(game::classic());
    // A letter at any size: as large as asked for, on its line.
    const float unit = g.number == 3 ? 14.f : 12.f;
    const float one = width(L"0", unit);
    CHECK(one > 5 && one < 14 && abs(width(L"0000", unit * 2.5f) - one * 10) < 0.1f && width(L"", 20) == 0);
    for (const float digit : {unit, 20.f, 33.3f}) {
        std::vector<uint32_t> px(100 * 100);
        const Picture p = {px.data(), 100, 100};
        write(p, L"0", 10, 80, digit, {0xFFFFFF, 0});
        int top = 100, bottom = 0;
        for (int i = 0; i < 100 * 100; ++i)
            if ((px[i] >> 24) > 200) top = std::min(top, i / 100), bottom = std::max(bottom, i / 100);
        const float dot = digit / unit, high = static_cast<float>(bottom - top + 1);   // (dot: one of its picture's; a digit has a line of shade too)
        CHECK(std::fabs(static_cast<float>(bottom + 1 - 80)) <= dot + 0.5f && high >= digit - 1 && high <= digit + dot + 1);
    }
    // Partly or wholly outside the picture, very small, unknown letters: nothing is written elsewhere.
    std::vector<uint32_t> all(300 * 100, 0x01010101);
    const Picture p = {all.data() + 300 * 40, 300, 20};
    for (const float x : {-1000.f, -30.f, 280.f, 1000.f})
        for (const float y : {-500.f, 5.f, 30.f, 500.f}) write(p, L"M\u00E8\u0416\u30E9\u4E2D\uE000\u2191", x, y, 25, {0, 100}, 3), box(p, {static_cast<int>(x), static_cast<int>(y) - 20, 60, 40}, SELECTED, OWN, 255, 2);
    write(p, L"tiny", 5, 10, 1, {0, 100});
    bar(p, {-5, -5, 3, 3}, 2, OWN, false);
    bool outside = false;
    for (int i = 0; i < 300 * 100; ++i) outside |= (i < 300 * 40 || i >= 300 * 60) && all[i] != 0x01010101;
    CHECK(!outside);
    printf("(%d bytes of the game's code changed)\n", changed);
    const int code = finish();
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), static_cast<UINT>(code));   // (the game's DLL is not asked to clean up)
}
