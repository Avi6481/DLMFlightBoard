#pragma once
#include "AnimationStyle.h"

// Nothing on the board pops: values glide, colours cross-fade and text types out.
namespace UI::Animation
{
    // Frame-rate independent glide toward a target.
    float Ease(float value, float target, float speed);
    D2D1_COLOR_F EaseColor(D2D1_COLOR_F color, D2D1_COLOR_F target, float speed);

    float Wave(float phase = 0.f);        // -1..1, once every BreathePeriod
    float Hash01(const std::string& key); // a stable 0..1 per key, so nothing breathes in sync

    // Types text out, keeping the part that didn't change.
    struct TypewriterState
    {
        std::wstring Text;
        int Keep = 0;
        double Start = 0;

        void Set(const std::wstring& text, bool instant = false);
        int Count() const;
        std::wstring Visible() const;
        double DoneAt() const;
    };

    class TypewriterTransition
    {
    public:
        void Set(const std::wstring& text);
        const std::wstring& Text() const;
        size_t Count() const;
        std::wstring Visible() const;
        float Alpha() const;

    private:
        TypewriterState m_Writer;
        std::wstring m_Target;
        uint64_t m_Frame = 0;
        double m_FadeStart = 0;
        bool m_Fading = false;
    };
}
