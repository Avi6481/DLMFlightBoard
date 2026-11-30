#include "Common.hpp"
#include "Pill.h"

#include "UI/Core/Draw.h"
#include "UI/Core/Text.h"
#include "UI/Widgets/Animation/Animation.h"

namespace UI::Widgets
{
    void Pill(D2D1_RECT_F rect, const std::wstring& text, const std::wstring& previousText, float mix, D2D1_COLOR_F color, float pulse, float alpha, bool large)
    {
        const PillStyle& S = g_PillStyle;
        const float rounding = large ? S.LargeRounding : S.Rounding;
        const float fillAlpha = large ? S.LargeFillAlpha : S.FillAlpha;
        const float borderAlpha = large ? S.LargeBorderAlpha : S.BorderAlpha;
        const float spacing = large ? S.LargeLetterSpacing : S.LetterSpacing;

        Core::RectFilled(rect, Core::Fade(color, (fillAlpha + pulse * 0.5f) * alpha), rounding);
        Core::Rect(Core::Deflate(rect, S.BorderSize * 0.5f), Core::Fade(color, (borderAlpha + pulse) * alpha), rounding, S.BorderSize);

        const float centerX = (rect.left + rect.right) / 2;
        const float baseline = (rect.top + rect.bottom) / 2 + S.TextOffset;
        if (mix < 1.f && !previousText.empty())
            Core::Text(Font::Pill, previousText, centerX, baseline, Core::Fade(color, std::min(Animation::g_AnimationStyle.OldTextMaxAlpha, 1.f - mix) * alpha),
                       Align::Center, 0.f, spacing);

        Core::Text(Font::Pill, text, centerX, baseline, Core::Fade(color, mix * alpha), Align::Center, 0.f, spacing);
    }

    float PillPulse(float phase)
    {
        return Animation::g_AnimationStyle.PillPulseAlpha * (0.5f + 0.5f * Animation::Wave(phase));
    }
}
