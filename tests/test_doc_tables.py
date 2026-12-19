"""The overview pages of types and callbacks are current, complete and correct.

``tests/doc_tables.py`` generates ``docs/source/python/types.rst`` and ``docs/source/python/callbacks.rst``.
"""

import unittest

import c104
import doc_tables as tables


class TypeTableTest(unittest.TestCase):
    def test_document_is_generated(self):
        path = tables.DOCS / "types.rst"
        self.assertEqual(
            path.read_text(encoding="utf-8").replace("\r\n", "\n"),
            tables.render_types(),
            "run: python tests/doc_tables.py --write",
        )

    def test_every_type_is_explained(self):
        self.assertGreaterEqual(len(tables.types()), 66)
        for type_id in tables.types():
            with self.subTest(type=type_id.name):
                has_class = tables.information_class(type_id) is not None
                self.assertNotEqual(has_class, type_id.name in tables.TYPES_WITHOUT_CLASS)

    def test_every_information_class_is_listed(self):
        listed = {cls.__name__ for cls in tables.information_classes()}
        for name, cls in vars(c104).items():
            if isinstance(cls, type) and issubclass(cls, c104.Information) and cls is not c104.Information:
                with self.subTest(information=name):
                    self.assertIn(name, listed)
                    self.assertIn(tables.forms(cls)[0].name[0] if tables.forms(cls)[0] else "M", "MCP")

    def test_a_point_has_the_type_of_the_table(self):
        server = c104.Server(ip="127.0.0.1", port=25480)  # a station needs its server alive
        station = server.add_station(common_address=1)
        io_address = 0
        for cls in tables.information_classes():
            for timestamped, type_id in zip((False, True), tables.forms(cls)):
                if type_id is None:
                    continue
                io_address += 1
                with self.subTest(information=cls.__name__, timestamped=timestamped):
                    point = station.add_point(io_address=io_address, info=c104.Information.from_type(type_id))
                    self.assertIs(type(point.info), cls)
                    self.assertEqual(point.type, type_id)
                    self.assertEqual(point.timestamped, timestamped)


class CallbackTableTest(unittest.TestCase):
    def test_document_is_generated(self):
        path = tables.DOCS / "callbacks.rst"
        self.assertEqual(
            path.read_text(encoding="utf-8").replace("\r\n", "\n"),
            tables.render_callbacks(),
            "run: python tests/doc_tables.py --write",
        )

    def test_every_callback_is_explained(self):
        self.assertEqual(tables.callbacks(), sorted(tables.CALLBACKS))
        self.assertEqual({owner for owner, _ in tables.CALLBACKS}, {owner for owner, _ in tables.CALLBACK_OWNERS})

    def owners(self):
        server = c104.Server(ip="127.0.0.1", port=25481)
        client = c104.Client()
        return {
            "Server": server,
            "Point": server.add_station(common_address=1).add_point(io_address=1, info=c104.SingleCmd(False)),
            "Client": client,
            "Connection": client.add_connection(ip="127.0.0.1", port=25481),
            "TransportSecurity": c104.TransportSecurity(),
        }

    def register(self, owner, name, function):
        if name == "on_timer":
            getattr(owner, name)(callable=function, interval_ms=1000)
        else:
            getattr(owner, name)(callable=function)

    def define(self, source):
        # the future import keeps "X | None" readable for Python 3.9
        namespace = {"c104": c104}
        exec("from __future__ import annotations\nimport datetime\n" + source + "\n    pass\n", namespace)
        return next(value for key, value in namespace.items() if key.startswith("on_") or key == "renamed")

    def test_the_documented_signature_is_accepted(self):
        owners = self.owners()
        for owner, name in tables.callbacks():
            with self.subTest(callback=owner + "." + name):
                self.register(owners[owner], name, self.define(tables.signature(owner, name)))

    def test_other_names_or_missing_annotations_are_refused(self):
        owners = self.owners()
        for owner, name in tables.callbacks():
            signature = tables.signature(owner, name)
            with self.subTest(callback=owner + "." + name):
                arguments = signature[signature.index("(") + 1 : signature.rindex(")")]
                parts = tables._split(arguments)
                renamed = ", ".join("a{0}: {1}".format(i, p.split(": ", 1)[1]) for i, p in enumerate(parts))
                result = signature[signature.rindex(")") :]
                with self.assertRaises(ValueError):
                    self.register(owners[owner], name, self.define("def renamed(" + renamed + result))
                bare = ", ".join(p.split(": ", 1)[0] for p in parts)
                with self.assertRaises(ValueError):
                    self.register(owners[owner], name, self.define("def renamed(" + bare + "):"))


if __name__ == "__main__":
    unittest.main()
