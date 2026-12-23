"""Snapshot of the public c104 API surface.

Guards refactorings that must not change the module (for example splitting the
binding code into several files): every public name, every class member and a
hash of every docstring must stay identical. A ticket that changes the API on
purpose regenerates the snapshot:

    python3 tests/test_module_surface.py --update

and commits the changed ``tests/module_surface.json`` together with the change.
"""

import hashlib
import inspect
import json
import os
import sys
import unittest

import c104

SNAPSHOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "module_surface.json")


def _doc_hash(obj) -> str:
    doc = getattr(obj, "__doc__", None)
    if not isinstance(doc, str):
        doc = ""
    return hashlib.sha256(doc.encode("utf-8")).hexdigest()[:16]


def _members(cls) -> dict:
    result = {}
    for name in sorted(dir(cls)):
        if name.startswith("__") and name not in (
            "__init__",
            "__eq__",
            "__ne__",
            "__lt__",
            "__le__",
            "__gt__",
            "__ge__",
            "__hash__",
            "__str__",
            "__repr__",
            "__int__",
            "__float__",
            "__index__",
            "__add__",
            "__sub__",
            "__mul__",
            "__truediv__",
            "__and__",
            "__or__",
            "__xor__",
            "__invert__",
            "__contains__",
        ):
            continue
        if issubclass(cls, BaseException) and hasattr(BaseException, name):
            # inherited from the interpreter, differs between python versions
            continue
        try:
            member = inspect.getattr_static(cls, name)
        except AttributeError:
            member = getattr(cls, name, None)
        if isinstance(member, property):
            result[name] = "property:" + _doc_hash(member)
        elif inspect.isclass(member):
            result[name] = "class"
        elif callable(member) or isinstance(member, (staticmethod, classmethod)):
            result[name] = "callable:" + _doc_hash(getattr(cls, name, member))
        else:
            # enum members and other class attributes: name only
            result[name] = "attribute"
    return result


def surface() -> dict:
    data = {}
    for name in sorted(n for n in dir(c104) if not n.startswith("__")):
        obj = getattr(c104, name)
        if inspect.ismodule(obj) and obj.__name__.startswith("c104.") and str(obj.__file__).endswith(".py"):
            # a python submodule such as c104.config appears once it was imported: not part of the binding surface
            continue
        if inspect.isclass(obj):
            data[name] = {"__doc__": _doc_hash(obj), **_members(obj)}
        elif callable(obj):
            data[name] = "callable:" + _doc_hash(obj)
        else:
            data[name] = "attribute"
    return data


class ModuleSurfaceTest(unittest.TestCase):
    def test_surface_matches_snapshot(self):
        with open(SNAPSHOT, encoding="utf-8") as fh:
            expected = json.load(fh)
        actual = surface()
        self.assertEqual(sorted(expected), sorted(actual), "public names differ")
        for name in expected:
            self.assertEqual(expected[name], actual[name], f"c104.{name} differs")


if __name__ == "__main__":
    if "--update" in sys.argv:
        with open(SNAPSHOT, "w", encoding="utf-8", newline="\n") as fh:
            json.dump(surface(), fh, indent=2, sort_keys=True)  # clang-format style
            fh.write("\n")
        print("snapshot written to", SNAPSHOT)
    else:
        unittest.main()
