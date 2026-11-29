#include "UI/Style/Style.h"

#include <cstdlib>

#include "Core/Common/Common.h"
#include "Core/Config/Config.h"
#include "Core/Common/Json.h"

namespace UI::Style
{

namespace {

bool ParseHex(const std::string& s, uint32_t& out) {
    std::string h = Trim(s);
    if (!h.empty() && h[0] == '#') h = h.substr(1);
    if (h.size() != 6) return false;
    char* end = nullptr;
    unsigned long v = strtoul(h.c_str(), &end, 16);
    if (!end || *end) return false;
    out = (uint32_t)v;
    return true;
}

struct ColorField {
    const char* name;
    uint32_t Theme::*member;
};
struct FloatField {
    const char* name;
    float* ptr;
};

}  // namespace

bool LoadStyle(const std::wstring& path, Style& s, std::wstring& err) {
    std::string text;
    if (!ReadFileUtf8(path, text)) return true;  // optional file
    Json::Value root;
    std::string perr;
    if (!Json::Parse(text, root, &perr)) {
        err = L"style.json " + Widen(perr);
        return false;
    }

    const ColorField colors[] = {
        {"background", &Theme::background}, {"header", &Theme::header}, {"panel", &Theme::panel},
        {"panelLight", &Theme::panelLight}, {"border", &Theme::border}, {"shadow", &Theme::shadow},
        {"text", &Theme::text}, {"textSoft", &Theme::textSoft}, {"textDisabled", &Theme::textDisabled},
        {"accent", &Theme::accent}, {"good", &Theme::good}, {"warn", &Theme::warn}, {"orange", &Theme::orange},
        {"bad", &Theme::bad},
        {"early", &Theme::early}, {"info", &Theme::info}, {"lifr", &Theme::lifr}, {"water", &Theme::water},
        {"land", &Theme::land}, {"landEdge", &Theme::landEdge}, {"lakeEdge", &Theme::lakeEdge},
        {"river", &Theme::river}, {"roadMajor", &Theme::roadMajor}, {"roadMinor", &Theme::roadMinor},
        {"mapBorder", &Theme::mapBorder}, {"placeDot", &Theme::placeDot}, {"placeLabel", &Theme::placeLabel},
        {"waterLabel", &Theme::waterLabel}, {"regionLabel", &Theme::regionLabel}, {"ring", &Theme::ring},
        {"route", &Theme::route}, {"track", &Theme::track}, {"aurora", &Theme::aurora},
    };
    const auto& th = root["theme"];
    for (const auto& c : colors) {
        uint32_t v = 0;
        if (th.has(c.name) && ParseHex(th[c.name].str(), v)) s.theme.*(c.member) = v;
    }

    MotionStyle& m = s.motion;
    const FloatField motion[] = {
        {"rowGlide", &m.rowGlide}, {"rowFade", &m.rowFade}, {"entranceRise", &m.entranceRise},
        {"highlightGlide", &m.highlightGlide}, {"progress", &m.progress}, {"toneFade", &m.toneFade},
        {"textFade", &m.textFade}, {"oldTextMaxAlpha", &m.oldTextMaxAlpha}, {"labelGlide", &m.labelGlide},
        {"planeFade", &m.planeFade}, {"typeCharsPerSec", &m.typeCharsPerSec}, {"breatheAlpha", &m.breatheAlpha},
        {"breathePeriod", &m.breathePeriod}, {"pillPulseAlpha", &m.pillPulseAlpha}, {"screenFade", &m.screenFade},
    };
    BoardStyle& b = s.board;
    const FloatField board[] = {
        {"heroHeight", &b.heroHeight}, {"overheadRow", &b.overheadRow}, {"rowHeight", &b.rowHeight}, {"sectionHeight", &b.sectionHeight}, {"columnHeight", &b.columnHeight},
        {"sideInset", &b.sideInset}, {"highlightFill", &b.highlightFill}, {"highlightBorder", &b.highlightBorder},
        {"accentBar", &b.accentBar}, {"corner", &b.corner}, {"accentBorderAlpha", &b.accentBorderAlpha},
        {"roadsPanel", &b.roadsPanel},
    };
    std::string ca = root["board"]["cardAccent"].str();
    if (ca == "bar") b.cardAccent = 0;
    else if (ca == "border") b.cardAccent = 1;
    else if (ca == "top") b.cardAccent = 2;
    else if (ca == "none") b.cardAccent = 3;
    ToastStyle& t = s.toast;
    const FloatField toast[] = {
        {"width", &t.width}, {"gap", &t.gap}, {"edge", &t.edge}, {"holdSec", &t.holdSec},
    };
    MapStyle& mp = s.map;
    const FloatField map[] = {
        {"trackAlpha", &mp.trackAlpha}, {"trackWidth", &mp.trackWidth}, {"trackGapShare", &mp.trackGapShare},
    };
    NightStyle& n = s.night;
    const FloatField night[] = {
        {"brightness", &n.brightness}, {"drift", &n.drift}, {"driftPeriod", &n.driftPeriod},
    };
    TickerStyle& tk = s.ticker;
    const FloatField ticker[] = {{"height", &tk.height}, {"speed", &tk.speed}, {"gap", &tk.gap}};
    for (const auto& f : ticker)
        if (root["ticker"].has(f.name)) *f.ptr = (float)root["ticker"][f.name].num(*f.ptr);
    tk.height = std::clamp(tk.height, 28.f, 80.f);
    tk.speed = std::clamp(tk.speed, 10.f, 400.f);
    for (const auto& f : map)
        if (root["map"].has(f.name)) *f.ptr = (float)root["map"][f.name].num(*f.ptr);
    for (const auto& f : night)
        if (root["night"].has(f.name)) *f.ptr = (float)root["night"][f.name].num(*f.ptr);
    for (const auto& f : motion)
        if (root["motion"].has(f.name)) *f.ptr = (float)root["motion"][f.name].num(*f.ptr);
    for (const auto& f : board)
        if (root["board"].has(f.name)) *f.ptr = (float)root["board"][f.name].num(*f.ptr);
    for (const auto& f : toast)
        if (root["toast"].has(f.name)) *f.ptr = (float)root["toast"][f.name].num(*f.ptr);
    if (root["toast"].has("maxVisible")) t.maxVisible = (int)root["toast"]["maxVisible"].num(t.maxVisible);

    // Keep values sane: a typo must never break the screen.
    b.rowHeight = std::clamp(b.rowHeight, 48.f, 140.f);
    b.sectionHeight = std::clamp(b.sectionHeight, 30.f, 100.f);
    b.columnHeight = std::clamp(b.columnHeight, 16.f, 60.f);
    t.maxVisible = std::clamp(t.maxVisible, 0, 8);
    m.typeCharsPerSec = std::max(1.f, m.typeCharsPerSec);
    m.breathePeriod = std::max(0.5f, m.breathePeriod);
    m.screenFade = std::max(0.5f, m.screenFade);
    mp.trackAlpha = std::clamp(mp.trackAlpha, 0.f, 1.f);
    n.brightness = std::clamp(n.brightness, 0.15f, 1.f);
    n.driftPeriod = std::max(30.f, n.driftPeriod);
    return true;
}
}
