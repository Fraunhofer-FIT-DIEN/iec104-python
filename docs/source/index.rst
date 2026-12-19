iec104-python
=============

**c104** is a Python module for the telecontrol protocol IEC 60870-5-104, the protocol between control stations and
substations of power grids and other utilities. It can play both sides:

* a **server**: a remote terminal unit (RTU, outstation) that offers measured values and states and takes commands,
* a **client**: a control station (SCADA, master) that connects to such units.

It is made for simulation, testing and research: build the counterpart of a device under test, simulate many
stations, connect a plant with another protocol through a gateway, or examine the security of a connection. The
module wraps the C library lib60870-C and adds an object model of stations and points, callbacks and the procedures
of the protocol.

In five minutes
---------------

.. code-block:: bash

   python3 -m pip install c104

This script runs a server and a client in one process. The server offers one measured value, changes it and reports
it; the client receives it.

.. literalinclude:: ../../examples/tutorials/first_steps_1.py
   :start-after: PORT = 2404

.. code-block:: text

   $ python3 first_steps_1.py
   connected, the client knows the voltage as 0.0 V
   after the report the client knows it as 231.5 V

What happens here, line by line, is the subject of :doc:`tutorials/first_steps`.

Where to go next
----------------

.. list-table::
   :header-rows: 1
   :widths: 38 62

   * - You want to
     - Read
   * - learn c104 step by step
     - :doc:`tutorials/index`, with a path for each of the usual goals
   * - find the class for a type like ``M_ME_NC_1``
     - :ref:`c104.Types`
   * - know which callbacks exist and what they do
     - :ref:`c104.Callbacks`
   * - look up a word of the protocol
     - :doc:`glossary`
   * - find out why something does not work
     - :doc:`troubleshooting`
   * - look up a class, a method or an enum
     - :doc:`python/index`
   * - update from version 2
     - :doc:`migrate_v3`
   * - know what of the standard is supported
     - :doc:`interoperability`

More scripts are in the `examples <https://github.com/Fraunhofer-FIT-DIEN/iec104-python/tree/main/examples>`_
directory of the repository.

.. toctree::
   :maxdepth: 1
   :caption: Contents:

   install
   tutorials/index
   troubleshooting
   glossary
   python/index
   interoperability
   migrate_v3
   changelog
   core/index
