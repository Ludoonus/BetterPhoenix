// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace bp::wallpaper {
inline constexpr double maxBlur = 32;

// Approximate a Gaussian with three running box averages per axis. Choose
// the two adjacent odd kernel widths whose combined variance is closest
// to sigma². Work and temporary storage are independent of the radius.
inline void blur(std::vector<std::uint8_t>& rgba, unsigned width, unsigned height, double sigma) {
    if (!sigma) return;
    if (!(sigma >= 1 && sigma <= maxBlur) || !width || !height || width > 4096 || height > 4096 ||
        rgba.size() != size_t(width)*height*4)
        throw std::runtime_error("Invalid wallpaper blur or image dimensions.");
    const double ideal = std::sqrt(4*sigma*sigma + 1);
    const int low = (int(ideal)-1)/2;
    const int highWidth = 2*low+3;
    const int narrow = int(std::round(3.0*(highWidth*highWidth - ideal*ideal)/(8*low+8)));
    using Pixel = std::array<float,4>;
    std::vector<Pixel> a(std::max(width,height)), b(a.size());
    const auto line = [&](std::uint8_t* start, int count, unsigned stride) {
        if (count==1) return;
        for (int i=0; i<count; ++i) {
            const auto* p = start + i*stride;
            const float alpha = p[3];
            a[i] = {p[0]*alpha, p[1]*alpha, p[2]*alpha, alpha};
        }
        for (int pass=0; pass<3; ++pass) {
            const int radius = low + (pass >= narrow);
            if (!radius) continue;
            const float weight = 1.f / (2*radius+1);
            Pixel sum{};
            // Extend the edge color instead of darkening the frame.
            for (int j=-radius; j<=radius; ++j) {
                const auto& p = a[std::clamp(j,0,count-1)];
                for (int c=0; c<4; ++c) sum[c] += p[c];
            }
            for (int i=0; i<count; ++i) {
                const auto& enter = a[std::min(count-1,i+radius+1)];
                const auto& leave = a[std::max(0,i-radius)];
                for (int c=0; c<4; ++c) {
                    b[i][c] = sum[c]*weight;
                    sum[c] += enter[c]-leave[c];
                }
            }
            a.swap(b);
        }
        const auto byte = [](float x) { return static_cast<std::uint8_t>(std::clamp(x+0.5f,0.f,255.f)); };
        for (int i=0; i<count; ++i) {
            auto* p = start + i*stride;
            const float alpha = a[i][3];
            p[3] = byte(alpha);
            for (int c=0; c<3; ++c) p[c] = p[3] ? byte(a[i][c]/alpha) : 0;
        }
    };
    for (unsigned y=0; y<height; ++y) line(rgba.data()+y*width*4,int(width),4);
    for (unsigned x=0; x<width; ++x) line(rgba.data()+x*4,int(height),width*4);
}
} // namespace bp::wallpaper
