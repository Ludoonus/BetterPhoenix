// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "wallpaper_blur.hpp"
#include <sstream>
#include <string>

namespace bp::wallpaper {
inline std::wstring describe(const Filters& filters) {
    std::wostringstream out;
    for (auto [kind,n]:filters) {
        switch (kind) {
        case Effect::blur: out<<L"\nBlur "<<n<<L" px"; continue;
        case Effect::hue: out<<L"\nHue rotation "<<n<<L"°"; continue;
        case Effect::brightness: out<<L"\nBrightness "; break;
        case Effect::contrast: out<<L"\nContrast "; break;
        case Effect::grayscale: out<<L"\nGrayscale "; break;
        case Effect::invert: out<<L"\nInvert "; break;
        case Effect::opacity: out<<L"\nOpacity "; break;
        case Effect::saturate: out<<L"\nSaturation "; break;
        case Effect::sepia: out<<L"\nSepia "; break;
        }
        out<<n*100<<L"%";
    }
    return out.str();
}

namespace detail {
inline std::uint8_t byte(double n) {
    return static_cast<std::uint8_t>(std::clamp(n+.5,0.,255.));
}

inline void transfer(std::vector<std::uint8_t>& rgba,Effect kind,double n) {
    std::array<std::uint8_t,256> table{};
    const double gain=kind==Effect::invert ? 1-2*n : n;
    const double offset=kind==Effect::invert ? 255*n : kind==Effect::contrast ? 127.5*(1-n) : 0;
    for (size_t i=0;i<table.size();++i) table[i]=byte(gain*static_cast<double>(i)+offset);
    if (kind==Effect::opacity) {
        for (size_t i=3;i<rgba.size();i+=4) rgba[i]=table[rgba[i]];
    } else for (size_t i=0;i<rgba.size();i+=4) {
        rgba[i]=table[rgba[i]];
        rgba[i+1]=table[rgba[i+1]];
        rgba[i+2]=table[rgba[i+2]];
    }
}
} // namespace detail

// Decode once to straight-alpha sRGB. Each effect consumes the previous
// result, including its clipped channels. Blur handles its own premultiplication.
inline void applyFilters(std::vector<std::uint8_t>& rgba,unsigned width,unsigned height,const Filters& filters) {
    if (filters.empty()) return;
    if (!valid(filters) || !width || !height || width>4096 || height>4096 ||
        rgba.size()!=size_t(width)*height*4)
        throw std::runtime_error("Invalid wallpaper filters or image dimensions.");
    for (auto [kind,n]:filters) {
        switch (kind) {
        case Effect::blur:
            blur(rgba,width,height,n);
            break;
        case Effect::brightness: case Effect::contrast: case Effect::opacity: case Effect::invert:
            detail::transfer(rgba,kind,n);
            break;
        default: {
            const auto matrix=detail::colorMatrix(kind,n);
            for (size_t i=0;i<rgba.size();i+=4) {
                const double r=rgba[i],g=rgba[i+1],b=rgba[i+2];
                for (int c=0;c<3;++c) {
                    const auto& a=matrix[c];
                    rgba[i+c]=detail::byte(r*a[0]+g*a[1]+b*a[2]);
                }
            }
            break;
        }
        }
    }
}
} // namespace bp::wallpaper
