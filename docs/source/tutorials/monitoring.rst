Measured values and states
##########################

A server can report a point in several ways. This tutorial adds them one by one to the same server; the script
``examples/tutorials/monitoring.py`` runs all five steps in a row.

.. list-table::
   :header-rows: 1
   :widths: 8 37 30 25

   * - Step
     - Way
     - How
     - Cause
   * - 1
     - periodically
     - ``report_ms``
     - ``PERIODIC``
   * - 2
     - when the value changes
     - ``spontaneous_on_change``
     - ``SPONTANEOUS``
   * - 3
     - by hand, with quality and time
     - ``transmit``
     - as given
   * - 4
     - when the value changes enough
     - threshold parameter
     - ``SPONTANEOUS``
   * - 5
     - several points in one message
     - ``c104.Batch``
     - as given

A sixth way, on request of the client, is the subject of :doc:`discovery`.

The client is the same in all steps: one callback prints whatever arrives.

.. literalinclude:: ../../../examples/tutorials/monitoring.py
   :pyobject: on_receive

Step 1: periodic report
-----------------------

**Goal:** the server sends a measured value every 500 ms and fetches a fresh reading right before.

.. literalinclude:: ../../../examples/tutorials/monitoring.py
   :start-after: # step 1: reported every
   :end-before: # step 2:
   :dedent: 4

.. literalinclude:: ../../../examples/tutorials/monitoring.py
   :pyobject: before_auto_transmit

``report_ms`` is all it takes. ``Point.on_before_auto_transmit`` is optional: it is the place to read the sensor, so
the value is as fresh as possible. Here a list of three numbers plays the sensor.

.. code-block:: text

   --- step 1: periodic report
   CL  <-- IOA 101 Type.M_ME_NC_1 Cot.PERIODIC: 12.5
   CL  <-- IOA 101 Type.M_ME_NC_1 Cot.PERIODIC: 12.75
   CL  <-- IOA 101 Type.M_ME_NC_1 Cot.PERIODIC: 13.0

``point.report_ms = 0`` ends the periodic report, as the script does before the next step. A periodic report never
carries a time tag.

Step 2: report on change
------------------------

**Goal:** a state is sent the moment it changes, and only then.

.. literalinclude:: ../../../examples/tutorials/monitoring.py
   :start-after: # step 2: reported whenever
   :end-before: # step 3:
   :dedent: 4

.. literalinclude:: ../../../examples/tutorials/monitoring.py
   :pyobject: step_2_on_change

.. code-block:: text

   --- step 2: report on change
   CL  <-- IOA 200 Type.M_DP_NA_1 Cot.SPONTANEOUS: Double.ON
   CL  <-- IOA 200 Type.M_DP_NA_1 Cot.SPONTANEOUS: Double.OFF

Three assignments, two messages: the second ``ON`` changed nothing. With ``spontaneous_on_change`` the application
only keeps the points up to date; c104 decides what has to be sent. Without it (the default) an assignment sends
nothing, as in :doc:`first_steps`.

Step 3: quality and time tag
----------------------------

**Goal:** the control station learns when a value was measured and whether it can be trusted.

.. literalinclude:: ../../../examples/tutorials/monitoring.py
   :start-after: # step 3: timestamped
   :end-before: # step 4:
   :dedent: 4

.. literalinclude:: ../../../examples/tutorials/monitoring.py
   :pyobject: step_3_quality_and_time

.. code-block:: text

   --- step 3: quality and time tag
   CL  <-- IOA 102 Type.M_ME_TF_1 Cot.SPONTANEOUS: 41.5, recorded at 14:08:21.040
   CL  <-- IOA 102 Type.M_ME_TF_1 Cot.SPONTANEOUS: 41.5, quality Quality set: { NonTopical | Invalid }, is_good: False, recorded at 14:08:21.040

An information is more than a value. ``point.value``, ``point.quality`` and ``point.recorded_at`` read its parts;
assigning ``point.info`` replaces all of them in one step. The class cannot change: a point created with
``c104.ShortInfo`` takes no ``c104.SingleInfo``.

``c104.Quality`` is a set of flags: ``Invalid``, ``NonTopical`` (the value is old), ``Substituted``, ``Blocked``,
``Overflow`` and ``ElapsedTimeInvalid`` (protection equipment only). An empty set, ``c104.Quality()``, is a good value.

``timestamped`` selects the type with time tag, ``M_ME_TF_1`` instead of ``M_ME_NC_1``:

* not given: the point is timestamped if its first information has a ``recorded_at``;
* ``timestamped=True``: with time tag; a value assigned without ``recorded_at`` gets the time of the assignment;
* ``timestamped=False``: never with time tag, whatever the information carries.

A short floating point value has 32 bits: ``230.1`` comes back as ``230.10000610351562``. Format such values when you
print them (``"{0:.1f}".format(point.value)``).

Step 4: a threshold
-------------------

**Goal:** a restless measured value is reported only when it moved by at least a threshold, and the control station
can change this threshold.

A measured value that changes with every reading would be sent with every reading. IEC 60870-5-101 knows a parameter
for this, and c104 applies it: a parameter point that refers to the measured value with ``related_io_address``.

.. literalinclude:: ../../../examples/tutorials/monitoring.py
   :start-after: # step 4: a measured value
   :end-before: # step 5:
   :dedent: 4

.. literalinclude:: ../../../examples/tutorials/monitoring.py
   :pyobject: step_4_threshold

.. code-block:: text

   --- step 4: threshold 1.0 V
   CL  <-- IOA 100 Type.M_ME_NC_1 Cot.SPONTANEOUS: 231.25
   CL  <-- IOA 100 Type.M_ME_NC_1 Cot.SPONTANEOUS: 232.25
   --- step 4: the client loads the threshold 0.25 V
   CL  --> threshold: confirmed
   CL  <-- IOA 100 Type.M_ME_NC_1 Cot.SPONTANEOUS: 232.5
   CL  <-- IOA 100 Type.M_ME_NC_1 Cot.SPONTANEOUS: 232.75

Of five readings two are sent: those that lie 1.0 V or more away from the value reported last (230.0, then 231.25).
The point itself always holds the latest reading; an interrogation returns 232.25, not the value reported last.

The second half is the first message in control direction of these tutorials: the client holds the same parameter
point, assigns a new information and transmits it with the cause ``ACTIVATION``. The server stores the threshold and
confirms. A change of the quality is always sent, whatever the threshold.

``c104.Kpa.LOW_LIMIT`` and ``c104.Kpa.HIGH_LIMIT`` work the same way: the value is sent when it crosses the limit.

Step 5: several values in one message
-------------------------------------

**Goal:** values that belong together travel in one message.

.. literalinclude:: ../../../examples/tutorials/monitoring.py
   :pyobject: step_5_batch

.. code-block:: text

   --- step 5: three values in one message
   CL  <-- IOA 120 Type.M_ME_NC_1 Cot.SPONTANEOUS: 10.5 (one of 3 objects in this message)
   CL  <-- IOA 121 Type.M_ME_NC_1 Cot.SPONTANEOUS: 10.25 (one of 3 objects in this message)
   CL  <-- IOA 122 Type.M_ME_NC_1 Cot.SPONTANEOUS: 10.75 (one of 3 objects in this message)

A ``c104.Batch`` takes points of one station and one type. The client needs nothing new: ``on_receive`` is called
once per point. With consecutive addresses, as here, the message uses the compact sequence form of the protocol.

The whole script
----------------

.. literalinclude:: ../../../examples/tutorials/monitoring.py
   :pyobject: build_server

.. literalinclude:: ../../../examples/tutorials/monitoring.py
   :pyobject: build_client

.. literalinclude:: ../../../examples/tutorials/monitoring.py
   :pyobject: main

Next: :doc:`commands`.
