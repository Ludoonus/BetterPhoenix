// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "js_compat.hpp"
#include <chrono>
#include <fstream>
#include <thread>

namespace bp::test {
// Use a real local synthesizer without connecting to an audio endpoint. The
// host's default deny on audible output is a second guard on all test input.
inline bool speechLifecycle(HWND client,const fs::path& workspace) {
    const auto dir=workspace/L"speech-fixture";
    if (!fs::create_directory(dir)) return false;
    const auto source=dir/L"VoiceEvents.plugin.js";
    std::ofstream(source,std::ios::binary)<<R"JS(
        /** @name VoiceEvents */
        module.exports = {
            start() {
                const synth = window.speechSynthesis;
                if (synth !== speechSynthesis || !(synth instanceof SpeechSynthesis)) throw Error("speech API");
                const queue = globalThis.events = [];
                globalThis.play = () => {
                    const line = new SpeechSynthesisUtterance("hello");
                    line.volume = 0;
                    line.rate = 1.2;
                    line.pitch = 1;
                    line.onstart = () => queue.push("start");
                    line.addEventListener("end", e => queue.push(e.charIndex), { once:true });
                    line.onerror = e => queue.push(e.error);
                    synth.speak(line);
                };
                synth.pause();
                play();
                if (!synth.pending || !synth.paused || synth.speaking) throw Error("paused queue");
                synth.cancel();
                if (synth.pending || queue.join() !== "canceled") throw Error("canceled queue");
                synth.resume();
                const voices = synth.getVoices();
                if (voices.length && (!voices.every(v => v.localService && v.name && v.lang && v.voiceURI) ||
                    voices[0] !== synth.getVoices()[0])) throw Error("voice properties");
                globalThis.voiceCount = voices.length;
                play();
            },
            stop() {}
        };
    )JS";
    compat::JsCompatRuntime runtime(client,{},source);
    auto fail=[&](const char* why) {
        std::printf("FAIL speech %s %ls %ls\n",why,runtime.error().c_str(),runtime.lastError().c_str());
        return false;
    };
    if (!runtime.start() || !runtime.invokeLifecycle("start")) return fail("start");
    const bool available=runtime.debugRun("voiceCount > 0")=="true";
    const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    do {
        MSG msg{};
        while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
        runtime.tick();
        if (runtime.debugRun("speechSynthesis.speaking")=="false") break;
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    } while (std::chrono::steady_clock::now()<end);
    const auto events=runtime.debugRun("events.join()");
    if (available) {
        if (events!="canceled,start,5" || runtime.speechBytesProduced()<=44) return fail("silent stream");
        std::printf("PASS local Windows voice synthesis produced %llu silent bytes\n",runtime.speechBytesProduced());
        if (runtime.debugRun("play(); speechSynthesis.pause(); speechSynthesis.resume(); speechSynthesis.cancel(); events.at(-1)")!="interrupted")
            return fail("pause, resume, interrupt");
        runtime.debugRun("play()"); // teardown with active asynchronous work
    } else {
        if (events!="canceled,voice-unavailable") return fail("no voices");
        std::puts("No installed voices available for a Windows speech stream");
    }
    if (!runtime.invokeLifecycle("stop")) return fail("stop");
    runtime.stop();
    if (runtime.speechBytesProduced()) return fail("release");
    std::puts("PASS shared speech voice list, bounded queue, events, cancellation and release");
    return true;
}
} // namespace bp::test
