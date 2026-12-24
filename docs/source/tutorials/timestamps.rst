Time tags
#########

A time tag says when a value was measured or when a command was given. The protocol sends it as seven octets
(CP56Time2a): a wall clock with milliseconds and three flags, but without time zone. Python has
``datetime.datetime``, with or without time zone. ``c104.DateTime`` stands between the two.

This tutorial goes from a ``datetime.datetime`` to every time option of the protocol; the script
``examples/tutorials/timestamps.py`` runs all six steps in a row.

.. list-table::
   :header-rows: 1
   :widths: 8 42 50

   * - Step
     - Subject
     - What is used
   * - 1
     - ``datetime.datetime`` and ``c104.DateTime``
     - ``c104.DateTime``, its ``value`` and flags
   * - 2
     - with or without time tag
     - ``Point.timestamped``, ``Point.transmit(timestamp=...)``
   * - 3
     - where the time comes from
     - ``recorded_at``, ``processed_at``, ``Station.auto_time_substituted``
   * - 4
     - time zone and summer time
     - ``Station.timezone_offset``, ``Station.daylight_saving_time``
   * - 5
     - clock synchronization
     - ``Connection.clock_sync``, ``Server.on_clock_sync``, ``Station.clock_sync_timeout``
   * - 6
     - commands with time tag
     - ``Server.max_command_delay``, ``Server.on_late_command``, ``Server.require_command_time_tag``,
       ``Connection.test``

The script uses one moment for all measurements, so the output is easy to compare:

.. literalinclude:: ../../../examples/tutorials/timestamps.py
   :start-after: PORT = 2404
   :end-before: ONE_SECOND

Step 1: datetime.datetime and c104.DateTime
-------------------------------------------

**Goal:** turn a Python time into a time tag and back, and know what the flags mean. This step needs no
connection.

.. literalinclude:: ../../../examples/tutorials/timestamps.py
   :pyobject: step_1_datetime

.. code-block:: text

   --- step 1: datetime.datetime and c104.DateTime
   UTC        2026-07-01T12:00:00.250+00:00
   UTC+1      2026-07-01T13:00:00.250+01:00, offset 1:00:00, equal: True
   naive      same moment as naive.astimezone(): True
   flags      2026-07-01T12:00:00.250+00:00 IV SB, equal: False
   flags off  2026-07-01T12:00:00.250+00:00, equal: True
   value      datetime.datetime(2026, 7, 1, 12, 0, 0, 250000, tzinfo=datetime.timezone.utc)
   later      True
   1999       ValueError: the years 2000 to 2099 can be sent

What to take from it:

* A ``c104.DateTime`` is a **moment** plus the wall clock it is shown on. Two time tags of the same moment are equal,
  whatever their time zone.
* A ``datetime.datetime`` **with** time zone is taken as it is. One **without** time zone is read as local time of the
  computer the program runs on, as ``datetime.datetime.astimezone()`` does. Use times with time zone
  (``datetime.datetime.now(datetime.timezone.utc)`` or ``c104.DateTime.now()``) and a program behaves the same on
  every computer.
* Wherever c104 takes a time, it takes both: a ``c104.DateTime`` or a ``datetime.datetime``. The ``c104.DateTime`` is
  only needed for the flags.
* ``value`` is always a ``datetime.datetime`` with time zone, so it can be compared with and subtracted from any other
  one with time zone. Comparing it with one without time zone raises ``TypeError``, as Python does.
* A time tag is sent with a resolution of one millisecond.

The three flags of a time tag:

.. list-table::
   :header-rows: 1
   :widths: 12 28 60

   * - Shown as
     - Attribute
     - Meaning
   * - ``IV``
     - ``invalid``
     - the clock that took the time is not to be trusted, for example because it was never set
   * - ``SB``
     - ``substituted``
     - the time was not taken where the value was measured; a device on the way added it
   * - ``SU``
     - ``daylight_saving_time``
     - the wall clock includes summer time

The flags are part of the comparison: a time tag with ``IV`` is not equal to the same moment without. To compare the
moments only, compare ``value``.

Step 2: with or without time tag
--------------------------------

**Goal:** decide whether a point is sent with time tag, for the point and for a single transmission.

Most information exists in two forms with two type identifications: a measured value as short floating point number
is ``M_ME_NC_1`` without and ``M_ME_TF_1`` with time tag. In c104 both are one information class, ``c104.ShortInfo``;
the point attribute ``timestamped`` selects the form.

.. literalinclude:: ../../../examples/tutorials/timestamps.py
   :start-after: # step 2: the same measured value
   :end-before: # step 5:
   :dedent: 4

.. literalinclude:: ../../../examples/tutorials/timestamps.py
   :pyobject: step_2_with_or_without

The client prints the type, the cause and the time tag of whatever arrives:

.. literalinclude:: ../../../examples/tutorials/timestamps.py
   :pyobject: on_receive

.. code-block:: text

   --- step 2: with or without time tag
   SV  IOA 10 is Type.M_ME_TF_1, IOA 11 is Type.M_ME_NC_1
   CL  <-- IOA 10 Type.M_ME_TF_1 Cot.SPONTANEOUS: 2026-12-19T02:48:47.962+00:00 (read-only)
   CL  <-- IOA 11 Type.M_ME_NC_1 Cot.SPONTANEOUS: no time tag
   CL  <-- IOA 10 Type.M_ME_NC_1 Cot.SPONTANEOUS: no time tag
   CL  <-- IOA 11 Type.M_ME_TF_1 Cot.SPONTANEOUS: 2026-12-19T02:48:48.337+00:00 (read-only)
   CL  <-- IOA 10 Type.M_ME_NC_1 Cot.INTERROGATED_BY_STATION: no time tag
   CL  <-- IOA 11 Type.M_ME_NC_1 Cot.INTERROGATED_BY_STATION: no time tag
   SV  ValueError: Cause of transmission PERIODIC does not allow a time tag (IEC 60870-5-104 clause 9)

* ``timestamped`` is the rule of the point, ``transmit(timestamp=True)`` or ``timestamp=False`` the exception for
  one transmission.
* The protocol forbids a time tag in the answers to an interrogation and in periodic and background transmissions.
  There c104 sends the form without, whatever the point says, and refuses ``timestamp=True``.
* The client needs no setting: a client point takes its information in both forms. ``recorded_at`` is ``None`` if
  the last message carried no time tag.
* ``timestamped`` is an attribute of the single point. An information created from a type with time tag,
  ``c104.Information.from_type(c104.Type.M_ME_TF_1)``, sets it for its point (:ref:`c104.Types`).

Step 3: where the time comes from
---------------------------------

**Goal:** send the time of the measurement, and know which time is sent if the application gives none.

.. literalinclude:: ../../../examples/tutorials/timestamps.py
   :pyobject: step_3_source_and_flags

.. code-block:: text

   --- step 3: where the time comes from
   CL  <-- IOA 10 Type.M_ME_TF_1 Cot.SPONTANEOUS: 2026-07-01T12:00:00.250+00:00 (read-only)
   CL  <-- IOA 10 Type.M_ME_TF_1 Cot.SPONTANEOUS: 2026-07-01T12:00:00.250+00:00 IV (read-only)
   SV  IOA 10 recorded less than a second ago
   CL  <-- IOA 10 Type.M_ME_TF_1 Cot.SPONTANEOUS: 2026-12-19T02:48:48.693+00:00 (read-only)
   SV  IOA 11 recorded_at is None
   CL  <-- IOA 11 Type.M_ME_TF_1 Cot.SPONTANEOUS: 2026-12-19T02:48:48.794+00:00 (read-only)
   CL  <-- IOA 11 Type.M_ME_TF_1 Cot.SPONTANEOUS: 2026-12-19T02:48:48.895+00:00 SB (read-only)
   CL  IOA 11 recorded_at is read-only: True, arrived less than a second ago
   CL  ValueError: DateTime is read-only (received from a peer)

A point has two times:

.. list-table::
   :header-rows: 1
   :widths: 18 41 41

   * - Attribute
     - On the server
     - On the client
   * - ``recorded_at``
     - the time of the measurement, set by the application; ``None`` for a point without time tag
     - the time tag of the last message, read-only; ``None`` if it carried none
   * - ``processed_at``
     - when the information was assigned or sent last
     - when the last message arrived

Which time a server sends:

1. The application assigned a whole information with ``recorded_at``: this time, with its flags. This is the right way
   for a value that was measured earlier, for example one read from a device with its own clock.
2. The application assigned only a value to a point with ``timestamped``: the time of the assignment.
3. The point has no ``recorded_at`` and is sent with time tag all the same: ``processed_at``, which is then the
   time of the transmission. Strictly speaking this time was not taken at the source. With ``Station.auto_time_substituted = True`` such time tags carry the flag
   ``SB``; the default is False, as in v2.

A received time tag cannot be changed. To pass it on with another flag, as a gateway may have to, build a new one:
``c104.DateTime(point.recorded_at.value, substituted=True)``.

Step 4: time zone and summer time
---------------------------------

**Goal:** an outstation whose clock shows local time, and a control station that reads it correctly.

A time tag has no time zone. Both sides have to know on which wall clock the outstation runs; this is agreed for
the installation, not negotiated by the protocol. In c104 it is a setting of the station, on both sides.

.. literalinclude:: ../../../examples/tutorials/timestamps.py
   :pyobject: step_4_time_zone

.. code-block:: text

   --- step 4: time zone and summer time of a station
   CL  <-- IOA 10 Type.M_ME_TF_1 Cot.SPONTANEOUS: 2026-07-01T14:00:00.250+00:00 (read-only)
   CL  <-- IOA 10 Type.M_ME_TF_1 Cot.SPONTANEOUS: 2026-07-01T14:00:00.250+02:00 SU (read-only)
   CL  the same moment as measured: True, in UTC: 2026-07-01 12:00:00.250000+00:00

* The server changes the wall clock, never the moment: the measurement of 12:00 UTC goes out as 14:00 with the flag
  ``SU``. The application keeps working with any time zone it likes.
* The first line shows the classic mistake. The client station still has the default, UTC, and reads 14:00 as
  14:00 UTC: two hours late. Nothing in the message could tell it.
* ``timezone_offset`` is the offset **without** summer time. ``daylight_saving_time`` adds one hour and sets the flag
  ``SU``; the application sets and resets it at the two changes of the year. For a station on UTC, the default,
  nothing is to do.
* The settings belong to the station, so a control station can talk to outstations in different time zones.

.. note::

   Many installations run their outstations on UTC to avoid the two changes of the year: in the night of the change
   back, one hour of wall clock passes twice. If local time is required, set ``daylight_saving_time`` on both sides
   at the same moment.

Step 5: clock synchronization
-----------------------------

**Goal:** the control station sets the clocks of the outstations, and an outstation marks its time tags as long as
nobody did.

.. literalinclude:: ../../../examples/tutorials/timestamps.py
   :pyobject: before_clock_sync

.. literalinclude:: ../../../examples/tutorials/timestamps.py
   :pyobject: step_5_clock_sync

.. code-block:: text

   --- step 5: clock synchronization
   SV  clock synchronized: False
   CL  <-- IOA 10 Type.M_ME_TF_1 Cot.SPONTANEOUS: 2026-07-01T14:00:00.250+02:00 SU IV (read-only)
   SV  clock synchronization from 127.0.0.1: wall clock 04:48, UTC offset 2:00:00, my clock differs by less than a second
   CL  --> clock synchronization: confirmed
   SV  clock synchronized: True
   CL  <-- IOA 10 Type.M_ME_TF_1 Cot.SPONTANEOUS: 2026-07-01T14:00:00.250+02:00 SU (read-only)

* ``Connection.clock_sync`` sends the clock synchronization command (C_CS_NA_1) with the time of the client's
  computer, taken at the moment of sending. Another time can be given with ``date_time=``. The time goes out on the
  wall clock of the station, here with the settings of step 4; with common address 65535, to all stations, it is sent
  as UTC.
* ``c104.Init.CLOCK_SYNC`` and ``c104.Init.ALL`` (the default of ``add_connection``) send it after every connect, as
  in :doc:`first_steps`. To repeat it, call ``clock_sync`` from a timer, for example once per hour.
* ``Server.on_clock_sync`` gets the time as ``c104.DateTime``, already a moment. c104 does **not** change the clock
  of the computer; if the device has a clock to set, this callback is the place. ``SUCCESS`` confirms the command,
  ``FAILURE`` refuses it. A server without this callback refuses every clock synchronization: nothing would take the
  time.
* ``Station.clock_sync_timeout`` is the supervision: while no synchronization was accepted since the server started,
  or the last one is older than the interval, every time tag of the station goes out with ``IV``. The default is
  ``None``: no supervision, the time tags are sent as the application gave them. ``Station.clock_synchronized`` tells
  the state.

Step 6: commands with time tag
------------------------------

**Goal:** an outstation that does not execute a command which was on its way for too long.

A command that was held up in a network, a gateway or a queue may arrive when it no longer fits the state of the
plant. With a time tag the outstation can tell.

.. literalinclude:: ../../../examples/tutorials/timestamps.py
   :start-after: # step 6: a command
   :end-before: return server
   :dedent: 4

.. literalinclude:: ../../../examples/tutorials/timestamps.py
   :pyobject: on_late_command

.. literalinclude:: ../../../examples/tutorials/timestamps.py
   :pyobject: step_6_commands

.. code-block:: text

   --- step 6: commands with time tag
   SV  <-- IOA 20 Type.C_SC_NA_1: True, no time tag
   CL  --> Type.C_SC_NA_1: confirmed
   SV  <-- IOA 20 Type.C_SC_TA_1: False, with time tag
   CL  --> Type.C_SC_TA_1: confirmed
   SV  dropped Type.C_SC_TA_1, its time tag is 30 s old
   CL  --> Type.C_SC_TA_1, 30 s old: NO ANSWER
   CL  --> Type.C_SC_NA_1: REFUSED
   CL  --> test command with time tag: mirrored

* A command point is ``timestamped`` like any other point; the type changes from ``C_SC_NA_1`` to ``C_SC_TA_1``. A
  server point takes both forms.
* ``Server.max_command_delay`` is the limit. A command with a time tag older than that, further in the future than
  that, or with the flag ``IV`` is dropped: it is not executed and, as the standard demands, **not answered**. The
  client sees only that no confirmation arrives; ``transmit`` returns False after ``command_timeout_ms`` of the
  client. On the server ``Server.on_late_command`` is the only trace. The default is ``None``: no check, as in v2.
* The check compares the time tag with the clock of the server's computer. It only works if both clocks agree, so
  it belongs together with the clock synchronization of step 5. The limit must leave room for the difference of the
  clocks and the time on the way.
* ``Server.require_command_time_tag = True`` refuses commands without time tag with a negative confirmation; an
  attacker cannot avoid the check by leaving the time tag out. The default is False.
* ``Connection.test`` sends the test command with the time of the client (C_TS_TA_1), the only form IEC 60870-5-104
  allows. The outstation mirrors it; the control station knows that the whole way works.

All options at a glance
-----------------------

.. list-table::
   :header-rows: 1
   :widths: 34 16 50

   * - Option
     - Default
     - Effect
   * - ``Point.timestamped``
     - by type
     - send the point with time tag
   * - ``Point.transmit(timestamp=...)``
     - ``None``
     - one transmission with or without, ``None`` follows the point
   * - ``recorded_at`` of an information
     - ``None``
     - the time of the measurement or of the command
   * - ``DateTime.invalid``
     - False
     - flag ``IV``: the time is not to be trusted
   * - ``DateTime.substituted``
     - False
     - flag ``SB``: the time was not taken at the source
   * - ``DateTime.daylight_saving_time``
     - False
     - flag ``SU``: the wall clock includes summer time
   * - ``Station.timezone_offset``
     - 0
     - wall clock of the station against UTC, without summer time
   * - ``Station.daylight_saving_time``
     - False
     - the wall clock of the station includes summer time at present
   * - ``Station.auto_time_substituted``
     - False
     - flag ``SB`` for time tags taken from ``processed_at``
   * - ``Station.clock_sync_timeout``
     - ``None``
     - flag ``IV`` for all time tags while the clock is not synchronized
   * - ``Connection.clock_sync``
     -
     - send the time of the control station to an outstation
   * - ``Server.on_clock_sync``
     - refuse
     - take or refuse the time of the control station
   * - ``Server.max_command_delay``
     - ``None``
     - drop commands with an old, future or invalid time tag
   * - ``Server.on_late_command``
     -
     - learn about a dropped command
   * - ``Server.require_command_time_tag``
     - False
     - refuse commands without time tag
   * - ``Connection.test``
     - with time
     - test command with time tag

The whole script
----------------

.. literalinclude:: ../../../examples/tutorials/timestamps.py
   :pyobject: build_server

.. literalinclude:: ../../../examples/tutorials/timestamps.py
   :pyobject: build_client

.. literalinclude:: ../../../examples/tutorials/timestamps.py
   :pyobject: main

The reference of the class is :ref:`c104.DateTime`.

Next: :doc:`files`.
