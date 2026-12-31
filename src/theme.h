#pragma once
#include "recorder.h"
// carries settings over from the old Record Boy folder the first time
static std::wstring dataFile(const wchar_t* n) {
    wchar_t a[MAX_PATH] = L"."; GetEnvironmentVariableW(L"APPDATA", a, MAX_PATH);
    std::wstring d = std::wstring(a) + L"\\REELKULT";
    MoveFileW((std::wstring(a) + L"\\Record Boy").c_str(), d.c_str());
    CreateDirectoryW(d.c_str(), nullptr); return d + L"\\" + n;
}
struct Theme {
    wchar_t name[40] = L"REELKULT"; int thick = 2; ULONGLONG seen = 1;
    COLORREF bg = RGB(11,9,15), paper = RGB(186,178,196), accent = RGB(134,86,142), frame = RGB(186,178,196);
    void load() {
        std::wstring f = dataFile(L"reelkult.ini"); WIN32_FILE_ATTRIBUTE_DATA a{};
        GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &a);
        ULONGLONG t = ((ULONGLONG)a.ftLastWriteTime.dwHighDateTime << 32) | a.ftLastWriteTime.dwLowDateTime;
        if (t == seen) return; seen = t;
        auto col = [&](const wchar_t* k, COLORREF d) { wchar_t v[16]; GetPrivateProfileStringW(L"look", k, L"", v, 16, f.c_str());
            unsigned long x = wcstoul(v[0] == '#' ? v + 1 : v, nullptr, 16); return v[0] ? RGB(x >> 16, (x >> 8) & 255, x & 255) : d; };
        GetPrivateProfileStringW(L"look", L"name", L"REELKULT", name, 40, f.c_str());
        thick = GetPrivateProfileIntW(L"look", L"frame_line", 2, f.c_str()); thick = thick < 1 ? 1 : thick > 8 ? 8 : thick;
        bg = col(L"background", RGB(11,9,15)); paper = col(L"paper", RGB(186,178,196));
        accent = col(L"accent", RGB(134,86,142)); frame = col(L"frame_color", paper);
    }
    void edit() {
        std::wstring f = dataFile(L"reelkult.ini");
        HANDLE h = CreateFileW(f.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
        if (h != INVALID_HANDLE_VALUE) { DWORD n; const char* s = "; Edit, then press Ctrl+S.\r\n[look]\r\nname=REELKULT\r\nbackground=#0B090F\r\npaper=#BAB2C4\r\naccent=#86568E\r\nframe_color=#BAB2C4\r\nframe_line=2\r\n";
            WriteFile(h, s, (DWORD)strlen(s), &n, nullptr); CloseHandle(h); }
        ShellExecuteW(nullptr, L"open", L"notepad.exe", (L"\"" + f + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
    }
};
static Theme theme;
