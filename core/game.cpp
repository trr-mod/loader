// How the game is held and its input kept from it follows Tomb Raider Remastered Remastered (src/wheel.cpp, src/gate.cpp;
// linerec, MIT).
#include "game.h"

#include <atomic>
#include <cstring>
#include <utility>

#include "../common/games.h"
#include "classic.h"
#include "hooks.h"
#include "keys.h"
#include "lang.h"
#include "model.h"
#include "views.h"

namespace trml::game {

uint8_t* base = nullptr;
const Game* which = nullptr;
uint32_t bit() { return which ? which->bit : 0; }
const uint8_t* shared = nullptr;

namespace {

std::atomic<bool> g_running{false};

std::atomic<bool (*)()> g_menu_open{nullptr};
bool menu_open() {
    const auto f = g_menu_open.load();
    return f && f();
}

template <class T> T& at(uint32_t rva) { return *reinterpret_cast<T*>(base + rva); }

using LaraControlFn = void (*)(uintptr_t);
using ControlFn = int64_t (*)(int ticks, int demo);
using DrawFn = int (*)();
using PollFn = uint32_t (*)(void* block, int demo);

ControlFn g_control = nullptr;
DrawFn g_draw = nullptr;
std::atomic<ULONGLONG> g_level_ms{0};
bool g_held = false;            // game thread: the last control phase that had ticks was held
int32_t g_frame_frac = 0;       // game thread: what the exe has written for the next picture (draw_hook)
uint32_t g_ignore = 0;          // game thread: held keys the game is not to see until let go
bool g_was_shut = false;        // game thread: at the last poll, or the last held control phase (which polls nothing)
ULONGLONG g_since[32] = {};     // game thread: when each input of the game began, 0 while it is not held
constexpr uint32_t WAYS = 0xF;  // forward, back, left, right

void lara_control_hook(uintptr_t arg) {
    run_ticks(TRML_TICK_PRE);
    reinterpret_cast<LaraControlFn>(base + which->lara_control)(arg);
    run_ticks(TRML_TICK_POST);
}

// While the menu or a screen is open in a level the game gets no ticks. Changes made in the menu reach the mods all the same.
int64_t control_hook(int ticks, int demo) {
    const bool menu = g_menu_open.load() != nullptr;
    if (ticks > 0) {   // (more than 30 pictures a second: between two ticks III comes here all the same, and nothing changes)
        const bool was_held = std::exchange(g_held, false);
        if (demo == 0 && at<void*>(which->lara_item)) {
            g_level_ms = GetTickCount64();
            g_held = covered();
            g_was_shut |= g_held;
            keys_tick(!g_held && focused(), menu ? static_cast<int>(value_of(mods()[0], "menu_key")) : 0);
        }
        if (g_draw && (g_held || was_held)) at<int32_t>(which->frame_frac) = g_held ? FRAME_FRAC_LATEST : g_frame_frac;
    }
    flush_events();
    if (!menu) {   // (the menu saves on its own thread)
        static ULONGLONG saved = 0;
        const ULONGLONG now = GetTickCount64();
        if (now - saved > 2000) {
            saved = now;
            save_all();
        }
    }
    return g_held ? 0 : g_control(ticks, demo);
}

// After the draw phase the exe writes how far the next picture is between the last two ticks, and says how many ticks come before it:
// while they are held, at the latest one (else what moved last slides back and forth). The control phase after it is where they are
// held, or let go on: there the next picture is put right too.
int draw_hook() {
    const int ticks = g_draw();
    int32_t& frac = at<int32_t>(which->frame_frac);
    g_frame_frac = frac;
    if (g_held) frac = FRAME_FRAC_LATEST;
    return ticks;
}

// ---- the input: the exe's poll, called through its table by every loop of the game that reads keys or the pad ----

std::atomic<PollFn> g_poll{nullptr};       // what the table held before ours
std::atomic<PollFn> g_exe_poll{nullptr};   // the first one found: the exe's own

// The inputs of the game that a button of the controller has just begun, where that button is a mod's or the menu's (keys.h). Not the
// ways she walks: a stick may be held meanwhile.
uint32_t begun(uint32_t f) {
    const ULONGLONG now = GetTickCount64();
    const bool taken = pad_taken();
    uint32_t got = 0;
    for (int i = 0; i < 32; ++i) {
        if (!(f >> i & 1)) g_since[i] = 0;
        else if (!g_since[i]) g_since[i] = now;
        if (taken && g_since[i] && now - g_since[i] < 150) got |= 1u << i;
    }
    return got & ~WAYS;
}

uint32_t poll_hook(void* block, int demo) {
    // Another mod may wrap the same entry again and again, each then calling the other: the second time round goes
    // straight to the exe.
    static int depth = 0;
    if (depth) return g_exe_poll.load()(block, demo);
    ++depth;
    const bool shut = covered();
    uint8_t* b = static_cast<uint8_t*>(block);
    uint8_t cam[POLL_CAM_TO - POLL_CAM_FROM];
    if (shut && b) memcpy(cam, b + POLL_CAM_FROM, sizeof cam);
    uint32_t f = g_poll.load()(block, demo);
    if (shut) {
        g_ignore |= f;
        f = 0;
        if (b) {   // no walking, no turning of the camera
            memcpy(b + POLL_CAM_FROM, cam, sizeof cam);
            memset(b, 0, 4);
            memset(b + POLL_MOUSE_X, 0, 8);
        }
        if (uint8_t* t = at<uint8_t*>(which->iface)) *reinterpret_cast<int32_t*>(t + IFACE_HOTKEY) = -1;
    } else {
        if (g_was_shut) g_ignore |= f;
        g_ignore |= begun(f);
        if (pad_taken())   // (a medipack on the pad)
            if (uint8_t* t = at<uint8_t*>(which->iface)) *reinterpret_cast<int32_t*>(t + IFACE_HOTKEY) = -1;
        g_ignore &= f;
        f &= ~g_ignore;
    }
    g_was_shut = shut;
    lang_refresh(language());
    flush_events();   // (also on the title screen, where there is no control phase)
    --depth;
    return f;
}

struct Find { HWND best; long long area; };
BOOL CALLBACK find_window(HWND h, LPARAM p) {
    auto* f = reinterpret_cast<Find*>(p);
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || GetWindow(h, GW_OWNER) ||
        (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW))   // (the overlays)
        return TRUE;
    RECT r;
    GetClientRect(h, &r);
    const long long area = static_cast<long long>(r.right) * r.bottom;
    if (area > f->area) *f = {h, area};
    return TRUE;
}

}  // namespace

bool install(uint8_t* dll, const Game& g) {
    which = &g;
    base = dll;
    void* o = nullptr;
    if (!patch_entry(dll + g.control_phase, g.control_bytes, sizeof g.control_bytes,
                     reinterpret_cast<void*>(&control_hook), &o)) {
        base = nullptr;
        return false;
    }
    g_control = reinterpret_cast<ControlFn>(o);
    if (!patch_call(dll + g.lara_call, dll + g.lara_control, reinterpret_cast<void*>(&lara_control_hook)))
        log("game: no ticks for the mods");
    if (patch_entry(dll + g.draw_phase, DRAW_BYTES, sizeof DRAW_BYTES, reinterpret_cast<void*>(&draw_hook), &o))
        g_draw = reinterpret_cast<DrawFn>(o);
    else log("game: the picture may shake while the menu holds the game");
    return true;
}

void set_running(bool on) { g_running = on; }
bool running() { return g_running; }

void set_held(bool (*f)()) { g_menu_open = f; }
// (The menu asked twice: it opens before it closes a screen, which may be just between the two questions.)
bool covered() { return g_running && (menu_open() || views::screen_open() || menu_open()); }

bool in_level() { return GetTickCount64() - g_level_ms < 300; }

bool photo_mode() {
    const uint8_t* table = base ? at<uint8_t* volatile>(which->iface) : nullptr;
    return table && *reinterpret_cast<const volatile int32_t*>(table + IFACE_CAPTURE) != 0;
}

int language() {
    const int l = shared ? *reinterpret_cast<const volatile int32_t*>(shared + IFACE_LANGUAGE) : -1;
    return l >= 0 && l < LANGS ? l : windows_language();
}

bool classic() {
    return shared && !(*(const_cast<const volatile uint8_t*>(shared) + IFACE_GRAPHICS) & 1) && classic::ready();
}

void hook_input() {            // (the table is the exe's, one for the three games)
    uint8_t* table = base && g_running ? at<uint8_t* volatile>(which->iface) : nullptr;
    if (!table) return;
    static Lock lock;
    Hold h(lock);
    auto* slot = reinterpret_cast<void* volatile*>(table + IFACE_POLL);
    void* cur = *slot;
    if (!cur || cur == reinterpret_cast<void*>(&poll_hook)) return;
    const bool first = !g_exe_poll;
    if (first) g_exe_poll = reinterpret_cast<PollFn>(cur);
    g_poll = reinterpret_cast<PollFn>(cur);
    InterlockedExchangePointer(slot, reinterpret_cast<void*>(&poll_hook));
    if (first) log("game: input hook in place");
}

HWND window() {
    static Lock lock;
    static HWND cached = nullptr;
    static ULONGLONG when = 0;
    Hold h(lock);
    const ULONGLONG now = GetTickCount64();
    if (!cached || !IsWindow(cached) || now - when > 1000) {
        Find f = {nullptr, 0};
        EnumWindows(find_window, reinterpret_cast<LPARAM>(&f));
        cached = f.best;
        when = now;
    }
    return cached;
}

bool focused() {
    if (!g_running) return false;
    DWORD pid = 0;
    HWND f = GetForegroundWindow();
    return f && GetWindowThreadProcessId(f, &pid) && pid == GetCurrentProcessId();
}

}  // namespace trml::game
