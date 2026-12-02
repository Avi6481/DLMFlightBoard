#include "Common.hpp"
#include "DebugView.h"

#include "FileManager/Settings.h"
#include "Functions/Features.h"
#include "Functions/FlightFeatures/Provider/FlightAwareWeb.h"
#include "Functions/FlightFeatures/Tracker/Tracker.h"
#include "Functions/FlightFeatures/Traffic/Traffic.h"
#include "Functions/NewsFeatures/Headlines/Headlines.h"
#include "Functions/RoadFeatures/Conditions/Conditions.h"
#include "Functions/WeatherFeatures/Alerts/Alerts.h"
#include "Functions/WeatherFeatures/Metars/Metars.h"
#include "Functions/WeatherFeatures/Mine/MineWeather.h"
#include "Main/Window.h"
#include "UI/Render.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Layout.h"
#include "UI/Style/Style.h"
#include "View/QuietView/QuietView.h"

using namespace UI;
using namespace Features::Flights;

namespace View::Debug
{
    static const float Left = 40, Top = 140, Width = 860, LineHeight = 22, Padding = 14;
    static const float ButtonHeight = 30, ButtonGap = 8;

    static bool s_Hidden = false;

    struct Button
    {
        const wchar_t* Label;
        WPARAM Key;
        void (*Action)();
        bool (*On)() = nullptr; // lit while this is in use
    };

    static void CheckAll()
    {
        FlightAwareWeb::CheckNow();
        Traffic::CheckNow();
    }

    static void CheckFlightAware()
    {
        FlightAwareWeb::CheckNow();
    }

    static void CheckAdsb()
    {
        Traffic::CheckNow();
    }

    static void ToggleTrace()
    {
        bool& trace = Config::g_Settings.FlightawareWeb.Trace;
        trace = !trace;
        Log(L"trace log %s", trace ? L"on" : L"off");
    }

    static bool TraceOn()
    {
        return Config::g_Settings.FlightawareWeb.Trace;
    }

    static void ToggleHidden()
    {
        s_Hidden = !s_Hidden;
    }

    static void CheckWeather()
    {
        Features::Weather::Metars::CheckNow();
        Features::Weather::Mine::CheckNow();
        Features::Weather::Alerts::CheckNow();
    }

    static void CheckRoads()
    {
        Features::Roads::Conditions::CheckNow();
    }

    static void CheckNews()
    {
        Features::News::Headlines::CheckNow();
    }

    static void ScreenAuto()
    {
        ForceScreen(Screen::Auto);
    }

    static void ScreenBoard()
    {
        ForceScreen(Screen::Board);
    }

    static void ScreenQuiet()
    {
        ForceScreen(Screen::Quiet);
    }

    static void ScreenNight()
    {
        ForceScreen(Screen::Night);
    }

    static bool ScreenIsAuto() { return ForcedScreen() == Screen::Auto; }
    static bool ScreenIsBoard() { return ForcedScreen() == Screen::Board; }
    static bool ScreenIsQuiet() { return ForcedScreen() == Screen::Quiet; }
    static bool ScreenIsNight() { return ForcedScreen() == Screen::Night; }

    // Language: the settings.json choice, or one forced from here.
    static void LanguageSetting() { ForceLanguage(""); }
    static void LanguageEn() { ForceLanguage("en"); }
    static void LanguageFr() { ForceLanguage("fr"); }
    static void LanguageAlternate() { ForceLanguage("alternate"); }
    static bool LanguageIsSetting() { return ForcedLanguage().empty(); }
    static bool LanguageIsEn() { return ForcedLanguage() == "en"; }
    static bool LanguageIsFr() { return ForcedLanguage() == "fr"; }
    static bool LanguageIsAlternate() { return ForcedLanguage() == "alternate"; }

    static const wchar_t* ScreenName(Screen screen)
    {
        switch (screen)
        {
        case Screen::Board:
            return L"board";
        case Screen::Quiet:
            return L"quiet";
        case Screen::Night:
            return L"night";
        default:
            return L"auto";
        }
    }

    // V steps through them: auto, board, quiet, night.
    static void NextScreen()
    {
        ForceScreen(static_cast<Screen>((static_cast<int>(ForcedScreen()) + 1) % 4));
    }

    struct Row
    {
        const wchar_t* Label; // drawn before the buttons, or empty
        std::vector<Button> Buttons;
    };

    static const std::vector<Row> s_Rows = {
        {L"",
         {{L"Check flights  [R]", 'R', CheckAll},
          {L"FlightAware now  [F]", 'F', CheckFlightAware},
          {L"ADS-B now  [A]", 'A', CheckAdsb},
          {L"Trace log  [T]", 'T', ToggleTrace, TraceOn},
          {L"Hide  [D]", 'D', ToggleHidden}}},
        {L"Screen",
         {{L"Auto  [1]", '1', ScreenAuto, ScreenIsAuto},
          {L"Board  [2]", '2', ScreenBoard, ScreenIsBoard},
          {L"Quiet  [3]", '3', ScreenQuiet, ScreenIsQuiet},
          {L"Night  [4]", '4', ScreenNight, ScreenIsNight}}},
        {L"Language",
         {{L"Setting  [5]", '5', LanguageSetting, LanguageIsSetting},
          {L"English  [6]", '6', LanguageEn, LanguageIsEn},
          {L"Français  [7]", '7', LanguageFr, LanguageIsFr},
          {L"Alternate  [8]", '8', LanguageAlternate, LanguageIsAlternate}}},
        {L"Refresh",
         {{L"Weather  [W]", 'W', CheckWeather},
          {L"Roads  [O]", 'O', CheckRoads}, // at most once a minute (511's limit)
          {L"News  [N]", 'N', CheckNews},
          {L"Next story  [S]", 'S', View::Quiet::NextStory}}},
    };

    // Window pixels -> canvas DIPs (the canvas is always 1080 high).
    static bool ToCanvas(POINT p, D2D1_POINT_2F& out)
    {
        RECT rc;
        if (!Main::Window::Handle || !GetClientRect(Main::Window::Handle, &rc) || rc.bottom <= 0)
            return false;
        float scale = Core::g_Status.Height / static_cast<float>(rc.bottom);
        out = {p.x * scale, p.y * scale};
        return true;
    }

    static bool Inside(D2D1_POINT_2F p, const D2D1_RECT_F& r)
    {
        return p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom;
    }

    static std::wstring Seconds(double s)
    {
        if (s < 0)
            return L"-";
        if (s < 120)
            return std::to_wstring((int)std::lround(s)) + L" s";
        return std::to_wstring((int)(s / 60)) + L" min " + std::to_wstring((int)std::fmod(s, 60)) + L" s";
    }

    static std::vector<std::pair<std::wstring, uint32_t>> Lines(double now)
    {
        const Style::StyleConfig& S = Style::Style;
        std::vector<std::pair<std::wstring, uint32_t>> lines;

        wchar_t clock[32];
        double local = now - LocalEpoch(LocalDateOf(now), 0);
        swprintf_s(clock, L"%02d:%02d:%02d", (int)(local / 3600), (int)std::fmod(local / 60, 60), (int)std::fmod(local, 60));
        const std::string& language = ForcedLanguage().empty() ? Config::g_Settings.Language : ForcedLanguage();
        lines.push_back({L"DEBUG  " + std::wstring(clock) + (Config::g_Settings.FlightawareWeb.Trace ? L"  ·  trace log on" : L"  ·  trace log off") +
                             L"  ·  screen " + ScreenName(ForcedScreen()) + (ForcedScreen() == Screen::Auto ? L"" : L" (forced)  [V] next") +
                             L"  ·  language " + Widen(language) + (ForcedLanguage().empty() ? L"" : L" (forced)"),
                         S.Accent});

        const Traffic::Pace pace = Traffic::CurrentPace();
        lines.push_back({L"Pace  " + std::wstring(Traffic::PaceName(pace)) + L": " + Features::g_PaceWhy, S.Text});

        const FeedHealth feed = Traffic::Health();
        double next = Traffic::NextCheckIn(AppClock::RealNow());
        std::wstring check = L"ADS-B  " + (next < 0 ? std::wstring(L"paused") : L"next check in " + Seconds(next));
        check += L"  ·  last data " + (feed.LastOk > 0 ? Seconds(now - feed.LastOk) + L" ago from " + feed.Source : L"never");
        lines.push_back({check, S.TextSoft});
        if (!feed.Error.empty())
            lines.push_back({L"ADS-B error: " + feed.Error, S.Warn});

        const AeroApiHealth fa = FlightAwareWeb::Health();
        std::wstring faLine = L"FlightAware  " + std::wstring(fa.Enabled ? L"on" : L"off");
        if (fa.Enabled)
            faLine += L"  ·  read " + (fa.LastOk > 0 ? FormatHHMM(fa.LastOk) : L"never") + L"  ·  " + std::to_wstring(fa.CallsToday) + L" pages today";
        lines.push_back({faLine, S.TextSoft});
        if (!fa.Error.empty())
            lines.push_back({fa.Error, S.Warn});

        for (const std::wstring& flight : Tracker::DebugLines(now))
            lines.push_back({flight, S.Text});
        return lines;
    }

    //  DEBUG  08:52:10 · trace log on
    //  Pace  fast: PAG 4310 CYYB->CDT9 landing (09:49)
    //  ADS-B  next check in 41 s · last data 19 s ago from ADSB.FI
    //  FlightAware  on · read 09:30 · 22 pages today
    //  PAG 4310 CYYB->CDT9 in the air | ... | 82 NM, 23000 ft, 263 kt, fix 40 s ago from FlightAware
    //  [Check flights] [FlightAware now] [ADS-B now] [Trace log] [Hide]
    //  Screen    [Auto] [Board] [Quiet] [Night]
    //  Language  [Setting] [English] [Français] [Alternate]
    //  Refresh   [Weather] [Roads] [News] [Next story]
    void View()
    {
        const Style::StyleConfig& S = Style::Style;
        const double now = Core::g_Status.Now;

        // Keys work even while the panel is hidden (D brings it back).
        WPARAM key;
        while (Main::Window::TakeKey(key))
        {
            for (const Row& row : s_Rows)
                for (const Button& b : row.Buttons)
                    if (b.Key == key)
                        b.Action();
            if (key == 'V')
                NextScreen();
        }

        if (s_Hidden)
        {
            POINT ignored;
            while (Main::Window::TakeClick(ignored))
            {
            }
            if (Core::g_Status.Quiet)
            {
                if (Style::Layout.Width >= 960.f)
                    Core::Text(Font::Legend, Lang::T(L"Debug Hidden  [D]", L"Débogage masqué  [D]"), Style::Layout.Width * 0.5f,
                               Style::Layout.HeaderHeight * 0.57f, Core::Color(S.Accent, 0.8f), Align::Center);
            }
            else
            {
                Core::Text(Font::Legend, L"DEBUG hidden  [D]", Left, Top - 10, Core::Color(S.Accent, 0.8f));
            }
            return;
        }

        const auto lines = Lines(now);
        const float textHeight = LineHeight * lines.size();
        const float height = Padding * 2 + textHeight + (ButtonGap + ButtonHeight) * s_Rows.size();
        Core::RectFilled({Left, Top, Left + Width, Top + height}, Core::Color(S.Background, 0.9f), 8.f);
        Core::Rect({Left, Top, Left + Width, Top + height}, Core::Color(S.Accent, 0.6f), 8.f);

        float baseline = Top + Padding + LineHeight - 6;
        for (const auto& line : lines)
        {
            Core::Text(Font::Legend, line.first, Left + Padding, baseline, Core::Color(line.second), Align::Left, Width - Padding * 2);
            baseline += LineHeight;
        }

        // Buttons along the bottom.
        D2D1_POINT_2F hover{-1, -1};
        POINT cursor;
        if (Main::Window::CursorPos(cursor))
            ToCanvas(cursor, hover);

        std::vector<D2D1_POINT_2F> clicks;
        POINT click;
        while (Main::Window::TakeClick(click))
        {
            D2D1_POINT_2F p;
            if (ToCanvas(click, p))
                clicks.push_back(p);
        }

        // Row labels share one column so the buttons line up.
        float labelWidth = 0;
        for (const Row& row : s_Rows)
            if (*row.Label)
                labelWidth = std::max(labelWidth, Core::TextWidth(Font::Legend, row.Label) + 14);

        float top = Top + Padding + textHeight + ButtonGap;
        for (const Row& row : s_Rows)
        {
            float x = Left + Padding;
            if (*row.Label)
            {
                Core::Text(Font::Legend, row.Label, x, top + ButtonHeight - 9, Core::Color(S.TextSoft));
                x += labelWidth;
            }
            for (const Button& b : row.Buttons)
            {
                const float w = Core::TextWidth(Font::Legend, b.Label) + 24;
                const D2D1_RECT_F r{x, top, x + w, top + ButtonHeight};
                const bool on = b.On && b.On();
                const bool over = Inside(hover, r);
                Core::RectFilled(r, Core::Color(S.Accent, on ? 0.6f : over ? 0.35f : 0.15f), 6.f);
                Core::Rect(r, Core::Color(S.Accent, 0.7f), 6.f);
                Core::Text(Font::Legend, b.Label, (r.left + r.right) / 2, r.bottom - 9, Core::Color(on ? S.Background : S.Text), Align::Center);
                for (const D2D1_POINT_2F& p : clicks)
                    if (Inside(p, r))
                        b.Action();
                x += w + ButtonGap;
            }
            top += ButtonHeight + ButtonGap;
        }
    }
}
