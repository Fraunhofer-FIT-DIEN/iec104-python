.. _c104.Groups:

Interrogation groups
####################

A server assigns its points to interrogation groups with ``Point.groups`` (IEC 60870-5-101 7.4.5, 7.4.8):

* states, measured values and parameters of measured values to the interrogation groups 1 to 16, answered to
  ``c104.Qoi.GROUP_1`` .. ``GROUP_16`` with the cause ``INTERROGATED_BY_GROUP_1`` .. ``_16``;
* counters to the counter interrogation groups 1 to 4, answered to ``c104.Rqt.GROUP_1`` .. ``GROUP_4`` with the cause
  ``REQUESTED_BY_GROUP_1_COUNTER`` .. ``_4_COUNTER``.

A station interrogation (``c104.Qoi.STATION``) and a general counter interrogation (``c104.Rqt.GENERAL``) contain every
point of the kind, whatever its groups; ``Point.interrogation_enabled = False`` leaves a state, a measured value or
a parameter out of every station and group interrogation and out of the background scan; it has no effect on counter
interrogations. An empty group is answered with ACT_CON and ACT_TERM.

.. code-block:: python

   import c104

   server = c104.Server()
   station = server.add_station(common_address=47)
   voltage = station.add_point(io_address=11, info=c104.ShortInfo(0.0))
   voltage.groups = [1, 3]
   energy = station.add_point(io_address=20, info=c104.BinaryCounterInfo(0))
   energy.groups = [2]

   print(station.get_group(group=1))                # (voltage,)
   print(station.get_group(group=2, counter=True))  # (energy,)

A client asks for one group:

.. code-block:: python

   connection.interrogation(common_address=47, qualifier=c104.Qoi.GROUP_1)
   connection.counter_interrogation(common_address=47, qualifier=c104.Rqt.GROUP_2)
