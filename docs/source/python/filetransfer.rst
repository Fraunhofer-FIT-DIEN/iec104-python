.. _c104.FileTransfer:

File transfer
#############

c104 moves files as bytes (IEC 60870-5-101 7.4.11, IEC 60870-5-104 7.11): it handles the procedure, the addressing
(common address, information object address, name of file), sections, segments, checksums, the directory and the
supervision time. A file is always a list of sections (``list[bytes]``); the content is never interpreted.

* Server: enable ``Server.file_transfer_enabled`` and decide with ``Server.on_file_request`` (download),
  ``Server.on_file_announced`` and ``Server.on_file_received`` (upload), ``Server.on_file_directory``,
  ``Server.on_file_delete`` and ``Server.on_file_query``. ``Station.transmit_file_directory`` reports a changed
  directory.
* Client: ``Connection.read_directory``, ``Connection.read_file``, ``Connection.write_file``,
  ``Connection.delete_file``, ``Connection.query_log`` and ``Connection.on_file_directory``.

.. autoclass:: c104.FileInfo
   :members:
   :exclude-members: __new__

.. autoexception:: c104.FileTransferError

Structured file kinds
---------------------

The name of file tells the kind: 1 transparent file, 2 disturbance data, 3 sequences of events, 4 sequences of recorded
analogue values, 128..255 private. Applications build and parse the contents of the structured kinds in Python; the
layouts below summarize IEC 60870-5-101.

Sequences of events (name of file 3, 101 7.4.11.3)
    The file has exactly one section of at most 64 000 octets. The section is a list of complete ASDUs, each carrying
    one event with time tag of type 30 to 40 (``M_SP_TB_1`` ... ``M_EP_TF_1``), concatenated: data unit identifier
    followed by one information object, as they would be sent spontaneously.

Sequences of recorded analogue values (name of file 4, 101 7.4.11.4)
    The file has one or more sections of identical structure, each one recording:

    ===================== =========================================================================================================================================================================
    Field                 Encoding
    ===================== =========================================================================================================================================================================
    start time Ts         CP56Time2a, 7 octets
    time interval         CP16 {factor UI8 1..255, time base UI8: 1 = 1 ms, 2 = 10 ms, 3 = 100 ms, 4 = 1 s, 5 = 1 min, 6 = 1 h}
    record identification CP16 {record address, record kind}
    number of elements    UI16
    information elements  the values at Ts + 0, 1, ... m × interval: binary counter readings (101 7.2.6.9), normalized values (7.2.6.6), or normalized values with quality descriptor QDS (7.2.6.3)
    ===================== =========================================================================================================================================================================

Disturbance data (name of file 2, 101 7.4.11.2)
    The file mirrors the disturbance records of IEC 60870-5-103; its layout is defined there.
