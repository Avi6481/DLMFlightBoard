#include "Common.hpp"
#include "MapView.h"

#include "Functions/WeatherFeatures/Aurora/Aurora.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Layout.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Card/Card.h"
#include "UI/Widgets/Icon/Icon.h"

using namespace UI;
using namespace Features::Weather;

namespace View::Map
{
    static constexpr float CardHeight = 58.f;
    static constexpr float Margin = 14.f;
    static constexpr float TextX = 56.f;

    static const wchar_t* Title()
    {
        return Lang::T(L"NORTHERN LIGHTS", L"AURORES BORÉALES");
    }

    D2D1_RECT_F AuroraCardRect()
    {
        const AuroraOutlook outlook = Aurora::Current(Core::g_Status.Now);
        if (outlook.Level <= 0)
            return {};

        const D2D1_RECT_F& map = Style::Layout.Map;
        const float width = TextX + 2 + std::max(Core::TextWidth(Font::Colhead, Title(), 2.f), Core::TextWidth(Font::PlaneSmall, Aurora::Text(outlook))) + 18;
        return {map.right - Margin - width, map.top + Margin, map.right - Margin, map.top + Margin + CardHeight};
    }

    // ┃ [aurora]  NORTHERN LIGHTS
    // ┃           Good chance tonight · Kp 4 · best around 22:00
    void AuroraView()
    {
        const Style::StyleConfig& S = Style::Style;
        const AuroraOutlook outlook = Aurora::Current(Core::g_Status.Now);
        if (outlook.Level <= 0)
            return;

        const D2D1_RECT_F card = AuroraCardRect();
        Widgets::Card(card, Core::Color(S.Header, 0.9f), Core::Color(S.Aurora));
        Widgets::Icon(Icons::Icon::Aurora, {card.left + 30, (card.top + card.bottom) / 2}, 26, Core::Color(S.Aurora));
        Core::Text(Font::Colhead, Title(), card.left + TextX, card.top + 24, Core::Color(S.Aurora), Align::Left, 0.f, 2.f);
        Core::Text(Font::PlaneSmall, Aurora::Text(outlook), card.left + TextX, card.top + 44, Core::Color(S.TextSoft));
    }
}
