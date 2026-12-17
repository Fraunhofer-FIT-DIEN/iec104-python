"""The control station of the gateway tutorial: an IEC 60870-5-104 client for 127.0.0.1:2404.

    python3 control_station.py                    # show everything the server reports, until Ctrl+C
    python3 control_station.py single 300 off     # send a single command to IOA 300
    python3 control_station.py setpoint 400 60    # send a set point command (short float) to IOA 400

It knows no points: it learns them from the interrogation at connect (see the tutorial "Interrogation, read and
discovery").
"""

import sys
import time

import c104

SERVER = ("127.0.0.1", 2404)
COMMON_ADDRESS = 47


def on_receive(
    point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
) -> c104.ResponseState:
    text = "<-- CA {0} IOA {1} {2}: ".format(message.common_address, point.io_address, message.cot)
    text += "{0:.2f}".format(point.value) if isinstance(point.value, float) else str(point.value)
    if point.quality.is_any():
        text += ", quality {0}".format(point.quality)
    if point.recorded_at is not None:
        text += ", recorded at {0}".format(point.recorded_at.value.astimezone().strftime("%H:%M:%S"))
    print(text)
    return c104.ResponseState.SUCCESS


def on_new_point(client: c104.Client, station: c104.Station, io_address: int, point_type: c104.Type) -> None:
    point = station.add_point(io_address=io_address, info=c104.Information.from_type(point_type))
    point.on_receive(callable=on_receive)


def on_state_change(connection: c104.Connection, state: c104.ConnectionState) -> None:
    print("connection: {0}".format(state))


def monitor() -> None:
    client = c104.Client()
    client.on_new_point(callable=on_new_point)
    connection = client.add_connection(ip=SERVER[0], port=SERVER[1], init=c104.Init.INTERROGATION)
    connection.on_state_change(callable=on_state_change)
    client.start()
    try:
        while True:
            time.sleep(1)
    except KeyboardInterrupt:
        pass
    finally:
        client.stop()


def command(kind: str, io_address: int, value: str) -> bool:
    client = c104.Client(command_timeout_ms=10000)
    connection = client.add_connection(ip=SERVER[0], port=SERVER[1], init=c104.Init.NONE)
    station = connection.add_station(common_address=COMMON_ADDRESS)
    if kind == "single":
        point = station.add_point(io_address=io_address, info=c104.SingleCmd(value == "on"))
    else:
        point = station.add_point(io_address=io_address, info=c104.ShortCmd(float(value)))
    client.start()
    try:
        deadline = time.monotonic() + 10
        while connection.state != c104.ConnectionState.OPEN:
            if time.monotonic() > deadline:
                print("no connection to {0}:{1}".format(*SERVER))
                return False
            time.sleep(0.1)
        started = time.monotonic()
        confirmed = point.transmit(cause=c104.Cot.ACTIVATION)
        result = "confirmed" if confirmed else "REFUSED"
        seconds = time.monotonic() - started
        print("--> {0} {1} {2}: {3} after {4:.1f} s".format(kind, io_address, value, result, seconds))
        return confirmed
    finally:
        client.stop()


def main():
    if len(sys.argv) == 4 and sys.argv[1] in ("single", "setpoint"):
        command(sys.argv[1], int(sys.argv[2]), sys.argv[3])
    elif len(sys.argv) == 1:
        monitor()
    else:
        print(__doc__)


if __name__ == "__main__":
    main()
