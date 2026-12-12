// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "core.hpp"
#include "css_media.hpp"
#include <algorithm>
#include <fstream>
#include <string_view>

namespace bp::theme_source {
inline constexpr size_t maxBytes=512*1024;
struct Sheet {
    fs::path entry;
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

struct Reader {
    Sheet sheet;
    fs::path root;
    size_t bytes{};
    std::vector<fs::path> stack;

    void append(std::string_view s) {
        if (s.size()>maxBytes-sheet.css.size()) throw std::runtime_error("Combined CSS exceeds 512 KiB.");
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

    void load(const fs::path& file) {
        if (stack.size()>=12 || ++sheet.files>64)
            throw std::runtime_error("Keep CSS imports within 12 levels and 64 files.");
        for (const auto& ancestor:stack)
            if (!_wcsicmp(file.c_str(),ancestor.c_str())) throw std::runtime_error("Circular CSS import at "+utf8(file.filename().wstring()));
        stack.push_back(file);
        if (file.native().size()>32760) throw std::runtime_error("Theme file path is too long.");
        const auto physical=extendedFilePath(file);
        if (!fs::is_regular_file(physical)) throw std::runtime_error("Expected a local CSS file.");
        std::ifstream input(physical,std::ios::binary|std::ios::ate);
        const auto size=input.tellg();
        if (size<0) throw std::runtime_error("Cannot read "+utf8(file.filename().wstring()));
        if (static_cast<size_t>(size)>maxBytes-bytes) throw std::runtime_error("Keep all imported CSS within 512 KiB.");
        bytes+=static_cast<size_t>(size);
        std::string source(static_cast<size_t>(size),'\0');
        input.seekg(0);
        if (!input.read(source.data(),static_cast<std::streamsize>(size)) || source.find('\0')!=source.npos)
            throw std::runtime_error("Expected UTF-8 CSS without null characters.");
        if (source.starts_with("\xef\xbb\xbf")) source.erase(0,3);
        (void)wide(source);
        size_t copied=0;
        imports(source,[&](size_t start,size_t end,const std::string& name,css_media::Scheme scheme) {
            // Leave unsupported conditions and remote URLs intact. The
            // compiler reports them as skipped and never accesses a network.
            const bool remote=name.starts_with("//") || word(name,"https:") || word(name,"http:") || word(name,"data:");
            if (scheme==css_media::Scheme::unsupported || remote) {
                ++sheet.skipped;
            } else {
                const auto child=resolve(file,name);
                const auto relative=utf8(child.lexically_relative(root).generic_wstring());
                append(std::string_view(source).substr(copied,start-copied));
                append("/* Begin "+relative+" */\n");
                append(css_media::open(scheme));
                load(child);
                append(css_media::close(scheme));
                append("\n/* End "+relative+" */\n");
                copied=end;
            }
        });
        append(std::string_view(source).substr(copied));
        stack.pop_back();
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
    reader.load(reader.sheet.entry);
    return std::move(reader.sheet);
}
} // namespace bp::theme_source
