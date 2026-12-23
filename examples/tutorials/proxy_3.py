"""Proxy, step 3: the proxy knows the process image.

    control station --> front server (this script, port 2404) --> connection --> outstation 47 (127.0.0.1:2405)
                                                              \\-> connection --> outstation 48 (127.0.0.1:2406)

The proxy is a normal client towards the outstations and a normal server towards the control station, with
stations and points on both sides. Every object an outstation reports gets a point on the front server, the
mirror. Python code reads values and quality like those of any other point and decides what the control station
sees. An interrogation of the control station is answered by the front server from the mirrored state.

Monitor direction only; commands follow in step 4.
"""

import threading
import time

import c104

PORT = 2404
# common address -> (ip, port) of the outstation
OUTSTATIONS = {
    47: ("127.0.0.1", 2405),
    48: ("127.0.0.1", 2406),
}
# (common address, information object address) of objects the control station shall not see
HIDDEN = {(48, 103)}
# causes of a received message that are passed on; an answer to the interrogation of the proxy is not
FORWARDED_CAUSES = (
    c104.Cot.SPONTANEOUS,
    c104.Cot.PERIODIC,
    c104.Cot.BACKGROUND_SCAN,
    c104.Cot.RETURN_INFO_REMOTE,
    c104.Cot.RETURN_INFO_LOCAL,
)
OUTDATED = c104.Quality.Invalid | c104.Quality.NonTopical
# the station of the proxy itself: one single point per outstation, on while the outstation is connected
OWN_ADDRESS = 1


class Proxy:
    def __init__(self, port: int, outstations: dict):
        self.front = c104.Server(ip="0.0.0.0", port=port)
        self.client = c104.Client()
        self.client.on_new_point(callable=self.on_new_point)
        self.lock = threading.Lock()
        own = self.front.add_station(common_address=OWN_ADDRESS)
        for common_address, (ip, outstation_port) in outstations.items():
            # the proxy interrogates an outstation at every connect and learns its objects from the answer
            connection = self.client.add_connection(ip=ip, port=outstation_port, init=c104.Init.INTERROGATION)
            connection.on_state_change(callable=self.on_state_change)
            connection.add_station(common_address=common_address)
            self.front.add_station(common_address=common_address)
            own.add_point(io_address=common_address, info=c104.SingleInfo(False)).spontaneous_on_change = True

    def log(self, text: str) -> None:
        """the callbacks run in several threads: one line at a time"""
        with self.lock:
            print(text)

    def mirror_of(self, common_address: int, io_address: int) -> c104.Point:
        return self.front.get_station(common_address=common_address).get_point(io_address=io_address)

    def on_new_point(self, client: c104.Client, station: c104.Station, io_address: int, point_type: c104.Type) -> None:
        """an outstation reports an object the proxy does not know yet"""
        if (station.common_address, io_address) in HIDDEN:
            # not added: the proxy drops what the outstation reports for it
            return
        point = station.add_point(io_address=io_address, info=c104.Information.from_type(point_type))
        point.on_receive(callable=self.on_monitor)
        # the mirror: a point on the front server, added while the server runs
        front_station = self.front.get_station(common_address=station.common_address)
        front_station.add_point(io_address=io_address, info=c104.Information.from_type(point_type))
        self.log("new: CA {0} IOA {1} {2}".format(station.common_address, io_address, point_type))

    def on_monitor(
        self, point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
    ) -> c104.ResponseState:
        """a point of an outstation reports: update the mirror and pass the report on"""
        mirror = self.mirror_of(message.common_address, point.io_address)
        changed = mirror.value != point.value or mirror.quality != point.quality
        # value, quality and time tag pass unchanged
        mirror.info = message.info
        if message.cot in FORWARDED_CAUSES:
            mirror.transmit(cause=message.cot, timestamp=message.info.recorded_at is not None)
        elif changed:
            # learned from an interrogation of the proxy, after a reconnect for example: news for the control station
            mirror.transmit(cause=c104.Cot.SPONTANEOUS)
        return c104.ResponseState.SUCCESS

    def on_state_change(self, connection: c104.Connection, state: c104.ConnectionState) -> None:
        """an outstation is gone: its mirrored values are outdated, and the control station shall know"""
        if state not in (c104.ConnectionState.OPEN, c104.ConnectionState.CLOSED_AWAIT_RECONNECT):
            return
        connected = state == c104.ConnectionState.OPEN
        own = self.front.get_station(common_address=OWN_ADDRESS)
        for station in connection.stations:
            self.log("outstation {0}: {1}".format(station.common_address, "connected" if connected else "LOST"))
            own.get_point(io_address=station.common_address).value = connected
            if connected:
                # the interrogation of the proxy refreshes the mirror, see on_monitor
                continue
            for mirror in self.front.get_station(common_address=station.common_address).points:
                if isinstance(mirror.quality, c104.Quality) and mirror.quality != OUTDATED:
                    # a received information cannot be changed: a new one of the same class with the last value
                    mirror.info = type(mirror.info)(mirror.value, quality=OUTDATED)
                    mirror.transmit(cause=c104.Cot.SPONTANEOUS)

    def start(self) -> None:
        self.client.start()
        self.front.start()

    def stop(self) -> None:
        self.front.stop()
        self.client.stop()


def main():
    proxy = Proxy(port=PORT, outstations=OUTSTATIONS)
    proxy.start()
    try:
        while True:
            time.sleep(1)
    except KeyboardInterrupt:
        pass
    finally:
        proxy.stop()


if __name__ == "__main__":
    main()
