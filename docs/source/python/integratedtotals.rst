.. _c104.IntegratedTotals:

Integrated totals
#################

A counter point (``c104.BinaryCounterInfo``, M_IT_NA_1 or M_IT_TB_1) holds a running value. Freezing copies it into the
frozen reading (``info.frozen_value``) with the next sequence number; from then on the frozen reading is transmitted
instead of the running value. IEC 60870-5-101 7.4.8 defines four modes of acquisition:

=====  ================================================  =====================================================
Mode   Freeze                                            Transmission
=====  ================================================  =====================================================
A      ``point.freeze()`` in the server application      spontaneous, ``point.transmit_on_freeze = True``
B      ``point.freeze()`` in the server application      counter interrogation by the client
C      counter interrogation command of the client       counter interrogation by the client
D      counter interrogation command of the client       spontaneous, ``point.transmit_on_freeze = True``
=====  ================================================  =====================================================

Modes C and D let any connected master freeze and reset counters, so the server must allow it explicitly:

.. code-block:: python

   server.counter_freeze_enabled = True   # default False: freeze commands are refused

   counter = station.add_point(io_address=20, info=c104.BinaryCounterInfo(0), timestamped=True)
   counter.transmit_on_freeze = True      # modes A and D

   counter.freeze(reset=False)            # modes A and B: local freeze, e.g. every quarter hour

A client freezes, resets and reads with **Connection.counter_interrogation**:

.. code-block:: python

   connection.counter_interrogation(common_address=47, freeze=c104.Frz.FREEZE_WITHOUT_RESET)  # modes C and D
   connection.counter_interrogation(common_address=47, freeze=c104.Frz.FREEZE_WITH_RESET)
   connection.counter_interrogation(common_address=47, freeze=c104.Frz.COUNTER_RESET)
   connection.counter_interrogation(common_address=47)                                       # read, modes B and C

A freeze or reset completes on the ACT_CON; a read waits for the ACT_TERM. ``report_ms`` on a counter does not freeze,
it sends the counter with cause SPONTANEOUS at that interval. Counter groups are described in :ref:`c104.Groups`.
