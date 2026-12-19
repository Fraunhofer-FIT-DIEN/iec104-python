.. _c104.Station:

Station
###########

A station is a group of points under one common address. A server has the stations it offers
(``Server.add_station``), a connection of a client the stations it expects from its server
(``Connection.add_station``). Both are the same class; ``is_local`` is True for the station of a server.

>>> station = server.add_station(common_address=47)
>>> voltage = station.add_point(io_address=100, info=c104.ShortInfo(230.0))
>>> station.get_point(io_address=100) is voltage
True

The station also holds what applies to all its points: the time zone of its time tags (``timezone_offset``,
``daylight_saving_time``, :doc:`../tutorials/timestamps`) and the background scan. A station does not keep its
server or client alive: keep a reference to that.

Tutorial: :doc:`../tutorials/first_steps`.

.. autoclass:: c104.Station
   :members:
   :exclude-members: __init__,__new__
