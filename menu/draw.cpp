// The menu's look, drawn with GDI+ (anti-aliased text, gradients, per-pixel alpha). Laid out on a 1920 x 1080 design,
// scaled to the game window and centred, in the colours of the game (trml_theme): dark glass, fine lines, Palatino
// Linotype headings, Segoe UI text. A page may be moss or crimson instead of the game's colour.
// The style and the drawing helpers come from Tomb Raider Remastered Remastered (src/menu_draw.cpp; linerec, MIT).
#include "draw.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include <objidl.h>
namespace Gdiplus {
using std::max;
using std::min;
}
#include <gdiplus.h>

#include "../core/strings.h"

namespace trml {
namespace {

using namespace Gdiplus;

bool g_started = false, g_ok = false;
FontFamily* g_disp = nullptr;            // headings, and all else: of the language now
FontFamily* g_body = nullptr;
struct Faces { FontFamily *disp, *body; };
Faces g_latin, g_ja, g_zh;               // (latin: Greek and Cyrillic too)

std::vector<std::wstring>* g_cuts = nullptr;
void cut(const wchar_t* what, const std::wstring& s) {
    if (g_cuts) g_cuts->push_back(what + (L": " + s));
}

bool wide_letter(wchar_t c) { return c >= 0x2E80; }   // Japanese, Chinese: no spaces between words

FontFamily* pick_family(const wchar_t* const* names, int n) {
    for (int i = 0; i < n; ++i) {
        auto* f = new FontFamily(names[i]);
        if (f->IsAvailable()) return f;
        delete f;
    }
    return FontFamily::GenericSansSerif()->Clone();
}

bool startup() {
    if (!g_started) {
        g_started = true;
        GdiplusStartupInput in;
        ULONG_PTR token = 0;
        g_ok = GdiplusStartup(&token, &in, nullptr) == Ok;
        if (g_ok) {
            static const wchar_t* const disp[] = {L"Palatino Linotype", L"Book Antiqua", L"Georgia", L"Times New Roman"};
            static const wchar_t* const body[] = {L"Segoe UI", L"Tahoma", L"Arial"};
            static const wchar_t* const ja[] = {L"Yu Gothic UI", L"Meiryo UI", L"Yu Gothic", L"MS Gothic", L"Segoe UI"};
            static const wchar_t* const zh[] = {L"Microsoft YaHei UI", L"Microsoft YaHei", L"SimHei", L"SimSun", L"Segoe UI"};
            g_latin = {pick_family(disp, 4), pick_family(body, 3)};
            g_ja.disp = g_ja.body = pick_family(ja, 5);
            g_zh.disp = g_zh.body = pick_family(zh, 5);
            g_disp = g_latin.disp;
            g_body = g_latin.body;
        }
    }
    return g_ok;
}

Color C(int r, int g, int b, int a = 255) { return Color(static_cast<BYTE>(a), static_cast<BYTE>(r), static_cast<BYTE>(g), static_cast<BYTE>(b)); }
Color with_alpha(const Color& c, int a) { return C(c.GetR(), c.GetG(), c.GetB(), a); }

Color C(uint32_t rgb) { return C((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255); }
Color mix(const Color& a, const Color& b, float t, int alpha = 255) {
    auto m = [t](int x, int y) { return static_cast<int>(x + (y - x) * t + 0.5f); };
    return C(m(a.GetR(), b.GetR()), m(a.GetG(), b.GetG()), m(a.GetB(), b.GetB()), alpha);
}

const Color kAlarm = C(240, 138, 128);      // a warning, in every game

struct Accent {
    Color base, hi, dim;
};
// The colours of the game whose menu is being painted.
struct Theme {
    Accent own;
    Color title, ink, bright, muted, faint, top, bottom;
    Color row, value, note;                  // text in between ink and muted
    Color track, off, off_edge, off_knob;    // a slider's bar, a switch that is off
    float lift;                              // how much lighter red has to be to stand out: the more, the lighter the panel
    Theme() : Theme(*trml_theme(TRML_GAME_TR1)) {}
    explicit Theme(const TrmlTheme& t)
        : own{C(t.base), C(t.hi), C(t.dim)}, title(C(t.title)), ink(C(t.ink)), bright(C(t.bright)), muted(C(t.muted)), faint(C(t.faint)),
          top(C(t.top)), bottom(C(t.bottom)), row(mix(ink, muted, 0.29f)), value(mix(ink, muted, 0.51f)), note(mix(ink, muted, 0.57f)),
          track(mix(faint, bottom, 0.37f)), off(mix(top, faint, 0.24f)), off_edge(mix(top, faint, 0.70f)), off_knob(mix(faint, muted, 0.40f)),
          lift(std::clamp((top.GetR() + top.GetG() + top.GetB() - 56) / 180.0f, 0.0f, 0.75f)) {}
};
Theme g_theme;

Accent accent_of(int a) {
    if (a == TRML_MOSS) return {C(169, 196, 98), C(206, 226, 150), C(84, 102, 50)};
    if (a == TRML_CRIMSON) return {mix(C(192, 80, 74), kAlarm, g_theme.lift), mix(kAlarm, g_theme.bright, g_theme.lift * 0.4f), C(110, 46, 42)};
    return g_theme.own;
}

// The places the mouse can use, as the screen is painted: the cached layer's (the panel, the keys line) and the rows'
// (painted every time). Later ones lie over earlier ones.
struct HitBox {
    float x0, y0, x1, y1;
    Hit h;
};
std::vector<HitBox> g_fg_hits;
std::vector<HitBox>* g_sink = nullptr;
void add_hit(const RectF& r, int what, int index = -1, int part = PART_ROW, float bx0 = 0, float bx1 = 0) {
    if (g_sink) g_sink->push_back({r.X, r.Y, r.X + r.Width, r.Y + r.Height, Hit{what, index, part, bx0, bx1}});
}

struct Ctx {
    Graphics* g;
    float s, ox, oy;
    int w, h;
    float X(float x) const { return ox + x * s; }
    float Y(float y) const { return oy + y * s; }
    float L(float v) const { return v * s; }
};

const StringFormat* fmt() {
    static StringFormat* f = nullptr;
    if (!f) {
        f = StringFormat::GenericTypographic()->Clone();
        f->SetFormatFlags(f->GetFormatFlags() | StringFormatFlagsMeasureTrailingSpaces | StringFormatFlagsNoWrap);
    }
    return f;
}

float text_w(const Ctx& c, const wchar_t* s, const Font& f) {
    RectF r;
    c.g->MeasureString(s, -1, &f, PointF(0, 0), fmt(), &r);
    return r.Width;
}

// align: 0 left, 1 centre, 2 right of x. y is the top of the line.
float text(const Ctx& c, const wchar_t* s, const Font& f, const Color& col, float x, float y, int align = 0) {
    const float w = text_w(c, s, f);
    if (align == 1) x -= w / 2;
    else if (align == 2) x -= w;
    SolidBrush b(col);
    c.g->DrawString(s, -1, &f, PointF(x, y), fmt(), &b);
    return x + w;
}

// Letter-spaced capitals (the eyebrows and group headers): `em` of the font size between letters.
float spaced_w(const Ctx& c, const wchar_t* s, const Font& f, float gap) {
    float w = 0;
    const size_t n = wcslen(s);
    for (size_t i = 0; i < n; ++i) {
        const wchar_t ch[2] = {s[i], 0};
        w += text_w(c, ch, f) + (i + 1 < n ? gap : 0);
    }
    return w;
}

float spaced(const Ctx& c, const wchar_t* s, const Font& f, const Color& col, float x, float y, float gap, int align = 0) {
    const float w = spaced_w(c, s, f, gap);
    if (align == 1) x -= w / 2;
    else if (align == 2) x -= w;
    SolidBrush b(col);
    const size_t n = wcslen(s);
    for (size_t i = 0; i < n; ++i) {
        const wchar_t ch[2] = {s[i], 0};
        c.g->DrawString(ch, 1, &f, PointF(x, y), fmt(), &b);
        x += text_w(c, ch, f) + gap;
    }
    return x;
}

// The lines of a word-wrapped paragraph. Japanese and Chinese may go on in the next line after any letter, but not before a
// full stop, a comma or a closing bracket.
std::vector<std::wstring> lines_of(const Ctx& c, const wchar_t* s, const Font& f, float maxw) {
    std::vector<std::wstring> lines;
    std::wstring line, word;
    bool space = false;                  // before the word
    auto flush = [&] {
        if (!line.empty()) lines.push_back(std::move(line));
        line.clear();
    };
    auto end_word = [&] {
        if (word.empty()) return;
        const std::wstring cand = line.empty() ? word : line + (space ? L" " : L"") + word;
        if (!line.empty() && text_w(c, cand.c_str(), f) > maxw) {
            flush();
            line = word;
        } else {
            line = cand;
        }
        word.clear();
        space = false;
    };
    for (const wchar_t* p = s; *p; ++p) {
        if (*p == L' ') {
            end_word();
            space = true;
            continue;
        }
        if (*p == L'\n') {
            end_word();
            flush();
            continue;
        }
        word += *p;
        const wchar_t next = p[1];
        if ((wide_letter(*p) || wide_letter(next)) && !wcschr(L"（「『", *p) && !wcschr(L"。、，．：；！？）」』ーっゃゅょッャュョ…", next)) end_word();
    }
    end_word();
    flush();
    return lines;
}

// Draws them; returns the y below the last one.
float wrap(const Ctx& c, const wchar_t* s, const Font& f, const Color& col, float x, float y, float maxw, float lineh) {
    for (const std::wstring& line : lines_of(c, s, f, maxw)) {
        text(c, line.c_str(), f, col, x, y);
        y += lineh;
    }
    return y;
}

void fill(const Ctx& c, const RectF& r, const Color& col) {
    SolidBrush b(col);
    c.g->FillRectangle(&b, r);
}

void vgrad(const Ctx& c, const RectF& r, const Color& top, const Color& bottom) {
    LinearGradientBrush b(PointF(r.X, r.Y - 1), PointF(r.X, r.Y + r.Height + 1), top, bottom);
    c.g->FillRectangle(&b, r);
}

// A horizontal hairline that fades out at both ends.
void hrule(const Ctx& c, float x, float y, float w, const Color& mid, const Color& side) {
    const float t = c.L(1) < 1 ? 1 : c.L(1);
    LinearGradientBrush b(PointF(x - 1, y), PointF(x + w + 1, y), C(0, 0, 0, 0), C(0, 0, 0, 0));
    const Color cols[5] = {with_alpha(side, 0), side, mid, side, with_alpha(side, 0)};
    const REAL pos[5] = {0.0f, 0.2f, 0.5f, 0.8f, 1.0f};
    b.SetInterpolationColors(cols, pos, 5);
    c.g->FillRectangle(&b, RectF(x, y, w, t));
}

void frame(const Ctx& c, const RectF& r, const Color& col, float th = 1) {
    Pen p(col, th);
    c.g->DrawRectangle(&p, r);
}

// Short L-shaped accents on the four corners.
void corners(const Ctx& c, const RectF& r, const Color& col, float len, float th) {
    SolidBrush b(col);
    const float x0 = r.X - th / 2, y0 = r.Y - th / 2, x1 = r.X + r.Width - th / 2, y1 = r.Y + r.Height - th / 2;
    c.g->FillRectangle(&b, RectF(x0, y0, len, th));
    c.g->FillRectangle(&b, RectF(x0, y0, th, len));
    c.g->FillRectangle(&b, RectF(x1 - len + th, y0, len, th));
    c.g->FillRectangle(&b, RectF(x1, y0, th, len));
    c.g->FillRectangle(&b, RectF(x0, y1, len, th));
    c.g->FillRectangle(&b, RectF(x0, y1 - len + th, th, len));
    c.g->FillRectangle(&b, RectF(x1 - len + th, y1, len, th));
    c.g->FillRectangle(&b, RectF(x1, y1 - len + th, th, len));
}

void shadow(const Ctx& c, const RectF& r, int alpha, int steps, float step) {
    for (int i = steps; i >= 1; --i) {
        RectF s = r;
        s.Inflate(i * step, i * step);
        s.Y += i * step * 0.6f;
        fill(c, s, C(0, 0, 0, alpha / steps));
    }
}

void pill_path(GraphicsPath* p, float x, float y, float w, float h) {
    p->AddArc(x, y, h, h, 90, 180);
    p->AddArc(x + w - h, y, h, h, 270, 180);
    p->CloseFigure();
}

// A switch, 50 x 24 at the design size, in the page's colour.
void switch_(const Ctx& c, float x, float y, bool on, const Accent& ac, bool dim) {
    const float w = c.L(50), h = c.L(24), k = c.L(16);
    const int a = dim ? 90 : 255;
    GraphicsPath p;
    pill_path(&p, x, y, w, h);
    if (on) {
        LinearGradientBrush b(PointF(x, y - 1), PointF(x, y + h + 1), mix(ac.base, ac.hi, 0.3f, a), mix(ac.base, ac.dim, 0.5f, a));
        c.g->FillPath(&b, &p);
        Pen pen(with_alpha(ac.hi, a), c.L(1));
        c.g->DrawPath(&pen, &p);
        SolidBrush knob(with_alpha(g_theme.bright, a));
        c.g->FillEllipse(&knob, x + w - k - c.L(4), y + (h - k) / 2, k, k);
    } else {
        SolidBrush b(with_alpha(g_theme.off, a));
        c.g->FillPath(&b, &p);
        Pen pen(with_alpha(g_theme.off_edge, a), c.L(1));
        c.g->DrawPath(&pen, &p);
        SolidBrush knob(with_alpha(g_theme.off_knob, a));
        c.g->FillEllipse(&knob, x + c.L(4), y + (h - k) / 2, k, k);
    }
}

void dot(const Ctx& c, float cx, float cy, float r, const Color& col) {
    SolidBrush b(col);
    c.g->FillEllipse(&b, cx - r, cy - r, 2 * r, 2 * r);
}

bool has_symbol(const wchar_t* s) {
    for (; *s; ++s)
        if (*s >= 0x2000) return true;
    return false;
}

struct KeyHint {
    const wchar_t* key;
    std::wstring what;
    int nav;   // the Nav a click on it does, -1 none
};
// "Key  what    Key  what" on one line; right: it ends at x.
// Returns its other end.
float keyline(const Ctx& c, const std::vector<KeyHint>& parts, float x, float y, bool right, const Accent& ac, float size) {
    Font body(g_body, c.L(size), FontStyleRegular, UnitPixel);
    Font disp(g_disp, c.L(size), FontStyleRegular, UnitPixel);
    const float gap = c.L(size * 0.5f), between = c.L(size * 1.4f);
    auto font = [&](const wchar_t* k) -> const Font& { return has_symbol(k) ? body : disp; };
    if (right) {
        for (const KeyHint& p : parts) x -= text_w(c, p.key, font(p.key)) + gap + text_w(c, p.what.c_str(), body);
        x -= between * (parts.size() - 1);
    }
    const float start = x;
    for (const KeyHint& p : parts) {
        const float x0 = x;
        x = text(c, p.key, font(p.key), ac.base, x, y) + gap;
        x = text(c, p.what.c_str(), body, g_theme.muted, x, y);
        if (p.nav >= 0) add_hit(RectF(x0 - c.L(6), y - c.L(6), x - x0 + c.L(12), c.L(size * 1.9f)), HIT_NAV, p.nav);
        x += between;
    }
    return right ? start : x - between;
}

// s cut to fit maxw: from the front (an address, a path: its end matters) or from the back, with an ellipsis.
std::wstring fit(const Ctx& c, const wchar_t* s, const Font& f, float maxw, bool keep_end) {
    std::wstring t = s;
    if (text_w(c, t.c_str(), f) <= maxw) return t;
    cut(L"too long", t);
    while (t.size() > 1) {
        if (keep_end) t.erase(0, 1);
        else t.pop_back();
        const std::wstring shown = keep_end ? L"\u2026" + t : t + L"\u2026";
        if (text_w(c, shown.c_str(), f) <= maxw) return shown;
    }
    return t;
}

// Darker toward the edges, around a point a little above the middle.
void veil_radial(uint32_t* px, int w, int h, int centre_a, int edge_a) {
    const float cx = w * 0.5f, cy = h * 0.46f, rx = w * 0.8f, ry = h * 0.8f;
    for (int y = 0; y < h; ++y) {
        const float dy = (y - cy) / ry;
        uint32_t* row = px + static_cast<size_t>(y) * w;
        for (int x = 0; x < w; ++x) {
            const float dx = (x - cx) / rx;
            float t = std::sqrt(dx * dx + dy * dy);
            if (t > 1) t = 1;
            row[x] = static_cast<uint32_t>(centre_a + (edge_a - centre_a) * t + 0.5f) << 24;
        }
    }
}

// ---------------------------------------------------------------- the list of pages

constexpr float kHubX = 520, kHubW = 880, kHubTop = 104;
constexpr float kHubRowsTop = kHubTop + 206, kHubRowH = 86, kHubGap = 16;
constexpr int kHubShown = 7;   // more than that scrolls

struct HubLayout {
    int first, last;           // the items shown: first..last-1
    std::vector<float> y;      // of each item
    float end;
};
HubLayout hub_layout(const View& v) {
    const int n = static_cast<int>(v.hub.size());
    HubLayout l;
    l.first = std::clamp(v.sel - kHubShown / 2, 0, std::max(0, n - kHubShown));
    l.last = std::min(n, l.first + kHubShown);
    l.y.assign(v.hub.size(), 0);
    float y = kHubRowsTop;
    for (int i = l.first; i < l.last; ++i) {
        if (v.hub[i].gap && i > l.first) y += kHubGap;
        l.y[i] = y;
        y += kHubRowH;
    }
    l.end = y;
    return l;
}

// What can be done with the key of the selected page.
enum HubKeys { KEYS_SET, KEYS_REMOVE, KEYS_WAITING };
HubKeys hub_keys(const View& v) {
    if (v.waiting) return KEYS_WAITING;
    return v.sel >= 0 && v.sel < static_cast<int>(v.hub.size()) && v.hub[v.sel].bound ? KEYS_REMOVE : KEYS_SET;
}

void hub_bg(const Ctx& c, const View& v) {
    const HubLayout l = hub_layout(v);
    const Accent ac = g_theme.own;
    const RectF panel(c.X(kHubX), c.Y(kHubTop), c.L(kHubW), c.L(l.end + 84 - kHubTop));
    shadow(c, panel, 170, 8, c.L(7));
    vgrad(c, panel, with_alpha(g_theme.top, 238), with_alpha(g_theme.bottom, 240));
    frame(c, panel, with_alpha(ac.base, 115), c.L(1));
    corners(c, panel, ac.hi, c.L(22), c.L(2));
    add_hit(panel, HIT_PANEL);
    Font eyebrow(g_disp, c.L(21), FontStyleRegular, UnitPixel);
    Font h1(g_disp, c.L(54), FontStyleRegular, UnitPixel);
    Font sub(g_body, c.L(19), FontStyleRegular, UnitPixel);
    Font ver(g_body, c.L(15), FontStyleRegular, UnitPixel);
    const float x0 = kHubX + 56, x1 = kHubX + kHubW - 56;
    spaced(c, v.eyebrow.c_str(), eyebrow, ac.base, c.X(x0), c.Y(kHubTop + 42), c.L(21 * 0.42f));
    text(c, v.title.c_str(), h1, g_theme.title, c.X(x0), c.Y(kHubTop + 72));
    text(c, L"v" TRML_VERSION, ver, g_theme.faint, c.X(x1), c.Y(kHubTop + 46), 2);
    text(c, fit(c, v.sub.c_str(), sub, c.L(x1 - x0), false).c_str(), sub, g_theme.muted, c.X(x0), c.Y(kHubTop + 146));
    hrule(c, c.X(x0), c.Y(kHubTop + 188), c.L(x1 - x0), ac.base, ac.dim);
    for (int i = l.first + 1; i < l.last; ++i)
        if (v.hub[i].gap) fill(c, RectF(c.X(x0), c.Y(l.y[i] - kHubGap / 2 - 1), c.L(x1 - x0), c.L(1)), with_alpha(ac.base, 45));
    fill(c, RectF(c.X(x0), c.Y(l.end + 12), c.L(x1 - x0), c.L(1)), with_alpha(ac.base, 51));
    std::vector<KeyHint> keys = {{L"\u2191\u2193", str(S_SELECT), -1}, {L"Enter", str(S_OPEN), NAV_ENTER}};
    const HubKeys can = hub_keys(v);
    if (can == KEYS_WAITING) keys.clear();   // (only the key, or Esc)
    else keys.push_back({L"Shift", str(S_KEY), -1});
    if (can == KEYS_REMOVE) keys.push_back({str(S_DELETE).c_str(), str(S_REMOVE), -1});
    const float to = keys.empty() ? c.X(x0) : keyline(c, keys, c.X(x0), c.Y(l.end + 30), false, ac, 19);
    if (keyline(c, {{L"Esc", str(can == KEYS_WAITING ? S_CANCEL : S_CLOSE), NAV_BACK}}, c.X(x1), c.Y(l.end + 30), true, ac, 19) < to + c.L(12)) cut(L"keys line", v.title);
}

void hub_fg(const Ctx& c, const View& v) {
    const HubLayout l = hub_layout(v);
    Font name(g_disp, c.L(34), FontStyleRegular, UnitPixel);
    Font desc(g_body, c.L(19), FontStyleRegular, UnitPixel);
    Font badge(g_body, c.L(15), FontStyleRegular, UnitPixel);
    Font chevron(g_disp, c.L(40), FontStyleRegular, UnitPixel);
    Font arrow(g_body, c.L(15), FontStyleRegular, UnitPixel);
    const float x0 = kHubX + 40, x1 = kHubX + kHubW - 40;
    if (l.first > 0) text(c, L"\u25B2", arrow, g_theme.faint, c.X(x1 + 24), c.Y(kHubRowsTop + 6), 2);
    if (l.last < static_cast<int>(v.hub.size())) text(c, L"\u25BC", arrow, g_theme.faint, c.X(x1 + 24), c.Y(l.end - 28), 2);
    for (int i = l.first; i < l.last; ++i) {
        const HubItem& r = v.hub[i];
        const Accent a = accent_of(r.accent);
        const float y = l.y[i];
        const RectF box(c.X(x0), c.Y(y + 3), c.L(x1 - x0), c.L(kHubRowH - 6));
        add_hit(box, HIT_ITEM, i);
        const bool sel = v.sel == i;
        if (sel) {
            LinearGradientBrush b(PointF(box.X - 1, box.Y), PointF(box.X + box.Width + 1, box.Y), with_alpha(a.base, 72),
                                  with_alpha(a.base, 6));
            c.g->FillRectangle(&b, box);
            frame(c, box, with_alpha(a.base, 130), c.L(1));
            corners(c, box, a.hi, c.L(14), c.L(2));
        }
        fill(c, RectF(box.X, box.Y, c.L(sel ? 4.0f : 3.0f), box.Height), sel ? a.hi : with_alpha(a.base, 150));
        const float tx = c.X(x0 + 28);
        text(c, L"\u203A", chevron, sel ? a.hi : g_theme.faint, c.X(x1 - 22), c.Y(y + 14), 2);
        const float sw = r.status.empty() ? 0 : text_w(c, r.status.c_str(), desc) + c.L(20);
        if (sw > 0) text(c, r.status.c_str(), desc, sel ? a.hi : g_theme.muted, c.X(x1 - 58), c.Y(y + 22), 2);
        const float kw = r.key.empty() ? 0 : std::max(c.L(24), text_w(c, r.key.c_str(), badge) + c.L(14));
        const std::wstring n = fit(c, r.name.c_str(), name, c.X(x1 - 58) - sw - tx - (kw > 0 ? kw + c.L(16) : 0), false);
        const float end = text(c, n.c_str(), name, sel ? g_theme.bright : g_theme.row, tx, c.Y(y + 12));
        if (kw > 0) {   // the key that opens it, in a small frame
            const RectF kb(end + c.L(16), c.Y(y + 24), kw, c.L(24));
            if (r.waiting) fill(c, kb, with_alpha(a.base, 150));
            frame(c, kb, r.waiting ? a.hi : sel ? a.base : with_alpha(a.base, 110), c.L(1));
            text(c, r.key.c_str(), badge, r.waiting ? g_theme.bright : sel ? a.hi : with_alpha(a.base, 210), kb.X + kw / 2, kb.Y + c.L(1), 1);
        }
        const std::wstring d = fit(c, (r.warn.empty() ? r.desc : r.warn).c_str(), desc, c.L(x1 - x0 - 28 - 70), false);
        text(c, d.c_str(), desc, !r.warn.empty() ? kAlarm : sel ? g_theme.row : g_theme.muted, tx, c.Y(y + 54));
    }
}

// ---------------------------------------------------------------- a mod's page
// A narrow panel on the left, so the game behind shows what a change does. Rows that do not fit scroll.

constexpr float kPageX = 96, kPageW = 660, kPageTop = 40, kPageIn = 40;
constexpr float kSubSize = 18, kSubH = 22;    // the page's own text under its title: its letters, each of its lines
constexpr size_t kSubMost = 4;
constexpr float kRowH = 30, kRowsTop = kPageTop + 184, kRowsEnd = 900;   // (the top: with one line of that text)
constexpr float kFoot = 118;    // the description, above the keys line
constexpr float kFootBare = 14; // without one
constexpr float kBarX = kPageX + 330, kBarW = 190;

struct PageLayout {
    std::vector<std::wstring> sub;
    std::vector<float> y;      // of each row
    float top, scroll, end;    // the rows: from top to end
    float foot;                // above the keys line
};
bool bare(const View& v) { return v.desc.empty() && v.warn.empty(); }   // nothing to say about the selected row
PageLayout page_layout(const Ctx& c, const View& v) {
    PageLayout l;
    l.sub = lines_of(c, v.sub.c_str(), Font(g_body, c.L(kSubSize), FontStyleRegular, UnitPixel), c.L(kPageW - 2 * kPageIn));
    if (l.sub.size() > kSubMost) {
        cut(L"too many lines", v.sub);
        l.sub.resize(kSubMost);
    }
    l.top = kRowsTop + kSubH * (l.sub.size() > 1 ? l.sub.size() - 1 : 0);
    const int n = static_cast<int>(v.rows.size());
    float y = l.top;
    for (int i = 0; i < n; ++i) {
        if (v.rows[i].kind == TRML_HEADING && i > 0) y += 8;
        l.y.push_back(y);
        y += kRowH;
    }
    l.scroll = 0;
    l.end = y;
    l.foot = y + (v.plain ? kFootBare : kFoot);
    if (l.foot > kRowsEnd + kFoot && n > 1) {   // the panel is as large as it can be; the list also takes the place of a description that is not there
        l.foot = kRowsEnd + kFoot;
        l.end = bare(v) ? l.foot - kFootBare : kRowsEnd;
        l.scroll = std::min(std::floor((y - kRowsEnd) * std::clamp(v.anchor, 0, n - 1) / (n - 1)), std::max(0.0f, y - l.end));
        for (float& ry : l.y) ry -= l.scroll;
    }
    return l;
}
bool row_shown(const PageLayout& l, size_t i) { return l.y[i] >= l.top - 0.5f && l.y[i] + kRowH <= l.end + 0.5f; }

bool settable(const View& v) {  // some row has a value to change
    return std::any_of(v.rows.begin(), v.rows.end(), [](const RowView& r) { return r.kind <= TRML_KEY; });
}
bool movable(const View& v) {   // the selected row
    return v.sel >= 0 && v.sel < static_cast<int>(v.rows.size()) && v.rows[v.sel].movable;
}

void page_bg(const Ctx& c, const View& v) {
    const Accent ac = accent_of(v.accent);
    const PageLayout l = page_layout(c, v);
    const RectF panel(c.X(kPageX), c.Y(kPageTop), c.L(kPageW), c.L(l.foot + 56 - kPageTop));
    shadow(c, panel, 150, 6, c.L(6));
    vgrad(c, panel, with_alpha(g_theme.top, 236), with_alpha(g_theme.bottom, 238));
    frame(c, panel, with_alpha(ac.base, 130), c.L(1));
    corners(c, panel, ac.hi, c.L(20), c.L(2));
    add_hit(panel, HIT_PANEL);
    Font eyebrow(g_disp, c.L(19), FontStyleRegular, UnitPixel);
    Font h1(g_disp, c.L(42), FontStyleRegular, UnitPixel);
    Font sub(g_body, c.L(kSubSize), FontStyleRegular, UnitPixel);
    const float x0 = c.X(kPageX + kPageIn), w = c.L(kPageW - 2 * kPageIn);
    const float gap = c.L(19 * 0.42f);
    if (spaced(c, v.eyebrow.c_str(), eyebrow, ac.base, x0, c.Y(kPageTop + 34), gap) > x0 + w + gap) cut(L"too long", v.eyebrow);
    text(c, fit(c, v.title.c_str(), h1, w, false).c_str(), h1, g_theme.title, x0, c.Y(kPageTop + 60));
    for (size_t i = 0; i < l.sub.size(); ++i)
        text(c, fit(c, l.sub[i].c_str(), sub, w, false).c_str(), sub, g_theme.muted, x0, c.Y(kPageTop + 124 + kSubH * i));
    hrule(c, x0, c.Y(l.top - 20), w, ac.base, ac.dim);
    fill(c, RectF(x0, c.Y(l.end + 10), w, c.L(1)), with_alpha(ac.base, 60));
    const float foot = c.Y(l.foot + 12);
    const KeyHint third = movable(v) ? KeyHint{L"Shift \u2191\u2193", str(S_MOVE), -1} : KeyHint{L"R", str(S_DEFAULTS), NAV_DEFAULTS};
    std::vector<KeyHint> keys = {{L"\u2191\u2193", str(S_SELECT), -1}};
    if (settable(v)) keys.insert(keys.end(), {{L"\u2190\u2192", str(S_CHANGE), -1}, third});
    const float to = keyline(c, keys, x0, foot, false, ac, 17);
    if (keyline(c, {{L"Esc", str(v.direct ? S_CLOSE : S_BACK), NAV_BACK}}, x0 + w, foot, true, ac, 17) < to + c.L(12)) cut(L"keys line", third.what);
}

void page_fg(const Ctx& c, const View& v) {
    const Accent ac = accent_of(v.accent);
    const PageLayout l = page_layout(c, v);
    Font label(g_body, c.L(20), FontStyleRegular, UnitPixel);
    Font val(g_body, c.L(18), FontStyleRegular, UnitPixel);
    Font head(g_disp, c.L(17), FontStyleRegular, UnitPixel);
    Font arrow(g_body, c.L(15), FontStyleRegular, UnitPixel);
    const float x0 = kPageX + kPageIn, x1 = kPageX + kPageW - kPageIn;
    const float tx = c.X(x0 + 16), right = x1 - 16;
    const size_t n = v.rows.size();
    if (l.scroll > 0) text(c, L"\u25B2", arrow, g_theme.faint, c.X(x1 + 24), c.Y(l.top + 4), 2);
    if (n && !row_shown(l, n - 1)) text(c, L"\u25BC", arrow, g_theme.faint, c.X(x1 + 24), c.Y(l.end - 22), 2);
    for (size_t i = 0; i < n; ++i) {
        const RowView& r = v.rows[i];
        if (!row_shown(l, i)) continue;
        const float y = l.y[i];
        const int idx = static_cast<int>(i);
        if (r.kind == TRML_HEADING) {
            if (spaced(c, r.label.c_str(), head, ac.base, tx, c.Y(y + 6), c.L(17 * 0.16f)) > c.X(x1)) cut(L"too long", r.label);
            continue;
        }
        const RectF box(c.X(x0), c.Y(y), c.L(x1 - x0), c.L(kRowH));
        const bool sel = v.sel == idx;
        if (sel) {
            LinearGradientBrush b(PointF(box.X - 1, box.Y), PointF(box.X + box.Width + 1, box.Y), with_alpha(ac.base, 70),
                                  with_alpha(ac.base, 8));
            c.g->FillRectangle(&b, box);
            fill(c, RectF(box.X, box.Y, c.L(3), box.Height), ac.hi);
        }
        add_hit(box, HIT_ITEM, idx);
        const Color ink = !r.enabled ? g_theme.faint : sel ? g_theme.bright : g_theme.row;
        const Color vc = !r.enabled ? g_theme.faint : sel ? ac.hi : g_theme.value;
        const Color soft = r.enabled && sel ? ac.hi : g_theme.faint;
        const float vy = c.Y(y + 3), xr = c.X(right);
        float left = xr;   // where the value begins: the label stops before it
        if (r.kind == TRML_TOGGLE) {
            left = c.X(right - 50);
            switch_(c, left, c.Y(y + 3), r.on, ac, !r.enabled);
            if (r.movable) {   // up and down, for the mouse; none at the ends of the list (a heading is before it)
                const float w = c.L(24);
                left -= c.L(10) + 2 * w;
                for (int k = 0; k < 2; ++k) {
                    const size_t next = k == 0 ? i - 1 : i + 1;
                    if (next >= n || !v.rows[next].movable) continue;
                    text(c, k == 0 ? L"\u25B2" : L"\u25BC", arrow, soft, left + w * (k + 0.5f), c.Y(y + 5), 1);
                    add_hit(RectF(left + w * k, box.Y, w, box.Height), HIT_ITEM, idx, k == 0 ? PART_RAISE : PART_LOWER);
                }
            }
        } else if (r.kind == TRML_CHOICE) {
            const std::wstring t = fit(c, r.value.c_str(), val, c.L(270), false);
            const float vw = text_w(c, t.c_str(), val), vx = c.X(right - 18) - vw, mid = vx + vw / 2;
            left = vx - c.L(18);
            text(c, L"\u203A", val, soft, xr, vy, 2);
            text(c, t.c_str(), val, vc, vx, vy);
            text(c, L"\u2039", val, soft, vx - c.L(8), vy, 2);
            add_hit(RectF(left - c.L(8), box.Y, mid - left + c.L(8), box.Height), HIT_ITEM, idx, PART_LESS);
            add_hit(RectF(mid, box.Y, c.X(right + 16) - mid, box.Height), HIT_ITEM, idx, PART_MORE);
        } else if (r.kind == TRML_SLIDER) {
            const float bx = c.X(kBarX), bw = c.L(kBarW), by = c.Y(y + 14);
            left = bx;
            const float f = std::clamp(r.frac, 0.0f, 1.0f);
            fill(c, RectF(bx, by, bw, c.L(3)), g_theme.track);
            fill(c, RectF(bx, by, bw * f, c.L(3)), !r.enabled ? g_theme.faint : sel ? ac.hi : ac.base);
            dot(c, bx + bw * f, by + c.L(1.5f), c.L(sel ? 7.0f : 5.5f), vc);
            text(c, r.value.c_str(), val, vc, xr, vy, 2);
            add_hit(RectF(bx - c.L(10), box.Y, bw + c.L(20), box.Height), HIT_ITEM, idx, PART_BAR, bx, bx + bw);
        } else if (r.kind == TRML_KEY || r.kind == TRML_BUTTON) {
            const std::wstring t = fit(c, r.value.c_str(), val, c.L(230), false);
            const float bw = std::max(c.L(44), text_w(c, t.c_str(), val) + c.L(26));
            const RectF b(c.X(right) - bw, c.Y(y + 2), bw, c.L(kRowH - 4));
            left = b.X;
            const int strong = r.waiting ? 150 : r.kind == TRML_BUTTON ? (sel ? 110 : 34) : 0;
            if (strong && r.enabled) fill(c, b, with_alpha(ac.base, strong));
            frame(c, b, !r.enabled ? g_theme.faint : r.waiting || sel ? ac.hi : with_alpha(ac.base, 120), c.L(1));
            text(c, t.c_str(), val, r.waiting ? g_theme.bright : vc, b.X + bw / 2, vy, 1);
        } else if (r.kind == TRML_PAGE) {
            left = text(c, L"\u203A", val, soft, xr, vy, 2);
        } else {   // info
            const std::wstring t = fit(c, r.value.c_str(), val, c.L(330), false);
            left = xr - text_w(c, t.c_str(), val);
            text(c, t.c_str(), val, vc, left, vy);
        }
        text(c, fit(c, r.label.c_str(), label, left - tx - c.L(16), false).c_str(), label, ink, tx, c.Y(y + 1));
    }
    Font desc(g_body, c.L(17), FontStyleRegular, UnitPixel);
    float dy = c.Y(l.end + 22);
    const float w = c.L(x1 - x0);
    if (!v.desc.empty()) dy = wrap(c, v.desc.c_str(), desc, g_theme.note, c.X(x0), dy, w, c.L(25));
    if (!v.warn.empty()) dy = wrap(c, v.warn.c_str(), desc, kAlarm, c.X(x0), dy, w, c.L(25));
    if (dy > c.Y(l.foot + 8)) cut(L"too many lines", v.desc + v.warn);
}

// ---------------------------------------------------------------- the cached layer

// What does not change while a screen stays as it is (the veil, the panel, headings, keys line) is drawn once; every
// redraw copies it and paints the rows on top.
struct Layer {
    int w = 0, h = 0;
    std::wstring key;
    std::vector<uint32_t> px;
    std::vector<HitBox> hits;
};
Layer g_layer;

void setup_graphics(Graphics& g) {
    g.SetCompositingMode(CompositingModeSourceOver);
    g.SetCompositingQuality(CompositingQualityHighSpeed);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHighSpeed);
}

Ctx make_ctx(Graphics* g, int w, int h) {
    Ctx c{g, 1, 0, 0, w, h};
    const float sx = static_cast<float>(w) / 1920.0f, sy = static_cast<float>(h) / 1080.0f;
    c.s = sx < sy ? sx : sy;
    c.ox = (w - 1920.0f * c.s) / 2;
    c.oy = (h - 1080.0f * c.s) / 2;
    return c;
}

std::wstring layer_key(const View& v) {
    std::wstring k = std::to_wstring(v.screen) + L"g" + std::to_wstring(v.game) + (v.in_level ? L"l" : L"t") + std::to_wstring(v.accent) + L"|" + v.eyebrow + L"|" + v.title +
                     L"|" + v.sub + L"|" + std::to_wstring(v.lang) + (movable(v) ? L"m" : L"") + (v.direct ? L"d" : L"");
    if (v.screen == SCREEN_HUB) {
        const HubLayout l = hub_layout(v);
        k += std::to_wstring(v.hub.size()) + L"," + std::to_wstring(l.first) + L"k" + std::to_wstring(hub_keys(v));
    } else {
        for (const RowView& r : v.rows) k += r.kind == TRML_HEADING ? L'h' : L'r';
        if (bare(v)) k += v.plain ? L'p' : L'b';
    }
    return k;
}

void build_layer(const View& v, int w, int h, const std::wstring& key) {
    g_layer.w = w;
    g_layer.h = h;
    g_layer.key = key;
    g_layer.px.assign(static_cast<size_t>(w) * h, 0);
    g_layer.hits.clear();
    g_sink = &g_layer.hits;
    if (v.screen == SCREEN_HUB) veil_radial(g_layer.px.data(), w, h, v.in_level ? 80 : 120, v.in_level ? 185 : 240);
    {
        Bitmap bmp(w, h, w * 4, PixelFormat32bppPARGB, reinterpret_cast<BYTE*>(g_layer.px.data()));
        Graphics g(&bmp);
        setup_graphics(g);
        const Ctx c = make_ctx(&g, w, h);
        if (v.screen == SCREEN_HUB) hub_bg(c, v);
        else page_bg(c, v);
        g.Flush(FlushIntentionSync);
    }
    g_sink = nullptr;
}

bool png_encoder(CLSID* id) {
    UINT n = 0, size = 0;
    if (GetImageEncodersSize(&n, &size) != Ok || size == 0) return false;
    auto* info = static_cast<ImageCodecInfo*>(malloc(size));
    if (!info) return false;
    bool found = false;
    if (GetImageEncoders(n, size, info) == Ok)
        for (UINT i = 0; i < n && !found; ++i)
            if (wcscmp(info[i].MimeType, L"image/png") == 0) {
                *id = info[i].Clsid;
                found = true;
            }
    free(info);
    return found;
}

}  // namespace

void note_cuts(std::vector<std::wstring>* cuts) { g_cuts = cuts; }

bool render(const View& v, void* bits, int w, int h) {
    if (!startup() || w <= 0 || h <= 0) return false;
    const Faces& faces = v.lang == LANGS - 2 ? g_ja : v.lang == LANGS - 1 ? g_zh : g_latin;
    g_disp = faces.disp;
    g_body = faces.body;
    g_fg_hits.clear();
    g_theme = Theme(*trml_theme(v.game));
    if (v.screen == SCREEN_NONE) {
        memset(bits, 0, static_cast<size_t>(w) * h * 4);
        g_layer = Layer{};
        return true;
    }
    const std::wstring key = layer_key(v);
    if (g_layer.w != w || g_layer.h != h || g_layer.key != key) build_layer(v, w, h, key);
    memcpy(bits, g_layer.px.data(), static_cast<size_t>(w) * h * 4);
    g_sink = &g_fg_hits;
    {
        Bitmap bmp(w, h, w * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits));
        Graphics g(&bmp);
        setup_graphics(g);
        const Ctx c = make_ctx(&g, w, h);
        if (v.screen == SCREEN_HUB) hub_fg(c, v);
        else page_fg(c, v);
        g.Flush(FlushIntentionSync);
    }
    g_sink = nullptr;
    return true;
}

Hit hit_at(float x, float y) {
    for (auto it = g_fg_hits.rbegin(); it != g_fg_hits.rend(); ++it)
        if (x >= it->x0 && x < it->x1 && y >= it->y0 && y < it->y1) return it->h;
    for (auto it = g_layer.hits.rbegin(); it != g_layer.hits.rend(); ++it)
        if (x >= it->x0 && x < it->x1 && y >= it->y0 && y < it->y1) return it->h;
    return Hit{};
}

bool hit_find(int what, int index, int part, float* x, float* y) {
    for (const auto* list : {&g_fg_hits, &g_layer.hits})
        for (auto it = list->rbegin(); it != list->rend(); ++it)
            if (it->h.what == what && it->h.index == index && it->h.part == part) {
                *x = (it->x0 + it->x1) / 2;
                *y = (it->y0 + it->y1) / 2;
                return true;
            }
    return false;
}

bool render_pointer(void* bits, int size) {
    if (!startup() || size <= 0) return false;
    memset(bits, 0, static_cast<size_t>(size) * size * 4);
    Bitmap bmp(size, size, size * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits));
    Graphics g(&bmp);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    const float k = size / 26.0f;
    const PointF arrow[7] = {PointF(1.5f * k, 1.5f * k),  PointF(1.5f * k, 19.0f * k), PointF(6.0f * k, 15.0f * k),
                             PointF(9.2f * k, 22.0f * k), PointF(12.2f * k, 20.8f * k), PointF(9.0f * k, 14.0f * k),
                             PointF(14.5f * k, 14.0f * k)};
    PointF shade[7];
    for (int i = 0; i < 7; ++i) shade[i] = PointF(arrow[i].X + 1.2f * k, arrow[i].Y + 1.6f * k);
    SolidBrush dark(Color(90, 0, 0, 0));
    g.FillPolygon(&dark, shade, 7);
    SolidBrush body(Color(255, 246, 248, 236));
    g.FillPolygon(&body, arrow, 7);
    Pen edge(Color(255, 30, 34, 24), 1.3f * k);
    edge.SetLineJoin(LineJoinRound);
    g.DrawPolygon(&edge, arrow, 7);
    g.Flush(FlushIntentionSync);
    return true;
}

bool save_png(const void* bits, int w, int h, const wchar_t* path) {
    CLSID png;
    if (!startup() || !png_encoder(&png)) return false;
    Bitmap out(w, h, PixelFormat32bppARGB);
    {
        Graphics g(&out);
        LinearGradientBrush b(PointF(0, 0), PointF(static_cast<float>(w), static_cast<float>(h)), C(96, 104, 98), C(58, 50, 44));
        g.FillRectangle(&b, 0, 0, w, h);
        Bitmap ov(w, h, w * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(const_cast<void*>(bits)));
        g.DrawImage(&ov, 0, 0, w, h);
    }
    return out.Save(path, &png, nullptr) == Ok;
}

}  // namespace trml
