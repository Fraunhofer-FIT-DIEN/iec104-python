.. _c104.IncomingMessage:

IncomingMessage
###############

An incoming message is what a callback gets for a received ASDU: type, cause of transmission, addresses and, on a
server, the client it came from (``peer``). It cannot be created by the application.

``Point.on_receive`` gets it as third argument. Usually the point already holds what arrived; the message tells the
rest: why it was sent (``cot``), whether a command is a select (``is_select_command``) or a test (``is_test``), and
who sent it (``originator_address``, ``peer``). A command whose callback returned ``ResponseState.NONE`` is answered
later through the message, from any thread:

>>> message.confirm(negative=False)
>>> message.terminate()

Tutorials: :doc:`../tutorials/commands`, :doc:`../tutorials/modbus` (commands answered later), :doc:`../tutorials/proxy`.

.. autoclass:: c104.IncomingMessage
   :members:
   :exclude-members: __init__,__new__

.. deprecated:: 2.1.0
          `number_of_object` was renamed to `number_of_objects`. The old property name still works in c104 3 and will be removed in a later version.
