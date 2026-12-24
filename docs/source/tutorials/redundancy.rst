Redundancy groups
#################

A single connection is a single point of failure: one broken cable and the control station is blind. The protocol
therefore allows several connections between a control station and an outstation, over separate networks. They form
a **redundancy group**: all of them are open, exactly one carries the data. This tutorial builds such a pair; the
script ``examples/tutorials/redundancy.py`` runs all five steps in a row.

.. list-table::
   :header-rows: 1
   :widths: 8 42 50

   * - Step
     - Subject
     - What is used
   * - 1
     - two connections, one carries the data
     - ``c104.ServerMode``, ``Client.add_redundancy_group``, ``Connection.is_started``
   * - 2
     - switch over by hand
     - ``Connection.activate``
   * - 3
     - the active connection fails
     - nothing new: the group takes care of it
   * - 4
     - events while no connection is there
     - ``Server.queued_message_count``
   * - 5
     - two control stations
     - ``Server.add_redundancy_group``

Words of this tutorial
----------------------

* A connection is **open** when the TCP connection stands. It is **started** when the client sent STARTDT: only then
  data flows. A connection that is open and not started is the *standby*; it exchanges test frames, so both sides
  notice if it breaks.
* In c104 a connection that is open and stopped has the state ``OPEN_MUTED``, a started one ``OPEN``;
  ``Connection.is_started`` tells the two apart.

The script stands for two networks with the loopback addresses ``127.0.0.1`` and ``127.0.0.2``. Linux and Windows
answer on both; on macOS the second one has to be added first (``sudo ifconfig lo0 alias 127.0.0.2``, and
``127.0.0.3`` for step 5).

Step 1: two connections, one carries the data
---------------------------------------------

**Goal:** the control station reaches the outstation on two ways and uses one of them.

Both sides have to know. The server gets a mode when it is created:

.. literalinclude:: ../../../examples/tutorials/redundancy.py
   :pyobject: build_server

.. literalinclude:: ../../../examples/tutorials/redundancy.py
   :start-after: def main():
   :end-before: server.start()
   :dedent: 4

The client adds one connection per way and joins them to a group. Stations and points belong to a connection, so
each way gets its own; the callback is the same and asks the point for its connection:

.. literalinclude:: ../../../examples/tutorials/redundancy.py
   :pyobject: add_way

.. literalinclude:: ../../../examples/tutorials/redundancy.py
   :pyobject: build_client

.. literalinclude:: ../../../examples/tutorials/redundancy.py
   :pyobject: on_receive

.. literalinclude:: ../../../examples/tutorials/redundancy.py
   :pyobject: step_1_one_of_two

.. code-block:: text

   --- step 1: two connections, one carries the data
   CL  <-- via 127.0.0.1: Cot.INTERROGATED_BY_STATION 230.0
   CL  127.0.0.1 ACTIVE, 127.0.0.2 standby
   SV  open connections: 2, active: 1
   CL  <-- via 127.0.0.1: Cot.SPONTANEOUS 231.0

* The client opens all connections of the group and starts one. Which one is not fixed: the one that opens first.
  A program that prefers a way activates it, as the script does.
* The connection that becomes active runs what ``init`` says, here an interrogation. So the client gets
  the whole state on the new way without asking. Reports that waited on the server can arrive before it (step 4).
* The server sends the report once, on the active connection. ``open_connection_count`` and
  ``active_connection_count`` tell the two kinds apart.

The three modes of a server:

.. list-table::
   :header-rows: 1
   :widths: 38 62

   * - Mode
     - Meaning
   * - ``CONNECTION_IS_REDUNDANCY_GROUP``
     - the default, as in v2: every connection stands alone and gets every report
   * - ``SINGLE_REDUNDANCY_GROUP``
     - all connections form one group: one control station on several ways
   * - ``MULTIPLE_REDUNDANCY_GROUPS``
     - several groups, one per control station (step 5)

Step 2: switch over by hand
---------------------------

**Goal:** move the data to the other way, for example before maintenance on the first network.

.. literalinclude:: ../../../examples/tutorials/redundancy.py
   :pyobject: step_2_switch_over

.. code-block:: text

   --- step 2: switch over by hand
   CL  <-- via 127.0.0.2: Cot.INTERROGATED_BY_STATION 231.0
   CL  --> activate 127.0.0.2: done
   CL  127.0.0.1 standby, 127.0.0.2 ACTIVE
   CL  <-- via 127.0.0.2: Cot.SPONTANEOUS 232.0
   CL  <-- via 127.0.0.1: Cot.INTERROGATED_BY_STATION 232.0
   CL  --> activate 127.0.0.1: done

``activate`` stops the active connection, waits for the confirmation and starts the other one. Both stay open; the
former active one is the standby now. Nothing is sent on two ways at once.

Step 3: the active connection fails
-----------------------------------

**Goal:** the data keeps flowing when the active way breaks.

.. literalinclude:: ../../../examples/tutorials/redundancy.py
   :pyobject: step_3_failure

.. code-block:: text

   --- step 3: the active connection fails
   CL  127.0.0.1 ACTIVE, 127.0.0.2 standby
   CL  <-- via 127.0.0.2: Cot.INTERROGATED_BY_STATION 232.0
   CL  127.0.0.1 closed, 127.0.0.2 ACTIVE
   CL  <-- via 127.0.0.2: Cot.SPONTANEOUS 233.0

The application does nothing: when the active connection closes, the client starts the next open one of the group
and runs its interrogation. There is no switch back by itself when the first way returns; the working connection
stays active until it fails or ``activate`` is called.

A closed connection is noticed at once. A way that is silently dead, a pulled cable somewhere behind a switch, is
noticed by the supervision times of the protocol, with the defaults after 35 seconds at the latest
(:ref:`c104.ProtocolParameters`).

Step 4: events while no connection is there
-------------------------------------------

**Goal:** changes that happen while the control station is away arrive when it is back.

.. literalinclude:: ../../../examples/tutorials/redundancy.py
   :pyobject: step_4_buffer

.. code-block:: text

   --- step 4: events while no connection is there
   SV  report 234.0: taken
   SV  report 235.0: taken
   SV  waiting messages: 2
   CL  <-- via 127.0.0.2: Cot.SPONTANEOUS 234.0
   CL  <-- via 127.0.0.2: Cot.SPONTANEOUS 235.0
   CL  <-- via 127.0.0.2: Cot.INTERROGATED_BY_STATION 235.0

* In a redundancy group mode the server keeps spontaneous reports while no connection is started, and sends them
  on the next one that is, in the order they were raised. ``transmit`` returns True for a report that was kept.
* The answer to the interrogation does not wait for the kept reports: it can arrive between them, and a report that
  follows it may carry an older value. The output above shows one possible order. Look at the time tag if the order
  matters.
* In the default mode the same ``transmit`` returns False and the report is gone. This alone can be a reason to use
  ``SINGLE_REDUNDANCY_GROUP``, even with a single connection.
* The buffer holds at least 100 messages, more when they are short; beyond that the oldest are dropped. While no
  connection is started only spontaneous reports are kept, not periodic ones and not answers.
* A report counts as delivered when the client acknowledged it. What was sent but not acknowledged when a
  connection broke is sent again on the next one, so a client can see a report twice, never not at all.
  ``Server.queued_message_count`` counts the reports that wait or are not acknowledged yet.

Step 5: two control stations
----------------------------

**Goal:** a control centre and a backup centre are connected at the same time, and both get every event.

One group delivers each event once. Two control stations therefore need two groups; the server tells them apart by
the addresses their connections come from.

.. literalinclude:: ../../../examples/tutorials/redundancy.py
   :pyobject: step_5_two_masters

.. code-block:: text

   --- step 5: two control stations
   CL  <-- via 127.0.0.1: Cot.INTERROGATED_BY_STATION 230.0
   CL  <-- via 127.0.0.2: Cot.INTERROGATED_BY_STATION 230.0
   SV  groups ['control-centre', 'backup-centre'], active connections: 2
   CL  <-- via 127.0.0.1: Cot.SPONTANEOUS 240.0
   CL  <-- via 127.0.0.2: Cot.SPONTANEOUS 240.0

* Each group has its own buffer and its own active connection; a slow or absent control station does not hold up
  the other one.
* ``allowed_clients`` are the addresses of the computers of one control station, all its ways together. A group
  without addresses takes every client that no other group names; a client that fits no group is refused.
* ``local_ip`` of ``add_connection`` selects the network interface a connection leaves from. The script needs it to
  appear as two computers; a real control station needs it if it has one interface per network.
* The groups are added before ``start()``.

After a switch
--------------

Answers to commands and interrogations belong to the connection they were asked on. If that connection breaks, they
are not repeated on the next one; a command that was on its way is confirmed or not, the client sees a timeout.
The interrogation the client runs on the new connection brings the state back. Selections of select-and-execute
commands end with the connection as well.

The reference: :ref:`c104.Server`, section "Redundancy groups".

The whole script
----------------

.. literalinclude:: ../../../examples/tutorials/redundancy.py
   :pyobject: main

Next: :doc:`modbus`.
