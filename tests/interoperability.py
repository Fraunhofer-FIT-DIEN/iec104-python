"""Interoperability list of IEC 60870-5-104 clause 9 for c104 (ticket H2 of the v3 plan).

This table is the single source of ``docs/source/interoperability.rst`` and of the checks in
``tests/test_interoperability.py``. Regenerate the document after every change::

    python tests/interoperability.py --write

Marks per role (server = controlled station, client = controlling station):

* ``X``  used as standardized
* ``""`` not used
* ``-``  not selectable in IEC 60870-5-104 (black box of clause 9) or not applicable to TCP/IP

c104 never uses the reverse direction (marks ``R`` and ``B``).

Evidence: ``py:<module>.<Class>.<test>`` names a Python test in ``tests/``, ``cpp:<name>`` a Catch2 TEST_CASE in
``tests/*.cpp``. The tests are derived from IEC 60870-5-101 and IEC 60870-5-104; IEC 60870-5-604 was not available.
"""

from __future__ import annotations

import dataclasses
import pathlib
import sys

X = "X"
NO = ""
BLACK = "-"


@dataclasses.dataclass
class Entry:  # one check box of clause 9
    key: str
    text: str
    server: str
    client: str
    positive: list[str] = dataclasses.field(default_factory=list)
    negative: list[str] = dataclasses.field(default_factory=list)
    no_negative: str = ""
    note: str = ""

    @property
    def supported(self) -> bool:
        return X in (self.server, self.client)


# ---------------------------------------------------------------- 9.5 type identifications

COT_COLUMNS = ["1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "20..36", "37..41", "44", "45",
               "46", "47"]
_NEG = ["44", "45", "46", "47"]
_GI = ["20..36"]

#: id, text, group, time tag, causes (columns of the assignment table), c104 Point type
_TYPE_ROWS = [
    # process information in monitor direction
    (1, "M_SP_NA_1", "single-point information", "monitor", False, ["2", "3", "5", "11", "12"] + _GI),
    (2, "M_SP_TA_1", "single-point information with time tag (CP24Time2a)", "monitor", True, None),
    (3, "M_DP_NA_1", "double-point information", "monitor", False, ["2", "3", "5", "11", "12"] + _GI),
    (4, "M_DP_TA_1", "double-point information with time tag (CP24Time2a)", "monitor", True, None),
    (5, "M_ST_NA_1", "step position information", "monitor", False, ["2", "3", "5", "11", "12"] + _GI),
    (6, "M_ST_TA_1", "step position information with time tag (CP24Time2a)", "monitor", True, None),
    (7, "M_BO_NA_1", "bitstring of 32 bit", "monitor", False, ["2", "3", "5"] + _GI),
    (8, "M_BO_TA_1", "bitstring of 32 bit with time tag (CP24Time2a)", "monitor", True, None),
    (9, "M_ME_NA_1", "measured value, normalized value", "monitor", False, ["1", "2", "3", "5"] + _GI),
    (10, "M_ME_TA_1", "measured value, normalized value with time tag (CP24Time2a)", "monitor", True, None),
    (11, "M_ME_NB_1", "measured value, scaled value", "monitor", False, ["1", "2", "3", "5"] + _GI),
    (12, "M_ME_TB_1", "measured value, scaled value with time tag (CP24Time2a)", "monitor", True, None),
    (13, "M_ME_NC_1", "measured value, short floating point value", "monitor", False, ["1", "2", "3", "5"] + _GI),
    (14, "M_ME_TC_1", "measured value, short floating point value with time tag (CP24Time2a)", "monitor", True, None),
    (15, "M_IT_NA_1", "integrated totals", "monitor", False, ["3", "37..41"]),
    (16, "M_IT_TA_1", "integrated totals with time tag (CP24Time2a)", "monitor", True, None),
    (17, "M_EP_TA_1", "event of protection equipment with time tag (CP24Time2a)", "monitor", True, None),
    (18, "M_EP_TB_1", "packed start events of protection equipment with time tag (CP24Time2a)", "monitor", True, None),
    (19, "M_EP_TC_1", "packed output circuit information of protection equipment with time tag (CP24Time2a)", "monitor",
     True, None),
    (20, "M_PS_NA_1", "packed single-point information with status change detection", "monitor", False,
     ["2", "3", "5"] + _GI),
    (21, "M_ME_ND_1", "measured value, normalized value without quality descriptor", "monitor", False,
     ["1", "2", "3", "5"] + _GI),
    (30, "M_SP_TB_1", "single-point information with time tag CP56Time2a", "monitor", True, ["3", "5", "11", "12"]),
    (31, "M_DP_TB_1", "double-point information with time tag CP56Time2a", "monitor", True, ["3", "5", "11", "12"]),
    (32, "M_ST_TB_1", "step position information with time tag CP56Time2a", "monitor", True, ["3", "5", "11", "12"]),
    (33, "M_BO_TB_1", "bitstring of 32 bit with time tag CP56Time2a", "monitor", True, ["3", "5"]),
    (34, "M_ME_TD_1", "measured value, normalized value with time tag CP56Time2a", "monitor", True, ["3", "5"]),
    (35, "M_ME_TE_1", "measured value, scaled value with time tag CP56Time2a", "monitor", True, ["3", "5"]),
    (36, "M_ME_TF_1", "measured value, short floating point value with time tag CP56Time2a", "monitor", True,
     ["3", "5"]),
    (37, "M_IT_TB_1", "integrated totals with time tag CP56Time2a", "monitor", True, ["3", "37..41"]),
    (38, "M_EP_TD_1", "event of protection equipment with time tag CP56Time2a", "monitor", True, ["3"]),
    (39, "M_EP_TE_1", "packed start events of protection equipment with time tag CP56Time2a", "monitor", True, ["3"]),
    (40, "M_EP_TF_1", "packed output circuit information of protection equipment with time tag CP56Time2a",
     "monitor", True, ["3"]),
    # process information in control direction
    (45, "C_SC_NA_1", "single command", "control", False, ["6", "7", "8", "9", "10"] + _NEG),
    (46, "C_DC_NA_1", "double command", "control", False, ["6", "7", "8", "9", "10"] + _NEG),
    (47, "C_RC_NA_1", "regulating step command", "control", False, ["6", "7", "8", "9", "10"] + _NEG),
    (48, "C_SE_NA_1", "set point command, normalized value", "control", False, ["6", "7", "8", "9", "10"] + _NEG),
    (49, "C_SE_NB_1", "set point command, scaled value", "control", False, ["6", "7", "8", "9", "10"] + _NEG),
    (50, "C_SE_NC_1", "set point command, short floating point value", "control", False,
     ["6", "7", "8", "9", "10"] + _NEG),
    (51, "C_BO_NA_1", "bitstring of 32 bit", "control", False, ["6", "7", "10"] + _NEG),
    (58, "C_SC_TA_1", "single command with time tag CP56Time2a", "control", True, ["6", "7", "8", "9", "10"] + _NEG),
    (59, "C_DC_TA_1", "double command with time tag CP56Time2a", "control", True, ["6", "7", "8", "9", "10"] + _NEG),
    (60, "C_RC_TA_1", "regulating step command with time tag CP56Time2a", "control", True,
     ["6", "7", "8", "9", "10"] + _NEG),
    (61, "C_SE_TA_1", "set point command, normalized value with time tag CP56Time2a", "control", True,
     ["6", "7", "8", "9", "10"] + _NEG),
    (62, "C_SE_TB_1", "set point command, scaled value with time tag CP56Time2a", "control", True,
     ["6", "7", "8", "9", "10"] + _NEG),
    (63, "C_SE_TC_1", "set point command, short floating point value with time tag CP56Time2a", "control", True,
     ["6", "7", "8", "9", "10"] + _NEG),
    (64, "C_BO_TA_1", "bitstring of 32 bit with time tag CP56Time2a", "control", True, ["6", "7", "10"] + _NEG),
    # system information
    (70, "M_EI_NA_1", "end of initialization", "system_monitor", False, ["4"]),
    (100, "C_IC_NA_1", "interrogation command", "system_control", False, ["6", "7", "8", "9", "10"] + _NEG),
    (101, "C_CI_NA_1", "counter interrogation command", "system_control", False, ["6", "7", "10"] + _NEG),
    (102, "C_RD_NA_1", "read command", "system_control", False, ["5"] + _NEG),
    (103, "C_CS_NA_1", "clock synchronization command", "system_control", False, ["6", "7"] + _NEG),
    (104, "C_TS_NA_1", "test command", "system_control", False, None),
    (105, "C_RP_NA_1", "reset process command", "system_control", False, ["6", "7"] + _NEG),
    (106, "C_CD_NA_1", "delay acquisition command", "system_control", False, None),
    (107, "C_TS_TA_1", "test command with time tag CP56Time2a", "system_control", True, ["6", "7"] + _NEG),
    # parameters in control direction
    (110, "P_ME_NA_1", "parameter of measured values, normalized value", "parameter", False, ["6", "7"] + _GI + _NEG),
    (111, "P_ME_NB_1", "parameter of measured values, scaled value", "parameter", False, ["6", "7"] + _GI + _NEG),
    (112, "P_ME_NC_1", "parameter of measured values, short floating point value", "parameter", False,
     ["6", "7"] + _GI + _NEG),
    (113, "P_AC_NA_1", "parameter activation", "parameter", False, ["6", "7", "8", "9"] + _NEG),
    # file transfer
    (120, "F_FR_NA_1", "file ready", "file", False, ["13"] + _NEG),
    (121, "F_SR_NA_1", "section ready", "file", False, ["13"] + _NEG),
    (122, "F_SC_NA_1", "call directory, select file, call file, call section", "file", False, ["5", "13"] + _NEG),
    (123, "F_LS_NA_1", "last section, last segment", "file", False, ["13"] + _NEG),
    (124, "F_AF_NA_1", "ack file, ack section", "file", False, ["13"] + _NEG),
    (125, "F_SG_NA_1", "segment", "file", False, ["13"] + _NEG),
    (126, "F_DR_TA_1", "directory", "file", True, ["3", "5"]),
    (127, "F_SC_NB_1", "QueryLog, request archive file", "file", False, ["3", "5", "13"] + _NEG),
]

#: evidence of the types that are no c104 Point (system information, parameter activation, file transfer)
_TYPE_EVIDENCE: dict[str, tuple[list[str], list[str]]] = {}

TYPES: dict[str, dict] = {}
for _id, _name, _text, _group, _tag, _causes in _TYPE_ROWS:
    _point = _group in ("monitor", "control") or _name.startswith("P_ME")
    TYPES[_name] = {
        "id": _id,
        "text": _text,
        "group": _group,
        "time_tag": _tag,
        "causes": list(_causes or []),
        "supported": _causes is not None,
        "point": _point,
    }

#: a point with time tag reports causes 1, 2 and 20..36 with the type without time tag (101 7.2.6.5, DEC-7)
UNTAGGED_TWIN = {
    "M_SP_TB_1": "M_SP_NA_1",
    "M_DP_TB_1": "M_DP_NA_1",
    "M_ST_TB_1": "M_ST_NA_1",
    "M_BO_TB_1": "M_BO_NA_1",
    "M_ME_TD_1": "M_ME_NA_1",
    "M_ME_TE_1": "M_ME_NB_1",
    "M_ME_TF_1": "M_ME_NC_1",
    "M_IT_TB_1": "M_IT_NA_1",
}
UNTAGGED_CAUSES = {1, 2} | set(range(20, 37))

# ---------------------------------------------------------------- parameters of 9.6

TIMEOUTS = {"t0": 30, "t1": 15, "t2": 10, "t3": 20}
WINDOWS = {"k": 12, "w": 8}
PORT = 2404


def _type_entries() -> list[Entry]:
    out = []
    for name, spec in TYPES.items():
        mark = X if spec["supported"] else BLACK
        positive: list[str] = []
        negative: list[str] = []
        if spec["supported"] and spec["group"] == "monitor":
            positive = [f"py:test_interoperability.MonitorTypeTest.test_{name}"]
            negative = ["py:test_interoperability.CauseAssignmentTest.test_server"]
        elif spec["supported"] and spec["group"] == "control":
            positive = [f"py:test_interoperability.CommandTypeTest.test_{name}"]
            negative = [f"py:test_interoperability.CommandTypeTest.test_{name}_unknown_ioa"]
        elif name in _TYPE_EVIDENCE:
            positive, negative = _TYPE_EVIDENCE[name]
        note = "" if spec["supported"] else "excluded by IEC 60870-5-104"
        out.append(Entry(f"type.{name}", f"<{spec['id']}> {spec['text']} ({name})", mark, mark, positive, negative,
                         note=note))
    return out


# ---------------------------------------------------------------- sections

SECTIONS: list[tuple[str, str, list[Entry]]] = []


def entries() -> list[Entry]:
    return [entry for _, _, items in SECTIONS for entry in items] + _type_entries()

def _py(name: str) -> str:
    return f"py:{name}"


def _cpp(name: str) -> str:
    return f"cpp:{name}"


_LOOP = _cpp("Loopback: handshake, interrogation, end of initialization")
_INIT = "test_pyi_initialization.InitializationLoopbackTest"
_COUNTER = "test_pyi_counter.CounterLoopbackTest"
_PARAM = "test_pyi_parameter.ParameterLoopbackTest"
_PAC = "test_pyi_parameter_activation.ParameterActivationTest"
_FILE = "test_pyi_file_transfer.FileTransferTest"
_TERM = "test_pyi_termination.TerminationLoopbackTest"
_REPORT = "test_pyi_reporting"
_INTEROP = "test_interoperability"
_NO_OPTION = "an option without a refusal: switched off, the positive test shows the field cleared"

_TYPE_EVIDENCE.update({
    "M_EI_NA_1": ([_py(f"{_INIT}.test_server_announces_start")], [_py(f"{_INIT}.test_no_announcement")]),
    "C_IC_NA_1": ([_py("test_pyi_groups.GroupInterrogationLoopbackTest.test_global_interrogation_waits_for_every_station")],
                  [_cpp("SEC-16: interrogation DEACTIVATION gets a negative DEACT_CON")]),
    "C_CI_NA_1": ([_py(f"{_COUNTER}.test_global_read")],
                  [_cpp("SEC-15: unsupported counter interrogation qualifiers are refused")]),
    "C_RD_NA_1": ([_cpp("Loopback: client command transmit + read round trips")],
                  [_cpp("A3: read command is answered without a confirmation")]),
    "C_CS_NA_1": ([_cpp("B4: clock sync confirmation carries the clock before the sync")],
                  [_cpp("B4: clock sync without on_clock_sync is answered negatively")]),
    "C_RP_NA_1": ([_py("test_pyi_reset.ResetProcessLoopbackTest.test_general_reset_closes_and_announces")],
                  [_py("test_pyi_reset.ResetProcessLoopbackTest.test_no_callback_refused")]),
    "C_TS_TA_1": ([_py("test_pyi_test_command.TestCommandLoopbackTest.test_known_station")],
                  [_py("test_pyi_test_command.TestCommandLoopbackTest.test_unknown_station_is_refused")]),
    "P_AC_NA_1": ([_py(f"{_PAC}.test_reporting_stops_and_starts")], [_py(f"{_PAC}.test_refused")]),
    "F_DR_TA_1": ([_cpp("F1: directory, supervision time, closed connection"),
                   _py(f"{_FILE}.test_directory_delete_query")],
                  [_cpp("F1: file transfer disabled by default")]),
    "F_SC_NB_1": ([_py(f"{_FILE}.test_directory_delete_query")], [_py(f"{_INTEROP}.FileKindTest.test_query_log_refused")]),
})
for _name in ("P_ME_NA_1", "P_ME_NB_1", "P_ME_NC_1"):
    _TYPE_EVIDENCE[_name] = ([_cpp("E2: parameters of measured values"), _py(f"{_PARAM}.test_accepted")],
                             [_py(f"{_PARAM}.test_refused_reports_value_in_operation"),
                              _py(f"{_INTEROP}.CauseAssignmentTest.test_server")])
for _name in ("F_FR_NA_1", "F_SR_NA_1", "F_SC_NA_1", "F_LS_NA_1", "F_AF_NA_1", "F_SG_NA_1"):
    _TYPE_EVIDENCE[_name] = ([_cpp("F1: file download in monitor direction"), _cpp("F1: file upload in control direction")],
                             [_cpp("F1: file transfer disabled by default"), _py(f"{_FILE}.test_read_refused_and_limit")])

_SERIAL = "not applicable: IEC 60870-5-104 uses TCP/IP, not a serial line"

SECTIONS.extend([
    ("9.1", "System or device", [
        Entry("system.definition", "System definition", NO, NO),
        Entry("system.controlling", "Controlling station definition (master)", NO, X, [_LOOP],
              no_negative="a role, there is nothing to refuse", note="c104.Client"),
        Entry("system.controlled", "Controlled station definition (slave)", X, NO, [_LOOP],
              no_negative="a role, there is nothing to refuse", note="c104.Server"),
    ]),
    ("9.2", "Network configuration", [
        Entry("network.point_to_point", "Point-to-point", X, X, [_LOOP],
              no_negative="a topology, there is nothing to refuse"),
        Entry("network.multiple_point_to_point", "Multiple point-to-point", X, X,
              [_cpp("G1: multiple redundancy groups by client address"),
               _py("test_pyi_client_redundancy.ClientRedundancyTest.test_switch_over")],
              no_negative="a topology, there is nothing to refuse",
              note="a server accepts several clients (max_connections), a client holds several connections"),
        Entry("network.multipoint", "Multipoint (party line), multipoint-star", BLACK, BLACK, note=_SERIAL),
    ]),
    ("9.3", "Physical layer", [
        Entry("physical.rates", "Transmission speeds of the serial interfaces (both directions)", BLACK, BLACK,
              note=_SERIAL),
    ]),
    ("9.4", "Link layer", [
        Entry("link.procedure", "Link transmission procedure, address field, frame length, class 2 data", BLACK,
              BLACK, note=_SERIAL),
    ]),
    ("9.5", "Application layer", [
        Entry("application.ca", "Common address of ASDU: two octets", X, X,
              [_py(f"{_INTEROP}.AddressTest.test_largest_addresses")],
              [_cpp("C7: one negative reply per rejected ASDU"),
               _py(f"{_INTEROP}.TableTest.test_common_address_range")],
              note="one octet is not selectable in 104; a station has 1..65534, 65535 is the global address"),
        Entry("application.ioa", "Information object address: three octets, unstructured", X, X,
              [_py(f"{_INTEROP}.AddressTest.test_largest_addresses")],
              [_cpp("DataPoint: constructor error branches")],
              note="one or two octets and structured addresses are not used"),
        Entry("application.cot", "Cause of transmission: two octets with originator address", X, X,
              [_cpp("Server interrogation originator address")], [_cpp("C7: one negative reply per rejected ASDU")],
              note="one octet is not selectable in 104; originator address 0 if not used"),
        Entry("application.apdu", "Length of APDU: 253 octets in both directions (fixed)", X, X,
              [_cpp("L2: Batch keeps 24-bit IOAs apart")], no_negative="a fixed system parameter",
              note="batches are split into ASDUs that fit"),
        Entry("application.negative", "Negative replies to unknown type (COT 44), cause (45), common address (46), "
              "information object address (47)", X, X, [_cpp("C7: one negative reply per rejected ASDU")],
              [_cpp("A3: read command is answered without a confirmation")]),
    ]),
    ("9.6", "Basic application functions", [
        Entry("function.init", "Station initialization", X, X,
              [_py(f"{_INIT}.test_server_announces_start"), _py(f"{_INIT}.test_client_reinitializes")],
              [_py(f"{_INIT}.test_no_announcement")]),
        Entry("function.cyclic", "Cyclic data transmission", X, X,
              [_py("test_pyi_cot.CauseLoopbackTest.test_periodic_cause_per_type")],
              [_py("test_pyi_cot.TransmitCauseTest.test_report_ms_for_every_state_and_counter")],
              note="Point.report_ms; measured values with COT 1, states with COT 2 (101 7.2.3)"),
        Entry("function.read", "Read procedure", X, X,
              [_cpp("Loopback: client command transmit + read round trips")],
              [_cpp("A3: read command is answered without a confirmation")]),
        Entry("function.spontaneous", "Spontaneous transmission", X, X,
              [_cpp("Loopback: server spontaneous + periodic transmit to real client"),
               _py(f"{_REPORT}.ReportingLoopbackTest.test_change_with_double_transmission")],
              [_py("test_pyi_redundancy.SingleGroupLoopbackTest.test_default_mode_drops_events"),
               _py(f"{_REPORT}.ReportingOptionsTest.test_defaults_and_validation")]),
        Entry("function.double", "Double transmission of information objects with cause of transmission spontaneous",
              X, X, [_py(f"{_REPORT}.ReportingLoopbackTest.test_change_with_double_transmission")],
              [_py(f"{_REPORT}.ReportingOptionsTest.test_defaults_and_validation")],
              note="Point.double_transmission for single, double, step, bitstring and measured values"),
        Entry("function.gi_global", "Station interrogation: global", X, X,
              [_cpp("D2: station and group interrogation"),
               _py("test_pyi_groups.GroupInterrogationLoopbackTest.test_global_interrogation_waits_for_every_station")],
              [_cpp("SEC-16: interrogation DEACTIVATION gets a negative DEACT_CON")]),
        Entry("function.gi_groups", "Station interrogation: groups 1 to 16", X, X,
              [_cpp("D2: station and group interrogation"),
               _py("test_pyi_groups.GroupInterrogationLoopbackTest.test_group_interrogation")],
              [_py("test_pyi_groups.GroupTest.test_validation")], note="Point.groups"),
        Entry("function.clock", "Clock synchronization", X, X,
              [_cpp("B4: clock sync confirmation carries the clock before the sync"),
               _py("test_pyi_clock_sync.ClockSyncLoopbackTest.test_date_time_in_station_timezone")],
              [_cpp("B4: clock sync without on_clock_sync is answered negatively")],
              note="optional in 104 (7.6); a server refuses it without Server.on_clock_sync"),
        Entry("function.clock_dow", "Clock synchronization: day of week used", X, X,
              [_cpp("B1: DateTime day of week"), _cpp("B4: StationTime encodes in the station timezone")],
              no_negative=_NO_OPTION),
        Entry("function.clock_gen", "Clock synchronization: RES1 or GEN (time tag substituted) used", X, X,
              [_cpp("B4: StationTime encodes in the station timezone")], no_negative=_NO_OPTION),
        Entry("function.clock_su", "Clock synchronization: SU bit (summer time) used", X, X,
              [_cpp("B1: DateTime flags round trip")], no_negative=_NO_OPTION),
        Entry("function.cmd_direct", "Direct command transmission", X, X,
              [_cpp("D6: activation termination of executed commands"),
               _py(f"{_TERM}.test_direct_command_completes_on_act_con_by_default"),
               _py(f"{_INTEROP}.QualifierTest.test_back_to_back_commands")],
              [_cpp("C5: forbidden double and step command states are refused")]),
        Entry("function.cmd_direct_setpoint", "Direct set point command transmission", X, X,
              [_py(f"{_TERM}.test_await_activation_termination")],
              [_py(f"{_INTEROP}.CommandTypeTest.test_C_SE_NC_1_unknown_ioa")]),
        Entry("function.cmd_sbo", "Select and execute command", X, X,
              [_cpp("Server: asduHandler select-and-execute select + execute"),
               _py(f"{_TERM}.test_select_and_execute_waits_for_termination")],
              [_cpp("Server: asduHandler S&E execute without selection -> failure")]),
        Entry("function.cmd_sbo_setpoint", "Select and execute set point command", X, X,
              [_cpp("L15: EXECUTE must repeat the selected command")],
              [_cpp("L15: EXECUTE must repeat the selected command")],
              note="the test accepts the matching EXECUTE and refuses a different one"),
        Entry("function.cmd_se_actterm", "C_SE ACTTERM used", X, X,
              [_py(f"{_TERM}.test_setpoint_termination_optional")],
              [_cpp("D6: activation termination of executed commands")],
              note="Server.setpoint_activation_termination, Connection.await_setpoint_termination"),
        Entry("function.cmd_qualifier", "Qualifier of command: no additional definition, short pulse, long pulse, "
              "persistent output", X, X, [_py(f"{_INTEROP}.QualifierTest.test_qualifiers")],
              [_py("test_pyi_validation.InformationValidationTest.test_qualifier_of_command")],
              note="passed through; the duration of a pulse is up to the server application"),
        Entry("function.cmd_delay", "Supervision of maximum delay in command direction of commands and set point "
              "commands", X, NO, [_cpp("D9: maximum delay of time-tagged commands"),
                                  _py("test_pyi_command_delay.CommandDelayLoopbackTest.test_in_time")],
              [_py("test_pyi_command_delay.CommandDelayLoopbackTest.test_late_command_is_dropped_and_reported")],
              note="Server.max_command_delay, default None (not supervised)"),
        Entry("function.counter_a", "Integrated totals mode A: local freeze with spontaneous transmission", X, X,
              [_py(f"{_COUNTER}.test_mode_a_local_freeze_spontaneous")],
              [_py("test_pyi_counter.CounterPropertiesTest.test_local_freeze_and_option_validation")]),
        Entry("function.counter_b", "Integrated totals mode B: local freeze with counter interrogation", X, X,
              [_py(f"{_COUNTER}.test_mode_b_local_freeze_read")],
              [_py("test_pyi_counter.CounterPropertiesTest.test_local_freeze_and_option_validation")]),
        Entry("function.counter_c", "Integrated totals mode C: freeze and transmit by counter interrogation commands",
              X, X, [_py(f"{_COUNTER}.test_mode_c_command_freeze_read")],
              [_py(f"{_COUNTER}.test_freeze_refused_while_option_off")],
              note="behind Server.counter_freeze_enabled, default False"),
        Entry("function.counter_d", "Integrated totals mode D: freeze by counter interrogation command, frozen values "
              "reported spontaneously", X, X, [_py(f"{_COUNTER}.test_mode_d_command_freeze_spontaneous")],
              [_py(f"{_COUNTER}.test_freeze_refused_while_option_off")],
              note="behind Server.counter_freeze_enabled, default False"),
        Entry("function.counter_read", "Counter read", X, X, [_py(f"{_COUNTER}.test_global_read")],
              [_cpp("SEC-15: unsupported counter interrogation qualifiers are refused")]),
        Entry("function.counter_freeze", "Counter freeze without reset", X, X,
              [_py(f"{_COUNTER}.test_mode_c_command_freeze_read")],
              [_py(f"{_COUNTER}.test_freeze_refused_while_option_off")]),
        Entry("function.counter_freeze_reset", "Counter freeze with reset", X, X,
              [_py(f"{_COUNTER}.test_freeze_persists_across_reads_and_masters")],
              [_py(f"{_COUNTER}.test_freeze_refused_while_option_off")]),
        Entry("function.counter_reset", "Counter reset", X, X, [_py(f"{_COUNTER}.test_reset_only")],
              [_py(f"{_COUNTER}.test_freeze_refused_while_option_off")]),
        Entry("function.counter_general", "General request counter", X, X, [_py(f"{_COUNTER}.test_global_read")],
              [_cpp("SEC-15: unsupported counter interrogation qualifiers are refused")]),
        Entry("function.counter_groups", "Request counter group 1 to 4", X, X,
              [_py(f"{_COUNTER}.test_group_read"),
               _cpp("SEC-15: unsupported counter interrogation qualifiers are refused")],
              [_cpp("SEC-15: unsupported counter interrogation qualifiers are refused")]),
        Entry("function.param_threshold", "Parameter loading: threshold value", X, X,
              [_cpp("E2: parameters of measured values")], [_py(f"{_PARAM}.test_refused_reports_value_in_operation")]),
        Entry("function.param_smoothing", "Parameter loading: smoothing factor", X, X,
              [_cpp("E2: parameters of measured values")], [_py(f"{_PARAM}.test_refused_reports_value_in_operation")],
              note="stored and reported; smoothing is up to the application"),
        Entry("function.param_low", "Parameter loading: low limit for transmission of measured values", X, X,
              [_cpp("E2: parameters of measured values"),
               _cpp("E4: background scan, change-driven reports, double transmission")],
              [_py(f"{_PARAM}.test_refused_reports_value_in_operation")]),
        Entry("function.param_high", "Parameter loading: high limit for transmission of measured values", X, X,
              [_py("test_pyi_parameter.ParameterInformationTest.test_classes"),
               _cpp("E4: background scan, change-driven reports, double transmission")],
              [_py(f"{_PARAM}.test_refused_reports_value_in_operation")]),
        Entry("function.param_activation", "Parameter activation: act/deact of persistent cyclic or periodic "
              "transmission of the addressed object", X, X, [_py(f"{_PAC}.test_reporting_stops_and_starts")],
              [_py(f"{_PAC}.test_refused")], note="QPA 1 and 2 are refused"),
        Entry("function.test", "Test procedure", X, X,
              [_py("test_pyi_test_command.TestCommandLoopbackTest.test_known_station")],
              [_py("test_pyi_test_command.TestCommandLoopbackTest.test_unknown_station_is_refused")],
              note="C_TS_TA_1; the test command without time tag is excluded by 104"),
        Entry("function.file_monitor_transparent", "File transfer in monitor direction: transparent file", X, X,
              [_cpp("F1: file download in monitor direction"), _py(f"{_FILE}.test_read_files")],
              [_py(f"{_FILE}.test_read_refused_and_limit"), _py(f"{_FILE}.test_read_timeout")],
              note="behind Server.file_transfer_enabled, default False"),
        Entry("function.file_disturbance", "File transfer in monitor direction: transmission of disturbance data of "
              "protection equipment", X, X, [_py(f"{_INTEROP}.FileKindTest.test_structured_kinds")],
              [_py(f"{_FILE}.test_read_refused_and_limit")],
              note="moved as bytes, the contents are built by the application"),
        Entry("function.file_events", "File transfer in monitor direction: transmission of sequences of events", X, X,
              [_py(f"{_INTEROP}.FileKindTest.test_structured_kinds")], [_py(f"{_FILE}.test_read_refused_and_limit")],
              note="moved as bytes, the contents are built by the application"),
        Entry("function.file_analogue", "File transfer in monitor direction: transmission of sequences of recorded "
              "analogue values", X, X, [_py(f"{_INTEROP}.FileKindTest.test_structured_kinds")],
              [_py(f"{_FILE}.test_read_refused_and_limit")],
              note="moved as bytes, the contents are built by the application"),
        Entry("function.file_control_transparent", "File transfer in control direction: transparent file", X, X,
              [_cpp("F1: file upload in control direction"), _py(f"{_FILE}.test_write_files")],
              [_cpp("F1: file upload in control direction")],
              note="the upload test also refuses a wrong checksum and an oversized file"),
        Entry("function.background", "Background scan", X, X,
              [_py(f"{_REPORT}.ReportingLoopbackTest.test_background_scan")],
              [_py(f"{_REPORT}.ReportingOptionsTest.test_defaults_and_validation")], note="Station.background_scan_ms"),
        Entry("function.delay_acquisition", "Acquisition of transmission delay", BLACK, BLACK,
              note="excluded by IEC 60870-5-104 (7.6)"),
    ]),
    ("9.6", "Definition of time outs, k and w, port", [
        Entry("parameter.t0", f"t0 = {TIMEOUTS['t0']} s: time-out of connection establishment", X, X,
              [_py(f"{_INTEROP}.TableTest.test_defaults"), _cpp("A6: IEC 60870-5-104 defaults and t2 < t1")],
              [_py(f"{_INTEROP}.TableTest.test_ranges"), _cpp("ProtocolParameters: timeouts are range checked")]),
        Entry("parameter.t1", f"t1 = {TIMEOUTS['t1']} s: time-out of send or test APDUs", X, X,
              [_py(f"{_INTEROP}.TableTest.test_defaults")], [_py(f"{_INTEROP}.TableTest.test_ranges")]),
        Entry("parameter.t2", f"t2 = {TIMEOUTS['t2']} s: time-out for acknowledges in case of no data messages, "
              "t2 < t1", X, X, [_py(f"{_INTEROP}.TableTest.test_defaults")],
              [_py(f"{_INTEROP}.TableTest.test_ranges")]),
        Entry("parameter.t3", f"t3 = {TIMEOUTS['t3']} s: time-out for sending test frames in case of a long idle "
              "state", X, X, [_py(f"{_INTEROP}.TableTest.test_defaults")],
              [_cpp("ProtocolParameters: timeouts are range checked")]),
        Entry("parameter.k", f"k = {WINDOWS['k']} APDUs: maximum difference receive sequence number to send state "
              "variable", X, X, [_py(f"{_INTEROP}.TableTest.test_defaults"),
                                  _cpp("G3: transmit buffer full after k unacknowledged I frames")],
              [_cpp("ProtocolParameters: window sizes are range checked")]),
        Entry("parameter.w", f"w = {WINDOWS['w']} APDUs: latest acknowledge after receiving w I format APDUs", X, X,
              [_py(f"{_INTEROP}.TableTest.test_defaults")], [_cpp("ProtocolParameters: window sizes are range checked")]),
        Entry("parameter.port", f"Port number {PORT}", X, X, [_py(f"{_INTEROP}.TableTest.test_defaults")],
              [_cpp("L12: Server validates the bind address and port")], note="the default, any port can be set"),
        Entry("parameter.redundancy_server", "Redundant connections: number N of connections in a redundancy group "
              "(server)", X, NO, [_cpp("G1: only the started connection of a group carries user data"),
                                   _cpp("G1: multiple redundancy groups by client address")],
              [_cpp("G1: redundancy group configuration"),
               _cpp("G1: user data on a stopped connection is not processed")],
              note="Server(mode=...), N up to max_connections"),
        Entry("parameter.redundancy_client", "Redundant connections: number N of connections in a redundancy group "
              "(client)", NO, X, [_cpp("G2: one started connection, switch-over on connection loss"),
                                   _cpp("G2: manual switch-over with activate")],
              [_cpp("G2: redundancy group configuration")], note="Client.add_redundancy_group, N >= 2"),
    ]),
])

_MARK = {X: "X", NO: "", BLACK: "—"}


def _evidence(entry: Entry) -> str:
    def refs(items: list[str]) -> str:
        return ", ".join(f"``{ref}``" for ref in items)

    if not entry.supported:
        return ""
    negative = refs(entry.negative) if entry.negative else f"none, {entry.no_negative}"
    return f"positive: {refs(entry.positive)}; negative: {negative}"


def _table(rows: list[list[str]], header: list[str], widths: str) -> list[str]:
    out = [".. list-table::", "   :header-rows: 1", f"   :widths: {widths}", ""]
    for row in [header] + rows:
        out.append(f"   * - {row[0]}")
        out.extend(f"     - {cell}" if cell else "     -" for cell in row[1:])
    out.append("")
    return out


def render_rst() -> str:
    lines = [
        ".. _interoperability:",
        "",
        "Interoperability",
        "################",
        "",
        "This is the interoperability list of IEC 60870-5-104 clause 9 for c104 |version|, as server (controlled "
        "station) and as client (controlling station). It is generated from ``tests/interoperability.py``, which "
        "``tests/test_interoperability.py`` also checks: every supported entry names a passing positive and negative "
        "test.",
        "",
        "Marks: **X** used as standardized; empty: not used; —: not selectable in IEC 60870-5-104 or not "
        "applicable to TCP/IP. c104 never uses the reverse direction (marks R and B). Evidence names Python tests "
        "(``py:module.Class.test``) and C++ Catch2 test cases (``cpp:name``) in ``tests/``.",
        "",
        "The tests are derived from IEC 60870-5-101 and IEC 60870-5-104; IEC 60870-5-604 (conformance test cases) "
        "was not available.",
        "",
    ]
    for number, title, items in SECTIONS:
        heading = f"{number} {title}"
        lines += [heading, "=" * len(heading), ""]
        rows = [[e.text, _MARK[e.server], _MARK[e.client], _evidence(e), e.note] for e in items]
        lines += _table(rows, ["Function", "Server", "Client", "Evidence", "Note"], "30 7 7 36 20")

    heading = "9.5 Selection of standard ASDUs"
    lines += [heading, "=" * len(heading), ""]
    rows = [[e.text, _MARK[e.server], _MARK[e.client], _evidence(e), e.note] for e in _type_entries()]
    lines += _table(rows, ["Type identification", "Server", "Client", "Evidence", "Note"], "30 7 7 36 20")
    lines += [
        "A server sends the types of monitor direction and confirms the types of control direction; a client sends "
        "the types of control direction and receives the types of monitor direction.",
        "",
    ]

    heading = "9.5 Assignment of causes of transmission to type identifications"
    lines += [heading, "=" * len(heading), ""]
    rows = []
    for name, spec in TYPES.items():
        if spec["supported"]:
            rows.append([f"<{spec['id']}> {name}"] + [X if c in spec["causes"] else "" for c in COT_COLUMNS])
    lines += _table(rows, ["Type"] + COT_COLUMNS, "16" + " 4" * len(COT_COLUMNS))
    lines += [
        "``py:test_interoperability.CauseAssignmentTest`` checks this table against ``Point.transmit`` for every "
        "type that is a point. A point with time tag reports causes 1, 2 and 20 to 36 with the type without time tag.",
        "",
    ]

    heading = "Interoperability run"
    lines += [heading, "=" * len(heading), ""]
    lines += [
        "A run against an independent implementation (another IEC 60870-5-104 stack or a test tool) is recorded "
        "here. It is pending; fill in the fields below.",
        "",
    ]
    rows = [["Implementation or tool", "pending"], ["Version", "pending"], ["Date", "pending"],
            ["c104 version and commit", "pending"]]
    for function in ("Station initialization", "Station interrogation", "Commands", "Clock synchronization",
                     "Integrated totals", "File transfer"):
        rows.append([function, "pending"])
    lines += _table(rows, ["Item", "Result"], "40 60")
    return "\n".join(lines).rstrip("\n") + "\n"


def main(argv: list[str]) -> int:
    target = pathlib.Path(__file__).resolve().parent.parent / "docs" / "source" / "interoperability.rst"
    if argv[1:] == ["--write"]:
        target.write_text(render_rst(), encoding="utf-8", newline="\n")
        print(f"written {target}")
        return 0
    sys.stdout.write(render_rst())
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
