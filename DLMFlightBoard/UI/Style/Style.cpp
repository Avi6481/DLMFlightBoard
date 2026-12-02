#include "Common.hpp"
#include "Style.h"
#include "Colors.h"

namespace UI::Style
{
    StyleConfig Style;

    void InitializeStyle()
    {
        Style.Background = Colors::Midnight;
        Style.Header = Colors::Ink;
        Style.Panel = Colors::Navy;
        Style.PanelLight = Colors::NavyLight;
        Style.Border = Colors::Steel;
        Style.Shadow = Colors::Black;

        Style.Text = Colors::White;
        Style.TextSoft = Colors::Mist;
        Style.TextDisabled = Colors::Slate;

        Style.Accent = Colors::Gold;
        Style.Good = Colors::Green;
        Style.Warn = Colors::Amber;
        Style.Orange = Colors::Orange;
        Style.Bad = Colors::Red;
        Style.Early = Colors::Sky;
        Style.Info = Colors::Periwinkle;
        Style.Aurora = Colors::Teal;

        Style.NightBrightness = 0.6f;
        Style.Quiet = {};
    }
}
