// The menu's window and thread with a game window of our own (outside the screen, never in front) and with keys and a pad
// that exist only here: the real keyboard and mouse are not touched. The mouse hook is therefore not covered.
#include <atomic>

#include "../common/games.h"
#include "../common/modlist.h"
#include "../core/classic.h"
#include "../core/files.h"
#include "../core/game.h"
#include "../core/input.h"
#include "../core/views.h"
#include "../menu/draw.h"
#include "../menu/window.h"
#include "check.h"
#include "which.h"

using namespace trml;

static std::atomic<bool> g_focus{true};
static HWND g_game = nullptr;
static bool (*g_held)() = nullptr;

static std::atomic<bool> g_old{false};   // the graphics
namespace trml::game {   // in place of core/game.cpp
uint8_t* base = nullptr;
void set_held(bool (*f)()) { g_held = f; }
int language() { return 0; }
bool covered() { return g_held && (g_held() || views::screen_open() || g_held()); }
bool photo_mode() { return false; }
uint32_t bit() { return TRML_GAME_TR2; }
bool in_level() { return true; }
void hook_input() {}
HWND window() { return g_game; }
bool classic() { return g_old; }
bool focused() { return g_focus; }
}  // namespace trml::game

static std::atomic<SHORT> g_keys[256];
static std::atomic<unsigned> g_pad{0};
static std::atomic<short> g_stick{0};
static std::atomic<BYTE> g_trigger{0};
static SHORT key(int vk) {
    const SHORT v = g_keys[vk];
    if (v & 1) g_keys[vk] = static_cast<SHORT>(v & ~1);
    return v;
}
static std::atomic<int> g_ticks{0};                     // the menu's: it asks for the pad once in each
static bool pad(Pad* p) {
    static const DWORD menu = GetCurrentThreadId();     // (a screen asks too, but there is none at first)
    if (GetCurrentThreadId() == menu) ++g_ticks;
    *p = {};
    p->buttons = g_pad;
    p->y = g_stick;
    p->lt = g_trigger;
    return true;
}

template <class F> static bool soon(F f, int ms = 2000) {
    for (int t = 0; t < ms; t += 5) {
        if (f()) return true;
        Sleep(5);
    }
    return f();
}
static void ticks() {                                   // time for it to be seen, also when the computer is busy
    const int from = g_ticks;
    Sleep(50);
    soon([&] { return g_ticks - from >= 3; });
}
static void tap(int vk) {
    g_keys[vk] = static_cast<SHORT>(0x8000);
    ticks();
    g_keys[vk] = 0;
    ticks();
}
static void pad_tap(unsigned b) {
    g_pad = b;
    ticks();
    g_pad = 0;
    ticks();
}

static bool overlay_visible() {
    bool v = false;
    EnumWindows([](HWND h, LPARAM p) -> BOOL {
        DWORD pid;
        wchar_t c[32], t[32];
        GetWindowThreadProcessId(h, &pid);
        if (pid == GetCurrentProcessId() && GetClassNameW(h, c, 32) && !wcscmp(c, L"TrrModLoader") &&
            GetWindowTextW(h, t, 32) && !wcscmp(t, L"TRR Mod Loader"))
            *reinterpret_cast<bool*>(p) = IsWindowVisible(h);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&v));
    return v;
}

// [the folder of Tomb Raider I, with its DLL in ..\original1.dll: for the look of its old graphics]
int main(int argc, char** argv) {
    wchar_t cwd[MAX_PATH];
    GetCurrentDirectoryW(MAX_PATH, cwd);
    const std::wstring dir = std::wstring(cwd) + L"\\";
    log_open(dir + L"test.log");
    g_game = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP, -6000, -6000, 1280, 720, nullptr,
                             nullptr, nullptr, nullptr);

    for (int i = 0; i < 2; ++i) mods().emplace_back().state = MOD_LOADED;
    TrmlMod &own = mods()[0], &a = mods()[1];
    own.id = "loader";
    own.title = L"Loader";
    own.ini = dir + L"loader.ini";
    a.id = "a";
    a.title = L"A";
    a.ini = dir + L"a.ini";
    std::string why;
    TrmlRow r = {};
    r.size = sizeof r;
    r.kind = TRML_KEY;
    r.id = "menu_key";
    r.label = "Menu key";
    r.value = VK_F11;
    CHECK(add_row(own, r, &why));
    default_pad(own, "menu_key", PAD_LS | PAD_RS);
    r.kind = TRML_TOGGLE;
    r.id = "other";
    r.value = 1;
    CHECK(add_row(own, r, &why));
    r.id = "on";
    r.value = 0;
    CHECK(add_row(a, r, &why));
    r.kind = TRML_SLIDER;
    r.id = "slider";
    r.hi = 100;
    r.step = 1;
    CHECK(add_row(a, r, &why));
    r.kind = TRML_KEY;
    r.id = "key";
    r.value = 'K';
    CHECK(add_row(a, r, &why));
    a.file = L"a.dll";
    TrmlMod& b = mods().emplace_back();
    b.file = L"b.dll";
    files_add_rows();                                   // own: 0 menu_key, 1 other, 2 heading, 3 a.dll, 4 b.dll

    TrmlView v = {};                                    // a screen of A's
    v.size = sizeof v;
    v.kind = TRML_SCREEN;
    v.id = "big";
    v.draw = [](void*, const TrmlFrame* f) { return static_cast<int>(f->fresh); };
    const char* no = "";
    CHECK(views::add(a, v, &no));

    g_keys[VK_END] = static_cast<SHORT>(0x8000);        // some keyboards have a key that is always held: it must not matter
    input() = {key, pad, false};
    views::start();
    window::start();
    CHECK(g_held && !g_held());
    Sleep(200);
    g_focus = false;
    tap(VK_F11);                                        // another program is in front
    CHECK(!window::open());
    g_focus = true;
    Sleep(50);
    g_keys[VK_F11] = 1;                                 // pressed and let go between two ticks
    CHECK(soon([] { return g_held(); }) && soon(overlay_visible));
    tap(VK_RETURN);                                    // the page of A, on its first row
    tap(VK_RETURN);
    CHECK(value_of(a, "on") == 1);
    tap(VK_DOWN);
    tap(VK_RIGHT);
    CHECK(value_of(a, "slider") == 1);
    g_keys[VK_RIGHT] = static_cast<SHORT>(0x8000);      // held: goes on by itself
    CHECK(soon([&] { return value_of(a, "slider") >= 6; }, 3000));
    g_keys[VK_RIGHT] = 0;
    Sleep(50);

    // A new key: the one that opened the row and the menu's own are not taken for commands.
    tap(VK_DOWN);
    tap(VK_RETURN);
    Sleep(50);
    CHECK(value_of(a, "key") == 'K');
    tap(VK_F11);
    CHECK(window::open() && value_of(a, "key") == VK_F11);
    tap(VK_RETURN);
    tap(VK_LSHIFT);
    CHECK(value_of(a, "key") == VK_LSHIFT);
    tap(VK_RETURN);
    tap(VK_ESCAPE);                                     // keeps the key, stays on the page
    CHECK(window::open() && value_of(a, "key") == VK_LSHIFT);

    // Behind another program the menu is not shown; back in front it is again.
    g_focus = false;
    CHECK(soon([] { return !overlay_visible(); }) && window::open());
    g_focus = true;
    CHECK(soon(overlay_visible));

    // The player goes to the old graphics while it is open, and back: it is drawn again. (Their panel is wider: the place of "Back".)
    if (argc == 2) {
        const auto* own = reinterpret_cast<const uint8_t*>(LoadLibraryExW(L"..\\original1.dll", nullptr, DONT_RESOLVE_DLL_REFERENCES));
        CHECK(own);
        const Game* const game = game_of(1, L"..\\original1.dll");   // (Steam's or GOG's)
        CHECK(game != nullptr);
        if (!game) return finish();
        classic::from(own, *game, wide(argv[1]) + L"\\TEX\\");
        CHECK(classic::ready());
        const auto back = [] {
            float x = 0, y = 0;
            CHECK(hit_find(HIT_NAV, NAV_BACK, 0, &x, &y));
            return x;
        };
        const float at = back();
        g_old = true;
        ticks();
        CHECK(back() > at + 20 && overlay_visible());
        const float there = back();
        tap(VK_ESCAPE);
        tap(VK_RETURN);
        CHECK(window::open() && back() == there);
        g_old = false;
        ticks();
        CHECK(back() == at && overlay_visible());
    }

    // Page, hub, closed; everything is saved by then.
    tap(VK_ESCAPE);
    CHECK(window::open());
    tap(VK_ESCAPE);
    CHECK(!window::open() && soon([] { return !overlay_visible(); }));
    CHECK(ini_get(a.ini, "settings", "on") == "1" && ini_get(a.ini, "settings", "key") == "LShift");
    set_value(a, "on", 0);                              // by the mod, with the menu closed
    CHECK(soon([&] { return ini_get(a.ini, "settings", "on") == "0"; }, 4000));

    // The pad: one stick is not enough; both open it, the stick and A work, B goes back.
    pad_tap(0x40);
    CHECK(!window::open());
    pad_tap(0xC0);
    CHECK(window::open());
    pad_tap(0x1000);
    pad_tap(0x1000);
    CHECK(value_of(a, "on") == 1);
    g_stick = -30000;
    Sleep(50);
    g_stick = 0;
    Sleep(50);
    const double before = value_of(a, "slider");
    pad_tap(8);
    CHECK(value_of(a, "slider") == before + 1);
    pad_tap(0x2000);

    // The loader's page: Shift and an arrow, or LB / RB, move a file; an arrow alone moves the selection.
    tap(VK_UP);                                         // (from A round to the loader, the last)
    tap(VK_RETURN);
    tap(VK_DOWN);
    tap(VK_DOWN);                                       // a.dll
    g_keys[VK_SHIFT] = static_cast<SHORT>(0x8000);
    tap(VK_DOWN);
    g_keys[VK_SHIFT] = 0;
    CHECK(own.rows[4].user == &a && list_read(own.ini)[0].file == L"b.dll");
    pad_tap(0x0100);
    CHECK(own.rows[3].user == &a && list_read(own.ini)[0].file == L"a.dll");
    pad_tap(0x0200);
    CHECK(own.rows[4].user == &a);
    tap(VK_UP);
    tap(VK_RETURN);
    CHECK(own.rows[3].user == &b && own.rows[3].value == 1 && list_read(own.ini)[0].on);
    pad_tap(0x2000);
    pad_tap(0x2000);
    CHECK(!window::open());
    // One thing at a time: a screen opened from the menu closes it, the menu closes a screen; the game is held throughout.
    static std::atomic<bool> gap{false}, watch{true};
    tap(VK_F11);
    CHECK(window::open());
    HANDLE t = CreateThread(nullptr, 0, [](LPVOID) -> DWORD {
        while (watch)
            if (!game::covered()) gap = true;
        return 0;
    }, nullptr, 0, nullptr);
    Sleep(20);
    CHECK(views::show(a, "big", true) && soon([] { return !window::open(); }) && views::screen_open());
    Sleep(100);
    tap(VK_F11);
    CHECK(window::open() && !views::screen_open());
    watch = false;
    WaitForSingleObject(t, 1000);
    CHECK(!gap);
    tap(VK_F11);
    CHECK(!window::open());
    // Shift in the list asks for the page's key at once; Esc takes that back, and so does Shift+Tab (Steam's); Delete in the list
    // removes the key.
    const auto key_now = [&] { Hold h(model_lock()); return page_key(a); };
    tap(VK_F11);
    tap(VK_UP);                                         // (from the loader's page, the last one, to A)
    const auto shift = [](SHORT v) { g_keys[VK_SHIFT] = g_keys[VK_LSHIFT] = v; ticks(); };
    const SHORT held = static_cast<SHORT>(0x8000);
    shift(held);
    tap(VK_TAB);
    shift(0);
    tap(VK_F7);
    CHECK(window::open() && key_now() == 0);
    shift(held);
    shift(0);
    tap(VK_ESCAPE);                                     // only this, not the menu
    tap(VK_F7);
    CHECK(window::open() && key_now() == 0);
    shift(held);
    shift(0);
    shift(held);                                        // (once more: it still waits)
    shift(0);
    tap(VK_F7);
    CHECK(window::open() && key_now() == VK_F7);        // (and the page is not opened by it at once)
    tap(VK_DELETE);
    CHECK(window::open() && key_now() == 0);
    shift(held);
    tap(VK_F8);                                         // with Shift still held
    shift(0);
    CHECK(window::open() && key_now() == VK_F8);
    g_keys[VK_SHIFT] = g_keys[VK_LSHIFT] = 1;           // pressed and let go between two ticks
    ticks();
    tap(VK_F7);
    CHECK(window::open() && key_now() == VK_F7);
    tap(VK_ESCAPE);
    CHECK(!window::open() && soon([&] { return ini_get(a.ini, "settings", "page-key") == "F7"; }));
    shift(held);                                        // in the game they are the game's
    shift(0);
    tap('J');
    tap(VK_DELETE);
    CHECK(!window::open() && key_now() == VK_F7);

    // Keys with others held: Ctrl+L is not L, and one alone counts when it is let go. In the list the Shift that asks is not part of
    // it, a second one is; but a key that is set with Shift does what it is set for.
    const auto with = [&](std::initializer_list<int> keys, int vk) {
        for (int k : keys) g_keys[k] = held;
        ticks();
        if (vk) tap(vk);
        for (int k : keys) g_keys[k] = 0;
        ticks();
    };
    const auto ask = [&] { shift(held); shift(0); };
    tap(VK_F11);                                        // on A
    ask();
    with({VK_CONTROL, VK_LCONTROL}, 'L');
    CHECK(window::open() && key_now() == ('L' | TRML_CTRL));
    ask();
    with({VK_SHIFT, VK_LSHIFT}, 0);                     // (Shift alone: it still waits)
    with({VK_SHIFT, VK_LSHIFT, VK_CONTROL, VK_LCONTROL}, VK_F5);
    CHECK(window::open() && key_now() == (VK_F5 | TRML_CTRL | TRML_SHIFT));
    ask();
    with({VK_MENU, VK_LMENU}, VK_TAB);                  // to another program: taken back
    tap(VK_F7);
    CHECK(window::open() && key_now() == (VK_F5 | TRML_CTRL | TRML_SHIFT));
    ask();
    with({VK_CONTROL, VK_LCONTROL}, 0);
    CHECK(window::open() && key_now() == VK_LCONTROL);
    set_page_key(a, 'L' | TRML_CTRL);
    ticks();
    tap(VK_ESCAPE);
    CHECK(!window::open() && soon([&] { return ini_get(a.ini, "settings", "page-key") == "Ctrl+L"; }));
    tap('L');
    CHECK(!window::open());
    with({VK_CONTROL}, 'L');
    CHECK(window::open());
    tap(VK_ESCAPE);                                     // (the page: it closes)
    CHECK(!window::open());
    set_page_key(own, 'L');                             // the loader's page on L, A's on Ctrl+L
    ticks();
    with({VK_CONTROL}, 'L');
    const double on_now = value_of(a, "on");
    tap(VK_RETURN);
    CHECK(value_of(a, "on") != on_now);                 // (A's)
    tap(VK_ESCAPE);
    set_page_key(own, 0);
    set_page_key(a, VK_F6 | TRML_SHIFT);
    ticks();
    tap(VK_F11);
    with({VK_SHIFT, VK_LSHIFT}, VK_F6);                 // from the list: the page, no new key
    CHECK(window::open() && key_now() == (VK_F6 | TRML_SHIFT));
    const double on_then = value_of(a, "on");
    tap(VK_RETURN);
    CHECK(value_of(a, "on") != on_then);
    tap(VK_ESCAPE);
    tap(VK_ESCAPE);
    CHECK(!window::open());
    CHECK(set_value(own, "menu_key", 'O' | TRML_CTRL | TRML_ALT));
    ticks();
    with({VK_CONTROL}, 'O');
    CHECK(!window::open());
    with({VK_CONTROL, VK_MENU}, 'O');
    CHECK(window::open());
    with({VK_CONTROL, VK_MENU}, 'O');
    CHECK(!window::open() && set_value(own, "menu_key", VK_F11));
    ticks();

    // As at first: F11 the list, Shift+F11 the loader's page, from the game and from the list.
    set_page_key(own, VK_F11 | TRML_SHIFT);
    ticks();
    with({VK_SHIFT, VK_LSHIFT}, VK_F11);
    CHECK(window::open());
    tap(VK_ESCAPE);                                     // (a page: closed at once, as opened by its key)
    CHECK(!window::open());
    tap(VK_F11);
    with({VK_SHIFT, VK_LSHIFT}, VK_F11);                // the page, not a key for what is selected
    CHECK(window::open() && page_key(own) == (VK_F11 | TRML_SHIFT));
    tap(VK_ESCAPE);                                     // back to the list
    CHECK(window::open());
    tap(VK_UP);                                         // (on A again, for what follows)
    tap(VK_ESCAPE);
    CHECK(!window::open());
    set_page_key(own, 0);

    // A page's own key: opens and closes it; Esc closes too. Not over a screen, nor behind another program; in the menu the
    // keys of the menu come first.
    set_page_key(a, 'P');
    ticks();
    tap('P');
    CHECK(window::open());
    const double was_on = value_of(a, "on");
    tap(VK_RETURN);                                     // (it is the page: its first row)
    CHECK(value_of(a, "on") != was_on);
    tap(VK_ESCAPE);
    CHECK(!window::open());
    tap('P');
    CHECK(window::open());
    tap('P');
    CHECK(!window::open());
    tap(VK_F11);
    tap('P');
    tap(VK_ESCAPE);                                     // back to the list
    CHECK(window::open());
    tap(VK_ESCAPE);
    CHECK(!window::open());
    g_focus = false;
    tap('P');
    g_focus = true;
    ticks();
    CHECK(!window::open());
    CHECK(views::show(a, "big", true) && soon([] { return views::screen_open(); }));
    tap('P');
    CHECK(!window::open() && views::screen_open());
    CHECK(views::show(a, "big", false) && soon([] { return !views::screen_open(); }));
    set_page_key(a, VK_DOWN);
    ticks();
    tap(VK_DOWN);
    CHECK(window::open());
    const double slider = value_of(a, "slider");
    tap(VK_DOWN);                                       // the next row, not closed
    tap(VK_LEFT);
    CHECK(window::open() && value_of(a, "slider") == slider - 1);
    tap(VK_ESCAPE);
    CHECK(!window::open());
    set_page_key(a, 0);
    ticks();

    // The buttons of the controller. In the list Y asks for that of a page: what is pressed together, once it is let go.
    const auto pads = [&](std::initializer_list<unsigned> down) {   // one after the other, then all let go
        for (unsigned b : down) {
            g_pad = g_pad | b;
            ticks();
        }
        g_pad = 0;
        ticks();
    };
    const auto page_now = [&] { Hold h(model_lock()); return page_pad(a); };
    const auto row_now = [&] { Hold h(model_lock()); return a.rows[find_row(a, "key")].pad; };
    const auto hint = [](int nav) { float x, y; return hit_find(HIT_NAV, nav, 0, &x, &y); };
    pads({PAD_LS, PAD_RS});
    CHECK(window::open() && hint(NAV_KEY));             // (what it says of Y; with the keyboard there is nothing to click for that)
    tap(VK_UP);
    tap(VK_DOWN);
    CHECK(!hint(NAV_KEY));
    pad_tap(PAD_UP);
    pad_tap(PAD_DOWN);
    CHECK(hint(NAV_KEY));
    pads({PAD_Y});
    CHECK(page_now() == 0);                             // (Y itself is not taken for it)
    pads({PAD_B});
    CHECK(window::open() && page_now() == 0);
    pads({PAD_Y});
    pads({PAD_LB, PAD_RB, PAD_X, PAD_A});               // too many: it still waits
    CHECK(page_now() == 0);
    pads({PAD_BACK, PAD_Y});
    CHECK(window::open() && page_now() == (PAD_BACK | PAD_Y) && hint(NAV_UNPAD));
    pad_tap(PAD_B);
    CHECK(!window::open() && soon([&] { return ini_get(a.ini, "settings", "pad-page-key") == "View+Y"; }));
    pads({PAD_BACK});
    pads({PAD_Y});
    CHECK(!window::open());
    pads({PAD_BACK, PAD_Y});                            // from the game: the page, on its first row
    const double on_before = value_of(a, "on");
    pad_tap(PAD_A);
    CHECK(window::open() && value_of(a, "on") != on_before);
    pads({PAD_BACK, PAD_Y});
    CHECK(!window::open());
    g_focus = false;
    pads({PAD_BACK, PAD_Y});
    g_focus = true;
    ticks();
    CHECK(!window::open());
    CHECK(views::show(a, "big", true) && soon([] { return views::screen_open(); }));
    pads({PAD_BACK, PAD_Y});
    CHECK(!window::open() && views::screen_open());
    CHECK(views::show(a, "big", false) && soon([] { return !views::screen_open(); }));
    // One of a mod: A asks for it, X takes it away, a trigger is a button; Esc and the keyboard work there too.
    pads({PAD_BACK, PAD_Y});
    pad_tap(PAD_DOWN);
    pad_tap(PAD_DOWN);
    const double key_was = value_of(a, "key");
    pad_tap(PAD_A);
    pads({PAD_RB, PAD_RIGHT});
    CHECK(row_now() == (PAD_RB | PAD_RIGHT) && value_of(a, "key") == key_was && hint(NAV_UNPAD));
    pad_tap(PAD_A);
    tap(VK_ESCAPE);
    CHECK(window::open() && row_now() == (PAD_RB | PAD_RIGHT));
    pad_tap(PAD_A);
    g_trigger = 255;
    ticks();
    g_trigger = 0;
    ticks();
    CHECK(row_now() == PAD_LT);
    pad_tap(PAD_X);
    CHECK(window::open() && row_now() == 0 && value_of(a, "key") == key_was);
    pad_tap(PAD_B);
    CHECK(!window::open());
    // A page on a button of the menu: there it is the menu's. The most exact one counts, and the menu can have another, or none.
    set_page_pad(a, PAD_DOWN);
    ticks();
    pads({PAD_LS, PAD_RS});
    pad_tap(PAD_DOWN);
    pad_tap(PAD_UP);
    CHECK(window::open() && hint(NAV_KEY));             // (still the list)
    pads({PAD_LS, PAD_RS});
    CHECK(!window::open());
    set_page_pad(a, PAD_LS | PAD_RS | PAD_A);
    ticks();
    pads({PAD_A, PAD_LS, PAD_RS});
    CHECK(window::open() && !hint(NAV_KEY));            // (A's page)
    pad_tap(PAD_B);
    CHECK(!window::open());
    set_page_pad(a, 0);
    change_pad(own, 0, PAD_START | PAD_X);
    ticks();
    pads({PAD_LS, PAD_RS});
    CHECK(!window::open());
    pads({PAD_START, PAD_X});
    CHECK(window::open());
    pads({PAD_START, PAD_X});
    change_pad(own, 0, 0);
    ticks();
    pads({PAD_LS, PAD_RS});
    CHECK(!window::open());
    const int code = finish();
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), static_cast<UINT>(code));   // (the menu thread never ends by itself)
}
