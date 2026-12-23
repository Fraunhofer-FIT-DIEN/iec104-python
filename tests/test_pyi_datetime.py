"""Tests for c104.DateTime (tickets B1..B3 of the v3 plan)."""

import datetime
import unittest

import c104

UTC = datetime.timezone.utc


class DateTimeTestCase(unittest.TestCase):
    def test_naive_datetime_is_local_time(self):
        # as in c104 v2: a naive datetime is local time of this host
        for naive in (datetime.datetime(2024, 1, 15, 12, 34, 56, 789000), datetime.datetime(2024, 7, 15, 12, 34, 56)):
            dt = c104.DateTime(naive)
            self.assertEqual(dt.value, naive.astimezone())  # same instant
            self.assertEqual(dt.value.timestamp(), naive.timestamp())
            self.assertEqual(dt.timezone_offset, datetime.timedelta(0))
            self.assertFalse(dt.daylight_saving_time)
            self.assertFalse(dt.readonly)

    def test_aware_datetime_keeps_offset_and_instant(self):
        zone = datetime.timezone(datetime.timedelta(hours=-3, minutes=-30))
        aware = datetime.datetime(2024, 3, 1, 9, 4, 56, 789000, tzinfo=zone)
        dt = c104.DateTime(aware)
        self.assertEqual(dt.timezone_offset, datetime.timedelta(hours=-3, minutes=-30))
        self.assertEqual(dt.value, aware)  # same instant
        self.assertEqual(dt.value.utcoffset(), aware.utcoffset())

    def test_microseconds_are_kept(self):
        naive = datetime.datetime(2024, 3, 1, 12, 0, 0, 123456)
        self.assertEqual(c104.DateTime(naive).value.microsecond, 123456)

    def test_flags(self):
        dt = c104.DateTime(datetime.datetime(2024, 3, 1, tzinfo=UTC), substituted=True, invalid=True)
        self.assertTrue(dt.substituted)
        self.assertTrue(dt.invalid)
        self.assertFalse(dt.daylight_saving_time)
        dt.invalid = False
        dt.daylight_saving_time = True
        self.assertFalse(dt.invalid)
        self.assertTrue(dt.daylight_saving_time)
        # summer time does not move the instant, only the wall clock
        self.assertEqual(dt.value, datetime.datetime(2024, 3, 1, tzinfo=UTC))
        self.assertEqual(dt.value.utcoffset(), datetime.timedelta(hours=1))

    def test_range(self):
        with self.assertRaises(ValueError):
            c104.DateTime(datetime.datetime(1999, 12, 31, 23, 59, 59, tzinfo=UTC))
        with self.assertRaises(ValueError):
            c104.DateTime(datetime.datetime(2100, 1, 1, tzinfo=UTC))
        c104.DateTime(datetime.datetime(2000, 1, 1, tzinfo=UTC))
        c104.DateTime(datetime.datetime(2099, 12, 31, 23, 59, 59, tzinfo=UTC))
        with self.assertRaises(ValueError):
            c104.DateTime(datetime.datetime(1990, 1, 1))  # naive, local time
        with self.assertRaises(ValueError):
            c104.DateTime(datetime.datetime(1, 1, 1))  # naive, outside the platform time range

    def test_type_error(self):
        with self.assertRaises(TypeError):
            c104.DateTime("2024-03-01")

    def test_equality_and_repr(self):
        a = c104.DateTime(datetime.datetime(2024, 3, 1, tzinfo=UTC))
        b = c104.DateTime(datetime.datetime(2024, 3, 1, 1, tzinfo=datetime.timezone(datetime.timedelta(hours=1))))
        self.assertEqual(a, b)  # same instant, same flags
        b.invalid = True
        self.assertNotEqual(a, b)
        self.assertIn("2024-03-01T00:00:00.000+00:00", repr(a))
        self.assertEqual(str(a), "2024-03-01T00:00:00.000+00:00")
        self.assertEqual("{0:>31}".format(a), "  2024-03-01T00:00:00.000+00:00")

    def test_compare_with_other_types(self):
        when = datetime.datetime(2024, 3, 1, 12, tzinfo=UTC)
        dt = c104.DateTime(when)
        self.assertFalse(dt == when)
        self.assertTrue(dt != when)
        self.assertFalse(dt == None)  # noqa: E711
        self.assertTrue(dt != None)  # noqa: E711
        self.assertEqual(c104.DateTime(when), dt)
        self.assertEqual(c104.DateTime(when).value, dt.value)

    def test_now(self):
        before = datetime.datetime.now(UTC)
        now = c104.DateTime.now()
        self.assertLessEqual(abs((now.value - before).total_seconds()), 5)

    def test_information_accepts_datetime_and_returns_datetime_type(self):
        when = datetime.datetime(2024, 3, 1, 12, tzinfo=UTC)
        info = c104.SingleInfo(on=True, recorded_at=when)
        self.assertIsInstance(info.recorded_at, c104.DateTime)
        self.assertEqual(info.recorded_at.value, when)
        tagged = c104.SingleInfo(on=True, recorded_at=c104.DateTime(when, invalid=True))
        self.assertTrue(tagged.recorded_at.invalid)
        self.assertIsNone(c104.SingleInfo(on=True).recorded_at)
        with self.assertRaises(ValueError):
            c104.SingleInfo(on=True, recorded_at=datetime.datetime(1990, 1, 1))

    def test_recorded_at_is_a_copy(self):
        when = datetime.datetime(2024, 3, 1, 12, tzinfo=UTC)
        info = c104.SingleInfo(on=True, recorded_at=when)
        copy = info.recorded_at
        copy.invalid = True
        self.assertFalse(info.recorded_at.invalid)


if __name__ == "__main__":
    unittest.main()
