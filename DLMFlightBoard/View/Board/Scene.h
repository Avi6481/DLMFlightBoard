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
    struct FrameInput
    {
        double Now = 0;
        const Core::Flights::ViewModel* Vm = nullptr;   // English board
        const Core::Flights::ViewModel* VmFr = nullptr; // the same board in French
        const std::vector<Core::Flights::Aircraft>* Traffic = nullptr;
        const std::vector<Core::Weather::Metar>* Weather = nullptr;
        const std::vector<Core::Extras::WeatherAlert>* Alerts = nullptr;
        Core::Flights::FeedHealth Health;
        bool FeedConfigured = false;
        double FeedStaleSec = 60;
        bool AeroEnabled = false;
        double AeroLastOk = 0;
        std::wstring AeroError;
        std::wstring Warning;               // schedule / config problems shown on screen
        Core::Extras::AuroraOutlook Aurora; // northern lights at the mine tonight
        const Core::Roads::RoadSnapshot* Roads = nullptr;
        const Core::News::NewsSnapshot* News = nullptr;
    };

    // Draws the whole TV layout with Direct2D: header, vector map with live aircraft, flight board,
    // notifications. All motion uses frame-rate independent easing; every number comes from Style.
    class Scene
    {
    public:
        bool Init(App::Renderer* r, const Core::Config::Settings* s, const Core::Map::MapData* map);
        void SetStyle(const UI::Style::Style& st);
        void PushToast(const std::wstring& text, const std::wstring& textFr, Core::Flights::Tone tone, Core::Flights::EventKind kind, double now);
        void ReleaseDeviceResources();
        HRESULT Render(const FrameInput& in);
        // True while the night screen is fully up: the app can draw far fewer frames.
        bool Idle() const
        {
            return m_ModeInit && m_Night && m_FadeAlpha <= 0.f;
        }

    private:
        enum Font
        {
            FTitle,
            FSubtitle,
            FClock,
            FDate,
            FWxPlace,
            FWxTemp,
            FWxText,
            FSection,
            FColhead,
            FFlight,
            FSub,
            FPlace,
            FPlacesub,
            FTime,
            FDelta,
            FPill,
            FMapPlace,
            FMapWater,
            FMapRegion,
            FAirport,
            FAirportHome,
            FAirportCode,
            FPlane,
            FPlaneSmall,
            FLegend,
            FFoot,
            FNotice,
            FEmpty,
            FToast,
            FBadge,
            FPlaceSmall,
            FHeroLabel,
            FHeroDest,
            FHeroDestSmall,
            FHeroTime,
            FHeroText,
            FHeroCount,
            FOverTitle,
            FOverText,
            FAlertTitle,
            FNightClock,
            FNightDate,
            FCount
        };
        enum class Align
        {
            Left,
            Center,
            Right
        };
        struct TextEntry
        {
            ComPtr<IDWriteTextLayout> Layout;
            float Width = 0, Height = 0, Baseline = 0;
            uint64_t Frame = 0;
        };

        // Typewriter text that keeps the part that didn't change.
        struct Typed
        {
            std::wstring Text;
            int Keep = 0;
            double Start = 0;
            void Set(const std::wstring& t, double now, float cps, bool instant);
            int Count(double now, float cps) const;
            std::wstring Visible(double now, float cps) const
            {
                return Text.substr(0, (size_t)Count(now, cps));
            }
            double DoneAt(float cps) const
            {
                return Start + (Text.size() - Keep) / cps;
            }
        };
        struct RowAnim
        {
            Core::Flights::BoardRow Row;
            int Section = 0;
            float Y = 0, TargetY = 0, Alpha = 0, Rise = 0;
            bool Alive = false, Init = false;
            D2D1_COLOR_F StatusCol{}, EstCol{};
            std::wstring PrevStatus, PrevEst;
            float StatusMix = 1, EstMix = 1;
            Typed Delta;
            float Progress = -1;
            float Phase = 0; // per-row idle phase so nothing breathes in sync
        };
        struct Highlight
        {
            float Y = 0, Alpha = 0;
            int Section = -1;
            bool Init = false;
        };
        struct Toast
        {
            std::wstring Text, TextFr;
            Core::Flights::EventKind Kind = Core::Flights::EventKind::Info;
            const std::wstring& DisplayText() const
            {
                return Lang::Fr() && !TextFr.empty() ? TextFr : Text;
            }
            Core::Flights::Tone Tone = Core::Flights::Tone::Info;
            int Count = 1;
            Typed Typed;
            double HoldFrom = 0; // reading time starts once typing is done (or on a repeat)
            float Y = 0, Alpha = 0;
            bool Init = false, Dying = false, Shown = false;
        };
        struct PlaneAnim
        {
            Core::Flights::MapPlane Plane;
            D2D1_POINT_2F At{};
            float Angle = 0, Alpha = 0;
            bool Alive = false, Init = false;
            D2D1_COLOR_F Color{};
            D2D1_RECT_F Label{};
            int LabelPick = -1;
            float LabelAlpha = 0;
            bool LabelInit = false;
            // motion smoothing for live aircraft
            double OffLat = 0, OffLon = 0, LastTargetLat = 0, LastTargetLon = 0, LastFixTime = 0;
            bool SmoothInit = false;
        };

        // resources
        bool CreateFonts();
        bool CreateDeviceResources();
        ComPtr<ID2D1PathGeometry> PlaneGeometry();

        // layout + projection
        void Layout(float w, float h);
        D2D1_POINT_2F P(double lat, double lon) const;
        D2D1_POINT_2F P(Geo::LL ll) const
        {
            return P(ll.Lat, ll.Lon);
        }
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

        App::Renderer* m_Renderer = nullptr;
        ID2D1DeviceContext* m_Ctx = nullptr;
        const Core::Config::Settings* m_Settings = nullptr;
        const Core::Map::MapData* m_Map = nullptr;
        UI::Style::Style m_Style;
        const UI::Style::Theme& m_Theme = m_Style.Theme;

        ComPtr<IDWriteTextFormat> m_Fonts[FCount];
        ComPtr<IDWriteInlineObject> m_Ellipsis[FCount];
        std::unordered_map<std::wstring, TextEntry> m_TextCache;
        uint64_t m_Frame = 0;

        ComPtr<ID2D1SolidColorBrush> m_Brush;
        ComPtr<ID2D1LinearGradientBrush> m_ShadowBrush;
        ComPtr<ID2D1StrokeStyle1> m_DashStroke, m_DotStroke, m_RoundStroke, m_FixedStroke, m_FixedDashStroke;
        ComPtr<ID2D1PathGeometry> m_Plane;
        ComPtr<ID2D1Bitmap1> m_Basemap;
        bool m_DeviceReady = false;

        float m_Width = 0, m_Height = 0, m_Dpi = 96, m_LayoutW = 0, m_LayoutH = 0;
        D2D1_RECT_F m_MapRect{}, m_BoardRect{}, m_LegendRect{};
        float m_HeaderH = 92;
        Geo::LCC m_Proj;
        double m_ProjScale = 1, m_ProjCx = 0, m_ProjCy = 0;
        float m_InnerCx = 0, m_InnerCy = 0;
        std::vector<D2D1_RECT_F> m_AirportLabelRects;
        std::vector<D2D1_RECT_F> m_MapLabelRects; // town / lake / region labels baked into the basemap
        double m_LastFrameTime = 0;

        // animation state
        std::unordered_map<std::string, RowAnim> m_Rows;
        bool m_BoardPrimed = false;

        // Main card (the flight on its way in): content cross-fades when the flight changes.
        struct InboundAnim
        {
            Core::Flights::InboundInfo Shown;
            bool Has = false, Init = false;
            std::string Key;
            float Alpha = 0, Rise = 0;
            D2D1_COLOR_F StatusCol{}, TimeCol{};
            std::wstring Status, PrevStatus;
            float StatusMix = 1;
            Typed Countdown;
            float Progress = -1;
        } m_Inbound;
        struct OverAnim
        {
            Core::Flights::OverheadItem Item;
            float Y = 0, Alpha = 0;
            bool Alive = false, Init = false;
        };
        std::unordered_map<std::string, OverAnim> m_Overhead;
        bool m_OverheadPrimed = false;
        float m_LaterTop = 0, m_OverTop = 0, m_AlertH = 0, m_AlertAlpha = 0, m_HeroH = 312;
        std::vector<Core::Extras::WeatherAlert> m_AlertShown;
        std::unordered_map<std::string, ComPtr<ID2D1PathGeometry>> m_AlertGeo;
        std::unordered_map<std::wstring, ComPtr<ID2D1PathGeometry>> m_AccentGeo;
        float m_SecDy = 0; // departures section top (eased, so it never jumps)
        float m_RowsTop[2] = {0, 0};
        Highlight m_Highlight;
        std::vector<Toast> m_Toasts;
        std::unordered_map<std::string, PlaneAnim> m_Planes;
        bool m_MapPrimed = false;
        Typed m_Notice;

        // GPU-tessellated aircraft icon (Direct2D geometry realizations).
        ComPtr<ID2D1DeviceContext1> m_Ctx1;
        ComPtr<ID2D1GeometryRealization> m_PlaneFill, m_PlaneOutline;
        float m_RealizedDpi = 0;
        struct RouteCache
        {
            ComPtr<ID2D1PathGeometry> Path;
            double Built = 0;
        };
        std::unordered_map<std::string, RouteCache> m_Routes;
        // Today's flown paths: geometry rebuilt only when a track gains a point.
        struct TrackGeo
        {
            ComPtr<ID2D1PathGeometry> Seen, Gap;
            size_t Sig = 0;
            float Alpha = 0;
            bool Alive = false, Init = false;
        };
        std::unordered_map<std::string, TrackGeo> m_TrackGeo;
        bool m_TracksPrimed = false;

        // Whole-screen modes. A change is never a cut: the last frame of the old picture is kept
        // and faded out over the new one.
        bool m_ModeInit = false, m_Night = false;
        Lang::Language m_Lang = Lang::Language::En;
        bool m_LangSwitched = false; // first frame in a new language: retype nothing, cross-fade nothing
        Lang::Language WantLang(double now) const;
        const std::wstring& Cond(const Core::Weather::Metar& m) const
        {
            return Lang::Fr() && !m.ConditionFr.empty() ? m.ConditionFr : m.Condition;
        }
        float m_FadeAlpha = 0;
        ComPtr<ID2D1Bitmap1> m_Snap;
        UI::Icons::IconSet m_Icons;
        // Icons tessellated once per size on the GPU (re-tessellating curves every frame was costly).
        struct IconMesh
        {
            ComPtr<ID2D1GeometryRealization> Stroke, Fill;
        };
        std::unordered_map<uint32_t, IconMesh> m_IconMesh;
        D2D1_RECT_F m_AuroraRect{}, m_RoadsRect{};
        // Highway cameras: decoded once per new snapshot; the card cross-fades between them.
        struct CamBitmap
        {
            double Fetched = 0;
            UINT W = 0, H = 0; // scaled once to the tile's pixel size (sharp and cheap to draw)
            ComPtr<ID2D1Bitmap> Bmp;
            uint64_t Used = 0;
        };
        std::unordered_map<int, CamBitmap> m_CamBitmaps;
        // Roads panel: one camera cycling through the stretches; a highlight glides to its line.
        int m_CamShown = -1, m_CamPrev = -1;
        float m_CamMix = 1, m_RoadHlY = 0, m_RoadHlA = 0;
        bool m_RoadHlInit = false;
        // Ticker: segments are laid out once, in the language of the moment they enter, then crawl.
        struct TickSeg
        {
            std::wstring Tag, Text;
            uint32_t Color = 0;
            float X = 0, W = 0, TagW = 0;
        };
        std::vector<TickSeg> m_Ticker;
        // When it gets dark along each stretch today (civil dusk), worked out once a day.
        struct DarkCache
        {
            int Day = 0;
            std::vector<double> Dusk, Dawn;
        } m_Dark;
        double m_TickOffset = 0;
        size_t m_TickNext = 0;
        bool m_TickPrimed = false;
        D2D1_RECT_F m_TickerRect{};
        ComPtr<ID2D1LinearGradientBrush> m_TickFade;
    };
}
