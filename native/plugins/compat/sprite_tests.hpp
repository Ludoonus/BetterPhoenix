// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "sprite_frame.hpp"

namespace bp::test {
// A tiny, asymmetric sheet. Each pixel has a unique blue value from 1 to 12.
// A fixed cell size, swapped rows, incorrect scaling or stale offsets all fail.
inline bool spriteStyles(HWND client, const fs::path& workspace) {
    const auto image = workspace / L"Grid.bmp", script = workspace / L"Grid.js";
    BITMAPFILEHEADER file{};
    BITMAPINFOHEADER header{};
    file.bfType = 0x4d42;
    file.bfOffBits = sizeof(file) + sizeof(header);
    file.bfSize = file.bfOffBits + 36;
    header.biSize = sizeof(header);
    header.biWidth = 4;
    header.biHeight = -3;
    header.biPlanes = 1;
    header.biBitCount = 24;
    header.biSizeImage = 36;
    {
        std::ofstream bytes(image, std::ios::binary);
        bytes.write(reinterpret_cast<const char*>(&file), sizeof(file));
        bytes.write(reinterpret_cast<const char*>(&header), sizeof(header));
        for (uint8_t i = 1; i <= 12; ++i) {
            const uint8_t pixel[]{i,80,240};
            bytes.write(reinterpret_cast<const char*>(pixel), sizeof(pixel));
        }
    }
    std::ofstream(script) << R"JS(
        globalThis.tile = document.createElement("div");
        Object.assign(tile.style, {width:"3px", height:"2px", opacity:".5",
            backgroundPosition:"-1px -1px", left:"14px", top:"8px"});
        document.body.appendChild(tile);
    )JS";
    ShowWindow(client, SW_SHOWNOACTIVATE);
    compat::JsCompatRuntime runtime(client, image, script);
    if (!runtime.start()) { std::printf("FAIL sprite source %ls\n", runtime.error().c_str()); return false; }
    std::vector<uint8_t> frame;
    int w{}, h{};
    const auto paint = [&] { return runtime.paintCompositorSurface(frame,w,h); };
    const auto cell = [&](int x, int y) { return frame.at(4 * (y * w + x)); };
    const auto alpha = [&](int x, int y) { return frame.at(4 * (y * w + x) + 3); };
    runtime.tick();
    if (!runtime.overlayVisible() || runtime.framesRendered()!=1 || !paint() || w!=3 || h!=2 ||
        cell(0,0)!=6 || cell(2,1)!=12 || alpha(1,1)!=128) {
        std::printf("FAIL variable sprite crop %dx%d, frames %llu\n",w,h,runtime.framesRendered());
        return false;
    }
    runtime.debugRun("tile.style.left='40px'");
    runtime.tick();
    if (runtime.framesRendered()!=1) return false;
    runtime.debugRun(R"JS(Object.assign(tile.style, {width:"5px",height:"3px",backgroundSize:"8px 6px",
        backgroundPosition:"2px 1px",backgroundRepeat:"no-repeat",opacity:"25%"}))JS");
    runtime.tick();
    if (!paint() || w!=5 || h!=3 || alpha(0,0)!=0 || alpha(1,1)!=0 || cell(2,1)!=1 ||
        cell(4,2)!=2 || alpha(4,2)!=64 || runtime.framesRendered()!=2) return false;
    runtime.debugRun(R"JS(Object.assign(tile.style, {width:"4px",height:"2px",backgroundSize:"auto",
        backgroundPosition:"1px -2px",backgroundRepeat:"repeat",opacity:1}))JS");
    runtime.tick();
    if (!paint() || cell(0,0)!=12 || cell(1,1)!=1 || alpha(0,0)!=255) return false;
    runtime.debugRun("tile.style.display='none'");
    runtime.tick();
    if (paint() || runtime.overlayVisible()) return false;
    runtime.debugRun("tile.style.display='block'; tile.style.width='999999px'");
    runtime.tick();
    if (paint() || runtime.overlayVisible()) return false;
    runtime.debugRun("tile.style.width='2px'; tile.style.backgroundPosition='right bottom'");
    runtime.tick();
    if (!paint() || cell(0,0)!=7 || cell(1,1)!=12 || !runtime.overlayVisible()) return false;
    runtime.debugRun("tile.remove()");
    runtime.tick();
    if (paint() || runtime.overlayVisible()) return false;
    // A stylesheet may remove its last sprite and mount a normal panel instead.
    runtime.debugRun("const row=document.createElement('div');row.style.height='17px';"
                     "row.style.background='#224466';document.body.appendChild(row)");
    if (!paint() || w != 320 || h != 17 || frame.at(0) != 0x66 || frame.at(3) != 255) return false;
    runtime.stop();
    ShowWindow(client, SW_HIDE);
    // The native layer uses premultiplied BGRA. The compositor contract above
    // uses straight alpha. Check the fractional, transparent and opaque cases.
    const compat::sprite::Frame sample{3,1,3,1,0,0,0,128};
    std::vector<uint8_t> pixels(12);
    sample.paint({0x80ff4080u,0x00ffffffu,0xffffffffu},3,1,pixels.data(),true);
    if (pixels != std::vector<uint8_t>{32,16,64,64, 0,0,0,0, 128,128,128,128}) return false;
    std::puts("PASS sprite CSS crop, size, position, repeat, alpha, resize, move and removal");
    return true;
}
} // namespace bp::test
