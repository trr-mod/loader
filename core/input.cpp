// The mouse hook follows Tomb Raider Remastered Remastered (src/menu.cpp; linerec, MIT).
#include "input.h"

#include <atomic>

#include "../sdk/trml.h"

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace trml {

namespace {

// ---- the pad (XInput) ----

bool xinput_pad(Pad* out) {
    struct State { DWORD packet; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; };
    using GetStateFn = DWORD(WINAPI*)(DWORD, State*);
    static const auto get = [] {
        HMODULE x = LoadLibraryExW(L"xinput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        return x ? reinterpret_cast<GetStateFn>(reinterpret_cast<void*>(GetProcAddress(x, "XInputGetState"))) : nullptr;
    }();
    if (!get) return false;
    // Asking an empty slot is slow: they are looked at one at a time, twice a second.
    static Lock lock;
    static int slot = -1, look = 0;
    static ULONGLONG next = 0;
    Hold h(lock);
    State s = {};
    if (slot < 0) {
        const ULONGLONG now = GetTickCount64();
        if (now < next) return false;
        next = now + 500;
        look = (look + 1) % 4;
        if (get(static_cast<DWORD>(look), &s) != ERROR_SUCCESS) return false;
        slot = look;
    } else if (get(static_cast<DWORD>(slot), &s) != ERROR_SUCCESS) {
        slot = -1;
        return false;
    }
    *out = {s.buttons, s.lx, s.ly, s.rx, s.ry, s.lt, s.rt};
    return true;
}

// ---- the mouse ----

std::atomic<int> g_owner{MOUSE_FREE};
std::atomic<bool> g_broken{false};       // no hook could be set: not tried again until it is taken anew
std::atomic<ULONGLONG> g_read{0};
std::atomic<LONG> g_dx{0}, g_dy{0}, g_wheel{0};
std::atomic<int> g_lefts{0}, g_ups{0}, g_rights{0}, g_button{0};
HANDLE g_wake = nullptr;

bool taking() { return g_owner != MOUSE_FREE && !g_broken && GetTickCount64() - g_read < 400; }

LRESULT CALLBACK mouse_hook(int code, WPARAM w, LPARAM l) {
    if (code != HC_ACTION || !taking()) return CallNextHookEx(nullptr, code, w, l);
    const auto& m = *reinterpret_cast<const MSLLHOOKSTRUCT*>(l);
    switch (w) {
        case WM_MOUSEMOVE: {
            POINT at;
            if (GetCursorPos(&at)) {
                g_dx += m.pt.x - at.x;
                g_dy += m.pt.y - at.y;
            }
            break;
        }
        case WM_LBUTTONDOWN: ++g_lefts; break;
        case WM_LBUTTONUP: ++g_ups; break;
        case WM_RBUTTONDOWN: ++g_rights; break;
        case WM_MBUTTONDOWN: g_button = VK_MBUTTON; break;
        case WM_XBUTTONDOWN: g_button = HIWORD(m.mouseData) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2; break;
        case WM_MOUSEWHEEL: g_wheel += static_cast<short>(HIWORD(m.mouseData)); break;
        default: break;
    }
    return 1;
}

DWORD WINAPI mouse_thread(LPVOID) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);   // Windows waits for the hook at every movement
    HHOOK hook = nullptr;
    MSG msg;
    for (;;) {
        MsgWaitForMultipleObjects(1, &g_wake, FALSE, hook ? 100 : INFINITE, QS_ALLINPUT);
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        const bool want = taking();
        if (want && !hook) {
            hook = SetWindowsHookExW(WH_MOUSE_LL, mouse_hook, reinterpret_cast<HINSTANCE>(&__ImageBase), 0);
            if (!hook) {
                log("input: no mouse hook (%lu); only the keys and the pad work", GetLastError());
                g_broken = true;
            }
        } else if (!want && hook) {
            UnhookWindowsHookEx(hook);
            hook = nullptr;
        }
    }
}

bool start_mouse() {   // the first time it is taken
    static Lock lock;
    static bool tried = false;
    Hold h(lock);
    if (tried) return g_wake != nullptr;
    tried = true;
    HANDLE wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!wake) return false;
    g_wake = wake;
    HANDLE t = CreateThread(nullptr, 0, mouse_thread, nullptr, 0, nullptr);
    if (t) {
        CloseHandle(t);
        return true;
    }
    log("input: no mouse thread; only the keys and the pad work");
    g_wake = nullptr;
    return false;
}

}  // namespace

Input& input() {
    static Input i = {GetAsyncKeyState, xinput_pad, true};
    return i;
}

int held_now() {
    const auto down = [](int vk) { return (input().key(vk) & 0x8000) != 0; };
    return (down(VK_CONTROL) ? TRML_CTRL : 0) | (down(VK_SHIFT) ? TRML_SHIFT : 0) | (down(VK_MENU) ? TRML_ALT : 0);
}

void mouse_take(MouseUser who, bool want) {
    if (!want) {
        int is = who;
        if (g_owner.compare_exchange_strong(is, MOUSE_FREE) && g_wake) SetEvent(g_wake);
        return;
    }
    if (g_owner == who || !input().mouse || !start_mouse()) return;
    g_dx = g_dy = g_wheel = g_lefts = g_ups = g_rights = g_button = 0;   // (from here on it is ours)
    g_broken = false;
    g_read = GetTickCount64();
    g_owner = who;
    SetEvent(g_wake);
}

Mouse mouse_read(MouseUser who) {
    if (g_owner != who) return {};
    g_read = GetTickCount64();
    Mouse m;
    m.dx = g_dx.exchange(0);
    m.dy = g_dy.exchange(0);
    m.lefts = g_lefts.exchange(0);
    m.ups = g_ups.exchange(0);
    m.rights = g_rights.exchange(0);
    m.button = g_button.exchange(0);
    m.wheel = static_cast<int>(g_wheel / WHEEL_DELTA);   // (a fine wheel: the rest counts next time)
    g_wheel -= m.wheel * WHEEL_DELTA;
    return m;
}

}  // namespace trml
