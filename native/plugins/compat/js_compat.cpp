// SPDX-License-Identifier: Apache-2.0
#include "js_compat.hpp"
#include "viewport_pointer.hpp"
#include "../../asset_digest.hpp"
#include "../plugin_store.hpp"
#include "../package_files.hpp"
#include "../bd_metadata.hpp"
#include "../music.hpp"
#include "speech_win32.hpp"
#include "audio_win32.hpp"
#include "../../css_palette.hpp"
#include "../../css_neutral.hpp"
#include <cstdio>
#include "../../../vendor/quickjs-ng/quickjs.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <unordered_map>
#include <vector>
#include <wincodec.h>
#include <dwmapi.h>
#include <commctrl.h>
#include "runtime_heap.hpp"
#include "turn_budget.hpp"
#include "log_budget.hpp"
#include "application_start.hpp"
#include "panel_paint.hpp"
#include "toast_layer.hpp"
#include "panel_access.hpp"
#include "panel_edit.hpp"
#include "panel_files.hpp"
#include "popup.hpp"
#include "dialog_backdrop.hpp"
#include "dialog_frame.hpp"
#include <shellapi.h>
#include <cmath>
#include <icu.h>
#include "vencord_runtime.hpp"
#include "public_data.hpp"
#include "account_anchor.hpp"
#include "account_stack.hpp"
#include "layer_motion.hpp"
#include "layer_publisher.hpp"
#include "client_layer.hpp"
#include "web_workers.hpp"
#include "web_images.hpp"
#include "web_canvas.hpp"
#include "sprite_frame.hpp"



#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "dwmapi.lib")

namespace bp::compat {

namespace {

// Callback dispatch registry: native bindings receive only a JSContext, so
// ownership is resolved per invoking context. All dispatch happens on the
// UI thread that owns the tick timers; runtimes never cross-call.
struct RuntimeRegistry {
    std::unordered_map<JSContext*, JsCompatRuntime*> byContext;
};
RuntimeRegistry& registry() {
    static RuntimeRegistry r;
    return r;
}

constexpr UINT_PTR kTickTimer = 101;
constexpr UINT_PTR kInputTimer = 102;
constexpr UINT_PTR kMotionTimer = 103;
constexpr UINT_PTR kListTimer = 104;
constexpr UINT_PTR kAudioTimer = 105;
constexpr UINT kInputFrame = WM_APP + 1;
constexpr UINT kNativeLayout = WM_APP + 0x126;

std::string wideToNarrow(const std::wstring& text) {
    if (text.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string out(n > 0 ? n - 1 : 0, '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring narrowToWide(const std::string& text) {
    if (text.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    std::wstring out(n > 0 ? n - 1 : 0, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, out.data(), n);
    return out;
}

// Decodes the first GIF frame into a top-down BGRA sheet buffer.
bool decodeSheet(const std::filesystem::path& file, std::vector<uint32_t>& pixels, uint32_t& width, uint32_t& height) {
    // Host apps (the manager's UI thread) may not initialize COM; WIC needs it
    // on the calling thread. S_FALSE means COM was already initialized here.
    const HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool ownCom = SUCCEEDED(comHr);
    IWICImagingFactory* factory = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))) {
        if (ownCom) CoUninitialize();
        return false;
    }
    IWICBitmapDecoder* decoder = nullptr;
    bool ok = SUCCEEDED(factory->CreateDecoderFromFilename(file.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &decoder)) && decoder;
    if (ok) {
        IWICBitmapFrameDecode* frame = nullptr;
        ok = SUCCEEDED(decoder->GetFrame(0, &frame)) && frame;
        if (ok) {
            // GIF frames decode natively as palette indices; convert to
            // 32bpp BGRA so the alpha channel (GIF transparency) survives.
            IWICFormatConverter* converter = nullptr;
            ok = SUCCEEDED(factory->CreateFormatConverter(&converter)) && converter;
            if (ok) {
                ok = SUCCEEDED(converter->Initialize(frame, GUID_WICPixelFormat32bppBGRA,
                        WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeMedianCut)) && converter;
            }
            if (ok) {
                ok = SUCCEEDED(frame->GetSize(&width, &height)) && width > 0 && height > 0 && width <= 2048 && height <= 2048;
            }
            if (ok) {
                pixels.assign(width * height, 0);
                WICRect rect{ 0, 0, static_cast<INT>(width), static_cast<INT>(height) };
                ok = SUCCEEDED(converter->CopyPixels(&rect, width * 4, width * height * 4,
                        reinterpret_cast<BYTE*>(pixels.data())));
            }
            if (converter) converter->Release();
            frame->Release();
        }
        decoder->Release();
    }
    factory->Release();
    if (ownCom) CoUninitialize();
    return ok;
}

std::wstring readStyleString(JSContext* ctx, JSValue style, const char* key) {
    if (!JS_IsObject(style)) return {};
    JSValue value = JS_GetPropertyStr(ctx, style, key);
    const char* text = JS_ToCString(ctx, value);
    std::wstring out = text ? narrowToWide(text) : std::wstring();
    if (text) JS_FreeCString(ctx, text);
    JS_FreeValue(ctx, value);
    return out;
}

} // namespace

struct JsCompatRuntime::Impl {
    std::wstring shortcutSource;
    HWND clientWindow = nullptr;
    std::filesystem::path spriteFile;
    std::filesystem::path sourceFile;
    RuntimeHeap heap;
    JSRuntime* runtime = nullptr;
    std::shared_ptr<music::Player> media;
    music::State snapshot;
    JSValue mediaReply = JS_UNDEFINED;
    std::unique_ptr<web::Workers> workers;
    std::unique_ptr<speech::Output> speech;
    std::unique_ptr<audio::Output> audio;
    bool allowSpeech{},allowAudio{},outputClosed{};
    bool allowMediaControl{};
    ULONGLONG deadline = 0;
    bool interrupted = false;
    TextTime textTime;
    TurnBudget turn;
    TurnBudget::Expiration expiration;
    void budget(DWORD ms,bool dialogLayout=false) {
        deadline = GetTickCount64() + ms;
        textTime={};
        turn.begin(ms,dialogLayout);
    }
    JSContext* context = nullptr;
    JSValue global = JS_UNDEFINED;
    struct Frame { uint32_t id; JSValue callback; };
    uint32_t nextFrame = 0;
    std::vector<Frame> frames;
    JSValue mouseCallback = JS_UNDEFINED;
    ViewportPointer viewportPointer;
    JSValue tree = JS_UNDEFINED;
    panel::Value spriteStyle() {
        budget(10);
        JSValue style = JS_GetPropertyStr(context, tree, "spriteStyle");
        if (JS_IsException(style)) {
            JS_FreeValue(context, JS_GetException(context));
            return {context, JS_UNDEFINED};
        }
        return {context, style};
    }
    std::filesystem::path surfaceDir;
    std::string surfaceName = "plugin-surface";
    std::vector<uint8_t> lastSurfaceBuf;
    bool lastSurfaceEmpty = true;
    unsigned long long surfaceSeq = 0;
    // Surface placement on the client frame (compositor maps meta x/y).
    int surfaceX = 20, surfaceY = 20;
    int publishedX = 0, publishedY = 0, publishedW = 0, publishedH = 0;
    const char* bootScript = nullptr;
    std::vector<uint32_t> sheet;
    uint32_t sheetWidth = 0, sheetHeight = 0;
    HWND overlay = nullptr;
    HWND tickHwnd = nullptr;
    bool inputPending = false, dragTimer = false;
    std::chrono::steady_clock::time_point lastDrag{};
    void requestInputFrame(bool dragging = false) {
        if (inputPending || !tickHwnd) return;
        // Discrete actions go through the queue immediately. Limit repeated
        // drag updates and let release supersede a pending timer.
        if (dragging && std::chrono::steady_clock::now()-lastDrag < std::chrono::milliseconds(16)) {
            if (!dragTimer) dragTimer = SetTimer(tickHwnd,kInputTimer,16,nullptr) != 0;
            if (dragTimer) return;
        }
        if (dragging) lastDrag = std::chrono::steady_clock::now();
        inputPending = PostMessageW(tickHwnd,kInputFrame,0,0) != 0;
    }
    std::chrono::steady_clock::time_point startedAt;
    std::function<double()> animationClock;
    double frameClock() const {
        if (animationClock) return animationClock();
        return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-startedAt).count();
    }
    HDC layerDc = nullptr;
    HBITMAP layerBitmap = nullptr;
    HGDIOBJ previousBitmap = nullptr;
    uint32_t* pixels = nullptr;
    panel::LayerMotion placement;
    panel::PanelStack panelStack;
    panel::LayerOcclusion occlusion;
    panel::display::ClientLayer display;
    panel::DialogFrame dialogFrame;
    bool dialogInput=false;
    bool composed() const { return display.active() || dialogFrame.active(); }
    std::unique_ptr<panel::LayerPublisher> publisher;
    RECT slotBounds{};
    panel::LayerMotion::Edge slotEdge=panel::LayerMotion::Edge::origin;
    sprite::Frame lastSprite{};
    std::unique_ptr<panel::GlyphMasks> glyphs;
    std::unique_ptr<panel::RadialCache> radial;
    panel::GlyphMasks::Frame lastGlyphs,pendingGlyphs;

    int layerWidth = 0, layerHeight = 0;
    bool panelDirty = true, motionDue=false;
    bool uploadDue = false;
    bool animating = false, motionTimer = false;
    void setMotionTimer(bool active) {
        if (!tickHwnd || active == motionTimer) return;
        if (active) motionTimer = SetTimer(tickHwnd,kMotionTimer,16,nullptr) != 0;
        else {
            KillTimer(tickHwnd,kMotionTimer);
            motionTimer = false;
        }
    }
    std::unique_ptr<panel::AccountAnchor> anchor;
    int availableWidth = 320;
    float panelScale = 1.f;
    int viewportWidth = 0, viewportHeight = 0;

    std::vector<panel::HitArea> hitRegions;
    panel::Hint hint;
    POINT cssPosition{-1,-1};
    panel::Tooltip tooltip;
    panel::ToastLayer toasts[2];
    uint32_t activeRange = 0;
    panel::PointerPress buttonPress;
    int hovered = -1;
    POINT pointer{};
    bool hoverChanged = false;
    bool acceptsInput = false;
    enum class Transfer { none, start, over, drop, cancel };
    struct Press {
        POINT point;
        bool context;
        uint32_t range;
        bool drag;
        Transfer transfer=Transfer::none;
    };
    uint32_t dragSource=0;
    POINT dragOrigin{};
    bool draggingItem=false;
    std::vector<Press> clicks;
    panel::FilePicker files;
    JSValue fileCallback = JS_UNDEFINED;
    uint32_t fileGesture{};
    panel::InlineEdit editor{[this]() { requestInputFrame(); }};
    panel::Popup popup{[this](bool dragging) { requestInputFrame(dragging); }};
    bool userAction = false;

    std::shared_ptr<panel::Controls> controls;
    struct Key { const char* type; uint32_t control; ULONG_PTR request; POINT position; };
    std::vector<Key> keys;
    bool keyboard = false;
    uint32_t dialogId = 0;
    int wheelDelta = 0;
    panel::DialogBackdrop backdrop{[this] { queueKey("key:Escape"); }};
    void queueKey(const char* type, uint32_t control = 0, ULONG_PTR request = 0, POINT position = {-1,-1}) {
        if (keys.size() < 32) keys.push_back({type,control,request,position});
        requestInputFrame();
    }
    void endFocus() {
        keys.clear();
        if (keyboard) queueKey("key:blur");
        keyboard = false;
    }
    void returnToClient() {
        if (!overlay || !keyboard || GetForegroundWindow()!=overlay) return;
        const HWND target=static_cast<HWND>(GetPropW(overlay,L"BetterPhoenix.LayerClient"));
        if (target && IsWindowVisible(target) && !IsIconic(target)) SetForegroundWindow(target);
    }
    void beginField(const panel::Value& handled) {
        if (!dialogId || !JS_IsArray(handled.v)) return;
        const auto id=handled.at(0).u32();
        for (const auto& area:hitRegions) {
            if (!id || area.control!=id) continue;
            if (area.role=="file") {
                if (userAction && files.open(overlay,id,handled.at(2).u32()!=0,handled.at(3).text()))
                    fileGesture=0;
            } else editor.open(overlay,hitRegions,handled,panelScale);
            return;
        }
    }
    void cancelFiles() {
        files.cancel();
        fileGesture=0;
        if (context) JS_FreeValue(context,fileCallback);
        fileCallback=JS_UNDEFINED;
    }
    void finishContent(const panel::FilePicker::Result& result) {
        panel::Value callback(context,fileCallback);
        fileCallback=JS_UNDEFINED;
        if (!dialogId || result.control!=dialogId || !JS_IsFunction(context,callback.v)) return;
        panel::Value data(context,JS_NewArray(context));
        bool success=!result.failed && !JS_IsException(data.v);
        uint32_t index{};
        if (success) for (const auto& selected:result.selected) {
            panel::Value entry(context,JS_NewArray(context));
            const auto name=wideToNarrow(selected.name);
            auto put=[&](uint32_t i,JSValue value) {
                return !JS_IsException(value) && JS_SetPropertyUint32(context,entry.v,i,value)>=0;
            };
            if (JS_IsException(entry.v) || !put(0,JS_NewStringLen(context,name.data(),name.size())) ||
                !put(1,JS_NewInt64(context,selected.modified)) ||
                !put(2,JS_NewArrayBufferCopy(context,selected.bytes.data(),selected.bytes.size())) ||
                JS_SetPropertyUint32(context,data.v,index++,JS_DupValue(context,entry.v))<0) {
                success=false;
                break;
            }
        }
        if (JS_HasException(context)) JS_FreeValue(context,JS_GetException(context));
        JSValue args[]{success ? data.v : JS_NULL};
        panel::Value handled(context,JS_Call(context,callback.v,JS_UNDEFINED,1,args));
        if (JS_IsException(handled.v)) JS_FreeValue(context,JS_GetException(context));
        panelDirty=true;
    }
    void processFiles() {
        if (!files.active()) return;
        const auto result=files.take();
        if (result.control && result.kind!=panel::FilePicker::Kind::paths) {
            finishContent(result);
            return;
        }
        if (!result.control || !dialogId || !JS_IsObject(panelLayout) ||
            (!result.failed && result.paths.empty())) return;
        panel::Value fn(context,JS_GetPropertyStr(context,panelLayout,"event"));
        panel::Value selected(context,JS_NewArray(context));
        if (!result.failed) {
            uint32_t index=0;
            for (const auto& path:result.paths) {
                const auto text=wideToNarrow(path);
                if (JS_SetPropertyUint32(context,selected.v,index++,JS_NewStringLen(context,text.data(),text.size()))<0) {
                    panel::Value error(context,JS_GetException(context));
                    return;
                }
            }
        }
        panel::Value type(context,JS_NewString(context,"files"));
        JSValue args[]{selected.v,JS_NewBool(context,result.failed),type.v,JS_NewUint32(context,result.control)};
        panel::Value handled(context,JS_Call(context,fn.v,panelLayout,4,args));
        if (JS_IsException(handled.v)) {
            panel::Value error(context,JS_GetException(context));
            return;
        }
        if (JS_ToBool(context,handled.v)) panelDirty=true;
    }
    void processSelection() {
        const auto range=editor.takeSelection();
        if (!range || !dialogId || !JS_IsObject(panelLayout)) return;
        panel::Value fn(context,JS_GetPropertyStr(context,panelLayout,"event"));
        panel::Value text(context,JS_NewStringUTF16(context,
            reinterpret_cast<const uint16_t*>(range->text.data()),range->text.size()));
        panel::Value type(context,JS_NewString(context,"selection"));
        JSValue args[]{text.v,JS_NewUint32(context,range->start),type.v,JS_NewUint32(context,range->control),
            range->draftEnd ? JS_NewUint32(context,*range->draftEnd) : JS_UNDEFINED};
        panel::Value handled(context,JS_Call(context,fn.v,panelLayout,5,args));
        if (JS_IsException(handled.v)) {
            panel::Value error(context,JS_GetException(context));
            return;
        }
        if (JS_ToBool(context,handled.v)) panelDirty=true;
    }
    void processEdit() {
        const auto result=editor.take(overlay);
        processSelection();
        if (const auto menuPoint=editor.takeMenu(); menuPoint && dialogId && overlay && !popup.active() &&
            JS_IsObject(panelLayout) && editor.control()) {
            panel::Value fn(context,JS_GetPropertyStr(context,panelLayout,"event"));
            panel::Value type(context,JS_NewString(context,"fieldmenu"));
            JSValue args[]{JS_NewFloat64(context,menuPoint->x/panelScale),JS_NewFloat64(context,menuPoint->y/panelScale),
                type.v,JS_NewUint32(context,editor.control())};
            panel::Value handled(context,JS_Call(context,fn.v,panelLayout,4,args));
            if (JS_IsException(handled.v)) {
                panel::Value error(context,JS_GetException(context));
            } else if (JS_ToBool(context,handled.v)) {
                popup.request(overlay,*menuPoint,editor.window());
                panelDirty=true;
            }
        }
        if (!result.control || !dialogId || !JS_IsObject(panelLayout)) return;
        panel::Value fn(context,JS_GetPropertyStr(context,panelLayout,"event"));
        const auto utf8=wideToNarrow(result.value);
        panel::Value value(context,JS_NewStringLen(context,utf8.data(),utf8.size()));
        panel::Value type(context,JS_NewString(context,"edit"));
        JSValue args[]{value.v,JS_NewUint32(context,result.shortcut),type.v,JS_NewUint32(context,result.control)};
        panel::Value handled(context,JS_Call(context,fn.v,panelLayout,4,args));
        if (JS_IsException(handled.v)) {
            panel::Value error(context,JS_GetException(context));
            return;
        }
        if (JS_ToBool(context,handled.v)) {
            panelDirty=true;
            if (result.tab) queueKey(result.tab<0 ? "key:BackTab" : "key:Tab");
        }
    }
    void requestPopout() {
        if (!overlay || popup.active()) return;
        panel::Value doc(context,JS_GetPropertyStr(context,global,"document"));
        const auto root=doc.get("popup");
        if (!JS_IsObject(root.v)) return;
        const auto ref=root.get("bpAnchor");
        if (!JS_IsArray(ref.v)) return;
        const float x=ref.number(0)*panelScale,y=ref.number(1)*panelScale;
        if (!(x>=0 && x<=layerWidth+.5f && y>=0 && y<=layerHeight+.5f)) return;
        popup.request(overlay,{static_cast<LONG>(std::round(x)),static_cast<LONG>(std::round(y))},
            nullptr,ref.number(2)==1);
    }

    void processKeys() {
        if (!JS_IsObject(panelLayout) || keys.empty()) return;
        panel::Value fn(context, JS_GetPropertyStr(context,panelLayout,"event"));
        auto pending=std::move(keys);
        keys.clear();
        for (const auto& key:pending) {
            // A hide or replacement may occur after window dispatch but
            // before the next script tick.
            if (key.control && (!controls || !controls->accepts(key.request))) continue;
            const bool dialogEvent=dialogId && (!strcmp(key.type,"key:Escape") ||
                !strcmp(key.type,"key:WheelUp") || !strcmp(key.type,"key:WheelDown"));
            if (!keyboard && !key.control && !dialogEvent && strcmp(key.type,"key:blur")) continue;
            panel::Value type(context,JS_NewString(context,key.type));
            JSValue args[]{JS_NewFloat64(context,key.position.x/panelScale),JS_NewFloat64(context,key.position.y/panelScale),
                           type.v,JS_NewUint32(context,key.control)};
            userAction = !key.control && (!strcmp(key.type,"key:Enter") || !strcmp(key.type,"key: "));
            if (userAction) fileGesture=dialogId;
            panel::Value handled(context,JS_Call(context,fn.v,panelLayout,4,args));
            // Accessibility can focus and edit a field. File selection still
            // requires a direct click or keypress checked in beginField().
            if ((userAction || key.control) && JS_IsArray(handled.v)) beginField(handled);
            if ((userAction || key.control) && !JS_IsException(handled.v)) requestPopout();
            userAction=false;
            if (JS_IsException(handled.v)) {
                panel::Value error(context,JS_GetException(context));
                break;
            }
            if (JS_IsObject(handled.v) && !strcmp(key.type,"key:ContextMenu"))
                popup.request(overlay,{static_cast<LONG>(handled.number(0)*panelScale),
                                       static_cast<LONG>(handled.number(1)*panelScale)});
            if (JS_ToBool(context,handled.v)) panelDirty=true;
        }
    }

    // A native list can extend underneath an account slot. Yield the
    // covered area for browsing without hiding the window or retiring its
    // height in the stack. Subsequent input reaches Phoenix directly.
    bool pausedForList{};
    bool accountSlot{};
    // Bind the component to a single visible native surface. Do not call
    // into JS on a timer when its presence has not changed.
    // A settings callback can replace the mount without a client or
    // connection change. Never carry a subscription across mount IDs.
    uint32_t voiceMount{};
    HWND voiceClient{},failedVoice{};
    void resetVoice(uint32_t mount=0) {
        voiceClient=failedVoice=nullptr;
        voiceMount=mount;
    }
    bool bindVoice(HWND next) {
        if (voiceClient==next) return true;
        budget(50);
        panel::Value doc(context, JS_GetPropertyStr(context, global, "document"));
        auto root=doc.get("body").get("childNodes").at(0);
        auto setter=root.get("bpSetAvailable");
        if (!JS_IsFunction(context,setter.v)) return false;
        if (voiceClient) {
            voiceClient=nullptr;
            JSValueConst args[]{JS_FALSE};
            panel::Value removed(context,JS_Call(context,setter.v,root.v,1,args));
            if (JS_IsException(removed.v)) return false;
        }
        if (next) {
            JSValueConst args[]{JS_TRUE};
            panel::Value mounted(context,JS_Call(context,setter.v,root.v,1,args));
            if (JS_IsException(mounted.v)) return false;
            voiceClient=next;
        }
        panelDirty=true;
        return true;
    }

    void finishListAccess() {
        if (!pausedForList) return;
        pausedForList=false;
        if (overlay) KillTimer(overlay,kListTimer);
    }
    void checkListAccess() {
        if (!pausedForList) return;
        POINT cursor{};
        RECT area{};
        if (overlay && IsWindowVisible(overlay) && GetCursorPos(&cursor) &&
            GetWindowRect(overlay,&area) && PtInRect(&area,cursor)) return;
        finishListAccess();
        applyOcclusion();
    }
    void revealList(POINT cursor) {
        if (!accountSlot || !overlay || pausedForList || keyboard || popup.active() ||
            buttonPress.held() || activeRange || draggingItem || GetCapture()==overlay) return;
        RECT area{};
        if (!GetWindowRect(overlay,&area) || !PtInRect(&area,cursor) ||
            !ScreenToClient(overlay,&cursor) || occlusion.contains(cursor)) return;
        if (!SetTimer(overlay,kListTimer,60,nullptr)) return;
        pausedForList=true;
        resetPointer();
        applyOcclusion();
    }

    int hit(POINT p) const {
        if (occlusion.contains(p)) return -1;
        for (int n = static_cast<int>(hitRegions.size()) - 1; n >= 0; --n)
            if (PtInRect(&hitRegions[n], p)) return n;
        return -1;
    }

    void cancelItemDrag() {
        if (draggingItem) {
            if (!clicks.empty() && clicks.back().transfer==Transfer::over) clicks.pop_back();
            clicks.push_back({dragOrigin,false,dragSource,true,Transfer::cancel});
            requestInputFrame();
        }
        dragSource=0;
        draggingItem=false;
    }
    void moveItem(POINT point) {
        if (!draggingItem) {
            if (std::abs(point.x-dragOrigin.x)<GetSystemMetrics(SM_CXDRAG) &&
                std::abs(point.y-dragOrigin.y)<GetSystemMetrics(SM_CYDRAG)) return;
            if (clicks.size()>5) return; // Start, move and release must all fit.
            clicks.push_back({dragOrigin,false,dragSource,true,Transfer::start});
            draggingItem=true;
        }
        if (!clicks.empty() && clicks.back().transfer==Transfer::over)
            clicks.back().point=point;
        else if (clicks.size()<7)
            clicks.push_back({point,false,dragSource,true,Transfer::over});
    }

    // This subclass only runs on the worker's own layered window. Queue
    // callbacks until the tick to avoid re-entering JS while presenting.
    static LRESULT CALLBACK panelProc(HWND w, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR data) {
        auto& self = *reinterpret_cast<Impl*>(data);
        POINT point{static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
        switch (msg) {
        case WM_SETTINGCHANGE:
            self.checkMotionAt=0;
            self.panelDirty=true;
            break;
        case WM_MOVE:
            // The native EDIT and hotkey fields are owned popups. Move
            // them with the input panel, even between plugin ticks.
            if (self.overlay==w && self.editor.window() && IsWindowVisible(w))
                self.editor.place(w,self.hitRegions);
            break;
        case WM_GETOBJECT:
            if (static_cast<LONG>(lp)==OBJID_CLIENT && self.controls &&
                self.controls->window==w && !self.controls->items.empty() && IsWindowVisible(w))
                return panel::AccessiblePanel::result(wp,self.controls);
            break;
        case panel::accessAction: {
            const auto request=static_cast<ULONG_PTR>(lp);
            const bool focus=(request & 1)!=0;
            if (self.controls && self.controls->window==w && wp && self.controls->accepts(request) &&
                (!focus || GetFocus()==w))
                self.queueKey(focus ? "key:focus" : "key:Enter",static_cast<uint32_t>(wp),request);
            return 0;
        }
        case WM_TIMER:
            if (wp==kListTimer) { self.checkListAccess(); return 0; }
            break;
        case WM_SETFOCUS:
            if (self.pausedForList) { self.finishListAccess(); self.applyOcclusion(); }
            self.keyboard = true;
            self.queueKey("key:focus");
            return 0;
        case WM_KILLFOCUS:
            if (GetPropW(reinterpret_cast<HWND>(wp),L"BetterPhoenix.PopupOwner")!=w) self.endFocus();
            return 0;
        case WM_GETDLGCODE:
            return DLGC_WANTALLKEYS;
        case WM_KEYDOWN:
            if (wp==VK_ESCAPE && self.dragSource) {
                self.cancelItemDrag();
                self.buttonPress.clear();
                if (self.buttonPress.pending()) self.requestInputFrame();
                if (GetCapture()==w) ReleaseCapture();
                return 0;
            }
            if (!self.keyboard || self.popup.active()) return 0;
            switch (wp) {
            case VK_ESCAPE:
                if (self.dialogId) {
                    if (!(lp & (1LL<<30))) self.queueKey("key:Escape");
                } else { self.returnToClient(); self.endFocus(); }
                return 0;
            case VK_PRIOR: if (self.dialogId) self.queueKey("key:PageUp"); break;
            case VK_NEXT: if (self.dialogId) self.queueKey("key:PageDown"); break;
            case VK_TAB: self.queueKey(GetKeyState(VK_SHIFT)<0?"key:BackTab":"key:Tab"); break;
            case VK_RETURN: case VK_SPACE:
                if (!(lp & (1LL<<30))) self.queueKey(wp==VK_RETURN?"key:Enter":"key: ");
                break;
            case VK_LEFT: self.queueKey("key:ArrowLeft"); break;
            case VK_RIGHT: self.queueKey("key:ArrowRight"); break;
            case VK_UP: self.queueKey("key:ArrowUp"); break;
            case VK_DOWN: self.queueKey("key:ArrowDown"); break;
            case VK_HOME: self.queueKey("key:Home"); break;
            case VK_END: self.queueKey("key:End"); break;
            case VK_F10: if (GetKeyState(VK_SHIFT)<0) self.queueKey("key:ContextMenu"); break;
            case VK_APPS: self.queueKey("key:ContextMenu"); break;
            }
            return 0;
        case WM_CLOSE:
            if (self.dialogId) { self.queueKey("key:Escape"); return 0; }
            self.returnToClient();
            self.endFocus();
            return 0;
        case WM_NCHITTEST:
            if (self.dialogId) return HTCLIENT;
            if (!ScreenToClient(w,&point) || self.occlusion.contains(point)) return HTTRANSPARENT;
            // Even the padding of the opaque slot covers native controls.
            // Do not activate a channel the user cannot see.
            if (self.accountSlot && point.x>=0 && point.x<self.layerWidth &&
                point.y>=0 && point.y<self.layerHeight) return HTCLIENT;
            return self.hit(point) >= 0 ? HTCLIENT : HTTRANSPARENT;
        case WM_SETCURSOR: {
            POINT cursor{};
            GetCursorPos(&cursor);
            ScreenToClient(w,&cursor);
            const bool hand=std::any_of(self.hitRegions.begin(),self.hitRegions.end(),
                [&](const auto& area){ return area.hand && PtInRect(&area,cursor); });
            SetCursor(LoadCursorW(nullptr,hand?IDC_HAND:IDC_ARROW));
            return TRUE;
        }
        case WM_MOUSEACTIVATE:
            return self.dialogId ? MA_ACTIVATE : MA_NOACTIVATE;
        case WM_MOUSEWHEEL:
            if (!self.dialogId && !GET_KEYSTATE_WPARAM(wp) && GET_WHEEL_DELTA_WPARAM(wp)!=0)
                self.revealList(point);
            if (self.dialogId && !self.popup.active()) {
                // WM_MOUSEWHEEL reports desktop pixels, including negative monitor coordinates.
                if (!ScreenToClient(w,&point)) point={-1,-1};
                self.wheelDelta+=GET_WHEEL_DELTA_WPARAM(wp);
                while (std::abs(self.wheelDelta)>=WHEEL_DELTA) {
                    self.queueKey(self.wheelDelta>0 ? "key:WheelUp" : "key:WheelDown",0,0,point);
                    self.wheelDelta+=self.wheelDelta>0 ? -WHEEL_DELTA : WHEEL_DELTA;
                }
            }
            return 0;
        case WM_RBUTTONDOWN:
        case WM_LBUTTONDOWN: {
            self.tooltip.close();
            self.cancelItemDrag();
            const int index=self.hit(point);
            self.buttonPress.start(self.hitRegions,index,msg==WM_RBUTTONDOWN);
            const bool primary=self.buttonPress.held() && !self.buttonPress.secondary;
            self.activeRange=primary ? self.hitRegions[index].rangeId : 0;
            self.dragOrigin=point;
            if (primary && !self.activeRange) self.dragSource=self.hitRegions[index].dragId;
            if (self.buttonPress.held() && GetCapture()!=w) SetCapture(w);
            if (self.buttonPress.pending()) self.requestInputFrame();
            return 0;
        }
        case WM_RBUTTONUP:
        case WM_LBUTTONUP:
            if (self.draggingItem && msg==WM_LBUTTONUP) {
                self.clicks.push_back({point,false,self.dragSource,true,Transfer::drop});
                self.draggingItem=false;
            } else if (self.draggingItem) self.cancelItemDrag();
            else if (self.buttonPress.held() && self.buttonPress.secondary==(msg==WM_RBUTTONUP) &&
                (self.activeRange || self.buttonPress.over(self.hitRegions,self.hit(point))) && self.clicks.size()<8)
                self.clicks.push_back({point,self.buttonPress.secondary,self.activeRange,false});
            if (self.activeRange && self.buttonPress.held() && self.buttonPress.preview) {
                // Refresh the preview at release, including a captured
                // release over another target or outside the slider.
                self.pointer=point;
                self.hovered=self.hit(point);
                self.hoverChanged=true;
            }
            self.buttonPress.clear();
            if (self.buttonPress.pending() || !self.clicks.empty() || self.hoverChanged) self.requestInputFrame();
            self.dragSource=0;
            self.activeRange = 0;
            if (GetCapture() == w) ReleaseCapture();
            return 0;
        case WM_CANCELMODE:
        case WM_CAPTURECHANGED:
            self.cancelItemDrag();
            if (self.activeRange && !self.clicks.empty() && self.clicks.back().drag &&
                self.clicks.back().range == self.activeRange) self.clicks.pop_back();
            self.activeRange = 0;
            self.buttonPress.clear();
            if (self.buttonPress.pending()) self.requestInputFrame();
            if (msg == WM_CANCELMODE && GetCapture()==w) ReleaseCapture();
            return 0;
        case WM_MOUSEMOVE: {
            if ((wp & MK_LBUTTON) && self.dragSource) self.moveItem(point);
            else if ((wp & MK_LBUTTON) && self.activeRange) {
                // Coalesce high-frequency samples and reserve room for release.
                if (!self.clicks.empty() && self.clicks.back().drag && self.clicks.back().range == self.activeRange)
                    self.clicks.back().point = point;
                else if (self.clicks.size() < 7)
                    self.clicks.push_back({point,false,self.activeRange,true});
            }
            const int next = self.hit(point);
            // Only formatted ranges consume pointer motion inside one hit
            // target. Keep just the newest sample at the drag cadence.
            const bool preview=next>=0 && self.hitRegions[next].preview && next==self.hovered &&
                point.x!=self.pointer.x && !self.buttonPress.held();
            if (preview) {
                self.pointer=point;
                self.hoverChanged=true;
            } else if (next != self.hovered) {
                self.hovered = next;
                self.pointer = point;
                self.hoverChanged = true;
                TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, w, 0};
                TrackMouseEvent(&track);
            }
            if (self.hoverChanged || !self.clicks.empty()) self.requestInputFrame(preview || self.activeRange!=0 || self.draggingItem);
            return 0;
        }
        case WM_MOUSELEAVE:
            self.tooltip.close();
            self.hovered = -1;
            self.pointer = {-1, -1};
            self.hoverChanged = true;
            self.requestInputFrame();
            return 0;
        case WM_WINDOWPOSCHANGED:
            if (lp && (reinterpret_cast<const WINDOWPOS*>(lp)->flags & SWP_HIDEWINDOW) &&
                self.controls && self.controls->window==w) self.controls->retire();
            break;
        case WM_DESTROY:
            if (self.controls && self.controls->window==w) self.controls->bind(nullptr);
            break;
        case WM_NCDESTROY:
            RemoveWindowSubclass(w, panelProc, id);
            break;
        }
        return DefSubclassProc(w, msg, wp, lp);
    }

    void processPointer() {
        if (!JS_IsObject(panelLayout) || (!buttonPress.pending() && !hoverChanged && clicks.empty())) return;
        panel::Value fn(context, JS_GetPropertyStr(context, panelLayout, "event"));
        auto invoke = [&](POINT pt, const char* type, uint32_t range = 0) {
            JSValue args[]{JS_NewFloat64(context, pt.x / panelScale), JS_NewFloat64(context, pt.y / panelScale), JS_NewString(context, type),JS_NewUint32(context,range)};
            panel::Value handled(context, JS_Call(context, fn.v, panelLayout, 4, args));
            JS_FreeValue(context, args[2]);
            if (JS_IsException(handled.v)) {
                panel::Value error(context, JS_GetException(context));
                return;
            }
            if (JS_IsArray(handled.v) && std::string_view(type)=="hover") {
                hint=panel::readHint(handled,panelScale,layerWidth,layerHeight);
                return;
            }
            if (userAction && JS_IsObject(handled.v)) beginField(handled);
            if (JS_ToBool(context, handled.v)) panelDirty = true;
        };
        if (buttonPress.pending()) invoke({}, "press",buttonPress.consume());
        if (hoverChanged) { invoke(pointer, "hover"); hoverChanged = false; }
        auto pending = std::move(clicks);
        clicks.clear();
        for (const auto& press : pending) {
            if (popup.active()) popup.close(context,global);
            if (press.transfer!=Transfer::none) {
                const char* type=press.transfer==Transfer::start ? "dragstart" :
                    press.transfer==Transfer::over ? "dragover" : press.transfer==Transfer::drop ? "drop" : "dragcancel";
                invoke(press.point,type,press.range);
                continue;
            }
            userAction = !press.context && !press.drag;
            if (userAction) fileGesture=dialogId;
            invoke(press.point, press.context ? "context" : press.drag ? "drag" : "click",press.range);
            userAction = false;
            if (press.context) popup.request(overlay,press.point);
            else if (!press.drag) requestPopout();
        }
    }

    void resetPointer() {
        tooltip.close();
        const auto cancelled=draggingItem ? dragSource : 0;
        draggingItem=false;
        dragSource=0;
        if (overlay && GetCapture() == overlay) ReleaseCapture();
        activeRange = 0;
        buttonPress.clear();
        hovered = -1;
        pointer = {-1, -1};
        hoverChanged = true;
        clicks.clear();
        if (cancelled) {
            clicks.push_back({dragOrigin,false,cancelled,true,Transfer::cancel});
            requestInputFrame();
        }
    }

    bool allocateBitmap(int width, int height) {
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = width;
        info.bmiHeader.biHeight = -height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        layerDc = CreateCompatibleDC(nullptr);
        if (!layerDc) return false;
        void* bits = nullptr;
        layerBitmap = CreateDIBSection(layerDc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!layerBitmap || !bits) { clearLayer(); return false; }
        previousBitmap = SelectObject(layerDc, layerBitmap);
        if (!previousBitmap || previousBitmap == HGDI_ERROR) { clearLayer(); return false; }
        pixels = static_cast<uint32_t*>(bits);
        layerWidth = width;
        layerHeight = height;
        return true;
    }

    bool createLayer(int width,int height,const wchar_t* title,bool interactive=false,bool modalInput=false) {
        if (!allocateBitmap(width, height)) return false;
        dialogInput=modalInput;
        const DWORD style=dialogInput ? WS_EX_NOREDIRECTIONBITMAP : WS_EX_LAYERED;
        overlay = CreateWindowExW(style | WS_EX_TOOLWINDOW | (interactive ? 0 : WS_EX_TRANSPARENT) | WS_EX_NOACTIVATE,
            L"Static", title, WS_POPUP, 0, 0, width, height, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!overlay) { clearLayer(); return false; }
        if (!modalInput && tickHwnd) SetPropW(overlay,panel::display::firstFrameTarget,tickHwnd);
        if (interactive && !SetWindowSubclass(overlay, panelProc, 1, reinterpret_cast<DWORD_PTR>(this))) {
            clearLayer();
            return false;
        }
        if (interactive) {
            controls = std::make_shared<panel::Controls>();
            controls->bind(overlay);
        }
        acceptsInput = interactive;
        return true;
    }

    void resetDisplay() {
        dialogFrame.close();
        const auto previous=overlay;
        const bool was=display.active();
        display.reset(overlay);
        if (was) uploadDue=true;
        if (previous!=overlay) {
            popup.replaceParent(previous,overlay);
            placement.reset();
            occlusion.destroyed();
            SetWindowRgn(overlay,nullptr,FALSE);
            if (controls) controls->bind(overlay);
        }
    }

    bool prepareDisplay(HWND client) {
        const auto previous=overlay;
        const bool idle=!keyboard && GetCapture()!=overlay && !popup.active() && !editor.window() && !pausedForList;
        uploadDue|=display.prepare(overlay,client,size_t(layerWidth)*layerHeight*4,
            !dialogId && !settingsOnly && !publisher && layerWidth<=2048 && layerHeight<=2048,acceptsInput,idle);
        if (overlay==previous) return true;
        popup.replaceParent(previous,overlay);
        placement.reset();
        occlusion.destroyed();
        if (display.active() && !SetWindowSubclass(overlay,panelProc,1,reinterpret_cast<DWORD_PTR>(this))) {
            resetDisplay();
            return false;
        }
        if (controls) controls->bind(overlay);
        if (display.active()) panelStack.replaceWindow(overlay);
        else {
            panelStack.reset();
            SetWindowRgn(overlay,nullptr,FALSE);
        }
        return true;
    }

    void clearLayer() {
        resetDisplay();
        if (publisher) publisher->hide();
        finishListAccess();
        accountSlot=false;
        panelStack.reset();
        placement.reset();
        occlusion.destroyed();
        slotBounds={};
        cancelFiles();
        editor.close();
        backdrop.close();
        setMotionTimer(false);
        returnToClient();
        endFocus();
        if (controls) controls->bind(nullptr);
        controls.reset();
        if (context) popup.close(context,global);
        resetPointer();
        acceptsInput = false;
        if (overlay) {
            RemovePropW(overlay,panel::display::firstFrameTarget);
            RemovePropW(overlay, L"BetterPhoenix.LayerClient");
            DestroyWindow(overlay);
        }
        overlay = nullptr;
        dialogInput=false;
        if (anchor && anchor->menusOnly() && !hasToasts()) anchor.reset();
        releaseBitmap();
    }

    void releaseBitmap() {
        if (layerDc && previousBitmap && previousBitmap != HGDI_ERROR) SelectObject(layerDc, previousBitmap);
        if (layerBitmap) DeleteObject(layerBitmap);
        if (layerDc) DeleteDC(layerDc);
        uploadDue=false;
        previousBitmap = nullptr;
        layerDc = nullptr;
        layerBitmap = nullptr;
        pixels = nullptr;
        layerWidth = layerHeight = 0;
        lastSprite = {};
        lastGlyphs.reset();
    }

    void hideLayer() {
        resetDisplay();
        if (publisher) publisher->hide();
        finishListAccess();
        accountSlot=false;
        if (anchor && anchor->menusOnly() && !hasToasts()) anchor.reset();
        panelStack.reset();
        placement.reset();
        cancelFiles();
        editor.close();
        backdrop.close();
        tooltip.close();
        setMotionTimer(false);
        if (animating) panelDirty = true;
        if (context) popup.close(context,global);
        if (overlay && IsWindowVisible(overlay)) { endFocus(); resetPointer(); ShowWindow(overlay, SW_HIDE); }
    }

    bool hasToasts() const { return toasts[0].active() || toasts[1].active(); }

    // A visual needs native menu geometry even if its plugin has no account
    // slot. Reuse the account observer whenever that slot is already active.
    void trackMenus(HWND client) {
        DWORD pid{};
        using Scope=panel::AccountAnchor::Scope;
        if (!client || dialogId || settingsOnly ||
            !GetWindowThreadProcessId(client,&pid) || pid==GetCurrentProcessId()) {
            anchor.reset();
            return;
        }
        if (anchor && (anchor->owns(client,pid,Scope::menus) || anchor->owns(client,pid,Scope::titlebar) ||
            (accountSlot && anchor->owns(client,pid)))) return;
        anchor=std::make_unique<panel::AccountAnchor>(client,pid,tickHwnd,kNativeLayout,Scope::menus);
    }

    void clipTransient() {
        const auto areas=anchor ? anchor->popovers() : panel::Popovers{};
        for (auto& stack:toasts)
            if (!stack.yieldToNative(areas)) stack.hide();
        if (!tooltip.yieldToNative(areas)) tooltip.close();
        if (!popup.yieldToNative(areas)) requestInputFrame();
    }

    bool applyOcclusion(const SIZE* presenting=nullptr) {
        if (!overlay) return true;
        panel::Popovers areas;
        if (anchor) {
            // The group can grow after layout and before the worker commits
            // its frame. Recheck the latest cached geometry for both paths.
            areas=accountSlot ? anchor->accountObstructions(slotBounds,presenting) : anchor->popovers();
        }
        if (pausedForList) areas.full=true;
        if (!occlusion.apply(overlay,slotBounds,areas)) { hideLayer(); return false; }
        if (pointer.x>=0 && pointer.y>=0 && occlusion.contains(pointer)) resetPointer();
        if (!presenting && IsWindowVisible(overlay)) {
            if (publisher) publisher->present(pixels,slotBounds,occlusion.cutouts(),false);
            display.present(pixels,slotBounds,occlusion.cutouts(),false);
        }
        return true;
    }

    bool presentLayer(HWND client, POINT& target, bool changed, POINT& origin, SIZE view,
                      panel::LayerMotion::Edge edge, bool front = false) {
        if (!panel::LayerMotion::rebase(client,origin,target)) { hideLayer(); return false; }
        if (!prepareDisplay(client)) { hideLayer(); return false; }
        const bool moved = placement.moved(target);
        const bool upload = changed || uploadDue;
        const bool inputOnly=display.active() || dialogInput;
        if (inputOnly) {
            RECT old{};
            if (!GetWindowRect(overlay,&old)) { hideLayer(); return false; }
            if ((old.right-old.left!=layerWidth || old.bottom-old.top!=layerHeight) &&
                !SetWindowPos(overlay,nullptr,0,0,layerWidth,layerHeight,
                    SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOOWNERZORDER)) { hideLayer(); return false; }
            if (upload) ++framesRendered;
            uploadDue=false;
        } else if (upload) {
            POINT source{};
            SIZE size{layerWidth, layerHeight};
            BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
            if (!UpdateLayeredWindow(overlay, nullptr, moved ? &target : nullptr, &size, layerDc, &source, 0, &blend, ULW_ALPHA)) {
                hideLayer();
                return false;
            }
            uploadDue=false;
            ++framesRendered;
        }
        slotEdge=edge;
        slotBounds={target.x-origin.x,target.y-origin.y,target.x-origin.x+layerWidth,target.y-origin.y+layerHeight};
        if (!accountSlot) trackMenus(client);
        if (!applyOcclusion(&view)) return false;
        if (!panel::placeLayer(overlay,client,target,moved && (inputOnly || !upload),keyboard,false,front)) { hideLayer(); return false; }
        placement.follow(overlay,client,target,origin,view,edge);
        if (dialogInput && !dialogFrame.present(overlay,client,target,origin,view,slotBounds,layerDc,
                pixels,upload,occlusion.cutouts())) {
            hideLayer();
            return false;
        }
        if (publisher) publisher->present(pixels,slotBounds,occlusion.cutouts(),upload);
        display.present(pixels,slotBounds,occlusion.cutouts(),upload);
        panelStack.presented();
        return true;
    }

    bool acceptFirstFrame(HWND layer,HANDLE tag) {
        // The message is only a hint. Validate the current channel and its
        // acknowledgement before touching either window. A resize, drag,
        // menu or active editor defers the handoff to the normal UI turn.
        if (!started || !layer || layer!=overlay || dialogId || keyboard || buttonPress.held() ||
            GetCapture()==layer || editor.window() || popup.active() || pausedForList ||
            !IsWindowVisible(layer) || IsRectEmpty(&slotBounds)) return false;
        const auto client=static_cast<HWND>(GetPropW(layer,panel::display::layerKey));
        RECT view{};
        POINT origin{};
        if (!display.firstFrame(layer,client,tag) || !IsWindowVisible(client) || IsIconic(client) ||
            !GetClientRect(client,&view) || view.right!=viewportWidth || view.bottom!=viewportHeight ||
            !ClientToScreen(client,&origin)) return false;
        // Reuse the last frame and client-relative placement. No script
        // execution, extra animation callback or pixel upload is required.
        POINT target{origin.x+slotBounds.left,origin.y+slotBounds.top};
        if (!presentLayer(client,target,false,origin,{view.right,view.bottom},slotEdge)) {
            panelDirty=uploadDue=true;
            return false;
        }
        return display.active();
    }

    enum class SpriteState { Absent, Hidden, Visible };
    SpriteState spriteFrame(int width, int height, sprite::Frame& frame, POINT& position) {
        budget(10);
        auto fail = [&] {
            if (JS_HasException(context)) JS_FreeValue(context, JS_GetException(context));
            return SpriteState::Hidden;
        };
        panel::Value layout(context, JS_GetPropertyStr(context, tree, "spriteLayout"));
        if (!JS_IsFunction(context, layout.v)) return fail();
        JSValue args[]{JS_NewInt32(context, sheetWidth), JS_NewInt32(context, sheetHeight),
                       JS_NewInt32(context, width), JS_NewInt32(context, height)};
        panel::Value result(context, JS_Call(context, layout.v, tree, 4, args));
        if (JS_IsUndefined(result.v)) return SpriteState::Absent;
        if (!JS_IsArray(result.v)) return fail();
        int32_t values[10]{};
        for (uint32_t i = 0; i < std::size(values); ++i) {
            panel::Value field(context, JS_GetPropertyUint32(context, result.v, i));
            if (!JS_IsNumber(field.v) || JS_ToInt32(context, &values[i], field.v) < 0) return fail();
        }
        frame = {values[0], values[1], values[2], values[3], values[4], values[5], values[6], values[7]};
        position = {values[8], values[9]};
        return frame.valid() ? SpriteState::Visible : SpriteState::Hidden;
    }

    void presentSprite(HWND client, POINT origin, int width, int height) {
        sprite::Frame frame;
        POINT position{};
        if (!client || spriteFrame(width, height, frame, position) != SpriteState::Visible ||
            width < frame.width || height < frame.height) {
            hideLayer();
            return;
        }
        if (!overlay) {
            if (!createLayer(frame.width, frame.height, L"BetterPhoenix.Sprite")) return;
        } else if (layerWidth != frame.width || layerHeight != frame.height) {
            releaseBitmap();
            if (!allocateBitmap(frame.width, frame.height)) { clearLayer(); return; }
        }
        POINT target{origin.x + std::clamp<LONG>(position.x, 0, width - frame.width),
                     origin.y + std::clamp<LONG>(position.y, 0, height - frame.height)};
        const bool changed = lastSprite != frame;
        if (changed) frame.paint(sheet, sheetWidth, sheetHeight, reinterpret_cast<uint8_t*>(pixels), true);
        if (presentLayer(client,target,changed,origin,{width,height},panel::LayerMotion::Edge::origin)) lastSprite=frame;
    }
    bool started = false, hadEventTurn = false;
    unsigned long long ticks = 0;
    unsigned long long framesRendered = 0;
    std::deque<std::string> log;
    size_t logBytes = 0;
    LogBudget logBudget;
    struct Timer {
        unsigned long long id;
        JSValue callback;
        std::chrono::steady_clock::time_point due;
        std::chrono::milliseconds interval;
    };
    void runTimers(std::wstring& error);
    JSValue settle(JSValue returned, std::wstring& error, bool wantResult=false);
    std::vector<Timer> timers;
    unsigned long long nextTimerId = 1;
    addon::Values storage, saved;
    std::filesystem::path workspace;
    uint32_t requestedData=0;
    std::wstring owner, notice;
    bool dirty = false, accepted = false;
    ULONGLONG nextFlush = 0;
    // Keep normal record limits. Blob chunks and their index change in one
    // operation so a failed transaction cannot leave a half-written image.
    bool storeDatabase(const std::string& key,const std::string& index,const std::string& data) {
        if (!key.starts_with("I") || key.size()>addon::maxKey || index.size()>addon::maxValue ||
            data.size()>addon::maxBytes) return false;
        if (data.empty() && !storage.contains("B0:"+key)) return store(key,index);
        auto next=storage;
        next[key]=index;
        constexpr size_t chunks=(addon::maxBytes+addon::maxValue-1)/addon::maxValue;
        for (size_t i=0;i<chunks;++i) {
            const auto id="B"+std::to_string(i)+":"+key;
            const auto start=i*addon::maxValue;
            if (start>=data.size()) next.erase(id);
            else {
                if (id.size()>addon::maxKey) return false;
                next[id]=data.substr(start,addon::maxValue);
            }
        }
        if (next.size()>addon::maxEntries) return false;
        size_t total{};
        for (const auto& [k,v]:next) total+=k.size()+v.size();
        if (total>addon::maxBytes) return false;
        if (storage!=next) { storage.swap(next); dirty=true; }
        return true;
    }
    bool store(const std::string& key, const std::string& value) {
        if (key.size() > addon::maxKey || value.size() > addon::maxValue) return false;
        const auto found = storage.find(key);
        if (found != storage.end() && found->second == value) return true;
        if (storage.size() >= addon::maxEntries && found == storage.end()) return false;
        size_t total = key.size() + value.size();
        for (const auto& [k, v] : storage)
            if (k != key) total += k.size() + v.size();
        if (total > addon::maxBytes) return false;
        storage[key] = value;
        dirty = true;
        return true;
    }
    // BD lifecycle: module.exports captured when it is an object with
    // function-typed start/stop members; retained beyond the eval scope.
    JSValue panelLayout = JS_UNDEFINED;
    PanelAppearance appearance;
    bool appearancePending = false;
    bool watchControls=false, controlsPending=false, watchNavigation=false;
    HWND pendingNavigation{};
    bool publishAppearance();
    JSValue userCss = JS_UNDEFINED;
    JSValue cleanup = JS_UNDEFINED;
    bool clientFocused=false,clientVisible=false;
    bool publishWindow(HWND client,bool visible);
    int reportedWidth=800,reportedHeight=600;
    bool watchMotion=false,observedMotion=false;
    bool styleSourceDirty=false;
    RelativeRounding requestedRounding{};
    ULONGLONG checkMotionAt=0;
    JSValue lifecycle = JS_UNDEFINED;
    bool hasLifecycle = false;
    bool settingsOnly = false, requestedDialog = false, libraryEditor = false;
    bool betterDiscord = false;
};

JsCompatRuntime* JsCompatRuntime::fromContext(JSContext* ctx) {
    auto it = registry().byContext.find(ctx);
    return it == registry().byContext.end() ? nullptr : it->second;
}

panel::RadialCache* panel::radialCache(JSContext* ctx) {
    auto* owner=JsCompatRuntime::fromContext(ctx);
    if (!owner) return nullptr;
    auto& cache=owner->impl()->radial;
    if (!cache) cache=std::make_unique<panel::RadialCache>();
    return cache.get();
}

// Hand the trusted layout its own plugin's private image resolver.
// Non-plugin layout contexts have no URL namespace.
JSValue panel::pictureLoader(JSContext* ctx) {
    auto* owner=JsCompatRuntime::fromContext(ctx);
    if (!owner || !JS_IsFunction(ctx,owner->impl()->cleanup)) return JS_UNDEFINED;
    return JS_GetPropertyStr(ctx,owner->impl()->cleanup,"image");
}

// The OS occasionally pauses while resolving fonts. Only charge the
// measured GDI+ section, after converting all JS arguments, to this small
// separate allowance. Neither callbacks nor arbitrary JS get extra time.
void panel::accountTextTime(JSContext* ctx,std::chrono::steady_clock::duration elapsed) {
    auto* runtime=JsCompatRuntime::fromContext(ctx);
    if (!runtime) return;
    auto* state=runtime->impl();
    state->deadline+=state->textTime.add(std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed));
}

// A new Quick CSS revision can contain 1,024 selectors. Parse it once per
// layout under a separate deadline. Plugin CSS, layout and input retain
// their normal limits, including when a plugin replaces its own styles.
bool panel::prepareOverrides(JSContext* ctx, JSValue renderer, JSValue css) {
    Value previous(ctx, JS_GetPropertyStr(ctx,renderer,"preparedCss"));
    if (JS_IsException(previous.v)) return false;
    if (JS_IsStrictEqual(ctx,previous.v,css)) return true;
    auto* runtime=JsCompatRuntime::fromContext(ctx);
    if (!runtime) return false;
    Value prepare(ctx, JS_GetPropertyStr(ctx,renderer,"prepare"));
    if (JS_IsException(prepare.v)) return false;
    auto* state=runtime->impl();
    state->budget(200);
    Value result(ctx, JS_Call(ctx,prepare.v,renderer,1,&css));
    state->budget(50,state->dialogId!=0);
    return !JS_IsException(result.v);
}

void JsCompatRuntime::setPanelAppearance(const PanelAppearance& appearance) {
    auto* i=impl_;
    if (!appearance.valid() || i->appearance==appearance) return;
    if (i->appearance.mode!=appearance.mode || i->appearance.appliedMode!=appearance.appliedMode)
        i->styleSourceDirty=true;
    i->appearance=appearance;
    i->appearancePending=true;
    if (!i->started) return;
    // User callbacks run on the next worker turn, never while the parent
    // publishes a style revision. Coalesce changes before the next frame.
    i->panelDirty=true;
    for (auto& stack:i->toasts) stack.invalidate();
    i->requestInputFrame();
}

static bool visibleClient(HWND client) {
    if (!client || !IsWindow(client) || !IsWindowVisible(client) || IsIconic(client)) return false;
    DWORD cloaked{};
    return FAILED(DwmGetWindowAttribute(client,DWMWA_CLOAKED,&cloaked,sizeof(cloaked))) || !cloaked;
}

bool JsCompatRuntime::Impl::publishWindow(HWND client,bool visible) {
    const auto foreground=visible ? GetForegroundWindow() : nullptr;
    const bool focused=foreground && (foreground==client || foreground==overlay || foreground==editor.window());
    if ((visible==clientVisible && focused==clientFocused) || !JS_IsFunction(context,cleanup)) return true;
    budget(50);
    panel::Value callback(context,JS_GetPropertyStr(context,cleanup,"windowState"));
    JSValue args[]{JS_NewBool(context,visible),JS_NewBool(context,focused)};
    panel::Value result(context,JS_Call(context,callback.v,JS_UNDEFINED,2,args));
    if (JS_IsException(result.v)) {
        JS_FreeValue(context,JS_GetException(context));
        return false;
    }
    clientFocused=focused;
    clientVisible=visible;
    panelDirty=true;
    return true;
}

bool JsCompatRuntime::Impl::publishAppearance() {
    if (!JS_IsFunction(context,cleanup) || !appearance.valid()) return false;
    const auto failed=[&]{
        if (JS_HasException(context)) JS_FreeValue(context,JS_GetException(context));
        return false;
    };
    panel::Value fn(context,JS_GetPropertyStr(context,cleanup,"appearance"));
    if (JS_IsException(fn.v)) return failed();
    const auto mode=PanelAppearance::names[appearance.mode];
    panel::Value name(context,JS_NewStringLen(context,mode.data(),mode.size()));
    if (JS_IsException(name.v)) return failed();
    panel::Value colors(context,appearance.hasColors ? JS_NewObject(context) : JS_UNDEFINED);
    if (JS_IsException(colors.v)) return failed();
    if (appearance.hasColors)
        for (size_t n=0;n<appearance.keys.size();++n)
            if (JS_SetPropertyStr(context,colors.v,appearance.keys[n].data(),
                JS_NewUint32(context,appearance.colors[n]))<0) return failed();
    panel::Value gradient(context,appearance.gradient.front()
        ? JS_NewString(context,appearance.gradient.data()) : JS_NULL);
    if (JS_IsException(gradient.v)) return failed();
    static_assert(std::size(bp::css::paletteAliases)==PanelAppearance::keys.size());
    panel::Value tokens(context,appearance.custom ? JS_NewObject(context) : JS_UNDEFINED);
    panel::Value overrides(context,appearance.overrides ? JS_NewObject(context) : JS_UNDEFINED);
    if (JS_IsException(tokens.v) || JS_IsException(overrides.v)) return failed();
    if (appearance.custom) {
        for (size_t slot=0;slot<appearance.colors.size();++slot) {
            if (!(appearance.custom & (1u<<slot))) continue;
            char text[10]{};
            std::snprintf(text,sizeof(text),"#%06x%02x",static_cast<unsigned>(appearance.colors[slot]),
                          static_cast<unsigned>(appearance.alpha[slot]));
            panel::Value ink(context,JS_NewStringLen(context,text,appearance.alpha[slot]==255 ? 7 : 9));
            if (JS_IsException(ink.v)) return failed();
            for (const auto* alias:bp::css::paletteAliases[slot]) {
                if (JS_SetPropertyStr(context,tokens.v,alias,JS_DupValue(context,ink.v))<0) return failed();
                if ((appearance.overrides & (1u<<slot)) &&
                    JS_SetPropertyStr(context,overrides.v,alias,JS_DupValue(context,ink.v))<0) return failed();
            }
        }
    }
    JSValueConst args[]={name.v,colors.v,gradient.v,tokens.v,overrides.v,
        JS_NewInt32(context,static_cast<int>(appearance.rounding))};
    appearancePending=false;
    panel::Value result(context,JS_Call(context,fn.v,cleanup,static_cast<int>(std::size(args)),args));
    return !JS_IsException(result.v) || failed();
}

panel_inspection::Snapshot JsCompatRuntime::inspectStyles() {
    using panel_inspection::Snapshot;
    auto* i=impl_;
    if (!i || !nativePanel_ || !i->context || !i->sheet.empty() || !overlayVisible()) return {};
    Snapshot out{};
    out.state=Snapshot::pending;
    if (i->interrupted || !JS_IsObject(i->panelLayout) || !JS_IsString(i->userCss)) return out;
    i->budget(120);
    auto* ctx=i->context;
    size_t length{};
    const auto* source=JS_ToCStringLen(ctx,&length,i->userCss);
    if (!source) { JS_FreeValue(ctx,JS_GetException(ctx)); return out; }
    out.sheet=panel_inspection::revision(std::string_view(source,length));
    JS_FreeCString(ctx,source);
    panel::Value inspect(ctx,JS_GetPropertyStr(ctx,i->panelLayout,"inspect"));
    if (!JS_IsFunction(ctx,inspect.v)) return out;
    panel::Value result(ctx,JS_Call(ctx,inspect.v,i->panelLayout,1,&i->userCss));
    if (JS_IsException(result.v)) { JS_FreeValue(ctx,JS_GetException(ctx)); return out; }
    if (JS_IsNull(result.v) || JS_IsUndefined(result.v)) return out;
    size_t bytes{};
    const auto* data=JS_GetArrayBuffer(ctx,&bytes,result.v);
    if (!data) { JS_FreeValue(ctx,JS_GetException(ctx)); return out; }
    if (!bytes || bytes>sizeof(out.matches) || bytes%sizeof(uint16_t)) return out;
    std::memcpy(out.matches.data(),data,bytes);
    out.size=static_cast<unsigned>(bytes/sizeof(uint16_t));
    out.state=Snapshot::ready;
    return out;
}

bool JsCompatRuntime::wantsNavigation() const {
    const auto* i=impl_;
    return i && i->watchNavigation && i->context && i->started && !i->interrupted && !i->settingsOnly;
}
void JsCompatRuntime::navigationChanged(HWND client) {
    if (!client || !wantsNavigation()) return;
    impl_->pendingNavigation=client;
    impl_->requestInputFrame();
}

void JsCompatRuntime::controlsChanged() {
    auto* i=impl_;
    if (!i->watchControls || !i->context || i->interrupted || !i->started || i->controlsPending) return;
    i->controlsPending=true;
    i->requestInputFrame();
}

void JsCompatRuntime::setPanelCss(const std::string& css) {
    auto* i=impl_;
    if (!i->context || !nativePanel_ || i->interrupted) return;
    // Hold one string per revision. Keep it out of the plugin's DOM and storage.
    JSValue next=css.empty() ? JS_UNDEFINED : JS_NewStringLen(i->context,css.data(),css.size());
    if (JS_IsException(next)) {
        JS_FreeValue(i->context,JS_GetException(i->context));
        lastError_=L"Could not apply plugin styles.";
        return;
    }
    JS_FreeValue(i->context,i->userCss);
    i->userCss=next;
    for (auto& stack:i->toasts) stack.invalidate();
    i->panelDirty=true;
    i->requestInputFrame();
}

VisualState JsCompatRuntime::visuals(HWND client) const {
    const auto* i=impl_;
    if (!i || !client) return VisualState::none;
    auto result=visibleLayer(i->overlay,client,panel::display::layerKey,
        i->dialogInput ? i->dialogFrame.active() : i->display.active());
    for (const auto& stack:i->toasts) result=combineVisuals(result,stack.visuals(client));
    return result;
}

HWND JsCompatRuntime::keyboardPanel() const {
    auto* i=impl_;
    return i && i->controls && !i->controls->items.empty() && IsWindowVisible(i->overlay) ? i->overlay : nullptr;
}

bool JsCompatRuntime::timedOut() const { return impl_->interrupted; }
unsigned long long JsCompatRuntime::tickCount() const { return impl_->ticks; }
unsigned long long JsCompatRuntime::framesRendered() const { return impl_->framesRendered; }

std::wstring JsCompatRuntime::styleValue(const char* key) const {
    if (!impl_->context || !JS_IsObject(impl_->tree)) return {};
    return readStyleString(impl_->context, impl_->spriteStyle().v, key);
}

bool JsCompatRuntime::overlayVisible() const {
    return impl_->overlay != nullptr && IsWindowVisible(impl_->overlay) != FALSE;
}


const std::deque<std::string>& JsCompatRuntime::pluginLog() const { return impl_->log; }

static JSValue bpPerformanceNow(JSContext* ctx, JSValueConst, int, JSValueConst*) {
    auto* owner=JsCompatRuntime::fromContext(ctx);
    if (!owner) return JS_ThrowInternalError(ctx,"performance.now: unknown runtime context");
    return JS_NewFloat64(ctx,owner->impl()->frameClock());
}

// Only this worker’s active native input can service a range request.
static JSValue bpSetFieldRange(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    auto* self=JsCompatRuntime::fromContext(ctx);
    if (!self || !self->impl()->dialogId || argc!=4 || !JS_IsNumber(argv[0]) ||
        !JS_IsNumber(argv[1]) || !JS_IsNumber(argv[2]) || !JS_IsBool(argv[3])) return JS_NULL;
    uint32_t id{},start{},end{};
    if (JS_ToUint32(ctx,&id,argv[0])<0 || JS_ToUint32(ctx,&start,argv[1])<0 ||
        JS_ToUint32(ctx,&end,argv[2])<0) return JS_EXCEPTION;
    try {
        auto selection=self->impl()->editor.setSelection(id,start,end,JS_ToBool(ctx,argv[3])!=0);
        if (!selection || selection->control!=id) return JS_NULL;
        JSValue result=JS_NewArray(ctx);
        if (JS_IsException(result)) return result;
        panel::Value text(ctx,JS_NewStringUTF16(ctx,
            reinterpret_cast<const uint16_t*>(selection->text.data()),selection->text.size()));
        if (JS_IsException(text.v) ||
            JS_SetPropertyUint32(ctx,result,0,JS_NewUint32(ctx,selection->start))<0 ||
            JS_SetPropertyUint32(ctx,result,1,JS_DupValue(ctx,text.v))<0) {
            JS_FreeValue(ctx,result);
            return JS_EXCEPTION;
        }
        return result;
    } catch (...) { return JS_ThrowInternalError(ctx,"Could not select text in the active field"); }
}

static JSValue bpRequestAnimationFrame(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    auto* self = JsCompatRuntime::fromContext(ctx);
    if (!self) return JS_ThrowInternalError(ctx, "requestAnimationFrame: unknown runtime context");
    if (argc < 1 || !JS_IsFunction(ctx, argv[0])) return JS_ThrowTypeError(ctx, "requestAnimationFrame expects a function");
    auto& state = *self->impl();
    if (state.frames.size() >= 4096) return JS_ThrowRangeError(ctx, "Too many pending animation callbacks");
    const auto id = ++state.nextFrame;
    state.frames.push_back({id, JS_DupValue(ctx, argv[0])});
    if (state.frames.size()==1 && state.overlay && IsWindowVisible(state.overlay)) state.setMotionTimer(true);
    return JS_NewUint32(ctx, id);
}

static JSValue bpCancelAnimationFrame(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    auto* self = JsCompatRuntime::fromContext(ctx);
    if (!self || argc < 1) return JS_UNDEFINED;
    uint32_t id = 0;
    if (JS_ToUint32(ctx, &id, argv[0]) < 0) return JS_EXCEPTION;
    auto& frames = self->impl()->frames;
    auto found = std::find_if(frames.begin(), frames.end(), [id](const auto& f) { return f.id == id; });
    if (found != frames.end()) {
        JS_FreeValue(ctx, found->callback);
        frames.erase(found);
        if (frames.empty() && !self->impl()->animating) self->impl()->setMotionTimer(false);
    }
    return JS_UNDEFINED;
}

void JsCompatRuntime::setAnimationClock(std::function<double()> now) {
    impl_->animationClock = std::move(now);
}

bool JsCompatRuntime::copySubmittedLayer(std::vector<uint8_t>& bgra,int& width,int& height) const {
    const auto* layer=impl_;
    if (!layer || !layer->pixels || !layer->framesRendered || layer->uploadDue ||
        layer->layerWidth<=0 || layer->layerHeight<=0 || !overlayVisible() ||
        GetWindowThreadProcessId(layer->overlay,nullptr)!=GetCurrentThreadId()) return false;
    width=layer->layerWidth;
    height=layer->layerHeight;
    const auto* data=reinterpret_cast<const uint8_t*>(layer->pixels);
    bgra.assign(data,data+static_cast<size_t>(width)*height*4);
    return true;
}

bool JsCompatRuntime::animationPending() const {
    return impl_->animating || impl_->motionTimer || !impl_->frames.empty();
}

bool JsCompatRuntime::prefersReducedMotion() const {
    return motionPreference_ ? motionPreference_() : panel::reducedMotion();
}

// Observe Windows animation changes only while a query is subscribed.
// This is driven by existing worker turns, with no additional idle timer.
static JSValue bpWatchMotion(JSContext* ctx,JSValueConst,int argc,JSValueConst* argv) {
    auto* runtime=JsCompatRuntime::fromContext(ctx);
    if (auto* state=runtime ? runtime->impl() : nullptr) {
        state->watchMotion=argc>0 && JS_ToBool(ctx,argv[0])>0;
        if (state->watchMotion) {
            state->observedMotion=runtime->prefersReducedMotion();
            state->checkMotionAt=GetTickCount64()+1000;
        }
    }
    return JS_UNDEFINED;
}

static JSValue bpMatchMedia(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    size_t length{};
    const char* raw = argc ? JS_ToCStringLen(ctx, &length, argv[0]) : nullptr;
    if (argc && !raw) return JS_EXCEPTION;
    std::string query;
    if (raw && length <= 512) {
        for (size_t n = 0; n < length; ++n) {
            const char c = raw[n];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f') continue;
            query += c >= 'A' && c <= 'Z' ? static_cast<char>(c + 'a' - 'A') : c;
        }
    }
    JSValue media = JS_NewStringLen(ctx, raw ? raw : "", length);
    if (raw) JS_FreeCString(ctx, raw);
    const auto* runtime = JsCompatRuntime::fromContext(ctx);
    const bool reduced = runtime ? runtime->prefersReducedMotion() : panel::reducedMotion();
    const bool matches = query == "(prefers-reduced-motion:no-preference)" ? !reduced :
        reduced && (query == "(prefers-reduced-motion:reduce)" || query == "(prefers-reduced-motion)");
    JSValue result = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, result, "media", media);
    JS_SetPropertyStr(ctx, result, "matches", JS_NewBool(ctx, matches));
    return result;
}



static JSValue bpAddEventListener(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    if (argc < 2) return JS_ThrowTypeError(ctx, "Missing argument");
    auto* self = JsCompatRuntime::fromContext(ctx);
    if (!self) return JS_ThrowInternalError(ctx, "addEventListener: unknown runtime context");
    const char* name = JS_ToCString(ctx, argv[0]);
    if (name && strcmp(name, "mousemove") == 0) {
        if (!JS_IsFunction(ctx, argv[1])) {
            if (name) JS_FreeCString(ctx, name);
            return JS_ThrowTypeError(ctx, "addEventListener(\"mousemove\") expects a function");
        }
        JS_DupValue(ctx, (JSValue)argv[1]);
        JS_FreeValue(ctx, self->impl()->mouseCallback);
        self->impl()->mouseCallback = argv[1];
        self->impl()->viewportPointer.reset();
    }
    if (name) JS_FreeCString(ctx, name);
    return JS_UNDEFINED;
}

static JSValue bpRemoveEventListener(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    auto* self = JsCompatRuntime::fromContext(ctx);
    if (!self || argc < 2) return JS_UNDEFINED;
    auto& callback = self->impl()->mouseCallback;
    if (JS_IsStrictEqual(ctx,callback,argv[1])) {
        JS_FreeValue(ctx,callback);
        callback = JS_UNDEFINED;
        self->impl()->viewportPointer.reset();
    }
    return JS_UNDEFINED;
}

// ---------------------------------------------------------------------------
// The shared JS prototype in addon_dom.inc implements tree mutations.

static JSValue bpCreateRealElement(JSContext* ctx, JSValueConst doc, const char* tag) {
    JSValue element = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, element, "nodeType", JS_NewInt32(ctx, 1));
    JS_SetPropertyStr(ctx, element, "tagName", JS_NewString(ctx, tag));
    JS_SetPropertyStr(ctx, element, "nodeName", JS_NewString(ctx, tag));
    JS_SetPropertyStr(ctx, element, "childNodes", JS_NewArray(ctx));
    JS_SetPropertyStr(ctx, element, "parentNode", JS_NULL);
    JS_SetPropertyStr(ctx, element, "ownerDocument", JS_DupValue(ctx, doc));
    return element;
}

static JSValue bpCreateElementV2(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    auto* self = JsCompatRuntime::fromContext(ctx);
    if (!self) return JS_ThrowInternalError(ctx, "createElement: unknown runtime context");
    std::string tag = "DIV";
    if (argc >= 1) {
        const char* name = JS_ToCString(ctx, argv[0]);
        if (name) { tag = name; JS_FreeCString(ctx, name); }
    }
    // Uppercase the tag like the DOM does.
    for (char& c : tag) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    JSValue doc = JS_GetPropertyStr(ctx, self->impl()->global, "document");
    JSValue element = bpCreateRealElement(ctx, doc, tag.c_str());
    JS_FreeValue(ctx, doc);
    return element;
}

// console.* shares one per-worker budget with the compatibility loggers.
struct ConsoleLevel {
    const char* name;
    LogBudget::Group group;
};
static constexpr ConsoleLevel kConsoleLevels[] = {
    {"log", LogBudget::Group::message},
    {"warn", LogBudget::Group::warning},
    {"error", LogBudget::Group::error},
    {"info", LogBudget::Group::message},
    {"debug", LogBudget::Group::message}
};
template <int Idx>
static JSValue bpConsoleMethodMagic(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv, int) {
    auto* self = JsCompatRuntime::fromContext(ctx);
    if (!self) return JS_UNDEFINED;
    auto& state = *self->impl();
    constexpr auto level = kConsoleLevels[Idx];
    const auto decision = state.logBudget.take(level.group, LogBudget::Clock::now());
    if (decision == LogBudget::Decision::omit) return JS_UNDEFINED;
    constexpr size_t limit = 4096;
    std::string line = level.name;
    line += ": ";
    if (decision == LogBudget::Decision::notice) {
        line += "[BetterPhoenix] Rate limit reached. Additional ";
        line += level.group == LogBudget::Group::message ? "log messages" :
                level.group == LogBudget::Group::warning ? "warnings" : "errors";
        line += " skipped for the rest of this second.";
        argc = 0;
    }
    for (int i = 0; i < argc && line.size() < limit; ++i) {
        if (i) line += ' ';
        size_t length = 0;
        const char* text = JS_ToCStringLen(ctx, &length, argv[i]);
        if (!text) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            line.append("?", (std::min)(size_t{1}, limit - line.size()));
            continue;
        }
        size_t count = (std::min)(length, limit - line.size());
        while (count && count < length && (static_cast<unsigned char>(text[count]) & 0xc0) == 0x80) --count;
        line.append(text, count);
        JS_FreeCString(ctx, text);
        if (count < length) break;
    }
    // A line cannot terminate the IPC string or start another log record.
    for (char& ch : line) if (static_cast<unsigned char>(ch) < 32) ch = ' ';
    const size_t bytes = line.size() + 2;
    while (state.log.size() >= 256 || state.logBytes + bytes > 60 * 1024) {
        state.logBytes -= state.log.front().size() + 2;
        state.log.pop_front();
    }
    state.logBytes += bytes;
    state.log.push_back(std::move(line));
    return JS_UNDEFINED;
}

// Use elapsed time for deadlines. Extra input, render or test ticks must
// never move time forward or flush a debounced callback early.
static JSValue bpScheduleTimer(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv, bool repeat) {
    auto* self = JsCompatRuntime::fromContext(ctx);
    if (!self) return JS_ThrowInternalError(ctx, "timer: unknown runtime context");
    if (argc < 1 || !JS_IsFunction(ctx, argv[0])) return JS_ThrowTypeError(ctx, "timer expects a callback function");
    int32_t delay = 0;
    if (argc >= 2 && JS_ToInt32(ctx, &delay, argv[1]) < 0) return JS_EXCEPTION;
    const auto wait = std::chrono::milliseconds(std::max(0,delay));
    auto* i = self->impl();
    if (i->timers.size() >= 4096) return JS_ThrowRangeError(ctx, "Too many pending timers");
    const auto period = repeat ? std::max(wait,std::chrono::milliseconds(1)) : std::chrono::milliseconds(0);
    JS_DupValue(ctx, argv[0]);
    i->timers.push_back({ i->nextTimerId++, argv[0], std::chrono::steady_clock::now() + wait, period });
    return JS_NewInt64(ctx, (int64_t)i->nextTimerId - 1);
}


static JSValue bpSetTimeout(JSContext* ctx, JSValueConst t, int n, JSValueConst* a) { return bpScheduleTimer(ctx, t, n, a, false); }
static JSValue bpSetInterval(JSContext* ctx, JSValueConst t, int n, JSValueConst* a) { return bpScheduleTimer(ctx, t, n, a, true); }

static JSValue bpClearTimer(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    auto* self = JsCompatRuntime::fromContext(ctx);
    if (!self || argc == 0) return JS_UNDEFINED;
    int64_t id = 0;
    if (JS_ToInt64(ctx, &id, argv[0]) < 0) return JS_EXCEPTION;
    auto& timers = self->impl()->timers;
    const auto it = std::find_if(timers.begin(), timers.end(),
        [id](const auto& timer) { return timer.id == static_cast<unsigned long long>(id); });
    if (it != timers.end()) {
        JS_FreeValue(ctx, it->callback);
        timers.erase(it);
    }
    return JS_UNDEFINED;
}

// Native bindings are captured by the installed API, never exported separately.
static bool readString(JSContext* ctx, JSValueConst v, std::string& out) {
    size_t n = 0;
    const char* bytes = JS_ToCStringLen(ctx, &n, v);
    if (!bytes) return false;
    out.assign(bytes, n);
    JS_FreeCString(ctx, bytes);
    return true;
}
static JSValue storageRead(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    auto* self = JsCompatRuntime::fromContext(ctx);
    if (!self || argc < 1) return JS_ThrowTypeError(ctx, "Missing key");
    std::string key;
    if (!readString(ctx, argv[0], key)) return JS_EXCEPTION;
    auto& values = self->impl()->storage;
    const auto entry = values.find(key);
    if (entry == values.end()) return JS_UNDEFINED;
    return JS_NewStringLen(ctx, entry->second.data(), entry->second.size());
}

static JSValue storageWrite(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    auto* self = JsCompatRuntime::fromContext(ctx);
    if (!self || argc < 1) return JS_ThrowTypeError(ctx, "Missing key");
    std::string key, value;
    if (!readString(ctx, argv[0], key)) return JS_EXCEPTION;
    auto* state = self->impl();
    if (argc == 1) {
        if (state->storage.erase(key)) state->dirty = true;
    } else {
        if (!readString(ctx, argv[1], value)) return JS_EXCEPTION;
        if (argc==3) {
            std::string bytes;
            if (!readString(ctx,argv[2],bytes)) return JS_EXCEPTION;
            try {
                if (!state->storeDatabase(key,value,bytes)) return JS_ThrowRangeError(ctx,"Plugin storage limit reached");
            } catch (...) { return JS_ThrowOutOfMemory(ctx); }
        } else if (!state->store(key, value)) return JS_ThrowRangeError(ctx, "Plugin storage limit reached");
    }
    return JS_UNDEFINED;
}

static JSValue storageKeys(JSContext* ctx, JSValueConst, int, JSValueConst*) {
    auto* self = JsCompatRuntime::fromContext(ctx);
    if (!self) return JS_EXCEPTION;
    JSValue result = JS_NewArray(ctx);
    uint32_t index = 0;
    for (const auto& [key, value] : self->impl()->storage)
        if (!key.empty() && key.front() == 'L')
            JS_SetPropertyUint32(ctx, result, index++, JS_NewStringLen(ctx, key.data() + 1, key.size() - 1));
    return result;
}

static JSValue pluginCatalogQuery(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    auto* self = JsCompatRuntime::fromContext(ctx);
    const PluginCatalog* catalog = !self ? nullptr :
        (argc > 1 && JS_ToBool(ctx, argv[1]) ? self->themeCatalog() : self->pluginCatalog());
    uint32_t seen{};
    if (!catalog || (argc && JS_IsNumber(argv[0]) && !JS_ToUint32(ctx, &seen, argv[0]) &&
            seen == catalog->revision)) return JS_UNDEFINED;
    JSValue result = JS_NewArray(ctx);
    if (JS_IsException(result)) return JS_EXCEPTION;
    const auto fail = [&]() {
        JS_FreeValue(ctx, result);
        return JS_EXCEPTION;
    };
    if (JS_SetPropertyStr(ctx, result, "revision", JS_NewUint32(ctx, catalog->revision)) < 0) return fail();
    uint32_t index = 0;
    for (const auto& entry : catalog->entries) {
        JSValue row = JS_NewObject(ctx);
        if (JS_IsException(row)) return fail();
        const auto field = [&](const char* key, const std::string& value) {
            JSValue text = JS_NewStringLen(ctx, value.data(), value.size());
            return !JS_IsException(text) && JS_DefinePropertyValueStr(ctx, row, key, text, JS_PROP_C_W_E) >= 0;
        };
        if (!field("id", entry.id) || !field("name", entry.name) ||
            (!entry.filename.empty() && !field("filename", entry.filename)) ||
            !field("version", entry.version) || !field("author", entry.author) ||
            !field("description", entry.description)) {
            JS_FreeValue(ctx, row);
            return fail();
        }
        if (JS_SetPropertyUint32(ctx, result, index++, row) < 0) return fail();
    }
    return result;
}

static JSValue requestPlugin(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    auto* self=JsCompatRuntime::fromContext(ctx);
    std::string id;
    uint32_t op{};
    if (!self || argc!=2 || !JS_IsString(argv[0]) || !JS_IsNumber(argv[1]) ||
        !readString(ctx,argv[0],id) || JS_ToUint32(ctx,&op,argv[1]) || op<1 || op>3) return JS_FALSE;
    return JS_NewBool(ctx,self->requestPlugin(id,static_cast<PluginAction>(op)));
}

// Only the switch crosses this boundary. The stylesheet stays in the profile.
static JSValue quickCssSwitch(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    auto* self = JsCompatRuntime::fromContext(ctx);
    auto* themes = self ? self->themeCatalog() : nullptr;
    if (!themes) return argc ? JS_FALSE : JS_UNDEFINED;
    if (!argc) return JS_NewBool(ctx, themes->useQuickCss);
    if (argc != 1 || !JS_IsBool(argv[0]) || self->settingsOnly() || !self->impl()->userAction)
        return JS_FALSE;
    self->impl()->userAction = false;
    self->impl()->fileGesture = 0;
    themes->setQuickCss(JS_ToBool(ctx, argv[0]) != 0);
    return JS_TRUE;
}

static JSValue themeAction(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    auto* self = JsCompatRuntime::fromContext(ctx);
    auto* themes = self ? self->themeCatalog() : nullptr;
    uint32_t revision{}, index{}, action{};
    if (!themes || argc != 3 || !JS_IsNumber(argv[0]) || !JS_IsNumber(argv[1]) || !JS_IsNumber(argv[2]))
        return JS_FALSE;
    if (JS_ToUint32(ctx, &revision, argv[0]) || JS_ToUint32(ctx, &index, argv[1]) ||
        JS_ToUint32(ctx, &action, argv[2])) return JS_EXCEPTION;
    return JS_NewBool(ctx, themes->revision == revision && themes->update(index, action));
}

static JSValue pluginEnabledQuery(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    auto* self = JsCompatRuntime::fromContext(ctx);
    if (!self || !argc || !JS_IsString(argv[0])) return JS_FALSE;
    std::string key;
    if (!readString(ctx, argv[0], key)) return JS_EXCEPTION;
    return JS_NewBool(ctx, !key.empty() && key.size() <= 1024 && key.find('\0') == std::string::npos &&
        self->pluginEnabled(key));
}

static JSValue notifyHost(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    auto* self = JsCompatRuntime::fromContext(ctx);
    if (!self || argc!=3) return JS_ThrowTypeError(ctx, "Invalid toast");
    auto& stack=self->impl()->toasts[JS_ToBool(ctx,argv[1]) ? 1 : 0];
    if (JS_IsUndefined(argv[0])) {
        stack.change(ctx,argv[2]);
        return JS_UNDEFINED;
    }
    std::string text;
    if (!readString(ctx, argv[0], text)) return JS_EXCEPTION;
    if (text.size() > 512) return JS_ThrowRangeError(ctx, "Notice exceeds 512 UTF-8 bytes");
    self->impl()->notice = narrowToWide(text);
    stack.change(ctx,argv[2]);
    return JS_UNDEFINED;
}

static JSValue watchControls(JSContext* ctx,JSValueConst,int argc,JSValueConst* argv) {
    auto* self=JsCompatRuntime::fromContext(ctx);
    if (!self || argc!=1 || !JS_IsBool(argv[0])) return JS_FALSE;
    auto* i=self->impl();
    i->watchControls=JS_ToBool(ctx,argv[0])>0;
    if (!i->watchControls) i->controlsPending=false;
    return JS_TRUE;
}

static JSValue shareControls(JSContext* ctx,JSValueConst,int argc,JSValueConst* argv) {
    auto* self=JsCompatRuntime::fromContext(ctx);
    if (!self || !self->controls().publish || argc!=1 || !JS_IsString(argv[0])) return JS_FALSE;
    std::string rows;
    if (!readString(ctx,argv[0],rows)) return JS_EXCEPTION;
    if (rows.size()>maxControlBytes || rows.find('\0')!=rows.npos) return JS_FALSE;
    self->controls().publish(rows);
    return JS_TRUE;
}

static JSValue readControls(JSContext* ctx,JSValueConst,int argc,JSValueConst* argv) {
    auto* self=JsCompatRuntime::fromContext(ctx);
    if (!self || !self->controls().read || argc!=1 || !JS_IsString(argv[0])) return JS_UNDEFINED;
    std::string id;
    if (!readString(ctx,argv[0],id)) return JS_EXCEPTION;
    if (!self->pluginEnabled(id)) return JS_UNDEFINED;
    const auto record=self->controls().read(id);
    return record.empty() ? JS_UNDEFINED : JS_NewStringLen(ctx,record.data(),record.size());
}

static JSValue changeControl(JSContext* ctx,JSValueConst,int argc,JSValueConst* argv) {
    auto* self=JsCompatRuntime::fromContext(ctx);
    if (!self || !self->controls().request || argc!=5 ||
        !(self->impl()->userAction || self->impl()->popup.consumeStep()) ||
        !JS_IsString(argv[0]) || !JS_IsString(argv[1]) || !JS_IsNumber(argv[2]) ||
        !JS_IsNumber(argv[3]) || !JS_IsNumber(argv[4])) return JS_FALSE;
    ControlEdit edit{};
    if (!readString(ctx,argv[0],edit.plugin) || !readString(ctx,argv[1],edit.key) ||
        JS_ToUint32(ctx,&edit.owner,argv[2]) || JS_ToUint32(ctx,&edit.revision,argv[3]) ||
        JS_ToFloat64(ctx,&edit.value,argv[4])) return JS_EXCEPTION;
    if (!edit.valid() || !self->pluginEnabled(edit.plugin)) return JS_FALSE;
    self->impl()->userAction=false;
    self->impl()->fileGesture=0;
    return JS_NewBool(ctx,self->controls().request(edit));
}

static JSValue openSettingsPage(JSContext* ctx,JSValueConst,int argc,JSValueConst* argv) {
    auto* self=JsCompatRuntime::fromContext(ctx);
    if (!self || !self->impl()->userAction || argc<1 || argc>2 || !JS_IsString(argv[0])) return JS_FALSE;
    std::string key,id;
    if (!readString(ctx,argv[0],key)) return JS_EXCEPTION;
    SettingsPage page;
    if (key=="themes") page=SettingsPage::Themes;
    else if (key=="plugins") page=SettingsPage::Plugins;
    else if (key=="quickCss") page=SettingsPage::QuickCss;
    else if (key=="plugin") page=SettingsPage::Plugin;
    else return JS_FALSE;
    if (page==SettingsPage::Plugin) {
        if (argc!=2 || !JS_IsString(argv[1])) return JS_FALSE;
        if (!readString(ctx,argv[1],id)) return JS_EXCEPTION;
        if (id.empty() || id.size()>1024 || id.find('\0')!=id.npos) return JS_FALSE;
    } else if (argc!=1) return JS_FALSE;
    self->impl()->userAction=false;
    self->impl()->fileGesture=0;
    return JS_NewBool(ctx,self->requestPage(page,id));
}

static JSValue requestSettings(JSContext* ctx,JSValueConst,int argc,JSValueConst*) {
    auto* self=JsCompatRuntime::fromContext(ctx);
    return JS_NewBool(ctx,self && !argc && self->requestUserSettings());
}

// Only a synchronous click or keyboard activation can request a desktop
// action. Never give the plugin a window handle, clipboard read, or shell API.
static JSValue desktopAction(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv, int open) {
    auto* self = JsCompatRuntime::fromContext(ctx);
    if (!self || !self->impl()->userAction || argc != 1 || !JS_IsString(argv[0])) return JS_FALSE;
    auto* state = self->impl();
    state->userAction = false;
    state->fileGesture = 0;
    HWND window = state->overlay;
    DWORD clientPid{};
    GetWindowThreadProcessId(reinterpret_cast<HWND>(GetPropW(window,L"BetterPhoenix.LayerClient")), &clientPid);
    if (!clientPid || clientPid == GetCurrentProcessId() || !IsWindowVisible(window)) return JS_FALSE;
    std::string input;
    if (!readString(ctx,argv[0],input)) return JS_EXCEPTION;
    if (input.empty() || input.size()>8192 || input.find('\0')!=input.npos) return JS_FALSE;
    const auto value = narrowToWide(input);
    if (value.empty()) return JS_FALSE;
    if (open) {
        // The original plugin chooses the URL. Reject credentials, other
        // protocols, incomplete media URIs and unsafe command characters.
        if (input.size()>2048 || input.find_first_of("\"<>\\ \r\n\t")!=input.npos ||
            std::any_of(input.begin(),input.end(),[](unsigned char c){return c<32 || c==127;})) return JS_FALSE;
        if (input.starts_with("https://")) {
            const auto end = input.find_first_of("/?#",8);
            const auto host = input.substr(8,end-8);
            if (host.empty() || host.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-")!=host.npos)
                return JS_FALSE;
        } else if (!input.starts_with("spotify:") || input.ends_with(":") ||
                   input.find(':',8)==input.npos ||
                   input.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:-")!=input.npos)
            return JS_FALSE;
        return JS_NewBool(ctx, reinterpret_cast<INT_PTR>(ShellExecuteW(window,L"open",value.c_str(),nullptr,nullptr,SW_SHOWNORMAL))>32);
    }
    const auto bytes = (value.size()+1)*sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE,bytes);
    if (!memory) return JS_FALSE;
    auto* data = GlobalLock(memory);
    if (!data) { GlobalFree(memory); return JS_FALSE; }
    memcpy(data,value.c_str(),bytes);
    GlobalUnlock(memory);
    bool copied = false;
    if (OpenClipboard(window)) {
        copied = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT,memory);
        CloseClipboard();
    }
    if (!copied) GlobalFree(memory);
    return JS_NewBool(ctx,copied);
}

static JSValue loadReactHost(JSContext* ctx, JSValueConst, int, JSValueConst*) {
    const auto source = vencord::hostCode() + "(false)";
    return JS_Eval(ctx, source.c_str(), source.size(), "<shared-react-host>", JS_EVAL_TYPE_GLOBAL);
}

static JSValue loadServerListActions(JSContext* ctx, JSValueConst, int, JSValueConst*) {
    static constexpr char source[] =
#include "server_stores.inc"
    ;
    return JS_Eval(ctx,source,sizeof(source)-1,"<server-list-actions>",JS_EVAL_TYPE_GLOBAL);
}

#include "intl_win32.hpp"

static JSValue loadSyntaxApi(JSContext* ctx, JSValueConst, int, JSValueConst*) {
    const auto source=vencord::syntaxCode();
    return JS_Eval(ctx,source.c_str(),source.size(),"<local-syntax>",JS_EVAL_TYPE_GLOBAL);
}

static JSValue loadUrlApi(JSContext* ctx, JSValueConst, int, JSValueConst*) {
    const auto source = vencord::urlCode();
    return JS_Eval(ctx, source.c_str(), source.size(), "<worker-url>", JS_EVAL_TYPE_GLOBAL);
}

static JSValue bpStylesChanged(JSContext* ctx,JSValueConst,int,JSValueConst*) {
    if (auto* self=JsCompatRuntime::fromContext(ctx)) self->impl()->styleSourceDirty=true;
    return JS_UNDEFINED;
}

static JSValue bpRoundingChanged(JSContext* ctx,JSValueConst,int count,JSValueConst* args) {
    auto* self=JsCompatRuntime::fromContext(ctx);
    double value{};
    if (!self || count!=1 || !JS_IsNumber(args[0]) || JS_ToFloat64(ctx,&value,args[0])<0 ||
        !(value>=1 && value<=static_cast<int>(RelativeRounding::truncate)) || value!=static_cast<int>(value))
        return JS_FALSE;
    auto* state=self->impl();
    const auto next=static_cast<RelativeRounding>(static_cast<int>(value));
    if (state->requestedRounding!=next) {
        state->requestedRounding=next;
        state->styleSourceDirty=true;
    }
    return JS_TRUE;
}

// Consume at most one snapshot per heartbeat. A detached, inactive or
// settings-only document can never project colors into the application.
bool JsCompatRuntime::takeStyleSource(std::string& css,RelativeRounding* rounding) {
    auto* i=impl_;
    if (!i || !i->started || !i->context || i->settingsOnly || !i->styleSourceDirty ||
        !JS_IsObject(i->tree) || i->interrupted) return false;
    i->styleSourceDirty=false;
    if (rounding) *rounding=i->requestedRounding;
    i->budget(20);
    css.clear();
    panel::Value source(i->context,JS_GetPropertyStr(i->context,i->tree,"styleSource"));
    if (JS_IsFunction(i->context,source.v)) {
        panel::Value text(i->context,JS_Call(i->context,source.v,i->tree,0,nullptr));
        if (JS_IsString(text.v) && readString(i->context,text.v,css)) {
            if (css.size()>65536 || css.find('\0')!=css.npos) css.clear();
            return true;
        }
    }
    if (JS_HasException(i->context)) JS_FreeValue(i->context,JS_GetException(i->context));
    return true;
}

static JSValue localResource(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    if (argc != 1 || !JS_IsString(argv[0])) return JS_UNDEFINED;
    std::string url;
    if (!readString(ctx, argv[0], url)) return JS_EXCEPTION;
    if (url==bp::css::neutral::address) {
        const auto& sheet=bp::css::neutral::stylesheet();
        return JS_NewStringLen(ctx,sheet.data(),sheet.size());
    }
    if (const auto* item=data_files::find(url)) {
        auto* runtime=JsCompatRuntime::fromContext(ctx);
        if (runtime && !runtime->impl()->workspace.empty()) {
            const auto bytes=data_files::load(runtime->impl()->workspace,*item);
            if (!bytes.empty()) return JS_NewStringLen(ctx,bytes.data(),bytes.size());
            runtime->impl()->requestedData=static_cast<uint32_t>(item-data_files::catalog)+1;
            return JS_ThrowTypeError(ctx,"Offline data required: %s",item->name.data());
        }
    }
    const auto data = vencord::cachedText(url);
    return data.empty() ? JS_UNDEFINED : JS_NewStringLen(ctx, data.data(), data.size());
}

static JSValue randomUUID(JSContext* ctx, JSValueConst, int, JSValueConst*) {
    GUID id{};
    wchar_t text[39]{};
    if (FAILED(CoCreateGuid(&id)) || StringFromGUID2(id,text,39)!=39)
        return JS_ThrowInternalError(ctx,"Could not create a UUID.");
    CharLowerBuffW(text+1,36);
    return JS_NewString(ctx,wideToNarrow(std::wstring(text+1,36)).c_str());
}

static JSValue startWorker(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    auto* self = JsCompatRuntime::fromContext(ctx);
    if (!self) return JS_ThrowInternalError(ctx, "Missing parent runtime");
    auto* state = self->impl();
    if (!state->workers) {
        try { state->workers = std::make_unique<web::Workers>(); }
        catch (...) { return JS_ThrowOutOfMemory(ctx); }
        state->workers->attach(state->tickHwnd);
    }
    return state->workers->start(ctx, argc, argv);
}
static JSValue postWorker(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    uint32_t id{};
    auto* self = JsCompatRuntime::fromContext(ctx);
    if (argc != 2 || !self || !self->impl()->workers) return JS_UNDEFINED;
    if (JS_ToUint32(ctx, &id, argv[0]) < 0) return JS_EXCEPTION;
    return self->impl()->workers->post(ctx, id, argv[1]);
}
static JSValue stopWorker(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    uint32_t id{};
    auto* self = JsCompatRuntime::fromContext(ctx);
    if (argc != 1 || !self || !self->impl()->workers) return JS_UNDEFINED;
    if (JS_ToUint32(ctx, &id, argv[0]) < 0) return JS_EXCEPTION;
    self->impl()->workers->terminate(id);
    return JS_UNDEFINED;
}

// Direct input can request one chooser. An export may finish preparing
// a Blob during the same input turn before showing its native save dialog.
static JSValue requestFiles(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    auto* self=JsCompatRuntime::fromContext(ctx);
    if (!self || argc!=3 || !JS_IsFunction(ctx,argv[0])) return JS_FALSE;
    auto* state=self->impl();
    if (!state->dialogId || state->fileGesture!=state->dialogId || state->files.active() ||
        !IsWindowVisible(state->overlay)) return JS_FALSE;
    bool accepted=false;
    try {
        if (JS_IsBool(argv[1]) && JS_IsString(argv[2]) && state->userAction) {
            std::string accept;
            if (!readString(ctx,argv[2],accept)) return JS_EXCEPTION;
            if (accept.size()>512) return JS_FALSE;
            accepted=state->files.open(state->overlay,state->dialogId,JS_ToBool(ctx,argv[1])!=0,accept,true);
        } else if (JS_IsString(argv[1])) {
            std::string name;
            if (!readString(ctx,argv[1],name)) return JS_EXCEPTION;
            size_t size{};
            auto* data=JS_GetArrayBuffer(ctx,&size,argv[2]);
            if (!data) return JS_HasException(ctx) ? JS_EXCEPTION : JS_FALSE;
            if (name.size()>256 || !size || size>panel::local_file::maxBytes) return JS_FALSE;
            // Copy the bytes before running any further JS. Parse a
            // zero-terminated copy to accept only JSON documents.
            std::vector<uint8_t> bytes(data,data+size);
            bytes.push_back(0);
            panel::Value parsed(ctx,JS_ParseJSON(ctx,reinterpret_cast<const char*>(bytes.data()),size,"<JSON download>"));
            if (JS_IsException(parsed.v)) return JS_EXCEPTION;
            bytes.pop_back();
            accepted=state->files.download(state->overlay,state->dialogId,narrowToWide(name),std::move(bytes));
        }
    } catch (...) { return JS_ThrowInternalError(ctx,"The Windows file dialog could not open."); }
    if (!accepted) return JS_FALSE;
    state->fileGesture=0;
    state->userAction=false;
    state->fileCallback=JS_DupValue(ctx,argv[0]);
    return JS_TRUE;
}

// Resolve the optional APIs only when an add-on asks for them. Plugins
// without worker or byte APIs need no second realm, JS classes or URL table.
// Keep drawing code out of workers until the first canvas operation.
static JSValue panelChanged(JSContext* ctx,JSValueConst,int,JSValueConst*) {
    if (auto* owner=JsCompatRuntime::fromContext(ctx)) owner->impl()->panelDirty=true;
    return JS_UNDEFINED;
}
static JSValue loadCanvasApi(JSContext* ctx,JSValueConst,int argc,JSValueConst* argv) {
    if (argc!=1 || !JS_IsFunction(ctx,argv[0])) return JS_ThrowTypeError(ctx,"Expected image provider");
    static constexpr char source[] =
#include "web_canvas.inc"
    ;
    panel::Value factory(ctx,JS_Eval(ctx,source,sizeof(source)-1,"<local-canvas>",JS_EVAL_TYPE_GLOBAL));
    if (JS_IsException(factory.v)) return JS_EXCEPTION;
    panel::Value draw(ctx,JS_NewCFunction(ctx,web::canvas::call,"draw",1));
    panel::Value changed(ctx,JS_NewCFunction(ctx,panelChanged,"changed",0));
    if (JS_IsException(draw.v) || JS_IsException(changed.v)) return JS_EXCEPTION;
    JSValue args[]{draw.v,argv[0],changed.v};
    return JS_Call(ctx,factory.v,JS_UNDEFINED,3,args);
}

static JSValue loadWorkerApi(JSContext* ctx, JSValueConst, int, JSValueConst*) {
    static const char source[] =
R"JS(
((startWorker, postWorker, stopWorker, detach, decodeBytes, decodeImage, copyData) => {
)JS"
#include "web_text.inc"
#include "worker_events.inc"
#include "worker_api.inc"
#include "local_reader.inc"
R"JS(
    return { structuredClone, TextEncoder, TextDecoder, Blob, File, FileList, fileList, FileReader, imageSource, inlineBlob, panelImage, Worker, AbortController, AbortSignal, createObjectURL, revokeObjectURL,
        contents: blob => blobData.get(blob).slice().buffer,
        encoded: blob => blobData.get(blob)?.toBase64(),
        bitmap: blob => blobData.has(blob) ? decodeImage(blobData.get(blob).buffer,2) : undefined,
        lookup: url => objectURLs.get(url), receiveWorker, disposeWorkers };
})
)JS";
    panel::Value factory(ctx, JS_Eval(ctx, source, sizeof(source)-1, "<local-workers>", JS_EVAL_TYPE_GLOBAL));
    if (JS_IsException(factory.v)) return JS_EXCEPTION;
    JSValue args[] = {
        JS_NewCFunction(ctx, startWorker, "startWorker", 2),
        JS_NewCFunction(ctx, postWorker, "postWorker", 2),
        JS_NewCFunction(ctx, stopWorker, "stopWorker", 1),
        JS_NewCFunction(ctx, web::detach, "detach", 1),
        JS_NewCFunction(ctx, web::decodeBytes, "decodeBytes", 4),
        JS_NewCFunction(ctx, web::decodeLocalImage, "decodeImage", 1),
        JS_NewCFunction(ctx, web::copyData, "copyData", 1)
    };
    JSValue result = JS_Call(ctx, factory.v, JS_UNDEFINED, int(std::size(args)), args);
    for (auto arg : args) JS_FreeValue(ctx, arg);
    return result;
}

static JSValue reportPending(JSContext* ctx,JSValueConst,int argc,JSValueConst* argv) {
    auto* self=JsCompatRuntime::fromContext(ctx);
    if (!self || argc!=1 || !JS_IsNumber(argv[0])) return JS_UNDEFINED;
    uint32_t count{};
    if (JS_ToUint32(ctx,&count,argv[0])<0) return JS_EXCEPTION;
    self->reportPendingModules(count);
    return JS_UNDEFINED;
}

static JSValue commandPresence(JSContext* ctx,JSValueConst,int argc,JSValueConst* argv) {
    auto* self=JsCompatRuntime::fromContext(ctx);
        if (self && argc==2 && JS_IsBool(argv[0]) && JS_IsBool(argv[1]))
            self->notifyCommands(JS_ToBool(ctx,argv[0])==1,JS_ToBool(ctx,argv[1])==1);
    return JS_UNDEFINED;
}
static JSValue speechCall(JSContext* ctx,JSValueConst,int argc,JSValueConst* argv) {
    auto* owner=JsCompatRuntime::fromContext(ctx);
    if (!owner || !argc || !JS_IsNumber(argv[0])) return JS_FALSE;
    auto* state=owner->impl();
    int32_t verb{};
    if (JS_ToInt32(ctx,&verb,argv[0])<0) return JS_EXCEPTION;
    try {
        if (state->outputClosed) return verb==0 ? JS_NewArray(ctx) : JS_FALSE;
        if (!state->speech) state->speech=std::make_unique<speech::Output>();
        auto& voice=*state->speech;
        if (verb==0) {
            panel::Value list(ctx,JS_NewArray(ctx));
            if (JS_IsException(list.v)) return JS_EXCEPTION;
            const auto& installed=voice.voices();
            if (!installed.empty()) {
                const auto primary=speech::synth::SpeechSynthesizer::DefaultVoice();
                std::uint32_t index=0;
                for (const auto& current:installed) {
                    const auto name=winrt::to_string(current.DisplayName()), lang=winrt::to_string(current.Language());
                    panel::Value row(ctx,JS_NewArray(ctx));
                    if (JS_IsException(row.v) ||
                        JS_SetPropertyUint32(ctx,row.v,0,JS_NewStringLen(ctx,name.data(),name.size()))<0 ||
                        JS_SetPropertyUint32(ctx,row.v,1,JS_NewStringLen(ctx,lang.data(),lang.size()))<0 ||
                        JS_SetPropertyUint32(ctx,row.v,2,JS_NewBool(ctx,primary && primary.Id()==current.Id()))<0 ||
                        JS_SetPropertyUint32(ctx,list.v,index++,JS_DupValue(ctx,row.v))<0)
                        return JS_EXCEPTION;
                }
            }
            return JS_DupValue(ctx,list.v);
        }
        if (verb==1) {
            if (argc!=6 || !JS_IsString(argv[2])) return JS_FALSE;
            std::string text;
            uint32_t index{};
            double rate{},pitch{},volume{};
            if (JS_ToUint32(ctx,&index,argv[1])<0 || !readString(ctx,argv[2],text) ||
                JS_ToFloat64(ctx,&rate,argv[3])<0 || JS_ToFloat64(ctx,&pitch,argv[4])<0 ||
                JS_ToFloat64(ctx,&volume,argv[5])<0) return JS_EXCEPTION;
            if ((!state->allowSpeech && volume>0) || text.size()>16384 || text.find('\0')!=std::string::npos)
                return JS_FALSE;
            return JS_NewBool(ctx,voice.start(narrowToWide(text),index,rate,pitch,volume));
        }
        if (verb==4) voice.cancel();
        else if (verb==2 || verb==3) voice.pause(verb==2);
        else return JS_FALSE;
        return JS_TRUE;
    } catch (...) {
        if (state->speech) state->speech->cancel();
        return verb==0 ? JS_NewArray(ctx) : JS_FALSE;
    }
}

// The bridge stays in a closure. Only the owner's Blob bytes cross it. Windows
// opens and polls the stream on tick(), outside the plugin execution budget.
static JSValue audioCall(JSContext* ctx,JSValueConst,int argc,JSValueConst* argv) {
    auto* owner=JsCompatRuntime::fromContext(ctx);
    if (!owner || argc<2 || !JS_IsNumber(argv[0])) return JS_FALSE;
    auto* state=owner->impl();
    int32_t verb{},id{};
    if (JS_ToInt32(ctx,&verb,argv[0])<0) return JS_EXCEPTION;
    try {
        if (verb==0) {
            if (!state->allowAudio || state->settingsOnly || state->outputClosed) return JS_NewInt32(ctx,-1);
            size_t size{};
            const auto* data=JS_GetArrayBuffer(ctx,&size,argv[1]);
            if (!data) return JS_HasException(ctx) ? JS_EXCEPTION : JS_FALSE;
            if (!state->audio) state->audio=std::make_unique<audio::Output>();
            const auto handle=state->audio->open(data,size);
            if (handle) state->requestInputFrame();
            return JS_NewInt32(ctx,handle);
        }
        if (!state->audio || !JS_IsNumber(argv[1])) return JS_FALSE;
        if (JS_ToInt32(ctx,&id,argv[1])<0) return JS_EXCEPTION;
        auto* clip=state->audio->lookup(id);
        if (!clip) return JS_FALSE;
        if (verb==1) {
            const auto report=clip->report();
            panel::Value row(ctx,JS_NewArray(ctx));
            if (JS_IsException(row.v) ||
                JS_SetPropertyUint32(ctx,row.v,0,JS_NewInt32(ctx,report.phase))<0 ||
                JS_SetPropertyUint32(ctx,row.v,1,JS_NewFloat64(ctx,report.duration))<0 ||
                JS_SetPropertyUint32(ctx,row.v,2,JS_NewFloat64(ctx,report.position))<0) return JS_EXCEPTION;
            return JS_DupValue(ctx,row.v);
        }
        if (verb==2 && argc==5 && JS_IsNumber(argv[2]) && JS_IsBool(argv[3]) && JS_IsNumber(argv[4])) {
            double volume{},rate{};
            if (JS_ToFloat64(ctx,&volume,argv[2])<0 || JS_ToFloat64(ctx,&rate,argv[4])<0) return JS_EXCEPTION;
            return JS_NewBool(ctx,clip->play(volume,JS_ToBool(ctx,argv[3])!=0,rate));
        }
        if (verb==3 && argc==3 && JS_IsNumber(argv[2])) {
            double position{};
            if (JS_ToFloat64(ctx,&position,argv[2])<0) return JS_EXCEPTION;
            return JS_NewBool(ctx,clip->seek(position));
        }
        if (verb==4) { state->audio->close(id); return JS_TRUE; }
    } catch (...) {}
    return JS_FALSE;
}

static JSValue loadAudioApi(JSContext* ctx,JSValueConst,int argc,JSValueConst* argv) {
    if (argc!=1 || !JS_IsFunction(ctx,argv[0])) return JS_ThrowTypeError(ctx,"Expected local media provider");
    static const char source[] =
#include "audio.inc"
    ;
    panel::Value factory(ctx,JS_Eval(ctx,source,sizeof(source)-1,"<local-audio>",JS_EVAL_TYPE_GLOBAL));
    if (JS_IsException(factory.v)) return JS_EXCEPTION;
    panel::Value callback(ctx,JS_NewCFunction(ctx,audioCall,"audio",2));
    if (JS_IsException(callback.v)) return JS_EXCEPTION;
    JSValueConst args[]={callback.v,argv[0]};
    return JS_Call(ctx,factory.v,JS_UNDEFINED,2,args);
}

static JSValue loadSpeechApi(JSContext* ctx,JSValueConst,int,JSValueConst*) {
    static const char source[] =
#include "speech.inc"
    ;
    panel::Value factory(ctx,JS_Eval(ctx,source,sizeof(source)-1,"<speech-api>",JS_EVAL_TYPE_GLOBAL));
    if (JS_IsException(factory.v)) return JS_EXCEPTION;
    panel::Value callback(ctx,JS_NewCFunction(ctx,speechCall,"speech",1));
    if (JS_IsException(callback.v)) return JS_EXCEPTION;
    JSValueConst args[]={callback.v};
    return JS_Call(ctx,factory.v,JS_UNDEFINED,1,args);
}

static JSValue requestDraftReview(JSContext* ctx,JSValueConst,int argc,JSValueConst* argv) {
    auto* self=JsCompatRuntime::fromContext(ctx);
    if (!self || !self->hasCommandWindow() || !self->impl()->userAction || !self->impl()->dialogId ||
        argc!=2 || !JS_IsNumber(argv[0]) || !JS_IsString(argv[1])) return JS_FALSE;
    std::uint32_t ticket{};
    if (JS_ToUint32(ctx,&ticket,argv[0]) || !ticket) return JS_FALSE;
    std::string bytes;
    if (!readString(ctx,argv[1],bytes)) return JS_EXCEPTION;
    if (bytes.empty() || bytes.size()>draftLimit*4) return JS_FALSE;
    DraftRequest request;
    request.text.resize(draftLimit);
    const auto n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),static_cast<int>(bytes.size()),
                                     request.text.data(),static_cast<int>(draftLimit));
    SecureZeroMemory(bytes.data(),bytes.size());
    if (!n) return JS_FALSE;
    request.text.resize(n);
    if (!draftLine(request.text)) return JS_FALSE;
    self->impl()->userAction=false;
    self->impl()->fileGesture=0;
    return JS_NewBool(ctx,self->reviewDraft(ticket,request.text));
}

static JSValue loadCommandApi(JSContext* ctx,JSValueConst,int,JSValueConst*) {
    static const char source[] =
#include "commands.inc"
    ;
    panel::Value factory(ctx,JS_Eval(ctx,source,sizeof(source)-1,"<command-api>",JS_EVAL_TYPE_GLOBAL));
    if (JS_IsException(factory.v)) return JS_EXCEPTION;
    const auto* self=JsCompatRuntime::fromContext(ctx);
    JSValue args[] = { JS_NewBool(ctx,self && self->canRegisterCommands()),
        JS_NewCFunction(ctx,commandPresence,"presence",2),
        JS_NewCFunction(ctx,requestDraftReview,"offer",2) };
    auto result=JS_Call(ctx,factory.v,JS_UNDEFINED,static_cast<int>(std::size(args)),args);
    for (auto arg:args) JS_FreeValue(ctx,arg);
    return result;
}

static bool installPluginApi(JSContext* ctx, JSValue& cleanup, JSValue& pluginTree,bool localCommands) {
    static const char tree[] =
#include "addon_dom.inc"
    ;
    JSValue dom = JS_Eval(ctx, tree, sizeof(tree)-1, "<plugin-tree>", JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(dom)) return false;
    pluginTree = JS_DupValue(ctx, dom);
    static const char source[] = R"JS(
((get, put, keys, toast, dom, loadReact, resource, isEnabled, loadUrls, loadServerList, pluginCatalog, themeAction, requestPlugin,
  loadWorkerApi, loadIntl, loadCommands, localCommands, loadSpeech, requestFiles, loadSyntax, watchMotion, sheetAddress, stylesChanged, roundingChanged, reportPending, loadCanvas, loadAudio, repaint) => {
    dom.installRepaint(repaint);
    dom.installThemeSheet(sheetAddress,stylesChanged);
    const stringify = JSON.stringify, parse = JSON.parse;
    const scoped = (type, name, key) => type + stringify([String(name), String(key)]);
    const local = {
        get length() { return keys().length; },
        key(index) { return keys()[Number(index) >>> 0] ?? null; },
        getItem(key) { return get('L' + String(key)) ?? null; },
        setItem(key, value) { put('L' + String(key), String(value)); },
        removeItem(key) { put('L' + String(key)); },
        clear() { for (const key of keys()) put('L' + key); }
    };
    globalThis.localStorage = window.localStorage = local;

    // Keep callback arguments in the worker's own JS heap. Cancelling
    // or retiring a timer releases the closure with its callback.
    ((after, every, apply, scope) => {
        const task = (fn, args) => !args.length || typeof fn !== "function"
            ? fn : () => apply(fn, scope, args);
        window.setTimeout = scope.setTimeout = function setTimeout(fn, ms = 0, ...args) {
            return after(task(fn, args), ms);
        };
        window.setInterval = scope.setInterval = function setInterval(fn, ms = 0, ...args) {
            return every(task(fn, args), ms);
        };
        window.clearTimeout = scope.clearTimeout;
        window.clearInterval = scope.clearInterval;
        window.queueMicrotask = scope.queueMicrotask;
    })(setTimeout, setInterval, Reflect.apply, globalThis);

    // Keep URL parsing out of startup for workers that never use it.
    // During feature detection the library must see the original empty realm.
    let urlApi, loadingUrls = false, workerApi, intl, speechApi;
    const localWorkers = () => workerApi ??= loadWorkerApi();
    dom.installImageDecoder(url => localWorkers().imageSource(url));
    let audioApi;
    dom.installAudio(node => (audioApi ??= loadAudio(localWorkers)).element(node));
    let canvasApi;
    const drawing = create => {
        if (!canvasApi && create) canvasApi=loadCanvas(image=>dom.bitmap(image) ?? workerApi?.bitmap(image));
        return canvasApi;
    };
    dom.installCanvas(drawing);
    const drawingTypes = new Set(["ImageData","ImageBitmap","CanvasRenderingContext2D","createImageBitmap","OffscreenCanvas"]);
    for (const name of drawingTypes) for (const scope of new Set([globalThis,window])) {
        Object.defineProperty(scope,name,{
            configurable:true,
            get() { return drawing(true)[name]; },
            set(value) { Object.defineProperty(this,name,{value,configurable:true,writable:true}); }
        });
    }
    for (const name of ["URL", "URLSearchParams", "Intl", "structuredClone", "TextEncoder", "TextDecoder", "Blob", "File", "FileList", "FileReader", "Worker", "AbortController", "AbortSignal",
        "speechSynthesis", "SpeechSynthesis", "SpeechSynthesisVoice", "SpeechSynthesisUtterance"]) {
        for (const scope of new Set([globalThis, window])) {
            Object.defineProperty(scope, name, {
                configurable: true,
                get() {
                    if (name === "Intl") return intl ??= loadIntl();
                    if (name === "speechSynthesis" || name.startsWith("SpeechSynthesis")) return (speechApi ??= loadSpeech())[name];
                    if (name !== "URL" && name !== "URLSearchParams") return localWorkers()[name];
                    if (loadingUrls) return undefined;
                    if (!urlApi) {
                        loadingUrls = true;
                        try {
                            urlApi = loadUrls();
                            urlApi.URL.createObjectURL = blob => localWorkers().createObjectURL(blob);
                            urlApi.URL.revokeObjectURL = url => workerApi?.revokeObjectURL(url);
                        }
                        finally { loadingUrls = false; }
                    }
                    return urlApi[name];
                },
                set(value) {
                    Object.defineProperty(this, name, { value, configurable: true, writable: true });
                }
            });
        }
    }

    // Expose the same locale the native formatters use. Resolve it on first
    // access, without starting the worker, network or media services.
    let language, languages;
    const locale = () => language ??= new Intl.NumberFormat().resolvedOptions().locale;
    // Both clipboard spellings share the native one-action writer. Expose
    // no read operation, general desktop IPC or privileged client handle.
    function copyText(value) {
        if (!globalThis.BetterPhoenixUI.copy(String(value)))
            throw Object.assign(Error("Clipboard writes require a user action"), { name: "NotAllowedError" });
    }
    const desktop = Object.freeze({ clipboard: Object.freeze({ copy: copyText }) });
    const navigator = Object.freeze({
        get language() { return locale(); },
        get languages() { return languages ??= Object.freeze([locale()]); },
        platform: "Win32", userAgent: "BetterPhoenix (Windows; Win64; x64)", vendor: "",
        clipboard: Object.freeze({ async writeText(value) { copyText(value); } })
    });
    for (const scope of new Set([globalThis, window])) {
        Object.defineProperty(scope, "navigator", { configurable: true, value: navigator });
        Object.defineProperty(scope, "DiscordNative", { configurable: true, value: desktop });
    }
    window.requestAnimationFrame = globalThis.requestAnimationFrame;
    window.cancelAnimationFrame = globalThis.cancelAnimationFrame;
)JS"
#include "indexeddb.inc"
R"JS(
    // The native store is already scoped to this plugin. Use the same
    // composite key for bound, static and legacy BdApi data calls.
    const dataListeners = new Map();
    function watchData(id, listener) {
        let group = dataListeners.get(id);
        if (!group) dataListeners.set(id, group = new Set());
        group.add(listener);
        return () => {
            group.delete(listener);
            if (!group.size && dataListeners.get(id) === group) dataListeners.delete(id);
        };
    }
    function changeData(id, encoded) {
        // A rejected write must leave subscribers on the previous snapshot.
        if (encoded === undefined) put(id);
        else put(id, encoded);
        const group = dataListeners.get(id);
        if (group) for (const listener of [...group]) listener();
    }
    const data = {
        load(name, key) {
            const encoded = get(scoped('D', name, key));
            return encoded === undefined ? undefined : parse(encoded);
        },
        save(name, key, value) {
            const encoded = stringify(value);
            if (encoded === undefined) throw new TypeError('Settings must be JSON serializable');
            changeData(scoped('D', name, key), encoded);
        },
        delete(name, key) { changeData(scoped('D', name, key)); }
    };
    const legacy = {
        get(name, key) { return get(scoped('S', name, key)); },
        set(name, key, value) { put(scoped('S', name, key), String(value)); },
        delete(name, key) { put(scoped('S', name, key)); }
    };
    // Resolve the renderer only when an add-on actually uses menus.
    const menu = Object.fromEntries(["buildItem", "buildMenuChildren", "buildMenu", "open", "close", "patch", "unpatch"]
        .map(name => [name, (...args) => react().menus.api[name](...args)]));
    for (const name of ["Menu", "Item", "CheckboxItem", "RadioItem", "ControlItem", "Separator", "Group"])
        Object.defineProperty(menu, name, {enumerable:true, get:() => react().menus.api[name]});
)JS"
#include "toasts.inc"
#include "file_inputs.inc"
R"JS(
    const ui = {
        createTooltip: dom.createTooltip,
        showToast,
        showNotice(...args) { return react().showNotice(...args); },
        showNotification(...args) { return react().showNotification(...args); },
        showInviteModal(code) {
            const match = typeof code === "string" &&
                /^(?:https:\/\/(?:discord\.gg\/|discord\.com\/invite\/))?([a-zA-Z0-9_-]{1,64})\/?$/.exec(code);
            if (!match) throw TypeError("Expected a Discord invite code");
            const link = "https://discord.gg/" + match[1];
            return react().showConfirmationModal("Open Discord invite?", link, {
                confirmText:"Open invite", onConfirm: () => openLink(link)
            });
        },
        showChangelogModal(...args) { return react().showChangelogModal(...args); },
        buildSettingsPanel(...args) { return react().buildSettingsPanel(...args); },
        buildSettingItem(...args) { return react().buildSettingItem(...args); },
        alert(...args) { return react().alert(...args); },
        showConfirmationModal(...args) { return react().showConfirmationModal(...args); }
    };
    // Both APIs share immutable records and repeat lookups are constant time.
    // A worker reads current switch state separately from catalog metadata.
    function addonIndex(forThemes) {
        let revision, installed = [], byKey = new Map();
        function refresh() {
            const rows = pluginCatalog(revision, forThemes);
            if (!rows) return;
            const lookup = new Map();
            for (let i = 0; i < rows.length; ++i) {
                const row = Object.freeze(rows[i]);
                if (!lookup.has(row.id)) lookup.set(row.id, i);
                if (forThemes && row.filename && !lookup.has(row.filename)) lookup.set(row.filename, i);
            }
            if (!forThemes) {
                for (let i = 0; i < rows.length; ++i) {
                    const file = rows[i].filename;
                    if (file && !lookup.has(file)) lookup.set(file, i);
                }
            }
            revision = rows.revision;
            installed = rows;
            byKey = lookup;
        }
        function index(key) {
            if (typeof key !== "string" || !key || key.includes("\0")) return undefined;
            refresh();
            return byKey.get(key);
        }
        function change(key, action) {
            const i = index(key);
            if (i !== undefined && themeAction(revision, i, action)) return true;
        }
        const api = {
            get(key) {
                const i = index(key);
                if (i !== undefined) return installed[i];
            },
            getAll() {
                refresh();
                return installed.slice();
            },
            isEnabled: forThemes ? key => change(key, 0) === true : isEnabled
        };
        if (forThemes) Object.assign(api, {
            enable(key) { return change(key, 1); },
            disable(key) { return change(key, 2); },
            toggle(key) { change(key, 3); }
        });
        else {
            // A request never changes the installed list or the enabled
            // keys. Only the manager's approved, completed action does.
            function request(key, action) {
                const i = index(key);
                if (i === undefined) return;
                const id = installed[i].id;
                const active = isEnabled(id);
                const op = action || (active ? 2 : 1);
                if (op === 1 ? active : !active) return;
                return requestPlugin(id, op);
            }
            Object.assign(api, {
                enable(key) { return request(key, 1); },
                disable(key) { return request(key, 2); },
                toggle(key) { request(key, 0); },
                reload(key) { return request(key, 3); }
            });
        }
        return Object.freeze(api);
    }
    const plugins = addonIndex(false);
    const themes = addonIndex(true);
)JS"
#include "patcher.inc"
#include "bd_utils.inc"
R"JS(
    function hookScope(name) {
        return {
            get useStateFromStores() { return react().hooks.useStateFromStores; },
            get useForceUpdate() { return react().hooks.useForceUpdate; },
            useData(caller, key) {
                const id = name === undefined ? scoped('D', caller, key) : scoped('D', name, caller);
                return react().hooks.useData(id, get, watchData);
            }
        };
    }
    function loggerScope(bound) {
        const logger = {};
        for (const level of ["log", "debug", "info", "warn", "error", "stacktrace"]) {
            logger[level] = (...args) => {
                const name = bound ?? args.shift();
                if (level === "stacktrace") {
                    const [message, error] = args;
                    console.error("[" + name + "]", message, error, error?.stack || "");
                } else console[level]("[" + name + "]", ...args);
            };
        }
        return Object.freeze(logger);
    }
    let commandApi, sharedCommands;
    const commandWindow = () => commandApi ??= loadCommands();
    // Command output is opt-in and local to an invocation. Message-event
    // plugins must still require a real, separately connected composer.
    if (localCommands) Object.defineProperty(globalThis, "BetterPhoenixCommands", {
        get: () => commandWindow().composer
    });
    function Api(name) {
        if (new.target && arguments.length === 0) return Api;
        if (!new.target || typeof name !== 'string' || !name) throw new TypeError('Use new BdApi(pluginName)');
        this.Data = {
            load: key => data.load(name, key),
            save: (key, value) => data.save(name, key, value),
            delete: key => data.delete(name, key)
        };
        this.Logger = loggerScope(name);
        this.Hooks = hookScope(name);
        this.UI = ui;
        this.alert = ui.alert;
        this.showConfirmationModal = ui.showConfirmationModal;
        this.Plugins = plugins;
        this.Themes = themes;
        this.Patcher = patches.scope(name);
        this.ContextMenu = menu;
        this.DOM = dom.scope(name);
        let commands;
        Object.defineProperty(this, "Commands", {get: () => commands ??= commandWindow().scope(name)});
    }
    Object.assign(Api, {Plugins: plugins, Themes: themes, Logger: loggerScope(), Hooks: hookScope(), Patcher: patches.scope(), Data: data, DataStore: legacy, UI: ui, ContextMenu: menu,
        alert: ui.alert, showConfirmationModal: ui.showConfirmationModal,
        loadData: data.load, saveData: data.save, deleteData: data.delete});
    for (const name of ['Alerts','Modal','webpack','Notifier']) {
        const descriptor = {get() { throw new Error('unsupported contract: BdApi.' + name + ' is unavailable in native Phoenix'); }};
        Object.defineProperty(Api, name, descriptor);
        Object.defineProperty(Api.prototype, name, descriptor);
    }
    let renderer;
    const react = () => {
        if (!renderer) {
            renderer = globalThis.VencordHost?.loadReact?.() ?? loadReact();
            stores.unavailableGuildChoices = renderer.unavailableGuildChoices;
            if (renderer.menus) {
                renderer.menus.retire = patches.retire;
                renderer.menus.pending = count => {
                    if (menuWaiters === count) return;
                    menuWaiters = count;
                    updatePending();
                };
                stores.draft = renderer.menus.getDraft;
            }
            // The bundler's namespace contains read-only getters. Expose
            // the actual worker-local module to Patcher and Webpack lookups.
            const exports = renderer.React.default;
            if (exports && exports.createElement === renderer.React.createElement) {
                if (!("default" in exports))
                    Object.defineProperty(exports, "default", {value: exports, configurable: true});
                renderer.React = exports;
            }
        }
        return renderer;
    };
)JS"
#include "media_queries.inc"
#include "stores.inc"
#include "flux.inc"
#include "webpack.inc"
#include "local_fetch.inc"
R"JS(
    dom.navigation = flux.navigation;
    for (const target of [Api, Api.prototype]) {
        Object.defineProperties(target, {
            Net: {value: net},
            React: {get: () => react().React},
            ReactDOM: {get: () => react().ReactDOM},
            ReactUtils: {get: () => react().ReactUtils},
            Components: {get: () => react().Components},
            Utils: {value: utils},
            Webpack: {value: webpack}
        });
    }
    Object.defineProperty(Api, "Commands", {get: () => sharedCommands ??= commandWindow().scope()});
    Api.DOM = dom.scope();
    globalThis.BdApi = window.BdApi = Api;
    // A link consumes one input gesture at the native boundary. Encode
    // spaces and Unicode once, preserving existing % escapes. There is
    // no browser object and no opportunity to navigate the host window.
    function openLink(url, target = "_blank") {
        if (target !== "_blank" || typeof url !== "string" || !url.startsWith("https://") ||
            url.length > 2048 || /[\u0000-\u001f\u007f]/.test(url)) return null;
        const uri = url.replace(/ |[^\x00-\x7f]+/gu, encodeURIComponent);
        if (!globalThis.BetterPhoenixUI.open(uri)) Api.UI.showToast("This link is unavailable.");
        return null;
    }
    globalThis.open ??= openLink;
    window.open ??= openLink;
    // This function changes only local worker state. It cannot affect native
    // calls, route IPC, identify members or read any remote channel.
    Object.defineProperty(document, Symbol.for("betterphoenix.voice"), { value: flux.voice });
    const dispose = () => {
        try { renderer?.dispose(); }
        finally {
            focusLayers.clear();
            commandApi?.dispose();
            for (const cancel of moduleWaiters) cancel();
            workerApi?.disposeWorkers(); dataListeners.clear(); patches.clear(); flux.clear(); dom.dispose();
        }
    };
    dispose.image = (url,frame) => typeof url==="string" ? localWorkers().panelImage(url,frame) : canvasApi?.frame(url);
    dispose.worker = (id, type, data) => workerApi?.receiveWorker(id, type, data);
    dispose.media = flux.media;
    dispose.shortcut = word => dom.shortcut(word, focusLayers.handle);
    dispose.catalog = () => globalThis.VencordHost?.refreshControls?.();
    dispose.route = flux.route;
    dispose.commands = request => commandWindow().view(request);
    dispose.cancelCommand = () => commandApi?.cancel();
    dispose.openSettings = function (name, settingsOnly) {
        // Keep the actual plugin as the receiver. A frozen export, a private
        // field or a closure in the original callback must keep working.
        try {
            react().openSettings(this, name, settingsOnly);
            return JSON.stringify({ rows: [], restart: false, dialog: true, error: "" });
        } catch (e) {
            return JSON.stringify({ rows: [], restart: false, error: String(e.message || e).slice(0, 210) });
        }
    };
    dispose.speech = status => speechApi?.update(status);
    dispose.audio = () => audioApi?.update();
    dispose.appearance = (theme,colors,gradient,tokens,overrides,rounding) => {
        const notify = () => {
            stores.appearance(theme,colors,gradient,tokens,overrides);
            relativeClock.receive(rounding);
        };
        if (renderer) renderer.ReactDOM.flushSync(notify);
        else notify();
    };
    dispose.viewport = (resized,motion) => {
        const notify = () => {
            stores.viewport(resized,motion);
            if (resized && (window.listeners?.resize?.length || window.onresize)) {
                try { window.dispatchEvent(new window.Event("resize")); }
                catch (error) { console.error("Window resize",String(error)); }
            }
        };
        if (renderer) renderer.ReactDOM.flushSync(notify);
        else notify();
    };
    dispose.windowState = (visible,focused) => {
        const notify = () => {
            stores.focus(focused);
            dom.updateWindow(visible,focused);
        };
        if (renderer) renderer.ReactDOM.flushSync(notify);
        else notify();
    };
    return dispose;
})
)JS";
    JSValue factory = JS_Eval(ctx, source, sizeof(source) - 1, "<plugin-api>", JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(factory)) { JS_FreeValue(ctx, dom); return false; }
    JSValue args[] = {
        JS_NewCFunction(ctx, storageRead, "get", 1),
        JS_NewCFunction(ctx, storageWrite, "put", 2),
        JS_NewCFunction(ctx, storageKeys, "keys", 0),
        JS_NewCFunction(ctx, notifyHost, "notice", 3),
        dom,
        JS_NewCFunction(ctx, loadReactHost, "loadReact", 0),
        JS_NewCFunction(ctx, localResource, "resource", 1),
        JS_NewCFunction(ctx, pluginEnabledQuery, "isEnabled", 1),
        JS_NewCFunction(ctx, loadUrlApi, "loadUrls", 0),
        JS_NewCFunction(ctx, loadServerListActions, "loadServerList", 0),
        JS_NewCFunction(ctx, pluginCatalogQuery, "pluginCatalog", 2),
        JS_NewCFunction(ctx, themeAction, "themeAction", 3),
        JS_NewCFunction(ctx, requestPlugin, "requestPlugin", 2),
        JS_NewCFunction(ctx, loadWorkerApi, "loadWorkerApi", 0),
        JS_NewCFunction(ctx, loadIntl, "loadIntl", 0),
        JS_NewCFunction(ctx,loadCommandApi,"loadCommands",0),
        JS_NewBool(ctx,localCommands),
        JS_NewCFunction(ctx,loadSpeechApi,"loadSpeech",0),
        JS_NewCFunction(ctx,requestFiles,"requestFiles",3),
        JS_NewCFunction(ctx,loadSyntaxApi,"loadSyntax",0),
        JS_NewCFunction(ctx,bpWatchMotion,"watchMotion",1),
        JS_NewStringLen(ctx,bp::css::neutral::address.data(),bp::css::neutral::address.size()),
        JS_NewCFunction(ctx,bpStylesChanged,"stylesChanged",0),
        JS_NewCFunction(ctx,bpRoundingChanged,"roundingChanged",1),
        JS_NewCFunction(ctx,reportPending,"reportPending",1),
        JS_NewCFunction(ctx,loadCanvasApi,"loadCanvas",1),
        JS_NewCFunction(ctx,loadAudioApi,"loadAudio",1),
        JS_NewCFunction(ctx,panelChanged,"repaint",0)
    };
    JSValue result = JS_Call(ctx, factory, JS_UNDEFINED, static_cast<int>(std::size(args)), args);
    for (auto& arg : args) JS_FreeValue(ctx, arg);
    JS_FreeValue(ctx, factory);
    if (JS_IsFunction(ctx,result)) { cleanup = result; return true; }
    JS_FreeValue(ctx, result);
    return false;
}

// Unsupported contracts fail loudly and actionably instead of faking success.
static const char* kUnsupportedNames[] = { "BdApi", "Vencord", "require" };
template <int Idx>
static JSValue unsupportedGetter(JSContext* ctx, JSValueConst, int, JSValueConst*) {
    return JS_ThrowTypeError(ctx,
        "unsupported contract: %s is a BetterDiscord/Vencord host API that is not implemented yet; see docs/COMPAT_COVERAGE.md",
        kUnsupportedNames[Idx]);
}

bool JsCompatRuntime::loadStorage(const std::filesystem::path& workspace, const std::wstring& id) {
    auto* i = impl_;
    if (i->started) return false;
    try {
        i->owner = L"js:" + id;
        i->files.setRequester(id);
        i->workspace = workspace;
        i->storage = addon::Store(workspace).load(i->owner);
        i->saved = i->storage;
        i->accepted = i->dirty = false;
        return true;
    } catch (...) {
        error_ = L"Cannot read plugin settings. Check the portable data folder.";
        return false;
    }
}

bool JsCompatRuntime::flushStorage(bool accept) {
    auto* i = impl_;
    if (accept) i->accepted = true;
    if (!i->accepted || !i->dirty || i->workspace.empty()) return true;
    try {
        if (addon::Store(i->workspace).save(i->owner, i->saved, i->storage)) {
            i->saved = i->storage;
            i->dirty = false;
            return true;
        }
    } catch (...) {}
    lastError_ = L"Could not save plugin settings. Check the portable data folder.";
    return false;
}

std::wstring JsCompatRuntime::takeNotice() {
    std::wstring value;
    value.swap(impl_->notice);
    return value;
}

LRESULT CALLBACK tickWindowProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message==panel::display::firstFrameMessage) {
        auto* self=reinterpret_cast<JsCompatRuntime*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        return self && self->impl() && self->impl()->acceptFirstFrame(
            reinterpret_cast<HWND>(wparam),reinterpret_cast<HANDLE>(lparam));
    }
    if (message==kNativeLayout) {
        auto* self=reinterpret_cast<JsCompatRuntime*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if (self && self->impl()) {
            auto* state=self->impl();
            if (state->anchor) {
                state->clipTransient();
                state->applyOcclusion();
            }
            if (wparam) state->requestInputFrame();
        }
        return 0;
    }
    if (message == web::replyMessage || message == kInputFrame || (message == WM_TIMER && (wparam == kTickTimer || wparam == kInputTimer || wparam == kMotionTimer || wparam == kAudioTimer))) {
        auto* self = reinterpret_cast<JsCompatRuntime*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (self) {
            auto* state = self->impl();
            if (message == kInputFrame && !state->inputPending) return 0;
            if (message == WM_TIMER && wparam == kInputTimer && !state->dragTimer) return 0;
            if (message == WM_TIMER && wparam == kAudioTimer) {
                KillTimer(hwnd,kAudioTimer);
                if (!state->audio || !state->audio->opening()) return 0;
            }
            if (message == WM_TIMER && wparam == kMotionTimer) {
                if (!state->motionTimer) return 0;
                if (state->animating && !state->acceptsInput) state->motionDue=true;
                else state->panelDirty=true;
            }
            self->tick();
            const auto now = GetTickCount64();
            if (state->dirty && !state->interrupted && now >= state->nextFlush) {
                state->nextFlush = now + 1000;
                self->flushStorage();
            }
        }
        return 0;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

JsCompatRuntime::JsCompatRuntime(HWND client, const std::filesystem::path& sprite, const std::filesystem::path& source)
    : impl_(new Impl()), error_() {
    impl_->clientWindow = client;
    impl_->spriteFile = sprite;
    impl_->sourceFile = source;
}

JsCompatRuntime::~JsCompatRuntime() { stop(); delete impl_; }

// Only the typed media operations below cross the QuickJS boundary. There
// are no raw device handles, network requests or service credentials in JS.
static JSValue mediaRequest(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    auto* runtime = JsCompatRuntime::fromContext(ctx);
    if (!runtime || (argc != 2 && argc != 3) || !JS_IsString(argv[0]) || !JS_IsNumber(argv[1]) ||
        (argc == 3 && !JS_IsFunction(ctx, argv[2]))) return JS_FALSE;
    auto* state = runtime->impl();
    if (!state->media || !state->allowMediaControl || !JS_IsUndefined(state->mediaReply)) return JS_FALSE;
    double value{};
    if (JS_ToFloat64(ctx, &value, argv[1]) < 0 || !(value >= 0 && value <= 9007199254740991.0)) return JS_FALSE;
    const char* key = JS_ToCString(ctx, argv[0]);
    if (!key) return JS_EXCEPTION;
    using music::Action;
    static constexpr std::pair<const char*, Action> commands[] = {
        {"play", Action::play}, {"pause", Action::pause}, {"next", Action::next},
        {"previous", Action::previous}, {"seek", Action::seek}, {"volume", Action::volume},
        {"shuffle", Action::shuffle}, {"repeat", Action::repeat}
    };
    const auto match = std::find_if(std::begin(commands), std::end(commands), [&](auto& item) {
        return std::strcmp(key, item.first) == 0;
    });
    JS_FreeCString(ctx, key);
    if (match == std::end(commands)) return JS_FALSE;
    const auto argument = static_cast<int64_t>(value);
    if (static_cast<double>(argument) != value) return JS_FALSE;
    if (!state->media->request(state->snapshot, match->second, argument)) return JS_FALSE;
    if (argc == 3) state->mediaReply = JS_DupValue(ctx, argv[2]);
    return JS_TRUE;
}

music::Player* JsCompatRuntime::mediaPlayer() const {
    return impl_ ? impl_->media.get() : nullptr;
}

void JsCompatRuntime::connectMedia(std::shared_ptr<music::Player> player, bool control) {
    auto* i = impl_;
    JS_FreeValue(i->context, i->mediaReply);
    i->mediaReply = JS_UNDEFINED;
    i->media = std::move(player);
    i->allowMediaControl = control;
    i->snapshot = {};
    auto* ctx = i->context;
    auto api = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, api, "request", JS_NewCFunction(ctx, mediaRequest, "request", 2));
    JS_SetPropertyStr(ctx, api, "onChange", JS_GetPropertyStr(ctx, i->cleanup, "media"));
    JS_SetPropertyStr(ctx, i->global, "BetterPhoenixMedia", api);
}

void JsCompatRuntime::deliverMedia() {
    auto* i = impl_;
    if (!i->media) return;
    auto snapshot = i->media->state();
    if (snapshot.revision == i->snapshot.revision || snapshot.pending) return;
    const auto requested = i->snapshot.revision;
    i->snapshot = std::move(snapshot);
    const auto& s = i->snapshot;
    auto* ctx = i->context;
    // Deliver on the JS thread. Only the answer to this exact revision can
    // resolve the request, even if several events arrived between frames.
    if (!JS_IsUndefined(i->mediaReply)) {
        JSValue reply = i->mediaReply;
        i->mediaReply = JS_UNDEFINED;
        JSValue accepted = JS_NewBool(ctx, s.answeredRevision == requested && s.accepted);
        JSValue result = JS_Call(ctx, reply, JS_UNDEFINED, 1, &accepted);
        if (JS_IsException(result)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            lastError_ = L"Media response callback failed.";
        }
        JS_FreeValue(ctx, result);
        JS_FreeValue(ctx, reply);
    }
    JSValue api = JS_GetPropertyStr(ctx, i->global, "BetterPhoenixMedia");
    JSValue fn = JS_GetPropertyStr(ctx, api, "onChange");
    if (JS_IsFunction(ctx, fn)) {
        JSValue event = JS_NewObject(ctx);
        auto string = [&](const char* key, const std::wstring& text) {
            JS_SetPropertyStr(ctx, event, key, JS_NewString(ctx, wideToNarrow(text).c_str()));
        };
        string("title", s.title); string("artist", s.artist); string("album", s.album);
        string("repeat", s.repeat == music::Repeat::track ? L"track" : s.repeat == music::Repeat::list ? L"context" : L"off");
        JS_SetPropertyStr(ctx, event, "active", JS_NewBool(ctx, !s.source.empty()));
        JS_SetPropertyStr(ctx, event, "playing", JS_NewBool(ctx, s.playing));
        JS_SetPropertyStr(ctx, event, "shuffle", JS_NewBool(ctx, s.shuffle));
        JS_SetPropertyStr(ctx, event, "position", JS_NewInt64(ctx, s.elapsed()));
        JS_SetPropertyStr(ctx, event, "duration", JS_NewInt64(ctx, s.duration));
        JS_SetPropertyStr(ctx, event, "volume", JS_NewInt32(ctx, s.volume));
        JS_SetPropertyStr(ctx, event, "cover", JS_NewBool(ctx, !!s.cover));
        JSValue result = JS_Call(ctx, fn, api, 1, &event);
        if (JS_IsException(result)) {
            JSValue exception = JS_GetException(ctx);
            const char* message = JS_ToCString(ctx, exception);
            lastError_ = L"Media event failed: " + narrowToWide(message ? message : "unknown");
            if (message) JS_FreeCString(ctx, message);
            JS_FreeValue(ctx, exception);
        }
        JS_FreeValue(ctx, result);
        JS_FreeValue(ctx, event);
        i->panelDirty = true;
    }
    JS_FreeValue(ctx, fn);
    JS_FreeValue(ctx, api);
}

static JSValue evaluateBetterDiscord(JSContext* ctx,const std::filesystem::path& file,const std::string& source) {
    static constexpr char loader[] =
#include "betterdiscord.inc"
    ;
    panel::Value run(ctx,JS_Eval(ctx,loader,sizeof(loader)-1,"<BetterDiscord loader>",JS_EVAL_TYPE_GLOBAL));
    if (JS_IsException(run.v)) return JS_EXCEPTION;
    panel::Value tags(ctx,JS_NewObjectProto(ctx,JS_NULL));
    if (JS_IsException(tags.v)) return JS_EXCEPTION;
    const auto text=[ctx](const std::string& s) { return JS_NewStringLen(ctx,s.data(),s.size()); };
    const auto header=bd::parse(source);
    for (const auto& [key,items]:header.fields) {
        panel::Value value(ctx,items.size()==1 ? text(items.front()) : JS_NewArray(ctx));
        if (JS_IsException(value.v)) return JS_EXCEPTION;
        if (items.size()>1) {
            uint32_t index=0;
            for (const auto& item:items) {
                JSValue part=text(item);
                if (JS_IsException(part) || JS_SetPropertyUint32(ctx,value.v,index++,part)<0) return JS_EXCEPTION;
            }
        }
        if (JS_SetPropertyStr(ctx,tags.v,key.c_str(),JS_DupValue(ctx,value.v))<0) return JS_EXCEPTION;
    }
    panel::Value name(ctx,text(wideToNarrow(file.filename().wstring())));
    panel::Value body(ctx,text(source));
    if (JS_IsException(name.v) || JS_IsException(body.v)) return JS_EXCEPTION;
    WIN32_FILE_ATTRIBUTE_DATA attrs{};
    if (!GetFileAttributesExW(file.c_str(),GetFileExInfoStandard,&attrs))
        return JS_ThrowTypeError(ctx,"Plugin metadata is unavailable.");
    const auto milliseconds=[](FILETIME t) {
        ULARGE_INTEGER ticks{};
        ticks.LowPart=t.dwLowDateTime;
        ticks.HighPart=t.dwHighDateTime;
        return static_cast<double>(ticks.QuadPart)/10000.0-11644473600000.0;
    };
    // Opt into the library contract only for scripts that request it.
    // Ordinary scripts still start without a BDFDB global or a React tree.
    static constexpr char library[] =
#include "bd_library_settings.inc"
    ;
    const auto* owner=JsCompatRuntime::fromContext(ctx);
    const bool settings=owner && owner->settingsOnly();
    const bool requested=source.find("BDFDB_Global")!=std::string::npos &&
        source.find("buildPlugin")!=std::string::npos;
    panel::Value setup(ctx,settings || requested ?
        JS_Eval(ctx,library,sizeof(library)-1,"<plugin libraries>",JS_EVAL_TYPE_GLOBAL) : JS_UNDEFINED);
    if (JS_IsException(setup.v)) return JS_EXCEPTION;
    JSValue args[]{body.v,tags.v,name.v,JS_NewUint32(ctx,static_cast<uint32_t>(source.size())),
        JS_NewFloat64(ctx,milliseconds(attrs.ftLastAccessTime)),JS_NewFloat64(ctx,milliseconds(attrs.ftLastWriteTime)),setup.v,JS_NewBool(ctx,settings)};
    auto result=JS_Call(ctx,run.v,JS_UNDEFINED,static_cast<int>(std::size(args)),args);
    if (!owner || !owner->settingsOnly() || JS_IsException(result)) return result;
    // Only the private loader knows if the original instance was constructed
    // through the editor library. A dependency prompt can also have buttons.
    panel::Value pair(ctx,result), used(ctx,JS_GetPropertyUint32(ctx,result,1));
    if (JS_IsException(used.v)) return JS_EXCEPTION;
    owner->impl()->libraryEditor=JS_IsBool(used.v) && JS_ToBool(ctx,used.v)>0;
    return JS_GetPropertyUint32(ctx,result,0);
}

static JSValue evaluatePackage(JSContext* ctx,JSValue global,const std::filesystem::path& root,
                               const std::filesystem::path& entry) {
    static constexpr char loader[] =
#include "commonjs.inc"
    ;
    panel::Value run(ctx,JS_Eval(ctx,loader,sizeof(loader)-1,"<folder loader>",JS_EVAL_TYPE_GLOBAL));
    if (JS_IsException(run.v)) return JS_EXCEPTION;
    panel::Value files(ctx,JS_NewObjectProto(ctx,JS_NULL));
    if (JS_IsException(files.v)) return JS_EXCEPTION;
    const auto relative=entry.lexically_relative(root);
    bool found=false;
    try {
        for (const auto& file : package::snapshot(root,true)) {
            const auto path=wideToNarrow(file.name.generic_wstring());
            if (file.name==relative) found=true;
            auto value=JS_NewStringLen(ctx,file.bytes.data(),file.bytes.size());
            if (JS_IsException(value) || JS_SetPropertyStr(ctx,files.v,path.c_str(),value)<0) return JS_EXCEPTION;
        }
    } catch (const std::exception& error) {
        return JS_ThrowTypeError(ctx,"%s",error.what());
    }
    if (!found) return JS_ThrowTypeError(ctx,"The plugin entry is missing from the folder.");
    panel::Value name(ctx,JS_NewString(ctx,wideToNarrow(relative.generic_wstring()).c_str()));
    panel::Value main(ctx,JS_GetPropertyStr(ctx,global,"module"));
    if (JS_IsException(name.v) || JS_IsException(main.v)) return JS_EXCEPTION;
    JSValue args[]{name.v,files.v,main.v};
    return JS_Call(ctx,run.v,JS_UNDEFINED,3,args);
}

// The manager publishes a complete, immutable set of launch milestones
// with the settings request. No filenames or profile data cross this API.
static JSValue applicationStart(JSContext* ctx, JSValueConst, int, JSValueConst*) {
    const auto& trace=startup::trace;
    if (!trace.complete()) return JS_UNDEFINED;
    JSValue rows=JS_NewArray(ctx);
    if (JS_IsException(rows)) return rows;
    for (uint32_t n=0;n<startup::phases;++n) {
        JSValue row=JS_NewObject(ctx);
        if (JS_IsException(row) ||
            JS_SetPropertyStr(ctx,row,"log",JS_NewString(ctx,startup::names[n]))<0 ||
            JS_SetPropertyStr(ctx,row,"timestamp",JS_NewFloat64(ctx,static_cast<double>(trace.micros[n])/1000.0))<0) {
            JS_FreeValue(ctx,row);
            JS_FreeValue(ctx,rows);
            return JS_EXCEPTION;
        }
        if (JS_SetPropertyUint32(ctx,rows,n,row)<0) {
            JS_FreeValue(ctx,rows);
            return JS_EXCEPTION;
        }
    }
    return rows;
}

bool JsCompatRuntime::start(Prepare prepare) {
    auto* i = impl_;
    if (i->started) return true;
    i->shortcutSource.clear();
    i->outputClosed=false;
    i->startedAt = std::chrono::steady_clock::now();
    // The sprite sheet is optional: BD/Vencord plugins without an overlay
    // asset still run their logic; they simply render nothing.
    if (!i->spriteFile.empty() && !decodeSheet(i->spriteFile, i->sheet, i->sheetWidth, i->sheetHeight)) {
        error_ = L"Original sprite sheet could not be decoded";
        return false;
    }
    i->runtime = i->heap.create();
    if (!i->runtime) { error_ = L"Could not allocate the JavaScript runtime"; return false; }
    i->interrupted = false;
    i->expiration={};
    JS_SetMemoryLimit(i->runtime, 64u * 1024 * 1024);
    JS_SetInterruptHandler(i->runtime, [](JSContext*, void* data) -> int {
        auto& state = *static_cast<Impl*>(data);
        if (state.interrupted) return 1;
        if (state.turn.expired(GetTickCount64(),state.deadline,state.expiration)) state.interrupted = true;
        else panel::LayerMotion::duringScript();
        return state.interrupted ? 1 : 0;
    }, i);
    i->budget(1000);
    i->context = JS_NewContext(i->runtime);
    if (!i->context) {
        error_ = L"Could not create the JavaScript runtime";
        i->heap.reset();
        i->runtime=nullptr;
        return false;
    }
    i->global = JS_GetGlobalObject(i->context);
    JS_SetRuntimeOpaque(i->runtime, this);
    registry().byContext[i->context] = this;

    JSValue win = JS_NewObject(i->context);
    JSValue clock = JS_NewObject(i->context);
    JS_SetPropertyStr(i->context,clock,"now",JS_NewCFunction(i->context,bpPerformanceNow,"now",0));
    JS_SetPropertyStr(i->context,win,"performance",JS_DupValue(i->context,clock));
    JS_SetPropertyStr(i->context,i->global,"performance",clock);
    JSValue doc = JS_NewObject(i->context);
    JSValue body = bpCreateRealElement(i->context, doc, "BODY");
    JS_SetPropertyStr(i->context, win, "requestAnimationFrame",
        JS_NewCFunction(i->context, bpRequestAnimationFrame, "requestAnimationFrame", 1));
    JS_SetPropertyStr(i->context, win, "cancelAnimationFrame",
        JS_NewCFunction(i->context, bpCancelAnimationFrame, "cancelAnimationFrame", 1));
    JS_SetPropertyStr(i->context, win, "matchMedia",
        JS_NewCFunction(i->context, bpMatchMedia, "matchMedia", 1));
    JS_SetPropertyStr(i->context, i->global, "matchMedia", JS_GetPropertyStr(i->context, win, "matchMedia"));
    JS_SetPropertyStr(i->context, doc, "bpSetFieldRange",
        JS_NewCFunction(i->context, bpSetFieldRange, "setSelectionRange", 4));
    JS_SetPropertyStr(i->context, doc, "createElement",
        JS_NewCFunction(i->context, bpCreateElementV2, "createElement", 0));
    JS_SetPropertyStr(i->context, doc, "addEventListener",
        JS_NewCFunction(i->context, bpAddEventListener, "addEventListener", 0));
    JS_SetPropertyStr(i->context, doc, "removeEventListener",
        JS_NewCFunction(i->context, bpRemoveEventListener, "removeEventListener", 0));
    JS_SetPropertyStr(i->context, doc, "body", body);
    JSValue head = bpCreateRealElement(i->context, doc, "HEAD");
    JS_SetPropertyStr(i->context, doc, "head", head);
    JSValue currentScript = JS_NewObject(i->context);
    JS_SetPropertyStr(i->context, currentScript, "dataset", JS_NewObject(i->context));
    JS_SetPropertyStr(i->context, doc, "currentScript", currentScript);
    RECT initialView{};
    if (i->clientWindow && GetClientRect(i->clientWindow,&initialView) &&
        initialView.right>0 && initialView.bottom>0) {
        i->reportedWidth=initialView.right;
        i->reportedHeight=initialView.bottom;
    }
    JS_SetPropertyStr(i->context, win, "innerWidth", JS_NewInt32(i->context,i->reportedWidth));
    JS_SetPropertyStr(i->context, win, "innerHeight", JS_NewInt32(i->context,i->reportedHeight));
    JSValue crypto = JS_NewObject(i->context);
    JS_SetPropertyStr(i->context, crypto, "randomUUID", JS_NewCFunction(i->context,randomUUID,"randomUUID",0));
    JS_SetPropertyStr(i->context, win, "crypto", JS_DupValue(i->context,crypto));
    JS_SetPropertyStr(i->context, i->global, "crypto", crypto);
    JS_SetPropertyStr(i->context, i->global, "window", win);
    JS_SetPropertyStr(i->context, i->global, "document", doc);
    constexpr char lookup[] = R"JS(
        document.getElementById = function(id) {
            id = String(id);
            if (!id) return null;
            const stack = [document.body, document.head];
            for (let n=0; stack.length && n<2048; n++) {
                const node = stack.pop();
                if (node.id === id) return node;
                const children = node.childNodes || [];
                if (children.length > 2048) return null;
                for (let j=children.length-1; j>=0; j--) stack.push(children[j]);
            }
            return null;
        };
    )JS";
    auto lookupResult = JS_Eval(i->context, lookup, sizeof(lookup)-1, "<dom>", JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(lookupResult)) { error_ = L"Could not create DOM lookup."; stop(); return false; }
    JS_FreeValue(i->context, lookupResult);
    // React resolves containerInfo.ownerDocument.defaultView — point it at global
    // which carries the HTML classes and window properties.
    JS_SetPropertyStr(i->context, doc, "defaultView", JS_DupValue(i->context, i->global));

    JS_SetPropertyStr(i->context, i->global, "requestAnimationFrame",
        JS_NewCFunction(i->context, bpRequestAnimationFrame, "requestAnimationFrame", 1));
    JS_SetPropertyStr(i->context, i->global, "cancelAnimationFrame",
        JS_NewCFunction(i->context, bpCancelAnimationFrame, "cancelAnimationFrame", 1));

    // Shared contract surface for ordinary BD/Vencord packages.
    JSValue console = JS_NewObject(i->context);
    JSValue consoleLevels[] = {
        JS_NewCFunctionMagic(i->context, bpConsoleMethodMagic<0>, "log", 0, JS_CFUNC_generic_magic, 0),
        JS_NewCFunctionMagic(i->context, bpConsoleMethodMagic<1>, "warn", 0, JS_CFUNC_generic_magic, 1),
        JS_NewCFunctionMagic(i->context, bpConsoleMethodMagic<2>, "error", 0, JS_CFUNC_generic_magic, 2),
        JS_NewCFunctionMagic(i->context, bpConsoleMethodMagic<3>, "info", 0, JS_CFUNC_generic_magic, 3),
        JS_NewCFunctionMagic(i->context, bpConsoleMethodMagic<4>, "debug", 0, JS_CFUNC_generic_magic, 4),
    };
    for (size_t n = 0; n < std::size(kConsoleLevels); ++n)
        JS_SetPropertyStr(i->context, console, kConsoleLevels[n].name, consoleLevels[n]);
    JS_SetPropertyStr(i->context, i->global, "console", console);
    // Peers live exclusively in this context. QuickJS traces both directions
    // and owns the queued delivery closures until the next timer turn.
    constexpr char ports[] = R"JS(
        globalThis.MessageChannel = class MessageChannel {
            constructor() {
                const make = () => ({
                    onmessage: null,
                    closed: false,
                    close() { this.closed = true; this.onmessage = null; }
                });
                const a = this.port1 = make(), b = this.port2 = make();
                const send = (from, to, data) => {
                    if (!from.closed) setTimeout(() => {
                        if (!to.closed && typeof to.onmessage === 'function') to.onmessage({ data });
                    }, 0);
                };
                a.postMessage = data => send(a, b, data);
                b.postMessage = data => send(b, a, data);
            }
        };
    )JS";
    JSValue portsResult = JS_Eval(i->context, ports, sizeof(ports) - 1, "<ports>", JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(portsResult)) { error_ = L"MessageChannel initialization failed"; stop(); return false; }
    JS_FreeValue(i->context, portsResult);

    JS_SetPropertyStr(i->context, i->global, "setTimeout",
        JS_NewCFunction(i->context, bpSetTimeout, "setTimeout", 0));
    JS_SetPropertyStr(i->context, i->global, "setInterval",
        JS_NewCFunction(i->context, bpSetInterval, "setInterval", 0));
    JS_SetPropertyStr(i->context, i->global, "clearTimeout",
        JS_NewCFunction(i->context, bpClearTimer, "clearTimeout", 0));
    JS_SetPropertyStr(i->context, i->global, "clearInterval",
        JS_NewCFunction(i->context, bpClearTimer, "clearInterval", 0));
    JSValue desktop = JS_NewObject(i->context);
    if (!settingsOnly() && controls().publish) {
        JS_SetPropertyStr(i->context,desktop,"watchControls",
            JS_NewCFunction(i->context,watchControls,"watchControls",1));
        JS_SetPropertyStr(i->context,desktop,"shareControls",
            JS_NewCFunction(i->context,shareControls,"shareControls",1));
        JS_SetPropertyStr(i->context,desktop,"readControls",
            JS_NewCFunction(i->context,readControls,"readControls",1));
        JS_SetPropertyStr(i->context,desktop,"changeControl",
            JS_NewCFunction(i->context,changeControl,"changeControl",5));
    }
    JS_SetPropertyStr(i->context,desktop,"openSettingsPage",
        JS_NewCFunction(i->context,openSettingsPage,"openSettingsPage",2));
    JS_SetPropertyStr(i->context,desktop,"quickCss",
        JS_NewCFunction(i->context,quickCssSwitch,"quickCss",1));
    JS_SetPropertyStr(i->context,desktop,"copy",
        JS_NewCFunctionMagic(i->context,desktopAction,"copy",1,JS_CFUNC_generic_magic,0));
    JS_SetPropertyStr(i->context,desktop,"open",
        JS_NewCFunctionMagic(i->context,desktopAction,"open",1,JS_CFUNC_generic_magic,1));
    if (hasSettingsShortcut())
        JS_SetPropertyStr(i->context,desktop,"openUserSettings",
            JS_NewCFunction(i->context,requestSettings,"openUserSettings",0));
    JS_SetPropertyStr(i->context,i->global,"BetterPhoenixUI",desktop);
    const HWND initialClient=resolver_ ? resolver_() : i->clientWindow;
    i->clientFocused=i->clientVisible=false;
    if (!installPluginApi(i->context, i->cleanup, i->tree,canRegisterCommands()) ||
        !i->publishAppearance() || !i->publishWindow(initialClient,visibleClient(initialClient))) {
        error_ = L"Unable to initialize the plugin API.";
        stop();
        return false;
    }
    // CommonJS lifecycle surface used by classic BetterDiscord plugins:
    // module.exports = { start(), stop() }. exports is an alias of the
    // initial exports object (module reassignment wins, as in CJS).
    JSValue moduleObj = JS_NewObject(i->context);
    JSValue exportsObj = JS_NewObject(i->context);
    JS_SetPropertyStr(i->context, i->global, "exports", JS_DupValue(i->context, exportsObj));
    JS_SetPropertyStr(i->context, moduleObj, "exports", exportsObj);
    JS_SetPropertyStr(i->context, i->global, "module", moduleObj);
    JSValue unsupportedGetters[] = {
        JS_NewCFunction(i->context, unsupportedGetter<1>, "Vencord", 0),
        JS_NewCFunction(i->context, unsupportedGetter<2>, "require", 0),
    };
    for (size_t n = 0; n < std::size(unsupportedGetters); ++n) {
        const char* names[] = { "Vencord", "require" };
        const JSAtom key = JS_NewAtom(i->context, names[n]);
        JS_DefinePropertyGetSet(i->context, i->global, key, unsupportedGetters[n], JS_UNDEFINED, JS_PROP_CONFIGURABLE);
        JS_FreeAtom(i->context, key);
    }

    if (prepare && !prepare(*this)) {
        error_=L"Could not prepare the plugin environment.";
        stop();
        return false;
    }
    const bool betterDiscord=packageRoot_.empty() && bd::script(i->sourceFile);
    i->betterDiscord=betterDiscord;
    JSValue result;
    if (!packageRoot_.empty()) {
        i->budget(500);
        result=evaluatePackage(i->context,i->global,packageRoot_,i->sourceFile);
    } else {
        // Evaluate the ORIGINAL plugin source, unmodified.
        std::ifstream source(i->sourceFile, std::ios::binary | std::ios::ate);
        if (!source) { error_ = L"Original plugin source is missing"; stop(); return false; }
        const auto length = static_cast<std::streamoff>(source.tellg());
        if (length < 0 || length > 8 * 1024 * 1024) { error_ = L"Plugin source exceeds 8 MiB."; stop(); return false; }
        std::string text(static_cast<size_t>(length), 0);
        source.seekg(0);
        if (!source.read(text.data(), length)) { error_ = L"Could not read plugin source."; stop(); return false; }
        // Bind permission to the bytes this worker actually evaluates. A
        // same-name file replacement after startup cannot inherit it.
        const bool imported=i->sourceFile.filename().wstring().ends_with(L".vencord.js");
        if (betterDiscord || (imported && hasSettingsShortcut())) {
            try { i->shortcutSource=assetDigest({reinterpret_cast<const BYTE*>(text.data()),text.size()}); }
            catch (const std::exception&) { /* This worker cannot use foreground shortcuts. */ }
        }
        std::string sourceName;
        if (imported && !vencord::attachHost(text,&sourceName)) {
            error_ = L"This plugin needs a different BetterPhoenix host version. Update the app or import the source again.";
            stop();
            return false;
        }

        if (imported)
            JS_SetPropertyStr(i->context,i->global,"__bpApplicationStart",
                JS_NewCFunction(i->context,applicationStart,"applicationStart",0));
        if (!sourceName.empty())
            JS_SetPropertyStr(i->context,i->global,"__bpSourceName",JS_NewStringLen(i->context,sourceName.data(),sourceName.size()));
        i->budget(500);
        result = betterDiscord ? evaluateBetterDiscord(i->context,i->sourceFile,text)
            : JS_Eval(i->context, text.c_str(), text.size(), "<plugin>", JS_EVAL_TYPE_GLOBAL);
    }
    if (JS_IsException(result)) {
        JSValue exception = JS_GetException(i->context);
        const char* message = JS_ToCString(i->context, exception);
        error_ = L"Original source failed to evaluate: " + narrowToWide(message ? message : "unknown");
        if (message) JS_FreeCString(i->context, message);
        JS_FreeValue(i->context, exception);
        JS_FreeValue(i->context, result);
        stop();
        return false;
    }
    // The single-file loader has already resolved the instance. Other
    // runtimes publish their exports through the worker's module object.
    JSValue exportsVal=result;
    if (!betterDiscord) {
        JS_FreeValue(i->context,result);
        JSValue moduleVal = JS_GetPropertyStr(i->context, i->global, "module");
        exportsVal = JS_GetPropertyStr(i->context, moduleVal, "exports");
        JS_FreeValue(i->context, moduleVal);
        if (JS_IsConstructor(i->context, exportsVal)) {
            JSValue instance = JS_CallConstructor(i->context, exportsVal, 0, nullptr);
            JS_FreeValue(i->context, exportsVal);
            exportsVal = instance;
        }
    }
    if (JS_IsException(exportsVal)) {
        JSValue detail = JS_GetException(i->context);
        const char* message = JS_ToCString(i->context, detail);
        error_ = L"Plugin constructor failed: " + narrowToWide(message ? message : "unknown");
        if (message) JS_FreeCString(i->context, message);
        JS_FreeValue(i->context, detail);
        stop();
        return false;
    }
    if (JS_IsObject(exportsVal)) {
        JSValue start = JS_GetPropertyStr(i->context, exportsVal, "start");
        JSValue stopMethod = JS_GetPropertyStr(i->context, exportsVal, "stop");
        i->hasLifecycle = JS_IsFunction(i->context, start) || JS_IsFunction(i->context, stopMethod);
        if (i->hasLifecycle) i->lifecycle = JS_DupValue(i->context, exportsVal);
        JS_FreeValue(i->context, start);
        JS_FreeValue(i->context, stopMethod);
    }
    JS_FreeValue(i->context, exportsVal);

    static bool classRegistered = false;
    if (!classRegistered) {
        WNDCLASSEXW windowClass{ sizeof(WNDCLASSEXW) };
        windowClass.lpfnWndProc = tickWindowProc;
        windowClass.hInstance = GetModuleHandleW(nullptr);
        windowClass.lpszClassName = panel::display::workerClass;
        classRegistered = RegisterClassExW(&windowClass) != 0;
    }
    i->tickHwnd = CreateWindowExW(0, panel::display::workerClass, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!i->tickHwnd) { error_ = L"Could not create the tick window"; return false; }
    SetWindowLongPtrW(i->tickHwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    if (i->workers) i->workers->attach(i->tickHwnd);
    if (!SetTimer(i->tickHwnd, kTickTimer, 100, nullptr)) {
        error_ = L"Could not start the plugin timer."; stop(); return false;
    }

    i->hadEventTurn = false;
    i->started = true;
    return true;
}

// --- D3D11 compositor surface (task SCR-D3D11) ---------------------------------
// Rasterizes the plugin DOM tree into a straight-alpha BGRA buffer that the
// injected phoenix-themes.dll composites into the client's own frame. This is
// the same surface the overlay window shows, exported for in-frame compositing.

namespace {

struct CompositorColor { uint8_t r, g, b, a; };

bool parseCssColor(const char* s, CompositorColor& out) {
    if (!s) return false;
    while (*s == ' ' || *s == '\t') ++s;
    if (*s == '#') {
        auto val = [](char ch) -> int {
            if (ch >= '0' && ch <= '9') return ch - '0';
            if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
            if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
            return -1;
        };
        auto hex2 = [&](const char* p, unsigned& o) {
            int hi = val(p[0]), lo = val(p[1]);
            if (hi < 0 || lo < 0) return false;
            o = (unsigned)(hi * 16 + lo);
            return true;
        };
        const char* p = s + 1;
        size_t len = strlen(p);
        unsigned rv = 0, gv = 0, bv = 0, av = 255;
        if (len == 3) {
            if (!hex2(&p[0], rv) || !hex2(&p[1], gv) || !hex2(&p[2], bv)) return false;
            rv *= 17; gv *= 17; bv *= 17;
        } else if (len == 6 || len == 8) {
            if (!hex2(&p[0], rv) || !hex2(&p[2], gv) || !hex2(&p[4], bv)) return false;
            if (len == 8 && !hex2(&p[6], av)) return false;
        } else {
            return false;
        }
        out = { (uint8_t)rv, (uint8_t)gv, (uint8_t)bv, (uint8_t)av };
        return true;
    }
    if (_strnicmp(s, "rgba(", 5) == 0 || _strnicmp(s, "rgb(", 4) == 0) {
        const char* open = strchr(s, '(');
        if (!open) return false;
        unsigned vals[4] = { 0, 0, 0, 255 };
        int n = 0;
        const char* p = open + 1;
        while (*p && n < 4) {
            if (*p >= '0' && *p <= '9') {
                unsigned v = 0;
                while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
                vals[n++] = v;
            } else if (*p == ',' || *p == '/' || *p == ' ') ++p;
            else if (*p == ')' || *p == '%') ++p;
            else break;
        }
        if (n < 3) return false;
        out = { (uint8_t)vals[0], (uint8_t)vals[1], (uint8_t)vals[2], (uint8_t)vals[3] };
        return true;
    }
    return false;
}

// Reads one style property as a NUL-terminated C string; frees after use.
bool styleString(JSContext* ctx, JSValueConst style, const char* prop, char* buf, size_t cap) {
    JSValue v = JS_GetPropertyStr(ctx, style, prop);
    if (JS_IsException(v)) return false;
    bool ok = false;
    if (JS_IsString(v)) {
        const char* s = JS_ToCString(ctx, v);
        if (s) { strncpy_s(buf, cap, s, _TRUNCATE); ok = true; JS_FreeCString(ctx, s); }
    }
    JS_FreeValue(ctx, v);
    return ok;
}

std::wstring jsToW(std::string_view sv) {
    int n = MultiByteToWideChar(CP_UTF8, 0, sv.data(), (int)sv.size(), nullptr, 0);
    std::wstring out(n > 0 ? n : 1, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, sv.data(), (int)sv.size(), out.data(), n);
    return out;
}

} // namespace

// Walks body.childNodes and rasterizes into `out` (BGRA, straight alpha).
// Returns false when the tree is empty or cannot be measured.
bool JsCompatRuntime::paintCompositorSurface(std::vector<uint8_t>& out, int& width, int& height,bool clockOnly) {
    return renderSurface(out,width,height,clockOnly,false);
}

bool JsCompatRuntime::renderSurface(std::vector<uint8_t>& out,int& width,int& height,bool clockOnly,bool forLayer) {
    auto* i = impl_;
    if (!i || !i->context) return false;
    i->surfaceX = i->surfaceY = 20;
    if (!i->sheet.empty()) {
        sprite::Frame frame;
        POINT position{};
        // A bundled image can be unused. Only a matched element owns the frame.
        const auto state = i->spriteFrame(i->viewportWidth, i->viewportHeight, frame, position);
        if (state == Impl::SpriteState::Hidden) return false;
        if (state == Impl::SpriteState::Visible) {
            width = frame.width;
            height = frame.height;
            out.resize(static_cast<size_t>(width) * height * 4);
            frame.paint(i->sheet, i->sheetWidth, i->sheetHeight, out.data(), false);
            i->surfaceX = position.x;
            i->surfaceY = position.y;
            return true;
        }
    }
    // Keep sprite and unstyled plugin costs independent of the CSS engine.
    const panel::Value document(i->context, JS_GetPropertyStr(i->context, i->global, "document"));
    if (JS_IsObject(i->panelLayout) || !JS_IsUndefined(i->userCss) ||
        JS_ToBool(i->context, document.get("hasReactRoot").v) ||
        JS_ToBool(i->context, document.get("interactive").v) || document.get("head").get("childNodes").get("length").u32()) {
        if (JS_IsUndefined(i->panelLayout)) {
            // GDI+ startup and compiling the built-in layout engine happen
            // once per process and context respectively. Bound the factory
            // separately so the first plugin frame gets the normal budget.
            if (!panel::graphicsReady()) {
                lastError_ = L"Panel graphics initialization failed";
                return false;
            }
            i->budget(200);
            i->panelLayout = panel::createLayout(i->context,"<panel-layout>",i->tree);
        }
        i->budget(50,i->dialogId!=0);
        const bool painted = JS_IsObject(i->panelLayout) &&
            panel::paint(i->context, i->panelLayout, i->availableWidth, i->snapshot.cover.get(), out, width, height, i->hitRegions, i->userCss, false, &i->animating, &i->hint, &i->cssPosition, JS_UNDEFINED, i->panelScale,
                         i->dialogId ? i->viewportHeight-32 : 2048,
                         {i->frameClock(),prefersReducedMotion(),&i->glyphs,clockOnly,forLayer ? &i->pendingGlyphs : nullptr});
        if (JS_HasException(i->context)) {
            panel::Value error(i->context, JS_GetException(i->context));
            const char* message = JS_ToCString(i->context, error.v);
            lastError_ = L"Panel layout failed: " + narrowToWide(message ? message : "unknown");
            if (i->interrupted) {
                const auto& expired=i->expiration;
                lastError_+=expired.dialogLayout ? L" (dialog layout, " : L" (script, ";
                lastError_+=std::to_wstring(expired.late)+L" ms late, "+std::to_wstring(expired.polls)+L" polls";
                if (expired.measured()) lastError_+=L", "+std::to_wstring(expired.cpuMs)+L" ms CPU";
                lastError_+=L")";
            }
            if (message) JS_FreeCString(i->context, message);
            return false;
        }
        return painted;
    }
    JSValue doc = JS_GetPropertyStr(i->context, i->global, "document");
    if (JS_IsException(doc)) { JS_FreeValue(i->context, doc); return false; }
    JSValue body = JS_GetPropertyStr(i->context, doc, "body");
    if (JS_IsException(body)) { JS_FreeValue(i->context, body); JS_FreeValue(i->context, doc); return false; }
    JSValue kids = JS_GetPropertyStr(i->context, body, "childNodes");
    if (JS_IsException(kids)) { JS_FreeValue(i->context, body); JS_FreeValue(i->context, doc); return false; }
    JSValue lenVal = JS_GetPropertyStr(i->context, kids, "length");
    int32_t count = 0;
    if (!JS_IsException(lenVal) && JS_ToInt32(i->context, &count, lenVal) == 0) { /* ok */ }
    JS_FreeValue(i->context, lenVal);
    if (count <= 0) { JS_FreeValue(i->context, kids); JS_FreeValue(i->context, body); JS_FreeValue(i->context, doc); return false; }

    constexpr int W = 320;

    // First pass: measure total height (rows).
    struct Row { int y, h; bool hasBg; CompositorColor bg; bool hasText; std::wstring text; int fontSize; CompositorColor fg; };
    std::vector<Row> rows;
    struct Walker {
        unsigned remaining = 2048;
        bool overflow = false;
        int walk(JSContext* ctx, JSValueConst node, int y, std::vector<Row>& rows, unsigned depth) {
            if (depth > 48 || !remaining) { overflow = true; return y; }
            --remaining;
            if (JS_VALUE_GET_TAG(node) != JS_TAG_OBJECT) return y;
            JSValue kids = JS_GetPropertyStr(ctx, node, "childNodes");
            JSValue lenVal = JS_GetPropertyStr(ctx, kids, "length");
            uint32_t n = 0;
            if (!JS_IsException(lenVal) && JS_ToUint32(ctx, &n, lenVal) == 0) {
                for (uint32_t k = 0; k < n && !overflow; ++k) {
                    JSValue child = JS_GetPropertyUint32(ctx, kids, k);
                    // A text-only element is one styled row. Containers with
                    // multiple children are painted recursively, exactly once.
                    if (n==1 && JS_IsObject(child)) {
                        panel::Value type(ctx,JS_GetPropertyStr(ctx,child,"nodeType"));
                        if (type.u32()==3) {
                            JS_FreeValue(ctx,child);
                            n=0;
                            break;
                        }
                    }
                    y = walk(ctx, child, y, rows, depth + 1);
                    JS_FreeValue(ctx, child);
                }
            }
            JS_FreeValue(ctx, lenVal);
            JS_FreeValue(ctx, kids);
            // Element's own box (if it has content) occupies this row band.
            char textBuf[256]{};
            JSValue style = JS_GetPropertyStr(ctx, node, "style");
            int rowH = 18;
            bool sized = false;
            bool hasBg = false;
            CompositorColor bg{0,0,0,0};
            if (!JS_IsException(style)) {
                char bgStr[64];
                if (styleString(ctx, style, "background", bgStr, sizeof bgStr) ||
                    styleString(ctx, style, "background-color", bgStr, sizeof bgStr)) {
                    if (parseCssColor(bgStr, bg)) hasBg = true;
                }
                char hStr[32];
                if (styleString(ctx, style, "height", hStr, sizeof hStr)) {
                    float f = 0;
                    if (sscanf_s(hStr, "%f", &f) == 1 && f > 4 && f <= 2048) {
                        rowH = static_cast<int>(f);
                        sized = true;
                    }
                }
                JS_FreeValue(ctx, style);
            }
            JSValue tc = n ? JS_UNDEFINED : JS_GetPropertyStr(ctx, node, "textContent");
            if (JS_IsString(tc)) {
                const char* s = JS_ToCString(ctx, tc);
                if (s) { strncpy_s(textBuf, sizeof textBuf, s, _TRUNCATE); JS_FreeCString(ctx, s); }
            }
            JS_FreeValue(ctx, tc);
            if (textBuf[0] || (hasBg && sized && !n)) {
                Row row{y, rowH, hasBg, bg, textBuf[0] != 0, jsToW(textBuf), 14, {235,235,235,255}};
                rows.push_back(std::move(row));
                y += rowH;
            }
            return y;
        }
    };
    Walker walker;
    int H = 0;
    for (int32_t k = 0; k < count && !walker.overflow; ++k) {
        JSValue child = JS_GetPropertyUint32(i->context, kids, k);
        H = walker.walk(i->context, child, H, rows, 0);
        JS_FreeValue(i->context, child);
    }
    JS_FreeValue(i->context, kids);
    JS_FreeValue(i->context, body);
    JS_FreeValue(i->context, doc);
    if (walker.overflow || H > 2048) { lastError_ = L"Plugin layout exceeds the supported size."; return false; }
    if (rows.empty()) return false;

    out.assign((size_t)W * H * 4, 0);
    // Second pass: rasterize into a top-down 32-bit DIB so the compositor
    // surface receives the real pixels (a bare memory DC never reaches `out`).
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    BITMAPINFO dibInfo{};
    dibInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    dibInfo.bmiHeader.biWidth = W;
    dibInfo.bmiHeader.biHeight = -H; // top-down
    dibInfo.bmiHeader.biPlanes = 1;
    dibInfo.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(screen, &dibInfo, DIB_RGB_COLORS, &bits, nullptr, 0);
    HBITMAP old = bitmap ? (HBITMAP)SelectObject(mem, bitmap) : nullptr;
    if (!mem || !bitmap || !bits || !old || old == HGDI_ERROR) {
        if (mem) DeleteDC(mem);
        if (bitmap) DeleteObject(bitmap);
        if (screen) ReleaseDC(nullptr, screen);
        return false;
    }
    std::memset(bits, 0, out.size());
    int y = 0;
    for (const auto& r : rows) {
        if (r.hasBg) {
            RECT rc{0, y, W, y + r.h};
            HBRUSH b = CreateSolidBrush(RGB(r.bg.r, r.bg.g, r.bg.b));
            FillRect(mem, &rc, b);
            DeleteObject(b);
        }
        if (r.hasText && r.fg.a) {
            HFONT font = CreateFontW(-MulDiv(r.fontSize, screen ? GetDeviceCaps(screen, LOGPIXELSY) : 96, 72),
                0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
            HFONT oldFont = (HFONT)SelectObject(mem, font);
            SetBkMode(mem, TRANSPARENT);
            SetTextColor(mem, RGB(r.fg.r, r.fg.g, r.fg.b));
            RECT rc{6, y + (r.h - r.fontSize) / 2, W - 6, y + (r.h - r.fontSize) / 2 + r.fontSize + 4};
            DrawTextW(mem, r.text.c_str(), (int)r.text.size(), &rc, DT_NOPREFIX | DT_SINGLELINE);
            SelectObject(mem, oldFont);
            DeleteObject(font);
        }
        y += r.h;
    }
    if (bitmap && bits) {
        GdiFlush();
        // GDI never writes the alpha channel; make painted pixels opaque so
        // the compositor's alpha blend shows the plugin UI.
        unsigned char* p = (unsigned char*)bits;
        for (const auto& row : rows)
            for (size_t n = static_cast<size_t>(W) * row.h; n > 0; --n, p += 4)
                if (row.hasBg || p[0] || p[1] || p[2]) p[3] = 255;
        out.resize((size_t)W * (size_t)H * 4);
        memcpy(out.data(), bits, out.size());
    }
    if (old) SelectObject(mem, old);
    if (bitmap) DeleteObject(bitmap);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
    width = W; height = H;
    return true;
}

// Writes the surface to the data dir (plugin-surface.bgra + plugin-surface.json)
// only when pixels or placement change. seq increments on every new publish.
void JsCompatRuntime::publishCompositorSurface() {
    auto* i = impl_;
    if (!i || i->surfaceDir.empty()) return;
    std::vector<uint8_t> buf;
    int w = 0, h = 0;
    if (!paintCompositorSurface(buf, w, h)) {
        if (!i->lastSurfaceEmpty) {
            i->lastSurfaceEmpty = true;
            i->lastSurfaceBuf.clear();
            std::error_code ec;
            std::filesystem::remove(i->surfaceDir / (i->surfaceName + ".bgra"), ec);
            std::filesystem::remove(i->surfaceDir / (i->surfaceName + ".json"), ec);
        }
        return;
    }
    const bool pixelsChanged = buf != i->lastSurfaceBuf;
    if (!pixelsChanged && !i->lastSurfaceEmpty && i->surfaceX == i->publishedX && i->surfaceY == i->publishedY &&
        w == i->publishedW && h == i->publishedH) return;
    std::error_code ec;
    std::filesystem::create_directories(i->surfaceDir, ec);
    if (ec) return;
    const auto replace = [](const std::filesystem::path& file, const void* data, size_t bytes) {
        const auto temporary = file.wstring() + L".tmp";
        FILE* f = nullptr;
        if (_wfopen_s(&f, temporary.c_str(), L"wb") || !f) return false;
        const bool written = fwrite(data, 1, bytes, f) == bytes;
        const bool closed = fclose(f) == 0;
        if (written && closed && MoveFileExW(temporary.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
        DeleteFileW(temporary.c_str());
        return false;
    };
    if (pixelsChanged && !replace(i->surfaceDir / (i->surfaceName + ".bgra"), buf.data(), buf.size())) return;
    char meta[256];
    const auto next = i->surfaceSeq + 1;
    snprintf(meta, sizeof meta, "{\"w\":%d,\"h\":%d,\"x\":%d,\"y\":%d,\"seq\":%llu}", w, h, i->surfaceX, i->surfaceY, next);
    if (!replace(i->surfaceDir / (i->surfaceName + ".json"), meta, strlen(meta))) {
        // Retry both files even if the old image becomes current again.
        i->lastSurfaceBuf.clear();
        i->lastSurfaceEmpty = false;
        return;
    }
    i->surfaceSeq = next;
    i->publishedX = i->surfaceX; i->publishedY = i->surfaceY;
    i->publishedW = w; i->publishedH = h;
    i->lastSurfaceEmpty = false;
    if (pixelsChanged) i->lastSurfaceBuf = std::move(buf);
}


void JsCompatRuntime::setFrameOutput(std::shared_ptr<panel::FrameExchange> output) {
    auto* i=impl_;
    if (!i) return;
    i->publisher.reset();
    if (!output || !*output) return;
    i->publisher=std::make_unique<panel::LayerPublisher>(std::move(output));
    if (i->overlay && IsWindowVisible(i->overlay))
        i->publisher->present(i->pixels,i->slotBounds,i->occlusion.cutouts(),true);
}

void JsCompatRuntime::setSurfaceOutputDir(const std::filesystem::path& dir) {
    if (impl_) impl_->surfaceDir = dir;
}

void JsCompatRuntime::setSurfaceName(std::string name) {
    if (impl_ && !name.empty()) impl_->surfaceName = std::move(name);
}

void JsCompatRuntime::Impl::runTimers(std::wstring& error) {
    // Snapshot IDs only. A callback may erase itself, cancel a later callback
    // or grow the vector. Newly scheduled work belongs to the next tick.
    const auto timerNow = std::chrono::steady_clock::now();
    std::vector<unsigned long long> due;
    for (const auto& timer : timers)
        if (timer.due <= timerNow) due.push_back(timer.id);
    for (const auto id : due) {
        if (interrupted || GetTickCount64() >= deadline) break;
        const auto it = std::find_if(timers.begin(), timers.end(),
            [id](const auto& timer) { return timer.id == id; });
        if (it == timers.end()) continue;
        panelDirty = true;
        JSValue callback = JS_DupValue(context, it->callback);
        if (it->interval.count()) {
            // Skip missed periods after suspension without drifting or replaying a backlog.
            it->due += it->interval * (1 + (timerNow - it->due) / it->interval);
        } else {
            JS_FreeValue(context, it->callback);
            timers.erase(it);
        }
        JSValue returned = JS_Call(context, callback, global, 0, nullptr);
        JS_FreeValue(context, callback);
        if (JS_IsException(returned)) {
            JSValue exception = JS_GetException(context);
            const char* message = JS_ToCString(context, exception);
            error = L"timer callback threw: " + narrowToWide(message ? message : "unknown");
            if (message) JS_FreeCString(context, message);
            JS_FreeValue(context, exception);
        }
        JS_FreeValue(context, returned);
    }
}

// Keep async startup inside the same activation transaction as a synchronous
// plugin. The parent records Running and accepts settings only after success.
// Pump just this realm's tasks. A nested Win32 loop could reenter the host.
JSValue JsCompatRuntime::Impl::settle(JSValue returned, std::wstring& error, bool wantResult) {
    if (!JS_IsPromise(returned)) return returned;
    panel::Value promise(context, returned);
    JS_PromiseMarkAsHandled(context, promise.v);
    for (unsigned jobs = 0; ; ++jobs) {
        const auto status = JS_PromiseState(context, promise.v);
        if (status == JS_PROMISE_REJECTED)
            return JS_Throw(context, JS_PromiseResult(context, promise.v));
        if (status == JS_PROMISE_FULFILLED) return wantResult ? JS_PromiseResult(context,promise.v) : JS_UNDEFINED;
        const auto now = GetTickCount64();
        if (interrupted || now >= deadline || jobs >= 4096)
            return JS_ThrowInternalError(context, "The plugin did not finish its lifecycle method in time.");
        if (JS_IsJobPending(runtime)) {
            JSContext* job = context;
            if (JS_ExecutePendingJob(runtime, &job) < 0) return JS_EXCEPTION;
            continue;
        }
        const bool canReply = workers && workers->active();
        if (canReply && workers->dispatch(context, cleanup)) {
            if (JS_HasException(context)) return JS_EXCEPTION;
            continue;
        }
        if (timers.empty() && !canReply)
            return JS_ThrowInternalError(context, "The plugin is waiting for an unavailable event.");
        auto wait = static_cast<DWORD>(deadline - now);
        if (!timers.empty()) {
            const auto next = std::min_element(timers.begin(), timers.end(),
                [](const Timer& a, const Timer& b) { return a.due < b.due; });
            const auto until = next->due - std::chrono::steady_clock::now();
            if (until <= std::chrono::steady_clock::duration::zero()) {
                runTimers(error);
                continue;
            }
            wait = std::min<DWORD>(wait, static_cast<DWORD>(std::chrono::ceil<std::chrono::milliseconds>(until).count()));
        }
        if (canReply) workers->wait(int(wait));
        else Sleep(wait);
    }
}

void JsCompatRuntime::queueInitialFrame() {
    // Coalesce with pending CSS and input. Rendering stays out of start()
    // and the normal idle timer remains the fallback if the post fails.
    if (impl_->started && !impl_->settingsOnly && (nativePanel_ || !impl_->sheet.empty()))
        impl_->requestInputFrame();
}

void JsCompatRuntime::tick() {
    auto* i = impl_;
    if (!i) return;
    i->inputPending = false;
    if (i->dragTimer) {
        KillTimer(i->tickHwnd,kInputTimer);
        i->lastDrag = std::chrono::steady_clock::now();
        i->dragTimer = false;
    }
    if (!i->started || !i->context || i->interrupted) return;
    const HWND client = resolver_ ? resolver_() : i->clientWindow;
    if (i->audio && i->audio->step()) {
        i->budget(50);
        panel::Value listener(i->context,JS_GetPropertyStr(i->context,i->cleanup,"audio"));
        panel::Value result(i->context,JS_Call(i->context,listener.v,i->cleanup,0,nullptr));
        if (JS_IsException(result.v)) {
            JS_FreeValue(i->context,JS_GetException(i->context));
            i->audio.reset();
            lastError_=L"Could not deliver an audio event.";
        }
        // Short sound effects should not wait through three ordinary 100 ms
        // ticks while the stream opens. Stop requesting extra frames as soon
        // as playback starts, with a hard limit even for a stalled decoder.
        if (i->audio && i->audio->opening() && i->tickHwnd)
            SetTimer(i->tickHwnd,kAudioTimer,16,nullptr);
    }
    if (i->speech && i->speech->busy()) {
        const int status=i->speech->poll();
        if (status) {
            i->budget(50);
            panel::Value listener(i->context,JS_GetPropertyStr(i->context,i->cleanup,"speech"));
            JSValueConst args[]={JS_NewInt32(i->context,status)};
            panel::Value result(i->context,JS_Call(i->context,listener.v,i->cleanup,1,args));
            if (JS_IsException(result.v)) {
                JS_FreeValue(i->context,JS_GetException(i->context));
                lastError_=L"Could not deliver a speech event.";
            }
            i->panelDirty=true;
        }
    }
    if (const auto pending=std::exchange(i->pendingNavigation,nullptr);
        pending && pending==client && wantsNavigation()) {
        i->budget(50);
        panel::Value fn(i->context,JS_GetPropertyStr(i->context,i->cleanup,"route"));
        panel::Value result(i->context,JS_Call(i->context,fn.v,i->cleanup,0,nullptr));
        if (JS_IsException(result.v)) {
            JS_FreeValue(i->context,JS_GetException(i->context));
            lastError_=L"Could not deliver this plugin's navigation event.";
        } else i->panelDirty=true;
    }
    if (std::exchange(i->controlsPending,false) && i->watchControls && JS_IsFunction(i->context,i->cleanup)) {
        i->budget(50);
        panel::Value fn(i->context,JS_GetPropertyStr(i->context,i->cleanup,"catalog"));
        panel::Value result(i->context,JS_Call(i->context,fn.v,i->cleanup,0,nullptr));
        if (JS_IsException(result.v)) {
            JS_FreeValue(i->context,JS_GetException(i->context));
            lastError_=L"Could not refresh this plugin's controls.";
        } else i->panelDirty=true;
    }
    if (i->appearancePending) {
        i->budget(50);
        if (!i->publishAppearance()) {
            lastError_=L"Could not apply the new plugin colors.";
            return;
        }
    }
    const bool visible=visibleClient(client);
    if (!visible) i->viewportPointer.reset();
    if (!i->publishWindow(client,visible)) {
        lastError_=L"Window state listener failed.";
        return;
    }
    const auto drainJobs = [&] {
        // Drain microtasks (React 19 uses queueMicrotask for scheduling)
        for (int iter = 0; iter < 1000; ++iter) {
            JSContext* drainCtx = i->context;
            int ran = JS_ExecutePendingJob(i->runtime, &drainCtx);
            if (ran <= 0) break;
            i->panelDirty = true;
        }
    };
    if (i->workers && i->workers->active()) {
        i->budget(50);
        for (int count = 0; count < 32 && !i->interrupted && GetTickCount64() < i->deadline; ++count) {
            if (!i->workers->dispatch(i->context, i->cleanup)) break;
            if (JS_HasException(i->context)) {
                JS_FreeValue(i->context, JS_GetException(i->context));
                lastError_ = L"Worker message listener failed.";
                break;
            }
            i->panelDirty = true;
            drainJobs();
        }
    }
    const auto changeVoice=[&](HWND next) {
        // A broken component gets one attempt per connection or mount.
        if (next && i->failedVoice==next) return false;
        i->failedVoice=nullptr;
        if (i->voiceClient==next) return true;
        if (!i->bindVoice(next)) {
            i->failedVoice=next;
            if (JS_HasException(i->context)) JS_FreeValue(i->context,JS_GetException(i->context));
            i->clearLayer();
            lastError_=L"Voice status component failed.";
            return false;
        }
        drainJobs();
        return true;
    };
    if (i->voiceClient && i->voiceClient!=client && !changeVoice(nullptr)) return;
    // A host resolver is authoritative. Never fall back to an old HWND or
    // sample global pointer coordinates while a client is unavailable.
    if (nativePanel_ || (resolver_ && !i->surfaceDir.empty()) || i->overlay ||
        (!i->sheet.empty() && i->surfaceDir.empty())) {
        if (!visible) {
            for (auto& stack:i->toasts) stack.hide();
            i->anchor.reset();
            i->hideLayer();
            // Finish queued promises without sampling input or advancing animation.
            if (JS_IsJobPending(i->runtime)) {
                i->budget(50);
                drainJobs();
            }
            return;
        }
    }
    i->budget(50);
    i->processFiles();
    i->processEdit();
    i->processKeys();
    i->processPointer();
    // Permit a JSON export built from promises in this action only. No
    // timer, background worker or subsequent input turn inherits consent.
    if (i->fileGesture) {
        drainJobs();
        i->fileGesture=0;
    }
    deliverMedia();
    drainJobs();
    i->ticks += 1;

    RECT bounds{};
    int width = 800, height = 600;
    POINT origin{ 0, 0 };
    if (client && IsWindow(client)) {
        GetClientRect(client, &bounds);
        width = bounds.right - bounds.left;
        height = bounds.bottom - bounds.top;
        origin.x = bounds.left; origin.y = bounds.top;
        ClientToScreen(client, &origin);
    }

    // Keep window.innerWidth/innerHeight current for clamping and wall scratch.
    {
        JSValue win = JS_GetPropertyStr(i->context, i->global, "window");
        JS_SetPropertyStr(i->context, win, "innerWidth", JS_NewInt32(i->context, width));
        JS_SetPropertyStr(i->context, win, "innerHeight", JS_NewInt32(i->context, height));
        JS_FreeValue(i->context, win);
    }

    const bool resized=width!=i->reportedWidth || height!=i->reportedHeight;
    bool motionChanged=false;
    if (i->watchMotion && (motionPreference_ || GetTickCount64()>=i->checkMotionAt)) {
        i->checkMotionAt=GetTickCount64()+1000;
        const bool reduced=prefersReducedMotion();
        motionChanged=i->observedMotion!=reduced;
        i->observedMotion=reduced;
    }
    if (resized) {
        i->reportedWidth=width;
        i->reportedHeight=height;
    }
    if ((resized || motionChanged) && JS_IsFunction(i->context,i->cleanup)) {
        i->budget(50);
        panel::Value callback(i->context,JS_GetPropertyStr(i->context,i->cleanup,"viewport"));
        JSValue args[]{JS_NewBool(i->context,resized),JS_NewBool(i->context,motionChanged)};
        panel::Value result(i->context,JS_Call(i->context,callback.v,JS_UNDEFINED,2,args));
        if (JS_IsException(result.v)) {
            JS_FreeValue(i->context,JS_GetException(i->context));
            lastError_=L"Plugin viewport notification failed.";
            return;
        }
        drainJobs();
        i->panelDirty=true;
    }

    // Only deliver new client-relative positions from a visible window.
    // A stationary sample must not trigger JavaScript or repaint a panel.
    if (visible && !i->settingsOnly && !JS_IsUndefined(i->mouseCallback)) {
        ViewportPointer::Sample sample;
        if (i->viewportPointer.read(client,i->overlay,width,height,sample)) {
            i->panelDirty = true;
            JSValue event = JS_NewObject(i->context);
            JS_SetPropertyStr(i->context, event, "clientX", JS_NewInt32(i->context, sample.local.x));
            JS_SetPropertyStr(i->context, event, "clientY", JS_NewInt32(i->context, sample.local.y));
            JS_SetPropertyStr(i->context, event, "movementX", JS_NewInt32(i->context, sample.movement.x));
            JS_SetPropertyStr(i->context, event, "movementY", JS_NewInt32(i->context, sample.movement.y));
            JSValue argv[1] = { event };
            // A once listener can unregister the native callback during dispatch.
            panel::Value callback(i->context,JS_DupValue(i->context,i->mouseCallback));
            JSValue returned = JS_Call(i->context, callback.v, callback.v, 1, argv);
            if (JS_IsException(returned)) {
                JSValue exception = JS_GetException(i->context);
                const char* message = JS_ToCString(i->context, exception);
                lastError_ = L"mousemove callback threw: " + narrowToWide(message ? message : "unknown");
                if (message) JS_FreeCString(i->context, message);
                JS_FreeValue(i->context, exception);
            }
            JS_FreeValue(i->context, returned);
            JS_FreeValue(i->context, event);
        }
    }
    // A frame request runs once. New requests wait a tick. Cancellation
    // before a callback's turn must still take effect.
    std::vector<uint32_t> frameIds;
    for (const auto& frame : i->frames) frameIds.push_back(frame.id);
    const auto frameTime = i->frameClock();
    for (const auto id : frameIds) {
        const auto at = std::find_if(i->frames.begin(), i->frames.end(), [id](const auto& f) { return id == f.id; });
        if (at == i->frames.end()) continue;
        JSValue callback = at->callback;
        i->panelDirty = true;
        i->frames.erase(at);
        JSValue argv[1] = { JS_NewFloat64(i->context, frameTime) };
        JSValue returned = JS_Call(i->context, callback, i->global, 1, argv);
        JS_FreeValue(i->context, callback);
        if (JS_IsException(returned)) {
            JSValue exception = JS_GetException(i->context);
            const char* message = JS_ToCString(i->context, exception);
            lastError_ = L"animation-frame callback threw: " + narrowToWide(message ? message : "unknown");
            if (message) JS_FreeCString(i->context, message);
            JS_FreeValue(i->context, exception);
        }
        JS_FreeValue(i->context, returned);
        JS_FreeValue(i->context, argv[0]);
    }

    if (!i->animating && i->frames.empty()) i->setMotionTimer(false);
    i->runTimers(lastError_);
    i->hadEventTurn = true;
    if (nativePanel_) {
        for (int edge=0;!i->settingsOnly && edge<2;++edge) {
            auto& stack=i->toasts[edge];
            if (!stack.active()) continue;
            i->budget(50);
            if (!stack.update(i->context,client,origin,width,height,i->userCss,edge!=0,i->tickHwnd,kNativeLayout)) {
                if (JS_HasException(i->context)) JS_FreeValue(i->context,JS_GetException(i->context));
                stack.reset(i->context);
                lastError_=L"Could not display the plugin toast.";
            }
        }
        RECT account{};
        DWORD clientPid{};
        GetWindowThreadProcessId(client, &clientPid);
        bool accountPanel = false, voiceStatus = false, notice = false, titlebar = false;
        uint32_t dialogId=0;
        int dialogWidth=0;
        {
            const panel::Value doc(i->context, JS_GetPropertyStr(i->context, i->global, "document"));
            const auto dialog=doc.get("bpDialog");
            if (JS_IsObject(dialog.v)) {
                dialogId=dialog.get("dialogId").u32();
                dialogWidth=static_cast<int>(std::clamp(dialog.get("dialogWidth").u32(),240u,960u));
            }
            const auto nodes = doc.get("body").get("childNodes");
            auto root = nodes.at(0);
            const auto slot = JS_IsObject(root.v) ? root.get("slot").text() : std::string{};
            notice = slot == "notice" && nodes.get("length").u32()==1;
            voiceStatus = !dialogId && slot == "voiceStatus";
            titlebar = !dialogId && slot == "titlebarTrailing";
            if (!dialogId) {
                const auto mount=voiceStatus ? root.get("bpSurfaceId").u32() : 0;
                if (i->voiceMount!=mount || !voiceStatus) i->resetVoice(mount);
            }
            accountPanel = voiceStatus || (!dialogId && slot == "accountPanel" &&
                root.get("childNodes").get("length").u32() != 0);
        }
        if (i->settingsOnly && !i->requestedDialog) return;
        const bool dialogChanged=dialogId!=i->dialogId;
        if (dialogChanged) {
            i->cancelFiles();
            i->editor.close();
            if (i->popup.active()) i->popup.close(i->context,i->global);
            if (!dialogId) {
                i->backdrop.close();
                i->returnToClient();
                i->endFocus();
            }
            i->resetPointer();
            i->wheelDelta=0;
            i->dialogId=dialogId;
            i->panelDirty=true;
        }
        if (i->settingsOnly && !dialogId) {
            // Never display a plugin's body, account slot or notice over the
            // manager, including the frame just after a modal is dismissed.
            if (dialogChanged) {
                i->setMotionTimer(false);
                i->clearLayer();
            }
            return;
        }
        const bool needsAccount = accountPanel && clientPid != GetCurrentProcessId();
        const bool anchored=needsAccount || titlebar;
        const UINT dpi = !accountPanel && !titlebar && !dialogId ? 96 : panelDpi_ ? panelDpi_(client) :
            (anchored || dialogId) ? GetDpiForWindow(client) : 96;
        bool voiceActive=false;
        if (anchored) {
            using Scope=panel::AccountAnchor::Scope;
            const auto scope=titlebar ? Scope::titlebar : Scope::account;
            if (!i->anchor || !i->anchor->owns(client,clientPid,scope) || i->anchor->watchesVoice()!=voiceStatus)
                i->anchor = std::make_unique<panel::AccountAnchor>(client,clientPid,i->tickHwnd,kNativeLayout,
                    scope,voiceStatus);
            if (!i->anchor->read(bounds, account, dpi, voiceStatus ? &voiceActive : nullptr)) {
                i->hideLayer();
                i->panelDirty = true;
                return;
            }
        } else {
            if (i->hasToasts() && !dialogId) i->trackMenus(client);
            else if (i->anchor && (dialogId || !i->overlay || !i->anchor->owns(client,clientPid,panel::AccountAnchor::Scope::menus)))
                i->anchor.reset();
        }
        if (voiceStatus) {
            if (!changeVoice(voiceActive ? client : nullptr)) return;
            if (!voiceActive) {
                if (i->overlay) i->clearLayer();
                return;
            }
        }
        if (i->hasToasts()) i->clipTransient();
        if (i->popup.active()) {
            i->budget(50);
            const bool scaledParent=accountPanel || titlebar || dialogId;
            const auto menuDpi=scaledParent ? dpi : panelDpi_ ? panelDpi_(client) :
                clientPid==GetCurrentProcessId() ? 96u : GetDpiForWindow(client);
            if (i->popup.tick(i->context, i->global, i->overlay, client, i->snapshot.cover.get(),
                              i->userCss, i->panelDirty, i->userAction, menuDpi, i->composed(),scaledParent))
                i->panelDirty = true;
            // Returning to an owned edit keeps the field and its selection
            // active. Blurring it here would drop the next context menu.
            const auto focus=GetFocus();
            if (!i->popup.active() && i->keyboard && clientPid!=GetCurrentProcessId() &&
                focus!=i->overlay && (!focus || focus!=i->editor.window()))
                i->endFocus();
        }
        const float scale = std::clamp(dpi, 96u, 480u) / 96.f;
        const int available = dialogId ? std::max(1,std::min({2048,width-32,static_cast<int>(std::round(dialogWidth*scale))})) :
            anchored ? account.right - account.left :
            notice ? std::min(width,2048) : static_cast<int>(std::round(320 * scale));
        if (i->availableWidth != available || i->panelScale != scale) {
            if (i->panelScale != scale) i->resetPointer();
            i->panelScale = scale;
            i->availableWidth = available;
            i->panelDirty = true;
        }
        // Without executed JS or a resize the previous bitmap is still current.
        // Movement and visibility changes only reposition the native window.
        bool changed = false;
        const bool resizedPanel=i->viewportWidth!=width || i->viewportHeight!=height;
        if (i->panelDirty || resizedPanel || i->motionDue) {
            const bool clockOnly=i->motionDue && !i->panelDirty && !resizedPanel;
            i->motionDue=false;
            i->panelDirty = false;
            i->viewportWidth = width;
            i->viewportHeight = height;
            std::vector<uint8_t> next;
            int w = 0, h = 0;
            i->pendingGlyphs.reset();
            if (!renderSurface(next,w,h,clockOnly,true) || w <= 0 || h <= 0 || w > width || h > height ||
                (!i->pendingGlyphs && next.size() != static_cast<size_t>(w) * h * 4)) {
                i->setMotionTimer(false);
                i->clearLayer();
                return;
            }
            if (i->buttonPress.retired(i->hitRegions) && !i->draggingItem) {
            i->resetPointer();
            i->requestInputFrame();
        }
        const bool interactive = dialogId || !i->hitRegions.empty();
            // Decide when opening the dialog. Keep the input owner stable
            // through nested modals, DPI changes, editor focus and fallback.
            const bool modalInput=dialogId && (i->dialogInput ||
                ((!i->overlay || dialogChanged) && !i->settingsOnly && !i->publisher && panel::display::available(client)));
            if (!i->overlay || i->acceptsInput!=interactive || i->dialogInput!=modalInput) {
                i->clearLayer();
                if (!i->createLayer(w,h,L"BetterPhoenix.Panel",interactive,modalInput)) {
                    lastError_ = L"Could not create the plugin panel.";
                    i->panelDirty = true;
                    return;
                }
                changed = true;
            } else if (i->layerWidth != w || i->layerHeight != h) {
                // A hover rule may resize the panel. Keep mouse tracking and
                // the HWND alive so resizing cannot trigger a spurious leave.
                i->releaseBitmap();
                if (!i->allocateBitmap(w, h)) {
                    i->clearLayer();
                    i->panelDirty = true;
                    return;
                }
                changed = true;
            }
            // Share the fast tick while either CSS or a script needs frames.
            i->setMotionTimer(i->animating || !i->frames.empty());
            if (i->controls) i->controls->update(i->hitRegions);
            if (i->pendingGlyphs) {
                changed|=i->pendingGlyphs.present(i->lastGlyphs,reinterpret_cast<BYTE*>(i->pixels),w,h);
            } else {
                // The selected DIB is already the last submitted BGRA frame.
                i->lastGlyphs.reset();
                if (changed || std::memcmp(i->pixels,next.data(),next.size())!=0) {
                    std::memcpy(i->pixels,next.data(),next.size());
                    changed=true;
                }
            }
        }
        if (i->overlay) {
            i->accountSlot=accountPanel;
            if (!accountPanel) i->finishListAccess();
            using Slot=panel::PanelStack::Slot;
            // Never let CSS overflow turn a title-bar item into a control
            // covering the adjacent native button or the conversation area.
            if (titlebar && (i->layerWidth>account.right-account.left ||
                             i->layerHeight>account.bottom-account.top)) {
                i->uploadDue|=changed;
                i->hideLayer();
                return;
            }
            const bool documentFlow=!dialogId && !titlebar && !notice && !accountPanel && i->cssPosition.x<0;
            const bool reserve=anchored || notice || documentFlow;
            const auto slot=titlebar ? Slot::titlebar : notice ? Slot::notice : documentFlow ? Slot::document :
                voiceStatus ? Slot::voice : Slot::account;
            RECT originBox=anchored ? account : RECT{0,std::min(notice ? 36 : i->surfaceY,height-i->layerHeight),width,height};
            if (!reserve) i->panelStack.reset();
            else if (!i->panelStack.reserve(i->overlay,client,i->tickHwnd,kNativeLayout,i->layerHeight,originBox,slot)) {
                // Keep the bitmap ready without rerasterizing on every idle
                // tick while a sibling occupies the remaining space.
                i->uploadDue|=changed;
                i->hideLayer();
                return;
            }
            POINT target = dialogId ?
                POINT{origin.x + (width - i->layerWidth)/2, origin.y + (height - i->layerHeight)/2} :
                titlebar ?
                POINT{origin.x + (originBox.left+originBox.right-i->layerWidth)/2,
                      origin.y + (originBox.top+originBox.bottom-i->layerHeight)/2} :
                needsAccount ?
                POINT{origin.x + originBox.left, origin.y + originBox.top - i->layerHeight} :
                notice ? POINT{origin.x + (width - i->layerWidth)/2, origin.y + originBox.top} :
                i->cssPosition.x>=0 ? POINT{origin.x + std::min<int>(i->cssPosition.x,width-i->layerWidth),
                                            origin.y + std::min<int>(i->cssPosition.y,height-i->layerHeight)} :
                POINT{origin.x + std::min(i->surfaceX, width - i->layerWidth),
                      origin.y + originBox.top};
            using Edge=panel::LayerMotion::Edge;
            const auto edge=dialogId ? Edge::center : titlebar ? Edge::topRight :
                needsAccount ? Edge::bottom : notice ? Edge::topCenter : Edge::origin;
            if (!i->presentLayer(client,target,changed,origin,{width,height},edge,dialogChanged && dialogId) ||
                (dialogId && !i->backdrop.present(i->overlay,client,origin,width,height,i->dialogInput,i->dialogFrame.active()))) {
                i->hideLayer();
                i->uploadDue=true;
                i->panelDirty = true;
                return;
            }
            if (dialogChanged && dialogId) {
                // Never pull an unrelated foreground application out of focus.
                if (i->keyboard) i->queueKey("key:focus");
                else if (GetForegroundWindow()==client) SetForegroundWindow(i->overlay);
            }
            if (i->popup.active() && !i->popup.follow(target,origin)) i->popup.close(i->context,i->global);
            i->editor.place(i->overlay,i->hitRegions);
            if (i->popup.active() || i->editor.window() || i->buttonPress.held()) i->tooltip.close();
            else i->tooltip.update(i->overlay,target,i->hint,client,origin,i->composed() ? SIZE{width,height} : SIZE{});
            if (i->popup.active() || !i->hint.text.empty()) i->clipTransient();
        }
        return;
    }
    if (!i->sheet.empty()) {
        i->viewportWidth = width;
        i->viewportHeight = height;
        if (i->surfaceDir.empty()) i->presentSprite(client, origin, width, height);
    }
    publishCompositorSurface();
}

std::string JsCompatRuntime::debugRun(const char* script) {
    auto* impl = impl_;
    if (!impl || !impl->context) { fprintf(stderr, "debugRun: no context\n"); return ""; }
    impl->panelDirty = true;
    impl->budget(500);
    JSValue val = JS_Eval(impl->context, script, std::strlen(script), "<debug>", JS_EVAL_TYPE_GLOBAL);
    std::string result;
    if (JS_IsException(val)) {
        JSValue exc = JS_GetException(impl->context);
        const char* msg = JS_ToCString(impl->context, exc);
        result = msg ? msg : "unknown error";
        if (msg) JS_FreeCString(impl->context, msg);
        JS_FreeValue(impl->context, exc);
    } else {
        const char* str = JS_ToCString(impl->context, val);
        result = str ? str : "";
        if (str) JS_FreeCString(impl->context, str);
    }
    JS_FreeValue(impl->context, val);
    return result;
}

bool JsCompatRuntime::remount() {
    // Re-eval the bundle in the same context (used by the gate after start).
    if (!impl_ || !impl_->context) return false;
    const char* bootScript = impl_->bootScript;
    if (!bootScript) return false;
    impl_->budget(500);
    JSValue val = JS_Eval(impl_->context, bootScript, std::strlen(bootScript), "<remount>", JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(val)) { JS_FreeValue(impl_->context, val); return false; }
    JS_FreeValue(impl_->context, val);
    return true;
}

std::wstring JsCompatRuntime::shortcutSource() const {
    return impl_ && impl_->started ? impl_->shortcutSource : std::wstring{};
}

bool JsCompatRuntime::shortcut(WORD word) {
    auto* i=impl_;
    if (!i || !i->context || !JS_IsFunction(i->context,i->cleanup)) return false;
    auto* ctx=i->context;
    i->budget(50);
    panel::Value fn(ctx,JS_GetPropertyStr(ctx,i->cleanup,"shortcut"));
    if (!JS_IsFunction(ctx,fn.v)) return false;
    JSValue key=JS_NewUint32(ctx,word);
    panel::Value result(ctx,JS_Call(ctx,fn.v,JS_UNDEFINED,1,&key));
    if (JS_IsException(result.v)) {
        panel::Value error(ctx,JS_GetException(ctx));
        return false;
    }
    if (word) {
        i->panelDirty=true;
        if (!flushStorage()) return false;
    }
    return JS_ToBool(ctx,result.v)>0;
}

std::string JsCompatRuntime::commandView(const std::string& request) {
    auto* i=impl_;
    if (!i || !i->context || i->interrupted || !hasCommandWindow() || request.size()>=65536 ||
        !JS_IsFunction(i->context,i->cleanup)) return {};
    i->budget(350);
    auto* ctx=i->context;
    panel::Value handler(ctx,JS_GetPropertyStr(ctx,i->cleanup,"commands"));
    if (!JS_IsFunction(ctx,handler.v)) return {};
    panel::Value data(ctx,JS_NewStringLen(ctx,request.data(),request.size()));
    if (JS_IsException(data.v)) { JS_FreeValue(ctx,JS_GetException(ctx)); return {}; }
    std::wstring error;
    panel::Value result(ctx,i->settle(JS_Call(ctx,handler.v,JS_UNDEFINED,1,&data.v),error,true));
    i->panelDirty=true;
    // A command can open or replace a dialog while its worker is idle.
    // Queue one input frame, just as for a click in an existing panel.
    i->requestInputFrame();
    if (JS_IsException(result.v)) {
        // A rejected or stalled command may have run. Never replay it, and
        // retire its local result sink before accepting another invocation.
        JS_FreeValue(ctx,JS_GetException(ctx));
        if (!i->interrupted) {
            panel::Value cancel(ctx,JS_GetPropertyStr(ctx,i->cleanup,"cancelCommand"));
            panel::Value reply(ctx,JS_Call(ctx,cancel.v,JS_UNDEFINED,0,nullptr));
            if (JS_IsException(reply.v)) JS_FreeValue(ctx,JS_GetException(ctx));
        }
        return R"({"error":"The command did not finish. Check the plugin before trying again."})";
    }
    std::string response;
    if (!JS_IsString(result.v) || !readString(ctx,result.v,response) || response.size()>=65536)
        return R"({"error":"This command returned too much data for the local window."})";
    return response;
}

void JsCompatRuntime::enableSettingsOnly() {
    impl_->settingsOnly=true;
    enableNativePanel();
}
uint32_t JsCompatRuntime::requestedData() const { return impl_ ? impl_->requestedData : 0; }
bool JsCompatRuntime::settingsOnly() const { return impl_->settingsOnly; }
bool JsCompatRuntime::usesEditorLibrary() const { return impl_->settingsOnly && impl_->libraryEditor; }
bool JsCompatRuntime::fileDialogOpen() const { return impl_->files.active(); }
bool JsCompatRuntime::settingsDialogOpen() const { return impl_->dialogId!=0; }

bool JsCompatRuntime::hasSettings() {
    auto* i = impl_;
    if (!i || !i->context || !i->hasLifecycle || i->interrupted) return false;
    i->budget(50);
    panel::Value fn(i->context, JS_GetPropertyStr(i->context, i->lifecycle,
        i->betterDiscord ? "getSettingsPanel" : "editSettings"));
    if (JS_IsException(fn.v)) {
        panel::Value error(i->context, JS_GetException(i->context));
        return false;
    }
    return JS_IsFunction(i->context, fn.v);
}

std::string JsCompatRuntime::editSettings(const std::string& request, const vencord::SettingViews* views) {
    if (!hasSettings()) return {};
    auto* i = impl_;
    // A dialog is a separate user event. A newly launched worker may receive
    // it before its first timer tick, while lazy imports still defer property
    // reads for same-turn destructuring. Run the normal due tasks once.
    if (!i->hadEventTurn && (i->betterDiscord || request=="dialog")) {
        tick();
        if (i->interrupted || !i->context) return {};
    }
    auto* ctx = i->context;
    i->budget(150);
    std::string title;
    if (i->betterDiscord || request == "dialog") {
        const auto client = resolver_ ? resolver_() : i->clientWindow;
        if (!client || !IsWindow(client))
            return R"({"rows":[],"restart":false,"error":"Open Phoenix to view this plugin's settings."})";
    }
    if (i->betterDiscord) {
        if (!request.empty()) return {};
        title=wideToNarrow(i->sourceFile.stem().stem().wstring());
    }
    const auto& argument=i->betterDiscord ? title : request;
    panel::Value fn(ctx, i->betterDiscord ? JS_GetPropertyStr(ctx, i->cleanup, "openSettings")
                                         : JS_GetPropertyStr(ctx, i->lifecycle, "editSettings"));
    panel::Value arg(ctx, JS_NewStringLen(ctx, argument.data(), argument.size()));
    if (JS_IsException(fn.v) || JS_IsException(arg.v)) {
        panel::Value error(ctx, JS_GetException(ctx));
        return {};
    }
    // The factory contains only module records and comes from the checked
    // local framework. No code or files are accepted over the view channel.
    panel::Value factory(ctx, views && !i->betterDiscord && request=="dialog"
        ? JS_Eval(ctx,views->factory().c_str(),views->factory().size(),"<setting-views>",JS_EVAL_TYPE_GLOBAL)
        : JS_UNDEFINED);
    if (JS_IsException(factory.v)) {
        panel::Value error(ctx,JS_GetException(ctx));
        return {};
    }
    // The detached BetterDiscord editor may discard an unseen startup
    // changelog. A live worker keeps its existing stack of open dialogs.
    JSValueConst args[]={arg.v,i->betterDiscord ? JS_NewBool(ctx,i->settingsOnly) : factory.v};
    panel::Value result(ctx, JS_Call(ctx, fn.v, i->lifecycle, (i->betterDiscord || views) ? 2 : 1, args));
    if (JS_IsException(result.v)) {
        panel::Value error(ctx, JS_GetException(ctx));
        return {};
    }
    if (i->settingsOnly && (i->betterDiscord || request=="dialog")) i->requestedDialog=true;
    if (i->betterDiscord || !request.empty()) i->panelDirty = true;
    std::string out;
    if (!JS_IsString(result.v) || !readString(ctx, result.v, out) || !flushStorage()) return {};
    return out;
}

bool JsCompatRuntime::hasLifecycle() const { return impl_ && impl_->hasLifecycle; }

bool JsCompatRuntime::invokeLifecycle(const char* which) {
    auto* i = impl_;
    if (!i || !i->hasLifecycle || !i->context || i->interrupted || i->settingsOnly) return false;
    lastError_.clear();
    i->budget(250);
    i->panelDirty = true;
    JSValue fn = JS_GetPropertyStr(i->context, i->lifecycle, which);
    if (!JS_IsFunction(i->context, fn)) { JS_FreeValue(i->context, fn); return false; }
    JSValue returned = JS_UNDEFINED;
    if (!std::strcmp(which, "start") || !std::strcmp(which, "stop")) {
        const bool starting = !std::strcmp(which, "start");
        panel::Value hook(i->context, JS_GetPropertyStr(i->context, i->tree, starting ? "activate" : "deactivate"));
        const bool observe = starting && i->betterDiscord;
        returned = JS_Call(i->context, hook.v, i->tree, observe ? 1 : 0, observe ? &i->lifecycle : nullptr);
        i->watchNavigation=observe && JS_IsBool(returned) && JS_ToBool(i->context,returned)>0;
        i->pendingNavigation=nullptr;
    }
    if (!JS_IsException(returned)) {
        JS_FreeValue(i->context, returned);
        returned = JS_Call(i->context, fn, i->lifecycle, 0, nullptr);
    }
    JS_FreeValue(i->context, fn);
    returned = i->settle(returned, lastError_);
    const bool failed = JS_IsException(returned);
    const bool stopping = !strcmp(which, "stop");
    if (stopping || failed) {
        i->watchNavigation=false;
        i->pendingNavigation=nullptr;
        i->resetVoice();
        if (i->anchor && i->anchor->watchesVoice()) {
            i->anchor.reset();
            i->clearLayer();
        }
    }
    if ((stopping || failed) && !i->interrupted && JS_IsFunction(i->context, i->cleanup)) {
        // A throwing stop must not retain subscriptions or hide its own error.
        JSValue original = failed ? JS_GetException(i->context) : JS_UNDEFINED;
        JS_FreeValue(i->context, returned);
        returned = JS_Call(i->context, i->cleanup, JS_UNDEFINED, 0, nullptr);
        if (failed) {
            if (JS_IsException(returned)) JS_FreeValue(i->context, JS_GetException(i->context));
            JS_FreeValue(i->context, returned);
            returned = JS_Throw(i->context, original);
        }
    }
    if (JS_IsException(returned)) {
        JSValue exception = JS_GetException(i->context);
        const char* message = JS_ToCString(i->context, exception);
        lastError_ = stopping ? L"Could not stop the plugin. " : L"Could not start the plugin. ";
        lastError_ += narrowToWide(message ? message : "Unknown plugin error.");
        if (message) JS_FreeCString(i->context, message);
        JS_FreeValue(i->context, exception);
        JS_FreeValue(i->context, returned);
        return false;
    }
    JS_FreeValue(i->context, returned);
    return true;
}



void JsCompatRuntime::enableSpeechOutput() { impl_->allowSpeech=true; }
void JsCompatRuntime::enableAudioOutput() { impl_->allowAudio=true; }
std::uint64_t JsCompatRuntime::speechBytesProduced() const { return impl_->speech ? impl_->speech->produced() : 0; }

void JsCompatRuntime::stop() {
    auto* i = impl_;
    i->resetVoice();
    i->motionDue=false;
    i->radial.reset();
    i->glyphs.reset();
    i->lastGlyphs.reset();
    i->pendingGlyphs.reset();
    i->outputClosed=true;
    i->speech.reset();
    i->audio.reset();
    if (i->context) JS_FreeValue(i->context, i->mediaReply);
    i->mediaReply = JS_UNDEFINED;
    i->media.reset();
    i->snapshot = {};
    if (!i->surfaceDir.empty() && !i->lastSurfaceEmpty) {
        std::error_code ec;
        for (const auto* suffix : { ".json", ".bgra", ".json.tmp", ".bgra.tmp" })
            std::filesystem::remove(i->surfaceDir / (i->surfaceName + suffix), ec);
        i->lastSurfaceEmpty = true;
        i->lastSurfaceBuf.clear();
    }
    i->anchor.reset();
    if (i->workers) i->workers->clear();
    if (i->tickHwnd) {
        i->setMotionTimer(false);
        KillTimer(i->tickHwnd,kTickTimer);
        KillTimer(i->tickHwnd,kAudioTimer);
        KillTimer(i->tickHwnd,kInputTimer);
        i->inputPending = i->dragTimer = false;
        DestroyWindow(i->tickHwnd);
        i->tickHwnd = nullptr;
    }
    i->clearLayer();
    i->panelDirty = true;
    i->lastSurfaceBuf.clear();
    if (i->context) {
        {
            i->budget(100);
            if (!i->interrupted && JS_IsFunction(i->context,i->cleanup)) {
                panel::Value disposed(i->context,JS_Call(i->context,i->cleanup,JS_UNDEFINED,0,nullptr));
                if (JS_IsException(disposed.v)) {
                    panel::Value error(i->context,JS_GetException(i->context));
                    lastError_ = L"Plugin UI cleanup failed.";
                }
            }
            if (!i->interrupted && JS_IsObject(i->tree)) {
                panel::Value unload(i->context,JS_GetPropertyStr(i->context,i->tree,"unload"));
                panel::Value unloaded(i->context,JS_Call(i->context,unload.v,i->tree,0,nullptr));
                if (JS_IsException(unloaded.v)) {
                    panel::Value error(i->context,JS_GetException(i->context));
                    lastError_ = L"Plugin unload callback failed.";
                }
            }
        }
        for (size_t ti = 0; ti < i->timers.size(); ++ti) JS_FreeValue(i->context, i->timers[ti].callback);
        i->timers.clear();
        for (const auto& frame : i->frames) JS_FreeValue(i->context, frame.callback);
        i->frames.clear();
        JS_FreeValue(i->context, i->mouseCallback);
        JS_FreeValue(i->context, i->tree);
        JS_FreeValue(i->context, i->cleanup);
        i->cleanup = JS_UNDEFINED;
        JS_FreeValue(i->context, i->lifecycle);
            i->hitRegions.clear();
        JS_FreeValue(i->context, i->userCss);
        i->userCss=JS_UNDEFINED;
        for (auto& stack:i->toasts) stack.reset(i->context);
        JS_FreeValue(i->context, i->panelLayout);
        i->panelLayout = JS_UNDEFINED;
        JS_FreeValue(i->context, i->global);
        i->mouseCallback = JS_UNDEFINED;
        i->viewportPointer.reset();
        i->tree = JS_UNDEFINED;
        i->lifecycle = JS_UNDEFINED;
        i->global = JS_UNDEFINED;
        if (!i->interrupted) flushStorage();
        i->accepted = false;
        i->hasLifecycle = false;
    i->betterDiscord = false;
        i->workers.reset();
        JS_FreeContext(i->context);
    }
    if (i->context) registry().byContext.erase(i->context);
    i->heap.reset();
    i->context = nullptr;
    i->runtime = nullptr;
    i->started = false;
}

} // namespace bp::compat
