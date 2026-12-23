.. _interoperability:

Interoperability
################

This is the interoperability list of IEC 60870-5-104 clause 9 for c104 |version|, as server (controlled station) and as client (controlling station). It is generated from ``tests/interoperability.py``, which ``tests/test_interoperability.py`` also checks: every supported entry names a passing positive and negative test.

Marks: **X** used as standardized; empty: not used; —: not selectable in IEC 60870-5-104 or not applicable to TCP/IP. c104 never uses the reverse direction (marks R and B). Evidence names Python tests (``py:module.Class.test``) and C++ Catch2 test cases (``cpp:name``) in ``tests/``.

The tests are derived from IEC 60870-5-101 and IEC 60870-5-104; IEC 60870-5-604 (conformance test cases) was not available.

9.1 System or device
====================

.. list-table::
   :header-rows: 1
   :widths: 30 7 7 36 20

   * - Function
     - Server
     - Client
     - Evidence
     - Note
   * - System definition
     -
     -
     -
     -
   * - Controlling station definition (master)
     -
     - X
     - positive: ``cpp:Loopback: handshake, interrogation, end of initialization``; negative: none, a role, there is nothing to refuse
     - c104.Client
   * - Controlled station definition (slave)
     - X
     -
     - positive: ``cpp:Loopback: handshake, interrogation, end of initialization``; negative: none, a role, there is nothing to refuse
     - c104.Server

9.2 Network configuration
=========================

.. list-table::
   :header-rows: 1
   :widths: 30 7 7 36 20

   * - Function
     - Server
     - Client
     - Evidence
     - Note
   * - Point-to-point
     - X
     - X
     - positive: ``cpp:Loopback: handshake, interrogation, end of initialization``; negative: none, a topology, there is nothing to refuse
     -
   * - Multiple point-to-point
     - X
     - X
     - positive: ``cpp:G1: multiple redundancy groups by client address``, ``py:test_pyi_client_redundancy.ClientRedundancyTest.test_switch_over``; negative: none, a topology, there is nothing to refuse
     - a server accepts several clients (max_connections), a client holds several connections
   * - Multipoint (party line), multipoint-star
     - —
     - —
     -
     - not applicable: IEC 60870-5-104 uses TCP/IP, not a serial line

9.3 Physical layer
==================

.. list-table::
   :header-rows: 1
   :widths: 30 7 7 36 20

   * - Function
     - Server
     - Client
     - Evidence
     - Note
   * - Transmission speeds of the serial interfaces (both directions)
     - —
     - —
     -
     - not applicable: IEC 60870-5-104 uses TCP/IP, not a serial line

9.4 Link layer
==============

.. list-table::
   :header-rows: 1
   :widths: 30 7 7 36 20

   * - Function
     - Server
     - Client
     - Evidence
     - Note
   * - Link transmission procedure, address field, frame length, class 2 data
     - —
     - —
     -
     - not applicable: IEC 60870-5-104 uses TCP/IP, not a serial line

9.5 Application layer
=====================

.. list-table::
   :header-rows: 1
   :widths: 30 7 7 36 20

   * - Function
     - Server
     - Client
     - Evidence
     - Note
   * - Common address of ASDU: two octets
     - X
     - X
     - positive: ``py:test_interoperability.AddressTest.test_largest_addresses``; negative: ``cpp:C7: one negative reply per rejected ASDU``, ``py:test_interoperability.TableTest.test_common_address_range``
     - one octet is not selectable in 104; a station has 1..65534, 65535 is the global address
   * - Information object address: three octets, unstructured
     - X
     - X
     - positive: ``py:test_interoperability.AddressTest.test_largest_addresses``; negative: ``cpp:DataPoint: constructor error branches``
     - one or two octets and structured addresses are not used
   * - Cause of transmission: two octets with originator address
     - X
     - X
     - positive: ``cpp:Server interrogation originator address``; negative: ``cpp:C7: one negative reply per rejected ASDU``
     - one octet is not selectable in 104; originator address 0 if not used
   * - Length of APDU: 253 octets in both directions (fixed)
     - X
     - X
     - positive: ``cpp:L2: Batch keeps 24-bit IOAs apart``; negative: none, a fixed system parameter
     - batches are split into ASDUs that fit
   * - Negative replies to unknown type (COT 44), cause (45), common address (46), information object address (47)
     - X
     - X
     - positive: ``cpp:C7: one negative reply per rejected ASDU``; negative: ``cpp:A3: read command is answered without a confirmation``
     -

9.6 Basic application functions
===============================

.. list-table::
   :header-rows: 1
   :widths: 30 7 7 36 20

   * - Function
     - Server
     - Client
     - Evidence
     - Note
   * - Station initialization
     - X
     - X
     - positive: ``py:test_pyi_initialization.InitializationLoopbackTest.test_server_announces_start``, ``py:test_pyi_initialization.InitializationLoopbackTest.test_client_reinitializes``; negative: ``py:test_pyi_initialization.InitializationLoopbackTest.test_no_announcement``
     -
   * - Cyclic data transmission
     - X
     - X
     - positive: ``py:test_pyi_cot.CauseLoopbackTest.test_periodic_cause_per_type``; negative: ``py:test_pyi_cot.TransmitCauseTest.test_report_ms_for_every_state_and_counter``
     - Point.report_ms; measured values with COT 1, states with COT 2 (101 7.2.3)
   * - Read procedure
     - X
     - X
     - positive: ``cpp:Loopback: client command transmit + read round trips``; negative: ``cpp:A3: read command is answered without a confirmation``
     -
   * - Spontaneous transmission
     - X
     - X
     - positive: ``cpp:Loopback: server spontaneous + periodic transmit to real client``, ``py:test_pyi_reporting.ReportingLoopbackTest.test_change_with_double_transmission``; negative: ``py:test_pyi_redundancy.SingleGroupLoopbackTest.test_default_mode_drops_events``, ``py:test_pyi_reporting.ReportingOptionsTest.test_defaults_and_validation``
     -
   * - Double transmission of information objects with cause of transmission spontaneous
     - X
     - X
     - positive: ``py:test_pyi_reporting.ReportingLoopbackTest.test_change_with_double_transmission``; negative: ``py:test_pyi_reporting.ReportingOptionsTest.test_defaults_and_validation``
     - Point.double_transmission for single, double, step, bitstring and measured values
   * - Station interrogation: global
     - X
     - X
     - positive: ``cpp:D2: station and group interrogation``, ``py:test_pyi_groups.GroupInterrogationLoopbackTest.test_global_interrogation_waits_for_every_station``; negative: ``cpp:SEC-16: interrogation DEACTIVATION gets a negative DEACT_CON``
     -
   * - Station interrogation: groups 1 to 16
     - X
     - X
     - positive: ``cpp:D2: station and group interrogation``, ``py:test_pyi_groups.GroupInterrogationLoopbackTest.test_group_interrogation``; negative: ``py:test_pyi_groups.GroupTest.test_validation``
     - Point.groups
   * - Clock synchronization
     - X
     - X
     - positive: ``cpp:B4: clock sync confirmation carries the clock before the sync``, ``py:test_pyi_clock_sync.ClockSyncLoopbackTest.test_date_time_in_station_timezone``; negative: ``cpp:B4: clock sync without on_clock_sync is answered negatively``
     - optional in 104 (7.6); a server refuses it without Server.on_clock_sync
   * - Clock synchronization: day of week used
     - X
     - X
     - positive: ``cpp:B1: DateTime day of week``, ``cpp:B4: StationTime encodes in the station timezone``; negative: none, an option without a refusal: switched off, the positive test shows the field cleared
     -
   * - Clock synchronization: RES1 or GEN (time tag substituted) used
     - X
     - X
     - positive: ``cpp:B4: StationTime encodes in the station timezone``; negative: none, an option without a refusal: switched off, the positive test shows the field cleared
     -
   * - Clock synchronization: SU bit (summer time) used
     - X
     - X
     - positive: ``cpp:B1: DateTime flags round trip``; negative: none, an option without a refusal: switched off, the positive test shows the field cleared
     -
   * - Direct command transmission
     - X
     - X
     - positive: ``cpp:D6: activation termination of executed commands``, ``py:test_pyi_termination.TerminationLoopbackTest.test_direct_command_completes_on_act_con_by_default``, ``py:test_interoperability.QualifierTest.test_back_to_back_commands``; negative: ``cpp:C5: forbidden double and step command states are refused``
     -
   * - Direct set point command transmission
     - X
     - X
     - positive: ``py:test_pyi_termination.TerminationLoopbackTest.test_await_activation_termination``; negative: ``py:test_interoperability.CommandTypeTest.test_C_SE_NC_1_unknown_ioa``
     -
   * - Select and execute command
     - X
     - X
     - positive: ``cpp:Server: asduHandler select-and-execute select + execute``, ``py:test_pyi_termination.TerminationLoopbackTest.test_select_and_execute_waits_for_termination``; negative: ``cpp:Server: asduHandler S&E execute without selection -> failure``
     -
   * - Select and execute set point command
     - X
     - X
     - positive: ``cpp:L15: EXECUTE must repeat the selected command``; negative: ``cpp:L15: EXECUTE must repeat the selected command``
     - the test accepts the matching EXECUTE and refuses a different one
   * - C_SE ACTTERM used
     - X
     - X
     - positive: ``py:test_pyi_termination.TerminationLoopbackTest.test_setpoint_termination_optional``; negative: ``cpp:D6: activation termination of executed commands``
     - Server.setpoint_activation_termination, Connection.await_setpoint_termination
   * - Qualifier of command: no additional definition, short pulse, long pulse, persistent output
     - X
     - X
     - positive: ``py:test_interoperability.QualifierTest.test_qualifiers``; negative: ``py:test_pyi_validation.InformationValidationTest.test_qualifier_of_command``
     - passed through; the duration of a pulse is up to the server application
   * - Supervision of maximum delay in command direction of commands and set point commands
     - X
     -
     - positive: ``cpp:D9: maximum delay of time-tagged commands``, ``py:test_pyi_command_delay.CommandDelayLoopbackTest.test_in_time``; negative: ``py:test_pyi_command_delay.CommandDelayLoopbackTest.test_late_command_is_dropped_and_reported``
     - Server.max_command_delay, default None (not supervised)
   * - Integrated totals mode A: local freeze with spontaneous transmission
     - X
     - X
     - positive: ``py:test_pyi_counter.CounterLoopbackTest.test_mode_a_local_freeze_spontaneous``; negative: ``py:test_pyi_counter.CounterPropertiesTest.test_local_freeze_and_option_validation``
     -
   * - Integrated totals mode B: local freeze with counter interrogation
     - X
     - X
     - positive: ``py:test_pyi_counter.CounterLoopbackTest.test_mode_b_local_freeze_read``; negative: ``py:test_pyi_counter.CounterPropertiesTest.test_local_freeze_and_option_validation``
     -
   * - Integrated totals mode C: freeze and transmit by counter interrogation commands
     - X
     - X
     - positive: ``py:test_pyi_counter.CounterLoopbackTest.test_mode_c_command_freeze_read``; negative: ``py:test_pyi_counter.CounterLoopbackTest.test_freeze_refused_while_option_off``
     - behind Server.counter_freeze_enabled, default False
   * - Integrated totals mode D: freeze by counter interrogation command, frozen values reported spontaneously
     - X
     - X
     - positive: ``py:test_pyi_counter.CounterLoopbackTest.test_mode_d_command_freeze_spontaneous``; negative: ``py:test_pyi_counter.CounterLoopbackTest.test_freeze_refused_while_option_off``
     - behind Server.counter_freeze_enabled, default False
   * - Counter read
     - X
     - X
     - positive: ``py:test_pyi_counter.CounterLoopbackTest.test_global_read``; negative: ``cpp:SEC-15: unsupported counter interrogation qualifiers are refused``
     -
   * - Counter freeze without reset
     - X
     - X
     - positive: ``py:test_pyi_counter.CounterLoopbackTest.test_mode_c_command_freeze_read``; negative: ``py:test_pyi_counter.CounterLoopbackTest.test_freeze_refused_while_option_off``
     -
   * - Counter freeze with reset
     - X
     - X
     - positive: ``py:test_pyi_counter.CounterLoopbackTest.test_freeze_persists_across_reads_and_masters``; negative: ``py:test_pyi_counter.CounterLoopbackTest.test_freeze_refused_while_option_off``
     -
   * - Counter reset
     - X
     - X
     - positive: ``py:test_pyi_counter.CounterLoopbackTest.test_reset_only``; negative: ``py:test_pyi_counter.CounterLoopbackTest.test_freeze_refused_while_option_off``
     -
   * - General request counter
     - X
     - X
     - positive: ``py:test_pyi_counter.CounterLoopbackTest.test_global_read``; negative: ``cpp:SEC-15: unsupported counter interrogation qualifiers are refused``
     -
   * - Request counter group 1 to 4
     - X
     - X
     - positive: ``py:test_pyi_counter.CounterLoopbackTest.test_group_read``, ``cpp:SEC-15: unsupported counter interrogation qualifiers are refused``; negative: ``cpp:SEC-15: unsupported counter interrogation qualifiers are refused``
     -
   * - Parameter loading: threshold value
     - X
     - X
     - positive: ``cpp:E2: parameters of measured values``; negative: ``py:test_pyi_parameter.ParameterLoopbackTest.test_refused_reports_value_in_operation``
     -
   * - Parameter loading: smoothing factor
     - X
     - X
     - positive: ``cpp:E2: parameters of measured values``; negative: ``py:test_pyi_parameter.ParameterLoopbackTest.test_refused_reports_value_in_operation``
     - stored and reported; smoothing is up to the application
   * - Parameter loading: low limit for transmission of measured values
     - X
     - X
     - positive: ``cpp:E2: parameters of measured values``, ``cpp:E4: background scan, change-driven reports, double transmission``; negative: ``py:test_pyi_parameter.ParameterLoopbackTest.test_refused_reports_value_in_operation``
     -
   * - Parameter loading: high limit for transmission of measured values
     - X
     - X
     - positive: ``py:test_pyi_parameter.ParameterInformationTest.test_classes``, ``cpp:E4: background scan, change-driven reports, double transmission``; negative: ``py:test_pyi_parameter.ParameterLoopbackTest.test_refused_reports_value_in_operation``
     -
   * - Parameter activation: act/deact of persistent cyclic or periodic transmission of the addressed object
     - X
     - X
     - positive: ``py:test_pyi_parameter_activation.ParameterActivationTest.test_reporting_stops_and_starts``; negative: ``py:test_pyi_parameter_activation.ParameterActivationTest.test_refused``
     - QPA 1 and 2 are refused
   * - Test procedure
     - X
     - X
     - positive: ``py:test_pyi_test_command.TestCommandLoopbackTest.test_known_station``; negative: ``py:test_pyi_test_command.TestCommandLoopbackTest.test_unknown_station_is_refused``
     - C_TS_TA_1; the test command without time tag is excluded by 104
   * - File transfer in monitor direction: transparent file
     - X
     - X
     - positive: ``cpp:F1: file download in monitor direction``, ``py:test_pyi_file_transfer.FileTransferTest.test_read_files``; negative: ``py:test_pyi_file_transfer.FileTransferTest.test_read_refused_and_limit``, ``py:test_pyi_file_transfer.FileTransferTest.test_read_timeout``
     - behind Server.file_transfer_enabled, default False
   * - File transfer in monitor direction: transmission of disturbance data of protection equipment
     - X
     - X
     - positive: ``py:test_interoperability.FileKindTest.test_structured_kinds``; negative: ``py:test_pyi_file_transfer.FileTransferTest.test_read_refused_and_limit``
     - moved as bytes, the contents are built by the application
   * - File transfer in monitor direction: transmission of sequences of events
     - X
     - X
     - positive: ``py:test_interoperability.FileKindTest.test_structured_kinds``; negative: ``py:test_pyi_file_transfer.FileTransferTest.test_read_refused_and_limit``
     - moved as bytes, the contents are built by the application
   * - File transfer in monitor direction: transmission of sequences of recorded analogue values
     - X
     - X
     - positive: ``py:test_interoperability.FileKindTest.test_structured_kinds``; negative: ``py:test_pyi_file_transfer.FileTransferTest.test_read_refused_and_limit``
     - moved as bytes, the contents are built by the application
   * - File transfer in control direction: transparent file
     - X
     - X
     - positive: ``cpp:F1: file upload in control direction``, ``py:test_pyi_file_transfer.FileTransferTest.test_write_files``; negative: ``cpp:F1: file upload in control direction``
     - the upload test also refuses a wrong checksum and an oversized file
   * - Background scan
     - X
     - X
     - positive: ``py:test_pyi_reporting.ReportingLoopbackTest.test_background_scan``; negative: ``py:test_pyi_reporting.ReportingOptionsTest.test_defaults_and_validation``
     - Station.background_scan_ms
   * - Acquisition of transmission delay
     - —
     - —
     -
     - excluded by IEC 60870-5-104 (7.6)

9.6 Definition of time outs, k and w, port
==========================================

.. list-table::
   :header-rows: 1
   :widths: 30 7 7 36 20

   * - Function
     - Server
     - Client
     - Evidence
     - Note
   * - t0 = 30 s: time-out of connection establishment
     - X
     - X
     - positive: ``py:test_interoperability.TableTest.test_defaults``, ``cpp:A6: IEC 60870-5-104 defaults and t2 < t1``; negative: ``py:test_interoperability.TableTest.test_ranges``, ``cpp:ProtocolParameters: timeouts are range checked``
     -
   * - t1 = 15 s: time-out of send or test APDUs
     - X
     - X
     - positive: ``py:test_interoperability.TableTest.test_defaults``; negative: ``py:test_interoperability.TableTest.test_ranges``
     -
   * - t2 = 10 s: time-out for acknowledges in case of no data messages, t2 < t1
     - X
     - X
     - positive: ``py:test_interoperability.TableTest.test_defaults``; negative: ``py:test_interoperability.TableTest.test_ranges``
     -
   * - t3 = 20 s: time-out for sending test frames in case of a long idle state
     - X
     - X
     - positive: ``py:test_interoperability.TableTest.test_defaults``; negative: ``cpp:ProtocolParameters: timeouts are range checked``
     -
   * - k = 12 APDUs: maximum difference receive sequence number to send state variable
     - X
     - X
     - positive: ``py:test_interoperability.TableTest.test_defaults``, ``cpp:G3: transmit buffer full after k unacknowledged I frames``; negative: ``cpp:ProtocolParameters: window sizes are range checked``
     -
   * - w = 8 APDUs: latest acknowledge after receiving w I format APDUs
     - X
     - X
     - positive: ``py:test_interoperability.TableTest.test_defaults``; negative: ``cpp:ProtocolParameters: window sizes are range checked``
     -
   * - Port number 2404
     - X
     - X
     - positive: ``py:test_interoperability.TableTest.test_defaults``; negative: ``cpp:L12: Server validates the bind address and port``
     - the default, any port can be set
   * - Redundant connections: number N of connections in a redundancy group (server)
     - X
     -
     - positive: ``cpp:G1: only the started connection of a group carries user data``, ``cpp:G1: multiple redundancy groups by client address``; negative: ``cpp:G1: redundancy group configuration``, ``cpp:G1: user data on a stopped connection is not processed``
     - Server(mode=...), N up to max_connections
   * - Redundant connections: number N of connections in a redundancy group (client)
     -
     - X
     - positive: ``cpp:G2: one started connection, switch-over on connection loss``, ``cpp:G2: manual switch-over with activate``; negative: ``cpp:G2: redundancy group configuration``
     - Client.add_redundancy_group, N >= 2

9.5 Selection of standard ASDUs
===============================

.. list-table::
   :header-rows: 1
   :widths: 30 7 7 36 20

   * - Type identification
     - Server
     - Client
     - Evidence
     - Note
   * - <1> single-point information (M_SP_NA_1)
     - X
     - X
     - positive: ``py:test_interoperability.MonitorTypeTest.test_M_SP_NA_1``; negative: ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <2> single-point information with time tag (CP24Time2a) (M_SP_TA_1)
     - —
     - —
     -
     - excluded by IEC 60870-5-104
   * - <3> double-point information (M_DP_NA_1)
     - X
     - X
     - positive: ``py:test_interoperability.MonitorTypeTest.test_M_DP_NA_1``; negative: ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <4> double-point information with time tag (CP24Time2a) (M_DP_TA_1)
     - —
     - —
     -
     - excluded by IEC 60870-5-104
   * - <5> step position information (M_ST_NA_1)
     - X
     - X
     - positive: ``py:test_interoperability.MonitorTypeTest.test_M_ST_NA_1``; negative: ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <6> step position information with time tag (CP24Time2a) (M_ST_TA_1)
     - —
     - —
     -
     - excluded by IEC 60870-5-104
   * - <7> bitstring of 32 bit (M_BO_NA_1)
     - X
     - X
     - positive: ``py:test_interoperability.MonitorTypeTest.test_M_BO_NA_1``; negative: ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <8> bitstring of 32 bit with time tag (CP24Time2a) (M_BO_TA_1)
     - —
     - —
     -
     - excluded by IEC 60870-5-104
   * - <9> measured value, normalized value (M_ME_NA_1)
     - X
     - X
     - positive: ``py:test_interoperability.MonitorTypeTest.test_M_ME_NA_1``; negative: ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <10> measured value, normalized value with time tag (CP24Time2a) (M_ME_TA_1)
     - —
     - —
     -
     - excluded by IEC 60870-5-104
   * - <11> measured value, scaled value (M_ME_NB_1)
     - X
     - X
     - positive: ``py:test_interoperability.MonitorTypeTest.test_M_ME_NB_1``; negative: ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <12> measured value, scaled value with time tag (CP24Time2a) (M_ME_TB_1)
     - —
     - —
     -
     - excluded by IEC 60870-5-104
   * - <13> measured value, short floating point value (M_ME_NC_1)
     - X
     - X
     - positive: ``py:test_interoperability.MonitorTypeTest.test_M_ME_NC_1``; negative: ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <14> measured value, short floating point value with time tag (CP24Time2a) (M_ME_TC_1)
     - —
     - —
     -
     - excluded by IEC 60870-5-104
   * - <15> integrated totals (M_IT_NA_1)
     - X
     - X
     - positive: ``py:test_interoperability.MonitorTypeTest.test_M_IT_NA_1``; negative: ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <16> integrated totals with time tag (CP24Time2a) (M_IT_TA_1)
     - —
     - —
     -
     - excluded by IEC 60870-5-104
   * - <17> event of protection equipment with time tag (CP24Time2a) (M_EP_TA_1)
     - —
     - —
     -
     - excluded by IEC 60870-5-104
   * - <18> packed start events of protection equipment with time tag (CP24Time2a) (M_EP_TB_1)
     - —
     - —
     -
     - excluded by IEC 60870-5-104
   * - <19> packed output circuit information of protection equipment with time tag (CP24Time2a) (M_EP_TC_1)
     - —
     - —
     -
     - excluded by IEC 60870-5-104
   * - <20> packed single-point information with status change detection (M_PS_NA_1)
     - X
     - X
     - positive: ``py:test_interoperability.MonitorTypeTest.test_M_PS_NA_1``; negative: ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <21> measured value, normalized value without quality descriptor (M_ME_ND_1)
     - X
     - X
     - positive: ``py:test_interoperability.MonitorTypeTest.test_M_ME_ND_1``; negative: ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <30> single-point information with time tag CP56Time2a (M_SP_TB_1)
     - X
     - X
     - positive: ``py:test_interoperability.MonitorTypeTest.test_M_SP_TB_1``; negative: ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <31> double-point information with time tag CP56Time2a (M_DP_TB_1)
     - X
     - X
     - positive: ``py:test_interoperability.MonitorTypeTest.test_M_DP_TB_1``; negative: ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <32> step position information with time tag CP56Time2a (M_ST_TB_1)
     - X
     - X
     - positive: ``py:test_interoperability.MonitorTypeTest.test_M_ST_TB_1``; negative: ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <33> bitstring of 32 bit with time tag CP56Time2a (M_BO_TB_1)
     - X
     - X
     - positive: ``py:test_interoperability.MonitorTypeTest.test_M_BO_TB_1``; negative: ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <34> measured value, normalized value with time tag CP56Time2a (M_ME_TD_1)
     - X
     - X
     - positive: ``py:test_interoperability.MonitorTypeTest.test_M_ME_TD_1``; negative: ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <35> measured value, scaled value with time tag CP56Time2a (M_ME_TE_1)
     - X
     - X
     - positive: ``py:test_interoperability.MonitorTypeTest.test_M_ME_TE_1``; negative: ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <36> measured value, short floating point value with time tag CP56Time2a (M_ME_TF_1)
     - X
     - X
     - positive: ``py:test_interoperability.MonitorTypeTest.test_M_ME_TF_1``; negative: ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <37> integrated totals with time tag CP56Time2a (M_IT_TB_1)
     - X
     - X
     - positive: ``py:test_interoperability.MonitorTypeTest.test_M_IT_TB_1``; negative: ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <38> event of protection equipment with time tag CP56Time2a (M_EP_TD_1)
     - X
     - X
     - positive: ``py:test_interoperability.MonitorTypeTest.test_M_EP_TD_1``; negative: ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <39> packed start events of protection equipment with time tag CP56Time2a (M_EP_TE_1)
     - X
     - X
     - positive: ``py:test_interoperability.MonitorTypeTest.test_M_EP_TE_1``; negative: ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <40> packed output circuit information of protection equipment with time tag CP56Time2a (M_EP_TF_1)
     - X
     - X
     - positive: ``py:test_interoperability.MonitorTypeTest.test_M_EP_TF_1``; negative: ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <45> single command (C_SC_NA_1)
     - X
     - X
     - positive: ``py:test_interoperability.CommandTypeTest.test_C_SC_NA_1``; negative: ``py:test_interoperability.CommandTypeTest.test_C_SC_NA_1_unknown_ioa``
     -
   * - <46> double command (C_DC_NA_1)
     - X
     - X
     - positive: ``py:test_interoperability.CommandTypeTest.test_C_DC_NA_1``; negative: ``py:test_interoperability.CommandTypeTest.test_C_DC_NA_1_unknown_ioa``
     -
   * - <47> regulating step command (C_RC_NA_1)
     - X
     - X
     - positive: ``py:test_interoperability.CommandTypeTest.test_C_RC_NA_1``; negative: ``py:test_interoperability.CommandTypeTest.test_C_RC_NA_1_unknown_ioa``
     -
   * - <48> set point command, normalized value (C_SE_NA_1)
     - X
     - X
     - positive: ``py:test_interoperability.CommandTypeTest.test_C_SE_NA_1``; negative: ``py:test_interoperability.CommandTypeTest.test_C_SE_NA_1_unknown_ioa``
     -
   * - <49> set point command, scaled value (C_SE_NB_1)
     - X
     - X
     - positive: ``py:test_interoperability.CommandTypeTest.test_C_SE_NB_1``; negative: ``py:test_interoperability.CommandTypeTest.test_C_SE_NB_1_unknown_ioa``
     -
   * - <50> set point command, short floating point value (C_SE_NC_1)
     - X
     - X
     - positive: ``py:test_interoperability.CommandTypeTest.test_C_SE_NC_1``; negative: ``py:test_interoperability.CommandTypeTest.test_C_SE_NC_1_unknown_ioa``
     -
   * - <51> bitstring of 32 bit (C_BO_NA_1)
     - X
     - X
     - positive: ``py:test_interoperability.CommandTypeTest.test_C_BO_NA_1``; negative: ``py:test_interoperability.CommandTypeTest.test_C_BO_NA_1_unknown_ioa``
     -
   * - <58> single command with time tag CP56Time2a (C_SC_TA_1)
     - X
     - X
     - positive: ``py:test_interoperability.CommandTypeTest.test_C_SC_TA_1``; negative: ``py:test_interoperability.CommandTypeTest.test_C_SC_TA_1_unknown_ioa``
     -
   * - <59> double command with time tag CP56Time2a (C_DC_TA_1)
     - X
     - X
     - positive: ``py:test_interoperability.CommandTypeTest.test_C_DC_TA_1``; negative: ``py:test_interoperability.CommandTypeTest.test_C_DC_TA_1_unknown_ioa``
     -
   * - <60> regulating step command with time tag CP56Time2a (C_RC_TA_1)
     - X
     - X
     - positive: ``py:test_interoperability.CommandTypeTest.test_C_RC_TA_1``; negative: ``py:test_interoperability.CommandTypeTest.test_C_RC_TA_1_unknown_ioa``
     -
   * - <61> set point command, normalized value with time tag CP56Time2a (C_SE_TA_1)
     - X
     - X
     - positive: ``py:test_interoperability.CommandTypeTest.test_C_SE_TA_1``; negative: ``py:test_interoperability.CommandTypeTest.test_C_SE_TA_1_unknown_ioa``
     -
   * - <62> set point command, scaled value with time tag CP56Time2a (C_SE_TB_1)
     - X
     - X
     - positive: ``py:test_interoperability.CommandTypeTest.test_C_SE_TB_1``; negative: ``py:test_interoperability.CommandTypeTest.test_C_SE_TB_1_unknown_ioa``
     -
   * - <63> set point command, short floating point value with time tag CP56Time2a (C_SE_TC_1)
     - X
     - X
     - positive: ``py:test_interoperability.CommandTypeTest.test_C_SE_TC_1``; negative: ``py:test_interoperability.CommandTypeTest.test_C_SE_TC_1_unknown_ioa``
     -
   * - <64> bitstring of 32 bit with time tag CP56Time2a (C_BO_TA_1)
     - X
     - X
     - positive: ``py:test_interoperability.CommandTypeTest.test_C_BO_TA_1``; negative: ``py:test_interoperability.CommandTypeTest.test_C_BO_TA_1_unknown_ioa``
     -
   * - <70> end of initialization (M_EI_NA_1)
     - X
     - X
     - positive: ``py:test_pyi_initialization.InitializationLoopbackTest.test_server_announces_start``; negative: ``py:test_pyi_initialization.InitializationLoopbackTest.test_no_announcement``
     -
   * - <100> interrogation command (C_IC_NA_1)
     - X
     - X
     - positive: ``py:test_pyi_groups.GroupInterrogationLoopbackTest.test_global_interrogation_waits_for_every_station``; negative: ``cpp:SEC-16: interrogation DEACTIVATION gets a negative DEACT_CON``
     -
   * - <101> counter interrogation command (C_CI_NA_1)
     - X
     - X
     - positive: ``py:test_pyi_counter.CounterLoopbackTest.test_global_read``; negative: ``cpp:SEC-15: unsupported counter interrogation qualifiers are refused``
     -
   * - <102> read command (C_RD_NA_1)
     - X
     - X
     - positive: ``cpp:Loopback: client command transmit + read round trips``; negative: ``cpp:A3: read command is answered without a confirmation``
     -
   * - <103> clock synchronization command (C_CS_NA_1)
     - X
     - X
     - positive: ``cpp:B4: clock sync confirmation carries the clock before the sync``; negative: ``cpp:B4: clock sync without on_clock_sync is answered negatively``
     -
   * - <104> test command (C_TS_NA_1)
     - —
     - —
     -
     - excluded by IEC 60870-5-104
   * - <105> reset process command (C_RP_NA_1)
     - X
     - X
     - positive: ``py:test_pyi_reset.ResetProcessLoopbackTest.test_general_reset_closes_and_announces``; negative: ``py:test_pyi_reset.ResetProcessLoopbackTest.test_no_callback_refused``
     -
   * - <106> delay acquisition command (C_CD_NA_1)
     - —
     - —
     -
     - excluded by IEC 60870-5-104
   * - <107> test command with time tag CP56Time2a (C_TS_TA_1)
     - X
     - X
     - positive: ``py:test_pyi_test_command.TestCommandLoopbackTest.test_known_station``; negative: ``py:test_pyi_test_command.TestCommandLoopbackTest.test_unknown_station_is_refused``
     -
   * - <110> parameter of measured values, normalized value (P_ME_NA_1)
     - X
     - X
     - positive: ``cpp:E2: parameters of measured values``, ``py:test_pyi_parameter.ParameterLoopbackTest.test_accepted``; negative: ``py:test_pyi_parameter.ParameterLoopbackTest.test_refused_reports_value_in_operation``, ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <111> parameter of measured values, scaled value (P_ME_NB_1)
     - X
     - X
     - positive: ``cpp:E2: parameters of measured values``, ``py:test_pyi_parameter.ParameterLoopbackTest.test_accepted``; negative: ``py:test_pyi_parameter.ParameterLoopbackTest.test_refused_reports_value_in_operation``, ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <112> parameter of measured values, short floating point value (P_ME_NC_1)
     - X
     - X
     - positive: ``cpp:E2: parameters of measured values``, ``py:test_pyi_parameter.ParameterLoopbackTest.test_accepted``; negative: ``py:test_pyi_parameter.ParameterLoopbackTest.test_refused_reports_value_in_operation``, ``py:test_interoperability.CauseAssignmentTest.test_server``
     -
   * - <113> parameter activation (P_AC_NA_1)
     - X
     - X
     - positive: ``py:test_pyi_parameter_activation.ParameterActivationTest.test_reporting_stops_and_starts``; negative: ``py:test_pyi_parameter_activation.ParameterActivationTest.test_refused``
     -
   * - <120> file ready (F_FR_NA_1)
     - X
     - X
     - positive: ``cpp:F1: file download in monitor direction``, ``cpp:F1: file upload in control direction``; negative: ``cpp:F1: file transfer disabled by default``, ``py:test_pyi_file_transfer.FileTransferTest.test_read_refused_and_limit``
     -
   * - <121> section ready (F_SR_NA_1)
     - X
     - X
     - positive: ``cpp:F1: file download in monitor direction``, ``cpp:F1: file upload in control direction``; negative: ``cpp:F1: file transfer disabled by default``, ``py:test_pyi_file_transfer.FileTransferTest.test_read_refused_and_limit``
     -
   * - <122> call directory, select file, call file, call section (F_SC_NA_1)
     - X
     - X
     - positive: ``cpp:F1: file download in monitor direction``, ``cpp:F1: file upload in control direction``; negative: ``cpp:F1: file transfer disabled by default``, ``py:test_pyi_file_transfer.FileTransferTest.test_read_refused_and_limit``
     -
   * - <123> last section, last segment (F_LS_NA_1)
     - X
     - X
     - positive: ``cpp:F1: file download in monitor direction``, ``cpp:F1: file upload in control direction``; negative: ``cpp:F1: file transfer disabled by default``, ``py:test_pyi_file_transfer.FileTransferTest.test_read_refused_and_limit``
     -
   * - <124> ack file, ack section (F_AF_NA_1)
     - X
     - X
     - positive: ``cpp:F1: file download in monitor direction``, ``cpp:F1: file upload in control direction``; negative: ``cpp:F1: file transfer disabled by default``, ``py:test_pyi_file_transfer.FileTransferTest.test_read_refused_and_limit``
     -
   * - <125> segment (F_SG_NA_1)
     - X
     - X
     - positive: ``cpp:F1: file download in monitor direction``, ``cpp:F1: file upload in control direction``; negative: ``cpp:F1: file transfer disabled by default``, ``py:test_pyi_file_transfer.FileTransferTest.test_read_refused_and_limit``
     -
   * - <126> directory (F_DR_TA_1)
     - X
     - X
     - positive: ``cpp:F1: directory, supervision time, closed connection``, ``py:test_pyi_file_transfer.FileTransferTest.test_directory_delete_query``; negative: ``cpp:F1: file transfer disabled by default``
     -
   * - <127> QueryLog, request archive file (F_SC_NB_1)
     - X
     - X
     - positive: ``py:test_pyi_file_transfer.FileTransferTest.test_directory_delete_query``; negative: ``py:test_interoperability.FileKindTest.test_query_log_refused``
     -

A server sends the types of monitor direction and confirms the types of control direction; a client sends the types of control direction and receives the types of monitor direction.

9.5 Assignment of causes of transmission to type identifications
================================================================

.. list-table::
   :header-rows: 1
   :widths: 16 4 4 4 4 4 4 4 4 4 4 4 4 4 4 4 4 4 4 4

   * - Type
     - 1
     - 2
     - 3
     - 4
     - 5
     - 6
     - 7
     - 8
     - 9
     - 10
     - 11
     - 12
     - 13
     - 20..36
     - 37..41
     - 44
     - 45
     - 46
     - 47
   * - <1> M_SP_NA_1
     -
     - X
     - X
     -
     - X
     -
     -
     -
     -
     -
     - X
     - X
     -
     - X
     -
     -
     -
     -
     -
   * - <3> M_DP_NA_1
     -
     - X
     - X
     -
     - X
     -
     -
     -
     -
     -
     - X
     - X
     -
     - X
     -
     -
     -
     -
     -
   * - <5> M_ST_NA_1
     -
     - X
     - X
     -
     - X
     -
     -
     -
     -
     -
     - X
     - X
     -
     - X
     -
     -
     -
     -
     -
   * - <7> M_BO_NA_1
     -
     - X
     - X
     -
     - X
     -
     -
     -
     -
     -
     -
     -
     -
     - X
     -
     -
     -
     -
     -
   * - <9> M_ME_NA_1
     - X
     - X
     - X
     -
     - X
     -
     -
     -
     -
     -
     -
     -
     -
     - X
     -
     -
     -
     -
     -
   * - <11> M_ME_NB_1
     - X
     - X
     - X
     -
     - X
     -
     -
     -
     -
     -
     -
     -
     -
     - X
     -
     -
     -
     -
     -
   * - <13> M_ME_NC_1
     - X
     - X
     - X
     -
     - X
     -
     -
     -
     -
     -
     -
     -
     -
     - X
     -
     -
     -
     -
     -
   * - <15> M_IT_NA_1
     -
     -
     - X
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     - X
     -
     -
     -
     -
   * - <20> M_PS_NA_1
     -
     - X
     - X
     -
     - X
     -
     -
     -
     -
     -
     -
     -
     -
     - X
     -
     -
     -
     -
     -
   * - <21> M_ME_ND_1
     - X
     - X
     - X
     -
     - X
     -
     -
     -
     -
     -
     -
     -
     -
     - X
     -
     -
     -
     -
     -
   * - <30> M_SP_TB_1
     -
     -
     - X
     -
     - X
     -
     -
     -
     -
     -
     - X
     - X
     -
     -
     -
     -
     -
     -
     -
   * - <31> M_DP_TB_1
     -
     -
     - X
     -
     - X
     -
     -
     -
     -
     -
     - X
     - X
     -
     -
     -
     -
     -
     -
     -
   * - <32> M_ST_TB_1
     -
     -
     - X
     -
     - X
     -
     -
     -
     -
     -
     - X
     - X
     -
     -
     -
     -
     -
     -
     -
   * - <33> M_BO_TB_1
     -
     -
     - X
     -
     - X
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
   * - <34> M_ME_TD_1
     -
     -
     - X
     -
     - X
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
   * - <35> M_ME_TE_1
     -
     -
     - X
     -
     - X
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
   * - <36> M_ME_TF_1
     -
     -
     - X
     -
     - X
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
   * - <37> M_IT_TB_1
     -
     -
     - X
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     - X
     -
     -
     -
     -
   * - <38> M_EP_TD_1
     -
     -
     - X
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
   * - <39> M_EP_TE_1
     -
     -
     - X
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
   * - <40> M_EP_TF_1
     -
     -
     - X
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
   * - <45> C_SC_NA_1
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
     - X
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
   * - <46> C_DC_NA_1
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
     - X
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
   * - <47> C_RC_NA_1
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
     - X
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
   * - <48> C_SE_NA_1
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
     - X
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
   * - <49> C_SE_NB_1
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
     - X
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
   * - <50> C_SE_NC_1
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
     - X
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
   * - <51> C_BO_NA_1
     -
     -
     -
     -
     -
     - X
     - X
     -
     -
     - X
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
   * - <58> C_SC_TA_1
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
     - X
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
   * - <59> C_DC_TA_1
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
     - X
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
   * - <60> C_RC_TA_1
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
     - X
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
   * - <61> C_SE_TA_1
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
     - X
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
   * - <62> C_SE_TB_1
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
     - X
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
   * - <63> C_SE_TC_1
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
     - X
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
   * - <64> C_BO_TA_1
     -
     -
     -
     -
     -
     - X
     - X
     -
     -
     - X
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
   * - <70> M_EI_NA_1
     -
     -
     -
     - X
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
   * - <100> C_IC_NA_1
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
     - X
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
   * - <101> C_CI_NA_1
     -
     -
     -
     -
     -
     - X
     - X
     -
     -
     - X
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
   * - <102> C_RD_NA_1
     -
     -
     -
     -
     - X
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
   * - <103> C_CS_NA_1
     -
     -
     -
     -
     -
     - X
     - X
     -
     -
     -
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
   * - <105> C_RP_NA_1
     -
     -
     -
     -
     -
     - X
     - X
     -
     -
     -
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
   * - <107> C_TS_TA_1
     -
     -
     -
     -
     -
     - X
     - X
     -
     -
     -
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
   * - <110> P_ME_NA_1
     -
     -
     -
     -
     -
     - X
     - X
     -
     -
     -
     -
     -
     -
     - X
     -
     - X
     - X
     - X
     - X
   * - <111> P_ME_NB_1
     -
     -
     -
     -
     -
     - X
     - X
     -
     -
     -
     -
     -
     -
     - X
     -
     - X
     - X
     - X
     - X
   * - <112> P_ME_NC_1
     -
     -
     -
     -
     -
     - X
     - X
     -
     -
     -
     -
     -
     -
     - X
     -
     - X
     - X
     - X
     - X
   * - <113> P_AC_NA_1
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
     -
     -
     -
     -
     -
     -
     - X
     - X
     - X
     - X
   * - <120> F_FR_NA_1
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     - X
     -
     -
     - X
     - X
     - X
     - X
   * - <121> F_SR_NA_1
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     - X
     -
     -
     - X
     - X
     - X
     - X
   * - <122> F_SC_NA_1
     -
     -
     -
     -
     - X
     -
     -
     -
     -
     -
     -
     -
     - X
     -
     -
     - X
     - X
     - X
     - X
   * - <123> F_LS_NA_1
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     - X
     -
     -
     - X
     - X
     - X
     - X
   * - <124> F_AF_NA_1
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     - X
     -
     -
     - X
     - X
     - X
     - X
   * - <125> F_SG_NA_1
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     - X
     -
     -
     - X
     - X
     - X
     - X
   * - <126> F_DR_TA_1
     -
     -
     - X
     -
     - X
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
     -
   * - <127> F_SC_NB_1
     -
     -
     - X
     -
     - X
     -
     -
     -
     -
     -
     -
     -
     - X
     -
     -
     - X
     - X
     - X
     - X

``py:test_interoperability.CauseAssignmentTest`` checks this table against ``Point.transmit`` for every type that is a point. A point with time tag reports causes 1, 2 and 20 to 36 with the type without time tag.

Interoperability run
====================

A run against an independent implementation (another IEC 60870-5-104 stack or a test tool) is recorded here. It is pending; fill in the fields below.

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - Item
     - Result
   * - Implementation or tool
     - pending
   * - Version
     - pending
   * - Date
     - pending
   * - c104 version and commit
     - pending
   * - Station initialization
     - pending
   * - Station interrogation
     - pending
   * - Commands
     - pending
   * - Clock synchronization
     - pending
   * - Integrated totals
     - pending
   * - File transfer
     - pending
