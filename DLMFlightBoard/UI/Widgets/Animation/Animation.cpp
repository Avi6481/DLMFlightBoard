#include "Common.hpp"
#include "Animation.h"

#include "UI/Core/Status.h"

namespace UI::Animation
{
    static constexpr float TwoPi = 6.2831853f;

    float Ease(float value, float target, float speed)
    {
        const float result = value + (target - value) * (1.f - std::exp(-speed * Core::g_Status.DeltaTime));
        return std::fabs(result - target) < 0.02f ? target : result; // snap the last fraction
    }

    D2D1_COLOR_F EaseColor(D2D1_COLOR_F color, D2D1_COLOR_F target, float speed)
    {
        const float k = 1.f - std::exp(-speed * Core::g_Status.DeltaTime);
        return {color.r + (target.r - color.r) * k, color.g + (target.g - color.g) * k, color.b + (target.b - color.b) * k, color.a + (target.a - color.a) * k};
    }

    float Wave(float phase)
    {
        return std::sin(TwoPi * static_cast<float>(std::fmod(Core::g_Status.Now, 1000.0)) / g_AnimationStyle.BreathePeriod + phase);
    }

    float Hash01(const std::string& key)
    {
        uint32_t hash = 2166136261u;
        for (char c : key)
            hash = (hash ^ static_cast<uint8_t>(c)) * 16777619u;

        return (hash % 10000) / 10000.f;
    }

    void TypewriterState::Set(const std::wstring& text, bool instant)
    {
        if (text == Text && (Keep > 0 || Start > 0 || text.empty()))
            return;

        const int visible = Text.empty() ? 0 : Count();

        int shared = 0;
        const size_t limit = std::min(Text.size(), text.size());
        while (shared < static_cast<int>(limit) && Text[shared] == text[shared])
            ++shared;

        Keep = instant ? static_cast<int>(text.size()) : std::min(shared, visible);
        Text = text;
        Start = Core::g_Status.Now;
    }

    int TypewriterState::Count() const
    {
        const int count = Keep + static_cast<int>(std::floor(std::max(0.0, Core::g_Status.Now - Start) * g_AnimationStyle.TypeCharsPerSec));
        return std::clamp(count, 0, static_cast<int>(Text.size()));
    }

    std::wstring TypewriterState::Visible() const
    {
        return Text.substr(0, static_cast<size_t>(Count()));
    }

    double TypewriterState::DoneAt() const
    {
        return Start + (Text.size() - Keep) / g_AnimationStyle.TypeCharsPerSec;
    }
}
