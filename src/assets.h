// Fonts and artwork packed inside the plugin file.
#pragma once
#include <windows.h>
#include <vector>
#include <cstring>
#include "art.h"
extern HINSTANCE gInst;
static const void* blob(int id, DWORD& size) {
    HRSRC r = FindResourceW(gInst, MAKEINTRESOURCEW(id), RT_RCDATA); if (!r) { size = 0; return nullptr; }
    size = SizeofResource(gInst, r); return LockResource(LoadResource(gInst, r));
}
static void loadFonts() {
    static bool done = false; if (done) return; done = true;
    for (int id : { 102, 103 }) { DWORD n, count; const void* p = blob(id, n); if (p) AddFontMemResourceEx((void*)p, n, nullptr, &count); }
}
struct Cover {
    std::vector<uint32_t> out;
    void paint(HDC dc, int x, int y, int w, int h, float t, float level, float hit, bool live) {
        DWORD n; const uint8_t* p = (const uint8_t*)blob(101, n); if (!p || n < 8) return;
        int32_t sw, sh; memcpy(&sw, p, 4); memcpy(&sh, p + 4, 4);
        const int dw = w * 5 / 4, dh = h * 5 / 4; out.resize((size_t)dw * dh);
        art::render(p + 8, sw, sh, out.data(), dw, dh, t, level, hit, live);
        BITMAPINFO bi{}; bi.bmiHeader = { sizeof(BITMAPINFOHEADER), dw, -dh, 1, 32 };
        StretchDIBits(dc, x, y, w, h, 0, 0, dw, dh, out.data(), &bi, DIB_RGB_COLORS, SRCCOPY);
    }
};
