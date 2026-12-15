// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <cmath>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

namespace bp::commands {
struct Choice {
    std::wstring id,name,owner;
    bool localDraft=false;
};
struct Field {
    std::wstring name,hint,input;
    std::vector<std::wstring> choices;
    int type{};
    bool required{};
};
enum class Request { list, select, run, openDraft };
struct Screen {
    Request pending=Request::list;
    std::vector<Choice> commands;
    std::vector<Field> fields;
    std::wstring selectedId,title,description,reason,text;
    bool draft=false,ran=false,dialog=false;
    unsigned first=0;
    double revision=0;
    void clearResult() { ran=draft=dialog=false; text.clear(); }
    void deselect() {
        clearResult();
        revision=0; first=0;
        selectedId.clear(); title.clear(); description.clear(); reason.clear(); fields.clear();
    }

    std::string choose(size_t index) {
        using namespace winrt::Windows::Data::Json;
        deselect();
        pending=Request::select;
        JsonObject obj;
        selectedId=commands.at(index).id;
        obj.SetNamedValue(L"id",JsonValue::CreateStringValue(selectedId));
        return winrt::to_string(obj.Stringify());
    }
    std::string run() {
        using namespace winrt::Windows::Data::Json;
        if (!revision || !reason.empty()) throw std::runtime_error("Select an available command first.");
        JsonArray args;
        for (const auto& f:fields) {
            if (f.required && f.input.empty()) throw std::runtime_error("Fill in all required options.");
            args.Append(JsonValue::CreateStringValue(f.input));
        }
        JsonObject obj;
        obj.SetNamedValue(L"revision",JsonValue::CreateNumberValue(revision));
        obj.SetNamedValue(L"values",args);
        const auto data=winrt::to_string(obj.Stringify());
        if (data.size()>=65536) throw std::runtime_error("Shorten the command input.");
        clearResult();
        pending=Request::run;
        return data;
    }
    std::wstring receive(const std::string& data) {
        using namespace winrt::Windows::Data::Json;
        const auto validate=[](bool ok) {
            if (!ok) throw std::runtime_error("Invalid command reply.");
        };
        const auto value=[&](const winrt::hstring& h,size_t limit) {
            std::wstring s(h.c_str(),h.size());
            validate(s.size()<=limit && s.find(L'\0')==s.npos);
            return s;
        };
        validate(!data.empty() && data.size()<65536);
        const auto obj=JsonObject::Parse(winrt::to_hstring(data));
        if (obj.HasKey(L"error")) return value(obj.GetNamedString(L"error"),240);
        if (pending==Request::list) {
            commands.clear();
            const auto list=obj.GetNamedArray(L"commands");
            validate(list.Size()<=256);
            for (unsigned i=0;i<list.Size();++i) {
                const auto item=list.GetObjectAt(i);
                commands.push_back({value(item.GetNamedString(L"id"),64),value(item.GetNamedString(L"name"),196),
                    value(item.GetNamedString(L"owner"),64),item.GetNamedBoolean(L"localDraft",false)});
            }
        } else if (pending==Request::select) {
            const auto args=obj.GetNamedArray(L"fields");
            validate(args.Size()<=25);
            for (unsigned i=0;i<args.Size();++i) {
                const auto arg=args.GetObjectAt(i);
                Field f;
                f.name=value(arg.GetNamedString(L"name"),64);
                f.hint=value(arg.GetNamedString(L"hint"),128);
                f.required=arg.GetNamedBoolean(L"required");
                const auto type=arg.GetNamedNumber(L"type");
                validate(type==3 || type==4 || type==5 || type==10);
                f.type=static_cast<int>(type);
                const auto choices=arg.GetNamedArray(L"choices");
                validate(choices.Size()<=25);
                for (unsigned j=0;j<choices.Size();++j)
                    f.choices.push_back(value(choices.GetStringAt(j),96));
                fields.push_back(std::move(f));
            }
            title=value(obj.GetNamedString(L"title"),196);
            description=value(obj.GetNamedString(L"description"),240);
            reason=value(obj.GetNamedString(L"reason"),256);
            const auto n=obj.GetNamedNumber(L"revision");
            validate(n>0 && std::isfinite(n) && n==std::floor(n));
            revision=n;
        } else {
            text=value(obj.GetNamedString(L"text"),8000);
            draft=obj.GetNamedBoolean(L"draft");
            dialog=obj.GetNamedBoolean(L"dialog",false);
            ran=true;
        }
        return {};
    }
};
} // namespace bp::commands
