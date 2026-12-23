"""First steps, step 2: callbacks tell the application what happens.

New in this step: the server decides who may connect (Server.on_connect), the client reports the state of its
connection (Connection.on_state_change) and every received value (Point.on_receive).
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


def on_connect(server: c104.Server, ip: str) -> bool:
    """server: a client asks for a connection; True accepts it"""
    allowed = ip == "127.0.0.1"
    print("SV  connection request from {0}: {1}".format(ip, "accepted" if allowed else "refused"))
    return allowed


def on_state_change(connection: c104.Connection, state: c104.ConnectionState) -> None:
    """client: the connection changed its state"""
    print("CL  connection to port {0}: {1}".format(connection.port, state))


def on_voltage(
    point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
) -> c104.ResponseState:
    """client: a value arrived for this point; the point holds it already"""
    print("CL  voltage {0} V (before: {1} V), cause {2}".format(point.value, previous_info.value, message.cot))
    received.append(point.value)
    # SUCCESS keeps the value, FAILURE restores the previous one
    return c104.ResponseState.SUCCESS


def main():
    # --- the remote terminal unit ------------------------------------------------------------------------------
    server = c104.Server(ip="127.0.0.1", port=PORT)
    server.on_connect(callable=on_connect)
    sv_station = server.add_station(common_address=47)
    sv_voltage = sv_station.add_point(io_address=100, info=c104.ShortInfo(230.0))

    # --- the control station -----------------------------------------------------------------------------------
    client = c104.Client()
    connection = client.add_connection(ip="127.0.0.1", port=PORT, init=c104.Init.NONE)
    connection.on_state_change(callable=on_state_change)
    cl_station = connection.add_station(common_address=47)
    cl_voltage = cl_station.add_point(io_address=100, info=c104.ShortInfo(0.0))
    cl_voltage.on_receive(callable=on_voltage)

    server.start()
    client.start()
    try:
        wait_for(lambda: connection.state == c104.ConnectionState.OPEN)
        for value in (231.5, 229.0):
            sv_voltage.value = value
            sv_voltage.transmit(cause=c104.Cot.SPONTANEOUS)
        wait_for(lambda: len(received) == 2)
    finally:
        client.stop()
        server.stop()


if __name__ == "__main__":
    main()
