Interrogation, read and discovery
#################################

So far the server decided when a value is sent. In this tutorial the client asks: for everything, for one object,
for counters, for a group. In the last two steps the client starts without any knowledge of the server and learns its
stations and points from the answers. The script ``examples/tutorials/discovery.py`` runs the six steps in a row.

The server has two stations; the first one holds two measured values, a breaker and a counter:

.. literalinclude:: ../../../examples/tutorials/discovery.py
   :pyobject: build_server

Step 1: station interrogation
-----------------------------

**Goal:** the client asks for all states and measured values of a station.

.. literalinclude:: ../../../examples/tutorials/discovery.py
   :start-after: print("--- step 1
   :end-before: print("--- step 2
   :dedent: 8

.. code-block:: text

   --- step 1: station interrogation
   CL  <-- CA 47 IOA 200 Cot.INTERROGATED_BY_STATION: Double.ON
   CL  <-- CA 47 IOA 100 Cot.INTERROGATED_BY_STATION: 230.5
   CL  <-- CA 47 IOA 101 Cot.INTERROGATED_BY_STATION: 12.5

This is the command that ``c104.Init.INTERROGATION`` sends at every connect (:doc:`first_steps`); here the script
sends it itself. The call returns when the server ended its answer.

The voltage arrives as 230.5 although the server was built with 230.0: the server calls ``Point.on_before_read``
before it sends a point on request, the place to fetch a fresh reading.

.. literalinclude:: ../../../examples/tutorials/discovery.py
   :pyobject: before_read

The counter (IOA 500) is missing: integrated totals are no part of a station interrogation.
``point.interrogation_enabled = False`` on the server leaves any other point out as well.

Step 2: read one object
-----------------------

**Goal:** the client asks for a single point.

.. literalinclude:: ../../../examples/tutorials/discovery.py
   :start-after: print("--- step 2
   :end-before: print("--- step 3
   :dedent: 8

.. code-block:: text

   --- step 2: read one object
   CL  <-- CA 47 IOA 100 Cot.REQUEST: 231.0
   CL  voltage read: 231.0 V

``read`` returns ``True`` when the object arrived, so the value can be used in the next line. The server called
``on_before_read`` again.

Step 3: counters
----------------

**Goal:** the client reads the integrated totals.

.. literalinclude:: ../../../examples/tutorials/discovery.py
   :start-after: print("--- step 3
   :end-before: print("--- step 4
   :dedent: 8

.. code-block:: text

   --- step 3: counter interrogation
   CL  <-- CA 47 IOA 500 Cot.REQUESTED_BY_GENERAL_COUNTER: 1234
   CL  energy: 1234

Counters have an interrogation of their own, which can also freeze and reset them: :doc:`../python/integratedtotals`.

Step 4: groups
--------------

**Goal:** the client asks for a part of the station.

The server assigns points to the interrogation groups 1 to 16 (``voltage.groups = [1]``,
``breaker.groups = [1, 2]`` in ``build_server``); the client names the group in the qualifier.

.. literalinclude:: ../../../examples/tutorials/discovery.py
   :start-after: print("--- step 4
   :end-before: finally:
   :dedent: 8

.. code-block:: text

   --- step 4: interrogation of group 2
   CL  <-- CA 47 IOA 200 Cot.INTERROGATED_BY_GROUP_2: Double.ON

More in :doc:`../python/groups`.

Step 5: a client that knows nothing
-----------------------------------

**Goal:** the client learns the stations and points of a server from its answers.

.. literalinclude:: ../../../examples/tutorials/discovery.py
   :pyobject: step_5

.. code-block:: text

   --- step 5: learn everything
   CL  CA 47 IOA 200 Type.M_DP_NA_1: Double.ON
   CL  CA 47 IOA 100 Type.M_ME_NC_1: 231.5
   CL  CA 47 IOA 101 Type.M_ME_NC_1: 12.5
   CL  CA 47 IOA 500 Type.M_IT_NA_1: 1234
   CL  CA 48 IOA 100 Type.M_ME_NC_1: 110.0

This client adds no station and no point. When a message arrives for a station or an address it does not know, c104
adds the station and a point of the received type by itself. The interrogation of the global common address 65535
makes every station answer, so afterwards the client holds the whole image.

Two limits: a client learns only what the server sends, so command points never appear this way; and an interrogation
never carries a time tag, so a point learned from it has the type without time tag. It still takes the same
information with time tag later.

Step 6: decide what is learned
------------------------------

**Goal:** the application chooses the stations and points itself and attaches callbacks to them.

.. literalinclude:: ../../../examples/tutorials/discovery.py
   :pyobject: on_new_station

.. literalinclude:: ../../../examples/tutorials/discovery.py
   :pyobject: on_new_point

.. literalinclude:: ../../../examples/tutorials/discovery.py
   :pyobject: step_6

.. code-block:: text

   --- step 6: learn station 47 without its counters
   CL  new station 47: added
   CL  new point 200 Type.M_DP_NA_1: added
   CL  <-- CA 47 IOA 200 Cot.INTERROGATED_BY_STATION: Double.ON
   CL  new point 100 Type.M_ME_NC_1: added
   CL  <-- CA 47 IOA 100 Cot.INTERROGATED_BY_STATION: 232.0
   CL  new point 101 Type.M_ME_NC_1: added
   CL  <-- CA 47 IOA 101 Cot.INTERROGATED_BY_STATION: 12.5
   CL  new station 48: ignored
   CL  new point 500 Type.M_IT_NA_1: ignored
   CL  stations: [47]
   CL  points: [200, 100, 101]

With ``Client.on_new_station`` and ``Client.on_new_point`` registered, c104 adds nothing by itself: the callback
does it, or leaves it. ``c104.Information.from_type`` creates the information that belongs to a received type. A
point added in the callback takes the message that caused it, so ``on_receive`` is called for the very first value
already.

A callback that adds nothing is called again for the next message of that station or address; the message itself is
reported to ``Connection.on_unexpected_message``.

Next: :doc:`timestamps`.
