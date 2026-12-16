// SPDX-License-Identifier: Apache-2.0
// Build-time tool. Uses the same parser, defaults and schema as the desktop manager.
#include "theme_report.hpp"
#include "theme_source.hpp"
#include <iostream>
#include <chrono>

// Measure only the native compiler with an already expanded local stylesheet.
// Network, archive parsing, image decoding, the renderer and file IO are excluded.
static void benchmark(const std::string& source) {
    using Clock=std::chrono::steady_clock;
    const auto base=bp::preset(0);
    std::array<double,2000> samples{};
    const auto expected=bp::quick_css::compile(base,source);
    for (int i=-50;i<static_cast<int>(samples.size());++i) {
        const auto start=Clock::now();
        const auto result=bp::quick_css::compile(base,source);
        const auto end=Clock::now();
        if (result.mapped!=expected.mapped || result.panelSelectors!=expected.panelSelectors ||
            result.panelCss!=expected.panelCss || result.alpha!=expected.alpha || result.theme.colors!=expected.theme.colors)
            throw std::runtime_error("Native compiler output varied across identical inputs.");
        if (i>=0) samples[i]=std::chrono::duration<double,std::milli>(end-start).count();
    }
    std::sort(samples.begin(),samples.end());
    std::cout << "runs=" << samples.size() << " p50_ms=" << (samples[999]+samples[1000])/2
              << " p95_ms=" << samples[1899] << " p99_ms=" << samples[1979]
              << " selectors=" << expected.panelSelectors << " bytes=" << expected.panelCss.size() << '\n';
}

static bp::Theme asProfile(bp::theme_source::Sheet sheet) {
    auto source=std::make_shared<bp::theme_library::Source>();
    source->fileName=sheet.entry.filename().wstring();
    source->original=std::move(sheet.original);
    if (sheet.css!=source->original) source->snapshot=std::move(sheet.css);
    auto profile=bp::preset(0);
    profile.layers={{std::move(source),true}};
    return profile;
}

// Use the same profile path as Save, with no personal color overrides.
static void inspectModes(bp::theme_source::Sheet sheet) {
    auto profile=asProfile(std::move(sheet));
    std::cout << '{';
    bool first=true;
    for (const auto* mode:bp::theme_report::modes) {
        profile.cssMode=mode;
        if (!first) std::cout << ',';
        first=false;
        std::cout << '"' << bp::utf8(profile.cssMode) << "\":";
        try {
            const auto compiled=bp::quick_css::compileProfile(profile);
            std::cout << "{\"roles\":" << compiled.mappedColors << ",\"colors\":[";
            for (size_t i=0;i<compiled.theme.colors.size();++i) {
                if (i) std::cout << ',';
                std::cout << '"' << compiled.nativeColor(i).hex() << '"';
            }
            std::cout << "]}";
        } catch (const std::runtime_error&) {
            // A different mode can still be valid. Keep this cell unavailable.
            std::cout << "null";
        }
    }
    std::cout << "}\n";
}

// Compile a second time through the app's enabled-layer path. Probe both
// ordinary selectors and a media rule, independently of the source score.
static void verifyQuickCss(bp::theme_source::Sheet sheet) {
    auto profile=asProfile(std::move(sheet));
    profile.quickCss=".personal-probe input,.choice-probe{color:#7020ea;}"
                     "@media (min-width:420px){.narrow-probe{padding:6px;}}";
    const auto mixed=bp::quick_css::compileProfile(profile);
    const auto once=[&](std::string_view selector) {
        const auto pos=mixed.panelCss.find(selector);
        return pos!=std::string::npos && pos==mixed.panelCss.rfind(selector);
    };
    if ((mixed.panelLimited && mixed.quickSelectors!=3) ||
        mixed.panelSelectors>bp::maxPanelSelectors || mixed.panelCss.size()>bp::maxPanelCssBytes ||
        !once(".personal-probe input") || !once(".choice-probe") || !once(".narrow-probe"))
        throw std::runtime_error("Personal selectors were lost, repeated or over budget.");
}

static void printPanel(const bp::quick_css::Result& result) {
    if ((result.panelLimited && !result.extensionSelectors && !result.controlSelectors) || !result.panelSelectors)
        throw std::runtime_error("Expected supported plugin selectors.");
    std::cout << result.panelCss;
    std::cerr << result.panelSelectors << " selectors, " << result.panelCss.size() << " bytes, "
              << result.skipped << " skipped\n";
}

// Inventory the exact leading imports a source can request. Reading raw
// CSS here never resolves a reference against the snapshot directory.
static void listImports(const bp::fs::path& file,const wchar_t* base) {
    auto source=bp::theme_source::detail::Reader::localCss(file,bp::theme_source::maxBytes);
    if (source.starts_with("\xef\xbb\xbf")) source.erase(0,3);
    if (source.find('\0')!=source.npos) throw std::runtime_error("Invalid stylesheet.");
    (void)bp::wide(source);
    std::optional<bp::linked_css::Link> parent;
    if (base) {
        parent=bp::linked_css::link(bp::utf8(base));
        if (!parent) throw std::runtime_error("Invalid stylesheet parent.");
    }
    std::set<std::string> links;
    bp::linked_css::eachImport(source,nullptr,[&](size_t,size_t,const std::string& name,bp::css_media::Scheme scheme,size_t) {
        if (scheme==bp::css_media::Scheme::unsupported) return;
        if (auto url=bp::linked_css::link(name,parent ? &*parent : nullptr)) links.insert(url->url());
        if (links.size()>64) throw std::runtime_error("Too many stylesheet imports.");
    });
    std::cout<<'[';
    bool first=true;
    for (const auto& url:links) {
        if (!first) std::cout<<',';
        first=false;
        // link() admits neither quotes, backslashes nor control characters.
        std::cout<<'"'<<url<<'"';
    }
    std::cout<<"]\n";
}

int wmain(int argc, wchar_t** argv) {
    try {
        if ((argc==3 || argc==4) && std::wstring_view(argv[1])==L"--imports") {
            listImports(argv[2],argc==4 ? argv[3] : nullptr);
            return 0;
        }
        const bool panel=argc==3 && std::wstring_view(argv[1])==L"--panel";
        const bool effects=argc>=3 && std::wstring_view(argv[1])==L"--wallpaper-filters";
        const bool wallpaper=effects || (argc>=3 && std::wstring_view(argv[1])==L"--wallpaper");
        const bool overImage=argc>=3 && std::wstring_view(argv[1])==L"--linked-wallpaper-palette";
        const bool measure=argc>=3 && std::wstring_view(argv[1])==L"--benchmark-linked";
        const bool linkedPanel=argc>=3 && std::wstring_view(argv[1])==L"--linked-panel";
        const bool coveragePanel=argc>=3 && std::wstring_view(argv[1])==L"--coverage-panel";
        const bool modes=argc>=3 && std::wstring_view(argv[1])==L"--coverage-modes";
        const bool coverage=modes || coveragePanel || (argc>=3 && std::wstring_view(argv[1])==L"--coverage");
        const bool linkedPalette=coverage || measure || overImage || linkedPanel || (argc>=3 && std::wstring_view(argv[1])==L"--linked-palette");
        if (!panel && !wallpaper && !linkedPalette && argc!=2)
            throw std::runtime_error("Expected [--panel | --linked-panel | --wallpaper | --wallpaper-filters | --linked-palette | --linked-wallpaper-palette | --benchmark-linked | --coverage | --coverage-panel | --coverage-modes] FILE [URL SNAPSHOT ...].");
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
            size_t imports=0,skippedImports=0;
            if (!files.empty()) {
                bp::linked_css::Missing missing;
                auto snapshot=bp::linked_css::expand(sheet.css,hosts,[&](const auto& link,size_t remaining) {
                    const auto it=files.find(link.url());
                    if (it==files.end()) throw std::runtime_error("Missing linked stylesheet snapshot.");
                    const auto& path=it->second;
                    if (coverage && path==L"--missing") throw bp::linked_css::MissingSheet("Recorded missing CSS.");
                    if (!bp::fs::is_regular_file(path)) throw std::runtime_error("Invalid stylesheet snapshot.");
                    if (bp::fs::file_size(path)>remaining) throw std::runtime_error("Combined CSS exceeds 3 MiB.");
                    std::ifstream input(path,std::ios::binary|std::ios::ate);
                    const auto size=input.tellg();
                    if (size<0 || size_t(size)>remaining) throw std::runtime_error("Cannot read snapshot.");
                    std::string text(size_t(size),'\0');
                    input.seekg(0);
                    if (!input.read(text.data(),size)) throw std::runtime_error("Incomplete stylesheet snapshot.");
                    return text;
                },sheet.imports,coverage ? &missing : nullptr);
                imports=snapshot.loaded;
                skippedImports=snapshot.skipped;
                sheet.css=std::move(snapshot.css);
            }
            if (modes) { inspectModes(std::move(sheet)); return 0; }
            if (measure) { benchmark(sheet.css); return 0; }
            auto base=bp::preset(0);
            // Inspect the colors a selected image would receive. The color
            // compiler only needs to know whether there is an image layer.
            if (overImage) base.wallpaperAsset=L"palette-test.png";
            const auto result=bp::quick_css::compile(base,sheet.css,
                coverage ? bp::quick_css::Target::importedTheme : bp::quick_css::Target::desktop);
            if (coveragePanel) { std::cout << result.panelCss; return 0; }
            if (coverage) {
                try { verifyQuickCss(std::move(sheet)); }
                catch (const std::exception& error) {
                    // Keep failures distinct from unsupported source CSS.
                    throw std::runtime_error(std::string("Quick CSS integration failed. ")+error.what());
                }
                // Summarize the actual native translation, not the number of
                // declarations found by a source scanner. No sheet text or URL
                // belongs in a catalogue report.
                std::cout << "{\"palette\":" << result.mapped
                          << ",\"roles\":" << result.mappedColors
                          << ",\"panelSelectors\":" << result.panelSelectors
                          << ",\"panelLimited\":" << result.panelLimited
                          << ",\"decorationsOmitted\":" << result.decorationsOmitted
                          << ",\"extensionSelectors\":" << result.extensionSelectors
                          << ",\"controlSelectors\":" << result.controlSelectors
                          << ",\"image\":" << result.hasImage()
                          << ",\"gradient\":" << !result.gradient.empty()
                          << ",\"link\":" << result.currentLink.has_value()
                          << ",\"field\":" << result.textField.has_value()
                          << ",\"imports\":" << imports
                          << ",\"skippedImports\":" << skippedImports
                          << ",\"skipped\":" << result.skipped << "}\n";
                return 0;
            }
            if (linkedPanel) { printPanel(result); return 0; }
            if (linkedPalette) {
                std::cout << result.mapped;
                for (size_t i=0;i<result.theme.colors.size();++i)
                    std::cout << ' ' << result.nativeColor(i).hex();
                std::cout << '\n';
                return 0;
            }
            if (!result.hasImage()) throw std::runtime_error("No supported wallpaper.");
            if (effects) {
                std::cout<<bp::utf8(bp::wallpaper::describe(result.filters))<<'\n';
                return 0;
            }
            double blur=0;
            for (auto filter:result.filters) if (filter.kind==bp::wallpaper::Effect::blur) blur=filter.amount;
            std::cout << (result.wallpaper ? result.wallpaper->url() : result.gradient.empty() ? result.localImage : result.gradient) << '\n'
                      << (result.imageFrame.fit ? "contain" : "cover") << ' '
                      << result.imageFrame.x << ' ' << result.imageFrame.y << ' ' << blur << '\n';
            return 0;
        }
        const auto& file=sheet.entry;
        auto base = bp::preset(0);
        if (panel) { printPanel(bp::quick_css::compile(base,std::move(sheet.css))); return 0; }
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
