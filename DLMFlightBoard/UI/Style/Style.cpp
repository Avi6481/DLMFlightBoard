#include "UI/Style/Style.h"

#include <cstdlib>

#include "Core/Common/Common.h"
#include "Core/Config/Config.h"
#include "Core/Common/Json.h"

namespace UI::Style
{
    static bool ParseHex(const std::string& s, uint32_t& out)
    {
        std::string h = Trim(s);
        if (!h.empty() && h[0] == '#')
            h = h.substr(1);
        if (h.size() != 6)
            return false;
        char* end = nullptr;
        unsigned long v = strtoul(h.c_str(), &end, 16);
        if (!end || *end)
            return false;
        out = (uint32_t)v;
        return true;
    }

    struct ColorField
    {
        const char* Name;
        uint32_t Theme::* Member;
    };
    struct FloatField
    {
        const char* Name;
        float* Ptr;
    };

    bool LoadStyle(const std::wstring& path, Style& s, std::wstring& err)
    {
        std::string text;
        if (!ReadFileUtf8(path, text))
            return true; // optional file
        Json::Value root;
        std::string perr;
        if (!Json::Parse(text, root, &perr))
        {
            err = L"style.json " + Widen(perr);
            return false;
        }

        const ColorField colors[] = {
            {"background", &Theme::Background},
            {"header", &Theme::Header},
            {"panel", &Theme::Panel},
            {"panelLight", &Theme::PanelLight},
            {"border", &Theme::Border},
            {"shadow", &Theme::Shadow},
            {"text", &Theme::Text},
            {"textSoft", &Theme::TextSoft},
            {"textDisabled", &Theme::TextDisabled},
            {"accent", &Theme::Accent},
            {"good", &Theme::Good},
            {"warn", &Theme::Warn},
            {"orange", &Theme::Orange},
            {"bad", &Theme::Bad},
            {"early", &Theme::Early},
            {"info", &Theme::Info},
            {"lifr", &Theme::Lifr},
            {"water", &Theme::Water},
            {"land", &Theme::Land},
            {"landEdge", &Theme::LandEdge},
            {"lakeEdge", &Theme::LakeEdge},
            {"river", &Theme::River},
            {"roadMajor", &Theme::RoadMajor},
            {"roadMinor", &Theme::RoadMinor},
            {"mapBorder", &Theme::MapBorder},
            {"placeDot", &Theme::PlaceDot},
            {"placeLabel", &Theme::PlaceLabel},
            {"waterLabel", &Theme::WaterLabel},
            {"regionLabel", &Theme::RegionLabel},
            {"ring", &Theme::Ring},
            {"route", &Theme::Route},
            {"track", &Theme::Track},
            {"aurora", &Theme::Aurora},
        };
        const auto& th = root["theme"];
        for (const auto& c : colors)
        {
            uint32_t v = 0;
            if (th.Has(c.Name) && ParseHex(th[c.Name].Str(), v))
                s.Theme.*(c.Member) = v;
        }

        MotionStyle& m = s.Motion;
        const FloatField motion[] = {
            {"rowGlide", &m.RowGlide},
            {"rowFade", &m.RowFade},
            {"entranceRise", &m.EntranceRise},
            {"highlightGlide", &m.HighlightGlide},
            {"progress", &m.Progress},
            {"toneFade", &m.ToneFade},
            {"textFade", &m.TextFade},
            {"oldTextMaxAlpha", &m.OldTextMaxAlpha},
            {"labelGlide", &m.LabelGlide},
            {"planeFade", &m.PlaneFade},
            {"typeCharsPerSec", &m.TypeCharsPerSec},
            {"breatheAlpha", &m.BreatheAlpha},
            {"breathePeriod", &m.BreathePeriod},
            {"pillPulseAlpha", &m.PillPulseAlpha},
            {"screenFade", &m.ScreenFade},
        };
        BoardStyle& b = s.Board;
        const FloatField board[] = {
            {"heroHeight", &b.HeroHeight},
            {"overheadRow", &b.OverheadRow},
            {"rowHeight", &b.RowHeight},
            {"sectionHeight", &b.SectionHeight},
            {"columnHeight", &b.ColumnHeight},
            {"sideInset", &b.SideInset},
            {"highlightFill", &b.HighlightFill},
            {"highlightBorder", &b.HighlightBorder},
            {"accentBar", &b.AccentBar},
            {"corner", &b.Corner},
            {"accentBorderAlpha", &b.AccentBorderAlpha},
            {"roadsPanel", &b.RoadsPanel},
        };
        std::string ca = root["board"]["cardAccent"].Str();
        if (ca == "bar")
            b.CardAccent = 0;
        else if (ca == "border")
            b.CardAccent = 1;
        else if (ca == "top")
            b.CardAccent = 2;
        else if (ca == "none")
            b.CardAccent = 3;
        ToastStyle& t = s.Toast;
        const FloatField toast[] = {
            {"width", &t.Width},
            {"gap", &t.Gap},
            {"edge", &t.Edge},
            {"holdSec", &t.HoldSec},
        };
        MapStyle& mp = s.Map;
        const FloatField map[] = {
            {"trackAlpha", &mp.TrackAlpha},
            {"trackWidth", &mp.TrackWidth},
            {"trackGapShare", &mp.TrackGapShare},
        };
        NightStyle& n = s.Night;
        const FloatField night[] = {
            {"brightness", &n.Brightness},
            {"drift", &n.Drift},
            {"driftPeriod", &n.DriftPeriod},
        };
        TickerStyle& tk = s.Ticker;
        const FloatField ticker[] = {{"height", &tk.Height}, {"speed", &tk.Speed}, {"gap", &tk.Gap}};
        for (const auto& f : ticker)
            if (root["ticker"].Has(f.Name))
                *f.Ptr = (float)root["ticker"][f.Name].Num(*f.Ptr);
        tk.Height = std::clamp(tk.Height, 28.f, 80.f);
        tk.Speed = std::clamp(tk.Speed, 10.f, 400.f);
        for (const auto& f : map)
            if (root["map"].Has(f.Name))
                *f.Ptr = (float)root["map"][f.Name].Num(*f.Ptr);
        for (const auto& f : night)
            if (root["night"].Has(f.Name))
                *f.Ptr = (float)root["night"][f.Name].Num(*f.Ptr);
        for (const auto& f : motion)
            if (root["motion"].Has(f.Name))
                *f.Ptr = (float)root["motion"][f.Name].Num(*f.Ptr);
        for (const auto& f : board)
            if (root["board"].Has(f.Name))
                *f.Ptr = (float)root["board"][f.Name].Num(*f.Ptr);
        for (const auto& f : toast)
            if (root["toast"].Has(f.Name))
                *f.Ptr = (float)root["toast"][f.Name].Num(*f.Ptr);
        if (root["toast"].Has("maxVisible"))
            t.MaxVisible = (int)root["toast"]["maxVisible"].Num(t.MaxVisible);

        // Keep values sane: a typo must never break the screen.
        b.RowHeight = std::clamp(b.RowHeight, 48.f, 140.f);
        b.SectionHeight = std::clamp(b.SectionHeight, 30.f, 100.f);
        b.ColumnHeight = std::clamp(b.ColumnHeight, 16.f, 60.f);
        t.MaxVisible = std::clamp(t.MaxVisible, 0, 8);
        m.TypeCharsPerSec = std::max(1.f, m.TypeCharsPerSec);
        m.BreathePeriod = std::max(0.5f, m.BreathePeriod);
        m.ScreenFade = std::max(0.5f, m.ScreenFade);
        mp.TrackAlpha = std::clamp(mp.TrackAlpha, 0.f, 1.f);
        n.Brightness = std::clamp(n.Brightness, 0.15f, 1.f);
        n.DriftPeriod = std::max(30.f, n.DriftPeriod);
        return true;
    }
}
