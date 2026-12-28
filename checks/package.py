"""Check the exact local watch image against the manifest and SDK build outputs."""
import json
from pathlib import Path
import struct
import zlib

root = Path(__file__).resolve().parents[1]
manifest = json.loads((root / "app-manifest.json").read_text())
image = root / "Output" / manifest["binary"]
if not (root / manifest["icon"]).is_file():
    raise SystemExit("Missing launcher icon")
if image.name != f"WalkItIn_{manifest['appVersion']}.uapp":
    raise SystemExit("Manifest binary and appVersion disagree")
data = image.read_bytes()
if data != (root / "build" / image.name).read_bytes():
    raise SystemExit("Watch package does not match this build")
if zlib.crc32(data[:-4]) != int.from_bytes(data[-4:], "little"):
    raise SystemExit("Watch package CRC mismatch")

# UNA app_merging.py prefixes the service and GUI with a fixed header and
# two ABGR2222 launcher icons. Only the numeric version is packed here.
header = struct.Struct("<QIIII16sII")
ident, ver, _, service_bytes, flags, name, normal, small = header.unpack_from(data)
if f"{ident:016X}" != manifest["id"] or name.rstrip(b"\x00").decode() != manifest["name"]:
    raise SystemExit("Watch image name or app ID differs from the manifest")
if f"{ver >> 16}.{(ver >> 8) & 255}.{ver & 255}" != manifest["appVersion"].split("-")[0]:
    raise SystemExit("Unexpected version in the firmware header")
if manifest["type"] != ["activity"] or flags != 0:
    raise SystemExit("Expected a UNA activity")
if (normal, small) != (3600, 900):
    raise SystemExit("Bad launcher icon sizes")
offset = header.size + normal + small
if service_bytes == 0 or offset + service_bytes >= len(data)-4:
    raise SystemExit("Missing service or GUI")
print(f"Verified {image.name} ({len(data)} bytes), ID {ident:016X}, icons, service, GUI and CRC.")
