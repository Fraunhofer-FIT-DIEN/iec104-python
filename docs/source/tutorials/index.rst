Tutorials
=========

The tutorials lead from the smallest pair of server and client to redundant connections, a gateway for a Modbus
plant and a proxy between control station and outstations. Each one is built in steps: every step adds one thing,
explains why, and shows what the program prints.

.. list-table::
   :header-rows: 1
   :widths: 28 72

   * - Tutorial
     - What you learn
   * - :doc:`first_steps`
     - stations, points and information; connect a client to a server; callbacks; what happens at connect and after
       a lost connection
   * - :doc:`monitoring`
     - report measured values and states: periodically, on change, with quality and time tag, with a threshold,
       several in one message
   * - :doc:`commands`
     - send and answer commands: confirm, refuse, report the result, select and execute
   * - :doc:`discovery`
     - ask instead of wait: interrogation, read, counters, groups; a client that learns stations and points by
       itself
   * - :doc:`counters`
     - ask for a part of the points with interrogation groups; read energy counters: freeze, reset, sequence
       number, counter groups
   * - :doc:`timestamps`
     - time tags: Python ``datetime`` and ``c104.DateTime``, with or without time tag, the flags, time zone and
       summer time of a station, clock synchronization, commands that arrive too late
   * - :doc:`files`
     - file transfer: directory, download, upload with limits, delete, and what a failed transfer looks like
   * - :doc:`redundancy`
     - two connections to one outstation: switch over by hand, survive a failure, keep events while no connection
       is there, several control stations
   * - :doc:`modbus`
     - connect a Modbus plant to a control station: from one register to a gateway that survives failures and
       slow devices
   * - :doc:`asyncio`
     - use c104 in an asyncio program: calls that wait, callbacks into the event loop, commands answered by a
       coroutine
   * - :doc:`tls`
     - protect a connection with TLS: certificates, validation, known partners only, versions and cipher suites,
       and how to find out why a handshake fails
   * - :doc:`proxy`
     - a proxy between a control station and several outstations: pass ASDUs unchanged, filter them, mirror the
       process image, check and forward commands

Where to start
--------------

Everybody starts with :doc:`first_steps`. After that the way depends on the goal:

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Your goal
     - Read in this order
   * - simulate an outstation (server)
     - :doc:`monitoring`, :doc:`commands`, :doc:`timestamps`; then what the device has: :doc:`counters`,
       :doc:`files`, :doc:`redundancy`
   * - build a control station (client)
     - :doc:`discovery`, :doc:`commands`, :doc:`counters`, :doc:`timestamps`, :doc:`redundancy`
   * - connect a plant with another protocol
     - :doc:`monitoring`, :doc:`commands`, then :doc:`modbus`
   * - use c104 inside an asyncio program
     - :doc:`monitoring`, :doc:`commands`, then :doc:`asyncio`
   * - test security or conformance
     - :doc:`tls`, :doc:`proxy`, then :ref:`c104.SecurityAudits`

Three pages are worth a bookmark from the first day: :ref:`c104.Types` (which class for which type),
:ref:`c104.Callbacks` (every callback with its signature) and :doc:`../troubleshooting`. Words of the protocol are
explained in the :doc:`../glossary`.

How to run them
---------------

The scripts are in ``examples/tutorials`` of the repository and need only c104 (:doc:`../install`):

.. code-block:: bash

   cd examples/tutorials
   python3 first_steps_1.py

Most tutorials run a server and a client in **one** script on ``127.0.0.1:2404``, so one terminal is enough. In a
real system these are two programs on two machines; the code of the two sides is kept apart in every script. The
Modbus tutorial and the proxy tutorial use several programs, as a real installation does. The TLS tutorial needs
test certificates, which ``bin/gen-certs.sh`` creates.

Words used in the tutorials
---------------------------

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Word
     - Meaning
   * - server
     - the remote terminal unit (RTU, outstation, controlled station): it owns the process data. ``c104.Server``
   * - client
     - the control station (master, SCADA): it connects to servers. ``c104.Client`` with one ``c104.Connection``
       per server
   * - station
     - a part of a server with its own common address (CA, 1 to 65534). ``c104.Station``
   * - point
     - one information object of a station with its information object address (IOA), unique within the station.
       ``c104.Point``
   * - information
     - what a point holds: value, quality, time. Its class defines the type of the point, for example
       ``c104.ShortInfo`` for a measured value or ``c104.SingleCmd`` for a single command
       (:doc:`../python/information/index`)
   * - monitor direction
     - from the server to the client: states, measured values, counters
   * - control direction
     - from the client to the server: commands, set points, interrogations
   * - cause of transmission
     - why a message is sent: ``SPONTANEOUS``, ``PERIODIC``, ``INTERROGATED_BY_STATION``, ``ACTIVATION`` ...
       (``c104.Cot``)

.. toctree::
   :maxdepth: 1
   :hidden:

   first_steps
   monitoring
   commands
   discovery
   counters
   timestamps
   files
   redundancy
   modbus
   asyncio
   tls
   proxy

More examples by feature
------------------------

* interrogation groups: :doc:`../python/groups`
* integrated totals (counters): :doc:`../python/integratedtotals`
* file transfer: :doc:`../python/filetransfer`
* redundancy groups: :doc:`../python/server`
* supervision times and flow control: :doc:`../python/protocolparameters`
* stations and points in a YAML file instead of in the program: :doc:`../python/config`
* conformance tests and security audits (magic point, access to ASDUs, raw frames): :doc:`../python/security`
