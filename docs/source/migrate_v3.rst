Migrating to v3
===============

This page lists the changes of c104 3.0.0 that may require changes in your code, with before/after examples.
The complete list is in the :doc:`changelog`.

Timestamps are c104.DateTime
----------------------------

``recorded_at`` and ``processed_at`` of **c104.Information** and **c104.Point** return a **c104.DateTime** instead of a
``datetime.datetime``. A DateTime carries the time quality flags of IEC 60870-5 (``invalid``, ``substituted``,
``daylight_saving_time``) and a timezone. The native datetime is available as ``.value`` (timezone-aware).

Replace

>>> print(point.recorded_at.isoformat())

with

>>> print(point.recorded_at.value.isoformat())

Constructors still accept a ``datetime.datetime``; a naive datetime is still interpreted as local time of the
host, as in v2. Use a DateTime to send time quality flags:

>>> info = c104.SingleInfo(on=True, recorded_at=c104.DateTime(datetime.datetime.now(datetime.timezone.utc), invalid=True))

``.value`` is always timezone-aware, so comparing it with a naive ``datetime.datetime`` raises ``TypeError``, and a
DateTime is never equal to a ``datetime.datetime``. Compare against a DateTime instead: wrap the datetime to compare
instant and time quality flags, or compare the ``.value`` of both to compare only the instant:

>>> c104.DateTime(expected) == point.recorded_at              # instant and flags (invalid, substituted, summer time)
>>> c104.DateTime(expected).value == point.recorded_at.value  # instant only

The ``date_time`` argument of the **Server.on_clock_sync** callback is a **c104.DateTime**; update the annotation of
your callback, otherwise registering it raises ``ValueError``:

>>> def sv_on_clock_sync(server: c104.Server, ip: str, date_time: c104.DateTime) -> c104.ResponseState:
>>>     print(date_time.value)
>>>     return c104.ResponseState.SUCCESS

Clock synchronization
---------------------

A server answers a clock synchronization command negatively unless an **Server.on_clock_sync** callback is registered
and returns ``c104.ResponseState.SUCCESS``. Register a callback that sets (or deliberately ignores) the clock:

>>> def sv_on_clock_sync(server: c104.Server, ip: str, date_time: c104.DateTime) -> c104.ResponseState:
>>>     return c104.ResponseState.SUCCESS
>>>
>>> my_server.on_clock_sync(callable=sv_on_clock_sync)

Time tags are sent as UTC as in v2. To use local time on the wire, set the timezone on the station of both sides; the
instant of every time tag stays the same:

>>> station.timezone_offset = datetime.timedelta(hours=1)
>>> station.daylight_saving_time = True  # set and reset at the summer time transitions
