#pragma once
#include <shobjidl.h>
#include <algorithm>
#include <propkey.h>
struct Clips {
    std::vector<std::wstring> names; int top = 0, sel = -1; // top = first visible row
    ULONGLONG secs[4] = {};
    std::wstring path(int i) { return Recorder::folder() + L"\\" + names[i]; }
    int maxTop() { int rows = ((int)names.size() + 1) / 2; return rows > 2 ? rows - 2 : 0; }
    void durations() {}
    void scroll(int row) { row = row < 0 ? 0 : row > maxTop() ? maxTop() : row; if (row != top) { top = row; durations(); } }
    void load(bool recording) {
        names.clear(); WIN32_FIND_DATAW f;
        HANDLE h = FindFirstFileW((Recorder::folder() + L"\\tape_*.mp4").c_str(), &f);
        if (h != INVALID_HANDLE_VALUE) { do names.push_back(f.cFileName); while (FindNextFileW(h, &f)); FindClose(h); }
        std::sort(names.rbegin(), names.rend());
        if (recording && !names.empty()) names.erase(names.begin());
        if (top > maxTop()) top = maxTop();
        sel = -1; durations();
    }
    static std::wstring date(const std::wstring& n) { // tape_YYYYMMDD_HHMMSS.mp4
        return n.size() < 20 ? n : n.substr(9,2) + L"/" + n.substr(11,2) + L"/" + n.substr(5,4);
    }
    static std::wstring time(const std::wstring& n) {
        if (n.size() < 20) return L"";
        int h = _wtoi(n.substr(14,2).c_str());
        return std::to_wstring(h % 12 ? h % 12 : 12) + L":" + n.substr(16,2) + (h < 12 ? L" AM" : L" PM");
    }
    static std::wstring stamp(const std::wstring& n) { return date(n) + L"  " + time(n); }
};
static void copyText(HWND h, const std::wstring& s) {
    if (!OpenClipboard(h)) return;
    EmptyClipboard(); size_t n = (s.size() + 1) * 2;
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, n);
    memcpy(GlobalLock(g), s.c_str(), n); GlobalUnlock(g);
    SetClipboardData(CF_UNICODETEXT, g); CloseClipboard();
}
static void openIt(const std::wstring& s) { ShellExecuteW(nullptr, L"open", s.c_str(), nullptr, nullptr, SW_SHOWNORMAL); }
