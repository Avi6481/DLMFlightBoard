#include "Common.hpp"
#include "MapView.h"

#include "FileManager/Settings.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Map/Basemap.h"
#include "UI/Map/Projection.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Animation/Animation.h"

using namespace UI;

namespace View::Map
{
    static constexpr double PulseSeconds = 3.2;

    static std::unordered_map<std::string, float> s_Alpha; // each airport's fade, by code

    // The mine: a gold ring that pulses, with the runway drawn through it like an aerodrome
    // symbol on a chart.
    static void DrawHome(const Config::Airport& airport, D2D1_POINT_2F p)
    {
        const Style::StyleConfig& S = Style::Style;

        const float pulse = static_cast<float>(std::fmod(Core::g_Status.Now, PulseSeconds) / PulseSeconds);
        Core::Circle(p, 13.f + 30.f * pulse, Core::Color(S.Accent, 0.5f * (1.f - pulse)), 1.6f);

        Core::CircleFilled(p, 16, Core::Color(S.Accent, 0.10f));
        Core::CircleFilled(p, 12, Core::Color(S.Header, 0.9f));
        Core::Circle(p, 12, Core::Color(S.Accent), 2.0f);

        if (airport.RunwayTrueDeg >= 0)
        {
            const float angle = UI::Map::ScreenAngle(airport.Ll(), airport.RunwayTrueDeg) * static_cast<float>(Geo::Deg);
            const D2D1_POINT_2F half{std::sin(angle) * 18.f, -std::cos(angle) * 18.f};
            const D2D1_POINT_2F from{p.x - half.x, p.y - half.y};
            const D2D1_POINT_2F to{p.x + half.x, p.y + half.y};
            Core::Line(from, to, Core::Color(S.Header, 0.9f), 6.0f);
            Core::Line(from, to, Core::Color(S.Accent), 3.2f);
            Core::CircleFilled(p, 3.2f, Core::Color(S.Header));
        }
        else
            Core::CircleFilled(p, 4, Core::Color(S.Accent));

        Core::Text(Font::AirportHome, airport.City, p.x + 24, p.y + 2, Core::Color(S.Accent), Align::Left, 0.f, 1.5f);
        Core::Text(Font::AirportCode, Widen(airport.Code), p.x + 24, p.y + 19, Core::Color(S.TextSoft), Align::Left, 0.f, 1.2f);
    }

    static void DrawAirport(const Config::Airport& airport, D2D1_POINT_2F p, float alpha)
    {
        const Style::StyleConfig& S = Style::Style;

        Core::CircleFilled(p, 9, Core::Color(S.Header, 0.85f * alpha));
        Core::Circle(p, 7, Core::Color(S.Text, 0.9f * alpha), 1.8f);
        Core::CircleFilled(p, 2.6f, Core::Color(S.Text, alpha));

        Core::Text(Font::Airport, airport.City, p.x + 16, p.y + 2, Core::Color(S.Text, alpha), Align::Left, 0.f, 1.5f);
        Core::Text(Font::AirportCode, Widen(airport.Code), p.x + 16, p.y + 18, Core::Color(S.TextSoft, alpha), Align::Left, 0.f, 1.2f);
    }

    // Airports off the usual corridor (Moosonee, Toronto) fade in only while a flight goes there.
    void AirportsView()
    {
        const Config::Settings& settings = Config::g_Settings;
        const Config::Airport* home = settings.Home();

        for (const Config::Airport& airport : settings.Airports)
        {
            if (!airport.ShowOnMap)
                continue;

            const D2D1_POINT_2F p = UI::Map::Project(airport.Ll());
            if (home && airport.Code == home->Code)
            {
                DrawHome(airport, p);
                continue;
            }

            const float target = UI::Map::ShowAirport(airport) ? 1.f : 0.f;
            float& alpha = s_Alpha.try_emplace(airport.Code, target).first->second;
            alpha = Primed() ? Animation::Ease(alpha, target, Animation::g_AnimationStyle.PlaneFade) : target;
            if (alpha > 0.f)
                DrawAirport(airport, p, alpha);
        }
    }
}
