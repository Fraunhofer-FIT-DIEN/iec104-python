"""The outstation of the proxy tutorial: a small IEC 60870-5-104 server.

    python3 proxy_outstation.py              # port 2405, common address 47
    python3 proxy_outstation.py 2406 48      # a second outstation

IOA 100  voltage, changes every second          IOA 103  power limit in operation
IOA 200  the fan is running                     IOA 300  switch the fan (single command)
IOA 400  set the power limit, 0 to 100 % (set point command, short floating point)
"""

import sys
import time

import c104


def on_fan(
    point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
) -> c104.ResponseState:
    print("<-- fan {0} from originator {1}".format("on" if point.value else "off", message.originator_address))
    point.station.get_point(io_address=200).value = point.value
    return c104.ResponseState.SUCCESS


def on_power_limit(
    point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
) -> c104.ResponseState:
    if not 0.0 <= point.value <= 100.0:
        print("<-- power limit {0} % from originator {1}: refused".format(point.value, message.originator_address))
        return c104.ResponseState.FAILURE
    print("<-- power limit {0} % from originator {1}".format(point.value, message.originator_address))
    point.station.get_point(io_address=103).value = point.value
    return c104.ResponseState.SUCCESS


def build(port: int = 2405, common_address: int = 47) -> c104.Server:
    server = c104.Server(ip="127.0.0.1", port=port)
    station = server.add_station(common_address=common_address)
    station.add_point(io_address=100, info=c104.ShortInfo(230.0)).spontaneous_on_change = True
    station.add_point(io_address=103, info=c104.ShortInfo(100.0))
    station.add_point(io_address=200, info=c104.SingleInfo(False))
    fan = station.add_point(
        io_address=300, info=c104.SingleCmd(False), related_io_address=200, related_io_autoreturn=True
    )
    fan.on_receive(callable=on_fan)
    limit = station.add_point(
        io_address=400, info=c104.ShortCmd(100.0), related_io_address=103, related_io_autoreturn=True
    )
    limit.on_receive(callable=on_power_limit)
    return server


def main():
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 2405
    common_address = int(sys.argv[2]) if len(sys.argv) > 2 else 47
    server = build(port, common_address)
    voltage = server.get_station(common_address=common_address).get_point(io_address=100)
    server.start()
    print("outstation {0} on 127.0.0.1:{1}, stop with Ctrl+C".format(common_address, port))
    second = 0
    try:
        while True:
            voltage.value = 230.0 + (second % 5) * 0.5
            second += 1
            time.sleep(1)
    except KeyboardInterrupt:
        pass
    finally:
        server.stop()


if __name__ == "__main__":
    main()
