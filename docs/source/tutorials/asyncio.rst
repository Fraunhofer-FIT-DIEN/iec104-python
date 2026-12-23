c104 in an asyncio program
##########################

c104 has no coroutines: it works with its own threads, and its callbacks are plain functions. An asyncio program can
use it all the same, if it keeps three rules. The script ``examples/tutorials/asyncio_steps.py`` shows them in four
steps; server and client run in one event loop on ``127.0.0.1:2404``.

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - What the program does
     - How
   * - call something that returns at once: ``start()``, assign a value, read a property
     - call it directly
   * - call something that **waits for an answer**: ``Point.read()``, ``Point.transmit()`` of a command,
       ``Connection.interrogation()``, ``stop()``
     - ``await asyncio.to_thread(...)``
   * - react to a **callback** of c104
     - the callback runs in a thread of c104: hand the work to the event loop with
       ``loop.call_soon_threadsafe(...)`` or ``asyncio.run_coroutine_threadsafe(...)`` and return

The reason behind all three: while the thread of the event loop waits in a call, no other coroutine runs. And the
objects of asyncio (queues, events, futures) may only be touched by that thread.

Step 1: wait without blocking
-----------------------------

**Goal:** start server and client in a coroutine and wait for the connection.

``Server.start()`` and ``Client.start()`` return at once; the connection is opened by a thread of c104. The
coroutine only has to wait for it, with ``asyncio.sleep`` instead of ``time.sleep``:

.. literalinclude:: ../../../examples/tutorials/asyncio_steps.py
   :pyobject: wait_for

.. literalinclude:: ../../../examples/tutorials/asyncio_steps.py
   :pyobject: step_1

.. code-block:: text

   --- step 1: wait without blocking
   CL  connected: ConnectionState.OPEN

Instead of asking again and again, ``Connection.on_state_change`` can set an ``asyncio.Event``; a callback reaches the
event loop as shown in step 3.

Step 2: a call that waits runs in a thread
------------------------------------------

**Goal:** read a value and send a command while the rest of the program keeps running.

``Point.read()`` and ``Point.transmit()`` of a command return when the server has answered. The fan of this server
takes a second to answer. Called directly, the whole event loop would stand still for that second.
``asyncio.to_thread`` runs the call in a thread and the coroutine awaits the result:

.. literalinclude:: ../../../examples/tutorials/asyncio_steps.py
   :pyobject: step_2
   :emphasize-lines: 8,14

.. code-block:: text

   --- step 2: a call that waits runs in a thread
   CL  voltage read: 230.0 V
   CL  fan on: confirmed after 1.0 s
   CL  the event loop kept running meanwhile: True

``heartbeat`` stands for everything else the program does. It ran every 0.1 seconds while the command was on its
way.

A keyword argument is passed along: ``asyncio.to_thread(fan.transmit, cause=c104.Cot.ACTIVATION)``. Calls with
``wait_for_response=False`` do not wait and need no thread, but then the program does not learn the answer.

Step 3: from a callback into the event loop
-------------------------------------------

**Goal:** a coroutine handles the values the server reports.

A callback of c104 cannot be a coroutine, and it does not run in the thread of the event loop. It must not touch an
``asyncio.Queue`` itself. ``loop.call_soon_threadsafe`` asks the event loop to do it:

.. literalinclude:: ../../../examples/tutorials/asyncio_steps.py
   :pyobject: on_voltage

.. literalinclude:: ../../../examples/tutorials/asyncio_steps.py
   :pyobject: step_3

.. code-block:: text

   --- step 3: from a callback into the event loop
   CL  <-- IOA 100 Cot.SPONTANEOUS: 231.5 V (handled in the event loop)
   CL  <-- IOA 100 Cot.SPONTANEOUS: 229.0 V (handled in the event loop)
   CL  <-- IOA 100 Cot.SPONTANEOUS: 230.5 V (handled in the event loop)

Two details:

* The callback needs the event loop and the queue. c104 checks the signature of a callback, so they cannot simply be
  added as parameters. ``functools.partial`` binds them, and the remaining signature is the expected one. A method of
  a class that holds both works as well.
* The callback copies what it needs (address, value, cause) into the queue. The point may hold the next value already
  when the coroutine gets its turn.

Step 4: answer a command from a coroutine
-----------------------------------------

**Goal:** the server operates a breaker with a coroutine and confirms the command when the breaker has moved.

A callback that waits blocks its connection (:doc:`commands`). The callback therefore starts a coroutine in the event
loop with ``asyncio.run_coroutine_threadsafe`` and returns ``c104.ResponseState.NONE``: no confirmation yet.

.. literalinclude:: ../../../examples/tutorials/asyncio_steps.py
   :pyobject: on_breaker

The coroutine answers when it is done. ``IncomingMessage.confirm`` and ``IncomingMessage.terminate`` do not wait and
can be called in the event loop:

.. literalinclude:: ../../../examples/tutorials/asyncio_steps.py
   :pyobject: operate_breaker

The client sends two commands at the same time, each in its own thread:

.. literalinclude:: ../../../examples/tutorials/asyncio_steps.py
   :pyobject: step_4
   :start-at: commands = [

.. code-block:: text

   --- step 4: answer a command from a coroutine
   SV  breaker 310: operating ...
   SV  breaker 311: operating ...
   SV  breaker 310: Double.ON
   SV  breaker 311: Double.ON
   CL  two breakers: confirmed [True, True] after 1.0 s
   CL  states: Double.ON, Double.ON

Both breakers took one second each, and both were done after one second: the coroutines ran side by side.

The server confirms a command first and reports the new state after it. A client that reads the state right after
the confirmation may still see the old one, so the script waits for the report.

An exception in a coroutine started this way is stored in the returned future and shows up nowhere unless someone
asks for it. ``log_failure`` does that:

.. literalinclude:: ../../../examples/tutorials/asyncio_steps.py
   :pyobject: log_failure

The whole script
----------------

.. literalinclude:: ../../../examples/tutorials/asyncio_steps.py
   :pyobject: run

``stop()`` waits for the threads of c104 and is therefore called with ``asyncio.to_thread`` too.

More:

* ``examples/async_client.py`` and ``examples/async_server.py`` are a client and a server as two asyncio programs.
* A callback may wait for a coroutine with ``future.result(timeout)``. Keep that short, and never do it for a
  coroutine that itself needs the connection the callback belongs to.
* The same rules hold for other event loops and for GUI toolkits: c104 calls back in its own threads.

Next: :doc:`tls`.
