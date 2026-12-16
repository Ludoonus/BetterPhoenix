// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "theme_source.hpp"
#include <functional>
#include <map>
#include <optional>
#include <set>

namespace bp::linked_css {
using theme_source::maxBytes;
using theme_source::detail::word;
enum class Resource { css, image, repository, jsonData, plugin };
struct Link {
    std::string host, path;
    Resource resource=Resource::css;
    std::string url() const { return "https://"+host+path; }
};

// Keep the authority displayed for consent identical to the DNS name handed
// to WinHTTP. Only unambiguous HTTPS paths on the default port qualify.
inline std::optional<Link> link(std::string_view name,const Link* parent=nullptr,Resource resource=Resource::css) {
    // A stylesheet must never select an add-on, public data file or repository.
    if ((resource!=Resource::css && resource!=Resource::image) || name.empty() || name.size()>2048) return {};
    std::string host, path;
    if (word(name,"https://")) {
        name.remove_prefix(8);
        const auto slash=name.find('/');
        if (slash==name.npos || slash>253) return {};
        host=name.substr(0,slash);
        name.remove_prefix(slash);
        for (char& c:host) if (c>='A' && c<='Z') c+=32;
        if (host.find('.')==host.npos || host.ends_with('.') || host.ends_with(".localhost") ||
            host.ends_with(".local") || host.ends_with(".internal")) return {};
        std::string_view labels=host;
        for (;;) {
            const auto dot=labels.find('.');
            const auto part=labels.substr(0,dot);
            if (part.empty() || part.size()>63 || part.front()=='-' || part.back()=='-' ||
                part.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")!=part.npos) return {};
            if (dot==labels.npos) {
                if (part.size()<2 || part.front()<'a' || part.front()>'z') return {};
                break;
            }
            labels.remove_prefix(dot+1);
        }
    } else {
        if (!parent || name.starts_with("//")) return {};
        host=parent->host;
        if (!name.starts_with('/')) path=parent->path.substr(0,parent->path.rfind('/')+1);
    }
    // The authority is already checked. Theme filenames often contain
    // spaces, a plus sign or a package revision. Permit one spelling of
    // an escaped space without decoding arbitrary URL separators.
    for (size_t i=0;i<name.size();++i) {
        const char c=name[i];
        if (c==' ') path+="%20";
        else if (c=='%' && name.substr(i,3)=="%20") { path+="%20"; i+=2; }
        else if ((c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9') ||
                 std::string_view("/_.-~+@&").find(c)!=name.npos) path+=c;
        else return {};
    }
    if (path.size()>2048 || path.ends_with('/')) return {};
    const auto suffix=[&](std::string_view ext) {
        return path.size()>ext.size() && word(std::string_view(path).substr(path.size()-ext.size()),ext);
    };
    if (resource==Resource::css ? !suffix(".css") :
        !(suffix(".jpg") || suffix(".jpeg") || suffix(".png") || suffix(".webp"))) return {};
    std::string normalized;
    for (size_t pos=1;pos<path.size();) {
        const auto stop=path.find('/',pos);
        const auto part=path.substr(pos,stop-pos);
        if (part.empty()) return {};
        if (part=="..") {
            if (normalized.empty()) return {};
            normalized.resize(normalized.rfind('/'));
        } else if (part!=".") normalized+="/"+part;
        if (stop==path.npos) break;
        pos=stop+1;
    }
    return Link{host,normalized,resource};
}

// Accept a single complete CSS image token. Do not scan arbitrary declarations,
// comments, gradients or multiple layers for URLs.
inline std::string wallpaperToken(std::string_view value) {
    theme_source::detail::Prelude token(value);
    token.trivia();
    if (!word(value.substr(token.pos),"url(")) return {};
    const auto name=token.path();
    token.trivia();
    if (token.peek()) return {};
    return name;
}

using Hosts=std::set<std::string>;
inline std::string stylesheet(std::string source) {
    if (source.size()>maxBytes || source.find('\0')!=source.npos)
        throw std::runtime_error("Use up to 3 MiB of UTF-8 CSS.");
    const auto first=source.find_first_not_of(" \t\r\n");
    if (first!=source.npos) {
        const auto text=std::string_view(source).substr(first,source.find_last_not_of(" \t\r\n")-first+1);
        if (const auto direct=link(text)) return "@import url(\""+direct->url()+"\");";
    }
    return source;
}

// Approval and expansion must see the same imports. For pasted or edited
// sources only the current document's leading imports are eligible.
template<class Visit>
inline void eachImport(const std::string& source,const theme_source::ImportPlan* plan,Visit visit) {
    if (!plan || !plan->matches(source)) {
        theme_source::detail::imports(source,[&](size_t start,size_t end,const std::string& name,css_media::Scheme scheme) {
            visit(start,end,name,scheme,0);
        });
        return;
    }
    for (const auto& span:plan->pending) {
        const auto token=std::string_view(source).substr(span.start,span.end-span.start);
        theme_source::detail::imports(token,[&](size_t,size_t,const std::string& name,css_media::Scheme scheme) {
            visit(span.start,span.end,name,scheme,span.depth);
        });
    }
}

struct RepositorySheet {
    Link target;
    size_t bytes;
    std::wstring sha256;
};
using Repository=std::map<std::string,RepositorySheet>;

// Plan and download using the very same destination. These copies belong
// to a reviewed theme revision. They never change image or plugin URLs.
inline std::optional<Link> importLink(std::string_view name,const Link* parent,const Repository& copies) {
    auto target=link(name,parent);
    if (target && !copies.empty()) {
        const auto match=copies.find(target->url());
        if (match!=copies.end()) return match->second.target;
    }
    return target;
}

inline Hosts origins(const std::string& source,const theme_source::ImportPlan& plan={},const Repository& copies={}) {
    Hosts hosts;
    eachImport(source,&plan,[&](size_t,size_t,const std::string& name,css_media::Scheme scheme,size_t) {
        if (scheme!=css_media::Scheme::unsupported) if (const auto target=importLink(name,nullptr,copies)) hosts.insert(target->host);
        if (hosts.size()>8) throw std::runtime_error("Load styles from up to eight sites at once.");
    });
    return hosts;
}

// A review can recover from a missing public stylesheet. Cancellation,
// transport, policy and size failures always abort the transaction.
struct MissingSheet : std::runtime_error { using std::runtime_error::runtime_error; };
using Missing=std::set<std::string>;
using Fetch=std::function<std::string(const Link&,size_t)>;
struct Snapshot {
    std::string css;
    unsigned loaded{}, skipped{};
    Hosts unapproved;
};

inline Snapshot expand(const std::string& source,const Hosts& approved,const Fetch& fetch,
                       const theme_source::ImportPlan& plan={},Missing* missing=nullptr,
                       const Repository& copies={}) {
    if (source.size()>maxBytes || approved.empty() || approved.size()>8)
        throw std::runtime_error("Choose up to eight sites and 3 MiB of CSS.");
    Snapshot result;
    std::map<std::string,std::string> cache;
    std::set<std::string> active;
    const auto localFiles=plan.matches(source) ? plan.files : 0;
    size_t received=source.size(),attempts=0;
    auto append=[&](std::string_view part) {
        if (part.size()>maxBytes-result.css.size()) throw std::runtime_error("Combined CSS exceeds 3 MiB.");
        result.css+=part;
    };
    const auto visit=[&](auto&& self,const std::string& text,const Link* parent,size_t depth)->void {
        size_t copied=0;
        eachImport(text,parent ? nullptr : &plan,[&](size_t start,size_t end,const std::string& name,css_media::Scheme scheme,size_t localDepth) {
            const auto target=importLink(name,parent,copies);
            if (scheme==css_media::Scheme::unsupported || !target || !approved.contains(target->host)) {
                // Keep one beyond the limit so a reviewer can reject the set.
                if (scheme!=css_media::Scheme::unsupported && target && result.unapproved.size()<9)
                    result.unapproved.insert(target->host);
                ++result.skipped;
                // A downloaded relative import must never turn into a local
                // file request if the snapshot is later opened from disk.
                if (parent) {
                    append(std::string_view(text).substr(copied,start-copied));
                    append("/* Skipped import");
                    if (target) { append(" from https://"); append(target->host); }
                    append(" */\n");
                    copied=end;
                }
                return;
            }
            if (depth+localDepth>=12 || localFiles + ++attempts>64)
                throw std::runtime_error("Keep linked CSS within 12 levels and 64 imports.");
            const auto url=target->url();
            if (!active.insert(url).second) throw std::runtime_error("Circular stylesheet import on "+target->host+".");
            auto [it,inserted]=cache.try_emplace(url);
            if (inserted && !(missing && missing->contains(url))) {
                auto& data=it->second;
                try { data=fetch(*target,maxBytes-received); }
                catch (const MissingSheet&) {
                    if (!missing) throw;
                    missing->insert(url);
                }
                if (data.size()>maxBytes-received || data.find('\0')!=data.npos)
                    throw std::runtime_error("Use up to 3 MiB of UTF-8 CSS.");
                received+=data.size();
                if (data.starts_with("\xef\xbb\xbf")) data.erase(0,3);
                (void)wide(data);
            }
            append(std::string_view(text).substr(copied,start-copied));
            if (missing && missing->contains(url)) {
                // Discard the import token, including relative paths. A
                // cached theme must never retry it as a local path.
                ++result.skipped;
                append("/* Missing stylesheet from https://"); append(target->host); append(" */\n");
                active.erase(url);
                copied=end;
                return;
            }
            ++result.loaded;
            append("/* Begin "); append(url); append(" */\n");
            append(css_media::open(scheme));
            self(self,it->second,&*target,depth+localDepth+1);
            append(css_media::close(scheme));
            append("\n/* End "); append(url); append(" */\n");
            active.erase(url);
            copied=end;
        });
        const auto tail=std::string_view(text).substr(copied);
        if (!parent) append(tail);
        else theme_source::detail::appendImages(tail,append,[&](const std::string& name) {
            if (const auto image=link(name,parent,Resource::image)) return image->url();
            // A remote URL must never resolve against a local theme folder.
            if (!theme_source::detail::imagePath(name).empty()) { ++result.skipped; return std::string{}; }
            return name;
        });
    };
    visit(visit,source,nullptr,0);
    if (!result.loaded && missing && !missing->empty()) throw MissingSheet("Could not find any of the requested stylesheets.");
    if (!result.loaded) throw std::runtime_error("No approved CSS links found.");
    return result;
}
} // namespace bp::linked_css
