"""Commands: from a plain switch to select and execute.

Step 1: a direct command, confirmed
Step 2: a command the server refuses
Step 3: the server reports the result of a command (return information)
Step 4: select and execute
"""

import threading
import time

import c104

PORT = 2404
received = {}
lock = threading.Lock()


def wait_for(condition, timeout_s: float = 10.0) -> None:
    """wait until condition() is true: a message needs a moment to arrive"""
    deadline = time.monotonic() + timeout_s
    while not condition():
        if time.monotonic() > deadline:
            raise TimeoutError("gave up waiting")
        time.sleep(0.05)


def count(io_address: int) -> int:
    with lock:
        return received.get(io_address, 0)


def on_fan(
    point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
) -> c104.ResponseState:
    """server, step 1: the command is in point.value already, previous_info holds the command before"""
    before = "on" if previous_info.value else "off"
    print("SV  <-- fan {0} (before: {1})".format("on" if point.value else "off", before))
    # switch the fan here; SUCCESS sends the positive confirmation
    return c104.ResponseState.SUCCESS


def on_power_limit(
    point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
) -> c104.ResponseState:
    """server, steps 2 and 3: check the set point, apply it and update the value in operation"""
    if not 0.0 <= point.value <= 100.0:
        print("SV  <-- power limit {0} % refused".format(point.value))
        # FAILURE sends the negative confirmation and restores the previous command in the point
        return c104.ResponseState.FAILURE
    print("SV  <-- power limit {0} % accepted".format(point.value))
    # step 3: the related point shows the limit in operation; the server sends it after the confirmation
    in_operation = point.station.get_point(io_address=point.related_io_address)
    in_operation.value = point.value
    return c104.ResponseState.SUCCESS


def on_breaker(
    point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
) -> c104.ResponseState:
    """server, step 4: called for the execute only; the server handles the select itself"""
    print("SV  <-- breaker {0} from originator {1}".format(point.value, message.originator_address))
    point.station.get_point(io_address=point.related_io_address).value = point.value
    return c104.ResponseState.SUCCESS


def build_server() -> c104.Server:
    server = c104.Server(ip="127.0.0.1", port=PORT, select_timeout_ms=5000)
    station = server.add_station(common_address=47)

    # step 1: a single command
    station.add_point(io_address=300, info=c104.SingleCmd(False)).on_receive(callable=on_fan)

    # steps 2 and 3: a set point command and the measured value that shows the limit in operation
    station.add_point(io_address=103, info=c104.ShortInfo(100.0))
    limit = station.add_point(
        io_address=400, info=c104.ShortCmd(100.0), related_io_address=103, related_io_autoreturn=True
    )
    limit.on_receive(callable=on_power_limit)

    # step 4: a double command that must be selected before it is executed, and the state of the breaker
    station.add_point(io_address=200, info=c104.DoubleInfo(c104.Double.OFF))
    breaker = station.add_point(
        io_address=310,
        info=c104.DoubleCmd(c104.Double.OFF),
        related_io_address=200,
        related_io_autoreturn=True,
        command_mode=c104.CommandMode.SELECT_AND_EXECUTE,
    )
    breaker.on_receive(callable=on_breaker)
    return server


def on_feedback(
    point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
) -> c104.ResponseState:
    """client: a monitoring point reports"""
    print("CL  <-- IOA {0} {1}: {2}".format(point.io_address, message.cot, point.value))
    with lock:
        received[point.io_address] = received.get(point.io_address, 0) + 1
    return c104.ResponseState.SUCCESS


def build_client() -> tuple:
    # command_timeout_ms: how long transmit() waits for the answer of the server
    client = c104.Client(command_timeout_ms=5000)
    client.originator_address = 3
    connection = client.add_connection(ip="127.0.0.1", port=PORT, init=c104.Init.NONE)
    station = connection.add_station(common_address=47)
    station.add_point(io_address=300, info=c104.SingleCmd(False))
    station.add_point(io_address=400, info=c104.ShortCmd(100.0))
    station.add_point(io_address=103, info=c104.ShortInfo(100.0)).on_receive(callable=on_feedback)
    station.add_point(
        io_address=310, info=c104.DoubleCmd(c104.Double.OFF), command_mode=c104.CommandMode.SELECT_AND_EXECUTE
    )
    station.add_point(io_address=200, info=c104.DoubleInfo(c104.Double.OFF)).on_receive(callable=on_feedback)
    return client, connection


def send(command: c104.Point, name: str) -> bool:
    """client: send the command and wait for the confirmation of the server"""
    confirmed = command.transmit(cause=c104.Cot.ACTIVATION)
    print("CL  --> {0}: {1}".format(name, "confirmed" if confirmed else "REFUSED"))
    return confirmed


def step_1_direct_command(station: c104.Station) -> None:
    print("--- step 1: a direct command")
    fan = station.get_point(io_address=300)
    fan.value = True
    send(fan, "fan on")


def step_2_refused_command(station: c104.Station) -> None:
    print("--- step 2: a refused command")
    limit = station.get_point(io_address=400)
    limit.value = 250.0
    send(limit, "power limit 250 %")


def step_3_return_information(station: c104.Station) -> None:
    print("--- step 3: the result comes back")
    limit = station.get_point(io_address=400)
    limit.value = 60.0
    send(limit, "power limit 60 %")
    wait_for(lambda: count(103) == 1)


def step_4_select_and_execute(station: c104.Station) -> None:
    print("--- step 4: select and execute")
    breaker = station.get_point(io_address=310)
    breaker.value = c104.Double.ON
    # one call: select, wait for its confirmation, execute, wait for confirmation and termination
    send(breaker, "breaker on")
    wait_for(lambda: count(200) == 1)


def main():
    server = build_server()
    client, connection = build_client()
    server.start()
    client.start()
    try:
        wait_for(lambda: connection.state == c104.ConnectionState.OPEN)
        station = connection.get_station(common_address=47)
        step_1_direct_command(station)
        step_2_refused_command(station)
        step_3_return_information(station)
        step_4_select_and_execute(station)
    finally:
        client.stop()
        server.stop()


if __name__ == "__main__":
    main()
