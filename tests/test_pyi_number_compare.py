"""Fixed-size numbers and Byte32 compare by value, also with Python numbers."""

import unittest

import c104

INTEGERS = (c104.UInt5, c104.UInt7, c104.UInt16, c104.Int7, c104.Int16)


class NumberCompareTest(unittest.TestCase):
    def test_integers_compare_by_value(self):
        for cls in INTEGERS:
            with self.subTest(cls=cls.__name__):
                self.assertTrue(cls(5) == cls(5))
                self.assertTrue(cls(5) != cls(6))
                self.assertTrue(cls(5) == 5)
                self.assertTrue(5 == cls(5))
                self.assertFalse(cls(5) == 6)
                self.assertTrue(cls(5) != 6)
                self.assertFalse(cls(5) != 5)
                self.assertTrue(cls(5) < 6 and cls(5) <= 5 and cls(5) > 4 and cls(5) >= 5)
                self.assertTrue(4 < cls(5) < cls(6))
                self.assertFalse(cls(5) < 5 or cls(5) > 5 or cls(5) <= 4 or cls(5) >= 6)
                self.assertTrue(cls(5) <= cls(5) and cls(5) >= cls(5) and cls(6) > cls(5))
                self.assertEqual(hash(cls(5)), hash(5))
                self.assertEqual({cls(5): "a"}[5], "a")
                self.assertIn(5, [cls(5)])

    def test_negative_value_hashes_like_int(self):
        self.assertEqual(hash(c104.Int16(-3)), hash(-3))
        self.assertTrue(c104.Int7(-3) == -3)

    def test_unrelated_operand(self):
        value = c104.Int16(5)
        self.assertFalse(value == "5")
        self.assertTrue(value != "5")
        self.assertFalse(value == None)  # noqa: E711
        self.assertFalse(value == 5.5)
        with self.assertRaises(TypeError):
            value < "5"
        # another fixed-size integer counts with its value
        self.assertTrue(value == c104.UInt16(5))
        self.assertTrue(value < c104.UInt16(6))
        # out of the range of the operand type: not equal instead of an error
        self.assertFalse(value == 2**70)

    def test_normalized_float(self):
        half = c104.NormalizedFloat(0.5)
        self.assertTrue(half == c104.NormalizedFloat(0.5))
        self.assertTrue(half == 0.5)
        self.assertTrue(0.5 == half)
        self.assertTrue(half != 0.25)
        self.assertTrue(half < 0.75 and half > 0.25 and half <= 0.5 and half >= 0.5)
        self.assertTrue(half < c104.NormalizedFloat(0.75))
        self.assertEqual(hash(half), hash(0.5))
        self.assertTrue(c104.NormalizedFloat(0) == 0)
        # the value is a 32 bit float: compared exactly, like float(value)
        tenth = c104.NormalizedFloat(0.1)
        self.assertEqual(tenth == 0.1, float(tenth) == 0.1)
        self.assertEqual(hash(tenth), hash(float(tenth)))

    def test_byte32(self):
        blob = c104.Byte32(0x12345678)
        self.assertTrue(blob == c104.Byte32(0x12345678))
        self.assertFalse(blob != c104.Byte32(0x12345678))
        self.assertTrue(blob != c104.Byte32(1))
        self.assertTrue(blob == 0x12345678)
        self.assertTrue(0x12345678 == blob)
        self.assertTrue(blob != 1)
        self.assertFalse(blob == "x")
        self.assertFalse(blob == -1)
        self.assertEqual(int(blob), 0x12345678)
        self.assertEqual(hash(blob), hash(0x12345678))
        self.assertEqual(len({c104.Byte32(7), c104.Byte32(7)}), 1)
        self.assertEqual(c104.BinaryInfo(0x12345678).value, blob)


if __name__ == "__main__":
    unittest.main()
