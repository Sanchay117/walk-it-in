# Walk It In verification

The screenshots here are native 240 x 240 LVGL frames captured on Apple Silicon using UNA SDK `1b8994f`. The SDK supplies the GPS samples, clock, button events and haptic device in the simulator. No physical watch was connected.

| Scenario | What to check |
| --- | --- |
| [Guided trip](../checks/demo.txt) | At the crossing, compare [07:58 walking and 07:49 running](last-walk.png). After waiting, [run 500 m](run-first.png), [switch to walking](walk.png) and [finish early](done.png). |
| [Manual return](../checks/live.txt) | Change the deadline by eleven minutes, reject an early turn, accept a turn on the trail, [lose GPS](lost.png), recover, cancel the end prompt and [arrive](arrived.png). |
| [Detour](../checks/detour.txt) | [Hide estimates](off-route.png), show the position relative to the trail and [restore estimates](rejoined.png). |
| [Preferences](../checks/options.txt) | Block a start without a fix. Save 12:15 walking, cancel the running edit, save a three-minute buffer and mute alerts. |
| [Running limit](../checks/turn.txt) | Play the two different turn alerts once each. Check [the running cutoff](running-limit.png). |

[Check results](verification.txt) include the unit tests, simulator exit codes, memory peaks, native launcher checks and package identity. The unit suite was also run with AddressSanitizer and UndefinedBehaviorSanitizer. The simulator records the vibration effect requests. Verify their strength and distinctness on a watch before release.

Run `./walk.sh check` and `./walk.sh watch` from the project root to repeat the functional checks and validate the watch package. The SDK uses the current time in live scenarios, so times and distances can vary.
