.. _c104.Server:

Server
###########

.. autoclass:: c104.Server
   :members:
   :exclude-members: __new__

Redundancy groups
-----------------

IEC 60870-5-104 clause 10 lets a master open several connections to one server and use exactly one of them, the
started one, for user data. The connections that share one process image (data base and event buffer) form a
redundancy group. The mode is fixed at construction:

``c104.ServerMode.CONNECTION_IS_REDUNDANCY_GROUP`` (default)
    Every connection is its own group with its own event buffer, as in c104 v2. Spontaneous events raised while no
    connection is started are not sent (``transmit`` returns False), and events a master has not acknowledged are lost
    with the connection.

``c104.ServerMode.SINGLE_REDUNDANCY_GROUP``
    All connections form one group. Only the connection that received STARTDT last carries user data; STARTDT on
    another connection closes every other started connection of the group (104 10.7). Spontaneous events raised
    while no connection is started wait in the event buffer, and events not yet acknowledged are sent again on the
    next started connection (104 10.6).

``c104.ServerMode.MULTIPLE_REDUNDANCY_GROUPS``
    As above, per group. ``Server.add_redundancy_group`` assigns client IP addresses to a group before ``start()``; a
    group without addresses takes every other client, without any group all clients form one group, a client that
    matches no group is refused. Every master that needs simultaneous access gets its own group (rule 7).

In the redundancy group modes:

* only spontaneous events are accepted while no connection is started; periodic and background data are produced only
  while a connection of the server is started. They use the same buffer as the events: what was not acknowledged is
  sent again after a switch-over, and with several groups a group without a started connection keeps them as long as
  a connection of another group is started. Replies are never buffered;
* the event buffer has room for 100 ASDUs of the maximum size, more when they are short; when it is full, the oldest
  ones are dropped;
* the events in the buffer survive ``Server.stop()`` and ``Server.start()``: they are sent on the next started
  connection after the restart;
* STOPDT on a connection ends its selections (select-and-execute), its pending replies and its file transfer, so a
  switch-over never carries them to the next started connection;
* replies (ACT_CON, ACT_TERM, interrogation responses) that were sent but not acknowledged before a switch-over are
  not sent again (lib60870 keeps them per connection), and lib60870 discards the replies still queued in a group
  whenever a further connection of that group opens, so the master should run a station interrogation after a
  switch-over, as 104 10.5 recommends;
* ``max_connections`` counts the connections of all groups;
* a master that sends user data on a connection that is not started loses this connection (lib60870 closes it, in
  every mode), so user data on a stopped connection is never acknowledged (104 10.5, 10.6).
