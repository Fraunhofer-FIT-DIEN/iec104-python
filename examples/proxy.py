"""Proxy between a master and two outstations, on the level of ASDUs.

    master --> front server (this script) --> connection --> outstation with common address 47
                                          \\-> connection --> outstation with common address 48

Every ASDU of the master is claimed in Server.on_receive_asdu and sent to the outstation that owns the common
address; every ASDU of an outstation is claimed in Connection.on_receive_asdu and sent to the master. The octets
pass unchanged, the function `allowed` decides what passes at all.

The front server holds no stations and no points: it does not know the process image. The sequence numbers, the
acknowledgements and the timers of each connection stay with c104.
"""

import threading
import time

import c104

# common address -> (ip, port) of the outstation
OUTSTATIONS = {
    47: ("127.0.0.1", 2405),
    48: ("127.0.0.1", 2406),
}

front = c104.Server(ip="0.0.0.0", port=2404)
client = c104.Client()
routes: dict[int, c104.Connection] = {}
# the master that asked last, per common address: answers go back to it
masters: dict[int, c104.Peer] = {}
lock = threading.Lock()


def describe(asdu: bytes) -> str:
    return "type={0} cot={1} ca={2} [{3}]".format(asdu[0], asdu[2] & 0x3F, asdu[4] | (asdu[5] << 8), asdu.hex())


def allowed(asdu: bytes, from_master: bool) -> bool:
    """decide what passes; here: no reset process command (C_RP_NA_1) from the master"""
    if from_master and asdu[0] == c104.Type.C_RP_NA_1.value:
        return False
    return True


def on_master_asdu(server: c104.Server, peer: c104.Peer, asdu: bytes) -> bool:
    common_address = asdu[4] | (asdu[5] << 8)
    route = routes.get(common_address)
    if route is None:
        # not ours: the front server answers itself (unknown common address)
        return False
    if not allowed(asdu, from_master=True):
        print("-X->| {0} | {1}:{2} dropped".format(describe(asdu), peer.ip, peer.port))
        return True
    with lock:
        masters[common_address] = peer
    sent = route.send_asdu(asdu=asdu)
    print("--->| {0} | {1}:{2} {3}".format(describe(asdu), peer.ip, peer.port, "forwarded" if sent else "LOST"))
    return True


def on_outstation_asdu(connection: c104.Connection, asdu: bytes) -> bool:
    if not allowed(asdu, from_master=False):
        return True
    common_address = asdu[4] | (asdu[5] << 8)
    with lock:
        peer = masters.get(common_address)
    # spontaneous data goes to every master, everything else to the master that asked
    spontaneous = (asdu[2] & 0x3F) == c104.Cot.SPONTANEOUS.value
    sent = front.send_asdu(asdu=asdu, peer=None if spontaneous else peer)
    print("<---| {0} | {1}:{2} {3}".format(describe(asdu), connection.ip, connection.port, "forwarded" if sent else "LOST"))
    return True


def main():
    front.on_receive_asdu(callable=on_master_asdu)
    for common_address, (ip, port) in OUTSTATIONS.items():
        # Init.NONE: the proxy sends nothing of its own, the master interrogates
        route = client.add_connection(ip=ip, port=port, init=c104.Init.NONE)
        route.on_receive_asdu(callable=on_outstation_asdu)
        routes[common_address] = route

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
