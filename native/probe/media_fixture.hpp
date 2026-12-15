// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <shobjidl.h>
#include <winrt/base.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Media.Core.h>
#include <winrt/Windows.Media.Playback.h>
#include <winrt/Windows.Storage.Streams.h>
#include <cstring>
#include <string>
#include <vector>

namespace bp::test {
namespace streams = winrt::Windows::Storage::Streams;
inline std::wstring testPlayerId(DWORD pid) {
    return L"BetterPhoenix.Test.Playback." + std::to_wstring(pid);
}

inline streams::InMemoryRandomAccessStream memory(const std::vector<uint8_t>& bytes) {
    streams::InMemoryRandomAccessStream stream;
    streams::DataWriter writer(stream);
    writer.WriteBytes(bytes);
    writer.StoreAsync().get();
    writer.DetachStream();
    stream.Seek(0);
    return stream;
}

inline winrt::Windows::Media::Playback::MediaPlayer mutedPlayer(bool playlist=false) {
    using namespace winrt::Windows;
    using namespace Media::Playback;
    const auto id = testPlayerId(GetCurrentProcessId());
    winrt::check_hresult(SetCurrentProcessExplicitAppUserModelID(id.c_str()));
    winrt::init_apartment();
    constexpr unsigned length = 16000 * 120;
    std::vector<uint8_t> wav(44 + length);
    auto put = [&](int offset, uint32_t data) { std::memcpy(wav.data()+offset, &data, 4); };
    std::memcpy(wav.data(), "RIFF", 4);
    put(4, length + 36);
    std::memcpy(&wav[8], "WAVEfmt ", 8);
    put(16, 16); put(20, 0x10001); put(24, 8000); put(28, 16000); put(32, 0x100002);
    std::memcpy(&wav[36], "data", 4); put(40, length);
    MediaPlayer fixture;
    fixture.IsMuted(true);
    const auto makeItem=[&](const wchar_t* title) {
        MediaPlaybackItem item(Media::Core::MediaSource::CreateFromStream(memory(wav), L"audio/wav"));
        auto details = item.GetDisplayProperties();
        details.Type(Media::MediaPlaybackType::Music);
        details.MusicProperties().Title(title);
        details.MusicProperties().Artist(L"Local fixture");
        details.MusicProperties().AlbumTitle(L"Offline album");
        // A 2 x 2, 24-bit solid-color BMP. Keep the fixture entirely in memory.
        std::vector<uint8_t> bitmap(70);
        bitmap[0] = 'B'; bitmap[1] = 'M'; bitmap[2] = 70; bitmap[10] = 54; bitmap[14] = 40;
        bitmap[18] = 2; bitmap[22] = 2; bitmap[26] = 1; bitmap[28] = 24;
        for (int offset : {54, 57, 62, 65}) {
            bitmap[offset] = 31; bitmap[offset + 1] = 87; bitmap[offset + 2] = 242;
        }
        details.Thumbnail(streams::RandomAccessStreamReference::CreateFromStream(memory(bitmap)));
        item.ApplyDisplayProperties(details);
        return item;
    };
    auto item=makeItem(L"BetterPhoenix silent test");
    if (playlist) {
        MediaPlaybackList queue;
        queue.Items().Append(makeItem(L"Earlier local track"));
        queue.Items().Append(item);
        queue.Items().Append(makeItem(L"Next local track"));
        queue.StartingItem(item);
        fixture.Source(queue);
    } else fixture.Source(item);
    return fixture;
}
} // namespace bp::test
