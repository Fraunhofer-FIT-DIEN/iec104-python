"""Redundancy groups: two connections to one outstation, and nothing is lost when one of them fails.

Step 1: two connections, one of them carries the data
Step 2: switch over by hand
Step 3: the active connection fails
Step 4: events while no connection is there
Step 5: two control stations, each with its own group

The script uses the loopback addresses 127.0.0.1, 127.0.0.2 and 127.0.0.3 as stand-ins for separate networks.
"""

import threading
import time

import c104

PORT = 2404
PORT_TWO_MASTERS = 2405
# what the clients received: (name of the way, value)
received = []
lock = threading.Lock()


def wait_for(condition, timeout_s: float = 10.0) -> None:
    """wait until condition() is true: a message needs a moment to arrive"""
    deadline = time.monotonic() + timeout_s
    while not condition():
        if time.monotonic() > deadline:
            raise TimeoutError("gave up waiting")
        time.sleep(0.05)


def count() -> int:
    with lock:
        return len(received)


def wait_for_quiet() -> None:
    """wait until the answers of an interrogation arrived: nothing new for a moment"""
    seen = -1
    while seen != count():
        seen = count()
        time.sleep(0.4)


def wait_for_value(value: float) -> None:
    wait_for(lambda: any(v == value for _, v in received[:]))


def build_server(port: int, mode: c104.ServerMode) -> c104.Server:
    # 0.0.0.0: the server listens on all its network interfaces
    server = c104.Server(ip="0.0.0.0", port=port, mode=mode)
    station = server.add_station(common_address=47)
    station.add_point(io_address=100, info=c104.ShortInfo(230.0))
    return server


def report(server: c104.Server, value: float) -> bool:
    """server: a new measured value, reported spontaneously"""
    voltage = server.get_station(common_address=47).get_point(io_address=100)
    voltage.value = value
    return voltage.transmit(cause=c104.Cot.SPONTANEOUS)


def on_receive(
    point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
) -> c104.ResponseState:
    """client: called for every information that arrives; the point knows on which connection"""
    connection = point.station.connection
    with lock:
        # two clients print in step 5: the lock keeps their lines apart
        print("CL  <-- via {0}: {1} {2}".format(connection.ip, message.cot, point.value))
        received.append((connection.ip, point.value))
    return c104.ResponseState.SUCCESS


def add_way(client: c104.Client, ip: str, port: int, local_ip: str = None) -> c104.Connection:
    """client: one connection to the outstation, with the station and the point as the client expects them"""
    connection = client.add_connection(ip=ip, port=port, init=c104.Init.INTERROGATION, local_ip=local_ip)
    station = connection.add_station(common_address=47)
    station.add_point(io_address=100, info=c104.ShortInfo(0.0)).on_receive(callable=on_receive)
    return connection


def build_client(port: int) -> tuple:
    client = c104.Client()
    # the same outstation, reached on two ways
    main_way = add_way(client, "127.0.0.1", port)
    backup_way = add_way(client, "127.0.0.2", port)
    # one of them carries the data, the other one stands by
    client.add_redundancy_group(connections=[main_way, backup_way])
    return client, main_way, backup_way


def role(connection: c104.Connection) -> str:
    if not connection.is_connected:
        return "{0} closed".format(connection.ip)
    return "{0} {1}".format(connection.ip, "ACTIVE" if connection.is_started else "standby")


def show(*connections) -> None:
    print("CL  " + ", ".join(role(connection) for connection in connections))


def step_1_one_of_two(server: c104.Server, main_way: c104.Connection, backup_way: c104.Connection) -> None:
    print("--- step 1: two connections, one carries the data")
    wait_for(lambda: main_way.is_connected and backup_way.is_connected)
    wait_for(lambda: main_way.is_started or backup_way.is_started)
    # the connection that opened first became the active one; this script wants the main way
    if not main_way.is_started:
        main_way.activate()
    # the active connection runs its interrogation
    wait_for_quiet()
    show(main_way, backup_way)
    print("SV  open connections: {0}, active: {1}".format(server.open_connection_count, server.active_connection_count))
    report(server, 231.0)
    wait_for_value(231.0)


def step_2_switch_over(server: c104.Server, main_way: c104.Connection, backup_way: c104.Connection) -> None:
    print("--- step 2: switch over by hand")
    print("CL  --> activate 127.0.0.2: {0}".format("done" if backup_way.activate() else "FAILED"))
    show(main_way, backup_way)
    # the newly active connection runs its interrogation
    wait_for_quiet()
    report(server, 232.0)
    wait_for_value(232.0)
    print("CL  --> activate 127.0.0.1: {0}".format("done" if main_way.activate() else "FAILED"))
    wait_for_quiet()


def step_3_failure(server: c104.Server, main_way: c104.Connection, backup_way: c104.Connection) -> None:
    print("--- step 3: the active connection fails")
    show(main_way, backup_way)
    # stands for a broken cable
    main_way.disconnect()
    wait_for(lambda: backup_way.is_started)
    show(main_way, backup_way)
    wait_for_quiet()
    report(server, 233.0)
    wait_for_value(233.0)


def step_4_buffer(server: c104.Server, client: c104.Client) -> None:
    print("--- step 4: events while no connection is there")
    client.disconnect_all()
    wait_for(lambda: server.open_connection_count == 0)
    for value in (234.0, 235.0):
        print("SV  report {0}: {1}".format(value, "taken" if report(server, value) else "LOST"))
    print("SV  waiting messages: {0}".format(server.queued_message_count))
    client.reconnect_all()
    wait_for_value(235.0)
    wait_for_quiet()


def step_5_two_masters() -> None:
    print("--- step 5: two control stations")
    server = build_server(PORT_TWO_MASTERS, c104.ServerMode.MULTIPLE_REDUNDANCY_GROUPS)
    # a group per control station, told apart by the addresses of its computers
    server.add_redundancy_group(name="control-centre", allowed_clients=["127.0.0.1"])
    server.add_redundancy_group(name="backup-centre", allowed_clients=["127.0.0.3"])

    control_centre = c104.Client()
    way_1 = add_way(control_centre, "127.0.0.1", PORT_TWO_MASTERS, local_ip="127.0.0.1")
    backup_centre = c104.Client()
    way_2 = add_way(backup_centre, "127.0.0.2", PORT_TWO_MASTERS, local_ip="127.0.0.3")

    server.start()
    control_centre.start()
    backup_centre.start()
    try:
        wait_for(lambda: way_1.is_started and way_2.is_started)
        wait_for_quiet()
        active = server.active_connection_count
        print("SV  groups {0}, active connections: {1}".format(server.redundancy_groups, active))
        # both control stations get the event, each on its own connection
        report(server, 240.0)
        wait_for(lambda: [v for _, v in received[:]].count(240.0) == 2)
    finally:
        backup_centre.stop()
        control_centre.stop()
        server.stop()


def main():
    server = build_server(PORT, c104.ServerMode.SINGLE_REDUNDANCY_GROUP)
    client, main_way, backup_way = build_client(PORT)
    server.start()
    client.start()
    try:
        step_1_one_of_two(server, main_way, backup_way)
        step_2_switch_over(server, main_way, backup_way)
        step_3_failure(server, main_way, backup_way)
        step_4_buffer(server, client)
    finally:
        client.stop()
        server.stop()
    step_5_two_masters()


if __name__ == "__main__":
    main()
