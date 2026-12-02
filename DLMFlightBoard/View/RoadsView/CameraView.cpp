#include "Common.hpp"
#include "RoadsView.h"

#include "Functions/RoadFeatures/Conditions/Conditions.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Image.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Animation/Animation.h"
#include "UI/Widgets/Badge/Badge.h"
#include "UI/Widgets/Icon/Icon.h"

using namespace UI;
using namespace Features::Roads;

namespace View::Roads
{
    static constexpr double SecondsPerCamera = 10.0;
    static constexpr int StaleMinutes = 5; // only say how old a picture is once it's getting stale

    // A camera's JPEG, decoded once per new snapshot and scaled once to the frame's pixel size.
    struct CameraPicture
    {
        ComPtr<ID2D1Bitmap> Bitmap;
        double Fetched = 0;
        UINT Width = 0;
        UINT Height = 0;
        uint64_t UsedFrame = 0;
    };

    static std::unordered_map<int, CameraPicture> s_Pictures;

    // The card cross-fades from the previous camera to the one now showing.
    static int s_Showing = -1;
    static int s_Previous = -1;
    static float s_Mix = 1.f;

    void ReleaseCameras()
    {
        s_Pictures.clear();
    }

    static ID2D1Bitmap* Picture(const RoadCamera& camera, UINT pixelWidth, UINT pixelHeight, bool requireCurrent)
    {
        CameraPicture& picture = s_Pictures[camera.ViewId];
        picture.UsedFrame = Core::g_Status.Frame;
        if (picture.Bitmap && picture.Fetched == camera.Fetched && picture.Width == pixelWidth && picture.Height == pixelHeight)
            return picture.Bitmap.Get();

        if (!camera.Jpeg)
            return requireCurrent ? nullptr : picture.Bitmap.Get();

        if (ComPtr<ID2D1Bitmap> bitmap = Core::DecodeImage(*camera.Jpeg, pixelWidth, pixelHeight))
        {
            picture.Bitmap = bitmap;
            picture.Fetched = camera.Fetched;
            picture.Width = pixelWidth;
            picture.Height = pixelHeight;
            return picture.Bitmap.Get();
        }
        return requireCurrent ? nullptr : picture.Bitmap.Get();
    }

    static void ForgetUnusedPictures()
    {
        if (Core::g_Status.Frame % 300 != 0)
            return;

        for (auto it = s_Pictures.begin(); it != s_Pictures.end();)
        {
            if (Core::g_Status.Frame - it->second.UsedFrame > 600)
                it = s_Pictures.erase(it);
            else
                ++it;
        }
    }

    static bool DrawPicture(const RoadCamera* camera, const D2D1_RECT_F& frame, float alpha, bool requireCurrent = false)
    {
        if (!camera || alpha <= 0.003f || frame.right <= frame.left || frame.bottom <= frame.top)
            return false;

        const float scale = Core::g_Status.Dpi / 96.f;
        const float pixelWidth = (frame.right - frame.left) * scale;
        const float pixelHeight = (frame.bottom - frame.top) * scale;
        ID2D1Bitmap* bitmap = Picture(*camera, static_cast<UINT>(std::lround(pixelWidth)), static_cast<UINT>(std::lround(pixelHeight)), requireCurrent);
        if (!bitmap)
            return false;

        // Already scaled to cover the frame; crop the overhang.
        const D2D1_SIZE_F size = bitmap->GetSize();
        const D2D1_RECT_F source{(size.width - pixelWidth) / 2, (size.height - pixelHeight) / 2, (size.width + pixelWidth) / 2, (size.height + pixelHeight) / 2};
        Core::Context()->DrawBitmap(bitmap, frame, alpha, D2D1_INTERPOLATION_MODE_LINEAR, &source);
        return true;
    }

    bool DrawCameraSnapshot(const RoadCamera& camera, const D2D1_RECT_F& frame)
    {
        ForgetUnusedPictures();
        return DrawPicture(&camera, frame, 1.f, true);
    }

    // COCHRANE – NORTH BAY · Highway 11 near Highway 65                [12 min ago]
    static void DrawCaption(const RoadCamera& camera, const D2D1_RECT_F& frame)
    {
        const Style::StyleConfig& S = Style::Style;
        const std::vector<RoadStatus>& routes = Conditions::Latest.Routes;
        const std::wstring route = camera.Route < static_cast<int>(routes.size()) ? routes[camera.Route].Name : L"";

        Core::RectFilled({frame.left, frame.bottom - 24, frame.right, frame.bottom}, Core::Color(S.Header, 0.78f));
        const float routeWidth = Core::Text(Font::Colhead, Lang::Upper(route), frame.left + 8, frame.bottom - 8, Core::Color(S.Text), Align::Left, 0.f, 1.2f).width;
        Core::Text(Font::Foot, L"  ·  " + camera.Location[Lang::Fr() ? 1 : 0], frame.left + 8 + routeWidth, frame.bottom - 8, Core::Color(S.TextSoft), Align::Left,
                   frame.right - frame.left - routeWidth - 16, 0.5f);

        const int minutes = static_cast<int>(std::max(0.0, std::floor((AppClock::RealNow() - camera.Fetched) / 60.0)));
        if (minutes < StaleMinutes)
            return;

        const std::wstring age = Lang::Fr() ? L"il y a " + std::to_wstring(minutes) + L" min" : std::to_wstring(minutes) + L" min ago";
        const float ageWidth = Core::TextWidth(Font::Foot, age, 0.5f) + 10;
        const D2D1_RECT_F badge{frame.right - 6 - ageWidth, frame.top + 6, frame.right - 6, frame.top + 22};
        Widgets::Badge(badge, age, Core::Color(S.Header, 0.78f), Core::Color(S.TextSoft), badge.bottom - 4.5f, 0.5f, Font::Foot);
    }

    static void DrawLoading(const D2D1_RECT_F& frame)
    {
        const D2D1_COLOR_F color = Core::Color(Style::Style.TextDisabled);
        const float centerX = (frame.left + frame.right) / 2;
        const float centerY = (frame.top + frame.bottom) / 2;

        Widgets::Icon(Icons::Icon::Clock, {centerX, centerY - 10}, 22, color);
        Core::Text(Font::Foot, Lang::T(L"Highway cameras loading…", L"Caméras routières en chargement…"), centerX, centerY + 24, color, Align::Center,
                   frame.right - frame.left - 12, 1.f);
    }

    int CameraView(D2D1_RECT_F frame)
    {
        ForgetUnusedPictures();

        // Stretch by stretch, in the order of the cards.
        std::vector<const RoadCamera*> cameras;
        for (const RoadCamera& camera : Conditions::Latest.Cameras)
            cameras.push_back(&camera);
        std::stable_sort(cameras.begin(), cameras.end(), [](const RoadCamera* a, const RoadCamera* b)
                         { return a->Route < b->Route; });

        Core::RectFilled(frame, Core::Color(Style::Style.Background));
        if (cameras.empty())
        {
            DrawLoading(frame);
            return -1;
        }

        const size_t turn = static_cast<size_t>(std::fmod(std::floor(Core::g_Status.Now / SecondsPerCamera), static_cast<double>(cameras.size())));
        const RoadCamera* current = cameras[turn];
        if (s_Showing != current->ViewId)
        {
            s_Previous = s_Showing;
            s_Showing = current->ViewId;
            s_Mix = s_Previous < 0 ? 1.f : 0.f;
        }
        s_Mix = Animation::Ease(s_Mix, 1.f, Animation::g_AnimationStyle.TextFade * 0.75f);

        const RoadCamera* previous = nullptr;
        for (const RoadCamera* camera : cameras)
            if (camera->ViewId == s_Previous)
                previous = camera;

        Core::PushClip(frame);
        DrawPicture(previous, frame, 1.f - s_Mix);
        DrawPicture(current, frame, s_Mix);
        DrawCaption(*current, frame);
        Core::PopClip();

        Core::Border(frame, Core::Color(Style::Style.Border));
        return current->Route;
    }
}
