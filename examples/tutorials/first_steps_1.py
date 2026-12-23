"""First steps, step 1: the smallest pair of server and client.

A remote terminal unit (server) offers one measured value, a control station (client) receives it. Both run in this
one script; in a real system they are two programs on two machines.
"""

import time

import c104

PORT = 2404


def wait_for(condition, timeout_s: float = 10.0) -> None:
    """wait until condition() is true: a message needs a moment to arrive"""
    deadline = time.monotonic() + timeout_s
    while not condition():
        if time.monotonic() > deadline:
            raise TimeoutError("gave up waiting")
        time.sleep(0.05)


def main():
    # --- the remote terminal unit ------------------------------------------------------------------------------
    server = c104.Server(ip="127.0.0.1", port=PORT)
    sv_station = server.add_station(common_address=47)
    sv_voltage = sv_station.add_point(io_address=100, info=c104.ShortInfo(230.0))

    # --- the control station -----------------------------------------------------------------------------------
    client = c104.Client()
    connection = client.add_connection(ip="127.0.0.1", port=PORT, init=c104.Init.NONE)
    cl_station = connection.add_station(common_address=47)
    cl_voltage = cl_station.add_point(io_address=100, info=c104.ShortInfo(0.0))

    server.start()
    client.start()
    try:
        wait_for(lambda: connection.state == c104.ConnectionState.OPEN)
        print("connected, the client knows the voltage as {0} V".format(cl_voltage.value))

        # the remote terminal unit measures a new value and reports it
        sv_voltage.value = 231.5
        sv_voltage.transmit(cause=c104.Cot.SPONTANEOUS)

        wait_for(lambda: cl_voltage.value == 231.5)
        print("after the report the client knows it as {0} V".format(cl_voltage.value))
    finally:
        client.stop()
        server.stop()


if __name__ == "__main__":
    main()
