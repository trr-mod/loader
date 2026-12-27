#include "views.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <deque>

#include "../common/util.h"
#include "game.h"
#include "input.h"
#include "lang.h"
#include "model.h"

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace trml::views {

namespace {

struct Item {
    TrmlMod* mod;
    std::string id, key;
    TrmlView v;                          // (its id and key are not to be used: they were the mod's)
    // The thread's own:
    HWND wnd = nullptr;
    HDC mem = nullptr;
    HBITMAP bmp = nullptr;
    uint32_t* pix = nullptr;
    int w = 0, h = 0, alpha = 0;
    bool fresh = false, visible = false;
    POINT pos = {};
    ULONGLONG since = 0;                 // shown since
};
std::deque<Item> g_items;                // built before the thread starts, never changed afterwards
std::atomic<int> g_want{-1};             // the screen that is to be open: its index
std::atomic<ULONGLONG> g_alive{0};       // the thread's last tick: when it hangs, the game goes on

bool running(const Item& i) {
    Hold h(model_lock());
    return i.mod->state == MOD_LOADED;
}

// ---- the mod's functions; one that crashes switches the mod off ----

struct Call {
    Item* item;
    int what;                            // 0 place, 1 draw, 2 shown
    int w, h, open, result;
    TrmlRect* rect;
    const TrmlFrame* frame;
};
void run_call(void* p) {
    Call& c = *static_cast<Call*>(p);
    const TrmlView& v = c.item->v;
    if (c.what == 0) c.result = v.place(v.user, c.w, c.h, c.rect);
    else if (c.what == 1) c.result = v.draw(v.user, c.frame);
    else v.shown(v.user, c.open);
}
int safely(Call c) {
    unsigned long code = 0;
    if (guarded(run_call, &c, &code)) return c.result;
    char b[160];
    snprintf(b, sizeof b, "crashed in its view %s (code %08lX)", c.item->id.c_str(), code);
    fail(*c.item->mod, b);
    return 0;
}
bool place(Item& i, int w, int h, TrmlRect* r) { return !i.v.place || safely({&i, 0, w, h, 0, 0, r, nullptr}); }
void shown(Item& i, bool open) {
    if (i.v.shown && running(i)) safely({&i, 2, 0, 0, open, 0, nullptr, nullptr});
}

// ---- the windows ----

bool surface(Item& i, int w, int h) {
    if (i.bmp && w == i.w && h == i.h) return true;
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;          // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    if (!i.mem) i.mem = CreateCompatibleDC(nullptr);
    HBITMAP b = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!b) return false;
    SelectObject(i.mem, b);
    if (i.bmp) DeleteObject(i.bmp);
    i.bmp = b;
    i.pix = static_cast<uint32_t*>(bits);
    i.w = w;
    i.h = h;
    i.fresh = true;
    return true;
}

void hide(Item& i) {
    if (i.visible) ShowWindow(i.wnd, SW_HIDE);
    i.visible = false;
}

// Draws it and puts it at `at` on the desktop, fading in at first.
void present(Item& i, POINT at, int w, int h, const TrmlInput* in, ULONGLONG now) {
    if (!surface(i, w, h)) {
        hide(i);
        return;
    }
    const TrmlFrame f = {sizeof f, w, h, i.pix, i.fresh, now, in};
    const bool changed = safely({&i, 1, 0, 0, 0, 0, nullptr, &f}) != 0;
    if (i.fresh && !changed) return;     // nothing to show yet
    i.fresh = false;
    if (!i.visible) i.since = now;
    const int alpha = static_cast<int>(std::min<ULONGLONG>(255, 40 + (now - i.since) * 215 / 150));
    if (changed || !i.visible || alpha != i.alpha || at.x != i.pos.x || at.y != i.pos.y) {
        BLENDFUNCTION bf = {AC_SRC_OVER, 0, static_cast<BYTE>(alpha), AC_SRC_ALPHA};
        POINT src = {0, 0};
        SIZE size = {w, h};
        GdiFlush();
        UpdateLayeredWindow(i.wnd, nullptr, &at, &size, i.mem, &src, 0, &bf, ULW_ALPHA);
        i.alpha = alpha;
        i.pos = at;
    }
    if (i.visible) return;
    SetWindowPos(i.wnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    i.visible = true;
}

// ---- a screen's input ----

uint8_t g_keys[256];
bool g_left = false;
unsigned g_pad_was = 0;
ULONGLONG g_last = 0;

// What is held as the screen opens (the key that opened it) is not a press.
void input_begin(ULONGLONG now) {
    for (int vk = 1; vk < 256; ++vk) g_keys[vk] = (input().key(vk) & 0x8000) ? 1 : 0;
    Pad p = {};
    g_pad_was = input().pad(&p) ? pad_held(p) : 0;
    g_left = false;
    g_last = now;
}

float axis(short v, int dead) {
    const float a = std::abs(static_cast<float>(v));
    if (a <= static_cast<float>(dead)) return 0;
    const float f = std::min(1.0f, (a - static_cast<float>(dead)) / static_cast<float>(32767 - dead));
    return v < 0 ? -f : f;
}

// button: another one of the mouse; pad: how well what is pressed on the controller is `closes` (pad_rank).
TrmlInput input_read(int* button, unsigned closes, int* pad, ULONGLONG now) {
    for (int vk = 1; vk < 256; ++vk) {
        const SHORT s = input().key(vk);
        const bool down = (s & 0x8000) != 0, was = g_keys[vk] & 1;
        g_keys[vk] = static_cast<uint8_t>((down ? 1 : 0) | ((down && !was) || (!down && !was && (s & 1)) ? 2 : 0));
    }
    const Mouse m = mouse_read(MOUSE_SCREEN);
    *button = m.button;
    if (m.lefts) g_left = true;
    if (m.ups) g_left = false;
    Pad p = {};
    if (!input().pad(&p)) p = {};
    TrmlInput in = {};
    in.size = sizeof in;
    in.dt = static_cast<float>(std::min<ULONGLONG>(now - g_last, 100)) / 1000.0f;
    in.keys = g_keys;
    in.mouse_dx = m.dx;
    in.mouse_dy = m.dy;
    in.wheel = m.wheel;
    in.left_held = g_left || m.lefts;
    in.left_pressed = m.lefts;
    in.right_pressed = m.rights;
    in.stick_x = axis(p.x, 7849);
    in.stick_y = axis(p.y, 7849);
    in.look_x = axis(p.rx, 8689);
    in.look_y = axis(p.ry, 8689);
    in.trigger_l = p.lt < 30 ? 0 : static_cast<float>(p.lt) / 255;
    in.trigger_r = p.rt < 30 ? 0 : static_cast<float>(p.rt) / 255;
    const unsigned held = pad_held(p), fresh = held & ~g_pad_was;
    *pad = pad_rank(closes, held, fresh);
    in.pad_held = held & ~(PAD_LT | PAD_RT);
    in.pad_pressed = fresh & ~(PAD_LT | PAD_RT);
    g_pad_was = held;
    g_last = now;
    return in;
}

// ---- one tick ----

void screens(HWND game, bool focused, POINT o, int w, int h, ULONGLONG now) {
    static int open = -1;                // the one that is really open
    static ULONGLONG refused = 0;
    const int want = g_want;
    if (want != open) {
        if (open >= 0) {
            hide(g_items[open]);
            shown(g_items[open], false);
        }
        open = -1;
        if (want >= 0) {
            if (running(g_items[want]) && place(g_items[want], w, h, nullptr)) {
                open = want;
                refused = 0;
                input_begin(now);
                shown(g_items[open], true);
            } else {
                int is = want;
                g_want.compare_exchange_strong(is, -1);
            }
        }
    }
    const bool live = open >= 0 && focused && game;
    mouse_take(MOUSE_SCREEN, live);
    if (open < 0) return;
    Item& i = g_items[open];
    bool close = !running(i);
    if (!close && !live) {               // behind another program: it waits, as the menu does
        hide(i);
        input_begin(now);
        return;
    }
    if (!close) {
        // (For a moment after another program was in front the game may not run yet: not closed at the first no.)
        if (place(i, w, h, nullptr)) refused = 0;
        else if (!refused) refused = now;
        close = refused && now - refused > 500;
    }
    if (!close) {
        int button = 0, pad = -1, key = 0;
        unsigned chord = 0;
        if (!i.key.empty()) {
            Hold hold(model_lock());
            const Row& r = i.mod->rows[find_row(*i.mod, i.key.c_str())];   // (it is there: add)
            key = static_cast<int>(r.value);
            chord = r.pad;
        }
        const TrmlInput in = input_read(&button, chord, &pad, now);
        const int vk = key & 255, held = (g_keys[VK_CONTROL] & 1 ? TRML_CTRL : 0) | (g_keys[VK_SHIFT] & 1 ? TRML_SHIFT : 0) | (g_keys[VK_MENU] & 1 ? TRML_ALT : 0);
        close = (g_keys[VK_ESCAPE] & 2) || (in.pad_pressed & PAD_B) || pad > 0 || (key_rank(key, vk, held) >= 0 && ((g_keys[vk] & 2) || button == vk));
        if (!close) present(i, o, w, h, &in, now);
    }
    if (close) {
        int is = open;
        g_want.compare_exchange_strong(is, -1);
        mouse_take(MOUSE_SCREEN, false);
        hide(i);
        shown(i, false);
        open = -1;
    }
}

void tick() {
    const ULONGLONG now = GetTickCount64();
    g_alive = now;
    game::hook_input();
    lang_refresh(game::language());
    const bool focused = game::focused();
    HWND game = focused ? game::window() : nullptr;
    RECT cr = {};
    POINT o = {0, 0};
    if (game && (!GetClientRect(game, &cr) || cr.right < 64 || cr.bottom < 64)) game = nullptr;
    if (game) ClientToScreen(game, &o);
    screens(game, focused, o, cr.right, cr.bottom, now);
    const bool playing = game && g_want < 0 && !game::covered() && game::in_level() && !game::photo_mode();
    for (Item& i : g_items) {
        if (i.v.kind != TRML_HUD) continue;
        TrmlRect r = {};
        if (playing && running(i) && place(i, cr.right, cr.bottom, &r) && r.w > 0 && r.h > 0 && r.w <= cr.right && r.h <= cr.bottom)
            present(i, {o.x + r.x, o.y + r.y}, r.w, r.h, nullptr, now);
        else hide(i);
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

DWORD WINAPI views_thread(LPVOID) {
    HINSTANCE self = reinterpret_cast<HINSTANCE>(&__ImageBase);
    WNDCLASSW wc = {};
    wc.lpfnWndProc = wndproc;
    wc.hInstance = self;
    wc.lpszClassName = L"TrModLoaderView";
    RegisterClassW(&wc);
    const DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    for (Item& i : g_items) {
        i.wnd = CreateWindowExW(ex, wc.lpszClassName, wide((i.mod->id + "." + i.id).c_str()).c_str(), WS_POPUP, 0, 0, 10, 10,
                                nullptr, nullptr, self, nullptr);
        if (!i.wnd) {
            log("views: no window (%lu); the mods have no pictures of their own", GetLastError());
            return 1;
        }
    }
    SetTimer(g_items[0].wnd, 1, 12, nullptr);
    log("views: ready, %zu", g_items.size());
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) DispatchMessageW(&msg);
    return 0;
}

}  // namespace

bool add(TrmlMod& m, const TrmlView& v, const char** why) {
    auto refuse = [&](const char* w) {
        *why = w;
        return false;
    };
    if (v.size < sizeof(TrmlView)) return refuse("its size field is not set");
    if (v.kind != TRML_HUD && v.kind != TRML_SCREEN) return refuse("this loader does not know its kind");
    if (!valid_id(v.id)) return refuse("its id may only have a-z, 0-9 and _");
    if (!v.draw || (v.kind == TRML_HUD && !v.place)) return refuse("a function is missing");
    for (const Item& i : g_items)
        if (i.mod == &m && i.id == v.id) return refuse("the mod already has a view with this id");
    const int index = static_cast<int>(g_items.size());
    if (v.kind == TRML_SCREEN && v.key) {
        Hold h(model_lock());
        const int r = find_row(m, v.key);
        if (r < 0 || m.rows[r].kind != TRML_KEY) return refuse("its key is not a key row of the mod");
        if (m.rows[r].on_press || m.rows[r].on_change) return refuse("its key row has functions of its own");
        m.rows[r].on_press = [](void* user, const char*) { g_want = static_cast<int>(reinterpret_cast<intptr_t>(user)); };
        m.rows[r].user = reinterpret_cast<void*>(static_cast<intptr_t>(index));
    }
    Item& i = g_items.emplace_back();
    i.mod = &m;
    i.id = v.id;
    i.key = v.kind == TRML_SCREEN && v.key ? v.key : "";
    i.v = v;
    return true;
}

void start() {
    if (g_items.empty()) return;
    if (HANDLE t = CreateThread(nullptr, 0, views_thread, nullptr, 0, nullptr)) CloseHandle(t);
    else log("views: no thread (%lu); the mods have no pictures of their own", GetLastError());
}

bool show(TrmlMod& m, const char* id, bool on) {
    for (size_t n = 0; id && n < g_items.size(); ++n) {
        if (g_items[n].mod != &m || g_items[n].id != id || g_items[n].v.kind != TRML_SCREEN) continue;
        int is = static_cast<int>(n);
        if (on) g_want = is;
        else g_want.compare_exchange_strong(is, -1);
        return true;
    }
    return false;
}

bool screen_open() { return g_want >= 0 && GetTickCount64() - g_alive < 1500; }
void close_screen() { g_want = -1; }

}  // namespace trml::views
