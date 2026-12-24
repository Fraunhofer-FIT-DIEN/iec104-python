.. _troubleshooting:

When it does not work
#####################

The usual problems, ordered by what you see. The first section holds the tools that help with all of them.

See what happens
----------------

**Debug output.** The module explains what it does on stdout. Switch on the parts you need:

>>> c104.set_debug_mode(c104.Debug.Connection | c104.Debug.Point)   # a client
>>> c104.set_debug_mode(c104.Debug.Server | c104.Debug.Point)       # a server
>>> c104.set_debug_mode(c104.Debug.All)                             # everything, a lot of text
>>> c104.set_debug_mode(c104.Debug())                               # off

.. code-block:: text

   [c104.Connection] await_command_success] Await 47-C_RD_NA_1-10
   [c104.Point] CALLBACK on_receive at IOA 10
   [c104.Connection] asduHandler] Report Stats | Handled True | Type M_ME_NC_1 | CA 47 | TOTAL 245 µs

Python buffers stdout if it is not a terminal; then the lines appear late or in a wrong order. Start the program
with ``python3 -u`` or set ``PYTHONUNBUFFERED=1``.

**The frames on the wire.** ``on_receive_raw`` and ``on_send_raw`` of a server or a connection get every frame as
``bytes``; ``c104.explain_bytes`` turns one into text:

.. code-block:: python

   def on_receive_raw(connection: c104.Connection, data: bytes) -> None:
       print("<--", c104.explain_bytes(apdu=data))

   connection.on_receive_raw(callable=on_receive_raw)

A network recorder such as Wireshark shows the same frames and knows the protocol; with TLS it shows only the
encrypted data, while the two callbacks still show the content.

**Messages nobody waited for.** ``on_unexpected_message`` of a server or a connection reports most messages that
could not be handled, with a cause (``c104.Umc``): ``UNKNOWN_CA``, ``UNKNOWN_IOA``, ``UNKNOWN_TYPE_ID``,
``MISMATCHED_TYPE_ID``, ``UNKNOWN_COT``, ``INVALID_COT``. Set it in every program under development; most "the value
does not arrive" problems end here. Not reported are types c104 does not support, file transfer that is switched off
and commands to the global common address that need a single station; the raw frames above show them.

**Exceptions in callbacks** do not stop the program and do not reach your ``try``. They are printed to stderr as
``Exception ignored in: <function ...>`` with the traceback. Watch stderr.

The program ends at once
------------------------

``server.start()`` and ``client.start()`` return immediately; server and client work on threads of their own. A
script that ends after ``start()`` stops them. Keep the main thread busy:

.. code-block:: python

   server.start()
   try:
       while True:
           time.sleep(1)
   except KeyboardInterrupt:
       pass
   finally:
       server.stop()

The server does not start
-------------------------

``RuntimeError: Can't start server: Port in use?``
    Another program listens on the port, often an earlier run of the same script. Port 2404 is the standard port.
    On Linux, ports below 1024 need special rights.

The server listens on the address given as ``ip``. ``"127.0.0.1"`` accepts connections from the same computer only,
``"0.0.0.0"`` on all interfaces.

The client does not connect
---------------------------

The state of a connection tells how far it got (``connection.state``, ``Connection.on_state_change``):

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - State
     - Meaning
   * - ``CLOSED``
     - not connected and not trying: the client is not started, or ``disconnect()`` was called
   * - ``CLOSED_AWAIT_OPEN``
     - a connect is running, for at most ``connection_timeout`` (t0, 30 seconds)
   * - ``CLOSED_AWAIT_RECONNECT``
     - the connect failed or the connection was lost, the client tries again by itself after a second
   * - ``OPEN_MUTED``
     - connected, but the data transfer is not started (no STARTDT yet, or ``mute()`` was called),
       or the interrogation and clock synchronization at connect (``init``) still run
   * - ``OPEN``
     - connected, data is transferred
   * - ``OPEN_AWAIT_CLOSED``
     - closing

If it only changes between ``CLOSED_AWAIT_OPEN`` and ``CLOSED_AWAIT_RECONNECT``:

* Is the server started, and does it listen on an address the client can reach? A server on ``127.0.0.1`` is not
  reachable from another computer.
* Do address and port match? Is a firewall between the two?
* With TLS: both sides need it, and the handshake must succeed. ``TransportSecurity.on_event`` tells why it failed
  (:doc:`tutorials/tls`).

If the connection opens and closes again and again, the other side closes it, look at its log:

* Does the server refuse the client? ``Server.on_connect`` returning False, raising or having a wrong return type
  refuses; ``max_connections`` limits the number; in ``MULTIPLE_REDUNDANCY_GROUPS`` mode a client that matches no
  group is refused.
* A server closes a connection that sends data before the data transfer is started.

A callback is refused
---------------------

``ValueError: Invalid callback signature, expected: (...), got: (...)``
    The function must have exactly the parameter names and annotations of the callback; only its own name is free.
    The message shows both. Copy the line from :ref:`c104.Callbacks`.

A value does not arrive at the client
-------------------------------------

Go through the way of the value:

1. **Was it sent?** Assigning ``point.value`` on a server sends nothing by itself. Call ``point.transmit``, set
   ``point.spontaneous_on_change = True`` or give the point a ``report_ms``. ``transmit`` returns False if no
   connection is open and started; in the default server mode such a message is not kept.
2. **Does the client know the station and the point?** A client adds unknown stations and points by itself, unless
   ``Client.on_new_station`` or ``Client.on_new_point`` is set: then the callback has to add them. A point that was
   added by hand with another information class than the one that arrives is reported as ``MISMATCHED_TYPE_ID``.
3. **Do the addresses match?** Common address and information object address on both sides; ``UNKNOWN_CA`` and
   ``UNKNOWN_IOA`` in ``on_unexpected_message`` name the difference.
4. **Is the cause allowed?** ``transmit`` refuses a cause that the type does not allow with ``ValueError``.
5. **Does a callback refuse it?** ``Point.on_receive`` of the client point returning ``FAILURE`` or raising restores
   the previous information.
6. **Is something claiming the ASDU?** ``on_receive_asdu`` returning True takes the message away from the points.

After the connect a client has the values it was created with until the first message arrives. The default
``init=c104.Init.ALL`` runs an interrogation at connect; with ``Init.NONE`` nothing is asked
(:doc:`tutorials/first_steps`).

``add_station`` or ``add_point`` returns None
---------------------------------------------

The station or the point exists already. On a client this happens easily: a message from the server arrived first
and the client added the station by itself. Use ``get_station`` and ``get_point`` first:

.. code-block:: python

   station = connection.get_station(common_address=47) or connection.add_station(common_address=47)

A command is not confirmed
--------------------------

``point.transmit(cause=c104.Cot.ACTIVATION)`` returns False if the server refused the command or did not answer in
time (``command_timeout_ms`` of the client, default ten seconds). On the server, ``Server.on_unexpected_message``
and the debug output show which of these it was:

* The server does not know the station or the point: ``UNKNOWN_CA``, ``UNKNOWN_IOA``.
* The point of the server has another type than the command.
* ``Point.on_receive`` of the server point returned ``FAILURE`` or raised an exception. Look at stderr.
* The point expects select before execute (``command_mode``), or another client holds the selection
  (:doc:`tutorials/commands`).
* The command has a time tag and ``Server.max_command_delay`` dropped it without an answer, or it has none and
  ``Server.require_command_time_tag`` refused it (:doc:`tutorials/timestamps`).
* The server answered ``ResponseState.NONE`` and never called ``IncomingMessage.confirm``.

``RuntimeError: ... cannot wait for the response in a callback``
    A callback blocks the thread that called it, often the thread that would receive the answer; no callback may
    wait for a response of the remote side. Send from another thread, or use
    ``wait_for_response=False`` where a method offers it (:ref:`c104.SecurityAudits`, section "Sending from a
    callback").

Time tags are hours off
-----------------------

A time tag carries no time zone. Both sides must have the same ``Station.timezone_offset`` and
``Station.daylight_saving_time`` for a station; the default is UTC. Time tags flagged as invalid come from a station
with ``clock_sync_timeout`` that was not synchronized (:doc:`tutorials/timestamps`).

A setting cannot be changed
---------------------------

``RuntimeError: Cannot modify protocol parameter ... while the server is running``
    Protocol parameters and redundancy groups are fixed while a server runs or a connection is open. Set them before
    ``start()``. The mode of a server and its transport security are given when it is created.

``RuntimeError: Cannot add a point to a station whose server or client no longer exists``
    A station does not keep its server or client alive. Keep a reference to the ``c104.Server`` or ``c104.Client``
    as long as you use its stations and points:

    .. code-block:: python

       station = c104.Server().add_station(common_address=47)   # wrong: the server is gone after this line

       server = c104.Server()                                    # right
       station = server.add_station(common_address=47)

The program does not end
------------------------

Call ``client.stop()`` and ``server.stop()`` before the program ends, best in a ``finally`` block. Both wait for
their threads; called from a callback, of whatever object, they raise ``RuntimeError`` instead of waiting.

Warnings after the update to version 3
--------------------------------------

``DeprecationWarning`` names what changed and what to use instead; :doc:`migrate_v3` describes the changes. By default
Python shows these warnings only for code of the main script; ``python3 -W default`` shows them all.

Still stuck
-----------

Open an issue at https://github.com/Fraunhofer-FIT-DIEN/iec104-python/issues with the version
(``python3 -m pip show c104``), the operating system, a script as small as possible and its debug output.
