#!/usr/bin/env python3
"""Build the double-byte grid of a Windows code page for Velocity's text viewer.

Usage: codepage_grid.py <mapping.txt> <out.bin>

The input is a mapping file in the Unicode.org format, one "0xCODE<TAB>0xUNICODE"
pair per line ('#' starts a comment), as published for the Windows code pages at
https://www.unicode.org/Public/MAPPINGS/VENDORS/MICSFT/WINDOWS/ (CP932.TXT,
CP936.TXT, CP949.TXT, CP950.TXT). Single-byte codes are ignored: the decoder
handles ASCII and the single-byte ranges itself.

The output (read by Velocity/core/text/CodePageDecoder.cpp) is:

    4 bytes   "VCPG"
    4 bytes   lowest lead byte, highest lead byte, lowest trail byte, highest trail byte
    then      one little-endian u16 per (lead, trail) in that rectangle, row by row
              (lead-major); 0 means the pair is not mapped.
"""

import struct
import sys


def read_mapping(path):
    pairs = {}
    with open(path, encoding="utf-8") as mapping:
        for number, line in enumerate(mapping, 1):
            fields = line.split("#", 1)[0].split()
            if len(fields) < 2:
                continue    # comment, blank line or an undefined code
            code, unicode = int(fields[0], 16), int(fields[1], 16)
            if code <= 0xFF:
                continue
            if code > 0xFFFF:
                sys.exit(f"{path}:{number}: 0x{code:X} is not a one- or two-byte code")
            if not 0 < unicode <= 0xFFFF or unicode == 0xFFFD:
                sys.exit(f"{path}:{number}: U+{unicode:04X} cannot be stored in the grid")
            if code in pairs:
                sys.exit(f"{path}:{number}: 0x{code:X} is mapped twice")
            pairs[code] = unicode
    if not pairs:
        sys.exit(f"{path}: no double-byte codes")
    return pairs


def write_grid(pairs, path):
    leads = [code >> 8 for code in pairs]
    trails = [code & 0xFF for code in pairs]
    lead_min, lead_max = min(leads), max(leads)
    trail_min, trail_max = min(trails), max(trails)
    width = trail_max - trail_min + 1

    cells = [0] * ((lead_max - lead_min + 1) * width)
    for code, unicode in pairs.items():
        cells[((code >> 8) - lead_min) * width + (code & 0xFF) - trail_min] = unicode

    with open(path, "wb") as out:
        out.write(b"VCPG")
        out.write(bytes([lead_min, lead_max, trail_min, trail_max]))
        out.write(struct.pack(f"<{len(cells)}H", *cells))
    print(f"{path}: {len(pairs)} pairs, leads 0x{lead_min:X}-0x{lead_max:X}, "
          f"trails 0x{trail_min:X}-0x{trail_max:X}")


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    write_grid(read_mapping(sys.argv[1]), sys.argv[2])


if __name__ == "__main__":
    main()
