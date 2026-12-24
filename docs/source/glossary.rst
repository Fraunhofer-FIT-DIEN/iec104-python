.. _glossary:

Glossary
########

The words of IEC 60870-5-104 and of c104, in the order in which a beginner meets them. The standard calls the two
sides *controlling station* and *controlled station*; this documentation says client and server, as the classes do.

Stations and addresses
----------------------

.. glossary::

   server
      The controlled station: remote terminal unit (RTU), outstation, substation. It owns the process data, listens
      on a TCP port (2404 by default) and waits for clients. ``c104.Server``

   client
      The controlling station: control station, master, SCADA. It opens the connections. ``c104.Client`` with one
      ``c104.Connection`` per server.

   station
      A part of a server with an address of its own. A server can have several stations, for example one per feeder.
      ``c104.Station``

   common address
      CA, also *common address of ASDU*: the address of a station, 1 to 65534. 65535 is the global address: all
      stations of the server.

   point
      One piece of information of a station: a state, a measured value, a counter, a command. ``c104.Point``

   information object address
      IOA: the address of a point, 1 to 16777215, unique within its station. c104 accepts 0 as well.

   information
      What a point holds: value, quality and time. Its class decides the type of the point.
      ``c104.ShortInfo``, ``c104.SingleCmd`` ... (:ref:`c104.Types`)

   type identification
      The number and name of a kind of information, for example 13, ``M_ME_NC_1``: **M**\ onitored **ME**\ asured
      value, short floating point. ``M_`` is the monitor direction, ``C_`` the control direction, ``P_`` a
      parameter, ``F_`` file transfer. ``c104.Type`` (:ref:`c104.Types`)

   originator address
      OA: a number from 1 to 255 that tells which control station sent a command, 0 if unused. The server returns it
      in its answers.

Directions and causes
---------------------

.. glossary::

   monitor direction
      From the server to the client: states, measured values, counters.

   control direction
      From the client to the server: commands, set points, interrogations, clock synchronization.

   cause of transmission
      COT: why a message is sent. ``SPONTANEOUS`` (the value changed), ``PERIODIC``, ``INTERROGATED_BY_STATION``,
      ``ACTIVATION`` (a command), ``ACTIVATION_CON`` (its confirmation), ``ACTIVATION_TERMINATION`` (its end) ...
      ``c104.Cot``

   spontaneous
      Sent because something changed, without being asked.

   interrogation
      The client asks for all points of a station (station interrogation, ``C_IC_NA_1``) or of one of 16 groups.
      The usual way to get the whole state after a connect. (:doc:`tutorials/discovery`)

   counter interrogation
      The same for counters (integrated totals), optionally with a freeze of the counters before.
      (:ref:`c104.IntegratedTotals`)

   background scan
      A slow, repeated transmission of all values as a safeguard against lost changes, cause ``BACKGROUND_SCAN``.

   end of initialization
      A message of a station that it started and is ready (``M_EI_NA_1``). A client usually repeats its
      interrogation then.

Commands
--------

.. glossary::

   command
      A message in control direction that changes something: switch (``c104.SingleCmd``, ``c104.DoubleCmd``),
      step (``c104.StepCmd``) or set point (``c104.ShortCmd`` ...). (:doc:`tutorials/commands`)

   activation, confirmation, termination
      The three messages of a command: the client sends the activation (ACT), the server answers with the
      confirmation (ACT_CON), positive or negative, and after the execution with the termination (ACT_TERM).

   positive, negative
      A confirmation is positive if the server accepts the command, negative if it refuses. The P/N bit of the
      message.

   direct command
      A command that is executed at once.

   select and execute
      A command in two steps: *select* reserves the point for one client, *execute* carries the command out. It
      protects against wrong and concurrent operation. ``c104.CommandMode``

   qualifier
      An addition to a command or request: the kind of pulse of a switching command (``c104.Qoc``), the group of
      an interrogation (``c104.Qoi``), the kind of a parameter (``c104.Kpa``).

   return information
      The state a server reports after a command changed it, cause ``RETURN_INFO_REMOTE``.

Quality and time
----------------

.. glossary::

   quality
      Flags that tell how far a value can be trusted: invalid, not topical, substituted, blocked, overflow.
      ``c104.Quality``

   time tag
      The time of a measurement or a command, sent with the value: seven octets (CP56Time2a) with milliseconds and
      three flags, without time zone. ``c104.DateTime`` (:doc:`tutorials/timestamps`)

   clock synchronization
      The client sends its time to a station (``C_CS_NA_1``).

   test bit
      Marks a message as test: the receiver must not let it affect the process.

Frames
------

.. glossary::

   ASDU
      Application service data unit: one message of the application, with type identification, cause of
      transmission, common address and one or more information objects.

   APCI, APDU
      The six octets in front of an ASDU (start octet 0x68, length, control fields) are the APCI; APCI and ASDU
      together are the APDU, one frame on the wire.

   I, S and U format
      The three kinds of frames. **I**: carries an ASDU and counts it. **S**: only acknowledges received I frames.
      **U**: controls the connection (STARTDT, STOPDT, TESTFR).

   STARTDT, STOPDT
      Start and stop of the data transfer. A new connection carries no data until the client sent STARTDT; c104
      does that at connect, except with ``c104.Init.MUTED`` and for the standby connections of a redundancy group. A stopped connection is ``OPEN_MUTED`` in c104.

   TESTFR
      Test frame: sent when nothing was received for the time t3, to see whether the other side is still there.

   sequence numbers
      Every I frame carries a send and a receive counter, 15 bits each. They detect lost and repeated frames; a
      wrong number closes the connection.

   k and w
      The windows of the flow control. A sender stops after **k** I frames without acknowledgement (default 12); a
      receiver acknowledges at the latest after **w** frames (default 8).

   t0, t1, t2, t3
      The four supervision times of a connection: for the connect (t0), for an acknowledgement (t1), until an
      acknowledgement is sent without data (t2), until a test frame is sent if nothing is received (t3).
      ``c104.ProtocolParameters``

   redundancy group
      Several connections between one client and one server, of which exactly one carries the data. If it fails,
      another one takes over. (:doc:`tutorials/redundancy`)

   TLS
      Transport layer security: encryption and authentication of a connection with certificates, as IEC 62351-3
      describes it for this protocol. (:doc:`tutorials/tls`)

Files and parameters
--------------------

.. glossary::

   file transfer
      The transport of files in sections and segments, in both directions: disturbance records, event lists,
      configuration. (:doc:`tutorials/files`)

   parameter of measured values
      A setting of a measured value that the client can load: threshold, smoothing factor, limits (``P_ME_NA_1``
      ...). ``c104.ShortParameter`` ...

   integrated total
      A counter, for example of energy, with a sequence number and its own quality. ``c104.BinaryCounterInfo``
