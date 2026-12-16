// SPDX-License-Identifier: Apache-2.0
// Included inside bp::updates. A legacy helper promotes only the executable,
// renderer and notices. The two ZIP documents describe those exact bytes.
namespace {
#include "portable_setup.hpp"

struct PortableDocuments {
    Manifest manifest;
    std::string bytes;
};

// Accept only the canonical JSON printed by build-native. Neither a user
// note in the file nor an extra property is part of that format.
bool generatedManifest(const std::string& bytes,const std::string& release) {
    const auto data=object(bytes);
    const auto files=data.GetNamedArray(L"files");
    if (files.Size()!=distribution.size()) return false;
    std::set<std::string> seen;
    std::ostringstream out;
    out<<"{\n  \"schemaVersion\": 1,\n  \"version\": \""<<release
       <<"\",\n  \"platform\": \"windows-x64\",\n  \"files\": [\n";
    for (const auto& item:files) {
        const auto file=item.GetObject();
        const auto path=string(file,L"path"),digest=string(file,L"sha256");
        const auto count=integer(file,L"bytes");
        if (!allowedFile(path) || !seen.insert(path).second || !count || count>fileLimit ||
            digest.size()!=64 || digest.find_first_not_of("0123456789abcdef")!=digest.npos) return false;
        if (seen.size()>1) out<<",\n";
        out<<"    {\n      \"path\": \""<<path<<"\",\n      \"asset\": \""<<path
           <<"\",\n      \"bytes\": "<<count<<",\n      \"sha256\": \""<<digest<<"\"\n    }";
    }
    out<<"\n  ]\n}\n";
    return out.str()==bytes;
}

std::wstring guideDigest(std::string text,const std::string& release) {
    // Change only the title and the three versioned documentation URLs.
    if (!text.starts_with("BetterPhoenix "+release+" - Windows x64 portable preview\r\n")) return {};
    text.replace(14,release.size(),"@version@");
    const auto base=std::string(repository)+"blob/v";
    const auto needle=base+release+"/docs/";
    size_t links=0;
    for (size_t at=0;(at=text.find(needle,at))!=text.npos;) {
        at+=base.size();
        text.replace(at,release.size(),"@version@");
        ++links;
    }
    if (links!=3) return {};
    return assetDigest({reinterpret_cast<const BYTE*>(text.data()),text.size()});
}
bool generatedGuide(const std::string& text,const std::string& previous) {
    const auto digest=guideDigest(text,previous);
    // Normalized guide templates from pinned ZIPs through 0.1.44.
    // Accept the current template too, but keep every user edit.
    return !digest.empty() && (digest==L"9f590320e1fe72674478f0532503feb1a33ff8b70db05eb2247e407dbc792a6e" ||
        digest==L"a5d61ed20392dc134a36e3ec8ea90a157af7aa05fa2bf638d9c56187a25c8e9f" ||
        digest==L"a0481acaec50449144c077ba71742cbdd9bb565ac0939f55a7691f9eb6121fc4" ||
        digest==guideDigest(portableSetup,BETTERPHOENIX_VERSION));
}

std::optional<PortableDocuments> captureDocuments(const fs::path& install,const fs::path& storage,
                                                   const std::string& current) noexcept {
    // The previous helper deletes its stage after the new window appears.
    // Snapshot only the small, validated metadata now. Hash files off the UI thread.
    try {
        if (current!=BETTERPHOENIX_VERSION ||
            read(contained(install,install/L"portable.flag"),128)!="BetterPhoenix portable workspace mode v1\n")
            return {};
        return jsonCall([&]() -> std::optional<PortableDocuments> {
            const auto pending=object(read(contained(storage,storage/L"pending.json")));
            const auto release=storedRelease(pending.GetNamedObject(L"release"));
            if (release.archiveSha256.empty() || release.version!=current ||
                integer(pending,L"schemaVersion")!=1 || string(pending,L"version")!=current ||
                string(pending,L"platform")!="windows-x64" ||
                !equal(wide(string(pending,L"installRoot")),install)) return {};
            const auto stage=contained(storage,wide(string(pending,L"stageDirectory")));
            if (!equal(stage.parent_path(),storage) || !stage.filename().wstring().starts_with(L"stage-")) return {};
            const auto source=contained(stage,wide(string(pending,L"manifestFile")));
            if (!equal(source,stage/L"manifest.json")) return {};
            auto bytes=read(source,16384);
            auto manifest=parseManifest(bytes,release);
            if (!generatedManifest(bytes,current)) return {};
            return PortableDocuments{std::move(manifest),std::move(bytes)};
        });
    } catch (...) { return {}; }
}

void refreshDocuments(const fs::path& install,const PortableDocuments& docs,
                      const std::shared_ptr<std::atomic<bool>>& cancelled) {
    // Only after a completed, verified restart. The helper still owns just
    // its original eight-file transaction. No URL or destination is read
    // from either of the existing documents.
    for (const auto& file:docs.manifest.files) {
        checkCancelled(cancelled);
        verifyFile(validateInstallPath(install,file.path),file);
    }
    const auto manifest=contained(install,install/L"betterphoenix-update.json");
    const auto guide=contained(install,install/L"README-PORTABLE.txt");
    if (read(contained(install,install/L"portable.flag"),128)!="BetterPhoenix portable workspace mode v1\n")
        return;
    const auto old=read(manifest,16384);
    const auto previous=jsonCall([&] {
        auto release=string(object(old),L"version");
        if (compareVersions(release,docs.manifest.version)>=0 || !generatedManifest(old,release))
            return std::string{};
        return release;
    });
    if (previous.empty()) return;
    checkCancelled(cancelled);
    if (fs::hard_link_count(manifest)!=1 || read(manifest,16384)!=old) return;
    // A missing, locked or personally edited guide cannot invalidate a
    // successful program update or change a user's other files.
    atomicWrite(install,manifest,docs.bytes);
    const auto text=read(guide,65536);
    if (generatedGuide(text,previous) && fs::hard_link_count(guide)==1 && read(guide,65536)==text)
        atomicWrite(install,guide,std::string(portableSetup));
}
} // namespace
