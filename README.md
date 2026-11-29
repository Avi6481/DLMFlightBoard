# DLM Flight Board

A full-screen Windows 11 app for the Detour Lake Mine (CDT9) departure lounge: the room for
people heading out. A live map of the corridor to Timmins, North Bay and Toronto sits on the
left. The panel on the right shows what someone waiting wants to know:

- **Weather alert strip:** shown only when Environment Canada has a warning, watch or
  advisory covering the mine or a destination. The area is also shaded on the map.
- **On its way to Detour Lake (main card):** the flight coming in right now, all from live
  tracking: where it's from, when it touches down and a countdown, its altitude, speed and
  distance, and a progress bar. Near the strip, where radar coverage ends, it says "below
  radar" and keeps counting down on its last speed. No schedule is needed: any PAG flight
  pointing at the mine is picked up as it takes off (a stop on the way, like Toronto → North
  Bay → here, is skipped until it leaves the stop).
- **Today:** what actually landed and left today, from live tracking.
- **Schedule (optional):** `Config\schedule.json` is empty by default. List flights there only
  if you want departures shown ahead of time; the real Nov 2026 rotation is kept in
  `docs\perimeter-rotation-nov-2026.json`.
- **Roads home (bottom band):** Ontario 511 for the drives home, down to Barrie: Cochrane –
  Timmins, Timmins – Sudbury, Sudbury – Barrie, Cochrane – North Bay, North Bay – Barrie. One
  card per stretch: highway shields, a north-to-south strip of the 511 sections coloured by
  their own condition reports, the worst condition and where it is, collisions in yellow and
  CLOSED (with direction) only while a closure is actually in effect; a collision leads the
  card. Each card also gives the length of the drive (≈, from 511's own road geometry) and when
  it gets dark along that road today (civil dusk). One highway camera on the left cycles through
  the stretches every 10 s, and the card it's showing is marked ON CAMERA. The band follows the
  screen's grid: the camera and two cards under the map, three under the board.
- **Weather:** a card at the bottom of the right side (icon, temperature, wind in km/h,
  conditions) for the airports in `settings.json` "weather". The header is just the name, date
  and clock.
- **Ticker (CP24-style, along the bottom):** closures and collisions on the roads home,
  Environment Canada warnings, and Canada headlines (CBC News in English, Radio-Canada in
  French; headlines only, credited). Each item keeps the language it entered in, so nothing
  changes language while it's being read. `"ticker"` in `settings.json`; `"news": false` keeps
  only road and weather alerts.
- **Map:** framed on the DLM corridor (the mine, Timmins, North Bay, Sudbury) so the flights
  that matter are big. Only the airports and the towns in `"map"` → `"places"` are labelled
  (Cochrane by default); flight labels keep clear of them. Gold is the flight coming in, blue
  is a flight leaving.
- **Northern lights:** NOAA's Kp forecast for the dark hours at the mine. It only appears when
  the odds are real (Kp 3 and up): "Good chance tonight · Kp 4 · best around 22:00".
- **Icons:** weather in the header and on the departure card is an icon (sun, moon, cloud, rain,
  snow, ice, fog, thunder, wind) with the temperature and a wind arrow in km/h. Pilot codes
  (VFR/IFR) are gone. Notifications, the alert strip and the highways have icons too.
- **Today's flights on the map:** a faint line for every flight in or out of the mine today.
  The stretch below radar coverage near the strip is dotted. Points are saved to
  `logs\tracks-<date>.csv`, so a restart keeps the day's lines.
- **English / French:** the whole board switches language every 20 s with a cross-fade
  (`"language"` in `settings.json`: `"en"`, `"fr"` or `"alternate"`). Weather wording and
  Environment Canada alert names switch too; the feed publishes both languages.
- **Night screen:** between 21:00 and 05:00, when nothing is flying, the board fades to a dim
  clock with the day's last flight and any weather warning. It wakes by itself the moment a
  flight takes off for the mine. Nobody has to switch it.

The board runs unattended, so it only shows what a feed or the clock can tell it. There is no
BOARDING status, because nothing in the data says when boarding starts.

All of it is real data; nothing on screen is filler. See
[docs/flight-data-notes.md](docs/flight-data-notes.md) for what two weeks of real CDT9 flights
showed and how it tuned the ETAs.

![Demo frame](docs/screenshot.png)

- **Rendering:** Direct3D 11 device + DXGI flip-model swap chain, drawn with Direct2D 1.1 and
  DirectWrite. The map, icons and text stay sharp at 1080p or 4K. It runs at 30 fps and uses
  about 15% of one CPU core.
- **Motion and feel** follow Avi's UI guide:
  - Rows glide when they re-sort, and fade and rise in or out instead of popping.
  - Status colours and times cross-fade, and delay lines type out while keeping the part that
    didn't change.
  - One highlight with an accent bar follows the next flight.
  - Idle motion breathes on staggered phases.
  - Every colour, timing and size lives in `Config\style.json`, which reloads live.

## Where the flight data comes from

I checked what actually exists for CDT9 before wiring anything in:

| Source | Cost | What it gives for CDT9 | Gaps |
|---|---|---|---|
| **adsb.lol** (default) | Free, no key | Live position, altitude and speed every few seconds, by callsign (`PAG4120`) | No schedule. Coverage ends about 25 NM / 11,000 ft out from the strip, so the last ~5 minutes aren't seen. |
| **Your `schedule.json`** | Free | The rotation, already filled in with the real Perimeter flights | Typed by hand; dispatch changes need an edit. |
| **Auto-pickup** | Free | Any `PAG` flight heading into or out of CDT9 is added on its own, with the origin worked out from where it took off | Needs ADS-B coverage. |
| **FlightAware AeroAPI** (optional) | $0.02 a call | Every CDT9 flight with scheduled, estimated and actual times, delays, cancellations and diversions | Paid. See the licence note below. |
| aviationweather.gov | Free | METARs for the origin airports | CDT9 itself has no weather report. |
| Environment Canada (api.weather.gc.ca) | Free | Official weather warnings, watches and advisories, with their areas | |
| adsbdb.com | Free | Airline and route for airliners overhead | Charter callsigns like PAG aren't in it. |
| Ontario 511 (511on.ca) | Free, needs a developer key | Road conditions, closures and highway camera images, in English and French | Limited to 10 calls a minute; the board uses 4 every 10 minutes. |
| NOAA SWPC | Free, no key | 3-day planetary Kp forecast for the northern lights | Kp says how strong, not whether it's cloudy at the mine. |

**The real rotation** (Perimeter Aviation Dash 8-300s, every CDT9 flight FlightAware showed
for 2–12 Nov 2026) is kept in `Docs\perimeter-rotation-nov-2026.json`. Flights run Monday to Thursday.
Departures almost all go to Timmins:

| Day | Departures from Detour Lake | Aircraft coming in |
|---|---|---|
| Mon | PAG 4311 → Timmins 13:35 (continues to Toronto) | PAG 4100 from Timmins, PAG 4310 Toronto → North Bay → here |
| Tue | PAG 4101 07:05, PAG 4141 19:05 | PAG 4120 14:35, PAG 4150 18:35 |
| Wed | PAG 4101, PAG 4121 (some weeks), PAG 4141 | PAG 4120, PAG 4140 (some weeks), PAG 4150 |
| Thu | PAG 4101, PAG 4331 → North Bay → Toronto 15:05, PAG 4121 16:35, PAG 4141 | PAG 4330 from North Bay 09:25, PAG 4120, PAG 4140 18:05 |

There are no Toronto-direct or Sudbury flights. Any PAG flight not listed is picked up
automatically. Check the times with dispatch: Wednesdays sometimes run 20–40 minutes later.

**About the coverage gap:** the last ADS-B fix is usually 15–25 NM out. The board keeps
counting down on the last known speed. It shows the aircraft as "BELOW RADAR COVERAGE · EST."
and calls the landing at the estimate. A small receiver at the mine (Raspberry Pi + RTL-SDR
dongle, roughly $150) would close the gap: add its `aircraft.json` as a second feed in
`settings.json`.

**AeroAPI licence:** one `GET /airports/CDT9/flights` call returns all of the day's flights for
$0.02. With `"maxCallsPerDay": 8` it stays inside the $5/month credit of FlightAware's Personal
tier. However, FlightAware licenses Personal for personal use only. A company waiting-room
screen is meant to use the Standard tier ($100/month minimum). That's why it's off by default,
and the board doesn't need it.

## Try it

```bat
x64\Release\DLMFlightBoard.exe --demo --windowed
```

`--demo` replays a real day: Thursday 12 Nov 2026, every PAG leg at its recorded takeoff and
landing time, against the real `schedule.json`. Aircraft are reported the way the live feed
sees them (nothing on the ground, nothing inside the coverage gap ~25 NM / 11,000 ft around
the strip), so arrivals show "below radar coverage" and are called at the estimate, just like
live. Weather, alerts, northern lights and roads are live. It starts at 14:40 that afternoon;
`--demo-at 09:00` starts it elsewhere. **F11** toggles full screen and **Esc** quits.

## Setting up the TV PC

1. Build Release, then copy the `x64\Release` folder (the exe with its `Assets` and `Config`
   folders; the `obj` folder isn't needed) to the PC, for example `C:\DLMFlightBoard`. It needs
   no installer and no Visual C++ runtime.
2. Check `Config\schedule.json` against dispatch.
3. Start it with Windows: press **Win+R**, type `shell:startup`, and put a shortcut to
   `DLMFlightBoard.exe` there. Set the PC to sign in automatically.
4. It runs full screen, hides the pointer, keeps the screen awake and drifts the image 1–2 px
   every few minutes to protect the TV from burn-in. Set `"monitor"` in `settings.json` if the
   TV isn't the main display.

Every finished flight is added to `logs\flights.csv` (scheduled and actual times, delay in
minutes). That file is also read back after a restart, so landed flights aren't forgotten.
Today's map lines are kept in `logs\tracks-<date>.csv`; files older than 30 days are removed.

## The schedule (`Config\schedule.json`)

Save the file and the TV updates within a few seconds. A typo shows in red on the map, and the
last good schedule stays up.

```jsonc
{ "flight": "PAG 4120", "callsign": "PAG4120", "from": "CYTS", "to": "CDT9",
  "dep": "14:35", "arr": "15:15", "days": ["Tue", "Wed", "Thu"], "aircraft": "Dash 8-300" }
```

| Field | Meaning |
|---|---|
| `flight`, `from`, `to`, `dep`, `arr` | Required. Local times `HH:MM`. Airports: CDT9, CYTS, CYYZ, CYYB, CYSB (add more in `settings.json`). |
| `callsign` | What the aircraft broadcasts (`PAG4120`). This is how it's tracked. |
| `days` / `date` | Days the flight runs, or one `YYYY-MM-DD`. Leave both out for every day. |
| `route` | Text under the city, e.g. `Toronto → North Bay`. |
| `inbound` | For a departure, the arrival that brings its aircraft. Its delay carries over, with `turnaroundMin` = 20 by default. |
| `status` | Manual override: `CANCELLED`, `DELAYED`, `ON TIME`, `DEPARTED`, `LANDED`. |
| `estDep` / `estArr` | Manual estimate when dispatch phones in a delay. |
| `remark` | Short note, e.g. `WEATHER AT ORIGIN`. |

The top-level `"notice"` field puts one line of text at the bottom of the board. It's empty by
default and hidden when empty.

## Statuses and notifications

| Status | When |
|---|---|
| ON TIME / DELAYED / EARLY | Estimate within ±5 min of schedule, later, or earlier. |
| EN ROUTE / ARRIVING | Seen airborne; ARRIVING inside 15 NM. ETA = distance ÷ ground speed + approach allowance. |
| LANDED / ARRIVED | Seen on the ground, or confirmed by FlightAware. ARRIVED = inferred after the signal ended near the strip. |
| DEPARTED | Departure seen airborne. There is no BOARDING status: nothing in the data says when boarding starts, so the board never guesses. |
| NO UPDATE | A tracked flight not seen 3 h after its departure time. |

A notification appears in the top-left of the map when a flight departs, is on final, lands,
is cancelled, or slips another 10 minutes. It types out, then counts down
with a thin bar. Repeats merge into one card with a ×2 badge.

## Highways (`"roads"` in `settings.json`)

The 511 developer key goes in `Config\secrets.json` as `"roadsKey"` (copy `secrets.example.json`);
that file is kept out of git. A key in `"roads"."key"` in `settings.json` works too. Keys come from
the Developers page on 511on.ca. Each stretch lists its highways and a box `[min lat, min lon, max lat,
max lon]`; any 511 section on those highways that passes through the box counts towards it.
Add or change stretches there. `"cameras": false` turns the camera card off.

## Tuning the look (`Config\style.json`)

Every colour token, animation speed and size is in this file. Save it and the TV restyles
within a second, so you can tune by eye on the screen itself. Speeds use
`value += (target - value) * (1 - e^(-speed·dt))`, which is about 95% done after `3 / speed`
seconds.

## Command line

| Option | |
|---|---|
| `--demo` | Simulated flights. |
| `--windowed` | Start in a window. With `--size 1920x1080`, the window is exactly that size. |
| `--software` | Draw on the CPU instead of the graphics card, as in a VM with no GPU (the board falls back to this by itself when there's no GPU). |
| `--monitor N` | Which display (0 = primary). |
| `--config DIR` | Read the config files from another folder. |
| `--screenshot out.png [--size 3840x2160]` | Render the last 5 seconds of animation and save the final frame. |
| `--aeroapi-file response.json` | Use a saved AeroAPI response instead of calling the API (testing). |

`--roads-file DIR` reads saved Ontario 511 responses (`roadconditions.json`, `roadconditions_fr.json`,
`event.json`) instead of calling the API, to check how the roads band looks on a bad day.

## Running in a VM (shown on Userful through VNC)

A VM has no graphics card, so the board draws on the CPU. Measured at 1920×1080 on a Ryzen 7 5800X
(29 Nov 2026): about 1.2 cores at 30 fps, **0.65 cores at 15 fps**, ~90 MB of memory. With a GPU it's
about 0.1 core.

| | |
|---|---|
| OS | Windows 11 (64-bit) |
| CPU | 4 vCPUs (2 is the bare minimum at 15 fps; the VNC server and Windows need room too) |
| Memory | 8 GB (Windows 11 needs 4 GB) |
| Disk | 64 GB (Windows 11's minimum; the board needs a few MB plus logs) |
| GPU | None needed. A virtual 3D GPU, if the host has one, cuts CPU use to ~0.1 core |
| Screen | 1920×1080 |
| Network | ~1 GB a day out, HTTPS to `api.adsb.lol`, `opendata.adsb.fi`, `511on.ca`, `aviationweather.gov`, `api.weather.gc.ca`, `services.swpc.noaa.gov`, `api.adsbdb.com`, `www.cbc.ca`, `ici.radio-canada.ca`. In: Remote Desktop (3389), or VNC (5900), from the Userful server only |

Set `"syncInterval": 4` in `settings.json` (15 fps): it halves the CPU, and a remote screen can't
show more than that smoothly anyway.

So it runs with nobody there: sign in automatically, never sleep or lock, start the board at sign-in
(a shortcut in the Startup folder). Userful connects with its Remote Desktop source (the VM's IP,
port 3389, a user kept just for the board), so nobody else should sign in with that account. If
that gives trouble, use Userful's VNC Viewer source instead, with a VNC server such as TightVNC
running as a service in the VM. Activate Windows, or "Activate Windows" shows in the corner on the TV.

## Building

Open **`DLMFlightBoard.slnx`** in Visual Studio 2026 (Desktop development with C++), pick
**Release | x64** and build. **F5** runs it in a window. The exe lands in `x64\Release\` with
`Assets\` and `Config\` copied next to it; config files there are only copied when missing, so
edits made next to the exe are kept.

Put the 511 key in `DLMFlightBoard\Config\secrets.json` (copy `secrets.example.json`) before the
first build. That file is kept out of git.

```
DLMFlightBoard.slnx
DLMFlightBoard/
  Main/          Main.cpp (window, loop, services, command line), DLMFlightBoard.rc
  App/           Renderer: D3D11 device, swap chain, Direct2D/DirectWrite, PNG capture
  Core/
    Common/      Common helpers, JSON parser, geo maths, English/French text
    Config/      settings.json / schedule.json loader (+ secrets.json)
    Network/     WinHTTP client
    Flights/     Tracker (pickup, ETA, events), ADS-B feeds, FlightAware AeroAPI, --demo replay
    Map/         Basemap loader
    Roads/       Ontario 511 conditions, closures, cameras
    Weather/     METARs in plain English
    Extras/      Weather alerts, northern lights, airliner routes
    News/        CBC / Radio-Canada headlines
  UI/
    Style/       Colour tokens, motion and sizes, style.json loader
    Icons/       Line icons
  View/
    Board/       Scene: all drawing and animation (map, cards, roads band, ticker, night screen)
  Assets/        Basemap (Map/region.dlmmap) and the app icon
  Config/        settings.json, style.json, schedule.json, secrets.example.json
Docs/            Flight data notes, recorded flights, screenshots
Tools/           Map and icon builders (build_map.py downloads ~100 MB of Natural Earth data)
```

### Code style

Same as the Tsumi menu:

- **Namespaces follow the folders:** `App`, `Core::Flights`, `Core::Roads`, `UI::Style`,
  `UI::Icons`, `View::Board`, and so on. `Json`, `Geo` and `Lang` are the small utilities, and
  `Core/Common/Common.h` holds the global helpers (`Widen`, `Trim`, `Log`, `ReadFileUtf8`,
  `AppClock`). Code from another folder is called fully qualified, for example
  `Core::Flights::Tone::Good`; there's no `using namespace`.
- **Names:**
  - `PascalCase` for types, functions, methods, fields, enum values and constants
  - `camelCase` for locals and parameters
  - `m_` for class members, `g_` for globals, `s_` for file-level and function statics
- **File-local helpers** are `static` functions.
- **Layout:** braces on their own line, 4 spaces, everything inside a namespace indented, and
  `if`/`for` bodies on the next line (no braces for a single line). `.clang-format` at the repo
  root holds these rules, so **Ctrl+K, Ctrl+D** in Visual Studio formats a file the same way.

Map data © [Natural Earth](https://www.naturalearthdata.com) (public domain). Live tracking ©
adsb.lol contributors, ODbL.

## Credits

Line icons follow [Lucide](https://lucide.dev) (ISC licence). Map data © Natural Earth.
Aircraft positions © adsb.lol contributors (ODbL). Road data and camera images © Ontario 511.
Weather alerts © Environment and Climate Change Canada. Kp forecast: NOAA Space Weather
Prediction Center.
