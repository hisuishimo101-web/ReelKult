#pragma once
#include <map>
#include <atomic>
#include <mfobjects.h>
// One still photo per clip, decoded from the video itself (about 1 second in) and cached.
static HBITMAP grabFrame(const std::wstring& path) {
    HBITMAP out = nullptr;
    HRESULT co = CoInitialize(nullptr);
    if (SUCCEEDED(MFStartup(MF_VERSION))) {
        IMFAttributes* at = nullptr; IMFSourceReader* rd = nullptr; IMFMediaType* t = nullptr;
        MFCreateAttributes(&at, 1); at->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
        const DWORD V = (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM;
        HRESULT hr = MFCreateSourceReaderFromURL(path.c_str(), at, &rd);
        if (SUCCEEDED(hr)) { MFCreateMediaType(&t); t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
            t->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32); hr = rd->SetCurrentMediaType(V, nullptr, t); t->Release(); t = nullptr; }
        if (SUCCEEDED(hr)) hr = rd->GetCurrentMediaType(V, &t);
        if (t) { t->Release(); t = nullptr; }
        IMFSample* keep = nullptr; // last frame before 1 s, so short clips still get a photo
        for (int k = 0; SUCCEEDED(hr) && k < 40; ++k) {
            IMFSample* sm = nullptr; DWORD flags = 0; LONGLONG ts = 0;
            if (FAILED(rd->ReadSample(V, 0, nullptr, &flags, &ts, &sm))) break;
            if (sm) { if (keep) keep->Release(); keep = sm; }
            if (ts >= 10000000 || (flags & MF_SOURCE_READERF_ENDOFSTREAM)) break;
        }
        // ask for the size only after decoding: the decoder may pad the width (1080 -> 1088)
        UINT32 w = 0, h = 0;
        if (keep && SUCCEEDED(rd->GetCurrentMediaType(V, &t)) && SUCCEEDED(MFGetAttributeSize(t, MF_MT_FRAME_SIZE, &w, &h)) && w && h) {
            IMFMediaBuffer* b = nullptr; IMF2DBuffer* two = nullptr; BYTE* top = nullptr; LONG pitch = 0;
            if (SUCCEEDED(keep->GetBufferByIndex(0, &b))) {
                DWORD len = 0;
                if (SUCCEEDED(b->QueryInterface(IID_IMF2DBuffer, (void**)&two)) && SUCCEEDED(two->Lock2D(&top, &pitch))) {}
                else if (SUCCEEDED(b->Lock(&top, nullptr, &len))) {
                    pitch = (LONG)(len / h); // real bytes per row, padding included
                    if ((LONG)MFGetAttributeUINT32(t, MF_MT_DEFAULT_STRIDE, w * 4) < 0) { top += (size_t)pitch * (h - 1); pitch = -pitch; }
                }
                const UINT32 cw = w > 1080 && w < 1096 ? 1080 : w, ch = h > 1920 && h < 1936 ? 1920 : h > 1080 && h < 1096 ? 1080 : h;
                const int ph = (int)(270 * (size_t)ch / cw); // preview keeps the clip's shape
                if (top && (UINT32)(pitch < 0 ? -pitch : pitch) >= cw * 4) {
                    std::vector<BYTE> px((size_t)cw * ch * 4); // tightly packed, top row first
                    for (UINT32 y = 0; y < ch; ++y) memcpy(&px[(size_t)y * cw * 4], top + (ptrdiff_t)pitch * y, cw * 4);
                    BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = cw;
                    bi.bmiHeader.biHeight = -(LONG)ch; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
                    HDC screen = GetDC(nullptr), mem = CreateCompatibleDC(screen);
                    out = CreateCompatibleBitmap(screen, 270, ph); HGDIOBJ old = SelectObject(mem, out);
                    SetStretchBltMode(mem, HALFTONE); SetBrushOrgEx(mem, 0, 0, nullptr);
                    StretchDIBits(mem, 0, 0, 270, ph, 0, 0, cw, ch, px.data(), &bi, DIB_RGB_COLORS, SRCCOPY);
                    SelectObject(mem, old); DeleteDC(mem); ReleaseDC(nullptr, screen);
                }
                if (two) { if (top) two->Unlock2D(); two->Release(); } else if (top) b->Unlock();
                b->Release();
            }
        }
        if (keep) keep->Release();
        if (t) t->Release();
        if (rd) rd->Release();
        at->Release(); MFShutdown();
    }
    if (SUCCEEDED(co)) CoUninitialize();
    return out;
}
struct Photos {
    struct Clip { HBITMAP bmp = nullptr; ULONGLONG secs = 0; };
    std::map<std::wstring, Clip> cache; // touched by the worker only while "working" is true
    std::map<std::wstring, bool> done;  // touched by the UI thread only
    HANDLE th = nullptr; std::atomic<bool> working{false}, fresh{false};
    std::wstring job; Clip result;
    static DWORD WINAPI run(LPVOID p) {
        auto* me = (Photos*)p; me->result = Clip();
        me->result.bmp = grabFrame(me->job);
        HRESULT co = CoInitialize(nullptr); IShellItem2* it = nullptr; ULONGLONG d = 0;
        if (SUCCEEDED(SHCreateItemFromParsingName(me->job.c_str(), nullptr, IID_IShellItem2, (void**)&it))) {
            if (SUCCEEDED(it->GetUInt64(PKEY_Media_Duration, &d))) me->result.secs = d / 10000000;
            it->Release();
        }
        if (SUCCEEDED(co)) CoUninitialize();
        me->fresh = true; me->working = false; return 0;
    }
    void collect() { // UI thread: take the finished job
        if (!th || working) return;
        WaitForSingleObject(th, INFINITE); CloseHandle(th); th = nullptr;
        cache[job] = result; done[job] = true;
    }
    const Clip* get(const std::wstring& path) { // never blocks; nullptr = still loading
        collect();
        if (done.count(path)) return &cache[path];
        if (!th) { job = path; working = true; th = CreateThread(nullptr, 0, &Photos::run, this, 0, nullptr); }
        return nullptr;
    }
    void clear() {
        if (th) { WaitForSingleObject(th, INFINITE); CloseHandle(th); th = nullptr; if (result.bmp) DeleteObject(result.bmp); }
        for (auto& kv : cache) if (kv.second.bmp) DeleteObject(kv.second.bmp);
        cache.clear(); done.clear(); working = false;
    }
};
