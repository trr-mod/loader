// How the games look with their old graphics: their own letters, from the pictures in the game's folder, where they stay, and the boxes
// and bars of their menus, with the colours the game has for them. The menu is drawn with this while those graphics are in use, and so is
// what a mod asks for (TrmlHost.write, .box). Pictures are premultiplied BGRA, top row first. Any thread.
#pragma once
#include <string>
#include <string_view>

#include "../common/games.h"
#include "../common/util.h"

namespace trml::classic {

// Once, as the game starts: where its DLL is loaded, and the folder with the pictures of the letters, with \ at its end.
void from(const uint8_t* dll, const Game& game, const std::wstring& folder);
bool ready();                              // they can be read. Without them there is none of this

struct Picture {
    uint32_t* px;
    int w, h;
};
struct Rect {
    int x, y, w, h;
};

// A colour for letters: 0xRRGGBB, as light and dark as they are; or their own ones, `own` parts of 100 as light.
struct Ink {
    uint32_t rgb = 0;
    int own = 0;
    static Ink of(uint32_t colour) { return colour & TRML_OWN ? Ink{0, static_cast<int>(colour & 0xFFFF)} : Ink{colour, 0}; }   // as in sdk/trml.h
};
// digit: how tall a digit is, in pixels. A letter the game does not have comes from Windows.
float width(std::wstring_view s, float digit);
// x: where it begins; line: the one the letters stand on. edge: so many pixels of shade all around, to be read on anything.
void write(const Picture& p, std::wstring_view s, float x, float line, float digit, Ink ink, int edge = 0);

// The boxes: lighter in the middle, with a frame `line` pixels wide in which the light changes from corner to corner.
enum Box { PANEL, TITLE, SELECTED };       // as TRML_PANEL...
enum Tint { OWN, MOSS, CRIMSON };          // the game's colour, or that of a page (TRML_GOLD...)
inline int line_width(int window_h) { return window_h < 810 ? 1 : (window_h + 270) / 540; }   // of a frame, in a window so high
void box(const Picture& p, const Rect& r, Box kind, Tint tint, int alpha, int line);
void frame(const Picture& p, const Rect& r, Box kind, Tint tint, int line);   // only the frame
void fill(const Picture& p, const Rect& r, uint32_t rgb, int alpha);
// A bar like Lara's: `part` of 1 of it is full.
void bar(const Picture& p, const Rect& r, float part, Tint tint, bool dim);

}  // namespace trml::classic
