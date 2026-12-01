#include "Common.hpp"
#include "DebugView.h"

#include "FileManager/Settings.h"
#include "Functions/Features.h"
#include "Functions/FlightFeatures/Provider/FlightAwareWeb.h"
#include "Functions/FlightFeatures/Tracker/Tracker.h"
#include "Functions/FlightFeatures/Traffic/Traffic.h"
#include "Main/Window.h"
#include "UI/Render.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Style.h"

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

    static void ToggleHidden()
    {
        s_Hidden = !s_Hidden;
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

    static const Button s_Buttons[] = {
        {L"Check all now  [R]", 'R', CheckAll},
        {L"FlightAware now  [F]", 'F', CheckFlightAware},
        {L"ADS-B now  [A]", 'A', CheckAdsb},
        {L"Trace log  [T]", 'T', ToggleTrace},
        {L"Hide  [D]", 'D', ToggleHidden},
    };

    // The second row: which screen is up. The one in use is lit.
    struct ScreenButton
    {
        const wchar_t* Label;
        WPARAM Key;
        Screen Which;
        void (*Action)();
    };

    static const ScreenButton s_Screens[] = {
        {L"Auto  [1]", '1', Screen::Auto, ScreenAuto},
        {L"Board  [2]", '2', Screen::Board, ScreenBoard},
        {L"Quiet  [3]", '3', Screen::Quiet, ScreenQuiet},
        {L"Night  [4]", '4', Screen::Night, ScreenNight},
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
        lines.push_back({L"DEBUG  " + std::wstring(clock) + (Config::g_Settings.FlightawareWeb.Trace ? L"  ·  trace log on" : L"  ·  trace log off") +
                             L"  ·  screen " + ScreenName(ForcedScreen()) + (ForcedScreen() == Screen::Auto ? L"" : L" (forced)  [V] next"), S.Accent});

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
    //  [Check all now] [FlightAware now] [ADS-B now] [Trace log] [Hide]
    //  Screen  [Auto] [Board] [Quiet] [Night]
    void View()
    {
        const Style::StyleConfig& S = Style::Style;
        const double now = Core::g_Status.Now;

        // Keys work even while the panel is hidden (D brings it back).
        WPARAM key;
        while (Main::Window::TakeKey(key))
        {
            for (const Button& b : s_Buttons)
                if (b.Key == key)
                    b.Action();
            for (const ScreenButton& b : s_Screens)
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
            Core::Text(Font::Legend, L"DEBUG hidden  [D]", Left, Top - 10, Core::Color(S.Accent, 0.8f));
            return;
        }

        const auto lines = Lines(now);
        const float textHeight = LineHeight * lines.size();
        const float height = Padding * 2 + textHeight + (ButtonGap + ButtonHeight) * 2;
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

        float x = Left + Padding;
        const float top = Top + Padding + textHeight + ButtonGap;
        for (const Button& b : s_Buttons)
        {
            float w = Core::TextWidth(Font::Legend, b.Label) + 24;
            D2D1_RECT_F r{x, top, x + w, top + ButtonHeight};
            bool over = Inside(hover, r);
            Core::RectFilled(r, Core::Color(S.Accent, over ? 0.35f : 0.15f), 6.f);
            Core::Rect(r, Core::Color(S.Accent, 0.7f), 6.f);
            Core::Text(Font::Legend, b.Label, (r.left + r.right) / 2, r.bottom - 9, Core::Color(S.Text), Align::Center);
            for (const D2D1_POINT_2F& p : clicks)
                if (Inside(p, r))
                    b.Action();
            x += w + ButtonGap;
        }

        // Second row: Screen  [Auto] [Board] [Quiet] [Night]
        x = Left + Padding;
        const float row = top + ButtonHeight + ButtonGap;
        x += Core::Text(Font::Legend, L"Screen", x, row + ButtonHeight - 9, Core::Color(S.TextSoft)).width + 14;
        for (const ScreenButton& b : s_Screens)
        {
            float w = Core::TextWidth(Font::Legend, b.Label) + 24;
            D2D1_RECT_F r{x, row, x + w, row + ButtonHeight};
            bool on = ForcedScreen() == b.Which;
            bool over = Inside(hover, r);
            Core::RectFilled(r, Core::Color(S.Accent, on ? 0.6f : over ? 0.35f : 0.15f), 6.f);
            Core::Rect(r, Core::Color(S.Accent, 0.7f), 6.f);
            Core::Text(Font::Legend, b.Label, (r.left + r.right) / 2, r.bottom - 9, Core::Color(on ? S.Background : S.Text), Align::Center);
            for (const D2D1_POINT_2F& p : clicks)
                if (Inside(p, r))
                    b.Action();
            x += w + ButtonGap;
        }
    }
}
