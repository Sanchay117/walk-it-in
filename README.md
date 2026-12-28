# Walk It In

**Can I still walk home by eight?** Set a deadline, head out and see two arrival times for retracing your route. On the way back, the watch estimates how much farther to run before you can walk the rest.

| Turn to walk | After a stop | Switch to walking |
| --- | --- | --- |
| ![Walking would get you back by 07:58](proof/last-walk.png) | ![Run another 500 metres](proof/run-first.png) | ![Walk it in](proof/walk.png) |

## Try it on this Mac

Double-click [Try Demo.command](Try%20Demo.command) in Finder. Watch the full minute once without pressing anything. The **DEMO** label identifies a synthetic trip. It runs through the same route and timing code as GPS, at 30x speed with short holds at two decisions.

1. The runner stops at a crossing 1.5 km from home. Walking takes 18 minutes and running takes nine. The deadline is 08:00 with two minutes in reserve.
2. At 07:40, walking would reach home at 07:58. Three minutes later the runner starts back. Running the first 500 m saves those three minutes.
3. Around 07:46, a double vibration means the last kilometre fits at a walk. The [summary](proof/done.png) shows the time back, margin, route distance and elapsed time.

Double-click [Walk It In.command](Walk%20It%20In.command) to explore the normal interface with the SDK's simulated GPS. The default simulated runner circles a track and ignores your button presses. Use the guided demo to see a complete retrace. From the main screen, **4** then **3** starts the demo too.

| Mac | Watch | Before leaving | On the move |
| --- | --- | --- | --- |
| 1 / 2 | L1 / L2 | Add or subtract a minute. Hold for half a second and release for ten minutes. | Cycle through [arrival times](proof/outbound.png), [trail](proof/trail.png) and [paces](proof/paces.png). |
| 3 | R1 | Start after GPS locks, or select and save an option. | Turn after at least 25 m. On the return, go back to the estimates. |
| 4 | R2 | Open [Options](proof/menu.png), go back or cancel. | Open the end prompt. Press 3 to discard the trip or 4 to resume. |

On the summary press **3** to start over or **4** to exit. **Esc** closes the Mac window at any time. Defaults are 12:00 min/km walking, 6:00 running and a two-minute buffer. Options persist on this device. The demo uses fixed paces and buffer and respects the vibration setting.

## How to read it

- The home point is the start of this outing. Gold marks home on the north-up trail. The white dot is the latest location. Red signals a location or route problem.
- ETAs round up to the next minute. Advice uses seconds and aims for the deadline minus the buffer. A strong buzz warns that the walk margin is down to 30 seconds. A longer alert warns that the run margin is down to 20 seconds. Both are outbound cues.
- Stops spend time. After ten qualifying running samples, recent GPS speed replaces the initial running pace. The walking pace stays fixed. The watch estimates how much running recovers the walking shortfall and rounds the displayed distance up to 10 m.
- The app hides estimates during [GPS loss](proof/lost.png), a large gap in the outward track or a [detour](proof/off-route.png). Return to the last fix after a gap, or [rejoin the trail](proof/rejoined.png) after a detour. The clock keeps advancing.
- These are estimates for retracing the same path. GPS drift, nearby parallel paths, elevation, surface, weather and later stops can affect the outcome. The app has no street map or turn-by-turn routing. Keep it open during the trip. It uses local time at launch and elapsed seconds after that, including across midnight. Restart before starting a trip if the local time zone changes.
- The watch keeps the route in memory and saves only settings to `preferences.json`. This is a GPS utility with no FIT export or workout history. Ending a session clears the active route.

## Build and verify

The launchers use the [local UNA toolchain](../README.md). From this directory, run the following commands in Terminal.

```sh
./walk.sh build   # Apple Silicon SDL2 simulator
./walk.sh unit    # C++ host tests
./walk.sh check   # Unit tests and isolated headless simulator scenarios
./walk.sh watch   # Validate the manifest and build the Arm watch package
```

See [test results and screenshots](proof/README.md). Each check prints a fresh output directory with logs, 240 x 240 screenshots and private test filesystems.

[Journey.cpp](Software/Libs/Sources/Journey.cpp) holds the route and time calculations. [Service.cpp](Software/Libs/Sources/Service.cpp) handles the clock, sensors, messages and vibration. [MainScreen.cpp](Software/Apps/LVGL-GUI/gui/src/screens/MainScreen.cpp) draws the LVGL interface. [Launcher.swift](tools/Launcher.swift) generates both watch icons.

## Development build

The [watch package](Output/WalkItIn_0.0.0-dev.uapp) is a development build for UNA app `94F20590A1BD1729` under `sanc117`. The watch and simulator read the same [manifest](app-manifest.json). The SDK set the firmware floor to 1.4.0. Before a release, update the version and binary name in the manifest and rebuild from a clean version tag.

The [competition rules](https://unawatch.com/competition) allow simulator testing. This build has only been tested with the simulator and host tests. When hardware is available, check GPS acquisition, alert strength, return tracking, button labels and battery usage outdoors.

The project uses the UNA SDK LVGL tutorial scaffold and assets from SDK revision `1b8994f` under [its licence](LICENSE-UNA). Poppins is distributed under the [SIL Open Font License](LICENSE-Poppins.txt).
