"""Validate the FIT subset emitted by UNA's ActivityWriter for the synthetic run."""
import json
import re


def messages(data):
    # The UNA writer uses little-endian messages and optional developer fields.
    end = len(data)-2
    pos = data[0]
    defs = {}
    while pos < end:
        header = data[pos]
        pos += 1
        if header & 0x80:
            raise ValueError("Unexpected compressed timestamp")
        local = header & 0x0f
        if header & 0x40:
            if data[pos+1] != 0:
                raise ValueError("Unexpected big-endian message")
            kind = int.from_bytes(data[pos+2:pos+4], "little")
            count = data[pos+4]
            pos += 5
            fields = [(data[i], data[i+1]) for i in range(pos, pos+3*count, 3)]
            pos += count*3
            if header & 0x20:
                count = data[pos]
                pos += 1
                fields += [(None, data[i+1]) for i in range(pos, pos+3*count, 3)]
                pos += count*3
            defs[local] = kind, fields
        else:
            kind, fields = defs[local]
            values = {}
            for key, size in fields:
                if key is not None:
                    values[key] = int.from_bytes(data[pos:pos+size], "little")
                pos += size
            yield kind, values
    if pos != end:
        raise ValueError("Broken FIT message boundaries")


def verify_activity(folder):
    files = list((folder / "fs").rglob("*.fit"))
    if len(files) != 1:
        raise SystemExit(f"Expected one saved FIT activity, got {files}")
    path = files[0]
    data = path.read_bytes()
    if data[8:12] != b".FIT" or len(data) != data[0]+int.from_bytes(data[4:8], "little")+2:
        raise SystemExit("Bad FIT header or data length")
    crc = 0
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = (crc >> 1) ^ (0xA001 if crc & 1 else 0)
    if crc:
        raise SystemExit("Bad FIT CRC")

    rows = {}
    for kind, fields in messages(data):
        rows.setdefault(kind, []).append(fields)
    if any(len(rows.get(kind, [])) != 1 for kind in (0, 18, 34)):
        raise SystemExit("Incomplete FIT activity")
    laps = rows[19]
    records = rows[20]
    session = rows[18][0]
    if len(laps) != 2 or session[26] != 2 or min(lap[9] for lap in laps) < 3000:
        raise SystemExit("Expected an outbound lap and a return lap")
    if any(sum(lap[key] for lap in laps) != session[key] for key in (7, 8, 9)):
        raise SystemExit("FIT lap totals disagree with the session")
    times = [row[253] for row in records]
    if len(times) < 30 or times != sorted(set(times)) or len({(r[0], r[1]) for r in records}) < 20:
        raise SystemExit("Missing or duplicated position samples")
    summary = json.loads(path.with_suffix(".json").read_text())
    log = (folder / "console.log").read_text()
    match = re.search(r"outing saved=1 elapsed=(\d+) run=(\d+) walk=(\d+)", log)
    if not match:
        raise SystemExit("Missing local workout")
    elapsed, run, walk = map(int, match.groups())
    if not (35 <= elapsed <= 50 and 75 <= run+walk <= 110 and run > 15 and walk > 15):
        raise SystemExit("Unexpected simulated running and walking splits")
    if (session[7] != elapsed*1000 or session[8] != session[7] or session[9] != (run+walk)*100
            or summary["activity_type"] != "running" or summary["duration"] != elapsed
            or summary["distance"] != run+walk or summary["elevation"] < 2):
        raise SystemExit("FIT, activity metadata and local workout disagree")
    print(f"FIT passed with valid CRC, {len(records)} points, two laps, {elapsed}s, {run}m run, {walk}m walk.")
