// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "theme_source.hpp"
#include "linked_css.hpp"
#include "../asset_digest.hpp"
#include <algorithm>
#include <optional>

namespace bp::theme_library {
inline constexpr size_t maxThemes=32;
inline constexpr size_t maxSavedBytes=8*1024*1024;
inline constexpr size_t maxEnabledBytes=4*1024*1024;

// Copies of a Theme share the source bytes. A download or replacement gets a
// separate immutable source, so a failed preview never changes the last save.
struct Source {
    std::wstring fileName;
    std::string original, url;
    std::optional<std::string> flattened, snapshot;
    theme_source::ImportPlan imports;
    theme_source::ImageFiles images; // Only the folder/ZIP selected this session.

    const std::string& local() const { return flattened ? *flattened : original; }
    const std::string& css() const { return snapshot ? *snapshot : local(); }

    std::string request() const { return url.empty() ? local() : linked_css::stylesheet(url); }

    std::wstring field(std::string_view key) const {
        auto header=std::string_view(original).substr(0,8192);
        if (header.starts_with("\xef\xbb\xbf")) header.remove_prefix(3);
        const auto start=header.find_first_not_of(" \r\n\t");
        if (start==header.npos || !header.substr(start).starts_with("/*")) return {};
        const auto end=header.find("*/",start+2);
        if (end==header.npos) return {};
        header=header.substr(start+2,end-start-2);
        while (!header.empty()) {
            const auto next=header.find_first_of("\r\n");
            auto line=header.substr(0,next);
            const auto at=line.find_first_not_of(" \t*");
            if (at!=line.npos && line.substr(at).starts_with(key) && at+key.size()<line.size() &&
                (line[at+key.size()]==' ' || line[at+key.size()]=='\t')) {
                const auto first=line.find_first_not_of(" \t",at+key.size());
                if (first==line.npos) return {};
                const auto value=line.substr(first,line.find_last_not_of(" \t")-first+1);
                if (value.size()>512) return {};
                auto text=wide(std::string(value));
                for (auto& c:text) if (c<32 || (c>=0x202a && c<=0x202e) || (c>=0x2066 && c<=0x2069)) c=L' ';
                return text;
            }
            if (next==header.npos) break;
            header.remove_prefix(next+1);
        }
        return {};
    }
    std::wstring title() const {
        auto name=field("@name");
        return name.empty() ? fileName : name;
    }
};

inline std::shared_ptr<const Source> imported(theme_source::Sheet sheet) {
    auto source=std::make_shared<Source>();
    source->fileName=sheet.entry.filename().wstring();
    source->original=std::move(sheet.original);
    if (sheet.css!=source->original) source->flattened=std::move(sheet.css);
    source->imports=std::move(sheet.imports);
    source->images=std::move(sheet.images);
    return source;
}

inline std::shared_ptr<const Source> remote(std::string_view address) {
    const auto start=address.find_first_not_of(" \r\n\t");
    if (start!=address.npos) address=address.substr(start,address.find_last_not_of(" \r\n\t")-start+1);
    const auto target=linked_css::link(address);
    if (!target) throw std::runtime_error("Paste a direct HTTPS link ending in .css.");
    auto source=std::make_shared<Source>();
    source->url=target->url();
    source->fileName=wide(target->path.substr(target->path.rfind('/')+1));
    if (source->fileName.size()>255) throw std::runtime_error("The theme filename is too long.");
    return source;
}

// Preserve the entry response before the resolver removes its BOM or
// expands relative URLs. A new snapshot is committed only after validation.
inline std::shared_ptr<const Source> refresh(const Source& old,const linked_css::Hosts& approved,
                                             const linked_css::Fetch& fetch,linked_css::Hosts* pending=nullptr,
                                             linked_css::Missing* missing=nullptr,
                                             const linked_css::Repository& copies={}) {
    auto updated=std::make_shared<Source>(old);
    auto result=linked_css::expand(old.request(),approved,[&](const linked_css::Link& link,size_t limit) {
        auto bytes=fetch(link,limit);
        if (!old.url.empty() && link.url()==old.url) updated->original=bytes;
        return bytes;
    },old.imports,missing,copies);
    if (pending) *pending=std::move(result.unapproved);
    updated->snapshot=std::move(result.css);
    return updated;
}

// Only a confirmed set of origins reaches the fetch callback. Replaying the
// resolver after a second prompt reuses the same response bytes for all CSS
// already reviewed. No network access is needed for an ordinary restart.
struct Review {
    explicit Review(std::shared_ptr<const Source> entry,linked_css::Repository repository={}):
        source(std::move(entry)),copies(std::move(repository)) {
        pending=linked_css::origins(source->request(),source->imports,copies);
    }

    std::shared_ptr<const Source> source;
    linked_css::Repository copies;
    linked_css::Hosts pending;
    linked_css::Hosts approved;
    linked_css::Missing missing;
    std::map<std::string,std::string> responses;

    std::shared_ptr<const Source> load(const linked_css::Hosts& confirmed,const linked_css::Fetch& network) {
        if (confirmed.empty() || pending!=confirmed || approved.size()+pending.size()>8)
            throw std::runtime_error("Review each linked site before loading styles.");
        approved.insert(confirmed.begin(),confirmed.end());
        pending.clear();
        auto result=refresh(*source,approved,[&](const linked_css::Link& link,size_t limit) {
            const auto url=link.url();
            if (const auto cached=responses.find(url);cached!=responses.end()) return cached->second;
            // Aliases share a cache by final URL. Check before insertion,
            // including when a nested rule uses that URL directly.
            const auto pin=std::find_if(copies.begin(),copies.end(),[&](const auto& item){
                return item.second.target.url()==url;
            });
            std::string bytes;
            try { bytes=network(link,limit); }
            catch (const linked_css::MissingSheet&) {
                if (pin==copies.end()) throw;
                throw std::runtime_error("The GitHub copy is unavailable. Your existing theme is unchanged.");
            }
            if (bytes.size()>limit) throw std::runtime_error("Keep theme styles within 3 MiB.");
            if (pin!=copies.end() && (bytes.size()!=pin->second.bytes || bytes.empty() ||
                assetDigest({reinterpret_cast<const BYTE*>(bytes.data()),bytes.size()})!=pin->second.sha256))
                throw std::runtime_error("The GitHub copy did not match this theme revision. Your existing theme is unchanged.");
            responses.emplace(url,bytes);
            return bytes;
        },&pending,&missing,copies);
        if (approved.size()+pending.size()>8)
            throw std::runtime_error("A theme can load stylesheets from up to eight sites.");
        return result;
    }
};

inline void validate(const std::vector<ThemeLayer>& layers) {
    if (layers.size()>maxThemes) throw std::runtime_error("Keep up to 32 themes in this profile.");
    size_t total=0,enabled=0;
    const auto add=[&](const std::string& value) {
        if (value.size()>theme_source::maxBytes || value.find('\0')!=value.npos)
            throw std::runtime_error("Each stylesheet must be UTF-8 CSS up to 3 MiB.");
        total+=value.size();
        if (total>maxSavedBytes) throw std::runtime_error("Keep your theme library within 8 MiB.");
    };
    for (const auto& layer:layers) {
        if (!layer.source) throw std::runtime_error("Missing theme source.");
        const auto& item=*layer.source;
        if (item.fileName.empty() || item.fileName.size()>255 ||
            item.fileName.find_first_of(L"/\\:")!=item.fileName.npos ||
            std::any_of(item.fileName.begin(),item.fileName.end(),[](wchar_t c){return c<32;}))
            throw std::runtime_error("Invalid theme filename.");
        if (!item.url.empty() && (!item.snapshot || item.flattened || !item.imports.pending.empty() ||
            remote(item.url)->url!=item.url)) throw std::runtime_error("Invalid saved theme link.");
        const auto& plan=item.imports;
        if (plan.pending.size()>256 || (!plan.pending.empty() &&
            (!plan.matches(item.local()) || !plan.files || plan.files>64)))
            throw std::runtime_error("Invalid theme import list.");
        size_t end=0;
        for (const auto& span:plan.pending) {
            if (span.start<end || span.start>=span.end || span.end>plan.prefix.size() ||
                !span.depth || span.depth>12)
                throw std::runtime_error("Invalid saved theme import range.");
            end=span.end;
        }
        add(item.original);
        if (item.flattened) add(*item.flattened);
        if (item.snapshot) add(*item.snapshot);
        if (layer.enabled) enabled+=item.css().size();
        if (enabled>maxEnabledBytes) throw std::runtime_error("Disable a theme to keep active CSS within 4 MiB.");
    }
}
} // namespace bp::theme_library
