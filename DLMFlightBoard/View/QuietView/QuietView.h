#pragma once

namespace View::Quiet
{
    inline constexpr float PanelHeaderHeight = 44.f;
    inline constexpr float PanelPadding = 20.f;
    inline constexpr float EmptyPanelHeight = 105.f;

    void View();

    void DrawPanel(D2D1_RECT_F panel, const std::wstring& title, uint32_t accent, const std::wstring& detail = L"");
    void DepartureView(D2D1_RECT_F panel);
    void ArrivalView(D2D1_RECT_F panel);
    float MineView(D2D1_RECT_F panel);
    float HoursView(D2D1_RECT_F panel);
    float ForecastView(D2D1_RECT_F panel);
    float RoadsHomeView(D2D1_RECT_F panel);
    float PlacesView(float left, float right, float top);
    void TodayView(D2D1_RECT_F panel, bool noUpcomingFlights = false, bool fillPanel = false);
    void HeadlinesView(D2D1_RECT_F panel);
    void NextStory(); // --debug: fade to the next headline now
}
