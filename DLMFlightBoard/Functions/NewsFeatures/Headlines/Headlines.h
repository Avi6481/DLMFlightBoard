#pragma once

namespace Features::News
{
    struct Headline
    {
        std::wstring Source, Title;
        std::wstring Summary; // the feed's one or two sentences; may be empty
    };

    struct RssItem
    {
        std::wstring Title, Summary;
    };

    struct NewsSnapshot
    {
        std::vector<Headline> Headlines[2]; // English, French; feeds take turns in their own order
    };

    // RSS <item> titles and descriptions, CDATA, entities and HTML resolved (UTF-8 in, UTF-16 out).
    std::vector<RssItem> RssItems(const std::string& xml, size_t max);
}

// Headlines for the ticker and the quiet screen, credited to their RSS feeds.
namespace Features::News::Headlines
{
    extern NewsSnapshot Latest; // what the ticker reads

    bool Enabled();
    void Start();
    void Stop();
    bool FetchOnce();
    void CheckNow(); // ask the source again now (debug panel)
    void Refresh();
    void Tick(double now);
}
