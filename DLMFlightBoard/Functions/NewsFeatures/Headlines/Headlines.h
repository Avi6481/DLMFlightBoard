#pragma once

namespace Features::News
{
    struct NewsSnapshot
    {
        std::vector<std::wstring> Headlines[2]; // English, French; newest first
        double Updated = 0;
    };

    // RSS <item><title> texts, CDATA and entities resolved (UTF-8 in, UTF-16 out).
    std::vector<std::wstring> RssTitles(const std::string& xml, size_t max);
}

// Canada headlines for the ticker: CBC News (English) and Radio-Canada "À la une" (French),
// read from their public RSS feeds every 15 minutes. Headlines only, credited to the source.
namespace Features::News::Headlines
{
    extern NewsSnapshot Latest; // what the ticker reads

    void Start();
    void Stop();
    bool FetchOnce();
    void Refresh();
    void Tick(double now);
}
