#!/usr/bin/env python3
"""Checks names against docs/CODING_STANDARD.md.

    cmake --preset portable -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
    python3 tools/style/check_names.py build/portable

Needs Clang's Python package: python3-clang on Ubuntu, or  pip install libclang  anywhere. It reads the code as the
compiler does, so it only sees what is compiled on this system. modules/skse needs Windows and is not checked.
"""
import collections
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys

import clang.cindex as clang

ROOT = pathlib.Path(__file__).resolve().parents[2]
IN_SIGHT = 5  # lines. A name of one or two letters may not be used further away than this

# Short, and still words that everybody who works on this knows.
SHORT_WORDS = set(
    """a an as at be by do go he if in io is it me my no of ok on or so to up us we
    id ui ik 3d x y z w""".split()
)
# What people write instead of the word, and the word.
ABBREVIATIONS = {
    "addr": "address", "ang": "angle", "arg": "argument", "args": "arguments", "btn": "button", "buf": "buffer",
    "cal": "calendar", "calc": "calculate", "cam": "camera", "cfg": "config", "cmd": "command", "cnt": "count",
    "col": "color or column", "cur": "current", "desc": "description", "dir": "folder or direction",
    "dist": "distance", "doc": "document", "dst": "target", "elem": "element", "err": "error", "ev": "event",
    "eval": "evaluate", "ext": "extension", "fmt": "format", "func": "function", "fwd": "forward", "hi": "high",
    "idx": "index", "img": "image", "init": "begin", "interp": "interpolation", "len": "length", "lo": "low",
    "loc": "location", "mid": "middle", "msg": "message", "num": "number", "obj": "object", "op": "operation",
    "opt": "option", "opts": "options", "org": "origin", "param": "parameter", "params": "parameters",
    "pic": "picture", "piv": "pivot", "pj": "projector", "pos": "position", "pref": "preference",
    "prefs": "preferences", "prev": "previous", "proj": "project", "ptr": "pointer", "quat": "quaternion",
    "rec": "record", "ret": "result", "rot": "rotation", "scl": "scale", "sel": "selection", "seq": "sequence",
    "sk": "skeleton", "skel": "skeleton", "src": "source", "str": "text", "temp": "a word for what it holds",
    "tex": "texture", "tmp": "a word for what it holds", "tok": "token", "tol": "tolerance", "util": "a word for what it does",
    "val": "value", "vec": "vector", "win": "window",
}
# Names that have to match something outside: the function they come from, a file format, or a library.
FIXED = {"kPi", "importObj", "Vec3", "Quat", "readQuat", "writeQuat48", "quatOf", "dragVec3", "argc", "argv"}

KIND = clang.CursorKind
LOCALS = {KIND.VAR_DECL, KIND.PARM_DECL}
OTHERS = {
    KIND.FIELD_DECL, KIND.FUNCTION_DECL, KIND.CXX_METHOD, KIND.STRUCT_DECL, KIND.CLASS_DECL, KIND.ENUM_DECL,
    KIND.TYPE_ALIAS_DECL,
}


def words_of(name):
    return [word.lower() for word in re.findall(r"[A-Z]+(?![a-z])|[A-Z]?[a-z]+|\d+", name)]


def own_file(location):
    if not location.file:
        return None
    path = pathlib.Path(os.path.realpath(location.file.name))
    try:
        relative = path.relative_to(ROOT / "modules")
    except ValueError:
        return None
    # The add-on interface is C, and mirrors of other mods' interfaces keep the names of those mods.
    if relative.name.endswith("_api.h") or relative.name == "blenderborn_addon.h":
        return None
    return "modules/" + relative.as_posix()


def arguments_of(entry):
    given = entry["command"].split() if "command" in entry else entry["arguments"]
    kept = []
    take_next = False
    for argument in given[1:]:
        if take_next or argument.startswith(("-I", "-D", "-std=")):
            kept.append(argument)
            take_next = False
        elif argument in ("-isystem", "-I", "-D"):
            kept.append(argument)
            take_next = True
    return ["-xc++"] + kept


def compiler_headers():
    """The pip package comes without the headers that belong to the compiler, so borrow those of an installed one."""
    compiler = shutil.which("clang++") or shutil.which("clang")
    if not compiler:
        return []
    folder = subprocess.run([compiler, "-print-resource-dir"], capture_output=True, text=True, check=True).stdout.strip()
    return ["-resource-dir", folder]


class Checker:
    def __init__(self):
        self.declared = {}
        self.last_use = collections.defaultdict(int)
        self.pairs = collections.defaultdict(set)
        self.text = {}

    def read(self, file, arguments):
        unit = clang.Index.create().parse(file, ["-std=c++20"] + arguments)
        broken = [str(message) for message in unit.diagnostics if message.severity >= clang.Diagnostic.Error]
        if broken:
            sys.exit(f"{file} does not compile here:\n" + "\n".join(broken[:5]))
        for child in unit.cursor.get_children():
            if own_file(child.location):
                self.walk(child, None)

    def walk(self, cursor, function):
        file = own_file(cursor.location)
        if cursor.kind in LOCALS | OTHERS and cursor.spelling and file:
            place = (file, cursor.location.line, cursor.location.column)
            self.declared[place] = (cursor.spelling, cursor.kind, cursor.type.spelling)
            self.last_use[place] = max(self.last_use[place], cursor.location.line)
            if cursor.kind == KIND.PARM_DECL:
                self.pairs[function].add(cursor.spelling)
                self.declared[place] += (function,)
        if cursor.kind == KIND.DECL_REF_EXPR and cursor.referenced is not None and file:
            target = cursor.referenced.location
            if own_file(target) == file:
                place = (file, target.line, target.column)
                self.last_use[place] = max(self.last_use[place], cursor.location.line)
        if cursor.kind in (KIND.FUNCTION_DECL, KIND.CXX_METHOD, KIND.LAMBDA_EXPR, KIND.CONSTRUCTOR, KIND.FUNCTION_TEMPLATE):
            function = (file, cursor.extent.start.offset)
        for child in cursor.get_children():
            self.walk(child, function)

    def written_lines(self, file, first, last):
        """How far apart two lines are, without the blank ones between them."""
        if file not in self.text:
            self.text[file] = (ROOT / file).read_text().split("\n")
        return sum(1 for line in self.text[file][first:last] if line.strip())

    def complaints(self):
        for place, (name, kind, type_name, *function) in sorted(self.declared.items()):
            core = re.sub(r"^k(?=[A-Z])|_$", "", name)
            if name in FIXED or not core or "(" in name:
                continue
            for word in words_of(core):
                if word in ABBREVIATIONS:
                    yield place, f"{name}: write {ABBREVIATIONS[word]} instead of {word}"
                    break
            else:
                if len(core) > 2 or core.lower() in SHORT_WORDS:
                    continue
                if kind not in LOCALS:
                    if core not in ("r", "g", "b", "a", "T", "F"):
                        yield place, f"{name}: too short for something that can be used anywhere"
                    continue
                counter = core in ("i", "j", "k") and re.search(r"int|size_t|long", type_name)
                pair = core in ("a", "b") and function and {"a", "b"} <= self.pairs[function[0]]
                lines = self.written_lines(place[0], place[1], self.last_use[place])
                if lines > IN_SIGHT and not counter and not pair:
                    yield place, f"{name}: still in use {lines} lines later, give it a name"


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    commands = json.loads((pathlib.Path(sys.argv[1]) / "compile_commands.json").read_text())
    # Merged builds name generated files, so ask for the arguments of any file in the same module.
    by_module = {}
    for entry in commands:
        match = re.search(r"modules/(\w+)/", entry.get("output", "") + " " + entry.get("command", "") + entry["file"])
        if match and entry["file"].endswith((".cpp", ".cxx")) and "miniaudio" not in entry["file"]:
            by_module.setdefault(match[1], arguments_of(entry))
    checker = Checker()
    headers = compiler_headers()
    count = 0
    for file in sorted((ROOT / "modules").rglob("*.cpp")):
        module = file.relative_to(ROOT / "modules").parts[0]
        if module not in by_module or file.name == "miniaudio.cpp":
            continue
        checker.read(str(file), headers + by_module[module])
        count += 1
    found = list(checker.complaints())
    for (path, line, column), text in found:
        print(f"{path}:{line}:{column}: {text}")
    if found:
        sys.exit(f"{len(found)} names to change. The rules are in docs/CODING_STANDARD.md.")
    print(f"The names in {count} files are fine")


if __name__ == "__main__":
    sys.setrecursionlimit(20000)
    main()
