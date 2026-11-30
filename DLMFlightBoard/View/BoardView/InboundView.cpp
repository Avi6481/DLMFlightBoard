#include "Common.hpp"
#include "BoardView.h"

#include "FileManager/Settings.h"
#include "Functions/FlightFeatures/Board/BoardData.h"
#include "Functions/FlightFeatures/Board/Inbound.h"
#include "Functions/FlightFeatures/Tracker/FlightText.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Layout.h"
#include "UI/Style/Style.h"
#include "UI/Style/Tones.h"
#include "UI/Widgets/Animation/Animation.h"
#include "UI/Widgets/Card/Card.h"
#include "UI/Widgets/Core/Widget.h"
#include "UI/Widgets/Pill/Pill.h"
#include "UI/Widgets/Plane/Plane.h"
#include "UI/Widgets/Progress/Progress.h"

using namespace UI;
using namespace Features::Flights;

namespace View::Board
{
    using Features::Tone;

    static constexpr float PaddingX = 30.f;
    static constexpr float GapBelow = 20.f;
    static constexpr float HeightWithLastArrival = 250.f; // nothing on the way, but something landed today
    static constexpr float HeightEmpty = 186.f;

    // What the card is showing. It lags the data on purpose: when the flight changes, the old one
    // fades out, the content swaps while invisible, and the new one fades in.
    struct CardState
    {
        InboundInfo Flight;
        bool HasFlight = false;
        bool Init = false;
        std::string Key;

        float Alpha = 0.f;
        float Rise = 0.f;
        D2D1_COLOR_F StatusColor{};
        std::wstring Status;
        std::wstring PreviousStatus;
        float StatusMix = 1.f;
        Animation::TypewriterState Countdown;
        float Progress = -1.f;
    };

    static CardState s_Card;
    static float s_Height = 0.f;

    void ResetInbound()
    {
        s_Card.Init = false;
    }

    static void Update(const InboundInfo* flight)
    {
        const Animation::AnimationStyle& motion = Animation::g_AnimationStyle;
        const bool languageSwitched = Core::g_Status.LanguageSwitched;
        const double now = Core::g_Status.Now;
        CardState& card = s_Card;

        const std::string key = flight ? flight->Key : "none";
        const std::wstring status = flight ? Inbound::StageText(flight->Stage) : L"";
        const std::wstring countdown = flight ? Inbound::Countdown(*flight, now) : L"";
        const D2D1_COLOR_F statusColor = Style::ToneColor(flight ? Inbound::StageTone(flight->Stage) : Tone::Neutral);

        auto take = [&]()
        {
            card.HasFlight = flight != nullptr;
            if (flight)
                card.Flight = *flight;
            card.Key = key;
        };

        if (!card.Init)
        {
            card.Init = true;
            take();
            card.Alpha = 1.f;
            card.Rise = 0.f;
            card.Status = status;
            card.StatusColor = statusColor;
            card.Countdown.Set(countdown, true);
            card.Progress = flight ? static_cast<float>(flight->Progress) : -1.f;
        }
        else if (key != card.Key)
        {
            card.Alpha = Animation::Ease(card.Alpha, 0.f, motion.RowFade * 1.5f);
            if (card.Alpha < 0.03f)
            {
                take();
                card.Alpha = 0.f;
                card.Rise = motion.EntranceRise;
                card.Status = status;
                card.PreviousStatus.clear();
                card.StatusMix = 1.f;
                card.StatusColor = statusColor;
                card.Countdown = Animation::TypewriterState();
                card.Countdown.Set(countdown);
                card.Progress = flight ? static_cast<float>(flight->Progress) : -1.f;
            }
        }
        else
        {
            if (status != card.Status && !languageSwitched)
            {
                card.PreviousStatus = card.Status;
                card.StatusMix = 0.f;
            }
            card.Status = status;
            take();
            card.Alpha = Animation::Ease(card.Alpha, 1.f, motion.RowFade);
            card.Rise = Animation::Ease(card.Rise, 0.f, motion.RowFade);
            card.Countdown.Set(countdown, languageSwitched);
        }

        const Tone tone = card.HasFlight ? Inbound::StageTone(card.Flight.Stage) : Tone::Neutral;
        card.StatusColor = Animation::EaseColor(card.StatusColor, Style::ToneColor(tone), motion.ToneFade);
        card.StatusMix = Animation::Ease(card.StatusMix, 1.f, motion.TextFade);

        if (!card.HasFlight || card.Flight.Progress < 0)
            card.Progress = -1.f;
        else if (card.Progress < 0)
            card.Progress = static_cast<float>(card.Flight.Progress);
        else
            card.Progress = Animation::Ease(card.Progress, static_cast<float>(card.Flight.Progress), motion.Progress);
    }

    // No flights on the way
    // A flight shows up here as soon as it takes off for Detour Lake.
    // ─────────────────────────────────────────────────────────────
    // ✈ LAST ARRIVAL      PAG 4330 from North Bay · about 10:22
    static void DrawNothingOnTheWay(float left, float right, float top, float alpha, const std::wstring& home)
    {
        const Style::StyleConfig& S = Style::Style;

        Core::Text(Font::HeroDestSmall, Lang::T(L"No flights on the way", L"Aucun vol en route"), left, top + 110, Core::Color(S.TextSoft, alpha));
        Core::Text(Font::HeroText,
                   Lang::T(L"A flight shows up here as soon as it takes off for ", L"Un vol s'affiche ici dès qu'il décolle vers ") + TitleCase(home) + L".",
                   left, top + 150, Core::Color(S.TextDisabled, alpha), Align::Left, right - left);

        for (const TodayItem& item : BoardData::Current().Today)
        {
            if (!item.Arrival)
                continue;

            Core::HLine(left, right, top + 176, Core::Color(S.Border, 0.5f * alpha));
            Widgets::Plane({left + 10, top + 210}, Widgets::PlaneHeading::Descending, 0.6f, Core::Color(S.Accent), false, false, alpha);
            Core::Text(Font::HeroLabel, Lang::T(L"LAST ARRIVAL", L"DERNIÈRE ARRIVÉE"), left + 30, top + 215, Core::Color(S.Accent, alpha), Align::Left, 0.f, 2.5f);
            Core::Text(Font::HeroText,
                       item.Flight + Lang::T(L" from ", L" de ") + item.Place + L"  ·  " + (item.Estimated ? Lang::T(L"about ", L"vers ") : L"") + FormatHHMM(item.Time),
                       left + 230, top + 215, Core::Color(S.TextSoft, alpha), Align::Left, right - left - 230);
            break;
        }
    }

    // ON ITS WAY TO DETOUR LAKE                          [ EN ROUTE ]
    // FROM TIMMINS                                            15:01
    // PAG 4120 · Dash 8-300                         LANDS IN 22 MIN
    // ─────────────────────────────────────────────────────────────
    // ✈ 156 km away · 15,000 FT · 429 km/h
    //   ━━━━━━━━━✈───────────────────────────────────────────────●
    //   TIMMINS                                        DETOUR LAKE
    // LEFT TIMMINS AROUND 14:31
    static void DrawCard(D2D1_RECT_F rect)
    {
        const Style::StyleConfig& S = Style::Style;
        const CardState& card = s_Card;
        const InboundInfo& flight = card.Flight;

        const Config::Airport* homeAirport = Config::g_Settings.Home();
        const std::wstring home = homeAirport ? homeAirport->City : L"";

        const float alpha = card.Alpha;
        const float left = rect.left + PaddingX;
        const float right = rect.right - PaddingX;
        const float top = Core::Snap(rect.top + card.Rise);

        Widgets::Card(rect, Core::Color(S.PanelLight), Core::Color(S.Accent), 1.f, true);
        Core::Text(Font::HeroLabel, Lang::T(L"ON ITS WAY TO ", L"EN ROUTE VERS ") + home, left, top + 40, Core::Color(S.TextDisabled, alpha), Align::Left, 0.f, 3.f);

        if (!card.HasFlight)
        {
            DrawNothingOnTheWay(left, right, top, alpha, home);
            return;
        }

        const float pulse = flight.Stage == 1 ? Widgets::PillPulse() : 0.f;
        Widgets::Pill({right - 178, top + 16, right, top + 52}, card.Status, card.PreviousStatus, card.StatusMix, card.StatusColor, pulse, alpha, true);

        // from where, and when it touches down
        const std::wstring from = Lang::T(L"FROM ", L"DE ") + flight.FromCity;
        const std::wstring time = FormatHHMM(flight.Eta);
        const float fromWidth = right - left - Core::TextWidth(Font::HeroTime, time) - 40;
        const Font fromFont = Core::TextWidth(Font::HeroDest, from, 2.f) > fromWidth ? Font::HeroDestSmall : Font::HeroDest;
        Core::Text(fromFont, from, left, top + 112, Core::Color(S.Text, alpha), Align::Left, fromWidth, 2.f);
        Core::Text(Font::HeroTime, time, right, top + 116, Core::Color(S.Text, alpha), Align::Right);

        const std::wstring flightLine = flight.Flight + (flight.Aircraft.empty() ? L"" : L"  ·  " + flight.Aircraft);
        Core::Text(Font::HeroText, flightLine, left, top + 150, Core::Color(S.TextSoft, alpha), Align::Left, right - left - 340);
        Core::Text(Font::HeroCount, card.Countdown.Visible(), right, top + 151, Core::Color(S.Text, alpha), Align::Right, 0.f, 1.f);
        Core::HLine(left, right, top + 176, Core::Color(S.Border, 0.5f * alpha));

        // where it is right now
        const float textX = left + 34;
        const bool arrived = flight.Stage == 3;
        const bool belowRadar = flight.Stage == 2;
        Widgets::Plane({left + 10, top + 210}, arrived ? Widgets::PlaneHeading::Level : Widgets::PlaneHeading::Climbing, 0.6f, Core::Color(S.Accent), false, false, alpha);
        Core::Text(Font::HeroText, Inbound::Position(flight), textX, top + 215, Core::Color(belowRadar ? S.Warn : S.Text, alpha), Align::Left, right - textX);

        if (!arrived && card.Progress >= 0)
        {
            const float barY = top + 242;
            Widgets::ProgressLarge(textX, right, barY, card.Progress, Core::Color(S.Accent), alpha, belowRadar);
            Core::Text(Font::Colhead, flight.FromCity, textX, barY + 20, Core::Color(S.TextDisabled, alpha), Align::Left, 0.f, 1.5f);
            Core::Text(Font::Colhead, home, right, barY + 20, Core::Color(S.TextDisabled, alpha), Align::Right, 0.f, 1.5f);
        }

        // when it left, and how fresh the position is (only worth saying when it's an estimate)
        const float footY = top + 292;
        if (flight.Left > 0)
            Core::Text(Font::HeroLabel, Lang::T(L"LEFT ", L"PARTI DE ") + flight.FromCity + Lang::T(L" AROUND ", L" VERS ") + FormatHHMM(flight.Left), left, footY,
                       Core::Color(S.TextDisabled, alpha), Align::Left, 0.f, 2.5f);
        if (belowRadar && flight.LastSeen > 0)
            Core::Text(Font::HeroLabel, Lang::T(L"LAST SEEN ", L"DERNIÈRE POSITION ") + FormatHHMM(flight.LastSeen), right, footY, Core::Color(S.TextSoft, alpha),
                       Align::Right, 0.f, 2.f);
    }

    // The main card: the flight on its way to the mine, where it's coming from, and when it
    // touches down. All live tracking; when it's under radar coverage near the strip it says so.
    void InboundView()
    {
        const ViewModel& board = BoardData::Current();
        const InboundInfo* flight = board.Inbound.empty() ? nullptr : &board.Inbound[0];

        // The card is shorter when nothing is on the way (and glides between the sizes).
        const bool landedToday = std::any_of(board.Today.begin(), board.Today.end(), [](const TodayItem& item)
                                             { return item.Arrival; });
        float height = HeightEmpty;
        if (flight)
            height = Style::Layout.HeroHeight;
        else if (landedToday)
            height = HeightWithLastArrival;
        s_Height = Core::g_Status.Primed ? Animation::Ease(s_Height, height, Animation::g_AnimationStyle.RowGlide) : height;

        Update(flight);

        const Widgets::WidgetData row = Widgets::Begin(s_Height);
        Widgets::Space(GapBelow);
        DrawCard({row.X, row.Y, row.Right(), row.Y + Core::Snap(s_Height)});
    }
}
