// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "intl_dates.hpp"

// A bounded read of ICU's own identifiers. No files, user-provided paths
// or network calls are involved. Both enumerations produce short names.
static JSValue intlItems(JSContext* ctx,UEnumeration* values,UErrorCode error) {
    const auto& api=systemFormats();
    if (!values) return JS_UNDEFINED;
    std::unique_ptr<UEnumeration,decltype(api.enumClose)> owner(values,api.enumClose);
    std::wstring names;
    for (unsigned i=0;i<2048 && U_SUCCESS(error);++i) {
        int32_t length=0;
        const auto* entry=api.enumNext(values,&length,&error);
        if (U_FAILURE(error)) break;
        if (!entry) {
            if (names.empty()) return JS_UNDEFINED;
            return JS_NewString(ctx,wideToNarrow(names).c_str());
        }
        if (length<=0 || length>=128 || names.size()>65536) break;
        if (i) names.push_back(L'\n');
        names.append(entry,entry+length);
    }
    return JS_UNDEFINED;
}

static JSValue intlTimeZone(JSContext* ctx,int argc,JSValueConst* argv) {
    const auto& api=systemFormats();
    UErrorCode error=U_ZERO_ERROR;
    if (argc==2) {
        if (!api.zoneList || !api.enumNext || !api.enumClose) return JS_UNDEFINED;
        auto* values=api.zoneList(UCAL_ZONE_TYPE_CANONICAL_LOCATION,nullptr,nullptr,&error);
        return intlItems(ctx,values,error);
    }
    if (argc!=3 || !api.zoneName) return JS_UNDEFINED;
    CalendarZone zone;
    if (!zone.assign(ctx,argv[2])) return JS_EXCEPTION;
    constexpr int capacity=static_cast<int>(std::size(zone.id));
    if (zone.local) {
        if (!api.zoneDefault) return JS_UNDEFINED;
        const int length=api.zoneDefault(zone.id,capacity,&error);
        if (U_FAILURE(error) || length<1 || length>=capacity) return JS_UNDEFINED;
    }
    UChar canonical[capacity]{};
    UBool recognized=false;
    const int length=api.zoneName(zone.id,-1,canonical,capacity,&recognized,&error);
    if (U_FAILURE(error) || !recognized || length<1 || length>=capacity) return JS_UNDEFINED;
    const auto name=wideToNarrow(std::wstring(canonical,canonical+length));
    if (name=="Etc/Unknown") return JS_UNDEFINED;
    if (name=="Etc/UTC" || name=="Etc/GMT") return JS_NewString(ctx,"UTC");
    return JS_NewString(ctx,name.c_str());
}

static JSValue intlDisplayName(JSContext* ctx,const std::string& locale,int argc,JSValueConst* argv) {
    const auto& api=systemFormats();
    unsigned type{};
    std::string code;
    if (argc!=4 || !readString(ctx,argv[2],code) || JS_ToUint32(ctx,&type,argv[3])) return JS_EXCEPTION;
    if (code.empty() || code.size()>=LOCALE_NAME_MAX_LENGTH || code.find('\0')!=code.npos) return JS_UNDEFINED;
    auto render=code.find('-')==code.npos ? api.language : api.languageName;
    if (type==1) { code="und_"+code; render=api.regionName; }
    else if (type==2) { code="und_"+code; render=api.scriptName; }
    else if (type!=0) return JS_UNDEFINED;
    if (!render) return JS_UNDEFINED;
    UChar name[256]{};
    UErrorCode error=U_ZERO_ERROR;
    const auto length=render(code.c_str(),locale.c_str(),name,256,&error);
    if (U_FAILURE(error) || length<1 || length>=256) return JS_UNDEFINED;
    return JS_NewString(ctx,wideToNarrow(std::wstring(name,name+length)).c_str());
}

static JSValue intlPlural(JSContext* ctx,const std::string& locale,int argc,JSValueConst* argv) {
    const auto& api=systemFormats();
    if ((argc!=3 && argc!=6) || !api.pluralOpen || !api.pluralClose) return JS_UNDEFINED;
    UErrorCode error=U_ZERO_ERROR;
    const auto type=JS_ToBool(ctx,argv[2]) ? UPLURAL_TYPE_ORDINAL : UPLURAL_TYPE_CARDINAL;
    auto* rules=api.pluralOpen(locale.c_str(),type,&error);
    std::unique_ptr<UPluralRules,decltype(api.pluralClose)> owner(rules,api.pluralClose);
    if (!rules || U_FAILURE(error)) return JS_UNDEFINED;
    if (argc==3) {
        if (!api.pluralKeywords || !api.enumNext || !api.enumClose) return JS_UNDEFINED;
        auto* keywords=api.pluralKeywords(rules,&error);
        return intlItems(ctx,keywords,error);
    }
    double number{};
    uint32_t minimum{},maximum{};
    if (JS_ToFloat64(ctx,&number,argv[3]) || JS_ToUint32(ctx,&minimum,argv[4]) ||
        JS_ToUint32(ctx,&maximum,argv[5])) return JS_EXCEPTION;
    if (!std::isfinite(number) || minimum>maximum || maximum>20) return JS_UNDEFINED;

    UChar word[32]{};
    int32_t length{};
    if (api.pluralFormatted && api.numberOpen && api.numberClose && api.numberDouble &&
        api.resultOpen && api.resultClose) {
        // Visible trailing zeroes can change a plural category. Format the
        // operand with the requested precision before consulting the rules.
        std::string spec=maximum ? "."+std::string(minimum,'0')+std::string(maximum-minimum,'#')
                                 : "precision-integer";
        spec+=" rounding-mode-half-up";
        const std::basic_string<UChar> skeleton(spec.begin(),spec.end());
        auto* formatter=api.numberOpen(skeleton.c_str(),static_cast<int32_t>(spec.size()),locale.c_str(),&error);
        std::unique_ptr<UNumberFormatter,decltype(api.numberClose)> formatOwner(formatter,api.numberClose);
        if (!formatter || U_FAILURE(error)) return JS_UNDEFINED;
        auto* formatted=api.resultOpen(&error);
        std::unique_ptr<UFormattedNumber,decltype(api.resultClose)> numberOwner(formatted,api.resultClose);
        if (!formatted || U_FAILURE(error)) return JS_UNDEFINED;
        api.numberDouble(formatter,number,formatted,&error);
        length=api.pluralFormatted(rules,formatted,word,32,&error);
    } else if (api.pluralSelect && minimum==0) {
        const double scale=std::pow(10.,maximum);
        length=api.pluralSelect(rules,std::abs(number)<1e15 ? std::round(number*scale)/scale : number,word,32,&error);
    }
    if (U_FAILURE(error) || length<1 || length>=32) return JS_UNDEFINED;
    return JS_NewString(ctx,wideToNarrow(std::wstring(word,word+length)).c_str());
}
