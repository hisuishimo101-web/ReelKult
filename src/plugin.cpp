// REELKULT - VST3 effect: passes audio through and records a 9:16 screen area with it.
#include <initguid.h>
#include "ui.h"
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace Steinberg {
DEF_CLASS_IID(IPlugView)
namespace Vst { DEF_CLASS_IID(IComponent) DEF_CLASS_IID(IAudioProcessor) DEF_CLASS_IID(IEditController) }
}
HINSTANCE gInst = nullptr;
static const TUID kBeatFrameCID = INLINE_UID(0x6A1D3F52, 0x9B0E4C77, 0xA2C41E88, 0x57D9B310);

#define REFCOUNT \
    std::atomic<uint32> refs{1}; \
    uint32 PLUGIN_API addRef() override { return ++refs; } \
    uint32 PLUGIN_API release() override { uint32 r = --refs; if (!r) delete this; return r; }
#define QI(I) if (FUnknownPrivate::iidEqual(iid, I::iid)) { addRef(); *obj = static_cast<I*>(this); return kResultOk; }

struct Core { Recorder rec; Frame frame{rec}; };

class View : public IPlugView {
public:
    FUnknown* owner; Panel panel;
    View(FUnknown* o, Core& c) : owner(o), panel(c.rec, c.frame) { owner->addRef(); panel.onHeight = &View::grow; panel.host = this; }
    IPlugFrame* plug = nullptr;
    static void grow(void* p, int h) { auto* v = (View*)p; ViewRect r(0, 0, Panel::PW, h); if (v->plug) v->plug->resizeView(v, &r); }
    virtual ~View() { panel.destroy(); owner->release(); }
    REFCOUNT
    tresult PLUGIN_API queryInterface(const TUID iid, void** obj) override {
        QI(IPlugView)
        if (FUnknownPrivate::iidEqual(iid, FUnknown::iid)) { addRef(); *obj = this; return kResultOk; }
        *obj = nullptr; return kNoInterface;
    }
    tresult PLUGIN_API isPlatformTypeSupported(FIDString t) override { return t && !strcmp(t, kPlatformTypeHWND) ? kResultTrue : kResultFalse; }
    tresult PLUGIN_API attached(void* parent, FIDString t) override {
        if (isPlatformTypeSupported(t) != kResultTrue) return kResultFalse;
        return panel.create((HWND)parent) ? kResultOk : kResultFalse;
    }
    tresult PLUGIN_API removed() override { panel.destroy(); return kResultOk; }
    tresult PLUGIN_API onWheel(float d) override { panel.wheelBy(d > 0 ? 1 : -1); return kResultOk; }
    tresult PLUGIN_API onKeyDown(char16, int16, int16) override { return kResultFalse; }
    tresult PLUGIN_API onKeyUp(char16, int16, int16) override { return kResultFalse; }
    tresult PLUGIN_API getSize(ViewRect* r) override { if (!r) return kInvalidArgument; *r = ViewRect(0, 0, Panel::PW, panel.height()); return kResultOk; }
    tresult PLUGIN_API onSize(ViewRect*) override { return kResultOk; }
    tresult PLUGIN_API onFocus(TBool) override { return kResultOk; }
    tresult PLUGIN_API setFrame(IPlugFrame* f) override { plug = f; return kResultOk; }
    tresult PLUGIN_API canResize() override { return kResultFalse; }
    tresult PLUGIN_API checkSizeConstraint(ViewRect* r) override { return getSize(r); }
};

class Plugin : public IComponent, public IAudioProcessor, public IEditController {
public:
    Core core;
    virtual ~Plugin() = default;
    REFCOUNT
    tresult PLUGIN_API queryInterface(const TUID iid, void** obj) override {
        QI(IComponent) QI(IAudioProcessor) QI(IEditController)
        if (FUnknownPrivate::iidEqual(iid, FUnknown::iid) || FUnknownPrivate::iidEqual(iid, IPluginBase::iid)) {
            addRef(); *obj = static_cast<IComponent*>(this); return kResultOk;
        }
        *obj = nullptr; return kNoInterface;
    }
    tresult PLUGIN_API initialize(FUnknown*) override { return kResultOk; }
    tresult PLUGIN_API terminate() override { core.rec.stop(); core.frame.destroy(); return kResultOk; }

    // IComponent
    tresult PLUGIN_API getControllerClassId(TUID) override { return kNotImplemented; }
    tresult PLUGIN_API setIoMode(IoMode) override { return kNotImplemented; }
    int32 PLUGIN_API getBusCount(MediaType t, BusDirection) override { return t == kAudio ? 1 : 0; }
    tresult PLUGIN_API getBusInfo(MediaType t, BusDirection d, int32 i, BusInfo& b) override {
        if (t != kAudio || i != 0) return kInvalidArgument;
        memset(&b, 0, sizeof(b));
        b.mediaType = kAudio; b.direction = d; b.channelCount = 2; b.busType = kMain; b.flags = BusInfo::kDefaultActive;
        const char* n = d == kInput ? "Input" : "Output";
        for (int k = 0; n[k]; ++k) b.name[k] = n[k];
        return kResultOk;
    }
    tresult PLUGIN_API getRoutingInfo(RoutingInfo&, RoutingInfo&) override { return kNotImplemented; }
    tresult PLUGIN_API activateBus(MediaType, BusDirection, int32, TBool) override { return kResultOk; }
    tresult PLUGIN_API setActive(TBool) override { return kResultOk; }

    struct State { uint32 magic; int32 x, y, w, delay; };
    tresult PLUGIN_API setState(IBStream* s) override {
        State v{}; int32 n = 0;
        if (!s || s->read(&v, sizeof(v), &n) != kResultOk || n != sizeof(v) || v.magic != 0x39313631) return kResultFalse;
        core.frame.posX = v.x; core.frame.posY = v.y; core.rec.delayMs = v.delay < 0 ? 0 : (v.delay > 500 ? 500 : v.delay);
        core.frame.resize(v.w);
        return kResultOk;
    }
    tresult PLUGIN_API getState(IBStream* s) override {
        if (!s) return kInvalidArgument;
        State v{ 0x39313631, core.frame.posX, core.frame.posY, core.frame.innerW, core.rec.delayMs.load() };
        return s->write(&v, sizeof(v), nullptr);
    }

    // IAudioProcessor
    tresult PLUGIN_API setBusArrangements(SpeakerArrangement* in, int32 ni, SpeakerArrangement* out, int32 no) override {
        return ni == 1 && no == 1 && in[0] == 3 && out[0] == 3 ? kResultTrue : kResultFalse; // 3 = stereo
    }
    tresult PLUGIN_API getBusArrangement(BusDirection, int32 i, SpeakerArrangement& a) override {
        if (i != 0) return kInvalidArgument;
        a = 3; return kResultOk;
    }
    tresult PLUGIN_API canProcessSampleSize(int32 s) override { return s == kSample32 ? kResultTrue : kResultFalse; }
    uint32 PLUGIN_API getLatencySamples() override { return 0; }
    tresult PLUGIN_API setupProcessing(ProcessSetup& s) override { core.rec.sampleRate = s.sampleRate; return kResultOk; }
    tresult PLUGIN_API setProcessing(TBool) override { return kResultOk; }
    uint32 PLUGIN_API getTailSamples() override { return kInfiniteTail; } // keep being processed during silence
    tresult PLUGIN_API process(ProcessData& d) override {
        if (d.numSamples <= 0 || d.numOutputs < 1 || d.symbolicSampleSize != kSample32) return kResultOk;
        AudioBusBuffers& out = d.outputs[0];
        float** in = d.numInputs > 0 ? d.inputs[0].channelBuffers32 : nullptr;
        int32 inCh = d.numInputs > 0 ? d.inputs[0].numChannels : 0;
        for (int32 c = 0; c < out.numChannels; ++c) {
            float* o = out.channelBuffers32[c];
            if (c < inCh && in[c]) { if (in[c] != o) memcpy(o, in[c], d.numSamples * sizeof(float)); }
            else memset(o, 0, d.numSamples * sizeof(float));
        }
        out.silenceFlags = d.numInputs > 0 ? d.inputs[0].silenceFlags : 3;
        float peak = 0.f, right = 0.f;
        if (out.numChannels > 1) for (int32 i = 0; i < d.numSamples; ++i) right = fmaxf(right, fabsf(out.channelBuffers32[1][i]));
        if (right > core.rec.levelR.load()) core.rec.levelR = right;
        for (int32 c = 0; c < 1 && c < out.numChannels; ++c)
            for (int32 i = 0; i < d.numSamples; ++i) {
                float v = out.channelBuffers32[c][i]; if (v < 0) v = -v;
                if (v > peak) peak = v;
            }
        if (peak > core.rec.level.load()) core.rec.level = peak;
        if (core.rec.active && out.numChannels > 0)
            core.rec.ring.push(out.channelBuffers32[0], out.channelBuffers32[out.numChannels > 1 ? 1 : 0], d.numSamples);
        return kResultOk;
    }

    // IEditController (no automatable parameters)
    tresult PLUGIN_API setComponentState(IBStream*) override { return kResultOk; }
    int32 PLUGIN_API getParameterCount() override { return 0; }
    tresult PLUGIN_API getParameterInfo(int32, ParameterInfo&) override { return kInvalidArgument; }
    tresult PLUGIN_API getParamStringByValue(ParamID, ParamValue, String128) override { return kResultFalse; }
    tresult PLUGIN_API getParamValueByString(ParamID, TChar*, ParamValue&) override { return kResultFalse; }
    ParamValue PLUGIN_API normalizedParamToPlain(ParamID, ParamValue v) override { return v; }
    ParamValue PLUGIN_API plainParamToNormalized(ParamID, ParamValue v) override { return v; }
    ParamValue PLUGIN_API getParamNormalized(ParamID) override { return 0; }
    tresult PLUGIN_API setParamNormalized(ParamID, ParamValue) override { return kResultFalse; }
    tresult PLUGIN_API setComponentHandler(IComponentHandler*) override { return kResultOk; }
    IPlugView* PLUGIN_API createView(FIDString name) override {
        return name && !strcmp(name, ViewType::kEditor) ? new View(static_cast<IComponent*>(this), core) : nullptr;
    }
};

class Factory : public IPluginFactory2 {
public:
    // static lifetime
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    tresult PLUGIN_API queryInterface(const TUID iid, void** obj) override {
        QI(IPluginFactory) QI(IPluginFactory2)
        if (FUnknownPrivate::iidEqual(iid, FUnknown::iid)) { *obj = this; return kResultOk; }
        *obj = nullptr; return kNoInterface;
    }
    tresult PLUGIN_API getFactoryInfo(PFactoryInfo* i) override {
        memset(i, 0, sizeof(*i)); strcpy(i->vendor, "Giadaa"); i->flags = PFactoryInfo::kUnicode; return kResultOk;
    }
    int32 PLUGIN_API countClasses() override { return 1; }
    tresult PLUGIN_API getClassInfo(int32 idx, PClassInfo* i) override {
        if (idx != 0) return kInvalidArgument;
        memset(i, 0, sizeof(*i)); memcpy(i->cid, kBeatFrameCID, sizeof(TUID));
        i->cardinality = PClassInfo::kManyInstances;
        strcpy(i->category, kVstAudioEffectClass); strcpy(i->name, "REELKULT");
        return kResultOk;
    }
    tresult PLUGIN_API getClassInfo2(int32 idx, PClassInfo2* i) override {
        if (idx != 0) return kInvalidArgument;
        memset(i, 0, sizeof(*i)); memcpy(i->cid, kBeatFrameCID, sizeof(TUID));
        i->cardinality = PClassInfo::kManyInstances;
        strcpy(i->category, kVstAudioEffectClass); strcpy(i->name, "REELKULT");
        strcpy(i->subCategories, "Fx|Tools"); strcpy(i->vendor, "Giadaa");
        strcpy(i->version, "3.7.0"); strcpy(i->sdkVersion, "VST 3.7");
        return kResultOk;
    }
    tresult PLUGIN_API createInstance(FIDString cid, FIDString iid, void** obj) override {
        if (memcmp(cid, kBeatFrameCID, sizeof(TUID))) { *obj = nullptr; return kNoInterface; }
        auto* p = new Plugin();
        tresult r = p->queryInterface(*reinterpret_cast<const TUID*>(iid), obj);
        p->release();
        return r;
    }
};

extern "C" {
__declspec(dllexport) bool InitDll() { return true; }
__declspec(dllexport) bool ExitDll() { return true; }
__declspec(dllexport) IPluginFactory* PLUGIN_API GetPluginFactory() { static Factory f; return &f; }
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID) { if (reason == DLL_PROCESS_ATTACH) gInst = h; return TRUE; }
