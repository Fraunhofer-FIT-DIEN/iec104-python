.. _c104.Point:

Point
###########

A point is one information object of a station: a state, a measured value, a counter, a command or a parameter. It
is created with ``Station.add_point`` from an information, whose class decides the type (:ref:`c104.Types`).

>>> voltage = station.add_point(io_address=100, info=c104.ShortInfo(230.0))
>>> voltage.value = 231.5                             # change the value
>>> voltage.transmit(cause=c104.Cot.SPONTANEOUS)      # send it

The same class serves both sides, with different roles:

.. list-table::
   :header-rows: 1
   :widths: 24 38 38

   * - Point holds
     - On a server
     - On a client
   * - a state or measured value
     - the application assigns it; ``transmit`` reports it
     - it is updated by the messages of the server; ``read`` asks for it
   * - a command
     - ``on_receive`` gets the commands of the clients
     - the application assigns it; ``transmit`` sends the command

``value`` and ``quality`` are shortcuts into ``info``; assign a whole information to set value, quality and time at
once. Ways to report a point: :doc:`../tutorials/monitoring`. Commands: :doc:`../tutorials/commands`. Callbacks:
:ref:`c104.Callbacks`.

.. autoclass:: c104.Point
   :members:
   :exclude-members: __init__,__new__
