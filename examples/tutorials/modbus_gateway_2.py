"""Modbus gateway, step 2: a table maps registers and coils to points.

New in this step: several values, signed and 32 bit registers, scaling, a coil as single point.
"""

import dataclasses
import struct
import time

import c104

from modbus_tcp import ModbusMaster

PLANT = ("127.0.0.1", 1502)
PORT = 2404


@dataclasses.dataclass
class Measurement:
    """a number in one or two registers -> measured value, short floating point (M_ME_NC_1)"""

    io_address: int
    register: int
    kind: str = "uint16"  # uint16, int16 or float32 (two registers, high word first)
    factor: float = 1.0  # register value * factor = value in engineering units
    input_register: bool = True  # False: holding register


@dataclasses.dataclass
class State:
    """a coil -> single point information (M_SP_NA_1)"""

    io_address: int
    coil: int


MEASUREMENTS = [
    Measurement(io_address=100, register=0, factor=0.1),  # voltage in V
    Measurement(io_address=101, register=1, kind="int16", factor=0.01),  # active power in kW
    Measurement(io_address=102, register=2, kind="float32"),  # temperature in degree Celsius
    Measurement(io_address=103, register=10, factor=0.1, input_register=False),  # power limit in %
]
STATES = [
    State(io_address=200, coil=0),  # the inverter is running
]


def read_measurement(plant: ModbusMaster, item: Measurement) -> float:
    count = 2 if item.kind == "float32" else 1
    registers = plant.read_registers(item.register, count, input_register=item.input_register)
    if item.kind == "float32":
        number = struct.unpack(">f", struct.pack(">HH", *registers))[0]
    elif item.kind == "int16":
        number = struct.unpack(">h", struct.pack(">H", registers[0]))[0]
    else:
        number = registers[0]
    return round(number * item.factor, 2)


def build_station(server: c104.Server) -> c104.Station:
    station = server.add_station(common_address=47)
    for item in MEASUREMENTS:
        station.add_point(io_address=item.io_address, info=c104.ShortInfo(0.0)).spontaneous_on_change = True
    for item in STATES:
        station.add_point(io_address=item.io_address, info=c104.SingleInfo(False)).spontaneous_on_change = True
    return station


def poll(plant: ModbusMaster, station: c104.Station) -> None:
    """read the plant once; a point whose value changed is reported"""
    for item in MEASUREMENTS:
        station.get_point(io_address=item.io_address).value = read_measurement(plant, item)
    for item in STATES:
        station.get_point(io_address=item.io_address).value = plant.read_bits(item.coil)[0]


def main():
    plant = ModbusMaster(*PLANT)
    server = c104.Server(ip="0.0.0.0", port=PORT)
    station = build_station(server)
    # the first poll before the start: the first control station gets real values
    poll(plant, station)
    server.start()
    try:
        while True:
            time.sleep(1)
            poll(plant, station)
    except KeyboardInterrupt:
        pass
    finally:
        server.stop()
        plant.close()


if __name__ == "__main__":
    main()
