#include "Common.hpp"
#include "Inbound.h"

#include "Functions/FlightFeatures/Tracker/FlightText.h"
#include "UI/Core/Units.h"

namespace Features::Flights::Inbound
{
    std::wstring StageText(int stage)
    {
        switch (stage)
        {
            case 1:
                return Lang::T(L"ON APPROACH", L"EN APPROCHE");
            case 2:
                return Lang::T(L"BELOW RADAR", L"HORS RADAR");
            case 3:
                return Lang::T(L"ARRIVED", L"ARRIVÉ");
            default:
                return Lang::T(L"EN ROUTE", L"EN ROUTE");
        }
    }

    Tone StageTone(int stage)
    {
        if (stage == 2)
            return Tone::Warn;

        return stage == 0 ? Tone::Info : Tone::Good;
    }

    std::wstring Countdown(const InboundInfo& flight, double now)
    {
        if (flight.Stage == 3)
            return (flight.Estimated ? Lang::T(L"ARRIVED ABOUT ", L"ARRIVÉ VERS ") : Lang::T(L"LANDED ", L"POSÉ À ")) + FormatHHMM(flight.Eta);

        double mins = (flight.Eta - now) / 60.0;
        if (mins <= 0.5)
            return Lang::T(L"LANDING NOW", L"ATTERRISSAGE");

        int m = static_cast<int>(std::ceil(mins));
        wchar_t text[64];
        if (m >= 60)
            swprintf_s(text, Lang::T(L"LANDS IN %dH %02dM", L"ATTERRIT DANS %d H %02d"), m / 60, m % 60);
        else if (flight.Estimated)
            swprintf_s(text, Lang::T(L"LANDS IN ABOUT %d MIN", L"ATTERRIT DANS ENV. %d MIN"), m);
        else
            swprintf_s(text, Lang::T(L"LANDS IN %d MIN", L"ATTERRIT DANS %d MIN"), m);

        return text;
    }

    std::wstring Position(const InboundInfo& flight)
    {
        const Config::Airport* home = Config::g_Settings.Home();

        if (flight.Stage == 3)
            return Lang::T(L"At ", L"À ") + TitleCase(home ? home->City : L"");

        if (flight.Stage == 2)
            return Lang::T(L"Below radar coverage near the strip · estimated", L"Hors couverture radar près de la piste · estimé");

        if (flight.DistNm < 0)
            return L"";

        // Passengers' units: km and km/h (feet stay - that's how altitude is said in Canada).
        return std::to_wstring(UI::Units::KmFromNm(flight.DistNm)) + Lang::T(L" km away", L" km") + L"  ·  " + FormatAltitude(flight.AltFt) +
               L"  ·  " + std::to_wstring(UI::Units::KmhFromKnots(flight.GsKt)) + L" km/h";
    }
}
