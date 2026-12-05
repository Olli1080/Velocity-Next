#!/usr/bin/env python3
"""End-to-end check of xbstore-cli on synthetic images (no game data needed).

Usage: verify_cli.py <path-to-xbstore-cli> <work_dir>
Generates good.iso/bad.iso, runs list/plan/extract and compares the results with the
content the generator wrote. Exit code 0 only if every check passes.
"""
import json
import os
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_test_iso as gen  # noqa: E402
import make_test_pkg as pkg  # noqa: E402

failures = 0


def check(cond, msg):
    global failures
    if not cond:
        failures += 1
        print("FAIL:", msg)


def run(cli, *args):
    p = subprocess.run([cli, *args], capture_output=True)
    return p.returncode, p.stdout.decode("utf-8", "replace"), p.stderr.decode("utf-8", "replace")


def tree_files(root):
    out = {}
    for base, _, names in os.walk(root):
        for n in names:
            full = os.path.join(base, n)
            out[os.path.relpath(full, root).replace(os.sep, "/")] = open(full, "rb").read()
    return out


def check_header(cli, work):
    """`header --json` on synthetic packages; skipped when the CLI was built without Botan (exit code 3)."""
    pkg_dir = os.path.join(work, "pkgs")
    pkg.main(pkg_dir)
    names = ["dlc.pkg", "update.pkg", "game.pkg", "badhash.pkg", "truncated.pkg", "bound.pkg", "notpkg.txt"]
    rc, out, err = run(cli, "header", "--json", *[os.path.join(pkg_dir, n) for n in names])
    if rc == 3:
        print("skipped: header checks (xbstore-cli built without Botan)")
        return
    check(rc == 0, f"header exits 0 ({rc}: {err.strip()})")
    got = {os.path.basename(p["path"]): p for p in json.loads(out)["packages"]}
    expected = json.load(open(os.path.join(pkg_dir, "expected.json")))
    for name, want in expected.items():
        p = got.get(name, {})
        check("error" not in p, f"{name}: readable ({p.get('error')})")
        for key, value in want.items():
            if key == "licenses":
                check(len(p.get("licenses", [])) == value, f"{name}: {value} license entries")
            elif key == "license_type_name":
                check(p.get("licenses", [{}])[0].get("type_name") == value, f"{name}: license type {value}")
            else:
                check(p.get(key) == value, f"{name}: {key} is {p.get(key)!r}, expected {value!r}")
    check(got["dlc.pkg"]["magic"] == "LIVE" and got["dlc.pkg"]["file_system"] == "stfs", "dlc.pkg: LIVE, stfs")
    check(got["dlc.pkg"]["title_name"] == "Test Game" and got["dlc.pkg"]["publisher_name"] == "Test Publisher",
          "dlc.pkg: names decoded")
    check(got["dlc.pkg"]["media_id"] == "11223344", "dlc.pkg: media id")
    check("error" in got["notpkg.txt"], "notpkg.txt: reported as unreadable")


def main():
    cli, work = sys.argv[1], sys.argv[2]
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    gen.main(work)
    good_iso, bad_iso = os.path.join(work, "good.iso"), os.path.join(work, "bad.iso")

    # list: top-level entries with default targets
    rc, out, _ = run(cli, "list", "--json", good_iso)
    check(rc == 0, "list exits 0")
    top = {e["name"]: e for e in json.loads(out)["top_level"]}
    check(top["Content"]["default_target"] == "content", "Content -> content")
    check(top["$SystemUpdate"]["default_target"] == "skip", "$SystemUpdate -> skip")
    check(top["media"]["files"] == 2, "media has 2 files")

    # plan on a clean image
    rc, out, _ = run(cli, "plan", "--json", good_iso)
    plan = json.loads(out)
    check(rc == 0 and plan["fatx_ok"] and plan["files"] == 4, "good.iso plan ok with 4 files")
    check(plan["content_bytes"] == 4100, "content bytes counted")

    # plan on a violating image: exit 2, valid JSON even with a Latin-1 name
    rc, out, _ = run(cli, "plan", "--json", bad_iso)
    plan = json.loads(out)
    check(rc == 2 and not plan["fatx_ok"], "bad.iso plan fails with exit 2")
    check(any(v["severity"] == "error" for v in plan["violations"]), "bad.iso has an error")
    check(any(v["severity"] == "warning" for v in plan["violations"]), "bad.iso has a warning")
    check(plan["rejected"] == ["data/caf\xe9.txt"], "bad.iso: the Latin-1 name is rejected")

    # extract refuses the bad image, accepts it with the override
    rc, _, _ = run(cli, "extract", "--out", os.path.join(work, "out-bad"), bad_iso)
    check(rc == 2 and not os.path.exists(os.path.join(work, "out-bad")), "extract refuses bad.iso")
    rc, _, _ = run(cli, "extract", "--ignore-fatx-errors", "--out", os.path.join(work, "out-bad2"), bad_iso)
    check(rc == 0, "extract with --ignore-fatx-errors works")
    check(sorted(tree_files(os.path.join(work, "out-bad2"))) ==
          sorted(["Games/default.xex", "Games/data/a+b.txt", "Games/data/" + "x" * 43 + ".dat"]),
          "extract skips the rejected name and writes the rest")

    # extract the clean image and compare every byte with what the generator wrote
    out_dir = os.path.join(work, "out-good")
    rc, _, _ = run(cli, "extract", "--out", out_dir, good_iso)
    check(rc == 0, "extract good.iso exits 0")
    got = tree_files(out_dir)
    expected = {
        "Games/default.xex": gen.blob(1, 3000),
        "Games/media/intro.bik": gen.blob(2, 9000),
        "Games/media/music/theme_01.xwm": gen.blob(3, 5000),
        "Content/0000000000000000/ABCD1234/00000002/install.bin": gen.blob(4, 4100),
    }
    check(got == expected, "extracted tree equals generated content (names and bytes)")
    check(not any("SystemUpdate" in k for k in got), "$SystemUpdate skipped")

    # --set overrides the default target
    out2 = os.path.join(work, "out-set")
    rc, _, _ = run(cli, "extract", "--set", "$SystemUpdate=games", "--out", out2, good_iso)
    check(rc == 0 and any("SystemUpdate" in k for k in tree_files(out2)), "--set puts $SystemUpdate under Games")

    check_header(cli, work)

    print("all checks passed" if failures == 0 else f"{failures} check(s) failed")
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
