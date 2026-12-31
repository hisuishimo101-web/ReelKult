// Screen + DAW-audio recorder using only built-in Windows APIs (GDI + Media Foundation).
#pragma once
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <shlobj.h>
#include <knownfolders.h>
#include <atomic>
#include <string>
#include <vector>
#include <mmsystem.h>
#include "scale.h"
#include <cstdint>

// Single-producer (audio thread) / single-consumer (record thread) stereo ring buffer.
struct Ring {
    static const uint32_t N = 1u << 20; // frames
    std::vector<float> d = std::vector<float>(N * 2);
    std::atomic<uint32_t> w{0}, r{0};
    void push(const float* L, const float* R, int n) {
        uint32_t wp = w.load(std::memory_order_relaxed), rp = r.load(std::memory_order_acquire);
        for (int i = 0; i < n && wp - rp < N; ++i, ++wp) {
            d[(wp & (N - 1)) * 2]     = L ? L[i] : 0.f;
            d[(wp & (N - 1)) * 2 + 1] = R ? R[i] : 0.f;
        }
        w.store(wp, std::memory_order_release);
    }
    void drain(std::vector<float>& out) {
        uint32_t rp = r.load(std::memory_order_relaxed), wp = w.load(std::memory_order_acquire);
        for (; rp != wp; ++rp) { out.push_back(d[(rp & (N-1))*2]); out.push_back(d[(rp & (N-1))*2+1]); }
        r.store(rp, std::memory_order_release);
    }
    void clear() { r.store(w.load()); }
};

class Recorder {
public:
    static const int FPS = 60;
    int outW = 1080, outH = 1920;      // fixed for each take
    std::atomic<int> ratio{0};         // 0 = 9:16, 1 = 1:1, 2 = 16:9
    Ring ring;
    std::atomic<bool> active{false};   // audio thread pushes while true
    std::atomic<bool> busy{false};     // record thread alive
    std::atomic<double> sampleRate{48000.0};
    std::atomic<int> delayMs{40};
    std::atomic<bool> countdown{true};
    std::atomic<int> count{0};   // 3, 2, 1 before the tape rolls
    std::atomic<float> level{0.f}, levelR{0.f};   // peak since the UI last looked
    // capture rectangle in physical screen pixels (updated live, so the frame can be moved)
    std::atomic<int> x{0}, y{0}, w{540}, h{960};
    std::atomic<ULONGLONG> startTick{0};

    ~Recorder() { stop(); }

    std::wstring status() { lock(); auto s = msg; unlock(); return s; }

    void start() {
        if (busy) return;
        join();
        outW = ratio == 2 ? 1920 : 1080; outH = ratio == 0 ? 1920 : 1080;
        stopFlag = false; startTick = GetTickCount64(); count = countdown ? 3 : 0; busy = true;
        setStatus(L"Starting...");
        thread = CreateThread(nullptr, 0, &Recorder::entry, this, 0, nullptr);
        if (!thread) { busy = false; setStatus(L"Could not start recording thread"); }
    }
    void requestStop() { stopFlag = true; }
    void stop() { requestStop(); join(); }

    static std::wstring folder() {
        PWSTR p = nullptr; std::wstring s = L".";
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Videos, 0, nullptr, &p))) s = p;
        if (p) CoTaskMemFree(p);
        std::wstring old = s + L"\\Record Boy"; s += L"\\REELKULT";
        MoveFileW(old.c_str(), s.c_str()); // keep existing clips
        CreateDirectoryW(s.c_str(), nullptr);
        return s;
    }

private:
    HANDLE thread = nullptr;
    std::atomic<bool> stopFlag{false};
    std::atomic_flag lk = ATOMIC_FLAG_INIT;
    std::wstring msg = L"Ready";
    void lock() { while (lk.test_and_set()) Sleep(0); }
    void unlock() { lk.clear(); }
    void setStatus(const std::wstring& s) { lock(); msg = s; unlock(); }
    void join() { if (thread) { WaitForSingleObject(thread, INFINITE); CloseHandle(thread); thread = nullptr; } }

    static DWORD WINAPI entry(LPVOID p) {
        auto* self = static_cast<Recorder*>(p);
        self->run();
        self->active = false; self->busy = false;
        return 0;
    }

    static HRESULT sample(IMFSinkWriter* sw, DWORD stream, const void* data, DWORD bytes, LONGLONG t, LONGLONG dur) {
        IMFMediaBuffer* b = nullptr; IMFSample* s = nullptr; BYTE* dst = nullptr;
        HRESULT hr = MFCreateMemoryBuffer(bytes, &b);
        if (SUCCEEDED(hr)) hr = b->Lock(&dst, nullptr, nullptr);
        if (SUCCEEDED(hr)) { memcpy(dst, data, bytes); b->Unlock(); hr = b->SetCurrentLength(bytes); }
        if (SUCCEEDED(hr)) hr = MFCreateSample(&s);
        if (SUCCEEDED(hr)) hr = s->AddBuffer(b);
        if (SUCCEEDED(hr)) { s->SetSampleTime(t); s->SetSampleDuration(dur); hr = sw->WriteSample(stream, s); }
        if (s) s->Release();
        if (b) b->Release();
        return hr;
    }

    static HRESULT setup(IMFSinkWriter* sw, DWORD& vs, DWORD& as, UINT32 rate, int outW, int outH) {
        IMFMediaType *vo=nullptr,*vi=nullptr,*ao=nullptr,*ai=nullptr;
        MFCreateMediaType(&vo); MFCreateMediaType(&vi); MFCreateMediaType(&ao); MFCreateMediaType(&ai);
        auto video = [outW, outH](IMFMediaType* t, const GUID& sub) {
            t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video); t->SetGUID(MF_MT_SUBTYPE, sub);
            t->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
            MFSetAttributeSize(t, MF_MT_FRAME_SIZE, outW, outH);
            MFSetAttributeRatio(t, MF_MT_FRAME_RATE, FPS, 1);
            MFSetAttributeRatio(t, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        };
        auto audio = [rate](IMFMediaType* t, const GUID& sub) {
            t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio); t->SetGUID(MF_MT_SUBTYPE, sub);
            t->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
            t->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, rate);
            t->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
        };
        video(vo, MFVideoFormat_H264); vo->SetUINT32(MF_MT_AVG_BITRATE, 20000000);
        vo->SetUINT32(MF_MT_MPEG2_PROFILE, 100);  // H.264 High profile
        video(vi, MFVideoFormat_RGB32); vi->SetUINT32(MF_MT_DEFAULT_STRIDE, (UINT32)(-outW * 4)); // bottom-up DIB
        audio(ao, MFAudioFormat_AAC); ao->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000);
        audio(ai, MFAudioFormat_PCM);
        ai->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
        ai->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, rate * 4);
        HRESULT hr = sw->AddStream(vo, &vs);
        if (SUCCEEDED(hr)) hr = sw->SetInputMediaType(vs, vi, nullptr);
        if (SUCCEEDED(hr)) hr = sw->AddStream(ao, &as);
        if (SUCCEEDED(hr)) hr = sw->SetInputMediaType(as, ai, nullptr);
        if (SUCCEEDED(hr)) hr = sw->BeginWriting();
        vo->Release(); vi->Release(); ao->Release(); ai->Release();
        return hr;
    }

    void fail(const wchar_t* what, HRESULT hr) {
        wchar_t b[200]; swprintf(b, 200, L"%ls (error 0x%08lX)", what, (unsigned long)hr); setStatus(b);
    }

    void run() {
        for (int s = countdown ? 3 : 0; s > 0; --s) {
            count = s;
            for (int i = 0; i < 100; ++i) { if (stopFlag) { count = 0; setStatus(L"Ready"); return; } Sleep(10); }
        }
        count = 0; startTick = GetTickCount64();
        typedef HANDLE (WINAPI *SetCtx)(HANDLE);
        auto setCtx = (SetCtx)(void*)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetThreadDpiAwarenessContext");
        if (setCtx) setCtx((HANDLE)-4); // per-monitor v2: capture real pixels
        HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        HRESULT hr = MFStartup(MF_VERSION);
        if (FAILED(hr)) { fail(L"Media Foundation unavailable", hr); if (SUCCEEDED(co)) CoUninitialize(); return; }

        SYSTEMTIME st; GetLocalTime(&st);
        wchar_t name[80];
        swprintf(name, 80, L"tape_%04d%02d%02d_%02d%02d%02d.mp4", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        std::wstring path = folder() + L"\\" + name;

        const double inRate = sampleRate.load();
        const UINT32 rate = (inRate == 44100.0) ? 44100 : 48000; // AAC encoder limits
        IMFSinkWriter* sw = nullptr; IMFAttributes* attr = nullptr;
        MFCreateAttributes(&attr, 2);
        attr->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
        attr->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, TRUE);
        DWORD vs = 0, as = 0;
        hr = MFCreateSinkWriterFromURL(path.c_str(), nullptr, attr, &sw);
        if (SUCCEEDED(hr)) hr = setup(sw, vs, as, rate, outW, outH);
        attr->Release();

        if (FAILED(hr)) fail(L"Could not create video file", hr);
        else capture(sw, vs, as, inRate, rate, path);

        if (sw) sw->Release();
        if (FAILED(hr)) DeleteFileW(path.c_str());
        MFShutdown();
        if (SUCCEEDED(co)) CoUninitialize();
    }

    void capture(IMFSinkWriter* sw, DWORD vs, DWORD as, double inRate, UINT32 rate, const std::wstring& path) {
        HDC screen = GetDC(nullptr), mem = CreateCompatibleDC(screen);
        BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = outW; bi.bmiHeader.biHeight = outH;
        bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
        void* bits = nullptr;
        HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        HGDIOBJ old = SelectObject(mem, bmp);
        SetStretchBltMode(mem, HALFTONE); SetBrushOrgEx(mem, 0, 0, nullptr);

        Grabber grabber; timeBeginPeriod(1); // precise short sleeps
        ring.clear(); active = true;
        startTick = GetTickCount64();
        LARGE_INTEGER f, t0, t; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0);
        setStatus(L"Recording");

        std::vector<float> in; std::vector<int16_t> pcm;
        long long audioFrames = 0; double pos = 0.0; const double step = inRate / rate;
        HANDLE wav = CreateFileW((path.substr(0, path.size() - 3) + L"wav").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        DWORD put = 0, total = 0; int loud = 0;
        auto header = [&]() { uint32_t h[11] = { 0x46464952, total + 36, 0x45564157, 0x20746d66, 16, 0x00020001, rate, rate * 4, 0x00100004, 0x61746164, total };
            SetFilePointer(wav, 0, nullptr, FILE_BEGIN); WriteFile(wav, h, 44, &put, nullptr); };
        header();
        auto emit = [&]() -> HRESULT {
            if (pcm.empty()) return S_OK;
            WriteFile(wav, pcm.data(), (DWORD)(pcm.size() * 2), &put, nullptr); total += put;
            for (int16_t v : pcm) if (v > loud || -v > loud) loud = v < 0 ? -v : v;
            long long n = (long long)pcm.size() / 2;
            HRESULT r = sample(sw, as, pcm.data(), (DWORD)(pcm.size() * 2),
                               audioFrames * 10000000LL / rate, n * 10000000LL / rate);
            audioFrames += n; pcm.clear(); return r;
        };
        // The screen lags the plugin's input by the output buffer, so pad the audio start.
        pcm.assign((size_t)(rate * delayMs.load() / 1000) * 2, 0);

        HRESULT hr = S_OK; long long lastV = -1;
        const LONGLONG frameDur = 10000000LL / FPS;
        while (!stopFlag && SUCCEEDED(hr)) {
            QueryPerformanceCounter(&t);
            LONGLONG now = (LONGLONG)((double)(t.QuadPart - t0.QuadPart) * 1e7 / f.QuadPart);

            // audio: drain, resample if needed, convert to 16-bit
            ring.drain(in);
            size_t frames = in.size() / 2;
            while (pos + 1 < frames) {
                size_t i = (size_t)pos; float a = (float)(pos - i);
                for (int c = 0; c < 2; ++c) {
                    float v = in[i*2+c] * (1 - a) + in[(i+1)*2+c] * a;
                    v = v > 1 ? 1 : (v < -1 ? -1 : v);
                    pcm.push_back((int16_t)(v * 32767));
                }
                pos += step;
            }
            size_t used = (size_t)pos; if (used > frames) used = frames;
            in.erase(in.begin(), in.begin() + used * 2); pos -= used;
            // if FL stops feeding us, pad with silence so sound and picture stay aligned
            long long have = audioFrames + (long long)pcm.size() / 2, want = now * rate / 10000000LL;
            if (want - have > rate / 2) pcm.resize(pcm.size() + (size_t)(want - have - rate / 4) * 2, 0);
            hr = emit();

            // video
            long long frame = now / frameDur;
            MF_SINK_WRITER_STATISTICS stats{}; stats.cb = sizeof(stats); // skip a frame rather than pile up in memory
            bool behind = SUCCEEDED(sw->GetStatistics(vs, &stats)) && stats.qwNumSamplesReceived > stats.qwNumSamplesEncoded + 12;
            if (SUCCEEDED(hr) && frame > lastV && !behind) {
                int cx = x, cy = y, cw = w, ch = h;
                grabber.grab(screen, cx, cy, cw, ch, (uint32_t*)bits, outW, outH);
                CURSORINFO ci{}; ci.cbSize = sizeof(ci);
                if (GetCursorInfo(&ci) && (ci.flags & CURSOR_SHOWING)) {
                    ICONINFO ii{};
                    if (GetIconInfo(ci.hCursor, &ii)) {
                        double sx = (double)outW / cw, sy = (double)outH / ch;
                        DrawIconEx(mem, (int)((ci.ptScreenPos.x - (int)ii.xHotspot - cx) * sx),
                                        (int)((ci.ptScreenPos.y - (int)ii.yHotspot - cy) * sy),
                                   ci.hCursor, (int)(GetSystemMetrics(SM_CXCURSOR) * sx),
                                   (int)(GetSystemMetrics(SM_CYCURSOR) * sy), 0, nullptr, DI_NORMAL);
                        if (ii.hbmColor) DeleteObject(ii.hbmColor);
                        if (ii.hbmMask) DeleteObject(ii.hbmMask);
                    }
                }
                GdiFlush();
                hr = sample(sw, vs, bits, outW * outH * 4, frame * frameDur, frameDur);
                lastV = frame;
            }
            Sleep(1);
        }
        timeEndPeriod(1); active = false;
        if (SUCCEEDED(hr)) { setStatus(L"Saving..."); hr = emit(); }
        HRESULT fin = sw->Finalize();
        if (SUCCEEDED(hr)) hr = fin;
        if (FAILED(hr)) fail(L"Recording failed", hr);
        else setStatus(loud > 30 ? L"Saved with sound" : L"Saved, but NO SOUND: put me on Master");
        header(); CloseHandle(wav);

        SelectObject(mem, old); DeleteObject(bmp); DeleteDC(mem); ReleaseDC(nullptr, screen);
    }
};
