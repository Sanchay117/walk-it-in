# Walk It In verification

[Recorded results](verification.txt) include a 42-test host run and a 17-scenario native LVGL run on an Apple Silicon Mac. The 95 captures are 240 x 240 simulator frames. The screenshots below are a selection. GPS readings and button presses are synthetic.

| Scenario | What to look for |
| --- | --- |
| [First launch](../checks/guide.txt) and [restart](../checks/reopen.txt) | Open [the guide](guide.png), visit Setup and back out. Acknowledge the guide, replay it from [How to use](help.png), and confirm a fresh process opens at the start screen. |
| [Adaptive walking](../checks/walking.txt) | Run out, turn and walk home at 1 m/s. The watch [updates the estimate](walking.png), shows [16:40/km](walking-pace.png) and [retains that pace at a stop](walking-stop.png). Discard the outing and verify the saved walk pace is still 12:00/km. |
| [Guided trip](../checks/demo.txt) | At the crossing, compare [07:58 walking with 07:49 running](last-walk.png). After waiting, [run 500 m](run-first.png), [switch to walking](walk.png) and [finish early](done.png). |
| [Manual turn](../checks/live.txt) | Change the deadline by eleven minutes, reject a turn before 25 m, accept a later turn, [lose GPS](lost.png), recover, cancel the end prompt and [arrive](arrived.png). |
| [Detour](../checks/detour.txt) | [Hide estimates](off-route.png), show the [position relative to the trail](detour.png) and [restore estimates](rejoined.png). |
| [Preferences](../checks/options.txt) | Block a start without GPS. Save [12:15 walking](walk-pace.png), cancel the running edit, save a [three-minute buffer](buffer.png) and [mute alerts](haptics.png). |
| [Running limit](../checks/turn.txt) | Request each turn alert once and show the [running cutoff](running-limit.png). |
| [Finish choices](../checks/plans.txt) | Browse [five minutes](five-minutes.png), save [the final kilometre](last-km.png) and compare the [countdown](countdown.png) with the [stop allowance](plan.png). |
| [Hills](../checks/hill.txt) | A downhill outbound segment adds [time for a climb](climb.png) back to the start. |
| [Recording](../checks/fit.txt) | Set a [four-day goal](goal.png), [enable FIT](export.png) and save a [two-lap workout](summary.png). Compare [run and walk splits](history.png) with [weekly progress](week.png). |
| [Restart](../checks/restore.txt) | Start a new process with the saved filesystem. Compare both the trip and weekly screens pixel by pixel. |
| [End early](../checks/manual.txt) | Save from the [end prompt](end.png). The [partial outing](partial.png) adds an active day without on-time credit. |
| [Discard](../checks/discard.txt) | With FIT enabled, discard a trip longer than 25 m. Check the [empty history](empty.png) and absence of FIT files. |
| [Stationary drift](../checks/drift.txt) | A 14 m oscillation at zero speed must show [no movement](stationary.png), block the turn and leave history empty. |
| [Pace source](../checks/pace.txt) | Save [9:15/km](slow.png) and check Set pace, Learning, GPS pace and Last pace on the arrival screen. |
| [GPS gap](../checks/gap.txt) | Lose GPS, inspect the [last fix](gap-map.png), cancel, then [confirm a straight segment](confirm.png) and resume with [estimated times](restored.png). |

The [guidance tests](../Tests/Guidance_test.cpp) simulate seven steady speeds from 1.2 to 5 m/s, follow each Max run turn cue and check the return against the deadline minus the buffer. Six walking speeds from 0.6 to 1.6 m/s exercise the walking estimate. The tests cover duplicate fixes, switching between running and walking, a five-minute cooldown and a single warning when slower walking puts the buffer at risk. Other cases cover stops, stationary drift with zero and missing speed, slow walking with positions alone, invalid gap connections and automatic recovery. These are controlled simulations.

Run `./walk.sh check` and `./walk.sh watch` from the project root. Live scenarios use the local clock, so times and distances can vary. The [simulator checks](../checks/verify.py) inspect frames, memory peaks, haptic requests, persistence and recording defaults. The [FIT checks](../checks/fit_verifier.py) verify the file header, CRC, GPS timestamps, lap totals and agreement with the session, activity metadata and local summary. The [package checks](../checks/package.py) inspect the app identity, activity type, icons, service, GUI and CRC.

The unit suite also passed with AddressSanitizer and UndefinedBehaviorSanitizer. Both Mac launchers were exercised in windowed mode.

No physical watch or external fitness service was used. The simulator records vibration requests but cannot establish their strength. The reported LVGL peak is for the simulator's graphics pool only. Watch RAM, power consumption, GPS behaviour, actual vibration and device sync remain unverified.
