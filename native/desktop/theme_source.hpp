// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "core.hpp"
#include "css_media.hpp"
#include <algorithm>
#include <fstream>
#include <functional>
#include <string_view>
#include <set>

namespace bp::theme_source {
// The immutable theme library can contain artwork-heavy sources. Keep
// the live editor and watcher on their independent, smaller budget.
inline constexpr size_t maxBytes=3*1024*1024;
inline constexpr size_t maxEditorBytes=512*1024;
// Keep access to the selected folder in memory only. Pasting a path into the
// editor or reopening quick.css cannot grant permission to open local files.
struct ImageFiles {
    fs::path root;
    std::set<std::string> names;
    std::function<std::string(const std::string&)> archiveImage;
    bool contains(const std::string& name) const { return !root.empty() && names.contains(name); }
    fs::path checked(const std::string& name) const {
        if (archiveImage || !contains(name)) throw std::runtime_error("Reopen the original theme folder to use its images.");
        auto path=root;
        const auto check=[](const fs::path& item) {
            const auto flags=GetFileAttributesW(extendedFilePath(item).c_str());
            if (flags==INVALID_FILE_ATTRIBUTES) throw std::runtime_error("Cannot find this theme image. Check the original folder.");
            if (flags&FILE_ATTRIBUTE_REPARSE_POINT) throw std::runtime_error("Copy the image into your theme folder instead of linking it.");
        };
        check(root);
        for (const auto& part:fs::path(wide(name))) {
            path/=part;
            check(path);
        }
        if (!fs::is_regular_file(path) || fs::canonical(path)!=path)
            throw std::runtime_error("Choose an image file inside the theme folder.");
        return path;
    }
};

// A rule from an earlier file can hide later imports in flattened CSS.
// Keep only imports parsed in each file's prelude, tied to the exact text.
struct ImportPlan {
    struct Span { size_t start, end, depth; };
    std::vector<Span> pending;
    std::string prefix;
    unsigned files{};

    bool matches(std::string_view source) const {
        return !pending.empty() && source.starts_with(prefix);
    }
};

// The multiline Windows editor uses CRLF. Translate byte offsets along with
// the text so UTF-8 comments and mixed line endings cannot shift a link.
inline std::string editorText(std::string_view source,ImportPlan* plan=nullptr) {
    if (source.size()>maxEditorBytes) throw std::runtime_error("Quick CSS holds 512 KiB. Use Themes to add a larger stylesheet.");
    std::string text;
    size_t pos=0;
    auto copyTo=[&](size_t end) {
        while (pos<end) {
            const auto c=source[pos++];
            if (c=='\n' && (text.empty() || text.back()!='\r')) text+='\r';
            text+=c;
        }
        return text.size();
    };
    if (plan && plan->matches(source)) {
        for (auto& span:plan->pending) {
            span.start=copyTo(span.start);
            span.end=copyTo(span.end);
        }
        plan->prefix=text;
    }
    copyTo(source.size());
    if (text.size()>maxEditorBytes) throw std::runtime_error("Quick CSS holds 512 KiB. Use Themes to add a larger stylesheet.");
    return text;
}

struct Sheet {
    ImportPlan imports;
    ImageFiles images;
    fs::path entry;
    std::string original; // Preserve the selected entry before BOM removal and import expansion.
    std::string css;
    unsigned files{}, skipped{};
};

// A dropped plugin can ship CSS too. Only prefer a theme over a plugin when
// the user explicitly chose the CSS editor or there is no plugin entry.
inline bool pluginFolder(const fs::path& folder) {
    for (const auto* name : {L"plugin.json",L"manifest.json",L"index.js",L"index.jsx",L"index.ts",L"index.tsx"}) {
        std::error_code ec;
        if (fs::is_regular_file(folder/name,ec)) return true;
    }
    return false;
}

inline fs::path entryIn(const fs::path& folder) {
    fs::path named, plain;
    unsigned themes=0, sheets=0, count=0;
    for (const auto& item : fs::directory_iterator(folder)) {
        if (++count>1024) throw std::runtime_error("Large folder. Drop the main CSS file instead.");
        const auto& path=item.path();
        if (_wcsicmp(path.extension().c_str(),L".css") || !item.is_regular_file()) continue;
        ++sheets;
        plain=path;
        const auto name=path.filename().wstring();
        if (name.size()>=10 && !_wcsicmp(name.c_str()+name.size()-10,L".theme.css")) {
            named=path;
            ++themes;
        }
    }
    if (themes==1) return named;
    if (sheets==1) return plain;
    if (!sheets) throw std::runtime_error("No CSS file in this folder. Drop the main theme file.");
    throw std::runtime_error("More than one possible theme. Drop the main CSS file.");
}

namespace detail {
inline bool space(char c) { return c==' ' || c=='\n' || c=='\r' || c=='\t' || c=='\f'; }
inline bool word(std::string_view s,std::string_view token) {
    if (s.size()<token.size()) return false;
    for (size_t i=0;i<token.size();++i) {
        const char c=s[i];
        if ((c>='A' && c<='Z' ? c+32 : c)!=token[i]) return false;
    }
    return true;
}

// Parse only the stylesheet prelude. A quoted string, a comment, a nested
// rule or a late @import never initiates a file read.
class Prelude {
    std::string_view text;
public:
    size_t pos{};
    explicit Prelude(std::string_view css): text(css) {}
    char peek() const { return pos<text.size() ? text[pos] : 0; }
    bool eat(char c) { if (peek()!=c) return false; ++pos; return true; }
    void trivia() {
        for (;;) {
            while (space(peek())) ++pos;
            if (!text.substr(pos).starts_with("/*")) return;
            const auto end=text.find("*/",pos+2);
            if (end==text.npos) throw std::runtime_error("Unclosed comment before theme rules.");
            pos=end+2;
        }
    }
    bool keyword(std::string_view token) {
        if (!word(text.substr(pos),token)) return false;
        const auto after=pos+token.size();
        if (after<text.size()) {
            const char c=text[after];
            if (!space(c) && c!='/' && c!='(' && c!='\'' && c!='"' && c!=';') return false;
        }
        pos=after;
        trivia();
        return true;
    }
    std::string quoted() {
        const auto quote=peek();
        if (quote!='\'' && quote!='"') throw std::runtime_error("Quote the path in @import or use url(...).");
        const auto begin=++pos;
        while (peek() && peek()!=quote) {
            if (peek()=='\\' || peek()=='\n' || peek()=='\r')
                throw std::runtime_error("Use forward slashes and a single line for theme paths.");
            ++pos;
        }
        if (!eat(quote)) throw std::runtime_error("Unclosed string in theme import.");
        return std::string(text.substr(begin,pos-begin-1));
    }
    css_media::Scheme condition() {
        trivia();
        if (eat(';')) return css_media::Scheme::both;
        const auto begin=pos;
        unsigned level=0;
        while (peek()) {
            trivia();
            if (!peek() || peek()=='{' || peek()=='}') break;
            if (peek()=='\'' || peek()=='"') { quoted(); continue; }
            if (eat('(')) { ++level; continue; }
            if (eat(')')) { if (!level) break; --level; continue; }
            if (!level && eat(';')) return css_media::parse(text.substr(begin,pos-begin-1));
            ++pos;
        }
        throw std::runtime_error("End @import with a semicolon.");
    }
    std::string path() {
        if (!keyword("url")) return quoted();
        if (!eat('(')) throw std::runtime_error("Expected url(...) in @import.");
        trivia();
        std::string result;
        if (peek()=='\'' || peek()=='"') result=quoted();
        else {
            const auto begin=pos;
            while (peek() && peek()!=')' && !space(peek())) ++pos;
            result=text.substr(begin,pos-begin);
        }
        trivia();
        if (!eat(')')) throw std::runtime_error("Unclosed url() in theme import.");
        return result;
    }
};

// Inspect only leading imports, in source order. Never fetch URLs found inside rules.
template<class Visit>
inline void imports(std::string_view source,Visit visit) {
    Prelude p(source);
    p.trivia();
    if (p.keyword("@charset")) {
        const auto charset=p.quoted();
        p.trivia();
        if (charset.size()!=5 || !word(charset,"utf-8") || !p.eat(';'))
            throw std::runtime_error("Save this theme as UTF-8.");
        p.trivia();
    }
    while (p.peek()=='@') {
        const auto start=p.pos;
        if (!p.keyword("@import")) break;
        const auto name=p.path();
        p.trivia();
        const auto scheme=p.condition();
        visit(start,p.pos,name,scheme);
        p.trivia();
    }
}

// Only the combined editor copy needs a new base. Keep each source file
// intact, including URL-like text inside comments and quoted CSS strings.
template<class Append, class Resolve>
inline void appendImages(std::string_view css, Append append, Resolve resolve) {
    size_t copied=0;
    for (size_t i=0;i<css.size();) {
        if (css.substr(i).starts_with("/*")) {
            const auto end=css.find("*/",i+2);
            if (end==css.npos) break;
            i=end+2;
            continue;
        }
        const char c=css[i];
        if (c=='"' || c=='\'') {
            ++i;
            while (i<css.size()) {
                const char next=css[i++];
                if (next==c) break;
                if (next=='\\' && i<css.size()) ++i;
            }
            continue;
        }
        if (c=='\\') { i+=2; continue; }
        const bool afterComment=i>=2 && css.substr(i-2,2)=="*/";
        if (!word(css.substr(i),"url(") || (i && !afterComment && !space(css[i-1]) &&
                std::string_view(":,(").find(css[i-1])==css.npos)) { ++i; continue; }
        Prelude token(css.substr(i));
        std::string name;
        try { name=token.path(); }
        catch (const std::runtime_error&) { break; }
        if (!name.empty() && name.size()<=2048 && !name.starts_with("//") &&
            name.find(':')==name.npos) {
            const auto replacement=resolve(name);
            if (replacement!=name) {
                append(css.substr(copied,i-copied));
                append("url(\""); append(replacement); append("\")");
                copied=i+token.pos;
            }
        }
        i+=token.pos;
    }
    append(css.substr(copied));
}

// Resolve from the declaring file, allowing ../ only inside the selected
// folder. No filesystem access occurs while inspecting a stylesheet.
inline std::string imagePath(std::string_view name, const fs::path& base={}) {
    if (name.empty() || name.size()>1024 || name.front()=='/' ||
        name.find_first_of("\\:*?\"<>|#%")!=name.npos ||
        std::any_of(name.begin(),name.end(),[](unsigned char c){return c<32;})) return {};
    auto relative=(base/wide(std::string(name))).lexically_normal();
    if (relative.empty() || relative.has_root_path() || *relative.begin()==L"..") return {};
    const auto ext=relative.extension().wstring();
    if (_wcsicmp(ext.c_str(),L".jpg") && _wcsicmp(ext.c_str(),L".jpeg") &&
        _wcsicmp(ext.c_str(),L".png") && _wcsicmp(ext.c_str(),L".webp")) return {};
    for (const auto& part:relative) {
        const auto& segment=part.native();
        if (segment.empty() || segment.back()==L'.' || segment.back()==L' ') return {};
    }
    const auto path=utf8(relative.generic_wstring());
    return path.size()<=1024 ? path : std::string{};
}

struct Reader {
    Sheet sheet;
    fs::path root;
    size_t bytes{};
    std::vector<fs::path> stack;
    std::function<std::string(const fs::path&,size_t)> archiveCss;

    void append(std::string_view s) {
        if (s.size()>maxBytes-sheet.css.size()) throw std::runtime_error("Combined CSS exceeds 3 MiB.");
        sheet.css.append(s);
    }

    fs::path resolve(const fs::path& from,const std::string& name) const {
        if (name.empty() || name.size()>1024 || name.front()=='/' || name.find_first_of("\\:*?\"<>|#")!=name.npos ||
            name.find_first_of("\t\r\n")!=name.npos)
            throw std::runtime_error("Use a relative .css path inside the theme folder.");
        const auto target=(from.parent_path()/wide(name)).lexically_normal();
        const auto relative=target.lexically_relative(root);
        if (relative.empty() || *relative.begin()==L".." || _wcsicmp(target.extension().c_str(),L".css"))
            throw std::runtime_error("Imports must be .css files inside the theme folder.");
        if (archiveCss) return target;
        auto path=root;
        for (const auto& part : relative) {
            const auto& segment=part.native();
            if (segment.empty() || segment.back()==L'.' || segment.back()==L' ')
                throw std::runtime_error("Invalid theme path component.");
            path/=part;
            const auto attributes=GetFileAttributesW(extendedFilePath(path).c_str());
            if (attributes==INVALID_FILE_ATTRIBUTES)
                throw std::runtime_error("Cannot find imported CSS file "+utf8(target.filename().wstring()));
            if (attributes&FILE_ATTRIBUTE_REPARSE_POINT)
                throw std::runtime_error("Linked theme imports are unsupported. Copy the CSS files into the folder.");
        }
        return target;
    }

    static std::string localCss(const fs::path& file,size_t limit) {
        const auto physical=extendedFilePath(file);
        if (!fs::is_regular_file(physical)) throw std::runtime_error("Expected a local CSS file.");
        std::ifstream input(physical,std::ios::binary|std::ios::ate);
        const auto size=input.tellg();
        if (size<0) throw std::runtime_error("Cannot read "+utf8(file.filename().wstring()));
        if (static_cast<size_t>(size)>limit) throw std::runtime_error("Keep all imported CSS within 3 MiB.");
        std::string source(static_cast<size_t>(size),'\0');
        input.seekg(0);
        if (!input.read(source.data(),static_cast<std::streamsize>(size)))
            throw std::runtime_error("Could not read the theme file.");
        return source;
    }

    void load(const fs::path& file) {
        if (stack.size()>=12 || ++sheet.files>64)
            throw std::runtime_error("Keep CSS imports within 12 levels and 64 files.");
        for (const auto& ancestor:stack)
            if (!_wcsicmp(file.c_str(),ancestor.c_str())) throw std::runtime_error("Circular CSS import at "+utf8(file.filename().wstring()));
        stack.push_back(file);
        if (file.native().size()>32760) throw std::runtime_error("Theme file path is too long.");
        auto source=archiveCss ? archiveCss(file,maxBytes-bytes) : localCss(file,maxBytes-bytes);
        bytes+=source.size();
        if (stack.size()==1) sheet.original=source;
        if (source.find('\0')!=source.npos)
            throw std::runtime_error("Expected UTF-8 CSS without null characters.");
        if (source.starts_with("\xef\xbb\xbf")) source.erase(0,3);
        (void)wide(source);
        size_t copied=0;
        imports(source,[&](size_t start,size_t end,const std::string& name,css_media::Scheme scheme) {
            // Leave unsupported conditions and remote URLs intact. The
            // compiler reports them as skipped and never accesses a network.
            const bool remote=name.starts_with("//") || word(name,"https:") || word(name,"http:") || word(name,"data:");
            append(std::string_view(source).substr(copied,start-copied));
            copied=end;
            if (scheme==css_media::Scheme::unsupported || remote) {
                const auto offset=sheet.css.size();
                append(std::string_view(source).substr(start,end-start));
                sheet.imports.pending.push_back({offset,sheet.css.size(),stack.size()});
                ++sheet.skipped;
            } else {
                const auto child=resolve(file,name);
                const auto relative=utf8(child.lexically_relative(root).generic_wstring());
                append("/* Begin "+relative+" */\n");
                append(css_media::open(scheme));
                load(child);
                append(css_media::close(scheme));
                append("\n/* End "+relative+" */\n");
            }
        });
        const auto base=file.parent_path().lexically_relative(root);
        appendImages(std::string_view(source).substr(copied),[&](std::string_view part){append(part);},
            [&](const std::string& name) {
                auto path=imagePath(name,base);
                if (path.empty()) return name;
                if (sheet.images.names.size()>=512 && !sheet.images.names.contains(path))
                    throw std::runtime_error("Keep local themes within 512 image references.");
                sheet.images.names.insert(path);
                return !archiveCss && file==sheet.entry ? name : path;
            });
        stack.pop_back();
    }

    Sheet finish() {
        load(sheet.entry);
        auto& plan=sheet.imports;
        plan.files=sheet.files;
        if (!plan.pending.empty()) plan.prefix=sheet.css.substr(0,plan.pending.back().end);
        return std::move(sheet);
    }
};
} // namespace detail

inline Sheet read(const fs::path& path) {
    const auto selected=fs::absolute(path).lexically_normal();
    if (selected.native().starts_with(L"\\\\") || GetDriveTypeW(selected.root_path().c_str())==DRIVE_REMOTE)
        throw std::runtime_error("Choose a local theme file or folder.");
    const auto entry=fs::is_directory(selected) ? entryIn(selected) : selected;
    if (_wcsicmp(entry.extension().c_str(),L".css"))
        throw std::runtime_error("Choose a .css or .theme.css file.");
    detail::Reader reader;
    const auto flags=GetFileAttributesW(extendedFilePath(entry).c_str());
    if (flags==INVALID_FILE_ATTRIBUTES || (flags&FILE_ATTRIBUTE_REPARSE_POINT))
        throw std::runtime_error("Choose a local CSS file that exists and is not a link.");
    reader.sheet.entry=fs::canonical(entry);
    reader.root=reader.sheet.entry.parent_path();
    reader.sheet.images.root=reader.root;
    return reader.finish();
}
} // namespace bp::theme_source
