Migrating to v3
===============

This page lists the changes of c104 3 that may require changes in your code, with before/after examples. A change that
came after 3.0.0 names its version.
The complete list is in the :doc:`changelog`.

Timestamps are c104.DateTime
----------------------------

``recorded_at`` and ``processed_at`` of **c104.Information** and **c104.Point** return a **c104.DateTime** instead of a
``datetime.datetime``. A DateTime carries the time quality flags of IEC 60870-5 (``invalid``, ``substituted``,
``daylight_saving_time``) and a timezone. The native datetime is available as ``.value`` (timezone-aware).

Replace

>>> print(point.recorded_at.isoformat())

with

>>> print(point.recorded_at.value.isoformat())

Constructors still accept a ``datetime.datetime``; a naive datetime is still interpreted as local time of the
host, as in v2. Use a DateTime to send time quality flags:

>>> info = c104.SingleInfo(on=True, recorded_at=c104.DateTime(datetime.datetime.now(datetime.timezone.utc), invalid=True))

``.value`` is always timezone-aware: ``<`` or ``>`` against a naive ``datetime.datetime`` raises ``TypeError``, ``==``
is always False without an error. A DateTime is never equal to a ``datetime.datetime``. Compare against a DateTime instead: wrap the datetime to compare
instant and time quality flags, or compare the ``.value`` of both to compare only the instant:

>>> c104.DateTime(expected) == point.recorded_at              # instant and flags (invalid, substituted, summer time)
>>> c104.DateTime(expected).value == point.recorded_at.value  # instant only

The ``date_time`` argument of the **Server.on_clock_sync** callback is a **c104.DateTime**; update the annotation of
your callback, otherwise registering it raises ``ValueError``:

>>> def sv_on_clock_sync(server: c104.Server, ip: str, date_time: c104.DateTime) -> c104.ResponseState:
>>>     print(date_time.value)
>>>     return c104.ResponseState.SUCCESS

Clock synchronization
---------------------

A server answers a clock synchronization command negatively unless an **Server.on_clock_sync** callback is registered
and returns ``c104.ResponseState.SUCCESS``. Register a callback that sets (or deliberately ignores) the clock:

>>> def sv_on_clock_sync(server: c104.Server, ip: str, date_time: c104.DateTime) -> c104.ResponseState:
>>>     return c104.ResponseState.SUCCESS
>>>
>>> my_server.on_clock_sync(callable=sv_on_clock_sync)

The ``ip`` argument of the callback is the address of the client without its port, as in **Server.on_connect**. v2
passed ``"ip:port"``; code that cut the port off (``ip.split(":")[0]``) keeps working, code that compared the whole
string must compare the address only. The port of a client changes with every connection; **Server.peers** lists
``ip`` and ``port`` of the open connections.

Time tags are sent as UTC as in v2. To use local time on the wire, set the timezone on the station of both sides; the
instant of every time tag stays the same:

>>> station.timezone_offset = datetime.timedelta(hours=1)
>>> station.daylight_saving_time = True  # set and reset at the summer time transitions

Create a point
--------------

A point is defined by its information object. ``type=`` still works but emits a ``DeprecationWarning``:

>>> point = station.add_point(io_address=11, type=c104.Type.M_ME_TF_1, report_ms=1000)  # v2, deprecated

becomes

>>> point = station.add_point(io_address=11, info=c104.ShortInfo(0.0), timestamped=True, report_ms=1000)

The point stores a copy of ``info``, so one information object can initialise several points. To keep a type id, for
example in **Client.on_new_point**, use **Information.from_type**; it sets ``recorded_at`` for types with time tag, which
makes the point ``timestamped``:

>>> point = station.add_point(io_address=io_address, info=c104.Information.from_type(point_type))

Information constructors accept plain numbers, e.g. ``c104.ScaledInfo(1234)`` or ``c104.NormalizedInfo(0.5)``, and so
does ``point.value`` for scaled, step and normalized points.

**M_ME_ND_1** points hold a **c104.NormalizedValueInfo**, a subclass of **c104.NormalizedInfo** without quality.
Assigning a plain **c104.NormalizedInfo** to such a point raises ``ValueError``:

>>> point.info = c104.NormalizedValueInfo(actual=0.5)

Point.type and time tags
------------------------

A point sends its information with time tag if ``point.timestamped`` is True (default: True for points created from a
type with time tag, as in v2). ``point.type`` follows that setting, so it returns the same type id as in v2 and changes
when ``timestamped`` is changed. ``point.info.as_type(timestamp)`` returns either form.

**Point.transmit** takes ``timestamp`` to send one transmission in the other form:

>>> point.transmit(cause=c104.Cot.SPONTANEOUS, timestamp=False)

As required by IEC 60870-5-101/104, these transmissions never carry a time tag, regardless of ``timestamped``
(``timestamp=True`` raises ``ValueError``):

* interrogation responses (``INTERROGATED_BY_STATION`` .. ``INTERROGATED_BY_GROUP_16``); they now also contain
  **M_PS_NA_1** and **M_ME_ND_1** points,
* periodic transmissions (``report_ms``, ``PERIODIC``),
* background scan (``BACKGROUND_SCAN``).

Spontaneous transmissions, read responses and counter interrogation responses follow ``timestamped`` as in v2.

A client point accepts its information with and without time tag; in v2 the other form was rejected as mismatched
type id. A server accepts a command in both forms for the same reason.

Collections are tuples
----------------------

``Server.stations``, ``Client.connections``, ``Connection.stations``, ``Station.points`` and ``Batch.points`` return a
``tuple`` instead of a ``list``. As in v2 it is a snapshot; changing it never changed the module. Indexing, ``len()``,
iteration and ``in`` work as before. Replace comparisons with a list and convert where a list is needed:

>>> if station.points == []:  # v2, always False in v3

becomes

>>> if not station.points:
>>>     ...
>>> points = list(station.points)

Information element validation
------------------------------

Values that IEC 60870-5-101/104 does not permit are rejected when an information object is created or changed:

* **c104.DoubleCmd** accepts only ``c104.Double.OFF`` and ``ON``, **c104.StepCmd** only ``c104.Step.LOWER`` and
  ``HIGHER`` (``ValueError``). A server answers a received command with another state negatively.
* Quality flags must belong to the type (``ValueError``): ``Overflow`` only for measured values, step positions, bit
  strings; ``ElapsedTimeInvalid`` only for protection events; no quality at all for **c104.NormalizedValueInfo**.
  Single and double point information never transmitted ``Overflow`` in v2 either.
* Protection event durations are limited to 59999 ms (``OverflowError``).

``qualifier`` of single, double and step commands and the ``cause`` of **Client.on_station_initialized** are a plain
``int`` for values without an enum name (reserved qualifiers 4..31, causes with bit 8 set):

>>> if isinstance(cause, c104.Coi) and cause == c104.Coi.REMOTE_RESET:

Cause of transmission
---------------------

Only the causes of transmission that IEC 60870-5-104 assigns to a type are sent:

* ``report_ms`` sends measured values with ``PERIODIC``, states (single, double, step position, bitstring, packed
  single points) with ``BACKGROUND_SCAN`` and counters with ``SPONTANEOUS``. v2 used ``PERIODIC`` for every type.
* **Point.transmit** and **c104.Batch** raise ``ValueError`` for another cause, e.g. a single point with ``PERIODIC``.
  ``strict=False`` sends it anyway, for test tools only:

>>> point.transmit(cause=c104.Cot.PERIODIC, strict=False)

* The automatic return information of ``related_io_autoreturn`` uses ``RETURN_INFO_REMOTE`` for single, double and
  step position points and ``SPONTANEOUS`` for any other related point, e.g. a measured value related to a set-point
  command.

Negative replies
----------------

A server answers each rejected ASDU exactly once, with the mirrored ASDU, P/N = 1 and COT 44 (unknown type), 45
(unknown cause), 46 (unknown common address) or 47 (unknown information object address). v2 sent an additional
negative ACT_CON in these cases. Masters that waited for that ACT_CON must accept the mirror instead; a c104 client
already treats it as a failed command. Telegrams that v2 ignored, such as types IEC 60870-5-104 excludes or a command
to the global common address, are now answered the same way.

Interrogation groups
--------------------

A server answers group interrogations (``c104.Qoi.GROUP_1`` .. ``GROUP_16``) with the points of that group; assign
groups with ``point.groups = [1, 3]``. In v2 group interrogations were refused and reported to
**Server.on_unexpected_message** with ``UNIMPLEMENTED_GROUP``; that callback now only sees undefined qualifiers.

With the global common address every station answers on its own, ACT_CON, data and ACT_TERM, one station after the
other.

Counter interrogation
---------------------

Counter interrogations of counter groups (``c104.Rqt.GROUP_1`` .. ``GROUP_4``) are answered with the counters of that
group (``point.groups``). A master may freeze and reset counters (``c104.Frz``) only if the server allows it:

>>> server.counter_freeze_enabled = True  # any connected master can then freeze and reset counters

Once a counter is frozen, the frozen reading is transmitted instead of the running value (``info.frozen_value``);
counters that are never frozen are reported with their running value as in v2. The frozen reading gets the next
sequence number and CY/CA: the flags the application set, plus carry after a wrap of the running value and adjusted
after a reset.

A server can also freeze a counter itself with ``point.freeze(reset=False)``. With ``point.transmit_on_freeze = True``
the frozen reading is sent to all clients with cause SPONTANEOUS after every freeze, local or by command; the time tag
(``timestamped``) is the time of the freeze. The four operating modes of IEC 60870-5-101 7.4.8:

=====  ==========================================  =====================================================
Mode   Freeze                                      Transmission
=====  ==========================================  =====================================================
A      ``point.freeze()`` (application timer)      spontaneous, ``transmit_on_freeze = True``
B      ``point.freeze()`` (application timer)      counter interrogation by the client
C      client command, ``counter_freeze_enabled``  counter interrogation by the client
D      client command, ``counter_freeze_enabled``  spontaneous, ``transmit_on_freeze = True``
=====  ==========================================  =====================================================

``report_ms`` on a counter does not freeze: it keeps sending the counter with cause SPONTANEOUS at that interval as in
v2 (the frozen reading once the counter was frozen). Substations usually freeze on a clock grid, e.g. every full quarter
hour; run such a timer in the application and call ``point.freeze()``.

Activation termination
----------------------

A server now sends the activation termination (ACT_TERM) after the positive ACT_CON of executed direct single, double,
regulating step and set-point commands too, as IEC 60870-5-101 7.4.7 requires; v2 sent it for select-and-execute
commands only. ACT_TERM is built from the EXECUTE command and follows the ACT_CON and the return information
(``related_io_autoreturn``). It is no longer sent after a negative ACT_CON, on a select timeout or when the expired
selection of another client is taken over, and not when ``on_receive`` returned ``c104.ResponseState.NONE`` (the
application confirms and terminates itself with ``point.transmit()``).

>>> server.send_activation_termination = False      # v2: ACT_TERM for select-and-execute commands only
>>> server.setpoint_activation_termination = True   # default, optional for set-points
>>> server.bitstring_activation_termination = False # default

A client keeps the v2 behaviour: ``Point.transmit()`` of a direct command completes on the ACT_CON, a select-and-execute
command waits for the ACT_TERM. To wait for the ACT_TERM of direct commands too:

>>> connection.await_activation_termination = True

End of initialization
---------------------

A server now announces every start: when the first connection is started after ``server.start()``, each station sends an
end of initialization (M_EI_NA_1) with cause ``c104.Coi.LOCAL_POWER_ON`` (IEC 60870-5-101 7.4.1, IEC 60870-5-104 10.3).
Stations that announce a remote reset after a reset process command send ``c104.Coi.REMOTE_RESET`` instead. Later
connections get no announcement; ``station.signal_initialized()`` still sends one on request.

>>> server.auto_end_of_initialization = False  # v2: only station.signal_initialized() sends M_EI_NA_1

A client now repeats the initialization of a connection when a station reports the end of its initialization
(IEC 60870-5-101 7.4.5): ``client.on_station_initialized`` is called first, then the procedure selected by the
connection's ``init`` parameter runs again (station interrogation and/or clock synchronization, to the global common
address). Connections with ``c104.Init.NONE`` or ``c104.Init.MUTED`` and stopped connections are not re-initialized, and
a burst of end of initialization messages queues one re-initialization at most. A re-initialization does not change the
connection state.

>>> connection.reinit_on_end_of_initialization = False  # v2: the callback only

Read commands
-------------

A server answers a read command (C_RD_NA_1) with the requested object and cause ``REQUEST`` only, a refused read with the
mirrored request and COT 44..47 (IEC 60870-5-101 7.3.4.3). v2 also sent a mirrored read with ``ACTIVATION_CON``.
``point.read()`` of c104 completes on the object as before; other masters must not wait for a confirmation.

Requests on a stopped connection
--------------------------------

Interrogation, counter interrogation, clock synchronization, test and read requests and commands return ``False``
without sending while the data transfer is stopped (before STARTDT was confirmed, e.g. with ``c104.Init.MUTED``, or
after ``connection.mute()``), as IEC 60870-5-104 5.3 requires:

>>> connection.unmute()                # start the data transfer first
>>> while connection.state != c104.ConnectionState.OPEN:  # and wait for the confirmation
...     time.sleep(0.05)
>>> connection.interrogation(common_address=47)

Protocol parameters
-------------------

* ``connection_timeout`` (t0) defaults to 30 s as in IEC 60870-5-104 9.6 (v2: 10 s). Set it if you relied on 10 s:

>>> connection.protocol_parameters.connection_timeout = 10

* ``confirm_interval`` (t2) must be smaller than ``message_timeout`` (t1), and every value must be in the range of
  IEC 60870-5-104 (``ValueError``). When changing both, set t1 first when increasing and t2 first when decreasing.
* Parameters can only be written while the server is stopped or the connection is closed (``RuntimeError``), and
  ``send_window_size`` (k) of a connection only before its first connect. Configure them before ``start()`` or
  ``connect()``.

Test command
------------

The test command without time tag (C_TS_NA_1) is excluded by IEC 60870-5-104. ``connection.test(with_time=False)``
raises ``ValueError``; ``with_time`` is deprecated:

>>> connection.test(common_address=47)  # C_TS_TA_1, the default

Counter quality flags
---------------------

``c104.BinaryCounterQuality.Carry`` and ``Adjusted`` had swapped bit values; they now follow IEC 60870-5-101 7.2.6.9
(CY = 0x20, CA = 0x40). Received counters reported a carry as adjusted and vice versa. Code that compares the flags by
name is unaffected; code that used the integer values must swap them.

Callbacks
---------

A callback that raises or returns a value of the wrong type stays registered (v2: it was removed after the first error)
and the request is refused: ``Server.on_connect`` rejects the connection, ``Server.on_clock_sync`` answers negatively,
``Point.on_receive`` answers with ``c104.ResponseState.FAILURE``. The exception goes to ``sys.unraisablehook``:

>>> import sys
>>> sys.unraisablehook = lambda unraisable: alert(unraisable.exc_value)

If ``Point.on_receive`` returns ``FAILURE``, raises or returns an invalid value, the point keeps ``previous_info``
after the callback returned. ``Point.info = info`` stores a copy, so the assigned object is never changed and several
points no longer share one object.

Since 3.0.1 a callback never waits, neither for a response nor for a thread (3.0.0 refused this only in a callback of
the same connection, client or server). A callback blocks the thread that called it, and
two objects whose callbacks waited for each other never returned:

* A call that waits for a response of the remote side raises ``RuntimeError`` in every callback: ``Point.read``,
  ``Point.transmit`` of a command, the file transfers, ``Connection.activate`` and the commands of ``Connection`` with
  ``wait_for_response=True`` (v2: possible in the callbacks that do not run on the thread of a connection, for example
  ``Point.on_timer`` and the callbacks of a server; a deadlock in a callback of the same connection). Send without
  waiting and handle the answer in its own callback, or hand the call to another thread:

  >>> def on_timer(point: c104.Point) -> None:
  ...     connection.interrogation(common_address=47, wait_for_response=False)  # v2: waited for the result
  ...     work.put(point.read)  # or: a worker thread of the application calls it and gets the result

* In a callback on the receive thread of a connection (``Point.on_receive`` of a client, ``Connection.on_receive_asdu``,
  ``Client.on_new_station``, ``on_new_point``, ``on_station_initialized``), everything sent on a client connection, the same or another one, is sent after the
  callback returned; the return value only says that the call is queued (v2: a call on another connection ran at once).
* ``Server.stop()`` and ``Client.stop()`` raise ``RuntimeError`` in every callback, also in a callback of another
  object (v2: deadlock in a callback of the same object, possible in all others); call them from another thread.
* ``Connection.connect()``, ``Connection.disconnect()``, ``Client.remove_connection()``, ``Client.disconnect_all()``
  and ``Client.reconnect_all()`` return at once in every callback, the link is closed or opened afterwards (v2: they
  returned when it was done, except in a callback of the same connection, where they blocked forever).

A call that waits for a response returns ``False`` as soon as the connection is closed (since 3.0.1, before: after the
command timeout). See :ref:`c104.SecurityAudits`, section "Sending from a callback".

Select and execute
------------------

In ``c104.CommandMode.SELECT_AND_EXECUTE`` a server refuses an EXECUTE whose type, value or qualifier differs from the
SELECT with a negative ACT_CON; the selection stays valid for the matching EXECUTE. Commands with the test bit or the
P/N bit set are refused with COT 45 (``UNKNOWN_COT``) and reported to ``Server.on_unexpected_message``. A refused
deactivation is answered with a negative DEACT_CON instead of a negative ACT_CON.

Transport security
------------------

* ``set_certificate``, ``set_ca_certificate`` and ``add_allowed_remote_certificate`` raise ``ValueError`` for a file
  that is not a regular file or cannot be parsed; ``set_certificate`` can be called once per instance.
* ``set_version`` refuses SSL 3.0, TLS 1.0 and 1.1 and ``max`` below ``min``; ``set_ciphers`` refuses NULL ciphers and
  values that are not a ``c104.TlsCipher``; ``set_hostname_verification`` refuses names over 255 bytes.
* One ``c104.TransportSecurity`` serves either servers or clients (``ValueError`` otherwise); create one per role:

>>> server_tls = c104.TransportSecurity(validate=True, only_known=True)
>>> client_tls = c104.TransportSecurity(validate=True, only_known=True)

* A ``c104.TransportSecurity`` is read-only as soon as it is passed to a ``c104.Server`` or a ``c104.Client``; a setter
  then raises ``ValueError``.

Other changes
-------------

* ``recorded_at`` must be representable as CP56Time2a: from 2000-01-01 to 2099-12-31 (UTC), otherwise ``ValueError``.
* ``c104.ProtectionCircuitInfo`` takes ``circuits`` and ``relay_operating_ms`` as documented (v2: ``events`` and
  ``relay_duration_ms``).
* A ``c104.Batch`` of type M_EP_TE_1 or M_EP_TF_1 holds one point; a second one raises ``ValueError``.
* ``c104.StepInfo`` takes ``position`` as documented (v2: ``state``).
* A number outside the range of its class (``c104.UInt7(200)``) raises ``OverflowError`` (v2: ``IndexError``).
* ``point.related_io_address`` is ``None`` if it was not set (v2: 0, which is a valid address).
* ``connection.disconnected_at`` is ``None`` for a connection that was never open (since 3.0.1, before: 1970-01-01).
* ``repr(point)`` contains ``timestamped``.

Common address of a station
---------------------------

``add_station`` raises ``ValueError`` for common address 0 (not used, IEC 60870-5-101 7.2.4) and 65535 (the global
address), on server and client, as the documentation always said. v2 accepted both. A client without
``on_new_station`` callback no longer creates stations for frames that carry these addresses.

>>> server.add_station(common_address=0)  # v3: ValueError, use 1..65534

Test bit
--------

A client no longer stores the value of received monitoring and parameter frames that carry the test bit (T = 1,
IEC 60870-5-101 7.2.3: data generated during a test must not affect the process). ``point.on_receive`` is still called
for them; the point keeps its previous value, ``message.is_test`` tells the frames apart.

>>> connection.accept_test_frames = True  # v2: test frames update the point like any other frame

A server sets the test bit with ``point.transmit(cause=c104.Cot.SPONTANEOUS, test=True)`` or
``c104.Batch(..., test=True)``.
