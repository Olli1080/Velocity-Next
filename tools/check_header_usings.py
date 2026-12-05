#!/usr/bin/env python3
"""Fail if a header pulls a foreign namespace's names into its includers.

Usage: check_header_usings.py <repository root>

Headers may not contain `using namespace X;` or `using X::name;` unless X is
one of this project's own namespaces (or classes, for the class-scope
`using Base::member;`). A namespace is the project's own when a source file
under SOURCE_DIRS opens it, e.g. `namespace ProfileEditing {` or
`namespace XboxInternals::Iso {`; aliases (`namespace fs = ...`) and
forward declarations in headers (`namespace Botan { class BlockCipher; }`)
do not count. Alias declarations (`using Bytes = std::vector<u8>;`) and
inherited constructors (`using std::runtime_error::runtime_error;`, which
names no member for the includers) are fine.
Source files (.cpp) are not checked: a using there stays in that file.
"""

import pathlib
import re
import sys

SOURCE_DIRS = ["Velocity", "XboxInternals", "DeviceHelper", "xbstore-cli", "tests"]
HEADER_EXT = {".h", ".hh", ".hpp", ".hxx", ".inl"}
SOURCE_EXT = {".c", ".cc", ".cpp", ".cxx"}

COMMENT_OR_LITERAL = re.compile(
    r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)
NAMESPACE_DEF = re.compile(r"\bnamespace\s+((?:\w+\s*::\s*)*\w+)\s*\{")
TYPE_DEF = re.compile(r"\b(?:class|struct|union|enum(?:\s+class|\s+struct)?)\s+(?:[A-Z][A-Z0-9_]*\s+)?(\w+)")
USING = re.compile(r"\busing\s+(namespace\s+)?(::\s*)?((?:\w+\s*::\s*)*\w+)\s*;")


def strip(text):
    # Keep the line breaks so line numbers stay right.
    return COMMENT_OR_LITERAL.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), text)


def project_files(root):
    for directory in SOURCE_DIRS:
        for path in sorted((root / directory).rglob("*")):
            if path.suffix in HEADER_EXT | SOURCE_EXT and path.is_file():
                yield path


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    root = pathlib.Path(sys.argv[1])
    files = {path: strip(path.read_text(encoding="utf-8", errors="replace"))
             for path in project_files(root)}

    namespaces, types = set(), set()
    for path, text in files.items():
        if path.suffix in SOURCE_EXT:
            for match in NAMESPACE_DEF.finditer(text):
                namespaces.update(part.strip() for part in match.group(1).split("::"))
        types.update(match.group(1) for match in TYPE_DEF.finditer(text))

    problems = []
    for path, text in files.items():
        if path.suffix not in HEADER_EXT:
            continue
        for match in USING.finditer(text):
            is_directive = bool(match.group(1))
            parts = [part.strip() for part in match.group(3).split("::")]
            if not is_directive and len(parts) == 1:
                continue    # not a qualified name
            if not is_directive and parts[-1] == parts[-2]:
                continue    # inherited constructors: using Base::Base;
            first = parts[0]
            if first in namespaces or (not is_directive and first in types and first not in ("std",)):
                continue
            line = text.count("\n", 0, match.start()) + 1
            statement = " ".join(match.group(0).split())
            problems.append(f"{path.relative_to(root).as_posix()}:{line}: {statement}")

    for problem in problems:
        print(problem)
    if problems:
        print(f"\n{len(problems)} using in headers that bring in foreign names; "
              "qualify the names instead (std::string), or move the using into the .cpp.")
        return 1
    print(f"OK: {sum(1 for p in files if p.suffix in HEADER_EXT)} headers, "
          f"{len(namespaces)} own namespaces")
    return 0


if __name__ == "__main__":
    sys.exit(main())
