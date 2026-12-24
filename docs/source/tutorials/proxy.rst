A proxy between control station and outstations
###############################################

A proxy sits between a control station and one or more outstations. Towards the control station it is a server,
towards each outstation a client, and Python code in between decides what passes.

.. code-block:: text

   control station            proxy                                   outstations
   (104 client)    <--104-->  c104.Server + c104.Client  <--104-->    (104 servers)

What it is good for:

* **aggregate**: several outstations appear as one server with several stations
* **filter**: a control station may read everything but command only some objects
* **observe**: log who sent which command; test how a control station reacts to refused or missing answers
  (:ref:`c104.SecurityAudits`)
* **convert**: other addresses, other limits, an additional station with states of the proxy itself

There are two ways to build one, and the tutorial walks through both:

.. list-table::
   :header-rows: 1
   :widths: 8 22 70

   * - Step
     - Script
     - New
   * - 1
     - ``proxy_1.py``
     - ASDU level: everything passes unchanged
   * - 2
     - ``proxy_2.py``
     - ASDU level: several outstations, a rule, an answer of the proxy itself
   * - 3
     - ``proxy_3.py``
     - point level: the proxy mirrors the process image; a failing outstation
   * - 4
     - ``proxy_4.py``
     - point level: commands, checked by Python code and answered later

.. list-table::
   :header-rows: 1
   :widths: 20 40 40

   * -
     - ASDU level (steps 1 and 2)
     - Point level (steps 3 and 4)
   * - the proxy handles
     - octets of an ASDU
     - points with value, quality and time
   * - it knows
     - type, cause and common address from the first octets
     - the whole process image
   * - an interrogation is answered by
     - the outstation
     - the proxy, from the mirrored state
   * - what passes
     - everything, also types c104 has no class for, unless a rule drops it
     - what the code passes on
   * - if an outstation fails
     - requests get lost
     - the proxy still answers and can mark the values as outdated

The setup
---------

As in :doc:`modbus`, every program gets its own terminal:

.. code-block:: bash

   cd examples/tutorials
   python3 proxy_outstation.py            # terminal 1: outstation, common address 47, port 2405
   python3 proxy_outstation.py 2406 48    # terminal 2: outstation, common address 48, port 2406 (from step 2 on)
   python3 proxy_1.py                     # terminal 3: the proxy, one of the four steps, port 2404
   python3 control_station.py             # terminal 4: the control station

**The outstation** (``proxy_outstation.py``) is a small c104 server:

.. list-table::
   :header-rows: 1
   :widths: 12 30 58

   * - IOA
     - Type
     - Content
   * - 100
     - measured value, short floating point
     - voltage, changes every second
   * - 103
     - measured value, short floating point
     - power limit in operation
   * - 200
     - single point
     - the fan is running
   * - 300
     - single command
     - switch the fan; the result shows IOA 200
   * - 400
     - set point command, short floating point
     - set the power limit, 0 to 100 %; the result shows IOA 103

**The control station** is ``control_station.py`` of the Modbus tutorial. Without arguments it shows everything it
receives; ``python3 control_station.py single 300 on`` and ``python3 control_station.py setpoint 400 60`` send a
command to the station with the common address 47.

Step 1: everything passes
-------------------------

**Goal:** the smallest proxy: one outstation, and the control station notices no difference.

Two callbacks do the work. ``Server.on_receive_asdu`` is called for every ASDU a control station sends, **before**
the server looks at it; ``Connection.on_receive_asdu`` for every ASDU of the outstation, before the client looks at
it. Both get the ASDU as ``bytes``. Returning ``True`` means "taken": c104 does nothing else with it.

.. literalinclude:: ../../../examples/tutorials/proxy_1.py
   :pyobject: Proxy

The front server has no station and no point. ``send_asdu`` sends the octets as they are; sequence numbers,
acknowledgements and timers of both connections stay with c104.

The proxy prints what passes. ``describe`` reads type, cause and common address from the first six octets:

.. literalinclude:: ../../../examples/tutorials/proxy_1.py
   :pyobject: describe

The proxy, while the control station connects and sends ``single 300 on`` (without the lines of the voltage that
changes every second):

.. code-block:: text

   <-- Type.M_EI_NA_1 Cot.INITIALIZED, CA 47
   --> Type.C_IC_NA_1 Cot.ACTIVATION, CA 65535
   <-- Type.C_IC_NA_1 Cot.ACTIVATION_CON, CA 47
   <-- Type.M_SP_NA_1 Cot.INTERROGATED_BY_STATION, CA 47
   <-- Type.M_ME_NC_1 Cot.INTERROGATED_BY_STATION, CA 47
   <-- Type.C_IC_NA_1 Cot.ACTIVATION_TERMINATION, CA 47
   --> Type.C_SC_NA_1 Cot.ACTIVATION, CA 47
   <-- Type.C_SC_NA_1 Cot.ACTIVATION_CON, CA 47
   <-- Type.M_SP_NA_1 Cot.RETURN_INFO_REMOTE, CA 47
   <-- Type.C_SC_NA_1 Cot.ACTIVATION_TERMINATION, CA 47

The control station:

.. code-block:: text

   connection: ConnectionState.OPEN_MUTED
   <-- CA 47 IOA 200 Cot.INTERROGATED_BY_STATION: False
   <-- CA 47 IOA 100 Cot.INTERROGATED_BY_STATION: 231.50
   <-- CA 47 IOA 103 Cot.INTERROGATED_BY_STATION: 100.00
   connection: ConnectionState.OPEN
   <-- CA 47 IOA 100 Cot.SPONTANEOUS: 232.00
   <-- CA 47 IOA 200 Cot.RETURN_INFO_REMOTE: True

And the outstation saw the command with the originator address of the control station:

.. code-block:: text

   <-- fan on from originator 0

Two things are too simple in this step. Every ASDU of the outstation goes to **every** connected control station,
also the confirmation of a command another one sent. And there is one outstation only.

Step 2: several outstations and a rule
--------------------------------------

**Goal:** two outstations behind one address; set point commands do not pass.

The common address in octets 5 and 6 of the ASDU selects the outstation. An ASDU for all stations (65535), the
interrogation at connect for example, goes to each of them. The proxy remembers which control station asked, so that
the answer goes back to it:

.. literalinclude:: ../../../examples/tutorials/proxy_2.py
   :pyobject: Proxy.on_master_asdu

``peer`` is the connection of the control station that sent the ASDU (``c104.Peer``); ``Server.send_asdu`` with
``peer=`` sends to this one only.

.. literalinclude:: ../../../examples/tutorials/proxy_2.py
   :pyobject: Proxy.on_outstation_asdu

.. literalinclude:: ../../../examples/tutorials/proxy_2.py
   :pyobject: is_answer

The rule is a function of its own:

.. literalinclude:: ../../../examples/tutorials/proxy_2.py
   :pyobject: allowed

Dropping a command silently would leave the control station waiting until its timeout. The proxy answers instead, as
an outstation would: with the same ASDU, the cause "activation confirmation" and the negative bit.

.. literalinclude:: ../../../examples/tutorials/proxy_2.py
   :pyobject: negative_confirmation

``python3 control_station.py single 300 on`` and ``python3 control_station.py setpoint 400 60``:

.. code-block:: text

   --> single 300 on: confirmed after 0.1 s
   --> setpoint 400 60: REFUSED after 0.0 s

The proxy:

.. code-block:: text

   --> Type.C_SC_NA_1 Cot.ACTIVATION, CA 47
   <-- Type.C_SC_NA_1 Cot.ACTIVATION_CON, CA 47
   <-- Type.M_SP_NA_1 Cot.RETURN_INFO_REMOTE, CA 47
   <-- Type.C_SC_NA_1 Cot.ACTIVATION_TERMINATION, CA 47
   -X> Type.C_SE_NC_1 Cot.ACTIVATION, CA 47: refused by the proxy

The control station sees both outstations as two stations of one server:

.. code-block:: text

   <-- CA 48 IOA 200 Cot.INTERROGATED_BY_STATION: False
   <-- CA 47 IOA 200 Cot.INTERROGATED_BY_STATION: False
   <-- CA 48 IOA 100 Cot.INTERROGATED_BY_STATION: 231.00
   <-- CA 48 IOA 103 Cot.INTERROGATED_BY_STATION: 100.00
   <-- CA 47 IOA 100 Cot.INTERROGATED_BY_STATION: 231.00
   <-- CA 47 IOA 103 Cot.INTERROGATED_BY_STATION: 100.00

The callbacks of the two connections run in two threads; ``Proxy.log`` and the lock around ``masters`` take care of
that.

The limits of this level show here. A rule about a **value** ("no power limit above 80 %") needs the octets of the
information object decoded by hand. And while an outstation is down, the control station gets no answer for it at
all.

Step 3: the proxy knows the process image
-----------------------------------------

**Goal:** the proxy holds every value as a point, answers interrogations itself and marks the values of a lost
outstation.

Now both sides are used as in the other tutorials: stations and points on the client **and** on the server. For
every object an outstation reports, the proxy adds a point to the front server, the mirror.

.. literalinclude:: ../../../examples/tutorials/proxy_3.py
   :pyobject: Proxy.__init__

The proxy does not list the points of the outstations. It interrogates each outstation at connect
(``init=c104.Init.INTERROGATION``) and learns them from the answer (:doc:`discovery`, step 6). A point can be added
to a server that is running:

.. literalinclude:: ../../../examples/tutorials/proxy_3.py
   :pyobject: Proxy.on_new_point

An object in ``HIDDEN`` gets no point, so the control station never sees it.

Every report of an outstation updates the mirror and is passed on:

.. literalinclude:: ../../../examples/tutorials/proxy_3.py
   :pyobject: Proxy.on_monitor

``mirror.info = message.info`` copies value, quality and time tag in one go. From here on the front server does the
rest by itself: an interrogation or a read command of a control station is answered from the mirrors, without a
message to the outstation.

The proxy also has a station of its own, with the common address 1: one single point per outstation that tells
whether the outstation is connected. When an outstation is lost, the proxy keeps the last values and marks them:

.. literalinclude:: ../../../examples/tutorials/proxy_3.py
   :pyobject: Proxy.on_state_change

The proxy at start, then outstation 47 is stopped (Ctrl+C) and started again:

.. code-block:: text

   new: CA 47 IOA 200 Type.M_SP_NA_1
   new: CA 47 IOA 100 Type.M_ME_NC_1
   new: CA 47 IOA 103 Type.M_ME_NC_1
   new: CA 48 IOA 200 Type.M_SP_NA_1
   new: CA 48 IOA 100 Type.M_ME_NC_1
   outstation 47: connected
   outstation 48: connected
   outstation 47: LOST
   outstation 47: connected

While the outstation is down, every failed attempt to connect ends in ``CLOSED_AWAIT_RECONNECT`` again, so ``LOST`` is
printed once per attempt. An attempt can take up to the connection timeout (t0, 30 seconds by default), so the
reconnect may come that much later.

The control station (without the lines of station 48, whose voltage keeps arriving):

.. code-block:: text

   <-- CA 1 IOA 47 Cot.INTERROGATED_BY_STATION: True
   <-- CA 1 IOA 48 Cot.INTERROGATED_BY_STATION: True
   <-- CA 47 IOA 200 Cot.INTERROGATED_BY_STATION: False
   <-- CA 47 IOA 100 Cot.INTERROGATED_BY_STATION: 231.00
   <-- CA 47 IOA 103 Cot.INTERROGATED_BY_STATION: 100.00
   <-- CA 48 IOA 200 Cot.INTERROGATED_BY_STATION: False
   <-- CA 48 IOA 100 Cot.INTERROGATED_BY_STATION: 231.00
   <-- CA 47 IOA 100 Cot.SPONTANEOUS: 230.50
   <-- CA 1 IOA 47 Cot.SPONTANEOUS: False
   <-- CA 47 IOA 200 Cot.SPONTANEOUS: False, quality Quality set: { NonTopical | Invalid }, is_good: False
   <-- CA 47 IOA 100 Cot.SPONTANEOUS: 230.50, quality Quality set: { NonTopical | Invalid }, is_good: False
   <-- CA 47 IOA 103 Cot.SPONTANEOUS: 100.00, quality Quality set: { NonTopical | Invalid }, is_good: False
   <-- CA 47 IOA 200 Cot.SPONTANEOUS: False
   <-- CA 47 IOA 100 Cot.SPONTANEOUS: 230.50
   <-- CA 47 IOA 103 Cot.SPONTANEOUS: 100.00
   <-- CA 1 IOA 47 Cot.SPONTANEOUS: True
   <-- CA 47 IOA 100 Cot.SPONTANEOUS: 231.00

The lines with ``INTERROGATED_BY_STATION`` may arrive twice: the front server announces its stations (end of
initialization) after the first interrogation, and the client then interrogates again
(``Connection.reinit_on_end_of_initialization``).

IOA 103 of station 48 is missing: it is in ``HIDDEN``. After the reconnect the proxy interrogates the outstation
again; ``on_monitor`` sees that the mirror differs and reports the fresh values.

This step passes no commands: the front server has no command points, so it refuses every command with "unknown
information object address".

Step 4: commands
----------------

**Goal:** commands reach the outstation, but only those the proxy lets pass.

An outstation does not report its command points, so their addresses are configured. They are **magic points**
(:ref:`c104.SecurityAudits`) on both sides: a magic point takes a command of any type, and the proxy need not know
which type the outstation expects.

.. literalinclude:: ../../../examples/tutorials/proxy_4.py
   :start-after: self.lock = threading.Lock()
   :end-before: def log
   :dedent: 8

A command must be sent on to the outstation, and the answer of the outstation decides the answer to the control
station. A callback cannot wait for it: ``Point.transmit`` of a command raises ``RuntimeError`` in a callback. As in
:doc:`modbus` (step 5), the callback returns at once and a worker thread answers later:

.. literalinclude:: ../../../examples/tutorials/proxy_4.py
   :pyobject: Proxy.on_command

.. literalinclude:: ../../../examples/tutorials/proxy_4.py
   :pyobject: Proxy.answer_commands

Here the rule about a value is one line: ``message.info.value`` is a number. A command the proxy refuses never
reaches the outstation.

``single 300 on``, ``setpoint 400 60`` and ``setpoint 400 90`` at the control station:

.. code-block:: text

   --> single 300 on: confirmed after 0.1 s
   --> setpoint 400 60: confirmed after 0.1 s
   --> setpoint 400 90: REFUSED after 0.0 s

The proxy:

.. code-block:: text

   --> CA 47 IOA 300 = True: confirmed by the outstation
   --> CA 47 IOA 400 = 60.0: confirmed by the outstation
   -X> CA 47 IOA 400 = 90.0: refused by the proxy

The outstation:

.. code-block:: text

   <-- fan on from originator 0
   <-- power limit 60.0 % from originator 0

The results (IOA 200 and IOA 103) come back through the mirrors of step 3.

Limits of the point level:

* A select is confirmed by the front server itself; only the execute reaches the outstation.
* A command with the test bit does not pass; the ASDU level passes it.
* Types c104 has no information class for (file transfer, private types) are not mirrored. Both levels can be
  combined in one proxy: ``on_receive_asdu`` takes such ASDUs and returns ``False`` for everything else.

The whole script
----------------

.. literalinclude:: ../../../examples/tutorials/proxy_4.py
   :start-at: PORT = 2404
   :end-before: class Proxy

.. literalinclude:: ../../../examples/tutorials/proxy_4.py
   :pyobject: main

More:

* reference of the calls used here and their rules: :ref:`c104.SecurityAudits`
* ``examples/proxy.py`` and ``examples/proxy_points.py`` are the two levels as compact scripts.
* A proxy with TLS on one side only: give ``transport_security`` to the front server or to the client
  (:doc:`tls`).
