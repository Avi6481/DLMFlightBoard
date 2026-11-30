#include "Common.hpp"
#include "Notification.h"

#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Layout.h"
#include "UI/Style/Tones.h"
#include "UI/Widgets/Animation/Animation.h"
#include "UI/Widgets/Badge/Badge.h"
#include "UI/Widgets/Card/Card.h"
#include "UI/Widgets/Icon/Icon.h"
#include "UI/Widgets/Plane/Plane.h"

namespace UI::Panels
{
    using Features::EventKind;
    using Features::Tone;

    struct Notification
    {
        std::wstring Text;
        std::wstring TextFr;
        Tone Tone = Tone::Info;
        EventKind Kind = EventKind::Info;
        int Count = 1;

        Animation::TypewriterState Typed;
        double HoldFrom = 0; // reading time starts once typing is done (or on a repeat)
        float Y = 0.f;
        float Alpha = 0.f;
        bool Init = false;
        bool Dying = false;
        bool Shown = false;

        const std::wstring& DisplayText() const
        {
            return Lang::Fr() && !TextFr.empty() ? TextFr : Text;
        }
    };

    static std::vector<Notification> s_Notifications;

    void InitializeNotifications()
    {
    }

    void ClearNotifications()
    {
        s_Notifications.clear();
    }

    void PushNotification(const std::wstring& text, const std::wstring& textFr, Tone tone, EventKind kind, double now)
    {
        for (auto& existing : s_Notifications)
        {
            if (!existing.Dying && existing.Text == text)
            {
                ++existing.Count;
                existing.HoldFrom = now; // the reading time starts over
                return;
            }
        }

        Notification notification;
        notification.Text = text;
        notification.TextFr = textFr;
        notification.Tone = tone;
        notification.Kind = kind;
        notification.HoldFrom = now;

        s_Notifications.insert(s_Notifications.begin(), notification); // newest on top
        if (s_Notifications.size() > static_cast<size_t>(g_NotificationStyle.MaxQueued))
            s_Notifications.pop_back();
    }

    // The board's own aircraft for flight events, line icons for the rest.
    static void DrawEventIcon(EventKind kind, D2D1_POINT_2F center, float size, D2D1_COLOR_F color, float alpha)
    {
        const float planeScale = size / 28.f;

        switch (kind)
        {
            case EventKind::Departed:
                Widgets::Plane(center, Widgets::PlaneHeading::Climbing, planeScale, color, false, false, alpha);
                break;
            case EventKind::Approach:
            case EventKind::Landed:
                Widgets::Plane(center, Widgets::PlaneHeading::Descending, planeScale, color, false, false, alpha);
                break;
            case EventKind::Cancelled:
                Widgets::Icon(Icons::Icon::Cross, center, size, Core::Fade(color, alpha));
                break;
            case EventKind::Delayed:
                Widgets::Icon(Icons::Icon::Clock, center, size, Core::Fade(color, alpha));
                break;
            case EventKind::OnTime:
                Widgets::Icon(Icons::Icon::Check, center, size, Core::Fade(color, alpha));
                break;
            case EventKind::Weather:
                Widgets::Icon(Icons::Icon::Warning, center, size, Core::Fade(color, alpha));
                break;
            default:
                Widgets::Plane(center, Widgets::PlaneHeading::Level, planeScale, color, false, false, alpha);
                break;
        }
    }

    static double HoldStart(const Notification& notification)
    {
        return std::max(notification.HoldFrom, notification.Typed.DoneAt());
    }

    // Gives each notification its slot in the stack, and moves and fades it one frame on.
    static void Update()
    {
        const NotificationStyle& S = g_NotificationStyle;
        const Animation::AnimationStyle& motion = Animation::g_AnimationStyle;
        const double now = Core::g_Status.Now;

        float y = Style::Layout.Map.top + S.GapFromEdge;
        int visible = 0;

        for (auto& n : s_Notifications)
        {
            const bool slot = visible < S.MaxVisible && !n.Dying;

            if (slot && !n.Shown)
            {
                n.Shown = true;
                n.Typed.Set(n.DisplayText()); // starts typing when it actually appears
                n.HoldFrom = now;
            }
            if (n.Shown && Core::g_Status.LanguageSwitched)
                n.Typed.Set(n.DisplayText(), true); // new language: no retyping
            if (n.Shown && !n.Dying && now > HoldStart(n) + S.HoldSeconds)
                n.Dying = true;

            if (!n.Init && slot)
            {
                n.Init = true;
                n.Y = y - S.Height; // slides in by its own height while fading in
                n.Alpha = 0.f;
            }
            if (n.Init)
            {
                n.Y = Animation::Ease(n.Y, y, motion.RowGlide);
                n.Alpha = Animation::Ease(n.Alpha, slot ? 1.f : 0.f, motion.RowFade);
            }

            if (slot)
            {
                y += S.Height + S.GapBetween;
                ++visible;
            }
        }

        s_Notifications.erase(std::remove_if(s_Notifications.begin(), s_Notifications.end(),
                                             [](const Notification& n)
                                             { return (n.Dying || n.Init) && n.Alpha < 0.01f && (n.Dying || !n.Shown); }),
                              s_Notifications.end());
    }

    static void DrawNotification(const Notification& n)
    {
        const NotificationStyle& S = g_NotificationStyle;
        const double now = Core::g_Status.Now;
        const float alpha = n.Alpha;
        const D2D1_COLOR_F tone = Style::ToneColor(n.Tone);

        const std::wstring count = n.Count > 1 ? L"×" + std::to_wstring(n.Count) : L"";
        const float countWidth = count.empty() ? 0.f : Core::TextWidth(Font::Badge, count, 0.5f) + 14;
        const float chrome = 34 + 30 + (countWidth > 0 ? countWidth + 10 : 0); // icon, padding and the count
        const float width = std::clamp(Core::TextWidth(Font::Toast, n.DisplayText()) + chrome, S.MinWidth, S.Width);

        const float left = Style::Layout.Map.left + S.GapFromEdge;
        const D2D1_RECT_F card{left, n.Y, left + width, n.Y + S.Height};

        Widgets::Card(card, Core::Color(S.Background, S.BackgroundAlpha), tone, alpha, true);
        DrawEventIcon(n.Kind, {card.left + 28, card.top + S.Height / 2}, S.IconSize, tone, alpha);
        Core::Text(Font::Toast, n.Typed.Visible(), card.left + 46, card.top + 29, Core::Color(S.Text, alpha), Align::Left, width - chrome);

        if (!count.empty())
        {
            const D2D1_RECT_F badge{card.right - 12 - countWidth, card.top + 14, card.right - 12, card.top + 34};
            Widgets::Tag(badge, count, Core::Fade(tone, alpha), badge.top + 14.5f);
        }

        // Counts down the reading time (full while the text is still typing).
        const double holdStart = HoldStart(n);
        float left01 = static_cast<float>(std::clamp(1.0 - (now - holdStart) / S.HoldSeconds, 0.0, 1.0));
        if (now < holdStart)
            left01 = 1.f;
        Core::RectFilled({card.left + 6, card.bottom - 1 - S.ProgressBarHeight, card.left + 6 + (width - 12) * left01, card.bottom - 1}, Core::Fade(tone, 0.7f * alpha));
    }

    void DrawNotifications()
    {
        Update();

        for (const auto& notification : s_Notifications)
        {
            if (notification.Init && notification.Alpha >= 0.01f)
                DrawNotification(notification);
        }
    }
}
