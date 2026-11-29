#pragma once
// Canada headlines for the ticker: CBC News (English) and Radio-Canada "À la une" (French),
// read from their public RSS feeds every 15 minutes. Headlines only, credited to the source.
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Core/Config/Config.h"

struct NewsSnapshot {
    std::vector<std::wstring> headlines[2];  // English, French; newest first
    double updated = 0;
};

class NewsService {
public:
    ~NewsService() { Stop(); }
    void Start(const Settings& s);
    void Stop();
    bool FetchOnce(const Settings& s);
    NewsSnapshot Snapshot() const;

private:
    void Run();
    Settings cfg_;
    mutable std::mutex m_;
    std::condition_variable cv_;
    bool stop_ = false;
    std::thread thread_;
    NewsSnapshot data_;
};

// RSS <item><title> texts, CDATA and entities resolved (UTF-8 in, UTF-16 out).
std::vector<std::wstring> RssTitles(const std::string& xml, size_t max);
