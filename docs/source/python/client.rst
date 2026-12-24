.. _c104.Client:

Client
###########

.. autoclass:: c104.Client
   :members:
   :exclude-members: __new__

Redundancy groups
-----------------

``Client.add_redundancy_group`` combines connections to the same process image of a server, usually one per network
path, into a redundancy group (IEC 60870-5-104 clause 10). Exactly one connection of a group is started and carries
user data; the others are opened as well, stay stopped and are supervised with test frames.

* The first connection of the group that opens is started.
* When the started connection closes, because the connection was lost or t1 expired, the next open connection of the
  group in the order given is started and runs its ``Init`` procedure. Use ``Init.ALL`` or ``Init.INTERROGATION`` so
  that the station interrogation recovers data that may have been lost during the switch-over (104 10.5).
* A connection that reopens stays stopped: there is no automatic switch-back.
* ``Connection.activate()`` switches over manually: STOPDT on the started connection, then STARTDT on this one.
* Commands sent on a connection that closes are not repeated on the next one; the application decides whether to send
  them again (104 10.5).
* Connections outside a group are started as soon as they open, as before, except with ``c104.Init.MUTED``.

The server must keep one process image for the connections of a group, for c104 servers
``c104.ServerMode.SINGLE_REDUNDANCY_GROUP`` or ``MULTIPLE_REDUNDANCY_GROUPS``.

Calls from callbacks
--------------------

``Point.on_receive``, ``Connection.on_receive_asdu`` and the callbacks of the client (``on_new_station``,
``on_new_point``, ``on_station_initialized``) run on the receive thread of the connection. The other callbacks of a
connection (``on_state_change``, ``on_unexpected_message``, ``on_receive_raw``, ``on_send_raw``,
``on_file_directory``) and ``Point.on_timer`` run on the thread of the client. What a callback may call, and what is
sent only after it returned, is described in :ref:`c104.SecurityAudits` under "Sending from a callback". No
callback waits: ``Client.stop()``, ``Server.stop()`` and every call that waits for a response raise ``RuntimeError`` in
every callback.

Command timeout
---------------

``command_timeout_ms`` of **c104.Client** bounds every wait for a confirmation. Keep it well above 100 ms: a server
built on lib60870 sends what its application queues outside of a request (activation termination, return
information, spontaneous events) up to 100 ms late, so a select-and-execute command, which waits for the activation
termination, can take about 100 ms longer even on a local connection. The file transfers and ``Connection.activate``
have a ``timeout_ms`` of their own.

Network addresses
-----------------

c104 speaks IEC 60870-5-104 over IPv4 only: lib60870 opens IPv4 TCP sockets, so IPv6 literals such as ``::1`` are
refused with ``ValueError`` for the server bind address, the client target, the local address of a client connection
and the allowed clients of a redundancy group. ``Client.add_connection(..., local_ip=..., local_port=...)`` binds a
connection to a local IPv4 address and TCP port, for example to choose the network interface of each path of a
redundancy group; the server sees this address as the peer address.
