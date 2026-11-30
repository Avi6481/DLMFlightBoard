#include "Common.hpp"
#include "FeedStatus.h"

#include "FileManager/Settings.h"
#include "Functions/FlightFeatures/Provider/AeroApi.h"
#include "Functions/FlightFeatures/Traffic/Traffic.h"
#include "Functions/RoadFeatures/Conditions/Conditions.h"

namespace Features::Flights::FeedStatus
{
    Line Current(double now)
    {
        Line line;
        const FeedHealth health = Traffic::Health();

        if (health.Demo)
        {
            line.Text = Lang::T(L"DEMO  ·  REPLAY OF A RECORDED DAY", L"DÉMO  ·  REPRISE D'UNE JOURNÉE RÉELLE");
            line.Tone = Tone::Warn;
            return line;
        }

        if (Config::g_Settings.Feeds.empty())
        {
            line.Text = Lang::T(L"NO LIVE FEED CONFIGURED", L"AUCUNE SOURCE EN DIRECT CONFIGURÉE");
            line.Tone = Tone::Bad;
            return line;
        }

        if (health.LastOk <= 0)
        {
            line.Text = health.Error.empty() ? std::wstring(Lang::T(L"CONNECTING TO LIVE TRACKING…", L"CONNEXION AU SUIVI EN DIRECT…"))
                                             : Lang::T(L"TRACKING OFFLINE  ·  ", L"SUIVI HORS LIGNE  ·  ") + health.Error;
            line.Tone = health.Error.empty() ? Tone::Neutral : Tone::Bad;
            return line;
        }

        double age = now - health.LastOk;
        if (age < Traffic::StaleAfterSec())
        {
            line.Text = std::wstring(Lang::T(L"LIVE  ·  ", L"EN DIRECT  ·  ")) + Lang::T(L"", L"IL Y A ") + std::to_wstring(static_cast<int>(std::max(0.0, age))) +
                        Lang::T(L" S AGO", L" S");
            line.Tone = Tone::Good;
            line.Pulse = true;
            return line;
        }

        int mins = static_cast<int>(age / 60);
        line.Text = Lang::T(L"TRACKING DELAYED  ·  LAST UPDATE ", L"SUIVI EN RETARD  ·  DERNIÈRE MISE À JOUR IL Y A ") +
                    (mins > 0 ? std::to_wstring(mins) + Lang::T(L" MIN AGO", L" MIN") : std::to_wstring(static_cast<int>(age)) + Lang::T(L" S AGO", L" S"));
        line.Tone = age > 600 ? Tone::Bad : Tone::Warn;
        return line;
    }

    std::wstring Attribution()
    {
        const FeedHealth health = Traffic::Health();
        const AeroApiHealth aero = AeroApi::Health();

        std::wstring text = Lang::T(L"MAP NATURAL EARTH", L"CARTE NATURAL EARTH");
        if (!health.Demo && !Config::g_Settings.Feeds.empty())
            text += L"  ·  ADS-B " + (health.Source.empty() ? std::wstring(L"FEED") : health.Source) + L" (ODBL)";

        if (Roads::Conditions::Latest.Updated > 0)
            text += Lang::T(L"  ·  ROADS ONTARIO 511", L"  ·  ROUTES ONTARIO 511");

        if (aero.Enabled)
        {
            if (!aero.Error.empty())
                text += L"  ·  " + aero.Error;
            else if (aero.LastOk > 0)
                text += L"  ·  FLIGHTAWARE " + FormatHHMM(aero.LastOk);
        }

        return text;
    }
}
