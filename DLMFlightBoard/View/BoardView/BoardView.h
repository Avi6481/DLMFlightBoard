#pragma once

// The right-hand side of the screen: what someone waiting to fly out wants to know.
// BoardView.cpp lists the sections top to bottom; each one has its own file.
namespace View::Board
{
    void View();
    void Reset(); // forget what was on screen (waking from the night screen)

    void NoticeView();       // a one-line message from schedule.json, pinned to the bottom
    void AlertView();        // a weather warning covering the mine or a destination
    void InboundView();      // the main card: the flight on its way in
    void OtherInboundView(); // a second flight on its way at the same time (rare)
    void LaterTodayView();   // scheduled departures (only when schedule.json lists flights)
    void ComingUpView();     // departures on the coming days
    void WeatherView();      // where people are going, pinned to the bottom
    void TodayView();        // what has landed and left today
    void OverheadView();     // airliners passing over (when other traffic is switched on)

    void ResetInbound();
    void ResetOverhead();
}
