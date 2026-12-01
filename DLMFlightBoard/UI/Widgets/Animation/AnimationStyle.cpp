#include "Common.hpp"
#include "AnimationStyle.h"

namespace UI::Animation
{
    AnimationStyle g_AnimationStyle;

    void InitializeAnimationStyle()
    {
        g_AnimationStyle.RowGlide = 14.f;
        g_AnimationStyle.RowFade = 10.f;
        g_AnimationStyle.EntranceRise = 6.f;
        g_AnimationStyle.HighlightGlide = 18.f;
        g_AnimationStyle.Progress = 14.f;
        g_AnimationStyle.ToneFade = 6.f;
        g_AnimationStyle.TextFade = 8.f;
        g_AnimationStyle.LabelGlide = 12.f;
        g_AnimationStyle.PlaneFade = 8.f;
        g_AnimationStyle.ScreenFade = 6.f;
        g_AnimationStyle.MapGlide = 2.f;

        g_AnimationStyle.OldTextMaxAlpha = 0.35f;
        g_AnimationStyle.TypeCharsPerSec = 40.f;
        g_AnimationStyle.BreathePeriod = 3.2f;
        g_AnimationStyle.PillPulseAlpha = 0.18f;
    }
}
