// SPDX-License-Identifier: Apache-2.0
#pragma once

// Resolve the public Windows ICU functions when a plugin first needs them.
// All formatters in a worker share one reference to the system library.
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
    decltype(&ucal_openTimeZoneIDEnumeration) zoneList=resolve<decltype(zoneList)>("ucal_openTimeZoneIDEnumeration");
    decltype(&ucal_getDefaultTimeZone) zoneDefault=resolve<decltype(zoneDefault)>("ucal_getDefaultTimeZone");
    decltype(&ucal_getCanonicalTimeZoneID) zoneName=resolve<decltype(zoneName)>("ucal_getCanonicalTimeZoneID");
    decltype(&uenum_unext) enumNext=resolve<decltype(enumNext)>("uenum_unext");
    decltype(&uenum_close) enumClose=resolve<decltype(enumClose)>("uenum_close");
    decltype(&uloc_getDisplayLanguage) language=resolve<decltype(language)>("uloc_getDisplayLanguage");
    decltype(&uloc_getDisplayName) languageName=resolve<decltype(languageName)>("uloc_getDisplayName");
    decltype(&uloc_getDisplayCountry) regionName=resolve<decltype(regionName)>("uloc_getDisplayCountry");
    decltype(&uloc_getDisplayScript) scriptName=resolve<decltype(scriptName)>("uloc_getDisplayScript");
    decltype(&uplrules_openForType) pluralOpen=resolve<decltype(pluralOpen)>("uplrules_openForType");
    decltype(&uplrules_close) pluralClose=resolve<decltype(pluralClose)>("uplrules_close");
    decltype(&uplrules_getKeywords) pluralKeywords=resolve<decltype(pluralKeywords)>("uplrules_getKeywords");
    decltype(&uplrules_select) pluralSelect=resolve<decltype(pluralSelect)>("uplrules_select");
    decltype(&uplrules_selectFormatted) pluralFormatted=resolve<decltype(pluralFormatted)>("uplrules_selectFormatted");
    decltype(&unumf_openForSkeletonAndLocale) numberOpen=resolve<decltype(numberOpen)>("unumf_openForSkeletonAndLocale");
    decltype(&unumf_close) numberClose=resolve<decltype(numberClose)>("unumf_close");
    decltype(&unumf_openResult) resultOpen=resolve<decltype(resultOpen)>("unumf_openResult");
    decltype(&unumf_closeResult) resultClose=resolve<decltype(resultClose)>("unumf_closeResult");
    decltype(&unumf_formatDouble) numberDouble=resolve<decltype(numberDouble)>("unumf_formatDouble");
    decltype(&udat_formatForFields) partsFormat=resolve<decltype(partsFormat)>("udat_formatForFields");
    decltype(&ufieldpositer_open) partsOpen=resolve<decltype(partsOpen)>("ufieldpositer_open");
    decltype(&ufieldpositer_next) partsNext=resolve<decltype(partsNext)>("ufieldpositer_next");
    decltype(&ufieldpositer_close) partsClose=resolve<decltype(partsClose)>("ufieldpositer_close");
    ~DateFormats() { if (module) FreeLibrary(module); }
};

inline const DateFormats& systemFormats() {
    static const DateFormats api;
    return api;
}

// ICU receives only a recognized, canonical identifier. An omitted zone
// preserves the system default. Validate the length again at the native edge.
struct CalendarZone {
    UChar id[128]{};
    bool local=true;
    bool assign(JSContext* ctx,JSValueConst value) {
        if (JS_IsUndefined(value)) return true;
        std::string name;
        if (!readString(ctx,value,name)) return false;
        if (name.empty() || name.size()>=std::size(id) || name.find('\0')!=name.npos) {
            JS_ThrowRangeError(ctx,"Invalid time zone");
            return false;
        }
        std::copy(name.begin(),name.end(),id);
        local=false;
        return true;
    }
    const UChar* data() const { return local ? nullptr : id; }
};

// Field offsets refer to ICU's UTF-16 output. Keep separators and localized
// spacing verbatim, including direction markers in right-to-left calendars.
static const char* dateFieldName(int32_t field) {
    switch (field) {
    case UDAT_ERA_FIELD: return "era";
    case UDAT_YEAR_FIELD:
    case UDAT_EXTENDED_YEAR_FIELD:
    case UDAT_YEAR_WOY_FIELD: return "year";
    case UDAT_YEAR_NAME_FIELD: return "yearName";
    case UDAT_MONTH_FIELD:
    case UDAT_STANDALONE_MONTH_FIELD: return "month";
    case UDAT_DATE_FIELD: return "day";
    case UDAT_DAY_OF_WEEK_FIELD:
    case UDAT_DOW_LOCAL_FIELD:
    case UDAT_STANDALONE_DAY_FIELD: return "weekday";
    case UDAT_HOUR_OF_DAY0_FIELD: case UDAT_HOUR_OF_DAY1_FIELD:
    case UDAT_HOUR0_FIELD: case UDAT_HOUR1_FIELD: return "hour";
    case UDAT_MINUTE_FIELD: return "minute";
    case UDAT_SECOND_FIELD: return "second";
    case UDAT_FRACTIONAL_SECOND_FIELD: return "fractionalSecond";
    case UDAT_AM_PM_FIELD:
    case UDAT_AM_PM_MIDNIGHT_NOON_FIELD:
    case UDAT_FLEXIBLE_DAY_PERIOD_FIELD: return "dayPeriod";
    case UDAT_TIMEZONE_FIELD:
    case UDAT_TIMEZONE_GENERIC_FIELD:
    case UDAT_TIMEZONE_RFC_FIELD:
    case UDAT_TIMEZONE_ISO_FIELD:
    case UDAT_TIMEZONE_ISO_LOCAL_FIELD:
    case UDAT_TIMEZONE_LOCALIZED_GMT_OFFSET_FIELD:
    case UDAT_TIMEZONE_SPECIAL_FIELD: return "timeZoneName";
    default: return "unknown";
    }
}

static JSValue dateParts(JSContext* ctx,const UDateFormat* format,double value) {
    const auto& api=systemFormats();
    if (!api.partsFormat || !api.partsOpen || !api.partsNext || !api.partsClose) return JS_UNDEFINED;
    UErrorCode error=U_ZERO_ERROR;
    auto* positions=api.partsOpen(&error);
    std::unique_ptr<UFieldPositionIterator,decltype(api.partsClose)> owner(positions,api.partsClose);
    if (U_FAILURE(error) || !positions) return JS_UNDEFINED;
    UChar buffer[256]{};
    const auto length=api.partsFormat(format,value,buffer,256,positions,&error);
    if (U_FAILURE(error) || length<=0 || length>=256) return JS_UNDEFINED;
    struct Part { int32_t begin,end; const char* type; };
    std::array<Part,64> fields{};
    size_t count=0;
    for (;;) {
        int32_t begin{},end{};
        const auto field=api.partsNext(positions,&begin,&end);
        if (field<0) break;
        if (count==fields.size() || begin<0 || begin>=end || end>length) return JS_UNDEFINED;
        fields[count++]={begin,end,dateFieldName(field)};
    }
    std::sort(fields.begin(),fields.begin()+count,[](const Part& a,const Part& b) {return a.begin<b.begin;});
    auto result=JS_NewArray(ctx);
    if (JS_IsException(result)) return result;
    uint32_t index=0;
    const auto append=[&](const char* type,int32_t start,int32_t end) {
        const auto slice=wideToNarrow(std::wstring(buffer+start,buffer+end));
        auto item=JS_NewObject(ctx);
        if (JS_IsException(item)) return false;
        if (JS_SetPropertyStr(ctx,item,"type",JS_NewString(ctx,type))<0 ||
            JS_SetPropertyStr(ctx,item,"value",JS_NewStringLen(ctx,slice.data(),slice.size()))<0) {
            JS_FreeValue(ctx,item);
            return false;
        }
        return JS_SetPropertyUint32(ctx,result,index++,item)>=0;
    };
    int32_t pos=0;
    for (size_t i=0;i<count;++i) {
        const auto& field=fields[i];
        if (field.begin<pos) { JS_FreeValue(ctx,result); return JS_UNDEFINED; }
        if ((pos<field.begin && !append("literal",pos,field.begin)) || !append(field.type,field.begin,field.end)) {
            JS_FreeValue(ctx,result);
            return JS_EXCEPTION;
        }
        pos=field.end;
    }
    if (pos<length && !append("literal",pos,length)) { JS_FreeValue(ctx,result); return JS_EXCEPTION; }
    return result;
}

static JSValue formatDateFields(JSContext* ctx,bool patternOnly,const std::string& locale,
                                int argc,JSValueConst* argv) {
    const auto& api=systemFormats();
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
        if (argc!=6 || JS_ToFloat64(ctx,&value,argv[2]) || !readString(ctx,argv[3],input)) return JS_EXCEPTION;
        if (!api.dateOpen || !api.dateClose || !api.dateFormat || !std::isfinite(value) || input.size()>1024)
            return JS_UNDEFINED;
        const auto pattern=narrowToWide(input);
        if (pattern.empty() || pattern.size()>=256) return JS_UNDEFINED;
        UChar fields[256]{};
        std::copy(pattern.begin(),pattern.end(),fields);
        CalendarZone zone;
        if (!zone.assign(ctx,argv[4])) return JS_EXCEPTION;
        auto* format=api.dateOpen(UDAT_PATTERN,UDAT_PATTERN,locale.c_str(),
            zone.data(),-1,fields,static_cast<int32_t>(pattern.size()),&error);
        if (!format) return JS_UNDEFINED;
        std::unique_ptr<UDateFormat,decltype(api.dateClose)> owner(format,api.dateClose);
        if (JS_ToBool(ctx,argv[5])) return dateParts(ctx,format,value);
        count=api.dateFormat(format,value,result,capacity,nullptr,&error);
    }
    if (U_FAILURE(error) || count<1 || count>=capacity) return JS_UNDEFINED;
    const std::wstring text(result,result+count);
    return JS_NewString(ctx,wideToNarrow(text).c_str());
}

static JSValue formatDateStyle(JSContext* ctx,bool relative,const std::string& locale,
                               int argc,JSValueConst* argv) {
    int date{},time{};
    double value{};
    if (argc!=(relative?6:7) || JS_ToFloat64(ctx,&value,argv[2]) ||
        JS_ToInt32(ctx,&date,argv[3]) || JS_ToInt32(ctx,&time,argv[4])) return JS_EXCEPTION;
    if (!std::isfinite(value)) return JS_ThrowRangeError(ctx,"Invalid time");
    const auto& api=systemFormats();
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
        CalendarZone zone;
        if (!zone.assign(ctx,argv[5])) return JS_EXCEPTION;
        auto* format=api.dateOpen(static_cast<UDateFormatStyle>(time),static_cast<UDateFormatStyle>(date),
            locale.c_str(),zone.data(),-1,nullptr,0,&error);
        if (!format) return JS_UNDEFINED;
        std::unique_ptr<UDateFormat,decltype(api.dateClose)> owner(format,api.dateClose);
        if (JS_ToBool(ctx,argv[6])) return dateParts(ctx,format,value);
        length=api.dateFormat(format,value,output,size,nullptr,&error);
    }
    if (U_FAILURE(error) || length<1 || length>=size) return JS_UNDEFINED;
    const std::wstring result(output,output+length);
    return JS_NewString(ctx,wideToNarrow(result).c_str());
}
