#!/usr/bin/env python3
"""Fail if code throws or catches something that is not a std::exception.

Usage: check_exception_types.py <repository root>

Every `throw <expression>;` must construct an exception type: a standard one
(std::runtime_error, std::invalid_argument, ...), XboxInternals::Error, or a
class of this project that derives from one of them. `throw;` (rethrow) is
fine; throwing a variable (`throw error;`) is not, since its type is not
visible here: rethrow with `throw;` or construct a new exception.

Every `catch` must name such a type (by const reference) or be `catch (...)`.
Catching a std::exception by value slices it: what() of the copy can lose
the message.
"""

import pathlib
import re
import sys

SOURCE_DIRS = ["Velocity", "XboxInternals", "DeviceHelper", "xbstore-cli", "tests"]
EXTENSIONS = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl"}

STANDARD = {
    "exception", "runtime_error", "logic_error", "invalid_argument", "domain_error",
    "length_error", "out_of_range", "range_error", "overflow_error", "underflow_error",
    "system_error", "bad_alloc", "bad_cast", "bad_function_call", "bad_optional_access",
    "bad_variant_access", "bad_array_new_length", "ios_base::failure",
    "filesystem::filesystem_error", "format_error", "regex_error", "future_error",
}
# Exception types of the libraries the project uses (all derive from std::exception).
THIRD_PARTY = {"CLI::ParseError", "CLI::Error", "Botan::Exception"}

COMMENT_OR_LITERAL = re.compile(
    r'//[^\n]*|/\*.*?\*/|R"(?P<d>[^(]*)\(.*?\)(?P=d)"|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)
DERIVED = re.compile(r"\b(?:class|struct)\s+(?:[A-Z][A-Z0-9_]*\s+)?(\w+)\s*(?:final\s*)?:\s*(?:public\s+)?([\w:]+)")
THROW = re.compile(r"\bthrow\b\s*([^;]*);")
CATCH = re.compile(r"\bcatch\s*\(([^)]*)\)")


def strip(text):
    return COMMENT_OR_LITERAL.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), text)


def normalise(name):
    name = name.strip()
    if name.startswith("::"):
        name = name[2:]
    for prefix in ("std::", "fs::"):
        if name.startswith(prefix):
            rest = name[len(prefix):]
            return "std::" + ("filesystem::" + rest if prefix == "fs::" else rest)
    return name


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    root = pathlib.Path(sys.argv[1])
    files = {}
    for directory in SOURCE_DIRS:
        for path in sorted((root / directory).rglob("*")):
            if path.suffix in EXTENSIONS and path.is_file():
                files[path] = strip(path.read_text(encoding="utf-8", errors="replace"))

    allowed = {"std::" + name for name in STANDARD} | THIRD_PARTY | {"XboxInternals::Error"}
    bases = {}
    for text in files.values():
        for match in DERIVED.finditer(text):
            bases.setdefault(match.group(1), set()).add(normalise(match.group(2)))
    project = set()
    changed = True
    while changed:
        changed = False
        for name, parents in bases.items():
            if name in project:
                continue
            for parent in parents:
                if parent in allowed or parent in project or parent == "Error" or parent.split("::")[-1] in project:
                    project.add(name)
                    changed = True
                    break

    def is_exception_type(name):
        name = normalise(name)
        return name in allowed or name in project or name.split("::")[-1] in project

    problems = []
    for path, text in files.items():
        rel = path.relative_to(root).as_posix()

        def report(index, message):
            problems.append(f"{rel}:{text.count(chr(10), 0, index) + 1}: {message}")

        for match in THROW.finditer(text):
            expression = " ".join(match.group(1).split())
            if not expression or expression.startswith(")"):
                continue        # rethrow, or a throw() specification
            head = re.match(r"(?:::)?[\w:]+", expression)
            rest = expression[head.end():].lstrip() if head else ""
            if not head or not rest[:1] in ("(", "{") or not is_exception_type(head.group(0)):
                report(match.start(), f"throw {expression[:70]}")

        for match in CATCH.finditer(text):
            declaration = " ".join(match.group(1).split())
            if declaration == "...":
                continue
            by_reference = "&" in declaration
            type_text = re.sub(r"\bconst\b|\bvolatile\b|&|\*", " ", declaration).split()
            if len(type_text) > 1 and not type_text[-1].endswith(">"):
                type_text = type_text[:-1]          # the variable name
            type_name = " ".join(type_text)
            if not is_exception_type(type_name):
                report(match.start(), f"catch ({declaration})")
            elif not by_reference or not declaration.startswith("const "):
                report(match.start(), f"catch ({declaration}): catch by const reference")

    for problem in problems:
        print(problem)
    if problems:
        print(f"\n{len(problems)} throw/catch of types that are not std::exception, or catches "
              "by value; throw XboxInternals::Error (or a std exception) and catch const references.")
        return 1
    print(f"OK: {len(files)} files, {len(project)} project exception types")
    return 0


if __name__ == "__main__":
    sys.exit(main())
