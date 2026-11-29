# CDT9 flight data notes (2–12 Nov 2026)

These notes come from FlightAware's public pages, which keep about two weeks per flight number
without an account: 36 legs touching CDT9, plus 21 approach tracks. The raw rows are in
[cdt9-flights-nov-2026.csv](cdt9-flights-nov-2026.csv).

## Who flies, when
- Every flight is Perimeter Aviation (callsign PAG), Dash 8-300.
- Flights run **Monday to Thursday**; there were none Friday to Sunday.
- Departures from Detour Lake go to **Timmins**, except PAG 4331 to North Bay on Thursdays.
  Some Timmins legs (PAG 4311) carry on to North Bay and Toronto.

## Timing
| | Median | Range |
|---|---|---|
| Flight time Timmins → Detour Lake | 31 min | 29–34 |
| Flight time Detour Lake → Timmins | 26 min | 20–37 (departure times here are less precise) |
| Flight time North Bay ↔ Detour Lake | 59–61 min | 55–67 |
| Leaving Detour Lake vs filed time | **+10 min** | 80% within +14 |
| Leaving Timmins for Detour Lake vs filed | −1 min | −12 to +35 |
| Leaving North Bay vs filed | −12 to −24 min (leaves early) | |

**Disruptions:** Tue 10 Nov, PAG 4101 left 9.5 h late and PAG 4120 2.5 h late. A whole-day
event, probably weather.

## What changed in the app
- **ETA near the strip:** the approach allowance is now fitted to these tracks.
  - Average error dropped from **+1.9 min** (the old formula ran late, 4 min late at 80 NM)
    to **±0.5 min**.
  - Beyond 55 NM the aircraft is often still climbing, so the ETA uses the typical cruise
    ground speed (255 kt) instead of the momentary one.
- **Taxi-out of 10 min:** wheels-up ~10 min after the filed time is normal, so it no longer
  shows as DELAYED.
- **Arrival times** in `schedule.json` now use the real flight times above.

## Going back a year
The public pages stop at about two weeks. To cover the last year, options are:
1. **FlightAware free account:** 3 months on the website.
2. **OpenSky Network free account:** a year of ADS-B-derived flights through their API. Times
   near the strip are less precise because of the coverage gap.
3. **FlightAware AeroAPI Standard** ($100 minimum for one month): official times for the full
   year through the history endpoints, roughly $15 of queries.
