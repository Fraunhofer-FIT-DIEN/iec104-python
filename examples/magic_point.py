"""Magic point: one information object address, every type.

A magic point has a fixed information object address, but its information class and type follow the information
assigned or received last. This script runs a server and a client in one process:

- the server-sided magic point mirrors: it confirms every command in the type of the request and sends the
  commanded state back in the matching monitoring type;
- the client-sided magic point sends commands of changing types and takes whatever is reported at its address;
- the server then reports three different monitoring types at the same address.

WARNING: a server-sided magic point accepts every process command at its address. It is a tool for conformance and
security tests in a test environment, not for regular operation.
"""

import time

import c104

PORT = 2404
COMMON_ADDRESS = 47
IO_ADDRESS = 99


def on_server_receive(
    point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
) -> c104.ResponseState:
    """the command is stored in point.info already; FAILURE would answer negative and send no return information"""
    print("SV  <-- {0} {1} from originator {2}".format(message.type, point.info, message.originator_address))
    return c104.ResponseState.SUCCESS


def on_client_receive(
    point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
) -> c104.ResponseState:
    print("CL  <-- {0} cause {1}: {2}".format(message.type, message.cot, point.info))
    return c104.ResponseState.SUCCESS


def main():
    server = c104.Server(ip="127.0.0.1", port=PORT)
    sv_point = server.add_station(common_address=COMMON_ADDRESS).add_magic_point(io_address=IO_ADDRESS)
    sv_point.on_receive(callable=on_server_receive)

    client = c104.Client()
    connection = client.add_connection(ip="127.0.0.1", port=PORT, init=c104.Init.NONE)
    cl_point = connection.add_station(common_address=COMMON_ADDRESS).add_magic_point(io_address=IO_ADDRESS)
    cl_point.on_receive(callable=on_client_receive)

    print("before the first information: info={0} type={1}".format(sv_point.info, sv_point.type))

    server.start()
    client.start()
    try:
        deadline = time.time() + 10
        while connection.state != c104.ConnectionState.OPEN and time.time() < deadline:
            time.sleep(0.1)
        if connection.state != c104.ConnectionState.OPEN:
            raise SystemExit("no connection to the server")

        # control direction: the type of the command is whatever the client sends
        for command in (
            c104.SingleCmd(True),
            c104.DoubleCmd(c104.Double.ON, recorded_at=c104.DateTime.now()),
            c104.ShortCmd(21.5),
        ):
            cl_point.info = command
            confirmed = cl_point.transmit(cause=c104.Cot.ACTIVATION)
            print("CL  --> {0} {1}".format(cl_point.type, "confirmed" if confirmed else "REFUSED"))
            # the return information arrives at the same address and replaces the command on the client point
            time.sleep(0.5)

        # monitor direction: the server reports changing types at one address
        for info in (
            c104.SingleInfo(True),
            c104.ShortInfo(1.5, recorded_at=c104.DateTime.now()),
            c104.BinaryCounterInfo(7),
        ):
            sv_point.info = info
            sv_point.transmit(cause=c104.Cot.SPONTANEOUS)
            print("SV  --> {0}".format(sv_point.type))
            time.sleep(0.5)
    finally:
        client.stop()
        server.stop()


if __name__ == "__main__":
    main()
