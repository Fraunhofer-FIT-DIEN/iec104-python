File transfer
#############

Besides single values the protocol moves whole files: settings of a protection relay, disturbance records, lists of
events. You build an outstation that offers, takes and deletes files, and a control station that uses it. The
script ``examples/tutorials/files.py`` runs all five steps in a row.

.. list-table::
   :header-rows: 1
   :widths: 8 37 55

   * - Step
     - Subject
     - What is used
   * - 1
     - the directory
     - ``Server.on_file_directory``, ``Connection.read_directory``, ``c104.FileInfo``
   * - 2
     - download
     - ``Server.on_file_request``, ``Connection.read_file``
   * - 3
     - upload and limits
     - ``Server.on_file_announced``, ``Server.on_file_received``, ``Connection.write_file``,
       ``Server.max_file_size``
   * - 4
     - delete, and a directory that changes
     - ``Server.on_file_delete``, ``Station.transmit_file_directory``, ``Connection.on_file_directory``
   * - 5
     - a failed transfer
     - ``c104.FileTransferError``

How the protocol sees a file
----------------------------

* A file belongs to a station and is addressed by an **information object address** and a **name of file**, a
  number that also tells the kind: 1 a transparent file (any content), 2 disturbance data, 3 a sequence of events,
  4 recorded analogue values, 128 to 255 private kinds.
* A file consists of **sections**. A section is a part that makes sense on its own, for example one record. c104
  handles a file as ``list[bytes]``, one ``bytes`` per section, and never looks into the content.
* On the wire a section travels in segments, pieces small enough for one message, with checksums per section and
  per file. The module does all of that, in both directions; the application sees whole files only.

The outstation keeps its files in a dictionary:

.. literalinclude:: ../../../examples/tutorials/files.py
   :start-after: PORT = 2404
   :end-before: lock = threading.Lock()

File transfer is off until the server switches it on, and nothing is offered or taken without a callback:

.. literalinclude:: ../../../examples/tutorials/files.py
   :pyobject: build_server

Step 1: the directory
---------------------

**Goal:** the control station learns which files exist.

.. literalinclude:: ../../../examples/tutorials/files.py
   :pyobject: directory

.. literalinclude:: ../../../examples/tutorials/files.py
   :pyobject: on_file_directory

.. literalinclude:: ../../../examples/tutorials/files.py
   :pyobject: step_1_directory

.. code-block:: text

   --- step 1: the directory
   CL  directory: 1000/1 (24 octets), 1002/3 (40 octets)

A ``c104.FileInfo`` is one line of the directory: address, name, length and time of creation. The callback gets
the address the client named in its call and returns a list; the client gets a tuple.

Step 2: download
----------------

**Goal:** the control station fetches the settings file.

.. literalinclude:: ../../../examples/tutorials/files.py
   :pyobject: on_file_request

.. literalinclude:: ../../../examples/tutorials/files.py
   :pyobject: step_2_download

.. code-block:: text

   --- step 2: download
   SV  download of file 1000/1: ok
   CL  2 sections: [b'relay=7SJ82\n', b'ratio=400/1\n']
   CL  as one text: 'relay=7SJ82\nratio=400/1\n'

The server hands over the whole file at once; ``read_file`` returns it when the last section arrived and every
checksum matched. The call blocks the thread that called it; the callbacks and other threads keep running. One
file transfer runs per connection at a time.

Step 3: upload
--------------

**Goal:** the control station sends new settings, and the outstation takes only what it wants.

An upload has two callbacks. The first decides **before** any data is sent, from kind and length alone; the second
gets the complete file.

.. literalinclude:: ../../../examples/tutorials/files.py
   :pyobject: on_file_announced

.. literalinclude:: ../../../examples/tutorials/files.py
   :pyobject: on_file_received

.. literalinclude:: ../../../examples/tutorials/files.py
   :pyobject: step_3_upload

.. code-block:: text

   --- step 3: upload
   SV  upload of file 1001/1 with 35 octets announced: accepted
   SV  file 1001/1 stored, 3 section(s)
   CL  --> file 1001/1: stored
   SV  upload of file 1003/3 with 10 octets announced: refused
   CL  --> file 1003/3, 10 octets: REFUSED
   CL  --> file 1003/1, 2000 octets: REFUSED

* The second file is refused by the callback: this outstation takes transparent files only.
* The third file is refused by the module: it is longer than ``Server.max_file_size``. The callback is not even
  asked. Set the limits to what the device can hold; ``max_file_sections`` limits the number of sections.
* ``on_file_received`` returning anything but ``SUCCESS`` tells the client that the file was not stored, for
  example because its content makes no sense.

.. warning::

   A file that arrives from the network is input like any other. Check an uploaded file before it is used, and
   never build a path of the file system from the numbers a client sent without checking them.

Step 4: delete
--------------

**Goal:** the control station deletes a file, and every control station learns that the directory changed.

.. literalinclude:: ../../../examples/tutorials/files.py
   :pyobject: on_file_delete

.. literalinclude:: ../../../examples/tutorials/files.py
   :pyobject: on_directory_changed

.. literalinclude:: ../../../examples/tutorials/files.py
   :pyobject: step_4_delete

.. code-block:: text

   --- step 4: delete
   SV  delete of file 1002/3: done
   CL  --> delete 1002/3: confirmed
   CL  <-- the server reports: 1000/1 (24 octets), 1001/1 (35 octets)
   CL  directory: 1000/1 (24 octets), 1001/1 (35 octets)

``Station.transmit_file_directory`` sends a directory without being asked, to all clients. An outstation also uses
it when a new file appears, for example a disturbance record.

On the client, take ``Connection.on_file_directory`` as a **signal**, not as the directory: a long directory, or
one whose addresses are not consecutive, arrives in several messages and the callback is called for each. The
script therefore only sets an event, and the main thread reads the whole directory. Reading in the callback itself
is not possible: it would wait for an answer on the thread that receives it (:ref:`c104.Callbacks`).

Step 5: a failed transfer
-------------------------

**Goal:** know what the client sees when a transfer fails.

.. literalinclude:: ../../../examples/tutorials/files.py
   :pyobject: step_5_failure

.. code-block:: text

   --- step 5: a file that does not exist
   SV  download of file 1002/3: refused
   CL  FileTransferError: File selection refused by the server
   CL  directory: 1000/1 (24 octets), 1001/1 (35 octets)

``read_file`` and ``read_directory`` raise ``c104.FileTransferError`` if the server refuses, a checksum fails twice,
a limit is exceeded, the supervision time ends or the connection is lost; ``error.code`` holds the error code of
the server, if it sent one. ``write_file`` and ``delete_file`` return False for a refusal. After a failure the
connection is as usable as before.

What else there is
------------------

* ``Connection.query_log`` and ``Server.on_file_query`` request a part of an archive file by time (QueryLog).
* ``Connection.max_file_size`` protects the client against a server that sends too much.
* ``Server.file_transfer_timeout_ms`` ends a transfer a client abandoned.
* The callbacks use annotations like ``list[bytes] | None``. With Python 3.9 they need
  ``from __future__ import annotations`` at the top of the file, as in the script.

The layouts of the structured kinds of files are summarized in :ref:`c104.FileTransfer`.

The whole script
----------------

.. literalinclude:: ../../../examples/tutorials/files.py
   :pyobject: build_client

.. literalinclude:: ../../../examples/tutorials/files.py
   :pyobject: main

Next: :doc:`redundancy`.
