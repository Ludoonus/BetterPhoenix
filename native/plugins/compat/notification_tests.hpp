// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../panel_limits.hpp"
#include <objbase.h>
#include <gdiplus.h>

namespace bp::test {
inline bool originalNotifications(HWND client, const fs::path& root, const std::string& script) {
    for (auto name:{"@api/Notifications/Notifications.tsx","@api/Notifications/NotificationComponent.tsx",
                   "@api/Notifications/styles.css","@api/Notifications/notificationLog.tsx","@utils/Queue.ts"})
        if (script.find(name)==std::string::npos) {
            std::printf("FAIL missing module %s\n",name);
            return false;
        }
    const auto file=root/L"alerts.vencord.js";
    std::ofstream(file,std::ios::binary)<<script;
    compat::JsCompatRuntime runtime(client,{},file);
    runtime.enableNativePanel();
    ShowWindow(client,SW_SHOWNOACTIVATE);
    if (!runtime.start() || !runtime.invokeLifecycle("start")) {
        std::printf("FAIL notification start %ls %ls\n",runtime.error().c_str(),runtime.lastError().c_str());
        return false;
    }
    const auto state=[&]{return runtime.debugRun("alertState()");};
    int w{},h{};
    const auto frame=[&](bool top) {
        runtime.tick();
        RECT bounds{}, layer{};
        POINT origin{};
        std::vector<uint8_t> pixels;
        if (!GetClientRect(client,&bounds) || !ClientToScreen(client,&origin) ||
            !GetWindowRect(runtime.keyboardPanel(),&layer) || !runtime.paintCompositorSurface(pixels,w,h) ||
            w!=std::min<LONG>(400,(bounds.right+3)/4) || h<bounds.bottom/10 || layer.right-layer.left!=w ||
            layer.right!=origin.x+bounds.right-16 ||
            (top ? layer.top!=origin.y+48 : layer.bottom!=origin.y+bounds.bottom-16)) {
            std::printf("FAIL notification frame %dx%d at %ld,%ld in %ldx%ld %s %ls\n",
                w,h,layer.left,layer.top,bounds.right,bounds.bottom,state().c_str(),runtime.lastError().c_str());
            return false;
        }
        const auto foreground=GetForegroundWindow();
        const bool focused=foreground && (foreground==client || foreground==runtime.keyboardPanel());
        if (runtime.debugRun("document.hasFocus()")!=(focused ? "true" : "false")) return false;
        const auto alpha=pixels[4*(10*w+10)+3];
        // GDI+ antialiasing can leave a trace of alpha at rounded edges.
        if (alpha!=255 || pixels[3]>4) {
            std::printf("FAIL notification alpha %u corner %u\n",alpha,pixels[3]);
            return false;
        }
        if (!top && state()=="Relationship Notifier:Local test::true") {
            // The uppercase title needs two lines at 200 px. Inspect the second
            // line before the paragraph starts, away from the dismiss icon.
            size_t ink{};
            for (int y=46; y<60 && y<h; ++y) for (int x=20; x<w-45; ++x)
                if (pixels[4*(y*w+x)+2]>120) ++ink;
            size_t body{};
            for (int y=72; y<h-16; ++y) for (int x=20; x<w-20; ++x)
                if (pixels[4*(y*w+x)+2]>120) ++body;
            const auto bar=4*((h-2)*w+12);
            if (ink<15 || body<15 || pixels[bar]!=0xf2 || pixels[bar+1]!=0x65 || pixels[bar+2]!=0x58) {
                std::printf("FAIL notification text or progress height=%d title=%zu body=%zu blue=%u\n",
                    h,ink,body,pixels[bar]);
                return false;
            }
        }
        return true;
    };
    if (!frame(false) || state()!="Relationship Notifier:Local test::true") return false;
    const auto sheet=root/L"notification-panel.css";
    if (fs::exists(sheet)) {
        if (fs::file_size(sheet)>bp::maxPanelCssBytes) return false;
        std::ifstream input(sheet,std::ios::binary);
        const std::string css((std::istreambuf_iterator<char>(input)),{});
        if (css.empty()) return false;
        auto sample=[&](const wchar_t* name) {
            runtime.tick();
            std::vector<uint8_t> pixels;
            int width{},height{};
            if (!runtime.paintCompositorSurface(pixels,width,height) || width<=10 || height<=10)
                throw std::runtime_error("Missing native notification surface");
            // The native compositor already supplies premultiplied BGRA.
            // Retain only this local fixture surface, never a desktop capture.
            const auto frameFile=root/name;
            CLSID png{};
            Gdiplus::Bitmap image(width,height,width*4,PixelFormat32bppPARGB,pixels.data());
            if (fs::exists(frameFile) || FAILED(CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}",&png)) ||
                image.Save(frameFile.c_str(),&png,nullptr)!=Gdiplus::Ok)
                throw std::runtime_error("Could not retain notification frame");
            const auto* pixel=pixels.data()+4*(10*width+10);
            return (unsigned(pixel[2])<<24)|(unsigned(pixel[1])<<16)|(unsigned(pixel[0])<<8)|pixel[3];
        };
        const auto before=sample(L"before.png");
        runtime.setPanelCss(css);
        const auto during=sample(L"themed.png");
        runtime.setPanelCss("");
        const auto after=sample(L"restored.png");
        if (before==during || after!=before) {
            std::printf("FAIL native notification RGBA %08x %08x %08x\n",before,during,after);
            return false;
        }
        std::printf("PASS native notification premultiplied RGBA %08x %08x %08x\n",before,during,after);
    }
    if (!clickPanel(runtime,client,35,30) || !frame(false) || state()!="Next:Queued:original:true") {
        std::printf("FAIL original notification callback %s %ls\n",state().c_str(),runtime.lastError().c_str());
        return false;
    }
    runtime.debugRun("inspectLog(); changePosition()");
    if (!frame(true) || runtime.debugRun("globalThis.saved")!="true" ||
        !clickPanel(runtime,client,35,30) || state()!="Next:Queued:original,click:true" ||
        !clickPanel(runtime,client,w-32,32) || state()!="::original,click,close:true" || runtime.overlayVisible()) {
        std::printf("FAIL notification queue or log %s saved=%s %ls\n",state().c_str(),
            runtime.debugRun("globalThis.saved").c_str(),runtime.lastError().c_str());
        return false;
    }
    // A populated log exercises the original list, timestamps, nested
    // preferences and asynchronous confirmation without desktop messages.
    const auto has=[&](const char* text) {
        return runtime.debugRun("document.bpDialog?.textContent").find(text)!=std::string::npos;
    };
    const auto action=[&](const char* label) {
        const auto source=std::string("logAction('")+label+"')";
        const auto result=runtime.debugRun(source.c_str());
        pumpPanel(runtime,120);
        return result=="true";
    };
    const auto dismiss=[&] {
        dialogKey(runtime,VK_ESCAPE);
        pumpPanel(runtime,120);
    };
    runtime.debugRun("void openLog()");
    pumpPanel(runtime,270);
    if (!runtime.settingsDialogOpen() || !has("Local row 12") || has("Local row 13") ||
        !action("Next") || !has("Local row 16") || has("Local row 12") ||
        !action("Previous") || !action("Notification Settings") ||
        !has("Notification Timeout") || !has("Notification Log Limit")) {
        std::printf("FAIL opening local notification history or preferences %ls\n",runtime.lastError().c_str());
        return false;
    }
    dismiss();
    if (!has("Local row 12") || !action("Clear Notification Log") || !has("16 notifications")) return false;
    dismiss();
    if (!has("Local row 12") || !action("Clear Notification Log") || !action("Do it!")) return false;
    for (int i=0;i<30 && !has("No notifications yet");++i) pumpPanel(runtime,30);
    if (!has("No notifications yet")) return false;
    dismiss();
    if (runtime.settingsDialogOpen()) return false;
    std::puts("PASS original notification history pages, preferences, cancellation and clear");
    runtime.stop();
    if (runtime.overlayVisible()) return false;
    std::puts("PASS original Vencord Notifications, RelationshipNotifier callback, queue, CSS, native input and log");
    return true;
}
} // namespace bp::test
