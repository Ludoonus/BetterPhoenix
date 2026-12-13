// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace bp::compat::sprite {
// A position change can reuse all layer pixels. Only these CSS properties
// affect the rendered image itself.
struct Frame {
    int width{}, height{}, imageWidth{}, imageHeight{};
    int x{}, y{}, repeat{}, opacity{};
    bool operator==(const Frame&) const = default;
    bool valid() const {
        return width > 0 && width <= 2048 && height > 0 && height <= 2048 &&
               width * height <= 1024 * 1024 && imageWidth > 0 && imageWidth <= 16384 &&
               imageHeight > 0 && imageHeight <= 16384 && repeat >= 0 && repeat <= 3 &&
               opacity > 0 && opacity <= 255 && x >= -1048576 && x <= 1048576 && y >= -1048576 && y <= 1048576;
    }
    static int sample(int offset, int size, int source, bool tiles) {
        if (offset < 0 || offset >= size) {
            if (!tiles) return -1;
            offset %= size;
            if (offset < 0) offset += size;
        }
        // Sample at the center of the output pixel for pixelated scaling.
        return size == source ? offset : (2 * offset + 1) * source / (2 * size);
    }
    void paint(const std::vector<uint32_t>& sheet, int sw, int sh, uint8_t* pixels, bool premultiply) const {
        for (int row = 0; row < height; ++row) {
            const int sy = sample(row - y, imageHeight, sh, (repeat & 2) != 0);
            if (sy < 0) {
                std::memset(pixels, 0, size_t(width) * 4);
                pixels += size_t(width) * 4;
                continue;
            }
            const auto* line = sheet.data() + sy * sw;
            for (int col = 0; col < width; ++col, pixels += 4) {
                const int sx = sample(col - x, imageWidth, sw, (repeat & 1) != 0);
                const auto rgb = sx < 0 ? 0u : line[sx];
                const auto alpha = ((rgb >> 24) * opacity + 127) / 255;
                const auto factor = premultiply ? alpha : 255u;
                for (unsigned c = 0; c < 3; ++c)
                    pixels[c] = static_cast<uint8_t>((((rgb >> (c * 8)) & 255u) * factor + 127) / 255);
                pixels[3] = static_cast<uint8_t>(alpha);
            }
        }
    }
};
} // namespace bp::compat::sprite
