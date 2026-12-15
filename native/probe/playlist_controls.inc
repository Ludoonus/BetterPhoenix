// SPDX-License-Identifier: Apache-2.0
// Only an explicit, process-unique test session may receive a command.
// Click the original component and check both the owning Windows player
// and the state the host received from Windows, including icon updates.
void playlistControls(HWND client,bp::compat::JsCompatRuntime& runtime,Player& provider,
    const Media::Playback::MediaPlayer& player,const std::wstring& id,
    const std::filesystem::path& capture) {
    using namespace Media::Playback;
    const auto list=player.Source().as<MediaPlaybackList>();
    const auto actual=player.PlaybackSession();
    const auto owned=[&](const bp::music::State& state) {
        return player.IsMuted() && state.source==id && state.selected==id && state.playing && !state.pending;
    };
    const auto showing=[&](const char* title) {
        return runtime.debugRun((std::string("nodes().some(n => n.textContent === '")+title+"')").c_str())=="true";
    };
    const auto icon=[&](const char* key) {
        return runtime.debugRun((std::string("!!document.querySelector('.vc-spotify-")+key+"')").c_str())=="true";
    };
    unsigned count{};
    const auto click=[&](int x,int y,Action action,const char* expected,const auto& confirmed) {
        runtime.tick();
        const auto state=provider.state();
        check(owned(state) && state.supports(action),"Unexpected playlist source or unavailable control");
        check(bp::test::clickPanel(runtime,client,x,y),"Playlist control rejected a native pointer hit");
        const auto response=std::string("answered.length===")+std::to_string(++count)+
            " && answered.at(-1)[0]==='"+expected+"' && answered.at(-1)[1]===true";
        try {
            until([&] {
                runtime.tick();
                const auto current=provider.state();
                return owned(current) && confirmed(current) && runtime.debugRun(response.c_str())=="true";
            },"Playlist button did not update the selected player");
        } catch (...) {
            const auto current=provider.state();
            std::printf("playlist action=%s own=%d index=%u shuffle=%d repeat=%d loop=%d callbacks=%.256s\n",
                expected,owned(current),list.CurrentItemIndex(),list.ShuffleEnabled(),list.AutoRepeatEnabled(),
                player.IsLoopingEnabled(),runtime.debugRun("JSON.stringify(answered)").c_str());
            throw;
        }
    };
    check(list.CurrentItemIndex()==1 && !list.ShuffleEnabled() && !list.AutoRepeatEnabled() &&
        !player.IsLoopingEnabled(),"Unexpected initial playlist state");
    // An old position request must not carry over to the next track.
    const auto before=provider.state();
    check(owned(before) && before.supports(Action::seek),"Cannot exercise a confirmed previous state");
    click(196,127,Action::next,"next",[&](const auto& s) {
        return list.CurrentItemIndex()==2 && s.title==L"Next local track" && showing("Next local track");
    });
    check(!provider.request(before,Action::seek,5000),"A stale seek was accepted on a new track");
    // The default setting restarts the current track after three seconds.
    // Seek well past that point, then press the same button twice.
    click(160,80,Action::seek,"seek",[&](const auto& s) {
        return actual.Position().count()>400000000 && s.elapsed()>40000;
    });
    click(124,127,Action::seek,"seek",[&](const auto& s) {
        return list.CurrentItemIndex()==2 && actual.Position().count()<30000000 && s.elapsed()<3000;
    });
    click(124,127,Action::previous,"previous",[&](const auto& s) {
        return list.CurrentItemIndex()==1 && s.title==L"BetterPhoenix silent test" && showing("BetterPhoenix silent test");
    });
    std::puts("PASS original next, previous restart and previous track with Windows queue readback");
    // The selected state and the small track marker must reach actual
    // pixels. Read the worker frame only, with no personal media or screen.
    const auto frame=[&](const wchar_t* name,int x) {
        SendMessageW(bp::test::panelFor(client),WM_MOUSELEAVE,0,0);
        runtime.tick();
        std::vector<uint8_t> bgra,button;
        int width{},height{};
        check(runtime.paintCompositorSurface(bgra,width,height) && width==320 && height==156,
            "Missing playlist panel pixels");
        if (!capture.empty()) saveFrame(capture/name,bgra,width,height);
        for (int y=112;y<144;++y) {
            const auto offset=static_cast<size_t>(4*(width*y+x-16));
            button.insert(button.end(),bgra.begin()+offset,bgra.begin()+offset+128);
        }
        return button;
    };
    const auto originalShuffle=frame(L"playlist.png",88);
    for (const bool shuffle:{true,false}) {
        click(88,127,Action::shuffle,"shuffle",[&](const auto& s) {
            return list.ShuffleEnabled()==shuffle && s.shuffle==shuffle &&
                icon(shuffle ? "shuffle-on" : "shuffle-off");
        });
        const auto pixels=frame(shuffle?L"shuffle-on.png":L"shuffle-off.png",88);
        check((pixels!=originalShuffle)==shuffle,"Shuffle button failed to change or restore");
    }
    const auto originalRepeat=frame(L"playlist-repeat.png",232);
    std::vector<uint8_t> context;
    for (const auto mode:{Repeat::list,Repeat::track,Repeat::off}) {
        click(232,127,Action::repeat,"repeat",[&](const auto& s) {
            return list.AutoRepeatEnabled()==(mode==Repeat::list) && player.IsLoopingEnabled()==(mode==Repeat::track) &&
                s.repeat==mode && icon(mode==Repeat::list ? "repeat-context" :
                    mode==Repeat::track ? "repeat-track" : "repeat-off");
        });
        const auto pixels=frame(mode==Repeat::list ? L"repeat-context.png" :
            mode==Repeat::track ? L"repeat-track.png" : L"repeat-off.png",232);
        check((pixels==originalRepeat)==(mode==Repeat::off),"Repeat button failed to change or restore");
        if (mode==Repeat::list) context=pixels;
        if (mode==Repeat::track) check(pixels!=context,"Repeat track number was not visible");
    }
    std::puts("PASS native playlist buttons change pixels and restore their initial appearance");
    std::puts("PASS original shuffle on/off and repeat context/track/off, Windows readback and rendered control state");

    // Change the plugin's own preference through its ordinary settings API.
    // The same button must now go back even when we are over three seconds in.
    const auto restart=[&](bool value) {
        const auto request=value ? R"({"key":"previousButtonRestartsTrack","input":"true"})" :
                                   R"({"key":"previousButtonRestartsTrack","input":"false"})";
        check(runtime.editSettings(request).find("\"error\":\"\"")!=std::string::npos,
              "Changing the original Previous button preference");
        runtime.tick();
    };
    restart(false);
    click(160,80,Action::seek,"seek",[&](const auto& s) {
        return actual.Position().count()>400000000 && s.elapsed()>40000;
    });
    click(124,127,Action::previous,"previous",[&](const auto& s) {
        return list.CurrentItemIndex()==0 && s.title==L"Earlier local track" && showing("Earlier local track");
    });
    restart(true);
    click(196,127,Action::next,"next",[&](const auto& s) {
        return list.CurrentItemIndex()==1 && s.title==L"BetterPhoenix silent test" && showing("BetterPhoenix silent test");
    });
    check(count==12 && runtime.debugRun("answered.length")=="12","Unexpected number of native transport commands");
    std::puts("PASS previous preference off changes tracks mid-song and stale seek rejected");
}
