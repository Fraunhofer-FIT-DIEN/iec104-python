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

Constructors still accept a ``datetime.datetime``; a naive datetime is interpreted as UTC (in v2 it was interpreted as
local time). Use a DateTime to send time quality flags:

>>> info = c104.SingleInfo(on=True, recorded_at=c104.DateTime(datetime.datetime.now(datetime.timezone.utc), invalid=True))

The ``date_time`` argument of the **Server.on_clock_sync** callback is a **c104.DateTime**; update the annotation of
your callback, otherwise registering it raises ``ValueError``:

>>> def sv_on_clock_sync(server: c104.Server, ip: str, date_time: c104.DateTime) -> c104.ResponseState:
>>>     print(date_time.value)
>>>     return c104.ResponseState.SUCCESS
