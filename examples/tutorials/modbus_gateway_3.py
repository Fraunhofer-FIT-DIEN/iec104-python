"""Modbus gateway, step 3: the plant may fail.

New in this step: a plant that does not answer no longer ends the gateway. The points keep their last values with the
quality "invalid, not topical", and every value carries the time at which it was read.
"""

import dataclasses
import struct
import time

import c104

from modbus_tcp import ModbusError, ModbusMaster

PLANT = ("127.0.0.1", 1502)
PORT = 2404


@dataclasses.dataclass
class Measurement:
    """a number in one or two registers -> measured value, short floating point with time tag (M_ME_TF_1)"""

    io_address: int
    register: int
    kind: str = "uint16"  # uint16, int16 or float32 (two registers, high word first)
    factor: float = 1.0  # register value * factor = value in engineering units
    input_register: bool = True  # False: holding register


@dataclasses.dataclass
class State:
    """a coil -> single point information with time tag (M_SP_TB_1)"""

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
    # nothing was read yet: every point starts invalid
    unknown = c104.Quality.Invalid | c104.Quality.NonTopical
    for item in MEASUREMENTS:
        point = station.add_point(
            io_address=item.io_address, info=c104.ShortInfo(0.0, quality=unknown), timestamped=True
        )
        point.spontaneous_on_change = True
    for item in STATES:
        point = station.add_point(
            io_address=item.io_address, info=c104.SingleInfo(False, quality=unknown), timestamped=True
        )
        point.spontaneous_on_change = True
    return station


def poll(plant: ModbusMaster, station: c104.Station) -> bool:
    """read the plant once; False if it did not answer"""
    try:
        measurements = [read_measurement(plant, item) for item in MEASUREMENTS]
        states = [plant.read_bits(item.coil)[0] for item in STATES]
    except ModbusError as error:
        print("plant does not answer: {0}".format(error))
        for item in MEASUREMENTS + STATES:
            # the last value stays, the quality tells the control station that it is old
            station.get_point(io_address=item.io_address).quality = c104.Quality.Invalid | c104.Quality.NonTopical
        return False
    now = c104.DateTime.now()
    for item, value in zip(MEASUREMENTS, measurements):
        point = station.get_point(io_address=item.io_address)
        if point.value != c104.ShortInfo(value).value or point.quality.is_any():
            # a whole new information: value, good quality and the time of the reading
            point.info = c104.ShortInfo(value, recorded_at=now)
    for item, value in zip(STATES, states):
        point = station.get_point(io_address=item.io_address)
        if point.value != value or point.quality.is_any():
            point.info = c104.SingleInfo(value, recorded_at=now)
    return True


def main():
    plant = ModbusMaster(*PLANT)
    server = c104.Server(ip="0.0.0.0", port=PORT)
    station = build_station(server)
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
