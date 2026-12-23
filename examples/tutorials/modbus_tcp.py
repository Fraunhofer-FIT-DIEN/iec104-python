"""Modbus TCP for the gateway tutorial, written with the standard library only.

ModbusMaster reads coils (function code 1), discrete inputs (2), holding registers (3) and input registers (4) and
writes a single coil (5) and a single register (6). PlantSimulator is a Modbus TCP server that plays a small inverter,
see modbus_plant_simulator.py.

For a real plant a Modbus library such as pymodbus offers more (Modbus RTU, further function codes); the gateway
scripts only use the four methods and the exception of ModbusMaster.
"""

import socket
import socketserver
import struct
import threading


class ModbusError(Exception):
    """the plant did not answer or answered with an exception code"""


class ModbusMaster:
    """one Modbus TCP connection; a lock makes it usable from several threads"""

    def __init__(self, host: str, port: int = 502, unit: int = 1, timeout_s: float = 2.0):
        self.host, self.port, self.unit, self.timeout_s = host, port, unit, timeout_s
        self._socket = None
        self._transaction = 0
        self._lock = threading.Lock()

    def close(self) -> None:
        with self._lock:
            self._close()

    def _close(self) -> None:
        if self._socket is not None:
            self._socket.close()
            self._socket = None

    def _receive(self, count: int) -> bytes:
        data = b""
        while len(data) < count:
            chunk = self._socket.recv(count - len(data))
            if not chunk:
                raise OSError("connection closed by the plant")
            data += chunk
        return data

    def _request(self, function: int, payload: bytes) -> bytes:
        with self._lock:
            try:
                if self._socket is None:
                    self._socket = socket.create_connection((self.host, self.port), timeout=self.timeout_s)
                self._transaction = (self._transaction + 1) & 0xFFFF
                pdu = bytes([function]) + payload
                self._socket.sendall(struct.pack(">HHHB", self._transaction, 0, len(pdu) + 1, self.unit) + pdu)
                transaction, _, length, _ = struct.unpack(">HHHB", self._receive(7))
                answer = self._receive(length - 1)
            except (OSError, struct.error) as error:
                # the next request connects again
                self._close()
                raise ModbusError(str(error) or type(error).__name__) from error
            if transaction != self._transaction:
                self._close()
                raise ModbusError("answer to another request")
            if answer[0] != function:
                raise ModbusError("exception code {0}".format(answer[1] if len(answer) > 1 else "?"))
            return answer[1:]

    def read_bits(self, address: int, count: int = 1, discrete_input: bool = False) -> list:
        """coils (or discrete inputs) as a list of bool"""
        data = self._request(2 if discrete_input else 1, struct.pack(">HH", address, count))[1:]
        return [bool(data[i // 8] >> (i % 8) & 1) for i in range(count)]

    def read_registers(self, address: int, count: int = 1, input_register: bool = False) -> list:
        """holding (or input) registers as a list of numbers 0..65535"""
        data = self._request(4 if input_register else 3, struct.pack(">HH", address, count))[1:]
        return list(struct.unpack(">{0}H".format(count), data))

    def write_coil(self, address: int, on: bool) -> None:
        self._request(5, struct.pack(">HH", address, 0xFF00 if on else 0x0000))

    def write_register(self, address: int, value: int) -> None:
        self._request(6, struct.pack(">HH", address, value & 0xFFFF))


class PlantSimulator(socketserver.ThreadingTCPServer):
    """a small inverter with 16 coils and 16 registers

    register 0      grid voltage, unsigned, 0.1 V
    register 1      active power, signed, 0.01 kW
    registers 2, 3  temperature, 32 bit float, high word first
    register 10     power limit, unsigned, 0.1 % (writable)
    coil 0          inverter is running (writable)

    Input registers and holding registers show the same data, as do coils and discrete inputs. write_delay_s makes
    every write slow, for step 5 of the tutorial.
    """

    allow_reuse_address = True
    daemon_threads = True
    VOLTAGES = (2301, 2301, 2304, 2298, 2298, 2310)

    def __init__(self, host: str = "127.0.0.1", port: int = 1502, write_delay_s: float = 0.0):
        super().__init__((host, port), _PlantHandler)
        self.write_delay_s = write_delay_s
        self.coils = [False] * 16
        self.registers = [0] * 16
        self.data_lock = threading.Lock()
        self.connections = []
        self.registers[10] = 1000
        self.coils[0] = True
        self.tick(0)

    def tick(self, second: int) -> None:
        """the process moves on: call once per second"""
        with self.data_lock:
            self.registers[0] = self.VOLTAGES[second % len(self.VOLTAGES)]
            # 5 kW nominal, capped by the power limit, 0 while the inverter is stopped
            power = min(500, 500 * self.registers[10] // 1000) if self.coils[0] else 0
            self.registers[1] = power
            temperature = struct.pack(">f", 40.0 + 0.5 * (second % 4))
            self.registers[2], self.registers[3] = struct.unpack(">HH", temperature)

    def fail(self) -> None:
        """the plant disappears from the network"""
        self.shutdown()
        self.server_close()
        for connection in self.connections:
            try:
                connection.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass


class _PlantHandler(socketserver.BaseRequestHandler):
    def _receive(self, count: int) -> bytes:
        data = b""
        while len(data) < count:
            chunk = self.request.recv(count - len(data))
            if not chunk:
                raise ConnectionError()
            data += chunk
        return data

    def handle(self) -> None:
        plant = self.server
        plant.connections.append(self.request)
        try:
            while True:
                transaction, protocol, length, unit = struct.unpack(">HHHB", self._receive(7))
                pdu = self._receive(length - 1)
                function = pdu[0]
                address, value = struct.unpack(">HH", pdu[1:5])
                if function in (5, 6) and plant.write_delay_s:
                    threading.Event().wait(plant.write_delay_s)
                with plant.data_lock:
                    if function in (1, 2) and address + value <= 16:
                        packed = bytearray((value + 7) // 8)
                        for i in range(value):
                            packed[i // 8] |= plant.coils[address + i] << (i % 8)
                        answer = bytes([function, len(packed)]) + bytes(packed)
                    elif function in (3, 4) and address + value <= 16:
                        words = plant.registers[address : address + value]
                        answer = bytes([function, 2 * value]) + struct.pack(">{0}H".format(value), *words)
                    elif function == 5 and address < 16:
                        plant.coils[address] = value == 0xFF00
                        answer = pdu
                    elif function == 6 and address < 16:
                        plant.registers[address] = value
                        answer = pdu
                    else:
                        # exception code 2: illegal data address, 1: illegal function
                        answer = bytes([function | 0x80, 2 if function in (1, 2, 3, 4, 5, 6) else 1])
                self.request.sendall(struct.pack(">HHHB", transaction, protocol, len(answer) + 1, unit) + answer)
        except (ConnectionError, OSError, struct.error):
            pass
