// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "intl_locale.hpp"

// Included by js_compat.cpp. Only the plugin asking for Intl loads the
// small JS wrapper. Windows NLS supplies the same data used by native apps.
static JSValue localFormat(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv) {
    uint32_t kind{};
    std::string tag, input;
    if (argc<2 || JS_ToUint32(ctx,&kind,argv[0]) || !readString(ctx,argv[1],tag)) return JS_EXCEPTION;
    if (tag.size()>=LOCALE_NAME_MAX_LENGTH || tag.find('\0')!=tag.npos) return JS_UNDEFINED;
    wchar_t locale[LOCALE_NAME_MAX_LENGTH]{};
    constexpr int capacity=LOCALE_NAME_MAX_LENGTH;
    if (tag.empty()) {
        if (!GetUserDefaultLocaleName(locale,capacity)) return JS_UNDEFINED;
    } else if (!ResolveLocaleName(narrowToWide(tag).c_str(),locale,capacity)) return JS_UNDEFINED;
    if (!kind) return JS_NewString(ctx,wideToNarrow(locale).c_str());
    if (kind==8) return intlTimeZone(ctx,argc,argv);
    if (kind==9) return intlDisplayName(ctx,wideToNarrow(locale),argc,argv);
    if (kind==10) return intlPlural(ctx,wideToNarrow(locale),argc,argv);
    if (kind==6 || kind==7) return formatDateFields(ctx,kind==6,wideToNarrow(locale),argc,argv);
    if (kind==4 || kind==5) return formatDateStyle(ctx,kind==5,wideToNarrow(locale),argc,argv);
    wchar_t result[1024]{};
    constexpr int count=static_cast<int>(std::size(result));
    if (kind==1) {
        uint32_t digits{};
        if (argc!=5 || !readString(ctx,argv[2],input) || JS_ToUint32(ctx,&digits,argv[3])) return JS_EXCEPTION;
        if (digits>20 || input.size()>384 || input.find_first_not_of("-0123456789.")!=input.npos)
            return JS_ThrowRangeError(ctx,"Invalid decimal number");
        wchar_t fraction[16]{}, thousands[16]{}, groups[16]{};
        if (!GetLocaleInfoEx(locale,LOCALE_SDECIMAL,fraction,16) ||
            !GetLocaleInfoEx(locale,LOCALE_STHOUSAND,thousands,16) ||
            !GetLocaleInfoEx(locale,LOCALE_SGROUPING,groups,16)) return JS_UNDEFINED;
        UINT grouping=0;
        if (JS_ToBool(ctx,argv[4])) for (const auto ch:groups) {
            if (!ch || ch==L'0' || grouping>999) break;
            if (ch>=L'1' && ch<=L'9') grouping=grouping*10+static_cast<UINT>(ch-L'0');
        }
        NUMBERFMTW format{digits,1,grouping,fraction,thousands,1};
        if (!GetNumberFormatEx(locale,0,narrowToWide(input).c_str(),&format,result,count)) return JS_UNDEFINED;
    } else if (kind==2) {
        uint32_t packed{};
        if (argc!=3 || JS_ToUint32(ctx,&packed,argv[2])) return JS_EXCEPTION;
        if (packed<16010101 || packed>99991231) return JS_ThrowRangeError(ctx,"Date outside the supported calendar");
        SYSTEMTIME date{};
        date.wYear=static_cast<WORD>(packed/10000);
        date.wMonth=static_cast<WORD>(packed/100%100);
        date.wDay=static_cast<WORD>(packed%100);
        if (!GetDateFormatEx(locale,DATE_SHORTDATE,&date,nullptr,result,count,nullptr)) return JS_UNDEFINED;
    } else if (kind==3) {
        if (argc!=3 || !readString(ctx,argv[2],input)) return JS_EXCEPTION;
        if (input.empty() || input.size()>=LOCALE_NAME_MAX_LENGTH || input.find('\0')!=input.npos) return JS_UNDEFINED;
        const bool english=tag=="en" || tag.starts_with("en-");
        const bool region=input.find('-')!=input.npos;
        const auto which=english ? (region?LOCALE_SENGLISHDISPLAYNAME:LOCALE_SENGLISHLANGUAGENAME)
                                 : (region?LOCALE_SLOCALIZEDDISPLAYNAME:LOCALE_SLOCALIZEDLANGUAGENAME);
        const auto target=narrowToWide(input);
        if (!IsValidLocaleName(target.c_str()) || !GetLocaleInfoEx(target.c_str(),which,result,count)) return JS_UNDEFINED;
    } else return JS_UNDEFINED;
    return JS_NewString(ctx,wideToNarrow(result).c_str());
}

static JSValue loadIntl(JSContext* ctx, JSValueConst, int, JSValueConst*) {
    static constexpr char source[] =
#include "intl.inc"
    ;
    panel::Value factory(ctx,JS_Eval(ctx,source,sizeof(source)-1,"<native-intl>",JS_EVAL_TYPE_GLOBAL));
    if (JS_IsException(factory.v)) return JS_EXCEPTION;
    panel::Value format(ctx,JS_NewCFunction(ctx,localFormat,"format",2));
    return JS_Call(ctx,factory.v,JS_UNDEFINED,1,&format.v);
}
