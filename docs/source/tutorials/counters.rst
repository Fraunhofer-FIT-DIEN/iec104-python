Interrogation groups and counters
#################################

:doc:`discovery` asked a station for everything. This tutorial asks for a part, and it reads counters, which follow
rules of their own. The script ``examples/tutorials/counters.py`` runs all five steps in a row.

.. list-table::
   :header-rows: 1
   :widths: 8 42 50

   * - Step
     - Subject
     - What is used
   * - 1
     - interrogation groups
     - ``Point.groups``, ``Point.interrogation_enabled``, ``c104.Qoi``
   * - 2
     - a counter and the counter interrogation
     - ``c104.BinaryCounterInfo``, ``Connection.counter_interrogation``
   * - 3
     - the server freezes
     - ``Point.freeze``, ``Point.transmit_on_freeze``
   * - 4
     - the client freezes and resets
     - ``Server.counter_freeze_enabled``, ``c104.Frz``
   * - 5
     - counter groups
     - ``c104.Rqt``

The station has two feeders, each with a voltage, a breaker and an energy counter:

.. literalinclude:: ../../../examples/tutorials/counters.py
   :pyobject: build_server

The client prints what arrives, with the cause of transmission:

.. literalinclude:: ../../../examples/tutorials/counters.py
   :pyobject: on_receive

Step 1: interrogation groups
----------------------------

**Goal:** the control station asks for the points of one feeder, or for all voltages, instead of everything.

A point can belong to any of the 16 interrogation groups. What a group means is up to the installation; here group 1
and 2 are the feeders and group 3 holds the voltages.

.. literalinclude:: ../../../examples/tutorials/counters.py
   :pyobject: step_1_groups

.. code-block:: text

   --- step 1: interrogation of group 1, the first feeder
   CL  <-- IOA 200 Cot.INTERROGATED_BY_GROUP_1: Double.ON
   CL  <-- IOA 100 Cot.INTERROGATED_BY_GROUP_1: 231.0
   --- step 1: interrogation of group 3, all voltages
   CL  <-- IOA 100 Cot.INTERROGATED_BY_GROUP_3: 231.0
   CL  <-- IOA 101 Cot.INTERROGATED_BY_GROUP_3: 232.0
   --- step 1: station interrogation, without the breaker of the second feeder
   CL  <-- IOA 200 Cot.INTERROGATED_BY_STATION: Double.ON
   CL  <-- IOA 100 Cot.INTERROGATED_BY_STATION: 231.0
   CL  <-- IOA 101 Cot.INTERROGATED_BY_STATION: 232.0

* The cause of transmission names the group, so the client can tell the answers of several interrogations apart.
* A station interrogation contains every state and measured value, whatever its groups. Only
  ``interrogation_enabled = False`` leaves a point out, of every interrogation.
* ``Connection.interrogation`` returns when the server reported the end of the interrogation; the points are
  up to date then.
* The energy counters did not appear, not even in the station interrogation. Counters are never part of it.

Step 2: a counter
-----------------

**Goal:** read the energy counter.

A counter (``c104.BinaryCounterInfo``, an *integrated total*) is a number that only grows: pulses of a meter. It is
read with a request of its own, the counter interrogation.

.. literalinclude:: ../../../examples/tutorials/counters.py
   :pyobject: step_2_counter

.. code-block:: text

   --- step 2: a counter runs and is read
   CL  <-- IOA 300 Cot.REQUESTED_BY_GENERAL_COUNTER: counter 1500, sequence 0
   CL  <-- IOA 301 Cot.REQUESTED_BY_GENERAL_COUNTER: counter 0, sequence 0

Reading a running counter has a weakness: two control stations that ask a moment apart get different numbers, and
nobody knows to which moment a number belongs. The protocol solves this with the *freeze*.

Step 3: the server freezes
--------------------------

**Goal:** readings that belong to an exact moment, the end of each billing period.

.. literalinclude:: ../../../examples/tutorials/counters.py
   :pyobject: step_3_server_freezes

.. code-block:: text

   --- step 3: the server freezes
   SV  running value 1525, frozen value 1500
   CL  <-- IOA 300 Cot.REQUESTED_BY_GENERAL_COUNTER: counter 1500, sequence 1
   CL  <-- IOA 301 Cot.REQUESTED_BY_GENERAL_COUNTER: counter 0, sequence 0
   --- step 3: the server reports every freeze by itself
   CL  <-- IOA 300 Cot.SPONTANEOUS: counter 1525, sequence 2

* ``freeze()`` copies the running value into the frozen reading. From the first freeze on, a counter interrogation
  delivers the frozen reading: 1500, although the meter already shows 1525. Everybody who asks gets the same number.
* The **sequence number** counts the freezes (0 to 31, then again from 0). A client that sees the same number twice
  knows that no new period ended; one that misses a number knows that it lost a reading.
* The point has a time tag (``timestamped=True`` in the server): it is the time of the freeze, the moment the
  reading belongs to.
* With ``transmit_on_freeze`` the server sends each frozen reading by itself, with cause ``SPONTANEOUS``. The client
  does not have to ask at the right moment.

In a real outstation a timer calls ``freeze()``, for example ``Point.on_timer`` or a thread that waits for the full
quarter of an hour.

Step 4: the client freezes
--------------------------

**Goal:** the control station decides when the period ends, for all counters of a station at once.

.. literalinclude:: ../../../examples/tutorials/counters.py
   :pyobject: step_4_client_freezes

.. code-block:: text

   --- step 4: the client freezes
   CL  --> freeze: REFUSED
   CL  --> freeze with reset: confirmed
   SV  running value 0, frozen value 1525
   CL  <-- IOA 300 Cot.REQUESTED_BY_GENERAL_COUNTER: counter 1525, sequence 3
   CL  <-- IOA 301 Cot.REQUESTED_BY_GENERAL_COUNTER: counter 0, sequence 1

* A freeze by command changes the state of the outstation, and any connected control station could send it. A server
  therefore refuses it until ``Server.counter_freeze_enabled`` is set.
* ``c104.Frz`` selects what the counter interrogation does: ``READ`` (the default), ``FREEZE_WITHOUT_RESET``,
  ``FREEZE_WITH_RESET`` or ``COUNTER_RESET``. A freeze command freezes and answers without readings; the read that
  follows fetches them.
* With reset the running value starts again at zero, so each frozen reading is the amount of one period. Without
  reset the readings keep growing and the client subtracts.

The standard calls the combinations *modes of acquisition*:

.. list-table::
   :header-rows: 1
   :widths: 10 30 60

   * - Mode
     - Who freezes
     - How the reading reaches the client
   * - A
     - the server (step 3)
     - spontaneously, ``transmit_on_freeze``
   * - B
     - the server (step 3)
     - counter interrogation
   * - C
     - the client (step 4)
     - counter interrogation
   * - D
     - the client (step 4)
     - spontaneously, ``transmit_on_freeze``

Step 5: counter groups
----------------------

**Goal:** read the counters of one feeder.

Counters have four groups of their own, apart from the 16 interrogation groups. ``Point.groups`` of a counter point
means these.

.. literalinclude:: ../../../examples/tutorials/counters.py
   :pyobject: step_5_counter_groups

.. code-block:: text

   --- step 5: counter interrogation of group 2, the second feeder
   CL  <-- IOA 301 Cot.REQUESTED_BY_GROUP_2_COUNTER: counter 0, sequence 1

``c104.Rqt.GENERAL``, the default, asks for all counters. A freeze can be limited to a group in the same way.

The whole script
----------------

.. literalinclude:: ../../../examples/tutorials/counters.py
   :pyobject: build_client

.. literalinclude:: ../../../examples/tutorials/counters.py
   :pyobject: main

The reference pages: :ref:`c104.Groups` and :ref:`c104.IntegratedTotals`.

Next: :doc:`timestamps`.
