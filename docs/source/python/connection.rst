.. _c104.Connection:

Connection
###########

A connection of a client to one server. It is created with ``Client.add_connection`` and holds the stations of
this server as the client knows them. What a control station asks of an outstation as a whole is a method of the
connection: ``interrogation``, ``counter_interrogation``, ``clock_sync``, ``test``, ``reset_process`` and the file
transfer; commands are sent through their points (``Point.transmit``), and so are the read command
(``Point.read``) and the switch of the periodic transmission (``Point.set_periodic_transmission``).

>>> client = c104.Client()
>>> connection = client.add_connection(ip="192.168.1.20", port=2404, init=c104.Init.ALL)
>>> station = connection.add_station(common_address=47)
>>> client.start()

``init`` selects what the connection does by itself after every connect: ``ALL`` (interrogation and clock
synchronization, the default), ``INTERROGATION``, ``CLOCK_SYNC``, ``NONE`` (only start the data transfer) or
``MUTED`` (not even that). A lost connection is opened again by itself; ``state`` and ``on_state_change`` tell where
it stands (:doc:`../troubleshooting`).

Tutorials: :doc:`../tutorials/first_steps`, :doc:`../tutorials/discovery`. Callbacks: :ref:`c104.Callbacks`.

.. autoclass:: c104.Connection
   :members:
   :exclude-members: __init__,__new__
