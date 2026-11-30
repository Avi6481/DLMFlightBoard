#include "Common.hpp"
#include "TickerItems.h"

#include "FileManager/Settings.h"
#include "Functions/NewsFeatures/Headlines/Headlines.h"
#include "Functions/RoadFeatures/Conditions/Conditions.h"
#include "Functions/WeatherFeatures/Alerts/Alerts.h"

namespace Features::News::Ticker
{
    static std::vector<Item> AlertItems()
    {
        const Roads::RoadSnapshot& roads = Roads::Conditions::Latest;
        const int language = Lang::Fr() ? 1 : 0;
        std::vector<Item> alerts;

        for (const auto& alert : roads.Alerts)
            alerts.push_back({Lang::T(L"ROADS", L"ROUTES"), alert.Text[language], alert.Closure ? Tone::Bad : Tone::Warn});

        for (const auto& alert : Weather::Alerts::Active)
        {
            if (alert.Airports.empty())
                continue;

            std::wstring text = Weather::Alerts::NameOf(alert) + L"  ·  " + Weather::Alerts::AreaOf(alert);
            if (alert.Ends > 0)
                text += Lang::T(L"  ·  until ", L"  ·  jusqu'à ") + FormatHHMM(alert.Ends);
            alerts.push_back({Lang::T(L"WEATHER", L"MÉTÉO"), text, Weather::Alerts::ToneOf(alert)});
        }

        if (alerts.empty() && !roads.Routes.empty())
            alerts.push_back({Lang::T(L"ROADS", L"ROUTES"),
                              Lang::T(L"No closures or collisions on the roads home right now", L"Aucune fermeture ni collision sur les routes du retour pour l'instant"),
                              Tone::Good});

        return alerts;
    }

    static std::vector<Item> NewsItems()
    {
        const int language = Lang::Fr() ? 1 : 0;
        std::vector<Item> news;

        if (Config::g_Settings.TickerNews)
            for (const auto& headline : Headlines::Latest.Headlines[language])
                news.push_back({Config::g_Settings.NewsSource[language], headline, Tone::Accent});

        return news;
    }

    std::vector<Item> Items()
    {
        std::vector<Item> alerts = AlertItems();
        std::vector<Item> news = NewsItems();

        if (news.empty())
            return alerts;

        // Alerts lead and keep coming back: every other item while something is happening on the
        // roads home, every third otherwise.
        const size_t every = Roads::Conditions::Latest.Alerts.empty() ? 3 : 2;
        std::vector<Item> items;
        size_t nextAlert = 0;
        for (size_t i = 0; i < news.size(); ++i)
        {
            if (i % (every - 1) == 0 && !alerts.empty())
                items.push_back(alerts[nextAlert++ % alerts.size()]);
            items.push_back(news[i]);
        }

        while (nextAlert < alerts.size())
            items.push_back(alerts[nextAlert++]);

        return items;
    }
}
