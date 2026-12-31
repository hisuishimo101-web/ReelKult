// The draggable 9:16 frame and the control panel shown inside FL Studio.
#pragma once
#include "recorder.h"
#include <cmath>
#include <windowsx.h>
#include <shellapi.h>

extern HINSTANCE gInst;

struct DpiScope {
    typedef HANDLE (WINAPI *Fn)(HANDLE);
    Fn fn; HANDLE old = nullptr;
    DpiScope() {
        fn = (Fn)(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetThreadDpiAwarenessContext");
        if (fn) old = fn((HANDLE)-4);
    }
    ~DpiScope() { if (fn && old) fn(old); }
};

static void registerClass(const wchar_t* name, WNDPROC proc) {
    WNDCLASSW wc{}; wc.lpfnWndProc = proc; wc.hInstance = gInst; wc.lpszClassName = name;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassW(&wc); // harmlessly fails if already registered
}

// Overlay: title bar + border are draggable; the middle is see-through and click-through.
#include <shellapi.h>
#include "theme.h"
#include "skin.h"
#include "assets.h"
static skin::Pal pal() { return { theme.bg, theme.paper, theme.accent, theme.frame }; }
class Frame {
public:
    static const int BAR = 10, B = 10, PH = 56;
    static const COLORREF KEY = RGB(255, 0, 255);
    Recorder& rec;
    HWND hwnd = nullptr;
    int innerW = 450; // 9:16, 1:1 or 16:9, see height()
    int posX = 200, posY = 60; // outer top-left

    POINT anchor{}; bool left = false, top = false;
    explicit Frame(Recorder& r) : rec(r) {
        const int v = GetPrivateProfileIntW(L"opt", L"ratio", 0, dataFile(L"share.ini").c_str());
        rec.ratio = v < 0 || v > 2 ? 0 : v;
    }
    ~Frame() { destroy(); }

    int height() const { return rec.ratio == 0 ? innerW * 16 / 9 : rec.ratio == 1 ? innerW : innerW * 9 / 16; }

    // small pop-up at the mouse; false if it was dismissed
    bool choose(HWND owner) {
        HMENU m = CreatePopupMenu(); POINT p; GetCursorPos(&p);
        const wchar_t* names[3] = { L"9:16", L"1:1", L"16:9" };
        for (int k = 0; k < 3; ++k) AppendMenuW(m, MF_STRING | (rec.ratio == k ? MF_CHECKED : 0), k + 1, names[k]);
        int id = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, p.x, p.y, 0, owner, nullptr);
        DestroyMenu(m); if (!id) return false;
        const int tall = height(), longSide = innerW > tall ? innerW : tall, old = rec.ratio;
        rec.ratio = id - 1;
        if ((old == 2) != (rec.ratio == 2)) innerW = rec.ratio == 0 ? longSide * 9 / 16 : longSide; // keep it about as big
        const wchar_t digit[2] = { (wchar_t)(L'0' + rec.ratio), 0 };
        WritePrivateProfileStringW(L"opt", L"ratio", digit, dataFile(L"share.ini").c_str());
        resize(innerW); return true;
    }

    void show() {
        DpiScope dpi;
        loadFonts();
        if (!hwnd) {
            registerClass(L"REELKULTFrame", &Frame::proc);
            // keep it reachable even if saved on a monitor that is gone
            RECT v{ posX, posY, posX + innerW, posY + BAR };
            if (!MonitorFromRect(&v, MONITOR_DEFAULTTONULL)) { posX = 200; posY = 60; }
            hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"REELKULTFrame", L"REELKULT frame",
                                   WS_POPUP, posX, posY, innerW + 2*B, height() + BAR + B + PH,
                                   nullptr, nullptr, gInst, this);
            if (!hwnd) return;
            SetLayeredWindowAttributes(hwnd, KEY, 255, LWA_COLORKEY);
        }
        SetTimer(hwnd, 2, 200, nullptr);
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        sync();
    }
    void hide() { if (hwnd) ShowWindow(hwnd, SW_HIDE); }
    void destroy() { if (hwnd) { DestroyWindow(hwnd); hwnd = nullptr; } }
    bool visible() const { return hwnd && IsWindowVisible(hwnd); }

    void resize(int newW) {
        DpiScope dpi;
        const bool wide = rec.ratio == 2;
        const int lo = wide ? 256 : 180, hi = wide ? 1920 : 1215;
        if (newW < lo) newW = lo;
        if (newW > hi) newW = hi;
        innerW = wide ? newW / 16 * 16 : newW / 9 * 9; // keeps the shape exact
        if (hwnd) SetWindowPos(hwnd, nullptr, 0, 0, innerW + 2*B, height() + BAR + B + PH,
                               SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        sync();
    }
    void sync() {
        if (hwnd) {
            RECT r; GetWindowRect(hwnd, &r); posX = r.left; posY = r.top;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        rec.x = posX + B; rec.y = posY + BAR; rec.w = innerW; rec.h = height();
    }

private:
    static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
        if (m == WM_NCCREATE)
            SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        auto* self = (Frame*)GetWindowLongPtrW(h, GWLP_USERDATA);
        if (!self) return DefWindowProcW(h, m, wp, lp);
        switch (m) {
        case WM_NCHITTEST: {
            POINT p{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) }; ScreenToClient(h, &p);
            RECT c; GetClientRect(h, &c);
            bool ex = p.x < 24 || p.x > c.right - 24, ey = p.y < 24 || p.y > c.bottom - 24;
            if (p.y > c.bottom - PH) return p.x < c.right/2 - 100 ? HTCAPTION : HTCLIENT;
            return ex && ey ? HTCLIENT : HTCAPTION;
        }
        case WM_LBUTTONDOWN: {
            RECT r; GetWindowRect(h, &r); POINT p; GetCursorPos(&p);
            self->left = p.x < (r.left + r.right) / 2; self->top = p.y < (r.top + r.bottom) / 2;
            self->anchor = POINT{ self->left ? r.right : r.left, self->top ? r.bottom - PH : r.top };
            if (GET_Y_LPARAM(lp) > r.bottom - r.top - PH) {
                int x = GET_X_LPARAM(lp), mid = (r.right - r.left) / 2;
                if (x < mid - 100 || x > mid + 100) return 0;
                if (self->rec.busy) self->rec.requestStop(); else if (x < mid) self->hide(); else self->rec.start();
                InvalidateRect(h, nullptr, FALSE); return 0;
            }
            SetCapture(h); return 0;
        }
        case WM_TIMER: InvalidateRect(h, nullptr, FALSE); return 0;
        case WM_MOUSEMOVE: if (GetCapture() == h) {
                POINT p; GetCursorPos(&p);
                self->resize(abs((int)(p.x - self->anchor.x)) - 2*B);
                int ww = self->innerW + 2*B, hh = self->height() + 2*B;
                SetWindowPos(h, nullptr, self->anchor.x - (self->left ? ww : 0), self->anchor.y - (self->top ? hh : 0), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            } return 0;
        case WM_LBUTTONUP: ReleaseCapture(); return 0;
        case WM_NCLBUTTONDBLCLK: return 0; // never maximise
        case WM_MOVE: self->sync(); return 0;
        case WM_CLOSE: self->hide(); return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
            RECT c; GetClientRect(h, &c);
            theme.load();
            skin::overlay(dc, c, B, BAR, PH, theme.thick, self->rec.busy, self->rec.count, KEY, pal());
            EndPaint(h, &ps);
            return 0;
        }
        }
        return DefWindowProcW(h, m, wp, lp);
    }
};

// The panel: a mid-90s skate-video deck, drawn entirely with GDI.
#include "clips.h"
#include "video.h"
class Panel {
public:
    static const int W = 480, H = 428, TAB = 32, PW = W * 5 / 4, PH = H * 5 / 4, SH = 640;
    void (*onHeight)(void*, int) = nullptr; void* host = nullptr; DWORD lastWheel = 0;
    static const int OFF = (SH - H) / 2; // record page sits centred
    int height() const { return SH * 5 / 4; }
    void fit() { if (onHeight) onHeight(host, height()); SetWindowPos(hwnd, nullptr, 0, 0, PW, height(), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); }
    void wheelBy(int dir) { if (tab && clips.sel == -1 && GetTickCount() - lastWheel > 60) { lastWheel = GetTickCount(); clips.scroll(clips.top - dir); tick(); } }
    Photos photos;
    int peak[2] = {}, hold[2] = {}; HWND user[2] = {}; HFONT boxFont = nullptr;
    Clips clips; int tab = 0, trick = 0; double phase = 1, mr = 0;
    Recorder& rec; Frame& frame;
    HWND hwnd = nullptr;
    Panel(Recorder& r, Frame& f) : rec(r), frame(f) {}
    ~Panel() { destroy(); }

    bool create(HWND parent) {
        loadFonts();
        registerClass(L"REELKULTPanel", &Panel::proc);
        hwnd = CreateWindowExW(0, L"REELKULTPanel", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
                               0, 0, PW, SH * 5 / 4, parent, nullptr, gInst, this);
        if (!hwnd) return false;
        for (int i = 0; i < 2; ++i) {
            wchar_t v[64]; GetPrivateProfileStringW(L"share", i ? L"instagram" : L"tiktok", L"", v, 64, dataFile(L"share.ini").c_str());
            user[i] = CreateWindowExW(0, L"EDIT", v, WS_CHILD | ES_AUTOHSCROLL | WS_BORDER, 175, (110 + i*56) * 5 / 4, 400, 34, hwnd, (HMENU)(INT_PTR)(500+i), gInst, nullptr);
            if (!boxFont) boxFont = CreateFontW(-18,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,skin::MONO);
            SendMessageW(user[i], WM_SETFONT, (WPARAM)boxFont, TRUE);
        }
        rec.countdown = GetPrivateProfileIntW(L"opt", L"countdown", 1, dataFile(L"share.ini").c_str()) != 0;
        SetTimer(hwnd, 1, 15, nullptr);
        return true;
    }
    void destroy() {
        photos.clear();
        if (hwnd) { DestroyWindow(hwnd); hwnd = nullptr; }
        if (boxFont) { DeleteObject(boxFont); boxFont = nullptr; }
        if (wall) { DeleteObject(wall); wall = nullptr; }
    }

private:
    enum { ID_REC = 101, ID_FRAME, ID_FOLDER, ID_LESS, ID_MORE, ID_STOP, ID_COUNT };
    bool wasBusy = false;
    int down = 0;
    double spin = 0, meter = 0;

    int hit(POINT p) {
        if (p.y < TAB) return p.x < W/2 ? 201 : 202;
        if (tab) {
            if (clips.sel == -2) {
                RECT a = R(14,230,220,36), b2 = R(246,230,220,36), k = R(14,374,452,40);
                return PtInRect(&a, p) ? 241 : PtInRect(&b2, p) ? 242 : PtInRect(&k, p) ? 221 : 0;
            }
            if (clips.sel < 0) {
                for (int i = 0; i < 4; ++i) {
                    if (clips.top * 2 + i >= (int)clips.names.size()) break;
                    RECT r = cell(i), t = trash(i); if (PtInRect(&r, p)) return 300 + i; if (PtInRect(&t, p)) return 230 + i;
                }
                RECT fo = R(14,84,146,34), pr = R(167,84,146,34), rb = R(320,84,146,34), bar = R(462,128,18,502);
                if (PtInRect(&fo, p)) return 222;
                if (PtInRect(&pr, p)) return 240;
                if (PtInRect(&rb, p)) return 201;
                if (PtInRect(&bar, p)) return 260;
            } else {
                const int id[10] = { 210, 212, 211, 220, 216, 217, 219, 218, 221, 250 };
                for (int i = 0; i < 10; ++i) { RECT r = sheet(i); if (PtInRect(&r, p)) return id[i]; }
            }
            return 0;
        }
        auto in = [&](int x, int y, int w, int h) { RECT r = R(x, y, w, h); return PtInRect(&r, p) != 0; };
        if (in(316,54,28,28)) return 203;
        if (in(434,54,28,28)) return 204;
        if (in(298,456,28,28)) return ID_LESS;
        if (in(434,456,28,28)) return ID_MORE;
        if (in(18,500,300,66)) return ID_REC;
        if (in(330,500,132,66)) return ID_STOP;
        if (in(18,580,140,38)) return ID_FRAME;
        if (in(170,580,140,38)) return ID_COUNT;
        if (in(322,580,140,38)) return 205;
        return 0;
    }

    static RECT R(int x, int y, int w, int h) { return RECT{ x, y, x + w, y + h }; }
    static RECT cell(int i) { return R(14 + (i % 2) * 228, 128 + (i / 2) * 254, 216, 204); }
    static RECT trash(int i) { RECT c = cell(i); return R(c.right - 58, c.bottom + 10, 58, 26); }
    void drag(int y) { clips.scroll((int)((y - 128) / 502.0 * (clips.maxTop() + 1))); tick(); }
    static RECT sheet(int i) { // preview, insta, tiktok, file, caption x2, sign in x2, cancel
        const RECT r[10] = { R(22,80,152,270), R(194,100,132,70), R(334,100,132,70), R(194,178,272,32),
            R(194,236,132,32), R(334,236,132,32), R(194,296,132,32), R(334,296,132,32), R(14,374,452,40), R(194,336,272,30) };
        return r[i];
    }
    static void box(HDC dc, int l, int t, int r, int b, COLORREF fill, int round = 0, COLORREF line = RGB(24, 16, 36), int pen = 2) {
        HBRUSH br = CreateSolidBrush(fill); HPEN pn = CreatePen(PS_SOLID, pen, line);
        HGDIOBJ ob = SelectObject(dc, br), op = SelectObject(dc, pn);
        if (round) RoundRect(dc, l, t, r, b, round, round); else Rectangle(dc, l, t, r, b);
        SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(br); DeleteObject(pn);
    }
    static void dot(HDC dc, int x, int y, int rad, COLORREF fill) {
        box(dc, x - rad, y - rad, x + rad, y + rad, fill, rad * 2);
    }
    static void line(HDC dc, int x1, int y1, int x2, int y2, COLORREF c, int pen) {
        HPEN pn = CreatePen(PS_SOLID, pen, c); HGDIOBJ op = SelectObject(dc, pn);
        MoveToEx(dc, x1, y1, nullptr); LineTo(dc, x2, y2);
        SelectObject(dc, op); DeleteObject(pn);
    }
    static void text(HDC dc, const wchar_t* s, RECT r, int size, COLORREF c, const wchar_t* face = L"Arial",
                     int weight = FW_BOLD, UINT fmt = DT_CENTER | DT_VCENTER | DT_SINGLELINE, bool italic = false) {
        const wchar_t* use = size >= 18 ? skin::FONT : skin::MONO; (void)face;
        HFONT f = CreateFontW(-size, 0, 0, 0, weight < FW_SEMIBOLD ? FW_SEMIBOLD : weight, italic, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, use);
        HGDIOBJ of = SelectObject(dc, f); SetTextColor(dc, c); SetBkMode(dc, TRANSPARENT);
        DrawTextW(dc, s, -1, &r, fmt | DT_NOPREFIX);
        SelectObject(dc, of); DeleteObject(f);
    }

    HBITMAP wall = nullptr; COLORREF wallBg = 0; // cached grain
    float trace[111] = {};
    Cover cover; float anim = 0;

    static void fill(HDC dc, int l, int t, int r, int b, COLORREF c) { skin::fill(dc, l, t, r, b, c); }
    void backdrop(HDC dc) {
        if (!wall || wallBg != theme.bg) {
            if (wall) DeleteObject(wall);
            wall = CreateCompatibleBitmap(dc, W, SH); wallBg = theme.bg;
            HDC tmp = CreateCompatibleDC(dc); HGDIOBJ o = SelectObject(tmp, wall);
            skin::grain(tmp, W, SH, theme.bg); SelectObject(tmp, o); DeleteDC(tmp);
        }
        HDC src = CreateCompatibleDC(dc); HGDIOBJ o = SelectObject(src, wall);
        BitBlt(dc, 0, 0, W, SH, src, 0, 0, SRCCOPY); SelectObject(src, o); DeleteDC(src);
    }
    void draw(HDC dc) {
        backdrop(dc);
        std::wstring st = rec.status();
        if (rec.count) st = L"As above...";
        else if (st == L"Ready") st = L"The circle is closed";
        else if (st == L"Recording") st = L"...so below";
        skin::Deck d{ theme.name, st.c_str(), frame.innerW, frame.height(), rec.delayMs.load(), rec.count.load(),
            rec.busy.load(), frame.visible(), rec.countdown.load(),
            rec.busy && !rec.count ? (unsigned)((GetTickCount64() - rec.startTick) / 1000) : 0u,
            spin, phase < 1 ? 1 - phase * 3 > 0 ? 1 - phase * 3 : 0 : 0, meter, mr, trace };
        skin::deck(dc, d, pal());
        const bool live = rec.busy && !rec.count;
        if (live) anim = (float)((GetTickCount64() - rec.startTick) % 3600000) / 1000.f;
        cover.paint(dc, 18, 104, 444, 312, anim, (float)meter, d.hit, live);
        skin::hud(dc, d, pal());
    }

    void pill(HDC dc, RECT r, const wchar_t* s, COLORREF bg = RGB(8,8,8), COLORREF fg = RGB(232,226,212), int size = 14) {
        box(dc, r.left, r.top, r.right, r.bottom, bg, 0, RGB(70,64,58), 1); text(dc, s, r, size, fg);
    }
    void showBoxes() { for (HWND e : user) if (e) ShowWindow(e, tab && clips.sel == -2 ? SW_SHOWNA : SW_HIDE); }
    void picture(HDC dc, RECT r, COLORREF glow, const std::wstring& path) {
        box(dc, r.left - 3, r.top - 3, r.right + 3, r.bottom + 3, RGB(8,8,8), 20, glow, 2);
        box(dc, r.left, r.top, r.right, r.bottom, RGB(24,22,20), 16, glow, 3);
        const Photos::Clip* clip = photos.get(path);
        if (!clip || !clip->bmp) { text(dc, clip ? L"no preview" : L"loading...", r, 13, glow); return; }
        HBITMAP bm = clip->bmp;
        BITMAP info{}; GetObjectW(bm, sizeof(info), &info); const int bh = info.bmHeight > 0 ? info.bmHeight : 480;
        int w = r.right - r.left - 10, h = r.bottom - r.top - 10, tw = h * 270 / bh, th = h;
        if (tw > w) { tw = w; th = w * bh / 270; }
        HDC src = CreateCompatibleDC(dc); HGDIOBJ o = SelectObject(src, bm);
        SetStretchBltMode(dc, HALFTONE);
        StretchBlt(dc, r.left + 5 + (w - tw) / 2, r.top + 5 + (h - th) / 2, tw, th, src, 0, 0, 270, bh, SRCCOPY);
        SelectObject(src, o); DeleteDC(src);
    }
    void drawShare(HDC dc) {
        if (clips.sel == -2) {
            backdrop(dc);
            text(dc, L"My profile", R(16,42,300,38), 28, RGB(245,245,245));
            text(dc, L"TikTok  @", R(16,110,120,28), 15, RGB(245,245,245));
            text(dc, L"Instagram  @", R(16,166,120,28), 15, RGB(245,245,245));
            pill(dc, R(14,230,220,36), L"Open my TikTok"); pill(dc, R(246,230,220,36), L"Open my Instagram");
            pill(dc, R(14,374,452,40), L"Back"); return;
        }
        const COLORREF white = RGB(245,245,245), grey = RGB(150,150,156);
        const UINT left = DT_LEFT | DT_VCENTER | DT_SINGLELINE;
        backdrop(dc);
        skin::torn(dc, 16, 76, 200, 82, theme.accent);
        const wchar_t* head = clips.sel < 0 ? L"MY CLIPS" : L"DROP IT";
        text(dc, head, R(19,47,300,34), 30, theme.accent, L"", FW_HEAVY, left);
        text(dc, head, R(16,44,300,34), 30, theme.paper, L"", FW_HEAVY, left);
        if (clips.sel < 0) {
            const COLORREF neon[4] = { theme.accent, theme.paper, theme.paper, theme.paper };
            text(dc, (std::to_wstring(clips.names.size()) + L" TAPES").c_str(), R(320,48,146,28), 14, neon[2]);
            pill(dc, R(14,84,146,34), L"OPEN FOLDER", neon[2], RGB(8,8,8));
            pill(dc, R(167,84,146,34), L"MY PROFILE", neon[1], RGB(8,8,8));
            pill(dc, R(320,84,146,34), L"\x25CF  RECORD", neon[0], RGB(8,8,8));
            if (clips.names.empty()) text(dc, L"No tapes yet - go record one", R(0,300,W,30), 18, white);
            for (int i = 0; i < 4; ++i) {
                int n = clips.top * 2 + i; if (n >= (int)clips.names.size()) break;
                RECT c = cell(i); picture(dc, c, neon[n % 4], clips.path(n));
                const Photos::Clip* info = photos.get(clips.path(n)); ULONGLONG secs = info ? info->secs : 0;
                wchar_t d[48]; swprintf(d, 48, L"  \x2022  %llu:%02llu", secs / 60, secs % 60);
                text(dc, Clips::time(clips.names[n]).c_str(), R(c.left, c.bottom + 6, 150, 22), 18, white, L"", FW_HEAVY, left);
                text(dc, (Clips::date(clips.names[n]) + d).c_str(), R(c.left, c.bottom + 28, 150, 18), 12, neon[n % 4], L"", FW_BOLD, left);
                pill(dc, trash(i), L"Delete", RGB(28,25,23), grey, 11);
            }
            if (clips.maxTop()) {
                int th = 502 / (clips.maxTop() + 1); th = th < 30 ? 30 : th;
                int ty = 128 + (502 - th) * clips.top / clips.maxTop();
                box(dc, 468, 128, 476, 630, RGB(28,25,23), 8, RGB(70,64,58), 1);
                box(dc, 468, ty, 476, ty + th, neon[0], 8, neon[0], 1);
            }
            return;
        }
        picture(dc, sheet(0), theme.accent, clips.path(clips.sel));
        text(dc, L"tap to play", R(22,352,152,18), 12, grey);
        text(dc, L"Where it goes", R(194,78,200,20), 13, grey, L"Arial", FW_NORMAL, left);
        text(dc, L"Caption", R(194,214,200,20), 13, grey, L"Arial", FW_NORMAL, left);
        text(dc, L"Sign in", R(194,274,200,20), 13, grey, L"Arial", FW_NORMAL, left);
        const wchar_t* lab[9] = { L"", L"Instagram", L"TikTok", L"Show file", L"Edit", L"Copy", L"Instagram", L"TikTok", L"Cancel" };
        for (int i = 1; i < 9; ++i) pill(dc, sheet(i), lab[i]);
        pill(dc, sheet(9), L"Post to Instagram with Zernio", RGB(240,232,212), RGB(16,16,18), 13);
    }
    static std::wstring captionFile() { return Recorder::folder() + L"\\caption.txt"; }
    void share(int id) {
        if (id >= 300) { int n = clips.top * 2 + id - 300; if (n < (int)clips.names.size()) clips.sel = n; return; }
        if (id == 222) openIt(Recorder::folder());
        if (id == 221) clips.sel = -1;
        if (id == 240) clips.sel = -2;
        if (id == 241 || id == 242) {
            wchar_t v[64] = L""; GetWindowTextW(user[id - 241], v, 64);
            if (v[0]) openIt(std::wstring(id == 241 ? L"https://www.tiktok.com/@" : L"https://www.instagram.com/") + (v[0] == '@' ? v + 1 : v));
        }
        if (id >= 230 && id < 234 && clips.top * 2 + id - 230 < (int)clips.names.size()) {
            std::wstring p = clips.path(clips.top * 2 + id - 230); p.push_back(0); // double-null list
            SHFILEOPSTRUCTW op{}; op.hwnd = hwnd; op.wFunc = FO_DELETE; op.pFrom = p.c_str(); op.fFlags = FOF_ALLOWUNDO | FOF_WANTNUKEWARNING;
            SHFileOperationW(&op); clips.load(rec.busy);
        }
        if (clips.sel >= 0) {
            std::wstring p = clips.path(clips.sel);
            if (id == 210) openIt(p);
            if (id == 250) { wchar_t pf[MAX_PATH] = L""; GetEnvironmentVariableW(L"ProgramFiles", pf, MAX_PATH);
                std::wstring a = L"-NoExit -NoProfile -ExecutionPolicy Bypass -File \"" + std::wstring(pf) + L"\\REELKULT\\zernio.ps1\" clip \"" + p + L"\"";
                ShellExecuteW(nullptr, L"open", L"powershell.exe", a.c_str(), nullptr, SW_SHOWNORMAL); }
            if (id == 211 || id == 212) { copyText(hwnd, p); openIt(id == 211 ? L"https://www.tiktok.com/upload" : L"https://www.instagram.com/"); }
            if (id == 220) ShellExecuteW(nullptr, L"open", L"explorer.exe", (L"/select,\"" + p + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
        }
        if (id == 218) openIt(L"https://www.tiktok.com/login");
        if (id == 219) openIt(L"https://www.instagram.com/accounts/login/");
        if (id == 216) { HANDLE f = CreateFileW(captionFile().c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, 0, nullptr); CloseHandle(f);
            ShellExecuteW(nullptr, L"open", L"notepad.exe", (L"\"" + captionFile() + L"\"").c_str(), nullptr, SW_SHOWNORMAL); }
        if (id == 217) {
            HANDLE f = CreateFileW(captionFile().c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
            if (f == INVALID_HANDLE_VALUE) return;
            char b[4096]; DWORD n = 0; ReadFile(f, b, sizeof(b), &n, nullptr); CloseHandle(f);
            wchar_t w[4097]; int k = MultiByteToWideChar(CP_UTF8, 0, b, n, w, 4096); copyText(hwnd, std::wstring(w, k));
        }
    }
    void tick() {
        theme.load(); showBoxes();
        double right = sqrt((double)rec.levelR.exchange(0.f)); if (right > 1) right = 1;
        mr = right > mr ? right : mr * 0.94;
        double target = sqrt((double)rec.level.exchange(0.f));
        if (target > 1) target = 1;
        if (phase >= 1 && target > .6 && target > meter + .08) phase = 0;
        if (phase < 1) phase = fmin(1.0, phase + .025);
        meter = target > meter ? target : meter * 0.94;
        if (rec.busy && !rec.count) spin += 0.07;
        for (int i = 0; i < 110; ++i) trace[i] = trace[i+1];
        trace[110] = (float)target;
        if (wasBusy != rec.busy.load()) { wasBusy = rec.busy; if (frame.hwnd) InvalidateRect(frame.hwnd, nullptr, FALSE); }
        InvalidateRect(hwnd, nullptr, FALSE);
    }

    static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
        if (m == WM_NCCREATE)
            SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW*)lp)->lpCreateParams);
        auto* s = (Panel*)GetWindowLongPtrW(h, GWLP_USERDATA);
        if (!s) return DefWindowProcW(h, m, wp, lp);
        switch (m) {
        case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
            s->down = s->hit(POINT{ GET_X_LPARAM(lp) * 4 / 5, GET_Y_LPARAM(lp) * 4 / 5 });
            if (s->down) SetCapture(h);
            if (s->down == 260) s->drag(GET_Y_LPARAM(lp) * 4 / 5);
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_LBUTTONUP: {
            int id = s->hit(POINT{ GET_X_LPARAM(lp) * 4 / 5, GET_Y_LPARAM(lp) * 4 / 5 }), was = s->down;
            s->down = 0; ReleaseCapture();
            if (id && id == was) SendMessageW(h, WM_COMMAND, id, 0);
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wp) >= 500) { if (HIWORD(wp) == EN_CHANGE) { wchar_t v[64]; GetWindowTextW((HWND)lp, v, 64);
                WritePrivateProfileStringW(L"share", LOWORD(wp) == 501 ? L"instagram" : L"tiktok", v, dataFile(L"share.ini").c_str()); } return 0; }
            if (LOWORD(wp) >= 210) { s->share(LOWORD(wp)); s->tick(); return 0; }
            switch (LOWORD(wp)) {
            case 201: s->tab = 0; break;
            case 202: s->tab = 1; s->clips.load(s->rec.busy && !s->rec.count); break;
            case 203: s->frame.resize(s->frame.innerW - 27); break;
            case 205: theme.edit(); break;
            case ID_COUNT: if (!s->rec.busy) { s->rec.countdown = !s->rec.countdown;
                WritePrivateProfileStringW(L"opt", L"countdown", s->rec.countdown ? L"1" : L"0", dataFile(L"share.ini").c_str()); } break;
            case 204: s->frame.resize(s->frame.innerW + 27); break;
            case ID_REC: if (!s->rec.busy && (s->frame.visible() || s->frame.choose(h))) { s->frame.show(); s->rec.start(); } break;
            case ID_STOP: s->rec.requestStop(); break;
            case ID_FRAME: if (s->frame.visible()) s->frame.hide(); else if (!s->rec.busy) { if (s->frame.choose(h)) s->frame.show(); } else s->frame.show(); break;
            case ID_FOLDER: ShellExecuteW(nullptr, L"open", Recorder::folder().c_str(), nullptr, nullptr, SW_SHOWNORMAL); break;
            case ID_LESS: if (s->rec.delayMs > 0) s->rec.delayMs -= 10; break;
            case ID_MORE: if (s->rec.delayMs < 500) s->rec.delayMs += 10; break;
            }
            s->tick();
            return 0;
        case WM_TIMER: if (!s->tab) s->tick(); else { theme.load(); s->showBoxes(); if (s->photos.fresh.exchange(false)) InvalidateRect(h, nullptr, FALSE); } return 0; // clips page only redraws on changes
        case WM_MOUSEWHEEL: s->wheelBy(GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : -1); return 0;
        case WM_MOUSEMOVE: if (s->down == 260) s->drag(GET_Y_LPARAM(lp) * 4 / 5); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
            HDC mem = CreateCompatibleDC(dc); HBITMAP bmp = CreateCompatibleBitmap(dc, PW, s->height());
            HGDIOBJ old = SelectObject(mem, bmp);
            SetGraphicsMode(mem, GM_ADVANCED); SetMapMode(mem, MM_ANISOTROPIC); SetWindowExtEx(mem, W, H, nullptr); SetViewportExtEx(mem, PW, PH, nullptr);
            if (s->tab) s->drawShare(mem);
            else s->draw(mem);
            SetWorldTransform(mem, nullptr); ModifyWorldTransform(mem, nullptr, MWT_IDENTITY);
            for (int i = 0; i < 2; ++i) { RECT r{ i * W/2, 0, (i+1) * W/2, TAB };
                fill(mem, r.left, 0, r.right, TAB, s->tab == i ? theme.paper : RGB(8,8,8));
                text(mem, i ? L"SHARE" : L"RECORD", r, 16, s->tab == i ? RGB(8,8,8) : theme.paper); }
            SetMapMode(mem, MM_TEXT); BitBlt(dc, 0, 0, PW, s->height(), mem, 0, 0, SRCCOPY);
            SelectObject(mem, old); DeleteObject(bmp); DeleteDC(mem);
            EndPaint(h, &ps);
            return 0;
        }
        }
        return DefWindowProcW(h, m, wp, lp);
    }
};
