#include "View/Board/Scene.h"

#include <unordered_set>

namespace View::Board
{

using D2D1::Matrix3x2F;

namespace {

D2D1_COLOR_F C(uint32_t rgb, float a = 1.f) { return D2D1::ColorF(rgb, a); }

D2D1_COLOR_F Alpha(D2D1_COLOR_F c, float a) {
    c.a *= a;
    return c;
}

// Frame-rate independent glide toward a target; ~95% there after 3/speed seconds.
float Ease(float v, float target, float speed, float dt) {
    float r = v + (target - v) * (1.f - std::exp(-speed * dt));
    return std::fabs(r - target) < 0.02f ? target : r;  // snap the last fraction
}

D2D1_COLOR_F Mix(D2D1_COLOR_F a, D2D1_COLOR_F b, float k) {
    return {a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k, 1.f};
}

D2D1_COLOR_F EaseColor(D2D1_COLOR_F c, D2D1_COLOR_F t, float speed, float dt) {
    float k = 1.f - std::exp(-speed * dt);
    return {c.r + (t.r - c.r) * k, c.g + (t.g - c.g) * k, c.b + (t.b - c.b) * k, c.a + (t.a - c.a) * k};
}

float Hash01(const std::string& s) {
    uint32_t h = 2166136261u;
    for (char c : s) h = (h ^ (uint8_t)c) * 16777619u;
    return (h % 10000) / 10000.f;
}

bool Overlaps(const D2D1_RECT_F& a, const D2D1_RECT_F& b, float pad = 0) {
    return !(a.right + pad <= b.left || b.right + pad <= a.left || a.bottom + pad <= b.top || b.bottom + pad <= a.top);
}

bool Inside(const D2D1_RECT_F& outer, const D2D1_RECT_F& r) {
    return r.left >= outer.left && r.right <= outer.right && r.top >= outer.top && r.bottom <= outer.bottom;
}

D2D1_RECT_F Deflate(D2D1_RECT_F r, float l, float t, float rr, float b) { return {r.left + l, r.top + t, r.right - rr, r.bottom - b}; }

const wchar_t* Compass(int deg) { return Lang::Compass8((int)std::floor((deg + 22.5) / 45.0)); }

constexpr float kTwoPi = 6.2831853f;

}  // namespace

// ====================================================================== typewriter

void Scene::Typed::Set(const std::wstring& t, double now, float cps, bool instant) {
    if (t == text && (keep > 0 || start > 0 || t.empty())) return;
    int visible = text.empty() ? 0 : Count(now, cps);
    int k = 0;
    size_t lim = std::min(text.size(), t.size());
    while (k < (int)lim && text[k] == t[k]) ++k;
    keep = instant ? (int)t.size() : std::min(k, visible);
    text = t;
    start = now;
}

int Scene::Typed::Count(double now, float cps) const {
    int n = keep + (int)std::floor(std::max(0.0, now - start) * cps);
    return std::clamp(n, 0, (int)text.size());
}

// ====================================================================== setup

bool Scene::Init(App::Renderer* r, const Core::Config::Settings* s, const Core::Map::MapData* map) {
    renderer_ = r;
    settings_ = s;
    map_ = map;
    proj_.Init(47.0, -80.0, 44.5, 49.5);
    if (!CreateFonts()) return false;
    if (!icons_.Init(renderer_->Factory())) Log(L"icons could not be built");

    auto f = renderer_->Factory();
    const float dash[] = {3.f, 3.f};
    const float dashFine[] = {2.f, 2.f};
    const float dots[] = {0.01f, 2.4f};
    f->CreateStrokeStyle(D2D1::StrokeStyleProperties1(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT,
                                                      D2D1_LINE_JOIN_ROUND, 10.f, D2D1_DASH_STYLE_CUSTOM, 0.f),
                         dash, 2, &dashStroke_);
    f->CreateStrokeStyle(D2D1::StrokeStyleProperties1(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                                      D2D1_LINE_JOIN_ROUND, 10.f, D2D1_DASH_STYLE_CUSTOM, 0.f),
                         dots, 2, &dotStroke_);
    f->CreateStrokeStyle(D2D1::StrokeStyleProperties1(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                                      D2D1_LINE_JOIN_ROUND),
                         nullptr, 0, &roundStroke_);
    f->CreateStrokeStyle(D2D1::StrokeStyleProperties1(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                                      D2D1_LINE_JOIN_ROUND, 10.f, D2D1_DASH_STYLE_SOLID, 0.f,
                                                      D2D1_STROKE_TRANSFORM_TYPE_FIXED),
                         nullptr, 0, &fixedStroke_);
    f->CreateStrokeStyle(D2D1::StrokeStyleProperties1(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT,
                                                      D2D1_LINE_JOIN_ROUND, 10.f, D2D1_DASH_STYLE_CUSTOM, 0.f,
                                                      D2D1_STROKE_TRANSFORM_TYPE_FIXED),
                         dashFine, 2, &fixedDashStroke_);
    plane_ = PlaneGeometry();
    return plane_ != nullptr;
}

void Scene::SetStyle(const UI::Style::Style& st) {
    style_ = st;
    basemap_.Reset();  // map colours may have changed
    tickFade_.Reset();
    layoutW_ = 0;      // sizes may have changed
}

void Scene::PushToast(const std::wstring& text, const std::wstring& textFr, Core::Flights::Tone tone, Core::Flights::EventKind kind, double now) {
    for (auto& t : toasts_) {
        if (!t.dying && t.text == text) {
            ++t.count;     // duplicates merge into one card with a count badge
            t.holdFrom = now;  // and the reading time starts over
            return;
        }
    }
    Toast t;
    t.text = text;
    t.textFr = textFr;
    t.tone = tone;
    t.kind = kind;
    t.holdFrom = now;
    toasts_.insert(toasts_.begin(), t);  // newest on top
    if (toasts_.size() > 12) toasts_.pop_back();
}

bool Scene::CreateFonts() {
    auto dw = renderer_->DWrite();
    ComPtr<IDWriteFontCollection> sys;
    dw->GetSystemFontCollection(&sys);
    UINT32 idx = 0;
    BOOL exists = FALSE;
    if (sys) sys->FindFamilyName(L"Bahnschrift", &idx, &exists);
    const wchar_t* main = exists ? L"Bahnschrift" : L"Segoe UI";
    if (!exists) Log(L"Bahnschrift font not found; using Segoe UI");

    struct Def {
        const wchar_t* family;
        DWRITE_FONT_WEIGHT weight;
        DWRITE_FONT_STYLE style;
        float size;
    };
    const auto SB = DWRITE_FONT_WEIGHT_SEMI_BOLD, RG = DWRITE_FONT_WEIGHT_REGULAR, SL = DWRITE_FONT_WEIGHT_SEMI_LIGHT;
    const auto N = DWRITE_FONT_STYLE_NORMAL;
    const Def defs[F_COUNT] = {
        {main, SB, N, 30},  // F_TITLE
        {main, RG, N, 14},  // F_SUBTITLE
        {main, SL, N, 54},  // F_CLOCK
        {main, RG, N, 14},  // F_DATE
        {main, SB, N, 13},  // F_WX_PLACE
        {main, SB, N, 26},  // F_WX_TEMP
        {main, RG, N, 14},  // F_WX_TEXT
        {main, SB, N, 22},  // F_SECTION
        {main, RG, N, 13},  // F_COLHEAD
        {main, SB, N, 26},  // F_FLIGHT
        {main, RG, N, 15},  // F_SUB
        {main, SB, N, 22},  // F_PLACE
        {main, RG, N, 14},  // F_PLACESUB
        {main, SB, N, 26},  // F_TIME
        {main, SB, N, 14},  // F_DELTA
        {main, SB, N, 14},  // F_PILL
        {main, RG, N, 13},  // F_MAP_PLACE
        {L"Segoe UI", RG, DWRITE_FONT_STYLE_ITALIC, 14},  // F_MAP_WATER
        {main, SL, N, 17},  // F_MAP_REGION
        {main, SB, N, 16},  // F_AIRPORT
        {main, SB, N, 18},  // F_AIRPORT_HOME
        {main, RG, N, 13},  // F_AIRPORT_CODE
        {main, SB, N, 17},  // F_PLANE
        {main, RG, N, 14},  // F_PLANE_SMALL
        {main, RG, N, 14},  // F_LEGEND
        {main, RG, N, 14},  // F_FOOT
        {main, RG, N, 17},  // F_NOTICE
        {main, RG, N, 16},  // F_EMPTY
        {main, RG, N, 16},  // F_TOAST
        {main, SB, N, 13},  // F_BADGE
        {main, SB, N, 18},  // F_PLACE_SMALL (long multi-stop destinations)
        {main, SB, N, 13},  // F_HERO_LABEL
        {main, SB, N, 46},  // F_HERO_DEST
        {main, SB, N, 32},  // F_HERO_DEST_SMALL
        {main, SL, N, 64},  // F_HERO_TIME
        {main, RG, N, 19},  // F_HERO_TEXT
        {main, SB, N, 22},  // F_HERO_COUNT
        {main, SB, N, 17},  // F_OVER_TITLE
        {main, RG, N, 15},  // F_OVER_TEXT
        {main, SB, N, 19},  // F_ALERT_TITLE
        {main, SL, N, 200}, // F_NIGHT_CLOCK
        {main, SB, N, 20},  // F_NIGHT_DATE
    };
    for (int i = 0; i < F_COUNT; ++i) {
        if (FAILED(dw->CreateTextFormat(defs[i].family, nullptr, defs[i].weight, defs[i].style,
                                        DWRITE_FONT_STRETCH_NORMAL, defs[i].size, L"en-ca", &fonts_[i])))
            return false;
        fonts_[i]->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        dw->CreateEllipsisTrimmingSign(fonts_[i].Get(), &ellipsis_[i]);
    }
    return true;
}

bool Scene::CreateDeviceResources() {
    ctx_ = renderer_->Context();
    if (FAILED(ctx_->CreateSolidColorBrush(C(0xFFFFFF), &brush_))) return false;
    D2D1_GRADIENT_STOP stops[2] = {{0.f, C(theme_.shadow, 0.f)}, {1.f, C(theme_.shadow, 0.45f)}};
    ComPtr<ID2D1GradientStopCollection> coll;
    ctx_->CreateGradientStopCollection(stops, 2, &coll);
    ctx_->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0, 0}, {1, 0}), coll.Get(), &shadowBrush_);
    basemap_.Reset();
    deviceReady_ = true;
    return true;
}

void Scene::ReleaseDeviceResources() {
    brush_.Reset();
    shadowBrush_.Reset();
    basemap_.Reset();
    planeFill_.Reset();
    planeOutline_.Reset();
    ctx1_.Reset();
    snap_.Reset();
    fadeAlpha_ = 0;
    camBitmaps_.clear();
    tickFade_.Reset();
    iconMesh_.clear();
    routes_.clear();
    realizedDpi_ = 0;
    deviceReady_ = false;
}

ComPtr<ID2D1PathGeometry> Scene::PlaneGeometry() {
    // Top-down airliner silhouette, nose pointing up (-y), roughly 28 x 29 DIPs.
    const D2D1_POINT_2F right[] = {{2.1f, -4.0f}, {14.0f, 2.2f}, {14.0f, 4.6f}, {2.1f, 1.8f},
                                   {1.6f, 9.2f},  {5.6f, 12.0f}, {5.6f, 13.8f}, {0.0f, 12.6f}};
    ComPtr<ID2D1PathGeometry> g;
    if (FAILED(renderer_->Factory()->CreatePathGeometry(&g))) return nullptr;
    ComPtr<ID2D1GeometrySink> sink;
    g->Open(&sink);
    sink->BeginFigure({0.f, -15.f}, D2D1_FIGURE_BEGIN_FILLED);
    sink->AddBezier(D2D1::BezierSegment({1.3f, -15.f}, {2.1f, -13.6f}, {2.1f, -11.5f}));
    sink->AddLines(right, ARRAYSIZE(right));
    for (int i = ARRAYSIZE(right) - 2; i >= 0; --i) sink->AddLine({-right[i].x, right[i].y});
    sink->AddLine({-2.1f, -11.5f});
    sink->AddBezier(D2D1::BezierSegment({-2.1f, -13.6f}, {-1.3f, -15.f}, {0.f, -15.f}));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    sink->Close();
    return g;
}

// ====================================================================== text helpers

ID2D1SolidColorBrush* Scene::Br(D2D1_COLOR_F c) {
    brush_->SetColor(c);
    return brush_.Get();
}

D2D1_COLOR_F Scene::ToneColor(Core::Flights::Tone t) const {
    switch (t) {
        case Core::Flights::Tone::Good: return C(theme_.good);
        case Core::Flights::Tone::Early: return C(theme_.early);
        case Core::Flights::Tone::Warn: return C(theme_.warn);
        case Core::Flights::Tone::Bad: return C(theme_.bad);
        case Core::Flights::Tone::Info: return C(theme_.info);
        case Core::Flights::Tone::Muted: return C(theme_.textDisabled);
        case Core::Flights::Tone::Accent: return C(theme_.accent);
        default: return C(theme_.textSoft);
    }
}

float Scene::Snap(float v) const {
    float k = dpi_ / 96.f;
    return std::round(v * k) / k;
}

// 1-device-pixel line sitting exactly on the pixel grid (never blurred across two rows).
void Scene::HLine(float x0, float x1, float y, D2D1_COLOR_F c) {
    float k = dpi_ / 96.f;
    float y0 = std::floor(y * k) / k;
    float h = std::max(1.f, std::round(k)) / k;
    ctx_->FillRectangle({Snap(x0), y0, Snap(x1), y0 + h}, Br(c));
}

void Scene::LeftAccent(D2D1_RECT_F card, float radius, float thickness, D2D1_COLOR_F color) {
    float h = card.bottom - card.top;
    if (h <= 0 || thickness <= 0 || color.a <= 0.003f) return;
    radius = std::min(radius, h * 0.5f);
    wchar_t key[64];
    swprintf_s(key, L"%.2f|%.2f|%.2f", h, radius, thickness);
    ComPtr<ID2D1PathGeometry>& geo = accentGeo_[key];
    if (!geo) {
        // A band of `thickness` that runs down the card's left edge and wraps both rounded
        // corners with it: the card outline minus the same outline pulled in by `thickness`,
        // kept up to where the corner arcs meet the straight top and bottom edges. Outer and
        // inner arcs share a centre, so the bar bends with the card and ends cleanly.
        auto f = renderer_->Factory();
        float w = radius * 4.f + thickness * 2.f;
        float ri = std::max(0.f, radius - thickness);
        float reach = std::max(radius, thickness);
        ComPtr<ID2D1RoundedRectangleGeometry> outer, inner;
        ComPtr<ID2D1RectangleGeometry> strip;
        ComPtr<ID2D1PathGeometry> band;
        if (FAILED(f->CreateRoundedRectangleGeometry(D2D1::RoundedRect({0, 0, w, h}, radius, radius), &outer)) ||
            FAILED(f->CreateRoundedRectangleGeometry(D2D1::RoundedRect({thickness, thickness, w + thickness, h - thickness}, ri, ri), &inner)) ||
            FAILED(f->CreateRectangleGeometry({0, 0, reach, h}, &strip)) || FAILED(f->CreatePathGeometry(&band)) ||
            FAILED(f->CreatePathGeometry(&geo))) {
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
    ctx_->GetTransform(&old);
    ctx_->SetTransform(Matrix3x2F::Translation(Snap(card.left), Snap(card.top)) * *Matrix3x2F::ReinterpretBaseType(&old));
    ctx_->FillGeometry(geo.Get(), Br(color));
    ctx_->SetTransform(old);
}

void Scene::Card(D2D1_RECT_F rc, D2D1_COLOR_F fill, D2D1_COLOR_F accent, float alpha, bool shadow) {
    float r = style_.board.corner;
    rc = {Snap(rc.left), Snap(rc.top), Snap(rc.right), Snap(rc.bottom)};
    if (shadow)
        ctx_->FillRoundedRectangle(D2D1::RoundedRect({rc.left + 2, rc.top + 2, rc.right + 2, rc.bottom + 2}, r, r),
                                   Br(C(theme_.shadow, 0.35f * alpha)));
    ctx_->FillRoundedRectangle(D2D1::RoundedRect(rc, r, r), Br(Alpha(fill, alpha)));
    int style = style_.board.cardAccent;
    D2D1_COLOR_F border = C(theme_.border, alpha);
    float k = 96.f / dpi_;  // 1 device pixel, drawn inside the edge
    if (style == 0) {
        // Border first, accent on top: the coloured bar is the card's left edge, so the dark
        // outline must not cut a seam into it.
        ctx_->DrawRoundedRectangle(D2D1::RoundedRect(Deflate(rc, k * 0.5f, k * 0.5f, k * 0.5f, k * 0.5f), r - k * 0.5f, r - k * 0.5f),
                                   Br(border), k);
        LeftAccent(rc, r, style_.board.accentBar, Alpha(accent, alpha));
        return;
    } else if (style == 1) {
        border = Alpha(accent, style_.board.accentBorderAlpha * alpha);  // "borders are the accent at low alpha"
    } else if (style == 2) {
        // Line along the top edge, clipped to the rounded corners (like the header's accent line).
        ComPtr<ID2D1RoundedRectangleGeometry> rr;
        renderer_->Factory()->CreateRoundedRectangleGeometry(D2D1::RoundedRect(rc, r, r), &rr);
        if (rr) {
            float t = std::max(1.f, std::round(2.f * dpi_ / 96.f)) * 96.f / dpi_;
            ctx_->PushAxisAlignedClip({rc.left, rc.top, rc.right, rc.top + t}, D2D1_ANTIALIAS_MODE_ALIASED);
            ctx_->FillGeometry(rr.Get(), Br(Alpha(accent, alpha)));
            ctx_->PopAxisAlignedClip();
        }
    }
    ctx_->DrawRoundedRectangle(D2D1::RoundedRect(Deflate(rc, k * 0.5f, k * 0.5f, k * 0.5f, k * 0.5f), r - k * 0.5f, r - k * 0.5f),
                               Br(border), k);
}

void Scene::SectionBreak(const std::wstring& label, float x, float right, float y, const std::wstring& rightText,
                         float alpha) {
    float lw = Text(F_HERO_LABEL, label, x, y, C(theme_.textDisabled, alpha), Align::Left, 0, 3.f).width;
    float rw = rightText.empty() ? 0.f
                                 : Text(F_COLHEAD, rightText, right, y, C(theme_.textDisabled, alpha), Align::Right, 0, 2.f).width;
    float midY = y - 4.5f;  // middle of the capitals
    float x0 = x + lw + 8.f, x1 = right - (rw > 0 ? rw + 8.f : 0.f);
    if (x1 > x0 + 4) HLine(x0, x1, midY, C(theme_.border, 0.5f * alpha));
}

Scene::TextEntry* Scene::GetText(int font, const std::wstring& s, float maxW, float spacing) {
    std::wstring key = std::to_wstring(font) + L'|' + std::to_wstring((int)maxW) + L'|' +
                       std::to_wstring((int)(spacing * 10)) + L'|' + s;
    auto it = textCache_.find(key);
    if (it != textCache_.end()) {
        it->second.frame = frame_;
        return &it->second;
    }
    TextEntry e;
    if (FAILED(renderer_->DWrite()->CreateTextLayout(s.c_str(), (UINT32)s.size(), fonts_[font].Get(),
                                              maxW > 0 ? maxW : 8192.f, 1024.f, &e.layout)))
        return nullptr;
    if (maxW > 0) {
        DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        e.layout->SetTrimming(&trim, ellipsis_[font].Get());
    }
    if (spacing != 0 && !s.empty()) {
        ComPtr<IDWriteTextLayout1> l1;
        if (SUCCEEDED(e.layout.As(&l1))) l1->SetCharacterSpacing(0, spacing, 0, {0, (UINT32)s.size()});
    }
    DWRITE_TEXT_METRICS m{};
    e.layout->GetMetrics(&m);
    e.width = std::max(0.f, m.width - (spacing > 0 ? spacing : 0));
    if (maxW > 0) e.width = std::min(e.width, maxW);
    e.height = m.height;
    DWRITE_LINE_METRICS lm{};
    UINT32 count = 0;
    e.layout->GetLineMetrics(&lm, 1, &count);
    e.baseline = lm.baseline;
    e.frame = frame_;
    return &textCache_.emplace(std::move(key), std::move(e)).first->second;
}

D2D1_SIZE_F Scene::Text(int font, const std::wstring& s, float x, float baseline, D2D1_COLOR_F c, Align a, float maxW,
                        float spacing) {
    if (s.empty() || c.a <= 0.003f) return {0, 0};
    TextEntry* e = GetText(font, s, maxW, spacing);
    if (!e) return {0, 0};
    float x0 = a == Align::Left ? x : (a == Align::Center ? x - e->width / 2 : x - e->width);
    // Pixel-snap the origin: sub-pixel text looks soft.
    ctx_->DrawTextLayout({Snap(x0), Snap(baseline - e->baseline)}, e->layout.Get(), Br(c), D2D1_DRAW_TEXT_OPTIONS_NONE);
    return {e->width, e->height};
}

float Scene::TextWidth(int font, const std::wstring& s, float spacing) {
    if (s.empty()) return 0;
    TextEntry* e = GetText(font, s, 0, spacing);
    return e ? e->width : 0;
}

// ====================================================================== layout / projection

void Scene::Layout(float W, float H) {
    if (W == layoutW_ && H == layoutH_ && dpi_ > 0) return;
    layoutW_ = W;
    layoutH_ = H;
    basemap_.Reset();
    planes_.clear();
    routes_.clear();
    alertGeo_.clear();
    trackGeo_.clear();
    tracksPrimed_ = false;
    mapPrimed_ = false;

    float k = dpi_ / 96.f;
    auto snap = [k](float v) { return std::round(v * k) / k; };
    headerH_ = snap(92);
    float boardW = snap(std::clamp(W * 0.455f, 760.f, 920.f));
    // Left column: the map, and under it the Ontario 511 panel when roads are set up.
    bool roads = settings_->roadsEnabled && !settings_->roadsKey.empty() && !settings_->roadRoutes.empty() && style_.board.roadsPanel > 0;
    float panelH = roads ? snap(style_.board.roadsPanel) : 0.f;
    float tickH = settings_->tickerEnabled ? snap(style_.ticker.height) : 0.f;
    float bottom = H - tickH;
    mapRect_ = {0, headerH_, snap(W - boardW), bottom - panelH};
    roadsRect_ = {0, bottom - panelH, W, bottom};  // full width, under the map and the board
    boardRect_ = {mapRect_.right, headerH_, W, bottom - panelH};
    tickerRect_ = {0, bottom, W, H};

    double minX = 1e18, maxX = -1e18, minY = 1e18, maxY = -1e18;
    for (int i = 0; i <= 24; ++i) {
        double f = i / 24.0;
        double lat = settings_->mapMinLat + (settings_->mapMaxLat - settings_->mapMinLat) * f;
        double lon = settings_->mapMinLon + (settings_->mapMaxLon - settings_->mapMinLon) * f;
        const double pts[4][2] = {{lat, settings_->mapMinLon}, {lat, settings_->mapMaxLon}, {settings_->mapMinLat, lon}, {settings_->mapMaxLat, lon}};
        for (const auto& p : pts) {
            double x, y;
            proj_.Project(p[0], p[1], x, y);
            minX = std::min(minX, x);
            maxX = std::max(maxX, x);
            minY = std::min(minY, y);
            maxY = std::max(maxY, y);
        }
    }
    D2D1_RECT_F inner = Deflate(mapRect_, 40, 60, 40, 72);
    projScale_ = std::min((inner.right - inner.left) / (maxX - minX), (inner.bottom - inner.top) / (maxY - minY));
    projCx_ = (minX + maxX) / 2;
    projCy_ = (minY + maxY) / 2;
    innerCx_ = (inner.left + inner.right) / 2;
    innerCy_ = (inner.top + inner.bottom) / 2;

    legendRect_ = {mapRect_.left + 20, mapRect_.bottom - 16 - 36, mapRect_.left + 20 + 700, mapRect_.bottom - 16};

    airportLabelRects_.clear();
    const Core::Config::Airport* home = settings_->Home();
    for (const auto& ap : settings_->airports) {
        if (!ap.showOnMap) continue;
        D2D1_POINT_2F p = P(ap.ll());
        bool isHome = home && ap.code == home->code;
        float w = std::max(TextWidth(isHome ? F_AIRPORT_HOME : F_AIRPORT, ap.city, 1.5f),
                           TextWidth(F_AIRPORT_CODE, Widen(ap.code), 1.2f));
        float lx = p.x + (isHome ? 24.f : 16.f);
        airportLabelRects_.push_back({p.x - (isHome ? 20.f : 16.f), p.y - 20, lx + w + 4, p.y + 24});
    }
}

D2D1_POINT_2F Scene::P(double lat, double lon) const {
    double x, y;
    proj_.Project(lat, lon, x, y);
    return {innerCx_ + (float)((x - projCx_) * projScale_), innerCy_ - (float)((y - projCy_) * projScale_)};
}

float Scene::ScreenAngle(Geo::LL at, double bearingDeg) const {
    D2D1_POINT_2F a = P(at), b = P(Geo::Destination(at, bearingDeg, 5.0));
    return (float)(std::atan2(b.x - a.x, -(b.y - a.y)) / Geo::kDeg);
}

// ====================================================================== basemap

ComPtr<ID2D1PathGeometry> Scene::LayerPath(const Core::Map::MapLayer* layer, bool closed, int minClass, int maxClass) {
    if (!layer) return nullptr;
    ComPtr<ID2D1PathGeometry> g;
    if (FAILED(renderer_->Factory()->CreatePathGeometry(&g))) return nullptr;
    ComPtr<ID2D1GeometrySink> sink;
    g->Open(&sink);
    sink->SetFillMode(D2D1_FILL_MODE_ALTERNATE);
    D2D1_RECT_F vis = Deflate(mapRect_, -80, -80, -80, -80);
    std::vector<D2D1_POINT_2F> pts;
    for (const auto& f : layer->features) {
        if (f.klass < minClass || f.klass > maxClass) continue;
        for (const auto& part : f.parts) {
            if (part.size() < (closed ? 3u : 2u)) continue;
            pts.clear();
            D2D1_RECT_F bb{1e9f, 1e9f, -1e9f, -1e9f};
            for (const auto& mp : part) {
                D2D1_POINT_2F p = P(mp.lat, mp.lon);
                pts.push_back(p);
                bb.left = std::min(bb.left, p.x);
                bb.top = std::min(bb.top, p.y);
                bb.right = std::max(bb.right, p.x);
                bb.bottom = std::max(bb.bottom, p.y);
            }
            if (!Overlaps(bb, vis)) continue;
            sink->BeginFigure(pts[0], closed ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddLines(pts.data() + 1, (UINT32)pts.size() - 1);
            sink->EndFigure(closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
        }
    }
    sink->Close();
    return g;
}

ComPtr<ID2D1PathGeometry> Scene::GreatCirclePath(Geo::LL a, Geo::LL b, int segments) {
    ComPtr<ID2D1PathGeometry> g;
    if (FAILED(renderer_->Factory()->CreatePathGeometry(&g))) return nullptr;
    ComPtr<ID2D1GeometrySink> sink;
    g->Open(&sink);
    sink->BeginFigure(P(a), D2D1_FIGURE_BEGIN_HOLLOW);
    for (int i = 1; i <= segments; ++i) sink->AddLine(P(Geo::Intermediate(a, b, (double)i / segments)));
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    sink->Close();
    return g;
}

ComPtr<ID2D1PathGeometry> Scene::CirclePath(Geo::LL c, double radiusNm) {
    ComPtr<ID2D1PathGeometry> g;
    if (FAILED(renderer_->Factory()->CreatePathGeometry(&g))) return nullptr;
    ComPtr<ID2D1GeometrySink> sink;
    g->Open(&sink);
    sink->BeginFigure(P(Geo::Destination(c, 0, radiusNm)), D2D1_FIGURE_BEGIN_HOLLOW);
    for (int i = 1; i < 144; ++i) sink->AddLine(P(Geo::Destination(c, i * 2.5, radiusNm)));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    sink->Close();
    return g;
}

void Scene::BuildBasemap(float dpi) {
    float k = dpi / 96.f;
    UINT pw = (UINT)std::lround((mapRect_.right - mapRect_.left) * k);
    UINT ph = (UINT)std::lround((mapRect_.bottom - mapRect_.top) * k);
    if (pw == 0 || ph == 0) return;
    D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi,
        dpi);
    if (FAILED(ctx_->CreateBitmap(D2D1::SizeU(pw, ph), nullptr, 0, &bp, &basemap_))) {
        basemap_.Reset();
        return;
    }
    ctx_->SetTarget(basemap_.Get());
    ctx_->SetDpi(dpi, dpi);
    ctx_->BeginDraw();
    ctx_->SetTransform(Matrix3x2F::Translation(-mapRect_.left, -mapRect_.top));
    ctx_->Clear(C(theme_.water));

    if (map_ && !map_->Empty()) {
        // Polygons are filled one feature at a time: the two lake sources overlap, and a
        // combined even-odd fill would cancel the duplicates out.
        auto fillEach = [&](const Core::Map::MapLayer* layer, uint32_t fill, uint32_t edge, float edgeW) {
            if (!layer) return;
            for (const auto& f : layer->features) {
                Core::Map::MapLayer one;
                one.features.push_back(f);
                if (auto g = LayerPath(&one, true, 0, 255)) {
                    ctx_->FillGeometry(g.Get(), Br(C(fill)));
                    ctx_->DrawGeometry(g.Get(), Br(C(edge)), edgeW, roundStroke_.Get());
                }
            }
        };
        fillEach(map_->Layer(Core::Map::MapLayerId::Land), theme_.land, theme_.landEdge, 1.0f);
        if (auto rivers = LayerPath(map_->Layer(Core::Map::MapLayerId::Rivers), false, 0, 7))
            ctx_->DrawGeometry(rivers.Get(), Br(C(theme_.river)), 1.1f, roundStroke_.Get());
        if (auto rivers2 = LayerPath(map_->Layer(Core::Map::MapLayerId::Rivers), false, 8, 9))
            ctx_->DrawGeometry(rivers2.Get(), Br(C(theme_.river, 0.8f)), 0.7f, roundStroke_.Get());
        fillEach(map_->Layer(Core::Map::MapLayerId::Lakes), theme_.water, theme_.lakeEdge, 0.9f);
        if (auto minor = LayerPath(map_->Layer(Core::Map::MapLayerId::Roads), false, 2, 2))
            ctx_->DrawGeometry(minor.Get(), Br(C(theme_.roadMinor)), 0.9f, roundStroke_.Get());
        if (auto major = LayerPath(map_->Layer(Core::Map::MapLayerId::Roads), false, 1, 1))
            ctx_->DrawGeometry(major.Get(), Br(C(theme_.roadMajor)), 1.4f, roundStroke_.Get());
        if (auto borders = LayerPath(map_->Layer(Core::Map::MapLayerId::Borders), false, 0, 1))
            ctx_->DrawGeometry(borders.Get(), Br(C(theme_.mapBorder)), 1.2f, dashStroke_.Get());
    }

    const Core::Config::Airport* home = settings_->Home();
    if (home) {
        for (const auto& ap : settings_->airports) {
            if (!ap.showOnMap || !ap.route || ap.code == home->code) continue;
            if (auto gc = GreatCirclePath(ap.ll(), home->ll(), 64))
                ctx_->DrawGeometry(gc.Get(), Br(C(theme_.route, 0.9f)), 1.6f, dashStroke_.Get());
        }
        for (double nm : settings_->mapRangeRingsNm) {
            if (nm <= 0) continue;
            if (auto ring = CirclePath(home->ll(), nm))
                ctx_->DrawGeometry(ring.Get(), Br(C(theme_.ring)), 1.0f, dotStroke_.Get());
        }
    }

    std::vector<D2D1_RECT_F> taken = airportLabelRects_;
    PlaceMapLabels(taken);

    ctx_->EndDraw();
    ctx_->SetTarget(nullptr);
}

void Scene::PlaceMapLabels(std::vector<D2D1_RECT_F>& taken) {
    size_t first = taken.size();
    struct Keep {  // copies every label placed below into mapLabelRects_
        std::vector<D2D1_RECT_F>& t;
        size_t from;
        std::vector<D2D1_RECT_F>& out;
        ~Keep() { out.assign(t.begin() + (std::ptrdiff_t)from, t.end()); }
    } keep{taken, first + 3, mapLabelRects_};
    taken.push_back(legendRect_);
    taken.push_back({mapRect_.right - 460, mapRect_.bottom - 64, mapRect_.right, mapRect_.bottom});
    // Keep the notification corner clear.
    taken.push_back({mapRect_.left, mapRect_.top, mapRect_.left + style_.toast.width + 30, mapRect_.top + 80});
    D2D1_RECT_F area = Deflate(mapRect_, 14, 14, 14, 14);

    struct Fixed {
        const wchar_t* text;
        double lat, lon;
        int font;
        float spacing;
        uint32_t color;
    };
    const Fixed fixed[] = {
        {L"O N T A R I O", 47.75, -83.25, F_MAP_REGION, 2.f, theme_.regionLabel},
        {L"Q U É B E C", 48.55, -77.25, F_MAP_REGION, 2.f, theme_.regionLabel},

        {L"James Bay", 51.75, -80.55, F_MAP_WATER, 1.f, theme_.waterLabel},
        {L"Lake Huron", 44.85, -82.25, F_MAP_WATER, 1.f, theme_.waterLabel},
        {L"Georgian Bay", 45.3, -80.95, F_MAP_WATER, 1.f, theme_.waterLabel},
        {L"Lake Ontario", 43.62, -77.7, F_MAP_WATER, 1.f, theme_.waterLabel},
        {L"Lake Abitibi", 48.62, -79.9, F_MAP_WATER, 0.5f, theme_.waterLabel},
        {L"Lake Nipissing", 46.2, -79.85, F_MAP_WATER, 0.5f, theme_.waterLabel},
        {L"Lake Simcoe", 44.38, -79.35, F_MAP_WATER, 0.5f, theme_.waterLabel},
        {L"Lake Timiskaming", 47.35, -79.4, F_MAP_WATER, 0.5f, theme_.waterLabel},
    };
    for (const auto& f : fixed) {
        D2D1_POINT_2F p = P(f.lat, f.lon);
        float w = TextWidth(f.font, f.text, f.spacing);
        D2D1_RECT_F rc{p.x - w / 2, p.y - 13, p.x + w / 2, p.y + 5};
        if (!Inside(area, rc)) continue;
        bool hit = false;
        for (const auto& t : taken)
            if (Overlaps(rc, t, 4)) hit = true;
        if (hit) continue;
        Text(f.font, f.text, p.x, p.y, C(f.color), Align::Center, 0, f.spacing);
        taken.push_back(rc);
    }

    const Core::Map::MapLayer* places = map_ ? map_->Layer(Core::Map::MapLayerId::Places) : nullptr;
    if (!places) return;
    std::vector<const Core::Map::MapFeature*> list;
    for (const auto& f : places->features) {
        if (f.klass > 9 || f.parts.empty() || f.parts[0].empty()) continue;
        bool wanted = settings_->mapPlaces.empty();
        for (const auto& name : settings_->mapPlaces)
            if (_wcsicmp(name.c_str(), f.name.c_str()) == 0) wanted = true;
        if (wanted) list.push_back(&f);
    }
    std::sort(list.begin(), list.end(), [](const Core::Map::MapFeature* a, const Core::Map::MapFeature* b) {
        return a->klass != b->klass ? a->klass < b->klass : a->value > b->value;
    });
    int placed = 0;
    for (const Core::Map::MapFeature* f : list) {
        if (placed >= 30) break;
        Geo::LL ll{f->parts[0][0].lat, f->parts[0][0].lon};
        bool nearAirport = false;
        for (const auto& ap : settings_->airports)
            if (ap.showOnMap && Geo::DistNm(ll, ap.ll()) < 14) nearAirport = true;
        if (nearAirport) continue;
        D2D1_POINT_2F p = P(ll);
        float w = TextWidth(F_MAP_PLACE, f->name);
        D2D1_RECT_F dot{p.x - 4, p.y - 4, p.x + 4, p.y + 4};
        D2D1_RECT_F right{p.x + 6, p.y - 9, p.x + 8 + w, p.y + 7};
        D2D1_RECT_F left{p.x - 8 - w, p.y - 9, p.x - 6, p.y + 7};
        const D2D1_RECT_F* choice = nullptr;
        for (const D2D1_RECT_F* rc : {&right, &left}) {
            if (!Inside(area, *rc)) continue;
            bool hit = false;
            for (const auto& t : taken)
                if (Overlaps(*rc, t, 3) || Overlaps(dot, t, 1)) hit = true;
            if (!hit) {
                choice = rc;
                break;
            }
        }
        if (!choice) continue;
        ctx_->FillEllipse(D2D1::Ellipse(p, 2.4f, 2.4f), Br(C(theme_.placeDot)));
        Text(F_MAP_PLACE, f->name, choice == &right ? p.x + 7 : p.x - 7, p.y + 4.5f, C(theme_.placeLabel),
             choice == &right ? Align::Left : Align::Right);
        taken.push_back(*choice);
        taken.push_back(dot);
        ++placed;
    }
}

// ====================================================================== frame

HRESULT Scene::Render(const FrameInput& in) {
    ctx_ = renderer_->Context();
    if (!deviceReady_ && !CreateDeviceResources()) return E_FAIL;
    ++frame_;
    float pxW = (float)renderer_->Width(), pxH = (float)renderer_->Height();
    if (pxW < 1 || pxH < 1) return S_OK;
    float dpi = 96.f * pxH / 1080.f;
    if (dpi != dpi_) {
        dpi_ = dpi;
        layoutW_ = 0;  // force relayout
    }
    height_ = 1080.f;
    width_ = 1080.f * pxW / pxH;
    Layout(width_, height_);
    if (!basemap_) BuildBasemap(dpi_);
    if (realizedDpi_ != dpi_) {
        // Tessellate the aircraft icon once on the GPU instead of every frame.
        planeFill_.Reset();
        planeOutline_.Reset();
        if (ctx1_ || SUCCEEDED(ctx_->QueryInterface(IID_PPV_ARGS(&ctx1_)))) {
            float tol = D2D1::ComputeFlatteningTolerance(Matrix3x2F::Identity(), dpi_, dpi_, 1.5f);
            ctx1_->CreateFilledGeometryRealization(plane_.Get(), tol, &planeFill_);
            ctx1_->CreateStrokedGeometryRealization(plane_.Get(), tol, 3.2f, roundStroke_.Get(), &planeOutline_);
        }
        iconMesh_.clear();
        realizedDpi_ = dpi_;
    }
    float dt = (float)std::clamp(in.now - lastFrameTime_, 0.0, 0.1);
    bool wantNight = in.vm && in.vm->night;
    Lang::Language wantLang = WantLang(in.now);
    if (!modeInit_) {
        modeInit_ = true;  // the first frame starts in the right mode, no fade
        night_ = wantNight;
        lang_ = wantLang;
    }
    Lang::Scope langScope(lang_);
    FrameInput fin = in;
    if (lang_ == Lang::Language::Fr && in.vmFr) fin.vm = in.vmFr;

    renderer_->BeginDraw(dpi_);
    ctx_->Clear(C(theme_.background));
    float sx = 0, sy = 0;
    if (settings_->pixelShift) {
        static const int offs[8][2] = {{0, 0}, {1, 0}, {2, 1}, {1, 2}, {0, 2}, {-1, 1}, {-1, 0}, {0, -1}};
        int i = (int)std::fmod(std::floor(in.now / 150.0), 8.0);
        if (i < 0) i += 8;
        sx = offs[i][0] * 96.f / dpi_;
        sy = offs[i][1] * 96.f / dpi_;
    }
    ctx_->SetTransform(Matrix3x2F::Translation(sx, sy));

    if (night_) {
        DrawNight(fin);
    } else {
        DrawMapDynamic(fin, dt);
        DrawLegendAndStatus(fin);
        DrawRoadsPanel(fin, dt);
        DrawToasts(in.now, dt);
        DrawBoard(fin, dt);
        DrawTicker(fin, dt);
        DrawHeader(fin);
    }
    langSwitched_ = false;
    if (fadeAlpha_ > 0.f && snap_) {
        ctx_->SetTransform(Matrix3x2F::Identity());
        ctx_->DrawBitmap(snap_.Get(), D2D1::RectF(0, 0, width_, height_), fadeAlpha_, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    }
    fadeAlpha_ = Ease(fadeAlpha_, 0.f, style_.motion.screenFade, dt);
    if (fadeAlpha_ < 0.004f) fadeAlpha_ = 0;

    HRESULT hr = renderer_->EndDraw();
    lastFrameTime_ = in.now;

    // Mode and language changes take effect on the next frame, fading out from this one.
    if (SUCCEEDED(hr) && (wantNight != night_ || wantLang != lang_)) {
        fadeAlpha_ = TakeSnapshot() ? 1.f : 0.f;
        langSwitched_ = wantLang != lang_;
        lang_ = wantLang;
        if (night_) {
            // Waking up: everything appears in place under the fade instead of animating in.
            rows_.clear();
            planes_.clear();
            overhead_.clear();
            toasts_.clear();
            boardPrimed_ = mapPrimed_ = overheadPrimed_ = tracksPrimed_ = false;
            inbound_.init = false;
        }
        night_ = wantNight;
    }

    if (frame_ % 600 == 0) {
        for (auto it = textCache_.begin(); it != textCache_.end();) {
            if (frame_ - it->second.frame > 600) it = textCache_.erase(it);
            else ++it;
        }
    }
    return hr;
}

// "alternate" swaps every languageSeconds, on the clock, so the switch is predictable.
Lang::Language Scene::WantLang(double now) const {
    if (settings_->language == "fr") return Lang::Language::Fr;
    if (settings_->language == "en") return Lang::Language::En;
    long long slot = (long long)std::floor(now / std::max(5.0, settings_->languageSeconds));
    return (slot & 1) ? Lang::Language::Fr : Lang::Language::En;
}

bool Scene::TakeSnapshot() {
    ID2D1Bitmap1* target = renderer_->Target();
    if (!target) return false;
    D2D1_SIZE_U size = target->GetPixelSize();
    if (snap_ && (snap_->GetPixelSize().width != size.width || snap_->GetPixelSize().height != size.height))
        snap_.Reset();
    if (!snap_) {
        D2D1_PIXEL_FORMAT pf = target->GetPixelFormat();
        if (FAILED(ctx_->CreateBitmap(size, nullptr, 0, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, pf, dpi_, dpi_),
                                      &snap_))) {
            pf.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
            if (FAILED(ctx_->CreateBitmap(size, nullptr, 0,
                                          D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE, pf, dpi_, dpi_), &snap_)))
                return false;
        }
    }
    HRESULT hr = snap_->CopyFromBitmap(nullptr, target, nullptr);
    if (FAILED(hr)) {
        static bool logged = false;
        if (!logged) Log(L"screen cross-fade unavailable (0x%08X) - switching without a fade", (unsigned)hr);
        logged = true;
    }
    return SUCCEEDED(hr);
}

// ====================================================================== icons

void Scene::DrawIcon(UI::Icons::Icon i, D2D1_POINT_2F c, float size, D2D1_COLOR_F col, float angleDeg) {
    ID2D1PathGeometry* g = icons_.Stroke(i);
    if (!g || col.a <= 0.003f) return;
    D2D1_MATRIX_3X2_F old;
    ctx_->GetTransform(&old);
    float k = size / 24.f;
    if (ctx1_) {
        uint32_t key = ((uint32_t)i << 16) | (uint32_t)std::lround(size * 8.f);
        IconMesh& m = iconMesh_[key];
        if (!m.stroke) {
            auto f = renderer_->Factory();
            D2D1_MATRIX_3X2_F place = Matrix3x2F::Translation(-12, -12) * Matrix3x2F::Scale(k, k);
            float tol = D2D1::ComputeFlatteningTolerance(Matrix3x2F::Identity(), dpi_, dpi_, 1.f);
            ComPtr<ID2D1TransformedGeometry> tg;
            if (SUCCEEDED(f->CreateTransformedGeometry(g, place, &tg)))
                ctx1_->CreateStrokedGeometryRealization(tg.Get(), tol, 2.f * k, roundStroke_.Get(), &m.stroke);
            if (ID2D1PathGeometry* fg = icons_.Fill(i)) {
                ComPtr<ID2D1TransformedGeometry> tf;
                if (SUCCEEDED(f->CreateTransformedGeometry(fg, place, &tf)))
                    ctx1_->CreateFilledGeometryRealization(tf.Get(), tol, &m.fill);
            }
        }
        if (m.stroke) {
            ctx_->SetTransform(Matrix3x2F::Rotation(angleDeg) * Matrix3x2F::Translation(c.x, c.y) *
                               *Matrix3x2F::ReinterpretBaseType(&old));
            if (m.fill) ctx1_->DrawGeometryRealization(m.fill.Get(), Br(col));
            ctx1_->DrawGeometryRealization(m.stroke.Get(), Br(col));
            ctx_->SetTransform(old);
            return;
        }
    }
    ctx_->SetTransform(Matrix3x2F::Translation(-12, -12) * Matrix3x2F::Rotation(angleDeg) * Matrix3x2F::Scale(k, k) *
                       Matrix3x2F::Translation(c.x, c.y) * *Matrix3x2F::ReinterpretBaseType(&old));
    if (ID2D1PathGeometry* f = icons_.Fill(i)) ctx_->FillGeometry(f, Br(col));
    ctx_->DrawGeometry(g, Br(col), 2.f, roundStroke_.Get());
    ctx_->SetTransform(old);
}

// Notifications: the board's own aircraft shape for flight events, line icons for the rest.
void Scene::DrawEventIcon(Core::Flights::EventKind k, D2D1_POINT_2F c, float size, D2D1_COLOR_F col, float alpha) {
    float s = size / 28.f;
    switch (k) {
        case Core::Flights::EventKind::Departed: DrawPlane(c, 45.f, s, col, false, false, alpha); break;      // climbing away
        case Core::Flights::EventKind::Approach:
        case Core::Flights::EventKind::Landed: DrawPlane(c, 135.f, s, col, false, false, alpha); break;       // descending
        case Core::Flights::EventKind::PickedUp: DrawPlane(c, 90.f, s, col, false, false, alpha); break;
        case Core::Flights::EventKind::Cancelled: DrawIcon(UI::Icons::Icon::Cross, c, size, Alpha(col, alpha)); break;
        case Core::Flights::EventKind::Delayed: DrawIcon(UI::Icons::Icon::Clock, c, size, Alpha(col, alpha)); break;
        case Core::Flights::EventKind::OnTime: DrawIcon(UI::Icons::Icon::Check, c, size, Alpha(col, alpha)); break;
        case Core::Flights::EventKind::Weather: DrawIcon(UI::Icons::Icon::Warning, c, size, Alpha(col, alpha)); break;
        default: DrawPlane(c, 90.f, s, col, false, false, alpha); break;
    }
}

bool Scene::IsDay(const Core::Weather::Metar& m, double now) const {
    const Core::Config::Airport* ap = settings_->FindAirport(m.station);
    if (!ap || !ap->hasCoords) ap = settings_->Home();
    return !ap || Geo::SunElevationDeg(ap->ll(), now) > -0.83;
}

// "[icon] −3°  Light snow  ·  [arrow] 22–37 km/h". Wind is in km/h for the lounge (knots stay
// on the aircraft labels); the arrow points the way the wind blows.
float Scene::DrawWeatherInline(const Core::Weather::Metar& m, float x, float baseline, float iconSize, int font, D2D1_COLOR_F text,
                               D2D1_COLOR_F soft, bool withCondition, float maxW) {
    float x0 = x;
    DrawIcon(UI::Icons::WeatherIcon(m.wx, m.cover, IsDay(m, lastFrameTime_)), {x + iconSize / 2, baseline - iconSize * 0.36f},
             iconSize, text);
    x += iconSize + 10;
    std::wstring temp = L"—";
    if (m.tempC > -200) {
        int t = (int)std::lround(m.tempC);
        temp = (t < 0 ? std::wstring(L"−") : std::wstring()) + std::to_wstring(std::abs(t)) + L"°";
    }
    x += Text(font, temp, x, baseline, text).width;
    if (withCondition && !Cond(m).empty()) {
        std::wstring cond = Lang::Fr() ? Lang::SentenceCase(Cond(m)) : Core::Flights::TitleCase(Cond(m));
        x += 12;
        x += Text(font, cond, x, baseline, soft, Align::Left, std::max(40.f, maxW - (x - x0) - 120)).width;
    }
    if (m.windKt >= 0) {
        x += withCondition ? 0.f : 12.f;
        if (withCondition) x += 12 + Text(font, L"·", x + 12, baseline, soft).width + 12;
        if (m.windKt == 0) {
            x += Text(font, Lang::T(L"calm", L"calme"), x, baseline, soft).width;
        } else {
            int kmh = (int)std::lround(m.windKt * 1.852), gust = m.gustKt > 0 ? (int)std::lround(m.gustKt * 1.852) : 0;
            float a = iconSize * 0.5f;
            if (m.windDir >= 0) {
                DrawIcon(UI::Icons::Icon::WindArrow, {x + a / 2, baseline - a * 0.62f}, a, soft, (float)m.windDir + 180.f);
                x += a + 6;
            }
            std::wstring w = std::to_wstring(kmh) + (gust > kmh ? L"–" + std::to_wstring(gust) : L"") + L" km/h";
            x += Text(font, w, x, baseline, soft).width;
        }
    }
    return x - x0;
}

std::wstring Scene::AuroraText(const Core::Extras::AuroraOutlook& o) const {
    static const wchar_t* nowEn[] = {L"", L"Possible now, low in the north", L"Good chance right now", L"Likely overhead right now"};
    static const wchar_t* nowFr[] = {L"", L"Possibles maintenant, bas au nord", L"Bonnes chances en ce moment",
                                     L"Probables au-dessus de nous"};
    static const wchar_t* tonightEn[] = {L"", L"Possible tonight, low in the north", L"Good chance tonight",
                                         L"Likely overhead tonight"};
    static const wchar_t* tonightFr[] = {L"", L"Possibles ce soir, bas au nord", L"Bonnes chances ce soir",
                                         L"Probables au-dessus de nous ce soir"};
    int l = std::clamp(o.level, 0, 3);
    std::wstring s = o.now ? Lang::T(nowEn[l], nowFr[l]) : Lang::T(tonightEn[l], tonightFr[l]);
    s += L"  ·  Kp " + std::to_wstring((int)std::lround(o.kp));
    if (o.showBest) s += Lang::T(L"  ·  best around ", L"  ·  surtout vers ") + FormatHHMM(o.best);
    return s;
}

// ====================================================================== roads

D2D1_COLOR_F Scene::RoadColor(int level) const {
    switch (level) {
        case 0:
        case 1: return C(theme_.good);
        case 2: return C(theme_.warn);
        case 3:
        case 4: return C(theme_.bad);
        default: return C(theme_.textDisabled);
    }
}

// ROADS HOME ─────────────────────────────────────────── ONTARIO 511 · 11:42
// ┌──────────────┐  ✔ Cochrane – Timmins     Partly snow covered · Carnegie Twp to Driftwood
// │  camera      │  ┃ Timmins – Sudbury       Bare and wet          <- highlight follows the camera
// └──────────────┘    ...
void Scene::DrawRoadsPanel(const FrameInput& in, float dt) {
    D2D1_RECT_F p = roadsRect_;
    if (p.bottom - p.top < 40) return;
    ctx_->FillRectangle({p.left - 4, p.top, p.right, p.bottom}, Br(C(theme_.panel)));
    HLine(p.left - 4, p.right, p.top, C(theme_.border));
    float x0 = p.left + 20, x1 = p.right - 20;
    const Core::Roads::RoadSnapshot* rd = in.roads;
    std::wstring right = L"ONTARIO 511";
    if (rd && rd->updated > 0) right += L"  ·  " + FormatHHMM(rd->updated);
    SectionBreak(Lang::T(L"ROADS HOME", L"ROUTES DU RETOUR"), x0 + 4, x1 - 4, p.top + 30, right);
    if (!rd || rd->routes.empty()) {
        std::wstring msg = rd && !rd->error.empty()
                               ? Lang::T(L"Road conditions aren't available right now (", L"Conditions routières indisponibles pour l'instant (") +
                                     rd->error + L")"
                               : std::wstring(Lang::T(L"Getting road conditions and cameras from Ontario 511…",
                                                L"Chargement des conditions routières et des caméras d'Ontario 511…"));
        Text(F_OVER_TEXT, msg, x0 + 4, p.top + 84, C(theme_.textDisabled), Align::Left, x1 - x0);
        return;
    }
    const UI::Style::MotionStyle& ms = style_.motion;
    float top = p.top + 44, bottom = p.bottom - 12;
    size_t n = rd->routes.size();
    // Same grid as the screen above: the camera and the first two stretches under the map, the
    // other three under the board, lined up with its content.
    const float gap = 10;
    float rx0 = boardRect_.left + 24, rx1 = boardRect_.right - 24;
    size_t rightCount = n > 2 ? n - 2 : n;
    float colW = (rx1 - rx0 - gap * (rightCount - 1)) / rightCount;
    std::vector<float> colX(n);
    size_t leftCount = n - rightCount;
    for (size_t i = 0; i < n; ++i)
        colX[i] = i < leftCount ? mapRect_.right - 16 - (leftCount - i) * colW - (leftCount - i - 1) * gap
                                : rx0 + (i - leftCount) * (colW + gap);
    float camRight = leftCount ? colX[0] - 18 : mapRect_.right - 16;
    D2D1_RECT_F cam{Snap(x0), Snap(top), Snap(camRight), Snap(bottom)};
    int active = -1;
    if (settings_->roadCameras) active = DrawFeatureCamera(*rd, cam, in.now, dt);
    // the line between map and board carries on through the band
    float seam = Snap(mapRect_.right);
    ctx_->FillRectangle({seam, p.top + 40, seam + 96.f / dpi_, p.bottom}, Br(C(theme_.border)));

    // when it gets dark along each stretch (civil dusk at the middle of the stretch)
    int dayKey = LocalDateOf(in.now).Key();
    if (dark_.day != dayKey || dark_.dusk.size() != settings_->roadRoutes.size()) {
        dark_.day = dayKey;
        dark_.dusk.assign(settings_->roadRoutes.size(), 0);
        dark_.dawn.assign(settings_->roadRoutes.size(), 0);
        double noon = LocalEpoch(LocalDateOf(in.now), 12 * 60);
        for (size_t i = 0; i < settings_->roadRoutes.size(); ++i) {
            const auto& b = settings_->roadRoutes[i].box;
            Geo::LL mid{(b[0] + b[2]) / 2, (b[1] + b[3]) / 2};
            for (double t = noon; t < noon + 14 * 3600; t += 60)
                if (Geo::SunElevationDeg(mid, t) < -6) {
                    dark_.dusk[i] = t;
                    break;
                }
            for (double t = dark_.dusk[i] + 3600; dark_.dusk[i] > 0 && t < dark_.dusk[i] + 20 * 3600; t += 60)
                if (Geo::SunElevationDeg(mid, t) > -6) {
                    dark_.dawn[i] = t;
                    break;
                }
        }
    }

    // the highlight glides sideways to the stretch on camera
    if (active >= 0 && active < (int)n) {
        float tx = colX[active];
        roadHlY_ = roadHlInit_ ? Ease(roadHlY_, tx, ms.highlightGlide, dt) : tx;
        roadHlInit_ = true;
    }
    roadHlA_ = Ease(roadHlA_, active >= 0 ? 1.f : 0.f, ms.rowFade, dt);
    int li = Lang::Fr() ? 1 : 0;
    const UI::Style::BoardStyle& bs = style_.board;
    auto twoLines = [&](int font, const std::wstring& t, float maxW) {
        std::wstring a = t, b;
        if (TextWidth(font, t, 0.5f) > maxW) {
            size_t cut = std::wstring::npos;
            for (size_t k = t.size(); k-- > 1;)
                if (t[k] == L' ' && TextWidth(font, t.substr(0, k), 0.5f) <= maxW) {
                    cut = k;
                    break;
                }
            if (cut != std::wstring::npos) {
                a = t.substr(0, cut);
                b = t.substr(cut + 1);
            }
        }
        return std::make_pair(a, b);
    };
    auto hasIncident = [&](const Core::Roads::RoadStatus& r) { return !r.incident[li].empty() && r.level < 4; };
    auto levelColor = [&](const Core::Roads::RoadStatus& r) { return hasIncident(r) ? C(theme_.warn) : RoadColor(r.level); };

    for (size_t i = 0; i < n; ++i)
        Card({Snap(colX[i]), Snap(top), Snap(colX[i] + colW), Snap(bottom)}, C(theme_.panelLight), levelColor(rd->routes[i]), 1.f,
             false);
    if (roadHlA_ > 0.01f) {
        D2D1_RECT_F hr{Snap(roadHlY_), Snap(top), Snap(roadHlY_ + colW), Snap(bottom)};
        float r = bs.corner, k1 = 96.f / dpi_;
        ctx_->FillRoundedRectangle(D2D1::RoundedRect(hr, r, r), Br(C(0xFFFFFF, bs.highlightFill * roadHlA_)));
        ctx_->DrawRoundedRectangle(D2D1::RoundedRect(Deflate(hr, k1 / 2, k1 / 2, k1 / 2, k1 / 2), r, r),
                                   Br(C(0xFFFFFF, bs.highlightBorder * roadHlA_)), k1);
    }
    for (size_t i = 0; i < n; ++i) {
        const Core::Roads::RoadStatus& r = rd->routes[i];
        float tx = colX[i] + 16, tr = colX[i] + colW - 14, tw = tr - tx;
        D2D1_COLOR_F col = levelColor(r);
        bool incident = hasIncident(r);

        // highway shields + on camera
        float sx = tx;
        std::wstring hw = r.highways;
        size_t pos = 0;
        while (pos <= hw.size()) {
            size_t dot = hw.find(L" · ", pos);
            std::wstring num = hw.substr(pos, dot == std::wstring::npos ? std::wstring::npos : dot - pos);
            float w = TextWidth(F_BADGE, num, 0.5f) + 12;
            D2D1_RECT_F chip{Snap(sx), top + 13, Snap(sx + w), top + 32};
            ctx_->FillRoundedRectangle(D2D1::RoundedRect(chip, 4, 4), Br(C(theme_.text, 0.92f)));
            Text(F_BADGE, num, (chip.left + chip.right) / 2, chip.bottom - 5, C(theme_.header), Align::Center, 0, 0.5f);
            sx += w + 6;
            if (dot == std::wstring::npos) break;
            pos = dot + 3;
        }
        if ((int)i == active && roadHlA_ > 0.01f) {
            std::wstring on = Lang::T(L"ON CAMERA", L"EN IMAGES");
            float ow = Text(F_BADGE, on, tr, top + 27, C(theme_.accent, roadHlA_), Align::Right, 0, 1.5f).width;
            DrawIcon(UI::Icons::Icon::Camera, {tr - ow - 13, top + 22}, 15, C(theme_.accent, roadHlA_));
        }
        Text(F_OVER_TITLE, r.name, tx, top + 58, C(theme_.text), Align::Left, tw);

        // Condition strip: the drive from the north town (left) to the south town (right), in
        // 511's own sections. All bare: one quiet line. Otherwise the sections in colour, with
        // the worst stretch pointed at and named underneath.
        float sy = top + 70, sh = 6;
        double total = 0;
        int worst = -1;
        for (const auto& sec : r.sections) {
            total += sec.km;
            worst = std::max(worst, sec.level);
        }
        bool stripLabelled = false;
        D2D1_RECT_F labelRc{0, 0, 0, 0};
        if (total <= 0 || worst <= 1) {
            float k1 = 96.f / dpi_, ly = Snap(sy + sh / 2);
            ctx_->FillRectangle({tx, ly - k1, tr, ly + k1}, Br(worst >= 0 ? C(theme_.good, 0.5f) : C(theme_.border)));
        } else {
            float x = tx, avail = tw - 2.f * (float)(r.sections.size() - 1);
            float runX0 = 0, runX1 = 0, best = -1;
            const Core::Roads::RoadStatus::Section* named = nullptr;  // longest section in the first worst run
            bool inRun = false, runDone = false;
            for (const auto& sec : r.sections) {
                float w = std::max(2.f, avail * (float)(sec.km / total));
                bool bad = sec.level == worst;
                D2D1_COLOR_F sc = sec.level < 0 ? C(theme_.textDisabled, 0.35f) : RoadColor(sec.level);
                if (!bad) sc = Alpha(sc, 0.55f);  // the problem stands out, the rest steps back
                ctx_->FillRoundedRectangle(D2D1::RoundedRect({x, bad ? sy - 1 : sy, x + w, bad ? sy + sh + 1 : sy + sh}, 3, 3), Br(sc));
                if (bad && !runDone) {
                    if (!inRun) runX0 = x;
                    inRun = true;
                    runX1 = x + w;
                    if ((float)sec.km > best) {
                        best = (float)sec.km;
                        named = &sec;
                    }
                } else if (inRun) {
                    runDone = true;
                }
                x += w + 2;
            }
            if (named) {
                std::wstring place = named->where[li];
                for (const wchar_t* pre : {L"From ", L"De ", L"Du "})
                    if (place.rfind(pre, 0) == 0) place = place.substr(wcslen(pre));
                size_t to = place.find(li ? L" à " : L" to ");
                if (to != std::wstring::npos) place = place.substr(0, to) + L" – " + place.substr(to + (li ? 3 : 4));
                float mid = (runX0 + runX1) / 2;
                // pointer under the stretch
                ComPtr<ID2D1PathGeometry> tri;
                if (SUCCEEDED(renderer_->Factory()->CreatePathGeometry(&tri))) {
                    ComPtr<ID2D1GeometrySink> sk;
                    tri->Open(&sk);
                    sk->BeginFigure({mid, sy + sh + 3}, D2D1_FIGURE_BEGIN_FILLED);
                    const D2D1_POINT_2F pts[] = {{mid + 4.5f, sy + sh + 8}, {mid - 4.5f, sy + sh + 8}};
                    sk->AddLines(pts, 2);
                    sk->EndFigure(D2D1_FIGURE_END_CLOSED);
                    sk->Close();
                    ctx_->FillGeometry(tri.Get(), Br(RoadColor(worst)));
                }
                float lw = std::min(TextWidth(F_FOOT, place, 0.5f), tw);
                float lx = std::clamp(mid - lw / 2, tx, tr - lw);
                Text(F_FOOT, place, lx, sy + 29, RoadColor(worst), Align::Left, tw, 0.5f);
                labelRc = {lx - 6, sy + 14, lx + lw + 6, sy + 32};
                stripLabelled = true;
            }
        }
        // the two towns at the ends, unless the problem label needs the room
        size_t dash = r.name.find(L" – ");
        if (dash != std::wstring::npos) {
            std::wstring a = Lang::Upper(r.name.substr(0, dash)), b = Lang::Upper(r.name.substr(dash + 3));
            float aw = TextWidth(F_COLHEAD, a, 1.f), bw = TextWidth(F_COLHEAD, b, 1.f);
            D2D1_RECT_F ar{tx, sy + 14, tx + aw, sy + 32}, br{tr - bw, sy + 14, tr, sy + 32};
            if (!stripLabelled || !Overlaps(ar, labelRc))
                Text(F_COLHEAD, a, tx, sy + 27, C(theme_.textDisabled), Align::Left, tw / 2, 1.f);
            if (!stripLabelled || !Overlaps(br, labelRc))
                Text(F_COLHEAD, b, tr, sy + 27, C(theme_.textDisabled), Align::Right, 0, 1.f);
        }

        // headline: a collision first, otherwise the worst surface report
        std::wstring head, note1, note2;
        if (incident) {
            const std::wstring& inc = r.incident[li];
            size_t on = inc.find(li ? L" sur " : L" on ");
            head = on != std::wstring::npos && on < 28 ? inc.substr(0, on) : std::wstring(Lang::T(L"Incident", L"Incident"));
            if (!head.empty()) CharUpperBuffW(&head[0], 1);  // 511's French text starts in lower case
            size_t at = inc.rfind(li ? L" à " : L" at ");
            note1 = at != std::wstring::npos ? inc.substr(at + (li ? 3 : 4)) : inc;
            note2 = Lang::T(L"Road: ", L"Chaussée : ") + Lang::Lower(r.cond[li]);
        } else {
            head = r.level < 0 ? std::wstring(Lang::T(L"No report", L"Aucun rapport")) : r.cond[li];
            if (r.level >= 2 && !r.where[li].empty() && !stripLabelled) {
                note1 = r.where[li];
                for (const wchar_t* pre : {L"From ", L"De ", L"Du "})
                    if (note1.rfind(pre, 0) == 0) note1 = note1.substr(wcslen(pre));
            }
            if (r.drifting) note2 = Lang::T(L"Drifting snow", L"Poudrerie");
            else if (r.poorVisibility) note2 = Lang::T(L"Low visibility", L"Visibilité réduite");
        }
        std::wstring low = Lang::Lower(r.cond[0]);
        UI::Icons::Icon ic = r.level == 4                              ? UI::Icons::Icon::Cross
                  : incident                                ? UI::Icons::Icon::Warning
                  : r.level < 0                             ? UI::Icons::Icon::Clock
                  : low.find(L"ice") != std::wstring::npos  ? UI::Icons::Icon::Ice
                  : low.find(L"snow") != std::wstring::npos ? UI::Icons::Icon::Snow
                  : r.level == 1                            ? UI::Icons::Icon::Drizzle
                                                            : UI::Icons::Icon::Check;
        float cy = top + 126;
        DrawIcon(ic, {tx + 10, cy - 7}, 20, col);
        int cf = TextWidth(F_HERO_TEXT, head) <= tw - 28 ? F_HERO_TEXT : F_OVER_TEXT;
        Text(cf, head, tx + 28, cy, r.level >= 2 || incident ? col : C(theme_.text), Align::Left, tw - 28);
        D2D1_COLOR_F nc = incident ? C(theme_.warn) : C(theme_.textSoft);
        if (note2.empty()) {
            auto [l1, l2] = twoLines(F_FOOT, note1, tw);
            note1 = l1;
            note2 = l2;
        }
        if (!note1.empty()) Text(F_FOOT, note1, tx, cy + 23, nc, Align::Left, tw, 0.5f);
        if (!note2.empty()) Text(F_FOOT, note2, tx, cy + 41, incident ? C(theme_.textSoft) : nc, Align::Left, tw, 0.5f);

        // bottom line: how far, and when it gets dark on that road
        float by = bottom - 13;
        if (r.km > 5) {
            int km = (int)std::lround(r.km / 10.0) * 10;
            Text(F_FOOT, L"≈ " + std::to_wstring(km) + L" km", tx, by, C(theme_.textDisabled), Align::Left, 0, 0.5f);
        }
        if (i < dark_.dusk.size() && dark_.dusk[i] > 0) {
            bool isDark = in.now >= dark_.dusk[i] && (dark_.dawn[i] <= 0 || in.now < dark_.dawn[i]);
            std::wstring d = isDark && dark_.dawn[i] > 0 ? Lang::T(L"Dark until ", L"Nuit jusqu'à ") + FormatHHMM(dark_.dawn[i])
                                                         : Lang::T(L"Dark at ", L"Nuit à ") + FormatHHMM(dark_.dusk[i]);
            float dw = Text(F_FOOT, d, tr, by, C(theme_.textDisabled), Align::Right, 0, 0.5f).width;
            DrawIcon(UI::Icons::Icon::Moon, {tr - dw - 11, by - 5}, 13, C(theme_.textDisabled));
        }
    }
    if (frame_ % 300 == 0)
        for (auto it = camBitmaps_.begin(); it != camBitmaps_.end();)
            if (frame_ - it->second.used > 600) it = camBitmaps_.erase(it);
            else ++it;
}

// One camera at a time, stretch by stretch (10 s each, cross-fading), CP24 traffic-cam style.
// Returns the stretch on camera so the list can highlight it.
int Scene::DrawFeatureCamera(const Core::Roads::RoadSnapshot& rd, D2D1_RECT_F img, double now, float dt) {
    std::vector<const Core::Roads::RoadCamera*> cams;
    for (const auto& c : rd.cameras) cams.push_back(&c);
    std::stable_sort(cams.begin(), cams.end(), [](auto* a, auto* b) { return a->route < b->route; });
    ctx_->FillRectangle(img, Br(C(theme_.background)));
    if (cams.empty()) {
        float cx = (img.left + img.right) / 2, cy = (img.top + img.bottom) / 2;
        DrawIcon(UI::Icons::Icon::Clock, {cx, cy - 10}, 22, C(theme_.textDisabled));
        Text(F_FOOT, Lang::T(L"Highway cameras loading…", L"Caméras routières en chargement…"), cx, cy + 24, C(theme_.textDisabled),
             Align::Center, img.right - img.left - 12, 1.f);
        return -1;
    }
    size_t pick = (size_t)std::fmod(std::floor(now / 10.0), (double)cams.size());
    const Core::Roads::RoadCamera* cur = cams[pick];
    if (camShown_ != cur->viewId) {
        camPrev_ = camShown_;
        camShown_ = cur->viewId;
        camMix_ = camPrev_ < 0 ? 1.f : 0.f;
    }
    camMix_ = Ease(camMix_, 1.f, style_.motion.textFade * 0.75f, dt);
    const Core::Roads::RoadCamera* prev = nullptr;
    for (auto* c : cams)
        if (c->viewId == camPrev_) prev = c;
    float k = dpi_ / 96.f;
    UINT pw = (UINT)std::lround((img.right - img.left) * k), ph = (UINT)std::lround((img.bottom - img.top) * k);
    ctx_->PushAxisAlignedClip(img, D2D1_ANTIALIAS_MODE_ALIASED);
    auto draw = [&](const Core::Roads::RoadCamera* c, float a) {
        if (!c || a <= 0.003f) return;
        ID2D1Bitmap* b = CameraBitmap(*c, pw, ph);
        if (!b) return;
        D2D1_SIZE_F s = b->GetSize();  // already scaled to cover the frame; crop the overhang
        float w = (img.right - img.left) * k, hh = (img.bottom - img.top) * k;
        D2D1_RECT_F src{(s.width - w) / 2, (s.height - hh) / 2, (s.width + w) / 2, (s.height + hh) / 2};
        ctx_->DrawBitmap(b, img, a, D2D1_INTERPOLATION_MODE_LINEAR, &src);
    };
    draw(prev, 1.f - camMix_);
    draw(cur, camMix_);
    // caption: stretch + where the camera is
    int li = Lang::Fr() ? 1 : 0;
    std::wstring route = cur->route < (int)rd.routes.size() ? rd.routes[cur->route].name : L"";
    D2D1_RECT_F strip{img.left, img.bottom - 24, img.right, img.bottom};
    ctx_->FillRectangle(strip, Br(C(theme_.header, 0.78f)));
    float rw = Text(F_COLHEAD, Lang::Upper(route), img.left + 8, img.bottom - 8, C(theme_.text), Align::Left, 0, 1.2f).width;
    Text(F_FOOT, L"  ·  " + cur->location[li], img.left + 8 + rw, img.bottom - 8, C(theme_.textSoft), Align::Left,
         img.right - img.left - rw - 16, 0.5f);
    int mins = (int)std::max(0.0, std::floor((AppClock::RealNow() - cur->fetched) / 60.0));
    if (mins >= 5) {  // only say how old a picture is once it's getting stale
        std::wstring age = Lang::Fr() ? L"il y a " + std::to_wstring(mins) + L" min" : std::to_wstring(mins) + L" min ago";
        float aw = TextWidth(F_FOOT, age, 0.5f) + 10;
        D2D1_RECT_F badge{img.right - 6 - aw, img.top + 6, img.right - 6, img.top + 22};
        ctx_->FillRoundedRectangle(D2D1::RoundedRect(badge, 4, 4), Br(C(theme_.header, 0.78f)));
        Text(F_FOOT, age, (badge.left + badge.right) / 2, badge.bottom - 4.5f, C(theme_.textSoft), Align::Center, 0, 0.5f);
    }
    ctx_->PopAxisAlignedClip();
    float k1 = 96.f / dpi_;
    ctx_->DrawRectangle(Deflate(img, k1 * 0.5f, k1 * 0.5f, k1 * 0.5f, k1 * 0.5f), Br(C(theme_.border)), k1);
    return cur->route;
}

// ====================================================================== ticker

// CP24-style crawl: closures and incidents on the roads home, weather warnings, then Canada
// headlines, each with a coloured tag. An item takes the board's language at the moment it
// enters on the right and keeps it, so nothing changes language while someone is reading it.
void Scene::DrawTicker(const FrameInput& in, float dt) {
    D2D1_RECT_F r = tickerRect_;
    if (r.bottom - r.top < 10) return;
    const UI::Style::TickerStyle& ts = style_.ticker;
    ctx_->FillRectangle({r.left - 4, r.top, r.right + 4, r.bottom + 4}, Br(C(theme_.header)));
    HLine(r.left - 4, r.right + 4, r.top, C(theme_.border));
    float width = r.right - r.left;

    // what's worth saying right now, in the current language
    auto items = [&]() {
        struct Item {
            std::wstring tag, text;
            uint32_t color;
        };
        std::vector<Item> alerts, news;
        int li = Lang::Fr() ? 1 : 0;
        if (in.roads)
            for (const auto& a : in.roads->alerts)
                alerts.push_back({Lang::T(L"ROADS", L"ROUTES"), a.text[li], a.closure ? theme_.bad : theme_.warn});
        if (in.alerts)
            for (const auto& w : *in.alerts) {
                if (w.airports.empty()) continue;
                uint32_t col = w.colour == "red" ? theme_.bad : w.colour == "orange" ? theme_.orange : w.colour == "yellow" ? theme_.warn : theme_.info;
                std::wstring t = (li ? w.nameFr : w.name) + L"  ·  " + (li ? w.areaFr : w.area);
                if (w.ends > 0) t += Lang::T(L"  ·  until ", L"  ·  jusqu'à ") + FormatHHMM(w.ends);
                alerts.push_back({Lang::T(L"WEATHER", L"MÉTÉO"), t, col});
            }
        if (alerts.empty() && in.roads && !in.roads->routes.empty())
            alerts.push_back({Lang::T(L"ROADS", L"ROUTES"),
                              Lang::T(L"No closures or collisions on the roads home right now",
                                L"Aucune fermeture ni collision sur les routes du retour pour l'instant"),
                              theme_.good});
        if (in.news && settings_->tickerNews)
            for (const auto& h : in.news->headlines[li]) news.push_back({settings_->newsSource[li], h, theme_.accent});
        // Alerts lead and keep coming back: every other item while something is happening on the
        // roads home, every third otherwise.
        bool roadTrouble = in.roads && !in.roads->alerts.empty();
        size_t every = roadTrouble ? 2 : 3;
        std::vector<Item> out;
        size_t ai = 0;
        for (size_t i = 0; i < news.size(); ++i) {
            if (i % (every - 1) == 0 && !alerts.empty()) out.push_back(alerts[ai++ % alerts.size()]);
            out.push_back(news[i]);
        }
        if (news.empty()) out = alerts;
        else
            while (ai < alerts.size()) out.push_back(alerts[ai++]);
        return out;
    };

    tickOffset_ += (double)ts.speed * dt;
    while (!ticker_.empty() && ticker_.front().x + ticker_.front().w - tickOffset_ < 0) ticker_.erase(ticker_.begin());
    for (int guard = 0; guard < 8; ++guard) {
        // The very first item starts near the left so the bar is full from the start; after that
        // items always enter from the right edge.
        float edge = !ticker_.empty() ? ticker_.back().x + ticker_.back().w
                     : tickPrimed_    ? (float)tickOffset_ + width
                                      : (float)tickOffset_ + 48;
        if (edge - (float)tickOffset_ > width + 40) break;
        auto list = items();
        if (list.empty()) break;
        const auto& it = list[tickNext_++ % list.size()];
        TickSeg sg;
        sg.tag = it.tag;
        sg.text = it.text;
        sg.color = it.color;
        sg.tagW = TextWidth(F_BADGE, sg.tag, 1.5f) + 16;
        sg.x = edge;
        tickPrimed_ = true;
        sg.w = sg.tagW + 12 + TextWidth(F_TOAST, sg.text) + ts.gap;
        ticker_.push_back(sg);
    }

    ctx_->PushAxisAlignedClip(r, D2D1_ANTIALIAS_MODE_ALIASED);
    float k = dpi_ / 96.f;
    float mid = (r.top + r.bottom) / 2;
    for (const auto& sg : ticker_) {
        float x = std::round((sg.x - (float)tickOffset_) * k) / k;  // whole device pixels: no shimmer
        if (x > r.right || x + sg.w < r.left) continue;
        D2D1_RECT_F tag{x, mid - 11, x + sg.tagW, mid + 11};
        ctx_->FillRoundedRectangle(D2D1::RoundedRect(tag, 4, 4), Br(C(sg.color, 0.18f)));
        Text(F_BADGE, sg.tag, (tag.left + tag.right) / 2, mid + 4.5f, C(sg.color), Align::Center, 0, 1.5f);
        float tx = tag.right + 12;
        Text(F_TOAST, sg.text, tx, mid + 6, C(theme_.text));
        float dotX = x + sg.w - ts.gap / 2;
        ctx_->FillEllipse(D2D1::Ellipse({dotX, mid}, 2.5f, 2.5f), Br(C(theme_.textDisabled)));
    }
    ctx_->PopAxisAlignedClip();
    // soft edges so text slides in and out instead of being cut
    if (!tickFade_) {
        D2D1_GRADIENT_STOP stops[2] = {{0.f, C(theme_.header, 1.f)}, {1.f, C(theme_.header, 0.f)}};
        ComPtr<ID2D1GradientStopCollection> coll;
        if (SUCCEEDED(ctx_->CreateGradientStopCollection(stops, 2, &coll)))
            ctx_->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0, 0}, {1, 0}), coll.Get(), &tickFade_);
    }
    if (tickFade_) {
        tickFade_->SetStartPoint({r.left, 0});
        tickFade_->SetEndPoint({r.left + 40, 0});
        ctx_->FillRectangle({r.left, r.top + 1, r.left + 40, r.bottom}, tickFade_.Get());
        tickFade_->SetStartPoint({r.right, 0});
        tickFade_->SetEndPoint({r.right - 40, 0});
        ctx_->FillRectangle({r.right - 40, r.top + 1, r.right, r.bottom}, tickFade_.Get());
    }
    if (tickOffset_ > 1e5) {  // keep positions small (float precision) on a screen that never restarts
        for (auto& sg : ticker_) sg.x -= (float)tickOffset_;
        tickOffset_ = 0;
    }
}

ID2D1Bitmap* Scene::CameraBitmap(const Core::Roads::RoadCamera& c, UINT pxW, UINT pxH) {
    CamBitmap& cb = camBitmaps_[c.viewId];
    cb.used = frame_;
    if (cb.bmp && cb.fetched == c.fetched && cb.w == pxW && cb.h == pxH) return cb.bmp.Get();
    IWICImagingFactory* wic = renderer_->Wic();
    if (!wic || !c.jpeg || pxW == 0 || pxH == 0) return cb.bmp.Get();
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> dec;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapScaler> scaler;
    ComPtr<IWICFormatConverter> conv;
    UINT fw = 0, fh = 0;
    if (FAILED(wic->CreateStream(&stream)) ||
        FAILED(stream->InitializeFromMemory((BYTE*)c.jpeg->data(), (DWORD)c.jpeg->size())) ||
        FAILED(wic->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad, &dec)) ||
        FAILED(dec->GetFrame(0, &frame)) || FAILED(frame->GetSize(&fw, &fh)) || fw == 0 || fh == 0)
        return cb.bmp.Get();
    // Scale once (Fant: a proper box filter) so the image covers the tile; drawing is then 1:1.
    double s = std::max((double)pxW / fw, (double)pxH / fh);
    UINT sw = std::max(pxW, (UINT)std::lround(fw * s)), sh = std::max(pxH, (UINT)std::lround(fh * s));
    if (FAILED(wic->CreateBitmapScaler(&scaler)) ||
        FAILED(scaler->Initialize(frame.Get(), sw, sh, WICBitmapInterpolationModeFant)) ||
        FAILED(wic->CreateFormatConverter(&conv)) ||
        FAILED(conv->Initialize(scaler.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0,
                                WICBitmapPaletteTypeMedianCut)))
        return cb.bmp.Get();
    ComPtr<ID2D1Bitmap> bmp;
    if (SUCCEEDED(ctx_->CreateBitmapFromWicBitmap(conv.Get(), nullptr, &bmp))) {
        cb.bmp = bmp;
        cb.fetched = c.fetched;
        cb.w = pxW;
        cb.h = pxH;
    }
    return cb.bmp.Get();
}

// ====================================================================== night screen

// Between the last flight and ~90 min before the next departure: no map, no board - a dim
// clock, the next departure and any weather warning. It wanders a few px so nothing burns in.
void Scene::DrawNight(const FrameInput& in) {
    const UI::Style::NightStyle& ns = style_.night;
    float b = ns.brightness;
    ctx_->FillRectangle({-8, -8, width_ + 8, height_ + 8}, Br(C(theme_.header)));
    float ph = (float)(std::fmod(in.now, (double)ns.driftPeriod) / ns.driftPeriod) * kTwoPi;
    float cx = width_ / 2 + ns.drift * std::sin(ph);
    float top = height_ * 0.26f + ns.drift * 0.6f * std::sin(ph * 2.f + 1.f);

    Text(F_HERO_LABEL, settings_->title + L"  ·  " + Widen(settings_->home), cx, top, C(theme_.accent, 0.8f * b), Align::Center, 0, 4.f);
    float clockBase = top + 196;
    Text(F_NIGHT_CLOCK, FormatHHMM(in.now), cx, clockBase, C(theme_.text, b), Align::Center, 0, 2.f);
    Text(F_NIGHT_DATE, FormatDateLine(in.now), cx, clockBase + 52, C(theme_.textSoft, b), Align::Center, 0, 5.f);

    // next departure
    const float cw = 760, ch = 136;
    D2D1_RECT_F rc{cx - cw / 2, clockBase + 100, cx + cw / 2, clockBase + 100 + ch};
    Card(rc, C(theme_.panel), C(theme_.accent), b, false);
    float x = rc.left + 34, xr = rc.right - 30;
    const Core::Flights::NextFlight* n = in.vm && in.vm->next.valid ? &in.vm->next : nullptr;
    Text(F_HERO_LABEL, n ? Lang::T(L"NEXT DEPARTURE", L"PROCHAIN DÉPART") : Lang::T(L"LAST FLIGHT TODAY", L"DERNIER VOL AUJOURD'HUI"), x,
         rc.top + 36, C(theme_.textDisabled, b), Align::Left, 0, 3.f);
    if (!n) {
        const Core::Flights::TodayItem* last = in.vm && !in.vm->today.empty() ? &in.vm->today[0] : nullptr;
        if (!last) {
            Text(F_HERO_DEST_SMALL, Lang::T(L"No flights today", L"Aucun vol aujourd'hui"), x, rc.top + 90, C(theme_.text, b));
        } else {
            float tw = Text(F_HERO_DEST, FormatHHMM(last->time), x - 2, rc.top + 92, C(theme_.text, b)).width;
            Text(F_HERO_DEST_SMALL, Lang::Upper((last->arrival ? Lang::T(L"from ", L"de ") : Lang::T(L"to ", L"vers ")) + last->place),
                 x + tw + 26, rc.top + 90, C(theme_.text, b), Align::Left, xr - x - tw - 26, 1.f);
            Text(F_HERO_TEXT,
                 last->flight + L"  ·  " +
                     (last->arrival ? (last->estimated ? Lang::T(L"arrived about", L"arrivé vers") : Lang::T(L"landed", L"posé"))
                                    : (last->estimated ? Lang::T(L"left about", L"parti vers") : Lang::T(L"left", L"parti"))),
                 x, rc.top + 120, C(theme_.textSoft, b), Align::Left, xr - x);
        }
    } else {
        float tw = Text(F_HERO_DEST, FormatHHMM(n->estDep), x - 2, rc.top + 92, C(theme_.text, b)).width;
        std::wstring when = n->laterDay ? n->dayLabel : n->countdown;
        Text(F_HERO_COUNT, when, xr, rc.top + 36, C(theme_.textSoft, b), Align::Right, 0, 2.f);
        float dx = x + tw + 26;
        Text(n->destCity.size() > 18 ? F_PLACE : F_HERO_DEST_SMALL, n->destCity, dx, rc.top + 90, C(theme_.text, b),
             Align::Left, xr - dx, 1.f);
        std::wstring sub = n->flight + (n->aircraft.empty() ? L"" : L"  ·  " + n->aircraft);
        Text(F_HERO_TEXT, sub, x, rc.top + 120, C(theme_.textSoft, b), Align::Left, xr - x);
    }

    float y = rc.bottom + 46;
    if (in.aurora.level > 0) {
        std::wstring title = Lang::T(L"NORTHERN LIGHTS", L"AURORES BORÉALES");
        std::wstring detail = L"  ·  " + AuroraText(in.aurora);
        float tw = TextWidth(F_OVER_TITLE, title, 2.f), dw = TextWidth(F_OVER_TEXT, detail);
        float lx = cx - (tw + dw + 34) / 2;
        DrawIcon(UI::Icons::Icon::Aurora, {lx + 12, y - 7}, 24, C(theme_.aurora, b));
        Text(F_OVER_TITLE, title, lx + 34, y, C(theme_.aurora, b), Align::Left, 0, 2.f);
        Text(F_OVER_TEXT, detail, lx + 34 + tw, y, C(theme_.textSoft, b));
        y += 40;
    }
    // weather warnings touching the mine or a destination (real data only)
    if (in.alerts) {
        int shown = 0;
        for (const auto& w : *in.alerts) {
            if (w.airports.empty() || shown >= 2) continue;
            uint32_t col = w.colour == "red" ? theme_.bad : w.colour == "orange" ? theme_.orange : w.colour == "yellow" ? theme_.warn : theme_.info;
            std::wstring name = Lang::Upper(Lang::Fr() ? w.nameFr : w.name);
            std::wstring area = L"  ·  " + (Lang::Fr() ? w.areaFr : w.area);
            float nw = TextWidth(F_OVER_TITLE, name, 2.f), aw = TextWidth(F_OVER_TEXT, area);
            float lx = cx - (nw + aw) / 2;
            DrawIcon(UI::Icons::Icon::Warning, {lx - 18, y - 7}, 22, C(col, b));
            Text(F_OVER_TITLE, name, lx, y, C(col, b), Align::Left, 0, 2.f);
            Text(F_OVER_TEXT, area, lx + nw, y, C(theme_.textSoft, b), Align::Left, width_ - 80 - (lx + nw));
            y += 30;
            ++shown;
        }
    }
}

// ====================================================================== header

void Scene::DrawHeader(const FrameInput& in) {
    ctx_->FillRectangle({-4, -4, width_ + 4, headerH_}, Br(C(theme_.header)));
    // EasyTrainer header: a 2 px accent line along the bottom.
    float k2 = std::max(1.f, std::round(2.f * dpi_ / 96.f)) * 96.f / dpi_;
    ctx_->FillRectangle({-4, headerH_ - k2, width_ + 4, headerH_}, Br(C(theme_.accent)));

    D2D1_RECT_F em{28, 18, 84, 74};
    ctx_->FillRoundedRectangle(D2D1::RoundedRect(em, 12, 12), Br(C(theme_.accent, 0.10f)));
    ctx_->DrawRoundedRectangle(D2D1::RoundedRect(Deflate(em, 0.8f, 0.8f, 0.8f, 0.8f), 11.5f, 11.5f),
                               Br(C(theme_.accent, 0.85f)), 1.6f);
    DrawPlane({56, 46}, 45.f, 1.05f, C(theme_.accent), false, false);

    float titleW = Text(F_TITLE, settings_->title, 104, 48, C(theme_.text), Align::Left, 0, 2.5f).width;
    float subW = Text(F_SUBTITLE, Lang::Fr() ? settings_->subtitleFr : settings_->subtitle, 105, 72, C(theme_.accent), Align::Left, 0, 3.f).width;
    float leftLimit = 104 + std::max(titleW, subW) + 48;

    float xr = width_ - 32;
    std::wstring clock = FormatHHMM(in.now);
    float cw = Text(F_CLOCK, clock, xr, 66, C(theme_.text), Align::Right, 0, 1.f).width;
    std::wstring date = FormatDateLine(in.now);
    size_t sp = date.find(L' ');
    float dx = xr - cw - 22;
    float dw1 = Text(F_DATE, date.substr(0, sp), dx, 43, C(theme_.text), Align::Right, 0, 2.f).width;
    float dw2 = Text(F_DATE, sp == std::wstring::npos ? L"" : date.substr(sp + 1), dx, 64, C(theme_.textSoft), Align::Right,
                     0, 2.f)
                    .width;
    (void)dw1;
    (void)dw2;
    (void)leftLimit;
}

// ====================================================================== map (dynamic)

void Scene::DrawPlane(D2D1_POINT_2F at, float angleDeg, float scale, D2D1_COLOR_F fill, bool outline, bool dashed,
                      float alpha) {
    if (alpha <= 0.003f) return;
    D2D1_MATRIX_3X2_F old;
    ctx_->GetTransform(&old);
    ctx_->SetTransform(Matrix3x2F::Scale(scale, scale) * Matrix3x2F::Rotation(angleDeg) *
                       Matrix3x2F::Translation(at.x, at.y) * *Matrix3x2F::ReinterpretBaseType(&old));
    fill = Alpha(fill, alpha);
    if (outline) {
        if (planeOutline_ && scale >= 0.9f)
            ctx1_->DrawGeometryRealization(planeOutline_.Get(), Br(C(theme_.header, 0.95f * alpha)));
        else
            ctx_->DrawGeometry(plane_.Get(), Br(C(theme_.header, 0.95f * alpha)), 3.2f, fixedStroke_.Get());
    }
    if (dashed) {
        ctx_->FillGeometry(plane_.Get(), Br(Alpha(fill, 0.28f)));
        ctx_->DrawGeometry(plane_.Get(), Br(fill), 1.3f, fixedDashStroke_.Get());
    } else if (planeFill_) {
        ctx1_->DrawGeometryRealization(planeFill_.Get(), Br(fill));
    } else {
        ctx_->FillGeometry(plane_.Get(), Br(fill));
    }
    ctx_->SetTransform(old);
}

void Scene::DrawAirports(double t) {
    const Core::Config::Airport* home = settings_->Home();
    for (const auto& ap : settings_->airports) {
        if (!ap.showOnMap) continue;
        D2D1_POINT_2F p = P(ap.ll());
        bool isHome = home && ap.code == home->code;
        if (isHome) {
            double ph = std::fmod(t, 3.2) / 3.2;
            float rr = 13.f + 30.f * (float)ph;
            ctx_->DrawEllipse(D2D1::Ellipse(p, rr, rr), Br(C(theme_.accent, 0.5f * (1.f - (float)ph))), 1.6f);
            ctx_->FillEllipse(D2D1::Ellipse(p, 16, 16), Br(C(theme_.accent, 0.10f)));
            ctx_->FillEllipse(D2D1::Ellipse(p, 12, 12), Br(C(theme_.header, 0.9f)));
            ctx_->DrawEllipse(D2D1::Ellipse(p, 12, 12), Br(C(theme_.accent)), 2.0f);
            if (ap.runwayTrueDeg >= 0) {
                // Runway drawn through the ring, like an aerodrome symbol on a chart.
                float a = ScreenAngle(ap.ll(), ap.runwayTrueDeg) * (float)Geo::kDeg;
                D2D1_POINT_2F d{std::sin(a) * 18.f, -std::cos(a) * 18.f};
                ctx_->DrawLine({p.x - d.x, p.y - d.y}, {p.x + d.x, p.y + d.y}, Br(C(theme_.header, 0.9f)), 6.0f);
                ctx_->DrawLine({p.x - d.x, p.y - d.y}, {p.x + d.x, p.y + d.y}, Br(C(theme_.accent)), 3.2f);
                ctx_->FillEllipse(D2D1::Ellipse(p, 3.2f, 3.2f), Br(C(theme_.header)));
            } else {
                ctx_->FillEllipse(D2D1::Ellipse(p, 4, 4), Br(C(theme_.accent)));
            }
            Text(F_AIRPORT_HOME, ap.city, p.x + 24, p.y + 2, C(theme_.accent), Align::Left, 0, 1.5f);
            Text(F_AIRPORT_CODE, Widen(ap.code), p.x + 24, p.y + 19, C(theme_.textSoft), Align::Left, 0, 1.2f);
        } else {
            ctx_->FillEllipse(D2D1::Ellipse(p, 9, 9), Br(C(theme_.header, 0.85f)));
            ctx_->DrawEllipse(D2D1::Ellipse(p, 7, 7), Br(C(theme_.text, 0.9f)), 1.8f);
            ctx_->FillEllipse(D2D1::Ellipse(p, 2.6f, 2.6f), Br(C(theme_.text)));
            Text(F_AIRPORT, ap.city, p.x + 16, p.y + 2, C(theme_.text), Align::Left, 0, 1.5f);
            Text(F_AIRPORT_CODE, Widen(ap.code), p.x + 16, p.y + 18, C(theme_.textSoft), Align::Left, 0, 1.2f);
        }
    }
}

void Scene::DrawMapDynamic(const FrameInput& in, float dt) {
    const UI::Style::MotionStyle& ms = style_.motion;
    ctx_->PushAxisAlignedClip(mapRect_, D2D1_ANTIALIAS_MODE_ALIASED);
    if (basemap_)
        ctx_->DrawBitmap(basemap_.Get(), mapRect_, 1.f, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    else
        ctx_->FillRectangle(mapRect_, Br(C(theme_.water)));
    DrawMapAlerts(in);
    DrawDayTracks(in, dt);
    DrawAirports(in.now);
    std::unordered_set<std::string> overHex;
    if (in.vm)
        for (size_t i = 0; i < in.vm->overhead.size() && i < 6; ++i) overHex.insert(in.vm->overhead[i].hex);

    std::unordered_map<std::string, const Core::Flights::Aircraft*> byHex;
    if (in.traffic)
        for (const auto& a : *in.traffic) byHex[a.hex] = &a;

    // ---- update aircraft animation state
    for (auto& kv : planes_) kv.second.alive = false;
    if (in.vm) {
        for (const auto& p : in.vm->planes) {
            std::string key = !p.key.empty() ? p.key : "hex|" + p.hex;
            PlaneAnim& pa = planes_[key];
            Geo::LL pos = p.pos;
            auto it = p.hex.empty() ? byHex.end() : byHex.find(p.hex);
            const Core::Flights::Aircraft* a = it == byHex.end() ? nullptr : it->second;
            if (a) {
                if (!pa.smoothInit) {
                    pa.smoothInit = true;
                    pa.lastFixTime = a->posTime;
                } else if (a->posTime != pa.lastFixTime) {
                    // New fix: absorb the jump and ease it out instead of teleporting.
                    pa.offLat = pa.lastTargetLat + pa.offLat - pos.lat;
                    pa.offLon = pa.lastTargetLon + pa.offLon - pos.lon;
                    if (std::fabs(pa.offLat) > 0.08 || std::fabs(pa.offLon) > 0.12) pa.offLat = pa.offLon = 0;
                    pa.lastFixTime = a->posTime;
                }
                double k = std::exp(-dt / 1.2);
                pa.offLat *= k;
                pa.offLon *= k;
                pa.lastTargetLat = pos.lat;
                pa.lastTargetLon = pos.lon;
                pos.lat += pa.offLat;
                pos.lon += pa.offLon;
            }
            float target = ScreenAngle(pos, p.track);
            D2D1_COLOR_F col = !p.tracked ? C(theme_.textDisabled, 0.9f) : ToneColor(p.tone);
            if (!pa.init) {
                pa.init = true;
                pa.alpha = mapPrimed_ ? 0.f : 1.f;  // first frame snaps, later arrivals fade in
                pa.angle = target;
                pa.color = col;
            } else {
                pa.angle += (float)Geo::AngleDiff(target, pa.angle) * (1.f - std::exp(-dt / 0.6f));
                pa.color = EaseColor(pa.color, col, ms.toneFade, dt);
            }
            pa.plane = p;
            pa.plane.pos = pos;
            pa.at = P(pos);
            pa.alive = true;
        }
    }
    for (auto it = planes_.begin(); it != planes_.end();) {
        PlaneAnim& pa = it->second;
        pa.alpha = Ease(pa.alpha, pa.alive ? 1.f : 0.f, ms.planeFade, dt);
        if (!pa.alive && pa.alpha < 0.01f) it = planes_.erase(it);
        else ++it;
    }
    mapPrimed_ = true;

    // ---- draw: background traffic, then ours
    D2D1_RECT_F vis = Deflate(mapRect_, -40, -40, -40, -40);
    std::vector<PlaneAnim*> labelled;
    for (int pass = 0; pass < 2; ++pass) {
        for (auto& kv : planes_) {
            PlaneAnim& pa = kv.second;
            const Core::Flights::MapPlane& p = pa.plane;
            if (p.tracked != (pass == 1)) continue;
            D2D1_POINT_2F pt = pa.at;
            if (pt.x < vis.left || pt.x > vis.right || pt.y < vis.top || pt.y > vis.bottom) continue;
            if (!p.tracked) {
                DrawPlane(pt, pa.angle, p.onGround ? 0.5f : 0.62f, pa.color, true, false, pa.alpha);
                auto oh = std::find_if(in.vm->overhead.begin(), in.vm->overhead.end(),
                                       [&](const Core::Flights::OverheadItem& o) { return o.hex == p.hex; });
                if (overHex.count(p.hex) && oh != in.vm->overhead.end())
                    Text(F_FOOT, Core::Flights::FormatIdent(oh->callsign), pt.x + 11, pt.y + 4, C(theme_.textDisabled, pa.alpha), Align::Left, 0, 1.f);
                continue;
            }
            if (p.hasDest && pa.alive) {
                RouteCache& rc = routes_[kv.first];
                if (!rc.path || in.now - rc.built > 2.0 || in.now < rc.built) {
                    rc.path = GreatCirclePath(p.pos, p.dest, 24);
                    rc.built = in.now;
                }
                if (rc.path) ctx_->DrawGeometry(rc.path.Get(), Br(Alpha(pa.color, 0.5f * pa.alpha)), 1.6f, dashStroke_.Get());
            }
            auto it = (p.hex.empty() || !pa.alive) ? byHex.end() : byHex.find(p.hex);
            if (it != byHex.end() && !it->second->trail.empty()) {
                D2D1_POINT_2F prev{};
                bool havePrev = false;
                for (const Core::Flights::TrailPoint& tp : it->second->trail) {
                    double age = in.now - tp.t;
                    if (age > 1500) continue;
                    D2D1_POINT_2F q = P(tp.lat, tp.lon);
                    if (havePrev) {
                        float dx = q.x - prev.x, dy = q.y - prev.y;
                        if (dx * dx + dy * dy < 9.f) continue;  // ~3 px minimum segment
                        float alpha = 0.06f + 0.6f * (float)(1.0 - age / 1500.0);
                        ctx_->DrawLine(prev, q, Br(Alpha(pa.color, alpha * pa.alpha)), 2.2f, roundStroke_.Get());
                    }
                    prev = q;
                    havePrev = true;
                }
                if (havePrev) ctx_->DrawLine(prev, pt, Br(Alpha(pa.color, 0.66f * pa.alpha)), 2.2f, roundStroke_.Get());
            }
            DrawPlane(pt, pa.angle, 1.0f, pa.color, true, p.estimated, pa.alpha);
            labelled.push_back(&pa);
        }
    }

    // ---- labels last so they sit above every aircraft; they glide when they change spot
    std::vector<D2D1_RECT_F> taken = airportLabelRects_;
    taken.insert(taken.end(), mapLabelRects_.begin(), mapLabelRects_.end());
    taken.push_back(legendRect_);
    auroraRect_ = {};
    if (in.aurora.level > 0) {
        float w = 58 + std::max(TextWidth(F_COLHEAD, Lang::T(L"NORTHERN LIGHTS", L"AURORES BORÉALES"), 2.f),
                                TextWidth(F_PLANE_SMALL, AuroraText(in.aurora))) + 18;
        auroraRect_ = {mapRect_.right - 14 - w, mapRect_.top + 14, mapRect_.right - 14, mapRect_.top + 14 + 58};
        taken.push_back(auroraRect_);
    }
    for (PlaneAnim* pa : labelled) taken.push_back({pa->at.x - 14, pa->at.y - 14, pa->at.x + 14, pa->at.y + 14});
    D2D1_RECT_F area = Deflate(mapRect_, 8, 8, 8, 8);
    for (PlaneAnim* pap : labelled) {
        PlaneAnim& pa = *pap;
        const Core::Flights::MapPlane& p = pa.plane;
        float w = std::max({TextWidth(F_PLANE, p.label), TextWidth(F_PLANE_SMALL, p.line2),
                            TextWidth(F_DELTA, p.line3)}) + 26;
        float cap = 0.f;
        float h = 68 + cap;
        D2D1_POINT_2F at = pa.at;
        D2D1_RECT_F cands[8];
        float score[8];
        for (int i = 0; i < 8; ++i) {
            float off = i < 4 ? 22.f : 52.f, voff = i < 4 ? 10.f : 42.f;
            bool right = (i % 4) < 2, up = (i % 2) == 0;
            float x0 = right ? at.x + off : at.x - off - w;
            float y0 = up ? at.y - voff - h : at.y + voff + 2;
            cands[i] = {x0, y0, x0 + w, y0 + h};
            score[i] = 1e30f;
            if (!Inside(area, cands[i])) continue;
            float overlap = 0;
            for (const auto& tr : taken) {
                if (std::fabs((tr.left + tr.right) / 2 - at.x) < 0.5f && std::fabs((tr.top + tr.bottom) / 2 - at.y) < 0.5f)
                    continue;  // this plane's own icon
                float ix = std::min(cands[i].right + 4, tr.right) - std::max(cands[i].left - 4, tr.left);
                float iy = std::min(cands[i].bottom + 4, tr.bottom) - std::max(cands[i].top - 4, tr.top);
                if (ix > 0 && iy > 0) overlap += ix * iy;
            }
            score[i] = overlap + i * 40.f;
        }
        int pick = 0;
        for (int i = 1; i < 8; ++i)
            if (score[i] < score[pick]) pick = i;
        // Hysteresis: don't hop between near-equal spots.
        if (pa.labelPick >= 0 && score[pa.labelPick] < 1e29f && score[pa.labelPick] <= score[pick] * 1.25f + 300.f)
            pick = pa.labelPick;
        pa.labelPick = pick;
        D2D1_RECT_F target = cands[pick];
        if (!pa.labelInit) {
            pa.label = target;
            pa.labelInit = true;
            pa.labelAlpha = pa.alpha;
        } else {
            pa.label.left = Ease(pa.label.left, target.left, ms.labelGlide, dt);
            pa.label.top = Ease(pa.label.top, target.top, ms.labelGlide, dt);
        }
        pa.label.right = pa.label.left + w;
        pa.label.bottom = pa.label.top + h;
        pa.labelAlpha = Ease(pa.labelAlpha, 1.f, ms.planeFade, dt);
        float a = pa.labelAlpha * pa.alpha;
        D2D1_RECT_F rc = pa.label;
        taken.push_back(rc);

        bool right = rc.left > at.x, up = rc.bottom < at.y;
        D2D1_POINT_2F corner{right ? rc.left : rc.right, up ? rc.bottom : rc.top};
        float dx = corner.x - at.x, dy = corner.y - at.y, len = std::sqrt(dx * dx + dy * dy);
        if (len > 16) {
            D2D1_POINT_2F start{at.x + dx / len * 15, at.y + dy / len * 15};
            ctx_->DrawLine(start, corner, Br(Alpha(pa.color, 0.55f * a)), 1.0f);
        }
        Card(rc, C(theme_.header, 0.9f), pa.color, a, false);
        Text(F_PLANE, p.label, rc.left + 14, rc.top + 23 + cap, C(theme_.text, a));
        Text(F_PLANE_SMALL, p.line2, rc.left + 14, rc.top + 42 + cap, C(theme_.textSoft, a));
        Text(F_DELTA, p.line3, rc.left + 14, rc.top + 59 + cap, Alpha(pa.color, a));
    }

    if (in.aurora.level > 0) {
        D2D1_RECT_F rc = auroraRect_;
        Card(rc, C(theme_.header, 0.9f), C(theme_.aurora), 1.f, false);
        DrawIcon(UI::Icons::Icon::Aurora, {rc.left + 30, (rc.top + rc.bottom) / 2}, 26, C(theme_.aurora));
        Text(F_COLHEAD, Lang::T(L"NORTHERN LIGHTS", L"AURORES BORÉALES"), rc.left + 56, rc.top + 24, C(theme_.aurora), Align::Left, 0,
             2.f);
        Text(F_PLANE_SMALL, AuroraText(in.aurora), rc.left + 56, rc.top + 44, C(theme_.textSoft));
    }

    for (auto it = routes_.begin(); it != routes_.end();) {
        if (in.now - it->second.built > 30) it = routes_.erase(it);
        else ++it;
    }
    ctx_->PopAxisAlignedClip();
}

// Every flight in or out of the mine today, as one faint layer under the aircraft. Drawn into a
// layer at full strength and composited once, so the busy Timmins corridor doesn't add up to a
// bright line where the day's tracks overlap.
void Scene::DrawDayTracks(const FrameInput& in, float dt) {
    for (auto& kv : trackGeo_) kv.second.alive = false;
    auto polyline = [&](const std::vector<D2D1_POINT_2F>& pts, ComPtr<ID2D1PathGeometry>& out) {
        out.Reset();
        if (pts.size() < 2 || FAILED(renderer_->Factory()->CreatePathGeometry(&out))) return;
        ComPtr<ID2D1GeometrySink> sink;
        out->Open(&sink);
        sink->BeginFigure(pts[0], D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddLines(pts.data() + 1, (UINT32)pts.size() - 1);
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        sink->Close();
    };
    if (in.vm) {
        for (const Core::Flights::DayTrack& t : in.vm->tracks) {
            TrackGeo& g = trackGeo_[t.key];
            size_t sig = t.pts.size() * 4 + (t.hasStart ? 1 : 0) + (t.hasEnd ? 2 : 0);
            if (g.sig != sig) {
                g.sig = sig;
                std::vector<D2D1_POINT_2F> pts;
                for (const auto& ll : t.pts) {
                    D2D1_POINT_2F q = P(ll);
                    if (!pts.empty() && std::fabs(q.x - pts.back().x) + std::fabs(q.y - pts.back().y) < 1.5f) continue;
                    pts.push_back(q);
                }
                if (pts.size() == 1 && t.pts.size() > 1) pts.push_back(P(t.pts.back()));
                polyline(pts, g.seen);
                g.gap.Reset();
                if ((t.hasStart || t.hasEnd) && !pts.empty() && SUCCEEDED(renderer_->Factory()->CreatePathGeometry(&g.gap))) {
                    ComPtr<ID2D1GeometrySink> sink;
                    g.gap->Open(&sink);
                    if (t.hasStart) {
                        sink->BeginFigure(P(t.start), D2D1_FIGURE_BEGIN_HOLLOW);
                        sink->AddLine(pts.front());
                        sink->EndFigure(D2D1_FIGURE_END_OPEN);
                    }
                    if (t.hasEnd) {
                        sink->BeginFigure(pts.back(), D2D1_FIGURE_BEGIN_HOLLOW);
                        sink->AddLine(P(t.end));
                        sink->EndFigure(D2D1_FIGURE_END_OPEN);
                    }
                    sink->Close();
                }
            }
            if (!g.init) {
                g.init = true;
                g.alpha = tracksPrimed_ ? 0.f : 1.f;  // first frame snaps, later tracks fade in
            }
            g.alive = true;
        }
    }
    tracksPrimed_ = true;

    bool any = false;
    for (auto it = trackGeo_.begin(); it != trackGeo_.end();) {
        TrackGeo& g = it->second;
        g.alpha = Ease(g.alpha, g.alive ? 1.f : 0.f, style_.motion.planeFade, dt);
        if (!g.alive && g.alpha < 0.01f) {
            it = trackGeo_.erase(it);
            continue;
        }
        any = true;
        ++it;
    }
    const UI::Style::MapStyle& ms = style_.map;
    if (!any || ms.trackAlpha <= 0.003f) return;
    ctx_->PushLayer(D2D1::LayerParameters1(mapRect_, nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(),
                                           ms.trackAlpha),
                    nullptr);
    for (auto& kv : trackGeo_) {
        const TrackGeo& g = kv.second;
        D2D1_COLOR_F c = C(theme_.track, g.alpha);
        if (g.gap) ctx_->DrawGeometry(g.gap.Get(), Br(Alpha(c, ms.trackGapShare)), ms.trackWidth, dotStroke_.Get());
        if (g.seen) ctx_->DrawGeometry(g.seen.Get(), Br(c), ms.trackWidth, roundStroke_.Get());
    }
    ctx_->PopLayer();
}

void Scene::DrawLegendAndStatus(const FrameInput& in) {
    // What the aircraft colours mean, plus today's lines (and grey traffic when it's switched on).
    struct Item {
        int glyph;  // 0 aircraft, 1 line (today's tracks)
        D2D1_COLOR_F color;
        std::wstring text;
    };
    std::vector<Item> row;
    if (in.vm && in.vm->hasSchedule)
        row = {{0, ToneColor(Core::Flights::Tone::Good), Lang::T(L"ON TIME", L"À L'HEURE")},
               {0, ToneColor(Core::Flights::Tone::Warn), Lang::T(L"DELAYED", L"RETARDÉ")},
               {0, ToneColor(Core::Flights::Tone::Early), Lang::T(L"EARLY", L"EN AVANCE")},
               {0, ToneColor(Core::Flights::Tone::Info), Lang::T(L"UNSCHEDULED", L"NON PRÉVU")}};
    else
        row = {{0, ToneColor(Core::Flights::Tone::Accent), Lang::T(L"COMING IN", L"EN ARRIVÉE")},
               {0, ToneColor(Core::Flights::Tone::Info), Lang::T(L"LEAVING", L"EN DÉPART")}};
    if (settings_->showOtherTraffic) row.push_back({0, C(theme_.textDisabled, 0.9f), Lang::T(L"OTHER TRAFFIC", L"AUTRE TRAFIC")});
    row.push_back({1, C(theme_.track), Lang::T(L"TODAY'S FLIGHTS", L"VOLS DU JOUR")});
    const std::vector<Item> rows[1] = {row};
    float total = 32;
    for (const auto& it : row) total += 24 + TextWidth(F_LEGEND, it.text, 1.f) + 22;
    total -= 22;
    D2D1_RECT_F rc{legendRect_.left, legendRect_.top, legendRect_.left + total, legendRect_.bottom};
    ctx_->FillRoundedRectangle(D2D1::RoundedRect(rc, 8, 8), Br(C(theme_.header, 0.82f)));
    ctx_->DrawRoundedRectangle(D2D1::RoundedRect(Deflate(rc, 0.5f, 0.5f, 0.5f, 0.5f), 8, 8), Br(C(theme_.border)), 1.f);
    for (int r = 0; r < 1; ++r) {
        float x = rc.left + 16, cy = (rc.top + rc.bottom) / 2;
        for (const auto& it : rows[r]) {
            if (it.glyph == 0) {
                DrawPlane({x + 8, cy}, 45.f, 0.52f, it.color, false, false);
            } else {
                float a = std::min(1.f, style_.map.trackAlpha * 1.6f);
                ctx_->DrawLine({x - 1, cy + 3}, {x + 17, cy - 3}, Br(Alpha(it.color, a)), style_.map.trackWidth,
                               roundStroke_.Get());
            }
            x += 24;
            x += Text(F_LEGEND, it.text, x, cy + 4.5f, C(theme_.textSoft), Align::Left, 0, 1.f).width + 22;
        }
    }

    std::wstring status;
    uint32_t dot = theme_.textSoft;
    bool pulse = false;
    const Core::Flights::FeedHealth& h = in.health;
    if (h.demo) {
        status = Lang::T(L"DEMO  ·  REPLAY OF A RECORDED DAY", L"DÉMO  ·  REPRISE D'UNE JOURNÉE RÉELLE");
        dot = theme_.warn;
    } else if (!in.feedConfigured) {
        status = Lang::T(L"NO LIVE FEED CONFIGURED", L"AUCUNE SOURCE EN DIRECT CONFIGURÉE");
        dot = theme_.bad;
    } else if (h.lastOk <= 0) {
        status = h.error.empty() ? std::wstring(Lang::T(L"CONNECTING TO LIVE TRACKING…", L"CONNEXION AU SUIVI EN DIRECT…"))
                                 : Lang::T(L"TRACKING OFFLINE  ·  ", L"SUIVI HORS LIGNE  ·  ") + h.error;
        dot = h.error.empty() ? theme_.textSoft : theme_.bad;
    } else {
        double age = in.now - h.lastOk;
        if (age < in.feedStaleSec) {
            status = std::wstring(Lang::T(L"LIVE  ·  ", L"EN DIRECT  ·  ")) + Lang::T(L"", L"IL Y A ") + std::to_wstring((int)std::max(0.0, age)) +
                     Lang::T(L" S AGO", L" S");
            dot = theme_.good;
            pulse = true;
        } else {
            int mins = (int)(age / 60);
            status = Lang::T(L"TRACKING DELAYED  ·  LAST UPDATE ", L"SUIVI EN RETARD  ·  DERNIÈRE MISE À JOUR IL Y A ") +
                     (mins > 0 ? std::to_wstring(mins) + Lang::T(L" MIN AGO", L" MIN") : std::to_wstring((int)age) + Lang::T(L" S AGO", L" S"));
            dot = age > 600 ? theme_.bad : theme_.warn;
        }
    }
    float xr = mapRect_.right - 24;
    float room = xr - rc.right - 30;  // never run under the legend
    float mb = mapRect_.bottom;
    float sw = Text(F_LEGEND, status, xr, mb - 36, C(theme_.textSoft), Align::Right, room - 20, 1.f).width;
    float a = pulse ? 0.7f + 0.3f * std::sin(kTwoPi * (float)std::fmod(in.now, 1000.0) / style_.motion.breathePeriod) : 1.f;
    ctx_->FillEllipse(D2D1::Ellipse({xr - sw - 12, mb - 40.5f}, 4.5f, 4.5f), Br(C(dot, a)));
    std::wstring attrib = Lang::T(L"MAP NATURAL EARTH", L"CARTE NATURAL EARTH");
    if (!h.demo && in.feedConfigured)
        attrib += L"  ·  ADS-B " + (h.source.empty() ? std::wstring(L"FEED") : h.source) + L" (ODBL)";
    if (in.roads && in.roads->updated > 0) attrib += Lang::T(L"  ·  ROADS ONTARIO 511", L"  ·  ROUTES ONTARIO 511");
    if (in.aeroEnabled) {
        if (!in.aeroError.empty()) attrib += L"  ·  " + in.aeroError;
        else if (in.aeroLastOk > 0) attrib += L"  ·  FLIGHTAWARE " + FormatHHMM(in.aeroLastOk);
    }
    Text(F_FOOT, attrib, xr, mb - 16, C(theme_.textDisabled), Align::Right, room, 1.f);
    if (!in.warning.empty())
        Text(F_LEGEND, L"⚠  " + in.warning, xr, mb - 60, C(theme_.bad), Align::Right, mapRect_.right - 60, 0.5f);
}

// ====================================================================== notifications

void Scene::DrawToasts(double now, float dt) {
    const UI::Style::ToastStyle& ts = style_.toast;
    const UI::Style::MotionStyle& ms = style_.motion;
    float cps = ms.typeCharsPerSec;
    const float h = 48;
    float x0 = mapRect_.left + ts.edge;
    float y = mapRect_.top + ts.edge;
    int index = 0;
    for (auto& t : toasts_) {
        bool slot = index < ts.maxVisible && !t.dying;
        if (slot && !t.shown) {
            t.shown = true;
            t.typed.Set(t.Shown(), now, cps, false);  // starts typing when it actually appears
            t.holdFrom = now;
        }
        if (t.shown && langSwitched_) t.typed.Set(t.Shown(), now, cps, true);  // new language: no retyping
        if (t.shown && !t.dying) {
            double holdStart = std::max(t.holdFrom, t.typed.DoneAt(cps));
            if (now > holdStart + ts.holdSec) t.dying = true;
        }
        if (!t.init && slot) {
            t.init = true;
            t.y = y - h;  // slides in by its own height while fading in
            t.alpha = 0;
        }
        if (t.init) {
            t.y = Ease(t.y, y, ms.rowGlide, dt);
            t.alpha = Ease(t.alpha, slot ? 1.f : 0.f, ms.rowFade, dt);
        }
        if (slot) {
            y += h + ts.gap;
            ++index;
        }
    }
    toasts_.erase(std::remove_if(toasts_.begin(), toasts_.end(),
                                 [](const Toast& t) { return (t.dying || t.init) && t.alpha < 0.01f && (t.dying || !t.shown); }),
                  toasts_.end());

    for (const auto& t : toasts_) {
        if (!t.init || t.alpha < 0.01f) continue;
        float a = t.alpha;
        std::wstring badge = t.count > 1 ? L"×" + std::to_wstring(t.count) : L"";
        float bw = badge.empty() ? 0 : TextWidth(F_BADGE, badge, 0.5f) + 14;
        float w = std::clamp(TextWidth(F_TOAST, t.Shown()) + 34 + 30 + (bw > 0 ? bw + 10 : 0), 260.f, ts.width);
        D2D1_RECT_F rc{x0, t.y, x0 + w, t.y + h};
        D2D1_COLOR_F tone = ToneColor(t.tone);
        Card(rc, C(theme_.header, 0.95f), tone, a, true);
        float textMax = w - 34 - 30 - (bw > 0 ? bw + 10 : 0);
        DrawEventIcon(t.kind, {rc.left + 28, rc.top + h / 2}, 20, tone, a);
        Text(F_TOAST, t.typed.Visible(now, style_.motion.typeCharsPerSec), rc.left + 46, rc.top + 29, C(theme_.text, a),
             Align::Left, textMax);
        if (!badge.empty()) {
            D2D1_RECT_F b{rc.right - 12 - bw, rc.top + 14, rc.right - 12, rc.top + 34};
            ctx_->FillRoundedRectangle(D2D1::RoundedRect(b, 4, 4), Br(Alpha(tone, 0.18f * a)));
            Text(F_BADGE, badge, (b.left + b.right) / 2, b.top + 14.5f, Alpha(tone, a), Align::Center, 0, 0.5f);
        }
        // 2 px bar counting down the reading time (full while the text is still typing).
        double holdStart = std::max(t.holdFrom, t.typed.DoneAt(style_.motion.typeCharsPerSec));
        float left = (float)std::clamp(1.0 - (now - holdStart) / style_.toast.holdSec, 0.0, 1.0);
        if (now < holdStart) left = 1;
        ctx_->FillRectangle({rc.left + 6, rc.bottom - 3, rc.left + 6 + (w - 12) * left, rc.bottom - 1},
                            Br(Alpha(tone, 0.7f * a)));
    }
}

// ====================================================================== board

namespace {
struct Cols {
    float x0, x1, cw, flightW, placeX, placeW, schedX, estX, statusX;
};
Cols BoardCols(const D2D1_RECT_F& board, float inset) {
    Cols c;
    c.x0 = board.left + inset;
    c.x1 = board.right - 28;
    c.cw = c.x1 - c.x0;
    c.flightW = c.cw * 0.25f;
    c.placeX = c.cw * 0.265f;
    c.placeW = c.cw * 0.30f;
    c.schedX = c.cw * 0.585f;
    c.estX = c.cw * 0.70f;
    c.statusX = c.cw * 0.815f;
    return c;
}
}  // namespace

void Scene::DrawPill(const RowAnim& ra, D2D1_RECT_F rc, double now, float a) {
    const UI::Style::MotionStyle& ms = style_.motion;
    float pulse = ra.row.pulse
                      ? ms.pillPulseAlpha * (0.5f + 0.5f * std::sin(kTwoPi * (float)std::fmod(now, 1000.0) / ms.breathePeriod + ra.phase))
                      : 0.f;
    D2D1_COLOR_F c = ra.statusCol;
    ctx_->FillRoundedRectangle(D2D1::RoundedRect(rc, 6, 6), Br(Alpha(c, (0.12f + pulse * 0.5f) * a)));
    ctx_->DrawRoundedRectangle(D2D1::RoundedRect(Deflate(rc, 0.6f, 0.6f, 0.6f, 0.6f), 6, 6),
                               Br(Alpha(c, (0.55f + pulse) * a)), 1.2f);
    float cx = (rc.left + rc.right) / 2, by = (rc.top + rc.bottom) / 2 + 5.f;
    if (ra.statusMix < 1.f && !ra.prevStatus.empty())
        Text(F_PILL, ra.prevStatus, cx, by, Alpha(c, std::min(ms.oldTextMaxAlpha, 1.f - ra.statusMix) * a), Align::Center, 0, 1.2f);
    Text(F_PILL, ra.row.status, cx, by, Alpha(c, ra.statusMix * a), Align::Center, 0, 1.2f);
}

void Scene::DrawRow(const RowAnim& ra, double now) {
    const UI::Style::BoardStyle& bs = style_.board;
    const UI::Style::MotionStyle& ms = style_.motion;
    const Core::Flights::BoardRow& r = ra.row;
    Cols c = BoardCols(boardRect_, bs.sideInset);
    float a = ra.alpha;
    float y = Snap(rowsTop_[ra.section] + ra.y + ra.rise);
    HLine(c.x0 - 10, c.x1 + 10, y + bs.rowHeight - 1, C(theme_.border, 0.5f * a));
    float b1 = y + bs.rowHeight * 0.434f, b2 = y + bs.rowHeight * 0.763f;

    if (r.live) {
        float br = 0.7f + 0.3f * std::sin(kTwoPi * (float)std::fmod(now, 1000.0) / ms.breathePeriod + ra.phase);
        D2D1_POINT_2F dp{boardRect_.left + 15, b1 - 9};
        ctx_->FillEllipse(D2D1::Ellipse(dp, 7.5f, 7.5f), Br(C(theme_.good, 0.12f * br * a)));
        ctx_->FillEllipse(D2D1::Ellipse(dp, 3.5f, 3.5f), Br(C(theme_.good, br * a)));
    }
    Text(F_FLIGHT, r.flight, c.x0, b1, C(r.unscheduled ? theme_.info : theme_.text, a), Align::Left, c.flightW, 0.5f);
    Text(F_SUB, r.sub, c.x0, b2, C(theme_.textSoft, a), Align::Left, c.flightW + 6);

    int placeFont = TextWidth(F_PLACE, r.place, 1.f) > c.placeW ? F_PLACE_SMALL : F_PLACE;
    Text(placeFont, r.place, c.x0 + c.placeX, b1, C(r.unscheduled && r.place == Lang::T(L"UNSCHEDULED", L"NON PRÉVU") ? theme_.textSoft : theme_.text, a),
         Align::Left, c.placeW, 1.f);
    if (ra.progress >= 0) {
        D2D1_COLOR_F tc = r.statusTone == Core::Flights::Tone::Info ? ToneColor(Core::Flights::Tone::Info) : ra.estCol;
        float bx0 = c.x0 + c.placeX, bx1 = bx0 + c.placeW - 28, by = b2 - 5;
        float fx = bx0 + (bx1 - bx0) * std::clamp(ra.progress, 0.f, 1.f);
        ctx_->FillRoundedRectangle(D2D1::RoundedRect({bx0, by - 1.5f, bx1, by + 1.5f}, 1.5f, 1.5f), Br(C(theme_.border, a)));
        ctx_->FillRoundedRectangle(D2D1::RoundedRect({bx0, by - 1.5f, fx, by + 1.5f}, 1.5f, 1.5f), Br(Alpha(tc, 0.85f * a)));
        ctx_->FillEllipse(D2D1::Ellipse({bx1, by}, 3, 3), Br(C(theme_.textDisabled, a)));
        DrawPlane({fx, by}, 90.f, 0.46f, tc, false, false, a);
    } else {
        Text(F_PLACESUB, r.placeSub, c.x0 + c.placeX, b2, Alpha(ToneColor(r.placeSubTone), a), Align::Left,
             c.cw * 0.31f);
    }

    Text(F_TIME, r.sched, c.x0 + c.schedX, b1, C(theme_.textSoft, a));
    if (ra.estMix < 1.f && !ra.prevEst.empty())
        Text(F_TIME, ra.prevEst, c.x0 + c.estX, b1, Alpha(ra.estCol, std::min(ms.oldTextMaxAlpha, 1.f - ra.estMix) * a));
    Text(F_TIME, r.est, c.x0 + c.estX, b1, Alpha(ra.estCol, ra.estMix * a));
    Text(F_DELTA, ra.delta.Visible(now, ms.typeCharsPerSec), c.x0 + c.estX, b2, Alpha(ToneColor(r.deltaTone), a),
         Align::Left, c.cw - c.estX, 0.8f);

    D2D1_RECT_F pill{c.x0 + c.statusX, b1 - 24, c.x1, b1 + 7};
    DrawPill(ra, pill, now, a);
}

void Scene::DrawSectionHeader(const wchar_t* title, const wchar_t* placeHead, bool departures, size_t total,
                              size_t shown, float y) {
    const UI::Style::BoardStyle& bs = style_.board;
    Cols c = BoardCols(boardRect_, bs.sideInset);
    const Core::Config::Airport* home = settings_->Home();
    DrawPlane({c.x0 + 9, y + 29}, departures ? 45.f : 135.f, 0.6f, C(theme_.accent), false, false);
    float tw = Text(F_SECTION, title, c.x0 + 30, y + 37, C(theme_.text), Align::Left, 0, 3.f).width;
    ctx_->FillRectangle({c.x0 + 30, y + 46, c.x0 + 30 + std::min(tw, 46.f), y + 48.5f}, Br(C(theme_.accent)));
    std::wstring right;
    if (total > shown) right = L"+" + std::to_wstring(total - shown) + Lang::T(L" MORE", L" DE PLUS");
    else if (home) right = (departures ? Lang::T(L"FROM ", L"DE ") : Lang::T(L"TO ", L"VERS ")) + home->city;
    Text(F_COLHEAD, right, c.x1, y + 36, C(theme_.textDisabled), Align::Right, 0, 2.f);
    y += bs.sectionHeight;
    float hb = y + bs.columnHeight * 0.64f;
    Text(F_COLHEAD, Lang::T(L"FLIGHT", L"VOL"), c.x0, hb, C(theme_.textDisabled), Align::Left, 0, 2.f);
    Text(F_COLHEAD, placeHead, c.x0 + c.placeX, hb, C(theme_.textDisabled), Align::Left, 0, 2.f);
    Text(F_COLHEAD, Lang::T(L"SCHED", L"PRÉVU"), c.x0 + c.schedX, hb, C(theme_.textDisabled), Align::Left, 0, 2.f);
    Text(F_COLHEAD, Lang::T(L"EST", L"ESTIMÉ"), c.x0 + c.estX, hb, C(theme_.textDisabled), Align::Left, 0, 2.f);
    Text(F_COLHEAD, Lang::T(L"STATUS", L"STATUT"), c.x0 + c.statusX, hb, C(theme_.textDisabled), Align::Left, 0, 2.f);
    HLine(c.x0 - 10, c.x1 + 10, y + bs.columnHeight - 1, C(theme_.border));
}

std::wstring Scene::WeatherLine(const Core::Weather::Metar& m, std::string* fltCat) const {
    std::wstring s;
    if (m.tempC > -200) {
        int t = (int)std::lround(m.tempC);
        s = (t < 0 ? std::wstring(L"−") : std::wstring()) + std::to_wstring(std::abs(t)) + L"°";
    }
    const std::wstring& cond = Cond(m);
    if (!cond.empty()) s += (s.empty() ? L"" : L"  ") + (Lang::Fr() ? Lang::SentenceCase(cond) : Core::Flights::TitleCase(cond));
    if (m.windKt > 0)
        s += L"  ·  " + std::wstring(m.windDir >= 0 ? Compass(m.windDir) : L"") + L" " + std::to_wstring(m.windKt) +
             L" kt" + (m.gustKt > 0 ? Lang::T(L" gusting ", L" rafales ") + std::to_wstring(m.gustKt) : L"");
    if (fltCat) *fltCat = m.fltCat;
    return s;
}

void Scene::DrawAlertStrip(D2D1_RECT_F rc, double now, float a) {
    if (alertShown_.empty()) return;
    size_t n = alertShown_.size();
    double cycle = now / 8.0;  // several alerts take turns, cross-fading
    size_t idx = n > 1 ? (size_t)std::fmod(std::floor(cycle), (double)n) : 0;
    float frac = (float)(cycle - std::floor(cycle));
    float ta = n > 1 ? std::min(1.f, frac * 6.f) * std::min(1.f, (1.f - frac) * 6.f) : 1.f;
    const Core::Extras::WeatherAlert& w = alertShown_[idx];
    uint32_t col = w.colour == "red" ? theme_.bad : w.colour == "orange" ? theme_.orange : w.colour == "yellow" ? theme_.warn : theme_.info;
    Card(rc, C(theme_.panelLight), C(col), a, false);  // like EasyTrainer notifications: plain card, coloured accent
    DrawIcon(UI::Icons::Icon::Warning, {rc.left + 32, (rc.top + rc.bottom) / 2}, 28, C(col, a));
    std::wstring title = Lang::Upper(Lang::Fr() ? w.nameFr : w.name);
    std::wstring sub = Lang::Fr() ? w.areaFr : w.area;
    if (w.ends > 0) {
        double hrs = (w.ends - now) / 3600.0;
        sub += Lang::T(L"  ·  until ", L"  ·  jusqu'à ") +
               (hrs < 20 ? FormatHHMM(w.ends) : std::wstring(Lang::DayShort(LocalDateOf(w.ends).wday)) + L" " + FormatHHMM(w.ends));
    }
    Text(F_ALERT_TITLE, title, rc.left + 58, rc.top + 27, C(col, a * ta), Align::Left, rc.right - rc.left - 160, 1.5f);
    Text(F_OVER_TEXT, sub, rc.left + 58, rc.top + 48, C(theme_.textSoft, a * ta), Align::Left, rc.right - rc.left - 160);
    if (n > 1)
        Text(F_COLHEAD, std::to_wstring(idx + 1) + Lang::T(L" OF ", L" DE ") + std::to_wstring(n), rc.right - 18, rc.top + 36,
             C(theme_.textDisabled, a), Align::Right, 0, 2.f);
}

// The main card: the flight on its way to the mine, where it's coming from, and when it
// touches down. All live tracking; when it's under radar coverage near the strip it says so.
void Scene::DrawInbound(D2D1_RECT_F rc, const FrameInput& in, float dt) {
    const UI::Style::MotionStyle& ms = style_.motion;
    const Core::Flights::ViewModel& vm = *in.vm;
    const Core::Flights::InboundInfo* f = vm.inbound.empty() ? nullptr : &vm.inbound[0];
    double now = in.now;
    float cps = ms.typeCharsPerSec;
    InboundAnim& h = inbound_;
    std::string key = f ? f->key : "none";

    auto stageText = [&](int st) -> std::wstring {
        switch (st) {
            case 1: return Lang::T(L"ON APPROACH", L"EN APPROCHE");
            case 2: return Lang::T(L"BELOW RADAR", L"HORS RADAR");
            case 3: return Lang::T(L"ARRIVED", L"ARRIVÉ");
            default: return Lang::T(L"EN ROUTE", L"EN ROUTE");
        }
    };
    auto stageTone = [](int st) { return st == 2 ? Core::Flights::Tone::Warn : st == 0 ? Core::Flights::Tone::Info : Core::Flights::Tone::Good; };
    auto countdownFor = [&](const Core::Flights::InboundInfo& x) -> std::wstring {
        if (x.stage == 3)
            return (x.estimated ? Lang::T(L"ARRIVED ABOUT ", L"ARRIVÉ VERS ") : Lang::T(L"LANDED ", L"POSÉ À ")) + FormatHHMM(x.eta);
        double mins = (x.eta - now) / 60.0;
        if (mins <= 0.5) return Lang::T(L"LANDING NOW", L"ATTERRISSAGE");
        int m = (int)std::ceil(mins);
        wchar_t b[64];
        if (m >= 60) swprintf_s(b, Lang::T(L"LANDS IN %dH %02dM", L"ATTERRIT DANS %d H %02d"), m / 60, m % 60);
        else if (x.estimated) swprintf_s(b, Lang::T(L"LANDS IN ABOUT %d MIN", L"ATTERRIT DANS ENV. %d MIN"), m);
        else swprintf_s(b, Lang::T(L"LANDS IN %d MIN", L"ATTERRIT DANS %d MIN"), m);
        return b;
    };

    auto take = [&](const Core::Flights::InboundInfo* x) {
        h.has = x != nullptr;
        if (x) h.shown = *x;
        h.key = key;
    };
    std::wstring status = f ? stageText(f->stage) : L"";
    if (!h.init) {
        h.init = true;
        take(f);
        h.alpha = 1;
        h.rise = 0;
        h.status = status;
        h.statusCol = h.timeCol = ToneColor(f ? stageTone(f->stage) : Core::Flights::Tone::Neutral);
        h.countdown.Set(f ? countdownFor(*f) : L"", now, cps, true);
        h.progress = f ? (float)f->progress : -1.f;
    } else if (key != h.key) {
        // A different flight: fade the old one out, swap while invisible, fade the new one in.
        h.alpha = Ease(h.alpha, 0.f, ms.rowFade * 1.5f, dt);
        if (h.alpha < 0.03f) {
            take(f);
            h.alpha = 0;
            h.rise = ms.entranceRise;
            h.status = status;
            h.prevStatus.clear();
            h.statusMix = 1;
            h.statusCol = h.timeCol = ToneColor(f ? stageTone(f->stage) : Core::Flights::Tone::Neutral);
            h.countdown = Typed();
            h.countdown.Set(f ? countdownFor(*f) : L"", now, cps, false);
            h.progress = f ? (float)f->progress : -1.f;
        }
    } else {
        if (status != h.status && !langSwitched_) {
            h.prevStatus = h.status;
            h.statusMix = 0;
        }
        h.status = status;
        take(f);
        h.alpha = Ease(h.alpha, 1.f, ms.rowFade, dt);
        h.rise = Ease(h.rise, 0.f, ms.rowFade, dt);
        h.countdown.Set(f ? countdownFor(*f) : L"", now, cps, langSwitched_);
    }
    const Core::Flights::InboundInfo* s = h.has ? &h.shown : nullptr;
    Core::Flights::Tone tone = s ? stageTone(s->stage) : Core::Flights::Tone::Neutral;
    h.statusCol = EaseColor(h.statusCol, ToneColor(tone), ms.toneFade, dt);
    h.timeCol = EaseColor(h.timeCol, ToneColor(tone), ms.toneFade, dt);
    h.statusMix = Ease(h.statusMix, 1.f, ms.textFade, dt);
    if (!s || s->progress < 0) h.progress = -1;
    else if (h.progress < 0) h.progress = (float)s->progress;
    else h.progress = Ease(h.progress, (float)s->progress, ms.progress, dt);

    Card(rc, C(theme_.panelLight), C(theme_.accent), 1.f, true);
    float a = h.alpha, L = rc.left + 30, R = rc.right - 30, Tp = Snap(rc.top + h.rise);
    std::wstring home = settings_->Home() ? settings_->Home()->city : L"";
    Text(F_HERO_LABEL, Lang::T(L"ON ITS WAY TO ", L"EN ROUTE VERS ") + home, L, Tp + 40, C(theme_.textDisabled, a), Align::Left, 0, 3.f);

    if (!s) {
        Text(F_HERO_DEST_SMALL, Lang::T(L"No flights on the way", L"Aucun vol en route"), L, Tp + 110, C(theme_.textSoft, a));
        Text(F_HERO_TEXT,
             Lang::T(L"A flight shows up here as soon as it takes off for ", L"Un vol s'affiche ici dès qu'il décolle vers ") +
                 Core::Flights::TitleCase(home) + L".",
             L, Tp + 150, C(theme_.textDisabled, a), Align::Left, R - L);
        for (const auto& t : vm.today) {
            if (!t.arrival) continue;
            HLine(L, R, Tp + 176, C(theme_.border, 0.5f * a));
            DrawPlane({L + 10, Tp + 210}, 135.f, 0.6f, C(theme_.accent), false, false, a);
            Text(F_HERO_LABEL, Lang::T(L"LAST ARRIVAL", L"DERNIÈRE ARRIVÉE"), L + 30, Tp + 215, C(theme_.accent, a), Align::Left, 0, 2.5f);
            Text(F_HERO_TEXT,
                 t.flight + Lang::T(L" from ", L" de ") + t.place + L"  ·  " +
                     (t.estimated ? Lang::T(L"about ", L"vers ") : L"") + FormatHHMM(t.time),
                 L + 230, Tp + 215, C(theme_.textSoft, a), Align::Left, R - L - 230);
            break;
        }
        return;
    }

    // status pill
    D2D1_RECT_F pill{R - 178, Tp + 16, R, Tp + 52};
    float pulse = s->stage == 1 ? ms.pillPulseAlpha * (0.5f + 0.5f * std::sin(kTwoPi * (float)std::fmod(now, 1000.0) / ms.breathePeriod)) : 0.f;
    ctx_->FillRoundedRectangle(D2D1::RoundedRect(pill, 7, 7), Br(Alpha(h.statusCol, (0.14f + pulse * 0.5f) * a)));
    ctx_->DrawRoundedRectangle(D2D1::RoundedRect(Deflate(pill, 0.6f, 0.6f, 0.6f, 0.6f), 7, 7),
                               Br(Alpha(h.statusCol, (0.6f + pulse) * a)), 1.2f);
    float pcx = (pill.left + pill.right) / 2;
    if (h.statusMix < 1.f && !h.prevStatus.empty())
        Text(F_PILL, h.prevStatus, pcx, Tp + 39, Alpha(h.statusCol, std::min(ms.oldTextMaxAlpha, 1.f - h.statusMix) * a),
             Align::Center, 0, 1.5f);
    Text(F_PILL, h.status, pcx, Tp + 39, Alpha(h.statusCol, h.statusMix * a), Align::Center, 0, 1.5f);

    // from where + touchdown time
    std::wstring from = Lang::T(L"FROM ", L"DE ") + s->fromCity;
    std::wstring time = FormatHHMM(s->eta);
    float timeW = TextWidth(F_HERO_TIME, time);
    float fromMax = R - L - timeW - 40;
    int fromFont = TextWidth(F_HERO_DEST, from, 2.f) > fromMax ? F_HERO_DEST_SMALL : F_HERO_DEST;
    Text(fromFont, from, L, Tp + 112, C(theme_.text, a), Align::Left, fromMax, 2.f);
    Text(F_HERO_TIME, time, R, Tp + 116, C(theme_.text, a), Align::Right);
    std::wstring line2 = s->flight + (s->aircraft.empty() ? L"" : L"  ·  " + s->aircraft);
    Text(F_HERO_TEXT, line2, L, Tp + 150, C(theme_.textSoft, a), Align::Left, R - L - 340);
    Text(F_HERO_COUNT, h.countdown.Visible(now, cps), R, Tp + 151, C(theme_.text, a), Align::Right, 0, 1.f);
    HLine(L, R, Tp + 176, C(theme_.border, 0.5f * a));

    // where it is right now
    float tx = L + 34;
    std::wstring text;
    if (s->stage == 3) {
        text = Lang::T(L"At ", L"À ") + Core::Flights::TitleCase(home);
    } else if (s->stage == 2) {
        text = Lang::T(L"Below radar coverage near the strip · estimated", L"Hors couverture radar près de la piste · estimé");
    } else if (s->distNm >= 0) {
        // passengers' units: km and km/h (feet stay - that's how altitude is said in Canada)
        int km = (int)std::lround(s->distNm * 1.852), kmh = (int)std::lround(s->gsKt * 1.852);
        text = std::to_wstring(km) + Lang::T(L" km away", L" km") + L"  ·  " + Core::Flights::FormatAltitude(s->altFt) + L"  ·  " +
               std::to_wstring(kmh) + L" km/h";
    }
    DrawPlane({L + 10, Tp + 210}, s->stage == 3 ? 90.f : 45.f, 0.6f, C(theme_.accent), false, false, a);
    Text(F_HERO_TEXT, text, tx, Tp + 215, C(s->stage == 2 ? theme_.warn : theme_.text, a), Align::Left, R - tx);
    if (s->stage < 3 && h.progress >= 0) {
        float by = Tp + 242, fx = tx + (R - tx) * std::clamp(h.progress, 0.f, 1.f);
        ctx_->FillRoundedRectangle(D2D1::RoundedRect({tx, by - 2, R, by + 2}, 2, 2), Br(C(theme_.border, a)));
        ctx_->FillRoundedRectangle(D2D1::RoundedRect({tx, by - 2, fx, by + 2}, 2, 2), Br(C(theme_.accent, 0.9f * a)));
        ctx_->FillEllipse(D2D1::Ellipse({R, by}, 4, 4), Br(C(theme_.accent, a)));
        DrawPlane({fx, by}, 90.f, 0.55f, C(theme_.accent), true, s->stage == 2, a);
        Text(F_COLHEAD, s->fromCity, tx, by + 20, C(theme_.textDisabled, a), Align::Left, 0, 1.5f);
        Text(F_COLHEAD, home, R, by + 20, C(theme_.textDisabled, a), Align::Right, 0, 1.5f);
    }

    // when it left, and how fresh the position is
    float wy = Tp + 292;
    if (s->left > 0)
        Text(F_HERO_LABEL, Lang::T(L"LEFT ", L"PARTI DE ") + s->fromCity + Lang::T(L" AROUND ", L" VERS ") + FormatHHMM(s->left), L, wy,
             C(theme_.textDisabled, a), Align::Left, 0, 2.5f);
    if (s->stage == 2 && s->lastSeen > 0)  // only worth saying when the position is an estimate
        Text(F_HERO_LABEL, Lang::T(L"LAST SEEN ", L"DERNIÈRE POSITION ") + FormatHHMM(s->lastSeen), R, wy, C(theme_.textSoft, a),
             Align::Right, 0, 2.f);
}

// WEATHER ───────────────────────────────────────────────
//  SUDBURY          NORTH BAY        TIMMINS          TORONTO
//  [icon] 3°        [icon] 1°  ...   (condition, wind)
void Scene::DrawWeatherCard(D2D1_RECT_F rc, const FrameInput& in) {
    const auto& wx = *in.weather;
    SectionBreak(Lang::T(L"WEATHER", L"MÉTÉO"), rc.left + 4, rc.right - 4, rc.top + 20);
    size_t n = std::min<size_t>(wx.size(), 4);
    if (n == 0) return;
    float top = rc.top + 36, w = (rc.right - rc.left) / n;
    for (size_t i = 0; i < n; ++i) {
        const Core::Weather::Metar& m = wx[i];
        float x = rc.left + i * w + (i ? 18.f : 4.f), tw = w - 22;
        if (i) {
            float vx = Snap(rc.left + i * w);
            ctx_->FillRectangle({vx, top + 6, vx + 96.f / dpi_, rc.bottom - 4}, Br(C(theme_.border, 0.5f)));
        }
        Text(F_HERO_LABEL, m.place, x, top + 18, C(theme_.textSoft), Align::Left, tw, 2.f);
        DrawIcon(UI::Icons::WeatherIcon(m.wx, m.cover, IsDay(m, in.now)), {x + 18, top + 50}, 36, C(theme_.text));
        std::wstring temp = L"—";
        if (m.tempC > -200) {
            int t = (int)std::lround(m.tempC);
            temp = (t < 0 ? std::wstring(L"−") : std::wstring()) + std::to_wstring(std::abs(t)) + L"°";
        }
        float tx = x + 46;
        float tWidth = Text(F_HERO_DEST_SMALL, temp, tx, top + 62, C(theme_.text)).width;
        float wxx = tx + tWidth + 12;
        if (m.windKt == 0) {
            Text(F_OVER_TEXT, Lang::T(L"calm", L"calme"), wxx, top + 60, C(theme_.textSoft));
        } else if (m.windKt > 0) {
            int kmh = (int)std::lround(m.windKt * 1.852), gust = m.gustKt > 0 ? (int)std::lround(m.gustKt * 1.852) : 0;
            if (m.windDir >= 0) {
                DrawIcon(UI::Icons::Icon::WindArrow, {wxx + 6, top + 54}, 12, C(theme_.textSoft), (float)m.windDir + 180.f);
                wxx += 16;
            }
            Text(F_OVER_TEXT, std::to_wstring(kmh) + (gust > kmh ? L"–" + std::to_wstring(gust) : L"") + L" km/h", wxx, top + 60,
                 C(theme_.textSoft), Align::Left, x + tw - wxx);
        }
        const std::wstring& cond = Cond(m);
        if (!cond.empty())
            Text(F_OVER_TEXT, Lang::Fr() ? Lang::SentenceCase(cond) : Core::Flights::TitleCase(cond), x, top + 88, C(theme_.textSoft), Align::Left, tw);
    }
}

// TODAY ─────────────────────────────────────────────────
// [✈] PAG 4330   from North Bay                      arrived about 10:22
float Scene::DrawToday(float top, float bottom, const FrameInput& in) {
    const auto& list = in.vm->today;
    const float rowH = 44;
    float x0 = boardRect_.left + 24, x1 = boardRect_.right - 24, w = x1 - x0;
    size_t fit = (size_t)std::max(0.f, std::floor((bottom - top - 36) / rowH));
    if (fit == 0) return top;
    float t = Snap(top);
    SectionBreak(Lang::T(L"TODAY", L"AUJOURD'HUI"), x0 + 4, x1 - 4, t + 20);
    if (list.empty()) {
        Text(F_OVER_TEXT, Lang::T(L"Nothing has landed or left yet today.", L"Rien n'a encore atterri ni décollé aujourd'hui."),
             x0 + 4, t + 64, C(theme_.textDisabled), Align::Left, w);
        return t + 84;
    }
    size_t n = std::min(fit, list.size());
    for (size_t k = 0; k < n; ++k) {
        const Core::Flights::TodayItem& it = list[k];
        float y = t + 36 + k * rowH, base = y + 28;
        DrawPlane({x0 + 14, y + 22}, it.arrival ? 135.f : 45.f, 0.5f, C(theme_.textSoft), false, false);
        Text(F_OVER_TITLE, it.flight, x0 + 36, base, C(theme_.text), Align::Left, w * 0.2f);
        Text(F_OVER_TEXT, (it.arrival ? Lang::T(L"from ", L"de ") : Lang::T(L"to ", L"vers ")) + it.place, x0 + w * 0.24f, base,
             C(theme_.textSoft), Align::Left, w * 0.38f);
        std::wstring when = it.arrival ? (it.estimated ? Lang::T(L"arrived about ", L"arrivé vers ") : Lang::T(L"landed ", L"posé à "))
                                       : (it.estimated ? Lang::T(L"left about ", L"parti vers ") : Lang::T(L"left ", L"parti à "));
        Text(F_OVER_TEXT, when + FormatHHMM(it.time), x1 - 4, base, C(theme_.textSoft), Align::Right);
        HLine(x0, x1, y + rowH - 1, C(theme_.border, 0.5f));
    }
    return t + 36 + n * rowH + 18;
}

float Scene::DrawOverhead(float top, float bottom, const FrameInput& in, float dt) {
    const UI::Style::BoardStyle& bs = style_.board;
    const UI::Style::MotionStyle& ms = style_.motion;
    const auto& list = in.vm->overhead;
    float x0 = boardRect_.left + 24, x1 = boardRect_.right - 24, w = x1 - x0;
    size_t fit = (size_t)std::max(0.f, std::floor((bottom - top - 36) / bs.overheadRow));
    size_t show = std::min(fit, list.size());
    overTop_ = overheadPrimed_ ? Ease(overTop_, top, ms.rowGlide, dt) : top;

    for (auto& kv : overhead_) kv.second.alive = false;
    for (size_t i = 0; i < show; ++i) {
        OverAnim& o = overhead_[list[i].hex];
        float ty = 36 + i * bs.overheadRow;
        if (!o.init) {
            o.init = true;
            o.y = ty;
            o.alpha = overheadPrimed_ ? 0.f : 1.f;
        }
        o.item = list[i];
        o.alive = true;
        o.y = Ease(o.y, ty, ms.rowGlide, dt);
        o.alpha = Ease(o.alpha, 1.f, ms.rowFade, dt);
    }
    for (auto it = overhead_.begin(); it != overhead_.end();) {
        if (!it->second.alive) {
            it->second.alpha = Ease(it->second.alpha, 0.f, ms.rowFade, dt);
            if (it->second.alpha < 0.01f) {
                it = overhead_.erase(it);
                continue;
            }
        }
        ++it;
    }
    overheadPrimed_ = true;
    if (fit == 0) return 0;

    float t = Snap(overTop_);
    SectionBreak(Lang::T(L"OVERHEAD NOW", L"EN SURVOL"), x0 + 4, x1 - 4, t + 20,
                 Lang::T(L"LIVE  ·  WITHIN ", L"EN DIRECT  ·  RAYON DE ") + std::to_wstring((int)settings_->overheadNm) + L" NM");
    if (overhead_.empty()) {
        Text(F_OVER_TEXT,
             Lang::T(L"Quiet skies right now — aircraft passing within ", L"Ciel calme pour l'instant — les avions à moins de ") +
                 std::to_wstring((int)settings_->overheadNm) + Lang::T(L" NM show up here", L" NM s'affichent ici"),
             x0 + 4, t + 64, C(theme_.textDisabled), Align::Left, w);
        return 80;
    }
    ctx_->PushAxisAlignedClip({boardRect_.left, t + 32, boardRect_.right, bottom}, D2D1_ANTIALIAS_MODE_ALIASED);
    for (const auto& kv : overhead_) {
        const OverAnim& o = kv.second;
        const Core::Flights::OverheadItem& it = o.item;
        float y = Snap(t + o.y), a = o.alpha;
        std::string digits = it.callsign.substr(std::min<size_t>(3, it.callsign.size()));
        std::wstring title = it.airline.empty() ? Core::Flights::FormatIdent(it.callsign) : it.airline + L" " + Widen(digits);
        std::wstring mid = it.route.empty() ? it.type : it.route;
        std::wstring right = Core::Flights::FormatAltitude(it.altFt) + L"  ·  " + std::to_wstring((int)std::lround(it.distNm)) +
                             L" NM " + it.dir;
        DrawPlane({x0 + 14, y + 23}, 45.f, 0.5f, C(theme_.textDisabled), false, false, a);
        Text(F_OVER_TITLE, title, x0 + 34, y + 29, C(theme_.text, a), Align::Left, w * 0.36f);
        Text(F_OVER_TEXT, mid, x0 + w * 0.42f, y + 29, C(theme_.textSoft, a), Align::Left, w * 0.34f);
        Text(F_OVER_TEXT, right, x1 - 4, y + 29, C(theme_.textDisabled, a), Align::Right);
        HLine(x0, x1, y + bs.overheadRow - 1, C(theme_.border, 0.5f * a));
    }
    ctx_->PopAxisAlignedClip();
    return 36 + show * bs.overheadRow;
}

void Scene::DrawMapAlerts(const FrameInput& in) {
    if (!in.alerts) return;
    std::unordered_set<std::string> live;
    for (const auto& w : *in.alerts) {
        live.insert(w.id);
        auto& geo = alertGeo_[w.id];
        if (!geo) {
            if (FAILED(renderer_->Factory()->CreatePathGeometry(&geo))) continue;
            ComPtr<ID2D1GeometrySink> sk;
            geo->Open(&sk);
            sk->SetFillMode(D2D1_FILL_MODE_WINDING);
            for (const auto& ring : w.rings) {
                if (ring.size() < 3) continue;
                sk->BeginFigure(P(ring[0]), D2D1_FIGURE_BEGIN_FILLED);
                for (size_t i = 1; i < ring.size(); ++i) sk->AddLine(P(ring[i]));
                sk->EndFigure(D2D1_FIGURE_END_CLOSED);
            }
            sk->Close();
        }
        uint32_t col = w.colour == "red" ? theme_.bad : w.colour == "orange" ? theme_.orange : w.colour == "yellow" ? theme_.warn : theme_.info;
        ctx_->FillGeometry(geo.Get(), Br(C(col, 0.10f)));
        ctx_->DrawGeometry(geo.Get(), Br(C(col, 0.45f)), 1.2f, dashStroke_.Get());
    }
    for (auto it = alertGeo_.begin(); it != alertGeo_.end();) {
        if (!live.count(it->first)) it = alertGeo_.erase(it);
        else ++it;
    }
}

void Scene::DrawBoard(const FrameInput& in, float dt) {
    const UI::Style::BoardStyle& bs = style_.board;
    const UI::Style::MotionStyle& ms = style_.motion;
    D2D1_RECT_F b = boardRect_;
    float bb = b.bottom < height_ - 1 ? b.bottom : b.bottom + 4;  // stop at the roads band when there is one
    ctx_->FillRectangle({b.left, b.top, b.right + 4, bb}, Br(C(theme_.panel)));
    shadowBrush_->SetStartPoint({b.left - 26, 0});
    shadowBrush_->SetEndPoint({b.left, 0});
    ctx_->FillRectangle({b.left - 26, b.top, b.left, bb}, shadowBrush_.Get());
    ctx_->FillRectangle({b.left, b.top, b.left + 96.f / dpi_, bb}, Br(C(theme_.border)));
    if (!in.vm) return;
    const Core::Flights::ViewModel& vm = *in.vm;
    double now = in.now;
    float cps = ms.typeCharsPerSec;
    float x0 = b.left + 24, x1 = b.right - 24;
    notice_.Set(vm.notice, now, cps, !boardPrimed_);
    float bottom = boardRect_.bottom - 14 - (vm.notice.empty() ? 0.f : 62.f);

    // ---- 1. weather alerts that cover the mine or a destination (Environment Canada)
    std::vector<Core::Extras::WeatherAlert> relevant;
    if (in.alerts)
        for (const auto& w : *in.alerts)
            if (!w.airports.empty()) relevant.push_back(w);
    if (!relevant.empty()) alertShown_ = relevant;
    float alertTarget = relevant.empty() ? 0.f : 60.f + 16.f;
    alertH_ = boardPrimed_ ? Ease(alertH_, alertTarget, ms.rowGlide, dt) : alertTarget;
    alertAlpha_ = boardPrimed_ ? Ease(alertAlpha_, relevant.empty() ? 0.f : 1.f, ms.rowFade, dt) : (relevant.empty() ? 0.f : 1.f);
    float y = b.top + 16;
    if (alertAlpha_ > 0.01f) DrawAlertStrip({x0, y, x1, y + 60}, now, alertAlpha_);
    y += alertH_;

    // ---- 2. on its way to the mine (live): from where, and when it touches down
    // The card is shorter when nothing is on the way (and glides between the two).
    bool lastIn = std::any_of(vm.today.begin(), vm.today.end(), [](const Core::Flights::TodayItem& t) { return t.arrival; });
    float heroTarget = !vm.inbound.empty() ? bs.heroHeight : lastIn ? 250.f : 186.f;
    heroH_ = boardPrimed_ ? Ease(heroH_, heroTarget, ms.rowGlide, dt) : heroTarget;
    DrawInbound({x0, y, x1, y + Snap(heroH_)}, in, dt);
    y += heroH_ + 20;

    // a second flight on its way at the same time (rare)
    for (size_t i = 1; i < vm.inbound.size() && i < 3; ++i) {
        const Core::Flights::InboundInfo& f = vm.inbound[i];
        if (f.stage == 3) continue;
        float base = Snap(y) + 22;
        DrawPlane({x0 + 14, base - 6}, 135.f, 0.5f, C(theme_.accent), false, false);
        Text(F_OVER_TITLE, f.flight, x0 + 36, base, C(theme_.text));
        Text(F_OVER_TEXT, Lang::T(L"also on its way from ", L"aussi en route de ") + Core::Flights::TitleCase(f.fromCity), x0 + 150, base,
             C(theme_.textSoft), Align::Left, x1 - x0 - 330);
        int m = (int)std::ceil(std::max(0.0, (f.eta - now) / 60.0));
        Text(F_OVER_TEXT, Lang::T(L"lands ", L"atterrit ") + FormatHHMM(f.eta) + L"  ·  " + std::to_wstring(m) + L" MIN", x1 - 4, base,
             C(theme_.text), Align::Right);
        HLine(x0, x1, base + 16, C(theme_.border, 0.5f));
        y += 40;
    }

    // ---- 3. later today: scheduled departures (only when schedule.json lists flights)
    std::vector<const Core::Flights::BoardRow*> later;
    for (const auto& r : vm.departures)
        if (!r.done && !r.unscheduled) later.push_back(&r);
    size_t cap = (size_t)std::max(0.f, std::floor((bottom - y - 34) / bs.rowHeight));
    size_t show = std::min(later.size(), cap);
    float listTop = y + 34;
    laterTop_ = boardPrimed_ ? Ease(laterTop_, listTop, ms.rowGlide, dt) : listTop;
    rowsTop_[0] = laterTop_;
    for (auto& kv : rows_) kv.second.alive = false;
    for (size_t i = 0; i < show; ++i) {
        const Core::Flights::BoardRow& r = *later[i];
        RowAnim& ra = rows_[r.key];
        float ty = i * bs.rowHeight;
        if (!ra.init) {
            ra.init = true;
            ra.y = ty;
            ra.alpha = boardPrimed_ ? 0.f : 1.f;
            ra.rise = boardPrimed_ ? ms.entranceRise : 0.f;
            ra.statusCol = ToneColor(r.statusTone);
            ra.estCol = ToneColor(r.estTone);
            ra.progress = (float)r.progress;
            ra.phase = Hash01(r.key) * kTwoPi;
            ra.delta.Set(r.delta, now, cps, !boardPrimed_);
        } else {
            if (r.status != ra.row.status && !langSwitched_) {
                ra.prevStatus = ra.row.status;
                ra.statusMix = 0;
            }
            if (r.est != ra.row.est) {
                ra.prevEst = ra.row.est;
                ra.estMix = 0;
            }
            ra.delta.Set(r.delta, now, cps, langSwitched_);
        }
        ra.row = r;
        ra.section = 0;
        ra.targetY = ty;
        ra.alive = true;
    }
    for (auto it = rows_.begin(); it != rows_.end();) {
        RowAnim& ra = it->second;
        if (ra.alive) {
            ra.y = Ease(ra.y, ra.targetY, ms.rowGlide, dt);
            ra.alpha = Ease(ra.alpha, 1.f, ms.rowFade, dt);
            ra.rise = Ease(ra.rise, 0.f, ms.rowFade, dt);
            ra.statusCol = EaseColor(ra.statusCol, ToneColor(ra.row.statusTone), ms.toneFade, dt);
            ra.estCol = EaseColor(ra.estCol, ToneColor(ra.row.estTone), ms.toneFade, dt);
            ra.statusMix = Ease(ra.statusMix, 1.f, ms.textFade, dt);
            ra.estMix = Ease(ra.estMix, 1.f, ms.textFade, dt);
            if (ra.row.progress < 0) ra.progress = -1;
            else if (ra.progress < 0) ra.progress = (float)ra.row.progress;
            else ra.progress = Ease(ra.progress, (float)ra.row.progress, ms.progress, dt);
        } else {
            ra.alpha = Ease(ra.alpha, 0.f, ms.rowFade, dt);
            if (ra.alpha < 0.01f || !boardPrimed_) {
                it = rows_.erase(it);
                continue;
            }
        }
        ++it;
    }
    if (show > 0 || !rows_.empty()) {
        Cols c = BoardCols(boardRect_, bs.sideInset);
        float lt = Snap(laterTop_ - 34);
        SectionBreak(Lang::T(L"LATER TODAY", L"PLUS TARD AUJOURD'HUI"), x0 + 4, c.x0 + c.schedX - 8, lt + 20);
        Text(F_COLHEAD, Lang::T(L"SCHED", L"PRÉVU"), c.x0 + c.schedX, lt + 20, C(theme_.textDisabled), Align::Left, 0, 2.f);
        Text(F_COLHEAD, Lang::T(L"EST", L"ESTIMÉ"), c.x0 + c.estX, lt + 20, C(theme_.textDisabled), Align::Left, 0, 2.f);
        Text(F_COLHEAD, Lang::T(L"STATUS", L"STATUT"), c.x0 + c.statusX, lt + 20, C(theme_.textDisabled), Align::Left, 0, 2.f);
        ctx_->PushAxisAlignedClip({b.left + 1, laterTop_, b.right, bottom}, D2D1_ANTIALIAS_MODE_ALIASED);
        for (const auto& kv : rows_) DrawRow(kv.second, now);
        ctx_->PopAxisAlignedClip();
        y = listTop + show * bs.rowHeight + 18;
    }

    // ---- 4. what's coming up on the next days, in whatever room is left
    size_t fitUp = (size_t)std::max(0.f, std::floor((bottom - y - 36) / bs.overheadRow));
    if (!vm.upcoming.empty() && fitUp > 0) {
        float rowH = bs.overheadRow;
        size_t n = std::min(vm.upcoming.size(), std::min<size_t>(fitUp, 6));
        float t = Snap(y);
        float w = x1 - x0;
        SectionBreak(Lang::T(L"COMING UP", L"À VENIR"), x0 + 4, x1 - 4, t + 20,
                     Lang::T(L"DEPARTURES FROM ", L"DÉPARTS DE ") + (settings_->Home() ? settings_->Home()->city : std::wstring()));
        for (size_t i = 0; i < n; ++i) {
            const auto& u = vm.upcoming[i];
            float ry = t + 36 + i * rowH;
            Text(F_OVER_TEXT, u.day, x0 + 4, ry + 29, C(theme_.textDisabled), Align::Left, w * 0.2f, 1.5f);
            Text(F_OVER_TITLE, FormatHHMM(u.dep), x0 + w * 0.21f, ry + 29, C(theme_.text));
            Text(F_OVER_TEXT, u.flight, x0 + w * 0.32f, ry + 29, C(theme_.textSoft));
            Text(F_OVER_TITLE, u.dest, x0 + w * 0.47f, ry + 29, C(theme_.text), Align::Left, w * 0.53f);
            HLine(x0, x1, ry + rowH - 1, C(theme_.border, 0.5f));
        }
        y = t + 36 + n * rowH + 18;
    }

    // ---- 5. weather where people are going (anchored to the bottom), today's log above it
    float wxTop = bottom;
    if (in.weather && !in.weather->empty()) {
        wxTop = Snap(bottom - 132);
        DrawWeatherCard({x0, wxTop, x1, bottom}, in);
    }
    y = DrawToday(y, wxTop - 12, in);

    // ---- 6. overhead now: real airliners passing over, filling the space that's left
    if (settings_->showOtherTraffic) DrawOverhead(y, bottom, in, dt);

    if (!vm.notice.empty()) {
        D2D1_RECT_F rc{b.left + 22, b.bottom - 14 - 52, b.right - 22, b.bottom - 14};
        Card(rc, C(theme_.panelLight), C(theme_.accent), 1.f, false);
        Text(F_NOTICE, notice_.Visible(now, cps), rc.left + 22, (rc.top + rc.bottom) / 2 + 6, C(theme_.textSoft), Align::Left,
             rc.right - rc.left - 40);
    }
    boardPrimed_ = true;
}
}
