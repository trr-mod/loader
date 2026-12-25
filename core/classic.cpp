#include "classic.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>
#include <vector>

namespace trml::classic {

namespace {

Lock g_lock;                               // all that is below
const uint8_t* g_dll = nullptr;
const Game* g_game = nullptr;
std::wstring g_folder;

uint32_t over(uint32_t d, uint32_t s) {    // both premultiplied
    const uint32_t rest = 255 - (s >> 24);
    uint32_t out = 0;
    for (int c = 0; c < 32; c += 8) out |= std::min(255u, (s >> c & 0xFF) + ((d >> c & 0xFF) * rest + 127) / 255) << c;
    return out;
}

// ---------------------------------------------------------------- where each letter is: the tables in the game's DLL

struct Letter {
    uint32_t code;                         // of Unicode
    uint16_t advance, parts;
    struct { uint16_t cell; int8_t x, y; } part[2];   // the second one is an accent's letter
};
struct Cell { uint16_t picture; uint8_t u, v, w, h; int8_t x, y; };   // x, y: from the pen, on the line the letters stand on
static_assert(sizeof(Letter) == 16 && sizeof(Cell) == 8);

constexpr int SIDE = 256;                  // of a picture
struct Set {
    uint32_t letters, cells;               // from Game.letters; the same in the three games
    int letter_count, cell_count;
    const wchar_t* file;
    float unit;                            // of a letter's pixels when a digit is one pixel tall
};
constexpr Set SETS[] = {{0x73A0, 0x9F00, 0x2B6, 0x1A3, L"FONT", 1 / 12.f}, {0xAC20, 0xD6A0, 0x2A8, 0x1AC, L"FONT", 1 / 14.f},   // I and II; III
                        {0x0, 0x4D10, 0x4D1, 0x4D1, L"FONT_JA", 1.2f / 11}, {0xE400, 0x14E40, 0x6A4, 0x6A4, L"FONT_CN", 1.2f / 11}};   // (signs, no digits)
enum { JAPANESE = 2, CHINESE = 3 };

bool find(int set, uint32_t code, Letter& to) {
    const Set& s = SETS[set];
    const Letter* const first = reinterpret_cast<const Letter*>(g_dll + g_game->letters + s.letters);
    const Letter* const last = first + s.letter_count;
    const Letter* const l = std::lower_bound(first, last, code, [](const Letter& a, uint32_t c) { return a.code < c; });
    if (l != last && l->code == code) {
        to = *l;
        return to.parts <= 2 && std::all_of(to.part, to.part + to.parts, [&](const auto& p) { return p.cell < s.cell_count; });
    }
    // III does not have these two, but what they are made of.
    Letter accent;
    if (set != 1 || (code != 0x3CD && code != 0x38F) || !find(set, code == 0x3CD ? 0x3C5 : 0x3A9, to) || !find(set, code - 1 - (code == 0x38F) * 2, accent) || to.parts != 1 ||
        accent.parts != 2)
        return false;
    to.part[to.parts++] = accent.part[0];
    return true;
}
const Cell& cell_of(int set, int cell) { return reinterpret_cast<const Cell*>(g_dll + g_game->letters + SETS[set].cells)[cell]; }

// The arrows of the menus are among the game's signs, but not where Unicode has them.
uint32_t code_of(wchar_t c) {
    switch (c) {
        case 0x2191: return 0x10;          // up, down, left, right
        case 0x2193: return 0x0F;
        case 0x2190: return 0x11;
        case 0x2192: return 0x12;
        case 0x25B2: return 0x13;          // the large ones, up and down
        case 0x25BC: return 0x14;
        default: return c;
    }
}

// ---------------------------------------------------------------- their pictures

using Pixels = std::vector<uint32_t>;
std::map<std::pair<int, int>, Pixels> g_pictures;   // of a set; empty: it cannot be read
const Pixels& picture(int set, int number) {
    const auto [at, unknown] = g_pictures.try_emplace({set, number});
    if (!unknown) return at->second;
    const HANDLE f = CreateFileW((g_folder + SETS[set].file + std::to_wstring(number) + L"_OG.DDS").c_str(), GENERIC_READ,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return at->second;
    uint32_t h[32] = {};                   // DDS
    DWORD n = 0;
    Pixels px(SIDE * SIDE);
    if (ReadFile(f, h, sizeof h, &n, nullptr) && n == sizeof h && h[0] == 0x20534444 && h[3] == SIDE && h[4] == SIDE && !h[21] && h[22] == 32 &&
        h[23] == 0xFF0000 && h[24] == 0xFF00 && h[25] == 0xFF && h[26] == 0xFF000000 && ReadFile(f, px.data(), SIDE * SIDE * 4, &n, nullptr) && n == SIDE * SIDE * 4) {
        for (uint32_t& p : px) {
            const uint32_t a = p >> 24;
            uint32_t out = a << 24;
            for (int c = 0; c < 24; c += 8) out |= ((p >> c & 0xFF) * a + 127) / 255 << c;
            p = out;
        }
        at->second = std::move(px);
    }
    CloseHandle(f);
    return at->second;
}

// As large as it is asked for: each pixel is the mean of what is under it, so the edges stay as hard as they can be.
struct Drawn {
    int x = 0, y = 0, w = 0, h = 0;        // x, y: from the pen
    float advance = 0;                     // (of Windows's: 0 for the game's, whose Letter has it)
    bool plain = false;                    // white, with no colour of its own
    Pixels px;
};
Drawn resize(const Pixels& from, const Cell& c, float unit) {
    Drawn d;
    if (c.u + c.w > SIDE || c.v + c.h > SIDE) return d;
    d.x = static_cast<int>(std::floor(c.x * unit));
    d.y = static_cast<int>(std::floor(c.y * unit));
    d.w = static_cast<int>(std::ceil((c.x + c.w) * unit)) - d.x;
    d.h = static_cast<int>(std::ceil((c.y + c.h) * unit)) - d.y;
    d.px.resize(static_cast<size_t>(d.w) * d.h);
    const float step = 1 / unit;           // of the picture's pixels in one of these
    const auto part = [step](int i, float begin, int k) {   // how much of pixel i of these is pixel k of those
        const float at = i * step - begin;
        return std::max(0.f, std::min(at + step, k + 1.f) - std::max(at, static_cast<float>(k))) / step;
    };
    for (int y = 0; y < d.h; ++y)
        for (int x = 0; x < d.w; ++x) {
            const float l = (d.x + x) * step - c.x, t = (d.y + y) * step - c.y;
            float sum[4] = {};
            for (int v = std::max(0, static_cast<int>(std::floor(t))); v < c.h && v < t + step; ++v)
                for (int u = std::max(0, static_cast<int>(std::floor(l))); u < c.w && u < l + step; ++u) {
                    const float much = part(d.x + x, c.x, u) * part(d.y + y, c.y, v);
                    const uint32_t p = from[static_cast<size_t>(c.v + v) * SIDE + c.u + u];
                    for (int b = 0; b < 4; ++b) sum[b] += much * static_cast<float>(p >> 8 * b & 0xFF);
                }
            for (int b = 0; b < 4; ++b) d.px[static_cast<size_t>(y) * d.w + x] |= static_cast<uint32_t>(std::min(255.f, sum[b] + 0.5f)) << 8 * b;
        }
    return d;
}

// A letter the game does not have.
Drawn of_windows(wchar_t c, int em) {
    Drawn d;
    static HDC dc = CreateCompatibleDC(nullptr);
    const wchar_t* const face = c >= 0x2E80 && !g_pictures.count({JAPANESE, 0}) ? L"Microsoft YaHei UI" : c >= 0x2E80 ? L"Yu Gothic UI" : L"Segoe UI";
    HFONT font = CreateFontW(-em, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                             DEFAULT_PITCH | FF_DONTCARE, face);
    const HGDIOBJ old = SelectObject(dc, font);
    SIZE size = {};
    TEXTMETRICW line = {};
    GetTextExtentPoint32W(dc, &c, 1, &size);
    GetTextMetricsW(dc, &line);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = size.cx + 4;    // (some reach out of their box)
    bi.bmiHeader.biHeight = -size.cy;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    if (HBITMAP b = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0)) {
        const HGDIOBJ was = SelectObject(dc, b);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        TextOutW(dc, 2, 0, &c, 1);
        GdiFlush();
        d.x = -2;
        d.y = -line.tmAscent;
        d.w = size.cx + 4;
        d.h = size.cy;
        d.advance = static_cast<float>(size.cx);
        d.plain = true;
        for (int i = 0; i < d.w * d.h; ++i) d.px.push_back((static_cast<uint32_t*>(bits)[i] & 0xFF) * 0x01010101u);
        SelectObject(dc, was);
        DeleteObject(b);
    }
    SelectObject(dc, old);
    DeleteObject(font);
    return d;
}

std::map<std::tuple<int, int, int>, Drawn> g_drawn;   // set (-1: Windows's), cell or letter, unit or size
template <class F> const Drawn& drawn(int set, int what, float size, F&& make) {
    if (g_drawn.size() > 4000) g_drawn.clear();       // (a window that keeps being resized)
    const auto [at, unknown] = g_drawn.try_emplace({set, what, static_cast<int>(std::lround(size * 4096))});
    if (unknown) at->second = make();
    return at->second;
}

// ---------------------------------------------------------------- a text

// The set a letter is in, -1 none. The signs of Japanese and Chinese are looked for in both, first where the text has found one before.
int look_up(wchar_t c, int& asian, Letter& l) {
    if (c < 0x2E80) {
        const int western = g_game->number == 3;
        return find(western, code_of(c), l) && !picture(western, cell_of(western, l.part[0].cell).picture).empty() ? western : -1;
    }
    for (const int set : {asian, JAPANESE + CHINESE - asian})
        if (find(set, c, l) && !picture(set, cell_of(set, l.part[0].cell).picture).empty()) return asian = set;
    return -1;
}
// All of it is in one of them? Else the one with more: so a text is not a mixture of the two hands.
int asian_of(std::wstring_view s) {
    int has[2] = {};
    Letter l;
    for (const wchar_t c : s)
        if (c >= 0x2E80)
            for (int i = 0; i < 2; ++i) has[i] += find(JAPANESE + i, c, l);
    return has[1] > has[0] ? CHINESE : JAPANESE;
}

// f(what, x, y): each piece of a letter and where it goes, from the pen of the first one. Returns where the pen is at the end.
template <class F> float each(std::wstring_view s, float digit, F&& f) {
    float pen = 0;
    int asian = asian_of(s);
    for (const wchar_t c : s) {
        if (c == 0xAD || c == 0x200B) continue;       // (where a word may be broken)
        Letter l;
        const int set = look_up(c, asian, l);
        if (set < 0) {
            const int em = std::max(4, static_cast<int>(std::lround(digit / 0.7f)));
            const Drawn& d = drawn(-1, c, static_cast<float>(em), [&] { return of_windows(c, em); });
            f(d, static_cast<int>(std::lround(pen)), 0);
            pen += d.advance;
            continue;
        }
        const float unit = digit * SETS[set].unit;
        for (int i = 0; i < l.parts; ++i) {
            const Cell& cell = cell_of(set, l.part[i].cell);
            const Pixels& from = picture(set, cell.picture);
            if (from.empty()) continue;
            f(drawn(set, l.part[i].cell, unit, [&] { return resize(from, cell, unit); }), static_cast<int>(std::lround(pen + l.part[i].x * unit)),
              static_cast<int>(std::lround(l.part[i].y * unit)));
        }
        pen += l.advance * unit;
    }
    return pen;
}

constexpr struct { uint32_t flat; int light; } LETTERS[3] = {   // what colour they are, more or less; hundredths that make the lightest of them full
    {0xE0A050, 115}, {0x60C060, 130}, {0xE0E0E0, 106}};

uint32_t inked(uint32_t p, bool plain, Ink ink) {
    const auto& own = LETTERS[g_game->number - 1];
    const uint32_t a = p >> 24;
    uint32_t out = p & 0xFF000000;
    if (ink.own && !plain) {
        for (int c = 0; c < 24; c += 8) out |= std::min(a, (p >> c & 0xFF) * ink.own / 100) << c;
        return out;
    }
    const uint32_t rgb = ink.own ? own.flat : ink.rgb, much = ink.own ? ink.own : 100;
    const uint32_t light = plain ? a : std::min(a, std::max({p & 0xFF, p >> 8 & 0xFF, p >> 16 & 0xFF}) * own.light / 100);
    for (int c = 0; c < 24; c += 8) out |= std::min(a, (rgb >> c & 0xFF) * light * much / 25500) << c;
    return out;
}

template <class F> void blit(const Picture& p, const Drawn& d, int left, int top, F&& f) {
    for (int y = std::max(0, -top); y < d.h && top + y < p.h; ++y)
        for (int x = std::max(0, -left); x < d.w && left + x < p.w; ++x)
            if (const uint32_t q = d.px[static_cast<size_t>(y) * d.w + x]; q >> 24) f(p.px[static_cast<size_t>(top + y) * p.w + left + x], q);
}

}  // namespace

void from(const uint8_t* dll, const Game& game, const std::wstring& folder) {
    Hold h(g_lock);
    g_dll = dll;
    g_game = &game;
    g_folder = folder;
    g_pictures.clear();
    g_drawn.clear();
}

bool ready() {
    Hold h(g_lock);
    return g_dll && !picture(g_game->number == 3, 0).empty();
}

float width(std::wstring_view s, float digit) {
    Hold h(g_lock);
    return g_dll ? each(s, digit, [](const Drawn&, int, int) {}) : 0;
}

void write(const Picture& p, std::wstring_view s, float x, float line, float digit, Ink ink, int edge) {
    Hold h(g_lock);
    if (!g_dll) return;
    const int x0 = static_cast<int>(std::lround(x)), y0 = static_cast<int>(std::lround(line));
    if (edge > 0) {
        // How much of each pixel is at most that far from a letter, first along the lines, then across them.
        const int m = edge + static_cast<int>(digit), w = static_cast<int>(each(s, digit, [](const Drawn&, int, int) {})) + 2 * m, high = static_cast<int>(digit * 3) + 2 * m;
        const int base = m + static_cast<int>(digit * 2);
        Pixels all(static_cast<size_t>(w) * high);
        const Picture shade = {all.data(), w, high};
        each(s, digit, [&](const Drawn& d, int l, int t) { blit(shade, d, m + l + d.x, base + t + d.y, [](uint32_t& to, uint32_t q) { to = std::max(to, q >> 24); }); });
        for (const int step : {1, w}) {
            const Pixels was = all;
            for (int i = 0; i < w * high; ++i)
                for (int k = -edge; k <= edge; ++k)
                    if (const int at = i + k * step; at >= 0 && at < w * high) all[i] = std::max(all[i], was[at]);
        }
        for (int i = std::max(0, base - y0); i < high && y0 - base + i < p.h; ++i)
            for (int j = std::max(0, m - x0); j < w && x0 - m + j < p.w; ++j)
                if (const uint32_t a = all[static_cast<size_t>(i) * w + j] * 45 / 100) {
                    uint32_t& to = p.px[static_cast<size_t>(y0 - base + i) * p.w + x0 - m + j];
                    to = over(to, a << 24);
                }
    }
    each(s, digit, [&](const Drawn& d, int l, int t) {
        blit(p, d, x0 + l + d.x, y0 + t + d.y, [&](uint32_t& to, uint32_t q) { to = over(to, inked(q, d.plain, ink)); });
    });
}

// ---------------------------------------------------------------- boxes and bars

namespace {

// As I and II have them in their DLLs. III has those of II there, but blue is its colour, in its first edition as in our menu (trml_theme): the
// same boxes in blue. Those of a page's colour are made like them.
struct Colours {
    uint32_t middle, side;                 // of a box
    uint32_t frame[8];                     // from the upper left corner on, clockwise: a corner, the middle of a side, a corner...
};
constexpr uint32_t GREY[8] = {0x606060, 0x808080, 0x202020, 0x000000, 0x000000, 0x202020, 0x404040, 0x404040};
constexpr Colours panel_of(uint32_t middle, uint32_t side) { return {middle, side, {GREY[0], GREY[1], GREY[2], GREY[3], GREY[4], GREY[5], GREY[6], GREY[7]}}; }
constexpr Colours title_of(uint32_t middle) { return {middle, 0, {}}; }
constexpr Colours selected_of(uint32_t middle, uint32_t shine) { return {middle, 0, {0, 0xFFFFFF, 0, shine, 0, 0xFFFFFF, 0, shine}}; }
constexpr Colours GAMES_OWN[3][3] = {{panel_of(0x000040, 0), title_of(0x803810), selected_of(0x401C78, 0x8038F0)},
                                     {panel_of(0x006000, 0x002000), title_of(0x108038), selected_of(0x1C7840, 0x38F080)},
                                     {panel_of(0x1C4C80, 0x081428), title_of(0x1858A0), selected_of(0x205C98, 0x38A0F0)}};
constexpr Colours PAGES[2][3] = {{{}, title_of(0x506010), selected_of(0x4C6414, 0xB0E050)}, {{}, title_of(0x80140C), selected_of(0x781420, 0xF04048)}};
const Colours& colours(Box kind, Tint tint) { return kind == PANEL || tint == OWN ? GAMES_OWN[g_game->number - 1][kind] : PAGES[tint - 1][kind]; }

uint32_t mixed(uint32_t a, uint32_t b, float t) {
    uint32_t out = 0;
    for (int c = 0; c < 24; c += 8) {
        const float x = static_cast<float>(a >> c & 0xFF), y = static_cast<float>(b >> c & 0xFF);
        out |= static_cast<uint32_t>(x + (y - x) * t + 0.5f) << c;
    }
    return out;
}
uint32_t with(uint32_t rgb, int alpha) {   // premultiplied
    uint32_t out = static_cast<uint32_t>(alpha) << 24;
    for (int c = 0; c < 24; c += 8) out |= ((rgb >> c & 0xFF) * static_cast<uint32_t>(alpha) + 127) / 255 << c;
    return out;
}
template <class F> void each_pixel(const Picture& p, const Rect& r, F&& f) {   // f(x, y): its colour, x and y from the corner of r
    for (int y = std::max(0, -r.y); y < r.h && r.y + y < p.h; ++y)
        for (int x = std::max(0, -r.x); x < r.w && r.x + x < p.w; ++x) {
            uint32_t& d = p.px[static_cast<size_t>(r.y + y) * p.w + r.x + x];
            d = over(d, f(x, y));
        }
}

void frame_of(const Picture& p, const Rect& r, const Colours& c, int line) {
    line = std::max(1, line);
    // along: 0..1 from the first of three points of a side to the last
    const auto on = [&](int first, float along) {
        const int half = along >= 0.5f;
        return with(mixed(c.frame[(first + half) & 7], c.frame[(first + half + 1) & 7], along * 2 - static_cast<float>(half)), 255);
    };
    const float w = static_cast<float>(std::max(1, r.w - 1)), h = static_cast<float>(std::max(1, r.h - 1));
    each_pixel(p, {r.x, r.y, r.w, line}, [&](int x, int) { return on(0, static_cast<float>(x) / w); });
    each_pixel(p, {r.x + r.w - line, r.y, line, r.h}, [&](int, int y) { return on(2, static_cast<float>(y) / h); });
    each_pixel(p, {r.x, r.y + r.h - line, r.w, line}, [&](int x, int) { return on(4, 1 - static_cast<float>(x) / w); });
    each_pixel(p, {r.x, r.y, line, r.h}, [&](int, int y) { return on(6, 1 - static_cast<float>(y) / h); });
}

}  // namespace

void frame(const Picture& p, const Rect& r, Box kind, Tint tint, int line) {
    if (g_game) frame_of(p, r, colours(kind, tint), line);
}

void box(const Picture& p, const Rect& r, Box kind, Tint tint, int alpha, int line) {
    if (!g_game || r.w <= 0 || r.h <= 0) return;
    const Colours& c = colours(kind, tint);
    const auto near_middle = [](int at, int size) { return 1 - std::abs(2 * (static_cast<float>(at) + 0.5f) / static_cast<float>(size) - 1); };
    each_pixel(p, r, [&](int x, int y) { return with(mixed(c.side, c.middle, near_middle(x, r.w) * near_middle(y, r.h)), alpha); });
    frame_of(p, r, c, line);
}

void fill(const Picture& p, const Rect& r, uint32_t rgb, int alpha) {
    const uint32_t c = with(rgb, alpha);
    each_pixel(p, r, [c](int, int) { return c; });
}

void bar(const Picture& p, const Rect& r, float part, Tint tint, bool dim) {
    if (!g_game) return;
    // Nine lines from top to bottom: the frame, a dark one, five for what is in it, a dark one, the frame.
    constexpr int LINES = 9, INSIDE = 5;
    constexpr uint32_t DARK = 0x4C504C, LIGHT = 0x748474;
    constexpr float ROWS[INSIDE] = {0.68f, 1, 0.68f, 0.48f, 0.22f};
    constexpr uint32_t FULL[3] = {0xD0A030, 0x40B840, 0x4090D8}, PAGE[2] = {0x90B030, 0xC84028};
    const uint32_t full = dim ? 0x707070 : tint == OWN ? FULL[g_game->number - 1] : PAGE[tint - 1];
    const auto edge = [&](int l) { return l <= LINES / 2 ? l * r.h / LINES : r.h - (LINES - l) * r.h / LINES; };
    const int rim = std::max(1, edge(1)), in = std::max(rim + 1, edge(2)), wide = r.w - 2 * in, to = static_cast<int>(std::lround(static_cast<float>(wide) * std::clamp(part, 0.f, 1.f)));
    each_pixel(p, r, [&](int x, int y) {
        if (y >= r.h - rim) return with(LIGHT, 255);
        if (y < rim || x < rim) return with(DARK, 255);
        if (x >= r.w - rim) return with(LIGHT, 255);
        if (x < in || x >= in + to || y < in || y >= r.h - in) return with(0, 255);
        const int row = std::clamp((y - in) * INSIDE / std::max(1, r.h - 2 * in), 0, INSIDE - 1);
        return with(mixed(0, full, ROWS[row]), 255);
    });
}

}  // namespace trml::classic
