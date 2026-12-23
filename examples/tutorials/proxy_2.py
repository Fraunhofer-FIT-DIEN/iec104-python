"""Proxy, step 2: several outstations, a rule and an answer of its own.

    control station --> front server (this script, port 2404) --> connection --> outstation 47 (127.0.0.1:2405)
                                                              \\-> connection --> outstation 48 (127.0.0.1:2406)

New in this step: the common address selects the outstation, answers go back to the control station that asked,
and the function `allowed` decides what passes. A refused command is answered by the proxy itself.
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
# types of set point commands
SET_POINTS = (c104.Type.C_SE_NA_1, c104.Type.C_SE_NB_1, c104.Type.C_SE_NC_1)
# the common address that means "all stations"
GLOBAL_ADDRESS = 65535


def describe(asdu: bytes) -> str:
    """the first six octets of an ASDU: type, number of objects, cause, originator, common address (2 octets)"""
    cause = c104.Cot(asdu[2] & 0x3F)
    negative = ", negative" if asdu[2] & 0x40 else ""
    return "{0} {1}{2}, CA {3}".format(c104.Type(asdu[0]), cause, negative, asdu[4] | (asdu[5] << 8))


def allowed(asdu: bytes, from_master: bool) -> bool:
    """the rule of this proxy: a control station may switch, but not change set points"""
    if from_master and c104.Type(asdu[0]) in SET_POINTS:
        return False
    return True


def is_answer(asdu: bytes) -> bool:
    """an outstation answers a request: a mirrored command, or data that was interrogated or requested"""
    cause = asdu[2] & 0x3F
    mirrored_command = c104.Type(asdu[0]).name.startswith(("C_", "P_", "F_"))
    return mirrored_command or cause == c104.Cot.REQUEST.value or 20 <= cause <= 41


def negative_confirmation(asdu: bytes) -> bytes:
    """the answer to a refused command: the same ASDU with cause ACTIVATION_CON and the negative bit"""
    answer = bytearray(asdu)
    answer[2] = c104.Cot.ACTIVATION_CON.value | 0x40
    return bytes(answer)


class Proxy:
    def __init__(self, port: int, outstations: dict):
        self.front = c104.Server(ip="0.0.0.0", port=port)
        self.front.on_receive_asdu(callable=self.on_master_asdu)
        self.client = c104.Client()
        self.routes = {}
        for common_address, (ip, outstation_port) in outstations.items():
            route = self.client.add_connection(ip=ip, port=outstation_port, init=c104.Init.NONE)
            route.on_receive_asdu(callable=self.on_outstation_asdu)
            self.routes[common_address] = route
        # the control station that asked last, per common address: answers go back to it
        self.masters = {}
        self.lock = threading.Lock()

    def log(self, text: str) -> None:
        """the callbacks run in several threads: one line at a time"""
        with self.lock:
            print(text)

    def on_master_asdu(self, server: c104.Server, peer: c104.Peer, asdu: bytes) -> bool:
        common_address = asdu[4] | (asdu[5] << 8)
        if common_address == GLOBAL_ADDRESS:
            # for all stations, an interrogation at connect for example: to every outstation
            targets = dict(self.routes)
        elif common_address in self.routes:
            targets = {common_address: self.routes[common_address]}
        else:
            # False: not taken. The front server answers itself: it has no station with this common address
            return False
        if not allowed(asdu, from_master=True):
            self.front.send_asdu(asdu=negative_confirmation(asdu), peer=peer)
            self.log("-X> {0}: refused by the proxy".format(describe(asdu)))
            return True
        with self.lock:
            for target in targets:
                self.masters[target] = peer
        sent = [route.send_asdu(asdu=asdu) for route in targets.values()]
        self.log("--> {0}{1}".format(describe(asdu), "" if all(sent) else " LOST: no connection to the outstation"))
        return True

    def on_outstation_asdu(self, connection: c104.Connection, asdu: bytes) -> bool:
        if not allowed(asdu, from_master=False):
            return True
        common_address = asdu[4] | (asdu[5] << 8)
        with self.lock:
            asking = self.masters.get(common_address)
        # an answer goes to the control station that asked, everything else to every control station
        self.front.send_asdu(asdu=asdu, peer=asking if is_answer(asdu) else None)
        self.log("<-- {0}".format(describe(asdu)))
        return True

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
