Commands
########

A command is a point too. The client creates it with a command information (``c104.SingleCmd``, ``c104.DoubleCmd``,
``c104.StepCmd``, ``c104.ShortCmd`` ...), assigns the wanted value and transmits it. The server has a point with the
same address and decides in a callback what to answer. The script ``examples/tutorials/commands.py`` runs the four
steps in a row.

A command is a dialogue:

.. code-block:: text

   client                                   server
     | -- command, cause ACTIVATION -------> |   Point.on_receive decides
     | <- confirmation, positive or negative |
     | <- result (return information) ------ |   optional, step 3
     | <- termination ---------------------- |

On the client all of this is one call, wrapped here in a small function:

.. literalinclude:: ../../../examples/tutorials/commands.py
   :pyobject: send

``transmit`` waits for the confirmation, at most ``command_timeout_ms`` of the client, and returns whether the server
confirmed positively.

Step 1: a direct command
------------------------

**Goal:** the client switches something on the server.

Server:

.. literalinclude:: ../../../examples/tutorials/commands.py
   :start-after: # step 1: a single command
   :end-before: # steps 2 and 3:
   :dedent: 4

.. literalinclude:: ../../../examples/tutorials/commands.py
   :pyobject: on_fan

Client:

.. literalinclude:: ../../../examples/tutorials/commands.py
   :pyobject: step_1_direct_command

.. code-block:: text

   --- step 1: a direct command
   SV  <-- fan on (before: off)
   CL  --> fan on: confirmed

When the callback runs, the point already holds the received command; ``previous_info`` is what it held before.
``message`` tells more about the request: ``message.originator_address`` (who sent it), ``message.cot``,
``message.is_test``.

A command point **without** ``on_receive`` callback confirms every command. Always register one for a point that
switches something.

Step 2: refuse a command
------------------------

**Goal:** the server checks a set point and refuses a value out of range.

.. literalinclude:: ../../../examples/tutorials/commands.py
   :pyobject: on_power_limit
   :end-before: # step 3

.. literalinclude:: ../../../examples/tutorials/commands.py
   :pyobject: step_2_refused_command

.. code-block:: text

   --- step 2: a refused command
   SV  <-- power limit 250.0 % refused
   CL  --> power limit 250 %: REFUSED

``c104.ResponseState.FAILURE`` sends the negative confirmation, and the point on the server gets its previous
information back: a refused value never stays in the point. A callback that raises an exception counts as ``FAILURE``
too.

``transmit`` also returns ``False`` when no answer arrives within ``command_timeout_ms`` or the connection is not open.
The client cannot tell these cases apart by the return value.

Step 3: report the result
-------------------------

**Goal:** after a command the control station sees the new state of the process without asking.

A confirmation only says that the server accepted the command. What the process did shows a monitoring point. The
command point names it with ``related_io_address``; with ``related_io_autoreturn=True`` the server sends this point
right after the confirmation.

.. literalinclude:: ../../../examples/tutorials/commands.py
   :start-after: # steps 2 and 3: a set point
   :end-before: # step 4:
   :dedent: 4

.. literalinclude:: ../../../examples/tutorials/commands.py
   :pyobject: on_power_limit
   :start-at: # step 3

.. code-block:: text

   --- step 3: the result comes back
   SV  <-- power limit 60.0 % accepted
   CL  --> power limit 60 %: confirmed
   CL  <-- IOA 103 Cot.SPONTANEOUS: 60.0

The callback updates the related point; the server sends it after the callback returned. A single, double or step
position point is sent with the cause ``RETURN_INFO_REMOTE`` (step 4), a measured value with ``SPONTANEOUS``.

Do not combine ``related_io_autoreturn`` with ``spontaneous_on_change`` on the related point: the change would be
sent twice.

Step 4: select and execute
--------------------------

**Goal:** a breaker is switched in two stages, so that no single faulty message can operate it.

With ``command_mode=c104.CommandMode.SELECT_AND_EXECUTE`` on both sides the command is sent twice: the **select**
reserves the point for this client, the **execute** switches.

.. literalinclude:: ../../../examples/tutorials/commands.py
   :start-after: # step 4: a double command
   :end-before: return server
   :dedent: 4

.. literalinclude:: ../../../examples/tutorials/commands.py
   :pyobject: on_breaker

.. literalinclude:: ../../../examples/tutorials/commands.py
   :pyobject: step_4_select_and_execute

.. code-block:: text

   --- step 4: select and execute
   SV  <-- breaker Double.ON from originator 3
   CL  <-- IOA 200 Cot.RETURN_INFO_REMOTE: Double.ON
   CL  --> breaker on: confirmed

Both sides hide the two stages:

* The client sends select and execute in one ``transmit`` call and waits for the termination of the server.
* The server keeps the selection itself and calls ``on_receive`` for the execute only. An execute without selection,
  from another client, or later than ``select_timeout_ms`` of the server is refused.

``client.originator_address`` identifies the control station in every command it sends; the server sees it as
``message.originator_address``. While a point is selected, ``point.selected_by`` shows the originator that holds it,
and ``Point.cancel_selection()`` of the client gives a selection back.

The whole script
----------------

.. literalinclude:: ../../../examples/tutorials/commands.py
   :pyobject: build_server

.. literalinclude:: ../../../examples/tutorials/commands.py
   :pyobject: build_client

.. literalinclude:: ../../../examples/tutorials/commands.py
   :pyobject: main

More about commands:

* A callback must not wait for the plant for long: it blocks the connection. :doc:`modbus` shows in step 5 how a
  command is answered later from another thread.
* Commands with time tag (``timestamped=True`` on the command point) let the server drop commands that arrive too
  late: ``Server.max_command_delay`` and ``Server.on_late_command``.
* A command sent from a callback of the same connection cannot wait for its confirmation, see
  :ref:`c104.SecurityAudits`, section "Sending from a callback".

Next: :doc:`discovery`.
