.. _c104.SecurityAudits:

Security audits and gateways
############################

c104 can leave the rules it follows in regular operation: one information object address that takes every type, ASDUs
and frames sent as the caller wrote them, received ASDUs taken away from the object model. These tools serve conformance
tests, security audits of a network (firewalls, protocol filters, intrusion detection) and gateways between a master and
outstations.

.. warning::

   Use these tools in a test environment or on a system you are allowed to test.

   * A server-sided magic point accepts **every** process command and every parameter of measured values at its
     address, without a fixed type, and confirms a select without keeping a selection.
   * ``send_asdu`` and ``send_raw`` send what they are given: wrong types, causes, addresses, lengths and sequence
     numbers reach the other station unchanged.
   * An ``on_receive_asdu`` callback that claims an ASDU switches off every check and every answer c104 would give for it.

Overview
--------

.. list-table::
   :header-rows: 1
   :widths: 22 39 39

   * - Level
     - Receive
     - Send
   * - Information object
     - magic point: ``Point.on_receive``, ``Point.info``
     - magic point: ``Point.transmit`` with the information set last
   * - ASDU
     - ``Server.on_receive_asdu``, ``Connection.on_receive_asdu`` (may claim the ASDU)
     - ``Server.send_asdu``, ``Connection.send_asdu`` (sequence numbers counted by c104)
   * - Frame (APDU)
     - ``Server.on_receive_raw``, ``Connection.on_receive_raw`` (observe only)
     - ``Server.send_raw``, ``Connection.send_raw`` (nothing counted)

Magic point
-----------

``Station.add_magic_point(io_address)`` adds a point with a fixed information object address whose information class and
type follow the information assigned or received last. ``Point.is_magic`` tells it apart; ``point.info`` and
``point.type`` are None before the first information.

.. code-block:: python

   magic = station.add_magic_point(io_address=99)
   magic.info = c104.SingleInfo(True)
   magic.transmit(cause=c104.Cot.SPONTANEOUS)       # M_SP_NA_1
   magic.info = c104.ShortInfo(1.5, recorded_at=c104.DateTime.now())
   magic.transmit(cause=c104.Cot.SPONTANEOUS)       # M_ME_TF_1, same address

``Point.transmit`` keeps the checks of every point: a client sends no monitoring type, a server sends a command as a
reply only, and the cause must fit the type (``strict=False`` skips the cause check). ASDUs beyond these rules are sent
with ``send_asdu``.

On a server, a magic point mirrors what it receives:

* It takes every process command (single, double, regulating step, set point, bitstring; with and without time tag)
  and every parameter of measured values, stores it in ``point.info``, calls ``Point.on_receive`` and confirms in the
  type of the request. The callback result decides between a positive and a negative confirmation, as for every point.
* After a positive execute it sends the commanded state as return information in the matching monitoring type at the
  same address, with the cause ``RETURN_INFO_REMOTE`` for single, double and step position and ``SPONTANEOUS`` for the
  others.
* A select is confirmed without keeping a selection; a deactivation is answered negative.
* A read command is answered with the current information if it is a state or a measured value; counters, protection
  events and commands are refused.

On a client, a magic point takes every monitoring type and every parameter of measured values that arrives at its
address, also the return information of a command it sent itself.

A magic point takes no part in interrogation, counter interrogation, periodic transmission, background scan and batches;
``report_ms``, ``groups``, ``related_io_address``, the command mode ``SELECT_AND_EXECUTE`` and the transmission options
are refused. Types without information class (system commands, file transfer, the private range) have no point at all:
they are reached on the level of ASDUs.

``examples/magic_point.py`` runs a server and a client with one magic point each.

ASDU access
-----------

``Server.on_receive_asdu`` and ``Connection.on_receive_asdu`` show the octets of every received ASDU, from the type
identification to the last information object, before c104 handles it. A callback that returns True claims the ASDU:
c104 updates no point, sends no confirmation and no negative reply and calls no other callback for it. On a server this
covers every type identification, also interrogation, clock synchronization, test command, file transfer and the
private range.

``Server.send_asdu(asdu, peer=None)`` and ``Connection.send_asdu(asdu)`` send octets as an ASDU. Only the length is
checked (the header of 6 octets up to 249 octets); c104 wraps the octets into an I format frame and counts the sequence
numbers, so the connection stays in step.

.. code-block:: python

   def on_asdu(server: c104.Server, peer: c104.Peer, asdu: bytes) -> bool:
       if asdu[0] == c104.Type.C_IC_NA_1.value:
           # answer the interrogation ourselves: a single point with a cause that does not belong to it
           server.send_asdu(asdu=bytes.fromhex("01 01 2c 00 2f 00 0b 00 00 01"), peer=peer)
           return True
       return False

   server.on_receive_asdu(callable=on_asdu)

Limits:

* A received ASDU whose length does not fit its type and number of objects never reaches the callback: lib60870 closes
  the connection first. Such an ASDU can be sent, and the receiving side sees it in ``on_receive_raw`` only.
* A server answers a test command C_TS_TA_1 to an unknown common address or with another cause than activation before
  the callback is asked.
* S and U format frames carry no ASDU and are shown by ``on_receive_raw`` only.
* The callback runs on the communication thread of the connection and blocks it until it returns.

.. autoclass:: c104.Peer
   :members:
   :exclude-members: __init__,__new__

Raw frames
----------

``Connection.send_raw(frame)`` and ``Server.send_raw(frame, peer)`` write 1 to 65535 octets to the socket as they are,
through TLS if the connection uses it: a complete APDU, a part of one or several at once. Nothing is checked and no
sequence number is counted. The octets are shown by ``on_send_raw``.

.. code-block:: python

   # U format: test frame activation
   connection.send_raw(frame=bytes.fromhex("68 04 43 00 00 00"))
   # start octet with a length that announces more octets than follow
   server.send_raw(frame=bytes.fromhex("68 ff 00 00 00 00"), peer=server.peers[0])

An I format frame sent this way leaves both stations with different sequence numbers: the receiver closes the
connection because of the wrong send sequence number, or the sender's frame is never acknowledged. ``send_asdu`` sends
an ASDU within the sequence.

Proxy
-----

A proxy is a server towards the master and a client towards one or more outstations, linked by Python code in one
process. Two examples show the two levels:

``examples/proxy.py``: ASDU level
    The front server holds no stations and no points. Every ASDU of the master for a known common address is claimed in
    ``Server.on_receive_asdu`` and sent to the outstation that owns the address; every ASDU of an outstation is
    claimed in ``Connection.on_receive_asdu`` and sent to the master. The octets pass unchanged, a function decides what
    passes. Sequence numbers, acknowledgements and timers of each connection stay with c104.

``examples/proxy_points.py``: point level
    The front server mirrors the process image. Objects an outstation reports appear as points on the running front
    server (``Client.on_new_point``), ``Point.on_receive`` of a back point copies value, quality and time tag to the
    front point and transmits it with the received cause. Interrogation, counter interrogation and read of the master
    are answered by the front server from this state. Commands are forwarded by a worker thread and answered later.

On the point level a command is answered after its callback returned:

.. code-block:: python

   pending = queue.Queue()

   def on_command(point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState:
       pending.put(message)
       return c104.ResponseState.NONE          # the server sends no confirmation

   def worker():
       while True:
           message = pending.get()
           target = back_station.get_point(io_address=message.io_address)
           target.info = message.info
           # waits for the confirmation of the outstation; the master's originator address is passed on
           confirmed = target.transmit(cause=message.cot, originator=message.originator_address)
           if message.confirm(negative=not confirmed) and confirmed and message.cot == c104.Cot.ACTIVATION:
               message.terminate()

``IncomingMessage.peer`` is the connection the message came from; ``IncomingMessage.confirm`` and
``IncomingMessage.terminate`` answer this sender only, from any thread, and return False once it left. c104 does not
keep track of the answers: a command that is never answered stays unanswered, and ``confirm`` may be called more than
once.

Limits of the point level proxy:

* Magic points take no part in interrogation, so reported objects are mirrored as normal points. Commands are not
  reported by an outstation: their addresses are configured and they are magic points on both sides.
* A select is confirmed by the front server itself; only the execute reaches the outstation.
* A command with the test bit does not pass: a server refuses it before ``Point.on_receive``, and a client-sided point
  cannot send it. The ASDU level proxy passes it.

Sending from a callback
-----------------------

lib60870 holds the lock of a client connection while it calls the handler of a received ASDU. Whatever a callback
on the receive thread of a connection (``Point.on_receive`` of a client-sided point, ``Connection.on_receive_asdu``,
``Client.on_new_station``, ``Client.on_new_point``, ``Client.on_station_initialized``) sends on a client connection,
the same or **another** one, is therefore sent after the callback returned:

* ``send_asdu``, ``send_raw``, ``mute``, ``unmute`` and every command called with ``wait_for_response=False`` are
  queued; the return value only says that the call is queued.
* A call that waits for the response raises a ``RuntimeError``, see below.

``Connection.connect``, ``Connection.disconnect``, ``Client.remove_connection``, ``Client.disconnect_all`` and
``Client.reconnect_all`` called in such a callback return at once as well; the connection is closed or opened after the
callback returned.

Until v2 a call on **another** connection ran at once and returned the real result. Two client connections whose
callbacks sent on, disconnected or removed **each other** at the same moment then waited for each other forever. Where
the real result is needed, hand the call to another thread, as the worker above does.

All other callbacks are not affected: a callback of a server, ``Point.on_timer``, ``Connection.on_state_change``,
``Connection.on_unexpected_message`` and the raw frame callbacks send at once and get the real result, as long as the
call does not wait. So does every send of a server from its own callbacks.

**No callback waits for a response.** In every callback, of a client, a connection, a server, a point or a
``TransportSecurity``, on whatever thread it runs, a call that waits for the remote side raises a ``RuntimeError``:
``Point.read``, ``Point.transmit`` of a command, the file transfers, ``Connection.activate`` and the commands of
``Connection`` with ``wait_for_response=True``. A callback blocks the thread that called it: a thread that receives messages, the thread of
a client that also reconnects and runs the timers, or a thread of a server that serves a peer. A wait of some seconds
per call stops all of that, and two objects whose callbacks wait for each other never return. Send with
``wait_for_response=False`` and handle the answer in its own callback (``Point.on_receive``,
``Connection.on_unexpected_message``), or hand the call to another thread, as the worker above does.

Until v2 such a call was possible in the callbacks that do not run on the thread of a connection, for example
``Point.on_timer`` and the callbacks of a server.

**No callback waits for a thread.** ``Client.stop`` and ``Server.stop`` wait until the threads of the object have
ended and raise a ``RuntimeError`` in every callback, also in a callback of another object; until v2 only the callbacks
of the same object were refused. ``Connection.connect``, ``Connection.disconnect``, ``Client.remove_connection``,
``Client.disconnect_all`` and ``Client.reconnect_all`` return at once in every callback, the link is closed or opened
afterwards; until v2 this was so only in a callback of a connection. Two objects whose callbacks stopped or closed
**each other** at the same moment waited for each other forever.
