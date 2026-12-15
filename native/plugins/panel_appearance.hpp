// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <array>
#include <cstdint>
#include <string_view>
#include <type_traits>

namespace bp {

// Private worker protocol. Only a predefined operation crosses the process
// boundary. A rounding callback and its captured data always stay local.
enum class RelativeRounding : std::uint8_t { inherit, nearest, down, up, truncate };

// Share presentation values only. Never include image paths or the user's CSS text
// in the values visible to plugin code.
struct PanelAppearance {
    enum Mode : std::uint32_t { dark, light, darker, midnight };
    Mode mode=dark;
    Mode appliedMode=dark;
    static constexpr std::array<std::string_view,4> names{"dark","light","darker","midnight"};
    static constexpr std::array<std::string_view,8> keys{
        "rail","sidebar","chat","elevated","accent","border","text","muted"
    };
    // 0xRRGGBB, in the native palette's slot order.
    std::array<std::uint32_t,keys.size()> colors{};
    std::uint32_t hasColors{};
    std::uint32_t custom{};
    std::array<std::uint8_t,keys.size()> alpha{255,255,255,255,255,255,255,255};
    std::array<char,513> gradient{};
    // Slots explicitly chosen on top of an imported theme. Ordinary
    // palette values remain fallbacks, below the document's root rules.
    std::uint8_t overrides{};
    RelativeRounding rounding{};
    bool operator==(const PanelAppearance&) const = default;
    bool valid() const {
        if (mode>=names.size() || appliedMode>=names.size() || hasColors>1 || custom>255 || (!hasColors && custom) || gradient.back()!=0) return false;
        if (rounding>RelativeRounding::truncate || (overrides & ~custom)) return false;
        for (size_t i=0;i<colors.size();++i)
            if (colors[i]>0xffffff || ((overrides & (1u<<i)) && alpha[i]!=255)) return false;
        return true;
    }
};
static_assert(std::is_trivially_copyable_v<PanelAppearance>);

} // namespace bp
