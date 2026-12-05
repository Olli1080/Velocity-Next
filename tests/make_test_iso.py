#!/usr/bin/env python3
"""Write small synthetic XDVDFS (GDF) images for testing xbstore-cli.

The content is made up (no game data). Usage: make_test_iso.py <out_dir>
Creates good.iso (passes the FATX check) and bad.iso (violates name length and
characters), plus expected.json with the file lists the CLI must report.
"""
import json
import os
import struct
import sys

SECTOR = 2048
MAGIC = b"MICROSOFT*XBOX*MEDIA"


class Node:
    def __init__(self, name, data=None, children=None):
        self.name = name
        self.data = data          # bytes for files
        self.children = children  # list[Node] for directories
        self.sector = 0
        self.size = 0

    @property
    def is_dir(self):
        return self.children is not None


def entry_len(node):
    n = 14 + len(node.name.encode("latin-1"))
    return (n + 3) & ~3


def build_tree(nodes):
    """Balanced BST in pre-order. Returns (ordered list, left/right index maps)."""
    nodes = sorted(nodes, key=lambda n: n.name.upper())
    order, left, right = [], {}, {}

    def rec(lo, hi):
        if lo >= hi:
            return None
        mid = (lo + hi) // 2
        node = nodes[mid]
        order.append(node)
        left[id(node)] = rec(lo, mid)
        right[id(node)] = rec(mid + 1, hi)
        return node

    rec(0, len(nodes))
    return order, left, right


def dir_table_size(children):
    order, _, _ = build_tree(children)
    total = sum(entry_len(n) for n in order)
    return max(SECTOR, (total + SECTOR - 1) // SECTOR * SECTOR)


def serialize_dir(children):
    order, left, right = build_tree(children)
    offsets, pos = {}, 0
    for n in order:
        offsets[id(n)] = pos
        pos += entry_len(n)
    buf = bytearray(b"\xff" * dir_table_size(children))
    for n in order:
        l, r = left[id(n)], right[id(n)]
        raw = n.name.encode("latin-1")
        head = struct.pack(
            "<HHIIBB",
            offsets[id(l)] // 4 if l else 0,
            offsets[id(r)] // 4 if r else 0,
            n.sector,
            n.size,
            0x10 if n.is_dir else 0x20,
            len(raw),
        )
        o = offsets[id(n)]
        buf[o:o + 14] = head
        buf[o + 14:o + 14 + len(raw)] = raw
        pad = entry_len(n) - 14 - len(raw)
        buf[o + 14 + len(raw):o + 14 + len(raw) + pad] = b"\xff" * pad
    return bytes(buf)


def write_image(path, root_children):
    root = Node("", children=root_children)
    dirs, files = [], []

    def walk(n):
        if n.is_dir:
            dirs.append(n)
            for c in n.children:
                walk(c)
        else:
            files.append(n)

    walk(root)
    sector = 33
    for d in dirs:
        d.size = dir_table_size(d.children)
        d.sector = sector
        sector += d.size // SECTOR
    for f in files:
        f.size = len(f.data)
        f.sector = sector
        sector += max(1, (f.size + SECTOR - 1) // SECTOR)

    image = bytearray(sector * SECTOR)
    vol = bytearray(SECTOR)
    vol[0:20] = MAGIC
    vol[20:28] = struct.pack("<II", root.sector, root.size)
    vol[0x7EC:0x7EC + 20] = MAGIC
    image[32 * SECTOR:33 * SECTOR] = vol
    for d in dirs:
        image[d.sector * SECTOR:d.sector * SECTOR + d.size] = serialize_dir(d.children)
    for f in files:
        image[f.sector * SECTOR:f.sector * SECTOR + f.size] = f.data
    with open(path, "wb") as fh:
        fh.write(image)


def blob(seed, size):
    return bytes((seed * 31 + i * 7) & 0xFF for i in range(size))


def good_tree():
    return [
        Node("default.xex", blob(1, 3000)),
        Node("media", children=[
            Node("intro.bik", blob(2, 9000)),
            Node("music", children=[Node("theme_01.xwm", blob(3, 5000))]),
        ]),
        Node("Content", children=[
            Node("0000000000000000", children=[
                Node("ABCD1234", children=[Node("00000002", children=[Node("install.bin", blob(4, 4100))])]),
            ]),
        ]),
        Node("$SystemUpdate", children=[Node("su20076000_00000000", blob(5, 2100))]),
    ]


def bad_tree():
    long_name = "x" * 43 + ".dat"
    return [
        Node("default.xex", blob(1, 3000)),
        # caf\xe9.txt is Latin-1, not UTF-8: the plan rejects it. a+b.txt is outside the FATX
        # character set: a warning.
        Node("data", children=[Node(long_name, blob(6, 100)), Node("caf\xe9.txt", blob(7, 100)),
                               Node("a+b.txt", blob(8, 100))]),
    ]


def listing(children, prefix=""):
    out = []
    for n in children:
        p = prefix + n.name
        if n.is_dir:
            out += listing(n.children, p + "/")
        else:
            out.append({"path": p, "size": len(n.data)})
    return sorted(out, key=lambda x: x["path"])


def main(out_dir=None):
    if out_dir is None:
        out_dir = sys.argv[1] if len(sys.argv) > 1 else "."
    os.makedirs(out_dir, exist_ok=True)
    good, bad = good_tree(), bad_tree()
    write_image(os.path.join(out_dir, "good.iso"), good)
    write_image(os.path.join(out_dir, "bad.iso"), bad)
    with open(os.path.join(out_dir, "expected.json"), "w") as fh:
        json.dump({"good": listing(good), "bad": listing(bad)}, fh, indent=1)


if __name__ == "__main__":
    main()
