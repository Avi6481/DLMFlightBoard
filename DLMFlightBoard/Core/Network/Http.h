#pragma once
#include <string>
#include <utility>
#include <vector>

namespace Core::Network
{
    struct HttpResult
    {
        bool Ok = false;
        unsigned long Status = 0;
        std::string Body;
        std::wstring Error;
    };

    // Blocking HTTPS/HTTP GET using WinHTTP (gzip/deflate handled automatically).
    HttpResult HttpGet(const std::wstring& url, const std::vector<std::pair<std::wstring, std::wstring>>& headers,
                       unsigned long timeoutMs = 15000);
}
