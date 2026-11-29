#include "View/Board/Scene.h"

#include <unordered_set>

namespace View::Board
{
    using D2D1::Matrix3x2F;

    static D2D1_COLOR_F C(uint32_t rgb, float a = 1.f)
    {
        return D2D1::ColorF(rgb, a);
    }

    static D2D1_COLOR_F Alpha(D2D1_COLOR_F c, float a)
    {
        c.a *= a;
        return c;
    }

    // Frame-rate independent glide toward a target; ~95% there after 3/speed seconds.
    static float Ease(float v, float target, float speed, float dt)
    {
        float r = v + (target - v) * (1.f - std::exp(-speed * dt));
        return std::fabs(r - target) < 0.02f ? target : r; // snap the last fraction
    }

    static D2D1_COLOR_F Mix(D2D1_COLOR_F a, D2D1_COLOR_F b, float k)
    {
        return {a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k, 1.f};
    }

    static D2D1_COLOR_F EaseColor(D2D1_COLOR_F c, D2D1_COLOR_F t, float speed, float dt)
    {
        float k = 1.f - std::exp(-speed * dt);
        return {c.r + (t.r - c.r) * k, c.g + (t.g - c.g) * k, c.b + (t.b - c.b) * k, c.a + (t.a - c.a) * k};
    }

    static float Hash01(const std::string& s)
    {
        uint32_t h = 2166136261u;
        for (char c : s)
            h = (h ^ (uint8_t)c) * 16777619u;
        return (h % 10000) / 10000.f;
    }

    static bool Overlaps(const D2D1_RECT_F& a, const D2D1_RECT_F& b, float pad = 0)
    {
        return !(a.right + pad <= b.left || b.right + pad <= a.left || a.bottom + pad <= b.top || b.bottom + pad <= a.top);
    }

    static bool Inside(const D2D1_RECT_F& outer, const D2D1_RECT_F& r)
    {
        return r.left >= outer.left && r.right <= outer.right && r.top >= outer.top && r.bottom <= outer.bottom;
    }

    static D2D1_RECT_F Deflate(D2D1_RECT_F r, float l, float t, float rr, float b)
    {
        return {r.left + l, r.top + t, r.right - rr, r.bottom - b};
    }

    static const wchar_t* Compass(int deg)
    {
        return Lang::Compass8((int)std::floor((deg + 22.5) / 45.0));
    }

    static constexpr float TwoPi = 6.2831853f;

    // ====================================================================== typewriter

    void Scene::Typed::Set(const std::wstring& t, double now, float cps, bool instant)
    {
        if (t == Text && (Keep > 0 || Start > 0 || t.empty()))
            return;
        int visible = Text.empty() ? 0 : Count(now, cps);
        int k = 0;
        size_t lim = std::min(Text.size(), t.size());
        while (k < (int)lim && Text[k] == t[k])
            ++k;
        Keep = instant ? (int)t.size() : std::min(k, visible);
        Text = t;
        Start = now;
    }

    int Scene::Typed::Count(double now, float cps) const
    {
        int n = Keep + (int)std::floor(std::max(0.0, now - Start) * cps);
        return std::clamp(n, 0, (int)Text.size());
    }

    // ====================================================================== setup

    bool Scene::Init(App::Renderer* r, const Core::Config::Settings* s, const Core::Map::MapData* map)
    {
        m_Renderer = r;
        m_Settings = s;
        m_Map = map;
        m_Proj.Init(47.0, -80.0, 44.5, 49.5);
        if (!CreateFonts())
            return false;
        if (!m_Icons.Init(m_Renderer->Factory()))
            Log(L"icons could not be built");

        auto f = m_Renderer->Factory();
        const float dash[] = {3.f, 3.f};
        const float dashFine[] = {2.f, 2.f};
        const float dots[] = {0.01f, 2.4f};
        f->CreateStrokeStyle(D2D1::StrokeStyleProperties1(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT,
                                                          D2D1_LINE_JOIN_ROUND, 10.f, D2D1_DASH_STYLE_CUSTOM, 0.f),
                             dash, 2, &m_DashStroke);
        f->CreateStrokeStyle(D2D1::StrokeStyleProperties1(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                                          D2D1_LINE_JOIN_ROUND, 10.f, D2D1_DASH_STYLE_CUSTOM, 0.f),
                             dots, 2, &m_DotStroke);
        f->CreateStrokeStyle(D2D1::StrokeStyleProperties1(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                                          D2D1_LINE_JOIN_ROUND),
                             nullptr, 0, &m_RoundStroke);
        f->CreateStrokeStyle(D2D1::StrokeStyleProperties1(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                                          D2D1_LINE_JOIN_ROUND, 10.f, D2D1_DASH_STYLE_SOLID, 0.f,
                                                          D2D1_STROKE_TRANSFORM_TYPE_FIXED),
                             nullptr, 0, &m_FixedStroke);
        f->CreateStrokeStyle(D2D1::StrokeStyleProperties1(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT,
                                                          D2D1_LINE_JOIN_ROUND, 10.f, D2D1_DASH_STYLE_CUSTOM, 0.f,
                                                          D2D1_STROKE_TRANSFORM_TYPE_FIXED),
                             dashFine, 2, &m_FixedDashStroke);
        m_Plane = PlaneGeometry();
        return m_Plane != nullptr;
    }

    void Scene::SetStyle(const UI::Style::Style& st)
    {
        m_Style = st;
        m_Basemap.Reset(); // map colours may have changed
        m_TickFade.Reset();
        m_LayoutW = 0; // sizes may have changed
    }

    void Scene::PushToast(const std::wstring& text, const std::wstring& textFr, Core::Flights::Tone tone, Core::Flights::EventKind kind, double now)
    {
        for (auto& t : m_Toasts)
        {
            if (!t.Dying && t.Text == text)
            {
                ++t.Count;        // duplicates merge into one card with a count badge
                t.HoldFrom = now; // and the reading time starts over
                return;
            }
        }
        Toast t;
        t.Text = text;
        t.TextFr = textFr;
        t.Tone = tone;
        t.Kind = kind;
        t.HoldFrom = now;
        m_Toasts.insert(m_Toasts.begin(), t); // newest on top
        if (m_Toasts.size() > 12)
            m_Toasts.pop_back();
    }

    bool Scene::CreateFonts()
    {
        auto dw = m_Renderer->DWrite();
        ComPtr<IDWriteFontCollection> sys;
        dw->GetSystemFontCollection(&sys);
        UINT32 idx = 0;
        BOOL exists = FALSE;
        if (sys)
            sys->FindFamilyName(L"Bahnschrift", &idx, &exists);
        const wchar_t* main = exists ? L"Bahnschrift" : L"Segoe UI";
        if (!exists)
            Log(L"Bahnschrift font not found; using Segoe UI");

        struct Def
        {
            const wchar_t* Family;
            DWRITE_FONT_WEIGHT Weight;
            DWRITE_FONT_STYLE Style;
            float Size;
        };
        const auto sb = DWRITE_FONT_WEIGHT_SEMI_BOLD, rg = DWRITE_FONT_WEIGHT_REGULAR, sl = DWRITE_FONT_WEIGHT_SEMI_LIGHT;
        const auto n = DWRITE_FONT_STYLE_NORMAL;
        const Def defs[FCount] = {
            {main, sb, n, 30},                               // F_TITLE
            {main, rg, n, 14},                               // F_SUBTITLE
            {main, sl, n, 54},                               // F_CLOCK
            {main, rg, n, 14},                               // F_DATE
            {main, sb, n, 13},                               // F_WX_PLACE
            {main, sb, n, 26},                               // F_WX_TEMP
            {main, rg, n, 14},                               // F_WX_TEXT
            {main, sb, n, 22},                               // F_SECTION
            {main, rg, n, 13},                               // F_COLHEAD
            {main, sb, n, 26},                               // F_FLIGHT
            {main, rg, n, 15},                               // F_SUB
            {main, sb, n, 22},                               // F_PLACE
            {main, rg, n, 14},                               // F_PLACESUB
            {main, sb, n, 26},                               // F_TIME
            {main, sb, n, 14},                               // F_DELTA
            {main, sb, n, 14},                               // F_PILL
            {main, rg, n, 13},                               // F_MAP_PLACE
            {L"Segoe UI", rg, DWRITE_FONT_STYLE_ITALIC, 14}, // F_MAP_WATER
            {main, sl, n, 17},                               // F_MAP_REGION
            {main, sb, n, 16},                               // F_AIRPORT
            {main, sb, n, 18},                               // F_AIRPORT_HOME
            {main, rg, n, 13},                               // F_AIRPORT_CODE
            {main, sb, n, 17},                               // F_PLANE
            {main, rg, n, 14},                               // F_PLANE_SMALL
            {main, rg, n, 14},                               // F_LEGEND
            {main, rg, n, 14},                               // F_FOOT
            {main, rg, n, 17},                               // F_NOTICE
            {main, rg, n, 16},                               // F_EMPTY
            {main, rg, n, 16},                               // F_TOAST
            {main, sb, n, 13},                               // F_BADGE
            {main, sb, n, 18},                               // F_PLACE_SMALL (long multi-stop destinations)
            {main, sb, n, 13},                               // F_HERO_LABEL
            {main, sb, n, 46},                               // F_HERO_DEST
            {main, sb, n, 32},                               // F_HERO_DEST_SMALL
            {main, sl, n, 64},                               // F_HERO_TIME
            {main, rg, n, 19},                               // F_HERO_TEXT
            {main, sb, n, 22},                               // F_HERO_COUNT
            {main, sb, n, 17},                               // F_OVER_TITLE
            {main, rg, n, 15},                               // F_OVER_TEXT
            {main, sb, n, 19},                               // F_ALERT_TITLE
            {main, sl, n, 200},                              // F_NIGHT_CLOCK
            {main, sb, n, 20},                               // F_NIGHT_DATE
        };
        for (int i = 0; i < FCount; ++i)
        {
            if (FAILED(dw->CreateTextFormat(defs[i].Family, nullptr, defs[i].Weight, defs[i].Style,
                                            DWRITE_FONT_STRETCH_NORMAL, defs[i].Size, L"en-ca", &m_Fonts[i])))
                return false;
            m_Fonts[i]->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            dw->CreateEllipsisTrimmingSign(m_Fonts[i].Get(), &m_Ellipsis[i]);
        }
        return true;
    }

    bool Scene::CreateDeviceResources()
    {
        m_Ctx = m_Renderer->Context();
        if (FAILED(m_Ctx->CreateSolidColorBrush(C(0xFFFFFF), &m_Brush)))
            return false;
        D2D1_GRADIENT_STOP stops[2] = {{0.f, C(m_Theme.Shadow, 0.f)}, {1.f, C(m_Theme.Shadow, 0.45f)}};
        ComPtr<ID2D1GradientStopCollection> coll;
        m_Ctx->CreateGradientStopCollection(stops, 2, &coll);
        m_Ctx->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0, 0}, {1, 0}), coll.Get(), &m_ShadowBrush);
        m_Basemap.Reset();
        m_DeviceReady = true;
        return true;
    }

    void Scene::ReleaseDeviceResources()
    {
        m_Brush.Reset();
        m_ShadowBrush.Reset();
        m_Basemap.Reset();
        m_PlaneFill.Reset();
        m_PlaneOutline.Reset();
        m_Ctx1.Reset();
        m_Snap.Reset();
        m_FadeAlpha = 0;
        m_CamBitmaps.clear();
        m_TickFade.Reset();
        m_IconMesh.clear();
        m_Routes.clear();
        m_RealizedDpi = 0;
        m_DeviceReady = false;
    }

    ComPtr<ID2D1PathGeometry> Scene::PlaneGeometry()
    {
        // Top-down airliner silhouette, nose pointing up (-y), roughly 28 x 29 DIPs.
        const D2D1_POINT_2F right[] = {{2.1f, -4.0f}, {14.0f, 2.2f}, {14.0f, 4.6f}, {2.1f, 1.8f}, {1.6f, 9.2f}, {5.6f, 12.0f}, {5.6f, 13.8f}, {0.0f, 12.6f}};
        ComPtr<ID2D1PathGeometry> g;
        if (FAILED(m_Renderer->Factory()->CreatePathGeometry(&g)))
            return nullptr;
        ComPtr<ID2D1GeometrySink> sink;
        g->Open(&sink);
        sink->BeginFigure({0.f, -15.f}, D2D1_FIGURE_BEGIN_FILLED);
        sink->AddBezier(D2D1::BezierSegment({1.3f, -15.f}, {2.1f, -13.6f}, {2.1f, -11.5f}));
        sink->AddLines(right, ARRAYSIZE(right));
        for (int i = ARRAYSIZE(right) - 2; i >= 0; --i)
            sink->AddLine({-right[i].x, right[i].y});
        sink->AddLine({-2.1f, -11.5f});
        sink->AddBezier(D2D1::BezierSegment({-2.1f, -13.6f}, {-1.3f, -15.f}, {0.f, -15.f}));
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        sink->Close();
        return g;
    }

    // ====================================================================== text helpers

    ID2D1SolidColorBrush* Scene::Br(D2D1_COLOR_F c)
    {
        m_Brush->SetColor(c);
        return m_Brush.Get();
    }

    D2D1_COLOR_F Scene::ToneColor(Core::Flights::Tone t) const
    {
        switch (t)
        {
            case Core::Flights::Tone::Good:
                return C(m_Theme.Good);
            case Core::Flights::Tone::Early:
                return C(m_Theme.Early);
            case Core::Flights::Tone::Warn:
                return C(m_Theme.Warn);
            case Core::Flights::Tone::Bad:
                return C(m_Theme.Bad);
            case Core::Flights::Tone::Info:
                return C(m_Theme.Info);
            case Core::Flights::Tone::Muted:
                return C(m_Theme.TextDisabled);
            case Core::Flights::Tone::Accent:
                return C(m_Theme.Accent);
            default:
                return C(m_Theme.TextSoft);
        }
    }

    float Scene::Snap(float v) const
    {
        float k = m_Dpi / 96.f;
        return std::round(v * k) / k;
    }

    // 1-device-pixel line sitting exactly on the pixel grid (never blurred across two rows).
    void Scene::HLine(float x0, float x1, float y, D2D1_COLOR_F c)
    {
        float k = m_Dpi / 96.f;
        float y0 = std::floor(y * k) / k;
        float h = std::max(1.f, std::round(k)) / k;
        m_Ctx->FillRectangle({Snap(x0), y0, Snap(x1), y0 + h}, Br(c));
    }

    void Scene::LeftAccent(D2D1_RECT_F card, float radius, float thickness, D2D1_COLOR_F color)
    {
        float h = card.bottom - card.top;
        if (h <= 0 || thickness <= 0 || color.a <= 0.003f)
            return;
        radius = std::min(radius, h * 0.5f);
        wchar_t key[64];
        swprintf_s(key, L"%.2f|%.2f|%.2f", h, radius, thickness);
        ComPtr<ID2D1PathGeometry>& geo = m_AccentGeo[key];
        if (!geo)
        {
            // A band of `thickness` that runs down the card's left edge and wraps both rounded
            // corners with it: the card outline minus the same outline pulled in by `thickness`,
            // kept up to where the corner arcs meet the straight top and bottom edges. Outer and
            // inner arcs share a centre, so the bar bends with the card and ends cleanly.
            auto f = m_Renderer->Factory();
            float w = radius * 4.f + thickness * 2.f;
            float ri = std::max(0.f, radius - thickness);
            float reach = std::max(radius, thickness);
            ComPtr<ID2D1RoundedRectangleGeometry> outer, inner;
            ComPtr<ID2D1RectangleGeometry> strip;
            ComPtr<ID2D1PathGeometry> band;
            if (FAILED(f->CreateRoundedRectangleGeometry(D2D1::RoundedRect({0, 0, w, h}, radius, radius), &outer)) ||
                FAILED(f->CreateRoundedRectangleGeometry(D2D1::RoundedRect({thickness, thickness, w + thickness, h - thickness}, ri, ri), &inner)) ||
                FAILED(f->CreateRectangleGeometry({0, 0, reach, h}, &strip)) || FAILED(f->CreatePathGeometry(&band)) ||
                FAILED(f->CreatePathGeometry(&geo)))
            {
                geo.Reset();
                return;
            }
            ComPtr<ID2D1GeometrySink> sink;
            band->Open(&sink);
            outer->CombineWithGeometry(inner.Get(), D2D1_COMBINE_MODE_EXCLUDE, nullptr, 0.02f, sink.Get());
            sink->Close();
            sink.Reset();
            geo->Open(&sink);
            band->CombineWithGeometry(strip.Get(), D2D1_COMBINE_MODE_INTERSECT, nullptr, 0.02f, sink.Get());
            sink->Close();
        }
        D2D1_MATRIX_3X2_F old;
        m_Ctx->GetTransform(&old);
        m_Ctx->SetTransform(Matrix3x2F::Translation(Snap(card.left), Snap(card.top)) * *Matrix3x2F::ReinterpretBaseType(&old));
        m_Ctx->FillGeometry(geo.Get(), Br(color));
        m_Ctx->SetTransform(old);
    }

    void Scene::Card(D2D1_RECT_F rc, D2D1_COLOR_F fill, D2D1_COLOR_F accent, float alpha, bool shadow)
    {
        float r = m_Style.Board.Corner;
        rc = {Snap(rc.left), Snap(rc.top), Snap(rc.right), Snap(rc.bottom)};
        if (shadow)
            m_Ctx->FillRoundedRectangle(D2D1::RoundedRect({rc.left + 2, rc.top + 2, rc.right + 2, rc.bottom + 2}, r, r),
                                        Br(C(m_Theme.Shadow, 0.35f * alpha)));
        m_Ctx->FillRoundedRectangle(D2D1::RoundedRect(rc, r, r), Br(Alpha(fill, alpha)));
        int style = m_Style.Board.CardAccent;
        D2D1_COLOR_F border = C(m_Theme.Border, alpha);
        float k = 96.f / m_Dpi; // 1 device pixel, drawn inside the edge
        if (style == 0)
        {
            // Border first, accent on top: the coloured bar is the card's left edge, so the dark
            // outline must not cut a seam into it.
            m_Ctx->DrawRoundedRectangle(D2D1::RoundedRect(Deflate(rc, k * 0.5f, k * 0.5f, k * 0.5f, k * 0.5f), r - k * 0.5f, r - k * 0.5f),
                                        Br(border), k);
            LeftAccent(rc, r, m_Style.Board.AccentBar, Alpha(accent, alpha));
            return;
        }
        else if (style == 1)
        {
            border = Alpha(accent, m_Style.Board.AccentBorderAlpha * alpha); // "borders are the accent at low alpha"
        }
        else if (style == 2)
        {
            // Line along the top edge, clipped to the rounded corners (like the header's accent line).
            ComPtr<ID2D1RoundedRectangleGeometry> rr;
            m_Renderer->Factory()->CreateRoundedRectangleGeometry(D2D1::RoundedRect(rc, r, r), &rr);
            if (rr)
            {
                float t = std::max(1.f, std::round(2.f * m_Dpi / 96.f)) * 96.f / m_Dpi;
                m_Ctx->PushAxisAlignedClip({rc.left, rc.top, rc.right, rc.top + t}, D2D1_ANTIALIAS_MODE_ALIASED);
                m_Ctx->FillGeometry(rr.Get(), Br(Alpha(accent, alpha)));
                m_Ctx->PopAxisAlignedClip();
            }
        }
        m_Ctx->DrawRoundedRectangle(D2D1::RoundedRect(Deflate(rc, k * 0.5f, k * 0.5f, k * 0.5f, k * 0.5f), r - k * 0.5f, r - k * 0.5f),
                                    Br(border), k);
    }

    void Scene::SectionBreak(const std::wstring& label, float x, float right, float y, const std::wstring& rightText,
                             float alpha)
    {
        float lw = Text(FHeroLabel, label, x, y, C(m_Theme.TextDisabled, alpha), Align::Left, 0, 3.f).width;
        float rw = rightText.empty() ? 0.f
                                     : Text(FColhead, rightText, right, y, C(m_Theme.TextDisabled, alpha), Align::Right, 0, 2.f).width;
        float midY = y - 4.5f; // middle of the capitals
        float x0 = x + lw + 8.f, x1 = right - (rw > 0 ? rw + 8.f : 0.f);
        if (x1 > x0 + 4)
            HLine(x0, x1, midY, C(m_Theme.Border, 0.5f * alpha));
    }

    Scene::TextEntry* Scene::GetText(int font, const std::wstring& s, float maxW, float spacing)
    {
        std::wstring key = std::to_wstring(font) + L'|' + std::to_wstring((int)maxW) + L'|' +
                           std::to_wstring((int)(spacing * 10)) + L'|' + s;
        auto it = m_TextCache.find(key);
        if (it != m_TextCache.end())
        {
            it->second.Frame = m_Frame;
            return &it->second;
        }
        TextEntry e;
        if (FAILED(m_Renderer->DWrite()->CreateTextLayout(s.c_str(), (UINT32)s.size(), m_Fonts[font].Get(),
                                                          maxW > 0 ? maxW : 8192.f, 1024.f, &e.Layout)))
            return nullptr;
        if (maxW > 0)
        {
            DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
            e.Layout->SetTrimming(&trim, m_Ellipsis[font].Get());
        }
        if (spacing != 0 && !s.empty())
        {
            ComPtr<IDWriteTextLayout1> l1;
            if (SUCCEEDED(e.Layout.As(&l1)))
                l1->SetCharacterSpacing(0, spacing, 0, {0, (UINT32)s.size()});
        }
        DWRITE_TEXT_METRICS m{};
        e.Layout->GetMetrics(&m);
        e.Width = std::max(0.f, m.width - (spacing > 0 ? spacing : 0));
        if (maxW > 0)
            e.Width = std::min(e.Width, maxW);
        e.Height = m.height;
        DWRITE_LINE_METRICS lm{};
        UINT32 count = 0;
        e.Layout->GetLineMetrics(&lm, 1, &count);
        e.Baseline = lm.baseline;
        e.Frame = m_Frame;
        return &m_TextCache.emplace(std::move(key), std::move(e)).first->second;
    }

    D2D1_SIZE_F Scene::Text(int font, const std::wstring& s, float x, float baseline, D2D1_COLOR_F c, Align a, float maxW,
                            float spacing)
    {
        if (s.empty() || c.a <= 0.003f)
            return {0, 0};
        TextEntry* e = GetText(font, s, maxW, spacing);
        if (!e)
            return {0, 0};
        float x0 = a == Align::Left ? x : (a == Align::Center ? x - e->Width / 2 : x - e->Width);
        // Pixel-snap the origin: sub-pixel text looks soft.
        m_Ctx->DrawTextLayout({Snap(x0), Snap(baseline - e->Baseline)}, e->Layout.Get(), Br(c), D2D1_DRAW_TEXT_OPTIONS_NONE);
        return {e->Width, e->Height};
    }

    float Scene::TextWidth(int font, const std::wstring& s, float spacing)
    {
        if (s.empty())
            return 0;
        TextEntry* e = GetText(font, s, 0, spacing);
        return e ? e->Width : 0;
    }

    // ====================================================================== layout / projection

    void Scene::Layout(float w, float h)
    {
        if (w == m_LayoutW && h == m_LayoutH && m_Dpi > 0)
            return;
        m_LayoutW = w;
        m_LayoutH = h;
        m_Basemap.Reset();
        m_Planes.clear();
        m_Routes.clear();
        m_AlertGeo.clear();
        m_TrackGeo.clear();
        m_TracksPrimed = false;
        m_MapPrimed = false;

        float k = m_Dpi / 96.f;
        auto snap = [k](float v)
        { return std::round(v * k) / k; };
        m_HeaderH = snap(92);
        float boardW = snap(std::clamp(w * 0.455f, 760.f, 920.f));
        // Left column: the map, and under it the Ontario 511 panel when roads are set up.
        bool roads = m_Settings->RoadsEnabled && !m_Settings->RoadsKey.empty() && !m_Settings->RoadRoutes.empty() && m_Style.Board.RoadsPanel > 0;
        float panelH = roads ? snap(m_Style.Board.RoadsPanel) : 0.f;
        float tickH = m_Settings->TickerEnabled ? snap(m_Style.Ticker.Height) : 0.f;
        float bottom = h - tickH;
        m_MapRect = {0, m_HeaderH, snap(w - boardW), bottom - panelH};
        m_RoadsRect = {0, bottom - panelH, w, bottom}; // full width, under the map and the board
        m_BoardRect = {m_MapRect.right, m_HeaderH, w, bottom - panelH};
        m_TickerRect = {0, bottom, w, h};

        double minX = 1e18, maxX = -1e18, minY = 1e18, maxY = -1e18;
        for (int i = 0; i <= 24; ++i)
        {
            double f = i / 24.0;
            double lat = m_Settings->MapMinLat + (m_Settings->MapMaxLat - m_Settings->MapMinLat) * f;
            double lon = m_Settings->MapMinLon + (m_Settings->MapMaxLon - m_Settings->MapMinLon) * f;
            const double pts[4][2] = {{lat, m_Settings->MapMinLon}, {lat, m_Settings->MapMaxLon}, {m_Settings->MapMinLat, lon}, {m_Settings->MapMaxLat, lon}};
            for (const auto& p : pts)
            {
                double x, y;
                m_Proj.Project(p[0], p[1], x, y);
                minX = std::min(minX, x);
                maxX = std::max(maxX, x);
                minY = std::min(minY, y);
                maxY = std::max(maxY, y);
            }
        }
        D2D1_RECT_F inner = Deflate(m_MapRect, 40, 60, 40, 72);
        m_ProjScale = std::min((inner.right - inner.left) / (maxX - minX), (inner.bottom - inner.top) / (maxY - minY));
        m_ProjCx = (minX + maxX) / 2;
        m_ProjCy = (minY + maxY) / 2;
        m_InnerCx = (inner.left + inner.right) / 2;
        m_InnerCy = (inner.top + inner.bottom) / 2;

        m_LegendRect = {m_MapRect.left + 20, m_MapRect.bottom - 16 - 36, m_MapRect.left + 20 + 700, m_MapRect.bottom - 16};

        m_AirportLabelRects.clear();
        const Core::Config::Airport* home = m_Settings->Home();
        for (const auto& ap : m_Settings->Airports)
        {
            if (!ap.ShowOnMap)
                continue;
            D2D1_POINT_2F p = P(ap.Ll());
            bool isHome = home && ap.Code == home->Code;
            float labelW = std::max(TextWidth(isHome ? FAirportHome : FAirport, ap.City, 1.5f),
                                    TextWidth(FAirportCode, Widen(ap.Code), 1.2f));
            float lx = p.x + (isHome ? 24.f : 16.f);
            m_AirportLabelRects.push_back({p.x - (isHome ? 20.f : 16.f), p.y - 20, lx + labelW + 4, p.y + 24});
        }
    }

    D2D1_POINT_2F Scene::P(double lat, double lon) const
    {
        double x, y;
        m_Proj.Project(lat, lon, x, y);
        return {m_InnerCx + (float)((x - m_ProjCx) * m_ProjScale), m_InnerCy - (float)((y - m_ProjCy) * m_ProjScale)};
    }

    float Scene::ScreenAngle(Geo::LL at, double bearingDeg) const
    {
        D2D1_POINT_2F a = P(at), b = P(Geo::Destination(at, bearingDeg, 5.0));
        return (float)(std::atan2(b.x - a.x, -(b.y - a.y)) / Geo::Deg);
    }

    // ====================================================================== basemap

    ComPtr<ID2D1PathGeometry> Scene::LayerPath(const Core::Map::MapLayer* layer, bool closed, int minClass, int maxClass)
    {
        if (!layer)
            return nullptr;
        ComPtr<ID2D1PathGeometry> g;
        if (FAILED(m_Renderer->Factory()->CreatePathGeometry(&g)))
            return nullptr;
        ComPtr<ID2D1GeometrySink> sink;
        g->Open(&sink);
        sink->SetFillMode(D2D1_FILL_MODE_ALTERNATE);
        D2D1_RECT_F vis = Deflate(m_MapRect, -80, -80, -80, -80);
        std::vector<D2D1_POINT_2F> pts;
        for (const auto& f : layer->Features)
        {
            if (f.Klass < minClass || f.Klass > maxClass)
                continue;
            for (const auto& part : f.Parts)
            {
                if (part.size() < (closed ? 3u : 2u))
                    continue;
                pts.clear();
                D2D1_RECT_F bb{1e9f, 1e9f, -1e9f, -1e9f};
                for (const auto& mp : part)
                {
                    D2D1_POINT_2F p = P(mp.Lat, mp.Lon);
                    pts.push_back(p);
                    bb.left = std::min(bb.left, p.x);
                    bb.top = std::min(bb.top, p.y);
                    bb.right = std::max(bb.right, p.x);
                    bb.bottom = std::max(bb.bottom, p.y);
                }
                if (!Overlaps(bb, vis))
                    continue;
                sink->BeginFigure(pts[0], closed ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
                sink->AddLines(pts.data() + 1, (UINT32)pts.size() - 1);
                sink->EndFigure(closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
            }
        }
        sink->Close();
        return g;
    }

    ComPtr<ID2D1PathGeometry> Scene::GreatCirclePath(Geo::LL a, Geo::LL b, int segments)
    {
        ComPtr<ID2D1PathGeometry> g;
        if (FAILED(m_Renderer->Factory()->CreatePathGeometry(&g)))
            return nullptr;
        ComPtr<ID2D1GeometrySink> sink;
        g->Open(&sink);
        sink->BeginFigure(P(a), D2D1_FIGURE_BEGIN_HOLLOW);
        for (int i = 1; i <= segments; ++i)
            sink->AddLine(P(Geo::Intermediate(a, b, (double)i / segments)));
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        sink->Close();
        return g;
    }

    ComPtr<ID2D1PathGeometry> Scene::CirclePath(Geo::LL c, double radiusNm)
    {
        ComPtr<ID2D1PathGeometry> g;
        if (FAILED(m_Renderer->Factory()->CreatePathGeometry(&g)))
            return nullptr;
        ComPtr<ID2D1GeometrySink> sink;
        g->Open(&sink);
        sink->BeginFigure(P(Geo::Destination(c, 0, radiusNm)), D2D1_FIGURE_BEGIN_HOLLOW);
        for (int i = 1; i < 144; ++i)
            sink->AddLine(P(Geo::Destination(c, i * 2.5, radiusNm)));
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        sink->Close();
        return g;
    }

    void Scene::BuildBasemap(float dpi)
    {
        float k = dpi / 96.f;
        UINT pw = (UINT)std::lround((m_MapRect.right - m_MapRect.left) * k);
        UINT ph = (UINT)std::lround((m_MapRect.bottom - m_MapRect.top) * k);
        if (pw == 0 || ph == 0)
            return;
        D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_TARGET, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi,
            dpi);
        if (FAILED(m_Ctx->CreateBitmap(D2D1::SizeU(pw, ph), nullptr, 0, &bp, &m_Basemap)))
        {
            m_Basemap.Reset();
            return;
        }
        m_Ctx->SetTarget(m_Basemap.Get());
        m_Ctx->SetDpi(dpi, dpi);
        m_Ctx->BeginDraw();
        m_Ctx->SetTransform(Matrix3x2F::Translation(-m_MapRect.left, -m_MapRect.top));
        m_Ctx->Clear(C(m_Theme.Water));

        if (m_Map && !m_Map->Empty())
        {
            // Polygons are filled one feature at a time: the two lake sources overlap, and a
            // combined even-odd fill would cancel the duplicates out.
            auto fillEach = [&](const Core::Map::MapLayer* layer, uint32_t fill, uint32_t edge, float edgeW)
            {
                if (!layer)
                    return;
                for (const auto& f : layer->Features)
                {
                    Core::Map::MapLayer one;
                    one.Features.push_back(f);
                    if (auto g = LayerPath(&one, true, 0, 255))
                    {
                        m_Ctx->FillGeometry(g.Get(), Br(C(fill)));
                        m_Ctx->DrawGeometry(g.Get(), Br(C(edge)), edgeW, m_RoundStroke.Get());
                    }
                }
            };
            fillEach(m_Map->Layer(Core::Map::MapLayerId::Land), m_Theme.Land, m_Theme.LandEdge, 1.0f);
            if (auto rivers = LayerPath(m_Map->Layer(Core::Map::MapLayerId::Rivers), false, 0, 7))
                m_Ctx->DrawGeometry(rivers.Get(), Br(C(m_Theme.River)), 1.1f, m_RoundStroke.Get());
            if (auto rivers2 = LayerPath(m_Map->Layer(Core::Map::MapLayerId::Rivers), false, 8, 9))
                m_Ctx->DrawGeometry(rivers2.Get(), Br(C(m_Theme.River, 0.8f)), 0.7f, m_RoundStroke.Get());
            fillEach(m_Map->Layer(Core::Map::MapLayerId::Lakes), m_Theme.Water, m_Theme.LakeEdge, 0.9f);
            if (auto minor = LayerPath(m_Map->Layer(Core::Map::MapLayerId::Roads), false, 2, 2))
                m_Ctx->DrawGeometry(minor.Get(), Br(C(m_Theme.RoadMinor)), 0.9f, m_RoundStroke.Get());
            if (auto major = LayerPath(m_Map->Layer(Core::Map::MapLayerId::Roads), false, 1, 1))
                m_Ctx->DrawGeometry(major.Get(), Br(C(m_Theme.RoadMajor)), 1.4f, m_RoundStroke.Get());
            if (auto borders = LayerPath(m_Map->Layer(Core::Map::MapLayerId::Borders), false, 0, 1))
                m_Ctx->DrawGeometry(borders.Get(), Br(C(m_Theme.MapBorder)), 1.2f, m_DashStroke.Get());
        }

        const Core::Config::Airport* home = m_Settings->Home();
        if (home)
        {
            for (const auto& ap : m_Settings->Airports)
            {
                if (!ap.ShowOnMap || !ap.Route || ap.Code == home->Code)
                    continue;
                if (auto gc = GreatCirclePath(ap.Ll(), home->Ll(), 64))
                    m_Ctx->DrawGeometry(gc.Get(), Br(C(m_Theme.Route, 0.9f)), 1.6f, m_DashStroke.Get());
            }
            for (double nm : m_Settings->MapRangeRingsNm)
            {
                if (nm <= 0)
                    continue;
                if (auto ring = CirclePath(home->Ll(), nm))
                    m_Ctx->DrawGeometry(ring.Get(), Br(C(m_Theme.Ring)), 1.0f, m_DotStroke.Get());
            }
        }

        std::vector<D2D1_RECT_F> taken = m_AirportLabelRects;
        PlaceMapLabels(taken);

        m_Ctx->EndDraw();
        m_Ctx->SetTarget(nullptr);
    }

    void Scene::PlaceMapLabels(std::vector<D2D1_RECT_F>& taken)
    {
        size_t first = taken.size();
        struct Keep
        { // copies every label placed below into mapLabelRects_
            std::vector<D2D1_RECT_F>& T;
            size_t From;
            std::vector<D2D1_RECT_F>& Out;
            ~Keep()
            {
                Out.assign(T.begin() + (std::ptrdiff_t)From, T.end());
            }
        } keep{taken, first + 3, m_MapLabelRects};
        taken.push_back(m_LegendRect);
        taken.push_back({m_MapRect.right - 460, m_MapRect.bottom - 64, m_MapRect.right, m_MapRect.bottom});
        // Keep the notification corner clear.
        taken.push_back({m_MapRect.left, m_MapRect.top, m_MapRect.left + m_Style.Toast.Width + 30, m_MapRect.top + 80});
        D2D1_RECT_F area = Deflate(m_MapRect, 14, 14, 14, 14);

        struct Fixed
        {
            const wchar_t* Text;
            double Lat, Lon;
            int Font;
            float Spacing;
            uint32_t Color;
        };
        const Fixed fixed[] = {
            {L"O N T A R I O", 47.75, -83.25, FMapRegion, 2.f, m_Theme.RegionLabel},
            {L"Q U É B E C", 48.55, -77.25, FMapRegion, 2.f, m_Theme.RegionLabel},

            {L"James Bay", 51.75, -80.55, FMapWater, 1.f, m_Theme.WaterLabel},
            {L"Lake Huron", 44.85, -82.25, FMapWater, 1.f, m_Theme.WaterLabel},
            {L"Georgian Bay", 45.3, -80.95, FMapWater, 1.f, m_Theme.WaterLabel},
            {L"Lake Ontario", 43.62, -77.7, FMapWater, 1.f, m_Theme.WaterLabel},
            {L"Lake Abitibi", 48.62, -79.9, FMapWater, 0.5f, m_Theme.WaterLabel},
            {L"Lake Nipissing", 46.2, -79.85, FMapWater, 0.5f, m_Theme.WaterLabel},
            {L"Lake Simcoe", 44.38, -79.35, FMapWater, 0.5f, m_Theme.WaterLabel},
            {L"Lake Timiskaming", 47.35, -79.4, FMapWater, 0.5f, m_Theme.WaterLabel},
        };
        for (const auto& f : fixed)
        {
            D2D1_POINT_2F p = P(f.Lat, f.Lon);
            float w = TextWidth(f.Font, f.Text, f.Spacing);
            D2D1_RECT_F rc{p.x - w / 2, p.y - 13, p.x + w / 2, p.y + 5};
            if (!Inside(area, rc))
                continue;
            bool hit = false;
            for (const auto& t : taken)
                if (Overlaps(rc, t, 4))
                    hit = true;
            if (hit)
                continue;
            Text(f.Font, f.Text, p.x, p.y, C(f.Color), Align::Center, 0, f.Spacing);
            taken.push_back(rc);
        }

        const Core::Map::MapLayer* places = m_Map ? m_Map->Layer(Core::Map::MapLayerId::Places) : nullptr;
        if (!places)
            return;
        std::vector<const Core::Map::MapFeature*> list;
        for (const auto& f : places->Features)
        {
            if (f.Klass > 9 || f.Parts.empty() || f.Parts[0].empty())
                continue;
            bool wanted = m_Settings->MapPlaces.empty();
            for (const auto& name : m_Settings->MapPlaces)
                if (_wcsicmp(name.c_str(), f.Name.c_str()) == 0)
                    wanted = true;
            if (wanted)
                list.push_back(&f);
        }
        std::sort(list.begin(), list.end(), [](const Core::Map::MapFeature* a, const Core::Map::MapFeature* b)
                  { return a->Klass != b->Klass ? a->Klass < b->Klass : a->Value > b->Value; });
        int placed = 0;
        for (const Core::Map::MapFeature* f : list)
        {
            if (placed >= 30)
                break;
            Geo::LL ll{f->Parts[0][0].Lat, f->Parts[0][0].Lon};
            bool nearAirport = false;
            for (const auto& ap : m_Settings->Airports)
                if (ap.ShowOnMap && Geo::DistNm(ll, ap.Ll()) < 14)
                    nearAirport = true;
            if (nearAirport)
                continue;
            D2D1_POINT_2F p = P(ll);
            float w = TextWidth(FMapPlace, f->Name);
            D2D1_RECT_F dot{p.x - 4, p.y - 4, p.x + 4, p.y + 4};
            D2D1_RECT_F right{p.x + 6, p.y - 9, p.x + 8 + w, p.y + 7};
            D2D1_RECT_F left{p.x - 8 - w, p.y - 9, p.x - 6, p.y + 7};
            const D2D1_RECT_F* choice = nullptr;
            for (const D2D1_RECT_F* rc : {&right, &left})
            {
                if (!Inside(area, *rc))
                    continue;
                bool hit = false;
                for (const auto& t : taken)
                    if (Overlaps(*rc, t, 3) || Overlaps(dot, t, 1))
                        hit = true;
                if (!hit)
                {
                    choice = rc;
                    break;
                }
            }
            if (!choice)
                continue;
            m_Ctx->FillEllipse(D2D1::Ellipse(p, 2.4f, 2.4f), Br(C(m_Theme.PlaceDot)));
            Text(FMapPlace, f->Name, choice == &right ? p.x + 7 : p.x - 7, p.y + 4.5f, C(m_Theme.PlaceLabel),
                 choice == &right ? Align::Left : Align::Right);
            taken.push_back(*choice);
            taken.push_back(dot);
            ++placed;
        }
    }

    // ====================================================================== frame

    HRESULT Scene::Render(const FrameInput& in)
    {
        m_Ctx = m_Renderer->Context();
        if (!m_DeviceReady && !CreateDeviceResources())
            return E_FAIL;
        ++m_Frame;
        float pxW = (float)m_Renderer->Width(), pxH = (float)m_Renderer->Height();
        if (pxW < 1 || pxH < 1)
            return S_OK;
        float dpi = 96.f * pxH / 1080.f;
        if (dpi != m_Dpi)
        {
            m_Dpi = dpi;
            m_LayoutW = 0; // force relayout
        }
        m_Height = 1080.f;
        m_Width = 1080.f * pxW / pxH;
        Layout(m_Width, m_Height);
        if (!m_Basemap)
            BuildBasemap(m_Dpi);
        if (m_RealizedDpi != m_Dpi)
        {
            // Tessellate the aircraft icon once on the GPU instead of every frame.
            m_PlaneFill.Reset();
            m_PlaneOutline.Reset();
            if (m_Ctx1 || SUCCEEDED(m_Ctx->QueryInterface(IID_PPV_ARGS(&m_Ctx1))))
            {
                float tol = D2D1::ComputeFlatteningTolerance(Matrix3x2F::Identity(), m_Dpi, m_Dpi, 1.5f);
                m_Ctx1->CreateFilledGeometryRealization(m_Plane.Get(), tol, &m_PlaneFill);
                m_Ctx1->CreateStrokedGeometryRealization(m_Plane.Get(), tol, 3.2f, m_RoundStroke.Get(), &m_PlaneOutline);
            }
            m_IconMesh.clear();
            m_RealizedDpi = m_Dpi;
        }
        float dt = (float)std::clamp(in.Now - m_LastFrameTime, 0.0, 0.1);
        bool wantNight = in.Vm && in.Vm->Night;
        Lang::Language wantLang = WantLang(in.Now);
        if (!m_ModeInit)
        {
            m_ModeInit = true; // the first frame starts in the right mode, no fade
            m_Night = wantNight;
            m_Lang = wantLang;
        }
        Lang::Scope langScope(m_Lang);
        FrameInput fin = in;
        if (m_Lang == Lang::Language::Fr && in.VmFr)
            fin.Vm = in.VmFr;

        m_Renderer->BeginDraw(m_Dpi);
        m_Ctx->Clear(C(m_Theme.Background));
        float sx = 0, sy = 0;
        if (m_Settings->PixelShift)
        {
            static const int s_Offs[8][2] = {{0, 0}, {1, 0}, {2, 1}, {1, 2}, {0, 2}, {-1, 1}, {-1, 0}, {0, -1}};
            int i = (int)std::fmod(std::floor(in.Now / 150.0), 8.0);
            if (i < 0)
                i += 8;
            sx = s_Offs[i][0] * 96.f / m_Dpi;
            sy = s_Offs[i][1] * 96.f / m_Dpi;
        }
        m_Ctx->SetTransform(Matrix3x2F::Translation(sx, sy));

        if (m_Night)
        {
            DrawNight(fin);
        }
        else
        {
            DrawMapDynamic(fin, dt);
            DrawLegendAndStatus(fin);
            DrawRoadsPanel(fin, dt);
            DrawToasts(in.Now, dt);
            DrawBoard(fin, dt);
            DrawTicker(fin, dt);
            DrawHeader(fin);
        }
        m_LangSwitched = false;
        if (m_FadeAlpha > 0.f && m_Snap)
        {
            m_Ctx->SetTransform(Matrix3x2F::Identity());
            m_Ctx->DrawBitmap(m_Snap.Get(), D2D1::RectF(0, 0, m_Width, m_Height), m_FadeAlpha, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
        }
        m_FadeAlpha = Ease(m_FadeAlpha, 0.f, m_Style.Motion.ScreenFade, dt);
        if (m_FadeAlpha < 0.004f)
            m_FadeAlpha = 0;

        HRESULT hr = m_Renderer->EndDraw();
        m_LastFrameTime = in.Now;

        // Mode and language changes take effect on the next frame, fading out from this one.
        if (SUCCEEDED(hr) && (wantNight != m_Night || wantLang != m_Lang))
        {
            m_FadeAlpha = TakeSnapshot() ? 1.f : 0.f;
            m_LangSwitched = wantLang != m_Lang;
            m_Lang = wantLang;
            if (m_Night)
            {
                // Waking up: everything appears in place under the fade instead of animating in.
                m_Rows.clear();
                m_Planes.clear();
                m_Overhead.clear();
                m_Toasts.clear();
                m_BoardPrimed = m_MapPrimed = m_OverheadPrimed = m_TracksPrimed = false;
                m_Inbound.Init = false;
            }
            m_Night = wantNight;
        }

        if (m_Frame % 600 == 0)
        {
            for (auto it = m_TextCache.begin(); it != m_TextCache.end();)
            {
                if (m_Frame - it->second.Frame > 600)
                    it = m_TextCache.erase(it);
                else
                    ++it;
            }
        }
        return hr;
    }

    // "alternate" swaps every languageSeconds, on the clock, so the switch is predictable.
    Lang::Language Scene::WantLang(double now) const
    {
        if (m_Settings->Language == "fr")
            return Lang::Language::Fr;
        if (m_Settings->Language == "en")
            return Lang::Language::En;
        long long slot = (long long)std::floor(now / std::max(5.0, m_Settings->LanguageSeconds));
        return (slot & 1) ? Lang::Language::Fr : Lang::Language::En;
    }

    bool Scene::TakeSnapshot()
    {
        ID2D1Bitmap1* target = m_Renderer->Target();
        if (!target)
            return false;
        D2D1_SIZE_U size = target->GetPixelSize();
        if (m_Snap && (m_Snap->GetPixelSize().width != size.width || m_Snap->GetPixelSize().height != size.height))
            m_Snap.Reset();
        if (!m_Snap)
        {
            D2D1_PIXEL_FORMAT pf = target->GetPixelFormat();
            if (FAILED(m_Ctx->CreateBitmap(size, nullptr, 0, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, pf, m_Dpi, m_Dpi),
                                           &m_Snap)))
            {
                pf.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
                if (FAILED(m_Ctx->CreateBitmap(size, nullptr, 0,
                                               D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, pf, m_Dpi, m_Dpi), &m_Snap)))
                    return false;
            }
        }
        HRESULT hr = m_Snap->CopyFromBitmap(nullptr, target, nullptr);
        if (FAILED(hr))
        {
            static bool s_Logged = false;
            if (!s_Logged)
                Log(L"screen cross-fade unavailable (0x%08X) - switching without a fade", (unsigned)hr);
            s_Logged = true;
        }
        return SUCCEEDED(hr);
    }

    // ====================================================================== icons

    void Scene::DrawIcon(UI::Icons::Icon i, D2D1_POINT_2F c, float size, D2D1_COLOR_F col, float angleDeg)
    {
        ID2D1PathGeometry* g = m_Icons.Stroke(i);
        if (!g || col.a <= 0.003f)
            return;
        D2D1_MATRIX_3X2_F old;
        m_Ctx->GetTransform(&old);
        float k = size / 24.f;
        if (m_Ctx1)
        {
            uint32_t key = ((uint32_t)i << 16) | (uint32_t)std::lround(size * 8.f);
            IconMesh& m = m_IconMesh[key];
            if (!m.Stroke)
            {
                auto f = m_Renderer->Factory();
                D2D1_MATRIX_3X2_F place = Matrix3x2F::Translation(-12, -12) * Matrix3x2F::Scale(k, k);
                float tol = D2D1::ComputeFlatteningTolerance(Matrix3x2F::Identity(), m_Dpi, m_Dpi, 1.f);
                ComPtr<ID2D1TransformedGeometry> tg;
                if (SUCCEEDED(f->CreateTransformedGeometry(g, place, &tg)))
                    m_Ctx1->CreateStrokedGeometryRealization(tg.Get(), tol, 2.f * k, m_RoundStroke.Get(), &m.Stroke);
                if (ID2D1PathGeometry* fg = m_Icons.Fill(i))
                {
                    ComPtr<ID2D1TransformedGeometry> tf;
                    if (SUCCEEDED(f->CreateTransformedGeometry(fg, place, &tf)))
                        m_Ctx1->CreateFilledGeometryRealization(tf.Get(), tol, &m.Fill);
                }
            }
            if (m.Stroke)
            {
                m_Ctx->SetTransform(Matrix3x2F::Rotation(angleDeg) * Matrix3x2F::Translation(c.x, c.y) *
                                    *Matrix3x2F::ReinterpretBaseType(&old));
                if (m.Fill)
                    m_Ctx1->DrawGeometryRealization(m.Fill.Get(), Br(col));
                m_Ctx1->DrawGeometryRealization(m.Stroke.Get(), Br(col));
                m_Ctx->SetTransform(old);
                return;
            }
        }
        m_Ctx->SetTransform(Matrix3x2F::Translation(-12, -12) * Matrix3x2F::Rotation(angleDeg) * Matrix3x2F::Scale(k, k) *
                            Matrix3x2F::Translation(c.x, c.y) * *Matrix3x2F::ReinterpretBaseType(&old));
        if (ID2D1PathGeometry* f = m_Icons.Fill(i))
            m_Ctx->FillGeometry(f, Br(col));
        m_Ctx->DrawGeometry(g, Br(col), 2.f, m_RoundStroke.Get());
        m_Ctx->SetTransform(old);
    }

    // Notifications: the board's own aircraft shape for flight events, line icons for the rest.
    void Scene::DrawEventIcon(Core::Flights::EventKind k, D2D1_POINT_2F c, float size, D2D1_COLOR_F col, float alpha)
    {
        float s = size / 28.f;
        switch (k)
        {
            case Core::Flights::EventKind::Departed:
                DrawPlane(c, 45.f, s, col, false, false, alpha);
                break; // climbing away
            case Core::Flights::EventKind::Approach:
            case Core::Flights::EventKind::Landed:
                DrawPlane(c, 135.f, s, col, false, false, alpha);
                break; // descending
            case Core::Flights::EventKind::PickedUp:
                DrawPlane(c, 90.f, s, col, false, false, alpha);
                break;
            case Core::Flights::EventKind::Cancelled:
                DrawIcon(UI::Icons::Icon::Cross, c, size, Alpha(col, alpha));
                break;
            case Core::Flights::EventKind::Delayed:
                DrawIcon(UI::Icons::Icon::Clock, c, size, Alpha(col, alpha));
                break;
            case Core::Flights::EventKind::OnTime:
                DrawIcon(UI::Icons::Icon::Check, c, size, Alpha(col, alpha));
                break;
            case Core::Flights::EventKind::Weather:
                DrawIcon(UI::Icons::Icon::Warning, c, size, Alpha(col, alpha));
                break;
            default:
                DrawPlane(c, 90.f, s, col, false, false, alpha);
                break;
        }
    }

    bool Scene::IsDay(const Core::Weather::Metar& m, double now) const
    {
        const Core::Config::Airport* ap = m_Settings->FindAirport(m.Station);
        if (!ap || !ap->HasCoords)
            ap = m_Settings->Home();
        return !ap || Geo::SunElevationDeg(ap->Ll(), now) > -0.83;
    }

    // "[icon] −3°  Light snow  ·  [arrow] 22–37 km/h". Wind is in km/h for the lounge (knots stay
    // on the aircraft labels); the arrow points the way the wind blows.
    float Scene::DrawWeatherInline(const Core::Weather::Metar& m, float x, float baseline, float iconSize, int font, D2D1_COLOR_F text,
                                   D2D1_COLOR_F soft, bool withCondition, float maxW)
    {
        float x0 = x;
        DrawIcon(UI::Icons::WeatherIcon(m.Wx, m.Cover, IsDay(m, m_LastFrameTime)), {x + iconSize / 2, baseline - iconSize * 0.36f},
                 iconSize, text);
        x += iconSize + 10;
        std::wstring temp = L"—";
        if (m.TempC > -200)
        {
            int t = (int)std::lround(m.TempC);
            temp = (t < 0 ? std::wstring(L"−") : std::wstring()) + std::to_wstring(std::abs(t)) + L"°";
        }
        x += Text(font, temp, x, baseline, text).width;
        if (withCondition && !Cond(m).empty())
        {
            std::wstring cond = Lang::Fr() ? Lang::SentenceCase(Cond(m)) : Core::Flights::TitleCase(Cond(m));
            x += 12;
            x += Text(font, cond, x, baseline, soft, Align::Left, std::max(40.f, maxW - (x - x0) - 120)).width;
        }
        if (m.WindKt >= 0)
        {
            x += withCondition ? 0.f : 12.f;
            if (withCondition)
                x += 12 + Text(font, L"·", x + 12, baseline, soft).width + 12;
            if (m.WindKt == 0)
            {
                x += Text(font, Lang::T(L"calm", L"calme"), x, baseline, soft).width;
            }
            else
            {
                int kmh = (int)std::lround(m.WindKt * 1.852), gust = m.GustKt > 0 ? (int)std::lround(m.GustKt * 1.852) : 0;
                float a = iconSize * 0.5f;
                if (m.WindDir >= 0)
                {
                    DrawIcon(UI::Icons::Icon::WindArrow, {x + a / 2, baseline - a * 0.62f}, a, soft, (float)m.WindDir + 180.f);
                    x += a + 6;
                }
                std::wstring w = std::to_wstring(kmh) + (gust > kmh ? L"–" + std::to_wstring(gust) : L"") + L" km/h";
                x += Text(font, w, x, baseline, soft).width;
            }
        }
        return x - x0;
    }

    std::wstring Scene::AuroraText(const Core::Extras::AuroraOutlook& o) const
    {
        static const wchar_t* s_NowEn[] = {L"", L"Possible now, low in the north", L"Good chance right now", L"Likely overhead right now"};
        static const wchar_t* s_NowFr[] = {L"", L"Possibles maintenant, bas au nord", L"Bonnes chances en ce moment",
                                           L"Probables au-dessus de nous"};
        static const wchar_t* s_TonightEn[] = {L"", L"Possible tonight, low in the north", L"Good chance tonight",
                                               L"Likely overhead tonight"};
        static const wchar_t* s_TonightFr[] = {L"", L"Possibles ce soir, bas au nord", L"Bonnes chances ce soir",
                                               L"Probables au-dessus de nous ce soir"};
        int l = std::clamp(o.Level, 0, 3);
        std::wstring s = o.Now ? Lang::T(s_NowEn[l], s_NowFr[l]) : Lang::T(s_TonightEn[l], s_TonightFr[l]);
        s += L"  ·  Kp " + std::to_wstring((int)std::lround(o.Kp));
        if (o.ShowBest)
            s += Lang::T(L"  ·  best around ", L"  ·  surtout vers ") + FormatHHMM(o.Best);
        return s;
    }

    // ====================================================================== roads

    D2D1_COLOR_F Scene::RoadColor(int level) const
    {
        switch (level)
        {
            case 0:
            case 1:
                return C(m_Theme.Good);
            case 2:
                return C(m_Theme.Warn);
            case 3:
            case 4:
                return C(m_Theme.Bad);
            default:
                return C(m_Theme.TextDisabled);
        }
    }

    // ROADS HOME ─────────────────────────────────────────── ONTARIO 511 · 11:42
    // ┌──────────────┐  ✔ Cochrane – Timmins     Partly snow covered · Carnegie Twp to Driftwood
    // │  camera      │  ┃ Timmins – Sudbury       Bare and wet          <- highlight follows the camera
    // └──────────────┘    ...
    void Scene::DrawRoadsPanel(const FrameInput& in, float dt)
    {
        D2D1_RECT_F p = m_RoadsRect;
        if (p.bottom - p.top < 40)
            return;
        m_Ctx->FillRectangle({p.left - 4, p.top, p.right, p.bottom}, Br(C(m_Theme.Panel)));
        HLine(p.left - 4, p.right, p.top, C(m_Theme.Border));
        float x0 = p.left + 20, x1 = p.right - 20;
        const Core::Roads::RoadSnapshot* rd = in.Roads;
        std::wstring right = L"ONTARIO 511";
        if (rd && rd->Updated > 0)
            right += L"  ·  " + FormatHHMM(rd->Updated);
        SectionBreak(Lang::T(L"ROADS HOME", L"ROUTES DU RETOUR"), x0 + 4, x1 - 4, p.top + 30, right);
        if (!rd || rd->Routes.empty())
        {
            std::wstring msg = rd && !rd->Error.empty()
                                   ? Lang::T(L"Road conditions aren't available right now (", L"Conditions routières indisponibles pour l'instant (") +
                                         rd->Error + L")"
                                   : std::wstring(Lang::T(L"Getting road conditions and cameras from Ontario 511…",
                                                          L"Chargement des conditions routières et des caméras d'Ontario 511…"));
            Text(FOverText, msg, x0 + 4, p.top + 84, C(m_Theme.TextDisabled), Align::Left, x1 - x0);
            return;
        }
        const UI::Style::MotionStyle& ms = m_Style.Motion;
        float top = p.top + 44, bottom = p.bottom - 12;
        size_t n = rd->Routes.size();
        // Same grid as the screen above: the camera and the first two stretches under the map, the
        // other three under the board, lined up with its content.
        const float gap = 10;
        float rx0 = m_BoardRect.left + 24, rx1 = m_BoardRect.right - 24;
        size_t rightCount = n > 2 ? n - 2 : n;
        float colW = (rx1 - rx0 - gap * (rightCount - 1)) / rightCount;
        std::vector<float> colX(n);
        size_t leftCount = n - rightCount;
        for (size_t i = 0; i < n; ++i)
            colX[i] = i < leftCount ? m_MapRect.right - 16 - (leftCount - i) * colW - (leftCount - i - 1) * gap
                                    : rx0 + (i - leftCount) * (colW + gap);
        float camRight = leftCount ? colX[0] - 18 : m_MapRect.right - 16;
        D2D1_RECT_F cam{Snap(x0), Snap(top), Snap(camRight), Snap(bottom)};
        int active = -1;
        if (m_Settings->RoadCameras)
            active = DrawFeatureCamera(*rd, cam, in.Now, dt);
        // the line between map and board carries on through the band
        float seam = Snap(m_MapRect.right);
        m_Ctx->FillRectangle({seam, p.top + 40, seam + 96.f / m_Dpi, p.bottom}, Br(C(m_Theme.Border)));

        // when it gets dark along each stretch (civil dusk at the middle of the stretch)
        int dayKey = LocalDateOf(in.Now).Key();
        if (m_Dark.Day != dayKey || m_Dark.Dusk.size() != m_Settings->RoadRoutes.size())
        {
            m_Dark.Day = dayKey;
            m_Dark.Dusk.assign(m_Settings->RoadRoutes.size(), 0);
            m_Dark.Dawn.assign(m_Settings->RoadRoutes.size(), 0);
            double noon = LocalEpoch(LocalDateOf(in.Now), 12 * 60);
            for (size_t i = 0; i < m_Settings->RoadRoutes.size(); ++i)
            {
                const auto& b = m_Settings->RoadRoutes[i].Box;
                Geo::LL mid{(b[0] + b[2]) / 2, (b[1] + b[3]) / 2};
                for (double t = noon; t < noon + 14 * 3600; t += 60)
                    if (Geo::SunElevationDeg(mid, t) < -6)
                    {
                        m_Dark.Dusk[i] = t;
                        break;
                    }
                for (double t = m_Dark.Dusk[i] + 3600; m_Dark.Dusk[i] > 0 && t < m_Dark.Dusk[i] + 20 * 3600; t += 60)
                    if (Geo::SunElevationDeg(mid, t) > -6)
                    {
                        m_Dark.Dawn[i] = t;
                        break;
                    }
            }
        }

        // the highlight glides sideways to the stretch on camera
        if (active >= 0 && active < (int)n)
        {
            float tx = colX[active];
            m_RoadHlY = m_RoadHlInit ? Ease(m_RoadHlY, tx, ms.HighlightGlide, dt) : tx;
            m_RoadHlInit = true;
        }
        m_RoadHlA = Ease(m_RoadHlA, active >= 0 ? 1.f : 0.f, ms.RowFade, dt);
        int li = Lang::Fr() ? 1 : 0;
        const UI::Style::BoardStyle& bs = m_Style.Board;
        auto twoLines = [&](int font, const std::wstring& t, float maxW)
        {
            std::wstring a = t, b;
            if (TextWidth(font, t, 0.5f) > maxW)
            {
                size_t cut = std::wstring::npos;
                for (size_t k = t.size(); k-- > 1;)
                    if (t[k] == L' ' && TextWidth(font, t.substr(0, k), 0.5f) <= maxW)
                    {
                        cut = k;
                        break;
                    }
                if (cut != std::wstring::npos)
                {
                    a = t.substr(0, cut);
                    b = t.substr(cut + 1);
                }
            }
            return std::make_pair(a, b);
        };
        auto hasIncident = [&](const Core::Roads::RoadStatus& r)
        { return !r.Incident[li].empty() && r.Level < 4; };
        auto levelColor = [&](const Core::Roads::RoadStatus& r)
        { return hasIncident(r) ? C(m_Theme.Warn) : RoadColor(r.Level); };

        for (size_t i = 0; i < n; ++i)
            Card({Snap(colX[i]), Snap(top), Snap(colX[i] + colW), Snap(bottom)}, C(m_Theme.PanelLight), levelColor(rd->Routes[i]), 1.f,
                 false);
        if (m_RoadHlA > 0.01f)
        {
            D2D1_RECT_F hr{Snap(m_RoadHlY), Snap(top), Snap(m_RoadHlY + colW), Snap(bottom)};
            float r = bs.Corner, k1 = 96.f / m_Dpi;
            m_Ctx->FillRoundedRectangle(D2D1::RoundedRect(hr, r, r), Br(C(0xFFFFFF, bs.HighlightFill * m_RoadHlA)));
            m_Ctx->DrawRoundedRectangle(D2D1::RoundedRect(Deflate(hr, k1 / 2, k1 / 2, k1 / 2, k1 / 2), r, r),
                                        Br(C(0xFFFFFF, bs.HighlightBorder * m_RoadHlA)), k1);
        }
        for (size_t i = 0; i < n; ++i)
        {
            const Core::Roads::RoadStatus& r = rd->Routes[i];
            float tx = colX[i] + 16, tr = colX[i] + colW - 14, tw = tr - tx;
            D2D1_COLOR_F col = levelColor(r);
            bool incident = hasIncident(r);

            // highway shields + on camera
            float sx = tx;
            std::wstring hw = r.Highways;
            size_t pos = 0;
            while (pos <= hw.size())
            {
                size_t dot = hw.find(L" · ", pos);
                std::wstring num = hw.substr(pos, dot == std::wstring::npos ? std::wstring::npos : dot - pos);
                float w = TextWidth(FBadge, num, 0.5f) + 12;
                D2D1_RECT_F chip{Snap(sx), top + 13, Snap(sx + w), top + 32};
                m_Ctx->FillRoundedRectangle(D2D1::RoundedRect(chip, 4, 4), Br(C(m_Theme.Text, 0.92f)));
                Text(FBadge, num, (chip.left + chip.right) / 2, chip.bottom - 5, C(m_Theme.Header), Align::Center, 0, 0.5f);
                sx += w + 6;
                if (dot == std::wstring::npos)
                    break;
                pos = dot + 3;
            }
            if ((int)i == active && m_RoadHlA > 0.01f)
            {
                std::wstring on = Lang::T(L"ON CAMERA", L"EN IMAGES");
                float ow = Text(FBadge, on, tr, top + 27, C(m_Theme.Accent, m_RoadHlA), Align::Right, 0, 1.5f).width;
                DrawIcon(UI::Icons::Icon::Camera, {tr - ow - 13, top + 22}, 15, C(m_Theme.Accent, m_RoadHlA));
            }
            Text(FOverTitle, r.Name, tx, top + 58, C(m_Theme.Text), Align::Left, tw);

            // Condition strip: the drive from the north town (left) to the south town (right), in
            // 511's own sections. All bare: one quiet line. Otherwise the sections in colour, with
            // the worst stretch pointed at and named underneath.
            float sy = top + 70, sh = 6;
            double total = 0;
            int worst = -1;
            for (const auto& sec : r.Sections)
            {
                total += sec.Km;
                worst = std::max(worst, sec.Level);
            }
            bool stripLabelled = false;
            D2D1_RECT_F labelRc{0, 0, 0, 0};
            if (total <= 0 || worst <= 1)
            {
                float k1 = 96.f / m_Dpi, ly = Snap(sy + sh / 2);
                m_Ctx->FillRectangle({tx, ly - k1, tr, ly + k1}, Br(worst >= 0 ? C(m_Theme.Good, 0.5f) : C(m_Theme.Border)));
            }
            else
            {
                float x = tx, avail = tw - 2.f * (float)(r.Sections.size() - 1);
                float runX0 = 0, runX1 = 0, best = -1;
                const Core::Roads::RoadStatus::Section* named = nullptr; // longest section in the first worst run
                bool inRun = false, runDone = false;
                for (const auto& sec : r.Sections)
                {
                    float w = std::max(2.f, avail * (float)(sec.Km / total));
                    bool bad = sec.Level == worst;
                    D2D1_COLOR_F sc = sec.Level < 0 ? C(m_Theme.TextDisabled, 0.35f) : RoadColor(sec.Level);
                    if (!bad)
                        sc = Alpha(sc, 0.55f); // the problem stands out, the rest steps back
                    m_Ctx->FillRoundedRectangle(D2D1::RoundedRect({x, bad ? sy - 1 : sy, x + w, bad ? sy + sh + 1 : sy + sh}, 3, 3), Br(sc));
                    if (bad && !runDone)
                    {
                        if (!inRun)
                            runX0 = x;
                        inRun = true;
                        runX1 = x + w;
                        if ((float)sec.Km > best)
                        {
                            best = (float)sec.Km;
                            named = &sec;
                        }
                    }
                    else if (inRun)
                    {
                        runDone = true;
                    }
                    x += w + 2;
                }
                if (named)
                {
                    std::wstring place = named->Where[li];
                    for (const wchar_t* pre : {L"From ", L"De ", L"Du "})
                        if (place.rfind(pre, 0) == 0)
                            place = place.substr(wcslen(pre));
                    size_t to = place.find(li ? L" à " : L" to ");
                    if (to != std::wstring::npos)
                        place = place.substr(0, to) + L" – " + place.substr(to + (li ? 3 : 4));
                    float mid = (runX0 + runX1) / 2;
                    // pointer under the stretch
                    ComPtr<ID2D1PathGeometry> tri;
                    if (SUCCEEDED(m_Renderer->Factory()->CreatePathGeometry(&tri)))
                    {
                        ComPtr<ID2D1GeometrySink> sk;
                        tri->Open(&sk);
                        sk->BeginFigure({mid, sy + sh + 3}, D2D1_FIGURE_BEGIN_FILLED);
                        const D2D1_POINT_2F pts[] = {{mid + 4.5f, sy + sh + 8}, {mid - 4.5f, sy + sh + 8}};
                        sk->AddLines(pts, 2);
                        sk->EndFigure(D2D1_FIGURE_END_CLOSED);
                        sk->Close();
                        m_Ctx->FillGeometry(tri.Get(), Br(RoadColor(worst)));
                    }
                    float lw = std::min(TextWidth(FFoot, place, 0.5f), tw);
                    float lx = std::clamp(mid - lw / 2, tx, tr - lw);
                    Text(FFoot, place, lx, sy + 29, RoadColor(worst), Align::Left, tw, 0.5f);
                    labelRc = {lx - 6, sy + 14, lx + lw + 6, sy + 32};
                    stripLabelled = true;
                }
            }
            // the two towns at the ends, unless the problem label needs the room
            size_t dash = r.Name.find(L" – ");
            if (dash != std::wstring::npos)
            {
                std::wstring a = Lang::Upper(r.Name.substr(0, dash)), b = Lang::Upper(r.Name.substr(dash + 3));
                float aw = TextWidth(FColhead, a, 1.f), bw = TextWidth(FColhead, b, 1.f);
                D2D1_RECT_F ar{tx, sy + 14, tx + aw, sy + 32}, br{tr - bw, sy + 14, tr, sy + 32};
                if (!stripLabelled || !Overlaps(ar, labelRc))
                    Text(FColhead, a, tx, sy + 27, C(m_Theme.TextDisabled), Align::Left, tw / 2, 1.f);
                if (!stripLabelled || !Overlaps(br, labelRc))
                    Text(FColhead, b, tr, sy + 27, C(m_Theme.TextDisabled), Align::Right, 0, 1.f);
            }

            // headline: a collision first, otherwise the worst surface report
            std::wstring head, note1, note2;
            if (incident)
            {
                const std::wstring& inc = r.Incident[li];
                size_t on = inc.find(li ? L" sur " : L" on ");
                head = on != std::wstring::npos && on < 28 ? inc.substr(0, on) : std::wstring(Lang::T(L"Incident", L"Incident"));
                if (!head.empty())
                    CharUpperBuffW(&head[0], 1); // 511's French text starts in lower case
                size_t at = inc.rfind(li ? L" à " : L" at ");
                note1 = at != std::wstring::npos ? inc.substr(at + (li ? 3 : 4)) : inc;
                note2 = Lang::T(L"Road: ", L"Chaussée : ") + Lang::Lower(r.Cond[li]);
            }
            else
            {
                head = r.Level < 0 ? std::wstring(Lang::T(L"No report", L"Aucun rapport")) : r.Cond[li];
                if (r.Level >= 2 && !r.Where[li].empty() && !stripLabelled)
                {
                    note1 = r.Where[li];
                    for (const wchar_t* pre : {L"From ", L"De ", L"Du "})
                        if (note1.rfind(pre, 0) == 0)
                            note1 = note1.substr(wcslen(pre));
                }
                if (r.Drifting)
                    note2 = Lang::T(L"Drifting snow", L"Poudrerie");
                else if (r.PoorVisibility)
                    note2 = Lang::T(L"Low visibility", L"Visibilité réduite");
            }
            std::wstring low = Lang::Lower(r.Cond[0]);
            UI::Icons::Icon ic = r.Level == 4                              ? UI::Icons::Icon::Cross
                                 : incident                                ? UI::Icons::Icon::Warning
                                 : r.Level < 0                             ? UI::Icons::Icon::Clock
                                 : low.find(L"ice") != std::wstring::npos  ? UI::Icons::Icon::Ice
                                 : low.find(L"snow") != std::wstring::npos ? UI::Icons::Icon::Snow
                                 : r.Level == 1                            ? UI::Icons::Icon::Drizzle
                                                                           : UI::Icons::Icon::Check;
            float cy = top + 126;
            DrawIcon(ic, {tx + 10, cy - 7}, 20, col);
            int cf = TextWidth(FHeroText, head) <= tw - 28 ? FHeroText : FOverText;
            Text(cf, head, tx + 28, cy, r.Level >= 2 || incident ? col : C(m_Theme.Text), Align::Left, tw - 28);
            D2D1_COLOR_F nc = incident ? C(m_Theme.Warn) : C(m_Theme.TextSoft);
            if (note2.empty())
            {
                auto [l1, l2] = twoLines(FFoot, note1, tw);
                note1 = l1;
                note2 = l2;
            }
            if (!note1.empty())
                Text(FFoot, note1, tx, cy + 23, nc, Align::Left, tw, 0.5f);
            if (!note2.empty())
                Text(FFoot, note2, tx, cy + 41, incident ? C(m_Theme.TextSoft) : nc, Align::Left, tw, 0.5f);

            // bottom line: how far, and when it gets dark on that road
            float by = bottom - 13;
            if (r.Km > 5)
            {
                int km = (int)std::lround(r.Km / 10.0) * 10;
                Text(FFoot, L"≈ " + std::to_wstring(km) + L" km", tx, by, C(m_Theme.TextDisabled), Align::Left, 0, 0.5f);
            }
            if (i < m_Dark.Dusk.size() && m_Dark.Dusk[i] > 0)
            {
                bool isDark = in.Now >= m_Dark.Dusk[i] && (m_Dark.Dawn[i] <= 0 || in.Now < m_Dark.Dawn[i]);
                std::wstring d = isDark && m_Dark.Dawn[i] > 0 ? Lang::T(L"Dark until ", L"Nuit jusqu'à ") + FormatHHMM(m_Dark.Dawn[i])
                                                              : Lang::T(L"Dark at ", L"Nuit à ") + FormatHHMM(m_Dark.Dusk[i]);
                float dw = Text(FFoot, d, tr, by, C(m_Theme.TextDisabled), Align::Right, 0, 0.5f).width;
                DrawIcon(UI::Icons::Icon::Moon, {tr - dw - 11, by - 5}, 13, C(m_Theme.TextDisabled));
            }
        }
        if (m_Frame % 300 == 0)
            for (auto it = m_CamBitmaps.begin(); it != m_CamBitmaps.end();)
                if (m_Frame - it->second.Used > 600)
                    it = m_CamBitmaps.erase(it);
                else
                    ++it;
    }

    // One camera at a time, stretch by stretch (10 s each, cross-fading), CP24 traffic-cam style.
    // Returns the stretch on camera so the list can highlight it.
    int Scene::DrawFeatureCamera(const Core::Roads::RoadSnapshot& rd, D2D1_RECT_F img, double now, float dt)
    {
        std::vector<const Core::Roads::RoadCamera*> cams;
        for (const auto& c : rd.Cameras)
            cams.push_back(&c);
        std::stable_sort(cams.begin(), cams.end(), [](auto* a, auto* b)
                         { return a->Route < b->Route; });
        m_Ctx->FillRectangle(img, Br(C(m_Theme.Background)));
        if (cams.empty())
        {
            float cx = (img.left + img.right) / 2, cy = (img.top + img.bottom) / 2;
            DrawIcon(UI::Icons::Icon::Clock, {cx, cy - 10}, 22, C(m_Theme.TextDisabled));
            Text(FFoot, Lang::T(L"Highway cameras loading…", L"Caméras routières en chargement…"), cx, cy + 24, C(m_Theme.TextDisabled),
                 Align::Center, img.right - img.left - 12, 1.f);
            return -1;
        }
        size_t pick = (size_t)std::fmod(std::floor(now / 10.0), (double)cams.size());
        const Core::Roads::RoadCamera* cur = cams[pick];
        if (m_CamShown != cur->ViewId)
        {
            m_CamPrev = m_CamShown;
            m_CamShown = cur->ViewId;
            m_CamMix = m_CamPrev < 0 ? 1.f : 0.f;
        }
        m_CamMix = Ease(m_CamMix, 1.f, m_Style.Motion.TextFade * 0.75f, dt);
        const Core::Roads::RoadCamera* prev = nullptr;
        for (auto* c : cams)
            if (c->ViewId == m_CamPrev)
                prev = c;
        float k = m_Dpi / 96.f;
        UINT pw = (UINT)std::lround((img.right - img.left) * k), ph = (UINT)std::lround((img.bottom - img.top) * k);
        m_Ctx->PushAxisAlignedClip(img, D2D1_ANTIALIAS_MODE_ALIASED);
        auto draw = [&](const Core::Roads::RoadCamera* c, float a)
        {
            if (!c || a <= 0.003f)
                return;
            ID2D1Bitmap* b = CameraBitmap(*c, pw, ph);
            if (!b)
                return;
            D2D1_SIZE_F s = b->GetSize(); // already scaled to cover the frame; crop the overhang
            float w = (img.right - img.left) * k, hh = (img.bottom - img.top) * k;
            D2D1_RECT_F src{(s.width - w) / 2, (s.height - hh) / 2, (s.width + w) / 2, (s.height + hh) / 2};
            m_Ctx->DrawBitmap(b, img, a, D2D1_INTERPOLATION_MODE_LINEAR, &src);
        };
        draw(prev, 1.f - m_CamMix);
        draw(cur, m_CamMix);
        // caption: stretch + where the camera is
        int li = Lang::Fr() ? 1 : 0;
        std::wstring route = cur->Route < (int)rd.Routes.size() ? rd.Routes[cur->Route].Name : L"";
        D2D1_RECT_F strip{img.left, img.bottom - 24, img.right, img.bottom};
        m_Ctx->FillRectangle(strip, Br(C(m_Theme.Header, 0.78f)));
        float rw = Text(FColhead, Lang::Upper(route), img.left + 8, img.bottom - 8, C(m_Theme.Text), Align::Left, 0, 1.2f).width;
        Text(FFoot, L"  ·  " + cur->Location[li], img.left + 8 + rw, img.bottom - 8, C(m_Theme.TextSoft), Align::Left,
             img.right - img.left - rw - 16, 0.5f);
        int mins = (int)std::max(0.0, std::floor((AppClock::RealNow() - cur->Fetched) / 60.0));
        if (mins >= 5)
        { // only say how old a picture is once it's getting stale
            std::wstring age = Lang::Fr() ? L"il y a " + std::to_wstring(mins) + L" min" : std::to_wstring(mins) + L" min ago";
            float aw = TextWidth(FFoot, age, 0.5f) + 10;
            D2D1_RECT_F badge{img.right - 6 - aw, img.top + 6, img.right - 6, img.top + 22};
            m_Ctx->FillRoundedRectangle(D2D1::RoundedRect(badge, 4, 4), Br(C(m_Theme.Header, 0.78f)));
            Text(FFoot, age, (badge.left + badge.right) / 2, badge.bottom - 4.5f, C(m_Theme.TextSoft), Align::Center, 0, 0.5f);
        }
        m_Ctx->PopAxisAlignedClip();
        float k1 = 96.f / m_Dpi;
        m_Ctx->DrawRectangle(Deflate(img, k1 * 0.5f, k1 * 0.5f, k1 * 0.5f, k1 * 0.5f), Br(C(m_Theme.Border)), k1);
        return cur->Route;
    }

    // ====================================================================== ticker

    // CP24-style crawl: closures and incidents on the roads home, weather warnings, then Canada
    // headlines, each with a coloured tag. An item takes the board's language at the moment it
    // enters on the right and keeps it, so nothing changes language while someone is reading it.
    void Scene::DrawTicker(const FrameInput& in, float dt)
    {
        D2D1_RECT_F r = m_TickerRect;
        if (r.bottom - r.top < 10)
            return;
        const UI::Style::TickerStyle& ts = m_Style.Ticker;
        m_Ctx->FillRectangle({r.left - 4, r.top, r.right + 4, r.bottom + 4}, Br(C(m_Theme.Header)));
        HLine(r.left - 4, r.right + 4, r.top, C(m_Theme.Border));
        float width = r.right - r.left;

        // what's worth saying right now, in the current language
        auto items = [&]()
        {
            struct Item
            {
                std::wstring Tag, Text;
                uint32_t Color;
            };
            std::vector<Item> alerts, news;
            int li = Lang::Fr() ? 1 : 0;
            if (in.Roads)
                for (const auto& a : in.Roads->Alerts)
                    alerts.push_back({Lang::T(L"ROADS", L"ROUTES"), a.Text[li], a.Closure ? m_Theme.Bad : m_Theme.Warn});
            if (in.Alerts)
                for (const auto& w : *in.Alerts)
                {
                    if (w.Airports.empty())
                        continue;
                    uint32_t col = w.Colour == "red" ? m_Theme.Bad : w.Colour == "orange" ? m_Theme.Orange
                                                                 : w.Colour == "yellow"   ? m_Theme.Warn
                                                                                          : m_Theme.Info;
                    std::wstring t = (li ? w.NameFr : w.Name) + L"  ·  " + (li ? w.AreaFr : w.Area);
                    if (w.Ends > 0)
                        t += Lang::T(L"  ·  until ", L"  ·  jusqu'à ") + FormatHHMM(w.Ends);
                    alerts.push_back({Lang::T(L"WEATHER", L"MÉTÉO"), t, col});
                }
            if (alerts.empty() && in.Roads && !in.Roads->Routes.empty())
                alerts.push_back({Lang::T(L"ROADS", L"ROUTES"),
                                  Lang::T(L"No closures or collisions on the roads home right now",
                                          L"Aucune fermeture ni collision sur les routes du retour pour l'instant"),
                                  m_Theme.Good});
            if (in.News && m_Settings->TickerNews)
                for (const auto& h : in.News->Headlines[li])
                    news.push_back({m_Settings->NewsSource[li], h, m_Theme.Accent});
            // Alerts lead and keep coming back: every other item while something is happening on the
            // roads home, every third otherwise.
            bool roadTrouble = in.Roads && !in.Roads->Alerts.empty();
            size_t every = roadTrouble ? 2 : 3;
            std::vector<Item> out;
            size_t ai = 0;
            for (size_t i = 0; i < news.size(); ++i)
            {
                if (i % (every - 1) == 0 && !alerts.empty())
                    out.push_back(alerts[ai++ % alerts.size()]);
                out.push_back(news[i]);
            }
            if (news.empty())
                out = alerts;
            else
                while (ai < alerts.size())
                    out.push_back(alerts[ai++]);
            return out;
        };

        m_TickOffset += (double)ts.Speed * dt;
        while (!m_Ticker.empty() && m_Ticker.front().X + m_Ticker.front().W - m_TickOffset < 0)
            m_Ticker.erase(m_Ticker.begin());
        for (int guard = 0; guard < 8; ++guard)
        {
            // The very first item starts near the left so the bar is full from the start; after that
            // items always enter from the right edge.
            float edge = !m_Ticker.empty() ? m_Ticker.back().X + m_Ticker.back().W
                         : m_TickPrimed    ? (float)m_TickOffset + width
                                           : (float)m_TickOffset + 48;
            if (edge - (float)m_TickOffset > width + 40)
                break;
            auto list = items();
            if (list.empty())
                break;
            const auto& it = list[m_TickNext++ % list.size()];
            TickSeg sg;
            sg.Tag = it.Tag;
            sg.Text = it.Text;
            sg.Color = it.Color;
            sg.TagW = TextWidth(FBadge, sg.Tag, 1.5f) + 16;
            sg.X = edge;
            m_TickPrimed = true;
            sg.W = sg.TagW + 12 + TextWidth(FToast, sg.Text) + ts.Gap;
            m_Ticker.push_back(sg);
        }

        m_Ctx->PushAxisAlignedClip(r, D2D1_ANTIALIAS_MODE_ALIASED);
        float k = m_Dpi / 96.f;
        float mid = (r.top + r.bottom) / 2;
        for (const auto& sg : m_Ticker)
        {
            float x = std::round((sg.X - (float)m_TickOffset) * k) / k; // whole device pixels: no shimmer
            if (x > r.right || x + sg.W < r.left)
                continue;
            D2D1_RECT_F tag{x, mid - 11, x + sg.TagW, mid + 11};
            m_Ctx->FillRoundedRectangle(D2D1::RoundedRect(tag, 4, 4), Br(C(sg.Color, 0.18f)));
            Text(FBadge, sg.Tag, (tag.left + tag.right) / 2, mid + 4.5f, C(sg.Color), Align::Center, 0, 1.5f);
            float tx = tag.right + 12;
            Text(FToast, sg.Text, tx, mid + 6, C(m_Theme.Text));
            float dotX = x + sg.W - ts.Gap / 2;
            m_Ctx->FillEllipse(D2D1::Ellipse({dotX, mid}, 2.5f, 2.5f), Br(C(m_Theme.TextDisabled)));
        }
        m_Ctx->PopAxisAlignedClip();
        // soft edges so text slides in and out instead of being cut
        if (!m_TickFade)
        {
            D2D1_GRADIENT_STOP stops[2] = {{0.f, C(m_Theme.Header, 1.f)}, {1.f, C(m_Theme.Header, 0.f)}};
            ComPtr<ID2D1GradientStopCollection> coll;
            if (SUCCEEDED(m_Ctx->CreateGradientStopCollection(stops, 2, &coll)))
                m_Ctx->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0, 0}, {1, 0}), coll.Get(), &m_TickFade);
        }
        if (m_TickFade)
        {
            m_TickFade->SetStartPoint({r.left, 0});
            m_TickFade->SetEndPoint({r.left + 40, 0});
            m_Ctx->FillRectangle({r.left, r.top + 1, r.left + 40, r.bottom}, m_TickFade.Get());
            m_TickFade->SetStartPoint({r.right, 0});
            m_TickFade->SetEndPoint({r.right - 40, 0});
            m_Ctx->FillRectangle({r.right - 40, r.top + 1, r.right, r.bottom}, m_TickFade.Get());
        }
        if (m_TickOffset > 1e5)
        { // keep positions small (float precision) on a screen that never restarts
            for (auto& sg : m_Ticker)
                sg.X -= (float)m_TickOffset;
            m_TickOffset = 0;
        }
    }

    ID2D1Bitmap* Scene::CameraBitmap(const Core::Roads::RoadCamera& c, UINT pxW, UINT pxH)
    {
        CamBitmap& cb = m_CamBitmaps[c.ViewId];
        cb.Used = m_Frame;
        if (cb.Bmp && cb.Fetched == c.Fetched && cb.W == pxW && cb.H == pxH)
            return cb.Bmp.Get();
        IWICImagingFactory* wic = m_Renderer->Wic();
        if (!wic || !c.Jpeg || pxW == 0 || pxH == 0)
            return cb.Bmp.Get();
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapDecoder> dec;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICBitmapScaler> scaler;
        ComPtr<IWICFormatConverter> conv;
        UINT fw = 0, fh = 0;
        if (FAILED(wic->CreateStream(&stream)) ||
            FAILED(stream->InitializeFromMemory((BYTE*)c.Jpeg->data(), (DWORD)c.Jpeg->size())) ||
            FAILED(wic->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad, &dec)) ||
            FAILED(dec->GetFrame(0, &frame)) || FAILED(frame->GetSize(&fw, &fh)) || fw == 0 || fh == 0)
            return cb.Bmp.Get();
        // Scale once (Fant: a proper box filter) so the image covers the tile; drawing is then 1:1.
        double s = std::max((double)pxW / fw, (double)pxH / fh);
        UINT sw = std::max(pxW, (UINT)std::lround(fw * s)), sh = std::max(pxH, (UINT)std::lround(fh * s));
        if (FAILED(wic->CreateBitmapScaler(&scaler)) ||
            FAILED(scaler->Initialize(frame.Get(), sw, sh, WICBitmapInterpolationModeFant)) ||
            FAILED(wic->CreateFormatConverter(&conv)) ||
            FAILED(conv->Initialize(scaler.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0,
                                    WICBitmapPaletteTypeMedianCut)))
            return cb.Bmp.Get();
        ComPtr<ID2D1Bitmap> bmp;
        if (SUCCEEDED(m_Ctx->CreateBitmapFromWicBitmap(conv.Get(), nullptr, &bmp)))
        {
            cb.Bmp = bmp;
            cb.Fetched = c.Fetched;
            cb.W = pxW;
            cb.H = pxH;
        }
        return cb.Bmp.Get();
    }

    // ====================================================================== night screen

    // Between the last flight and ~90 min before the next departure: no map, no board - a dim
    // clock, the next departure and any weather warning. It wanders a few px so nothing burns in.
    void Scene::DrawNight(const FrameInput& in)
    {
        const UI::Style::NightStyle& ns = m_Style.Night;
        float b = ns.Brightness;
        m_Ctx->FillRectangle({-8, -8, m_Width + 8, m_Height + 8}, Br(C(m_Theme.Header)));
        float ph = (float)(std::fmod(in.Now, (double)ns.DriftPeriod) / ns.DriftPeriod) * TwoPi;
        float cx = m_Width / 2 + ns.Drift * std::sin(ph);
        float top = m_Height * 0.26f + ns.Drift * 0.6f * std::sin(ph * 2.f + 1.f);

        Text(FHeroLabel, m_Settings->Title + L"  ·  " + Widen(m_Settings->HomeCode), cx, top, C(m_Theme.Accent, 0.8f * b), Align::Center, 0, 4.f);
        float clockBase = top + 196;
        Text(FNightClock, FormatHHMM(in.Now), cx, clockBase, C(m_Theme.Text, b), Align::Center, 0, 2.f);
        Text(FNightDate, FormatDateLine(in.Now), cx, clockBase + 52, C(m_Theme.TextSoft, b), Align::Center, 0, 5.f);

        // next departure
        const float cw = 760, ch = 136;
        D2D1_RECT_F rc{cx - cw / 2, clockBase + 100, cx + cw / 2, clockBase + 100 + ch};
        Card(rc, C(m_Theme.Panel), C(m_Theme.Accent), b, false);
        float x = rc.left + 34, xr = rc.right - 30;
        const Core::Flights::NextFlight* n = in.Vm && in.Vm->Next.Valid ? &in.Vm->Next : nullptr;
        Text(FHeroLabel, n ? Lang::T(L"NEXT DEPARTURE", L"PROCHAIN DÉPART") : Lang::T(L"LAST FLIGHT TODAY", L"DERNIER VOL AUJOURD'HUI"), x,
             rc.top + 36, C(m_Theme.TextDisabled, b), Align::Left, 0, 3.f);
        if (!n)
        {
            const Core::Flights::TodayItem* last = in.Vm && !in.Vm->Today.empty() ? &in.Vm->Today[0] : nullptr;
            if (!last)
            {
                Text(FHeroDestSmall, Lang::T(L"No flights today", L"Aucun vol aujourd'hui"), x, rc.top + 90, C(m_Theme.Text, b));
            }
            else
            {
                float tw = Text(FHeroDest, FormatHHMM(last->Time), x - 2, rc.top + 92, C(m_Theme.Text, b)).width;
                Text(FHeroDestSmall, Lang::Upper((last->Arrival ? Lang::T(L"from ", L"de ") : Lang::T(L"to ", L"vers ")) + last->Place),
                     x + tw + 26, rc.top + 90, C(m_Theme.Text, b), Align::Left, xr - x - tw - 26, 1.f);
                Text(FHeroText,
                     last->Flight + L"  ·  " +
                         (last->Arrival ? (last->Estimated ? Lang::T(L"arrived about", L"arrivé vers") : Lang::T(L"landed", L"posé"))
                                        : (last->Estimated ? Lang::T(L"left about", L"parti vers") : Lang::T(L"left", L"parti"))),
                     x, rc.top + 120, C(m_Theme.TextSoft, b), Align::Left, xr - x);
            }
        }
        else
        {
            float tw = Text(FHeroDest, FormatHHMM(n->EstDep), x - 2, rc.top + 92, C(m_Theme.Text, b)).width;
            std::wstring when = n->LaterDay ? n->DayLabel : n->Countdown;
            Text(FHeroCount, when, xr, rc.top + 36, C(m_Theme.TextSoft, b), Align::Right, 0, 2.f);
            float dx = x + tw + 26;
            Text(n->DestCity.size() > 18 ? FPlace : FHeroDestSmall, n->DestCity, dx, rc.top + 90, C(m_Theme.Text, b),
                 Align::Left, xr - dx, 1.f);
            std::wstring sub = n->Flight + (n->Aircraft.empty() ? L"" : L"  ·  " + n->Aircraft);
            Text(FHeroText, sub, x, rc.top + 120, C(m_Theme.TextSoft, b), Align::Left, xr - x);
        }

        float y = rc.bottom + 46;
        if (in.Aurora.Level > 0)
        {
            std::wstring title = Lang::T(L"NORTHERN LIGHTS", L"AURORES BORÉALES");
            std::wstring detail = L"  ·  " + AuroraText(in.Aurora);
            float tw = TextWidth(FOverTitle, title, 2.f), dw = TextWidth(FOverText, detail);
            float lx = cx - (tw + dw + 34) / 2;
            DrawIcon(UI::Icons::Icon::Aurora, {lx + 12, y - 7}, 24, C(m_Theme.Aurora, b));
            Text(FOverTitle, title, lx + 34, y, C(m_Theme.Aurora, b), Align::Left, 0, 2.f);
            Text(FOverText, detail, lx + 34 + tw, y, C(m_Theme.TextSoft, b));
            y += 40;
        }
        // weather warnings touching the mine or a destination (real data only)
        if (in.Alerts)
        {
            int shown = 0;
            for (const auto& w : *in.Alerts)
            {
                if (w.Airports.empty() || shown >= 2)
                    continue;
                uint32_t col = w.Colour == "red" ? m_Theme.Bad : w.Colour == "orange" ? m_Theme.Orange
                                                             : w.Colour == "yellow"   ? m_Theme.Warn
                                                                                      : m_Theme.Info;
                std::wstring name = Lang::Upper(Lang::Fr() ? w.NameFr : w.Name);
                std::wstring area = L"  ·  " + (Lang::Fr() ? w.AreaFr : w.Area);
                float nw = TextWidth(FOverTitle, name, 2.f), aw = TextWidth(FOverText, area);
                float lx = cx - (nw + aw) / 2;
                DrawIcon(UI::Icons::Icon::Warning, {lx - 18, y - 7}, 22, C(col, b));
                Text(FOverTitle, name, lx, y, C(col, b), Align::Left, 0, 2.f);
                Text(FOverText, area, lx + nw, y, C(m_Theme.TextSoft, b), Align::Left, m_Width - 80 - (lx + nw));
                y += 30;
                ++shown;
            }
        }
    }

    // ====================================================================== header

    void Scene::DrawHeader(const FrameInput& in)
    {
        m_Ctx->FillRectangle({-4, -4, m_Width + 4, m_HeaderH}, Br(C(m_Theme.Header)));
        // EasyTrainer header: a 2 px accent line along the bottom.
        float k2 = std::max(1.f, std::round(2.f * m_Dpi / 96.f)) * 96.f / m_Dpi;
        m_Ctx->FillRectangle({-4, m_HeaderH - k2, m_Width + 4, m_HeaderH}, Br(C(m_Theme.Accent)));

        D2D1_RECT_F em{28, 18, 84, 74};
        m_Ctx->FillRoundedRectangle(D2D1::RoundedRect(em, 12, 12), Br(C(m_Theme.Accent, 0.10f)));
        m_Ctx->DrawRoundedRectangle(D2D1::RoundedRect(Deflate(em, 0.8f, 0.8f, 0.8f, 0.8f), 11.5f, 11.5f),
                                    Br(C(m_Theme.Accent, 0.85f)), 1.6f);
        DrawPlane({56, 46}, 45.f, 1.05f, C(m_Theme.Accent), false, false);

        float titleW = Text(FTitle, m_Settings->Title, 104, 48, C(m_Theme.Text), Align::Left, 0, 2.5f).width;
        float subW = Text(FSubtitle, Lang::Fr() ? m_Settings->SubtitleFr : m_Settings->Subtitle, 105, 72, C(m_Theme.Accent), Align::Left, 0, 3.f).width;
        float leftLimit = 104 + std::max(titleW, subW) + 48;

        float xr = m_Width - 32;
        std::wstring clock = FormatHHMM(in.Now);
        float cw = Text(FClock, clock, xr, 66, C(m_Theme.Text), Align::Right, 0, 1.f).width;
        std::wstring date = FormatDateLine(in.Now);
        size_t sp = date.find(L' ');
        float dx = xr - cw - 22;
        float dw1 = Text(FDate, date.substr(0, sp), dx, 43, C(m_Theme.Text), Align::Right, 0, 2.f).width;
        float dw2 = Text(FDate, sp == std::wstring::npos ? L"" : date.substr(sp + 1), dx, 64, C(m_Theme.TextSoft), Align::Right,
                         0, 2.f)
                        .width;
        (void)dw1;
        (void)dw2;
        (void)leftLimit;
    }

    // ====================================================================== map (dynamic)

    void Scene::DrawPlane(D2D1_POINT_2F at, float angleDeg, float scale, D2D1_COLOR_F fill, bool outline, bool dashed,
                          float alpha)
    {
        if (alpha <= 0.003f)
            return;
        D2D1_MATRIX_3X2_F old;
        m_Ctx->GetTransform(&old);
        m_Ctx->SetTransform(Matrix3x2F::Scale(scale, scale) * Matrix3x2F::Rotation(angleDeg) *
                            Matrix3x2F::Translation(at.x, at.y) * *Matrix3x2F::ReinterpretBaseType(&old));
        fill = Alpha(fill, alpha);
        if (outline)
        {
            if (m_PlaneOutline && scale >= 0.9f)
                m_Ctx1->DrawGeometryRealization(m_PlaneOutline.Get(), Br(C(m_Theme.Header, 0.95f * alpha)));
            else
                m_Ctx->DrawGeometry(m_Plane.Get(), Br(C(m_Theme.Header, 0.95f * alpha)), 3.2f, m_FixedStroke.Get());
        }
        if (dashed)
        {
            m_Ctx->FillGeometry(m_Plane.Get(), Br(Alpha(fill, 0.28f)));
            m_Ctx->DrawGeometry(m_Plane.Get(), Br(fill), 1.3f, m_FixedDashStroke.Get());
        }
        else if (m_PlaneFill)
        {
            m_Ctx1->DrawGeometryRealization(m_PlaneFill.Get(), Br(fill));
        }
        else
        {
            m_Ctx->FillGeometry(m_Plane.Get(), Br(fill));
        }
        m_Ctx->SetTransform(old);
    }

    void Scene::DrawAirports(double t)
    {
        const Core::Config::Airport* home = m_Settings->Home();
        for (const auto& ap : m_Settings->Airports)
        {
            if (!ap.ShowOnMap)
                continue;
            D2D1_POINT_2F p = P(ap.Ll());
            bool isHome = home && ap.Code == home->Code;
            if (isHome)
            {
                double ph = std::fmod(t, 3.2) / 3.2;
                float rr = 13.f + 30.f * (float)ph;
                m_Ctx->DrawEllipse(D2D1::Ellipse(p, rr, rr), Br(C(m_Theme.Accent, 0.5f * (1.f - (float)ph))), 1.6f);
                m_Ctx->FillEllipse(D2D1::Ellipse(p, 16, 16), Br(C(m_Theme.Accent, 0.10f)));
                m_Ctx->FillEllipse(D2D1::Ellipse(p, 12, 12), Br(C(m_Theme.Header, 0.9f)));
                m_Ctx->DrawEllipse(D2D1::Ellipse(p, 12, 12), Br(C(m_Theme.Accent)), 2.0f);
                if (ap.RunwayTrueDeg >= 0)
                {
                    // Runway drawn through the ring, like an aerodrome symbol on a chart.
                    float a = ScreenAngle(ap.Ll(), ap.RunwayTrueDeg) * (float)Geo::Deg;
                    D2D1_POINT_2F d{std::sin(a) * 18.f, -std::cos(a) * 18.f};
                    m_Ctx->DrawLine({p.x - d.x, p.y - d.y}, {p.x + d.x, p.y + d.y}, Br(C(m_Theme.Header, 0.9f)), 6.0f);
                    m_Ctx->DrawLine({p.x - d.x, p.y - d.y}, {p.x + d.x, p.y + d.y}, Br(C(m_Theme.Accent)), 3.2f);
                    m_Ctx->FillEllipse(D2D1::Ellipse(p, 3.2f, 3.2f), Br(C(m_Theme.Header)));
                }
                else
                {
                    m_Ctx->FillEllipse(D2D1::Ellipse(p, 4, 4), Br(C(m_Theme.Accent)));
                }
                Text(FAirportHome, ap.City, p.x + 24, p.y + 2, C(m_Theme.Accent), Align::Left, 0, 1.5f);
                Text(FAirportCode, Widen(ap.Code), p.x + 24, p.y + 19, C(m_Theme.TextSoft), Align::Left, 0, 1.2f);
            }
            else
            {
                m_Ctx->FillEllipse(D2D1::Ellipse(p, 9, 9), Br(C(m_Theme.Header, 0.85f)));
                m_Ctx->DrawEllipse(D2D1::Ellipse(p, 7, 7), Br(C(m_Theme.Text, 0.9f)), 1.8f);
                m_Ctx->FillEllipse(D2D1::Ellipse(p, 2.6f, 2.6f), Br(C(m_Theme.Text)));
                Text(FAirport, ap.City, p.x + 16, p.y + 2, C(m_Theme.Text), Align::Left, 0, 1.5f);
                Text(FAirportCode, Widen(ap.Code), p.x + 16, p.y + 18, C(m_Theme.TextSoft), Align::Left, 0, 1.2f);
            }
        }
    }

    void Scene::DrawMapDynamic(const FrameInput& in, float dt)
    {
        const UI::Style::MotionStyle& ms = m_Style.Motion;
        m_Ctx->PushAxisAlignedClip(m_MapRect, D2D1_ANTIALIAS_MODE_ALIASED);
        if (m_Basemap)
            m_Ctx->DrawBitmap(m_Basemap.Get(), m_MapRect, 1.f, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
        else
            m_Ctx->FillRectangle(m_MapRect, Br(C(m_Theme.Water)));
        DrawMapAlerts(in);
        DrawDayTracks(in, dt);
        DrawAirports(in.Now);
        std::unordered_set<std::string> overHex;
        if (in.Vm)
            for (size_t i = 0; i < in.Vm->Overhead.size() && i < 6; ++i)
                overHex.insert(in.Vm->Overhead[i].Hex);

        std::unordered_map<std::string, const Core::Flights::Aircraft*> byHex;
        if (in.Traffic)
            for (const auto& a : *in.Traffic)
                byHex[a.Hex] = &a;

        // ---- update aircraft animation state
        for (auto& kv : m_Planes)
            kv.second.Alive = false;
        if (in.Vm)
        {
            for (const auto& p : in.Vm->Planes)
            {
                std::string key = !p.Key.empty() ? p.Key : "hex|" + p.Hex;
                PlaneAnim& pa = m_Planes[key];
                Geo::LL pos = p.Pos;
                auto it = p.Hex.empty() ? byHex.end() : byHex.find(p.Hex);
                const Core::Flights::Aircraft* a = it == byHex.end() ? nullptr : it->second;
                if (a)
                {
                    if (!pa.SmoothInit)
                    {
                        pa.SmoothInit = true;
                        pa.LastFixTime = a->PosTime;
                    }
                    else if (a->PosTime != pa.LastFixTime)
                    {
                        // New fix: absorb the jump and ease it out instead of teleporting.
                        pa.OffLat = pa.LastTargetLat + pa.OffLat - pos.Lat;
                        pa.OffLon = pa.LastTargetLon + pa.OffLon - pos.Lon;
                        if (std::fabs(pa.OffLat) > 0.08 || std::fabs(pa.OffLon) > 0.12)
                            pa.OffLat = pa.OffLon = 0;
                        pa.LastFixTime = a->PosTime;
                    }
                    double k = std::exp(-dt / 1.2);
                    pa.OffLat *= k;
                    pa.OffLon *= k;
                    pa.LastTargetLat = pos.Lat;
                    pa.LastTargetLon = pos.Lon;
                    pos.Lat += pa.OffLat;
                    pos.Lon += pa.OffLon;
                }
                float target = ScreenAngle(pos, p.Track);
                D2D1_COLOR_F col = !p.Tracked ? C(m_Theme.TextDisabled, 0.9f) : ToneColor(p.Tone);
                if (!pa.Init)
                {
                    pa.Init = true;
                    pa.Alpha = m_MapPrimed ? 0.f : 1.f; // first frame snaps, later arrivals fade in
                    pa.Angle = target;
                    pa.Color = col;
                }
                else
                {
                    pa.Angle += (float)Geo::AngleDiff(target, pa.Angle) * (1.f - std::exp(-dt / 0.6f));
                    pa.Color = EaseColor(pa.Color, col, ms.ToneFade, dt);
                }
                pa.Plane = p;
                pa.Plane.Pos = pos;
                pa.At = P(pos);
                pa.Alive = true;
            }
        }
        for (auto it = m_Planes.begin(); it != m_Planes.end();)
        {
            PlaneAnim& pa = it->second;
            pa.Alpha = Ease(pa.Alpha, pa.Alive ? 1.f : 0.f, ms.PlaneFade, dt);
            if (!pa.Alive && pa.Alpha < 0.01f)
                it = m_Planes.erase(it);
            else
                ++it;
        }
        m_MapPrimed = true;

        // ---- draw: background traffic, then ours
        D2D1_RECT_F vis = Deflate(m_MapRect, -40, -40, -40, -40);
        std::vector<PlaneAnim*> labelled;
        for (int pass = 0; pass < 2; ++pass)
        {
            for (auto& kv : m_Planes)
            {
                PlaneAnim& pa = kv.second;
                const Core::Flights::MapPlane& p = pa.Plane;
                if (p.Tracked != (pass == 1))
                    continue;
                D2D1_POINT_2F pt = pa.At;
                if (pt.x < vis.left || pt.x > vis.right || pt.y < vis.top || pt.y > vis.bottom)
                    continue;
                if (!p.Tracked)
                {
                    DrawPlane(pt, pa.Angle, p.OnGround ? 0.5f : 0.62f, pa.Color, true, false, pa.Alpha);
                    auto oh = std::find_if(in.Vm->Overhead.begin(), in.Vm->Overhead.end(),
                                           [&](const Core::Flights::OverheadItem& o)
                                           { return o.Hex == p.Hex; });
                    if (overHex.count(p.Hex) && oh != in.Vm->Overhead.end())
                        Text(FFoot, Core::Flights::FormatIdent(oh->Callsign), pt.x + 11, pt.y + 4, C(m_Theme.TextDisabled, pa.Alpha), Align::Left, 0, 1.f);
                    continue;
                }
                if (p.HasDest && pa.Alive)
                {
                    RouteCache& rc = m_Routes[kv.first];
                    if (!rc.Path || in.Now - rc.Built > 2.0 || in.Now < rc.Built)
                    {
                        rc.Path = GreatCirclePath(p.Pos, p.Dest, 24);
                        rc.Built = in.Now;
                    }
                    if (rc.Path)
                        m_Ctx->DrawGeometry(rc.Path.Get(), Br(Alpha(pa.Color, 0.5f * pa.Alpha)), 1.6f, m_DashStroke.Get());
                }
                auto it = (p.Hex.empty() || !pa.Alive) ? byHex.end() : byHex.find(p.Hex);
                if (it != byHex.end() && !it->second->Trail.empty())
                {
                    D2D1_POINT_2F prev{};
                    bool havePrev = false;
                    for (const Core::Flights::TrailPoint& tp : it->second->Trail)
                    {
                        double age = in.Now - tp.T;
                        if (age > 1500)
                            continue;
                        D2D1_POINT_2F q = P(tp.Lat, tp.Lon);
                        if (havePrev)
                        {
                            float dx = q.x - prev.x, dy = q.y - prev.y;
                            if (dx * dx + dy * dy < 9.f)
                                continue; // ~3 px minimum segment
                            float alpha = 0.06f + 0.6f * (float)(1.0 - age / 1500.0);
                            m_Ctx->DrawLine(prev, q, Br(Alpha(pa.Color, alpha * pa.Alpha)), 2.2f, m_RoundStroke.Get());
                        }
                        prev = q;
                        havePrev = true;
                    }
                    if (havePrev)
                        m_Ctx->DrawLine(prev, pt, Br(Alpha(pa.Color, 0.66f * pa.Alpha)), 2.2f, m_RoundStroke.Get());
                }
                DrawPlane(pt, pa.Angle, 1.0f, pa.Color, true, p.Estimated, pa.Alpha);
                labelled.push_back(&pa);
            }
        }

        // ---- labels last so they sit above every aircraft; they glide when they change spot
        std::vector<D2D1_RECT_F> taken = m_AirportLabelRects;
        taken.insert(taken.end(), m_MapLabelRects.begin(), m_MapLabelRects.end());
        taken.push_back(m_LegendRect);
        m_AuroraRect = {};
        if (in.Aurora.Level > 0)
        {
            float w = 58 + std::max(TextWidth(FColhead, Lang::T(L"NORTHERN LIGHTS", L"AURORES BORÉALES"), 2.f), TextWidth(FPlaneSmall, AuroraText(in.Aurora))) + 18;
            m_AuroraRect = {m_MapRect.right - 14 - w, m_MapRect.top + 14, m_MapRect.right - 14, m_MapRect.top + 14 + 58};
            taken.push_back(m_AuroraRect);
        }
        for (PlaneAnim* pa : labelled)
            taken.push_back({pa->At.x - 14, pa->At.y - 14, pa->At.x + 14, pa->At.y + 14});
        D2D1_RECT_F area = Deflate(m_MapRect, 8, 8, 8, 8);
        for (PlaneAnim* pap : labelled)
        {
            PlaneAnim& pa = *pap;
            const Core::Flights::MapPlane& p = pa.Plane;
            float w = std::max({TextWidth(FPlane, p.Label), TextWidth(FPlaneSmall, p.Line2),
                                TextWidth(FDelta, p.Line3)}) +
                      26;
            float cap = 0.f;
            float h = 68 + cap;
            D2D1_POINT_2F at = pa.At;
            D2D1_RECT_F cands[8];
            float score[8];
            for (int i = 0; i < 8; ++i)
            {
                float off = i < 4 ? 22.f : 52.f, voff = i < 4 ? 10.f : 42.f;
                bool right = (i % 4) < 2, up = (i % 2) == 0;
                float x0 = right ? at.x + off : at.x - off - w;
                float y0 = up ? at.y - voff - h : at.y + voff + 2;
                cands[i] = {x0, y0, x0 + w, y0 + h};
                score[i] = 1e30f;
                if (!Inside(area, cands[i]))
                    continue;
                float overlap = 0;
                for (const auto& tr : taken)
                {
                    if (std::fabs((tr.left + tr.right) / 2 - at.x) < 0.5f && std::fabs((tr.top + tr.bottom) / 2 - at.y) < 0.5f)
                        continue; // this plane's own icon
                    float ix = std::min(cands[i].right + 4, tr.right) - std::max(cands[i].left - 4, tr.left);
                    float iy = std::min(cands[i].bottom + 4, tr.bottom) - std::max(cands[i].top - 4, tr.top);
                    if (ix > 0 && iy > 0)
                        overlap += ix * iy;
                }
                score[i] = overlap + i * 40.f;
            }
            int pick = 0;
            for (int i = 1; i < 8; ++i)
                if (score[i] < score[pick])
                    pick = i;
            // Hysteresis: don't hop between near-equal spots.
            if (pa.LabelPick >= 0 && score[pa.LabelPick] < 1e29f && score[pa.LabelPick] <= score[pick] * 1.25f + 300.f)
                pick = pa.LabelPick;
            pa.LabelPick = pick;
            D2D1_RECT_F target = cands[pick];
            if (!pa.LabelInit)
            {
                pa.Label = target;
                pa.LabelInit = true;
                pa.LabelAlpha = pa.Alpha;
            }
            else
            {
                pa.Label.left = Ease(pa.Label.left, target.left, ms.LabelGlide, dt);
                pa.Label.top = Ease(pa.Label.top, target.top, ms.LabelGlide, dt);
            }
            pa.Label.right = pa.Label.left + w;
            pa.Label.bottom = pa.Label.top + h;
            pa.LabelAlpha = Ease(pa.LabelAlpha, 1.f, ms.PlaneFade, dt);
            float a = pa.LabelAlpha * pa.Alpha;
            D2D1_RECT_F rc = pa.Label;
            taken.push_back(rc);

            bool right = rc.left > at.x, up = rc.bottom < at.y;
            D2D1_POINT_2F corner{right ? rc.left : rc.right, up ? rc.bottom : rc.top};
            float dx = corner.x - at.x, dy = corner.y - at.y, len = std::sqrt(dx * dx + dy * dy);
            if (len > 16)
            {
                D2D1_POINT_2F start{at.x + dx / len * 15, at.y + dy / len * 15};
                m_Ctx->DrawLine(start, corner, Br(Alpha(pa.Color, 0.55f * a)), 1.0f);
            }
            Card(rc, C(m_Theme.Header, 0.9f), pa.Color, a, false);
            Text(FPlane, p.Label, rc.left + 14, rc.top + 23 + cap, C(m_Theme.Text, a));
            Text(FPlaneSmall, p.Line2, rc.left + 14, rc.top + 42 + cap, C(m_Theme.TextSoft, a));
            Text(FDelta, p.Line3, rc.left + 14, rc.top + 59 + cap, Alpha(pa.Color, a));
        }

        if (in.Aurora.Level > 0)
        {
            D2D1_RECT_F rc = m_AuroraRect;
            Card(rc, C(m_Theme.Header, 0.9f), C(m_Theme.Aurora), 1.f, false);
            DrawIcon(UI::Icons::Icon::Aurora, {rc.left + 30, (rc.top + rc.bottom) / 2}, 26, C(m_Theme.Aurora));
            Text(FColhead, Lang::T(L"NORTHERN LIGHTS", L"AURORES BORÉALES"), rc.left + 56, rc.top + 24, C(m_Theme.Aurora), Align::Left, 0,
                 2.f);
            Text(FPlaneSmall, AuroraText(in.Aurora), rc.left + 56, rc.top + 44, C(m_Theme.TextSoft));
        }

        for (auto it = m_Routes.begin(); it != m_Routes.end();)
        {
            if (in.Now - it->second.Built > 30)
                it = m_Routes.erase(it);
            else
                ++it;
        }
        m_Ctx->PopAxisAlignedClip();
    }

    // Every flight in or out of the mine today, as one faint layer under the aircraft. Drawn into a
    // layer at full strength and composited once, so the busy Timmins corridor doesn't add up to a
    // bright line where the day's tracks overlap.
    void Scene::DrawDayTracks(const FrameInput& in, float dt)
    {
        for (auto& kv : m_TrackGeo)
            kv.second.Alive = false;
        auto polyline = [&](const std::vector<D2D1_POINT_2F>& pts, ComPtr<ID2D1PathGeometry>& out)
        {
            out.Reset();
            if (pts.size() < 2 || FAILED(m_Renderer->Factory()->CreatePathGeometry(&out)))
                return;
            ComPtr<ID2D1GeometrySink> sink;
            out->Open(&sink);
            sink->BeginFigure(pts[0], D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddLines(pts.data() + 1, (UINT32)pts.size() - 1);
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
            sink->Close();
        };
        if (in.Vm)
        {
            for (const Core::Flights::DayTrack& t : in.Vm->Tracks)
            {
                TrackGeo& g = m_TrackGeo[t.Key];
                size_t sig = t.Pts.size() * 4 + (t.HasStart ? 1 : 0) + (t.HasEnd ? 2 : 0);
                if (g.Sig != sig)
                {
                    g.Sig = sig;
                    std::vector<D2D1_POINT_2F> pts;
                    for (const auto& ll : t.Pts)
                    {
                        D2D1_POINT_2F q = P(ll);
                        if (!pts.empty() && std::fabs(q.x - pts.back().x) + std::fabs(q.y - pts.back().y) < 1.5f)
                            continue;
                        pts.push_back(q);
                    }
                    if (pts.size() == 1 && t.Pts.size() > 1)
                        pts.push_back(P(t.Pts.back()));
                    polyline(pts, g.Seen);
                    g.Gap.Reset();
                    if ((t.HasStart || t.HasEnd) && !pts.empty() && SUCCEEDED(m_Renderer->Factory()->CreatePathGeometry(&g.Gap)))
                    {
                        ComPtr<ID2D1GeometrySink> sink;
                        g.Gap->Open(&sink);
                        if (t.HasStart)
                        {
                            sink->BeginFigure(P(t.Start), D2D1_FIGURE_BEGIN_HOLLOW);
                            sink->AddLine(pts.front());
                            sink->EndFigure(D2D1_FIGURE_END_OPEN);
                        }
                        if (t.HasEnd)
                        {
                            sink->BeginFigure(pts.back(), D2D1_FIGURE_BEGIN_HOLLOW);
                            sink->AddLine(P(t.End));
                            sink->EndFigure(D2D1_FIGURE_END_OPEN);
                        }
                        sink->Close();
                    }
                }
                if (!g.Init)
                {
                    g.Init = true;
                    g.Alpha = m_TracksPrimed ? 0.f : 1.f; // first frame snaps, later tracks fade in
                }
                g.Alive = true;
            }
        }
        m_TracksPrimed = true;

        bool any = false;
        for (auto it = m_TrackGeo.begin(); it != m_TrackGeo.end();)
        {
            TrackGeo& g = it->second;
            g.Alpha = Ease(g.Alpha, g.Alive ? 1.f : 0.f, m_Style.Motion.PlaneFade, dt);
            if (!g.Alive && g.Alpha < 0.01f)
            {
                it = m_TrackGeo.erase(it);
                continue;
            }
            any = true;
            ++it;
        }
        const UI::Style::MapStyle& ms = m_Style.Map;
        if (!any || ms.TrackAlpha <= 0.003f)
            return;
        m_Ctx->PushLayer(D2D1::LayerParameters1(m_MapRect, nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(),
                                                ms.TrackAlpha),
                         nullptr);
        for (auto& kv : m_TrackGeo)
        {
            const TrackGeo& g = kv.second;
            D2D1_COLOR_F c = C(m_Theme.Track, g.Alpha);
            if (g.Gap)
                m_Ctx->DrawGeometry(g.Gap.Get(), Br(Alpha(c, ms.TrackGapShare)), ms.TrackWidth, m_DotStroke.Get());
            if (g.Seen)
                m_Ctx->DrawGeometry(g.Seen.Get(), Br(c), ms.TrackWidth, m_RoundStroke.Get());
        }
        m_Ctx->PopLayer();
    }

    void Scene::DrawLegendAndStatus(const FrameInput& in)
    {
        // What the aircraft colours mean, plus today's lines (and grey traffic when it's switched on).
        struct Item
        {
            int Glyph; // 0 aircraft, 1 line (today's tracks)
            D2D1_COLOR_F Color;
            std::wstring Text;
        };
        std::vector<Item> row;
        if (in.Vm && in.Vm->HasSchedule)
            row = {{0, ToneColor(Core::Flights::Tone::Good), Lang::T(L"ON TIME", L"À L'HEURE")},
                   {0, ToneColor(Core::Flights::Tone::Warn), Lang::T(L"DELAYED", L"RETARDÉ")},
                   {0, ToneColor(Core::Flights::Tone::Early), Lang::T(L"EARLY", L"EN AVANCE")},
                   {0, ToneColor(Core::Flights::Tone::Info), Lang::T(L"UNSCHEDULED", L"NON PRÉVU")}};
        else
            row = {{0, ToneColor(Core::Flights::Tone::Accent), Lang::T(L"COMING IN", L"EN ARRIVÉE")},
                   {0, ToneColor(Core::Flights::Tone::Info), Lang::T(L"LEAVING", L"EN DÉPART")}};
        if (m_Settings->ShowOtherTraffic)
            row.push_back({0, C(m_Theme.TextDisabled, 0.9f), Lang::T(L"OTHER TRAFFIC", L"AUTRE TRAFIC")});
        row.push_back({1, C(m_Theme.Track), Lang::T(L"TODAY'S FLIGHTS", L"VOLS DU JOUR")});
        const std::vector<Item> rows[1] = {row};
        float total = 32;
        for (const auto& it : row)
            total += 24 + TextWidth(FLegend, it.Text, 1.f) + 22;
        total -= 22;
        D2D1_RECT_F rc{m_LegendRect.left, m_LegendRect.top, m_LegendRect.left + total, m_LegendRect.bottom};
        m_Ctx->FillRoundedRectangle(D2D1::RoundedRect(rc, 8, 8), Br(C(m_Theme.Header, 0.82f)));
        m_Ctx->DrawRoundedRectangle(D2D1::RoundedRect(Deflate(rc, 0.5f, 0.5f, 0.5f, 0.5f), 8, 8), Br(C(m_Theme.Border)), 1.f);
        for (int r = 0; r < 1; ++r)
        {
            float x = rc.left + 16, cy = (rc.top + rc.bottom) / 2;
            for (const auto& it : rows[r])
            {
                if (it.Glyph == 0)
                {
                    DrawPlane({x + 8, cy}, 45.f, 0.52f, it.Color, false, false);
                }
                else
                {
                    float a = std::min(1.f, m_Style.Map.TrackAlpha * 1.6f);
                    m_Ctx->DrawLine({x - 1, cy + 3}, {x + 17, cy - 3}, Br(Alpha(it.Color, a)), m_Style.Map.TrackWidth,
                                    m_RoundStroke.Get());
                }
                x += 24;
                x += Text(FLegend, it.Text, x, cy + 4.5f, C(m_Theme.TextSoft), Align::Left, 0, 1.f).width + 22;
            }
        }

        std::wstring status;
        uint32_t dot = m_Theme.TextSoft;
        bool pulse = false;
        const Core::Flights::FeedHealth& h = in.Health;
        if (h.Demo)
        {
            status = Lang::T(L"DEMO  ·  REPLAY OF A RECORDED DAY", L"DÉMO  ·  REPRISE D'UNE JOURNÉE RÉELLE");
            dot = m_Theme.Warn;
        }
        else if (!in.FeedConfigured)
        {
            status = Lang::T(L"NO LIVE FEED CONFIGURED", L"AUCUNE SOURCE EN DIRECT CONFIGURÉE");
            dot = m_Theme.Bad;
        }
        else if (h.LastOk <= 0)
        {
            status = h.Error.empty() ? std::wstring(Lang::T(L"CONNECTING TO LIVE TRACKING…", L"CONNEXION AU SUIVI EN DIRECT…"))
                                     : Lang::T(L"TRACKING OFFLINE  ·  ", L"SUIVI HORS LIGNE  ·  ") + h.Error;
            dot = h.Error.empty() ? m_Theme.TextSoft : m_Theme.Bad;
        }
        else
        {
            double age = in.Now - h.LastOk;
            if (age < in.FeedStaleSec)
            {
                status = std::wstring(Lang::T(L"LIVE  ·  ", L"EN DIRECT  ·  ")) + Lang::T(L"", L"IL Y A ") + std::to_wstring((int)std::max(0.0, age)) +
                         Lang::T(L" S AGO", L" S");
                dot = m_Theme.Good;
                pulse = true;
            }
            else
            {
                int mins = (int)(age / 60);
                status = Lang::T(L"TRACKING DELAYED  ·  LAST UPDATE ", L"SUIVI EN RETARD  ·  DERNIÈRE MISE À JOUR IL Y A ") +
                         (mins > 0 ? std::to_wstring(mins) + Lang::T(L" MIN AGO", L" MIN") : std::to_wstring((int)age) + Lang::T(L" S AGO", L" S"));
                dot = age > 600 ? m_Theme.Bad : m_Theme.Warn;
            }
        }
        float xr = m_MapRect.right - 24;
        float room = xr - rc.right - 30; // never run under the legend
        float mb = m_MapRect.bottom;
        float sw = Text(FLegend, status, xr, mb - 36, C(m_Theme.TextSoft), Align::Right, room - 20, 1.f).width;
        float a = pulse ? 0.7f + 0.3f * std::sin(TwoPi * (float)std::fmod(in.Now, 1000.0) / m_Style.Motion.BreathePeriod) : 1.f;
        m_Ctx->FillEllipse(D2D1::Ellipse({xr - sw - 12, mb - 40.5f}, 4.5f, 4.5f), Br(C(dot, a)));
        std::wstring attrib = Lang::T(L"MAP NATURAL EARTH", L"CARTE NATURAL EARTH");
        if (!h.Demo && in.FeedConfigured)
            attrib += L"  ·  ADS-B " + (h.Source.empty() ? std::wstring(L"FEED") : h.Source) + L" (ODBL)";
        if (in.Roads && in.Roads->Updated > 0)
            attrib += Lang::T(L"  ·  ROADS ONTARIO 511", L"  ·  ROUTES ONTARIO 511");
        if (in.AeroEnabled)
        {
            if (!in.AeroError.empty())
                attrib += L"  ·  " + in.AeroError;
            else if (in.AeroLastOk > 0)
                attrib += L"  ·  FLIGHTAWARE " + FormatHHMM(in.AeroLastOk);
        }
        Text(FFoot, attrib, xr, mb - 16, C(m_Theme.TextDisabled), Align::Right, room, 1.f);
        if (!in.Warning.empty())
            Text(FLegend, L"⚠  " + in.Warning, xr, mb - 60, C(m_Theme.Bad), Align::Right, m_MapRect.right - 60, 0.5f);
    }

    // ====================================================================== notifications

    void Scene::DrawToasts(double now, float dt)
    {
        const UI::Style::ToastStyle& ts = m_Style.Toast;
        const UI::Style::MotionStyle& ms = m_Style.Motion;
        float cps = ms.TypeCharsPerSec;
        const float h = 48;
        float x0 = m_MapRect.left + ts.Edge;
        float y = m_MapRect.top + ts.Edge;
        int index = 0;
        for (auto& t : m_Toasts)
        {
            bool slot = index < ts.MaxVisible && !t.Dying;
            if (slot && !t.Shown)
            {
                t.Shown = true;
                t.Typed.Set(t.DisplayText(), now, cps, false); // starts typing when it actually appears
                t.HoldFrom = now;
            }
            if (t.Shown && m_LangSwitched)
                t.Typed.Set(t.DisplayText(), now, cps, true); // new language: no retyping
            if (t.Shown && !t.Dying)
            {
                double holdStart = std::max(t.HoldFrom, t.Typed.DoneAt(cps));
                if (now > holdStart + ts.HoldSec)
                    t.Dying = true;
            }
            if (!t.Init && slot)
            {
                t.Init = true;
                t.Y = y - h; // slides in by its own height while fading in
                t.Alpha = 0;
            }
            if (t.Init)
            {
                t.Y = Ease(t.Y, y, ms.RowGlide, dt);
                t.Alpha = Ease(t.Alpha, slot ? 1.f : 0.f, ms.RowFade, dt);
            }
            if (slot)
            {
                y += h + ts.Gap;
                ++index;
            }
        }
        m_Toasts.erase(std::remove_if(m_Toasts.begin(), m_Toasts.end(),
                                      [](const Toast& t)
                                      { return (t.Dying || t.Init) && t.Alpha < 0.01f && (t.Dying || !t.Shown); }),
                       m_Toasts.end());

        for (const auto& t : m_Toasts)
        {
            if (!t.Init || t.Alpha < 0.01f)
                continue;
            float a = t.Alpha;
            std::wstring badge = t.Count > 1 ? L"×" + std::to_wstring(t.Count) : L"";
            float bw = badge.empty() ? 0 : TextWidth(FBadge, badge, 0.5f) + 14;
            float w = std::clamp(TextWidth(FToast, t.DisplayText()) + 34 + 30 + (bw > 0 ? bw + 10 : 0), 260.f, ts.Width);
            D2D1_RECT_F rc{x0, t.Y, x0 + w, t.Y + h};
            D2D1_COLOR_F tone = ToneColor(t.Tone);
            Card(rc, C(m_Theme.Header, 0.95f), tone, a, true);
            float textMax = w - 34 - 30 - (bw > 0 ? bw + 10 : 0);
            DrawEventIcon(t.Kind, {rc.left + 28, rc.top + h / 2}, 20, tone, a);
            Text(FToast, t.Typed.Visible(now, m_Style.Motion.TypeCharsPerSec), rc.left + 46, rc.top + 29, C(m_Theme.Text, a),
                 Align::Left, textMax);
            if (!badge.empty())
            {
                D2D1_RECT_F b{rc.right - 12 - bw, rc.top + 14, rc.right - 12, rc.top + 34};
                m_Ctx->FillRoundedRectangle(D2D1::RoundedRect(b, 4, 4), Br(Alpha(tone, 0.18f * a)));
                Text(FBadge, badge, (b.left + b.right) / 2, b.top + 14.5f, Alpha(tone, a), Align::Center, 0, 0.5f);
            }
            // 2 px bar counting down the reading time (full while the text is still typing).
            double holdStart = std::max(t.HoldFrom, t.Typed.DoneAt(m_Style.Motion.TypeCharsPerSec));
            float left = (float)std::clamp(1.0 - (now - holdStart) / m_Style.Toast.HoldSec, 0.0, 1.0);
            if (now < holdStart)
                left = 1;
            m_Ctx->FillRectangle({rc.left + 6, rc.bottom - 3, rc.left + 6 + (w - 12) * left, rc.bottom - 1},
                                 Br(Alpha(tone, 0.7f * a)));
        }
    }

    // ====================================================================== board

    struct Cols
    {
        float X0, X1, Cw, FlightW, PlaceX, PlaceW, SchedX, EstX, StatusX;
    };
    static Cols BoardCols(const D2D1_RECT_F& board, float inset)
    {
        Cols c;
        c.X0 = board.left + inset;
        c.X1 = board.right - 28;
        c.Cw = c.X1 - c.X0;
        c.FlightW = c.Cw * 0.25f;
        c.PlaceX = c.Cw * 0.265f;
        c.PlaceW = c.Cw * 0.30f;
        c.SchedX = c.Cw * 0.585f;
        c.EstX = c.Cw * 0.70f;
        c.StatusX = c.Cw * 0.815f;
        return c;
    }

    void Scene::DrawPill(const RowAnim& ra, D2D1_RECT_F rc, double now, float a)
    {
        const UI::Style::MotionStyle& ms = m_Style.Motion;
        float pulse = ra.Row.Pulse
                          ? ms.PillPulseAlpha * (0.5f + 0.5f * std::sin(TwoPi * (float)std::fmod(now, 1000.0) / ms.BreathePeriod + ra.Phase))
                          : 0.f;
        D2D1_COLOR_F c = ra.StatusCol;
        m_Ctx->FillRoundedRectangle(D2D1::RoundedRect(rc, 6, 6), Br(Alpha(c, (0.12f + pulse * 0.5f) * a)));
        m_Ctx->DrawRoundedRectangle(D2D1::RoundedRect(Deflate(rc, 0.6f, 0.6f, 0.6f, 0.6f), 6, 6),
                                    Br(Alpha(c, (0.55f + pulse) * a)), 1.2f);
        float cx = (rc.left + rc.right) / 2, by = (rc.top + rc.bottom) / 2 + 5.f;
        if (ra.StatusMix < 1.f && !ra.PrevStatus.empty())
            Text(FPill, ra.PrevStatus, cx, by, Alpha(c, std::min(ms.OldTextMaxAlpha, 1.f - ra.StatusMix) * a), Align::Center, 0, 1.2f);
        Text(FPill, ra.Row.Status, cx, by, Alpha(c, ra.StatusMix * a), Align::Center, 0, 1.2f);
    }

    void Scene::DrawRow(const RowAnim& ra, double now)
    {
        const UI::Style::BoardStyle& bs = m_Style.Board;
        const UI::Style::MotionStyle& ms = m_Style.Motion;
        const Core::Flights::BoardRow& r = ra.Row;
        Cols c = BoardCols(m_BoardRect, bs.SideInset);
        float a = ra.Alpha;
        float y = Snap(m_RowsTop[ra.Section] + ra.Y + ra.Rise);
        HLine(c.X0 - 10, c.X1 + 10, y + bs.RowHeight - 1, C(m_Theme.Border, 0.5f * a));
        float b1 = y + bs.RowHeight * 0.434f, b2 = y + bs.RowHeight * 0.763f;

        if (r.Live)
        {
            float br = 0.7f + 0.3f * std::sin(TwoPi * (float)std::fmod(now, 1000.0) / ms.BreathePeriod + ra.Phase);
            D2D1_POINT_2F dp{m_BoardRect.left + 15, b1 - 9};
            m_Ctx->FillEllipse(D2D1::Ellipse(dp, 7.5f, 7.5f), Br(C(m_Theme.Good, 0.12f * br * a)));
            m_Ctx->FillEllipse(D2D1::Ellipse(dp, 3.5f, 3.5f), Br(C(m_Theme.Good, br * a)));
        }
        Text(FFlight, r.Flight, c.X0, b1, C(r.Unscheduled ? m_Theme.Info : m_Theme.Text, a), Align::Left, c.FlightW, 0.5f);
        Text(FSub, r.Sub, c.X0, b2, C(m_Theme.TextSoft, a), Align::Left, c.FlightW + 6);

        int placeFont = TextWidth(FPlace, r.Place, 1.f) > c.PlaceW ? FPlaceSmall : FPlace;
        Text(placeFont, r.Place, c.X0 + c.PlaceX, b1, C(r.Unscheduled && r.Place == Lang::T(L"UNSCHEDULED", L"NON PRÉVU") ? m_Theme.TextSoft : m_Theme.Text, a),
             Align::Left, c.PlaceW, 1.f);
        if (ra.Progress >= 0)
        {
            D2D1_COLOR_F tc = r.StatusTone == Core::Flights::Tone::Info ? ToneColor(Core::Flights::Tone::Info) : ra.EstCol;
            float bx0 = c.X0 + c.PlaceX, bx1 = bx0 + c.PlaceW - 28, by = b2 - 5;
            float fx = bx0 + (bx1 - bx0) * std::clamp(ra.Progress, 0.f, 1.f);
            m_Ctx->FillRoundedRectangle(D2D1::RoundedRect({bx0, by - 1.5f, bx1, by + 1.5f}, 1.5f, 1.5f), Br(C(m_Theme.Border, a)));
            m_Ctx->FillRoundedRectangle(D2D1::RoundedRect({bx0, by - 1.5f, fx, by + 1.5f}, 1.5f, 1.5f), Br(Alpha(tc, 0.85f * a)));
            m_Ctx->FillEllipse(D2D1::Ellipse({bx1, by}, 3, 3), Br(C(m_Theme.TextDisabled, a)));
            DrawPlane({fx, by}, 90.f, 0.46f, tc, false, false, a);
        }
        else
        {
            Text(FPlacesub, r.PlaceSub, c.X0 + c.PlaceX, b2, Alpha(ToneColor(r.PlaceSubTone), a), Align::Left,
                 c.Cw * 0.31f);
        }

        Text(FTime, r.Sched, c.X0 + c.SchedX, b1, C(m_Theme.TextSoft, a));
        if (ra.EstMix < 1.f && !ra.PrevEst.empty())
            Text(FTime, ra.PrevEst, c.X0 + c.EstX, b1, Alpha(ra.EstCol, std::min(ms.OldTextMaxAlpha, 1.f - ra.EstMix) * a));
        Text(FTime, r.Est, c.X0 + c.EstX, b1, Alpha(ra.EstCol, ra.EstMix * a));
        Text(FDelta, ra.Delta.Visible(now, ms.TypeCharsPerSec), c.X0 + c.EstX, b2, Alpha(ToneColor(r.DeltaTone), a),
             Align::Left, c.Cw - c.EstX, 0.8f);

        D2D1_RECT_F pill{c.X0 + c.StatusX, b1 - 24, c.X1, b1 + 7};
        DrawPill(ra, pill, now, a);
    }

    void Scene::DrawSectionHeader(const wchar_t* title, const wchar_t* placeHead, bool departures, size_t total,
                                  size_t shown, float y)
    {
        const UI::Style::BoardStyle& bs = m_Style.Board;
        Cols c = BoardCols(m_BoardRect, bs.SideInset);
        const Core::Config::Airport* home = m_Settings->Home();
        DrawPlane({c.X0 + 9, y + 29}, departures ? 45.f : 135.f, 0.6f, C(m_Theme.Accent), false, false);
        float tw = Text(FSection, title, c.X0 + 30, y + 37, C(m_Theme.Text), Align::Left, 0, 3.f).width;
        m_Ctx->FillRectangle({c.X0 + 30, y + 46, c.X0 + 30 + std::min(tw, 46.f), y + 48.5f}, Br(C(m_Theme.Accent)));
        std::wstring right;
        if (total > shown)
            right = L"+" + std::to_wstring(total - shown) + Lang::T(L" MORE", L" DE PLUS");
        else if (home)
            right = (departures ? Lang::T(L"FROM ", L"DE ") : Lang::T(L"TO ", L"VERS ")) + home->City;
        Text(FColhead, right, c.X1, y + 36, C(m_Theme.TextDisabled), Align::Right, 0, 2.f);
        y += bs.SectionHeight;
        float hb = y + bs.ColumnHeight * 0.64f;
        Text(FColhead, Lang::T(L"FLIGHT", L"VOL"), c.X0, hb, C(m_Theme.TextDisabled), Align::Left, 0, 2.f);
        Text(FColhead, placeHead, c.X0 + c.PlaceX, hb, C(m_Theme.TextDisabled), Align::Left, 0, 2.f);
        Text(FColhead, Lang::T(L"SCHED", L"PRÉVU"), c.X0 + c.SchedX, hb, C(m_Theme.TextDisabled), Align::Left, 0, 2.f);
        Text(FColhead, Lang::T(L"EST", L"ESTIMÉ"), c.X0 + c.EstX, hb, C(m_Theme.TextDisabled), Align::Left, 0, 2.f);
        Text(FColhead, Lang::T(L"STATUS", L"STATUT"), c.X0 + c.StatusX, hb, C(m_Theme.TextDisabled), Align::Left, 0, 2.f);
        HLine(c.X0 - 10, c.X1 + 10, y + bs.ColumnHeight - 1, C(m_Theme.Border));
    }

    std::wstring Scene::WeatherLine(const Core::Weather::Metar& m, std::string* fltCat) const
    {
        std::wstring s;
        if (m.TempC > -200)
        {
            int t = (int)std::lround(m.TempC);
            s = (t < 0 ? std::wstring(L"−") : std::wstring()) + std::to_wstring(std::abs(t)) + L"°";
        }
        const std::wstring& cond = Cond(m);
        if (!cond.empty())
            s += (s.empty() ? L"" : L"  ") + (Lang::Fr() ? Lang::SentenceCase(cond) : Core::Flights::TitleCase(cond));
        if (m.WindKt > 0)
            s += L"  ·  " + std::wstring(m.WindDir >= 0 ? Compass(m.WindDir) : L"") + L" " + std::to_wstring(m.WindKt) +
                 L" kt" + (m.GustKt > 0 ? Lang::T(L" gusting ", L" rafales ") + std::to_wstring(m.GustKt) : L"");
        if (fltCat)
            *fltCat = m.FltCat;
        return s;
    }

    void Scene::DrawAlertStrip(D2D1_RECT_F rc, double now, float a)
    {
        if (m_AlertShown.empty())
            return;
        size_t n = m_AlertShown.size();
        double cycle = now / 8.0; // several alerts take turns, cross-fading
        size_t idx = n > 1 ? (size_t)std::fmod(std::floor(cycle), (double)n) : 0;
        float frac = (float)(cycle - std::floor(cycle));
        float ta = n > 1 ? std::min(1.f, frac * 6.f) * std::min(1.f, (1.f - frac) * 6.f) : 1.f;
        const Core::Extras::WeatherAlert& w = m_AlertShown[idx];
        uint32_t col = w.Colour == "red" ? m_Theme.Bad : w.Colour == "orange" ? m_Theme.Orange
                                                     : w.Colour == "yellow"   ? m_Theme.Warn
                                                                              : m_Theme.Info;
        Card(rc, C(m_Theme.PanelLight), C(col), a, false); // like EasyTrainer notifications: plain card, coloured accent
        DrawIcon(UI::Icons::Icon::Warning, {rc.left + 32, (rc.top + rc.bottom) / 2}, 28, C(col, a));
        std::wstring title = Lang::Upper(Lang::Fr() ? w.NameFr : w.Name);
        std::wstring sub = Lang::Fr() ? w.AreaFr : w.Area;
        if (w.Ends > 0)
        {
            double hrs = (w.Ends - now) / 3600.0;
            sub += Lang::T(L"  ·  until ", L"  ·  jusqu'à ") +
                   (hrs < 20 ? FormatHHMM(w.Ends) : std::wstring(Lang::DayShort(LocalDateOf(w.Ends).Wday)) + L" " + FormatHHMM(w.Ends));
        }
        Text(FAlertTitle, title, rc.left + 58, rc.top + 27, C(col, a * ta), Align::Left, rc.right - rc.left - 160, 1.5f);
        Text(FOverText, sub, rc.left + 58, rc.top + 48, C(m_Theme.TextSoft, a * ta), Align::Left, rc.right - rc.left - 160);
        if (n > 1)
            Text(FColhead, std::to_wstring(idx + 1) + Lang::T(L" OF ", L" DE ") + std::to_wstring(n), rc.right - 18, rc.top + 36,
                 C(m_Theme.TextDisabled, a), Align::Right, 0, 2.f);
    }

    // The main card: the flight on its way to the mine, where it's coming from, and when it
    // touches down. All live tracking; when it's under radar coverage near the strip it says so.
    void Scene::DrawInbound(D2D1_RECT_F rc, const FrameInput& in, float dt)
    {
        const UI::Style::MotionStyle& ms = m_Style.Motion;
        const Core::Flights::ViewModel& vm = *in.Vm;
        const Core::Flights::InboundInfo* f = vm.Inbound.empty() ? nullptr : &vm.Inbound[0];
        double now = in.Now;
        float cps = ms.TypeCharsPerSec;
        InboundAnim& h = m_Inbound;
        std::string key = f ? f->Key : "none";

        auto stageText = [&](int st) -> std::wstring
        {
            switch (st)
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
        };
        auto stageTone = [](int st)
        { return st == 2 ? Core::Flights::Tone::Warn : st == 0 ? Core::Flights::Tone::Info
                                                               : Core::Flights::Tone::Good; };
        auto countdownFor = [&](const Core::Flights::InboundInfo& x) -> std::wstring
        {
            if (x.Stage == 3)
                return (x.Estimated ? Lang::T(L"ARRIVED ABOUT ", L"ARRIVÉ VERS ") : Lang::T(L"LANDED ", L"POSÉ À ")) + FormatHHMM(x.Eta);
            double mins = (x.Eta - now) / 60.0;
            if (mins <= 0.5)
                return Lang::T(L"LANDING NOW", L"ATTERRISSAGE");
            int m = (int)std::ceil(mins);
            wchar_t b[64];
            if (m >= 60)
                swprintf_s(b, Lang::T(L"LANDS IN %dH %02dM", L"ATTERRIT DANS %d H %02d"), m / 60, m % 60);
            else if (x.Estimated)
                swprintf_s(b, Lang::T(L"LANDS IN ABOUT %d MIN", L"ATTERRIT DANS ENV. %d MIN"), m);
            else
                swprintf_s(b, Lang::T(L"LANDS IN %d MIN", L"ATTERRIT DANS %d MIN"), m);
            return b;
        };

        auto take = [&](const Core::Flights::InboundInfo* x)
        {
            h.Has = x != nullptr;
            if (x)
                h.Shown = *x;
            h.Key = key;
        };
        std::wstring status = f ? stageText(f->Stage) : L"";
        if (!h.Init)
        {
            h.Init = true;
            take(f);
            h.Alpha = 1;
            h.Rise = 0;
            h.Status = status;
            h.StatusCol = h.TimeCol = ToneColor(f ? stageTone(f->Stage) : Core::Flights::Tone::Neutral);
            h.Countdown.Set(f ? countdownFor(*f) : L"", now, cps, true);
            h.Progress = f ? (float)f->Progress : -1.f;
        }
        else if (key != h.Key)
        {
            // A different flight: fade the old one out, swap while invisible, fade the new one in.
            h.Alpha = Ease(h.Alpha, 0.f, ms.RowFade * 1.5f, dt);
            if (h.Alpha < 0.03f)
            {
                take(f);
                h.Alpha = 0;
                h.Rise = ms.EntranceRise;
                h.Status = status;
                h.PrevStatus.clear();
                h.StatusMix = 1;
                h.StatusCol = h.TimeCol = ToneColor(f ? stageTone(f->Stage) : Core::Flights::Tone::Neutral);
                h.Countdown = Typed();
                h.Countdown.Set(f ? countdownFor(*f) : L"", now, cps, false);
                h.Progress = f ? (float)f->Progress : -1.f;
            }
        }
        else
        {
            if (status != h.Status && !m_LangSwitched)
            {
                h.PrevStatus = h.Status;
                h.StatusMix = 0;
            }
            h.Status = status;
            take(f);
            h.Alpha = Ease(h.Alpha, 1.f, ms.RowFade, dt);
            h.Rise = Ease(h.Rise, 0.f, ms.RowFade, dt);
            h.Countdown.Set(f ? countdownFor(*f) : L"", now, cps, m_LangSwitched);
        }
        const Core::Flights::InboundInfo* s = h.Has ? &h.Shown : nullptr;
        Core::Flights::Tone tone = s ? stageTone(s->Stage) : Core::Flights::Tone::Neutral;
        h.StatusCol = EaseColor(h.StatusCol, ToneColor(tone), ms.ToneFade, dt);
        h.TimeCol = EaseColor(h.TimeCol, ToneColor(tone), ms.ToneFade, dt);
        h.StatusMix = Ease(h.StatusMix, 1.f, ms.TextFade, dt);
        if (!s || s->Progress < 0)
            h.Progress = -1;
        else if (h.Progress < 0)
            h.Progress = (float)s->Progress;
        else
            h.Progress = Ease(h.Progress, (float)s->Progress, ms.Progress, dt);

        Card(rc, C(m_Theme.PanelLight), C(m_Theme.Accent), 1.f, true);
        float a = h.Alpha, l = rc.left + 30, r = rc.right - 30, tp = Snap(rc.top + h.Rise);
        std::wstring home = m_Settings->Home() ? m_Settings->Home()->City : L"";
        Text(FHeroLabel, Lang::T(L"ON ITS WAY TO ", L"EN ROUTE VERS ") + home, l, tp + 40, C(m_Theme.TextDisabled, a), Align::Left, 0, 3.f);

        if (!s)
        {
            Text(FHeroDestSmall, Lang::T(L"No flights on the way", L"Aucun vol en route"), l, tp + 110, C(m_Theme.TextSoft, a));
            Text(FHeroText,
                 Lang::T(L"A flight shows up here as soon as it takes off for ", L"Un vol s'affiche ici dès qu'il décolle vers ") +
                     Core::Flights::TitleCase(home) + L".",
                 l, tp + 150, C(m_Theme.TextDisabled, a), Align::Left, r - l);
            for (const auto& t : vm.Today)
            {
                if (!t.Arrival)
                    continue;
                HLine(l, r, tp + 176, C(m_Theme.Border, 0.5f * a));
                DrawPlane({l + 10, tp + 210}, 135.f, 0.6f, C(m_Theme.Accent), false, false, a);
                Text(FHeroLabel, Lang::T(L"LAST ARRIVAL", L"DERNIÈRE ARRIVÉE"), l + 30, tp + 215, C(m_Theme.Accent, a), Align::Left, 0, 2.5f);
                Text(FHeroText,
                     t.Flight + Lang::T(L" from ", L" de ") + t.Place + L"  ·  " +
                         (t.Estimated ? Lang::T(L"about ", L"vers ") : L"") + FormatHHMM(t.Time),
                     l + 230, tp + 215, C(m_Theme.TextSoft, a), Align::Left, r - l - 230);
                break;
            }
            return;
        }

        // status pill
        D2D1_RECT_F pill{r - 178, tp + 16, r, tp + 52};
        float pulse = s->Stage == 1 ? ms.PillPulseAlpha * (0.5f + 0.5f * std::sin(TwoPi * (float)std::fmod(now, 1000.0) / ms.BreathePeriod)) : 0.f;
        m_Ctx->FillRoundedRectangle(D2D1::RoundedRect(pill, 7, 7), Br(Alpha(h.StatusCol, (0.14f + pulse * 0.5f) * a)));
        m_Ctx->DrawRoundedRectangle(D2D1::RoundedRect(Deflate(pill, 0.6f, 0.6f, 0.6f, 0.6f), 7, 7),
                                    Br(Alpha(h.StatusCol, (0.6f + pulse) * a)), 1.2f);
        float pcx = (pill.left + pill.right) / 2;
        if (h.StatusMix < 1.f && !h.PrevStatus.empty())
            Text(FPill, h.PrevStatus, pcx, tp + 39, Alpha(h.StatusCol, std::min(ms.OldTextMaxAlpha, 1.f - h.StatusMix) * a),
                 Align::Center, 0, 1.5f);
        Text(FPill, h.Status, pcx, tp + 39, Alpha(h.StatusCol, h.StatusMix * a), Align::Center, 0, 1.5f);

        // from where + touchdown time
        std::wstring from = Lang::T(L"FROM ", L"DE ") + s->FromCity;
        std::wstring time = FormatHHMM(s->Eta);
        float timeW = TextWidth(FHeroTime, time);
        float fromMax = r - l - timeW - 40;
        int fromFont = TextWidth(FHeroDest, from, 2.f) > fromMax ? FHeroDestSmall : FHeroDest;
        Text(fromFont, from, l, tp + 112, C(m_Theme.Text, a), Align::Left, fromMax, 2.f);
        Text(FHeroTime, time, r, tp + 116, C(m_Theme.Text, a), Align::Right);
        std::wstring line2 = s->Flight + (s->Aircraft.empty() ? L"" : L"  ·  " + s->Aircraft);
        Text(FHeroText, line2, l, tp + 150, C(m_Theme.TextSoft, a), Align::Left, r - l - 340);
        Text(FHeroCount, h.Countdown.Visible(now, cps), r, tp + 151, C(m_Theme.Text, a), Align::Right, 0, 1.f);
        HLine(l, r, tp + 176, C(m_Theme.Border, 0.5f * a));

        // where it is right now
        float tx = l + 34;
        std::wstring text;
        if (s->Stage == 3)
        {
            text = Lang::T(L"At ", L"À ") + Core::Flights::TitleCase(home);
        }
        else if (s->Stage == 2)
        {
            text = Lang::T(L"Below radar coverage near the strip · estimated", L"Hors couverture radar près de la piste · estimé");
        }
        else if (s->DistNm >= 0)
        {
            // passengers' units: km and km/h (feet stay - that's how altitude is said in Canada)
            int km = (int)std::lround(s->DistNm * 1.852), kmh = (int)std::lround(s->GsKt * 1.852);
            text = std::to_wstring(km) + Lang::T(L" km away", L" km") + L"  ·  " + Core::Flights::FormatAltitude(s->AltFt) + L"  ·  " +
                   std::to_wstring(kmh) + L" km/h";
        }
        DrawPlane({l + 10, tp + 210}, s->Stage == 3 ? 90.f : 45.f, 0.6f, C(m_Theme.Accent), false, false, a);
        Text(FHeroText, text, tx, tp + 215, C(s->Stage == 2 ? m_Theme.Warn : m_Theme.Text, a), Align::Left, r - tx);
        if (s->Stage < 3 && h.Progress >= 0)
        {
            float by = tp + 242, fx = tx + (r - tx) * std::clamp(h.Progress, 0.f, 1.f);
            m_Ctx->FillRoundedRectangle(D2D1::RoundedRect({tx, by - 2, r, by + 2}, 2, 2), Br(C(m_Theme.Border, a)));
            m_Ctx->FillRoundedRectangle(D2D1::RoundedRect({tx, by - 2, fx, by + 2}, 2, 2), Br(C(m_Theme.Accent, 0.9f * a)));
            m_Ctx->FillEllipse(D2D1::Ellipse({r, by}, 4, 4), Br(C(m_Theme.Accent, a)));
            DrawPlane({fx, by}, 90.f, 0.55f, C(m_Theme.Accent), true, s->Stage == 2, a);
            Text(FColhead, s->FromCity, tx, by + 20, C(m_Theme.TextDisabled, a), Align::Left, 0, 1.5f);
            Text(FColhead, home, r, by + 20, C(m_Theme.TextDisabled, a), Align::Right, 0, 1.5f);
        }

        // when it left, and how fresh the position is
        float wy = tp + 292;
        if (s->Left > 0)
            Text(FHeroLabel, Lang::T(L"LEFT ", L"PARTI DE ") + s->FromCity + Lang::T(L" AROUND ", L" VERS ") + FormatHHMM(s->Left), l, wy,
                 C(m_Theme.TextDisabled, a), Align::Left, 0, 2.5f);
        if (s->Stage == 2 && s->LastSeen > 0) // only worth saying when the position is an estimate
            Text(FHeroLabel, Lang::T(L"LAST SEEN ", L"DERNIÈRE POSITION ") + FormatHHMM(s->LastSeen), r, wy, C(m_Theme.TextSoft, a),
                 Align::Right, 0, 2.f);
    }

    // WEATHER ───────────────────────────────────────────────
    //  SUDBURY          NORTH BAY        TIMMINS          TORONTO
    //  [icon] 3°        [icon] 1°  ...   (condition, wind)
    void Scene::DrawWeatherCard(D2D1_RECT_F rc, const FrameInput& in)
    {
        const auto& wx = *in.Weather;
        SectionBreak(Lang::T(L"WEATHER", L"MÉTÉO"), rc.left + 4, rc.right - 4, rc.top + 20);
        size_t n = std::min<size_t>(wx.size(), 4);
        if (n == 0)
            return;
        float top = rc.top + 36, w = (rc.right - rc.left) / n;
        for (size_t i = 0; i < n; ++i)
        {
            const Core::Weather::Metar& m = wx[i];
            float x = rc.left + i * w + (i ? 18.f : 4.f), tw = w - 22;
            if (i)
            {
                float vx = Snap(rc.left + i * w);
                m_Ctx->FillRectangle({vx, top + 6, vx + 96.f / m_Dpi, rc.bottom - 4}, Br(C(m_Theme.Border, 0.5f)));
            }
            Text(FHeroLabel, m.Place, x, top + 18, C(m_Theme.TextSoft), Align::Left, tw, 2.f);
            DrawIcon(UI::Icons::WeatherIcon(m.Wx, m.Cover, IsDay(m, in.Now)), {x + 18, top + 50}, 36, C(m_Theme.Text));
            std::wstring temp = L"—";
            if (m.TempC > -200)
            {
                int t = (int)std::lround(m.TempC);
                temp = (t < 0 ? std::wstring(L"−") : std::wstring()) + std::to_wstring(std::abs(t)) + L"°";
            }
            float tx = x + 46;
            float tWidth = Text(FHeroDestSmall, temp, tx, top + 62, C(m_Theme.Text)).width;
            float wxx = tx + tWidth + 12;
            if (m.WindKt == 0)
            {
                Text(FOverText, Lang::T(L"calm", L"calme"), wxx, top + 60, C(m_Theme.TextSoft));
            }
            else if (m.WindKt > 0)
            {
                int kmh = (int)std::lround(m.WindKt * 1.852), gust = m.GustKt > 0 ? (int)std::lround(m.GustKt * 1.852) : 0;
                if (m.WindDir >= 0)
                {
                    DrawIcon(UI::Icons::Icon::WindArrow, {wxx + 6, top + 54}, 12, C(m_Theme.TextSoft), (float)m.WindDir + 180.f);
                    wxx += 16;
                }
                Text(FOverText, std::to_wstring(kmh) + (gust > kmh ? L"–" + std::to_wstring(gust) : L"") + L" km/h", wxx, top + 60,
                     C(m_Theme.TextSoft), Align::Left, x + tw - wxx);
            }
            const std::wstring& cond = Cond(m);
            if (!cond.empty())
                Text(FOverText, Lang::Fr() ? Lang::SentenceCase(cond) : Core::Flights::TitleCase(cond), x, top + 88, C(m_Theme.TextSoft), Align::Left, tw);
        }
    }

    // TODAY ─────────────────────────────────────────────────
    // [✈] PAG 4330   from North Bay                      arrived about 10:22
    float Scene::DrawToday(float top, float bottom, const FrameInput& in)
    {
        const auto& list = in.Vm->Today;
        const float rowH = 44;
        float x0 = m_BoardRect.left + 24, x1 = m_BoardRect.right - 24, w = x1 - x0;
        size_t fit = (size_t)std::max(0.f, std::floor((bottom - top - 36) / rowH));
        if (fit == 0)
            return top;
        float t = Snap(top);
        SectionBreak(Lang::T(L"TODAY", L"AUJOURD'HUI"), x0 + 4, x1 - 4, t + 20);
        if (list.empty())
        {
            Text(FOverText, Lang::T(L"Nothing has landed or left yet today.", L"Rien n'a encore atterri ni décollé aujourd'hui."),
                 x0 + 4, t + 64, C(m_Theme.TextDisabled), Align::Left, w);
            return t + 84;
        }
        size_t n = std::min(fit, list.size());
        for (size_t k = 0; k < n; ++k)
        {
            const Core::Flights::TodayItem& it = list[k];
            float y = t + 36 + k * rowH, base = y + 28;
            DrawPlane({x0 + 14, y + 22}, it.Arrival ? 135.f : 45.f, 0.5f, C(m_Theme.TextSoft), false, false);
            Text(FOverTitle, it.Flight, x0 + 36, base, C(m_Theme.Text), Align::Left, w * 0.2f);
            Text(FOverText, (it.Arrival ? Lang::T(L"from ", L"de ") : Lang::T(L"to ", L"vers ")) + it.Place, x0 + w * 0.24f, base,
                 C(m_Theme.TextSoft), Align::Left, w * 0.38f);
            std::wstring when = it.Arrival ? (it.Estimated ? Lang::T(L"arrived about ", L"arrivé vers ") : Lang::T(L"landed ", L"posé à "))
                                           : (it.Estimated ? Lang::T(L"left about ", L"parti vers ") : Lang::T(L"left ", L"parti à "));
            Text(FOverText, when + FormatHHMM(it.Time), x1 - 4, base, C(m_Theme.TextSoft), Align::Right);
            HLine(x0, x1, y + rowH - 1, C(m_Theme.Border, 0.5f));
        }
        return t + 36 + n * rowH + 18;
    }

    float Scene::DrawOverhead(float top, float bottom, const FrameInput& in, float dt)
    {
        const UI::Style::BoardStyle& bs = m_Style.Board;
        const UI::Style::MotionStyle& ms = m_Style.Motion;
        const auto& list = in.Vm->Overhead;
        float x0 = m_BoardRect.left + 24, x1 = m_BoardRect.right - 24, w = x1 - x0;
        size_t fit = (size_t)std::max(0.f, std::floor((bottom - top - 36) / bs.OverheadRow));
        size_t show = std::min(fit, list.size());
        m_OverTop = m_OverheadPrimed ? Ease(m_OverTop, top, ms.RowGlide, dt) : top;

        for (auto& kv : m_Overhead)
            kv.second.Alive = false;
        for (size_t i = 0; i < show; ++i)
        {
            OverAnim& o = m_Overhead[list[i].Hex];
            float ty = 36 + i * bs.OverheadRow;
            if (!o.Init)
            {
                o.Init = true;
                o.Y = ty;
                o.Alpha = m_OverheadPrimed ? 0.f : 1.f;
            }
            o.Item = list[i];
            o.Alive = true;
            o.Y = Ease(o.Y, ty, ms.RowGlide, dt);
            o.Alpha = Ease(o.Alpha, 1.f, ms.RowFade, dt);
        }
        for (auto it = m_Overhead.begin(); it != m_Overhead.end();)
        {
            if (!it->second.Alive)
            {
                it->second.Alpha = Ease(it->second.Alpha, 0.f, ms.RowFade, dt);
                if (it->second.Alpha < 0.01f)
                {
                    it = m_Overhead.erase(it);
                    continue;
                }
            }
            ++it;
        }
        m_OverheadPrimed = true;
        if (fit == 0)
            return 0;

        float t = Snap(m_OverTop);
        SectionBreak(Lang::T(L"OVERHEAD NOW", L"EN SURVOL"), x0 + 4, x1 - 4, t + 20,
                     Lang::T(L"LIVE  ·  WITHIN ", L"EN DIRECT  ·  RAYON DE ") + std::to_wstring((int)m_Settings->OverheadNm) + L" NM");
        if (m_Overhead.empty())
        {
            Text(FOverText,
                 Lang::T(L"Quiet skies right now — aircraft passing within ", L"Ciel calme pour l'instant — les avions à moins de ") +
                     std::to_wstring((int)m_Settings->OverheadNm) + Lang::T(L" NM show up here", L" NM s'affichent ici"),
                 x0 + 4, t + 64, C(m_Theme.TextDisabled), Align::Left, w);
            return 80;
        }
        m_Ctx->PushAxisAlignedClip({m_BoardRect.left, t + 32, m_BoardRect.right, bottom}, D2D1_ANTIALIAS_MODE_ALIASED);
        for (const auto& kv : m_Overhead)
        {
            const OverAnim& o = kv.second;
            const Core::Flights::OverheadItem& it = o.Item;
            float y = Snap(t + o.Y), a = o.Alpha;
            std::string digits = it.Callsign.substr(std::min<size_t>(3, it.Callsign.size()));
            std::wstring title = it.Airline.empty() ? Core::Flights::FormatIdent(it.Callsign) : it.Airline + L" " + Widen(digits);
            std::wstring mid = it.Route.empty() ? it.Type : it.Route;
            std::wstring right = Core::Flights::FormatAltitude(it.AltFt) + L"  ·  " + std::to_wstring((int)std::lround(it.DistNm)) +
                                 L" NM " + it.Dir;
            DrawPlane({x0 + 14, y + 23}, 45.f, 0.5f, C(m_Theme.TextDisabled), false, false, a);
            Text(FOverTitle, title, x0 + 34, y + 29, C(m_Theme.Text, a), Align::Left, w * 0.36f);
            Text(FOverText, mid, x0 + w * 0.42f, y + 29, C(m_Theme.TextSoft, a), Align::Left, w * 0.34f);
            Text(FOverText, right, x1 - 4, y + 29, C(m_Theme.TextDisabled, a), Align::Right);
            HLine(x0, x1, y + bs.OverheadRow - 1, C(m_Theme.Border, 0.5f * a));
        }
        m_Ctx->PopAxisAlignedClip();
        return 36 + show * bs.OverheadRow;
    }

    void Scene::DrawMapAlerts(const FrameInput& in)
    {
        if (!in.Alerts)
            return;
        std::unordered_set<std::string> live;
        for (const auto& w : *in.Alerts)
        {
            live.insert(w.Id);
            auto& geo = m_AlertGeo[w.Id];
            if (!geo)
            {
                if (FAILED(m_Renderer->Factory()->CreatePathGeometry(&geo)))
                    continue;
                ComPtr<ID2D1GeometrySink> sk;
                geo->Open(&sk);
                sk->SetFillMode(D2D1_FILL_MODE_WINDING);
                for (const auto& ring : w.Rings)
                {
                    if (ring.size() < 3)
                        continue;
                    sk->BeginFigure(P(ring[0]), D2D1_FIGURE_BEGIN_FILLED);
                    for (size_t i = 1; i < ring.size(); ++i)
                        sk->AddLine(P(ring[i]));
                    sk->EndFigure(D2D1_FIGURE_END_CLOSED);
                }
                sk->Close();
            }
            uint32_t col = w.Colour == "red" ? m_Theme.Bad : w.Colour == "orange" ? m_Theme.Orange
                                                         : w.Colour == "yellow"   ? m_Theme.Warn
                                                                                  : m_Theme.Info;
            m_Ctx->FillGeometry(geo.Get(), Br(C(col, 0.10f)));
            m_Ctx->DrawGeometry(geo.Get(), Br(C(col, 0.45f)), 1.2f, m_DashStroke.Get());
        }
        for (auto it = m_AlertGeo.begin(); it != m_AlertGeo.end();)
        {
            if (!live.count(it->first))
                it = m_AlertGeo.erase(it);
            else
                ++it;
        }
    }

    void Scene::DrawBoard(const FrameInput& in, float dt)
    {
        const UI::Style::BoardStyle& bs = m_Style.Board;
        const UI::Style::MotionStyle& ms = m_Style.Motion;
        D2D1_RECT_F b = m_BoardRect;
        float bb = b.bottom < m_Height - 1 ? b.bottom : b.bottom + 4; // stop at the roads band when there is one
        m_Ctx->FillRectangle({b.left, b.top, b.right + 4, bb}, Br(C(m_Theme.Panel)));
        m_ShadowBrush->SetStartPoint({b.left - 26, 0});
        m_ShadowBrush->SetEndPoint({b.left, 0});
        m_Ctx->FillRectangle({b.left - 26, b.top, b.left, bb}, m_ShadowBrush.Get());
        m_Ctx->FillRectangle({b.left, b.top, b.left + 96.f / m_Dpi, bb}, Br(C(m_Theme.Border)));
        if (!in.Vm)
            return;
        const Core::Flights::ViewModel& vm = *in.Vm;
        double now = in.Now;
        float cps = ms.TypeCharsPerSec;
        float x0 = b.left + 24, x1 = b.right - 24;
        m_Notice.Set(vm.Notice, now, cps, !m_BoardPrimed);
        float bottom = m_BoardRect.bottom - 14 - (vm.Notice.empty() ? 0.f : 62.f);

        // ---- 1. weather alerts that cover the mine or a destination (Environment Canada)
        std::vector<Core::Extras::WeatherAlert> relevant;
        if (in.Alerts)
            for (const auto& w : *in.Alerts)
                if (!w.Airports.empty())
                    relevant.push_back(w);
        if (!relevant.empty())
            m_AlertShown = relevant;
        float alertTarget = relevant.empty() ? 0.f : 60.f + 16.f;
        m_AlertH = m_BoardPrimed ? Ease(m_AlertH, alertTarget, ms.RowGlide, dt) : alertTarget;
        m_AlertAlpha = m_BoardPrimed ? Ease(m_AlertAlpha, relevant.empty() ? 0.f : 1.f, ms.RowFade, dt) : (relevant.empty() ? 0.f : 1.f);
        float y = b.top + 16;
        if (m_AlertAlpha > 0.01f)
            DrawAlertStrip({x0, y, x1, y + 60}, now, m_AlertAlpha);
        y += m_AlertH;

        // ---- 2. on its way to the mine (live): from where, and when it touches down
        // The card is shorter when nothing is on the way (and glides between the two).
        bool lastIn = std::any_of(vm.Today.begin(), vm.Today.end(), [](const Core::Flights::TodayItem& t)
                                  { return t.Arrival; });
        float heroTarget = !vm.Inbound.empty() ? bs.HeroHeight : lastIn ? 250.f
                                                                        : 186.f;
        m_HeroH = m_BoardPrimed ? Ease(m_HeroH, heroTarget, ms.RowGlide, dt) : heroTarget;
        DrawInbound({x0, y, x1, y + Snap(m_HeroH)}, in, dt);
        y += m_HeroH + 20;

        // a second flight on its way at the same time (rare)
        for (size_t i = 1; i < vm.Inbound.size() && i < 3; ++i)
        {
            const Core::Flights::InboundInfo& f = vm.Inbound[i];
            if (f.Stage == 3)
                continue;
            float base = Snap(y) + 22;
            DrawPlane({x0 + 14, base - 6}, 135.f, 0.5f, C(m_Theme.Accent), false, false);
            Text(FOverTitle, f.Flight, x0 + 36, base, C(m_Theme.Text));
            Text(FOverText, Lang::T(L"also on its way from ", L"aussi en route de ") + Core::Flights::TitleCase(f.FromCity), x0 + 150, base,
                 C(m_Theme.TextSoft), Align::Left, x1 - x0 - 330);
            int m = (int)std::ceil(std::max(0.0, (f.Eta - now) / 60.0));
            Text(FOverText, Lang::T(L"lands ", L"atterrit ") + FormatHHMM(f.Eta) + L"  ·  " + std::to_wstring(m) + L" MIN", x1 - 4, base,
                 C(m_Theme.Text), Align::Right);
            HLine(x0, x1, base + 16, C(m_Theme.Border, 0.5f));
            y += 40;
        }

        // ---- 3. later today: scheduled departures (only when schedule.json lists flights)
        std::vector<const Core::Flights::BoardRow*> later;
        for (const auto& r : vm.Departures)
            if (!r.Done && !r.Unscheduled)
                later.push_back(&r);
        size_t cap = (size_t)std::max(0.f, std::floor((bottom - y - 34) / bs.RowHeight));
        size_t show = std::min(later.size(), cap);
        float listTop = y + 34;
        m_LaterTop = m_BoardPrimed ? Ease(m_LaterTop, listTop, ms.RowGlide, dt) : listTop;
        m_RowsTop[0] = m_LaterTop;
        for (auto& kv : m_Rows)
            kv.second.Alive = false;
        for (size_t i = 0; i < show; ++i)
        {
            const Core::Flights::BoardRow& r = *later[i];
            RowAnim& ra = m_Rows[r.Key];
            float ty = i * bs.RowHeight;
            if (!ra.Init)
            {
                ra.Init = true;
                ra.Y = ty;
                ra.Alpha = m_BoardPrimed ? 0.f : 1.f;
                ra.Rise = m_BoardPrimed ? ms.EntranceRise : 0.f;
                ra.StatusCol = ToneColor(r.StatusTone);
                ra.EstCol = ToneColor(r.EstTone);
                ra.Progress = (float)r.Progress;
                ra.Phase = Hash01(r.Key) * TwoPi;
                ra.Delta.Set(r.Delta, now, cps, !m_BoardPrimed);
            }
            else
            {
                if (r.Status != ra.Row.Status && !m_LangSwitched)
                {
                    ra.PrevStatus = ra.Row.Status;
                    ra.StatusMix = 0;
                }
                if (r.Est != ra.Row.Est)
                {
                    ra.PrevEst = ra.Row.Est;
                    ra.EstMix = 0;
                }
                ra.Delta.Set(r.Delta, now, cps, m_LangSwitched);
            }
            ra.Row = r;
            ra.Section = 0;
            ra.TargetY = ty;
            ra.Alive = true;
        }
        for (auto it = m_Rows.begin(); it != m_Rows.end();)
        {
            RowAnim& ra = it->second;
            if (ra.Alive)
            {
                ra.Y = Ease(ra.Y, ra.TargetY, ms.RowGlide, dt);
                ra.Alpha = Ease(ra.Alpha, 1.f, ms.RowFade, dt);
                ra.Rise = Ease(ra.Rise, 0.f, ms.RowFade, dt);
                ra.StatusCol = EaseColor(ra.StatusCol, ToneColor(ra.Row.StatusTone), ms.ToneFade, dt);
                ra.EstCol = EaseColor(ra.EstCol, ToneColor(ra.Row.EstTone), ms.ToneFade, dt);
                ra.StatusMix = Ease(ra.StatusMix, 1.f, ms.TextFade, dt);
                ra.EstMix = Ease(ra.EstMix, 1.f, ms.TextFade, dt);
                if (ra.Row.Progress < 0)
                    ra.Progress = -1;
                else if (ra.Progress < 0)
                    ra.Progress = (float)ra.Row.Progress;
                else
                    ra.Progress = Ease(ra.Progress, (float)ra.Row.Progress, ms.Progress, dt);
            }
            else
            {
                ra.Alpha = Ease(ra.Alpha, 0.f, ms.RowFade, dt);
                if (ra.Alpha < 0.01f || !m_BoardPrimed)
                {
                    it = m_Rows.erase(it);
                    continue;
                }
            }
            ++it;
        }
        if (show > 0 || !m_Rows.empty())
        {
            Cols c = BoardCols(m_BoardRect, bs.SideInset);
            float lt = Snap(m_LaterTop - 34);
            SectionBreak(Lang::T(L"LATER TODAY", L"PLUS TARD AUJOURD'HUI"), x0 + 4, c.X0 + c.SchedX - 8, lt + 20);
            Text(FColhead, Lang::T(L"SCHED", L"PRÉVU"), c.X0 + c.SchedX, lt + 20, C(m_Theme.TextDisabled), Align::Left, 0, 2.f);
            Text(FColhead, Lang::T(L"EST", L"ESTIMÉ"), c.X0 + c.EstX, lt + 20, C(m_Theme.TextDisabled), Align::Left, 0, 2.f);
            Text(FColhead, Lang::T(L"STATUS", L"STATUT"), c.X0 + c.StatusX, lt + 20, C(m_Theme.TextDisabled), Align::Left, 0, 2.f);
            m_Ctx->PushAxisAlignedClip({b.left + 1, m_LaterTop, b.right, bottom}, D2D1_ANTIALIAS_MODE_ALIASED);
            for (const auto& kv : m_Rows)
                DrawRow(kv.second, now);
            m_Ctx->PopAxisAlignedClip();
            y = listTop + show * bs.RowHeight + 18;
        }

        // ---- 4. what's coming up on the next days, in whatever room is left
        size_t fitUp = (size_t)std::max(0.f, std::floor((bottom - y - 36) / bs.OverheadRow));
        if (!vm.Upcoming.empty() && fitUp > 0)
        {
            float rowH = bs.OverheadRow;
            size_t n = std::min(vm.Upcoming.size(), std::min<size_t>(fitUp, 6));
            float t = Snap(y);
            float w = x1 - x0;
            SectionBreak(Lang::T(L"COMING UP", L"À VENIR"), x0 + 4, x1 - 4, t + 20,
                         Lang::T(L"DEPARTURES FROM ", L"DÉPARTS DE ") + (m_Settings->Home() ? m_Settings->Home()->City : std::wstring()));
            for (size_t i = 0; i < n; ++i)
            {
                const auto& u = vm.Upcoming[i];
                float ry = t + 36 + i * rowH;
                Text(FOverText, u.Day, x0 + 4, ry + 29, C(m_Theme.TextDisabled), Align::Left, w * 0.2f, 1.5f);
                Text(FOverTitle, FormatHHMM(u.Dep), x0 + w * 0.21f, ry + 29, C(m_Theme.Text));
                Text(FOverText, u.Flight, x0 + w * 0.32f, ry + 29, C(m_Theme.TextSoft));
                Text(FOverTitle, u.Dest, x0 + w * 0.47f, ry + 29, C(m_Theme.Text), Align::Left, w * 0.53f);
                HLine(x0, x1, ry + rowH - 1, C(m_Theme.Border, 0.5f));
            }
            y = t + 36 + n * rowH + 18;
        }

        // ---- 5. weather where people are going (anchored to the bottom), today's log above it
        float wxTop = bottom;
        if (in.Weather && !in.Weather->empty())
        {
            wxTop = Snap(bottom - 132);
            DrawWeatherCard({x0, wxTop, x1, bottom}, in);
        }
        y = DrawToday(y, wxTop - 12, in);

        // ---- 6. overhead now: real airliners passing over, filling the space that's left
        if (m_Settings->ShowOtherTraffic)
            DrawOverhead(y, bottom, in, dt);

        if (!vm.Notice.empty())
        {
            D2D1_RECT_F rc{b.left + 22, b.bottom - 14 - 52, b.right - 22, b.bottom - 14};
            Card(rc, C(m_Theme.PanelLight), C(m_Theme.Accent), 1.f, false);
            Text(FNotice, m_Notice.Visible(now, cps), rc.left + 22, (rc.top + rc.bottom) / 2 + 6, C(m_Theme.TextSoft), Align::Left,
                 rc.right - rc.left - 40);
        }
        m_BoardPrimed = true;
    }
}
