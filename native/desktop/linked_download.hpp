// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "linked_css.hpp"
#include <winhttp.h>
#include <atomic>
#include <chrono>

namespace bp::linked_css {
class Download {
    using Clock=std::chrono::steady_clock;
    struct Handle {
        HINTERNET value;
        explicit Handle(HINTERNET h):value(h) {
            if (!h) throw std::runtime_error("Could not open a secure connection.");
        }
        Handle(const Handle&)=delete;
        Handle& operator=(const Handle&)=delete;
        ~Handle() { WinHttpCloseHandle(value); }
    };
    const std::atomic<bool>& cancelled;
    const Clock::time_point deadline=Clock::now()+std::chrono::seconds(30);
    Handle session{WinHttpOpen(L"BetterPhoenix",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                              WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0)};
    void check() const {
        if (cancelled.load()) throw std::runtime_error("Download cancelled. Your editor is unchanged.");
        if (Clock::now()>=deadline) throw std::runtime_error("Download timed out. Your editor is unchanged.");
    }
public:
    explicit Download(const std::atomic<bool>& cancel):cancelled(cancel) {
        if (!WinHttpSetTimeouts(session.value,3000,3000,3000,3000))
            throw std::runtime_error("Could not set request timeouts.");
    }
    std::string operator()(const Link& target,size_t remaining) const {
        check();
        const bool image=target.resource==Resource::image;
        const bool repository=target.resource==Resource::repository;
        const bool dataFile=target.resource==Resource::jsonData;
        const bool plugin=target.resource==Resource::plugin;
        const auto accept=plugin ? L"Accept: text/plain, text/javascript;q=0.9, application/javascript;q=0.8\r\n" :
            dataFile ? L"Accept: application/json, text/plain;q=0.9\r\n" : repository ? L"Accept: application/zip\r\n" : image ? L"Accept: image/jpeg, image/png, image/webp\r\n" : L"Accept: text/css, text/plain;q=0.9\r\n";
        const auto host=wide(target.host), path=wide(target.path);
        Handle server(WinHttpConnect(session.value,host.c_str(),INTERNET_DEFAULT_HTTPS_PORT,0));
        Handle request(WinHttpOpenRequest(server.value,L"GET",path.c_str(),nullptr,WINHTTP_NO_REFERER,
                                          WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE));
        DWORD disabled=WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;
        if (!WinHttpSetOption(request.value,WINHTTP_OPTION_DISABLE_FEATURE,&disabled,sizeof(disabled)))
            throw std::runtime_error("Could not configure a private request.");
        if (!WinHttpSendRequest(request.value,accept,static_cast<DWORD>(-1),
                                WINHTTP_NO_REQUEST_DATA,0,0,0) || !WinHttpReceiveResponse(request.value,nullptr))
            throw std::runtime_error("Could not reach "+target.host+". The editor is unchanged.");
        check();
        DWORD status=0, size=sizeof(status);
        if (!WinHttpQueryHeaders(request.value,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
                                 WINHTTP_HEADER_NAME_BY_INDEX,&status,&size,WINHTTP_NO_HEADER_INDEX))
            throw std::runtime_error("Could not read the response status.");
        if (target.resource==Resource::css && (status==404 || status==410))
            throw MissingSheet(target.host+" could not find this stylesheet (HTTP "+std::to_string(status)+").");
        if (status!=200)
            throw std::runtime_error(target.host+" returned HTTP "+std::to_string(status)+". Use a direct link.");
        wchar_t type[256]{};
        size=sizeof(type);
        if (!WinHttpQueryHeaders(request.value,WINHTTP_QUERY_CONTENT_TYPE,WINHTTP_HEADER_NAME_BY_INDEX,type,&size,WINHTTP_NO_HEADER_INDEX))
            throw std::runtime_error(target.host+" did not identify the file type.");
        const auto mime=std::wstring(type).substr(0,std::wstring_view(type).find(';'));
        if (plugin) {
            if (_wcsicmp(mime.c_str(),L"text/plain") && _wcsicmp(mime.c_str(),L"text/javascript") &&
                _wcsicmp(mime.c_str(),L"application/javascript"))
                throw std::runtime_error("The plugin source did not return JavaScript or plain text.");
        } else if (dataFile) {
            if (_wcsicmp(mime.c_str(),L"application/json") && _wcsicmp(mime.c_str(),L"text/plain"))
                throw std::runtime_error("The plugin data host did not return JSON or plain text.");
        } else if (repository) {
            if (_wcsicmp(mime.c_str(),L"application/zip") && _wcsicmp(mime.c_str(),L"application/x-zip-compressed"))
                throw std::runtime_error("The Vencord source did not return a ZIP.");
        } else if (image) {
            if (_wcsicmp(mime.c_str(),L"image/jpeg") && _wcsicmp(mime.c_str(),L"image/png") &&
                _wcsicmp(mime.c_str(),L"image/webp"))
                throw std::runtime_error(target.host+" did not return a JPEG, PNG or WebP image.");
        } else if (_wcsicmp(mime.c_str(),L"text/css") && _wcsicmp(mime.c_str(),L"text/plain"))
            throw std::runtime_error(target.host+" did not return a CSS stylesheet.");
        std::string data;
        char block[16384];
        for (;;) {
            check();
            DWORD count=0;
            if (!WinHttpReadData(request.value,block,sizeof(block),&count))
                throw std::runtime_error("Incomplete Download from "+target.host+".");
            if (!count) break;
            if (count>remaining-data.size()) throw std::runtime_error(plugin ?
                "Choose a plugin up to 8 MiB." : dataFile ?
                "The plugin data file is larger than expected." : repository ?
                "The Vencord source is larger than expected." : image ? "Use a background up to 20 MiB." : "Keep linked CSS within 3 MiB.");
            data.append(block,count);
        }
        check();
        return data;
    }
};
} // namespace bp::linked_css
