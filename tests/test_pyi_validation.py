"""Information element validation (ticket C5 of the v3 plan)."""

import unittest

import c104


class InformationValidationTest(unittest.TestCase):
    def setUp(self):
        self.server = c104.Server(ip="127.0.0.1", port=24900)
        self.station = self.server.add_station(common_address=1)

    def test_forbidden_command_states(self):
        for state in (c104.Double.INTERMEDIATE, c104.Double.INDETERMINATE):
            with self.assertRaises(ValueError):
                c104.DoubleCmd(state)
        for step in (c104.Step.INVALID_0, c104.Step.INVALID_3):
            with self.assertRaises(ValueError):
                c104.StepCmd(step)
        point = self.station.add_point(io_address=1, info=c104.DoubleCmd(c104.Double.ON))
        with self.assertRaises(ValueError):
            point.value = c104.Double.INTERMEDIATE
        self.assertEqual(point.value, c104.Double.ON)
        # monitoring direction keeps all four states
        self.assertEqual(c104.DoubleInfo(c104.Double.INTERMEDIATE).state, c104.Double.INTERMEDIATE)

    def test_quality_bits_per_type(self):
        with self.assertRaises(ValueError):
            c104.SingleInfo(True, quality=c104.Quality.Overflow)
        with self.assertRaises(ValueError):
            c104.ScaledInfo(1, quality=c104.Quality.ElapsedTimeInvalid)
        c104.ScaledInfo(1, quality=c104.Quality.Overflow | c104.Quality.Invalid)
        with self.assertRaises(ValueError):
            c104.ProtectionEventInfo(c104.EventState.ON, quality=c104.Quality.Overflow)
        point = self.station.add_point(io_address=2, info=c104.SingleInfo(True))
        with self.assertRaises(ValueError):
            point.quality = c104.Quality.Invalid | c104.Quality.Overflow
        self.assertTrue(point.quality.is_good())
        point.quality = c104.Quality.Invalid
        self.assertEqual(point.quality, c104.Quality.Invalid)
        nd = self.station.add_point(io_address=3, info=c104.NormalizedValueInfo(0.5))
        with self.assertRaises(ValueError):
            nd.quality = c104.Quality.Invalid

    def test_cp16time2a_limit(self):
        c104.ProtectionEventInfo(c104.EventState.ON, elapsed_ms=59999)
        with self.assertRaises(OverflowError):
            c104.ProtectionEventInfo(c104.EventState.ON, elapsed_ms=60000)
        with self.assertRaises(OverflowError):
            c104.ProtectionStartInfo(c104.StartEvents.General, relay_duration_ms=65535)
        with self.assertRaises(OverflowError):
            c104.ProtectionCircuitInfo(circuits=c104.OutputCircuits.General, relay_operating_ms=60000)

    def test_protection_circuit_keywords(self):
        info = c104.ProtectionCircuitInfo(circuits=c104.OutputCircuits.PhaseL1, relay_operating_ms=35)
        self.assertEqual(info.circuits, c104.OutputCircuits.PhaseL1)
        self.assertEqual(int(info.relay_operating_ms), 35)
        with self.assertRaises(TypeError):
            c104.ProtectionCircuitInfo(events=c104.OutputCircuits.PhaseL1)

    def test_qualifier_of_command(self):
        self.assertEqual(c104.SingleCmd(True).qualifier, c104.Qoc.NONE)
        self.assertEqual(c104.SingleCmd(True, qualifier=c104.Qoc.LONG_PULSE).qualifier, c104.Qoc.LONG_PULSE)
        self.assertEqual(c104.SingleCmd(True, qualifier=2).qualifier, c104.Qoc.LONG_PULSE)
        reserved = c104.DoubleCmd(c104.Double.ON, qualifier=17)
        self.assertEqual(reserved.qualifier, 17)
        self.assertIsInstance(reserved.qualifier, int)
        self.assertNotIsInstance(reserved.qualifier, c104.Qoc)
        self.assertIn("qualifier=17", repr(reserved))
        for bogus in (32, -1, c104.Qoc(40)):
            with self.assertRaises(ValueError):
                c104.StepCmd(c104.Step.HIGHER, qualifier=bogus)
        with self.assertRaises(TypeError):
            c104.SingleCmd(True, qualifier="short")


if __name__ == "__main__":
    unittest.main()
