#!/usr/bin/env python3
"""Numbers a version and packs its files. GitHub runs this for every release.

  release.py number BUILD   writes BUILD as the last number of the version
  release.py pack [DIR]     puts the files of a release into DIR (release/)
  release.py tag            prints the tag, like v1.3.12
"""
import hashlib
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
VERSION = ROOT / "src" / "version.h"
BUILD = ROOT / ".pio" / "build" / "ezread"
ROOM = 0x600000      # the size of one app slot in partitions.csv
OTADATA = 0xE000     # says which slot starts; settings end just before it
APP = 0x10000


def version():
    return re.search(r'#define EZREAD_VERSION "(\d+\.\d+\.\d+)"', VERSION.read_text())[1]


def number(build):
    major, minor, _ = version().split(".")
    text = VERSION.read_text()
    VERSION.write_text(text.replace(f'"{version()}"', f'"{major}.{minor}.{int(build)}"'))
    print(version())


def pack(out):
    app = (BUILD / "firmware.bin").read_bytes()
    whole = (BUILD / "firmware.factory.bin").read_bytes()
    if len(app) > ROOM:
        sys.exit(f"The app has {len(app)} bytes and only {ROOM} fit")
    if app[0] != 0xE9 or f"EZREAD/{version()}".encode() not in app:
        sys.exit("The app was not built as version " + version())
    # Slot 1 starts: sequence number 1 with its check value.
    if whole[APP:] != app or whole[OTADATA:OTADATA + 4] != b"\1\0\0\0":
        sys.exit("firmware.factory.bin is not laid out as expected")
    out.mkdir(parents=True, exist_ok=True)
    (out / "EZREAD-app.bin").write_bytes(app)
    (out / "EZREAD-usb.bin").write_bytes(whole[OTADATA:])  # everything after the settings
    (out / "EZREAD-factory.bin").write_bytes(whole)
    info = {"version": version(), "size": len(app), "sha256": hashlib.sha256(app).hexdigest()}
    (out / "version.json").write_text(json.dumps(info) + "\n")
    print(json.dumps(info))


if __name__ == "__main__":
    what = sys.argv[1] if len(sys.argv) > 1 else ""
    if what == "number" and len(sys.argv) == 3:
        number(sys.argv[2])
    elif what == "pack":
        pack(Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / "release")
    elif what == "tag":
        print("v" + version())
    else:
        sys.exit(__doc__)
