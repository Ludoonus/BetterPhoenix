// SPDX-License-Identifier: Apache-2.0
#pragma once
// Created only by a worker using the speech API. Windows synthesizes plain
// text with installed voices. No microphone, account, screen or network input.
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Media.Core.h>
#include <winrt/Windows.Media.Playback.h>
#include <winrt/Windows.Media.SpeechSynthesis.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <atomic>
#include <memory>
#include <vector>

namespace bp::compat::speech {
namespace synth=winrt::Windows::Media::SpeechSynthesis;
namespace playback=winrt::Windows::Media::Playback;
namespace foundation=winrt::Windows::Foundation;

class Output {
    synth::SpeechSynthesizer engine_{nullptr};
    foundation::IAsyncOperation<synth::SpeechSynthesisStream> pending_{nullptr};
    playback::MediaPlayer player_{nullptr};
    enum class State { running, ended, failed };
    std::shared_ptr<std::atomic<State>> state_;
    bool paused_{};
    bool silent_{};
    ULONGLONG deadline_{};
    ULONGLONG pausedAt_{};
    std::uint64_t produced_{};
    std::vector<synth::VoiceInformation> voices_;
    bool listed_{};
public:
    ~Output() { cancel(); }
    const auto& voices() {
        if (!listed_) {
            listed_=true;
            try {
                for (const auto& voice:synth::SpeechSynthesizer::AllVoices()) {
                    if (voices_.size()>=128) break;
                    voices_.push_back(voice);
                }
            } catch (const winrt::hresult_error&) { voices_.clear(); }
        }
        return voices_;
    }
    bool busy() const { return pending_ || player_; }
    std::uint64_t produced() const { return produced_; }
    void cancel() noexcept {
        if (pending_) {
            try { pending_.Cancel(); } catch (...) {}
            pending_=nullptr;
        }
        if (player_) {
            try { player_.Close(); } catch (...) {}
            player_=nullptr;
        }
        if (engine_) {
            try { engine_.Close(); } catch (...) {}
            engine_=nullptr;
        }
        state_.reset();
        paused_=false;
    }
    bool start(const std::wstring& text,unsigned index,double rate,double pitch,double volume) {
        if (busy() || text.empty() || text.size()>4096 || index>=voices().size() ||
            !std::isfinite(rate) || !std::isfinite(pitch) || !std::isfinite(volume)) return false;
        try {
            engine_=synth::SpeechSynthesizer();
            engine_.Voice(voices_[index]);
            const auto options=engine_.Options();
            options.SpeakingRate(std::clamp(rate,.5,6.));
            options.AudioPitch(std::clamp(pitch,0.,2.));
            options.AudioVolume(std::clamp(volume,0.,1.));
            silent_=volume<=0;
            deadline_=GetTickCount64()+30000;
            pending_=engine_.SynthesizeTextToStreamAsync(text);
            return true;
        } catch (...) { cancel(); return false; }
    }
    void pause(bool value) {
        if (!busy() || value==paused_) return;
        if (value) {
            pausedAt_=GetTickCount64();
            if (player_) player_.Pause();
        } else {
            deadline_+=GetTickCount64()-pausedAt_;
            if (player_) player_.Play();
        }
        paused_=value;
    }
    // 0 waiting, 1 audio ready, 2 finished, 3 failed. Worker callbacks stay
    // on the JS thread. Late Windows events can touch only their own flag.
    int poll() noexcept {
        if (!busy() || paused_) return 0;
        try {
            if (GetTickCount64()>=deadline_) { cancel(); return 3; }
            if (pending_) {
                const auto status=pending_.Status();
                if (status==foundation::AsyncStatus::Started) return 0;
                if (status!=foundation::AsyncStatus::Completed) { cancel(); return 3; }
                const auto stream=pending_.GetResults();
                pending_=nullptr;
                const auto size=stream.Size();
                if (size<=44 || size>64*1024*1024) { cancel(); return 3; }
                produced_+=size;
                if (silent_) { cancel(); return 2; }
                player_=playback::MediaPlayer();
                player_.CommandManager().IsEnabled(false);
                player_.SystemMediaTransportControls().IsEnabled(false);
                player_.AudioCategory(playback::MediaPlayerAudioCategory::Speech);
                state_=std::make_shared<std::atomic<State>>(State::running);
                player_.MediaFailed([state=state_](auto const&,auto const&) { *state=State::failed; });
                player_.MediaEnded([state=state_](auto const&,auto const&) { *state=State::ended; });
                player_.Source(winrt::Windows::Media::Core::MediaSource::CreateFromStream(stream,stream.ContentType()));
                deadline_=GetTickCount64()+900000;
                player_.Play();
                return 1;
            }
            const auto state=state_->load();
            if (state==State::running) return 0;
            cancel();
            return state==State::ended ? 2 : 3;
        } catch (...) { cancel(); return 3; }
    }
};
} // namespace bp::compat::speech
