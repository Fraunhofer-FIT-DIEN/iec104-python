"""Interrogation, read and discovery: ask for values instead of waiting for them.

Step 1: station interrogation
Step 2: read one object
Step 3: counters
Step 4: interrogation groups
Step 5: a client that knows nothing learns stations and points
Step 6: decide yourself what is learned
"""

import time

import c104

PORT = 2404
ignored_stations = set()


def wait_for(condition, timeout_s: float = 10.0) -> None:
    """wait until condition() is true: a message needs a moment to arrive"""
    deadline = time.monotonic() + timeout_s
    while not condition():
        if time.monotonic() > deadline:
            raise TimeoutError("gave up waiting")
        time.sleep(0.05)


def before_read(point: c104.Point) -> None:
    """server: called before the point is sent as answer to an interrogation or a read command"""
    point.value = point.value + 0.5


def build_server() -> c104.Server:
    server = c104.Server(ip="127.0.0.1", port=PORT)
    station = server.add_station(common_address=47)
    voltage = station.add_point(io_address=100, info=c104.ShortInfo(230.0))
    # step 1: fetch a fresh value whenever a client asks
    voltage.on_before_read(callable=before_read)
    station.add_point(io_address=101, info=c104.ShortInfo(12.5))
    breaker = station.add_point(io_address=200, info=c104.DoubleInfo(c104.Double.ON))
    # step 3: an integrated total (counter); it is no part of a station interrogation
    station.add_point(io_address=500, info=c104.BinaryCounterInfo(1234))
    # step 4: groups 1 to 16 select a part of the station
    voltage.groups = [1]
    breaker.groups = [1, 2]

    # step 5: a second station
    other = server.add_station(common_address=48)
    other.add_point(io_address=100, info=c104.ShortInfo(110.0))
    return server


def on_receive(
    point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
) -> c104.ResponseState:
    print("CL  <-- CA {0} IOA {1} {2}: {3}".format(message.common_address, point.io_address, message.cot, point.value))
    return c104.ResponseState.SUCCESS


def steps_1_to_4(port: int) -> None:
    """a client that knows the points of station 47"""
    client = c104.Client()
    # Init.NONE: nothing is asked at connect, this script sends the interrogations itself
    connection = client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.NONE)
    station = connection.add_station(common_address=47)
    voltage = station.add_point(io_address=100, info=c104.ShortInfo(0.0))
    power = station.add_point(io_address=101, info=c104.ShortInfo(0.0))
    breaker = station.add_point(io_address=200, info=c104.DoubleInfo(c104.Double.INDETERMINATE))
    energy = station.add_point(io_address=500, info=c104.BinaryCounterInfo(0))
    for point in (voltage, power, breaker, energy):
        point.on_receive(callable=on_receive)
    client.start()
    try:
        wait_for(lambda: connection.state == c104.ConnectionState.OPEN)

        print("--- step 1: station interrogation")
        # returns when the server ended its answer
        connection.interrogation(common_address=47)

        print("--- step 2: read one object")
        if voltage.read():
            print("CL  voltage read: {0} V".format(voltage.value))

        print("--- step 3: counter interrogation")
        connection.counter_interrogation(common_address=47)
        print("CL  energy: {0}".format(energy.value))

        print("--- step 4: interrogation of group 2")
        connection.interrogation(common_address=47, qualifier=c104.Qoi.GROUP_2)
    finally:
        client.stop()


def step_5(port: int) -> None:
    """a client without stations and points"""
    print("--- step 5: learn everything")
    client = c104.Client()
    connection = client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.NONE)
    client.start()
    try:
        wait_for(lambda: connection.state == c104.ConnectionState.OPEN)
        # 65535 is the global common address: every station of the server answers
        connection.interrogation(common_address=65535)
        connection.counter_interrogation(common_address=65535)
        time.sleep(1)  # the answers of all stations need a moment
        for station in connection.stations:
            for point in station.points:
                address = "CA {0} IOA {1}".format(station.common_address, point.io_address)
                print("CL  {0} {1}: {2}".format(address, point.type, point.value))
    finally:
        client.stop()


def on_new_station(client: c104.Client, connection: c104.Connection, common_address: int) -> None:
    """client: a message arrived from a station the connection does not know"""
    if common_address == 47:
        print("CL  new station {0}: added".format(common_address))
        connection.add_station(common_address=common_address)
    elif common_address not in ignored_stations:
        # called again for every message of a station that was not added
        ignored_stations.add(common_address)
        print("CL  new station {0}: ignored".format(common_address))


def on_new_point(client: c104.Client, station: c104.Station, io_address: int, point_type: c104.Type) -> None:
    """client: a message arrived for an information object the station does not know"""
    if point_type == c104.Type.M_IT_NA_1:
        print("CL  new point {0} {1}: ignored".format(io_address, point_type))
        return
    print("CL  new point {0} {1}: added".format(io_address, point_type))
    point = station.add_point(io_address=io_address, info=c104.Information.from_type(point_type))
    point.on_receive(callable=on_receive)


def step_6(port: int) -> None:
    """a client that decides what it learns"""
    print("--- step 6: learn station 47 without its counters")
    client = c104.Client()
    client.on_new_station(callable=on_new_station)
    client.on_new_point(callable=on_new_point)
    connection = client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.NONE)
    client.start()
    try:
        wait_for(lambda: connection.state == c104.ConnectionState.OPEN)
        connection.interrogation(common_address=65535)
        connection.counter_interrogation(common_address=65535)
        time.sleep(1)
        print("CL  stations: {0}".format([station.common_address for station in connection.stations]))
        print("CL  points: {0}".format([point.io_address for point in connection.stations[0].points]))
    finally:
        client.stop()


def main():
    server = build_server()
    server.start()
    try:
        steps_1_to_4(PORT)
        step_5(PORT)
        step_6(PORT)
    finally:
        server.stop()


if __name__ == "__main__":
    main()
