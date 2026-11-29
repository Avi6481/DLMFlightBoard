#pragma once
#include <string>
#include <utility>
#include <vector>

namespace Core::Network
{

struct HttpResult {
    bool ok = false;
    unsigned long status = 0;
    std::string body;
    std::wstring error;
};

// Blocking HTTPS/HTTP GET using WinHTTP (gzip/deflate handled automatically).
HttpResult HttpGet(const std::wstring& url, const std::vector<std::pair<std::wstring, std::wstring>>& headers,
                   unsigned long timeoutMs = 15000);
}
