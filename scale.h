#pragma once
#include <windows.h>
#include <cstdint>
// Grabs the screen 1:1, then does our own bilinear resize: much faster than GDI's HALFTONE stretch.
struct Grabber {
    HDC dc = nullptr; HBITMAP bmp = nullptr; uint32_t* px = nullptr; int w = 0, h = 0;
    ~Grabber() { if (dc) DeleteDC(dc); if (bmp) DeleteObject(bmp); }
    static uint32_t mix(uint32_t a, uint32_t b, uint32_t t) { // t = 0..256
        uint32_t rb = ((a & 0xFF00FF) * (256 - t) + (b & 0xFF00FF) * t) >> 8;
        uint32_t g = ((a & 0x00FF00) * (256 - t) + (b & 0x00FF00) * t) >> 8;
        return (rb & 0xFF00FF) | (g & 0x00FF00);
    }
    void grab(HDC screen, int x, int y, int cw, int ch, uint32_t* out, int ow, int oh) {
        if (cw < 2 || ch < 2) return;
        if (cw != w || ch != h) {
            if (!dc) dc = CreateCompatibleDC(screen);
            BITMAPINFO bi{}; bi.bmiHeader = { sizeof(BITMAPINFOHEADER), cw, ch, 1, 32 };
            HBITMAP nb = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, (void**)&px, nullptr, 0);
            if (!nb) return;
            SelectObject(dc, nb); if (bmp) DeleteObject(bmp); bmp = nb; w = cw; h = ch;
        }
        BitBlt(dc, 0, 0, w, h, screen, x, y, SRCCOPY); GdiFlush();
        const uint32_t sx = ((uint32_t)(w - 1) << 16) / ow, sy = ((uint32_t)(h - 1) << 16) / oh;
        // when enlarging, blend over a narrower strip so text and knob edges stay crisp
        int gain = (int)((long long)ow * 256 / w); gain = gain < 256 ? 256 : gain > 512 ? 512 : gain;
        auto crisp = [gain](uint32_t t) { int c = (((int)t - 128) * gain >> 8) + 128; return (uint32_t)(c < 0 ? 0 : c > 256 ? 256 : c); };
        for (int j = 0; j < oh; ++j) {
            uint32_t v = j * sy, ty = crisp((v >> 8) & 255);
            const uint32_t* a = px + (size_t)(v >> 16) * w; const uint32_t* b = a + w; uint32_t* d = out + (size_t)j * ow;
            for (int i = 0, u = 0; i < ow; ++i, u += sx) {
                int k = u >> 16; uint32_t tx = crisp((u >> 8) & 255);
                d[i] = mix(mix(a[k], a[k+1], tx), mix(b[k], b[k+1], tx), ty);
            }
        }
    }
};
