Change log
==========

v3.0.1
-------

Features
^^^^^^^^

- **c104.Type.P_AC_NA_1** names the parameter activation; **IncomingMessage.type** of such a message had no name

Changed behaviour
^^^^^^^^^^^^^^^^^

- no callback can wait for a response of the remote side any more. **Point.read**, **Point.transmit** of a command, the file transfers and the commands of **Connection** with ``wait_for_response=True`` raise ``RuntimeError`` in every callback, on whatever thread it runs. Until v3.0.0 this was possible in the callbacks that do not run on the thread of a connection (for example **Point.on_timer** and the callbacks of a server); the callback then blocked its thread until the response or the timeout, which stopped the timers and reconnects of a client or the service of a peer, and two objects whose callbacks waited for each other never returned. Send with ``wait_for_response=False`` or from another thread. See "Sending from a callback" in the documentation
- **Client.stop()** and **Server.stop()** raise ``RuntimeError`` in every callback, also in a callback of another object (until v3.0.0 only in a callback of the same object), and **Connection.connect()**, **Connection.disconnect()**, **Client.remove_connection()**, **Client.disconnect_all()** and **Client.reconnect_all()** return at once in every callback and close or open the link afterwards (until v3.0.0 only in a callback of a connection). A server callback that closed a client connection while a callback of that connection stopped the server waited forever
- a call on another client connection in a callback of a connection is handled like a call on the same connection: it is sent, closed or opened after the callback returned, and a call that waits for the response raises ``RuntimeError``; until v3.0.0 it ran at once and returned the real result. Two client connections whose callbacks sent on, disconnected or removed **each other** at the same moment waited for each other forever
- **Connection.disconnected_at** is None for a connection that was never open; until v3.0.0 it was 1970-01-01

Fixes
^^^^^^

- a call that waits for a response returns as failed as soon as the link is closed, instead of after the command timeout; **Client.stop()** during an initialization no longer waits for up to two command timeouts
- **Server.send_raw** and the close after a reset process command could reach the next peer, if lib60870 handed the connection object to it between the test and the call; the lib60870 fork numbers the peers of a connection object (``CS104_Slave_getConnectionGeneration``, ``CS104_Slave_sendMessageEx``, ``CS104_Slave_closeConnection``) and compares the number under the lock of the connection
- a parameter activation that arrived while the application assigned a new information to the point could overwrite it with the previous value
- races between threads found with the thread sanitizer and a review of all locks: the state of a client connection is changed by compare and exchange, so a **connect()** or **disconnect()** at the moment the link opens or is lost can no longer overwrite the other change (a connection could stay open after **disconnect()** or count a connection twice); the text of an information object, of a message and the debug mode are read under their lock; a station, point or connection removed while another thread uses it releases its callbacks outside the lock; **Server.start()** no longer lets another thread transmit into queues that are just created
- mbedtls is built with ``MBEDTLS_THREADING_C``: the key store, the session cache and the random number generator that all TLS connections share were used by several connection threads without a lock
- lib60870 (fork): reading and writing on one TLS connection from two threads (the connection thread reads, a transmit from another thread writes) is serialized by a lock per TLS socket; the TLS handshake of a new peer runs before the server takes the lock of its open connections, so a slow handshake no longer delays the transmits to all other peers; the flags of a server connection are no bit fields any more, because a write to one flag could undo a write of another thread to its neighbour; the queues of a server are created once and emptied on a restart instead of being created again (memory leak, and a transmit of another thread could use the old queue)
- fix ``|=``, ``&=`` and ``^=`` of the flag enums (**c104.Quality**, **c104.BinaryCounterQuality**, **c104.StartEvents**, **c104.OutputCircuits**, **c104.PackedSingle**, **c104.Debug**) changing the enum member itself: after ``q = c104.Quality.Invalid; q |= c104.Quality.Blocked`` the member ``c104.Quality.Invalid`` meant both flags in the whole process; the operators give a new value now
- the type stub ``c104/__init__.pyi`` is compared with the compiled module by ``tests/test_stub_sync.py``; it now contains the operators of the flag enums (``c104.Quality.Invalid | c104.Quality.Blocked``) and of the number classes, the conversions of all enums to and from int and the setter of **Batch.originator_address**
- a server in mode **c104.ServerMode.SINGLE_REDUNDANCY_GROUP** keeps its events over a restart, as in mode MULTIPLE_REDUNDANCY_GROUPS; they are sent on the next started connection. Until v3.0.0 every **Server.start()** emptied the event buffer (fixed in the lib60870 fork)
- **Server.queued_message_count** counts the event buffer of a server in mode MULTIPLE_REDUNDANCY_GROUPS without an added group
- example ``dump_client.py`` ended with an AttributeError
- documentation, docstrings and tutorials corrected against the code

v3.0.0
-------

Features
^^^^^^^^

- configuration files: the new module **c104.config** writes servers and clients with their settings, connections, redundancy groups, stations and points to a YAML file and creates them again from one (``save``, ``load``, ``dumps``, ``loads``; as ``dict`` with ``to_dict``, ``from_dict``). Settings with their default value are left out, a point takes one line, the value and quality of the points are written on request, a wrong file raises **c104.config.ConfigError** with the place. Callbacks and transport security are not part of a file. The YAML functions need PyYAML (``pip install c104[yaml]``). See :ref:`c104.Config` and ``examples/plant.yaml``
- read-only properties for settings that could only be given to the constructor: **Server.select_timeout_ms**, **Client.command_timeout_ms**, **Connection.init**; **Server.get_redundancy_group_clients(name)** returns the client addresses of a redundancy group
- tutorials in the documentation (:doc:`tutorials/index`), each built in steps with a script in ``examples/tutorials`` that runs on its own: first steps (server, client, callbacks, interrogation and clock synchronization at connect, lost connection), measured values and states (periodic, on change, quality and time tag, threshold parameter, batch), commands (confirm, refuse, return information, select and execute), interrogation, read and discovery, a gateway for a Modbus plant in five steps (one register, mapping table, failing plant, commands, slow plant with commands answered later), c104 in an asyncio program (calls that wait in a thread, callbacks into the event loop, a command answered by a coroutine), interrogation groups and counters (groups, counter interrogation, freeze by the server and by the client, reset, counter groups), file transfer (directory, download, upload with limits, delete, failed transfer), redundancy groups (two connections, switch-over by hand, failure, events kept without connection, several control stations), time tags (``datetime`` and ``c104.DateTime``, with or without time tag, source of the time and flags, time zone and summer time of a station, clock synchronization with supervision, commands with time tag and late commands), TLS (certificates, validation, name of the server, known partners only, version and cipher suites, TLS events), and a proxy between a control station and several outstations in four steps (ASDUs unchanged, routing and a rule, mirrored process image with a failing outstation, commands checked and answered later). ``tests/test_tutorials.py`` runs every script
- documentation for the start: a start page with a script to copy and a table of where to go next, learning paths by goal in :doc:`tutorials/index`, :doc:`troubleshooting` (debug output, frames on the wire, the usual problems by what is seen), a :doc:`glossary` of the protocol, the supervision times and windows explained in :ref:`c104.ProtocolParameters`, an introduction on the pages of Connection, Station, Point, Batch and IncomingMessage, and an installation page with the supported systems. Two overviews are generated from the module by ``tests/doc_tables.py`` and checked by ``tests/test_doc_tables.py``: :ref:`c104.Types` (type identification to information class, both ways) and :ref:`c104.Callbacks` (every callback: when it is called, what its answer does, what happens without it, and the signature to copy; the test registers each documented signature)
- proxy with the object API: a message received by a server knows its sender, **IncomingMessage.peer**, and a command whose **Point.on_receive** returned ``ResponseState.NONE`` is answered later from any thread with **IncomingMessage.confirm(negative=False)** and **IncomingMessage.terminate()**, sent to the sender only. **Point.transmit(originator=...)** of a client-sided point replaces the originator address of the connection for this command (it raised a ValueError before). ``examples/proxy_points.py`` mirrors the points of two outstations on a front server at runtime, answers interrogations from this state and forwards commands through a worker thread
- raw frames for conformance and security tests: **Connection.send_raw(frame)** and **Server.send_raw(frame, peer)** write octets to the socket as they are, through TLS if the connection uses it; nothing is checked and no sequence number is counted, the octets are shown by **on_send_raw**. The server side uses ``CS104_Slave_sendMessage``, the client side a locked ``CS104_Connection_sendMessage``, both from the lib60870 fork of this project. **Connection.send_asdu** and **Connection.send_raw** called from a callback of the same connection send after the callback returned instead of blocking forever
- access to ASDUs for conformance and security tests and for gateways: **Server.on_receive_asdu** and **Connection.on_receive_asdu** see the octets of every received ASDU before c104 handles it and may claim it (no handling, no confirmation, no **on_unexpected_message**); the server side uses the plugin interface of lib60870, so every type identification is covered, also interrogation, clock synchronization, test command, file transfer and the private range. **Server.send_asdu(asdu, peer=None)** and **Connection.send_asdu(asdu)** send octets as they are, only the length is checked. New class **Peer** (``ip``, ``port``, ``is_open``) for one connection of a client to a server, and **Server.peers**. ``examples/proxy.py`` forwards ASDUs between a master and two outstations selected by common address
- magic point for conformance and security tests: **Station.add_magic_point(io_address)** and **Point.is_magic**; a magic point has a fixed information object address, but its information class and type follow the information assigned last (``point.info`` and ``point.type`` are None before). It takes no part in interrogation, counter interrogation, periodic transmission, background scan and batches. On a server it mirrors: it takes every process command and parameter of measured values it receives, confirms in the type of the request and, after a positive execute, sends the commanded state in the matching monitoring type at the same address (cause RETURN_INFO_REMOTE for single, double and step position, else SPONTANEOUS); a select is confirmed without keeping a selection. On a client it takes every monitoring type and every parameter of measured values that arrives at its address, also the return information of a command it sent itself. ``examples/magic_point.py`` shows both sides; the page :doc:`python/security` describes the magic point, the ASDU access, the raw frames, the proxy and the rule for sending from a callback
- interoperability list of IEC 60870-5-104 clause 9 for server and client (``docs/source/interoperability.rst``), generated from ``tests/interoperability.py``; every supported entry names a passing positive and negative test, and the assignment of causes of transmission to type identifications is checked against ``Point.transmit``
- **Client.add_connection(..., local_ip=None, local_port=0)** binds a connection to a local IPv4 address and TCP port (**Connection.local_ip**, **Connection.local_port**); **Connection.is_transmit_buffer_full** tells whether k I frames wait for their acknowledgement; **Server.queued_message_count** counts the ASDUs in the event buffers of the redundancy groups; IPv6 literals are refused with ValueError, lib60870 speaks IPv4 only
- client redundancy groups (IEC 60870-5-104 clause 10): **Client.add_redundancy_group(connections)** keeps exactly one connection of the group started and the others open and stopped; when the started connection closes (connection loss or t1) the next open one is started and runs its Init procedure, without automatic switch-back; **Connection.activate()** switches over manually (STOPDT, then STARTDT); **Client.redundancy_groups**, **Connection.redundancy_group** and **Connection.is_started**
- redundancy groups (IEC 60870-5-104 clause 10): **Server(..., mode=c104.ServerMode...)** with **c104.ServerMode** ``CONNECTION_IS_REDUNDANCY_GROUP`` (default, as in v2), ``SINGLE_REDUNDANCY_GROUP`` and ``MULTIPLE_REDUNDANCY_GROUPS``; **Server.add_redundancy_group(name, allowed_clients)**, **Server.mode** and **Server.redundancy_groups**; in the group modes spontaneous events wait in the group event buffer while no connection is started, unacknowledged events are sent again on the next started connection, and STOPDT ends the selections, pending replies and file transfer of a connection
- file transfer, client side: **Connection.read_directory**, **read_file** (``list[bytes]``, raises **c104.FileTransferError**, whose ``code`` holds the reason the client found), **write_file**, **delete_file**, **query_log**, **on_file_directory** for spontaneous directories (called once per directory, also when it arrives in several messages) and **Connection.max_file_size**; the calls block without holding the GIL, check every section and file checksum and request a failed section once more; see :doc:`python/filetransfer` for the layouts of event sequences and recorded analogue values
- file transfer, server side (IEC 60870-5-101 7.4.11, IEC 60870-5-104 7.11, 8.9): **Server.file_transfer_enabled** (default False), **max_file_size**, **max_file_sections**, **file_transfer_timeout_ms**; the application decides with **Server.on_file_directory**, **on_file_request** (download, the file as ``list[bytes]`` sections), **on_file_announced** and **on_file_received** (upload), **on_file_delete** and **on_file_query** (QueryLog, F_SC_NB_1); **c104.FileInfo** describes a directory entry and **Station.transmit_file_directory** sends the directory spontaneously; the module handles sections, segments, checksums, the directory encoding and the supervision time, one transfer per connection; the file transfer types are added to **c104.Type**
- **Point.transmit(..., test=True)** and **c104.Batch(..., test=True)** set the test bit (T) on server-sided reports (IEC 60870-5-101 7.2.3)
- **Station.background_scan_ms** sends the states and measured values of a server-sided station that have no report_ms of their own with cause BACKGROUND_SCAN, untagged, low priority (IEC 60870-5-101 7.4.13); **Point.spontaneous_on_change** sends a changed value or quality with cause SPONTANEOUS, for measured values only when the threshold or limit parameters of the point (related_io_address) require it; **Point.double_transmission** sends a spontaneous transmission without and then with time tag (IEC 60870-5-104 9.6); all off by default
- parameter activation (P_AC_NA_1, QPA 3, IEC 60870-5-101 7.4.9): **Point.set_periodic_transmission(enabled)** activates or deactivates the periodic transmission (report_ms) of a state, measured value or counter point, on a client at the server, on a server locally; **Server.on_parameter_activation** decides (without callback refused) and **Point.periodic_transmission** shows the state of a server-sided point
- parameters of measured values (IEC 60870-5-101 7.4.9): **c104.NormalizedParameter**, **c104.ScaledParameter** and **c104.ShortParameter** (P_ME_NA_1, P_ME_NB_1, P_ME_NC_1) with the kind **c104.Kpa** (threshold, smoothing factor, low and high limit); a client loads a parameter with ``point.transmit(cause=c104.Cot.ACTIVATION)``, which completes on the ACT_CON and stores the value in operation that it carries; a server accepts it unless **Point.on_receive** refuses it or the kind differs, confirms with the value in operation, and reports parameters in station and group interrogations
- **Server.max_command_delay** (``datetime.timedelta | None``, default None) drops time-tagged commands (C_SC_TA_1 .. C_BO_TA_1) whose time tag lies outside the window or is flagged invalid without any answer, as IEC 60870-5-104 clause 8 requires; **Server.on_late_command** reports them; **Server.require_command_time_tag** refuses commands without time tag (COT 44, IEC 60870-5-104 9.5); clock synchronization is not checked
- **Server.auto_end_of_initialization** and **Connection.reinit_on_end_of_initialization** control the end of initialization handling (M_EI_NA_1), see Breaking changes
- **Point.cancel_selection()** cancels the selection of a client command point in select-and-execute mode (DEACTIVATION, waits for DEACTIVATION_CON, IEC 60870-5-101 7.4.7)
- **Server.send_activation_termination**, **Server.setpoint_activation_termination**, **Server.bitstring_activation_termination** select which executed commands get an activation termination; **Connection.await_activation_termination** (default False as in v2), **await_setpoint_termination** and **await_bitstring_termination** select which commands wait for it
- Reset process (C_RP_NA_1, IEC 60870-5-104 7.1): **Connection.reset_process()** with **c104.Qrp** and **Server.on_reset_process**; after a positive confirmation of a general reset the server closes the requesting connection and sends an end of initialization (``c104.Coi.REMOTE_RESET``) for the reset stations on the next started connection
- **Point.freeze()** freezes a server-sided counter locally and **Point.transmit_on_freeze** sends the frozen reading with cause SPONTANEOUS after every freeze, local or by command (IEC 60870-5-101 7.4.8 modes A and D); the time tag of a frozen reading is the time of the freeze
- Counter interrogation of counter groups 1..4 (RQT 1..4, COT 38..41, ``Point.groups``) and, behind **Server.counter_freeze_enabled** (default False), freeze, freeze with reset and counter reset (FRZ 1..3, IEC 60870-5-101 7.4.8 mode C); frozen readings carry an incremented sequence number and the CY/CA flags, **BinaryCounterInfo.frozen_value** shows the frozen value
- **Connection.counter_interrogation()** completes a freeze or reset on ACT_CON and waits for every known station when reading with the global common address
- Group interrogation: a server answers QOI 21..36 with the members of interrogation group 1..16 (``Point.groups``), COT = QOI, without time tag; an empty group gets ACT_CON and ACT_TERM
- **Point.groups**: membership in interrogation groups 1..16 (states and measured values) or counter interrogation groups 1..4 (counters) of server-sided points; **Station.get_group()** lists the members
- **Point.interrogation_enabled** to exclude a point from station interrogation responses
- ``report_ms`` is available for M_PS_NA_1 and M_ME_ND_1 points
- **Station.add_point()** accepts ``info=``: the class of the information object defines the point, the point stores a copy of it; new keyword ``timestamped``
- **Point.timestamped** (read/write): transmit with time tag by default; ``Point.type`` follows it
- **Point.transmit()** accepts ``timestamp`` to send one transmission with or without time tag
- **Information.from_type()** and **Information.as_type()** convert between information classes and type ids
- **c104.NormalizedValueInfo**: normalized value without quality (M_ME_ND_1), subclass of c104.NormalizedInfo
- Information constructors accept plain Python numbers, e.g. ``c104.ScaledInfo(1234)``; ``point.value`` accepts them for scaled, step and normalized points
- add **c104.InfoCategory** and **Information.category** (MONITORING_STATUS, MONITORING_COUNTER, MONITORING_EVENT, COMMAND, PARAMETER, GENERIC)
- add clock synchronization supervision **Station.clock_sync_timeout** (IEC 60870-5-104 7.6, default None = not supervised) and **Station.clock_synchronized**: while a supervised server station has not accepted a clock synchronization since the server started, or the last one is older than the timeout, its outgoing time tags are flagged invalid
- add station time settings **Station.timezone_offset**, **Station.daylight_saving_time**, **Station.auto_time_substituted**, **Station.time_day_of_week** and **Station.time_summer_bit**: outgoing time tags are expressed in the station's timezone (same instant) and encoded with its IEC 60870-5-104 options, incoming time tags are decoded with them; the defaults (UTC, no summer time, no day of week, no SU bit) send the same bytes as v2
- add the optional argument **date_time** to **Connection.clock_sync(common_address, wait_for_response=True, date_time=None)**; None sends the current time, taken when the command is sent; the time is expressed in the station's timezone, UTC for the global common address
- add **c104.DateTime**: CP56Time2a time tag with timezone offset and the time quality flags invalid (IV), substituted (RES1) and daylight saving time (SU); the flags are transmitted and received, they used to be dropped
- add **TransportSecurity.set_hostname_verification(hostname: str)** to verify the peer’s hostname in its certificate.
- server and client debug modes now enable SSL/TLS debug message output to stderr to help identify handshake issues.
- allow setting **Batch.originator_address** to manually send a batch to a specific originator.
- support mathematical operations between instances of the same number class (UInt*, Int* and NormalizedFloat); the result is an int, for NormalizedFloat a NormalizedFloat
- support comparison between instances of the same number class (UInt*, Int* and NormalizedFloat)
- add **Client.remove_connection(ip: str, port: int = 2404)** to close and remove a connection from a client
- add **TransportSecurity.on_event(callable)** and the **c104.TlsEventLevel** enum to report TLS security events (e.g. certificate not trusted, common name mismatch, handshake failure, session established) to Python; previously they were only printed in debug mode

Breaking changes
^^^^^^^^^^^^^^^^

- **Server.on_clock_sync** gets the ip address of the client without the port, like **Server.on_connect**; v2 passed ``"ip:port"``. The port is chosen by the system of the client for every connection; **Server.peers** lists ip and port of the open connections, see :doc:`migrate_v3`
- **Server.add_station** and **Connection.add_station** raise ``ValueError`` for common address 0 (not used) and 65535 (global address), as documented; v2 accepted both, and a client without ``on_new_station`` callback no longer creates stations for these addresses
- a client no longer stores the value of received monitoring and parameter frames with the test bit (T = 1): **Point.on_receive** still sees them (``message.is_test``), the point keeps its value; **Connection.accept_test_frames** = True restores the v2 behaviour, see :doc:`migrate_v3`
- a **Batch** of type M_EP_TE_1 or M_EP_TF_1 refuses a second point with ValueError: these types carry a single information object (IEC 60870-5-101 7.3.1)
- a server announces every start: each station sends an end of initialization (M_EI_NA_1, cause LOCAL_POWER_ON) when the first connection is started after **Server.start()** (IEC 60870-5-101 7.4.1, IEC 60870-5-104 10.3); **Server.auto_end_of_initialization** = False restores the v2 behaviour, see :doc:`migrate_v3`
- a client repeats the initialization of a connection (interrogation and/or clock synchronization, as configured by ``init``) when a station reports the end of its initialization, after **Client.on_station_initialized** was called (IEC 60870-5-101 7.4.5); a burst of end of initialization messages queues one re-initialization at most; **Connection.reinit_on_end_of_initialization** = False restores the v2 behaviour, see :doc:`migrate_v3`
- a server sends the activation termination (ACT_TERM) after the positive ACT_CON of executed direct commands too (IEC 60870-5-101 7.4.7), built from the EXECUTE command and after the return information; no ACT_TERM after a negative ACT_CON, a select timeout, a taken-over selection or when **on_receive** returned ``ResponseState.NONE``; **Server.send_activation_termination** = False restores the v2 behaviour, see :doc:`migrate_v3`
- Counter interrogation with the global common address: every station answers with its own ACT_CON, data and ACT_TERM in turn; a counter that was frozen is transmitted with its frozen reading (counters that are never frozen behave as in v2)
- Interrogation with the global common address: every station answers with its own ACT_CON, data and ACT_TERM in turn (v2 sent all ACT_CONs first and all ACT_TERMs last); **Connection.interrogation()** with the global common address waits for the ACT_TERM of every known station
- Interrogation qualifiers 21..36 are answered (v2: negative ACT_CON and on_unexpected_message with UNIMPLEMENTED_GROUP); qualifiers outside 20..36 are still refused
- A server answers a rejected ASDU with exactly one reply, the mirror with P/N = 1 and COT 44..47 (IEC 60870-5-101 7.2.3); v2 additionally sent a negative ACT_CON for unknown common address, information object address, cause or type. A negative ACT_CON is sent only for requests that were understood but refused
- Types excluded by IEC 60870-5-104 or unknown to c104 (CP24Time2a types, C_CD_NA_1, type octet above 127, file transfer while **Server.file_transfer_enabled** is False) are answered with COT 44, a global common address for other types than C_IC, C_CI, C_CS and C_RP with COT 46 (IEC 60870-5-101 7.2.4); v2 dropped them silently (C_RD_NA_1 with the global common address was accepted)
- A refused deactivation is answered with a negative DEACT_CON (COT 9) instead of a negative ACT_CON
- Periodic transmission (``report_ms``) uses the cause the type allows (IEC 60870-5-104 clause 9): measured values PERIODIC, states (single, double, step, bitstring, packed single) BACKGROUND_SCAN, counters SPONTANEOUS; v2 used PERIODIC for every type
- **Point.transmit()** and **c104.Batch** raise ValueError for a cause the type does not allow (a server command point allows confirmations, terminations and negative replies only); ``strict=False`` skips the check
- Automatic return information (``related_io_autoreturn``) is sent with RETURN_INFO_REMOTE for single, double and step position points and with SPONTANEOUS for every other related point; v2 always used RETURN_INFO_REMOTE
- **c104.ProtectionCircuitInfo** keyword arguments are ``circuits`` and ``relay_operating_ms`` as documented; the binding used ``events`` and ``relay_duration_ms`` since v2
- **DoubleCmd** and **StepCmd** reject the states that IEC 60870-5-101 7.2.6.16/17 does not permit (Double.INTERMEDIATE/INDETERMINATE, Step.INVALID_0/INVALID_3) with ValueError; a server answers such a received command with a negative confirmation without calling on_receive
- Quality flags that a type does not have raise ValueError (e.g. Overflow on SingleInfo/DoubleInfo, ElapsedTimeInvalid on measured values, Overflow on protection events, any quality on NormalizedValueInfo); received reserved quality bits are dropped
- Protection event durations (CP16Time2a) above 59999 ms raise OverflowError at construction; received values are kept
- ``qualifier`` of SingleCmd/DoubleCmd/StepCmd and the cause of **Client.on_station_initialized** are an int for values without an enum name
- ``Server.stations``, ``Client.connections``, ``Connection.stations``, ``Station.points`` and ``Batch.points`` return a ``tuple`` instead of a ``list``
- **Station.add_point(type=...)** is deprecated and emits a DeprecationWarning, use ``info=`` (a type as second positional argument is still accepted)
- Interrogation responses are sent without time tag and include M_PS_NA_1 and M_ME_ND_1 points (IEC 60870-5-101 7.4.5, table 17); v2 sent types 30..36 and omitted M_PS_NA_1 and M_ME_ND_1
- Periodic transmissions (report_ms) and background scan (COT 2) are sent without time tag (IEC 60870-5-104 clause 9); ``transmit(timestamp=True)`` raises ValueError for these causes
- A client point accepts its information with and without time tag, a server point accepts commands in both forms (v2: MISMATCHED_TYPE_ID)
- M_ME_ND_1 points hold a c104.NormalizedValueInfo; assigning a c104.NormalizedInfo raises ValueError, and received M_ME_ND_1 objects are c104.NormalizedValueInfo
- ``repr(c104.Point)`` contains ``timestamped``
- **BC clock synchronization answers follow IEC 60870-5-104 7.6** \
  Without a **Server.on_clock_sync** callback a clock synchronization command is answered with a negative confirmation, because nothing synchronizes the clock (v2: positive); clients connecting with ``c104.Init.ALL`` or ``c104.Init.CLOCK_SYNC`` to such a server see a negative confirmation.
  The confirmation carries the server's clock reading taken before the callback ran, in the timezone of the addressed station (v2: the received time was echoed). A command with an information object address other than 0 is rejected with a negative confirmation and COT 47 (v2: accepted). See :doc:`migrate_v3`.
- **BC timestamps are c104.DateTime** \
  ``recorded_at`` and ``processed_at`` of **Information** and **Point** return the new **c104.DateTime** (instant, timezone, and the CP56Time2a flags ``invalid``, ``substituted`` and ``daylight_saving_time``) instead of ``datetime.datetime``; ``.value`` gives the timezone-aware datetime.
  Constructors accept ``c104.DateTime`` or ``datetime.datetime``; a naive ``datetime.datetime`` is still interpreted as local time of the host, as in v2. The **Server.on_clock_sync** callback receives a ``c104.DateTime``. See :doc:`migrate_v3`.
- **BC IEC 60870-5-104 default for t0 and enforced t2 < t1** \
  ``connection_timeout`` (t0) now defaults to 30 s as specified in IEC 60870-5-104 9.6 (lib60870 used 10 s); t1 15 s, t2 10 s, t3 20 s, k 12 and w 8 are unchanged.
  ``confirm_interval`` (t2) must be smaller than ``message_timeout`` (t1), otherwise the peer's t1 expires before the acknowledgement is due; a violating write raises ``ValueError``. When changing both, set t1 first when increasing and t2 first when decreasing.
- **BC Connection.test(with_time=False) raises ValueError** \
  The test command without time tag (``C_TS_NA_1``, type 104) is struck out in the interoperability list of IEC 60870-5-104; a conforming server can never confirm it.
  ``with_time`` is deprecated and must be ``True``, the default.
- **BC no user data on a stopped connection** \
  **Connection.interrogation()**, **counter_interrogation()**, **clock_sync()**, **test()**, **Point.read()** and command transmissions return ``False`` without sending when data transfer is not started (before STARTDT was confirmed, e.g. with ``c104.Init.MUTED``, or after **Connection.mute()**).
  IEC 60870-5-104 5.3 allows user data only on a started connection; a conforming server closes the connection when it receives an I frame in the stopped state. Call **Connection.unmute()** first and wait for the state ``OPEN``.
- **BC the server no longer confirms read commands** \
  ``C_RD_NA_1`` has no confirmation in IEC 60870-5-101/104: the answer is the requested object with COT 5 (request), a rejected read is answered by the mirrored request with P/N=1 and COT 44..47 only.
  The server used to send an additional mirrored ``C_RD_NA_1`` with COT 7 (activation confirmation) after every read. ``Point.read()`` of c104 completes on the object as before; clients that waited for that confirmation must not.
- **BC BinaryCounterQuality.Carry and BinaryCounterQuality.Adjusted swapped their bit values** \
  The enum had ``Adjusted = 0x20`` and ``Carry = 0x40``, the opposite of the BCR layout of IEC 60870-5-101 7.2.6.9 (CY = bit 6, CA = bit 7).
  Received counter values therefore reported a carry as "adjusted" and vice versa; sending was correct. Code that compares the flags by name is unaffected, code that used the integer values must swap them.
- **BC callbacks fail closed instead of being removed** \
  A callback that raises an exception or returns a value of the wrong type is no longer unregistered after the first error.
  The exception (a ``TypeError`` for an invalid return value) is passed to ``sys.unraisablehook`` with the callable as ``object``, the handler stays active and the triggering request is rejected:

  - **Server.on_connect**: the connection request is rejected (previously: handler removed, this and all further connections accepted)
  - **Server.on_clock_sync**: the clock sync command is answered with a negative confirmation (previously: handler removed, confirmed positive)
  - **Point.on_receive**: the message is answered with ``c104.ResponseState.FAILURE`` (previously: handler removed, confirmed positive)

  A remote peer could previously strip a validation hook by provoking an exception in it (e.g. ``KeyError`` on an unknown ip) and pass unchecked afterwards.
  The default ``sys.unraisablehook`` prints the traceback to stderr as before; install your own hook to alert, count or terminate the process on callback errors.
- **BC Point.on_receive restores the previous value on failure** \
  If the callback returns ``c104.ResponseState.FAILURE``, raises or returns an invalid value, the point's information is restored to ``previous_info`` after the callback returned.
  Inside the callback ``point.value`` still shows the received value and ``previous_info`` the old one, as before.
  Returning ``c104.ResponseState.SUCCESS`` or ``c104.ResponseState.NONE`` keeps the received value as before.
- **BC ProtocolParameters are validated and locked while running** \
  Writing to **Server.protocol_parameters** or **Connection.protocol_parameters** now raises ``ValueError`` for values outside the IEC 60870-5-104 ranges
  (``send_window_size`` (k) 1..32767, ``receive_window_size`` (w) 1..32767 and w <= k, ``connection_timeout``/``message_timeout``/``confirm_interval`` (t0..t2) 1..255 s, ``keep_alive_interval`` (t3) 1..172800 s)
  and ``RuntimeError`` while the server is running or the connection is not closed (previously: written unchecked into the live lib60870 parameter block,
  where ``send_window_size = 0`` led to a zero-size allocation and a division by zero in the receive thread, a negative value to a NULL dereference).
  Configure the parameters before ``start()`` / ``connect()``; when changing both window sizes set ``send_window_size`` first when increasing and ``receive_window_size`` first when decreasing.
- **BC TransportSecurity certificate loading fails loudly** \
  **TransportSecurity.set_certificate**, **TransportSecurity.set_ca_certificate** and **TransportSecurity.add_allowed_remote_certificate** now raise ``ValueError`` if the file is not a regular file or cannot be parsed
  (previously: the result of the certificate load was ignored and directories passed the existence check, so the handshakes failed later without a hint).
  **TransportSecurity.set_certificate** can be called only once per instance, a second call raises ``ValueError`` (previously it failed with a misleading passphrase error).
  If the certificate fails to load after the private key was accepted, the instance cannot be repaired: further calls and passing it to a server or client raise ``ValueError``; create a new instance.
- **BC TransportSecurity rejects unusable TLS versions and NULL ciphers** \
  **TransportSecurity.set_version** raises ``ValueError`` for ``SSL_3_0``, ``TLS_1_0`` and ``TLS_1_1`` (not supported by the bundled mbedtls, such a configuration could never complete a handshake) and if ``max`` is lower than ``min``.
  ``min=NOT_SELECTED`` now keeps the TLS 1.2 floor instead of removing it.
  **TransportSecurity.set_ciphers** raises ``ValueError`` for cipher suites without encryption (``*_WITH_NULL_*``).
- **BC Client freezes its TransportSecurity on creation** \
  As documented, a **TransportSecurity** instance becomes read-only as soon as it is passed to **c104.Client** (previously only at the first **Client.add_connection**).
- **BC Point.info stores a copy** \
  Assigning an information object to **Point.info** stores a private copy. The assigned object is no longer modified (e.g. its timestamp is no longer dropped or injected to match the point type),
  and assigning the same object to several points no longer makes them share their value.
- **BC timestamps must be representable as CP56Time2a** \
  ``recorded_at`` values before 2000-01-01 or from 2100-01-01 (UTC) raise ``ValueError`` (previously: pre-1970 timestamps encoded uninitialised stack bytes into the message, other years were silently wrapped into 2000..2099).
- **BC flagged commands are rejected** \
  A command ASDU carrying the test bit (T) or the P/N (negative) bit is no longer selected, executed or used to cancel a selection.
  Such a message is answered with a negative ``UNKNOWN_COT`` confirmation, reported to **Server.on_unexpected_message** and leaves every point and selection
  untouched (previously: both flags were ignored and the command reached ``select()``, ``execute()`` or ``cancelSelection()``).
  Test-mode commands are not supported by ``c104`` and a negative activation is not a request, so neither is treated as one.
- **BC a TransportSecurity serves either servers or clients** \
  Passing the same **TransportSecurity** instance to a **c104.Server** and a **c104.Client** raises ``ValueError`` (previously: lib60870 switched the shared configuration to client mode, so every later server handshake failed).
  Several servers or several clients may still share one instance.
- **BC TLS setters validate their input** \
  **TransportSecurity.set_version** raises ``ValueError`` for values that are not a **c104.TlsVersion** member (an unknown minimum used to remove the version floor),
  **TransportSecurity.set_ciphers** for values that are not a **c104.TlsCipher** member (``0`` used to terminate the list and silently drop the following suites)
  and **TransportSecurity.set_hostname_verification** for hostnames longer than 255 bytes (UTF-8) or containing a NUL character. The whole input is validated before anything is changed.
- **BC Connection.protocol_parameters.send_window_size is fixed after the first connect** \
  lib60870 sizes the send buffer of a connection from ``send_window_size`` (k) at its first connect and ignored every later change.
  Changing it afterwards now raises ``RuntimeError``; configure it before the first ``connect()`` or create a new connection. The other parameters stay writable while the connection is closed.
- **BC Server.stop() and Client.stop() raise RuntimeError inside their own callbacks** \
  Called from a callback of the same server or client, ``stop()`` waited for the thread the callback is running on and deadlocked.
  It now raises ``RuntimeError`` and leaves the instance running; call it from another thread instead.
  **Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and **Client.remove_connection()** no longer deadlock in a callback:
  closing the connection the callback runs for is completed on a separate thread after the call returned.
- **BC an EXECUTE must repeat the selected command** \
  In ``c104.CommandMode.SELECT_AND_EXECUTE`` the server now refuses an EXECUTE whose information object differs from the preceding SELECT
  (type, value or qualifier; only the select/execute bit and the time tag of timed commands may differ) with a negative ACT_CON, as IEC 60870-5 requires.
  The selection stays valid for the matching EXECUTE until it is cancelled or times out. Previously any value could be executed after selecting another one.

Fixes
^^^^^^

- tutorial script ``asyncio_steps.py``: step 4 read the breaker states right after the confirmation and sometimes printed the old state; it waits for the report now
- debug output of a client: the duration of a command (``await_command_success] Stats ... TOTAL``) was measured from the deadline instead of from the start and printed a negative number
- deadlocks between a callback and the locks of lib60870, found in a review of every lock. ``tests/test_pyi_callback_reentrancy.py`` now runs every public method and property of **Server**, **Client**, **Connection**, **Station**, **Point**, **Peer**, **ProtocolParameters** and **TransportSecurity** inside every callback of the module, with a plain connection, with TLS and with redundancy groups, each in a process of its own:

  - **Connection.send_asdu** and the **Client.originator_address** setter in a callback of the same connection could block forever while another thread sent on that connection (seen in **Client.on_new_station** and **Client.on_station_initialized** during the initialization)
  - **Client.stop()**, **Client.disconnect_all()**, **Client.reconnect_all()** and **Client.start()** held the list of connections while they waited for a receive thread; a callback on that thread that asked the client for its connections blocked both
  - **Client.stop()** in a callback of a connection that the same callback had removed from the client was not refused and waited for its own thread; it raises ``RuntimeError`` like in every other callback of the client
  - **Client.start()**, **Client.add_redundancy_group()**, **Server.start()**, **Server.add_redundancy_group()**, **Server.redundancy_groups** and a write to **Server.protocol_parameters** in a callback, while another thread was inside ``stop()``, blocked both threads; they raise ``RuntimeError`` in that case
  - **Server**: closing the connection after an accepted reset process command (C_RP_NA_1) could deadlock with a STARTDT or STOPDT of the same client that arrived at that moment; the server did not send, accept or stop anymore
  - **TransportSecurity.on_event** was called on the thread of the TLS handshake, on a server with the lock of all open connections held: a transmit in the callback blocked the server forever, and a slow callback delayed every other client. The callback now runs on a thread of its own, in the order of the events
  - a connection removed from its client inside one of its own callbacks could still run that callback when the interpreter ended, which aborted the process
  - not changed, as in v2: two client connections whose callbacks send on, disconnect or remove **each other** at the same moment wait for each other forever; calls on another connection stay synchronous and return the real result (fixed in v3.0.1)
  - **TransportSecurity.on_event**: an event that was still queued when the interpreter ended could abort the process; the shutdown of the module now waits for the thread of the events
- lib60870 (fork): a server with TLS that was stopped and started again ended the process with a double free as soon as a client connected again; **Server.stop()** left the connections marked as used, with the freed TLS socket. Without TLS the count of open connections inside lib60870 went to -1 after a restart
- lib60870 (fork): a TLS server no longer waits forever for a peer that opens the connection and never starts the handshake; until that peer went away no other client could connect and **Server.stop()** did not return. A handshake ends after 5 seconds
- lib60870 (fork): a close directly after a connect was lost if the connection thread had not started yet (seen on Windows under load); the connection stayed open and **Connection.disconnect()**, **Client.remove_connection()** and **Client.stop()** never returned
- lib60870 (fork): a server released the state lock of a connection twice when it handled STOPDT; on Linux the lock did not exclude a second thread afterwards
- Windows: **Server.start()** raises ``RuntimeError`` if the port is already in use, as on Linux; so far a second server started on the same port without an error, because the socket layer of lib60870 allowed it (fixed in the lib60870 fork of this project with ``SO_EXCLUSIVEADDRUSE``)
- a command sent in a callback of the same connection (for example in **Point.on_receive** of a client-sided point) blocked forever, because lib60870 holds the lock of the connection while it calls the handler. With ``wait_for_response=False`` the command, **mute()** and **unmute()** are now sent after the callback returned; a call that waits for the response (also **Point.read**, **Point.transmit** of a command and the file transfers) raises a **RuntimeError**, because the blocked thread itself would have to receive the response
- the fixed-size numbers (**UInt5**, **UInt7**, **UInt16**, **Int7**, **Int16**, **NormalizedFloat**) and **Byte32** compare by value, also with a Python number: ``c104.Int16(42) == 42`` raised TypeError before, two equal **Byte32** were unequal. An unrelated operand is unequal instead of an error. The hash is the hash of the equal Python number, so **Byte32** hashes by value instead of by identity; **Byte32** converts with ``int()``
- fix **Server**: an exception that left one of the handlers lib60870 calls (connection request, connection event, raw message, interrogation, counter interrogation, read, ASDU including file transfer) terminated the process; it is now reported on stderr and the message is dropped, as the client already did
- callback signatures accept equivalent spellings of an annotation: string annotations (``from __future__ import annotations``, which made every callback registration fail), ``typing.Optional[X]`` and ``typing.Union[X, None]`` for ``X | None``, ``typing.List`` and ``typing.Tuple``; on Python 3.9, which cannot evaluate ``X | None``, **Server.on_reset_process**, **Server.on_file_request** and **Server.on_file_query** could not be registered at all
- documentation: the migration guide covers every breaking change of 3.0.0, new pages for interrogation groups, integrated totals (modes A to D), parameters, **c104.Kpa**, **c104.Qrp**, **c104.InfoCategory** and the new C++ classes; ``docs/requirements.txt`` lists sphinx-autodoc-typehints, which the build needs
- a client command waiting for its ACT_CON no longer fails on the ACT_TERM of an earlier command to the same address: two direct commands to one point in a row failed against servers that terminate direct commands (c104 3.0 does, DEC-11)
- fix the sequence flag: a batch is sent with SQ = 1 only for two or more objects with consecutive addresses of the types that define the sequence form (1, 3, 5, 7, 9, 11, 13, 15, 20, 21; IEC 60870-5-101 7.3.1), never for time-tagged types and never for a single object; **Batch.is_sequence** reports exactly that
- fix interrogation and counter interrogation replies larger than the high-priority queue (100 ASDUs): the surplus and the activation termination were dropped silently; replies are now handed to the queue in portions, complete and in order, and a command confirmation overtakes a running interrogation response; a full high-priority queue now makes **Point.transmit()** or **Server.transmit_batch()** of a reply return False
- fix test commands (C_TS_TA_1) to an unknown common address: the server answered them with a positive ACT_CON, now with a negative mirror, cause UNKNOWN_CA (46, IEC 60870-5-104 8.8); the replies to all other types are unchanged
- a reset process command is answered with a confirmation (ACT_CON, negative without **Server.on_reset_process** callback) instead of the "unknown information object address" error of v2
- Received qualifier of command (QU) and cause of initialization (COI) values without an enum name are kept as integers instead of being cast to an enum (undefined behaviour); the event state of M_EP_TD_1 is encoded with its two bits only
- An ASDU with a type identification octet above 127 from a peer is rejected before it is read as type enum (undefined behaviour in C++); the select/execute clone keeps the octet unchanged
- **TransportSecurity.set_version()** checks a ``c104.TlsVersion`` as integer before it becomes a C++ enum value; an unknown value such as ``c104.TlsVersion(8)`` is still rejected with ValueError, without undefined behaviour
- **c104.explain_bytes()** and the raw message formatter treat a type identification octet above 127 as unknown instead of casting it to the type enum (undefined behaviour on peer data); ``explain_bytes_dict()`` reports it as int
- assigning a Python **int** to the value of a binary counter point (``M_IT_*``) raised ValueError, because the int was converted to float first; float points still accept an int
- **BinaryCounterInfo(counter=...)** without explicit quality raised TypeError, because the default quality was a ``c104.Quality`` instead of a ``c104.BinaryCounterQuality``
- fix received time tags with the summer time bit (SU) set: the wall clock is converted to the correct UTC instant (one hour earlier) instead of being taken as UTC
- fix a data race between reading and writing ``Server.protocol_parameters`` / ``Connection.protocol_parameters`` from different threads (found by ThreadSanitizer)
- document on every callback setter which lifecycle methods may be called from within a callback (see the breaking change on **Server.stop()** / **Client.stop()**)
- fix process abort when an internal mutex was contended for more than 100 ms inside a lib60870 callback (the mutex now blocks instead of throwing)
- fix self-join and use-after-free when the last reference to a **Server**, **Client** or **Connection** is dropped inside a callback (e.g. ``server = None`` in ``on_connect``): the blocking part of the teardown is handed to a separate thread
- server using the originator address from the command in all response messages (not only ACK and TERM) #74
- fix tls handshake failures by disabling hostname verification per default #64
- fix compilation issues on macOS
- fix restricted integer and float classes throw OverflowError instead of IndexError (the documentation state ValueError what was wrong)
- fix missing default arguments **TransportSecurity.set_hostname_verification**,  **TransportSecurity.set_renegotiation_time** and **TransportSecurity.set_resumption_interval**
- fix missing argument name interval_ms in **Point.on_timer**
- add note that **Point.on_timer** will NOT trigger, if the server has no connection!
- fix wrong name for position argument in **StepInfo** constructor (previously: state)
- add note on accuracy of ShortInfo.actual and ShortCmd.target values
- fix typing: **ProtectionEventInfo.elapsed_ms** type is UInt16, **ProtectionStartInfo.relay_duration_ms** type is UInt16 and **ProtectionCircuitInfo.relay_operating_ms** type is UInt16,
- fix memory leak in **on_send_raw** and **on_recv_raw** handler, thanks to rayannott #77
- fix memory leak in **IncomingMessage.raw**
- fix potential memory out-of-bound read (up to 4 bytes) via crafted invalid ASDU in debug function **explain_bytes** and **explain_bytes_dict**, where the APDU length is manipulated.
- fix **Point.related_io_address** being 0, a valid address, if it was not set; it is None now
- **TransportSecurity.set_hostname_verification** is readonly once used in server or connection
- fix the quality of a bitstring (M_BO_NA_1, M_BO_TB_1, **c104.BinaryInfo**) not being transmitted: the server always sent it as good. Thanks to @derylio1 (#83)
- fix segmentation fault in **Point.value**, **Point.quality** and related getters while an incoming message updates the point concurrently
- fix segmentation fault in **Point.transmit** after the connection was closed (lib60870 update)
- fix race conditions on **Station** and **Point** parent references during **remove_station** and **remove_point**
- fix race conditions in callback result handling and **Information** timestamp getters (free-threaded builds)
- fix python reference release without GIL, if a point, station, connection or server is destroyed by a background thread
- fix potential deadlock in **Connection.connect**, **Connection.disconnect** and connection destruction while a callback waits for the GIL
- fix memory leak in **Server.on_clock_sync**
- fix race condition where a newly opened connection could stay muted (STARTDT never sent) and receive no data
- fix **Server.protocol_parameters** and **Connection.protocol_parameters** not keeping their owner alive (use after free)
- fix **Station.get_point(io_address=0)** always returning ``None`` although IOA 0 is a valid address: a client's default ``on_new_point`` handling therefore created a new, unreachable point for every monitoring message at IOA 0 and a malicious server could grow the station's point list without bound; point lookup is now a hash lookup instead of a linear scan and the client drops monitoring messages with undecodable information objects instead of creating points for them
- fix select-and-execute ownership: a SELECT on an expired selection that another connection still holds now transfers the selection to the new connection and sends the activation termination to the previous owner (previously the stale owner's lock was silently extended while the new connection received a positive confirmation, so its EXECUTE failed)
- fix selections outliving the connection that created them: selections are bound to a server-internal connection id and removed synchronously when the connection closes or the server stops, so a new connection that reuses the internal lib60870 connection object can neither EXECUTE without its own SELECT nor receive the previous connection's activation termination
- fix memory leak of the select command copy when a connection with open selections closes or the server stops
- fix race condition in **Client.originator_address** setter, which iterated the connection list without lock while connections could be added or removed concurrently (use after free)
- fix crash (division by zero) in **Station.add_point** with ``report_ms`` if the station's server or client no longer exists; **Station.add_point** now raises ``RuntimeError`` for such an orphaned station
- import on Windows no longer runs ``chcp 65001`` via ``system()`` (spawned ``cmd.exe`` resolving ``chcp`` from the current directory, flashed a console window in GUI apps and also changed the console input code page); the console output code page is set to UTF-8 via ``SetConsoleOutputCP`` instead
- fix global common address check for incoming messages: only the broadcast commands (interrogation, counter interrogation, clock sync, reset process) may use common address 65535, other messages with it are rejected as documented
- fix **Batch** treating information object addresses >= 65536 as their lower 16 bits ("Point already added" for distinct points, wrong sequence detection)
- fix use after free when an **IncomingMessage** received in a callback is kept and used (e.g. ``message.raw``, ``message.next()``) after its client, server or connection was destroyed
- fix messages passed to callbacks sharing the element pointer with the internal processing: they are independent copies now, so ``message.first()`` inside **Point.on_receive** can no longer cause an endless loop
- fix responses to read commands (and the ``RETURN_INFO_REMOTE`` auto return of related points) being sent to every connected client instead of the requesting one only
- fix unbounded memory growth if an **on_receive_raw**, **on_send_raw** or **on_unexpected_message** callback is slower than the incoming frame rate: at most 10000 notifications are queued per server or client, further ones are dropped with a rate-limited warning on stderr
- fix raw message callbacks truncating frames longer than 255 bytes
- fix concurrent **Client.add_connection** or automatic station creation adding the same connection or station twice
- fix rare hang in **Server.stop()** / **Client.stop()** caused by a lost wake-up of the internal run loop
- fix **NormalizedFloat** accepting ``NaN`` and integer number classes overflowing during arithmetic with large operands
- fix initial value of a **C_DC_NA_1** point carrying a timestamp
- fix **Server.max_connections** setter writing the lib60870 configuration while the server is running; a lower limit now applies to new connections immediately, a higher one at the next start
- **c104.Server** validates the bind address (IPv4) and port; port 65535 is accepted for servers and connections
- fix process abort if a callback argument cannot be converted to Python, if releasing a callback fails, or if a callback is released on a background thread while the interpreter shuts down
- document that ``TransportSecurity(validate=False, only_known=False)`` performs no peer authentication, that **TransportSecurity.set_renegotiation_time(None)** only disables locally initiated renegotiation, and recommend **TransportSecurity.set_hostname_verification** with CA based validation
- fix deadlock when a replaced callback's ``__del__`` registers or queries the same callback (the previous callable is now released outside the internal lock)
- fix an incoming ASDU being cut off when the peer sends a timestamp outside 2000..2099 (e.g. the all-zero CP56Time2a of a device without time sync): the remaining elements were dropped and **Point.read()** or commands waited for the timeout; received timestamps are now kept as received, only timestamps that are sent are range checked
- fix select-before-operate: an EXECUTE consumes the selection immediately, so pipelined EXECUTEs after one SELECT run at most once, and the delayed activation termination can no longer delete a newer selection of the same point
- fix counter interrogation answering every request with a positive confirmation and a general counter dump: groups are answered with their counters, freeze and reset are refused with a negative ACT_CON unless **Server.counter_freeze_enabled** is set, reserved qualifiers are always refused
- fix a station interrogation DEACTIVATION being processed as a new interrogation, it is answered with a negative DEACT_CON
- fix command responses near the command timeout: a result stored right at the deadline is evaluated instead of reported as timeout
- fix concurrent **Server.start()** / **Server.stop()** and **Client.start()** / **Client.stop()** calls leaving a running server without its run loop or joining the run thread twice
- fix **Connection.disconnect()** not sticking while a reconnect was pending (the reconnect reopened the connection), and **Client.stop()** during a pending connect leaving the connection with an open socket in ``OPEN_AWAIT_CLOSED`` after the next ``start()``
- fix protocol parameter writes racing with **Server.stop()** and **Connection.connect()**, and concurrent window size writes breaking ``receive_window_size <= send_window_size``
- fix a possible deadlock when the last reference to a **Client** is dropped in a callback on a connection's receive thread while the client's run thread is connecting, disconnecting or waiting for a response on that connection
- fix two masters commanding the same point concurrently: a rejected command could restore over the other master's accepted value or leave its own value behind (**Point.on_receive** runs for one message at a time per point)
- fix data races between assigning an information value in Python and encoding it on a background thread (values could tear); messages are encoded from a consistent copy
- fix **Connection.originator_address** rewriting the whole live application layer parameter block of the connection
- fix undefined behaviour for protection events with the reserved bit set (``ProtectionEventInfo.state``)
- unsupported message types from a peer are no longer written to stderr for every frame (log flooding); they are reported in debug mode ``c104.Debug.Message``, as are SELECT_AND_EXECUTE commands without selection
- fix **Batch.number_of_objects** wrapping at 256 points
- error messages about mismatching information objects name the concrete type instead of ``Information``
- fix possible hang at interpreter exit while **TransportSecurity.on_event** is set and peers are handshaking: an ``atexit`` hook stops all live servers and clients and suppresses further TLS event callbacks. Peers that open a TLS handshake and then stay silent still delay **Server.stop()** for up to 5 seconds (handshake timeout)


v2.2.1
-------

Features
^^^^^^^^

- Add **Information.is_readonly**- property to test, if a new value can be assigned to this information.

Fixes
^^^^^^

- return to default connection parameters from lib60870 (10s,15s,10s) #48, #51, #56
- increase default (connection) command timeout from 100ms to 10000ms to fit to connection parameters
- increase default (server) select timeout from 100ms to 10000ms to fit to connection parameters
- fix sending multiple messages for a batch, if maximum ASDU size exceeded #52
- fix server uses correct cause of transmission for interrogation response #53, #57
- fix server responds only with last station to general interrogation #54
- fix all periodic tasks (periodic monitoring reports, selection timeout) #52
- Connection interrogation command to global common address blocks until all stations send ACT_TERM, not just first station
- fix docstring for c104.ProtocolParameters timings: unit is seconds not milliseconds #48
- support try-except blocks in callbacks instead of catching all errors and removing the callback
- prevent invalid pointer access from lib60870 callbacks
- setting **Point.value** will raise ValueError if info is readonly
- setting **Point.quality** will raise ValueError if info is readonly

Dependencies
^^^^^^^^^^^^

- Add experimental support for python 3.13 free-threaded
- Minor update of lib60870 to latest
- Minor update of Mbed TLS to 3.6.3

v2.2.0
-------

Features
^^^^^^^^

- Add **Server.remove_station(common_address: int)** and **Connection.remove_station(common_address: int)**- methods to enable the removal of stations.
- Add **Station.remove_point(io_address: int)** method to allow the removal of points and facilitate reassigning the ``io_address`` to another point type.

v2.1.1
-------

Fixes
^^^^^^

- Fixed an issue where the source distribution erroneously included a ``__pycache__`` folder.

v2.1.0
-------

Features
^^^^^^^^

- Serve type hints for all classes and methods as a ``.pyi`` file.
- Add the property **Server.protocol_parameters** and **Connection.protocol_parameters** to enable reading and updating protocol parameters, such as window size and timeouts.
- Provide Batch Transmission support via the new **Batch** class, in combination with **Server.transmit_batch(...)**, for monitoring direction.
- Sending **Connection.counter_interrogation()** supports full Qualifier of Counter Interrogation (Rqt and Frz)
- Introduce the **Connection.on_unexpected_message()** callback to get informed about unsupported messages, or messages with type id conflicts
- Add the **Station.signal_initialized(cause=...)** method to support sending end-of-initialization messages per station to all connected clients.
- Introduce the **Client.on_station_initialized** callback to handle end-of-initialization messages.
- Send monitoring data formatted as sequences in periodic transmissions and interrogation responses, if possible.
- Add **TransportSecurity.set_ciphers()** to specify a list of supported cipher suites.
- Add **TransportSecurity.set_renegotiation_time()** to configure the TLS renegotiation time.
- Add **TransportSecurity.set_resumption_interval()** to define the session resumption interval.
- Raise a ``ValueError`` when modifying a **TransportSecurity** object that is already assigned to a client or server, as changes have no effect.

Dependencies
^^^^^^^^^^^^

- Add python 3.13 support
- Minor update of lib60870 to 2.3.4
- Major update of Mbed TLS to 3.6.2, add support for TLS 1.3

Fixes
^^^^^^

- Fix Client.get_connection method to accept ip and port or common_address argument
- Fix Qoc reference in docs
- Improved error message on assigning invalid information object to a points value or quality property

Deprecations
^^^^^^^^^^^^
- Property **number_of_object** renamed to **number_of_objects** in class **IncomingMessage**

Breaking Changes
^^^^^^^^^^^^^^^^
- Dropped TLS 1.1 support

v2.0.2
-------

Features
^^^^^^^^^

- Enhance the error messaging for invalid value and quality assignments of points

Fixes
^^^^^^

- Fix an issue with the point.value setter that was not functioning correctly for the following types: EventState, StartEvents, OutputCircuits, and PackedSingle
- Fix a segmentation fault that occurred during the string conversion of Quality and BinaryCounterQuality objects when unsupported bits were set

v2.0.1
-------

Fixes
^^^^^^

- Fix missing cyclic reports if debug flag c104.Debug.Server is not set
- Detect and handle invalid return values from callbacks
- Improve python docblock signatures
- Fix project URLs for pypi
- Fix documentation links in README

v2.0.0
-------

Features
^^^^^^^^^

- Add support for equipment protection points (*M_EP_TD_1*, *M_EP_TE_1*, *M_EP_TF_1*) and status with change detection (*M_PS_NA_1*)
- Add advanced property support for all messages
- Add point timer callback for extended event driven transmission scenarios
- Add option *c104.Init.MUTED*, to open a connection in muted state
- Add extended datetime.datetime support
- Add support for information object address **0**
- Improve command mode select and execute with automatic selection timeout
- Improve performance and stability
- Improve string representation for all classes
- Improve type safety

Breaking Changes
^^^^^^^^^^^^^^^^^

- Dropped python 3.6 support, since pybind11 does not support it any longer
- c104.Point signature changes (see below)
- c104.Station signature changes (see below)
- c104.Client signature changes (see below)
- c104.Connection signature changes (see below)
- c104.Server signature changes (see below)
- c104.IncomingMessage signature changes (see below)
- Renamed enum property **c104.Qoc.CONTINUOUS** to **c104.Qoc.PERSISTENT**. \
  This corresponds to the standard description for Qualifier of command.
- Removed deprecated function **c104.add_server(...)**, use ``c104.Server()`` constructor instead
- Removed deprecated function **c104.remove_server(...)**, remove last reference to server instance instead
- Removed deprecated function **c104.add_client(...)**, use ``c104.Client()`` constructor instead
- Removed deprecated function **c104.remove_client(...)**, remove last reference to client instance instead


Changed signatures in c104.Point
""""""""""""""""""""""""""""""""

The concept of a points value is not enough to support all properties of all protocol messages. Therefore, the value was replaced by individual information objects. Every point type has a specific information type that stores a specific value type but also other properties. This also ensures type safety because there is no automatic cast from a Python number to a required value class.

- Added property **point.info**
  This container class carries all protocol message specific properties of a point.

  .. code-block:: python

        single_point.info = c104.SingleInfo(True)
        double_point.info = c104.DoubleInfo(c104.Double.ON)
        step_point.info = c104.StepInfo(c104.Int5(13))
        binary_point.info = c104.BinaryInfo(c104.Byte32(12))
        normalized_point.info = c104.NormalizedInfo(c104.NormalizedFloat(-0.734))
        scaled_point.info = c104.ScaledInfo(c104.Int16(-24533))
        short_point.info = c104.ShortInfo(12.34)
        counter_point.info = c104.BinaryCounterInfo(345678)
        pe_event_point.info = c104.ProtectionEventInfo(c104.EventState.ON)
        pe_start_point.info = c104.ProtectionStartInfo(c104.StartEvents.PhaseL1 | c104.StartEvents.PhaseL2)
        pe_circuit_point.info = c104.ProtectionCircuitInfo(c104.OutputCircuits.PhaseL1)
        pe_changed_point.info = c104.StatusAndChanged(c104.PackedSingle.I0)

- Changed signature of **point.value** ``float`` **->** ``typing.Union[None, bool, c104.Double, c104.Step, c104.Int7, c104.Int16, int, c104.Byte32, c104.NormalizedFloat, float, c104.EventState, c104.StartEvents, c104.OutputCircuits, c104.PackedSingle]``
  The *point.value* property is a shortcut to *point.info.value* for convenience.
  Example: ``single_point.value = False``

- Removed property **point.value_uint32**
- Removed property **point.value_int32**
- Removed property **point.value_float**

- Changed signature of **point.quality** ``c104.Quality`` **->** ``typing.Union[None, c104.Quality, c104.BinaryCounterQuality]``
  The *point.quality* property is a shortcut to *point.info.quality* and returns point-specific types. For points without quality information, this will be None. Calling ``point.quality.is_good()`` can therefore result in an error if ``point.quality`` is **None**.

- Removed **point.set(...)** method
  Set a new info object ``point.info = ...`` instead, to update all properties like time and quality than just the value
  Example: ``cl_double_command.set(value=c104.Double.ON, timestamp_ms=1711111111111) -> cl_double_command.info = c104.DoubleCmd(state=c104.Double.ON, qualifier=c104.Qoc.LONG_PULSE, recorded_at=datetime.datetime.fromtimestamp(1711111111.111))``

- Changed **point.report_ms** setter validation
  The *report_ms* property must be a positive integer and a **multiple of the tick_rate_ms** of the corresponding server or client

- Removed property **point.updated_at_ms**: ``int``, use ``point.recorded_at`` instead
- Removed property **point.received_at_ms**: ``int``, use ``point.processed_at`` instead
- Removed property **point.sent_at_ms**: ``int``, use ``point.processed_at`` instead
- Removed property **point.reported_at_ms**: ``int``, use ``point.processed_at`` instead

- Added read-only property **point.recorded_at**: ``typing.Optional[datetime.datetime]``
  The timestamp sent with the info via protocol. At the sender side, this value will be set on info creation time and updated on info.value assigning. This timestamp will not be updated on point transmission. The property can be None, if the protocol message type does not contain a timestamp.
- Added read-only property **point.processed_at**: ``datetime.datetime``
  This timestamp stands for the last sending or receiving timestamp of this info.
- Added read-only property **point.selected_by**: ``typing.Optional[int]``
  If select this will be the originator address, otherwise None
- Changed signature of method **point.transmit** (cause: c104.Cot = c104.Cot.UNKNOWN_COT, qualifier: c104.Qoc = c104.Qoc.NONE) -> point.transmit(cause: c104.Cot)
  The qualifier is now part of the info object of command points and can be set via a new info assignment. The cause qualifier does not have a default value anymore so that this argument is obligatory now.
- Changed signature of **point.related_io_address** to accept None as value: ``int`` **->** ``typing.Optional[int]``
  This is necessary to accept a value of 0 as a valid io_address.
- Changed signature of **point.on_receive(...)** callback signature from ``(point: c104.Point, previous_state: dict, message: c104.IncomingMessage) -> c104.ResponseState`` to ``(point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState`` \
  The argument ``previous_state: dict`` was replaced by argument ``previous_info: c104.Information``. Since all relevant is accessible via the info object, a dict is not required anymore. Instead, the previous info object will be provided.
- Added callback **point.on_timer(...)** \
  Callback signature function: ``(point: c104.Point) -> None`` \
  Register callback signature: ``point.on_timer(callable=on_timer, interval_ms=1000)`` \
  The *timer_ms* property must be a positive integer and a **multiple of the tick_rate_ms** of the corresponding server or client
- Added read-only property **point.interval_ms**: ``int`` \
  This property defines the interval between two on_timer callback executions. \
  This property can only be changed via the ``point.on_timer(...)`` method

Changed signatures in c104.Station
"""""""""""""""""""""""""""""""""""
- Changed signature of method **station.add_point(...)** \
  Parameter *io_address* accepts a value of ``0``. \
  Parameter *related_io_address*  accepts a value of ``0`` as valid IOA and a value of ``None`` as not set

Changed signatures in c104.IncomingMessage
"""""""""""""""""""""""""""""""""""""""""""
- Added read-only property info: Union[...]
- Removed property command_qualifier, use message.info.qualifier instead
- Removed property connection_string
- Removed property value
- Removed property quality

Changed signatures in c104.Client
""""""""""""""""""""""""""""""""""
- Changed signature of **constructor**
  Reduced default value of argument **command_timeout_ms** from ``1000ms`` to ``100ms``. \
  Reduced default value of argument **tick_rate_ms** from ``1000ms`` to ``100ms``. \
  The minimum tick rate is ``50ms``.
- Added read-only property **client.tick_rate_ms**: ``int``

Changed signatures in c104.Connection
""""""""""""""""""""""""""""""""""""""
- Added read-only property **connection.connected_at**: ``typing.Optional[datetime.datetime]``
- Added read-only property **connection.disconnected_at**: ``typing.Optional[datetime.datetime]``
- Add c104.Init.MUTED to connect to a server without activating the message transmission.
- Removed c104.ConnectionState values: OPEN_AWAIT_UNMUTE, OPEN_AWAIT_INTERROGATION, OPEN_AWAIT_CLOCK_SYNC
  The connection will change from CLOSED_AWAIT_OPEN to OPEN_MUTED, will then execute the init commands, if any and change the state afterwards to OPEN if init != c104.Init.MUTED. The intermediary states are not required anymore.
- Instead of using to wait for a connection establishment:
  while not connection.is_connected:
  time.sleep(1)
  wait for state open so that not only connection is established but also init commands are finished
  while connection.state != c104.ConnectionState.OPEN:
  time.sleep(1)

Changed signatures in c104.Server
""""""""""""""""""""""""""""""""""
- Changed signature of **constructor** \
  Add argument **select_timeout_ms** to constructor with default value ``100ms`` \
  Reduced default value of **tick_rate_ms** from ``1000ms`` to ``100ms``. \
  The minimum tick rate is 50ms.
- Added read-only property **client.tick_rate_ms**: ``int``

Bugfixes
^^^^^^^^^^
- Read property **IncomingMessage.raw** caused SIGABRT
- **Server.active_connection_count** counts also inactive open connections
- fix select detection in **c104.explain_bytes_dict(...)**
- **point.transmit(...)** throws an exception if the same point is in an active transmission
- auto set environment variable **PYTHONUNBUFFERED** to avoid delayed print output from Python callbacks

v1.18
-------
- Add support for Qualifier of Command for single, double and regulating step commands
- Fix transmit updated_at timestamp for time aware point
- c104.Point.set method signature improved (non-breaking):
  - Add keyword argument timestamp_ms to allow setting a points value in combination with an updated_at_ms timestamp
  - Improve value argument to support instances of type c104.Double and c104.Step as setter for c104.Point.value does
- Improve GIL handling for methods station.add_point, server.stop and client.stop

v1.17
-------
- Fix (1.17.1): Fix select-and-execute for C_SE_NA
- Fix (1.17.1): Fix armv7 build

- Add optional feature **Select-And-Execute** (also called Select-Before-Execute)
  - Add enum c104.CommandMode
  - Add properties point.command_mode, point.selected_by and incomingmessage.is_select_command
  -  on_receive callback argument previous_state contains key selected_by
  - Add select field to explain_bytes and explain_bytes_dict

- Fix free command response state key if command was never send
- Improve point transmission handling
- Improve documentation

v1.16
-------
- Add feature TLS (working versions: SSLv3.0, TLSv1.0, TLSv1.1, TLSv1.2; not working: TLSv1.3)
- Fix potential segmentation fault by using smart pointer with synchronized reference counter between cpp and python
- Improve CMake structure
- Improve reconnect behaviour
- Update lib60870-C to latest

v1.15
-------
- Fix (1.15.2): Fix deadlock between GIL and client-internal mutex.
- Add new Connection callback **on_state_change** (connection: c104.Connection, state: c104.ConnectionState) -> None
- Add new enum c104.ConnectionState (OPEN, CLOSED, ...)
- Allow COT 7,9,10 for command point transmit() from server side to support manual/lazy command responses
- Add new enum c104.ResponseState (FAILURE, SUCCESS, NONE)
- **BC signature of callback server.on_clock_sync changed**
    - Return c104.ResponseState instead of bool
- **BC signature of callback point.on_receive changed**
    - Return c104.ResponseState instead of bool

v1.14
-------
- Fix (1.14.2): Fix potential segmentation fault
- Fix (1.14.1): Add missing option c104.Init.NONE
- Add c104.Init enum to configure outgoing commands after START_DT, defaults to c104.Init.ALL which is equal to previous behaviour
- Clients timeout_ms parameter is used to configure maximum rtt for message in lib60870-C \
  (APCI Parameter t1: max(1, (int)round(timeout_ms/1000)))
- **BC callback signature validation**
    - Allow functools.partial, functools.partialmethod and extra arguments in callbacks that have a default/bound value
    - Ignore arguments with non-empty default value n callback signature validation

v1.13
-------
- Fix (1.13.6): try send clock sync only once after start_dt
- Fix (1.13.5): Silence debug output, update dependencies
- Fix (1.13.4): PointCommand encode REGULATION STEP COMMAND values, windows stack manipulation in server
- Fix (1.13.3): IncomingMessage decode DOUBLE POINT values 0.0, 1.0, 2.0, 3.0
- Fix (1.13.3): IncomingMessage allows 0.0,1.0,2.0,3.0 values for DoubleCommands, message.value returns value instead of IOA
- Fix (1.13.2): Server sends multiple ASDU per TypeID in InterrogationResponse or Periodic transmission if IOs exceed single ASDU size
- **BC for on_clock_sync** \
  Callable must return a bool to provide act-con feedback to client
- **Respond to global CA messages** \
  Fix: Server confirms messages that are addressed at global ca from each local CA with its own address.

v1.12
-------
- **Replace BitSets by Enum flags** \
  Change usage of Debug and Quality attributes
- **Start periodic transmission instantly** after receiving START_DT, do not wait for a first interrogation command

v1.11
-------
- **Add python 3.6 support**
- **Add Windows support**
- **Migrated from boost::python to pybind11** \
  Drop all dependencies to boost libraried and replace bindings by header only template library pybind11.
- **Simplified build process via setuptools and cmake** \
  Integrate lib60870 into cmake to build everything in a single build process.
- **Improve callback handling**
    - *Function:* A **reference** is stored internally with valid reference counter.
    - *Method:* A **reference** to the bounded method is stored internally.

v1.10
-------
- **Add ARM support**
- **New DebugFlag: GIL** \
  Print debug information when GIL is acquired or released.
- **New coding convention for callbacks:**
    - Callback function signature must match perfectly (variable names, order, return and type hints).
    - *Lambda:* Usage of lambda function is **not possible** as type hinting information are not added to the function object itself, only to the namespace the object is stored in.
    - *Function:* A **copy** (type.FunctionType) is stored internally using the same references as the original function to guarantee function existence. (^1.10.2)
    - *Method:* A **reference** to the object is stored internally with the name of the method. (^1.10.2)

v1.9
-------
- **New coding convention:** Caller passes self-reference as first argument to callback functions.
    - Client.on_new_station: Client reference as additional argument in the first place
    - Client.on_new_point: Client reference as additional argument in the first place
    - Connection.on_receive_raw: Connection reference as additional argument in the first place
    - Connection.on_send_raw: Connection reference as additional argument in the first place
    - Server.on_receive_raw: Server reference as additional argument in the first place
    - Server.on_send_raw: Server reference as additional argument in the first place
    - Server.on_connect: Server reference as additional argument in the first place
    - Server.on_clock_sync: Server reference as additional argument in the first place
    - Server.on_unexpected_message: Server reference as additional argument in the first place
