.. _c104.Config:

Configuration files (YAML)
##########################

``c104.config`` writes the stations, points and settings of servers and clients to a YAML file and creates them
again from such a file. A point list then lives next to the program instead of inside it, can be edited by hand,
compared between versions and shared between the simulation of an outstation and the control station that talks
to it.

.. code-block:: python

   import c104
   import c104.config

   c104.config.save("plant.yaml", my_server, my_client)

   config = c104.config.load("plant.yaml")
   my_server = config.servers[0]
   my_client = config.clients[0]
   my_server.start()

The module is not imported with ``import c104``; the YAML functions need PyYAML:

.. code-block:: bash

   python3 -m pip install "c104[yaml]"

``to_dict`` and ``from_dict`` give and take the same configuration as a ``dict`` and work without PyYAML, for
example to store it as JSON.

A file
------

.. literalinclude:: ../../../examples/plant.yaml
   :language: yaml

* A setting that is left out keeps its default value, and ``save`` leaves out every setting that still has it, except
  ``ip`` and ``port``.
  ``full=True`` writes them all, which is a quick way to see what can be set.
* The names are the names of the constructor arguments and properties of :ref:`c104.Server`, :ref:`c104.Client`,
  :ref:`c104.Connection`, :ref:`c104.Station` and :ref:`c104.Point`; ``protocol_parameters`` holds those of
  :ref:`c104.ProtocolParameters`. Members of an enum are written by name, durations in seconds.
* The ``type`` of a point is its type identification and decides the information class and the time tag
  (:ref:`c104.Types`): ``M_ME_NC_1`` is a ``c104.ShortInfo`` without, ``M_ME_TF_1`` one with time tag.
* A point takes one line. ``magic: true`` makes a magic point, whose ``type`` is optional.
* ``value`` and ``quality`` are the state a point starts with. ``save`` writes them only with ``values=True``.
  A number is a number, a state the name of its member (``"ON"``, ``LOWER``), a set of flags the list of the set
  names (``quality: [Invalid, Blocked]``).
* Connections of a client with the same ``redundancy_group`` number form a redundancy group. A server lists its
  groups under ``redundancy_groups`` with ``name`` and ``allowed_clients``.

.. note::

   YAML 1.1, which PyYAML reads, takes an unquoted ``ON``, ``OFF``, ``yes`` or ``no`` for a boolean. Quote the
   states of a double point: ``value: "ON"``. For ``ON`` and ``OFF`` c104 accepts the boolean as well.

What a file does not hold
-------------------------

* **Callbacks.** Assign them after loading: ``config.servers[0].get_station(47).get_point(201).on_receive(...)``.
* **Transport security.** Pass a :ref:`c104.TransportSecurity` to ``load``; it is used for every server and
  client of the file. Keys and certificates stay out of the point list this way.
* **Files** of the file transfer and the selection or the frozen value of a point.

Loading creates new objects and starts none of them. A file is read with the safe loader of PyYAML: it holds
values only and cannot run code.

Errors
------

A file that cannot be applied raises ``c104.config.ConfigError`` (a ``ValueError``). The message starts with the
place:

.. code-block:: text

   servers[0].stations[0].points[3]: type: 'M_ME_XX_1' is not a member of c104.Type (M_SP_NA_1, M_SP_TA_1, M_DP_NA_1, ...)
   servers[0].stations[0].points[7]: the station has a point with io_address 100 already
   clients[0].connections[1]: unknown setting keepalive

An unknown name is an error, not ignored: a typing mistake in a setting would otherwise go unnoticed. The objects
created before the error are dropped.

Reference
---------

.. automodule:: c104.config
   :members: to_dict, from_dict, dumps, loads, save, load, Config, ConfigError, VERSION
   :member-order: bysource
