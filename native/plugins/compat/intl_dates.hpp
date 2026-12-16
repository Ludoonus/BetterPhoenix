// SPDX-License-Identifier: Apache-2.0
#pragma once

// Modern Windows ships ICU. Resolve only the public date-formatting API on
// the first style or relative date request. Unrelated workers do not load it.
struct DateFormats {
    HMODULE module=LoadLibraryExW(L"icu.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    template<class T> T resolve(const char* symbol) const {
        return module ? reinterpret_cast<T>(GetProcAddress(module,symbol)) : nullptr;
    }
    decltype(&udatpg_open) patternOpen=resolve<decltype(patternOpen)>("udatpg_open");
    decltype(&udatpg_getBestPattern) patternBest=resolve<decltype(patternBest)>("udatpg_getBestPattern");
    decltype(&udatpg_close) patternClose=resolve<decltype(patternClose)>("udatpg_close");
    decltype(&udat_open) dateOpen=resolve<decltype(dateOpen)>("udat_open");
    decltype(&udat_format) dateFormat=resolve<decltype(dateFormat)>("udat_format");
    decltype(&udat_close) dateClose=resolve<decltype(dateClose)>("udat_close");
    decltype(&ureldatefmt_open) relativeOpen=resolve<decltype(relativeOpen)>("ureldatefmt_open");
    decltype(&ureldatefmt_formatNumeric) numeric=resolve<decltype(numeric)>("ureldatefmt_formatNumeric");
    decltype(&ureldatefmt_format) relative=resolve<decltype(relative)>("ureldatefmt_format");
    decltype(&ureldatefmt_close) relativeClose=resolve<decltype(relativeClose)>("ureldatefmt_close");
    ~DateFormats() { if (module) FreeLibrary(module); }
};

static JSValue formatDateFields(JSContext* ctx,bool patternOnly,const std::string& locale,
                                int argc,JSValueConst* argv) {
    static const DateFormats api;
    UErrorCode error=U_ZERO_ERROR;
    UChar result[256]{};
    constexpr int32_t capacity=static_cast<int32_t>(std::size(result));
    int32_t count{};
    if (patternOnly) {
        std::string requested;
        if (argc!=3 || !readString(ctx,argv[2],requested)) return JS_EXCEPTION;
        if (!api.patternOpen || !api.patternBest || !api.patternClose || requested.empty() ||
            requested.size()>48 || requested.find_first_not_of("GyMEdjHhKkmsSzvO")!=requested.npos)
            return JS_UNDEFINED;
        auto* generator=api.patternOpen(locale.c_str(),&error);
        if (!generator) return JS_UNDEFINED;
        UChar fields[48]{};
        std::copy(requested.begin(),requested.end(),fields);
        count=api.patternBest(generator,fields,static_cast<int32_t>(requested.size()),result,capacity,&error);
        api.patternClose(generator);
    } else {
        double value{};
        std::string input;
        if (argc!=5 || JS_ToFloat64(ctx,&value,argv[2]) || !readString(ctx,argv[3],input)) return JS_EXCEPTION;
        if (!api.dateOpen || !api.dateClose || !api.dateFormat || !std::isfinite(value) || input.size()>1024)
            return JS_UNDEFINED;
        const auto pattern=narrowToWide(input);
        if (pattern.empty() || pattern.size()>=256) return JS_UNDEFINED;
        UChar fields[256]{};
        std::copy(pattern.begin(),pattern.end(),fields);
        constexpr UChar utc[]={'U','T','C',0};
        auto* format=api.dateOpen(UDAT_PATTERN,UDAT_PATTERN,locale.c_str(),
            JS_ToBool(ctx,argv[4]) ? utc : nullptr,-1,fields,static_cast<int32_t>(pattern.size()),&error);
        if (!format) return JS_UNDEFINED;
        count=api.dateFormat(format,value,result,capacity,nullptr,&error);
        api.dateClose(format);
    }
    if (U_FAILURE(error) || count<1 || count>=capacity) return JS_UNDEFINED;
    const std::wstring text(result,result+count);
    return JS_NewString(ctx,wideToNarrow(text).c_str());
}

static JSValue formatDateStyle(JSContext* ctx,bool relative,const std::string& locale,
                               int argc,JSValueConst* argv) {
    int date{},time{};
    double value{};
    if (argc!=6 || JS_ToFloat64(ctx,&value,argv[2]) ||
        JS_ToInt32(ctx,&date,argv[3]) || JS_ToInt32(ctx,&time,argv[4])) return JS_EXCEPTION;
    if (!std::isfinite(value)) return JS_ThrowRangeError(ctx,"Invalid time");
    static const DateFormats api;
    UErrorCode error=U_ZERO_ERROR;
    UChar output[256]{};
    constexpr auto size=static_cast<int32_t>(std::size(output));
    int32_t length=0;
    if (relative) {
        if (!api.relativeOpen || !api.relativeClose || !api.numeric || !api.relative ||
            date<UDAT_REL_UNIT_YEAR || date>UDAT_REL_UNIT_SECOND || time<UDAT_STYLE_LONG || time>UDAT_STYLE_NARROW)
            return JS_UNDEFINED;
        auto* format=api.relativeOpen(locale.c_str(),nullptr,static_cast<UDateRelativeDateTimeFormatterStyle>(time),
                                      UDISPCTX_CAPITALIZATION_NONE,&error);
        if (!format) return JS_UNDEFINED;
        const auto render=JS_ToBool(ctx,argv[5]) ? api.relative : api.numeric;
        length=render(format,value,static_cast<URelativeDateTimeUnit>(date),output,size,&error);
        api.relativeClose(format);
    } else {
        if (!api.dateOpen || !api.dateClose || !api.dateFormat ||
            date<UDAT_NONE || date>UDAT_SHORT || time<UDAT_NONE || time>UDAT_SHORT ||
            (date==UDAT_NONE && time==UDAT_NONE)) return JS_UNDEFINED;
        constexpr UChar utc[]={'U','T','C',0};
        auto* format=api.dateOpen(static_cast<UDateFormatStyle>(time),static_cast<UDateFormatStyle>(date),
            locale.c_str(),JS_ToBool(ctx,argv[5]) ? utc : nullptr,-1,nullptr,0,&error);
        if (!format) return JS_UNDEFINED;
        length=api.dateFormat(format,value,output,size,nullptr,&error);
        api.dateClose(format);
    }
    if (U_FAILURE(error) || length<1 || length>=size) return JS_UNDEFINED;
    const std::wstring result(output,output+length);
    return JS_NewString(ctx,wideToNarrow(result).c_str());
}
