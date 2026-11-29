#pragma once
#include <string>
#include <unordered_map>
#include <vector>

#include "Core/Config/Config.h"
#include "Core/Extras/Extras.h"
#include "UI/Icons/Icons.h"
#include "Core/News/News.h"
#include "Core/Roads/Roads.h"
#include "Core/Common/Lang.h"
#include "Core/Map/MapData.h"
#include "App/Renderer.h"
#include "UI/Style/Style.h"
#include "Core/Flights/Tracker.h"
#include "Core/Weather/Weather.h"

namespace View::Board
{

struct FrameInput {
    double now = 0;
    const Core::Flights::ViewModel* vm = nullptr;    // English board
    const Core::Flights::ViewModel* vmFr = nullptr;  // the same board in French
    const std::vector<Core::Flights::Aircraft>* traffic = nullptr;
    const std::vector<Core::Weather::Metar>* weather = nullptr;
    const std::vector<Core::Extras::WeatherAlert>* alerts = nullptr;
    Core::Flights::FeedHealth health;
    bool feedConfigured = false;
    double feedStaleSec = 60;
    bool aeroEnabled = false;
    double aeroLastOk = 0;
    std::wstring aeroError;
    std::wstring warning;  // schedule / config problems shown on screen
    Core::Extras::AuroraOutlook aurora;  // northern lights at the mine tonight
    const Core::Roads::RoadSnapshot* roads = nullptr;
    const Core::News::NewsSnapshot* news = nullptr;
};

// Draws the whole TV layout with Direct2D: header, vector map with live aircraft, flight board,
// notifications. All motion uses frame-rate independent easing; every number comes from Style.
class Scene {
public:
    bool Init(App::Renderer* r, const Core::Config::Settings* s, const Core::Map::MapData* map);
    void SetStyle(const UI::Style::Style& st);
    void PushToast(const std::wstring& text, const std::wstring& textFr, Core::Flights::Tone tone, Core::Flights::EventKind kind, double now);
    void ReleaseDeviceResources();
    HRESULT Render(const FrameInput& in);
    // True while the night screen is fully up: the app can draw far fewer frames.
    bool Idle() const { return modeInit_ && night_ && fadeAlpha_ <= 0.f; }

private:
    enum Font {
        F_TITLE, F_SUBTITLE, F_CLOCK, F_DATE, F_WX_PLACE, F_WX_TEMP, F_WX_TEXT,
        F_SECTION, F_COLHEAD, F_FLIGHT, F_SUB, F_PLACE, F_PLACESUB, F_TIME, F_DELTA, F_PILL,
        F_MAP_PLACE, F_MAP_WATER, F_MAP_REGION, F_AIRPORT, F_AIRPORT_HOME, F_AIRPORT_CODE,
        F_PLANE, F_PLANE_SMALL, F_LEGEND, F_FOOT, F_NOTICE, F_EMPTY, F_TOAST, F_BADGE, F_PLACE_SMALL,
        F_HERO_LABEL, F_HERO_DEST, F_HERO_DEST_SMALL, F_HERO_TIME, F_HERO_TEXT, F_HERO_COUNT, F_OVER_TITLE,
        F_OVER_TEXT, F_ALERT_TITLE, F_NIGHT_CLOCK, F_NIGHT_DATE, F_COUNT
    };
    enum class Align { Left, Center, Right };
    struct TextEntry {
        ComPtr<IDWriteTextLayout> layout;
        float width = 0, height = 0, baseline = 0;
        uint64_t frame = 0;
    };

    // Typewriter text that keeps the part that didn't change.
    struct Typed {
        std::wstring text;
        int keep = 0;
        double start = 0;
        void Set(const std::wstring& t, double now, float cps, bool instant);
        int Count(double now, float cps) const;
        std::wstring Visible(double now, float cps) const { return text.substr(0, (size_t)Count(now, cps)); }
        double DoneAt(float cps) const { return start + (text.size() - keep) / cps; }
    };
    struct RowAnim {
        Core::Flights::BoardRow row;
        int section = 0;
        float y = 0, targetY = 0, alpha = 0, rise = 0;
        bool alive = false, init = false;
        D2D1_COLOR_F statusCol{}, estCol{};
        std::wstring prevStatus, prevEst;
        float statusMix = 1, estMix = 1;
        Typed delta;
        float progress = -1;
        float phase = 0;  // per-row idle phase so nothing breathes in sync
    };
    struct Highlight {
        float y = 0, alpha = 0;
        int section = -1;
        bool init = false;
    };
    struct Toast {
        std::wstring text, textFr;
        Core::Flights::EventKind kind = Core::Flights::EventKind::Info;
        const std::wstring& Shown() const { return Lang::Fr() && !textFr.empty() ? textFr : text; }
        Core::Flights::Tone tone = Core::Flights::Tone::Info;
        int count = 1;
        Typed typed;
        double holdFrom = 0;  // reading time starts once typing is done (or on a repeat)
        float y = 0, alpha = 0;
        bool init = false, dying = false, shown = false;
    };
    struct PlaneAnim {
        Core::Flights::MapPlane plane;
        D2D1_POINT_2F at{};
        float angle = 0, alpha = 0;
        bool alive = false, init = false;
        D2D1_COLOR_F color{};
        D2D1_RECT_F label{};
        int labelPick = -1;
        float labelAlpha = 0;
        bool labelInit = false;
        // motion smoothing for live aircraft
        double offLat = 0, offLon = 0, lastTargetLat = 0, lastTargetLon = 0, lastFixTime = 0;
        bool smoothInit = false;
    };

    // resources
    bool CreateFonts();
    bool CreateDeviceResources();
    ComPtr<ID2D1PathGeometry> PlaneGeometry();

    // layout + projection
    void Layout(float W, float H);
    D2D1_POINT_2F P(double lat, double lon) const;
    D2D1_POINT_2F P(Geo::LL ll) const { return P(ll.lat, ll.lon); }
    float ScreenAngle(Geo::LL at, double bearingDeg) const;
    float Snap(float v) const;
    void HLine(float x0, float x1, float y, D2D1_COLOR_F c);
    // EasyTrainer's Draw.LeftAccent: full card height, flush left, bending with the rounded corner.
    void LeftAccent(D2D1_RECT_F card, float radius, float thickness, D2D1_COLOR_F color);
    // EasyTrainer's Break: small grey label, then a faint 1 px line from it (8 px gap) to `right`.
    void SectionBreak(const std::wstring& label, float x, float right, float y, const std::wstring& rightText = L"",
                      float alpha = 1.f);
    // Card in EasyTrainer order: shadow, fill, accent, then a 1 px border drawn inside.
    void Card(D2D1_RECT_F rc, D2D1_COLOR_F fill, D2D1_COLOR_F accent, float alpha, bool shadow);

    // basemap cache
    void BuildBasemap(float dpi);
    ComPtr<ID2D1PathGeometry> LayerPath(const Core::Map::MapLayer* layer, bool closed, int minClass, int maxClass);
    ComPtr<ID2D1PathGeometry> GreatCirclePath(Geo::LL a, Geo::LL b, int segments);
    ComPtr<ID2D1PathGeometry> CirclePath(Geo::LL c, double radiusNm);
    void PlaceMapLabels(std::vector<D2D1_RECT_F>& taken);

    // drawing
    void DrawHeader(const FrameInput& in);
    void DrawMapDynamic(const FrameInput& in, float dt);
    void DrawAirports(double t);
    void DrawPlane(D2D1_POINT_2F at, float angleDeg, float scale, D2D1_COLOR_F fill, bool outline, bool dashed,
                   float alpha = 1.f);
    void DrawLegendAndStatus(const FrameInput& in);
    void DrawBoard(const FrameInput& in, float dt);
    void DrawSectionHeader(const wchar_t* title, const wchar_t* placeHead, bool departures, size_t total, size_t shown,
                           float y);
    void DrawRow(const RowAnim& ra, double now);
    void DrawPill(const RowAnim& ra, D2D1_RECT_F rc, double now, float a);
    void DrawToasts(double now, float dt);
    void DrawInbound(D2D1_RECT_F rc, const FrameInput& in, float dt);
    float DrawToday(float top, float bottom, const FrameInput& in);
    void DrawWeatherCard(D2D1_RECT_F rc, const FrameInput& in);
    void DrawAlertStrip(D2D1_RECT_F rc, double now, float a);
    float DrawOverhead(float top, float bottom, const FrameInput& in, float dt);
    void DrawMapAlerts(const FrameInput& in);
    void DrawDayTracks(const FrameInput& in, float dt);
    void DrawNight(const FrameInput& in);
    // A line icon centred on `c`, `size` DIPs across, optionally turned clockwise.
    void DrawIcon(UI::Icons::Icon i, D2D1_POINT_2F c, float size, D2D1_COLOR_F col, float angleDeg = 0);
    void DrawEventIcon(Core::Flights::EventKind k, D2D1_POINT_2F c, float size, D2D1_COLOR_F col, float alpha);
    // Icon + temperature + wind for a METAR, left-aligned at x; returns the width used.
    float DrawWeatherInline(const Core::Weather::Metar& m, float x, float baseline, float iconSize, int font, D2D1_COLOR_F text,
                            D2D1_COLOR_F soft, bool withCondition, float maxW);
    bool IsDay(const Core::Weather::Metar& m, double now) const;
    std::wstring AuroraText(const Core::Extras::AuroraOutlook& o) const;
    void DrawRoadsPanel(const FrameInput& in, float dt);
    int DrawFeatureCamera(const Core::Roads::RoadSnapshot& rd, D2D1_RECT_F img, double now, float dt);
    void DrawTicker(const FrameInput& in, float dt);
    ID2D1Bitmap* CameraBitmap(const Core::Roads::RoadCamera& c, UINT pxW, UINT pxH);
    D2D1_COLOR_F RoadColor(int level) const;
    // Copies what is on screen so the next frames can fade it out over the new picture.
    bool TakeSnapshot();
    std::wstring WeatherLine(const Core::Weather::Metar& m, std::string* fltCat) const;

    // text
    TextEntry* GetText(int font, const std::wstring& s, float maxW, float spacing);
    D2D1_SIZE_F Text(int font, const std::wstring& s, float x, float baseline, D2D1_COLOR_F c, Align a = Align::Left,
                     float maxW = 0, float spacing = 0);
    float TextWidth(int font, const std::wstring& s, float spacing = 0);
    ID2D1SolidColorBrush* Br(D2D1_COLOR_F c);
    D2D1_COLOR_F ToneColor(Core::Flights::Tone t) const;

    App::Renderer* renderer_ = nullptr;
    ID2D1DeviceContext* ctx_ = nullptr;
    const Core::Config::Settings* settings_ = nullptr;
    const Core::Map::MapData* map_ = nullptr;
    UI::Style::Style style_;
    const UI::Style::Theme& theme_ = style_.theme;

    ComPtr<IDWriteTextFormat> fonts_[F_COUNT];
    ComPtr<IDWriteInlineObject> ellipsis_[F_COUNT];
    std::unordered_map<std::wstring, TextEntry> textCache_;
    uint64_t frame_ = 0;

    ComPtr<ID2D1SolidColorBrush> brush_;
    ComPtr<ID2D1LinearGradientBrush> shadowBrush_;
    ComPtr<ID2D1StrokeStyle1> dashStroke_, dotStroke_, roundStroke_, fixedStroke_, fixedDashStroke_;
    ComPtr<ID2D1PathGeometry> plane_;
    ComPtr<ID2D1Bitmap1> basemap_;
    bool deviceReady_ = false;

    float width_ = 0, height_ = 0, dpi_ = 96, layoutW_ = 0, layoutH_ = 0;
    D2D1_RECT_F mapRect_{}, boardRect_{}, legendRect_{};
    float headerH_ = 92;
    Geo::LCC proj_;
    double projScale_ = 1, projCx_ = 0, projCy_ = 0;
    float innerCx_ = 0, innerCy_ = 0;
    std::vector<D2D1_RECT_F> airportLabelRects_;
    std::vector<D2D1_RECT_F> mapLabelRects_;  // town / lake / region labels baked into the basemap
    double lastFrameTime_ = 0;

    // animation state
    std::unordered_map<std::string, RowAnim> rows_;
    bool boardPrimed_ = false;

    // Main card (the flight on its way in): content cross-fades when the flight changes.
    struct InboundAnim {
        Core::Flights::InboundInfo shown;
        bool has = false, init = false;
        std::string key;
        float alpha = 0, rise = 0;
        D2D1_COLOR_F statusCol{}, timeCol{};
        std::wstring status, prevStatus;
        float statusMix = 1;
        Typed countdown;
        float progress = -1;
    } inbound_;
    struct OverAnim {
        Core::Flights::OverheadItem item;
        float y = 0, alpha = 0;
        bool alive = false, init = false;
    };
    std::unordered_map<std::string, OverAnim> overhead_;
    bool overheadPrimed_ = false;
    float laterTop_ = 0, overTop_ = 0, alertH_ = 0, alertAlpha_ = 0, heroH_ = 312;
    std::vector<Core::Extras::WeatherAlert> alertShown_;
    std::unordered_map<std::string, ComPtr<ID2D1PathGeometry>> alertGeo_;
    std::unordered_map<std::wstring, ComPtr<ID2D1PathGeometry>> accentGeo_;
    float secDY_ = 0;          // departures section top (eased, so it never jumps)
    float rowsTop_[2] = {0, 0};
    Highlight highlight_;
    std::vector<Toast> toasts_;
    std::unordered_map<std::string, PlaneAnim> planes_;
    bool mapPrimed_ = false;
    Typed notice_;

    // GPU-tessellated aircraft icon (Direct2D geometry realizations).
    ComPtr<ID2D1DeviceContext1> ctx1_;
    ComPtr<ID2D1GeometryRealization> planeFill_, planeOutline_;
    float realizedDpi_ = 0;
    struct RouteCache {
        ComPtr<ID2D1PathGeometry> path;
        double built = 0;
    };
    std::unordered_map<std::string, RouteCache> routes_;
    // Today's flown paths: geometry rebuilt only when a track gains a point.
    struct TrackGeo {
        ComPtr<ID2D1PathGeometry> seen, gap;
        size_t sig = 0;
        float alpha = 0;
        bool alive = false, init = false;
    };
    std::unordered_map<std::string, TrackGeo> trackGeo_;
    bool tracksPrimed_ = false;

    // Whole-screen modes. A change is never a cut: the last frame of the old picture is kept
    // and faded out over the new one.
    bool modeInit_ = false, night_ = false;
    Lang::Language lang_ = Lang::Language::En;
    bool langSwitched_ = false;  // first frame in a new language: retype nothing, cross-fade nothing
    Lang::Language WantLang(double now) const;
    const std::wstring& Cond(const Core::Weather::Metar& m) const { return Lang::Fr() && !m.conditionFr.empty() ? m.conditionFr : m.condition; }
    float fadeAlpha_ = 0;
    ComPtr<ID2D1Bitmap1> snap_;
    UI::Icons::IconSet icons_;
    // Icons tessellated once per size on the GPU (re-tessellating curves every frame was costly).
    struct IconMesh {
        ComPtr<ID2D1GeometryRealization> stroke, fill;
    };
    std::unordered_map<uint32_t, IconMesh> iconMesh_;
    D2D1_RECT_F auroraRect_{}, roadsRect_{};
    // Highway cameras: decoded once per new snapshot; the card cross-fades between them.
    struct CamBitmap {
        double fetched = 0;
        UINT w = 0, h = 0;          // scaled once to the tile's pixel size (sharp and cheap to draw)
        ComPtr<ID2D1Bitmap> bmp;
        uint64_t used = 0;
    };
    std::unordered_map<int, CamBitmap> camBitmaps_;
    // Roads panel: one camera cycling through the stretches; a highlight glides to its line.
    int camShown_ = -1, camPrev_ = -1;
    float camMix_ = 1, roadHlY_ = 0, roadHlA_ = 0;
    bool roadHlInit_ = false;
    // Ticker: segments are laid out once, in the language of the moment they enter, then crawl.
    struct TickSeg {
        std::wstring tag, text;
        uint32_t color = 0;
        float x = 0, w = 0, tagW = 0;
    };
    std::vector<TickSeg> ticker_;
    // When it gets dark along each stretch today (civil dusk), worked out once a day.
    struct DarkCache {
        int day = 0;
        std::vector<double> dusk, dawn;
    } dark_;
    double tickOffset_ = 0;
    size_t tickNext_ = 0;
    bool tickPrimed_ = false;
    D2D1_RECT_F tickerRect_{};
    ComPtr<ID2D1LinearGradientBrush> tickFade_;
};
}
