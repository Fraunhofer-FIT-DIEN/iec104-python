"""First steps, step 3: a complete picture after every connect.

New in this step: whenever the connection opens, the client interrogates the station and synchronizes its clock
(c104.Init.ALL), also after the connection was lost and came back. Values that changed meanwhile arrive without a
spontaneous report.
"""

import time

import c104

PORT = 2404
received = []


def wait_for(condition, timeout_s: float = 10.0) -> None:
    """wait until condition() is true: a message needs a moment to arrive"""
    deadline = time.monotonic() + timeout_s
    while not condition():
        if time.monotonic() > deadline:
            raise TimeoutError("gave up waiting")
        time.sleep(0.05)


def on_clock_sync(server: c104.Server, ip: str, date_time: c104.DateTime) -> c104.ResponseState:
    """server: the control station sends its time; a device would set its clock here"""
    print("SV  clock synchronization received")
    return c104.ResponseState.SUCCESS


def on_state_change(connection: c104.Connection, state: c104.ConnectionState) -> None:
    print("CL  connection: {0}".format(state))


def on_value(
    point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
) -> c104.ResponseState:
    print("CL  IOA {0} = {1}, cause {2}".format(point.io_address, point.value, message.cot))
    received.append(point.io_address)
    return c104.ResponseState.SUCCESS


def main():
    # --- the remote terminal unit ------------------------------------------------------------------------------
    server = c104.Server(ip="127.0.0.1", port=PORT)
    # without this callback a server refuses the clock synchronization: nothing would set the clock
    server.on_clock_sync(callable=on_clock_sync)
    sv_station = server.add_station(common_address=47)
    sv_voltage = sv_station.add_point(io_address=100, info=c104.ShortInfo(230.0))
    sv_breaker = sv_station.add_point(io_address=200, info=c104.DoubleInfo(c104.Double.OFF))

    # --- the control station -----------------------------------------------------------------------------------
    client = c104.Client()
    # Init.ALL: station interrogation and clock synchronization after every connect
    connection = client.add_connection(ip="127.0.0.1", port=PORT, init=c104.Init.ALL)
    connection.on_state_change(callable=on_state_change)
    cl_station = connection.add_station(common_address=47)
    cl_voltage = cl_station.add_point(io_address=100, info=c104.ShortInfo(0.0))
    cl_breaker = cl_station.add_point(io_address=200, info=c104.DoubleInfo(c104.Double.INDETERMINATE))
    cl_voltage.on_receive(callable=on_value)
    cl_breaker.on_receive(callable=on_value)

    server.start()
    client.start()
    try:
        # at least: a server that announces its start a moment later is interrogated once more
        wait_for(lambda: len(received) >= 2 and connection.state == c104.ConnectionState.OPEN)
        print("--- after the first connect: {0} V, breaker {1}".format(cl_voltage.value, cl_breaker.value))

        # the remote terminal unit goes down, the process goes on
        server.stop()
        wait_for(lambda: connection.state != c104.ConnectionState.OPEN)
        sv_voltage.value = 228.5
        sv_breaker.value = c104.Double.ON
        print("--- the server is down, the client still shows {0} V".format(cl_voltage.value))

        # it comes back: the client connects again by itself and interrogates
        received.clear()
        server.start()
        wait_for(lambda: len(received) >= 2 and connection.state == c104.ConnectionState.OPEN)
        print("--- after the reconnect: {0} V, breaker {1}".format(cl_voltage.value, cl_breaker.value))
    finally:
        client.stop()
        server.stop()


if __name__ == "__main__":
    main()
