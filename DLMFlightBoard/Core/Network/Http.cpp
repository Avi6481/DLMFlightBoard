#include "Core/Network/Http.h"

#include "Core/Common/Common.h"

#include <winhttp.h>

namespace Core::Network
{
    struct HInternet
    {
        HINTERNET H = nullptr;
        ~HInternet()
        {
            if (H)
                WinHttpCloseHandle(H);
        }
    };

    static std::wstring LastErrorText(const wchar_t* what)
    {
        DWORD e = GetLastError();
        wchar_t buf[128];
        swprintf_s(buf, L"%s failed (error %lu)", what, e);
        return buf;
    }

    HttpResult HttpGet(const std::wstring& url, const std::vector<std::pair<std::wstring, std::wstring>>& headers,
                       unsigned long timeoutMs)
    {
        HttpResult r;

        URL_COMPONENTS uc{};
        uc.dwStructSize = sizeof(uc);
        wchar_t host[256] = {}, path[2048] = {}, extra[2048] = {};
        uc.lpszHostName = host;
        uc.dwHostNameLength = (DWORD)std::size(host);
        uc.lpszUrlPath = path;
        uc.dwUrlPathLength = (DWORD)std::size(path);
        uc.lpszExtraInfo = extra;
        uc.dwExtraInfoLength = (DWORD)std::size(extra);
        if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc))
        {
            r.Error = L"bad URL: " + url;
            return r;
        }

        HInternet session;
        session.H = WinHttpOpen(L"DLMFlightBoard/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                                WINHTTP_NO_PROXY_BYPASS, 0);
        if (!session.H)
        {
            r.Error = LastErrorText(L"WinHttpOpen");
            return r;
        }
        WinHttpSetTimeouts(session.H, (int)timeoutMs, (int)timeoutMs, (int)timeoutMs, (int)timeoutMs);
        DWORD decompress = WINHTTP_DECOMPRESSION_FLAG_ALL;
        WinHttpSetOption(session.H, WINHTTP_OPTION_DECOMPRESSION, &decompress, sizeof(decompress));

        HInternet connect;
        connect.H = WinHttpConnect(session.H, host, uc.nPort, 0);
        if (!connect.H)
        {
            r.Error = LastErrorText(L"connect");
            return r;
        }

        std::wstring target = std::wstring(path) + extra;
        if (target.empty())
            target = L"/";
        DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
        HInternet req;
        req.H = WinHttpOpenRequest(connect.H, L"GET", target.c_str(), nullptr, WINHTTP_NO_REFERER,
                                   WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
        if (!req.H)
        {
            r.Error = LastErrorText(L"open request");
            return r;
        }

        std::wstring hdr = L"Accept: application/json\r\n";
        for (const auto& h : headers)
            hdr += h.first + L": " + h.second + L"\r\n";
        if (!WinHttpSendRequest(req.H, hdr.c_str(), (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(req.H, nullptr))
        {
            r.Error = LastErrorText(L"request");
            return r;
        }

        DWORD status = 0, len = sizeof(status);
        WinHttpQueryHeaders(req.H, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                            &status, &len, WINHTTP_NO_HEADER_INDEX);
        r.Status = status;

        for (;;)
        {
            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(req.H, &avail))
            {
                r.Error = LastErrorText(L"read");
                return r;
            }
            if (avail == 0)
                break;
            size_t old = r.Body.size();
            r.Body.resize(old + avail);
            DWORD got = 0;
            if (!WinHttpReadData(req.H, r.Body.data() + old, avail, &got))
            {
                r.Error = LastErrorText(L"read");
                return r;
            }
            r.Body.resize(old + got);
            if (r.Body.size() > 64u * 1024 * 1024)
            {
                r.Error = L"response too large";
                return r;
            }
        }

        r.Ok = status >= 200 && status < 300;
        if (!r.Ok)
            r.Error = L"HTTP " + std::to_wstring(status);
        return r;
    }
}
