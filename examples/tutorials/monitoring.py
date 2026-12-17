"""Measured values and states: five ways to report, from simple to refined.

Step 1: periodic report with a fresh value
Step 2: report on change
Step 3: quality and time tag
Step 4: a threshold limits the reports of a restless value
Step 5: several values in one message
"""

import itertools
import threading
import time

import c104

PORT = 2404
# what the client received, per information object address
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


# step 1: the sensor of the power measurement
power_readings = itertools.cycle([12.5, 12.75, 13.0])


def before_auto_transmit(point: c104.Point) -> None:
    """server: called right before a periodic report, the place to fetch a fresh value"""
    point.value = next(power_readings)


def build_server() -> c104.Server:
    server = c104.Server(ip="127.0.0.1", port=PORT)
    station = server.add_station(common_address=47)

    # step 1: reported every 500 ms with cause PERIODIC
    power = station.add_point(io_address=101, info=c104.ShortInfo(0.0), report_ms=500)
    power.on_before_auto_transmit(callable=before_auto_transmit)

    # step 2: reported whenever another value or quality is assigned, with cause SPONTANEOUS
    breaker = station.add_point(io_address=200, info=c104.DoubleInfo(c104.Double.OFF))
    breaker.spontaneous_on_change = True

    # step 3: timestamped=True selects the type with time tag (M_ME_TF_1 instead of M_ME_NC_1)
    station.add_point(io_address=102, info=c104.ShortInfo(0.0), timestamped=True)

    # step 4: a measured value with a threshold parameter (P_ME_NC_1) that points to it
    voltage = station.add_point(io_address=100, info=c104.ShortInfo(230.0))
    voltage.spontaneous_on_change = True
    station.add_point(io_address=110, info=c104.ShortParameter(1.0, c104.Kpa.THRESHOLD), related_io_address=100)

    # step 5: three values that belong together
    for io_address in (120, 121, 122):
        station.add_point(io_address=io_address, info=c104.ShortInfo(0.0))
    return server


def on_receive(
    point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
) -> c104.ResponseState:
    """client: called for every information that arrives for the point"""
    text = "CL  <-- IOA {0} {1} {2}: {3}".format(point.io_address, message.type, message.cot, point.value)
    if point.quality.is_any():
        text += ", quality {0}".format(point.quality)
    if point.recorded_at is not None:
        text += ", recorded at {0}".format(point.recorded_at.value.astimezone().strftime("%H:%M:%S.%f")[:-3])
    if message.number_of_objects > 1:
        text += " (one of {0} objects in this message)".format(message.number_of_objects)
    print(text)
    with lock:
        received[point.io_address] = received.get(point.io_address, 0) + 1
    return c104.ResponseState.SUCCESS


def build_client() -> tuple:
    client = c104.Client()
    connection = client.add_connection(ip="127.0.0.1", port=PORT, init=c104.Init.NONE)
    station = connection.add_station(common_address=47)
    for io_address in (100, 101, 102, 120, 121, 122):
        station.add_point(io_address=io_address, info=c104.ShortInfo(0.0)).on_receive(callable=on_receive)
    station.add_point(io_address=200, info=c104.DoubleInfo(c104.Double.OFF)).on_receive(callable=on_receive)
    # step 4: the client loads the threshold
    station.add_point(io_address=110, info=c104.ShortParameter(1.0, c104.Kpa.THRESHOLD))
    return client, connection


def step_1_periodic(sv_station: c104.Station) -> None:
    print("--- step 1: periodic report")
    wait_for(lambda: count(101) >= 3)
    # 0 ends the periodic report
    sv_station.get_point(io_address=101).report_ms = 0
    time.sleep(0.6)


def step_2_on_change(sv_station: c104.Station) -> None:
    print("--- step 2: report on change")
    breaker = sv_station.get_point(io_address=200)
    breaker.value = c104.Double.ON  # sent at once
    breaker.value = c104.Double.ON  # the same value: nothing is sent
    breaker.value = c104.Double.OFF  # sent
    wait_for(lambda: count(200) == 2)


def step_3_quality_and_time(sv_station: c104.Station) -> None:
    print("--- step 3: quality and time tag")
    temperature = sv_station.get_point(io_address=102)
    # a whole information: value, quality and the time of the measurement
    temperature.info = c104.ShortInfo(41.5, recorded_at=c104.DateTime.now())
    temperature.transmit(cause=c104.Cot.SPONTANEOUS)
    # the sensor fails: the last value stays, the quality says that it is not to be trusted
    temperature.quality = c104.Quality.Invalid | c104.Quality.NonTopical
    temperature.transmit(cause=c104.Cot.SPONTANEOUS)
    wait_for(lambda: count(102) == 2)


def step_4_threshold(sv_station: c104.Station, cl_station: c104.Station) -> None:
    print("--- step 4: threshold 1.0 V")
    voltage = sv_station.get_point(io_address=100)
    for reading in (230.25, 230.5, 231.25, 231.5, 232.25):
        # sent only if the value moved by the threshold since the last report: 231.25 and 232.25
        voltage.value = reading
    wait_for(lambda: count(100) == 2)

    print("--- step 4: the client loads the threshold 0.25 V")
    threshold = cl_station.get_point(io_address=110)
    threshold.info = c104.ShortParameter(0.25, c104.Kpa.THRESHOLD)
    print("CL  --> threshold: {0}".format("confirmed" if threshold.transmit(cause=c104.Cot.ACTIVATION) else "REFUSED"))
    for reading in (232.5, 232.75):
        voltage.value = reading
    wait_for(lambda: count(100) == 4)


def step_5_batch(server: c104.Server, sv_station: c104.Station) -> None:
    print("--- step 5: three values in one message")
    currents = [sv_station.get_point(io_address=io_address) for io_address in (120, 121, 122)]
    for point, reading in zip(currents, (10.5, 10.25, 10.75)):
        point.value = reading
    server.transmit_batch(c104.Batch(cause=c104.Cot.SPONTANEOUS, points=currents))
    wait_for(lambda: count(122) == 1)


def main():
    server = build_server()
    client, connection = build_client()
    server.start()
    client.start()
    try:
        wait_for(lambda: connection.state == c104.ConnectionState.OPEN)
        sv_station = server.get_station(common_address=47)
        cl_station = connection.get_station(common_address=47)
        step_1_periodic(sv_station)
        step_2_on_change(sv_station)
        step_3_quality_and_time(sv_station)
        step_4_threshold(sv_station, cl_station)
        step_5_batch(server, sv_station)
    finally:
        client.stop()
        server.stop()


if __name__ == "__main__":
    main()
