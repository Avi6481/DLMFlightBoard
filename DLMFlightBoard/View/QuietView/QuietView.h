#pragma once

// The daytime quiet screen: nothing is flying and no departure is due soon, so the board makes
// way for the weather at the mine and the next departure. The header and the ticker stay.
//
//  AT THE MINE · KESAGAMI STATION, 45 KM        │  NEXT DEPARTURE              IN 1 H 36
//  −5°   feels like −12                          │  13:45  TIMMINS
//        wind NW 15–38 km/h · humidity 79 %      │  PAG 4311 · Dash 8-300
//  ┌ TODAY ┐ ┌ TONIGHT ┐ ┌ TUESDAY ┐ ┌ ...      │  TODAY
//  sunrise 07:54 · sunset 16:33                  │  WHERE YOU'RE GOING
namespace View::Quiet
{
    void View();

    float MineView(float left, float right, float top);           // the reading at the mine; returns where it ends
    float ForecastView(float left, float right, float top);       // the area's forecast cards; returns where it ends
    float HoursView(float left, float right, float top);          // the next hours, every other hour; returns where it ends
    float DepartureView(float left, float right, float top);      // the next departure; returns where it ends
    float TodayView(float left, float right, float top);          // what landed and left today; returns where it ends
    void PlacesView(float left, float right, float top);          // weather where people are going
    void CreditsView(float left, float right, float baseline);    // where the data comes from
}
