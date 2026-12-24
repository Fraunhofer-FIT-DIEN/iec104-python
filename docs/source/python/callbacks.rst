.. _c104.Callbacks:

Callbacks
#########

c104 calls the application through callbacks. This page lists all of them: when each one is called, what its answer does, and what happens if none is set. It is generated from the module by ``tests/doc_tables.py``.

Rules for every callback
------------------------

* A callback is set with the method of its name: ``server.on_clock_sync(callable=my_function)``. Setting it again replaces it.
* The function must have exactly the **parameter names and annotations** shown below; only the name of the function is free, and further parameters are allowed if they have a default value. Anything else is refused with ``ValueError``, and the message names the expected signature. Copy the line from the block below the table. With Python 3.9, annotations like ``c104.Station | None`` need ``from __future__ import annotations`` at the top of the file.
* A callback that raises an exception or returns something else than announced counts as a refusal, where it has a choice. The exception does not stop the program: it goes to ``sys.unraisablehook``, which prints it to stderr. The callback stays set.
* Callbacks run on threads of the module, not on the thread of the application, except ``Point.on_before_read``: ``Server.transmit_batch`` calls it on the thread of its caller. Guard data that both use, for example with a ``threading.Lock``, or hand the work to a queue (:doc:`../tutorials/asyncio`).
* A callback should return quickly: while it runs, the connection it belongs to handles nothing else. Work that takes time belongs on another thread; a command is then answered later with ``IncomingMessage.confirm`` (:doc:`../tutorials/modbus`).
* A callback never waits: ``Server.stop()``, ``Client.stop()`` and every call that waits for a response of the remote side (``Point.read``, ``Point.transmit`` of a command, the file transfers, the commands of ``Connection`` with ``wait_for_response=True``) raise ``RuntimeError`` in every callback. Send with ``wait_for_response=False`` or from another thread. ``Connection.connect()`` and ``Connection.disconnect()`` return at once in a callback. More: :ref:`c104.SecurityAudits`, section "Sending from a callback".

Callbacks of Server
-------------------

These callbacks are set on a ``c104.Server``.

.. list-table::
   :header-rows: 1
   :widths: 17 28 30 25

   * - Callback
     - Called when
     - Its answer
     - Without the callback
   * - ``on_connect``
     - a client asks for a connection, before it is accepted
     - True accepts, False refuses the client
     - every client is accepted, up to ``max_connections``
   * - ``on_clock_sync``
     - a clock synchronization command arrives (C_CS_NA_1)
     - ``SUCCESS`` confirms, ``FAILURE`` refuses, ``NONE`` sends no confirmation
     - the command is **refused**: nothing would take the time
   * - ``on_reset_process``
     - a reset process command arrives (C_RP_NA_1)
     - ``SUCCESS`` confirms, ``FAILURE`` refuses, ``NONE`` sends no confirmation
     - the command is **refused**: nothing would reset the process
   * - ``on_parameter_activation``
     - a client switches the periodic transmission of a point on or off (P_AC_NA_1)
     - ``SUCCESS`` switches and confirms, ``FAILURE`` refuses, ``NONE`` sends no confirmation
     - the activation is **refused**
   * - ``on_late_command``
     - a command with time tag was dropped because of ``Server.max_command_delay``
     - nothing, the callback only reports
     - the command is dropped without any trace
   * - ``on_unexpected_message``
     - a message arrives that does not fit: a type that is not a command, another type than that of the point, a wrong cause, an unknown station or address. A type c104 does not support is only answered
     - nothing, the callback only reports
     - the message is answered as the protocol demands, nothing is reported
   * - ``on_receive_raw``
     - any frame arrives, also those without ASDU (S and U format)
     - nothing, the callback only reports
     - nothing
   * - ``on_send_raw``
     - any frame is sent
     - nothing, the callback only reports
     - nothing
   * - ``on_receive_asdu``
     - an ASDU arrives, before the server handles it
     - True claims the ASDU: the server does nothing with it and sends no answer; False leaves it to the server
     - the server handles every ASDU
   * - ``on_file_directory``
     - a client calls the file directory
     - the list of files
     - the call is answered negatively
   * - ``on_file_request``
     - a client selects a file for download
     - the file as a list of sections, or None to refuse
     - the selection is **refused**
   * - ``on_file_announced``
     - a client announces a file for upload
     - True to receive the file, False to refuse
     - every upload is **refused**
   * - ``on_file_received``
     - an uploaded file arrived completely and every checksum matched
     - ``SUCCESS`` acknowledges the file, anything else acknowledges negatively
     - the file is acknowledged negatively
   * - ``on_file_delete``
     - a client asks to delete a file
     - True if the file was deleted
     - the deletion is **refused**
   * - ``on_file_query``
     - a client requests a part of an archive file by time (QueryLog, F_SC_NB_1)
     - True to accept the range, False to refuse
     - the request is answered with cause ``UNKNOWN_TYPE_ID``

.. code-block:: python

   def on_connect(server: c104.Server, ip: str) -> bool: ...

   def on_clock_sync(server: c104.Server, ip: str, date_time: c104.DateTime) -> c104.ResponseState: ...

   def on_reset_process(server: c104.Server, station: c104.Station | None, qualifier: c104.Qrp) -> c104.ResponseState: ...

   def on_parameter_activation(server: c104.Server, point: c104.Point, enabled: bool) -> c104.ResponseState: ...

   def on_late_command(server: c104.Server, message: c104.IncomingMessage, delay: datetime.timedelta) -> None: ...

   def on_unexpected_message(server: c104.Server, message: c104.IncomingMessage, cause: c104.Umc) -> None: ...

   def on_receive_raw(server: c104.Server, data: bytes) -> None: ...

   def on_send_raw(server: c104.Server, data: bytes) -> None: ...

   def on_receive_asdu(server: c104.Server, peer: c104.Peer, asdu: bytes) -> bool: ...

   def on_file_directory(server: c104.Server, station: c104.Station, io_address: int) -> list[c104.FileInfo]: ...

   def on_file_request(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int) -> list[bytes] | None: ...

   def on_file_announced(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, length: int) -> bool: ...

   def on_file_received(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, sections: list[bytes]) -> c104.ResponseState: ...

   def on_file_delete(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int) -> bool: ...

   def on_file_query(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, start: c104.DateTime | None, stop: c104.DateTime | None) -> bool: ...

Callbacks of Point
------------------

These callbacks are set on a ``c104.Point``, of a server or of a client.

.. list-table::
   :header-rows: 1
   :widths: 17 28 30 25

   * - Callback
     - Called when
     - Its answer
     - Without the callback
   * - ``on_receive``
     - server: a command for this point arrives; client: an information for this point arrives
     - server: ``SUCCESS`` confirms, ``FAILURE`` refuses, ``NONE`` sends no confirmation (answer later with ``IncomingMessage.confirm``). Both sides: after ``FAILURE`` the point gets its previous information back
     - server: every command is **confirmed**; client: the information is taken
   * - ``on_before_read``
     - server: right before the point is sent as answer to an interrogation, a counter interrogation or a read command, or in a batch
     - nothing; the place to fetch a fresh value
     - the point is sent as it is
   * - ``on_before_auto_transmit``
     - server: right before a periodic report (``report_ms``) or a background scan of the point
     - nothing; the place to fetch a fresh value
     - the point is sent as it is
   * - ``on_timer``
     - every ``interval_ms``, while a connection is active
     - nothing
     - nothing

.. code-block:: python

   def on_receive(point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState: ...

   def on_before_read(point: c104.Point) -> None: ...

   def on_before_auto_transmit(point: c104.Point) -> None: ...

   def on_timer(point: c104.Point) -> None: ...

``on_timer`` takes the interval as well: ``point.on_timer(callable=my_function, interval_ms=1000)``.

Callbacks of Client
-------------------

These callbacks are set on a ``c104.Client``, for all its connections.

.. list-table::
   :header-rows: 1
   :widths: 17 28 30 25

   * - Callback
     - Called when
     - Its answer
     - Without the callback
   * - ``on_new_station``
     - a message arrives from a station the connection does not know
     - nothing; add the station with ``Connection.add_station`` to take its data
     - the station is **added**
   * - ``on_new_point``
     - an information arrives for a point the station does not know
     - nothing; add the point with ``Station.add_point`` to take its data
     - the point is **added** with the type that arrived
   * - ``on_station_initialized``
     - a station reports the end of its initialization (M_EI_NA_1), for example after a restart
     - nothing, the callback only reports
     - nothing is reported; the connection repeats its interrogation and clock synchronization either way (``Connection.reinit_on_end_of_initialization``)

.. code-block:: python

   def on_new_station(client: c104.Client, connection: c104.Connection, common_address: int) -> None: ...

   def on_new_point(client: c104.Client, station: c104.Station, io_address: int, point_type: c104.Type) -> None: ...

   def on_station_initialized(client: c104.Client, station: c104.Station, cause: c104.Coi) -> None: ...

Callbacks of Connection
-----------------------

These callbacks are set on a ``c104.Connection``.

.. list-table::
   :header-rows: 1
   :widths: 17 28 30 25

   * - Callback
     - Called when
     - Its answer
     - Without the callback
   * - ``on_state_change``
     - the state of the connection changes: opened, closed, waiting for the reconnect, muted
     - nothing, the callback only reports
     - nothing
   * - ``on_unexpected_message``
     - a message arrives that does not fit: another type than that of the point, a wrong cause, an unknown station or address. A type c104 does not support is dropped without a report
     - nothing, the callback only reports
     - the message is ignored, nothing is reported
   * - ``on_receive_raw``
     - any frame arrives, also those without ASDU (S and U format)
     - nothing, the callback only reports
     - nothing
   * - ``on_send_raw``
     - any frame is sent
     - nothing, the callback only reports
     - nothing
   * - ``on_receive_asdu``
     - an ASDU arrives, before the connection handles it
     - True claims the ASDU: no point is updated and no other callback is called; False leaves it to the connection
     - the connection handles every ASDU
   * - ``on_file_directory``
     - the server sends a file directory by itself
     - nothing, the callback only reports
     - the directory is ignored

.. code-block:: python

   def on_state_change(connection: c104.Connection, state: c104.ConnectionState) -> None: ...

   def on_unexpected_message(connection: c104.Connection, message: c104.IncomingMessage, cause: c104.Umc) -> None: ...

   def on_receive_raw(connection: c104.Connection, data: bytes) -> None: ...

   def on_send_raw(connection: c104.Connection, data: bytes) -> None: ...

   def on_receive_asdu(connection: c104.Connection, asdu: bytes) -> bool: ...

   def on_file_directory(connection: c104.Connection, station: c104.Station, entries: tuple[c104.FileInfo, ...]) -> None: ...

Callbacks of TransportSecurity
------------------------------

These callbacks are set on a ``c104.TransportSecurity``, see :doc:`../tutorials/tls`.

.. list-table::
   :header-rows: 1
   :widths: 17 28 30 25

   * - Callback
     - Called when
     - Its answer
     - Without the callback
   * - ``on_event``
     - the TLS layer reports an event: failed handshake, insecure version, session established or resumed
     - nothing, the callback only reports
     - nothing; the decision of the TLS layer is the same

.. code-block:: python

   def on_event(tls: c104.TransportSecurity, level: c104.TlsEventLevel, code: int, message: str, peer: str) -> None: ...
