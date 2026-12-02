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
        if (text == Text && (Keep > 0 || Start > 0 || text.empty()) && (!instant || Keep == static_cast<int>(text.size())))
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
        const double typed = std::max(0.0, Core::g_Status.Now - Start) * g_AnimationStyle.TypeCharsPerSec;
        const int size = static_cast<int>(Text.size());
        if (typed >= size - Keep)
            return size;

        const int count = Keep + static_cast<int>(typed);
        if (count > 0 && IS_HIGH_SURROGATE(Text[count - 1]) && IS_LOW_SURROGATE(Text[count]))
            return count - 1;
        return count;
    }

    std::wstring TypewriterState::Visible() const
    {
        return Text.substr(0, static_cast<size_t>(Count()));
    }

    double TypewriterState::DoneAt() const
    {
        return Start + (Text.size() - Keep) / g_AnimationStyle.TypeCharsPerSec;
    }

    void TypewriterTransition::Set(const std::wstring& text)
    {
        const Core::Status& status = Core::g_Status;
        const bool instant = m_Frame == 0 || status.Frame > m_Frame + 1 || status.LanguageSwitched;
        m_Frame = status.Frame;
        if (instant)
        {
            m_Target = text;
            m_Writer.Set(text, true);
            m_Fading = false;
            return;
        }

        if (text != m_Target)
        {
            m_Target = text;
            if (m_Writer.Text.empty() || text == m_Writer.Text)
            {
                m_Writer.Set(text);
                m_Fading = false;
            }
            else if (!m_Fading)
            {
                m_FadeStart = status.Now;
                m_Fading = true;
            }
        }

        if (m_Fading && Alpha() <= 0.f)
        {
            m_Writer.Set(m_Target);
            m_Fading = false;
        }
    }

    const std::wstring& TypewriterTransition::Text() const
    {
        return m_Writer.Text;
    }

    size_t TypewriterTransition::Count() const
    {
        return static_cast<size_t>(m_Writer.Count());
    }

    std::wstring TypewriterTransition::Visible() const
    {
        return m_Writer.Visible();
    }

    float TypewriterTransition::Alpha() const
    {
        if (!m_Fading)
            return 1.f;

        const float speed = std::clamp(g_AnimationStyle.TextFade, 4.f, 25.f);
        const float elapsed = static_cast<float>(Core::g_Status.Now - m_FadeStart);
        return std::clamp(1.f - elapsed * speed / 1.25f, 0.f, 1.f);
    }
}
