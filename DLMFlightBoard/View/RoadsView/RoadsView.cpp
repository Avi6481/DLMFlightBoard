#include "Common.hpp"
#include "RoadsView.h"

#include "FileManager/Settings.h"
#include "Functions/RoadFeatures/Conditions/Conditions.h"
#include "Functions/RoadFeatures/Daylight/Daylight.h"
#include "Functions/RoadFeatures/Summary/RoadSummary.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Panels/Background/Background.h"
#include "UI/Style/Layout.h"
#include "UI/Style/Style.h"
#include "UI/Style/Tones.h"
#include "UI/Widgets/Animation/Animation.h"
#include "UI/Widgets/Break/Break.h"
#include "UI/Widgets/Card/Card.h"
#include "UI/Widgets/Highlight/Highlight.h"

using namespace UI;
using namespace Features::Roads;

namespace View::Roads
{
    static constexpr float PaddingX = 20.f;
    static constexpr float CardGap = 10.f;
    static constexpr size_t CardsUnderMap = 2; // the rest sit under the board

    // The highlight glides sideways to the stretch on camera.
    static float s_HighlightX = 0.f;
    static float s_HighlightAlpha = 0.f;
    static bool s_HighlightInit = false;

    D2D1_COLOR_F RoadAccent(const RoadStatus& road)
    {
        return Summary::HasIncident(road) ? Core::Color(Style::Style.Warn) : Style::RoadColor(road.Level);
    }

    static void DrawWaiting(const RoadSnapshot& roads, float left, float right, float top)
    {
        std::wstring message = Lang::T(L"Getting road conditions and cameras from Ontario 511…", L"Chargement des conditions routières et des caméras d'Ontario 511…");
        if (!roads.Error.empty())
            message = Lang::T(L"Road conditions aren't available right now (", L"Conditions routières indisponibles pour l'instant (") + roads.Error + L")";

        Core::Text(Font::OverText, message, left + 4, top + 84, Core::Color(Style::Style.TextDisabled), Align::Left, right - left);
    }

    // Same grid as the screen above: the camera and the first two stretches under the map, the
    // others under the board, lined up with its content.
    static std::vector<float> CardPositions(size_t count, float& cardWidth)
    {
        const D2D1_RECT_F& map = Style::Layout.Map;
        const D2D1_RECT_F& board = Style::Layout.Board;
        const float boardLeft = board.left + Style::Layout.Padding;
        const float boardRight = board.right - Style::Layout.Padding;

        const size_t underBoard = count > CardsUnderMap ? count - CardsUnderMap : count;
        const size_t underMap = count - underBoard;
        cardWidth = (boardRight - boardLeft - CardGap * (underBoard - 1)) / underBoard;

        std::vector<float> x(count);
        for (size_t i = 0; i < count; ++i)
        {
            if (i < underMap)
                x[i] = map.right - 16 - (underMap - i) * cardWidth - (underMap - i - 1) * CardGap;
            else
                x[i] = boardLeft + (i - underMap) * (cardWidth + CardGap);
        }
        return x;
    }

    void View()
    {
        const Animation::AnimationStyle& motion = Animation::g_AnimationStyle;
        const D2D1_RECT_F& band = Style::Layout.Roads;
        const D2D1_RECT_F& map = Style::Layout.Map;
        const RoadSnapshot& roads = Conditions::Latest;
        if (band.bottom - band.top < 40)
            return;

        Panels::DrawRoadsBackground();

        const float left = band.left + PaddingX;
        const float right = band.right - PaddingX;
        std::wstring source = L"ONTARIO 511";
        if (roads.Updated > 0)
            source += L"  ·  " + FormatHHMM(roads.Updated);
        Widgets::Break(Lang::T(L"ROADS HOME", L"ROUTES DU RETOUR"), left + 4, right - 4, band.top + 30, source);

        if (roads.Routes.empty())
        {
            DrawWaiting(roads, left, right, band.top);
            return;
        }

        const float top = band.top + 44;
        const float bottom = band.bottom - 12;
        const size_t count = roads.Routes.size();
        float cardWidth = 0.f;
        const std::vector<float> cardX = CardPositions(count, cardWidth);

        // The camera takes the room left of the first card.
        const float cameraRight = count > CardsUnderMap ? cardX[0] - 18 : map.right - 16;
        int onCamera = -1;
        if (Config::g_Settings.RoadCameras)
            onCamera = CameraView({Core::Snap(left), Core::Snap(top), Core::Snap(cameraRight), Core::Snap(bottom)});

        // The line between map and board carries on through the band.
        Core::VLine(map.right, band.top + 40, band.bottom, Core::Color(Style::Style.Border));

        Daylight::Update(Core::g_Status.Now);

        const bool cardOnCamera = onCamera >= 0 && onCamera < static_cast<int>(count);
        if (cardOnCamera)
        {
            s_HighlightX = s_HighlightInit ? Animation::Ease(s_HighlightX, cardX[onCamera], motion.HighlightGlide) : cardX[onCamera];
            s_HighlightInit = true;
        }
        s_HighlightAlpha = Animation::Ease(s_HighlightAlpha, onCamera >= 0 ? 1.f : 0.f, motion.RowFade);

        for (size_t i = 0; i < count; ++i)
            Widgets::Card({Core::Snap(cardX[i]), Core::Snap(top), Core::Snap(cardX[i] + cardWidth), Core::Snap(bottom)}, Core::Color(Style::Style.PanelLight),
                          RoadAccent(roads.Routes[i]));

        if (s_HighlightAlpha > 0.01f)
            Widgets::Highlight({Core::Snap(s_HighlightX), Core::Snap(top), Core::Snap(s_HighlightX + cardWidth), Core::Snap(bottom)}, s_HighlightAlpha);

        for (size_t i = 0; i < count; ++i)
        {
            const bool marked = static_cast<int>(i) == onCamera && s_HighlightAlpha > 0.01f;
            RoadCardView(roads.Routes[i], i, cardX[i], top, cardWidth, bottom, marked ? s_HighlightAlpha : 0.f);
        }
    }
}
