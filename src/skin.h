// REELKULT look: plain GDI drawing only. Black stock, bone paper, one blood red.
#pragma once
#include <windows.h>
#include <cmath>
namespace skin {
static const wchar_t* const FONT = L"Reelkult Ink";
static const wchar_t* const MONO = L"Anonymous Pro";
struct Pal { COLORREF bg, paper, accent, frame; };
struct Deck { const wchar_t* name; const wchar_t* status; int w, h, delay, count; bool busy, frameOn, countdown;
    unsigned secs; double spin, hit, l, r; const float* trace; };
static const COLORREF DIM = RGB(122,116,106), LINE = RGB(52,48,44), PIT = RGB(8,8,8);
static RECT R(int x, int y, int w, int h) { return RECT{ x, y, x + w, y + h }; }
static void fill(HDC dc, int l, int t, int r, int b, COLORREF c) { RECT q{l,t,r,b}; HBRUSH br = CreateSolidBrush(c); FillRect(dc, &q, br); DeleteObject(br); }
static void shape(HDC dc, RECT r, COLORREF f, COLORREF ln, bool oval) {
    HBRUSH br = CreateSolidBrush(f); HPEN p = CreatePen(PS_SOLID, 1, ln); HGDIOBJ a = SelectObject(dc, br), b = SelectObject(dc, p);
    if (oval) Ellipse(dc, r.left, r.top, r.right, r.bottom); else Rectangle(dc, r.left, r.top, r.right, r.bottom);
    SelectObject(dc, a); SelectObject(dc, b); DeleteObject(br); DeleteObject(p);
}
static void disc(HDC dc, int x, int y, int n, COLORREF f, COLORREF ln) { shape(dc, RECT{x-n,y-n,x+n,y+n}, f, ln, true); }
static void stroke(HDC dc, int x1, int y1, int x2, int y2, COLORREF c, int w) {
    HPEN p = CreatePen(PS_SOLID, w, c); HGDIOBJ o = SelectObject(dc, p); MoveToEx(dc, x1, y1, nullptr); LineTo(dc, x2, y2); SelectObject(dc, o); DeleteObject(p);
}
static void text(HDC dc, const wchar_t* s, RECT r, int size, COLORREF c, const wchar_t* face = FONT, UINT fmt = DT_CENTER) {
    HFONT f = CreateFontW(-size,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,face);
    HGDIOBJ o = SelectObject(dc, f); SetTextColor(dc, c); SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, s, -1, &r, fmt | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS); SelectObject(dc, o); DeleteObject(f);
}
// ripped-paper block: ragged top and bottom edges, always the same tear
static void torn(HDC dc, int l, int t, int r, int b, COLORREF c) {
    fill(dc, l, t + 3, r, b - 3, c);
    unsigned s = l * 31 + t;
    for (int x = l; x < r; x += 4) { s = s * 1103515245u + 12345u; int e = x + 4 < r ? x + 4 : r;
        fill(dc, x, t + (s >> 9) % 4, e, t + 3, c); fill(dc, x, b - 3, e, b - (s >> 17) % 4, c); }
}
static void grain(HDC dc, int w, int h, COLORREF bg) {
    fill(dc, 0, 0, w, h, bg);
    auto shade = [bg](int d) { auto k = [d](int v) { v += d; return v < 0 ? 0 : v > 255 ? 255 : v; }; return RGB(k(GetRValue(bg)), k(GetGValue(bg)), k(GetBValue(bg))); };
    unsigned s = 77;
    auto rnd = [&s](int n) { s = s * 1103515245u + 12345u; return (int)((s >> 8) % n); };
    for (int i = 0; i < 2600; ++i) { int x = rnd(w), y = rnd(h); fill(dc, x, y, x + 1 + rnd(2), y + 1, shade(rnd(4) ? 11 : 24)); }
    for (int i = 0; i < 14; ++i) { int x = rnd(w), y = rnd(h); stroke(dc, x, y, x + rnd(5) - 2, y + 20 + rnd(90), shade(15), 1); }
}
static void key(HDC dc, RECT r, const wchar_t* s, int size, COLORREF f, COLORREF fg, bool down) {
    fill(dc, r.left, r.top + 4, r.right, r.bottom + 4, PIT);
    int d = down ? 3 : 0;
    shape(dc, RECT{r.left, r.top + d, r.right, r.bottom + d}, f, f == PIT ? LINE : f, false);
    text(dc, s, RECT{r.left, r.top + d, r.right, r.bottom + d}, size, fg);
}
static void deck(HDC dc, const Deck& d, const Pal& p) {
    wchar_t b[64];
    int j = (int)(d.hit * 7);
    text(dc, d.name, R(20 + j, 40, 300, 58), 50, p.accent, FONT, DT_LEFT);
    text(dc, d.name, R(17 - j/2, 38, 300, 58), 50, p.paper, FONT, DT_LEFT);
    stroke(dc, 14, 80, 250, 62, p.bg, 1); stroke(dc, 40, 58, 190, 74, p.bg, 1); // scratches
    key(dc, R(316,54,28,28), L"-", 20, PIT, p.paper, false); key(dc, R(434,54,28,28), L"+", 20, PIT, p.paper, false);
    swprintf(b, 64, L"%d x %d", d.w, d.h); text(dc, b, R(344,54,90,28), 13, DIM, MONO);
    shape(dc, R(16,102,448,316), PIT, p.paper, false); // art mount
    const double lv[2] = { d.l, d.r };
    for (int c = 0; c < 2; ++c) {
        int n = (int)((40 * log10(lv[c] + 1e-6) + 48) / 48 * 36 + .5);
        text(dc, c ? L"R" : L"L", R(18,424 + c*13,14,10), 11, DIM, MONO);
        for (int i = 0; i < 36; ++i) fill(dc, 36 + i*12, 425 + c*13, 46 + i*12, 433 + c*13, i < n ? (i < 31 ? p.paper : p.accent) : LINE);
    }
    torn(dc, 18, 452, 290, 488, p.paper);
    text(dc, d.status, R(28,454,254,32), 17, PIT, FONT, DT_LEFT);
    key(dc, R(298,456,28,28), L"-", 20, PIT, p.paper, false); key(dc, R(434,456,28,28), L"+", 20, PIT, p.paper, false);
    swprintf(b, 64, L"sync %d ms", d.delay); text(dc, b, R(326,456,108,28), 13, DIM, MONO);
    key(dc, R(18,500,300,66), d.busy ? L"ROLLING" : L"RECORD", 40, p.accent, PIT, d.busy);
    key(dc, R(330,500,132,66), L"STOP", 30, p.paper, PIT, false);
    key(dc, R(18,580,140,38), d.frameOn ? L"FRAME ON" : L"FRAME OFF", 17, PIT, d.frameOn ? p.accent : p.paper, d.frameOn);
    key(dc, R(170,580,140,38), d.countdown ? L"3-2-1 ON" : L"3-2-1 OFF", 17, PIT, d.countdown ? p.accent : p.paper, d.countdown);
    key(dc, R(322,580,140,38), L"EDIT LOOK", 17, PIT, p.paper, false);
}
// drawn on top of the art
static void hud(HDC dc, const Deck& d, const Pal& p) {
    wchar_t b[64];
    if (d.count) { fill(dc, 180, 200, 300, 330, PIT); swprintf(b, 64, L"%d", d.count); text(dc, b, R(180,200,120,130), 110, p.accent); return; }
    fill(dc, 26, 112, 150, 140, PIT);
    bool on = d.busy && d.secs % 2 == 0;
    disc(dc, 40, 126, 5, on ? p.accent : LINE, on ? p.accent : LINE);
    swprintf(b, 64, d.busy ? L"REC %02u:%02u" : L"STANDBY", d.secs / 60, d.secs % 60);
    text(dc, b, R(52,112,96,28), 15, p.paper, MONO, DT_LEFT);
    if (d.busy) for (int i = 0; i < 111; ++i) { int a = (int)(d.trace[i] * 18) + 1; fill(dc, 19 + i*4, 415 - a, 22 + i*4, 415, p.accent); }
}
// overlay: corner brackets live outside the captured area
static void overlay(HDC dc, RECT c, int B, int BAR, int PH, int T, bool busy, int count, COLORREF key_, const Pal& p) {
    COLORREF col = busy ? p.accent : p.frame;
    fill(dc, c.left, c.top, c.right, c.bottom, key_);
    int l = B - T, t = BAR - T, r = c.right - B + T, bb = c.bottom - PH - B + T;
    fill(dc, l, t, r, BAR, col); fill(dc, l, bb - T, r, bb, col); fill(dc, l, t, B, bb, col); fill(dc, r - T, t, r, bb, col);
    for (int i = 0; i < 4; ++i) { bool rt = i & 1, bt = (i & 2) != 0; int x = rt ? c.right : 0, y = bt ? c.bottom - PH : 0, sx = rt ? -1 : 1, sy = bt ? -1 : 1;
        fill(dc, rt ? x - 34 : x, bt ? y - B : y, rt ? x : x + 34, bt ? y : y + B, col);
        fill(dc, x + (sx > 0 ? 0 : -B), y + (sy > 0 ? 0 : -34), x + (sx > 0 ? B : 0), y + (sy > 0 ? 34 : 0), col); }
    int mid = c.right / 2, y = c.bottom - 46; wchar_t n[8]; swprintf(n, 8, L"%d", count);
    fill(dc, mid - 130, y, mid + 100, y + 44, PIT);
    fill(dc, mid - 6, y + 4, mid + 96, y + 40, busy ? p.paper : p.accent);
    text(dc, L"\x2261", R(mid-126,y,26,44), 20, DIM, MONO);
    text(dc, count ? n : busy ? L"REC" : L"CLOSE", R(mid-100,y,94,44), 18, count || busy ? p.accent : p.paper);
    text(dc, busy ? L"STOP" : L"RECORD", R(mid-6,y,102,44), 20, busy ? PIT : p.paper);
}
}
