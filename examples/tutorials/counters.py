"""Interrogation groups and counters: ask for a part of the points, and read energy counters the right way.

Step 1: interrogation groups
Step 2: a counter and the counter interrogation
Step 3: the server freezes, every quarter of an hour
Step 4: the client freezes and resets
Step 5: counter groups
"""

import threading
import time

import c104

PORT = 2404
# what the client received: (information object address, cause, text of the value)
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


def build_server() -> c104.Server:
    server = c104.Server(ip="127.0.0.1", port=PORT)
    station = server.add_station(common_address=47)

    # step 1: two feeders with a voltage and a breaker each; a group per feeder, the voltages also in group 3
    feeders = {1: (100, 200), 2: (101, 201)}
    for group, (voltage_address, breaker_address) in feeders.items():
        voltage = station.add_point(io_address=voltage_address, info=c104.ShortInfo(230.0 + group))
        voltage.groups = [group, 3]
        breaker = station.add_point(io_address=breaker_address, info=c104.DoubleInfo(c104.Double.ON))
        breaker.groups = [group]

    # step 2: an energy counter per feeder, with time tag: the time of the freeze
    for group, io_address in ((1, 300), (2, 301)):
        energy = station.add_point(io_address=io_address, info=c104.BinaryCounterInfo(0), timestamped=True)
        # step 5: counters have four groups of their own
        energy.groups = [group]
    return server


def on_receive(
    point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
) -> c104.ResponseState:
    """client: called for every information that arrives for the point"""
    if isinstance(point.info, c104.BinaryCounterInfo):
        text = "counter {0}, sequence {1}".format(point.value, point.info.sequence)
        if point.info.quality.is_any():
            text += ", {0}".format(point.info.quality)
    else:
        text = str(point.value)
    print("CL  <-- IOA {0} {1}: {2}".format(point.io_address, message.cot, text))
    with lock:
        received.append((point.io_address, message.cot, text))
    return c104.ResponseState.SUCCESS


def build_client() -> tuple:
    client = c104.Client()
    connection = client.add_connection(ip="127.0.0.1", port=PORT, init=c104.Init.NONE)
    station = connection.add_station(common_address=47)
    for io_address in (100, 101):
        station.add_point(io_address=io_address, info=c104.ShortInfo(0.0)).on_receive(callable=on_receive)
    for io_address in (200, 201):
        station.add_point(io_address=io_address, info=c104.DoubleInfo(c104.Double.OFF)).on_receive(callable=on_receive)
    for io_address in (300, 301):
        station.add_point(io_address=io_address, info=c104.BinaryCounterInfo(0)).on_receive(callable=on_receive)
    return client, connection


def step_1_groups(sv_station: c104.Station, connection: c104.Connection) -> None:
    print("--- step 1: interrogation of group 1, the first feeder")
    connection.interrogation(common_address=47, qualifier=c104.Qoi.GROUP_1)
    print("--- step 1: interrogation of group 3, all voltages")
    connection.interrogation(common_address=47, qualifier=c104.Qoi.GROUP_3)
    print("--- step 1: station interrogation, without the breaker of the second feeder")
    sv_station.get_point(io_address=201).interrogation_enabled = False
    connection.interrogation(common_address=47)


def step_2_counter(sv_station: c104.Station, connection: c104.Connection) -> None:
    print("--- step 2: a counter runs and is read")
    energy = sv_station.get_point(io_address=300)
    # the meter counted 1500 pulses
    energy.value = 1500
    # a station interrogation does not contain counters; the counter interrogation does
    connection.counter_interrogation(common_address=47)


def step_3_server_freezes(sv_station: c104.Station, connection: c104.Connection) -> None:
    print("--- step 3: the server freezes")
    energy = sv_station.get_point(io_address=300)
    # the end of the quarter of an hour: keep the reading of this moment
    energy.freeze()
    # the meter keeps counting
    energy.value = 1525
    print("SV  running value {0}, frozen value {1}".format(energy.value, energy.info.frozen_value))
    # the client gets the frozen reading, not the running one
    connection.counter_interrogation(common_address=47)

    print("--- step 3: the server reports every freeze by itself")
    energy.transmit_on_freeze = True
    before = count()
    energy.freeze()
    wait_for(lambda: count() > before)


def step_4_client_freezes(server: c104.Server, sv_station: c104.Station, connection: c104.Connection) -> None:
    print("--- step 4: the client freezes")
    sv_station.get_point(io_address=300).transmit_on_freeze = False
    refused = not connection.counter_interrogation(common_address=47, freeze=c104.Frz.FREEZE_WITHOUT_RESET)
    print("CL  --> freeze: {0}".format("REFUSED" if refused else "confirmed"))

    # any connected control station could freeze and reset: the server has to allow it
    server.counter_freeze_enabled = True
    confirmed = connection.counter_interrogation(common_address=47, freeze=c104.Frz.FREEZE_WITH_RESET)
    print("CL  --> freeze with reset: {0}".format("confirmed" if confirmed else "REFUSED"))
    energy = sv_station.get_point(io_address=300)
    print("SV  running value {0}, frozen value {1}".format(energy.value, energy.info.frozen_value))
    # after the reset the meter counts the next period from zero
    energy.value = 40
    connection.counter_interrogation(common_address=47)


def step_5_counter_groups(connection: c104.Connection) -> None:
    print("--- step 5: counter interrogation of group 2, the second feeder")
    connection.counter_interrogation(common_address=47, qualifier=c104.Rqt.GROUP_2)


def main():
    server = build_server()
    client, connection = build_client()
    server.start()
    client.start()
    try:
        wait_for(lambda: connection.state == c104.ConnectionState.OPEN)
        sv_station = server.get_station(common_address=47)
        step_1_groups(sv_station, connection)
        step_2_counter(sv_station, connection)
        step_3_server_freezes(sv_station, connection)
        step_4_client_freezes(server, sv_station, connection)
        step_5_counter_groups(connection)
    finally:
        client.stop()
        server.stop()


if __name__ == "__main__":
    main()
