// SPDX-License-Identifier: Apache-2.0
// Build-time tool. Uses the same parser, defaults and schema as the desktop manager.
#include "quick_css.hpp"
#include "theme_source.hpp"
#include <iostream>

int wmain(int argc, wchar_t** argv) {
    try {
        const bool panel=argc==3 && std::wstring_view(argv[1])==L"--panel";
        const bool wallpaper=argc>=3 && std::wstring_view(argv[1])==L"--wallpaper";
        const bool linkedPalette=argc>=3 && std::wstring_view(argv[1])==L"--linked-palette";
        if (!panel && !wallpaper && !linkedPalette && argc!=2)
            throw std::runtime_error("Expected [--panel | --wallpaper | --linked-palette] FILE [URL SNAPSHOT ...].");
        auto sheet=bp::theme_source::read(argv[panel || wallpaper || linkedPalette ? 2 : 1]);
        if (wallpaper || linkedPalette) {
            // Offline verification. Only caller-supplied snapshots can satisfy
            // an import, and a URL in the sheet never becomes a file path.
            bp::linked_css::Hosts hosts;
            std::map<std::string,bp::fs::path> files;
            if ((argc-3)%2 || argc>131) throw std::runtime_error("Expected URL and snapshot pairs.");
            for (int i=3;i<argc;i+=2) {
                const auto link=bp::linked_css::link(bp::utf8(argv[i]));
                if (!link || !files.emplace(link->url(),argv[i+1]).second)
                    throw std::runtime_error("Invalid or duplicate stylesheet URL.");
                hosts.insert(link->host);
            }
            if (!files.empty()) {
                auto snapshot=bp::linked_css::expand(sheet.css,hosts,[&](const auto& link,size_t remaining) {
                    const auto& path=files.at(link.url());
                    if (!bp::fs::is_regular_file(path) || bp::fs::file_size(path)>remaining)
                        throw std::runtime_error("Invalid stylesheet snapshot.");
                    std::ifstream input(path,std::ios::binary|std::ios::ate);
                    const auto size=input.tellg();
                    if (size<0 || size_t(size)>remaining) throw std::runtime_error("Cannot read snapshot.");
                    std::string text(size_t(size),'\0');
                    input.seekg(0);
                    if (!input.read(text.data(),size)) throw std::runtime_error("Incomplete stylesheet snapshot.");
                    return text;
                },sheet.imports);
                sheet.css=std::move(snapshot.css);
            }
            const auto result=bp::quick_css::compile(bp::preset(0),std::move(sheet.css));
            if (linkedPalette) {
                std::cout << result.mapped;
                for (size_t i=0;i<result.theme.colors.size();++i)
                    std::cout << ' ' << result.nativeColor(i).hex();
                std::cout << '\n';
                return 0;
            }
            if (!result.hasImage()) throw std::runtime_error("No supported wallpaper.");
            std::cout << (result.wallpaper ? result.wallpaper->url() : result.localImage) << '\n'
                      << (result.imageFrame.fit ? "contain" : "cover") << ' '
                      << result.imageFrame.x << ' ' << result.imageFrame.y << ' ' << result.blur << '\n';
            return 0;
        }
        const auto& file=sheet.entry;
        auto base = bp::preset(0);
        if (panel) {
            const auto result=bp::quick_css::compile(base,std::move(sheet.css));
            if (result.panelLimited || !result.panelSelectors)
                throw std::runtime_error("Expected a complete set of supported plugin selectors.");
            std::cout << result.panelCss;
            std::cerr << result.panelSelectors << " selectors, " << result.panelCss.size() << " bytes, "
                      << result.skipped << " skipped\n";
            return 0;
        }
        base.name = file.stem().wstring();
        if (base.name.size() > 6 && !_wcsicmp(base.name.c_str()+base.name.size()-6,L".theme"))
            base.name.resize(base.name.size() - 6);
        if (base.name.size() > 80) base.name = L"Imported";
        const auto result = bp::quick_css::compile(base, std::move(sheet.css), bp::quick_css::Target::paletteOnly);
        if (!result.mapped) throw std::runtime_error("No palette declarations found.");
        const auto contract = bp::serializeTheme(result.theme);
        if (bp::parseTheme(contract).colors != result.theme.colors)
            throw std::runtime_error("Palette failed to round-trip.");
        std::cout << result.mapped << " " << result.skipped << "\n" << contract;
        if (result.skipped) std::cerr << result.firstGap << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
