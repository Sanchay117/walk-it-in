"""Read the native simulator's output and check the watch frames and cue order."""
import json
from pathlib import Path
import re
import sys

from PIL import Image
from fit_verifier import verify_activity

run = Path(sys.argv[1])
# Cue order is part of the watch experience. In particular, a manual turn
# must not trigger a second turn reminder while the user is heading home.
expected = {
    "demo": [1, 3, 4], "live": [3, 5, 4], "detour": [3, 6, 4],
    "options": [], "turn": [1, 2], "plans": [], "hill": [],
    "fit": [3, 4], "restore": [], "manual": [], "discard": [], "drift": [], "pace": [],
    "gap": [5], "guide": [], "reopen": [], "walking": [3],
}
frames = 0
for name, wanted in expected.items():
    folder = run / name
    text = (folder / "console.log").read_text()
    cues = [int(c) for c in re.findall(r"cue=(\d+)", text)]
    if cues != wanted:
        raise SystemExit(f"{name} expected {wanted}, got {cues}")
    effects = re.findall(r"effect=(\d+),", text)
    if len(effects) != len(wanted) or len(set(effects)) != len(effects):
        raise SystemExit(f"{name} unexpected haptic sequence {effects}")
    peak = re.search(r"LVGL pool: peak (\d+) B", text)
    if not peak or int(peak.group(1)) > 40960:
        raise SystemExit(f"{name} missing or excessive LVGL memory peak")
    script = Path(__file__).with_name(f"{name}.txt").read_text()
    shots = re.findall(r"screenshot (\S+)", script)
    for shot in shots:
        path = folder / f"{shot}.png"
        with Image.open(path) as face:
            if face.size != (240, 240) or not face.getbbox() or len(set(face.tobytes())) < 3:
                raise SystemExit(f"Invalid watch capture {path}")
        frames += 1
    print(f"{name} passed with {len(shots)} capture(s), cues {cues}, peak {peak.group(1)} B")

intro = (run / "guide/intro.png").read_bytes()
if any((run / f"guide/{shot}.png").read_bytes() != intro for shot in ("back", "replay")):
    raise SystemExit("Expected identical first launch, back and replay guide screens")
if not json.loads((run / "guide/fs/preferences.json").read_text())["values"]["guideSeen"]:
    raise SystemExit("Guide completion did not persist")
if (run / "reopen/ready.png").read_bytes() == intro:
    raise SystemExit("The guide reappeared after restart")
if (run / "gap/console.log").read_text().count("Connected gap with user confirmation") != 1:
    raise SystemExit("Expected one confirmed connection after cancellation")
if (run / "gap/gap.png").read_bytes() == (run / "gap/restored.png").read_bytes():
    raise SystemExit("The gap warning did not clear")
if json.loads((run / "pace/fs/preferences.json").read_text())["values"]["run"] != 555:
    raise SystemExit("The 9:15/km running pace did not persist")
if json.loads((run / "walking/fs/preferences.json").read_text())["values"]["walk"] != 720:
    raise SystemExit("The learned walking pace replaced the saved target")
for folder, labels, box in [
    ("pace", ("assumed", "learning", "measured", "paused"), (126,102,222,121)),
    ("walking", ("running", "learning", "adapted", "paused"), (19,102,115,121)),
]:
    pace_labels = set()
    for name in labels:
        with Image.open(run / f"{folder}/{name}.png") as face:
            pace_labels.add(face.crop(box).tobytes())
    if len(pace_labels) != 4:
        raise SystemExit(f"{folder} expected distinct set, learning, GPS and last pace labels")
if json.loads((run / "plans/fs/preferences.json").read_text())["values"]["finish"] != 2:
    raise SystemExit("The selected cooldown did not persist")
values = json.loads((run / "options/fs/preferences.json").read_text())["values"]
if values != {"walk": 735, "run": 360, "reserve": 3, "buzz": False, "finish": 0, "goal": 3, "fit": False, "guideSeen": True}:
    raise SystemExit(f"Expected edits to persist and cancelled edits to revert, got {values}")
if (run / "demo/run-first.png").read_bytes() == (run / "demo/walk.png").read_bytes():
    raise SystemExit("No transition to walking")
print(f"Verified {frames} native LVGL screens and saved settings.")

for name in ("live", "detour", "manual"):
    if "outing saved=1" not in (run / name / "console.log").read_text():
        raise SystemExit(f"{name} did not save the real trip")
for name in ("demo", "options", "discard", "drift", "walking"):
    if list((run / name / "fs").glob("history-*.bin")):
        raise SystemExit(f"{name} must not affect personal history")
for name in expected.keys() - {"fit"}:
    if list((run / name / "fs").rglob("*.fit")):
        raise SystemExit(f"{name} left an unexpected GPS file")
for name in ("fit", "discard"):
    if not json.loads((run / name / "fs/preferences.json").read_text())["values"]["fit"]:
        raise SystemExit(f"{name} did not enable recording")
if json.loads((run / "fit/fs/preferences.json").read_text())["values"]["goal"] != 4:
    raise SystemExit("Weekly goal did not persist")
if (run / "drift/empty.png").read_bytes() != (run / "discard/empty.png").read_bytes():
    raise SystemExit("A stationary trip must lead back to an empty history")
verify_activity(run / "fit")
for before, after in [("splits", "restored"), ("week", "week")]:
    with Image.open(run / f"fit/{before}.png") as original, Image.open(run / f"restore/{after}.png") as restored:
        if original.tobytes() != restored.tobytes():
            raise SystemExit(f"{before} changed after a full simulator restart")
print("History and weekly goal restored after restart. No demo or discarded trips saved.")
