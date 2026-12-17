"""Modbus gateway, step 5: a slow plant must not stop the gateway.

New in this step: the callback of a command returns at once (ResponseState.NONE). A worker thread writes to the plant
and answers the control station afterwards (IncomingMessage.confirm, IncomingMessage.terminate). The poll runs in a
thread of its own.
"""

import dataclasses
import struct
import time
import queue
import threading

import c104

from modbus_tcp import ModbusError, ModbusMaster

PLANT = ("127.0.0.1", 1502)
PORT = 2404
INVALID = c104.Quality.Invalid | c104.Quality.NonTopical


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


@dataclasses.dataclass
class Switch:
    """single command (C_SC_NA_1) -> a coil"""

    io_address: int
    coil: int
    state_io_address: int  # the State that shows the result


@dataclasses.dataclass
class Setpoint:
    """set point command, short floating point (C_SE_NC_1) -> a holding register"""

    io_address: int
    register: int
    factor: float  # register value * factor = value in engineering units
    low: float  # smallest and largest value the gateway passes on
    high: float
    measurement_io_address: int  # the Measurement that shows the result


MEASUREMENTS = [
    Measurement(io_address=100, register=0, factor=0.1),  # voltage in V
    Measurement(io_address=101, register=1, kind="int16", factor=0.01),  # active power in kW
    Measurement(io_address=102, register=2, kind="float32"),  # temperature in degree Celsius
    Measurement(io_address=103, register=10, factor=0.1, input_register=False),  # power limit in %
]
STATES = [
    State(io_address=200, coil=0),  # the inverter is running
]
SWITCHES = [
    Switch(io_address=300, coil=0, state_io_address=200),  # start and stop the inverter
]
SETPOINTS = [
    Setpoint(io_address=400, register=10, factor=0.1, low=0.0, high=100.0, measurement_io_address=103),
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


class Gateway:
    def __init__(self, plant: ModbusMaster, ip: str = "0.0.0.0", port: int = 2404, poll_interval_s: float = 1.0):
        self.plant = plant
        self.poll_interval_s = poll_interval_s
        self.server = c104.Server(ip=ip, port=port)
        self.commands = queue.Queue()
        self.stopping = threading.Event()
        self.threads = [threading.Thread(target=self.poll_forever), threading.Thread(target=self.answer_commands)]
        self.station = self.server.add_station(common_address=47)
        for item in MEASUREMENTS:
            info = c104.ShortInfo(0.0, quality=INVALID)
            self.station.add_point(io_address=item.io_address, info=info, timestamped=True).spontaneous_on_change = True
        for item in STATES:
            info = c104.SingleInfo(False, quality=INVALID)
            self.station.add_point(io_address=item.io_address, info=info, timestamped=True).spontaneous_on_change = True
        for item in SWITCHES:
            point = self.station.add_point(io_address=item.io_address, info=c104.SingleCmd(False))
            point.on_receive(callable=self.on_command)
        for item in SETPOINTS:
            point = self.station.add_point(io_address=item.io_address, info=c104.ShortCmd(0.0))
            point.on_receive(callable=self.on_command)

    # --- monitor direction -------------------------------------------------------------------------------------

    def update(self, io_address: int, info: c104.Information) -> None:
        """assign a reading; the point is reported if value or quality changed"""
        point = self.station.get_point(io_address=io_address)
        if point.value != info.value or point.quality.is_any():
            point.info = info

    def poll(self) -> bool:
        """read the plant once; False if it did not answer"""
        try:
            measurements = [read_measurement(self.plant, item) for item in MEASUREMENTS]
            states = [self.plant.read_bits(item.coil)[0] for item in STATES]
        except ModbusError as error:
            print("plant does not answer: {0}".format(error))
            for item in MEASUREMENTS + STATES:
                self.station.get_point(io_address=item.io_address).quality = INVALID
            return False
        now = c104.DateTime.now()
        for item, value in zip(MEASUREMENTS, measurements):
            self.update(item.io_address, c104.ShortInfo(value, recorded_at=now))
        for item, value in zip(STATES, states):
            self.update(item.io_address, c104.SingleInfo(value, recorded_at=now))
        return True

    def poll_forever(self) -> None:
        while not self.stopping.wait(self.poll_interval_s):
            self.poll()

    # --- control direction -------------------------------------------------------------------------------------

    def on_command(
        self, point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
    ) -> c104.ResponseState:
        """called by the server for a received command; returns at once, the worker answers"""
        self.commands.put(message)
        # NONE: the server sends no confirmation, the application does it itself
        return c104.ResponseState.NONE

    def answer_commands(self) -> None:
        while True:
            message = self.commands.get()
            if message is None:
                return
            confirmed = self.execute(message.io_address, message.info.value)
            result = "done" if confirmed else "REFUSED"
            print("command IOA {0} = {1}: {2}".format(message.io_address, message.info.value, result))
            # the confirmation goes to the control station that sent the command; False if it left meanwhile
            if message.confirm(negative=not confirmed) and confirmed:
                message.terminate()

    def execute(self, io_address: int, value) -> bool:
        """write a command to the plant and read the result back; False if the plant refused or did not answer"""
        try:
            for item in SWITCHES:
                if item.io_address == io_address:
                    self.plant.write_coil(item.coil, bool(value))
                    state = self.plant.read_bits(item.coil)[0]
                    # report the result at once instead of with the next poll
                    self.update(item.state_io_address, c104.SingleInfo(state, recorded_at=c104.DateTime.now()))
                    return state == bool(value)
            for item in SETPOINTS:
                if item.io_address == io_address:
                    if not item.low <= value <= item.high:
                        return False
                    self.plant.write_register(item.register, round(value / item.factor))
                    measurement = next(m for m in MEASUREMENTS if m.io_address == item.measurement_io_address)
                    result = read_measurement(self.plant, measurement)
                    self.update(measurement.io_address, c104.ShortInfo(result, recorded_at=c104.DateTime.now()))
                    return True
        except ModbusError as error:
            print("command to IOA {0} failed: {1}".format(io_address, error))
        return False

    # --- life cycle --------------------------------------------------------------------------------------------

    def start(self) -> None:
        self.poll()
        for thread in self.threads:
            thread.start()
        self.server.start()

    def stop(self) -> None:
        self.stopping.set()
        self.commands.put(None)
        for thread in self.threads:
            thread.join()
        self.server.stop()
        self.plant.close()


def main():
    # the plant may take 3 seconds for a write: the Modbus timeout must be longer
    gateway = Gateway(plant=ModbusMaster(*PLANT, timeout_s=5.0), port=PORT)
    gateway.start()
    try:
        while True:
            time.sleep(1)
    except KeyboardInterrupt:
        pass
    finally:
        gateway.stop()


if __name__ == "__main__":
    main()
