"""Information.category and c104.InfoCategory (ticket C1 of the v3 plan)."""

import unittest

import c104


class InfoCategoryTest(unittest.TestCase):
    def test_members(self):
        self.assertEqual(
            sorted(c104.InfoCategory.__members__),
            ["COMMAND", "GENERIC", "MONITORING_COUNTER", "MONITORING_EVENT", "MONITORING_STATUS", "PARAMETER"],
        )

    def test_category_per_class(self):
        cases = [
            (c104.SingleInfo(on=True), c104.InfoCategory.MONITORING_STATUS),
            (c104.SingleCmd(on=True), c104.InfoCategory.COMMAND),
            (c104.ShortInfo(actual=1.5), c104.InfoCategory.MONITORING_STATUS),
            (c104.ShortCmd(target=1.5), c104.InfoCategory.COMMAND),
            (c104.BinaryCounterInfo(counter=1), c104.InfoCategory.MONITORING_COUNTER),
            (
                c104.ProtectionEventInfo(state=c104.EventState.ON, elapsed_ms=c104.UInt16(1)),
                c104.InfoCategory.MONITORING_EVENT,
            ),
            (
                c104.StatusAndChanged(status=c104.PackedSingle.I0, changed=c104.PackedSingle.I1),
                c104.InfoCategory.MONITORING_STATUS,
            ),
        ]
        for info, category in cases:
            with self.subTest(info=type(info).__name__):
                self.assertEqual(info.category, category)


if __name__ == "__main__":
    unittest.main()
