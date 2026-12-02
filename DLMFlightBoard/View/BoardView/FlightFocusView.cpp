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
    static constexpr float GapBelow = 12.f;
    static constexpr float MinArrivalHeight = 272.f;
    static constexpr float LandedHeight = 218.f;
    static constexpr float DepartureHeight = 190.f;
    static constexpr float HeightWithLastArrival = 180.f;
    static constexpr float HeightEmpty = 138.f;

    enum class Movement
    {
        Empty,
        Arrival,
        Departure
    };

    // What the card is showing. It lags the data on purpose: when the flight changes, the old one
    // fades out, the content swaps while invisible, and the new one fades in.
    struct CardState
    {
        InboundInfo Flight;
        NextFlight Departure;
        Movement Kind = Movement::Empty;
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

    void ResetFlightFocus()
    {
        s_Card.Init = false;
    }

    static void Update(const InboundInfo* flight, const NextFlight* departure)
    {
        const Animation::AnimationStyle& motion = Animation::g_AnimationStyle;
        const bool languageSwitched = Core::g_Status.LanguageSwitched;
        const double now = Core::g_Status.Now;
        CardState& card = s_Card;

        const Movement kind = flight ? Movement::Arrival : departure ? Movement::Departure : Movement::Empty;
        const std::string key = flight ? flight->Key : departure ? departure->Key : "none";
        const std::wstring status = flight ? Inbound::StageText(flight->Stage) : departure ? departure->Status : L"";
        const std::wstring countdown = flight && flight->Stage != 3 ? Inbound::Countdown(*flight, now)
                                      : departure && !departure->LaterDay ? departure->Countdown : L"";
        const Tone statusTone = flight ? Inbound::StageTone(flight->Stage) : departure ? departure->StatusTone : Tone::Neutral;
        const D2D1_COLOR_F statusColor = Style::ToneColor(statusTone);

        auto take = [&]()
        {
            card.Kind = kind;
            if (flight)
                card.Flight = *flight;
            if (departure)
                card.Departure = *departure;
            card.Key = key;
        };

        if (!card.Init)
        {
            card.Init = true;
            take();
            card.Alpha = 1.f;
            card.Rise = 0.f;
            card.Status = status;
            card.PreviousStatus.clear();
            card.StatusMix = 1.f;
            card.StatusColor = statusColor;
            card.Countdown.Set(countdown, true);
            card.Progress = flight ? static_cast<float>(flight->Progress) : -1.f;
        }
        else if (kind != card.Kind || key != card.Key)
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

        const Tone tone = card.Kind == Movement::Arrival ? Inbound::StageTone(card.Flight.Stage)
                        : card.Kind == Movement::Departure ? card.Departure.StatusTone : Tone::Neutral;
        card.StatusColor = Animation::EaseColor(card.StatusColor, Style::ToneColor(tone), motion.ToneFade);
        card.StatusMix = Animation::Ease(card.StatusMix, 1.f, motion.TextFade);

        if (card.Kind != Movement::Arrival || card.Flight.Progress < 0)
            card.Progress = -1.f;
        else if (card.Progress < 0)
            card.Progress = static_cast<float>(card.Flight.Progress);
        else
            card.Progress = Animation::Ease(card.Progress, static_cast<float>(card.Flight.Progress), motion.Progress);
    }

    static void DrawHeading(D2D1_RECT_F content, const wchar_t* title, uint32_t accent, bool pulse = false)
    {
        const CardState& card = s_Card;
        const float pillWidth = card.Status.empty() ? 0.f : std::max(152.f, Core::TextWidth(Font::Pill, card.Status, 1.4f) + 30.f);
        Core::Text(Font::HeroCount, title, content.left, content.top + 35.f, Core::Color(accent, card.Alpha), Align::Left,
                   content.right - content.left - pillWidth - 14.f);
        if (pillWidth > 0.f)
            Widgets::Pill({content.right - pillWidth, content.top + 13.f, content.right, content.top + 45.f}, card.Status, card.PreviousStatus,
                          card.StatusMix, card.StatusColor, pulse ? Widgets::PillPulse() : 0.f, card.Alpha, true);
        Core::HLine(content.left, content.right, content.top + 54.f, Core::Color(accent, 0.24f * card.Alpha));
    }

    static void DrawFlightDetails(D2D1_RECT_F content, const std::wstring& route, const std::wstring& flightLine, double at,
                                  const wchar_t* timeLabel, uint32_t accent, D2D1_COLOR_F countdownColor)
    {
        const Style::StyleConfig& style = Style::Style;
        const CardState& card = s_Card;
        const float width = content.right - content.left;
        const float top = content.top;
        const D2D1_COLOR_F accentColor = Core::Color(accent, card.Alpha);
        const D2D1_COLOR_F text = Core::Color(style.Text, card.Alpha);
        const D2D1_COLOR_F soft = Core::Color(style.TextSoft, card.Alpha);

        const std::wstring time = at > 0 ? FormatHHMM(at) : L"—";
        const float timeWidth = Core::Text(Font::HeroTime, time, content.right, top + 122.f, accentColor, Align::Right).width;
        const float clockWidth = std::max(timeWidth, Core::TextWidth(Font::HeroLabel, timeLabel, 1.f));
        Core::Text(Font::HeroLabel, timeLabel, content.right, top + 71.f, soft, Align::Right, width * 0.37f, 1.f);

        const float routeWidth = width - clockWidth - 34.f;
        const Font routeFont = Core::TextWidth(Font::HeroDest, route) <= routeWidth ? Font::HeroDest : Font::HeroDestSmall;
        Core::Text(routeFont, route, content.left, top + 117.f, text, Align::Left, routeWidth);

        const float maxCountdown = width * 0.51f;
        const Font countFont = Core::TextWidth(Font::HeroCount, card.Countdown.Text) <= maxCountdown ? Font::HeroCount : Font::HeroText;
        const float countdownWidth = std::min(Core::TextWidth(countFont, card.Countdown.Text), maxCountdown);
        Core::Text(countFont, card.Countdown.Visible(), content.right, top + 149.f, countdownColor, Align::Right, maxCountdown);
        Core::Text(Font::HeroText, flightLine, content.left, top + 148.f, soft, Align::Left, width - countdownWidth - 20.f);
    }

    static std::wstring FlightLine(const std::wstring& flight, const std::wstring& aircraft)
    {
        return aircraft.empty() ? flight : flight + L"  ·  " + aircraft;
    }

    static bool DepartureTimeChanged(const NextFlight& flight)
    {
        return !flight.LaterDay && flight.TimeTone != Tone::Muted && flight.TimeTone != Tone::Neutral && flight.SchedDep > 0 &&
               flight.EstDep > 0 && std::abs(flight.EstDep - flight.SchedDep) >= 60.0;
    }

    static void DrawDeparture(D2D1_RECT_F content)
    {
        const Style::StyleConfig& style = Style::Style;
        const CardState& card = s_Card;
        const NextFlight& flight = card.Departure;
        DrawHeading(content, Lang::T(L"Next Departure", L"Prochain départ"), style.Info, flight.Pulse);

        const bool scheduled = flight.LaterDay || flight.TimeTone == Tone::Muted || flight.TimeTone == Tone::Neutral;
        const wchar_t* label = flight.LaterDay ? flight.DayLabel.c_str()
                              : scheduled    ? Lang::T(L"Scheduled Departure", L"Départ prévu")
                                             : Lang::T(L"Estimated Departure", L"Départ estimé");
        const double time = scheduled && flight.SchedDep > 0 ? flight.SchedDep : flight.EstDep;
        const D2D1_COLOR_F countdownColor = flight.CountdownTone == Tone::Warn ? Style::ToneColor(Tone::Warn, card.Alpha)
                                                                              : Core::Color(style.Text, card.Alpha);
        DrawFlightDetails(content, flight.DestCity, FlightLine(flight.Flight, flight.Aircraft), time, label, style.Info, countdownColor);

        const bool revised = DepartureTimeChanged(flight);
        if (!revised && flight.AircraftText.empty())
            return;

        const float left = content.left;
        const float right = content.right;
        const float top = content.top;
        Core::HLine(left, right, top + 171.f, Core::Color(style.Border, card.Alpha));
        float baseline = top + 199.f;
        if (revised)
        {
            Core::Text(Font::HeroText, Lang::T(L"Scheduled ", L"Prévu à ") + FormatHHMM(flight.SchedDep), left, baseline,
                       Core::Color(style.TextSoft, card.Alpha), Align::Left, right - left);
            baseline += 28.f;
        }
        if (!flight.AircraftText.empty())
        {
            const Tone tone = flight.AircraftPhase == 4 ? Tone::Bad : flight.AircraftPhase == 3 ? Tone::Good : Tone::Info;
            const D2D1_COLOR_F color = Style::ToneColor(tone, card.Alpha);
            Widgets::Plane({left + 10.f, baseline - 7.f}, Widgets::PlaneHeading::Level, 0.55f, color);
            Core::Text(Font::HeroText, flight.AircraftText, left + 30.f, baseline, color, Align::Left, right - left - 30.f);
        }
    }

    static void DrawArrival(D2D1_RECT_F content)
    {
        const Style::StyleConfig& style = Style::Style;
        const CardState& card = s_Card;
        const InboundInfo& flight = card.Flight;
        const Config::Airport* home = Config::g_Settings.Home();
        const std::wstring homeCity = home ? home->City : L"";

        const bool arrived = flight.Stage == 3;
        const bool belowRadar = flight.Stage == 2;
        const wchar_t* label = !arrived        ? Lang::T(L"Estimated Arrival", L"Arrivée estimée")
                              : flight.Estimated ? Lang::T(L"Arrived About", L"Arrivé vers")
                                                 : Lang::T(L"Landed At", L"Posé à");
        DrawHeading(content, arrived ? Lang::T(L"Last Arrival", L"Dernière arrivée") : Lang::T(L"Incoming Flight", L"Vol à l'arrivée"),
                    style.Accent, flight.Stage == 1);
        DrawFlightDetails(content, Lang::T(L"From ", L"De ") + TitleCase(flight.FromCity), FlightLine(flight.Flight, flight.Aircraft),
                          flight.Eta, label, style.Accent, Core::Color(style.Text, card.Alpha));

        const float left = content.left;
        const float right = content.right;
        const float top = content.top;
        const float alpha = card.Alpha;
        const float detailsX = left + 30.f;
        Core::HLine(left, right, top + 167.f, Core::Color(style.Border, alpha));
        Widgets::Plane({left + 10.f, top + 188.f}, arrived ? Widgets::PlaneHeading::Level : Widgets::PlaneHeading::Descending, 0.55f,
                       Core::Color(style.Accent, alpha));
        Core::Text(Font::HeroText, Inbound::Position(flight), detailsX, top + 194.f, Core::Color(belowRadar ? style.Warn : style.Text, alpha),
                   Align::Left, right - detailsX);
        if (arrived)
            return;

        if (card.Progress >= 0.f)
        {
            const float barY = top + 215.f;
            Widgets::ProgressLarge(detailsX, right, barY, card.Progress, Core::Color(style.Accent), alpha, belowRadar);
            Core::Text(Font::Colhead, flight.FromCity, detailsX, barY + 19.f, Core::Color(style.TextSoft, alpha), Align::Left, 0.f, 1.2f);
            Core::Text(Font::Colhead, homeCity, right, barY + 19.f, Core::Color(style.TextSoft, alpha), Align::Right, 0.f, 1.2f);
        }

        const float footY = top + 254.f;
        const float footWidth = (right - left) * 0.48f;
        if (flight.Left > 0)
            Core::Text(Font::HeroLabel, Lang::T(L"Left ", L"Parti de ") + TitleCase(flight.FromCity) + Lang::T(L" around ", L" vers ") + FormatHHMM(flight.Left),
                       left, footY, Core::Color(style.TextSoft, alpha), Align::Left, footWidth, 1.f);
        if (belowRadar && flight.LastSeen > 0)
            Core::Text(Font::HeroLabel, Lang::T(L"Last seen ", L"Dernière position ") + FormatHHMM(flight.LastSeen), right, footY,
                       Core::Color(style.TextSoft, alpha), Align::Right, footWidth, 1.f);
    }

    static void DrawEmpty(D2D1_RECT_F content, const TodayItem* lastArrival)
    {
        const Style::StyleConfig& style = Style::Style;
        const float alpha = s_Card.Alpha;
        const float width = content.right - content.left;
        DrawHeading(content, Lang::T(L"Flight Activity", L"Activité aérienne"), style.Info);
        Core::Text(Font::HeroDestSmall, Lang::T(L"No Current Flight Listed", L"Aucun vol en cours affiché"), content.left, content.top + 105.f,
                   Core::Color(style.TextSoft, alpha), Align::Left, width);
        if (!lastArrival)
            return;

        const float baseline = content.top + 152.f;
        const std::wstring detail = lastArrival->Flight + Lang::T(L" from ", L" de ") + lastArrival->Place + L"  ·  " +
                                    (lastArrival->Estimated ? Lang::T(L"about ", L"vers ") : L"") + FormatHHMM(lastArrival->Time);
        const float labelWidth = Core::Text(Font::HeroLabel, Lang::T(L"Last Arrival", L"Dernière arrivée"), content.left, baseline,
                                           Core::Color(style.Accent, alpha), Align::Left, width * 0.35f, 1.f).width;
        Core::Text(Font::HeroText, detail, content.left + labelWidth + 18.f, baseline, Core::Color(style.TextSoft, alpha),
                   Align::Left, width - labelWidth - 18.f);
    }

    std::string_view FlightFocusView()
    {
        const ViewModel& board = BoardData::Current();
        const InboundInfo* flight = board.Inbound.empty() ? nullptr : &board.Inbound.front();
        const bool departureSoon = !board.Next.LaterDay && board.Next.EstDep - Core::g_Status.Now <= Config::g_Settings.NightWakeBeforeMin * 60.0;
        const NextFlight* departure = nullptr;
        if (board.Next.Valid && (!flight || (flight->Stage == 3 && departureSoon)))
        {
            const auto row = std::find_if(board.Departures.begin(), board.Departures.end(), [&](const BoardRow& item)
            {
                return item.Key == board.Next.Key;
            });
            if (row == board.Departures.end() || !row->Done)
            {
                departure = &board.Next;
                flight = nullptr;
            }
        }
        Update(flight, departure);

        const auto last = std::find_if(board.Today.begin(), board.Today.end(), [](const TodayItem& item)
        {
            return item.Arrival;
        });
        const TodayItem* lastArrival = last != board.Today.end() ? &*last : nullptr;
        float height = lastArrival ? HeightWithLastArrival : HeightEmpty;
        if (s_Card.Kind == Movement::Arrival)
            height = s_Card.Flight.Stage == 3 ? LandedHeight : std::max(MinArrivalHeight, Style::Layout.HeroHeight);
        else if (s_Card.Kind == Movement::Departure)
            height = DepartureHeight + (DepartureTimeChanged(s_Card.Departure) ? 32.f : 0.f) + (!s_Card.Departure.AircraftText.empty() ? 32.f : 0.f);

        const float available = Widgets::Remaining();
        if (available <= 0.f)
            return {};
        s_Height = Core::g_Status.Primed ? Animation::Ease(s_Height, height, Animation::g_AnimationStyle.RowGlide) : height;
        const Widgets::WidgetData row = Widgets::Begin(std::min(s_Height, available));
        Widgets::Space(GapBelow);
        const D2D1_RECT_F rect{row.X, row.Y, row.Right(), row.Bottom()};

        const Style::StyleConfig& style = Style::Style;
        const uint32_t accent = s_Card.Kind == Movement::Arrival ? style.Accent : style.Info;
        Widgets::Card(rect, Core::Color(style.PanelLight), Core::Color(accent), 1.f, true);
        const D2D1_RECT_F content{rect.left + PaddingX, Core::Snap(rect.top + s_Card.Rise), rect.right - PaddingX, rect.bottom};
        Core::PushClip(rect);
        if (s_Card.Kind == Movement::Arrival)
            DrawArrival(content);
        else if (s_Card.Kind == Movement::Departure)
            DrawDeparture(content);
        else
            DrawEmpty(content, lastArrival);
        Core::PopClip();

        return s_Card.Kind == Movement::Departure ? std::string_view(s_Card.Departure.Key) : std::string_view();
    }
}
