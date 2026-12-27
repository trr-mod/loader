#include "pad.h"

#include <algorithm>
#include <bit>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>

namespace trml {

namespace {

constexpr int STICK_IDLE = 9000;           // of 32767: what a stick may be off its middle
constexpr BYTE TRIGGER = 120;              // of 255: from here on it is pressed

// In the order they are said: what is held first, then what is pressed.
struct Name { unsigned bit; const char* id; const wchar_t *xbox, *sony; };
const Name kNames[] = {
    {PAD_LS, "LS", L"LS", L"L3"},          {PAD_RS, "RS", L"RS", L"R3"},          {PAD_LB, "LB", L"LB", L"L1"},
    {PAD_RB, "RB", L"RB", L"R1"},          {PAD_LT, "LT", L"LT", L"L2"},          {PAD_RT, "RT", L"RT", L"R2"},
    {PAD_BACK, "View", L"View", L"Create"}, {PAD_START, "Menu", L"Menu", L"Options"},
    {PAD_UP, "Up", L"\u2191", L"\u2191"},  {PAD_DOWN, "Down", L"\u2193", L"\u2193"},
    {PAD_LEFT, "Left", L"\u2190", L"\u2190"}, {PAD_RIGHT, "Right", L"\u2192", L"\u2192"},
    {PAD_A, "A", L"A", L"\u2715"},         {PAD_B, "B", L"B", L"\u25CB"},         {PAD_X, "X", L"X", L"\u25FB"},
    {PAD_Y, "Y", L"Y", L"\u25B3"},
};

// ---- XInput: the controllers of Xbox, and those that Steam and others present as one ----

struct XState { DWORD packet; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; };
using GetStateFn = DWORD(WINAPI*)(DWORD, XState*);

bool xinput(int slot, Pad* out) {
    static const auto get = [] {
        HMODULE x = LoadLibraryExW(L"xinput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        return x ? reinterpret_cast<GetStateFn>(reinterpret_cast<void*>(GetProcAddress(x, "XInputGetState"))) : nullptr;
    }();
    XState s = {};
    if (!get || get(static_cast<DWORD>(slot), &s) != ERROR_SUCCESS) return false;
    *out = {s.buttons, s.lx, s.ly, s.rx, s.ry, s.lt, s.rt, NAMES_XBOX};
    return true;
}

// ---- Sony's, that Windows itself does not make one of XInput. The game reads them the same way, and both can ----

constexpr DWORD SONY = 0x054C;
bool is_dualsense(DWORD product) { return product == 0x0CE6 || product == 0x0DF2; }   // (Edge)
bool is_dualshock(DWORD product) { return product == 0x05C4 || product == 0x09CC; }

struct Sony {
    HANDLE file = INVALID_HANDLE_VALUE;
    OVERLAPPED io = {};
    BYTE report[1024];                     // (as long as Windows wants it, or longer)
    bool dualsense = false, waiting = false, known = false;
    Pad now = {};

    void close() {
        if (file == INVALID_HANDLE_VALUE) return;
        if (waiting) {                     // (Windows writes into report until it is called off)
            DWORD n;
            CancelIoEx(file, &io);     // (another thread may have asked)
            GetOverlappedResult(file, &io, &n, TRUE);
        }
        CloseHandle(file);
        CloseHandle(io.hEvent);
        file = INVALID_HANDLE_VALUE;
        waiting = known = false;
    }

    void look() {                          // for one that is connected
        UINT n = 0;
        if (GetRawInputDeviceList(nullptr, &n, sizeof(RAWINPUTDEVICELIST)) != 0 || !n) return;
        std::vector<RAWINPUTDEVICELIST> all(n + 8);
        n = static_cast<UINT>(all.size());
        const UINT got = GetRawInputDeviceList(all.data(), &n, sizeof(RAWINPUTDEVICELIST));
        if (got == static_cast<UINT>(-1)) return;
        for (UINT i = 0; i < got; ++i) {
            RID_DEVICE_INFO info = {};
            info.cbSize = sizeof info;
            UINT size = sizeof info;
            if (all[i].dwType != RIM_TYPEHID || GetRawInputDeviceInfoW(all[i].hDevice, RIDI_DEVICEINFO, &info, &size) == static_cast<UINT>(-1)) continue;
            const auto& h = info.hid;
            if (h.dwVendorId != SONY || !(is_dualsense(h.dwProductId) || is_dualshock(h.dwProductId)) || h.usUsagePage != 1 || (h.usUsage != 4 && h.usUsage != 5)) continue;
            wchar_t name[512] = L"";
            size = 511;
            if (static_cast<int>(GetRawInputDeviceInfoW(all[i].hDevice, RIDI_DEVICENAME, name, &size)) <= 0) continue;
            const HANDLE f = CreateFileW(name, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
            static DWORD said = 0;
            if (f == INVALID_HANDLE_VALUE) {
                if (const DWORD e = GetLastError(); std::exchange(said, e) != e) log("pad: a PlayStation controller cannot be read (%lu)", e);
                continue;
            }
            const HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            if (!event) {
                CloseHandle(f);
                return;
            }
            file = f;
            io = {};
            io.hEvent = event;
            dualsense = is_dualsense(h.dwProductId);
            log("pad: %s (%04lX)", dualsense ? "DualSense" : "DualShock 4", h.dwProductId);
            return;
        }
    }

    // It speaks by itself, up to a thousand times a second, and Windows keeps the last ones: all that are there are read.
    bool read(Pad* out, ULONGLONG at) {
        static ULONGLONG next = 0;
        if (file == INVALID_HANDLE_VALUE) {
            if (at < next) return false;
            next = at + 2000;
            look();
            if (file == INVALID_HANDLE_VALUE) return false;
        }
        for (int i = 0; i < 64; ++i) {
            DWORD n = 0;
            if (!waiting) {
                ResetEvent(io.hEvent);
                if (!ReadFile(file, report, sizeof report, nullptr, &io) && GetLastError() != ERROR_IO_PENDING) {
                    close();
                    return false;
                }
                waiting = true;
            }
            if (!GetOverlappedResult(file, &io, &n, FALSE)) {
                if (GetLastError() == ERROR_IO_INCOMPLETE) break;
                waiting = false;           // (gone)
                close();
                return false;
            }
            waiting = false;
            if (sony_report(report, n, dualsense, &now)) known = true;
        }
        *out = now;
        return known;
    }
};

constexpr int SLOTS = 4;                   // XInput's; after them Sony's

}  // namespace

unsigned pad_held(const Pad& p) {
    return (p.buttons & 0xF3FF) | (p.lt >= TRIGGER ? PAD_LT : 0u) | (p.rt >= TRIGGER ? PAD_RT : 0u);
}

bool pad_idle(const Pad& p) {
    return !pad_held(p) && std::max({std::abs(int(p.x)), std::abs(int(p.y)), std::abs(int(p.rx)), std::abs(int(p.ry))}) < STICK_IDLE;
}

bool read_pad(Pad* out) {
    static Lock lock;
    static bool there[SLOTS] = {};
    static int used = -1, look = 0;
    static ULONGLONG next = 0, touched = 0;   // touched: when the one being used last was
    static Sony sony;
    Hold h(lock);
    const ULONGLONG now = GetTickCount64();
    Pad p[SLOTS + 1] = {};
    bool is[SLOTS + 1] = {};
    // Asking an empty slot is slow: they are looked at one at a time, twice a second.
    if (now >= next) {
        next = now + 500;
        look = (look + 1) % SLOTS;
        there[look] = true;
    }
    for (int i = 0; i < SLOTS; ++i) is[i] = there[i] = there[i] && xinput(i, &p[i]);
    is[SLOTS] = sony.read(&p[SLOTS], now);
    if (used >= 0 && !is[used]) used = -1;
    if (used >= 0 && !pad_idle(p[used])) touched = now;
    // (Not at once: Steam shows one controller twice, and the two do not let go in the same moment.)
    if (used < 0 || now - touched > 300)
        for (int i = 0; i <= SLOTS; ++i)
            if (is[i] && (used < 0 || (pad_idle(p[used]) && !pad_idle(p[i])))) {
                used = i;
                touched = now;
            }
    if (used < 0) return false;
    *out = p[used];
    return true;
}

bool sony_report(const BYTE* d, size_t n, bool dualsense, Pad* out) {
    // Where the four bytes of the sticks begin, and from there the buttons and the triggers. By cable and by radio they are not the same;
    // by radio both begin with a short one, until a program asks for the long one, as the game does.
    size_t at, buttons = 4, triggers = 7;
    if (n >= 10 && d[0] == 0x01) {
        at = 1;
        if (dualsense && n != 10 && n != 78) buttons = 7, triggers = 4;
    } else if (dualsense && n >= 12 && d[0] == 0x31) {
        at = 2, buttons = 7, triggers = 4;
    } else if (!dualsense && n >= 12 && d[0] == 0x11) {
        at = 3;
    } else {
        return false;
    }
    const BYTE *s = d + at, *b = s + buttons, *t = s + triggers;
    static const BYTE ways[9] = {PAD_UP, PAD_UP | PAD_RIGHT, PAD_RIGHT, PAD_RIGHT | PAD_DOWN, PAD_DOWN, PAD_DOWN | PAD_LEFT, PAD_LEFT, PAD_LEFT | PAD_UP, 0};
    unsigned is = ways[std::min(b[0] & 15, 8)];
    static const struct { int byte; BYTE bit; unsigned is; } each[] = {
        {0, 0x10, PAD_X}, {0, 0x20, PAD_A}, {0, 0x40, PAD_B}, {0, 0x80, PAD_Y}, {1, 0x01, PAD_LB}, {1, 0x02, PAD_RB},
        {1, 0x10, PAD_BACK}, {1, 0x20, PAD_START}, {1, 0x40, PAD_LS}, {1, 0x80, PAD_RS}};
    for (const auto& e : each)
        if (b[e.byte] & e.bit) is |= e.is;
    const auto right = [](BYTE v) { return static_cast<short>((v - 128) * 256); };
    const auto up = [](BYTE v) { return static_cast<short>((127 - v) * 256); };
    *out = {is, right(s[0]), up(s[1]), right(s[2]), up(s[3]), t[0], t[1], NAMES_SONY};
    return true;
}

unsigned pad_valid(unsigned chord) { return (chord & ~0xFFFFu) || std::popcount(chord) > PAD_MOST ? 0 : chord; }

std::wstring pad_name(unsigned chord, int names) {
    std::wstring s;
    for (const Name& n : kNames)
        if (chord & n.bit) s += (s.empty() ? L"" : L" + ") + std::wstring(names == NAMES_SONY ? n.sony : n.xbox);
    return s;
}

std::string pad_id(unsigned chord) {
    std::string s;
    for (const Name& n : kNames)
        if (chord & n.bit) s += (s.empty() ? "" : "+") + std::string(n.id);
    return s;
}

int pad_parse(const std::string& s) {
    if (s.empty() || _stricmp(s.c_str(), "none") == 0) return 0;
    unsigned chord = 0;
    for (size_t from = 0; from <= s.size();) {
        const size_t to = std::min(s.find('+', from), s.size());
        const std::string one = s.substr(from, to - from);
        const Name* const n = std::find_if(std::begin(kNames), std::end(kNames), [&](const Name& k) { return _stricmp(k.id, one.c_str()) == 0; });
        if (n == std::end(kNames)) return -1;
        chord |= n->bit;
        from = to + 1;
    }
    return pad_valid(chord) ? static_cast<int>(chord) : -1;
}

int pad_rank(unsigned chord, unsigned held, unsigned fresh) {
    return chord && !(chord & ~held) && (chord & fresh) ? std::popcount(chord) : -1;
}

}  // namespace trml
