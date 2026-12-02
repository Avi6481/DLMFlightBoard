#include "Common.hpp"
#include "StyleFile.h"
#include "Layout.h"
#include "Style.h"

#include "Functions/Globals/Warnings.h"
#include "Utils/Json.h"

#include "UI/Initialization.h"
#include "UI/Map/MapStyle.h"
#include "UI/Panels/Notification/NotificationStyle.h"
#include "UI/Panels/Ticker/TickerStyle.h"
#include "UI/Render.h"
#include "UI/Widgets/Animation/AnimationStyle.h"
#include "UI/Widgets/Card/CardStyle.h"
#include "UI/Widgets/Highlight/HighlightStyle.h"

namespace UI::Style
{
    // A name in style.json and the value it sets.
    struct ColorField
    {
        const char* Name;
        uint32_t* Value;
    };

    struct FloatField
    {
        const char* Name;
        float* Value;
    };

    static std::wstring s_Path;
    static FILETIME s_Time{};

    static bool ParseHex(const std::string& text, uint32_t& out)
    {
        std::string hex = Trim(text);
        if (!hex.empty() && hex[0] == '#')
            hex = hex.substr(1);
        if (hex.size() != 6)
            return false;

        char* end = nullptr;
        const unsigned long value = strtoul(hex.c_str(), &end, 16);
        if (!end || *end)
            return false;

        out = static_cast<uint32_t>(value);
        return true;
    }

    template <size_t Count>
    static void ReadColors(const Json::Value& section, const ColorField (&fields)[Count])
    {
        for (const ColorField& field : fields)
        {
            uint32_t value = 0;
            if (section.Has(field.Name) && ParseHex(section[field.Name].Str(), value))
                *field.Value = value;
        }
    }

    template <size_t Count>
    static void ReadFloats(const Json::Value& section, const FloatField (&fields)[Count])
    {
        for (const FloatField& field : fields)
        {
            if (section.Has(field.Name))
                *field.Value = static_cast<float>(section[field.Name].Num(*field.Value));
        }
    }

    // Colours and sizes the widgets and panels take their own styles from.
    static void ApplyBase(const Json::Value& root)
    {
        const ColorField theme[] = {
            {"background", &Style.Background},
            {"header", &Style.Header},
            {"panel", &Style.Panel},
            {"panelLight", &Style.PanelLight},
            {"border", &Style.Border},
            {"shadow", &Style.Shadow},
            {"text", &Style.Text},
            {"textSoft", &Style.TextSoft},
            {"textDisabled", &Style.TextDisabled},
            {"accent", &Style.Accent},
            {"good", &Style.Good},
            {"warn", &Style.Warn},
            {"orange", &Style.Orange},
            {"bad", &Style.Bad},
            {"early", &Style.Early},
            {"info", &Style.Info},
            {"aurora", &Style.Aurora},
        };
        ReadColors(root["theme"], theme);

        const FloatField board[] = {
            {"heroHeight", &Layout.HeroHeight},
            {"overheadRow", &Layout.ListRowHeight},
            {"rowHeight", &Layout.RowHeight},
            {"sideInset", &Layout.SideInset},
            {"corner", &Layout.Rounding},
            {"roadsPanel", &Layout.RoadsHeight},
        };
        ReadFloats(root["board"], board);

        const FloatField ticker[] = {
            {"height", &Layout.TickerHeight},
        };
        ReadFloats(root["ticker"], ticker);

        const FloatField night[] = {
            {"brightness", &Style.NightBrightness},
            {"drift", &Layout.NightDrift},
            {"driftPeriod", &Layout.NightDriftPeriod},
        };
        ReadFloats(root["night"], night);

        const Json::Value& quiet = root["quiet"];
        Style.Quiet.CompactEmptyFlights = quiet["compactEmptyFlights"].Boolean(Style.Quiet.CompactEmptyFlights);
        const FloatField quietFields[] = {
            {"roadScrollSpeed", &Style.Quiet.RoadScrollSpeed},
            {"roadScrollPauseSec", &Style.Quiet.RoadScrollPauseSeconds},
        };
        ReadFloats(quiet, quietFields);

        // Keep values sane: a typo must never break the screen.
        Layout.RowHeight = std::clamp(Layout.RowHeight, 48.f, 140.f);
        Layout.TickerHeight = std::clamp(Layout.TickerHeight, 28.f, 80.f);
        Layout.NightDriftPeriod = std::max(30.f, Layout.NightDriftPeriod);
        Style.NightBrightness = std::clamp(Style.NightBrightness, 0.15f, 1.f);
        if (Style.Quiet.RoadScrollSpeed > 0.f)
            Style.Quiet.RoadScrollSpeed = std::clamp(Style.Quiet.RoadScrollSpeed, 10.f, 120.f);
        else
            Style.Quiet.RoadScrollSpeed = 0.f;
        Style.Quiet.RoadScrollPauseSeconds = std::clamp(Style.Quiet.RoadScrollPauseSeconds, 0.f, 8.f);
    }

    static void ApplyMap(const Json::Value& root)
    {
        Map::MapStyle& map = Map::g_MapStyle;

        const ColorField colors[] = {
            {"water", &map.Water},
            {"land", &map.Land},
            {"landEdge", &map.LandEdge},
            {"lakeEdge", &map.LakeEdge},
            {"river", &map.River},
            {"roadMajor", &map.RoadMajor},
            {"roadMinor", &map.RoadMinor},
            {"mapBorder", &map.Border},
            {"placeDot", &map.PlaceDot},
            {"placeLabel", &map.PlaceLabel},
            {"waterLabel", &map.WaterLabel},
            {"regionLabel", &map.RegionLabel},
            {"ring", &map.Ring},
            {"route", &map.Route},
            {"track", &map.Track},
        };
        ReadColors(root["theme"], colors);

        const FloatField tracks[] = {
            {"trackAlpha", &map.TrackAlpha},
            {"trackWidth", &map.TrackWidth},
            {"trackGapShare", &map.TrackGapShare},
        };
        ReadFloats(root["map"], tracks);

        map.TrackAlpha = std::clamp(map.TrackAlpha, 0.f, 1.f);
    }

    static void ApplyMotion(const Json::Value& root)
    {
        Animation::AnimationStyle& motion = Animation::g_AnimationStyle;

        const FloatField fields[] = {
            {"rowGlide", &motion.RowGlide},
            {"rowFade", &motion.RowFade},
            {"entranceRise", &motion.EntranceRise},
            {"highlightGlide", &motion.HighlightGlide},
            {"progress", &motion.Progress},
            {"toneFade", &motion.ToneFade},
            {"textFade", &motion.TextFade},
            {"oldTextMaxAlpha", &motion.OldTextMaxAlpha},
            {"labelGlide", &motion.LabelGlide},
            {"planeFade", &motion.PlaneFade},
            {"typeCharsPerSec", &motion.TypeCharsPerSec},
            {"breathePeriod", &motion.BreathePeriod},
            {"pillPulseAlpha", &motion.PillPulseAlpha},
            {"screenFade", &motion.ScreenFade},
            {"mapGlide", &motion.MapGlide},
        };
        ReadFloats(root["motion"], fields);

        motion.TypeCharsPerSec = std::max(1.f, motion.TypeCharsPerSec);
        motion.BreathePeriod = std::max(0.5f, motion.BreathePeriod);
        motion.ScreenFade = std::max(0.5f, motion.ScreenFade);
        motion.MapGlide = std::max(0.5f, motion.MapGlide);
    }

    static void ApplyCards(const Json::Value& root)
    {
        Widgets::CardStyle& card = Widgets::g_CardStyle;

        const FloatField fields[] = {
            {"accentBar", &card.AccentBar},
            {"accentBorderAlpha", &card.AccentBorderAlpha},
            {"highlightFill", &Widgets::g_HighlightStyle.Fill},
            {"highlightBorder", &Widgets::g_HighlightStyle.Border},
        };
        ReadFloats(root["board"], fields);

        const std::string accent = root["board"]["cardAccent"].Str();
        if (accent == "bar")
            card.Accent = Widgets::CardAccent::LeftBar;
        else if (accent == "border")
            card.Accent = Widgets::CardAccent::Border;
        else if (accent == "top")
            card.Accent = Widgets::CardAccent::TopLine;
        else if (accent == "none")
            card.Accent = Widgets::CardAccent::None;
    }

    static void ApplyNotifications(const Json::Value& root)
    {
        Panels::NotificationStyle& toast = Panels::g_NotificationStyle;

        const FloatField fields[] = {
            {"width", &toast.Width},
            {"gap", &toast.GapBetween},
            {"edge", &toast.GapFromEdge},
            {"holdSec", &toast.HoldSeconds},
        };
        ReadFloats(root["toast"], fields);

        if (root["toast"].Has("maxVisible"))
            toast.MaxVisible = static_cast<int>(root["toast"]["maxVisible"].Num(toast.MaxVisible));
        toast.MaxVisible = std::clamp(toast.MaxVisible, 0, 8);
    }

    static void ApplyTicker(const Json::Value& root)
    {
        Panels::TickerStyle& ticker = Panels::g_TickerStyle;

        const FloatField fields[] = {
            {"speed", &ticker.Speed},
            {"gap", &ticker.Gap},
        };
        ReadFloats(root["ticker"], fields);

        ticker.Speed = std::clamp(ticker.Speed, 10.f, 400.f);
    }

    // The defaults, then the file on top. The base colours and sizes go first, because the
    // widgets and panels build their own styles from them.
    static void Apply(const Json::Value& root)
    {
        InitializeStyle();
        InitializeLayout();
        ApplyBase(root);

        Initialization::InitializeStyles();
        ApplyMap(root);
        ApplyMotion(root);
        ApplyCards(root);
        ApplyNotifications(root);
        ApplyTicker(root);
    }

    // True when the file was read and applied.
    static bool Reload(bool force)
    {
        FILETIME time{};
        if (!FileWriteTime(s_Path, time))
            return false; // the file is optional

        if (!force && CompareFileTime(&time, &s_Time) == 0)
            return false;

        s_Time = time;

        std::string text;
        if (!ReadFileUtf8(s_Path, text))
            return false;

        Json::Value root;
        std::string err;
        if (!Json::Parse(text, root, &err))
        {
            Features::Warnings::Style = L"style.json " + Widen(err) + L" (keeping the previous style)";
            return false;
        }

        Apply(root);
        Features::Warnings::Style.clear();
        Log(L"style loaded");
        return true;
    }

    void LoadStyleFile(const std::wstring& configDir)
    {
        s_Path = configDir + L"\\style.json";

        Apply(Json::Value());
        Reload(true);
    }

    void TickStyleFile(double now)
    {
        static double s_Next = 0;

        if (now < s_Next)
            return;

        s_Next = now + 1;
        if (Reload(false))
            UI::StyleChanged();
    }
}
