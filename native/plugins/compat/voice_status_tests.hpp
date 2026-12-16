// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "layer_motion_tests.hpp"
#include "player_frame_test.hpp"

namespace bp::test {
// A patch may be removed and reinstalled in one settings callback. There
// is no intermediate native tick to observe the empty document.
inline bool voiceReplacement(const fs::path& root, MotionPeer& peer) {
    const auto file=root/L"VoiceReplacement.plugin.js";
    if (fs::exists(file) || !(std::ofstream(file,std::ios::binary) << R"JS(/**
 * @name VoiceReplacement
 * @version 1.0.0
 * @author Test
 * @description Status replacement in a single turn
 */
const { Patcher, React, Webpack } = BdApi;
const { Link } = Webpack.getByKeys("Link");
let cancel;
globalThis.installStatus = text => {
    cancel?.();
    cancel = Patcher.after("VoiceReplacement", Link, "render", () =>
        React.createElement("span", { id: "inserted" }, text));
};
module.exports = class {
    start() { installStatus("first"); }
    stop() { cancel(); }
};
)JS")) return false;
    compat::JsCompatRuntime test(peer.window,{},file);
    test.setClientWindowResolver([&] { return peer.valid() ? peer.window : nullptr; });
    test.enableNativePanel();
    const auto shown=[&](const char* expected) {
        const auto until=GetTickCount64()+2200;
        do {
            if (!peer.valid() || !pumpPanel(test,15)) return false;
            if (panelFor(peer.window) && test.debugRun("document.getElementById('inserted')?.textContent")==expected)
                return true;
        } while (GetTickCount64()<until);
        std::printf("FAIL dynamic status %s %.160ls %.160ls\n",expected,test.error().c_str(),test.lastError().c_str());
        return false;
    };
    if (!test.start() || !test.invokeLifecycle("start")) {
        std::printf("FAIL replacement setup %.160ls %.160ls\n",test.error().c_str(),test.lastError().c_str());
        return false;
    }
    test.tick();
    if (!shown("first") || test.debugRun("installStatus('second'); 'ok'")!="ok" ||
        !shown("second")) return false;
    // A failed connection must not retry every 100 ms. Replacing the
    // component recovers immediately without a disconnect.
    if (test.debugRun(R"JS(
        installStatus("fails");
        globalThis.attempts=0;
        document.body.firstChild.bpSetAvailable=() => { ++attempts; throw Error("Fixture failure"); };
        "ok"
    )JS")!="ok" || !pumpPanel(test,750) || test.debugRun("attempts")!="1" || panelFor(peer.window) ||
        test.debugRun("installStatus('recovered'); 'ok'")!="ok" ||
        !shown("recovered") || !test.invokeLifecycle("stop")) return false;
    test.stop();
    if (panelFor(peer.window)) return false;
    std::puts("PASS BetterDiscord same-turn voice patch replacement");
    return true;
}

// The adapter reads a structural insertion and maps ordinary props. The
// plugin chooses its export, prop names and output. No replacement runs.
inline bool voiceDeclarations(const fs::path& root, MotionPeer& peer) {
    unsigned seq=0;
    const auto check=[&](const char* fields,bool valid) {
        const auto name="voice-projection-"+std::to_string(++seq);
        const auto folder=root/name;
        if (!fs::create_directory(folder)) return false;
        if (!(std::ofstream(folder/"index.tsx",std::ios::binary) << R"VC(
import definePlugin from "@utils/types";
import { React } from "@webpack/common";
export default definePlugin({
    name: "LocalBadge",
    description: "Check declarative child insertion",
    authors: [],
    patches: [{
        find: '"RTCConnectionMenu"',
        replacement: { match: /(children:)(\w+)/, replace: '$1[$2, $self.showBadge({)VC"
            << fields << R"VC(})]' }
    }],
    showBadge({ token, unavailable }) {
        return <span id="badge">{unavailable === undefined ? token : "unexpected"}</span>;
    }
});
)VC")) return false;
        const auto file=root/(name+".vencord.js");
        if (fs::exists(file) || !(std::ofstream(file,std::ios::binary)<<vencord::compile(folder).script)) return false;
        compat::JsCompatRuntime runtime(peer.window,{},file);
        runtime.setClientWindowResolver([&] { return peer.valid() ? peer.window : nullptr; });
        runtime.enableNativePanel();
        if (!runtime.start()) return false;
        const bool started=runtime.invokeLifecycle("start");
        bool pass=started==valid;
        if (started && valid) {
            runtime.tick();
            const auto until=GetTickCount64()+2600;
            while (peer.valid() && !panelFor(peer.window) && GetTickCount64()<until)
                if (!pumpPanel(runtime,15)) return false;
            pass=panelFor(peer.window) &&
                 runtime.debugRun("document.getElementById('badge')?.textContent").starts_with("local:voice/");
        } else if (!valid) {
            pass=pass && runtime.lastError().find(L"component")!=std::wstring::npos &&
                runtime.debugRun("typeof globalThis.evaluated")=="undefined";
        }
        if (!pass) std::printf("FAIL voice projection %u started=%d %.160ls %.160ls\n",
                              seq,started,runtime.error().c_str(),runtime.lastError().c_str());
        if (started && !runtime.invokeLifecycle("stop")) return false;
        runtime.stop();
        return pass && !panelFor(peer.window);
    };
    if (!check(" token: this?.props?.channel?.id, unavailable: this.props.missing.name, ",true)) return false;
    for (const auto fields:{
        " token: this.props.channel.id, token: this.props.channel.id ",
        " token: this.props.channel.id.toString() ",
        " token: this.props.channel.constructor ",
        " token: (globalThis.evaluated = true) ",
        " token: this.props.a.b.c.d.e.f.g ",
        " ref: this.props.channel.id "})
        if (!check(fields,false)) return false;
    std::puts("PASS arbitrary component and prop names, missing values, duplicate, expression and projection limits");
    return true;
}

// Use the pinned repository and an independent UIA provider. Never join,
// leave or inspect a call, and never send a message to the real client.
inline bool originalVoiceStatus() {
    const auto root=fs::canonical(fs::current_path());
    PluginArchive archive(root/L"Vencord.zip");
    if (!repository::verified(archive.bytes()) || !fs::is_regular_file(root/L"portable.flag")) return false;
    const auto& entries=archive.entries();
    const auto entry=std::find_if(entries.begin(),entries.end(),[](const auto& e) {
        return !e.betterDiscord && e.label=="callTimer";
    });
    if (entry==entries.end()) return false;
    const auto script=vencord::compile(archive,*entry).script;
    if (script.find("@utils/react.ts")==script.npos || script.find("@utils/text.ts")==script.npos)
        return false;
    const auto file=root/L"voice-status.vencord.js";
    if (fs::exists(file) || !(std::ofstream(file,std::ios::binary) << script)) return false;
    MotionPeer peer;
    if (!peer.start(true)) return false;
    const auto group=GetDlgItem(peer.window,77);
    if (!group || GetParent(group)!=peer.window) return false;
    compat::JsCompatRuntime runtime(peer.window,{},file);
    runtime.setClientWindowResolver([&] { return peer.valid() ? peer.window : nullptr; });
    runtime.enableNativePanel();
    const auto text=[&] {
        return runtime.debugRun("document.querySelector('.vc-callTimer-timer')?.textContent ?? ''");
    };
    const auto fail=[&](const char* stage) {
        std::printf("FAIL original voice %s visible=%d frames=%llu %.160ls %.160ls\n",stage,
            runtime.overlayVisible(),runtime.framesRendered(),runtime.error().c_str(),runtime.lastError().c_str());
        return false;
    };
    if (!runtime.start() || !runtime.invokeLifecycle("start")) return fail("start");
    runtime.tick();
    const auto send=[&](unsigned mode) {
        return peer.valid() && PostMessageW(peer.window,testVoiceControl,mode,0);
    };
    const auto wait=[&](bool shown,unsigned limit=3000) {
        const auto until=GetTickCount64()+limit;
        do {
            if (!peer.valid() || !pumpPanel(runtime,20)) return false;
            const bool found=panelFor(peer.window)!=nullptr;
            if (shown==found && runtime.overlayVisible()==shown && text().empty()!=shown) return true;
        } while (GetTickCount64()<until);
        std::printf("Voice slot %.120s text %.80s\n",
            runtime.debugRun("document.body.firstChild?.slot").c_str(),text().c_str());
        return false;
    };
    const auto frame=[&]() {
        std::vector<uint8_t> image;
        int w{},h{};
        if (!runtime.paintCompositorSurface(image,w,h) || w<100 || h<8 || h>96) image.clear();
        return image;
    };
    if (!pumpPanel(runtime,700) || !wait(false)) return fail("inactive");
    for (unsigned mode:{4u,5u,6u,7u,8u}) {
        if (!send(mode) || !pumpPanel(runtime,900) || panelFor(peer.window) || !text().empty())
            return fail("wrong control");
    }
    if (!send(1) || !wait(true)) return fail("presence");
    const bool initial=text()=="00:00";
    const auto first=frame();
    const auto panel=panelFor(peer.window);
    RECT area{},anchor{};
    if (!initial || first.empty() || !panel || !GetWindowRect(panel,&area) ||
        !GetWindowRect(group,&anchor) || area.bottom!=anchor.top || area.left!=anchor.left ||
        area.right!=anchor.right) {
        std::printf("Voice start %.80s bytes=%zu width=%ld anchor=%ld\n",text().c_str(),first.size(),
            area.right-area.left,anchor.right-anchor.left);
        return fail("placement");
    }
    if (!pumpPanel(runtime,1350) || text()=="00:00" || text().empty() ||
        frame()==first || panelFor(peer.window)!=panel) return fail("progress");
    std::printf("Voice elapsed %.80s\n",text().c_str());
    // Verify inheritance, not just the selector match. The backdrop must
    // cover the sidebar, text should repaint and the hit window stays put.
    const auto themed=[&](const char* css) {
        runtime.setPanelCss(css);
        runtime.tick();
        return frame();
    };
    const auto red=themed(".panels_ab12cd{--text-voice-connected:#ff2035;--bp-account-surface:#142838}");
    const auto blue=themed(".bp-voiceStatus{--text-voice-connected:#2073ff;--bp-account-surface:#142838}");
    unsigned warm{},cool{};
    if (red.empty() || red.size()!=blue.size() || red[0]!=0x38 || red[1]!=0x28 ||
        red[2]!=0x14 || red[3]!=255 || panelFor(peer.window)!=panel ||
        runtime.debugRun("document.querySelector('.bp-voiceStatus')===null")!="true")
        return fail("host styles");
    for (size_t n=0;n<red.size();n+=4) {
        warm+=red[n+2]>red[n]+70;
        cool+=blue[n]>blue[n+2]+70;
    }
    if (warm<6 || cool<6) return fail("text colors");
    runtime.setPanelCss("");
    if (!send(0) || !wait(false)) return fail("leave");
    const auto count=runtime.framesRendered();
    if (!pumpPanel(runtime,1250) || runtime.framesRendered()!=count || !text().empty())
        return fail("inactive timer");
    for (unsigned mode:{2u,3u}) {
        if (!send(mode) || !wait(true) || text()!="00:00" || !send(0) || !wait(false))
            return fail("rejoin");
    }
    if (!send(1) || !wait(true) || !runtime.invokeLifecycle("stop")) return fail("stop");
    runtime.stop();
    if (panelFor(peer.window)) return false;
    const auto folder=root/L"standalone-clock";
    if (!fs::create_directory(folder)) return false;
    const auto prefix=entry->key.substr(0,entry->key.rfind('/')+1);
    for (const auto name:{"index.tsx","styles.css","alignedChatInputFix.css"}) {
        const auto bytes=archive.read(prefix+name,1024*1024);
        if (!bytes || !(std::ofstream(folder/name,std::ios::binary) << *bytes)) return false;
    }
    const auto local=vencord::compile(folder).script;
    if (local.find("@utils/react.ts")!=local.npos || local.find("@utils/text.ts")!=local.npos)
        return false;
    const auto path=root/L"standalone.vencord.js";
    if (fs::exists(path) || !(std::ofstream(path,std::ios::binary) << local)) return false;
    compat::JsCompatRuntime standalone(peer.window,{},path);
    standalone.setClientWindowResolver([&] { return peer.valid() ? peer.window : nullptr; });
    standalone.enableNativePanel();
    if (!standalone.start() || !standalone.invokeLifecycle("start")) {
        std::printf("FAIL standalone voice start %.160ls %.160ls\n",standalone.error().c_str(),standalone.lastError().c_str());
        return false;
    }
    standalone.tick();
    const auto until=GetTickCount64()+3600;
    bool seen=false,advanced=false;
    do {
        if (!peer.valid() || !pumpPanel(standalone,35)) return false;
        if (!panelFor(peer.window)) continue;
        const auto label=standalone.debugRun("document.querySelector('.vc-callTimer-timer')?.textContent ?? ''");
        if (label=="00:00") seen=true;
        else if (seen && label.starts_with("00:0") && label.size()==5) advanced=true;
    } while (!advanced && GetTickCount64()<until);
    if (!seen || !advanced || !standalone.invokeLifecycle("stop")) {
        std::printf("FAIL standalone voice progress %d %d %.160ls\n",seen,advanced,standalone.lastError().c_str());
        return false;
    }
    standalone.stop();
    if (panelFor(peer.window) || !voiceReplacement(root,peer) ||
        !voiceDeclarations(root,peer) || !peer.close()) return false;
    std::puts("PASS standalone unmodified voice source folder and shared React timer");
    std::puts("PASS original CallTimer native voice presence, elapsed pixels, wrong controls, disconnect, rejoin and cleanup");
    return true;
}

// The portable test runner checks a reviewed file before installing it.
// The entire fixture, including the voice connection, lives in test windows.
inline bool originalVoiceCounter() {
    const auto folder=fs::canonical(fs::current_path());
    if (!folder.filename().wstring().starts_with(L"portable-") || !fs::is_regular_file(folder/L"portable.flag")) return false;
    const auto file=folder/L"data/plugins/CallTimeCounter.plugin.js";
    if (!fs::is_regular_file(file) || fs::file_size(file)>65536) return false;
    MotionPeer peer;
    if (!peer.start(true)) return false;
    const auto group=GetDlgItem(peer.window,77);
    if (!group || GetParent(group)!=peer.window) return false;
    compat::JsCompatRuntime runtime(peer.window,{},file);
    runtime.setClientWindowResolver([&] { return peer.valid() ? peer.window : nullptr; });
    runtime.enableNativePanel();
    const auto fail=[&](const char* stage) {
        std::printf("FAIL BetterDiscord voice %s %.160ls %.160ls\n",stage,runtime.error().c_str(),runtime.lastError().c_str());
        for (const auto& line:runtime.pluginLog()) std::printf("  %.180s\n",line.c_str());
        return false;
    };
    if (!runtime.start() || !runtime.invokeLifecycle("start")) return fail("start");
    const auto selected=[&] {
        return runtime.debugRun("BdApi.Webpack.getStore('SelectedChannelStore').getVoiceChannelId()");
    };
    const auto text=[&] {
        return runtime.debugRun("document.querySelector('.voiceTimer')?.textContent ?? ''");
    };
    const auto frame=[&] {
        std::vector<uint8_t> image;
        int w{},h{};
        if (!runtime.paintCompositorSurface(image,w,h) || w<100 || h<8 || h>128) image.clear();
        return image;
    };
    const auto change=[&](unsigned mode) {
        if (!peer.valid() || !PostMessageW(peer.window,testVoiceControl,mode,0)) return false;
        const auto until=GetTickCount64()+3200;
        do {
            if (!peer.valid() || !pumpPanel(runtime,15)) return false;
            if (mode ? (panelFor(peer.window) && text()=="Time elapsed: 00:00:00") :
                       (!panelFor(peer.window) && text().empty())) return true;
        } while (GetTickCount64()<until);
        std::printf("Voice counter state %u, %.80s, %.80s\n",mode,text().c_str(),selected().c_str());
        return false;
    };
    runtime.tick();
    if (runtime.debugRun("BdApi.Patcher.getPatchesByCaller('CallTimeCounter').length")!="1")
        return fail("patch registration");
    if (!pumpPanel(runtime,800)) return fail("initial worker pump");
    if (!text().empty()) return fail("unexpected inactive text");
    if (panelFor(peer.window)) return fail("unexpected inactive panel");
    if (!change(1)) return fail("connection");
    const auto first=frame();
    const auto id=selected();
    RECT bounds{},account{};
    if (first.empty() || !id.starts_with("local:voice/") ||
        !GetWindowRect(panelFor(peer.window),&bounds) || !GetWindowRect(group,&account) ||
        bounds.left!=account.left || bounds.bottom!=account.top || bounds.right!=account.right)
        return fail("anchor");
    if (!pumpPanel(runtime,1350) || text()!="Time elapsed: 00:00:01" || frame()==first) {
        std::printf("Clock read %.80s\n",text().c_str());
        return fail("progress");
    }
    if (!change(0) || selected()!="null" || !change(2) || selected()==id) return fail("fresh selection");
    if (!runtime.invokeLifecycle("stop") ||
        runtime.debugRun("BdApi.Patcher.getPatchesByCaller('CallTimeCounter').length")!="0" ||
        !text().empty() || selected()!="null") return fail("teardown");
    runtime.stop();
    if (panelFor(peer.window) || !peer.close()) return false;
    std::puts("PASS installed BetterDiscord CallTimeCounter link patch, elapsed pixels, selection, leave, rejoin and teardown");
    return true;
}

// Exercise three original addons with independent JS runtimes and a single
// external, test-owned account row. Only local fixture metadata is delivered.
inline bool originalVoiceStack() {
    const auto root=fs::canonical(fs::current_path());
    const auto counter=root/L"data/plugins/CallTimeCounter.plugin.js";
    if (!root.filename().wstring().starts_with(L"portable-") || !fs::is_regular_file(root/L"portable.flag") ||
        !fs::is_regular_file(counter) || fs::file_size(counter)>65536) return false;
    PluginArchive archive(root/L"Vencord.zip");
    if (!repository::verified(archive.bytes())) return false;
    const auto prepare=[&](const char* name,const wchar_t* file) {
        for (const auto& entry:archive.entries()) {
            if (entry.betterDiscord || entry.label!=name) continue;
            const auto path=root/file;
            if (fs::exists(path) || !(std::ofstream(path,std::ios::binary) << vencord::compile(archive,entry).script))
                return fs::path{};
            return path;
        }
        return fs::path{};
    };
    const auto music=prepare("spotifyControls",L"fixture-player.vencord.js");
    const auto clock=prepare("callTimer",L"fixture-status.vencord.js");
    if (music.empty() || clock.empty()) return false;
    MotionPeer peer;
    if (!peer.start(true)) return false;
    const auto group=GetDlgItem(peer.window,77);
    if (!group || GetParent(group)!=peer.window) return false;
    using Runtime=compat::JsCompatRuntime;
    Runtime player(peer.window,{},music),vc(peer.window,{},clock),bd(peer.window,{},counter);
    const auto start=[&](Runtime& worker) {
        worker.setClientWindowResolver([&] { return peer.valid() ? peer.window : nullptr; });
        worker.enableNativePanel();
        if (!worker.start() || !worker.invokeLifecycle("start") || worker.mediaPlayer()) {
            std::printf("FAIL status worker start %.160ls %.160ls\n",worker.error().c_str(),worker.lastError().c_str());
            return false;
        }
        worker.tick();
        return true;
    };
    const auto window=[&](Runtime* runtime) {
        const auto target=messageWindowFor(*runtime);
        if (!target) return static_cast<HWND>(nullptr);
        HWND w=GetWindow(peer.window,GW_HWNDPREV);
        for (unsigned i=0;w && i<64;++i,w=GetWindow(w,GW_HWNDPREV)) {
            if (IsWindowVisible(w) && GetPropW(w,L"BetterPhoenix.LayerClient")==peer.window &&
                GetPropW(w,compat::panel::display::firstFrameTarget)==target) return w;
        }
        return static_cast<HWND>(nullptr);
    };
    // Require exact adjoining rectangles. A hidden row, an overlap, an
    // unexpected extra layer or a different window width fails this check.
    const auto aligned=[&](const char* phase,std::initializer_list<Runtime*> fromAccount) {
        const auto until=GetTickCount64()+3200;
        do {
            if (!peer.valid()) return false;
            for (Runtime* current:{&player,&vc,&bd})
                if (messageWindowFor(*current) && !pumpPanel(*current,4)) return false;
            RECT row{};
            if (!GetWindowRect(group,&row)) return false;
            bool ok=true;
            for (Runtime* current:fromAccount) {
                RECT layer{};
                auto w=window(current);
                if (!w || !GetWindowRect(w,&layer) || row.left!=layer.left || row.right!=layer.right ||
                    row.top!=layer.bottom || layer.top>=layer.bottom) { ok=false; break; }
                row=layer;
            }
            for (Runtime* current:{&player,&vc,&bd})
                if (std::find(fromAccount.begin(),fromAccount.end(),current)==fromAccount.end() && window(current))
                    ok=false;
            if (ok) return true;
        } while (GetTickCount64()<until);
        std::printf("FAIL panel alignment %s",phase);
        for (Runtime* current:{&player,&vc,&bd}) {
            RECT r{};
            const auto w=window(current);
            if (w) GetWindowRect(w,&r);
            std::printf(" %ld..%ld",r.top,r.bottom);
        }
        std::puts("");
        return false;
    };
    if (!start(player) || player.debugRun(R"JS((()=>{
        VencordHost.dispatch({type:"SPOTIFY_PLAYER_STATE",device:{is_active:true},isPlaying:true,position:35000,
            track:{id:"test",name:"BetterPhoenix silent test",duration:120000,
                artists:[{name:"Local fixture"}],album:{name:"Offline album",image:{url:"local:cover"}}}});
        return document.getElementById("vc-spotify-song-title")?.textContent;
    })())JS")!="BetterPhoenix silent test") return false;
    player.tick();
    if (!aligned("player",{&player})) return false;
    const auto original=window(&player);
    if (!start(vc) || !PostMessageW(peer.window,testVoiceControl,1,0) || !aligned("first",{&vc,&player}) ||
        !start(bd) || !aligned("second",{&vc,&bd,&player}) || window(&player)!=original) return false;
    // Record only the pixels submitted by these test workers. Rectangles
    // come from Windows. Never capture the desktop, Discord or other apps.
    {
        const auto path=root/L"voice-stack.png";
        if (fs::exists(path)) return false;
        const auto pause=GetTickCount64()+1350;
        do {
            for (auto r:{&player,&vc,&bd}) if (!pumpPanel(*r,6)) return false;
        } while (GetTickCount64()<pause);
        if (!aligned("submitted",{&vc,&bd,&player})) return false;
        std::vector<uint8_t> pixels;
        LONG top{};
        int width{},height{};
        for (auto current:{&player,&bd,&vc}) {
            int w{},h{};
            std::vector<uint8_t> image;
            RECT r{};
            if (!current->copySubmittedLayer(image,w,h) || !GetWindowRect(window(current),&r) ||
                w!=r.right-r.left || h!=r.bottom-r.top || (height && (width!=w || r.top!=top+height)) ||
                image.size()!=static_cast<size_t>(w)*h*4 || w>2048 || h>512) return false;
            if (current!=&player) {
                int left=w;
                for (int y=0;y<h;++y) for (int x=0;x<left;++x) {
                    const auto offset=(static_cast<size_t>(y)*w+x)*4;
                    if (image[offset+1]>=96) { left=x; break; }
                }
                const auto dpi=GetDpiForWindow(peer.window);
                if (!dpi || left<MulDiv(10,dpi,96) || left>MulDiv(18,dpi,96)) {
                    std::printf("FAIL status text inset %d px dpi=%u\n",left,dpi);
                    return false;
                }
            }
            if (!height) { width=w; top=r.top; }
            height+=h;
            pixels.insert(pixels.end(),image.begin(),image.end());
        }
        CLSID encoder{};
        if (FAILED(CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}",&encoder))) return false;
        Gdiplus::Bitmap image(width,height,width*4,PixelFormat32bppPARGB,pixels.data());
        if (image.Save(path.c_str(),&encoder,nullptr)!=Gdiplus::Ok) return false;
    }
    if (!SetWindowPos(peer.window,nullptr,-23000,-22240,0,0,SWP_NOACTIVATE|SWP_NOSIZE|SWP_NOZORDER) ||
        !aligned("move",{&vc,&bd,&player}) || !MoveWindow(group,10,644,320,136,FALSE) ||
        !aligned("resize",{&vc,&bd,&player})) return false;
    if (!vc.invokeLifecycle("stop")) return false;
    vc.stop();
    if (!aligned("remove first",{&bd,&player}) || !PostMessageW(peer.window,testVoiceControl,0,0) ||
        !aligned("leave",{&player}) || window(&player)!=original) return false;
    if (!bd.invokeLifecycle("stop") || !player.invokeLifecycle("stop")) return false;
    bd.stop();
    player.stop();
    if (!peer.close()) return false;
    std::puts("PASS original player and two independent voice plugins reflow after arrival, movement, resize, removal and leave");
    return true;
}
} // namespace bp::test
