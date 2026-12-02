#include "Common.hpp"
#include "Headlines.h"

#include "FileManager/Settings.h"
#include "Network/Http.h"

#include <future>

namespace Features::News::Headlines
{
    NewsSnapshot Latest;

    static constexpr size_t TitlesPerFeed = 8;
    static constexpr double StaleSeconds = 45 * 60.0;

    struct FeedSnapshot
    {
        std::vector<RssItem> Items;
        double Updated = 0;
    };

    static std::mutex s_Mutex;
    static std::condition_variable s_Cv;
    static bool s_Stop = false;
    static bool s_Kick = false; // CheckNow: ask again without waiting
    static std::thread s_Thread;
    static NewsSnapshot s_Data;
    static std::unordered_map<std::wstring, FeedSnapshot> s_FeedData;

    bool Enabled()
    {
        const Config::Settings& settings = Config::g_Settings;
        return settings.TickerNews && (settings.TickerEnabled || settings.Quiet.Enabled);
    }

    static std::vector<RssItem> FetchFeed(const Config::NewsFeed& feed)
    {
        const Network::HttpResult response = Network::HttpGet(feed.Url, {{L"Accept", L"application/rss+xml, application/xml, text/xml, */*;q=0.1"}}, 12000);
        if (!response.Ok)
        {
            Log(L"news (%s): %s", feed.Source.c_str(), response.Error.c_str());
            return {};
        }
        auto items = RssItems(response.Body, TitlesPerFeed);
        if (items.empty())
            Log(L"news (%s): no RSS headlines returned", feed.Source.c_str());
        return items;
    }

    bool FetchOnce()
    {
        if (!Enabled())
            return false;

        const Config::Settings& settings = Config::g_Settings;
        std::vector<Config::NewsFeed> feeds[2];
        std::unordered_map<std::wstring, std::future<std::vector<RssItem>>> pending;
        for (int language = 0; language < 2; ++language)
        {
            if (!settings.NewsUrl[language].empty())
                feeds[language].push_back({settings.NewsSource[language], settings.NewsUrl[language]});
            const auto& extra = settings.ExtraNewsFeeds[language];
            feeds[language].insert(feeds[language].end(), extra.begin(), extra.end());
            for (const Config::NewsFeed& feed : feeds[language])
            {
                if (!pending.contains(feed.Url))
                    pending.emplace(feed.Url, std::async(std::launch::async, FetchFeed, feed));
            }
        }

        std::unordered_map<std::wstring, FeedSnapshot> updated;
        for (auto& [url, request] : pending)
        {
            auto items = request.get();
            if (!items.empty())
                updated.emplace(url, FeedSnapshot{std::move(items), AppClock::RealNow()});
        }

        const bool any = !updated.empty();
        const double now = AppClock::RealNow();
        std::lock_guard<std::mutex> lock(s_Mutex);
        for (auto& [url, snapshot] : updated)
            s_FeedData.insert_or_assign(url, std::move(snapshot));

        for (int language = 0; language < 2; ++language)
        {
            auto& headlines = s_Data.Headlines[language];
            headlines.clear();
            std::unordered_set<std::wstring> seen;
            // Read across the feeds so a busy publisher doesn't fill the entire list.
            for (size_t rank = 0; rank < TitlesPerFeed; ++rank)
            {
                for (const Config::NewsFeed& feed : feeds[language])
                {
                    const auto it = s_FeedData.find(feed.Url);
                    if (it == s_FeedData.end() || now - it->second.Updated >= StaleSeconds || rank >= it->second.Items.size())
                        continue;

                    const RssItem& item = it->second.Items[rank];
                    if (seen.insert(Lang::Lower(item.Title)).second)
                        headlines.push_back({feed.Source, item.Title, item.Summary});
                }
            }
        }
        return any;
    }

    static void Run()
    {
        for (;;)
        {
            bool ok = FetchOnce();
            std::unique_lock<std::mutex> lock(s_Mutex);
            if (s_Cv.wait_for(lock, std::chrono::minutes(ok ? 15 : 5), []
                              { return s_Stop || s_Kick; }) &&
                s_Stop)
                return;
            s_Kick = false;
        }
    }

    void Start()
    {
        Stop();
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_Stop = false;
        }
        if (!Enabled())
            return;
        s_Thread = std::thread(Run);
    }

    void Stop()
    {
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_Stop = true;
        }
        s_Cv.notify_all();
        if (s_Thread.joinable())
            s_Thread.join();
    }

    void CheckNow()
    {
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_Kick = true;
        }
        s_Cv.notify_all();
    }

    void Refresh()
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        Latest = s_Data;
    }

    void Tick(double now)
    {
        static double s_Next = 0;

        if (now < s_Next)
            return;

        Refresh();
        s_Next = now + 5;
    }
}
