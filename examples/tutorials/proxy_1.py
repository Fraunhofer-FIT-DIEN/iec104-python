"""Proxy, step 1: everything passes.

    control station --> front server (this script, port 2404) --> connection --> outstation (127.0.0.1:2405)

The front server has no stations and no points. It hands every ASDU of the control station to the connection, and
every ASDU of the outstation to the control station. The octets pass unchanged.
"""

import time

import c104

PORT = 2404
OUTSTATION = ("127.0.0.1", 2405)


def describe(asdu: bytes) -> str:
    """the first six octets of an ASDU: type, number of objects, cause, originator, common address (2 octets)"""
    cause = c104.Cot(asdu[2] & 0x3F)
    negative = ", negative" if asdu[2] & 0x40 else ""
    return "{0} {1}{2}, CA {3}".format(c104.Type(asdu[0]), cause, negative, asdu[4] | (asdu[5] << 8))


class Proxy:
    def __init__(self, port: int, outstation: tuple):
        # towards the control station: a server
        self.front = c104.Server(ip="0.0.0.0", port=port)
        self.front.on_receive_asdu(callable=self.on_master_asdu)
        # towards the outstation: a client; Init.NONE: the proxy sends no interrogation of its own
        self.client = c104.Client()
        self.route = self.client.add_connection(ip=outstation[0], port=outstation[1], init=c104.Init.NONE)
        self.route.on_receive_asdu(callable=self.on_outstation_asdu)

    def on_master_asdu(self, server: c104.Server, peer: c104.Peer, asdu: bytes) -> bool:
        """called for every ASDU a control station sends, before the server looks at it"""
        sent = self.route.send_asdu(asdu=asdu)
        print("--> {0}{1}".format(describe(asdu), "" if sent else " LOST: no connection to the outstation"))
        # True: the ASDU is taken, the front server does nothing else with it
        return True

    def on_outstation_asdu(self, connection: c104.Connection, asdu: bytes) -> bool:
        """called for every ASDU the outstation sends, before the client looks at it"""
        # without peer: to every connected control station
        self.front.send_asdu(asdu=asdu)
        print("<-- {0}".format(describe(asdu)))
        return True

    def start(self) -> None:
        self.client.start()
        self.front.start()

    def stop(self) -> None:
        self.front.stop()
        self.client.stop()


def main():
    proxy = Proxy(port=PORT, outstation=OUTSTATION)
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
