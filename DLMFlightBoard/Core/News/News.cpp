#include "Core/News/News.h"

#include "Core/Common/Common.h"
#include "Core/Network/Http.h"

namespace Core::News
{
    static std::string DecodeEntities(const std::string& s)
    {
        std::string out;
        out.reserve(s.size());
        for (size_t i = 0; i < s.size(); ++i)
        {
            if (s[i] != '&')
            {
                out += s[i];
                continue;
            }
            size_t semi = s.find(';', i);
            if (semi == std::string::npos || semi - i > 10)
            {
                out += s[i];
                continue;
            }
            std::string ent = s.substr(i + 1, semi - i - 1);
            unsigned long cp = 0;
            if (ent == "amp")
                cp = '&';
            else if (ent == "lt")
                cp = '<';
            else if (ent == "gt")
                cp = '>';
            else if (ent == "quot")
                cp = '"';
            else if (ent == "apos")
                cp = '\'';
            else if (ent == "nbsp")
                cp = 0xA0;
            else if (!ent.empty() && ent[0] == '#')
                cp = strtoul(ent.c_str() + (ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X') ? 2 : 1), nullptr,
                             ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X') ? 16 : 10);
            if (!cp)
            {
                out += s[i];
                continue;
            }
            // UTF-8 encode the code point
            if (cp < 0x80)
                out += (char)cp;
            else if (cp < 0x800)
            {
                out += (char)(0xC0 | (cp >> 6));
                out += (char)(0x80 | (cp & 0x3F));
            }
            else if (cp < 0x10000)
            {
                out += (char)(0xE0 | (cp >> 12));
                out += (char)(0x80 | ((cp >> 6) & 0x3F));
                out += (char)(0x80 | (cp & 0x3F));
            }
            else
            {
                out += (char)(0xF0 | (cp >> 18));
                out += (char)(0x80 | ((cp >> 12) & 0x3F));
                out += (char)(0x80 | ((cp >> 6) & 0x3F));
                out += (char)(0x80 | (cp & 0x3F));
            }
            i = semi;
        }
        return out;
    }

    std::vector<std::wstring> RssTitles(const std::string& xml, size_t max)
    {
        std::vector<std::wstring> out;
        size_t pos = 0;
        while (out.size() < max)
        {
            size_t item = xml.find("<item", pos);
            if (item == std::string::npos)
                break;
            size_t end = xml.find("</item>", item);
            if (end == std::string::npos)
                break;
            size_t t0 = xml.find("<title", item);
            if (t0 != std::string::npos && t0 < end)
            {
                t0 = xml.find('>', t0);
                size_t t1 = xml.find("</title>", t0);
                if (t0 != std::string::npos && t1 != std::string::npos && t1 < end)
                {
                    std::string t = xml.substr(t0 + 1, t1 - t0 - 1);
                    size_t c0 = t.find("<![CDATA[");
                    if (c0 != std::string::npos)
                    {
                        size_t c1 = t.find("]]>", c0);
                        t = t.substr(c0 + 9, (c1 == std::string::npos ? t.size() : c1) - c0 - 9);
                    }
                    t = Trim(DecodeEntities(t));
                    std::string clean; // collapse whitespace
                    for (char c : t)
                    {
                        if (c == '\n' || c == '\r' || c == '\t')
                            c = ' ';
                        if (c == ' ' && !clean.empty() && clean.back() == ' ')
                            continue;
                        clean += c;
                    }
                    if (!clean.empty())
                        out.push_back(Widen(clean));
                }
            }
            pos = end + 7;
        }
        return out;
    }

    void NewsService::Start(const Config::Settings& s)
    {
        Stop();
        m_Cfg = s;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Stop = false;
        }
        if (!s.TickerEnabled || !s.TickerNews)
            return;
        m_Thread = std::thread(&NewsService::Run, this);
    }

    void NewsService::Stop()
    {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Stop = true;
        }
        m_Cv.notify_all();
        if (m_Thread.joinable())
            m_Thread.join();
    }

    NewsSnapshot NewsService::Snapshot() const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return m_Data;
    }

    bool NewsService::FetchOnce(const Config::Settings& s)
    {
        if (!s.TickerEnabled || !s.TickerNews)
            return false;
        bool any = false;
        for (int l = 0; l < 2; ++l)
        {
            if (s.NewsUrl[l].empty())
                continue;
            Network::HttpResult r = Network::HttpGet(s.NewsUrl[l], {{L"User-Agent", L"DLMFlightBoard/1.0"}}, 30000);
            if (!r.Ok)
            {
                Log(L"news (%s): %s", l ? L"fr" : L"en", r.Error.c_str());
                continue;
            }
            auto titles = RssTitles(r.Body, 12);
            if (titles.empty())
                continue;
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Data.Headlines[l] = std::move(titles);
            m_Data.Updated = AppClock::RealNow();
            any = true;
        }
        return any;
    }

    void NewsService::Run()
    {
        for (;;)
        {
            bool ok = FetchOnce(m_Cfg);
            std::unique_lock<std::mutex> lock(m_Mutex);
            if (m_Cv.wait_for(lock, std::chrono::minutes(ok ? 15 : 5), [this]
                              { return m_Stop; }))
                return;
        }
    }
}
