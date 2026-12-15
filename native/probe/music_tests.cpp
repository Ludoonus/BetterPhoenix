// SPDX-License-Identifier: Apache-2.0
#include "../desktop/plugin_client.hpp"
#include "../plugins/music.hpp"
#include "../plugins/paused_timeline.hpp"
#include "../plugins/compat/js_compat.hpp"
#include "../plugins/compat/player_frame_test.hpp"
#include "media_fixture.hpp"
#include "../plugins/compat/account_anchor.hpp"
#include "native_menu_test.hpp"
#include "account_focus_test.hpp"
#include "panel_motion_test.hpp"
#include <gdiplus.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <fstream>
#include "../plugins/panel_limits.hpp"
#include <memory>
#include <vector>

namespace {
using namespace bp::music;
using namespace winrt::Windows;
void check(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}
template<class F>
void until(F condition, const char* reason) {
    const auto deadline = GetTickCount64() + 7000;
    while (!condition()) {
        check(GetTickCount64() < deadline, reason);
        Sleep(40);
    }
}

// Only report facts about the player created by this process. A media
// selection failure must never put personal player IDs or track data in CI.
void awaitMutedSession(const Player& provider, const std::wstring& id, bool controls) {
    const auto deadline = GetTickCount64() + 7000;
    for (;;) {
        const auto s = provider.state();
        const bool own = s.selected == id && s.source == id;
        const bool title = own && s.title == L"BetterPhoenix silent test";
        const bool artist = own && s.artist == L"Local fixture";
        const bool album = own && s.album == L"Offline album";
        if (own && s.playing && s.cover && title && album &&
            (!controls || (!s.pending && s.supports(Action::pause) && artist))) return;
        if (GetTickCount64() >= deadline) {
            std::fprintf(stderr, "Muted session timeout: listed=%d matched=%d playing=%d "
                "cover=%d title=%d artist=%d album=%d pause=%d pending=%d revision=%llu\n",
                std::find(s.sources.begin(), s.sources.end(), id) != s.sources.end(),
                own, own && s.playing, own && !!s.cover, title, artist, album,
                own && s.supports(Action::pause), own && s.pending,
                static_cast<unsigned long long>(s.revision));
            throw std::runtime_error("Waiting for the muted test session");
        }
        Sleep(40);
    }
}

// Exercise the original command handlers against an in-memory channel. No
// network transport or Discord window is opened by this test.
void shareCommands(const std::filesystem::path& entry) {
    {
        bp::compat::JsCompatRuntime unsupported(nullptr, {}, entry);
        check(unsupported.start() && unsupported.hasLifecycle(), "Share command import");
        check(!unsupported.invokeLifecycle("start") &&
              unsupported.lastError().find(L"composer") != std::wstring::npos,
              "Commands must report missing native composer");
    }
    bp::compat::JsCompatRuntime runtime(nullptr, {}, entry);
    check(runtime.start(), "Loading command handlers");
    check(runtime.debugRun(R"JS(
        globalThis.commands = new Map();
        globalThis.outbox = [];
        globalThis.errors = [];
        globalThis.BetterPhoenixComposer = {
            register(command, owner) {
                if (owner !== "SpotifyShareCommands" || commands.has(command.name)) throw Error("Registration");
                commands.set(command.name, command);
                return () => commands.delete(command.name);
            },
            getPendingReply(id) { return { channel: id, message: "reply" }; },
            getSendMessageOptionsForReply(reply) { return { reply }; },
            sendBotMessage(id, message) { errors.push([id, message.content]); },
            sendMessage(id, message, tts, options) {
                outbox.push([id, message.content, tts, options.reply.channel, options.reply.message]);
                return Promise.resolve();
            }
        };
        globalThis.runCommand = (name, args = []) =>
            commands.get(name).execute(args, {channel:{id:"test"}});
        globalThis.bus = BdApi.Webpack.getByKeys("dispatch", "subscribe");
        globalThis.cleared = [];
        bus.subscribe("DELETE_PENDING_REPLY", e => cleared.push(e.channelId));
        true
    )JS") == "true", "Installing offline channel");
    check(runtime.invokeLifecycle("start"), "Command lifecycle");
    check(runtime.debugRun(R"JS(
        runCommand("track");
        bus.dispatch({type:"SPOTIFY_PLAYER_STATE",track:{name:"Local",id:"",isLocal:true}});
        runCommand("artist");
        commands.size === 3 && !outbox.length && !cleared.length && errors.length === 2 &&
            errors.every(([id, text]) => id === "test" && text.length) && errors[0][1] !== errors[1][1]
    )JS") == "true", "Local and absent media must not generate a link");
    check(runtime.debugRun(R"JS(
        bus.dispatch({type:"SPOTIFY_PLAYER_STATE",track:{id:"song", name:"Example",
            album:{id:"record"}, artists:[{external_urls:{spotify:"https://open.spotify.com/artist/singer"}}]}});
        runCommand("track", [{name:"message",value:"Listen"}]);
        runCommand("album");
        runCommand("artist");
        outbox.length === 3 && outbox.every(([id, , tts, channel, reply]) =>
            id === "test" && tts === false && channel === id && reply === "reply") &&
        outbox[0][1] === "Listen https://open.spotify.com/track/song" &&
        outbox[1][1] === "https://open.spotify.com/album/record" &&
        outbox[2][1] === "https://open.spotify.com/artist/singer"
    )JS") == "true", "Original share output or pending reply");
    runtime.tick();
    check(runtime.debugRun("cleared.join()") == "test,test,test", "Reply cleanup after confirmation");
    check(runtime.invokeLifecycle("stop") && runtime.debugRun("commands.size") == "0" &&
          runtime.invokeLifecycle("start") && runtime.debugRun("commands.size") == "3" &&
          runtime.invokeLifecycle("stop") && runtime.debugRun("commands.size") == "0",
          "Command cleanup or restart");
    std::puts("PASS original SpotifyShareCommands offline track album artist optional message pending reply local no-track stop restart");
}

void offline() {
    check(resolve({}, L"") == -1, "Empty list");
    check(resolve({L"OtherPlayer", L"SpotifyHelper.exe", L"Spotify.exe.video"}, L"") == -1, "Unrelated player selected");
    check(resolve({L"OtherPlayer", L"Spotify.exe"}, L"") == 1, "Desktop app missing");
    check(resolve({L"SpotifyAB.SpotifyMusic_zpdnekdrzrea0!Spotify"}, L"") == 0, "Packaged app missing");
    check(resolve({L"Spotify", L"Spotify.exe"}, L"") == -2, "Ambiguous player");
    check(resolve({L"Spotify", L"OtherPlayer"}, L"OtherPlayer") == 1, "Explicit player lost");
    check(resolve({L"Spotify"}, L"OtherPlayer") == -1, "Fallback after session loss");
    check(resolve({L"OtherPlayer", L"OtherPlayer"}, L"OtherPlayer") == -2, "Duplicate source");
    check(clockText(-3) == L"0:00" && clockText(90350) == L"1:30", "Track time");
    State s;
    s.capabilities = 1u << static_cast<unsigned>(Action::play);
    s.capabilities |= 1u << static_cast<unsigned>(Action::volume);
    check(!s.accepts(Action::volume, 42) && !s.supports(Action::play), "Commands without a session");
    s.source = L"Test";
    check(s.accepts(Action::volume, 42), "Connected volume control");
    check(s.supports(s.transport()) && !s.supports(Action::next), "Capabilities");
    s.capabilities |= (1u << static_cast<unsigned>(Action::repeat)) | (1u << static_cast<unsigned>(Action::shuffle));
    for (const auto mode : {Repeat::off, Repeat::track, Repeat::list}) {
        s.repeat = mode;
        for (const bool shuffle : {false,true}) {
            s.shuffle = shuffle;
            for (int value = -1; value <= 3; ++value) {
                check(s.accepts(Action::shuffle,value) == (value == 0 || value == 1), "Explicit shuffle target");
                check(s.accepts(Action::repeat,value) == (value >= 0 && value <= 2), "Explicit repeat target");
            }
        }
    }
    s.pending = true;
    check(!s.accepts(Action::repeat,0) && !s.accepts(Action::shuffle,1), "Pending media request");
    std::puts("PASS explicit repeat and shuffle targets independent of current state");
    check(!s.supports(Action::play), "Command overlap");
    s.duration = 60000; s.position = 59000; s.sampledMs = GetTickCount64() - 2000;
    check(s.elapsed() == 59000, "Paused clock");
    s.playing = true;
    check(s.elapsed() == 60000, "Time past end");
    bp::music::detail::PlaybackTimeline timeline;
    using Phase=bp::music::detail::PlaybackTimeline::Phase;
    check(timeline.observe(Phase::paused,10,120000,321)==321, "Initial paused position");
    timeline.acceptedSeek(60000);
    check(timeline.observe(Phase::paused,10,120000,321)==60000, "Stale paused position replaced an accepted seek");
    timeline.acceptedSeek(90000);
    check(timeline.observe(Phase::paused,10,120000,321)==90000, "Repeated paused seek");
    check(timeline.observe(Phase::paused,10,120000,89999)==89999, "External position must win");
    timeline.acceptedSeek(0);
    check(timeline.observe(Phase::paused,11,120000,89999)==89999, "Fresh timeline must win");
    timeline.acceptedSeek(75000);
    check(timeline.observe(Phase::paused,11,110000,89999)==89999, "Duration change must win");
    timeline.acceptedSeek(75000);
    check(timeline.observe(Phase::playing,11,110000,89999)==89999 &&
        timeline.observe(Phase::paused,11,110000,89999)==89999, "Resume must retire the seek");
    timeline.acceptedSeek(75000);
    timeline = {};
    check(timeline.observe(Phase::paused,11,110000,89999)==89999, "New track must retire the seek");
    std::puts("PASS accepted paused seeks retire on fresh data, resume or track change");
    check(timeline.observe(Phase::playing,100,120000,4000,1500,500)==4500,"Playing timeline age");
    timeline.acceptedSeek(60000,1600);
    check(timeline.observe(Phase::playing,100,120000,4000,1800,800)==60200,
        "Accepted seek lost to unchanged playing sample");
    timeline.acceptedSeek(0,2100);
    check(timeline.observe(Phase::playing,100,120000,4000,2275,1275)==175,
        "Restart did not reset the advancing clock");
    check(timeline.observe(Phase::playing,101,120000,300,2400,40)==340,
        "Fresh timestamp must retire provisional position");
    timeline.acceptedSeek(110000,2500);
    check(timeline.observe(Phase::playing,101,120000,350,2600,30)==380,
        "A new raw position with unchanged timestamp must win");
    timeline.acceptedSeek(119999,2700);
    check(timeline.observe(Phase::playing,101,120000,350,3000,430)==120000,
        "Provisional time escaped track bounds");
    check(timeline.observe(Phase::paused,101,120000,350,3001)==350,
        "Pause did not retire an active seek");
    timeline.acceptedSeek(90000,3002);
    check(timeline.observe(Phase::stopped,101,120000,0,3003)==0 &&
        timeline.observe(Phase::playing,101,120000,350,3004)==350,"Stopped seek leaked into next play");
    std::puts("PASS playing seeks advance from the accepted position until fresh player data");
    std::puts("PASS music-selection no-fallback duplicate-rejection capabilities clock");
}

// Measure worker dispatch through successful UpdateLayeredWindow return.
// This deliberately excludes physical input, composition and scanout.
void hoverSamples(bp::compat::JsCompatRuntime& runtime, HWND window) {
    using namespace std::chrono;
    const auto panel = bp::test::panelFor(window);
    HWND worker = nullptr;
    while ((worker = FindWindowExW(HWND_MESSAGE,worker,L"BetterPhoenixJsCompat",nullptr))) {
        if (GetWindowThreadProcessId(worker,nullptr) == GetCurrentThreadId() &&
            GetWindowLongPtrW(worker,GWLP_USERDATA) == reinterpret_cast<LONG_PTR>(&runtime)) break;
    }
    check(panel && worker,"Missing test-owned panel or message loop");
    SendMessageW(panel,WM_MOUSELEAVE,0,0);
    runtime.tick();
    std::array<double,100> times{};
    for (size_t n=0;n<times.size();++n) {
        const auto before = runtime.framesRendered();
        const auto begin = steady_clock::now();
        SendMessageW(panel,n%2 ? WM_MOUSELEAVE : WM_MOUSEMOVE,0,MAKELPARAM(120,80));
        // Dispatch only this runtime's hidden window. The injected pointer
        // state must not depend on where the desktop cursor happens to be.
        while (runtime.framesRendered()==before) {
            check(steady_clock::now()-begin < seconds(2),"Hover produced no native frame");
            MSG msg{};
            if (PeekMessageW(&msg,worker,0,0,PM_REMOVE)) DispatchMessageW(&msg);
            else MsgWaitForMultipleObjectsEx(0,nullptr,50,QS_TIMER|QS_POSTMESSAGE,0);
        }
        times[n]=duration<double,std::milli>(steady_clock::now()-begin).count();
    }
    std::sort(times.begin(),times.end());
    std::printf("PASS hover-to-layer samples=100 p50_ms=%.3f p95_ms=%.3f p99_ms=%.3f max_ms=%.3f\n",
        times[49],times[94],times[98],times.back());
}

// Read the probe's own label. The desktop and other windows never enter the DC.
void previewColors(HWND tip) {
    RECT size{};
    check(tip && GetClientRect(tip,&size) && size.right>=30 && size.right<=1280 &&
        size.bottom>=15 && size.bottom<=1024,"Invalid themed range tooltip");
    const auto dc=CreateCompatibleDC(nullptr);
    BITMAPINFO info{};
    info.bmiHeader={sizeof(BITMAPINFOHEADER),size.right,-size.bottom,1,32,BI_RGB};
    void* bits{};
    const auto bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    check(dc && bitmap && bits,"Tooltip capture allocation");
    const auto old=SelectObject(dc,bitmap);
    SendMessageW(tip,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT);
    check(GdiFlush(),"Tooltip pixels");
    const auto data=static_cast<const DWORD*>(bits);
    const DWORD base=data[(size.bottom/2)*size.right+4]&0xffffff;
    DWORD ink=base;
    int most=0;
    for (LONG i=0;i<size.right*size.bottom;++i) {
        const DWORD c=data[i]&0xffffff;
        const auto distance=std::abs(int(GetRValue(c))-GetRValue(base))+
            std::abs(int(GetGValue(c))-GetGValue(base))+std::abs(int(GetBValue(c))-GetBValue(base));
        if (distance>most) { most=distance; ink=c; }
    }
    SelectObject(dc,old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    check(most>20,"Invisible tooltip text");
    std::printf("Range preview background=%06lx text=%06lx\n",base,ink);
}

void saveFrame(const std::filesystem::path& file, std::vector<uint8_t>& pixels, int width, int height) {
    check(!std::filesystem::exists(file), "Capture already exists");
    CLSID encoder{};
    winrt::check_hresult(CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}",&encoder));
    Gdiplus::Bitmap image(width,height,width*4,PixelFormat32bppPARGB,pixels.data());
    check(image.Save(file.c_str(),&encoder,nullptr)==Gdiplus::Ok,"Saving native player capture");
}

// Use two independent JS realms with the same original source. No synthetic
// panel can stand in for the plugin's own preferred size or artwork handler.
void checkStack(HWND client,const std::filesystem::path& bundle,const std::shared_ptr<Player>& service,
                bp::compat::JsCompatRuntime& lower,RECT row,int width,int height,int center) {
    const auto bottom=lower.keyboardPanel();
    check(bottom && row.top>=height*2+width,"Allow enough viewport height for two players and expanded artwork");
    bp::compat::JsCompatRuntime upper(client,{},bundle);
    upper.enableNativePanel();
    check(upper.start() && upper.hasLifecycle(),"Load a second original component");
    upper.connectMedia(service,false);
    check(upper.invokeLifecycle("start"),"Start a second original component");
    HWND top{};
    const auto aligned=[&](int minimum) {
        POINT origin{};
        RECT first{},second{};
        return top && bottom!=top && bottom==lower.keyboardPanel() && top==upper.keyboardPanel() &&
            ClientToScreen(client,&origin) && GetWindowRect(bottom,&first) && GetWindowRect(top,&second) &&
            second.left==first.left && second.right==first.right &&
            first.left==origin.x+row.left && first.right==origin.x+row.right &&
            first.bottom==origin.y+row.top && first.bottom-first.top>=minimum &&
            second.bottom==first.top && second.bottom-second.top==height && second.top>=origin.y;
    };
    until([&] {
        lower.tick();
        upper.tick();
        top=upper.keyboardPanel();
        return aligned(height);
    },"Two original components overlap");
    const auto toggle=[&](int xy) {
        if (GetWindowThreadProcessId(bottom,nullptr)!=GetCurrentThreadId()) return false;
        SendMessageW(bottom,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(xy,xy));
        SendMessageW(bottom,WM_LBUTTONUP,0,MAKELPARAM(xy,xy));
        lower.tick();
        upper.tick();
        return true;
    };
    check(toggle(center) && aligned(height+width/2),"Expanding artwork covered an adjacent component");
    check(toggle(width/2) && aligned(height),"Collapsing artwork did not reclaim adjacent space");
    check(lower.invokeLifecycle("stop"),"Stop the lower component");
    lower.tick();
    until([&] {
        upper.tick();
        POINT origin{};
        RECT after{};
        return top==upper.keyboardPanel() && !IsWindowVisible(bottom) &&
            ClientToScreen(client,&origin) && GetWindowRect(top,&after) &&
            after.bottom==origin.y+row.top && after.bottom-after.top==height;
    },"Retiring a component left an empty slot");
    check(upper.invokeLifecycle("stop"),"Stop remaining component");
    std::puts("PASS Phoenix original components reserve distinct space, expand, collapse and reclaim the vacant slot");
}

enum class Target { fixture, playlist, panel, stack, menu, list, motion };

// Test the layer owned by this process. WindowFromPoint provides an
// independent check of which window would receive the next real click.
// No input is posted to Phoenix and the user's pointer is never moved.
void checkListAccess(HWND client, HWND layer, RECT frame) {
    POINT cursor{};
    check(GetCursorPos(&cursor) && !PtInRect(&frame,cursor) && client==GetForegroundWindow(),
          "Keep Phoenix in front with the pointer outside the player");
    const POINT corner{frame.left+1,frame.top+1};
    const POINT center{(frame.left+frame.right)/2,(frame.top+frame.bottom)/2};
    const auto reaches=[&](POINT point, HWND receiver, LRESULT hit) {
        return WindowFromPoint(point)==receiver &&
            SendMessageW(layer,WM_NCHITTEST,0,MAKELPARAM(point.x,point.y))==hit;
    };
    check(reaches(corner,layer,HTCLIENT) && reaches(center,layer,HTCLIENT),
          "Keep the player unobstructed with all menus closed");
    SendMessageW(layer,WM_MOUSEWHEEL,MAKEWPARAM(0,30),MAKELPARAM(corner.x,corner.y));
    check(reaches(corner,client,HTTRANSPARENT) && reaches(center,client,HTTRANSPARENT),
          "Phoenix was not reachable through the released panel");
    const auto deadline=GetTickCount64()+900;
    while (GetTickCount64()<deadline && WindowFromPoint(center)==client) {
        MSG message{};
        while (PeekMessageW(&message,layer,WM_TIMER,WM_TIMER,PM_REMOVE)) DispatchMessageW(&message);
        MsgWaitForMultipleObjectsEx(0,nullptr,8,QS_TIMER,0);
    }
    RECT restored{};
    check(GetWindowRect(layer,&restored) && EqualRect(&frame,&restored) && client==GetForegroundWindow() &&
          reaches(corner,layer,HTCLIENT) && reaches(center,layer,HTCLIENT),
          "Player geometry, clicks or client focus did not recover");
    std::puts("PASS Phoenix list access from player padding and center, same layer and focus restored");
}

// Use the desktop selector and an independent UI Automation reading of the
// account row. Only the test-owned media source and layer are observed.
void checkPhoenixPanel(const std::filesystem::path& bundle, const std::shared_ptr<Player>& service,
                       Media::Playback::MediaPlayer& fixture, const std::filesystem::path& capture, Target targetKind,
                       const std::vector<std::filesystem::path>& decoration) {
    wchar_t local[4096]{};
    const auto n = GetEnvironmentVariableW(L"LOCALAPPDATA", local, static_cast<DWORD>(std::size(local)));
    check(n && n < std::size(local), "Missing local application directory");
    const auto choice = bp::plugin_client::choose(bp::discoverPhoenix(local, {}, {}),
        bp::plugin_client::visible(), {}, {});
    const auto& target = choice.target;
    const auto window = target.current();
    check(window && !choice.ambiguous, "Open exactly one supported Phoenix client with the account row visible");
    bp::compat::panel::AccountAnchor anchor(window, target.pid);
    bp::compat::JsCompatRuntime runtime(window, {}, bundle);
    runtime.enableNativePanel();
    check(runtime.start() && runtime.hasLifecycle(), "Load the imported plugin on Phoenix");
    runtime.connectMedia(service, false);
    check(runtime.invokeLifecycle("start"), "Mount the original component on Phoenix");
    RECT rect{}, view{}, row{};
    HWND layer{};
    until([&] {
        check(target.current() == window, "Phoenix window changed");
        runtime.tick();
        layer = bp::test::panelFor(window);
        POINT origin{};
        return layer && GetWindowRect(layer, &rect) && GetClientRect(window, &view) &&
            anchor.read(view, row, GetDpiForWindow(window)) && ClientToScreen(window, &origin) &&
            rect.left == origin.x + row.left && rect.right == origin.x + row.right &&
            rect.bottom == origin.y + row.top && rect.top >= origin.y;
    }, "The player did not align with the visible Phoenix account row");
    std::vector<uint8_t> pixels;
    int width{}, height{};
    check(runtime.paintCompositorSurface(pixels, width, height) &&
        width == rect.right - rect.left && height == rect.bottom - rect.top &&
        width > 30 && height > 30 && pixels.size() == static_cast<size_t>(width)*height*4,
        "Layer bounds differ from the original component surface");
    const int center = MulDiv(30, GetDpiForWindow(window), 96);
    check(center > 0 && center < width && center < height, "Invalid cover sample");
    const auto* cover = &pixels[4*(width*center+center)];
    check(RGB(cover[2],cover[1],cover[0]) == RGB(242,87,31) && runtime.debugRun(R"JS(
        globalThis.tree = (n = document.body) => [n, ...(n.childNodes || []).flatMap(tree)];
        tree().some(n => n.textContent === "BetterPhoenix silent test") &&
        tree().some(n => n.textContent === "Local fixture") &&
        tree().some(n => n.textContent === "Offline album") &&
        tree().filter(n => n.tagName === "SVG").map(n => n.props["aria-label"]).join() ===
            "shuffle,previous,pause,next,repeat"
    )JS") == "true", "Missing original artwork, metadata or controls on Phoenix");
    if (!capture.empty()) saveFrame(capture / L"phoenix-player.png", pixels, width, height);
    std::printf("Phoenix account recognition via %s\n",anchor.usesIds() ? "control IDs" : "English fallback");
    if (targetKind==Target::motion) {
        std::unique_ptr<bp::compat::JsCompatRuntime> companion;
        HWND sprite{};
        if (!decoration.empty()) {
            check(decoration.size()==2 && bp::test::motionEnabled(),"Use a motion-enabled test profile with a sprite script and image");
            companion=std::make_unique<bp::compat::JsCompatRuntime>(window,decoration[1],decoration[0]);
            companion->setClientWindowResolver([&]{return target.current();});
            check(companion->start(),"Load the original companion script");
            until([&] {
                check(target.current()==window,"Phoenix changed before the motion test");
                companion->tick();
                sprite=bp::test::motionSprite(window);
                return sprite && companion->overlayVisible() && companion->framesRendered();
            },"No test-owned click-through sprite on the live client");
        }
        const bool onTime=bp::test::measurePanelMotion(window,target.pid,layer,rect,sprite);
        std::fflush(stdout);
        if (companion) {
            companion->stop();
            check(!IsWindow(sprite) && !bp::test::motionSprite(window) && runtime.overlayVisible(),
                  "The companion did not retire independently of the player");
        }
        if (!onTime) {
            // Never perform the later click checks on a desktop that changed
            // mid-run. Retire both fixtures before reporting the missed gate.
            fixture.Close();
            const bool stopped=runtime.invokeLifecycle("stop");
            runtime.stop();
            check(stopped && !IsWindow(layer) && !IsWindow(sprite),
                  "A test surface survived movement test cancellation");
            std::puts("Motion fixtures retired after an incomplete measurement or missed deadline");
            std::fflush(stdout);
            throw std::runtime_error("Motion deadline missed or the desktop changed. Check the client and alignment samples.");
        }
        if (companion) std::puts("PASS live simultaneous player and click-through sprite movement and independent cleanup");
        std::puts("PASS live Phoenix player geometry during busy worker movement and restoration");
    }
    if (targetKind==Target::list) checkListAccess(window,layer,rect);
    if (targetKind==Target::menu) bp::test::checkNativeMenu(window,layer);
    if (targetKind==Target::stack) {
        checkStack(window,bundle,service,runtime,row,width,height,center);
        fixture.Close();
        return;
    }
    // The original React handler toggles the image. Exercise only our layer,
    // keeping the independent account rectangle as the placement oracle.
    const int restHeight = height;
    const auto aligned = [&] {
        POINT origin{};
        return target.current() == window && layer == bp::test::panelFor(window) &&
            GetWindowRect(layer, &rect) && ClientToScreen(window, &origin) &&
            rect.left == origin.x + row.left && rect.right == origin.x + row.right &&
            rect.bottom == origin.y + row.top && rect.top >= origin.y &&
            runtime.paintCompositorSurface(pixels, width, height) && height == rect.bottom - rect.top &&
            width == rect.right - rect.left;
    };
    if (row.top >= restHeight + width) {
        check(bp::test::clickPanel(runtime, window, center, center) && aligned() &&
            height > restHeight + width / 2, "Expanding artwork moved the account anchor");
        const auto* art = &pixels[4 * (width * (width / 2) + width / 2)];
        check(RGB(art[2],art[1],art[0]) == RGB(242,87,31), "Expanded artwork missing");
        if (!capture.empty()) saveFrame(capture / L"phoenix-expanded.png", pixels, width, height);
        check(bp::test::clickPanel(runtime, window, width / 2, width / 2) && aligned() &&
            height == restHeight, "Second click did not restore the original panel");
        std::puts("PASS Phoenix original artwork expand collapse same layer and account anchor");
    } else std::puts("SKIP Phoenix expanded artwork needs more vertical space");
    if (!capture.empty() && targetKind==Target::panel) {
        // The original slider updates its position while paused. Pin the
        // provider to our muted player and send input only to our own panel.
        const auto playback=fixture.PlaybackSession();
        const auto own=bp::test::testPlayerId(GetCurrentProcessId());
        fixture.Pause();
        until([&] {
            runtime.tick();
            const auto state=service->state();
            return state.selected==own && state.source==own && state.duration==120000 &&
                !state.playing && !state.pending && state.accepts(Action::seek,60000);
        },"Waiting for the paused test player");
        const int dpi=GetDpiForWindow(window);
        const int y=MulDiv(80,dpi,96);
        const int track=width-MulDiv(24,dpi,96);
        check(track>120 && aligned() && GetWindowThreadProcessId(layer,nullptr)==GetCurrentThreadId(),
            "Missing test-owned player layer or track");
        runtime.connectMedia(service,true);
        runtime.tick();
        const auto paused=service->state();
        check(paused.selected==own && paused.source==own && !paused.playing && !paused.pending &&
            bp::test::clickPanel(runtime,window,(width+1)/2,y),"The original midpoint seek missed the test player");
        // On odd-width panels the nearest pixel to the right of center
        // lands slightly past 60 s. Require agreement within one pixel.
        const auto step=(120000+track-1)/track;
        until([&] {
            runtime.tick();
            const auto state=service->state();
            const auto actual=playback.Position().count()/10000;
            return state.source==own && state.selected==own && state.answeredRevision==paused.revision &&
                state.accepted && !state.playing && !state.pending &&
                actual>=60000 && actual<60000+step && state.position==actual;
        },"The paused midpoint did not reach Windows and the plugin provider");
        std::printf("PASS Phoenix paused slider matched the Windows player and provider at %lld ms\n",
            static_cast<long long>(playback.Position().count()/10000));
        runtime.connectMedia(service,false);
        runtime.tick();
        const auto colorCount=[&](int x0,int x1,int y0,int y1,DWORD rgb) {
            int count=0;
            for (int v=std::max(0,y0);v<std::min(height,y1);++v)
                for (int u=std::max(0,x0);u<std::min(width,x1);++u) {
                    const auto* p=&pixels[4*(v*width+u)];
                    if (RGB(p[2],p[1],p[0])==rgb && p[3]==255) ++count;
                }
            return count;
        };
        const auto green=[&]{ return colorCount(width/8,width*3/8,y-5,y+5,RGB(29,185,84)); };
        const auto handle=[&]{ return colorCount(width/2-7,width/2+7,y-8,y+8,RGB(242,243,245)); };
        until([&] {
            runtime.tick();
            return aligned() && runtime.debugRun(R"JS((() => {
                const time=label=>tree().find(n=>n.props?.["aria-label"]===label)?.textContent;
                return time("Progress")==="01:00" && time("Total Duration")==="02:00";
            })())JS")=="true";
        },"The original timeline did not show 01:00 elapsed and 02:00 total");
        std::puts("PASS original clock labels 01:00 elapsed and 02:00 total");
        SendMessageW(layer,WM_MOUSELEAVE,0,0);
        check(bp::test::pumpPanel(runtime,180),"Waiting for the original pointer exit transition");
        runtime.tick();
        check(aligned() && green()==0 && handle()<100,"The original seek handle was visible before hover");
        const auto resting=pixels;
        saveFrame(capture/L"phoenix-paused.png",pixels,width,height);
        SendMessageW(layer,WM_MOUSEMOVE,0,MAKELPARAM(width/2,y));
        until([&] {
            runtime.tick();
            return aligned() && green()>=width/4 && handle()>120;
        },"The original hover rule did not show the active track and thumb");
        saveFrame(capture/L"phoenix-hover.png",pixels,width,height);
        SendMessageW(layer,WM_MOUSELEAVE,0,0);
        // A partially faded thumb already has no fully opaque center
        // pixels. Wait for the original CSS transition to finish.
        until([&] { runtime.tick(); return aligned() && pixels==resting; },
            "Pointer exit did not restore the original resting frame");
        saveFrame(capture/L"phoenix-restored.png",pixels,width,height);
        const auto scheme=[&](const std::string& css,const wchar_t* name) {
            runtime.setPanelCss(css);
            runtime.tick();
            check(bp::test::pumpPanel(runtime,225) && aligned(),"The palette moved or hid the component");
            saveFrame(capture/name,pixels,width,height);
            return pixels;
        };
        const auto legacy=scheme(R"CSS(:root {
            --text-normal:#c198ff;--header-primary:#c198ff;--interactive-normal:#a068ff;
            --interactive-active:#7862fd;--background-secondary:#060609;--background-primary:#060609;
        })CSS",L"phoenix-legacy.png");
        const auto current=scheme(R"CSS(:root {
            --text-default:#c198ff;--text-strong:#c198ff;--interactive-icon-default:#a068ff;
            --interactive-icon-active:#7862fd;--background-base-lower:#060609;--background-base-low:#060609;
        })CSS",L"phoenix-current.png");
        // Locate the native test button from its own rendered ring. Never
        // move the pointer, send input to Discord or invoke the play action.
        const auto ringPixels=scheme(R"CSS(
            :root { --ring:0 0 0 2px #81e8cf,0 0 12px #81e8cf88; }
            button:has([aria-label="play"]) { box-shadow:var(--ring)!important; }
            button:has([aria-label="play"]):active {
                box-shadow:inset 0 0 0 2px #ffbd63!important;
                background-color:#593720!important;
            }
        )CSS",L"phoenix-ring.png");
        RECT marker{width,height,-1,-1};
        int matches=0;
        for (int v=0;v<height;++v) for (int u=0;u<width;++u) {
            const auto* pixel=&pixels[4*(width*v+u)];
            if (pixel[0]!=0xcf || pixel[1]!=0xe8 || pixel[2]!=0x81 || pixel[3]!=255) continue;
            ++matches;
            marker.left=std::min<LONG>(marker.left,u);
            marker.right=std::max<LONG>(marker.right,u);
            marker.top=std::min<LONG>(marker.top,v);
            marker.bottom=std::max<LONG>(marker.bottom,v);
        }
        check(matches>80 && marker.right-marker.left<=MulDiv(40,dpi,96) &&
              marker.bottom-marker.top<=MulDiv(40,dpi,96) && aligned() &&
              GetWindowThreadProcessId(layer,nullptr)==GetCurrentThreadId(),"Missing the test button ring");
        const auto at=MAKELPARAM((marker.left+marker.right)/2,(marker.top+marker.bottom)/2);
        SendMessageW(layer,WM_LBUTTONDOWN,MK_LBUTTON,at);
        runtime.tick();
        const bool pressed=aligned() && pixels!=ringPixels &&
            colorCount(0,width,0,height,RGB(255,189,99))>70 &&
            runtime.debugRun("!!document.querySelector('button:active [aria-label=play]')")=="true";
        SendMessageW(layer,WM_CANCELMODE,0,0);
        check(pressed,"Original button did not respond to the pressed selector");
        saveFrame(capture/L"phoenix-pressed.png",pixels,width,height);
        until([&]{runtime.tick();return aligned() && pixels==ringPixels;},
            "Cancelling the press left the test control active");
        const auto afterCancel=service->state();
        check(afterCancel.source==own && !afterCancel.playing && !afterCancel.pending &&
              afterCancel.position==playback.Position().count()/10000 &&
              runtime.debugRun("!document.querySelector('button:active')")=="true",
              "Cancelled press changed playback or left the button active");
        saveFrame(capture/L"phoenix-cancelled.png",pixels,width,height);
        std::puts("PASS Phoenix button ring, pressed pixels, cancelled capture and unchanged playback");
        const auto cleared=scheme("",L"phoenix-cleared.png");
        check(resting!=legacy && legacy==current && cleared==resting,
            "Legacy and current colors should match and reset to the original pixels");
        std::puts("PASS Phoenix original player legacy and current colors match and clear to resting pixels");
        std::puts("PASS Phoenix original midpoint, hover track, thumb, pointer exit and unchanged account bounds");
    }
    fixture.Close();
    until([&] {
        check(target.current() == window, "Phoenix closed during player retirement");
        runtime.tick();
        return service->state().source.empty() && !bp::test::panelFor(window) &&
            runtime.debugRun("tree().every(n => n.id !== 'vc-spotify-player')") == "true";
    }, "Player stayed visible on Phoenix after the session ended");
    check(runtime.invokeLifecycle("stop"), "Stop the original component on Phoenix");
    std::printf("PASS Phoenix account row aligned original player and retirement pid=%lu dpi=%u layer=%d x %d account=%ld,%ld,%ld,%ld\n",
        target.pid, GetDpiForWindow(window), width, height, row.left, row.top, row.right, row.bottom);
}

void verifyPlayerCleanup(bp::compat::JsCompatRuntime& runtime) {
    if (runtime.debugRun("document.body.childNodes.length === 0 && document.head.childNodes.length === 0")=="true") return;
    const auto left=runtime.debugRun(R"JS(JSON.stringify([document.body,document.head].map(root =>
        [root.childNodes.length,root.childNodes.slice(0,5).map(n=>n.tagName)])))JS");
    std::printf("FAIL remaining player elements [body,head] %.160s\n",left.c_str());
    check(false,"Leaked nodes or styles");
}

#include "playlist_controls.inc"

void live(const std::filesystem::path& bundle, const std::vector<std::filesystem::path>& observerFiles,
          const std::filesystem::path& capture = {}, Target targetKind = Target::fixture,
          const std::filesystem::path& panelSheet = {}) {
    using namespace Media::Playback;
    using Playback = MediaPlaybackState;
    const auto id = bp::test::testPlayerId(GetCurrentProcessId());
    const bool playlist=targetKind==Target::playlist;
    if (playlist) check(bundle.filename().wstring().ends_with(L".vencord.js"),"Use the source import for the playlist");
    auto fixture = bp::test::mutedPlayer(playlist);
    auto service = std::make_shared<Player>(nullptr);
    auto& provider = *service;
    provider.select(id);
    if (targetKind!=Target::fixture && !playlist) {
        fixture.Play();
        awaitMutedSession(provider, id, false);
        checkPhoenixPanel(bundle, service, fixture, capture, targetKind,observerFiles);
        return;
    }
    struct OwnedWindow {
        HWND handle = CreateWindowExW(WS_EX_TOOLWINDOW, L"Static", L"Native media test", WS_POPUP,
            -32000, -32000, 800, 940, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        ~OwnedWindow() { if (handle) DestroyWindow(handle); }
    } client;
    check(client.handle != nullptr, "Creating test window");
    ShowWindow(client.handle, SW_SHOWNOACTIVATE);
    const HWND window = client.handle;
    bp::compat::JsCompatRuntime runtime(window, {}, bundle);
    UINT panelDpi = 96;
    runtime.enableNativePanel();
    runtime.setPanelDpiResolver([&](HWND) { return panelDpi; });
    check(runtime.start() && runtime.hasLifecycle(), "Loading the original plugin");
    runtime.connectMedia(service, true);
    check(runtime.invokeLifecycle("start"), "Starting the original component");
    // Optional real, read-only addon observers. Use the same test-owned
    // Windows session as the original component, with independent JS realms.
    std::vector<std::unique_ptr<bp::compat::JsCompatRuntime>> observers;
    for (const auto& entry : observerFiles) {
        auto listener = std::make_unique<bp::compat::JsCompatRuntime>(window, std::filesystem::path{}, entry);
        check(listener->start() && listener->hasLifecycle(), "Loading event observer");
        listener->connectMedia(service, false);
        check(listener->invokeLifecycle("start"), "Starting event observer");
        observers.push_back(std::move(listener));
    }
    const auto observe = [&](const char* condition) {
        for (const auto& listener : observers) {
            listener->tick();
            check(listener->debugRun(condition) == "true", "Playback event missing from observer");
        }
    };
    fixture.Play();
    auto actual = fixture.PlaybackSession();
    awaitMutedSession(provider, id, true);
    observe("observed.at(-1)?.[1] === 'BetterPhoenix silent test' && observed.at(-1)[2] === true && !BetterPhoenixMedia.request('pause',0)");
    observe(R"JS((() => {
        const track = mediaStore.getTrack();
        globalThis.initialTrack = track;
        return track?.name === "BetterPhoenix silent test" && track?.artists[0]?.name === "Local fixture" &&
            track.album?.name === "Offline album" && track.isLocal && track.id === null && mediaChanges.at(-1) === track;
    })())JS");
    const auto playing = provider.state();
    check(playing.cover && (playing.cover->pixels[0] & 0xFFFFFF) == 0xf2571f, "Missing or incorrect cover");
    auto mismatched = playing;
    mismatched.source += L".different";
    check(!provider.request(mismatched, Action::pause), "Mismatched playback target");
    // Standalone fixtures embed an older two-argument bridge. Source imports
    // always use the shared host, whose callbacks must receive real results.
    const bool sharedHost = bundle.filename().wstring().ends_with(L".vencord.js");
    if (sharedHost) check(runtime.debugRun(R"JS((() => {
        const request = BetterPhoenixMedia.request;
        globalThis.answered = [];
        BetterPhoenixMedia.request = (action, value, response) => {
            if (typeof response !== "function") throw Error("Missing response callback");
            return request(action, value, accepted => {
                answered.push([action, accepted]);
                response(accepted);
            });
        };
        return true;
    })())JS") == "true", "Observe command responses");
    check(!provider.request(playing, Action::seek, -1), "Negative seek");
    runtime.tick();
    check(runtime.debugRun(R"JS(
        globalThis.nodes = (n = document.body) => [n, ...(n.childNodes || []).flatMap(nodes)];
        nodes().some(n => n.textContent === "BetterPhoenix silent test") &&
            nodes().some(n => n.textContent === "Local fixture") &&
        nodes().some(n => n.textContent === "Offline album") &&
            nodes().some(n => n.props?.src === "betterphoenix:media/cover")
    )JS") == "true", "Original component metadata and pause");
    check(bp::test::checkPlayerFrame(runtime, true, true), "Native cover, title, artist, album, track and SVG pixels");
    if (playlist) {
        playlistControls(window,runtime,provider,fixture,id,capture);
        fixture.Close();
        until([&]{return provider.state().source.empty();},"Playlist session did not retire");
        runtime.tick();
        check(!bp::test::panelFor(window) && runtime.invokeLifecycle("stop"),"Playlist panel did not stop");
        verifyPlayerCleanup(runtime);
        runtime.stop();
        std::puts("PASS playlist session and original controls retired");
        return;
    }
    const auto surface = [&](const wchar_t* name, int minimum=156, int maximum=156) {
        std::vector<uint8_t> pixels;
        int width{},height{};
        check(runtime.paintCompositorSurface(pixels,width,height) && width==320 && height>=minimum && height<=maximum, "Player size");
        if (!capture.empty()) saveFrame(capture/name, pixels, width, height);
        const auto* p=&pixels[4*(width*30+30)];
        return RGB(p[2],p[1],p[0]);
    };
    const HWND player=bp::test::panelFor(window);
    check(player && surface(L"rest.png")==RGB(242,87,31),"Resting cover color");
    SendMessageW(player,WM_MOUSEMOVE,0,MAKELPARAM(30,30));
    runtime.tick();
    check(bp::test::pumpPanel(runtime,250),"Cover transition timer");
    const auto bright=surface(L"hover.png");
    check(GetRValue(bright)==255 && GetGValue(bright)>=103 && GetGValue(bright)<=105 &&
          GetBValue(bright)>=36 && GetBValue(bright)<=38, "Original cover brightness on hover");
    SendMessageW(player,WM_MOUSELEAVE,0,0);
    runtime.tick();
    check(bp::test::pumpPanel(runtime,250) && surface(L"restored.png")==RGB(242,87,31),"Restored cover color");
    std::puts("PASS original cover filter brightness hover and restoration");
    if (!capture.empty()) {
        const auto hoverControls = [&](bool value) {
            const auto request = value ? R"({"key":"hoverControls","input":"true"})" :
                                         R"({"key":"hoverControls","input":"false"})";
            check(runtime.editSettings(request).find("\"error\":\"\"")!=std::string::npos,
                  "Changing the original hover preference");
            runtime.tick();
        };
        hoverControls(true);
        surface(L"collapsed.png",124,124);
        SendMessageW(player,WM_MOUSEMOVE,0,MAKELPARAM(270,64));
        runtime.tick();
        if (bp::test::motionEnabled()) {
            check(bp::test::pumpPanel(runtime,70),"Reveal timer");
            surface(L"revealing.png",125,155);
        }
        check(bp::test::pumpPanel(runtime,250),"Reveal completion");
        surface(L"expanded.png");
        SendMessageW(player,WM_MOUSELEAVE,0,0);
        runtime.tick();
        check(bp::test::pumpPanel(runtime,250),"Collapse completion");
        surface(L"collapsed-again.png",124,124);
        hoverControls(false);
    }
    SendMessageW(player,WM_MOUSEMOVE,0,MAKELPARAM(160,80));
    runtime.tick();
    check(bp::test::pumpPanel(runtime,170) && bp::test::tooltipFor(player),"No range hint before opening a menu");
    const auto menu = bp::test::openMenu(runtime, window, 27, 26);
    check(!bp::test::tooltipFor(player),"A range preview covered the active menu");
    SendMessageW(player,WM_MOUSELEAVE,0,0);
    check(menu != nullptr, "Album menu for the owned session");
    bp::test::chooseMenuItem(runtime, menu, 80, 58);
    RECT bounds{};
    check(IsWindow(menu) && GetClientRect(menu,&bounds) && bounds.right==240 && bounds.bottom==240,
          "Album cover viewer size");
    const auto dc = CreateCompatibleDC(nullptr);
    const auto screen = GetDC(nullptr);
    const auto captureBitmap = CreateCompatibleBitmap(screen,240,240);
    ReleaseDC(nullptr,screen);
    const auto previous = SelectObject(dc,captureBitmap);
    SendMessageW(menu,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(dc),PRF_CLIENT);
    const auto color = GetPixel(dc,120,120);
    SelectObject(dc,previous);
    DeleteObject(captureBitmap);
    DeleteDC(dc);
    check(color == RGB(242,87,31), "Album cover viewer did not display the original session artwork");
    SendMessageW(menu,WM_KEYDOWN,VK_ESCAPE,0);
    runtime.tick();
    check(!IsWindow(menu), "Dismiss album cover");
    std::puts("PASS original album menu, artwork pixels and dismissal");
    check(bp::test::clickPanel(runtime, window, 160, 127), "Pause hit test");
    until([&]{ return actual.PlaybackState() == Playback::Paused && provider.state().supports(Action::play); }, "Pause readback");
    until([&]{return !provider.state().playing && !provider.state().pending;}, "Waiting for pause event");
    observe("observed.at(-1)?.[1] === 'BetterPhoenix silent test' && observed.at(-1)[2] === false && mediaStore.getTrack() === initialTrack && mediaChanges.length >= 2");
    check(!provider.request(playing, Action::pause), "Stale action");
    runtime.tick();
    // Change density while the component remains mounted. The window is
    // owned by this probe and the session is paused, so no monitor settings
    // or other players are touched.
    for (const UINT dpi : {120u, 144u, 192u, 96u}) {
        panelDpi = dpi;
        runtime.tick();
        const auto px = [dpi](int value) { return MulDiv(value, dpi, 96); };
        std::vector<uint8_t> pixels;
        int w{}, h{};
        RECT boundsAtScale{};
        check(bp::test::panelFor(window) == player && GetClientRect(player, &boundsAtScale) &&
            runtime.paintCompositorSurface(pixels, w, h) && w == px(320) && h == static_cast<int>((156*dpi+95)/96) &&
            boundsAtScale.right == w && boundsAtScale.bottom == h, "Account panel DPI bounds");
        const auto* sample = &pixels[4 * (w * px(30) + px(45))];
        check(RGB(sample[2],sample[1],sample[0]) == RGB(242,87,31), "Account panel DPI artwork");
        if (!capture.empty()) saveFrame(capture / (L"dpi-" + std::to_wstring(dpi) + L".png"), pixels, w, h);
        check(bp::test::clickPanel(runtime, window, px(45), px(30)) &&
            GetClientRect(player, &boundsAtScale) && boundsAtScale.bottom > h + w/2 &&
            bp::test::clickPanel(runtime, window, w/2, w/2) &&
            GetClientRect(player, &boundsAtScale) && boundsAtScale.bottom == h,
            "Scaled artwork click and restore");
    }
    std::puts("PASS original account panel DPI 120 144 192 96 physical pixels and clicks");
    panelDpi = 144;
    runtime.tick();
    check(bp::test::clickPanel(runtime, window, 129, 120), "150% native seek bar at 25 percent");
    until([&]{
        runtime.tick();
        const auto state=provider.state();
        return state.source==id && state.selected==id && !state.pending && !state.playing && state.accepted &&
            actual.Position().count()/10000==30000 && state.position==30000;
    }, "Seek readback");
    runtime.tick();
    const auto layer = bp::test::panelFor(window);
    check(layer != nullptr,"Missing timeline");
    SendMessageW(layer,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(129,120));
    SendMessageW(layer,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(240,120));
    runtime.tick();
    SendMessageW(layer,WM_LBUTTONUP,0,MAKELPARAM(351,159));
    runtime.tick();
    until([&]{
        runtime.tick();
        const auto state=provider.state();
        return state.source==id && state.selected==id && !state.pending && !state.playing && state.accepted &&
            actual.Position().count()/10000==90000 && state.position==90000;
    }, "Captured drag readback");
    check(bp::test::pumpPanel(runtime,150) && !bp::test::tooltipFor(layer),
        "A captured release outside the slider left a range preview");
    std::puts("PASS captured seek drag readback 30000 to 90000");
    panelDpi = 96;
    runtime.tick();
    // Use the original Slider's formatter on a paused two-minute session.
    // Read the actual click-through window, not a substitute title string.
    const auto preview=[&](int x,const wchar_t* expected,COLORREF background=RGB(24,24,28)) {
        SendMessageW(player,WM_MOUSEMOVE,0,MAKELPARAM(x,80));
        runtime.tick();
        auto tip=bp::test::tooltipFor(player);
        if (!bp::test::checkTooltip(tip,expected,background)) {
            wchar_t text[80]{};
            if (tip) GetWindowTextW(tip,text,80);
            std::printf("Range hint at %d expected %ls, got %ls (visible=%d)\n",x,expected,text,tip!=nullptr);
            check(false,"Missing formatted range preview");
        }
        return tip;
    };
    SendMessageW(player,WM_MOUSEMOVE,0,MAKELPARAM(160,80));
    runtime.tick();
    check(!bp::test::tooltipFor(player),"A passing hover opened a range window");
    SendMessageW(player,WM_MOUSELEAVE,0,0);
    runtime.tick();
    check(bp::test::pumpPanel(runtime,150) && !bp::test::tooltipFor(player),"A cancelled range preview appeared late");
    SendMessageW(player,WM_MOUSEMOVE,0,MAKELPARAM(145,80));
    runtime.tick();
    check(bp::test::pumpPanel(runtime,170),"Show the first range preview");
    const auto floating=preview(160,L"01:00");
    RECT middle{},quarter{};
    check(GetWindowRect(floating,&middle) && bp::test::pumpPanel(runtime,240),"Settle original hover");
    const auto uploaded=runtime.framesRendered();
    check(preview(86,L"00:30")==floating && GetWindowRect(floating,&quarter) &&
        quarter.left<middle.left && preview(234,L"01:30")==floating,"Reused range preview did not move");
    check(runtime.framesRendered()==uploaded,"Moving a range preview uploaded the main panel");
    runtime.setPanelCss(".tooltipGrey_a1B2c3{background-color:#000000;color:#ffff00}");
    runtime.tick();
    check(preview(160,L"01:00",RGB(0,0,0))==floating,"Theme changed the range preview window");
    previewColors(floating);
    runtime.setPanelCss("");
    runtime.tick();
    check(preview(86,L"00:30")==floating,"Clearing CSS did not restore the range preview");
    const auto paused=provider.state();
    check(paused.position==90000 && !paused.playing && !paused.pending &&
        actual.Position().count()/10000==90000,"Hovering sought the paused session");
    SendMessageW(player,WM_MOUSELEAVE,0,0);
    runtime.tick();
    check(!IsWindow(floating) && !bp::test::tooltipFor(player),"Range preview survived pointer exit");
    std::puts("PASS formatted range hover follows original component, no seek or panel uploads, CSS reset and leave");
    if (!panelSheet.empty()) {
        const auto bytes=std::filesystem::file_size(panelSheet);
        check(bytes && bytes<=bp::maxPanelCssBytes,"Style fixture is empty or too large");
        std::string css(static_cast<size_t>(bytes),'\0');
        std::ifstream file(panelSheet,std::ios::binary);
        check(file && file.read(css.data(),static_cast<std::streamsize>(bytes)) && css.find('\0')==css.npos,
              "Reading compiled panel styles");
        const auto frame=[&](const std::string& sheet, bool hover, const wchar_t* name) {
            runtime.setPanelCss(sheet);
            runtime.tick();
            check(bp::test::panelFor(window)==player,"Theme changed the original player window");
            SendMessageW(player,hover ? WM_MOUSEMOVE : WM_MOUSELEAVE,0,MAKELPARAM(120,80));
            runtime.tick();
            check(bp::test::pumpPanel(runtime,275),"Waiting for theme and hover");
            if (hover) previewColors(bp::test::tooltipFor(player));
            else check(!bp::test::tooltipFor(player),"Range preview survived clearing hover");
            std::vector<uint8_t> pixels;
            int w{},h{};
            check(runtime.paintCompositorSurface(pixels,w,h) && w==320 && h>0,"No styled player");
            check(runtime.debugRun(R"JS(
                nodes().some(n=>n.props?.["aria-label"]==="Progress" && n.textContent==="01:30") &&
                nodes().some(n=>n.props?.["aria-label"]==="Total Duration" && n.textContent==="02:00")
            )JS")=="true","The original paused track must stay at 01:30 of 02:00");
            if (name) saveFrame(capture/name,pixels,w,h);
            return pixels;
        };
        const auto before=frame("",false,L"original.png");
        check(frame("",false,nullptr)==before,"Unstyled baseline changed while paused");
        const auto hover=frame("",true,L"original-hover.png");
        const auto themed=frame(css,false,L"theme.png");
        const auto active=frame(css,true,L"theme-hover.png");
        check(before!=themed && active!=hover,"No visible change from panel CSS");
        check(before!=hover && active!=themed,"Original hover state not visible");
        check(frame("",true,L"cleared-hover.png")==hover &&
              frame("",false,L"cleared.png")==before,"Clearing panel CSS did not restore original pixels");
        std::printf("PASS imported sheet changed original player and restored every pixel, height=%zu,%zu\n",
            before.size()/1280,themed.size()/1280);
        // Sample solid interior pixels in client coordinates. Do not use a
        // full system-font raster as a golden image across Windows machines.
        if (active.size()==320u*156u*4) {
            const auto rgb=[&](int x,int y) {
                const auto* pixel=active.data()+4*(y*320+x);
                return (unsigned(pixel[2])<<16) | (unsigned(pixel[1])<<8) | unsigned(pixel[0]);
            };
            std::printf("Hover samples background=%06x track=%06x,%06x thumb=%06x\n",
                rgb(0,5),rgb(44,79),rgb(164,79),rgb(234,80));
        }
        std::puts("PASS original theme hover and reset at 01:30 of 02:00");
    }
    hoverSamples(runtime,window);
    runtime.tick();
    check(bp::test::clickPanel(runtime, window, 160, 127), "Original play button");
    until([&]{ return actual.PlaybackState() == Playback::Playing && provider.state().playing; }, "Play readback");
    if (sharedHost) {
        until([&]{ runtime.tick(); return runtime.debugRun("answered.length") == "4"; }, "Waiting for player responses");
        check(runtime.debugRun("JSON.stringify(answered)") == R"([["pause",true],["seek",true],["seek",true],["play",true]])",
            "Original player callbacks missing, duplicated or declined");
        std::puts("PASS confirmed native commands pause seek drag play");
    }
    fixture.Close();
    until([&]{ return provider.state().source.empty() && provider.state().title.empty() && !provider.state().cover && !provider.state().capabilities; }, "Retired session still visible");
    runtime.tick();
    check(runtime.debugRun("nodes().every(n => n.id !== 'vc-spotify-player')") == "true", "Original player remained after retirement");
    check(!bp::test::panelFor(window), "Retired player still visible");
    observe("observed.at(-1)?.[1] === null && mediaStore.getTrack() === null && mediaChanges.at(-1) === null");
    if (observers.size() == 2) std::puts("PASS SpotifyStore live metadata pause identity retirement listeners both formats");
    for (const auto& listener : observers) check(listener->invokeLifecycle("stop"), "Observer stop");
    if (observers.size() == 2) std::puts("PASS Flux live Windows play pause retirement denied-control both formats");
    check(runtime.invokeLifecycle("stop"), "Original plugin cleanup");
    verifyPlayerCleanup(runtime);
    std::puts("PASS music-live original-component owned-silent-session metadata cover pause seek play retirement cleanup pixels native-input");
}
}

int wmain(int argc, wchar_t** argv) {
    try {
        if (argc == 2 && std::wstring(argv[1]) == L"--other-player") {
            auto other = bp::test::mutedPlayer();
            other.Play();
            const auto session = other.PlaybackSession();
            using Playback = Media::Playback::MediaPlaybackState;
            until([&]{ return session.PlaybackState() == Playback::Playing; }, "Start second player");
            const auto start = session.Position();
            // The parent closes the pipe after the managed playback test.
            std::getchar();
            check(session.PlaybackState() == Playback::Playing && session.Position() > start,
                  "Unselected player did not keep playing");
            other.Close();
            std::puts("PASS second player kept playing");
            return 0;
        }
        if (argc==1) {
            SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
            check(bp::test::focus::check(),"Native account focus provider integration");
        }
        offline();
        if ((argc==3 || argc==4) && std::wstring(argv[1])==L"--playlist") {
            live(argv[2],{},argc==4 ? std::filesystem::canonical(argv[3]) : std::filesystem::path{},Target::playlist);
            return 0;
        }
        if ((argc == 3 || argc == 4) && std::wstring(argv[1]) == L"--phoenix-panel") {
            SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
            live(argv[2], {}, argc == 4 ? std::filesystem::canonical(argv[3]) : std::filesystem::path{}, Target::panel);
        }
        else if (argc==5 && std::wstring(argv[1])==L"--phoenix-motion") {
            SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
            live(argv[2],{std::filesystem::canonical(argv[3]),std::filesystem::canonical(argv[4])},{},Target::motion);
        }
        else if (argc==3 && (std::wstring(argv[1])==L"--phoenix-menu" || std::wstring(argv[1])==L"--phoenix-stack" ||
                            std::wstring(argv[1])==L"--phoenix-list" || std::wstring(argv[1])==L"--phoenix-motion")) {
            SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
            const std::wstring command=argv[1];
            live(argv[2],{},{},command==L"--phoenix-menu" ? Target::menu :
                                command==L"--phoenix-stack" ? Target::stack :
                                command==L"--phoenix-motion" ? Target::motion : Target::list);
        }
        else if (argc == 3 && std::wstring(argv[1]) == L"--share-commands") shareCommands(argv[2]);
        else if (argc == 3 && std::wstring(argv[1]) == L"--live") live(argv[2], {});
        else if (argc==6 && std::wstring(argv[1])==L"--live" && std::wstring(argv[3])==L"--capture-style")
            live(argv[2],{},std::filesystem::canonical(argv[5]),Target::fixture,std::filesystem::canonical(argv[4]));
        else if (argc == 5 && std::wstring(argv[1]) == L"--live" && std::wstring(argv[3]) == L"--capture")
            live(argv[2], {}, std::filesystem::canonical(argv[4]));
        else if (argc == 5 && std::wstring(argv[1]) == L"--live") live(argv[2], {argv[3], argv[4]});
        else if (argc != 1) return 2;
        return 0;
    } catch (const winrt::hresult_error& e) {
        std::fprintf(stderr, "Media API error 0x%08x\n", static_cast<unsigned>(e.code().value));
    } catch (const std::exception& e) { std::fprintf(stderr, "%s\n", e.what()); }
    return 1;
}
