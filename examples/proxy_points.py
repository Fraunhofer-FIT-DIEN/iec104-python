"""Proxy between a master and two outstations, on the level of points.

    master --> front server (this script) --> connection --> outstation with common address 47
                                          \\-> connection --> outstation with common address 48

The front server mirrors the process image of the outstations: every object an outstation reports appears as a
point on the front server at runtime. Python code decides what passes (function `allowed`).

- Monitor direction: Point.on_receive of the back point copies value, quality and time tag to the front point and
  transmits it with the received cause.
- Interrogation, counter interrogation and read of the master are answered by the front server from this state.
- Control direction: Point.on_receive of the front point returns at once (ResponseState.NONE); a worker thread
  sends the command to the outstation with the originator address of the master and answers the master afterwards
  (IncomingMessage.confirm, IncomingMessage.terminate).

Commands are not reported by an outstation, so their information object addresses are listed in COMMANDS. They are
magic points: the type of a command is whatever the master sends. A SELECT is confirmed by the front server itself,
only the EXECUTE reaches the outstation.

See examples/proxy.py for a proxy on the level of ASDUs, which passes the octets unchanged.
"""

import queue
import threading
import time

import c104

# common address -> (ip, port) of the outstation
OUTSTATIONS = {
    47: ("127.0.0.1", 2405),
    48: ("127.0.0.1", 2406),
}
# common address -> information object addresses that take commands
COMMANDS = {
    47: (100, 101),
    48: (100,),
}
# causes of a monitoring message that are sent on to the masters; everything else only updates the state
FORWARDED_CAUSES = (
    c104.Cot.SPONTANEOUS,
    c104.Cot.PERIODIC,
    c104.Cot.BACKGROUND_SCAN,
    c104.Cot.RETURN_INFO_REMOTE,
    c104.Cot.RETURN_INFO_LOCAL,
)

front = c104.Server(ip="0.0.0.0", port=2404)
client = c104.Client()
back: dict[int, c104.Station] = {}
pending: queue.Queue = queue.Queue()


def allowed(message: c104.IncomingMessage, from_master: bool) -> bool:
    """decide what passes; here: no double command from the master"""
    if from_master and message.type in (c104.Type.C_DC_NA_1, c104.Type.C_DC_TA_1):
        return False
    return True


def on_new_point(client: c104.Client, station: c104.Station, io_address: int, point_type: c104.Type) -> None:
    """an outstation reports an object the proxy does not know yet: mirror it on the running front server"""
    point = station.add_point(io_address=io_address, info=c104.Information.from_type(point_type))
    point.on_receive(callable=on_monitor)
    front_station = front.get_station(common_address=station.common_address)
    front_station.add_point(io_address=io_address, info=c104.Information.from_type(point_type))
    print("NEW | CA {0} IOA {1} {2}".format(station.common_address, io_address, point_type))


def on_monitor(
    point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
) -> c104.ResponseState:
    if not allowed(message, from_master=False):
        return c104.ResponseState.SUCCESS
    mirror = front.get_station(common_address=message.common_address).get_point(io_address=point.io_address)
    # value, quality and time tag pass unchanged
    mirror.info = message.info
    if message.cot in FORWARDED_CAUSES:
        mirror.transmit(cause=message.cot, test=message.is_test, timestamp=message.info.recorded_at is not None)
    return c104.ResponseState.SUCCESS


def on_command(
    point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
) -> c104.ResponseState:
    if not allowed(message, from_master=True):
        print("-X->| {0} CA {1} IOA {2} refused".format(message.type, message.common_address, message.io_address))
        return c104.ResponseState.FAILURE
    # answered later by the worker: this callback returns at once and does not block the connection of the master
    pending.put(message)
    return c104.ResponseState.NONE


def answer_commands() -> None:
    while True:
        message = pending.get()
        target = back[message.common_address].get_point(io_address=message.io_address)
        target.info = message.info
        # blocks this worker until the outstation confirmed or the command timed out
        confirmed = target.transmit(cause=message.cot, originator=message.originator_address)
        result = "confirmed" if confirmed else "REFUSED"
        print("--->| {0} CA {1} IOA {2} {3}".format(message.type, message.common_address, message.io_address, result))
        if message.confirm(negative=not confirmed) and confirmed and message.cot == c104.Cot.ACTIVATION:
            message.terminate()


def main():
    client.on_new_point(callable=on_new_point)
    for common_address, (ip, port) in OUTSTATIONS.items():
        # the proxy interrogates the outstation on every connect and learns its objects from the answer
        connection = client.add_connection(ip=ip, port=port, init=c104.Init.INTERROGATION)
        back[common_address] = connection.add_station(common_address=common_address)
        front_station = front.add_station(common_address=common_address)
        for io_address in COMMANDS.get(common_address, ()):
            back[common_address].add_magic_point(io_address=io_address)
            front_station.add_magic_point(io_address=io_address).on_receive(callable=on_command)

    threading.Thread(target=answer_commands, daemon=True).start()
    client.start()
    front.start()
    try:
        while True:
            time.sleep(1)
    except KeyboardInterrupt:
        pass
    finally:
        front.stop()
        client.stop()


if __name__ == "__main__":
    c104.set_debug_mode(c104.Debug.Server | c104.Debug.Client)
    main()
