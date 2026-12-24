Connect a Modbus plant
######################

A frequent task: a plant (inverter, meter, controller) speaks Modbus, the control station speaks IEC 60870-5-104.
c104 does not speak Modbus, but a gateway between the two is a short Python program: towards the control station it
is a 104 server, towards the plant a Modbus master.

.. code-block:: text

   control station            gateway                     plant
   (104 client)    <--104-->  c104.Server + Modbus master  <--Modbus TCP-->  (Modbus server)

Five steps lead from one register to a gateway that survives a failing and a slow plant:

.. list-table::
   :header-rows: 1
   :widths: 8 30 62

   * - Step
     - Script
     - New
   * - 1
     - ``modbus_gateway_1.py``
     - one register becomes one point
   * - 2
     - ``modbus_gateway_2.py``
     - a table of registers and coils; signed and 32 bit values; scaling
   * - 3
     - ``modbus_gateway_3.py``
     - the plant fails: quality and time tag
   * - 4
     - ``modbus_gateway_4.py``
     - commands: write a coil and a register
   * - 5
     - ``modbus_gateway_5.py``
     - a slow plant: answer commands later, poll in a thread

The setup
---------

Unlike the other tutorials, this one uses three programs, each in its own terminal, as a real installation does:

.. code-block:: bash

   cd examples/tutorials
   python3 modbus_plant_simulator.py     # terminal 1: the plant
   python3 modbus_gateway_1.py           # terminal 2: the gateway, one of the five steps
   python3 control_station.py            # terminal 3: the control station

**The plant** is simulated: a small inverter on ``127.0.0.1:1502``.

.. list-table::
   :header-rows: 1
   :widths: 22 48 30

   * - Modbus address
     - Content
     - Format
   * - register 0
     - grid voltage
     - unsigned, 0.1 V
   * - register 1
     - active power
     - signed, 0.01 kW
   * - registers 2 and 3
     - temperature
     - 32 bit float, high word first
   * - register 10
     - power limit, writable
     - unsigned, 0.1 %
   * - coil 0
     - inverter is running, writable
     - bit

**The Modbus master** is ``ModbusMaster`` in ``modbus_tcp.py``, about 60 lines with the standard library: it reads
coils, discrete inputs, holding and input registers and writes a single coil and a single register. For a real plant a
Modbus library such as pymodbus offers more (Modbus RTU, further function codes). The gateway uses four methods
(``read_registers``, ``read_bits``, ``write_coil``, ``write_register``) and the exception ``ModbusError``; only these
have to be replaced.

**The control station** is ``control_station.py``, a 104 client that learns the points of the gateway by itself
(:doc:`discovery`), prints what arrives and sends single commands and set points.

Step 1: one register, one point
-------------------------------

**Goal:** the voltage of the plant appears at the control station.

.. literalinclude:: ../../../examples/tutorials/modbus_gateway_1.py
   :pyobject: main

The whole gateway is a loop: read the register, scale it, assign it to the point. Everything else is c104:
``spontaneous_on_change`` reports the point whenever the assigned value differs from the one before
(:doc:`monitoring`, step 2), and an interrogation is answered from the value assigned last, without a Modbus request.

.. code-block:: text

   $ python3 modbus_gateway_1.py
   register 2301 -> 230.1 V
   register 2304 -> 230.4 V
   register 2298 -> 229.8 V
   register 2298 -> 229.8 V
   register 2310 -> 231.0 V

   $ python3 control_station.py
   connection: ConnectionState.CLOSED_AWAIT_OPEN
   connection: ConnectionState.OPEN_MUTED
   <-- CA 47 IOA 100 Cot.INTERROGATED_BY_STATION: 229.80
   connection: ConnectionState.OPEN
   <-- CA 47 IOA 100 Cot.SPONTANEOUS: 231.00
   <-- CA 47 IOA 100 Cot.SPONTANEOUS: 230.10

The gateway read 229.8 V twice; the control station got it once.

Stop the plant (Ctrl+C in terminal 1): the gateway ends with a ``ModbusError``. Step 3 deals with that.

Step 2: a table of registers and coils
--------------------------------------

**Goal:** all values of the plant, described in one place.

A real plant has dozens of values. The addresses belong into a table, not into the code:

.. literalinclude:: ../../../examples/tutorials/modbus_gateway_2.py
   :start-at: @dataclasses.dataclass
   :end-before: def read_measurement

Modbus knows only bits and 16 bit registers; what a register means is written in the manual of the plant. The table
holds this knowledge, and one function turns registers into a number:

.. literalinclude:: ../../../examples/tutorials/modbus_gateway_2.py
   :pyobject: read_measurement

* ``int16``: a register read as 65535 is -1 if the manual says "signed".
* ``float32``: two registers form one number. The order of the two words differs between manufacturers; if a value
  looks absurd, swap them (``struct.pack(">HH", registers[1], registers[0])``).
* ``factor`` turns the raw number into engineering units.
* The result is rounded, so that noise in the last digit of a float causes no message.

The gateway chooses the 104 type: here every number becomes a short floating point value (``c104.ShortInfo``) and every
coil a single point (``c104.SingleInfo``). The points are created from the table, and the loop becomes a function:

.. literalinclude:: ../../../examples/tutorials/modbus_gateway_2.py
   :pyobject: build_station

.. literalinclude:: ../../../examples/tutorials/modbus_gateway_2.py
   :pyobject: poll

.. literalinclude:: ../../../examples/tutorials/modbus_gateway_2.py
   :pyobject: main

The first poll runs before the server starts, so the first control station gets real values.

.. code-block:: text

   $ python3 control_station.py
   <-- CA 47 IOA 200 Cot.INTERROGATED_BY_STATION: True
   <-- CA 47 IOA 100 Cot.INTERROGATED_BY_STATION: 230.40
   <-- CA 47 IOA 101 Cot.INTERROGATED_BY_STATION: 5.00
   <-- CA 47 IOA 102 Cot.INTERROGATED_BY_STATION: 41.00
   <-- CA 47 IOA 103 Cot.INTERROGATED_BY_STATION: 100.00
   connection: ConnectionState.OPEN
   <-- CA 47 IOA 100 Cot.SPONTANEOUS: 229.80
   <-- CA 47 IOA 102 Cot.SPONTANEOUS: 41.50
   <-- CA 47 IOA 102 Cot.SPONTANEOUS: 40.00

``poll`` sends one Modbus request per table entry. That is easy to read; with many values, read neighbouring
registers in one request and take the entries from the result.

Step 3: the plant fails
-----------------------

**Goal:** a plant that does not answer does not end the gateway, and the control station sees that the values are
old.

Two things change. First, ``poll`` catches the ``ModbusError``. The points keep their last values, but their quality
becomes ``Invalid`` and ``NonTopical``; because the quality changed, every point is reported. The next successful
poll assigns new information with good quality.

Second, every reading gets the time at which it was taken (``recorded_at``). The points are created with
``timestamped=True`` and with invalid quality: nothing was read yet.

.. literalinclude:: ../../../examples/tutorials/modbus_gateway_3.py
   :pyobject: build_station

.. literalinclude:: ../../../examples/tutorials/modbus_gateway_3.py
   :pyobject: poll

A new information is assigned only if value or quality differ. The time of the reading alone is no reason for a
message.

Stop the plant in terminal 1, wait a few seconds and start it again:

.. code-block:: text

   $ python3 modbus_gateway_3.py
   plant does not answer: connection closed by the plant
   plant does not answer: [Errno 111] Connection refused
   plant does not answer: [Errno 111] Connection refused

   $ python3 control_station.py
   <-- CA 47 IOA 100 Cot.SPONTANEOUS: 229.80, recorded at 14:12:03
   <-- CA 47 IOA 102 Cot.SPONTANEOUS: 41.00, recorded at 14:12:04
   <-- CA 47 IOA 100 Cot.SPONTANEOUS: 229.80, quality Quality set: { NonTopical | Invalid }, is_good: False, recorded at 14:12:05
   <-- CA 47 IOA 101 Cot.SPONTANEOUS: 5.00, quality Quality set: { NonTopical | Invalid }, is_good: False, recorded at 14:12:05
   <-- CA 47 IOA 102 Cot.SPONTANEOUS: 41.00, quality Quality set: { NonTopical | Invalid }, is_good: False, recorded at 14:12:05
   <-- CA 47 IOA 103 Cot.SPONTANEOUS: 100.00, quality Quality set: { NonTopical | Invalid }, is_good: False, recorded at 14:12:05
   <-- CA 47 IOA 200 Cot.SPONTANEOUS: True, quality Quality set: { NonTopical | Invalid }, is_good: False, recorded at 14:12:05
   <-- CA 47 IOA 100 Cot.SPONTANEOUS: 230.10, recorded at 14:12:10
   <-- CA 47 IOA 101 Cot.SPONTANEOUS: 5.00, recorded at 14:12:10
   <-- CA 47 IOA 102 Cot.SPONTANEOUS: 40.00, recorded at 14:12:10
   <-- CA 47 IOA 103 Cot.SPONTANEOUS: 100.00, recorded at 14:12:10
   <-- CA 47 IOA 200 Cot.SPONTANEOUS: True, recorded at 14:12:10

The Modbus master connects again with the next request by itself, so the gateway needs no code for the reconnect.

Step 4: commands
----------------

**Goal:** the control station starts and stops the inverter and sets its power limit.

Two more tables describe the control direction:

.. literalinclude:: ../../../examples/tutorials/modbus_gateway_4.py
   :pyobject: Switch

.. literalinclude:: ../../../examples/tutorials/modbus_gateway_4.py
   :pyobject: Setpoint

.. literalinclude:: ../../../examples/tutorials/modbus_gateway_4.py
   :start-at: SWITCHES = [
   :end-before: def read_measurement

A command arrives in a callback, and the callback needs the plant and the station. The gateway therefore becomes a
class that holds both; its methods serve as callbacks.

.. literalinclude:: ../../../examples/tutorials/modbus_gateway_4.py
   :pyobject: Gateway.__init__

.. literalinclude:: ../../../examples/tutorials/modbus_gateway_4.py
   :pyobject: Gateway.on_command

.. literalinclude:: ../../../examples/tutorials/modbus_gateway_4.py
   :pyobject: Gateway.execute

``execute`` writes, reads the result back and assigns it to the monitoring point, so the control station sees the new
state at once and not with the next poll. The result of the write is the answer to the command
(:doc:`commands`, steps 1 to 3). The gateway checks the range of a set point itself; never pass a value on that the
plant should not get.

Poll and commands now use the Modbus connection from two threads: the poll runs in the main thread, the callback on a
thread of the server. ``ModbusMaster`` serializes its requests with a lock. Check this for the Modbus library you use.

.. code-block:: text

   $ python3 control_station.py single 300 off
   --> single 300 off: confirmed after 0.0 s
   $ python3 control_station.py setpoint 400 60
   --> setpoint 400 60: confirmed after 0.0 s
   $ python3 control_station.py setpoint 400 150
   --> setpoint 400 150: REFUSED after 0.0 s
   $ python3 control_station.py single 300 on
   --> single 300 on: confirmed after 0.0 s

   $ python3 modbus_gateway_4.py
   command IOA 300 = False: done
   command IOA 400 = 60.0: done
   command IOA 400 = 150.0: REFUSED
   command IOA 300 = True: done

A second control station that only listens sees the effects:

.. code-block:: text

   <-- CA 47 IOA 200 Cot.SPONTANEOUS: False, recorded at 14:12:32
   <-- CA 47 IOA 103 Cot.SPONTANEOUS: 60.00, recorded at 14:12:32
   <-- CA 47 IOA 200 Cot.SPONTANEOUS: True, recorded at 14:12:33
   <-- CA 47 IOA 101 Cot.SPONTANEOUS: 3.00, recorded at 14:12:33

The power dropped from 5 kW to 3 kW: the inverter obeys the limit of 60 %. If the plant reports while the inverter is
stopped, a line with 0.00 for IOA 101 comes first.

Now try a slow plant. Stop the simulator and start it with ``python3 modbus_plant_simulator.py slow``: every write
takes three seconds.

.. code-block:: text

   $ python3 control_station.py single 300 off
   --> single 300 off: REFUSED after 2.0 s

   $ python3 modbus_gateway_4.py
   command to IOA 300 failed: timed out
   command IOA 300 = False: REFUSED

Three things went wrong. The Modbus master gave up after its timeout of two seconds, so the command was refused. For
these two seconds the callback blocked the connection of the control station. And the plant executed the write
anyway, a second later: the listening control station reports ``IOA 200 ... False``. The gateway said "refused" about
a command that was carried out.

Step 5: a slow plant
--------------------

**Goal:** a command that takes long neither blocks the gateway nor is answered wrongly.

The callback no longer waits. It puts the command into a queue and returns ``c104.ResponseState.NONE``: the server
sends no confirmation. A worker thread takes the command from the queue, writes to the plant and answers the control
station itself.

.. literalinclude:: ../../../examples/tutorials/modbus_gateway_5.py
   :pyobject: Gateway.on_command

.. literalinclude:: ../../../examples/tutorials/modbus_gateway_5.py
   :pyobject: Gateway.answer_commands

The received ``message`` knows where it came from. ``message.confirm()`` sends the confirmation to this control
station only, ``message.terminate()`` the termination that ends a successful command. Both may be called from any
thread and return ``False`` if the control station is gone.

The poll moves into a thread of its own, and the gateway gets a clean start and stop:

.. literalinclude:: ../../../examples/tutorials/modbus_gateway_5.py
   :pyobject: Gateway.poll_forever

.. literalinclude:: ../../../examples/tutorials/modbus_gateway_5.py
   :pyobject: Gateway.start

.. literalinclude:: ../../../examples/tutorials/modbus_gateway_5.py
   :pyobject: Gateway.stop

.. literalinclude:: ../../../examples/tutorials/modbus_gateway_5.py
   :pyobject: main

Against the slow plant:

.. code-block:: text

   $ python3 control_station.py single 300 off
   --> single 300 off: confirmed after 3.0 s
   $ python3 control_station.py setpoint 400 60
   --> setpoint 400 60: confirmed after 3.0 s
   $ python3 control_station.py setpoint 400 150
   --> setpoint 400 150: REFUSED after 0.1 s

Three timeouts have to fit together:

* the plant needs up to 3 s for a write,
* the Modbus master waits 5 s (``timeout_s``): longer than the plant needs,
* the control station waits 10 s for the confirmation (``command_timeout_ms``): longer than the Modbus master.

While a write is under way the Modbus connection is busy, so the poll waits for it. A plant that allows several
connections can get one ``ModbusMaster`` for the poll and one for the commands.

From here
---------

Against a real plant, change ``PLANT`` and the tables. Typical next steps:

* **Modbus RTU** or another Modbus library: replace ``ModbusMaster``.
* **Several plants** behind one gateway: one ``Gateway``-like object per plant with a station and common address of
  its own on the same ``c104.Server``.
* **Other types**: a double point for a breaker with two position contacts (``c104.DoubleInfo``), a counter for an
  energy register (``c104.BinaryCounterInfo``), a scaled value instead of a float (``c104.ScaledInfo``).
* **Less traffic**: a threshold parameter per measured value (:doc:`monitoring`, step 4) or periodic reports
  (``report_ms``) instead of reports on change.
* **Select and execute** for switching commands (:doc:`commands`, step 4): only ``command_mode`` changes, the callback
  still sees the execute only.
* **TLS** between gateway and control station: :doc:`tls`.
* An **asyncio** program instead of threads: :doc:`asyncio`.

Next: :doc:`asyncio`.
