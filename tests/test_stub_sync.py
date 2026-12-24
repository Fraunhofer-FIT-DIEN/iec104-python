"""The type stub ``c104/__init__.pyi`` against the compiled module.

The bindings are the source of truth. This test compares every name, member, setter, parameter, default value, type and
docstring of the stub with the module, so a change of a binding without the stub is found.
"""

import ast
import os
import re
import unittest

import c104

STUB = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "c104", "__init__.pyi")

# inherited from object, or without meaning for a type checker
IGNORED_DUNDERS = {
    "__class__", "__doc__", "__eq__", "__hash__", "__module__", "__ne__", "__new__", "__repr__", "__str__",
    "__entries", "__getstate__", "__setstate__", "__reduce__", "__weakref__", "__dict__",
}  # fmt: skip


def _text(text) -> str:
    return re.sub(r"\s+", " ", text or "").strip()


def _type(text: str) -> str:
    """a type without module prefix, the members of a union sorted"""
    text = re.sub(r"\b(c104|typing)\.", "", _text(text))
    union = re.fullmatch(r"Union\[(.*)\]", text)
    parts = union.group(1).split(",") if union else text.split("|")
    if "[" in text and not union:
        return text
    return " | ".join(sorted(part.strip() for part in parts))


def _parse(line: str):
    try:
        return ast.parse("def " + re.sub(r"<[^<>]*>", "...", line.strip()) + ": ...").body[0]
    except SyntaxError:
        return None


def _is_signature(line: str, name: str) -> bool:
    return re.match(rf"\s*(\d+\. )?{re.escape(name)}\(", line) is not None


def _signature(doc: str, name: str):
    """the signature written by hand, which is the last one of the docstring"""
    found = [_parse(line) for line in (doc or "").splitlines() if re.match(rf"\s*{re.escape(name)}\(", line)]
    found = [node for node in found if node is not None]
    return found[-1] if found else None


def _parameters(node) -> list:
    positional = node.args.posonlyargs + node.args.args
    defaults = [None] * (len(positional) - len(node.args.defaults)) + node.args.defaults
    return [
        (
            arg.arg,
            _type(ast.unparse(arg.annotation)) if arg.annotation else None,
            None if default is None else _type(ast.unparse(default)),
        )
        for arg, default in zip(positional, defaults)
        if arg.arg != "self"
    ]


def _decorators(node) -> list:
    return [ast.unparse(decorator) for decorator in node.decorator_list]


class StubSyncTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with open(STUB, encoding="utf-8") as file:
            cls.tree = ast.parse(file.read())
        cls.classes = {node.name: node for node in cls.tree.body if isinstance(node, ast.ClassDef)}
        cls.functions = {node.name: node for node in cls.tree.body if isinstance(node, ast.FunctionDef)}

    def _compare(self, where: str, node, doc: str, problems: list):
        module = _signature(doc, node.name)
        if module is None:
            problems.append(f"{where}: the module documents no signature")
            return
        stub_parameters, module_parameters = _parameters(node), _parameters(module)
        if [p[0] for p in stub_parameters] != [p[0] for p in module_parameters]:
            problems.append(f"{where}: parameters {stub_parameters} != {module_parameters}")
            return
        for stub, real in zip(stub_parameters, module_parameters):
            if stub[1] != real[1]:
                problems.append(f"{where}({stub[0]}): type {stub[1]} != {real[1]}")
            if stub[2] != real[2] and "..." not in (stub[2], real[2]):
                problems.append(f"{where}({stub[0]}): default {stub[2]} != {real[2]}")
        if _type(ast.unparse(node.returns)) != _type(ast.unparse(module.returns)):
            problems.append(f"{where}: return type {ast.unparse(node.returns)} != {ast.unparse(module.returns)}")
        text = _text("\n".join(line for line in doc.splitlines() if not _is_signature(line, node.name)))
        if _text(ast.get_docstring(node)) not in text:
            problems.append(f"{where}: docstring differs")

    def test_names(self):
        extension = c104._c104
        module = {name for name in dir(extension) if not name.startswith("_")}
        self.assertEqual(sorted(module - set(self.classes) - set(self.functions)), [], "missing in the stub")
        stub = {name for name in list(self.classes) + list(self.functions) if not name.startswith("_")}
        self.assertEqual(sorted(name for name in stub if not hasattr(c104, name)), [], "missing in the module")

    def test_functions(self):
        problems = []
        for name, node in self.functions.items():
            self._compare(name, node, getattr(c104, name).__doc__, problems)
        self.assertEqual(problems, [])

    def test_members(self):
        problems = []
        for name, node in self.classes.items():
            cls = getattr(c104, name)
            enum = hasattr(cls, "__members__")
            stub, setters = {}, set()
            for item in node.body:
                if isinstance(item, ast.FunctionDef):
                    if any(decorator.endswith(".setter") for decorator in _decorators(item)):
                        setters.add(item.name)
                    else:
                        stub[item.name] = item
                elif isinstance(item, ast.AnnAssign):
                    stub[item.target.id] = item
            for member, value in vars(cls).items():
                where = f"{name}.{member}"
                if member.startswith("_pybind11") or member in IGNORED_DUNDERS:
                    continue
                if member not in stub:
                    # a class without public constructor has the one of pybind11, which raises
                    if not (member == "__init__" and (value.__doc__ or "").startswith("Initialize self")):
                        problems.append(f"{where}: missing in the stub")
                    continue
                item = stub[member]
                if isinstance(value, property):
                    if member == "__members__":
                        continue
                    if "property" not in _decorators(item):
                        problems.append(f"{where}: is a property")
                        continue
                    if (value.fset is not None) != (member in setters):
                        problems.append(f"{where}: setter in the module: {value.fset is not None}")
                    documented = re.match(r"\s*([\w.]+(?:\[.*?\])?(?: \| [\w.\[\], ]+)*)\s*:\s", value.__doc__ or "")
                    if documented and _type(documented.group(1)) != _type(ast.unparse(item.returns)):
                        problems.append(f"{where}: type {ast.unparse(item.returns)} != {documented.group(1)}")
                elif isinstance(item, ast.FunctionDef) and (member == "__init__" or not member.startswith("__")):
                    if isinstance(value, staticmethod) != ("staticmethod" in _decorators(item)):
                        problems.append(f"{where}: staticmethod differs")
                    if not enum or member != "__init__":
                        self._compare(where, item, getattr(cls, member).__doc__, problems)
            for member in stub:
                # FileTransferError.code is set on the instance
                if not hasattr(cls, member) and (name, member) != ("FileTransferError", "code"):
                    problems.append(f"{name}.{member}: missing in the module")
        self.assertEqual(problems, [], "\n" + "\n".join(problems))

    def test_enum_values(self):
        for name, node in self.classes.items():
            cls = getattr(c104, name)
            if hasattr(cls, "__members__"):
                with self.subTest(enum=name):
                    names = {item.target.id for item in node.body if isinstance(item, ast.AnnAssign)} - {"__members__"}
                    self.assertEqual(names, set(cls.__members__))

    def test_base_classes(self):
        for name, node in self.classes.items():
            with self.subTest(cls=name):
                real = [base.__name__ for base in getattr(c104, name).__bases__]
                real = [base for base in real if base not in ("object", "pybind11_object")]
                self.assertEqual([ast.unparse(base).split(".")[-1] for base in node.bases], real)


if __name__ == "__main__":
    unittest.main()
