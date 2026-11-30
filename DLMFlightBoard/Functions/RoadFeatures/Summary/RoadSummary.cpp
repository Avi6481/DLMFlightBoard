#include "Common.hpp"
#include "RoadSummary.h"

namespace Features::Roads::Summary
{
    static int Language()
    {
        return Lang::Fr() ? 1 : 0;
    }

    static std::wstring WithoutFrom(std::wstring where)
    {
        for (const wchar_t* prefix : {L"From ", L"De ", L"Du "})
            if (where.rfind(prefix, 0) == 0)
                where = where.substr(wcslen(prefix));

        return where;
    }

    bool HasIncident(const RoadStatus& road)
    {
        return !road.Incident[Language()].empty() && road.Level < 4;
    }

    std::wstring Place(std::wstring where)
    {
        const bool french = Lang::Fr();
        where = WithoutFrom(where);

        size_t to = where.find(french ? L" à " : L" to ");
        if (to != std::wstring::npos)
            where = where.substr(0, to) + L" – " + where.substr(to + (french ? 3 : 4));

        return where;
    }

    Headline HeadlineOf(const RoadStatus& road, bool worstSectionNamed)
    {
        const int language = Language();
        const bool french = language == 1;
        Headline headline;

        if (HasIncident(road))
        {
            // A collision leads the card; the surface report moves to the second line.
            const std::wstring& incident = road.Incident[language];
            size_t on = incident.find(french ? L" sur " : L" on ");
            headline.Head = on != std::wstring::npos && on < 28 ? incident.substr(0, on) : std::wstring(Lang::T(L"Incident", L"Incident"));
            if (!headline.Head.empty())
                CharUpperBuffW(&headline.Head[0], 1); // 511's French text starts in lower case

            size_t at = incident.rfind(french ? L" à " : L" at ");
            headline.Note1 = at != std::wstring::npos ? incident.substr(at + (french ? 3 : 4)) : incident;
            headline.Note2 = Lang::T(L"Road: ", L"Chaussée : ") + Lang::Lower(road.Cond[language]);
            return headline;
        }

        headline.Head = road.Level < 0 ? std::wstring(Lang::T(L"No report", L"Aucun rapport")) : road.Cond[language];
        if (road.Level >= 2 && !road.Where[language].empty() && !worstSectionNamed)
            headline.Note1 = WithoutFrom(road.Where[language]);

        if (road.Drifting)
            headline.Note2 = Lang::T(L"Drifting snow", L"Poudrerie");
        else if (road.PoorVisibility)
            headline.Note2 = Lang::T(L"Low visibility", L"Visibilité réduite");

        return headline;
    }

    std::wstring Length(const RoadStatus& road)
    {
        if (road.Km <= 5)
            return L"";

        int km = static_cast<int>(std::lround(road.Km / 10.0)) * 10;
        return L"≈ " + std::to_wstring(km) + L" km";
    }
}
