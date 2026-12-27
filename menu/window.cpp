// The overlay, its fades and the mouse follow Tomb Raider Remastered Remastered (src/menu.cpp; linerec, MIT).
#include "window.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <utility>

#include "../core/game.h"
#include "../core/input.h"
#include "../core/lang.h"
#include "../core/views.h"
#include "draw.h"
#include "menu.h"

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace trml::window {

namespace {

Menu g_menu;                             // the menu thread's, like all below that is not atomic
std::atomic<bool> g_open{false};
std::atomic<ULONGLONG> g_alive{0};       // its last tick: when it hangs, the game goes on and gets its input back

// ---------------------------------------------------------------- the keyboard

unsigned g_tick = 0;
bool g_down[256], g_pressed[256];
unsigned g_polled[256];

// Pressed since the last tick, also when it was let go again in between (bit 0). The same answer all tick long.
bool pressed(int vk) {
    if (g_polled[vk] != g_tick) {
        g_polled[vk] = g_tick;
        const SHORT s = input().key(vk);
        const bool down = (s & 0x8000) != 0;
        g_pressed[vk] = (down && !g_down[vk]) || (!down && (s & 1));
        g_down[vk] = down;
    }
    return g_pressed[vk];
}
// (Each key is asked, whatever the others say: a press must be new only once.)
template <class... Vk> bool any_pressed(Vk... vk) { return (int(pressed(vk)) + ...) > 0; }
bool down(int vk) {
    pressed(vk);
    return g_down[vk];
}

// What the open menu itself answers to: there a page's key that is one of these does not open the page.
bool menu_uses(int key) {
    static const int own[] = {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_NUMPAD8, VK_NUMPAD2, VK_NUMPAD4, VK_NUMPAD6, VK_RETURN, VK_SPACE,
                              VK_ESCAPE, VK_BACK, VK_DELETE, 'R', VK_LSHIFT, VK_RSHIFT, VK_LMENU, VK_RMENU};
    return !(key & (TRML_CTRL | TRML_ALT)) && std::find(std::begin(own), std::end(own), key & 255) != std::end(own);
}

int held_keys() { return (down(VK_CONTROL) ? TRML_CTRL : 0) | (down(VK_SHIFT) ? TRML_SHIFT : 0) | (down(VK_MENU) ? TRML_ALT : 0); }

// Pressed in this tick, with what is held with it, and no other key that says it more exactly. A mouse button comes from the
// hook while the menu is open. (lock held)
bool hit(int key, int button, int held) {
    const int vk = key & 255;
    if (!vk || !(int(pressed(vk)) | int(vk == button))) return false;
    const int rank = key_rank(key, vk, held);
    return rank >= 0 && rank >= best_rank(vk, held, true);
}

// The key of a page pressed in this tick, 0 none. All are asked every time (see any_pressed).
int page_key_pressed(int button, int held) {
    int got = 0;
    Hold h(model_lock());
    for (const TrmlMod& m : mods())
        if (hit(page_key(m), button, held) && !got) got = page_key(m);
    return got;
}

// The key the player chooses, with the Ctrl, Shift and Alt held with it; 0: none yet. Those held since before it was asked for
// do not count: in the list Shift is what asks. One of them alone counts when it is let go, but for Shift in the list.
int g_before = 0;                        // those
int chosen(int button, bool first, bool hub, int held) {
    static unsigned alone = 0;           // pressed since: a bit for each of VK_LSHIFT..VK_RMENU
    if (first) {
        g_before = held;
        alone = 0;
    }
    g_before &= held;
    int got = button;
    for (int vk = 3; vk < 256; ++vk) {
        if (vk >= VK_SHIFT && vk <= VK_MENU) continue;                   // (told apart: left and right)
        if (vk == VK_CANCEL || (vk >= VK_LWIN && vk <= VK_APPS)) continue;
        if (!pressed(vk) || first) continue;                             // (the first tick: what was pressed before)
        if (vk >= VK_LSHIFT && vk <= VK_RMENU) alone |= 1u << (vk - VK_LSHIFT);
        else if (!got) got = vk;
    }
    const int with = held & ~g_before;
    if (got) {
        const bool others = (got == VK_TAB && (held & (TRML_SHIFT | TRML_ALT))) ||   // Steam's, Windows's: not meant for us
                            ((held & TRML_ALT) && (got == VK_F4 || got == VK_RETURN || got == VK_SPACE));
        return got == VK_ESCAPE || others ? VK_ESCAPE : got | with;
    }
    if (!alone || with) return 0;
    const unsigned let_go = std::exchange(alone, 0);
    if (let_go == (1u << (VK_LCONTROL - VK_LSHIFT) | 1u << (VK_RMENU - VK_LSHIFT))) return VK_RMENU;   // (Alt Gr says both)
    if (let_go & (let_go - 1)) return 0;                                 // (several: which one?)
    int vk = VK_LSHIFT;
    while (!(let_go >> (vk - VK_LSHIFT) & 1)) ++vk;
    return hub && vk <= VK_RSHIFT ? 0 : vk;
}

// The same on the controller: all that were held together, once they are let go. Those held since before do not count.
unsigned chosen_pad(bool first, unsigned held) {
    static unsigned before = 0, got = 0;
    if (first) {
        before = held;
        got = 0;
    }
    before &= held;
    got |= held & ~before;
    return held & ~before ? 0 : pad_valid(std::exchange(got, 0));   // (too many: once more)
}

// One of the buttons that the open menu itself answers to: there it does not open a page.
bool menu_uses_pad(unsigned chord) {
    return !(chord & (chord - 1)) && (chord & (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT | PAD_A | PAD_B | PAD_X | PAD_Y | PAD_LB | PAD_RB));
}

// Once when pressed, then again and again while held.
struct Repeat {
    ULONGLONG since = 0, last = 0;
    bool was = false;
    bool step(bool press, bool held, ULONGLONG now) {
        press = press || (held && !was);
        was = held;
        if (press) {
            since = last = now;
            return true;
        }
        if (!held) since = 0;
        if (!since || now - since < 380 || now - last < 85) return false;
        last = now;
        return true;
    }
};

// ---------------------------------------------------------------- the overlay

HWND g_wnd = nullptr, g_ptr = nullptr;   // the menu's, the pointer's
HDC g_mem = nullptr;
HBITMAP g_bmp = nullptr;
void* g_bits = nullptr;
int g_w = 0, g_h = 0, g_alpha = 0;
bool g_visible = false, g_classic = false;   // g_classic: as it was drawn (View)
RECT g_rect = {};

HBITMAP dib(int w, int h, void** bits) {
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;   // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    return CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, bits, nullptr, 0);
}

bool surface(int w, int h) {
    if (g_bmp && w == g_w && h == g_h) return true;
    if (!g_mem) g_mem = CreateCompatibleDC(nullptr);
    void* bits = nullptr;
    HBITMAP b = dib(w, h, &bits);
    if (!b) return false;
    SelectObject(g_mem, b);
    if (g_bmp) DeleteObject(g_bmp);
    g_bmp = b;
    g_bits = bits;
    g_w = w;
    g_h = h;
    return true;
}

void present(bool picture) {
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, static_cast<BYTE>(g_alpha), AC_SRC_ALPHA};
    POINT pos = {g_rect.left, g_rect.top}, src = {0, 0};
    SIZE size = {g_w, g_h};
    if (picture) UpdateLayeredWindow(g_wnd, nullptr, &pos, &size, g_mem, &src, 0, &bf, ULW_ALPHA);
    else UpdateLayeredWindow(g_wnd, nullptr, nullptr, nullptr, nullptr, nullptr, 0, &bf, ULW_ALPHA);
}

void draw_tick(bool focused) {
    static View shown;
    HWND wnd = focused && g_menu.screen() != SCREEN_NONE ? game::window() : nullptr;
    if (!wnd) {
        if (!g_visible) return;
        g_alpha = std::max(0, g_alpha - 52);
        if (g_alpha) {
            present(false);
        } else {
            ShowWindow(g_wnd, SW_HIDE);
            g_visible = false;
        }
        return;
    }
    RECT cr;
    GetClientRect(wnd, &cr);
    POINT o = {0, 0};
    ClientToScreen(wnd, &o);
    const RECT r = {o.x, o.y, o.x + cr.right, o.y + cr.bottom};
    View v = g_menu.view(game::in_level());
    if (const uint32_t bit = game::bit()) v.game = bit;
    v.classic = g_classic = game::classic();
    // Drawn only when what it shows has changed (a mod may change a text while the page is open).
    if ((!g_visible || !(v == shown) || !EqualRect(&r, &g_rect)) && cr.right > 0 && cr.bottom > 0 &&
        surface(cr.right, cr.bottom)) {
        g_rect = r;
        LARGE_INTEGER f, t0, t1;
        QueryPerformanceFrequency(&f);
        QueryPerformanceCounter(&t0);
        const bool ok = render(v, g_bits, g_w, g_h);
        QueryPerformanceCounter(&t1);
        static int logged = 0;
        if (logged < 4) {
            ++logged;
            log("menu: drawn at %dx%d in %.1f ms%s", g_w, g_h, static_cast<double>(t1.QuadPart - t0.QuadPart) * 1000 / static_cast<double>(f.QuadPart),
                ok ? "" : " (GDI+ failed)");
        }
        shown = std::move(v);
        if (!ok) return;
        present(true);
        if (!g_visible) {
            SetWindowPos(g_wnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            g_visible = true;
        }
    }
    if (g_visible && g_alpha < 255) {
        g_alpha = std::min(255, g_alpha + 46);
        present(false);
    }
}

// ---------------------------------------------------------------- the mouse
// While the menu is open the mouse is taken (core/input.h); the menu moves a pointer of its own.

Mouse g_mouse = {};                      // this tick's
float g_px = 0, g_py = 0;                // the pointer, in the game window
bool g_ptr_on = false, g_placed = false;

void show_pointer(bool moved, ULONGLONG now) {
    static int drawn = 0;                // its size, negative with the old graphics
    static ULONGLONG raised = 0;
    if (!g_ptr_on || !g_visible) {
        if (IsWindowVisible(g_ptr)) ShowWindow(g_ptr, SW_HIDE);
        return;
    }
    const int size = std::clamp(MulDiv(26, g_h, 1080), 18, 64);
    if (const int now_drawn = g_classic ? -size : size; now_drawn != drawn) {
        void* bits = nullptr;
        HBITMAP b = dib(size, size, &bits);
        HDC mem = CreateCompatibleDC(nullptr);
        if (b && render_pointer(bits, size, g_classic)) {
            HGDIOBJ old = SelectObject(mem, b);
            SIZE sz = {size, size};
            POINT src = {0, 0};
            BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
            UpdateLayeredWindow(g_ptr, nullptr, nullptr, &sz, mem, &src, 0, &bf, ULW_ALPHA);
            SelectObject(mem, old);
            drawn = now_drawn;
            moved = true;
        }
        if (b) DeleteObject(b);
        DeleteDC(mem);
    }
    if (!moved && now - raised < 250) return;   // (raised again now and then: the overlay may have come up over it)
    raised = now;
    SetWindowPos(g_ptr, HWND_TOPMOST, g_rect.left + static_cast<int>(g_px) - 1, g_rect.top + static_cast<int>(g_py) - 1, 0, 0,
                 SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void back() {
    if (g_menu.waiting()) g_menu.key(VK_ESCAPE);
    else g_menu.nav(NAV_BACK);
}

void mouse_tick(bool live, ULONGLONG now) {
    static Hit bar;                      // the slider held; bar.what == HIT_NONE: none
    const auto [dx, dy, notches, lefts, ups, rights, other] = g_mouse;
    if (!live || g_w <= 0) {
        bar = {};
        g_ptr_on = false;
        if (g_menu.screen() == SCREEN_NONE) g_placed = false;
        show_pointer(false, now);
        return;
    }
    const bool moved = dx || dy;
    if (moved || lefts || notches) {     // the pointer shows once the mouse is used
        if (!g_placed) {
            g_px = static_cast<float>(g_w) / 2;
            g_py = static_cast<float>(g_h) / 2;
            g_placed = true;
        }
        g_ptr_on = true;
    }
    g_px = std::clamp(g_px + static_cast<float>(dx), 0.0f, static_cast<float>(g_w - 1));
    g_py = std::clamp(g_py + static_cast<float>(dy), 0.0f, static_cast<float>(g_h - 1));
    show_pointer(moved, now);
    if (!g_ptr_on) {
        if (rights) back();
        return;
    }
    if (moved && bar.what == HIT_NONE) g_menu.hover(hit_at(g_px, g_py));
    if (lefts) {
        const Hit h = hit_at(g_px, g_py);
        g_menu.click(h);
        if (h.what == HIT_ITEM && h.part == PART_BAR) bar = h;
    }
    if (bar.what != HIT_NONE && (moved || lefts) && bar.x1 > bar.x0) g_menu.drag(bar.index, (g_px - bar.x0) / (bar.x1 - bar.x0));
    if (ups) bar = {};
    if (rights) back();
    if (notches) g_menu.wheel(notches);
}

// ---------------------------------------------------------------- one tick

void keyboard_and_pad(bool focused, ULONGLONG now) {
    static Repeat rep[4];
    static bool was_waiting = false, by_pad = false;
    static unsigned pad_was = 0;
    TrmlMod& own = mods()[0];
    const bool was_open = g_menu.screen() != SCREEN_NONE;

    Pad pad = {};
    const bool has_pad = input().pad(&pad);
    if (!has_pad) pad = {};
    const unsigned pad_now = pad_held(pad), pad_new = pad_now & ~pad_was;
    pad_was = pad_now;
    bool pad_menu;
    unsigned pad_page = 0;                                // the button of a page
    {
        Hold h(model_lock());
        const int best = std::max(1, best_pad(pad_now, pad_new, true));
        pad_menu = pad_rank(menu_pad(), pad_now, pad_new) >= best;
        for (const TrmlMod& m : mods())
            if (!pad_page && pad_rank(page_pad(m), pad_now, pad_new) >= best) pad_page = page_pad(m);
    }

    const int button = g_mouse.button, held = held_keys(), opens = static_cast<int>(value_of(own, "menu_key"));
    const int page = page_key_pressed(button, held);
    bool menu_key;
    {
        Hold h(model_lock());
        menu_key = hit(opens, button, held);
    }

    const bool alt = down(VK_MENU), shift = down(VK_SHIFT);
    const bool any_enter = any_pressed(VK_RETURN, VK_SPACE), any_back = any_pressed(VK_ESCAPE, VK_BACK);
    const bool enter = (any_enter && !alt) || (pad_new & PAD_A);   // (Alt+Enter is the game window's); A
    const bool esc = any_back || (pad_new & PAD_B);
    const bool defaults = pressed('R'), shift_new = pressed(VK_SHIFT), del = pressed(VK_DELETE);
    const bool way_new[4] = {any_pressed(VK_UP, VK_NUMPAD8), any_pressed(VK_DOWN, VK_NUMPAD2),
                             any_pressed(VK_LEFT, VK_NUMPAD4), any_pressed(VK_RIGHT, VK_NUMPAD6)};
    const bool way_held[4] = {
        down(VK_UP) || down(VK_NUMPAD8) || (pad_now & PAD_UP) || pad.y > 16000,
        down(VK_DOWN) || down(VK_NUMPAD2) || (pad_now & PAD_DOWN) || pad.y < -16000,
        down(VK_LEFT) || down(VK_NUMPAD4) || (pad_now & PAD_LEFT) || pad.x < -16000,
        down(VK_RIGHT) || down(VK_NUMPAD6) || (pad_now & PAD_RIGHT) || pad.x > 16000};
    bool way[4];
    for (int i = 0; i < 4; ++i) way[i] = rep[i].step(way_new[i], way_held[i], now);

    // What the player is using, for what the menu says of the keys. (A key that is held does not count: some keyboards always have one.)
    const bool ways_new = way_new[0] || way_new[1] || way_new[2] || way_new[3];
    if (!has_pad || menu_key || page || ways_new || any_enter || any_back || defaults || shift_new || del || button || g_mouse.lefts || g_mouse.rights ||
        g_mouse.wheel || std::abs(g_mouse.dx) + std::abs(g_mouse.dy) > 3)
        by_pad = false;
    else if (pad_new || std::max(std::abs(int(pad.x)), std::abs(int(pad.y))) > 16000) by_pad = true;
    const int names = static_cast<int>(value_of(own, "pad_names"));   // (0: as the controller says)
    g_menu.device(!by_pad ? NAMES_NONE : names ? names : std::max<int>(pad.names, NAMES_XBOX));

    const bool hub = g_menu.screen() == SCREEN_HUB;
    if (g_menu.waiting()) {
        const int got = chosen(button, !was_waiting, hub, held);
        const unsigned buttons = chosen_pad(!was_waiting, pad_now);
        was_waiting = true;
        // Shift+F6 opens something, and the Shift of it was taken for the one that asks for a key: it is meant as it is set.
        const bool meant = hub && (g_before & TRML_SHIFT) && ((menu_key ? opens : page) & TRML_SHIFT);
        if (!focused || meant) g_menu.key(VK_ESCAPE);
        else if (got) g_menu.key(got);
        else if (buttons) g_menu.button(buttons);
        if (g_menu.waiting()) return;
        if (!meant) {
            was_waiting = false;
            return;
        }
    }
    was_waiting = false;
    if (!focused) return;
    if (menu_key || pad_menu) {
        g_menu.nav(NAV_MENU);
        return;
    }
    // (Not over a mod's screen: the keys are the screen's. Not in the first tick: it may have been pressed long before.)
    if (page && g_tick > 1 && (was_open ? !menu_uses(page) : !views::screen_open())) {
        g_menu.open_by_key(page);
        return;
    }
    if (pad_page && g_tick > 1 && (was_open ? !menu_uses_pad(pad_page) : !views::screen_open())) {
        g_menu.open_by_pad(pad_page);
        return;
    }
    if (!was_open) return;
    // With Shift the selected mod file moves, not the selection.
    const Nav ways[4] = {shift ? NAV_RAISE : NAV_UP, shift ? NAV_LOWER : NAV_DOWN, NAV_LEFT, NAV_RIGHT};
    for (int i = 0; i < 4; ++i)
        if (way[i]) g_menu.nav(ways[i]);
    if (pad_new & PAD_LB) g_menu.nav(NAV_RAISE);
    if (pad_new & PAD_RB) g_menu.nav(NAV_LOWER);
    if (pad_new & PAD_X) g_menu.nav(NAV_UNPAD);
    if (hub && (shift_new || (pad_new & PAD_Y))) g_menu.nav(NAV_KEY);
    else if (hub && del) g_menu.nav(NAV_UNKEY);
    else if (enter) g_menu.nav(NAV_ENTER);
    else if (esc) g_menu.nav(NAV_BACK);
    else if (defaults || (pad_new & PAD_Y)) g_menu.nav(NAV_DEFAULTS);
}

void tick() {
    static ULONGLONG saved = 0;
    const ULONGLONG now = GetTickCount64();
    g_alive = now;
    ++g_tick;
    game::hook_input();
    lang_refresh(game::language());
    const bool focused = game::focused();
    // One thing at a time: a mod's screen opened from the menu closes it, the menu opened over a screen closes that one.
    if (g_menu.screen() != SCREEN_NONE && views::screen_open()) g_menu.close();
    const bool was_open = g_menu.screen() != SCREEN_NONE;
    g_mouse = mouse_read(MOUSE_MENU);
    keyboard_and_pad(focused, now);
    const bool live = focused && g_menu.screen() != SCREEN_NONE;
    mouse_take(MOUSE_MENU, live);
    mouse_tick(live, now);
    const bool open = g_menu.screen() != SCREEN_NONE;
    const bool closed = g_open.exchange(open) && !open;
    if (open && !was_open) views::close_screen();   // (after g_open: the game stays held in between)
    draw_tick(focused);
    // (Every now and then: a mod may change its own values, and the game may end with the menu open.)
    if (closed || now - saved > 2000) {
        saved = now;
        save_all();
    }
}

LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
        case WM_TIMER: tick(); return 0;
        case WM_PAINT: ValidateRect(h, nullptr); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_NCHITTEST: return HTTRANSPARENT;
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_CLOSE:                   // who closes the topmost window of the process means the game
            if (HWND g = game::window()) PostMessageW(g, WM_CLOSE, 0, 0);
            return 0;
        default: return DefWindowProcW(h, m, w, l);
    }
}

DWORD WINAPI menu_thread(LPVOID) {
    HINSTANCE self = reinterpret_cast<HINSTANCE>(&__ImageBase);
    WNDCLASSW wc = {};
    wc.lpfnWndProc = wndproc;
    wc.hInstance = self;
    wc.lpszClassName = L"TrModLoader";
    RegisterClassW(&wc);
    const DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    g_wnd = CreateWindowExW(ex, wc.lpszClassName, L"TR Mod Loader", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, self, nullptr);
    g_ptr = CreateWindowExW(ex, wc.lpszClassName, L"TR Mod Loader pointer", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, self, nullptr);
    if (!g_wnd || !g_ptr || !SetTimer(g_wnd, 1, 15, nullptr)) {
        log("menu: no window (%lu); there is no menu", GetLastError());
        return 1;
    }
    log("menu: ready, on %s", key_id(static_cast<int>(value_of(mods()[0], "menu_key"))).c_str());
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) DispatchMessageW(&msg);
    return 0;
}

}  // namespace

bool open() { return g_open && GetTickCount64() - g_alive < 1500; }

void start() {
    game::set_held(open);
    HANDLE t = CreateThread(nullptr, 0, menu_thread, nullptr, 0, nullptr);
    if (!t) {
        log("menu: no thread (%lu); there is no menu", GetLastError());
        return;
    }
    CloseHandle(t);
}

}  // namespace trml::window
