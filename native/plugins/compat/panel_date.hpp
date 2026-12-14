// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <commctrl.h>
#include <cwchar>
#include <optional>
#include <string>
#include <string_view>

namespace bp::compat::panel {
// A native date field carries wall-clock components. Preserve them as local
// text throughout the edit. The plugin decides how to interpret a time zone.
struct DateField {
    enum Kind { none, date, time, local };
    Kind kind{none};
    bool seconds{},required{};

    static bool parse(Kind type,std::wstring_view input,SYSTEMTIME& result) {
        SYSTEMTIME t{1970,1,0,1,0,0,0,0};
        const auto digits=[&](WORD& into,size_t length=2) {
            if (input.size()<length) return false;
            unsigned n=0;
            for (size_t i=0;i<length;++i) {
                if (input[i]<L'0' || input[i]>L'9') return false;
                n=n*10+static_cast<unsigned>(input[i]-L'0');
            }
            into=static_cast<WORD>(n);
            input.remove_prefix(length);
            return true;
        };
        const auto take=[&](wchar_t separator) {
            if (!input.starts_with(separator)) return false;
            input.remove_prefix(1);
            return true;
        };
        if (type<date || type>local) return false;
        if (type!=time && (!digits(t.wYear,4) || t.wYear<1601 || !take(L'-') ||
            !digits(t.wMonth) || !take(L'-') || !digits(t.wDay))) return false;
        if (type==local && !take(L'T')) return false;
        if (type!=date && (!digits(t.wHour) || !take(L':') || !digits(t.wMinute) ||
            (!input.empty() && (!take(L':') || !digits(t.wSecond))))) return false;
        FILETIME verified{};
        if (!input.empty() || !SystemTimeToFileTime(&t,&verified)) return false;
        result=t;
        return true;
    }

    bool configure(HWND picker,std::wstring_view value) const {
        const wchar_t* format=kind==date ? L"yyyy'-'MM'-'dd" : kind==time ?
            (seconds ? L"HH':'mm':'ss" : L"HH':'mm") :
            (seconds ? L"yyyy'-'MM'-'dd HH':'mm':'ss" : L"yyyy'-'MM'-'dd HH':'mm");
        if (!SendMessageW(picker,DTM_SETFORMATW,0,reinterpret_cast<LPARAM>(format))) return false;
        SYSTEMTIME initial{};
        if (!value.empty()) {
            if (!parse(kind,value,initial)) return false;
        } else if (!required) {
            return !!SendMessageW(picker,DTM_SETSYSTEMTIME,GDT_NONE,0);
        } else GetLocalTime(&initial);
        return !!SendMessageW(picker,DTM_SETSYSTEMTIME,GDT_VALID,reinterpret_cast<LPARAM>(&initial));
    }

    std::optional<std::wstring> read(HWND picker) const {
        SYSTEMTIME t{};
        const auto state=SendMessageW(picker,DTM_GETSYSTEMTIME,0,reinterpret_cast<LPARAM>(&t));
        if (state==GDT_NONE && !required) return std::wstring{};
        if (state!=GDT_VALID || t.wYear<1601 || t.wYear>9999) return std::nullopt;
        std::wstring out;
        wchar_t part[16]{};
        if (kind!=time) {
            swprintf_s(part,L"%04d-%02d-%02d",t.wYear,t.wMonth,t.wDay);
            out+=part;
        }
        if (kind==local) out+=L'T';
        if (kind!=date) {
            swprintf_s(part,L"%02d:%02d",t.wHour,t.wMinute);
            out+=part;
            if (seconds && t.wSecond) {
                swprintf_s(part,L":%02d",t.wSecond);
                out+=part;
            }
        }
        return out;
    }
};
} // namespace bp::compat::panel
