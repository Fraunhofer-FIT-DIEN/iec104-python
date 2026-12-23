"""Modbus gateway, step 1: one register of the plant becomes one point of an IEC 60870-5-104 server.

    control station (104 client) <--104--> this gateway (c104.Server) <--Modbus TCP--> plant

Start modbus_plant_simulator.py first, then this script, then control_station.py.
"""

import time

import c104

from modbus_tcp import ModbusMaster

PLANT = ("127.0.0.1", 1502)
PORT = 2404


def main():
    plant = ModbusMaster(*PLANT)

    server = c104.Server(ip="0.0.0.0", port=PORT)
    station = server.add_station(common_address=47)
    voltage = station.add_point(io_address=100, info=c104.ShortInfo(0.0))
    # every assignment of another value is reported to the control station
    voltage.spontaneous_on_change = True
    server.start()

    try:
        while True:
            # input register 0 holds the voltage in 0.1 V
            register = plant.read_registers(0, input_register=True)[0]
            voltage.value = register * 0.1
            print("register {0} -> {1:.1f} V".format(register, voltage.value))
            time.sleep(1)
    except KeyboardInterrupt:
        pass
    finally:
        server.stop()
        plant.close()


if __name__ == "__main__":
    main()
