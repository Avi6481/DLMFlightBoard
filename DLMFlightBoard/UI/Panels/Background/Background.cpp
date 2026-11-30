#include "Common.hpp"
#include "Background.h"
#include "BackgroundStyle.h"

#include "UI/Core/Draw.h"
#include "UI/Style/Layout.h"

namespace UI::Panels
{
    static constexpr float Bleed = 4.f; // past the screen's edges, so the pixel shift never shows a gap

    static ComPtr<ID2D1LinearGradientBrush> s_ShadowBrush;

    void InitializeBackground()
    {
        s_ShadowBrush.Reset();
    }

    void ReleaseBackground()
    {
        s_ShadowBrush.Reset();
    }

    void DrawBackground()
    {
        Core::Context()->Clear(Core::Color(g_BackgroundStyle.Screen));
    }

    void DrawBoardBackground()
    {
        const BackgroundStyle& S = g_BackgroundStyle;
        const D2D1_RECT_F& board = Style::Layout.Board;

        // Stops at the roads band when there is one.
        const float bottom = board.bottom < Style::Layout.Height - 1 ? board.bottom : board.bottom + Bleed;

        Core::RectFilled({board.left, board.top, board.right + Bleed, bottom}, Core::Color(S.Board));

        if (!s_ShadowBrush)
        {
            D2D1_GRADIENT_STOP stops[2] = {{0.f, Core::Color(S.Shadow, 0.f)}, {1.f, Core::Color(S.Shadow, S.ShadowAlpha)}};
            ComPtr<ID2D1GradientStopCollection> collection;
            Core::Context()->CreateGradientStopCollection(stops, 2, &collection);
            Core::Context()->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0, 0}, {1, 0}), collection.Get(), &s_ShadowBrush);
        }

        if (s_ShadowBrush)
        {
            s_ShadowBrush->SetStartPoint({board.left - S.ShadowWidth, 0});
            s_ShadowBrush->SetEndPoint({board.left, 0});
            Core::Context()->FillRectangle({board.left - S.ShadowWidth, board.top, board.left, bottom}, s_ShadowBrush.Get());
        }

        Core::VLine(board.left, board.top, bottom, Core::Color(S.Edge));
    }

    void DrawRoadsBackground()
    {
        const BackgroundStyle& S = g_BackgroundStyle;
        const D2D1_RECT_F& roads = Style::Layout.Roads;

        Core::RectFilled({roads.left - Bleed, roads.top, roads.right, roads.bottom}, Core::Color(S.Roads));
        Core::HLine(roads.left - Bleed, roads.right, roads.top, Core::Color(S.Edge));
    }

    void DrawNightBackground()
    {
        Core::RectFilled({-8, -8, Style::Layout.Width + 8, Style::Layout.Height + 8}, Core::Color(g_BackgroundStyle.Night));
    }
}
