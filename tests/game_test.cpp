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
#include "../core/hooks.h"
#include "../core/input.h"
#include "../core/keys.h"
#include "../core/model.h"
#include "check.h"
#include "which.h"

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

// A function that begins by reading through rip, as some of GOG's game do: hooked, the game's own still reads the same place.
static int64_t (*g_far_original)(int64_t) = nullptr;
static int64_t far_hook(int64_t n) { return g_far_original(n) + 1000; }
static void entry_through_rip() {
    uint8_t* const code = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    CHECK(code != nullptr);
    if (!code) return;
    // mov r9, [rip + 0x100 - 7]; lea rax, [r9 + rcx]; ret          and, 16 bytes on, the same with lea r9, [rip + ...]
    const uint8_t mov[] = {0x4C, 0x8B, 0x0D, 0xF9, 0x00, 0x00, 0x00, 0x49, 0x8D, 0x04, 0x09, 0xC3};
    const uint8_t lea[] = {0x4C, 0x8D, 0x0D, 0xE9, 0x00, 0x00, 0x00, 0x49, 0x8D, 0x04, 0x09, 0xC3};
    memcpy(code, mov, sizeof mov);
    memcpy(code + 16, lea, sizeof lea);
    const int64_t kept = 70000;
    memcpy(code + 0x100, &kept, 8);
    const auto read = reinterpret_cast<int64_t (*)(int64_t)>(code), where = reinterpret_cast<int64_t (*)(int64_t)>(code + 16);
    const int64_t there = reinterpret_cast<int64_t>(code + 0x100);
    CHECK(read(5) == 70005 && where(5) == there + 5);
    const uint8_t wrong[] = {0x4C, 0x8B, 0x0D, 0xF8, 0x00, 0x00, 0x00};
    void* o = nullptr;
    CHECK(!patch_entry(code, wrong, 7, reinterpret_cast<void*>(&far_hook), &o) && read(5) == 70005);
    CHECK(patch_entry(code, mov, 7, reinterpret_cast<void*>(&far_hook), &o));
    g_far_original = reinterpret_cast<int64_t (*)(int64_t)>(o);
    CHECK(read(5) == 71005 && g_far_original(5) == 70005);
    CHECK(patch_entry(code + 16, lea, 7, reinterpret_cast<void*>(&far_hook), &o));
    g_far_original = reinterpret_cast<int64_t (*)(int64_t)>(o);
    CHECK(where(5) == there + 1005 && g_far_original(5) == there + 5);
}

// The game's callers keep things in registers that a function is free to change, where they know that it does not: a hook that is
// an ordinary function gives them all back. Here a caller keeps five of them and xmm0 across a call with five arguments.
static int64_t (*g_sum_original)(int64_t, int64_t, int64_t, int64_t, int64_t) = nullptr;
static void (*g_none_original)(int64_t) = nullptr;
static double (*g_double_original)(double, double) = nullptr;
static bool g_arguments = false;
static void spoil() {
    asm volatile("xor %%eax, %%eax; xor %%ecx, %%ecx; xor %%edx, %%edx; xor %%r8d, %%r8d; xor %%r9d, %%r9d; xor %%r10d, %%r10d; xor %%r11d, %%r11d;"
                 "pxor %%xmm0, %%xmm0; pxor %%xmm1, %%xmm1; pxor %%xmm2, %%xmm2; pxor %%xmm3, %%xmm3; pxor %%xmm4, %%xmm4; pxor %%xmm5, %%xmm5"
                 : : : "rax", "rcx", "rdx", "r8", "r9", "r10", "r11", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5");
}
static int64_t sum_hook(int64_t a, int64_t b, int64_t c, int64_t d, int64_t e) {
    g_arguments = b == 0x333 && c == 0x44 && d == 5 && e == 0x1000000;
    spoil();
    const int64_t r = g_sum_original(a, b, c, d, e) + 7;
    spoil();
    return r;
}
static void none_hook(int64_t a) {
    g_none_original(a);
    spoil();
}
static double double_hook(double a, double b) {
    const double r = g_double_original(a, b) * 2;
    asm volatile("xor %%eax, %%eax; xor %%r11d, %%r11d; pxor %%xmm1, %%xmm1; pxor %%xmm5, %%xmm5" : : : "rax", "r11", "xmm1", "xmm5");
    return r;
}
static void registers_kept() {
    uint8_t* const code = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    CHECK(code != nullptr);
    if (!code) return;
    const auto put = [&](size_t at, std::initializer_list<uint8_t> bytes) { memcpy(code + at, bytes.begin(), bytes.size()); };
    // 0x000 sum: mov eax, ecx; add eax, [rsp + 0x28]; ret                               the first argument and the fifth
    // (what is in rax after the first bytes is still there when the original goes on into the function)
    const uint8_t sum[] = {0x8B, 0xC1, 0x03, 0x44, 0x24, 0x28};
    memcpy(code, sum, sizeof sum), code[6] = 0xC3;
    // 0x100 its caller: sub rsp, 0x38; mov r11, 0x1111; mov r10, 0x2222; mov rdx, 0x333; mov r8, 0x44; mov r9, 5; movq xmm0, rcx;
    //                   mov qword [rsp + 0x20], 0x1000000; call sum; add rax, r11, r10, rdx, r8, r9; movq rcx, xmm0; add rax, rcx;
    //                   add rsp, 0x38; ret
    put(0x100, {0x48, 0x83, 0xEC, 0x38, 0x49, 0xC7, 0xC3, 0x11, 0x11, 0, 0, 0x49, 0xC7, 0xC2, 0x22, 0x22, 0, 0, 0x48, 0xC7, 0xC2, 0x33, 0x03, 0, 0,
                0x49, 0xC7, 0xC0, 0x44, 0, 0, 0, 0x49, 0xC7, 0xC1, 0x05, 0, 0, 0, 0x66, 0x48, 0x0F, 0x6E, 0xC1,
                0x48, 0xC7, 0x44, 0x24, 0x20, 0, 0, 0, 0x01, 0xE8, 0xC6, 0xFE, 0xFF, 0xFF,
                0x4C, 0x01, 0xD8, 0x4C, 0x01, 0xD0, 0x48, 0x01, 0xD0, 0x4C, 0x01, 0xC0, 0x4C, 0x01, 0xC8, 0x66, 0x48, 0x0F, 0x7E, 0xC1, 0x48, 0x01, 0xC8,
                0x48, 0x83, 0xC4, 0x38, 0xC3});
    const auto caller = reinterpret_cast<int64_t (*)(int64_t)>(code + 0x100);
    const int64_t kept = 0x1111 + 0x2222 + 0x333 + 0x44 + 5 + 0x1000000;
    CHECK(caller(100) == 200 + kept);
    void* o = nullptr;
    CHECK(patch_entry(code, sum, sizeof sum, reinterpret_cast<void*>(&sum_hook), &o, TRML_RESULT_INT));
    g_sum_original = reinterpret_cast<int64_t (*)(int64_t, int64_t, int64_t, int64_t, int64_t)>(o);
    CHECK(caller(100) == 200 + kept + 7 && g_arguments);
    // 0x200 nothing: mov [rsp + 8], rcx; ret      0x300 its caller: sub rsp, 0x28; mov rax, 0x7777; call; add rsp, 0x28; ret
    const uint8_t none[] = {0x48, 0x89, 0x4C, 0x24, 0x08};
    memcpy(code + 0x200, none, sizeof none), code[0x205] = 0xC3;
    put(0x300, {0x48, 0x83, 0xEC, 0x28, 0x48, 0xC7, 0xC0, 0x77, 0x77, 0, 0, 0xE8, 0xF0, 0xFE, 0xFF, 0xFF, 0x48, 0x83, 0xC4, 0x28, 0xC3});
    const auto holder = reinterpret_cast<int64_t (*)()>(code + 0x300);
    CHECK(holder() == 0x7777);
    CHECK(patch_entry(code + 0x200, none, sizeof none, reinterpret_cast<void*>(&none_hook), &o, TRML_RESULT_NONE));
    g_none_original = reinterpret_cast<void (*)(int64_t)>(o);
    CHECK(holder() == 0x7777);
    // 0x400 a sum of doubles: addsd xmm0, xmm1; nop; ret
    const uint8_t doubles[] = {0xF2, 0x0F, 0x58, 0xC1, 0x90};
    memcpy(code + 0x400, doubles, sizeof doubles), code[0x405] = 0xC3;
    const auto add = reinterpret_cast<double (*)(double, double)>(code + 0x400);
    CHECK(add(1.5, 2.25) == 3.75);
    CHECK(patch_entry(code + 0x400, doubles, sizeof doubles, reinterpret_cast<void*>(&double_hook), &o, TRML_RESULT_FLOAT));
    g_double_original = reinterpret_cast<double (*)(double, double)>(o);
    CHECK(add(1.5, 2.25) == 7.5);
    CHECK(!patch_entry(code + 0x500, doubles, sizeof doubles, reinterpret_cast<void*>(&double_hook), &o, 3));   // no such result
}

static SHORT g_key = 0;
static unsigned g_pad = 0;
static bool g_ctrl = false;
static int g_presses = 0;

// <game> <its folder>
int main(int argc, char** argv) {
    if (argc != 3 || !find_game(atoi(argv[1]))) return 2;
    wchar_t path[MAX_PATH];
    GetFullPathNameW((L"..\\original" + std::to_wstring(atoi(argv[1])) + L".dll").c_str(), MAX_PATH, path, nullptr);
    const Game* const known = game_of(atoi(argv[1]), path);   // (Steam's or GOG's)
    CHECK(known != nullptr);
    if (!known) return finish();
    const Game& g = *known;
    printf("%s\n", g.build);
    entry_through_rip();
    registers_kept();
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
