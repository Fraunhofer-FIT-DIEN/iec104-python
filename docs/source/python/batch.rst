.. _c104.Batch:

Batch
###########

A batch sends several points of one station and one type in a single message instead of one message per point.
That saves traffic and keeps values together that belong together. Only a server sends batches
(``Server.transmit_batch``); a client receives them point by point, ``Point.on_receive`` is called once per point.
A batch that does not fit into one message is split into several.

>>> batch = c104.Batch(cause=c104.Cot.SPONTANEOUS, points=[current_l1, current_l2, current_l3])
>>> server.transmit_batch(batch)

Tutorial: :doc:`../tutorials/monitoring`, step 5.

.. autoclass:: c104.Batch
   :members:
   :exclude-members: __new__
