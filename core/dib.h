// A picture that Windows can show in a window and the code can write in: 32-bit BGRA, the top row first.
#pragma once
#include <windows.h>

#include <cstdint>

namespace trml {

inline HBITMAP make_dib(int w, int h, uint32_t** pixels) {   // null: it could not be made
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    return CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, reinterpret_cast<void**>(pixels), nullptr, 0);
}

}  // namespace trml
