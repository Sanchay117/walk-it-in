# Walk It In

**Can I still walk home by eight?** Set a deadline on your UNA Watch and head out. Walk It In shows when you would get back by walking or running along your trail. Stop for a coffee and the clock keeps going. On the way back, the watch tells you how much farther to run before you can walk the rest.

| Time to turn | After a three-minute wait | Last kilometre |
| --- | --- | --- |
| ![Walking would get you home by 07:58](proof/last-walk.png) | ![Run 500 m to earn back three minutes](proof/run-first.png) | ![Walk the rest](proof/walk.png) |

## Try the one-minute demo

On a Mac with the [build tools](#build-and-verify) installed, double-click [Try Demo.command](Try%20Demo.command) or run `./walk.sh demo`. Watch the first trip without pressing anything. It plays at 30x speed with short holds at the key decisions.

1. At 07:40 you're at a crossing 1.5 km from home. Walking takes 18 minutes and running takes nine. Your deadline is 08:00 with two minutes in reserve.
2. You wait three minutes. At 07:43 you need to run 500 m before walking.
3. A double vibration signals that you can walk. The [summary](proof/done.png) shows the arrival time, margin, distance and elapsed time.

The demo uses a synthetic route with fixed settings and respects your haptics preference. It never writes an activity or changes your streak. For the regular interface, open [Walk It In.command](Walk%20It%20In.command) or run `./walk.sh run`. The SDK's default runner circles a track independently of the buttons. Press **4**, then **3** to switch to the guided demo before starting.

## On the watch

| Mac | UNA | Before leaving | On the move |
| --- | --- | --- | --- |
| 1 / 2 | L1 / L2 | Change the deadline by a minute. Hold for half a second and release for ten minutes. | Cycle through [arrival times](proof/outbound.png), [trail](proof/trail.png), [paces](proof/paces.png) and [plan](proof/plan.png). |
| 3 | R1 | Start after GPS locks, or select and save an option. | Turn after at least 25 m. On the return, go back to the estimates. |
| 4 | R2 | Open [Options](proof/menu.png), go back or cancel. | Open the [end prompt](proof/end.png). Press R2 to resume. |

Retrace the same route after pressing R1. Arrival near the start saves the trip automatically. To finish elsewhere after 25 m, press R2 then R1 to save or R2 then L2 to discard. For a shorter outing, R2 then R1 discards it. On the summary, L1 opens weekly progress, L2 opens recent trips, R1 starts over and R2 exits. Esc closes the simulator.

### Plan the finish

| Countdown | Climb on the return | Walking target |
| --- | --- | --- |
| ![Time and distance left to run outward](proof/countdown.png) | ![Extra time for ascent](proof/climb.png) | ![Walk the final kilometre](proof/last-km.png) |

- **Finish** offers Walk home, Last 5 min, Last 1 km or Max run. The five-minute option uses your walking pace to estimate the walking distance. Max run plans to run the entire return.
- **Turn in** counts how much longer you can keep running away from the start. Every extra metre adds to the return too. **Stop up to** shows how long you can stay in place. Both estimates protect your buffer. When the full cooldown no longer fits, the watch shortens the walk.
- **Paces** default to 12:00 min/km walking and 6:00 running. After ten qualifying running samples, recent GPS speed replaces the starting run pace. Walking pace stays fixed. A filtered GPS elevation profile adds four seconds per metre of expected climbing. This is an estimate, especially in noisy GPS conditions.
- **Alerts** warn at 30 seconds of spare time for the walking plan and 20 seconds for an all-running return. Press R1 to mark the turn. On the way back, running distance rounds up to 10 m. Arrival estimates round up to the minute. Advice uses seconds and includes the buffer, two minutes by default.
- **Trail** shows north up, your start in gold and your latest location in white. The app hides estimates during [signal loss](proof/lost.png), a large outward gap or a [detour](proof/off-route.png). Return to the last fix after a gap, or [rejoin the trail](proof/rejoined.png) after a detour.

Keep the app open during the trip. It follows recorded points and has no street map or turn-by-turn directions. Nearby paths, GPS drift, surface conditions and later stops can change the estimates. The clock uses local time at launch plus elapsed seconds, including across midnight. Restart before a new trip after changing time zones.

### Progress and privacy

| This week | Trip details | Optional GPS recording |
| --- | --- | --- |
| ![Active days, on-time outings, week totals and streaks](proof/week.png) | ![Running and walking splits and arrival margin](proof/history.png) | ![FIT export setting](proof/export.png) |

- Choose a [weekly goal](proof/goal.png) of one to seven active days in Options. The default is three. The week starts Monday. Multiple outings on one day count once toward your goal and consecutive-day streak. A late or manually ended trip still counts as activity. Only returns by the deadline earn on-time credit.
- **History** stores 32 recent summaries on the device, without GPS coordinates. Press L1 or L2 to browse and R1 to switch between History and This week. Speed estimates separate running from walking. Elapsed time includes stops and can exceed the sum of the two moving times.
- **Options > FIT export** is off by default. Enabling it records coordinates, time, speed and available elevation in a FIT activity, with outbound and return laps when you turn. The app uses UNA's activity writer and notifies the watch when a file is ready. There is no direct Strava integration. FIT files can reveal your starting location.
- The Mac simulator stores interactive data under `$UNA_ROOT/.build/WalkItIn-desktop/fs`. Activity files are under `Activity/YYYYMM/`. Automated scenarios use separate temporary filesystems and synthetic positions.

## Build and verify

The tested setup uses Apple Silicon, Xcode command line tools, SDL2, CMake 3.31, Ninja and Python 3 with Pillow and pyelftools. The watch build also needs Arm GNU Toolchain 14.3.Rel1 (`arm-none-eabi-gcc` on PATH). The tests use GoogleTest, fetched on first configure unless the pinned sources are cached. To set up beside a fresh clone on macOS, run these commands from the parent directory.

```sh
git clone https://github.com/UNAWatch/una-sdk.git
git -C una-sdk checkout 1b8994f81d5cca346eef6342289753d3721426ba
git -C una-sdk submodule update --init --recursive
brew install sdl2
python3 -m venv .venv
.venv/bin/python3 -m pip install 'cmake==3.31.10' ninja pillow pyelftools
cd walk-it-in
./walk.sh build
./walk.sh demo
```

The launcher defaults to the parent directory for `UNA_ROOT` and its `una-sdk` folder for `UNA_SDK`. Override either with an absolute path. The pinned SDK supplies LVGL and the RunLVGL activity writer. The scripts also recognize the parent's `.venv/bin` and `.tools/arm-gnu/bin`.

```sh
./walk.sh unit    # C++ host tests
./walk.sh check   # Host tests and isolated headless LVGL scenarios
./walk.sh watch   # Validate the manifest and build the Arm package
```

[Verification results](proof/README.md) cover the simulator and development package. Test GPS acquisition, alert strength, return tracking, button labels and power consumption on a physical watch before relying on it outdoors.

## Development build

The watch and simulator use [the same manifest](app-manifest.json) for UNA app `94F20590A1BD1729` under `sanc117`. Firmware floor is 1.4.0. The watch build writes `Output/WalkItIn_0.0.0-dev.uapp` locally. Before a release, update the manifest version and binary name and rebuild from a clean version tag.

[Journey](Software/Libs/Sources/Journey.cpp) handles route matching and time estimates. [Service](Software/Libs/Sources/Service.cpp) connects the sensors, clock, vibration, [history](Software/Libs/Sources/History.cpp) and [FIT recording](Software/Libs/Sources/Recording.cpp). [MainScreen](Software/Apps/LVGL-GUI/gui/src/screens/MainScreen.cpp) draws the watch interface. [Launcher.swift](tools/Launcher.swift) generates the watch icons.

The UNA LVGL tutorial scaffold and SDK assets are covered by the [UNA licence](LICENSE-UNA). Poppins is distributed under the [SIL Open Font License](LICENSE-Poppins.txt).
