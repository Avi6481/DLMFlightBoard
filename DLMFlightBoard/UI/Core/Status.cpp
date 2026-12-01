#include "Common.hpp"
#include "Status.h"

namespace UI::Core
{
    Status g_Status;

    void InitializeStatus()
    {
        g_Status.Now = 0;
        g_Status.DeltaTime = 0.f;
        g_Status.Frame = 0;

        g_Status.Width = 0.f;
        g_Status.Height = 0.f;
        g_Status.Dpi = 96.f;

        g_Status.Night = false;
        g_Status.Quiet = false;
        g_Status.Primed = false;
        g_Status.LanguageSwitched = false;
    }
}
