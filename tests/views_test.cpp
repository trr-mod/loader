// The mods' views, without a menu: a game window of our own (outside the screen, never in front), and keys and a pad that
// exist only here. The mouse hook is not covered.
#include <atomic>
#include <mutex>

#include "../core/game.h"
#include "../core/input.h"
#include "../core/model.h"
#include "../core/views.h"
#include "check.h"

using namespace trml;

static std::atomic<bool> g_focus{true}, g_level{true}, g_photo{false}, g_menu{false};
static HWND g_game = nullptr;

namespace trml::game {   // in place of core/game.cpp
uint8_t* base = nullptr;
int language() { return 0; }
bool covered() { return g_menu || views::screen_open(); }
bool in_level() { return g_level; }
bool photo_mode() { return g_photo; }
void hook_input() {}
HWND window() { return g_game; }
bool focused() { return g_focus; }
}  // namespace trml::game

static std::atomic<SHORT> g_keys[256];
static std::atomic<unsigned> g_pad{0};
static std::atomic<short> g_stick{0};

template <class F> static bool soon(F f, int ms = 2000) {
    for (int t = 0; t < ms; t += 5) {
        if (f()) return true;
        Sleep(5);
    }
    return f();
}
static void tap(int vk) {
    g_keys[vk] = static_cast<SHORT>(0x8000);
    Sleep(60);
    g_keys[vk] = 0;
    Sleep(60);
}
static bool visible(const wchar_t* title, RECT* at = nullptr) {
    HWND h = FindWindowW(L"TrrModLoaderView", title);
    if (h && at) GetWindowRect(h, at);
    return h && IsWindowVisible(h);
}
static bool big_visible() { return visible(L"m.big"); }
static bool hud_visible() { return visible(L"m.hud"); }

// The mod's side.
static std::atomic<bool> g_ready{true}, g_crash{false};
static std::atomic<int> g_opened{0}, g_closed{0}, g_draws{0}, g_space{0}, g_m_presses{0}, g_freshes{0};
static std::atomic<float> g_axis{0};
static std::atomic<DWORD> g_thread{0};

int main() {
    log_open(L"test.log");
    g_game = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP, -6000, -6000, 1280, 720, nullptr,
                             nullptr, nullptr, nullptr);
    input() = {[](int vk) -> SHORT { return g_keys[vk]; },
               [](Pad* p) {
                   *p = {};
                   p->buttons = g_pad;
                   p->x = g_stick;
                   return true;
               },
               false};
    TrmlMod& m = mods().emplace_back();
    TrmlMod& bad = mods().emplace_back();
    m.id = "m";
    bad.id = "bad";
    m.state = bad.state = MOD_LOADED;
    std::string why;
    TrmlRow r = {};
    r.size = sizeof r;
    r.kind = TRML_KEY;
    r.id = "key";
    r.label = "Key";
    r.value = 'M';
    CHECK(add_row(m, r, &why));
    r.id = "taken";
    r.on_press = [](void*, const char*) {};
    CHECK(add_row(m, r, &why));

    // What makes no sense is refused.
    const char* no = "";
    TrmlView v = {};
    CHECK(!views::add(m, v, &no));
    v.size = sizeof v;
    v.kind = TRML_SCREEN;
    v.id = "big";
    v.key = "key";
    CHECK(!views::add(m, v, &no));                      // no draw
    v.place = [](void*, int32_t, int32_t, TrmlRect*) { return g_ready ? 1 : 0; };
    v.shown = [](void*, int open) { ++(open ? g_opened : g_closed); };
    v.draw = [](void*, const TrmlFrame* f) {
        ++g_draws;
        g_thread = GetCurrentThreadId();
        g_axis = f->input->stick_x;
        if (f->input->keys[VK_SPACE] & 2) ++g_space;
        if (f->input->keys['M'] & 2) ++g_m_presses;
        if (!f->fresh) return 0;
        ++g_freshes;
        for (int i = 0; i < f->w * f->h; ++i) f->pixels[i] = 0x80404040;
        return f->w == 1280 && f->h == 720 ? 1 : 0;
    };
    v.id = "Not An Id";
    CHECK(!views::add(m, v, &no));
    v.id = "big";
    v.key = "none";
    CHECK(!views::add(m, v, &no));
    v.key = "taken";
    CHECK(!views::add(m, v, &no));
    v.key = "key";
    CHECK(views::add(m, v, &no) && !views::add(m, v, &no));
    TrmlView h = {};
    h.size = sizeof h;
    h.kind = TRML_HUD;
    h.id = "hud";
    h.place = [](void*, int32_t ww, int32_t wh, TrmlRect* at) {
        *at = {ww - 110, wh - 60, 100, 50};
        return 1;
    };
    h.draw = [](void*, const TrmlFrame* f) -> int {
        f->pixels[0] = 0xFFFFFFFF;
        return f->fresh && !f->input ? 1 : 0;
    };
    CHECK(views::add(m, h, &no));
    h.id = "crash";
    h.draw = [](void*, const TrmlFrame* f) -> int {
        if (g_crash) *static_cast<volatile int*>(nullptr) = 1;
        return f->fresh;
    };
    CHECK(views::add(bad, h, &no));
    CHECK(!views::screen_open());
    views::start();

    // The HUD: only while playing, with nothing over it.
    RECT at = {};
    CHECK(soon(hud_visible) && visible(L"m.hud", &at) && at.left == -6000 + 1170 && at.top == -6000 + 660 && at.right - at.left == 100);
    for (std::atomic<bool>* off : {&g_focus, &g_level}) {
        *off = false;
        CHECK(soon([] { return !hud_visible(); }));
        *off = true;
        CHECK(soon(hud_visible));
    }
    for (std::atomic<bool>* on : {&g_photo, &g_menu}) {
        *on = true;
        CHECK(soon([] { return !hud_visible(); }));
        *on = false;
        CHECK(soon(hud_visible));
    }

    // The screen's key opens it; the game is held from that moment.
    g_keys['M'] = static_cast<SHORT>(0x8000);
    press(m, 0);
    flush_events();
    CHECK(views::screen_open() && soon(big_visible) && soon([] { return !hud_visible(); }));
    CHECK(g_opened == 1 && g_thread != GetCurrentThreadId());
    Sleep(150);
    CHECK(views::screen_open() && g_m_presses == 0);    // still held: not a press
    g_keys['M'] = 0;
    Sleep(60);
    tap(VK_SPACE);
    CHECK(g_space == 1 && views::screen_open());
    g_stick = 32767;
    CHECK(soon([] { return g_axis > 0.99f; }));
    g_stick = 4000;                                     // a worn stick at rest
    CHECK(soon([] { return g_axis == 0; }));
    g_stick = 0;

    // Behind another program it waits.
    g_focus = false;
    CHECK(soon([] { return !big_visible(); }) && views::screen_open());
    g_keys[VK_ESCAPE] = static_cast<SHORT>(0x8000);     // (for that program)
    Sleep(60);
    g_ready = false;                                    // (the game is a moment late)
    g_focus = true;
    Sleep(100);
    g_ready = true;
    g_keys[VK_ESCAPE] = 0;
    CHECK(soon(big_visible) && views::screen_open());

    tap('M');
    CHECK(!views::screen_open() && soon([] { return !big_visible(); }) && g_closed == 1 && soon(hud_visible));
    // A key with Ctrl: without it, it does not close the screen.
    CHECK(set_value(m, "key", 'M' | TRML_CTRL) && views::show(m, "big", true) && soon(big_visible) && soon([] { return g_opened == 2; }));
    tap('M');
    CHECK(views::screen_open());
    g_keys[VK_CONTROL] = static_cast<SHORT>(0x8000);
    tap('M');
    g_keys[VK_CONTROL] = 0;
    CHECK(!views::screen_open() && soon([] { return !big_visible() && g_closed == 2; }) && set_value(m, "key", 'M'));
    // Every other way to close it.
    int n = 2;
    auto reopen = [&] {
        CHECK(views::show(m, "big", true) && views::screen_open() && soon(big_visible));
        return soon([&] { return g_opened == n + 1; });
    };
    auto closed = [&] { return soon([&] { return !views::screen_open() && !big_visible() && g_closed == n + 1; }) && ++n; };
    CHECK(reopen());
    tap(VK_ESCAPE);
    CHECK(closed());
    CHECK(reopen());
    g_pad = 0x2000;
    CHECK(closed());
    g_pad = 0;
    change_pad(m, 0, PAD_LB | PAD_Y);                   // its key's own button
    CHECK(reopen());
    g_pad = PAD_Y;
    Sleep(100);
    CHECK(views::screen_open());
    g_pad = PAD_LB | PAD_Y;
    CHECK(closed());
    g_pad = 0;
    CHECK(reopen());
    views::show(m, "big", false);
    CHECK(closed());
    CHECK(reopen());
    views::close_screen();
    CHECK(closed());
    CHECK(reopen());
    g_ready = false;
    CHECK(closed());
    CHECK(views::show(m, "big", true) && soon([] { return !views::screen_open(); }) && g_opened == n);   // not ready: never opens
    g_ready = true;
    CHECK(!views::show(m, "hud", true) && !views::show(bad, "big", true));

    // Another size: a new picture. The game window's own picture is not drawn again while nothing changes.
    CHECK(g_freshes == 1);

    // A view that crashes: its mod is switched off, the others go on.
    g_crash = true;
    CHECK(soon([&] { Hold l(model_lock()); return bad.state == MOD_FAILED; }) && soon([] { return !visible(L"bad.crash"); }));
    CHECK(hud_visible() && reopen());
    fail(m, "test");                                    // a mod that is switched off while its screen is open
    CHECK(soon([] { return !views::screen_open() && !big_visible() && !hud_visible(); }));

    const int code = finish();
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), static_cast<UINT>(code));   // (the thread never ends by itself)
}
