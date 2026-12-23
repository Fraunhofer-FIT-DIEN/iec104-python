First steps: server and client
##############################

You build a remote terminal unit that offers a measured value and a control station that receives it. Three steps
lead from the smallest program to a pair that survives a lost connection.

Step 1: the smallest pair
-------------------------

**Goal:** one value travels from the server to the client.

.. literalinclude:: ../../../examples/tutorials/first_steps_1.py
   :pyobject: main

The server side has three levels: the **server** listens on an address and a port, a **station** is addressed by its
common address, a **point** by its information object address. The information decides the type of the point:
``c104.ShortInfo`` is a measured value as short floating point number, which IEC 60870-5-104 calls ``M_ME_NC_1``.

The client side mirrors this: a **connection** to the server, the station and the point with the same addresses and
the same information class. The value given there (``0.0``) is only the content of the point until the first message
arrives.

``init=c104.Init.NONE`` keeps the connect simple: the client opens the connection and starts the data transfer,
nothing else. Step 3 changes that.

``start()`` returns at once, server and client work on threads of their own. The script therefore waits: for the
connection to open, and for the value to arrive. The helper ``wait_for`` does that in every tutorial:

.. literalinclude:: ../../../examples/tutorials/first_steps_1.py
   :pyobject: wait_for

Assigning ``sv_voltage.value`` changes only the server's own state. ``transmit`` sends the point, here with the cause
``SPONTANEOUS``: the value changed by itself.

.. code-block:: text

   $ python3 first_steps_1.py
   connected, the client knows the voltage as 0.0 V
   after the report the client knows it as 231.5 V

Step 2: callbacks
-----------------

**Goal:** the application is told what happens instead of asking in a loop.

c104 calls a Python function when something happens. This step uses three of these callbacks:

.. literalinclude:: ../../../examples/tutorials/first_steps_2.py
   :pyobject: on_connect

.. literalinclude:: ../../../examples/tutorials/first_steps_2.py
   :pyobject: on_state_change

.. literalinclude:: ../../../examples/tutorials/first_steps_2.py
   :pyobject: on_voltage

They are registered on the object they belong to:

.. literalinclude:: ../../../examples/tutorials/first_steps_2.py
   :pyobject: main
   :emphasize-lines: 4,11,14

.. code-block:: text

   $ python3 first_steps_2.py
   CL  connection to port 2404: ConnectionState.CLOSED_AWAIT_OPEN
   CL  connection to port 2404: ConnectionState.OPEN_MUTED
   SV  connection request from 127.0.0.1: accepted
   CL  connection to port 2404: ConnectionState.OPEN
   CL  voltage 231.5 V (before: 0.0 V), cause Cot.SPONTANEOUS
   CL  voltage 229.0 V (before: 231.5 V), cause Cot.SPONTANEOUS

The connection passes ``OPEN_MUTED`` (the TCP connection is there, no data transfer yet) on its way to ``OPEN``.

Three rules hold for every callback of c104:

* **The signature must match exactly**: the names of the parameters, their annotations and the annotation of the
  return value. A function that differs is refused when it is registered, and the message names the expected form:

  .. code-block:: text

     ValueError: Invalid callback signature, expected: (point:c104.Point,previous_info:c104.Information,
     message:c104.IncomingMessage)->c104.ResponseState, got: (point,previous_info,message)

  Further parameters are possible if they are bound before, with ``functools.partial`` or as a method of an object
  (``self``).
* **A callback runs on a thread of c104** and blocks it until it returns. Keep it short; hand long work to a thread of
  your own.
* **The return value matters** where one is declared. ``Point.on_receive`` returns ``c104.ResponseState.SUCCESS`` to
  keep the received value; with ``FAILURE`` the point gets its previous value back.

Step 3: a complete picture after every connect
----------------------------------------------

**Goal:** the client knows all values right after the connect, also after the connection was lost.

So far the client only learns a value when the server reports it. Whatever happened before the connect, or while the
connection was down, is missing. The protocol has an answer: the **station interrogation**, a command that makes the
server send all its states and measured values. With ``c104.Init.ALL`` the client sends it after every connect,
together with a **clock synchronization**.

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - ``init``
     - after the connection is open, the client ...
   * - ``c104.Init.ALL`` (default)
     - starts the data transfer, interrogates and synchronizes the clock
   * - ``c104.Init.INTERROGATION``
     - starts the data transfer and interrogates
   * - ``c104.Init.CLOCK_SYNC``
     - starts the data transfer and synchronizes the clock
   * - ``c104.Init.NONE``
     - starts the data transfer
   * - ``c104.Init.MUTED``
     - does nothing: no data transfer until ``Connection.unmute()``

A server accepts the time only if the application takes it:

.. literalinclude:: ../../../examples/tutorials/first_steps_3.py
   :pyobject: on_clock_sync

Without ``Server.on_clock_sync`` the server answers the clock synchronization negatively, because nothing would set
the clock.

.. literalinclude:: ../../../examples/tutorials/first_steps_3.py
   :pyobject: main

The script stops the server, changes two values while it is down and starts it again. The server sends nothing by
itself; the client notices the loss, tries again every second, and interrogates as soon as the connection is back:

.. code-block:: text

   $ python3 first_steps_3.py
   CL  connection: ConnectionState.CLOSED_AWAIT_OPEN
   CL  connection: ConnectionState.OPEN_MUTED
   CL  IOA 200 = Double.OFF, cause Cot.INTERROGATED_BY_STATION
   CL  IOA 100 = 230.0, cause Cot.INTERROGATED_BY_STATION
   SV  clock synchronization received
   CL  connection: ConnectionState.OPEN
   --- after the first connect: 230.0 V, breaker Double.OFF
   CL  connection: ConnectionState.CLOSED_AWAIT_RECONNECT
   --- the server is down, the client still shows 230.0 V
   CL  connection: ConnectionState.CLOSED_AWAIT_OPEN
   CL  connection: ConnectionState.OPEN_MUTED
   CL  IOA 200 = Double.ON, cause Cot.INTERROGATED_BY_STATION
   CL  IOA 100 = 228.5, cause Cot.INTERROGATED_BY_STATION
   SV  clock synchronization received
   CL  connection: ConnectionState.OPEN
   --- after the reconnect: 228.5 V, breaker Double.ON

The cause tells the client why a value arrived: ``INTERROGATED_BY_STATION`` here, ``SPONTANEOUS`` in step 2. The
connection is ``OPEN`` only after the interrogation and the clock synchronization are done.

A started server announces its start with an end of initialization (``Server.auto_end_of_initialization``), and a
client repeats the interrogation and the clock synchronization when a station reports that
(``Connection.reinit_on_end_of_initialization``). Usually the announcement arrives while the client is still
initializing and changes nothing; on a busy computer it can arrive a moment later, and the two values and the clock
synchronization appear once more.

While the connection is down the client keeps the last values and nothing marks them as old. An application that
shows values should watch the state of the connection (step 2) as well.

Two programs
------------

In a real system the two halves are two programs. Each one ends with a loop that keeps it alive:

.. code-block:: python

   server.start()
   try:
       while True:
           time.sleep(1)
   except KeyboardInterrupt:
       pass
   finally:
       server.stop()

``examples/simple_server.py`` and ``examples/simple_client.py`` are such a pair. To see every message, switch on the
debug output:

.. code-block:: python

   c104.set_debug_mode(c104.Debug.Server | c104.Debug.Client | c104.Debug.Connection | c104.Debug.Point)

Next: :doc:`monitoring`.
