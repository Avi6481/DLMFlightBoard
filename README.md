# DLM Flight Board

A full-screen Windows app for the TV in the Detour Lake Mine (CDT9) departure lounge. It shows
people waiting to fly out which flight is coming in and when it lands, what has come and gone
today, the weather at the mine and where they are going, and the roads home.

It runs by itself and everything on it is real data.

## How it works

- **Flights.** FlightAware's public pages give each Perimeter (PAG) flight in or out of the mine
  with its times. Free ADS-B feeds (adsb.lol, adsb.fi) track the plane while it flies, and the
  board counts down to landing.
- **Weather.** Airport reports from aviationweather.gov. Weather at the mine, the forecast and
  warnings from Environment Canada.
- **Roads.** Ontario 511 road conditions, closures and a highway camera (free key).
- **Ticker.** Road closures, weather warnings and CBC / Radio-Canada headlines.
- **Quiet and night screens.** When nothing is flying, the board shows the weather and the next
  departure, and at night it dims to a clock.
- It switches between English and French every 20 seconds.
- Finished flights are saved in `logs\` next to the exe.

All settings are in the `Config` folder: `settings.json`, `style.json`, `schedule.json`, and
`secrets.json` for the Ontario 511 key (copy `secrets.example.json`).

## Building

Open `DLMFlightBoard.slnx` in Visual Studio 2026 (with **Desktop development with C++**), pick
**Release | x64** and build. Run it with `--demo --windowed` to replay a recorded day in a window.

The board downloads everything with curl. The first build gets curl through the vcpkg that comes
with Visual Studio (from `vcpkg.json`), which takes a minute and needs internet. It is built into
the exe, so there are no extra DLLs.

Every push to `main` is also built on GitHub. The ready-to-run app goes to the `release` branch.

## Putting it on the TV

On the TV PC, open PowerShell (no admin needed) and run:

```powershell
irm https://raw.githubusercontent.com/Avi6481/DLMFlightBoard/main/Deploy/install.ps1 | iex
```

It asks for the Ontario 511 key, installs the board to `%LOCALAPPDATA%\DLMFlightBoard` and starts
it at every log-on. It doesn't need git or a GitHub login.

From then on `Board.ps1` runs hidden in the background. Every 10 minutes it checks the `release`
branch and installs a new build if there is one, and it reopens the board if it closes.
