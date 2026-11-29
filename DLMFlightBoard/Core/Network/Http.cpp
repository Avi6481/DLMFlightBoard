#include "Core/Network/Http.h"

#include "Core/Common/Common.h"

#include <winhttp.h>

namespace Core::Network
{

namespace {
struct HInternet {
    HINTERNET h = nullptr;
    ~HInternet() {
        if (h) WinHttpCloseHandle(h);
    }
};

std::wstring LastErrorText(const wchar_t* what) {
    DWORD e = GetLastError();
    wchar_t buf[128];
    swprintf_s(buf, L"%s failed (error %lu)", what, e);
    return buf;
}
}  // namespace

HttpResult HttpGet(const std::wstring& url, const std::vector<std::pair<std::wstring, std::wstring>>& headers,
                   unsigned long timeoutMs) {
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
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) {
        r.error = L"bad URL: " + url;
        return r;
    }

    HInternet session;
    session.h = WinHttpOpen(L"DLMFlightBoard/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                            WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session.h) {
        r.error = LastErrorText(L"WinHttpOpen");
        return r;
    }
    WinHttpSetTimeouts(session.h, (int)timeoutMs, (int)timeoutMs, (int)timeoutMs, (int)timeoutMs);
    DWORD decompress = WINHTTP_DECOMPRESSION_FLAG_ALL;
    WinHttpSetOption(session.h, WINHTTP_OPTION_DECOMPRESSION, &decompress, sizeof(decompress));

    HInternet connect;
    connect.h = WinHttpConnect(session.h, host, uc.nPort, 0);
    if (!connect.h) {
        r.error = LastErrorText(L"connect");
        return r;
    }

    std::wstring target = std::wstring(path) + extra;
    if (target.empty()) target = L"/";
    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HInternet req;
    req.h = WinHttpOpenRequest(connect.h, L"GET", target.c_str(), nullptr, WINHTTP_NO_REFERER,
                               WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!req.h) {
        r.error = LastErrorText(L"open request");
        return r;
    }

    std::wstring hdr = L"Accept: application/json\r\n";
    for (const auto& h : headers) hdr += h.first + L": " + h.second + L"\r\n";
    if (!WinHttpSendRequest(req.h, hdr.c_str(), (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(req.h, nullptr)) {
        r.error = LastErrorText(L"request");
        return r;
    }

    DWORD status = 0, len = sizeof(status);
    WinHttpQueryHeaders(req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                        &status, &len, WINHTTP_NO_HEADER_INDEX);
    r.status = status;

    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(req.h, &avail)) {
            r.error = LastErrorText(L"read");
            return r;
        }
        if (avail == 0) break;
        size_t old = r.body.size();
        r.body.resize(old + avail);
        DWORD got = 0;
        if (!WinHttpReadData(req.h, r.body.data() + old, avail, &got)) {
            r.error = LastErrorText(L"read");
            return r;
        }
        r.body.resize(old + got);
        if (r.body.size() > 64u * 1024 * 1024) {
            r.error = L"response too large";
            return r;
        }
    }

    r.ok = status >= 200 && status < 300;
    if (!r.ok) r.error = L"HTTP " + std::to_wstring(status);
    return r;
}
}
