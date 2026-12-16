// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "js_compat.hpp"
#include "audio_win32.hpp"
#include <chrono>
#include <fstream>
#include <thread>

namespace bp::test {
// A second of digital silence. The opt-in Windows integration test also
// explicitly mutes every element before assigning a source.
inline bool audioLifecycle(HWND client,const fs::path& workspace,bool output=false) {
    const auto dir=workspace/L"audio-fixture";
    if (!fs::create_directory(dir)) return false;
    const auto source=dir/L"LocalSounds.plugin.js";
    std::ofstream(source,std::ios::binary)<<R"JS(
        /** @name LocalSounds */
        module.exports={
            start() {
                const bytes=new Uint8Array(8044).fill(128);
                bytes.set([82,73,70,70,100,31,0,0,87,65,86,69,102,109,116,32,16,0,0,0,
                    1,0,1,0,64,31,0,0,64,31,0,0,1,0,8,0,100,97,116,97,64,31,0,0]);
                globalThis.makeURL=()=>URL.createObjectURL(new Blob([bytes],{type:"audio/wav"}));
                globalThis.inline="data:audio/wav;base64,"+bytes.toBase64();
                const pooled=document.createElement("audio");
                pooled.preload="none";
                pooled.src=inline;
                pooled.volume=.2;
                pooled.loop=true;
                const copy=pooled.cloneNode();
                if (copy.src!==inline || copy.preload!=="none" || !copy.loop || copy.volume!==1 || !copy.paused ||
                    copy.networkState!==copy.NETWORK_IDLE) throw Error("audio clone");
                copy.removeAttribute("loop");
                if (!pooled.loop || copy.loop) throw Error("shared playback state");
                globalThis.events=[];
                globalThis.clip=new window.Audio();
                if (!(clip instanceof Audio && clip instanceof HTMLAudioElement && clip instanceof HTMLMediaElement &&
                    clip instanceof HTMLElement && clip instanceof EventTarget && document.createElement("audio") instanceof Audio))
                    throw Error("audio constructors");
                if (!clip.paused || clip.src || clip.readyState || clip.volume!==1 || !isNaN(clip.duration) ||
                    clip.hasAttribute("src") || clip.canPlayType("text/html") || !clip.canPlayType("audio/mpeg"))
                    throw Error("audio defaults");
                clip.volume=.125;
                clip.muted=true;
                clip.loop=true;
                clip.loop=false;
                clip.playbackRate=1.25;
                if (!clip.muted || clip.volume!==.125 || clip.loop || clip.playbackRate!==1.25)
                    throw Error("audio controls");
                try { clip.volume=2; throw Error("accepted invalid volume"); }
                catch(error) { if (error.name!=="IndexSizeError") throw error; }
                for (const type of ["loadstart","loadedmetadata","loadeddata","canplay","playing","pause",
                    "ended","error","emptied","timeupdate"]) clip.addEventListener(type,event=>{
                    if (event.target!==clip || event.currentTarget!==clip) throw Error("wrong target");
                    events.push(type);
                });
                clip.onloadeddata=()=>events.push("handler");
                globalThis.begin=()=>clip.play().then(()=>events.push("started"),e=>events.push(e.name));
                clip.src="https://invalid.example/no-playlist";
                begin();
                clip.setAttribute("src",makeURL());
                const url=clip.getAttribute("src");
                if (!url || clip.currentSrc!==url) throw Error("audio attribute");
                URL.revokeObjectURL(url);
                begin();
            },
            stop() { clip.pause(); }
        };
    )JS";
    compat::JsCompatRuntime runtime(client,{},source);
    if (output) runtime.enableAudioOutput();
    auto fail=[&](const char* step) {
        std::printf("FAIL local audio %s %ls %ls %s\n",step,runtime.error().c_str(),runtime.lastError().c_str(),
            runtime.debugRun("JSON.stringify([events,clip?.readyState,clip?.currentTime,clip?.error?.message])").c_str());
        return false;
    };
    if (!runtime.start() || !runtime.invokeLifecycle("start")) return fail("start");
    const auto wait=[&](const char* condition) {
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(8);
        do {
            MSG msg{};
            while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
            runtime.tick();
            if (runtime.debugRun(condition)=="true") return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(15));
        } while (std::chrono::steady_clock::now()<end);
        return false;
    };
    if (!output) {
        if (!wait("events.includes('AbortError') && events.includes('NotAllowedError') && events.includes('error') && clip.paused"))
            return fail("inactive worker");
        runtime.debugRun("events.length=0; clip.src='file:///not-a-plugin-blob.wav'; begin()");
        if (!wait("clip.error?.code===MediaError.MEDIA_ERR_SRC_NOT_SUPPORTED && events.includes('NotSupportedError')"))
            return fail("unsupported URL");
        runtime.debugRun("events.length=0; clip.src='https://invalid.example/never.wav'; begin()");
        if (!wait("clip.networkState===clip.NETWORK_NO_SOURCE && events.includes('NotSupportedError')"))
            return fail("no remote loads");
        runtime.debugRun("events.length=0; clip.preload='none'; clip.src=inline; begin(); clip.pause(); clip.removeAttribute('src')");
        if (!wait("!clip.src && !clip.hasAttribute('src') && clip.paused && !clip.error && !clip.readyState && "
                  "events.includes('AbortError') && !events.includes('error')")) return fail("pause and remove");
    } else {
        if (!wait("events.includes('started') && clip.currentTime>0 && !clip.paused && "
                  "events.includes('loadedmetadata') && events.includes('handler') && events.includes('playing') && "
                  "Math.abs(clip.duration-1)<.02 && events.filter(x=>x==='loadeddata').length===1 && !clip.error"))
            return fail("muted Blob playback");
        runtime.debugRun("clip.pause(); clip.currentTime=.3");
        if (!wait("clip.paused && clip.currentTime===.3 && events.includes('pause')")) return fail("pause and seek");
        runtime.debugRun("begin()");
        if (!wait("clip.ended && clip.paused && events.includes('ended') && events.filter(x=>x==='started').length===2"))
            return fail("resume and end");
        runtime.debugRun("events.length=0; clip.src='data:audio/wav;base64,QUJDRA=='; begin()");
        if (!wait("clip.error?.code===4 && events.includes('NotSupportedError')")) return fail("malformed source");
        // MPEG-1 Layer III, 128 kb/s, 48 kHz. Zero-sized granules and no
        // main data encode silence. No external encoder or download needed.
        runtime.debugRun(R"JS(
            events.length=0;
            const mp3=new Uint8Array(48*384);
            for (let at=0;at<mp3.length;at+=384) mp3.set([255,251,148,0],at);
            clip.src="data:audio/mpeg;base64,"+mp3.toBase64();
            begin();
        )JS");
        if (!wait("events.includes('playing') && !clip.paused && clip.duration>1 && !clip.error"))
            return fail("muted MPEG playback");
        runtime.debugRun("events.length=0; clip.loop=true; clip.src=inline; begin()");
        if (!wait("events.includes('playing') && !clip.paused && events.includes('timeupdate') && !clip.error"))
            return fail("inline playback");
    }
    if (!runtime.invokeLifecycle("stop")) return fail("stop");
    if (output) {
        runtime.debugRun("begin()");
        if (!wait("!clip.paused && events.filter(x=>x==='playing').length===2")) return fail("restart");
    }
    runtime.stop();
    std::printf("PASS local audio %s\n",output ?
        "muted Windows playback, Blob, data URL, callbacks, pause, seek, resume, end and teardown" :
        "DOM, callbacks, source replacement, cancellation, output permissions and offline errors");
    return true;
}
} // namespace bp::test
