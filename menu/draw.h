// Paints the menu: with GDI+, or, for a View that is `classic`, as the games' own menus were (core/classic.h). Reads nothing but the View.
#pragma once
#include "menu.h"

namespace trml {

// The whole overlay for v into a w x h top-down buffer of premultiplied BGRA (UpdateLayeredWindow's format). False when
// GDI+ is not there.
bool render(const View& v, void* bits, int w, int h);
Hit hit_at(float x, float y);                                       // what the last render() put there (its pixels)
bool hit_find(int what, int index, int part, float* x, float* y);   // the middle of such a place (the tests)
bool render_pointer(void* bits, int size, bool classic = false);    // the mouse pointer, its tip at 1, 1

// For the tests: the buffer over a grey picture, saved as PNG.
bool save_png(const void* bits, int w, int h, const wchar_t* path);

// For the tests: from now on, what does not fit where it is drawn is noted there. Null: no more.
void note_cuts(std::vector<std::wstring>* cuts);

}  // namespace trml
