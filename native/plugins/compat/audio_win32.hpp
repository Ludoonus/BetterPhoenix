// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Media.Core.h>
#include <winrt/Windows.Media.Playback.h>
#include <winrt/Windows.Storage.Streams.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <vector>

namespace bp::compat::audio {
namespace playback=winrt::Windows::Media::Playback;
namespace stream=winrt::Windows::Storage::Streams;
namespace foundation=winrt::Windows::Foundation;

// Only pass recognizable, bounded, in-memory audio to Windows. In particular
// never pass a URL, a path, or an arbitrary playlist to a media resolver.
constexpr size_t maxBytes=4*1024*1024;
inline const wchar_t* format(const uint8_t* data,size_t size) {
    if (!data || size<12 || size>maxBytes) return nullptr;
    if (!std::memcmp(data,"RIFF",4) && !std::memcmp(data+8,"WAVE",4)) {
        auto word=[](const uint8_t* b) { return unsigned(b[0])|(unsigned(b[1])<<8); };
        auto dword=[&](const uint8_t* b) { return word(b)|(word(b+2)<<16); };
        if (dword(data+4)!=size-8) return nullptr;
        unsigned alignment{};
        for (size_t i=12;i+8<=size;) {
            const auto* chunk=data+i;
            const auto length=dword(chunk+4);
            if (length>size-i-8) return nullptr;
            if (!std::memcmp(chunk,"fmt ",4)) {
                if (length<16 || word(chunk+8)!=1) return nullptr;
                const auto channels=word(chunk+10),rate=dword(chunk+12),bits=word(chunk+22);
                alignment=word(chunk+20);
                if (channels<1 || channels>2 || rate<8000 || rate>192000 ||
                    (bits!=8 && bits!=16 && bits!=24 && bits!=32) ||
                    alignment!=channels*(bits/8) || dword(chunk+16)!=alignment*rate) return nullptr;
            }
            if (!std::memcmp(chunk,"data",4))
                return alignment && length && length%alignment==0 ? L"audio/wav" : nullptr;
            i+=8+length+(length&1);
        }
        return nullptr;
    }
    // Skip a single ID3v2 tag. A tag alone does not identify an MP3.
    size_t i{};
    if (!std::memcmp(data,"ID3",3)) {
        if (data[3]<2 || data[3]>4) return nullptr;
        for (size_t j=6;j<10;++j) {
            if (data[j]&0x80) return nullptr;
            i=(i<<7)|data[j];
        }
        i+=10;
    }
    if (i+4>size || data[i]!=0xff || (data[i+1]&0xe6)!=0xe2) return nullptr;
    const unsigned version=(data[i+1]>>3)&3,bitrate=data[i+2]>>4,frequency=(data[i+2]>>2)&3;
    if (version==1 || bitrate==0 || bitrate==15 || frequency==3) return nullptr;
    constexpr unsigned mpeg1[]={0,32,40,48,56,64,80,96,112,128,160,192,224,256,320};
    constexpr unsigned mpeg2[]={0,8,16,24,32,40,48,56,64,80,96,112,128,144,160};
    constexpr unsigned rates[]={44100,48000,32000};
    const unsigned rate=rates[frequency] / (version==3 ? 1 : version==2 ? 2 : 4);
    const unsigned length=(version==3 ? 144000*mpeg1[bitrate] : 72000*mpeg2[bitrate])/rate+
                          ((data[i+2]>>1)&1);
    return i+length<=size ? L"audio/mpeg" : nullptr;
}

enum Phase { loading, ready, playing, ended, failed };
struct Report {
    Phase phase{loading};
    double duration{};
    double position{};
};

class Clip {
    const wchar_t* mime_;
    std::vector<uint8_t> bytes_;
    stream::InMemoryRandomAccessStream source_{nullptr};
    stream::DataWriter writer_{nullptr};
    stream::DataWriterStoreOperation pending_{nullptr};
    playback::MediaPlayer player_{nullptr};
    // A late WinRT event can only reach its own status flag. It never holds
    // the element, runtime, or a pointer to a recycled clip.
    std::shared_ptr<std::atomic<Phase>> state_=std::make_shared<std::atomic<Phase>>(loading);
    ULONGLONG deadline_{GetTickCount64()+15000};
    Report report_;
    bool started_{};
public:
    Clip(const uint8_t* bytes,size_t size,const wchar_t* mime):mime_(mime),bytes_(bytes,bytes+size) {}
    ~Clip() {
        try { if (pending_) pending_.Cancel(); } catch (...) {}
        try { if (player_) player_.Close(); } catch (...) {}
    }
    Clip(const Clip&)=delete;
    Clip& operator=(const Clip&)=delete;
    const Report& report() const { return report_; }
    bool play(double volume,bool loop,double rate) {
        if (!player_ || report_.phase==loading || !std::isfinite(volume) || volume<0 || volume>1 ||
            !std::isfinite(rate) || rate<0.25 || rate>4) return false;
        player_.Volume(volume);
        player_.IsMuted(volume==0);
        player_.IsLoopingEnabled(loop);
        auto session=player_.PlaybackSession();
        if (session.PlaybackRate()!=rate) session.PlaybackRate(rate);
        if (!started_) {
            player_.Play();
            started_=true;
            deadline_=GetTickCount64()+15000;
        }
        return true;
    }
    bool seek(double seconds) {
        if (!player_ || report_.phase==loading || !std::isfinite(seconds) || seconds<0 ||
            !player_.PlaybackSession().CanSeek()) return false;
        player_.PlaybackSession().Position(foundation::TimeSpan{
            static_cast<int64_t>(10000000*std::min(seconds,report_.duration))});
        return true;
    }
    // Called only for active elements on the worker thread, outside QuickJS.
    void step() noexcept {
        try {
            if (report_.phase==failed || report_.phase==ended) return;
            if (GetTickCount64()>=deadline_ && report_.phase!=playing) { report_.phase=failed; return; }
            if (!source_) {
                source_=stream::InMemoryRandomAccessStream();
                writer_=stream::DataWriter(source_);
                writer_.WriteBytes(bytes_);
                pending_=writer_.StoreAsync();
                return;
            }
            if (pending_) {
                if (pending_.Status()==foundation::AsyncStatus::Started) return;
                if (pending_.Status()!=foundation::AsyncStatus::Completed ||
                    pending_.GetResults()!=bytes_.size()) { report_.phase=failed; return; }
                pending_=nullptr;
                writer_.DetachStream();
                writer_=nullptr;
                std::vector<uint8_t>().swap(bytes_);
                source_.Seek(0);
                player_=playback::MediaPlayer();
                player_.AutoPlay(false);
                player_.IsMuted(true);
                player_.CommandManager().IsEnabled(false);
                player_.SystemMediaTransportControls().IsEnabled(false);
                player_.AudioCategory(playback::MediaPlayerAudioCategory::SoundEffects);
                player_.MediaOpened([state=state_](auto const&,auto const&) {
                    auto initial=loading;
                    state->compare_exchange_strong(initial,ready);
                });
                player_.MediaEnded([state=state_](auto const&,auto const&) { *state=ended; });
                player_.MediaFailed([state=state_](auto const&,auto const&) { *state=failed; });
                player_.Source(winrt::Windows::Media::Core::MediaSource::CreateFromStream(source_,mime_));
                return;
            }
            report_.phase=state_->load();
            if (report_.phase!=ready) return;
            auto session=player_.PlaybackSession();
            report_.duration=session.NaturalDuration().count()/10000000.;
            report_.position=session.Position().count()/10000000.;
            if (started_ && session.PlaybackState()==playback::MediaPlaybackState::Playing)
                report_.phase=playing;
        } catch (...) { report_.phase=failed; }
    }
};

class Output {
    std::unordered_map<int,std::unique_ptr<Clip>> entries_;
    int next_{};
    ULONGLONG due_{},openingUntil_{};
    bool opening_{};
public:
    int open(const uint8_t* bytes,size_t size) {
        const auto* mime=format(bytes,size);
        if (!mime || entries_.size()>=4) return 0;
        do { next_=next_==INT32_MAX ? 1 : next_+1; } while (entries_.contains(next_));
        entries_.emplace(next_,std::make_unique<Clip>(bytes,size,mime));
        due_=0;
        openingUntil_=GetTickCount64()+450;
        return next_;
    }
    void close(int id) { entries_.erase(id); }
    Clip* lookup(int id) const {
        const auto it=entries_.find(id);
        return it==entries_.end() ? nullptr : it->second.get();
    }
    bool opening() const { return opening_ && !entries_.empty() && GetTickCount64()<openingUntil_; }
    bool step() {
        if (entries_.empty() || GetTickCount64()<due_) return false;
        opening_=false;
        for (const auto& item:entries_) {
            item.second->step();
            if (item.second->report().phase!=playing) opening_=true;
        }
        due_=GetTickCount64()+(opening() ? 12 : 80);
        return true;
    }
};
} // namespace bp::compat::audio
