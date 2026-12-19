"""Time tags: from a Python datetime to every time option of the protocol.

Step 1: datetime.datetime and c104.DateTime
Step 2: with or without time tag
Step 3: where the time of a time tag comes from, and its flags
Step 4: the time zone and the summer time of a station
Step 5: clock synchronization and its supervision
Step 6: commands with time tag, late commands, test command
"""

import datetime
import threading
import time

import c104

PORT = 2404
UTC = datetime.timezone.utc
# the moment of a measurement, used in all steps: 1 July 2026, 12:00:00.250 UTC
MEASURED_AT = datetime.datetime(2026, 7, 1, 12, 0, 0, 250000, tzinfo=UTC)
ONE_SECOND = datetime.timedelta(seconds=1)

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


def wait_for_next(io_address: int, action) -> None:
    """run action() and wait until the client received one more message for the point"""
    before = count(io_address)
    action()
    wait_for(lambda: count(io_address) > before)


def answer(confirmed: bool, no: str = "REFUSED") -> str:
    return "confirmed" if confirmed else no


def step_1_datetime() -> None:
    print("--- step 1: datetime.datetime and c104.DateTime")
    # a datetime with a time zone is taken as it is
    tag = c104.DateTime(MEASURED_AT)
    print("UTC        {0}".format(tag))

    # the same moment on a wall clock one hour ahead of UTC: another text, the same moment
    one_hour_ahead = datetime.timezone(datetime.timedelta(hours=1))
    local_tag = c104.DateTime(MEASURED_AT.astimezone(one_hour_ahead))
    print("UTC+1      {0}, offset {1}, equal: {2}".format(local_tag, local_tag.timezone_offset, local_tag == tag))

    # a datetime without time zone is the local time of this computer
    naive = datetime.datetime(2026, 7, 1, 12, 0, 0)
    naive_tag = c104.DateTime(naive)
    print("naive      same moment as naive.astimezone(): {0}".format(naive_tag.value == naive.astimezone()))

    # the flags of the protocol: IV (invalid), SB (substituted), SU (summer time)
    flagged = c104.DateTime(MEASURED_AT, invalid=True, substituted=True)
    print("flags      {0}, equal: {1}".format(flagged, flagged == tag))
    flagged.invalid = False
    flagged.substituted = False
    print("flags off  {0}, equal: {1}".format(flagged, flagged == tag))

    # back to Python: value is a datetime.datetime with time zone
    value = tag.value
    print("value      {0!r}".format(value))
    print("later      {0}".format(value + datetime.timedelta(minutes=5) > MEASURED_AT))

    # the protocol stores years as 0 to 99
    try:
        c104.DateTime(datetime.datetime(1999, 12, 31, 12, 0, tzinfo=UTC))
    except ValueError:
        print("1999       ValueError: the years 2000 to 2099 can be sent")


def before_clock_sync(server: c104.Server, ip: str, date_time: c104.DateTime) -> c104.ResponseState:
    """server: called for a clock synchronization command, date_time is the time of the control station"""
    difference = abs(date_time.value - datetime.datetime.now(UTC))
    print(
        "SV  clock synchronization from {0}: wall clock {1:%H:%M}, UTC offset {2}, my clock differs by {3}".format(
            ip,
            date_time.value,
            date_time.value.utcoffset(),
            "less than a second" if difference < ONE_SECOND else difference,
        )
    )
    # this is the place to set the clock of the device; SUCCESS confirms the command
    return c104.ResponseState.SUCCESS


def on_command(
    point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
) -> c104.ResponseState:
    """server: called for a command that passed the checks"""
    print(
        "SV  <-- IOA {0} {1}: {2}, {3}".format(
            point.io_address,
            message.type,
            point.value,
            "with time tag" if point.recorded_at is not None else "no time tag",
        )
    )
    return c104.ResponseState.SUCCESS


def on_late_command(server: c104.Server, message: c104.IncomingMessage, delay: datetime.timedelta) -> None:
    """server: called for a command that was dropped because of its time tag"""
    print("SV  dropped {0}, its time tag is {1:.0f} s old".format(message.type, delay.total_seconds()))


def build_server() -> c104.Server:
    server = c104.Server(ip="127.0.0.1", port=PORT)
    station = server.add_station(common_address=47)

    # step 2: the same measured value, once with and once without time tag
    station.add_point(io_address=10, info=c104.ShortInfo(0.0), timestamped=True)
    station.add_point(io_address=11, info=c104.ShortInfo(0.0))

    # step 5: the time of the control station arrives here
    server.on_clock_sync(callable=before_clock_sync)

    # step 6: a command
    switch = station.add_point(io_address=20, info=c104.SingleCmd(False))
    switch.on_receive(callable=on_command)
    server.on_late_command(callable=on_late_command)
    return server


def on_receive(
    point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
) -> c104.ResponseState:
    """client: called for every information that arrives for the point"""
    print(
        "CL  <-- IOA {0} {1} {2}: {3}".format(
            point.io_address,
            message.type,
            message.cot,
            "no time tag" if point.recorded_at is None else point.recorded_at,
        )
    )
    with lock:
        received[point.io_address] = received.get(point.io_address, 0) + 1
    return c104.ResponseState.SUCCESS


def build_client() -> tuple:
    # step 6: a command without answer is given up after one second (default: ten)
    client = c104.Client(command_timeout_ms=1000)
    connection = client.add_connection(ip="127.0.0.1", port=PORT, init=c104.Init.NONE)
    station = connection.add_station(common_address=47)
    for io_address in (10, 11):
        station.add_point(io_address=io_address, info=c104.ShortInfo(0.0)).on_receive(callable=on_receive)
    station.add_point(io_address=20, info=c104.SingleCmd(False))
    return client, connection


def step_2_with_or_without(sv_station: c104.Station, connection: c104.Connection) -> None:
    print("--- step 2: with or without time tag")
    with_tag = sv_station.get_point(io_address=10)
    without_tag = sv_station.get_point(io_address=11)
    print("SV  IOA 10 is {0}, IOA 11 is {1}".format(with_tag.type, without_tag.type))

    # the point decides
    wait_for_next(10, lambda: with_tag.transmit(cause=c104.Cot.SPONTANEOUS))
    wait_for_next(11, lambda: without_tag.transmit(cause=c104.Cot.SPONTANEOUS))

    # one transmission in the other form
    wait_for_next(10, lambda: with_tag.transmit(cause=c104.Cot.SPONTANEOUS, timestamp=False))
    wait_for_next(11, lambda: without_tag.transmit(cause=c104.Cot.SPONTANEOUS, timestamp=True))

    # an interrogation is answered without time tag, whatever the point says
    before = count(10)
    connection.interrogation(common_address=47)
    wait_for(lambda: count(10) > before)
    try:
        with_tag.transmit(cause=c104.Cot.PERIODIC, timestamp=True)
    except ValueError as error:
        print("SV  ValueError: {0}".format(error))


def step_3_source_and_flags(sv_station: c104.Station, cl_station: c104.Station) -> None:
    print("--- step 3: where the time comes from")
    temperature = sv_station.get_point(io_address=10)

    # the time of the measurement, given by the application: a c104.DateTime or a datetime.datetime
    temperature.info = c104.ShortInfo(41.5, recorded_at=MEASURED_AT)
    wait_for_next(10, lambda: temperature.transmit(cause=c104.Cot.SPONTANEOUS))

    # the clock of the sensor was not set: the time is sent, marked as not to be trusted
    temperature.info = c104.ShortInfo(41.5, recorded_at=c104.DateTime(MEASURED_AT, invalid=True))
    wait_for_next(10, lambda: temperature.transmit(cause=c104.Cot.SPONTANEOUS))

    # only a value is assigned: the time of the assignment is taken
    temperature.value = 42.0
    age = datetime.datetime.now(UTC) - temperature.recorded_at.value
    print("SV  IOA 10 recorded {0} a second ago".format("less than" if age < ONE_SECOND else "over"))
    wait_for_next(10, lambda: temperature.transmit(cause=c104.Cot.SPONTANEOUS))

    # a point without time of its own, sent with time tag: the time of the last processing is taken ...
    pressure = sv_station.get_point(io_address=11)
    print("SV  IOA 11 recorded_at is {0}".format(pressure.recorded_at))
    wait_for_next(11, lambda: pressure.transmit(cause=c104.Cot.SPONTANEOUS, timestamp=True))
    # ... and can be marked as substituted
    sv_station.auto_time_substituted = True
    wait_for_next(11, lambda: pressure.transmit(cause=c104.Cot.SPONTANEOUS, timestamp=True))
    sv_station.auto_time_substituted = False

    # the client side: the time of the server and the time of arrival
    cl_pressure = cl_station.get_point(io_address=11)
    arrived = datetime.datetime.now(UTC) - cl_pressure.processed_at.value
    print(
        "CL  IOA 11 recorded_at is read-only: {0}, arrived {1} a second ago".format(
            cl_pressure.recorded_at.readonly, "less than" if arrived < ONE_SECOND else "over"
        )
    )
    try:
        cl_pressure.recorded_at.invalid = True
    except ValueError as error:
        print("CL  ValueError: {0}".format(error))


def step_4_time_zone(sv_station: c104.Station, cl_station: c104.Station) -> None:
    print("--- step 4: time zone and summer time of a station")
    temperature = sv_station.get_point(io_address=10)
    temperature.info = c104.ShortInfo(41.5, recorded_at=MEASURED_AT)

    # the outstation runs on Central European Summer Time: one hour ahead of UTC, plus summer time
    sv_station.timezone_offset = datetime.timedelta(hours=1)
    sv_station.daylight_saving_time = True
    # the control station does not know yet and reads the wall clock as UTC: two hours off
    wait_for_next(10, lambda: temperature.transmit(cause=c104.Cot.SPONTANEOUS))

    # the control station knows the clock of the outstation: the moment is right again
    cl_station.timezone_offset = datetime.timedelta(hours=1)
    cl_station.daylight_saving_time = True
    wait_for_next(10, lambda: temperature.transmit(cause=c104.Cot.SPONTANEOUS))
    tag = cl_station.get_point(io_address=10).recorded_at
    in_utc = tag.value.astimezone(UTC)
    print("CL  the same moment as measured: {0}, in UTC: {1}".format(tag.value == MEASURED_AT, in_utc))


def step_5_clock_sync(sv_station: c104.Station, connection: c104.Connection) -> None:
    print("--- step 5: clock synchronization")
    temperature = sv_station.get_point(io_address=10)

    # the outstation expects a clock synchronization at least once per hour
    sv_station.clock_sync_timeout = datetime.timedelta(hours=1)
    print("SV  clock synchronized: {0}".format(sv_station.clock_synchronized))
    # none arrived since the server started: every time tag of the station is sent as invalid
    wait_for_next(10, lambda: temperature.transmit(cause=c104.Cot.SPONTANEOUS))

    # the control station sends its time, in the time zone of the station
    print("CL  --> clock synchronization: {0}".format(answer(connection.clock_sync(common_address=47))))
    print("SV  clock synchronized: {0}".format(sv_station.clock_synchronized))
    wait_for_next(10, lambda: temperature.transmit(cause=c104.Cot.SPONTANEOUS))

    # the next steps run without supervision
    sv_station.clock_sync_timeout = None


def step_6_commands(server: c104.Server, cl_station: c104.Station, connection: c104.Connection) -> None:
    print("--- step 6: commands with time tag")
    switch = cl_station.get_point(io_address=20)

    # as created, the command has no time tag
    switch.value = True
    print("CL  --> {0}: {1}".format(switch.type, answer(switch.transmit(cause=c104.Cot.ACTIVATION))))

    # with time tag: the time at which the command was given
    switch.timestamped = True
    switch.value = False
    print("CL  --> {0}: {1}".format(switch.type, answer(switch.transmit(cause=c104.Cot.ACTIVATION))))

    # the outstation drops commands that are older than five seconds
    server.max_command_delay = datetime.timedelta(seconds=5)
    half_a_minute_ago = datetime.datetime.now(UTC) - datetime.timedelta(seconds=30)
    switch.info = c104.SingleCmd(True, recorded_at=half_a_minute_ago)
    confirmed = switch.transmit(cause=c104.Cot.ACTIVATION)
    print("CL  --> {0}, 30 s old: {1}".format(switch.type, answer(confirmed, no="NO ANSWER")))

    # the outstation accepts commands with time tag only
    server.require_command_time_tag = True
    switch.timestamped = False
    switch.value = True
    print("CL  --> {0}: {1}".format(switch.type, answer(switch.transmit(cause=c104.Cot.ACTIVATION))))

    # the test command carries the time of the control station and is mirrored by the outstation
    mirrored = connection.test(common_address=47)
    print("CL  --> test command with time tag: {0}".format("mirrored" if mirrored else "FAILED"))


def main():
    step_1_datetime()
    server = build_server()
    client, connection = build_client()
    server.start()
    client.start()
    try:
        wait_for(lambda: connection.state == c104.ConnectionState.OPEN)
        sv_station = server.get_station(common_address=47)
        cl_station = connection.get_station(common_address=47)
        step_2_with_or_without(sv_station, connection)
        step_3_source_and_flags(sv_station, cl_station)
        step_4_time_zone(sv_station, cl_station)
        step_5_clock_sync(sv_station, connection)
        step_6_commands(server, cl_station, connection)
    finally:
        client.stop()
        server.stop()


if __name__ == "__main__":
    main()
