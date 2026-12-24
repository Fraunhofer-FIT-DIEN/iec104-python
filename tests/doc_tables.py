"""Overview tables of the documentation that are read from the module.

Two pages are generated, so they cannot fall behind the bindings:

* ``docs/source/python/types.rst``: which type identification belongs to which information class
* ``docs/source/python/callbacks.rst``: every callback with its signature, its answer and what happens without it

The type identifications, the information classes and the signatures come from the module; the explanations are in
this file. Regenerate the pages after every change of a type or callback::

    python tests/doc_tables.py --write

``tests/test_doc_tables.py`` checks that the pages are current and that no type and no callback is missing.
"""

from __future__ import annotations

import inspect
import pathlib
import re
import sys

import c104

DOCS = pathlib.Path(__file__).resolve().parent.parent / "docs" / "source" / "python"

# type identifications without information class: how c104 handles them
NOT_IN_104 = "time tag of three octets (CP24Time2a): not part of IEC 60870-5-104, not supported"
FILE_TRANSFER = "file transfer, handled by the module: :ref:`c104.FileTransfer`"
TYPES_WITHOUT_CLASS = {
    "M_SP_TA_1": NOT_IN_104,
    "M_DP_TA_1": NOT_IN_104,
    "M_ST_TA_1": NOT_IN_104,
    "M_BO_TA_1": NOT_IN_104,
    "M_ME_TA_1": NOT_IN_104,
    "M_ME_TB_1": NOT_IN_104,
    "M_ME_TC_1": NOT_IN_104,
    "M_IT_TA_1": NOT_IN_104,
    "M_EP_TA_1": NOT_IN_104,
    "M_EP_TB_1": NOT_IN_104,
    "M_EP_TC_1": NOT_IN_104,
    "M_EI_NA_1": "end of initialization: ``Station.signal_initialized`` (server), ``Client.on_station_initialized``",
    "C_IC_NA_1": "interrogation: ``Connection.interrogation``; the server answers with its points "
    "(:ref:`c104.Groups`)",
    "C_CI_NA_1": "counter interrogation: ``Connection.counter_interrogation`` (:ref:`c104.IntegratedTotals`)",
    "C_RD_NA_1": "read command: ``Point.read`` of a client point; the server answers with the point",
    "C_CS_NA_1": "clock synchronization: ``Connection.clock_sync``, ``Server.on_clock_sync``",
    "C_TS_NA_1": "test command without time tag: excluded by IEC 60870-5-104, not sent",
    "C_RP_NA_1": "reset process: ``Connection.reset_process``, ``Server.on_reset_process``",
    "C_CD_NA_1": "delay acquisition: not part of IEC 60870-5-104, not supported",
    "C_TS_TA_1": "test command: ``Connection.test``; the server mirrors it",
    "P_AC_NA_1": "parameter activation: ``Point.set_periodic_transmission``, ``Server.on_parameter_activation``",
    "F_FR_NA_1": FILE_TRANSFER,
    "F_SR_NA_1": FILE_TRANSFER,
    "F_SC_NA_1": FILE_TRANSFER,
    "F_LS_NA_1": FILE_TRANSFER,
    "F_AF_NA_1": FILE_TRANSFER,
    "F_SG_NA_1": FILE_TRANSFER,
    "F_DR_TA_1": FILE_TRANSFER,
    "F_SC_NB_1": FILE_TRANSFER,
}

GROUPS = (
    ("M", "Monitor direction", "States, measured values and counters, sent by the server."),
    ("C", "Control direction", "Commands and set points, sent by the client."),
    ("P", "Parameters", "Parameters of measured values, loaded by the client and reported by the server."),
)

# (class, callback): (called when, what the answer does, what happens without the callback)
NOTIFICATION = "nothing, the callback only reports"
CALLBACKS = {
    ("Server", "on_connect"): (
        "a client asks for a connection, before it is accepted",
        "True accepts, False refuses the client",
        "every client is accepted, up to ``max_connections``",
    ),
    ("Server", "on_clock_sync"): (
        "a clock synchronization command arrives (C_CS_NA_1)",
        "``SUCCESS`` confirms, ``FAILURE`` refuses, ``NONE`` sends no confirmation",
        "the command is **refused**: nothing would take the time",
    ),
    ("Server", "on_reset_process"): (
        "a reset process command arrives (C_RP_NA_1)",
        "``SUCCESS`` confirms, ``FAILURE`` refuses, ``NONE`` sends no confirmation",
        "the command is **refused**: nothing would reset the process",
    ),
    ("Server", "on_parameter_activation"): (
        "a client switches the periodic transmission of a point on or off (P_AC_NA_1)",
        "``SUCCESS`` switches and confirms, ``FAILURE`` refuses, ``NONE`` sends no confirmation",
        "the activation is **refused**",
    ),
    ("Server", "on_late_command"): (
        "a command with time tag was dropped because of ``Server.max_command_delay``",
        NOTIFICATION,
        "the command is dropped without any trace",
    ),
    ("Server", "on_unexpected_message"): (
        "a message arrives that does not fit: a type that is not a command, another type than that of the point, a "
        "wrong cause, an unknown station or address. A type c104 does not support is only answered",
        NOTIFICATION,
        "the message is answered as the protocol demands, nothing is reported",
    ),
    ("Server", "on_receive_raw"): (
        "any frame arrives, also those without ASDU (S and U format)",
        NOTIFICATION,
        "nothing",
    ),
    ("Server", "on_send_raw"): (
        "any frame is sent",
        NOTIFICATION,
        "nothing",
    ),
    ("Server", "on_receive_asdu"): (
        "an ASDU arrives, before the server handles it",
        "True claims the ASDU: the server does nothing with it and sends no answer; False leaves it to the server",
        "the server handles every ASDU",
    ),
    ("Server", "on_file_directory"): (
        "a client calls the file directory",
        "the list of files",
        "the call is answered negatively",
    ),
    ("Server", "on_file_request"): (
        "a client selects a file for download",
        "the file as a list of sections, or None to refuse",
        "the selection is **refused**",
    ),
    ("Server", "on_file_announced"): (
        "a client announces a file for upload",
        "True to receive the file, False to refuse",
        "every upload is **refused**",
    ),
    ("Server", "on_file_received"): (
        "an uploaded file arrived completely and every checksum matched",
        "``SUCCESS`` acknowledges the file, anything else acknowledges negatively",
        "the file is acknowledged negatively",
    ),
    ("Server", "on_file_delete"): (
        "a client asks to delete a file",
        "True if the file was deleted",
        "the deletion is **refused**",
    ),
    ("Server", "on_file_query"): (
        "a client requests a part of an archive file by time (QueryLog, F_SC_NB_1)",
        "True to accept the range, False to refuse",
        "the request is answered with cause ``UNKNOWN_TYPE_ID``",
    ),
    ("Point", "on_receive"): (
        "server: a command for this point arrives; client: an information for this point arrives",
        "server: ``SUCCESS`` confirms, ``FAILURE`` refuses, ``NONE`` sends no confirmation (answer later with "
        "``IncomingMessage.confirm``). Both sides: after ``FAILURE`` the point gets its previous information back",
        "server: every command is **confirmed**; client: the information is taken",
    ),
    ("Point", "on_before_read"): (
        "server: right before the point is sent as answer to an interrogation, a counter interrogation or a read "
        "command, or in a batch",
        "nothing; the place to fetch a fresh value",
        "the point is sent as it is",
    ),
    ("Point", "on_before_auto_transmit"): (
        "server: right before a periodic report (``report_ms``) or a background scan of the point",
        "nothing; the place to fetch a fresh value",
        "the point is sent as it is",
    ),
    ("Point", "on_timer"): (
        "every ``interval_ms``, while a connection is active",
        "nothing",
        "nothing",
    ),
    ("Client", "on_new_station"): (
        "a message arrives from a station the connection does not know",
        "nothing; add the station with ``Connection.add_station`` to take its data",
        "the station is **added**",
    ),
    ("Client", "on_new_point"): (
        "an information arrives for a point the station does not know",
        "nothing; add the point with ``Station.add_point`` to take its data",
        "the point is **added** with the type that arrived",
    ),
    ("Client", "on_station_initialized"): (
        "a station reports the end of its initialization (M_EI_NA_1), for example after a restart",
        NOTIFICATION,
        "nothing is reported; the connection repeats its interrogation and clock synchronization either way "
        "(``Connection.reinit_on_end_of_initialization``)",
    ),
    ("Connection", "on_state_change"): (
        "the state of the connection changes: opened, closed, waiting for the reconnect, muted",
        NOTIFICATION,
        "nothing",
    ),
    ("Connection", "on_unexpected_message"): (
        "a message arrives that does not fit: another type than that of the point, a wrong cause, an unknown station "
        "or address. A type c104 does not support is dropped without a report",
        NOTIFICATION,
        "the message is ignored, nothing is reported",
    ),
    ("Connection", "on_receive_raw"): (
        "any frame arrives, also those without ASDU (S and U format)",
        NOTIFICATION,
        "nothing",
    ),
    ("Connection", "on_send_raw"): (
        "any frame is sent",
        NOTIFICATION,
        "nothing",
    ),
    ("Connection", "on_receive_asdu"): (
        "an ASDU arrives, before the connection handles it",
        "True claims the ASDU: no point is updated and no other callback is called; False leaves it to the "
        "connection",
        "the connection handles every ASDU",
    ),
    ("Connection", "on_file_directory"): (
        "the server sends a file directory by itself",
        NOTIFICATION,
        "the directory is ignored",
    ),
    ("TransportSecurity", "on_event"): (
        "the TLS layer reports an event: failed handshake, insecure version, session established or resumed",
        NOTIFICATION,
        "nothing; the decision of the TLS layer is the same",
    ),
}

CALLBACK_OWNERS = (
    ("Server", "set on a ``c104.Server``"),
    ("Point", "set on a ``c104.Point``, of a server or of a client"),
    ("Client", "set on a ``c104.Client``, for all its connections"),
    ("Connection", "set on a ``c104.Connection``"),
    ("TransportSecurity", "set on a ``c104.TransportSecurity``, see :doc:`../tutorials/tls`"),
)


def types() -> list:
    """every type identification of the module, sorted by number"""
    found = [
        value for name, value in vars(c104.Type).items() if isinstance(value, c104.Type) and re.match("[A-Z]_", name)
    ]
    return sorted(found, key=int)


def information_class(type_id):
    """the information class of a type identification, or None"""
    try:
        return type(c104.Information.from_type(type_id))
    except ValueError:
        return None


def forms(cls) -> tuple:
    """the type identification of an information class without and with time tag, None for a missing form"""
    sample = next(c104.Information.from_type(t) for t in types() if information_class(t) is cls)
    result = []
    for timestamp in (False, True):
        try:
            result.append(sample.as_type(timestamp))
        except ValueError:
            result.append(None)
    return tuple(result)


def information_classes() -> list:
    """every information class that has a type identification, sorted by the number of its first form"""
    classes = {information_class(t) for t in types()} - {None}
    return sorted(classes, key=lambda cls: min(int(t) for t in forms(cls) if t is not None))


def _value(cls) -> str:
    sample = next(c104.Information.from_type(t) for t in types() if information_class(t) is cls)
    kind = type(sample.value)
    return "``{0}``".format(kind.__name__ if kind.__module__ == "builtins" else "c104." + kind.__name__)


def _type(type_id) -> str:
    return "—" if type_id is None else "``{0}`` ({1})".format(type_id.name, int(type_id))


def _table(rows: list, header: list, widths: str) -> list:
    lines = [".. list-table::", "   :header-rows: 1", "   :widths: " + widths, ""]
    for row in [header] + rows:
        lines.append("   * - " + row[0])
        lines.extend("     - " + cell for cell in row[1:])
    lines.append("")
    return lines


def render_types() -> str:
    lines = [
        ".. _c104.Types:",
        "",
        "Types and information classes",
        "#############################",
        "",
        "The protocol names every kind of information by a type identification, for example ``M_ME_NC_1`` or its "
        "number 13. In c104 a point is created with an **information class**; the type identification follows from "
        "the class and from ``Point.timestamped``. This page translates in both directions. It is generated from "
        "the module by ``tests/doc_tables.py``.",
        "",
        ">>> point = station.add_point(io_address=11, info=c104.ShortInfo(0.0))  # M_ME_NC_1",
        ">>> point = station.add_point(io_address=12, info=c104.ShortInfo(0.0), timestamped=True)  # M_ME_TF_1",
        "",
        "From a point list that names types, ``c104.Information.from_type`` is the shortest way: it creates the "
        "information class of the type with its default value, and a type with time tag makes the point "
        "``timestamped``.",
        "",
        ">>> info = c104.Information.from_type(c104.Type.M_ME_TF_1)  # a c104.ShortInfo",
        ">>> point = station.add_point(io_address=13, info=info)  # M_ME_TF_1",
        "",
    ]
    for prefix, title, text in GROUPS:
        lines += [title, "-" * len(title), "", text, ""]
        rows = []
        for cls in information_classes():
            without, with_time = forms(cls)
            if (without or with_time).name[0] != prefix:
                continue
            rows.append([":ref:`c104.{0}`".format(cls.__name__), _value(cls), _type(without), _type(with_time)])
        lines += _table(rows, ["Information class", "Value", "Without time tag", "With time tag"], "30 24 23 23")

    lines += [
        "By number",
        "---------",
        "",
        "Every type identification of IEC 60870-5-101 and IEC 60870-5-104 the module knows, and what stands for it "
        "in c104.",
        "",
    ]
    rows = []
    for type_id in types():
        cls = information_class(type_id)
        if cls is None:
            text = TYPES_WITHOUT_CLASS[type_id.name]
        else:
            text = ":ref:`c104.{0}`{1}".format(
                cls.__name__, ", ``timestamped=True``" if forms(cls)[0] not in (type_id, None) else ""
            )
        rows.append([str(int(type_id)), "``{0}``".format(type_id.name), text])
    lines += _table(rows, ["Number", "Type", "In c104"], "10 20 70")
    lines += [
        "Types of the private range (136 to 255) have no class. ``Server.on_receive_asdu`` and "
        "``Connection.on_receive_asdu`` see them, ``send_asdu`` sends them: :ref:`c104.SecurityAudits`.",
    ]
    return "\n".join(lines).rstrip("\n") + "\n"


def callbacks() -> list:
    """(class name, callback name) of every callback setter of the module"""
    found = []
    for name, cls in inspect.getmembers(c104, inspect.isclass):
        found += [(name, member) for member in vars(cls) if member.startswith("on_")]
    return sorted(found)


def _split(arguments: str) -> list:
    """split a list of types at the commas outside of brackets"""
    parts, depth, current = [], 0, ""
    for char in arguments:
        depth += char == "["
        depth -= char == "]"
        if char == "," and depth == 0:
            parts.append(current.strip())
            current = ""
        else:
            current += char
    return parts + [current.strip()]


def signature(owner: str, name: str) -> str:
    """the function a callback setter expects, as it has to be written"""
    doc = getattr(getattr(c104, owner), name).__doc__
    match = re.search(r"Callable\[\[(.*)\], (.*?)\](?:, [a-z_]+: int)?\) -> None", doc.split("\n")[0])
    if match is None:
        raise ValueError("no callable in the docstring of {0}.{1}".format(owner, name))
    arguments, result = _split(match.group(1)), match.group(2)
    parameters = doc[doc.index("Callable Parameters") : doc.index("Callable Returns")]
    names = re.findall(r"^\s*(\w+): ", parameters, flags=re.M)[: len(arguments)]
    if len(names) != len(arguments):
        raise ValueError("parameter names of {0}.{1} do not match its callable".format(owner, name))
    pairs = ", ".join("{0}: {1}".format(n, t) for n, t in zip(names, arguments))
    return "def {0}({1}) -> {2}:".format(name, pairs, result)


def render_callbacks() -> str:
    lines = [
        ".. _c104.Callbacks:",
        "",
        "Callbacks",
        "#########",
        "",
        "c104 calls the application through callbacks. This page lists all of them: when each one is called, what "
        "its answer does, and what happens if none is set. It is generated from the module by "
        "``tests/doc_tables.py``.",
        "",
        "Rules for every callback",
        "------------------------",
        "",
        "* A callback is set with the method of its name: ``server.on_clock_sync(callable=my_function)``. Setting "
        "it again replaces it.",
        "* The function must have exactly the **parameter names and annotations** shown below; only the name of "
        "the function is free, and further parameters are allowed if they have a default value. Anything else is "
        "refused with ``ValueError``, and the message names the expected "
        "signature. Copy the line from the block below the table. With Python 3.9, annotations like "
        "``c104.Station | None`` need ``from __future__ import annotations`` at the top of the file.",
        "* A callback that raises an exception or returns something else than announced counts as a refusal, "
        "where it has a choice. The exception does not stop the program: it goes to ``sys.unraisablehook``, which "
        "prints it to stderr. The callback stays set.",
        "* Callbacks run on threads of the module, not on the thread of the application, except "
        "``Point.on_before_read``: ``Server.transmit_batch`` calls it on the thread of its caller. Guard data that both "
        "use, for example with a ``threading.Lock``, or hand the work to a queue (:doc:`../tutorials/asyncio`).",
        "* A callback should return quickly: while it runs, the connection it belongs to handles nothing else. "
        "Work that takes time belongs on another thread; a command is then answered later with "
        "``IncomingMessage.confirm`` (:doc:`../tutorials/modbus`).",
        "* A callback never waits: ``Server.stop()``, ``Client.stop()`` and every call that waits for a response "
        "of the remote side (``Point.read``, ``Point.transmit`` of a command, the file transfers, the commands of "
        "``Connection`` with ``wait_for_response=True``) raise ``RuntimeError`` in every callback. Send with "
        "``wait_for_response=False`` or from another thread. ``Connection.connect()`` and "
        "``Connection.disconnect()`` return at once in a callback. More: :ref:`c104.SecurityAudits`, section "
        '"Sending from a callback".',
        "",
    ]
    known = callbacks()
    for owner, text in CALLBACK_OWNERS:
        title = "Callbacks of {0}".format(owner)
        lines += [title, "-" * len(title), "", "These callbacks are " + text + ".", ""]
        names = [name for cls, name in CALLBACKS if cls == owner and (cls, name) in known]
        rows = [["``{0}``".format(name)] + list(CALLBACKS[(owner, name)]) for name in names]
        lines += _table(rows, ["Callback", "Called when", "Its answer", "Without the callback"], "17 28 30 25")
        lines += [".. code-block:: python", ""]
        for name in names:
            lines += ["   " + signature(owner, name) + " ...", ""]
        if owner == "Point":
            lines += [
                "``on_timer`` takes the interval as well: ``point.on_timer(callable=my_function, interval_ms=1000)``.",
                "",
            ]
    return "\n".join(lines).rstrip("\n") + "\n"


PAGES = {"types.rst": render_types, "callbacks.rst": render_callbacks}


def main(argv: list) -> int:
    if argv[1:] == ["--write"]:
        for name, render in PAGES.items():
            (DOCS / name).write_text(render(), encoding="utf-8", newline="\n")
            print("written {0}".format(DOCS / name))
        return 0
    for render in PAGES.values():
        sys.stdout.write(render())
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
