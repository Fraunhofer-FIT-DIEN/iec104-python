.. _c104.ProtocolParameters:

ProtocolParameters
###################

The protocol parameters are the supervision times and the flow control of a connection (APCI parameters of
IEC 60870-5-104). The defaults are those of the standard and fit most installations; change them only if the other
side demands other values. **Both sides must use the same values**; nothing in the protocol compares them.

.. list-table::
   :header-rows: 1
   :widths: 9 25 12 54

   * - Name
     - Property
     - Default
     - Meaning
   * - t0
     - ``connection_timeout``
     - 30 s
     - how long a connect may take
   * - t1
     - ``message_timeout``
     - 15 s
     - how long a sent frame may stay without acknowledgement; after that the connection is closed
   * - t2
     - ``confirm_interval``
     - 10 s
     - after this time a receiver acknowledges what it received, even if it has nothing to send; must be smaller
       than t1
   * - t3
     - ``keep_alive_interval``
     - 20 s
     - after this time without any frame a test frame is sent, to notice a dead connection
   * - k
     - ``send_window_size``
     - 12
     - a sender stops after k frames without acknowledgement and waits
   * - w
     - ``receive_window_size``
     - 8
     - a receiver acknowledges at the latest after w frames; must not exceed k, the standard recommends at most two thirds of k

What they mean in practice:

* A connection whose cable is pulled is noticed after t3 + t1 at the latest: the test frame after t3 stays
  unanswered for t1. With the defaults that is 35 seconds. Smaller values notice it sooner and cost more traffic. A
  client with a t3 smaller than t1 sends a test frame every t3 and closes after the third unanswered one, so after
  four times t3 (t3 = 10 s: 40 seconds).
* A sender whose frames are not acknowledged stops after k frames. A server queues what it has to send meanwhile; in
  the redundancy group modes ``Server.queued_message_count`` shows how much. A client does not queue: a call returns
  False while ``Connection.is_transmit_buffer_full`` is True.

>>> server = c104.Server()
>>> server.protocol_parameters.keep_alive_interval = 10
>>> connection = client.add_connection(ip="192.168.1.20")
>>> connection.protocol_parameters.keep_alive_interval = 10

.. autoclass:: c104.ProtocolParameters
   :members:
   :exclude-members: __init__,__new__

.. hint::

   Protocol parameters can only be modified while the owning ``c104.Server`` is stopped or the owning ``c104.Connection`` is closed; \
   configure them before calling ``server.start()`` / ``client.start()`` / ``connection.connect()``. \
   Writes while running raise ``RuntimeError``, values outside the IEC 60870-5-104 ranges raise ``ValueError``. \
   ``send_window_size`` of a connection can only be changed before its first connect.

   The window sizes depend on each other (``receive_window_size`` (w) must not exceed ``send_window_size`` (k)), \
   so set ``send_window_size`` first when increasing both and ``receive_window_size`` first when decreasing both.

   Prefer to read and write via the ``connection.protocol_parameters`` or ``server.protocol_parameters`` property instead of storing the instance. \
   The instance is a view onto the parameter block of the underlying lib60870-C and keeps its owner alive as long as it exists.
