#include "Common.hpp"
#include "Http.h"

#include <curl/curl.h>

namespace Network
{
    static constexpr size_t MaxBody = 64u * 1024 * 1024;

    struct Download
    {
        std::string Body;
        bool TooLarge = false;
    };

    static size_t OnData(char* data, size_t size, size_t count, void* user)
    {
        Download& d = *static_cast<Download*>(user);
        const size_t bytes = size * count;
        if (d.Body.size() + bytes > MaxBody)
        {
            d.TooLarge = true;
            return 0; // stops the transfer
        }
        d.Body.append(data, bytes);
        return bytes;
    }

    static bool HasHeader(const std::vector<std::pair<std::wstring, std::wstring>>& headers, const wchar_t* name)
    {
        for (const auto& h : headers)
            if (_wcsicmp(h.first.c_str(), name) == 0)
                return true;
        return false;
    }

    HttpResult HttpGet(const std::wstring& url, const std::vector<std::pair<std::wstring, std::wstring>>& headers,
                       unsigned long timeoutMs)
    {
        static std::once_flag s_Init;
        std::call_once(s_Init, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });

        HttpResult r;
        std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), curl_easy_cleanup);
        if (!curl)
        {
            r.Error = L"curl_easy_init failed";
            return r;
        }

        curl_slist* list = nullptr;
        if (!HasHeader(headers, L"Accept"))
            list = curl_slist_append(list, "Accept: application/json");
        for (const auto& h : headers)
            list = curl_slist_append(list, Narrow(h.first + L": " + h.second).c_str());
        std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headerList(list, curl_slist_free_all);

        Download download;
        char error[CURL_ERROR_SIZE] = {};
        const std::string target = Narrow(url);
        const long seconds = std::max(1L, static_cast<long>(timeoutMs / 1000));

        CURL* c = curl.get();
        curl_easy_setopt(c, CURLOPT_URL, target.c_str());
        curl_easy_setopt(c, CURLOPT_HTTPHEADER, list);
        curl_easy_setopt(c, CURLOPT_USERAGENT, "DLMFlightBoard/1.0");
        curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, ""); // gzip / deflate, unpacked by curl
        curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(c, CURLOPT_MAXREDIRS, 10L);
        curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "http,https");
        curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
        curl_easy_setopt(c, CURLOPT_SSL_OPTIONS, static_cast<long>(CURLSSLOPT_REVOKE_BEST_EFFORT)); // don't fail when the revocation server can't be reached
        curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(c, CURLOPT_ERRORBUFFER, error);
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, OnData);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, &download);

        // Give up if connecting, or the data stalling, takes longer than the timeout (big pages can still take a while).
        curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT_MS, static_cast<long>(timeoutMs));
        curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1L);
        curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, seconds);

        const CURLcode code = curl_easy_perform(c);

        long status = 0;
        curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
        r.Status = static_cast<unsigned long>(status);
        r.Body = std::move(download.Body);

        if (download.TooLarge)
        {
            r.Error = L"response too large";
            return r;
        }
        if (code != CURLE_OK)
        {
            r.Error = Widen(error[0] ? error : curl_easy_strerror(code));
            return r;
        }

        r.Ok = status >= 200 && status < 300;
        if (!r.Ok)
            r.Error = L"HTTP " + std::to_wstring(status);
        return r;
    }
}
