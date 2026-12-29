"""Check the configured watch build and optionally assemble the UNA upload."""
import argparse
import io
import json
from pathlib import Path
import re
import struct
import subprocess
import zipfile
import zlib

from PIL import Image

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--store", action="store_true", help="package a clean release tag")
args = parser.parse_args()
root = Path(__file__).resolve().parents[1]
manifest_file = root / "app-manifest.json"
manifest = json.loads(manifest_file.read_bytes())
version = (root / "build/watch-version.txt").read_text().strip()
image = root / "Output" / f"WalkItIn_{version}.uapp"
icon = root / "Resources/icon_60x60.png"
if manifest["icon"] != "icon.png" or manifest["customMeasures"]:
    raise SystemExit("Unexpected store icon layout")
with Image.open(icon) as png:
    if png.format != "PNG" or png.size != (60, 60):
        raise SystemExit("Bad launcher icon")
    png.verify()
if manifest["binary"] != f"WalkItIn_{manifest['appVersion']}.uapp":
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
if f"{ver >> 16}.{(ver >> 8) & 255}.{ver & 255}" != version.split("-")[0]:
    raise SystemExit("Unexpected version in the firmware header")
if manifest["type"] != ["activity"] or flags != 0:
    raise SystemExit("Expected a UNA activity")
if (normal, small) != (3600, 900):
    raise SystemExit("Bad launcher icon sizes")
offset = header.size + normal + small
if service_bytes == 0 or offset + service_bytes >= len(data)-4:
    raise SystemExit("Missing service or GUI")
print(f"Verified {image.name} ({len(data)} bytes), ID {ident:016X}, icons, service, GUI and CRC.")

if args.store:
    if not re.fullmatch(r"\d+\.\d+\.\d+", version) or image.name != manifest["binary"]:
        raise SystemExit("Build a plain release version matching the manifest")
    tag = f"apps-v{version}"

    def git(*command):
        return subprocess.check_output(["git", *command], cwd=root, text=True).strip()

    if git("status", "--porcelain") or tag not in git("tag", "--points-at", "HEAD").splitlines():
        raise SystemExit(f"Store packaging requires a clean checkout of {tag}")

    # Stage only the three upload files. Screenshots belong on the Details tab.
    files = {image.name: data, manifest_file.name: manifest_file.read_bytes(),
             manifest["icon"]: icon.read_bytes()}
    staging = io.BytesIO()
    with zipfile.ZipFile(staging, "w", zipfile.ZIP_DEFLATED) as archive:
        for name, content in files.items():
            archive.writestr(name, content)
    with zipfile.ZipFile(staging) as archive:
        if sorted(archive.namelist()) != sorted(files) or any(
                archive.read(name) != content for name, content in files.items()):
            raise SystemExit("Store ZIP verification failed")
    destination = image.parent / "Store" / image.with_suffix(".zip").name
    destination.parent.mkdir(exist_ok=True)
    with destination.open("xb") as output:
        output.write(staging.getvalue())
    print(f"UNA Store upload ready at {destination}")
