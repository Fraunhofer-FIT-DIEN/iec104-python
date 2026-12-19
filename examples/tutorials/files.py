"""File transfer: an outstation that offers, takes and deletes files.

Step 1: the directory
Step 2: download a file
Step 3: upload a file, and a file that is too long
Step 4: delete a file, the server reports its new directory
Step 5: what a failed transfer looks like
"""

# keeps annotations like "list[bytes] | None" valid for Python 3.9
from __future__ import annotations

import threading
import time

import c104

PORT = 2404
# kinds of files, by their name of file
TRANSPARENT = 1
EVENTS = 3

# the files of the outstation: (information object address, name of file) -> sections
files = {
    (1000, TRANSPARENT): [b"relay=7SJ82\n", b"ratio=400/1\n"],
    (1002, EVENTS): [bytes(range(40))],
}
lock = threading.Lock()
# set when the server reported a change of its directory
directory_changed = threading.Event()


def wait_for(condition, timeout_s: float = 10.0) -> None:
    """wait until condition() is true: a message needs a moment to arrive"""
    deadline = time.monotonic() + timeout_s
    while not condition():
        if time.monotonic() > deadline:
            raise TimeoutError("gave up waiting")
        time.sleep(0.05)


def directory() -> list:
    """server: the files as entries of a directory"""
    with lock:
        return [
            c104.FileInfo(io_address=io_address, name_of_file=name_of_file, length=sum(len(s) for s in sections))
            for (io_address, name_of_file), sections in sorted(files.items())
        ]


def on_file_directory(server: c104.Server, station: c104.Station, io_address: int) -> list[c104.FileInfo]:
    """server: a client calls the directory"""
    return directory()


def on_file_request(
    server: c104.Server, station: c104.Station, io_address: int, name_of_file: int
) -> list[bytes] | None:
    """server: a client wants to download a file; None refuses"""
    with lock:
        sections = files.get((io_address, name_of_file))
    print("SV  download of file {0}/{1}: {2}".format(io_address, name_of_file, "refused" if sections is None else "ok"))
    return sections


def on_file_announced(
    server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, length: int
) -> bool:
    """server: a client wants to upload a file of this length; False refuses, before any data is sent"""
    accepted = name_of_file == TRANSPARENT
    print(
        "SV  upload of file {0}/{1} with {2} octets announced: {3}".format(
            io_address, name_of_file, length, "accepted" if accepted else "refused"
        )
    )
    return accepted


def on_file_received(
    server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, sections: list[bytes]
) -> c104.ResponseState:
    """server: an upload arrived completely and every checksum matched"""
    with lock:
        files[(io_address, name_of_file)] = sections
    print("SV  file {0}/{1} stored, {2} section(s)".format(io_address, name_of_file, len(sections)))
    return c104.ResponseState.SUCCESS


def on_file_delete(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int) -> bool:
    """server: a client wants to delete a file"""
    with lock:
        deleted = files.pop((io_address, name_of_file), None) is not None
    print("SV  delete of file {0}/{1}: {2}".format(io_address, name_of_file, "done" if deleted else "no such file"))
    if deleted:
        # tell every client that the directory changed
        station.transmit_file_directory(entries=directory())
    return deleted


def build_server() -> c104.Server:
    server = c104.Server(ip="127.0.0.1", port=PORT)
    server.add_station(common_address=47)

    # file transfer is off until the application switches it on
    server.file_transfer_enabled = True
    # step 3: no file of more than 1000 octets, in either direction
    server.max_file_size = 1000

    server.on_file_directory(callable=on_file_directory)
    server.on_file_request(callable=on_file_request)
    server.on_file_announced(callable=on_file_announced)
    server.on_file_received(callable=on_file_received)
    server.on_file_delete(callable=on_file_delete)
    return server


def on_directory_changed(
    connection: c104.Connection, station: c104.Station, entries: tuple[c104.FileInfo, ...]
) -> None:
    """client: the server reports files by itself; a long directory arrives in several calls"""
    print("CL  <-- the server reports: {0}".format(names(entries)))
    # a callback must not wait for an answer on its own connection: the main thread reads the directory
    directory_changed.set()


def build_client() -> tuple:
    client = c104.Client()
    connection = client.add_connection(ip="127.0.0.1", port=PORT, init=c104.Init.NONE)
    connection.add_station(common_address=47)
    connection.on_file_directory(callable=on_directory_changed)
    return client, connection


def names(entries) -> str:
    return ", ".join("{0}/{1} ({2} octets)".format(e.io_address, e.name_of_file, e.length) for e in entries) or "empty"


def step_1_directory(connection: c104.Connection) -> None:
    print("--- step 1: the directory")
    entries = connection.read_directory(common_address=47)
    print("CL  directory: {0}".format(names(entries)))


def step_2_download(connection: c104.Connection) -> None:
    print("--- step 2: download")
    sections = connection.read_file(common_address=47, io_address=1000, name_of_file=TRANSPARENT)
    print("CL  {0} sections: {1}".format(len(sections), sections))
    print("CL  as one text: {0!r}".format(b"".join(sections).decode()))


def step_3_upload(connection: c104.Connection) -> None:
    print("--- step 3: upload")
    settings = [b"relay=7SJ82\n", b"ratio=600/1\n", b"pickup=1.2\n"]
    stored = connection.write_file(common_address=47, io_address=1001, name_of_file=TRANSPARENT, sections=settings)
    print("CL  --> file 1001/1: {0}".format("stored" if stored else "REFUSED"))

    # a kind of file the server does not take, and a file beyond its limit
    for name_of_file, content in ((EVENTS, b"\x00" * 10), (TRANSPARENT, b"\x00" * 2000)):
        stored = connection.write_file(common_address=47, io_address=1003, name_of_file=name_of_file, sections=content)
        answer = "stored" if stored else "REFUSED"
        print("CL  --> file 1003/{0}, {1} octets: {2}".format(name_of_file, len(content), answer))


def step_4_delete(connection: c104.Connection) -> None:
    print("--- step 4: delete")
    deleted = connection.delete_file(common_address=47, io_address=1002, name_of_file=EVENTS)
    print("CL  --> delete 1002/3: {0}".format("confirmed" if deleted else "REFUSED"))
    wait_for(directory_changed.is_set)
    print("CL  directory: {0}".format(names(connection.read_directory(common_address=47))))


def step_5_failure(connection: c104.Connection) -> None:
    print("--- step 5: a file that does not exist")
    try:
        connection.read_file(common_address=47, io_address=1002, name_of_file=EVENTS)
    except c104.FileTransferError as error:
        print("CL  FileTransferError: {0}".format(error))
    # the connection is as usable as before
    print("CL  directory: {0}".format(names(connection.read_directory(common_address=47))))


def main():
    server = build_server()
    client, connection = build_client()
    server.start()
    client.start()
    try:
        wait_for(lambda: connection.state == c104.ConnectionState.OPEN)
        step_1_directory(connection)
        step_2_download(connection)
        step_3_upload(connection)
        step_4_delete(connection)
        step_5_failure(connection)
    finally:
        client.stop()
        server.stop()


if __name__ == "__main__":
    main()
