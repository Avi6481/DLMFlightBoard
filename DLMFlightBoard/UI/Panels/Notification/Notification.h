#pragma once
#include "NotificationStyle.h"
#include "Functions/Globals/Tone.h"

// Things that just happened, stacked in the top-left corner of the map:
//   ┃ ✈  PAG 4120 has left Timmins                                 ×2
// Each one types out, stays for its reading time (the bar along the bottom counts it down) and
// fades. The same message again doesn't stack: the card gets a count.
namespace UI::Panels
{
    void InitializeNotifications();
    void PushNotification(const std::wstring& text, const std::wstring& textFr, Features::Tone tone, Features::EventKind kind, double now);
    void DrawNotifications();
    void ClearNotifications();
}
