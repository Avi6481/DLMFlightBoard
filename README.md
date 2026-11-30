# DLM Flight Board

A full-screen Windows app for the TV in the Detour Lake Mine (CDT9) departure lounge. It shows
people waiting to fly out what they want to know: which flight is coming in, when it lands, the
weather where they are going, and the roads home.

It runs by itself. Nobody has to touch it, and everything on it is real data.

![The board](Docs/screenshot.png)

## What's on the screen

- **The flight coming in.** Where it is from, when it lands, a countdown, and how far away it
  is. It is picked up from live tracking as soon as it takes off for the mine. Close to the
  strip, where tracking ends, it says "below radar" and keeps counting down.
- **Today.** What has landed and left so far today.
- **Weather.** Temperature, wind and conditions at Sudbury, North Bay, Timmins and Toronto.
- **Roads home.** Ontario 511 road conditions for the drives home, down to Barrie, with a live
  highway camera. Collisions and closures stand out.
- **The map.** The mine and the airports it flies to. Gold is a flight coming in, blue is a
  flight leaving, and faint lines show today's flights.
- **The ticker.** Road closures, weather warnings and Canada headlines along the bottom.
- **Weather warnings.** A strip appears only when Environment Canada has a warning for the mine
  or a destination. The area is shaded on the map.
- **Northern lights.** A small card appears on nights with a real chance of seeing them.
- **English and French.** The whole board switches language every 20 seconds.
- **Night screen.** Between 21:00 and 05:00, when nothing is flying, it dims to a clock and
  wakes up by itself when a flight takes off for the mine.

There is no BOARDING status. Nothing in the data says when boarding starts, so the board never
guesses.

## Try it

```bat
x64\Release\DLMFlightBoard.exe --demo --windowed
```

The demo replays a real day (Thursday 12 November 2026) with every flight at its recorded
time. Weather, roads and news are live. **F11** switches full screen and **Esc** quits.

## Putting it on the TV

1. Build it (see below) and copy the `x64\Release` folder to the PC, for example
   `C:\DLMFlightBoard`. It needs no installer.
2. Put your Ontario 511 key in `Config\secrets.json` (copy `secrets.example.json`). The key is
   free from the Developers page on 511on.ca.
3. Make it start with Windows: press **Win+R**, type `shell:startup`, and put a shortcut to
   `DLMFlightBoard.exe` there. Set the PC to sign in automatically.

It runs full screen, hides the mouse pointer, keeps the screen awake, and moves the picture a
pixel or two every few minutes so nothing burns into the TV.

### In a virtual machine

It works without a graphics card. Give the VM Windows 11, 4 CPUs and 8 GB of memory, and set
`"syncInterval": 4` in `settings.json` (15 frames a second), which halves the CPU use.

## Settings

All in the `Config` folder next to the exe.

| File | What it is for |
|---|---|
| `settings.json` | Airports, the tracking feeds, language, night screen, roads and the ticker. Needs a restart. |
| `style.json` | Every colour, size and animation speed. Save it and the TV changes within a second. |
| `schedule.json` | Optional. List flights here only if you want departures shown ahead of time. Empty by default. Saving it updates the TV. |
| `secrets.json` | The Ontario 511 key. Kept out of git. |

`Docs\perimeter-rotation-nov-2026.json` has the real Perimeter schedule from November 2026 in
the `schedule.json` format, with every field explained.

A mistake in one of these files is shown in red on the map instead of breaking the board.

## Options

| Option | What it does |
|---|---|
| `--demo` | Replay the recorded day. `--demo-at 09:00` starts it at another time. |
| `--windowed` | Start in a window. Add `--size 1920x1080` for an exact size. |
| `--monitor N` | Which display to use (0 is the main one). |
| `--config DIR` | Read the config files from another folder. |
| `--software` | Draw without the graphics card. |
| `--screenshot out.png` | Save one picture of the board and quit. |

## What it saves

Finished flights go into `logs\flights.csv`, with scheduled and actual times. Today's map
lines go into `logs\tracks-<date>.csv`. Both are read back after a restart, so nothing is
forgotten. Track files older than 30 days are removed.

## Where the data comes from

| Source | What it gives |
|---|---|
| adsb.lol (adsb.fi as a backup) | Live aircraft positions. Free, no key. |
| aviationweather.gov | Airport weather reports. |
| Environment Canada | Weather warnings and their areas. |
| Ontario 511 | Road conditions, closures and highway cameras. Free key. |
| NOAA | Northern lights forecast. |
| CBC News and Radio-Canada | Headlines for the ticker. |
| FlightAware AeroAPI | Optional and off by default. It is paid, and its cheap tier is for personal use only. |

The flights are Perimeter Aviation (callsign PAG). `Docs\flight-data-notes.md` has what two
weeks of real flights showed and how that tuned the arrival times.

## Building

Open `DLMFlightBoard.slnx` in Visual Studio 2026 (Desktop development with C++), pick
**Release | x64** and build. **F5** runs it in a window. The exe lands in `x64\Release` with
its `Assets` and `Config` folders next to it.

## Credits

Map data © [Natural Earth](https://www.naturalearthdata.com) (public domain). Aircraft
positions © adsb.lol contributors (ODbL). Road data and camera images © Ontario 511. Weather
alerts © Environment and Climate Change Canada. Kp forecast: NOAA Space Weather Prediction
Center. Line icons follow [Lucide](https://lucide.dev) (ISC licence).
