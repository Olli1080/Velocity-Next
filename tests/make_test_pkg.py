#!/usr/bin/env python3
"""Write small synthetic XContent packages (STFS header only, no real content) for testing `xbstore-cli header`.

The layout follows what XboxInternals' XContentHeader reads; the bodies are filler. Nothing here is signed
or comes from a real console. Usage: make_test_pkg.py <out_dir>

Creates dlc.pkg, update.pkg, game.pkg, badhash.pkg, truncated.pkg, bound.pkg, notpkg.txt and expected.json.
"""
import hashlib
import json
import os
import struct
import sys

MARKETPLACE = 0x2
INSTALLER = 0xB0000
GAME_ON_DEMAND = 0x7000
TITLE_UPDATE = 0x54555044
HEADER_SIZE = 0xAD0E          # what real packages report; rounded up to 4 KB this is 0xB000
HEADER_ROUNDED = 0xB000


def wide(text):
    return text.encode("utf-16-be")


def version_word(major, minor, build, revision):
    return (major << 28) | (minor << 24) | (build << 8) | revision


def make_package(*, content_type=MARKETPLACE, title_id=0xABCD1234, media_id=0x11223344, version=1, base_version=0,
                 display_name="Test Add-on", description="Synthetic test package", publisher="Test Publisher",
                 title_name="Test Game", installer=None, licenses=(), bad_hash=False, cut_to=None, body=0x2000):
    buf = bytearray(HEADER_ROUNDED + body)
    buf[0:4] = b"LIVE"
    buf[4:0x104] = bytes((i * 7 + 3) & 0xFF for i in range(0x100))     # stand-in for the signature
    for i, (ltype, data, bits, flags) in enumerate(licenses):
        struct.pack_into(">QII", buf, 0x22C + 16 * i, (ltype << 48) | data, bits, flags)
    struct.pack_into(">I", buf, 0x340, HEADER_SIZE)
    struct.pack_into(">I", buf, 0x344, content_type)
    struct.pack_into(">I", buf, 0x348, 2)                               # metadata version
    struct.pack_into(">Q", buf, 0x34C, body)
    struct.pack_into(">IIII", buf, 0x354, media_id, version, base_version, title_id)
    buf[0x364:0x368] = bytes([0, 0, 1, 1])                              # platform, executable type, disc 1 of 1
    # STFS volume descriptor at 0x379: size 0x24, reserved, block separation, then the table fields
    buf[0x379] = 0x24
    struct.pack_into("<H", buf, 0x37C, 1)
    struct.pack_into(">II", buf, 0x395, 4, 0)
    struct.pack_into(">I", buf, 0x39D, 1)                               # data file count
    struct.pack_into(">Q", buf, 0x3A1, body)
    struct.pack_into(">I", buf, 0x3A9, 0)                               # file system: STFS
    for offset, text in ((0x411, display_name), (0xD11, description), (0x1611, publisher), (0x1691, title_name)):
        raw = wide(text)
        buf[offset:offset + len(raw)] = raw
    if installer is not None:
        base, current = installer
        struct.pack_into(">III", buf, 0x971A, TITLE_UPDATE, version_word(*base), version_word(*current))
    digest = hashlib.sha1(bytes(buf[0x344:HEADER_ROUNDED])).digest()
    buf[0x32C:0x340] = digest
    if bad_hash:
        buf[0x1000] ^= 0xFF                                             # change the covered range after hashing
    if cut_to is not None:
        buf = buf[:cut_to]
    return bytes(buf)


def main(out_dir=None):
    if out_dir is None:
        out_dir = sys.argv[1] if len(sys.argv) > 1 else "."
    os.makedirs(out_dir, exist_ok=True)
    files = {
        "dlc.pkg": make_package(display_name="Map Pack 1"),
        "update.pkg": make_package(content_type=INSTALLER, display_name="Title Update 7", version=7, base_version=0,
                                   installer=((1, 0, 1234, 0), (2, 0, 1234, 7))),
        "game.pkg": make_package(content_type=GAME_ON_DEMAND, display_name="A Game"),
        "badhash.pkg": make_package(bad_hash=True, display_name="Edited Pack"),
        "truncated.pkg": make_package(display_name="Cut Pack", cut_to=0xA000),
        "bound.pkg": make_package(display_name="Bound Pack", licenses=[(0x0009, 0xE0001234ABCD, 1, 0)]),
        "notpkg.txt": b"readme: this is not a package\n",
    }
    for name, data in files.items():
        with open(os.path.join(out_dir, name), "wb") as fh:
            fh.write(data)
    expected = {
        "dlc.pkg": {"content_type": MARKETPLACE, "title_id": "ABCD1234", "display_name": "Map Pack 1",
                    "header_hash_ok": True, "header_complete": True, "installer_type": "none", "licenses": 0},
        "update.pkg": {"content_type": INSTALLER, "title_id": "ABCD1234", "display_name": "Title Update 7",
                       "header_hash_ok": True, "installer_type": "title_update",
                       "installer_base_version": "1.0.1234.0", "installer_version": "2.0.1234.7"},
        "game.pkg": {"content_type": GAME_ON_DEMAND, "title_id": "ABCD1234", "display_name": "A Game"},
        "badhash.pkg": {"header_hash_ok": False, "header_complete": True},
        "truncated.pkg": {"header_complete": False},
        "bound.pkg": {"licenses": 1, "license_type_name": "console_profile"},
    }
    with open(os.path.join(out_dir, "expected.json"), "w") as fh:
        json.dump(expected, fh, indent=1)


if __name__ == "__main__":
    main()
