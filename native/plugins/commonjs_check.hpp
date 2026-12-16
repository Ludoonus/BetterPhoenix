// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <windows.h>
#include <memory>
#include <string>
#include <string_view>
#include <stdexcept>
#include "../../vendor/quickjs-ng/quickjs.h"

namespace bp::package {
// The two loaders use different parameter orders. This is a syntax check only.
// Nothing from the entry or its require() calls is evaluated.
enum class CommonJs { folder, betterDiscord };
inline bool parses(std::string_view body,CommonJs kind) {
    std::string source=kind==CommonJs::folder
        ? "(function(exports,require,module,__filename,__dirname){\n"
        : "(function(require,module,exports,__filename,__dirname){\n";
    source.append(body);
    source+="\n})";
    auto deadline=GetTickCount64()+1000;
    std::unique_ptr<JSRuntime,decltype(&JS_FreeRuntime)> rt(JS_NewRuntime(),JS_FreeRuntime);
    if (!rt) throw std::runtime_error("Could not check the plugin entry.");
    JS_SetMemoryLimit(rt.get(),64u*1024*1024);
    JS_SetMaxStackSize(rt.get(),512u*1024);
    JS_SetInterruptHandler(rt.get(),[](JSContext*,void* data)->int {
        return GetTickCount64()>=*static_cast<ULONGLONG*>(data);
    },&deadline);
    std::unique_ptr<JSContext,decltype(&JS_FreeContext)> ctx(JS_NewContext(rt.get()),JS_FreeContext);
    if (!ctx) throw std::runtime_error("Could not create the syntax checker.");
    JSValue parsed=JS_Eval(ctx.get(),source.data(),source.size(),"<package entry>",
        JS_EVAL_TYPE_GLOBAL | JS_EVAL_FLAG_COMPILE_ONLY);
    if (JS_IsException(parsed)) {
        JS_FreeValue(ctx.get(),JS_GetException(ctx.get()));
        return false;
    }
    JS_FreeValue(ctx.get(),parsed);
    return true;
}
} // namespace bp::package
