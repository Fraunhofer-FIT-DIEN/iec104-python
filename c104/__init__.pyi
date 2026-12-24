from __future__ import annotations
import collections.abc
import datetime
import typing
__all__ = ['Batch', 'BinaryCmd', 'BinaryCounterInfo', 'BinaryCounterQuality', 'BinaryInfo', 'Byte32', 'Client', 'Coi', 'CommandMode', 'Connection', 'ConnectionState', 'Cot', 'DateTime', 'Debug', 'Double', 'DoubleCmd', 'DoubleInfo', 'EventState', 'Frz', 'IncomingMessage', 'InfoCategory', 'Information', 'Init', 'Int16', 'Int7', 'NormalizedCmd', 'NormalizedFloat', 'NormalizedInfo', 'OutputCircuits', 'PackedSingle', 'Peer', 'Point', 'ProtectionCircuitInfo', 'ProtectionEventInfo', 'ProtectionStartInfo', 'ProtocolParameters', 'Qoc', 'Qoi', 'Quality', 'ResponseState', 'Rqt', 'ScaledCmd', 'ScaledInfo', 'Server', 'ShortCmd', 'ShortInfo', 'SingleCmd', 'SingleInfo', 'StartEvents', 'Station', 'StatusAndChanged', 'Step', 'StepCmd', 'StepInfo', 'TlsCipher', 'TlsEventLevel', 'TlsVersion', 'TransportSecurity', 'Type', 'UInt16', 'UInt5', 'UInt7', 'Umc', 'disable_debug', 'enable_debug', 'explain_bytes', 'explain_bytes_dict', 'get_debug_mode', 'set_debug_mode']
class Batch:
    """
    This class represents a batch of outgoing monitoring messages of the same station and type
    """
    def __init__(self, cause: Cot, points: list[Point] | None = None, strict: bool = True, test: bool = False) -> None:
        """
        create a batch of monitoring messages of the same station and the same type

        Parameters
        ----------
        cause: c104.Cot
            what caused the transmission of the monitoring data
        points: list[c104.Point], optional
            initial list of points
        strict: bool
            reject points whose type does not allow the cause (IEC 60870-5-104 clause 9), False only for test tools
        test: bool
            set the test bit (T): the data was generated during a test and must not affect the process (IEC 60870-5-101 7.2.3)

        Raises
        ------
        ValueError
            if one point in the list is not compatible with the others or with the cause

        Example
        -------
        >>> batch = c104.Batch(cause=c104.Cot.SPONTANEOUS, points=[point1, point2, point3])
        """
    def add_point(self, point: Point) -> None:
        """
        add a point to this Batch

        Parameters
        ----------
        point: c104.Point
            to be added point

        Returns
        -------
        None

        Raises
        ------
        ValueError
            if point is not compatible with the batch or if it is already in the batch

        Example
        -------
        >>> my_batch.add_point(my_point)
        """
    @property
    def common_address(self) -> int:
        """
        common address (1-65534)
        """
    @property
    def cot(self) -> Cot:
        """
        cause of transmission
        """
    @property
    def has_points(self) -> bool:
        """
        test if the batch contains points
        """
    @property
    def is_negative(self) -> bool:
        """
        test if the negative flag is set
        """
    @property
    def is_sequence(self) -> bool:
        """
        the batch is sent with the sequence flag (SQ = 1): two or more objects with consecutive information object addresses of a type that defines the sequence form (IEC 60870-5-101 7.3.1: types 1, 3, 5, 7, 9, 11, 13, 15, 20, 21), never for time-tagged types (read-only)
        """
    @property
    def is_test(self) -> bool:
        """
        test if the test flag is set
        """
    @property
    def number_of_objects(self) -> int:
        """
        represents the number of information objects contained in this message
        """
    @property
    def originator_address(self) -> int:
        """
        originator address (0-255)
        """
    @originator_address.setter
    def originator_address(self, value: int) -> None:
        """
        set the originator address (0-255)
        """
    @property
    def points(self) -> tuple[Point, ...]:
        """
        contained points
        """
    @property
    def type(self) -> Type:
        """
        IEC60870 message type identifier
        """
class BinaryCmd(Information):
    """
    This class represents all specific binary command information
    """
    def __init__(self, blob: Byte32 | int | bytes, recorded_at: DateTime | datetime.datetime | None = None) -> None:
        """
        create a binary command

        Parameters
        ----------
        blob: c104.Byte32
            Binary command value
        recorded_at: c104.DateTime | datetime.datetime, optional
            Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

        Example
        -------
        >>> binary_cmd = c104.BinaryCmd(blob=c104.Byte32(1234), recorded_at=datetime.datetime.now(datetime.timezone.utc))
        """
    @property
    def blob(self) -> Byte32:
        """
        the value
        """
    @property
    def quality(self) -> None:
        """
        This information does not contain quality information.
        """
    @property
    def value(self) -> Byte32:
        """
        references property ``blob``

        The setter is available via point.value=xyz
        """
class BinaryCounterInfo(Information):
    """
    This class represents all specific integrated totals of binary counter information point
    """
    def __init__(self, counter: int, sequence: UInt5 | int = UInt5(0), quality: BinaryCounterQuality = BinaryCounterQuality(), recorded_at: DateTime | datetime.datetime | None = None) -> None:
        """
        create binary counter information

        Parameters
        ----------
        counter: int
            Counter value
        sequence: c104.UInt5
            Counter info sequence number
        quality: c104.BinaryCounterQuality
            Binary counter quality information
        recorded_at: c104.DateTime | datetime.datetime, optional
            Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

        Example
        -------
        >>> counter_info = c104.BinaryCounterInfo(counter=2345, sequence=c104.UInt5(5), quality=c104.BinaryCounterQuality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
        """
    @property
    def counter(self) -> int:
        """
        the value
        """
    @property
    def frozen_value(self) -> int | None:
        """
        counter value of the last freeze, None until the counter is frozen. Once frozen, the frozen reading is transmitted instead of the running value.
        """
    @property
    def quality(self) -> BinaryCounterQuality:
        """
        the quality

        The setter is available via point.quality=xyz
        """
    @property
    def sequence(self) -> UInt5:
        """
        the counter sequence number
        """
    @property
    def value(self) -> int:
        """
        references property ``counter``

        The setter is available via point.value=xyz
        """
class BinaryCounterQuality:
    """
    This enum contains all binary counter quality issue bits to interpret and manipulate counter quality.
    """
    Adjusted: typing.ClassVar[BinaryCounterQuality]
    Carry: typing.ClassVar[BinaryCounterQuality]
    Invalid: typing.ClassVar[BinaryCounterQuality]
    __members__: typing.ClassVar[dict[str, BinaryCounterQuality]]

    def is_any(self) -> bool:
        """
        test if there are any bits set
        """
    def is_good(self) -> bool:
        """
        test if no quality problems are set
        """
    @property
    def value(self) -> int:
        """
        combined bits in integer representation
        """
    @property
    def name(self) -> str:
        ...
    def __init__(self, value: int = 0) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
    def __and__(self, other: BinaryCounterQuality) -> BinaryCounterQuality:
        ...
    def __or__(self, other: BinaryCounterQuality) -> BinaryCounterQuality:
        ...
    def __xor__(self, other: BinaryCounterQuality) -> BinaryCounterQuality:
        ...
    def __contains__(self, flag: BinaryCounterQuality) -> bool:
        ...
class BinaryInfo(Information):
    """
    This class represents all specific binary point information
    """
    def __init__(self, blob: Byte32 | int | bytes, quality: Quality = Quality(), recorded_at: DateTime | datetime.datetime | None = None) -> None:
        """
        create binary information

        Parameters
        ----------
        blob: c104.Byte32
            Binary status value
        quality: c104.Quality
            Quality information
        recorded_at: c104.DateTime | datetime.datetime, optional
            Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

        Example
        -------
        >>> binary_info = c104.BinaryInfo(blob=c104.Byte32(2345), quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
        """
    @property
    def blob(self) -> Byte32:
        """
        the value
        """
    @property
    def quality(self) -> Quality:
        """
        the quality

        The setter is available via point.quality=xyz
        """
    @property
    def value(self) -> Byte32:
        """
        references property ``blob``

        The setter is available via point.value=xyz
        """
class Byte32:
    """
    This object is compatible to native bytes and ensures that the length of the bytes is exactly 32 bit.
    """
    def __bytes__(self) -> bytes:
        """
        convert to native bytes (little-endian, least significant byte first) matching the IEC 60870-5-4 wire format
        """
    def __eq__(self, other: object) -> bool:
        ...
    def __ne__(self, other: object) -> bool:
        ...
    def __hash__(self) -> int:
        ...
    def __int__(self) -> int:
        ...
    def __init__(self, value: bytes | int, /) -> None:
        """
        create a fixed-length bytes representation

        Parameters
        ----------
        value: typing.Union[bytes, int]
            native byte data

        Raises
        ------
        OverflowError
            cannot convert value into 4 bytes representation

        Example
        -------
        >>> fixed_byte32 = c104.Byte32(0b10101010111)
        """
    @property
    def value(self) -> int:
        """
        the numeric value (read-only)
        """
class Client:
    """
    This class represents a local client and provides access to meta-information and connected remote servers
    """
    def __init__(self, tick_rate_ms: int = 100, command_timeout_ms: int = 10000, transport_security: TransportSecurity | None = None) -> None:
        """
        create a c104 communication client

        Parameters
        ----------
        tick_rate_ms : int
            client thread update interval
        command_timeout_ms : int
            time to wait for a command response
        transport_security : c104.TransportSecurity, optional
            TLS configuration object

        Raises
        ------
        ValueError
            tick_rate_ms is below 50
        TypeError
            a number is negative

        Example
        -------
        >>> my_client = c104.Client(tick_rate_ms=100, command_timeout_ms=10000)
        """
    def add_connection(self, ip: str, port: int = 2404, init: Init = Init.ALL, local_ip: str | None = None, local_port: int = 0) -> Connection | None:
        """
        add a remote server connection to this client and return the connection object

        Parameters
        ----------
        ip: str
            remote terminal units ip address
        port: int
            remote terminal units port
        init: c104.Init
            communication initiation commands
        local_ip: str, optional
            local IPv4 address the connection binds to before connecting, None: chosen by the operating system
        local_port: int
            local TCP port the connection binds to, 0: chosen by the operating system; a fixed port can delay reconnects
            while the operating system keeps the previous connection in TIME_WAIT

        Returns
        -------
        c104.Connection, optional
            connection object, if added, else None

        Raises
        ------
        ValueError
            ip, port, local_ip or local_port are invalid

        Example
        -------
        >>> con = my_client.add_connection(ip="192.168.50.3", port=2406, init=c104.Init.ALL)
        >>> backup = my_client.add_connection(ip="192.168.51.3", port=2406, local_ip="192.168.51.10")
        """
    def disconnect_all(self) -> None:
        """
        close all connections

        Called from a callback, the call returns at once and the connections are closed afterwards.

        Example
        -------
        >>> my_client.disconnect_all()
        """
    def get_connection(self, ip: str = "", port: int = 2404, common_address: int = 0) -> Connection | None:
        """
        get a connection (either by ip and port or by common_address)

        Parameters
        ----------
        ip: str, optional
            remote terminal units ip address
        port: int, optional
            remote terminal units port
        common_address: int, optional
            common address (value between 1 and 65534)

        Returns
        -------
        c104.Connection, optional
            connection object, if found else None

        Raises
        ------
        ValueError
            neither or both of ip and common_address are given

        Example
        -------
        >>> conA = my_client.get_connection(ip="192.168.50.3")
        >>> conB = my_client.get_connection(ip="192.168.50.3", port=2406)
        >>> conC = my_client.get_connection(common_address=4711)
        """
    def on_new_point(self, callable: collections.abc.Callable[[Client, Station, int, Type], None]) -> None:
        """
        set python callback that will be executed on incoming messages from unknown point

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Client, c104.Station, int, c104.Type], None]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        client: c104.Client
            client instance
        station: c104.Station
            station reporting point
        io_address: int
            point information object address (value between 0 and 16777215)
        point_type: c104.Type
            point information type

        Callable Returns
        ----------------
        None

        The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
        response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
        **Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
        **Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
        thread after the call returned.

        Example
        -------
        >>> def cl_on_new_point(client: c104.Client, station: c104.Station, io_address: int, point_type: c104.Type) -> None:
        >>>     print("NEW POINT: {1} with IOA {0} | CLIENT OA {2}".format(io_address, point_type, client.originator_address))
        >>>     point = station.add_point(io_address=io_address, info=c104.Information.from_type(point_type))
        >>>
        >>> my_client.on_new_point(callable=cl_on_new_point)
        """
    def on_new_station(self, callable: collections.abc.Callable[[Client, Connection, int], None]) -> None:
        """
        set python callback that will be executed on incoming messages from unknown station

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Client, c104.Connection, int], None]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        --------------------
        client: c104.Client
            client instance
        connection: c104.Connection
            connection reporting station
        common_address: int
            station common address as received; 0 is invalid and cannot be added

        Callable Returns
        -----------------
        None

        The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
        response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
        **Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
        **Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
        thread after the call returned.

        Example
        -------
        >>> def cl_on_new_station(client: c104.Client, connection: c104.Connection, common_address: int) -> None:
        >>>     print("NEW STATION {0} | CLIENT OA {1}".format(common_address, client.originator_address))
        >>>     connection.add_station(common_address=common_address)
        >>>
        >>> my_client.on_new_station(callable=cl_on_new_station)
        """
    def on_station_initialized(self, callable: collections.abc.Callable[[Client, Station, Coi], None]) -> None:
        """
        set python callback that will be executed on incoming end-of-initialization messages from stations

        The cause is a c104.Coi, or an int for values without a name (reserved values and bit 8, initialization after a change of local parameters).

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Client, c104.Station, c104.Coi], None]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        --------------------
        client: c104.Client
            client instance
        station: c104.Station
            reporting station
        cause: c104.Coi
            what caused the (re-)initialization procedure

        Callable Returns
        -----------------
        None

        The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
        response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
        **Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
        **Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
        thread after the call returned.

        Example
        -------
        >>> def cl_on_station_initialized(client: c104.Client, station: c104.Station, cause: c104.Coi) -> None:
        >>>     print("STATION {0} INITIALIZED due to {1} | CLIENT OA {2}".format(station.common_address, cause, client.originator_address))
        >>>
        >>> my_client.on_station_initialized(callable=cl_on_station_initialized)
        """
    def reconnect_all(self) -> None:
        """
        close and reopen all connections

        Called from a callback, the call returns at once and the connections are closed and opened afterwards.

        Example
        -------
        >>> my_client.reconnect_all()
        """
    def add_redundancy_group(self, connections: list[Connection]) -> None:
        """
        form a redundancy group of connections to the same process image of a server (IEC 60870-5-104 clause 10), only while the client is stopped

        Exactly one connection of the group is started and carries user data; the others are opened as well, stay stopped and are supervised with test frames. When the started connection closes (connection loss, or t1 expired) the next open connection of the group is started and runs its Init procedure, an interrogation for Init.ALL and Init.INTERROGATION. A connection that reopens stays stopped: there is no automatic switch-back. Connection.activate() switches over manually.

        Parameters
        ----------
        connections: list[c104.Connection]
            at least two closed connections of this client that are in no group yet and do not use Init.MUTED; their order decides which connection takes over next

        Returns
        -------
        None

        Raises
        ------
        ValueError
            fewer than two connections, a connection of another client, listed twice, already in a group, Init.MUTED or not closed
        RuntimeError
            the client is running

        Example
        -------
        >>> primary = my_client.add_connection(ip="192.168.50.3", port=2404, init=c104.Init.ALL)
        >>> backup = my_client.add_connection(ip="192.168.51.3", port=2404, init=c104.Init.ALL)
        >>> my_client.add_redundancy_group(connections=[primary, backup])
        >>> my_client.start()
        """
    @property
    def redundancy_groups(self) -> list[tuple[Connection, ...]]:
        """
        the redundancy groups of this client (read-only)
        """
    def remove_connection(self, ip: str, port: int = 2404) -> bool:
        """
        close and remove an existing remote server connection from this client

        A removed connection cannot be connected again, add a new connection instead. Called from a callback, the call returns
        at once and the connection is closed afterwards.

        Parameters
        ----------
        ip: str
            remote terminal units ip address
        port: int
            remote terminal units port

        Returns
        -------
        bool
            True if the connection was successfully removed, otherwise False.

        Example
        -------
        >>> my_client.remove_connection(ip="192.168.50.3", port=2406)
        """
    def start(self) -> None:
        """
        start client and connect all connections

        Example
        -------
        >>> my_client.start()
        """
    def stop(self) -> None:
        """
        disconnect all connections and stop client

        Raises
        ------
        RuntimeError
            if called from a callback, of this client or of another object: stop() waits for threads, and a callback must not wait

        Example
        -------
        >>> my_client.stop()
        """
    @property
    def active_connection_count(self) -> int:
        """
        get number of active (open and not muted) connections to servers
        """
    @property
    def connections(self) -> tuple[Connection, ...]:
        """
        all remote terminal unit (server) Connection objects
        """
    @property
    def has_active_connections(self) -> bool:
        """
        test if the client has active (open and not muted) connections to servers
        """
    @property
    def has_connections(self) -> bool:
        """
        test if the client has at least one remote server connection
        """
    @property
    def has_open_connections(self) -> bool:
        """
        test if the client has open connections to servers
        """
    @property
    def is_running(self) -> bool:
        """
        test if the client is running
        """
    @property
    def open_connection_count(self) -> int:
        """
        represents the number of open connections to servers
        """
    @property
    def originator_address(self) -> int:
        """
        originator address of this client (0-255)
        """
    @originator_address.setter
    def originator_address(self, value: int) -> None:
        """
        assign the originator address of this client (0-255)

        Parameters
        ----------
        value: int
            new originator address of this client (0-255)

        Returns
        -------
        None

        Raises
        ------
        ValueError
            not a valid originator address
        """
    @property
    def tick_rate_ms(self) -> int:
        """
        the client's tick rate in milliseconds
        """
    @property
    def command_timeout_ms(self) -> int:
        """
        how long a connection of this client waits for the answer to a command, in milliseconds, fixed at construction (read-only)
        """
class Coi:
    """
    This enum contains all valid IEC60870 cause of initialization values.
    """
    LOCAL_MANUAL_RESET: typing.ClassVar[Coi]
    LOCAL_POWER_ON: typing.ClassVar[Coi]
    REMOTE_RESET: typing.ClassVar[Coi]
    __members__: typing.ClassVar[dict[str, Coi]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
class CommandMode:
    """
    This enum contains all command transmission modes a client may use to send commands.
    """
    DIRECT: typing.ClassVar[CommandMode]
    SELECT_AND_EXECUTE: typing.ClassVar[CommandMode]
    __members__: typing.ClassVar[dict[str, CommandMode]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
class Connection:
    """
    This class represents connections from a client to a remote server and provides access to meta-information and containing stations
    """
    def add_station(self, common_address: int) -> Station | None:
        """
        add a station to this connection and return the station object

        Parameters
        ----------
        common_address: int
            station common address (value between 1 and 65534)

        Returns
        -------
        c104.Station, optional
            station object, if station was added, else None (a station with this common address exists)

        Raises
        ------
        ValueError
            common address 0 (not used) or 65535 (global address)

        Example
        -------
        >>> station_1 = my_connection.add_station(common_address=15)
        """
    def clock_sync(self, common_address: int, wait_for_response: bool = True, date_time: DateTime | datetime.datetime | None = None) -> bool:
        """
        send a clock synchronization command to the remote terminal unit (server)

        The time is expressed in the timezone of the station (Station.timezone_offset, Station.daylight_saving_time) and encoded
        with its options; for the global common address or an unknown station it is sent as UTC.

        Parameters
        ----------
        common_address: int
            station common address (1 to 65534; 65535 addresses all stations)
        wait_for_response: bool
            block call until command success or failure response received? In a callback only False is possible (RuntimeError otherwise); in a callback of a connection the command is then sent after the callback returned.
        date_time: c104.DateTime | datetime.datetime, optional
            time to send; the client's current OS time (taken when the command is sent) if None. A naive datetime is local time.

        Returns
        -------
        bool
            True, if the command was sent (and confirmed positively if wait_for_response), False otherwise

        Raises
        ------
        ValueError
            date_time cannot be represented as CP56Time2a (years 2000 to 2099 in the station's timezone)
        RuntimeError
            wait_for_response is True in a callback, or the same command is waiting for its response in another thread

        Example
        -------
        >>> if not my_connection.clock_sync(common_address=47):
        >>>     raise ValueError("Cannot send clock sync command")
        """
    def connect(self) -> None:
        """
        initiate connection to remote terminal unit (server) in a background thread (non-blocking)

        Raises
        ------
        RuntimeError
            the connection was removed from its client

        Example
        -------
        >>> my_connection.connect()
        """
    def counter_interrogation(self, common_address: int, cause: Cot = Cot.ACTIVATION, qualifier: Rqt = Rqt.GENERAL, freeze: Frz = Frz.READ, wait_for_response: bool = True) -> bool:
        """
        send a counter interrogation command to the remote terminal unit (server)

        Parameters
        ----------
        common_address: int
            station common address (1 to 65534; 65535 addresses all stations)
        cause: c104.Cot
            cause of transmission
        qualifier: c104.Rqt
            what counters are addressed
        freeze: c104.Frz
            counter behaviour
        wait_for_response: bool
            block call until command success or failure response received? In a callback only False is possible (RuntimeError otherwise); in a callback of a connection the command is then sent after the callback returned.

        Returns
        -------
        bool
            True if the command was sent and, with wait_for_response, confirmed positively and terminated; False if the connection is not started, the server refused or the response timed out

        Raises
        ------
        RuntimeError
            wait_for_response is True in a callback, or the same command is waiting for its response in another thread

        Example
        -------
        >>> if not my_connection.counter_interrogation(common_address=47, cause=c104.Cot.ACTIVATION, qualifier=c104.Rqt.GENERAL, freeze=c104.Frz.COUNTER_RESET):
        >>>     raise ValueError("Cannot send counter interrogation command")
        """
    def disconnect(self) -> None:
        """
        close connection to remote terminal unit (server)

        Called from a callback, the call returns at once and the connection is closed afterwards.

        Example
        -------
        >>> my_connection.disconnect()
        """
    def get_station(self, common_address: int) -> Station | None:
        """
        get a station object via common address

        Parameters
        ----------
        common_address: int
            station common address (value between 1 and 65534)

        Returns
        -------
        c104.Station, optional
            station object, if found, else None

        Example
        -------
        >>> station_14 = my_connection.get_station(common_address=14)
        """
    def interrogation(self, common_address: int, cause: Cot = Cot.ACTIVATION, qualifier: Qoi = Qoi.STATION, wait_for_response: bool = True) -> bool:
        """
        send an interrogation command to the remote terminal unit (server)

        Parameters
        ----------
        common_address: int
            station common address (1 to 65534; 65535 addresses all stations)
        cause: c104.Cot
            cause of transmission
        qualifier: c104.Qoi
            qualifier of interrogation
        wait_for_response: bool
            block call until command success or failure response received? In a callback only False is possible (RuntimeError otherwise); in a callback of a connection the command is then sent after the callback returned.

        Returns
        -------
        bool
            True if the command was sent and, with wait_for_response, confirmed positively and terminated; False if the connection is not started, the server refused or the response timed out

        Raises
        ------
        ValueError
            qualifier is invalid
        RuntimeError
            wait_for_response is True in a callback, or the same command is waiting for its response in another thread

        Example
        -------
        >>> if not my_connection.interrogation(common_address=47, cause=c104.Cot.ACTIVATION, qualifier=c104.Qoi.STATION):
        >>>     raise ValueError("Cannot send interrogation command")
        """
    def mute(self) -> bool:
        """
        tell the remote terminal unit (server) that this connection is muted, prohibit monitoring messages

        From this call on no user data is sent on this connection (IEC 60870-5-104 5.3): commands, interrogation, read, clock sync and
        test requests return False until **unmute()** was confirmed by the server.

        Returns
        -------
        bool
            True if the connection is open and the request (STOPDT) was sent, False otherwise; the confirmation is not awaited

        Example
        -------
        >>> if not my_connection.mute():
        >>>     raise ValueError("Cannot mute connection")
        """
    def on_receive_raw(self, callable: collections.abc.Callable[[Connection, bytes], None]) -> None:
        """
        set python callback that will be executed on incoming messages

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Connection, bytes], None]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        connection: c104.Connection
            connection instance
        data: bytes
            raw message bytes

        Callable Returns
        ----------------
        None

        The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
        response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
        **Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
        **Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
        thread after the call returned.

        Notifications are delivered in order by an internal thread. If the callable cannot keep up and 10000 notifications
        of the owning client are pending (on_receive_raw, on_send_raw, on_state_change, on_unexpected_message and on_file_directory of all its connections
        combined), further notifications are dropped and a warning is printed to stderr at most every 10 seconds.

        Example
        -------
        >>> def con_on_receive_raw(connection: c104.Connection, data: bytes) -> None:
        >>>     print("-->| {1} [{0}] | CON {2}:{3}".format(data.hex(), c104.explain_bytes(apdu=data), connection.ip, connection.port))
        >>>
        >>> my_connection.on_receive_raw(callable=con_on_receive_raw)
        """
    def on_receive_asdu(self, callable: collections.abc.Callable[[Connection, bytes], bool]) -> None:
        """
        set python callback that sees every received ASDU before the connection handles it

        The callable gets the octets of the ASDU, from the type identification to the last information object. If it returns
        True it claims the ASDU: no point is updated, no point callback and no **on_unexpected_message** is called, and a
        command that waits for this ASDU as its confirmation runs into its timeout. If it returns False, raises or returns
        anything else, the connection handles the ASDU as without callback.

        Frames without ASDU (S and U format) are not shown, see **on_receive_raw**.

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Connection, bytes], bool]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        connection: c104.Connection
            connection instance
        asdu: bytes
            octets of the ASDU

        Callable Returns
        ----------------
        bool
            True claims the ASDU, False leaves it to the connection

        The callable runs on the communication thread of the connection and blocks it until it returns: no further message
        of this connection is handled meanwhile. **Server.stop()**, **Client.stop()** and every call that waits for a response
        of the remote side raise a **RuntimeError** in a callable.

        Example
        -------
        >>> def con_on_receive_asdu(connection: c104.Connection, asdu: bytes) -> bool:
        >>>     print("-->| {0} | CON {1}:{2}".format(asdu.hex(), connection.ip, connection.port))
        >>>     return False
        >>>
        >>> my_connection.on_receive_asdu(callable=con_on_receive_asdu)
        """
    def send_asdu(self, asdu: bytes) -> bool:
        """
        send the octets of an ASDU as they are

        Only the length is checked. Type identification, number of objects, cause of transmission, addresses and the
        information objects are sent unchanged, valid or not: this is a tool for conformance and security tests and for
        gateways. The connection wraps the ASDU into an I frame and counts the sequence numbers. No answer is awaited.

        Called from a callback of a connection, the ASDU is sent after the callback returned and the return value only
        says that it is queued.

        Parameters
        ----------
        asdu: bytes
            octets of the ASDU, from the type identification on

        Returns
        -------
        bool
            True if the ASDU was sent; False if the connection is not open or the transmit window is full. On a muted connection the ASDU is sent, and the server may close the connection.

        Raises
        ------
        ValueError
            the length is below the ASDU header (6 octets with the standard address sizes) or above 249 octets

        Example
        -------
        >>> # station interrogation for common address 47
        >>> my_connection.send_asdu(asdu=bytes.fromhex("64 01 06 00 2f 00 00 00 00 14"))
        """
    def send_raw(self, frame: bytes) -> bool:
        """
        write octets to the socket of the connection as they are

        Nothing is checked and nothing is counted: start octet, length, control field and ASDU are the caller's business, and
        the octets may hold a part of an APDU or several of them. They pass through TLS if the connection uses it and are
        shown by **on_send_raw**. The connection only has to be open, also before the data transfer is started. This is a
        tool for conformance and security tests.

        Warning
        -------
        The connection does not count the frame. An I format frame leaves both sides with different sequence numbers, the
        server then closes the connection (wrong send sequence number) or does so once t1 expired for a frame the
        connection never acknowledges. Use **send_asdu** to send an ASDU within the sequence.

        Called from a callback of a connection, the octets are written after the callback returned and the return value
        only says that they are queued.

        Parameters
        ----------
        frame: bytes
            octets to write, 1 to 65535

        Returns
        -------
        bool
            True if all octets were written; False if the connection is not open

        Raises
        ------
        ValueError
            the frame is empty or longer than 65535 octets

        Example
        -------
        >>> # test frame activation (U format, TESTFR act)
        >>> my_connection.send_raw(frame=bytes.fromhex("68 04 43 00 00 00"))
        """
    def on_send_raw(self, callable: collections.abc.Callable[[Connection, bytes], None]) -> None:
        """
        set python callback that will be executed on outgoing message

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Connection, bytes], None]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        connection: c104.Connection
            connection instance
        data: bytes
            raw message bytes

        Callable Returns
        ----------------
        None

        The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
        response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
        **Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
        **Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
        thread after the call returned.

        Notifications are delivered in order by an internal thread. If the callable cannot keep up and 10000 notifications
        of the owning client are pending (on_receive_raw, on_send_raw, on_state_change, on_unexpected_message and on_file_directory of all its connections
        combined), further notifications are dropped and a warning is printed to stderr at most every 10 seconds.

        Example
        -------
        >>> def con_on_send_raw(connection: c104.Connection, data: bytes) -> None:
        >>>     print("<--| {1} [{0}] | CON {2}:{3}".format(data.hex(), c104.explain_bytes(apdu=data), connection.ip, connection.port))
        >>>
        >>> my_connection.on_send_raw(callable=con_on_send_raw)
        """
    def on_state_change(self, callable: collections.abc.Callable[[Connection, ConnectionState], None]) -> None:
        """
        set python callback that will be executed on connection state changes

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Connection, c104.ConnectionState], None]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        connection: c104.Connection
            connection instance
        state: c104.ConnectionState
            latest connection state

        Callable Returns
        ----------------
        None

        The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
        response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
        **Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
        **Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
        thread after the call returned.

        Example
        -------
        >>> def con_on_state_change(connection: c104.Connection, state: c104.ConnectionState) -> None:
        >>>     print("CON {0}:{1} STATE changed to {2}".format(connection.ip, connection.port, state))
        >>>
        >>> my_connection.on_state_change(callable=con_on_state_change)
        """
    def on_unexpected_message(self, callable: collections.abc.Callable[[Connection, IncomingMessage, Umc], None]) -> None:
        """
        set python callback that will be executed on unexpected incoming messages

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Connection, c104.IncomingMessage, c104.Umc], None]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        connection: c104.Connection
            connection instance
        message: c104.IncomingMessage
            incoming message
        cause: c104.Umc
            unexpected message cause

        Callable Returns
        ----------------
        None

        The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
        response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
        **Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
        **Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
        thread after the call returned.

        Notifications are delivered in order by an internal thread. If the callable cannot keep up and 10000 notifications
        of the owning client are pending (on_receive_raw, on_send_raw, on_state_change, on_unexpected_message and on_file_directory of all its connections
        combined), further notifications are dropped and a warning is printed to stderr at most every 10 seconds.

        Example
        -------
        >>> def con_on_unexpected_message(connection: c104.Connection, message: c104.IncomingMessage, cause: c104.Umc) -> None:
        >>>     print("->?| {1} from STATION CA {0}".format(message.common_address, cause))
        >>>
        >>> my_connection.on_unexpected_message(callable=con_on_unexpected_message)
        """
    def remove_station(self, common_address: int) -> bool:
        """
        removes an existing station from this connection

        Parameters
        ----------
        common_address: int
            station common address (value between 1 and 65534)

        Returns
        -------
        bool
            True if the station was successfully removed, otherwise False.

        Example
        -------
        >>> my_connection.remove_station(common_address=12)
        """
    def read_directory(self, common_address: int, io_address: int = 0, timeout_ms: int = 10000) -> tuple[FileInfo, ...]:
        """
        read the file directory of a station (F_SC_NA_1 with cause REQUEST, F_DR_TA_1, IEC 60870-5-101 7.4.11.1)

        Parameters
        ----------
        common_address: int
            station common address
        io_address: int
            information object address of the directory call
        timeout_ms: int
            supervision time of every step in milliseconds

        Returns
        -------
        tuple[c104.FileInfo, ...]
            the entries of the directory

        Raises
        ------
        c104.FileTransferError
            the server refused, a checksum failed, a limit was exceeded, the server aborted, the supervision time elapsed or the connection was lost; ``code`` holds the reason this client found (2 checksum failed, 3 unexpected service, 5 unexpected name of section) or 0 for every other reason, also when the server refused

        Example
        -------
        >>> for entry in my_connection.read_directory(common_address=47):
        >>>     print(entry.io_address, entry.name_of_file, entry.length)
        """
    def read_file(self, common_address: int, io_address: int, name_of_file: int, timeout_ms: int = 10000) -> list[bytes]:
        """
        read a file from the server (monitor direction, IEC 60870-5-101 7.4.11.2.6): select, call the file, call and acknowledge every section, acknowledge the file

        The module checks every section and the file against their checksums and requests a failed section once more before it aborts. A file longer than ``max_file_size`` is not read. The call blocks without holding the GIL; one file transfer per connection at a time.

        Parameters
        ----------
        common_address: int
            station common address
        io_address: int
            information object address of the file
        name_of_file: int
            name of file (1..65535)
        timeout_ms: int
            supervision time of every step in milliseconds

        Returns
        -------
        list[bytes]
            the sections of the file (empty for an empty file)

        Raises
        ------
        c104.FileTransferError
            the server refused, a checksum failed, a limit was exceeded, the server aborted, the supervision time elapsed or the connection was lost; ``code`` holds the reason this client found (2 checksum failed, 3 unexpected service, 5 unexpected name of section) or 0 for every other reason, also when the server refused

        Example
        -------
        >>> sections = my_connection.read_file(common_address=47, io_address=100, name_of_file=1)
        >>> data = b"".join(sections)
        """
    def write_file(self, common_address: int, io_address: int, name_of_file: int, sections: list[bytes] | bytes, timeout_ms: int = 10000) -> bool:
        """
        write a file to the server (control direction, IEC 60870-5-104 7.11): announce the file, send every section with its checksum, send the file checksum

        A section the server acknowledges negatively is sent once more before the transfer is aborted. The call blocks without holding the GIL; one file transfer per connection at a time.

        Parameters
        ----------
        common_address: int
            station common address
        io_address: int
            information object address of the file
        name_of_file: int
            name of file (1..65535)
        sections: list[bytes] | bytes
            the file as sections (at most 255, none empty, together at most 16777215 octets); bytes is one section, empty bytes an empty file
        timeout_ms: int
            supervision time of every step in milliseconds

        Returns
        -------
        bool
            True if the server acknowledged the file positively

        Raises
        ------
        ValueError
            more than 255 sections, an empty section or more than 16777215 octets
        c104.FileTransferError
            another file transfer of this connection runs

        Example
        -------
        >>> my_connection.write_file(common_address=47, io_address=100, name_of_file=1, sections=[b"first", b"second"])
        """
    def delete_file(self, common_address: int, io_address: int, name_of_file: int, timeout_ms: int = 10000) -> bool:
        """
        delete a file on the server (F_SC_NA_1 with SCQ 4, confirmed by file ready)

        Parameters
        ----------
        common_address: int
            station common address
        io_address: int
            information object address of the file
        name_of_file: int
            name of file (1..65535)
        timeout_ms: int
            supervision time in milliseconds

        Returns
        -------
        bool
            True if the server confirmed the deletion

        Raises
        ------
        c104.FileTransferError
            another file transfer of this connection is running

        Example
        -------
        >>> my_connection.delete_file(common_address=47, io_address=100, name_of_file=1)
        """
    def query_log(self, common_address: int, io_address: int, name_of_file: int, start: DateTime | datetime.datetime | None = None, stop: DateTime | datetime.datetime | None = None, timeout_ms: int = 10000) -> bool:
        """
        select the time range of an archive file (QueryLog, F_SC_NB_1, IEC 60870-5-104 8.9); read the file afterwards with read_file

        Parameters
        ----------
        common_address: int
            station common address
        io_address: int
            information object address of the file
        name_of_file: int
            name of file (1..65535)
        start: c104.DateTime | datetime.datetime, optional
            start of the range, None for the beginning
        stop: c104.DateTime | datetime.datetime, optional
            stop of the range, None for the end
        timeout_ms: int
            supervision time in milliseconds

        Returns
        -------
        bool
            True if the server confirmed the range

        Raises
        ------
        c104.FileTransferError
            another file transfer of this connection is running
        ValueError
            start or stop is outside of the years 2000 to 2099

        Example
        -------
        >>> if my_connection.query_log(common_address=47, io_address=100, name_of_file=3, start=yesterday):
        >>>     sections = my_connection.read_file(common_address=47, io_address=100, name_of_file=3)
        """
    def on_file_directory(self, callable: collections.abc.Callable[[Connection, Station, tuple[FileInfo, ...]], None]) -> None:
        """
        set python callback that receives a file directory the server sends spontaneously (F_DR_TA_1 with cause SPONTANEOUS, IEC 60870-5-101 7.4.11.1.2)

        The callable gets the whole directory: a directory that arrives in several messages (entries whose addresses are not
        consecutive do not share one) is collected and reported once, when its last entry arrived.

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Connection, c104.Station, tuple[c104.FileInfo, ...]], None]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        connection: c104.Connection
            connection instance
        station: c104.Station
            reporting station (directories of unknown stations are ignored)
        entries: tuple[c104.FileInfo, ...]
            all entries of the directory

        Callable Returns
        ----------------
        None

        Example
        -------
        >>> def con_on_file_directory(connection: c104.Connection, station: c104.Station, entries: tuple[c104.FileInfo, ...]) -> None:
        >>>     print(entries)
        >>>
        >>> my_connection.on_file_directory(callable=con_on_file_directory)
        """
    @property
    def max_file_size(self) -> int:
        """
        largest file in octets that read_file accepts, default 1048576 (1 MiB), 1..16777215. Raises ValueError outside the range.
        """
    @max_file_size.setter
    def max_file_size(self, value: int) -> None:
        ...
    def reset_process(self, common_address: int, qualifier: Qrp = Qrp.GENERAL_RESET, wait_for_response: bool = True) -> bool:
        """
        send a reset process command (C_RP_NA_1) to the remote terminal unit (server)

        After a positive confirmation of a general reset the server may close the connection and announce the reset with an end
        of initialization (c104.Coi.REMOTE_RESET) on the next connection (IEC 60870-5-104 7.1).

        Parameters
        ----------
        common_address: int
            station common address (1 to 65534; 65535 addresses all stations)
        qualifier: c104.Qrp
            kind of reset: GENERAL_RESET or RESET_PENDING_INFO_WITH_TIME_TAG (reset of pending information with time tag)
        wait_for_response: bool
            block call until command success or failure response (ACT_CON) received? In a callback only False is possible (RuntimeError otherwise); in a callback of a connection the command is then sent after the callback returned.

        Returns
        -------
        bool
            True, if the command was sent (and confirmed positively if wait_for_response), False otherwise

        Raises
        ------
        RuntimeError
            wait_for_response is True in a callback, or the same command is waiting for its response in another thread

        Example
        -------
        >>> if not my_connection.reset_process(common_address=47):
        >>>     raise ValueError("Cannot send reset process command")
        """
    def test(self, common_address: int, with_time: bool = True, wait_for_response: bool = True) -> bool:
        """
        send a test command to the remote terminal unit (server)
        the client's OS time is used

        Parameters
        ----------
        common_address: int
            station common address (1 to 65534)
        with_time: bool
            deprecated, must be True: the test command without time tag (C_TS_NA_1) is not part of IEC 60870-5-104
        wait_for_response: bool
            block call until command success or failure response received? In a callback only False is possible (RuntimeError otherwise); in a callback of a connection the command is then sent after the callback returned.

        Returns
        -------
        bool
            True, if the command was confirmed (or sent, without wait_for_response), False otherwise

        Raises
        ------
        ValueError
            if with_time is False
        RuntimeError
            wait_for_response is True in a callback, or the same command is waiting for its response in another thread

        Example
        -------
        >>> if not my_connection.test(common_address=47):
        >>>     raise ValueError("Cannot send test command")
        """
    def unmute(self) -> bool:
        """
        tell the remote terminal unit (server) that this connection is not muted, allow monitoring messages

        Returns
        -------
        bool
            True if the connection is open and the request (STARTDT) was sent, False otherwise; the confirmation is not awaited

        Example
        -------
        >>> if not my_connection.unmute():
        >>>     raise ValueError("Cannot unmute connection")
        """
    @property
    def await_activation_termination(self) -> bool:
        """
        Point.transmit() of a direct command waits for the activation termination (ACT_TERM) after the ACT_CON, default False as in v2. Select-and-execute commands always wait for it. IEC 60870-5-101 7.4.7 requires ACT_TERM for single, double and regulating step commands in both modes; not every server sends it in direct mode (c104 before 3.0 did not).
        """
    @await_activation_termination.setter
    def await_activation_termination(self, value: bool) -> None:
        ...
    @property
    def await_bitstring_termination(self) -> bool:
        """
        bitstring commands (C_BO) wait for the activation termination when await_activation_termination is True, default False.
        """
    @await_bitstring_termination.setter
    def await_bitstring_termination(self, value: bool) -> None:
        ...
    @property
    def await_setpoint_termination(self) -> bool:
        """
        set-point commands wait for the activation termination where commands wait for it (select-and-execute, or direct with await_activation_termination), default True. ACT_TERM is optional for set-points (IEC 60870-5-101 7.4.7).
        """
    @await_setpoint_termination.setter
    def await_setpoint_termination(self, value: bool) -> None:
        ...
    @property
    def accept_test_frames(self) -> bool:
        """
        received monitoring and parameter frames with the test bit (T = 1, IEC 60870-5-101 7.2.3) update the stored value of the point, default False. Point.on_receive is called for them in any case, with the point still holding its previous value unless this option is True; check message.is_test. Before c104 3.0 test frames updated the point like any other frame.
        """
    @accept_test_frames.setter
    def accept_test_frames(self, value: bool) -> None:
        ...
    @property
    def reinit_on_end_of_initialization(self) -> bool:
        """
        repeat the initialization procedure of this connection (init parameter: interrogation and/or clock synchronization) when a station reports the end of its initialization (M_EI_NA_1), default True (IEC 60870-5-101 7.4.5). Client.on_station_initialized is called first. Only started connections are re-initialized, and a burst of end of initialization messages queues one re-initialization at most. False restores the behaviour before c104 3.0: the callback only.
        """
    @reinit_on_end_of_initialization.setter
    def reinit_on_end_of_initialization(self, value: bool) -> None:
        ...
    @property
    def connected_at(self) -> datetime.datetime | None:
        """
        datetime of last connection opening, if connection is open
        """
    @property
    def disconnected_at(self) -> datetime.datetime | None:
        """
        datetime of last connection closing, if connection is closed; None if it is open or was never open
        """
    @property
    def has_stations(self) -> bool:
        """
        test if the remote server has at least one station
        """
    @property
    def ip(self) -> str:
        """
        remote terminal units (server) ip
        """
    @property
    def is_connected(self) -> bool:
        """
        test if the connection is opened
        """
    @property
    def local_ip(self) -> str | None:
        """
        local IPv4 address given to add_connection, None if the operating system chooses (read-only)
        """
    @property
    def local_port(self) -> int:
        """
        local TCP port given to add_connection, 0 if the operating system chooses (read-only)
        """
    @property
    def is_transmit_buffer_full(self) -> bool:
        """
        test if k I frames wait for their acknowledgement, so the next one cannot be sent now (IEC 60870-5-104 5.5); False while closed (read-only)
        """
    @property
    def is_started(self) -> bool:
        """
        test if the connection is open and started, i.e. STARTDT was confirmed and no STOPDT requested since (read-only)
        """
    @property
    def init(self) -> Init:
        """
        the commands this connection sends after it was started, as given to add_connection (read-only)
        """
    @property
    def redundancy_group(self) -> tuple[Connection, ...]:
        """
        the members of the redundancy group of this connection, empty outside a group (read-only)
        """
    def activate(self, timeout_ms: int = 10000) -> bool:
        """
        switch the redundancy group of this connection over to this connection (IEC 60870-5-104 10.2)

        Sends STOPDT on the started connection of the group and waits for its confirmation, then sends STARTDT on this connection and waits for STARTDT_CON. The Init procedure of this connection runs afterwards, in the background.

        Parameters
        ----------
        timeout_ms: int
            how long to wait for each confirmation in milliseconds

        Returns
        -------
        bool
            True if this connection is started

        Raises
        ------
        ValueError
            the connection is not in a redundancy group
        RuntimeError
            called in a callback, which must not wait; call it from another thread

        Example
        -------
        >>> if backup.activate():
        >>>     print("backup carries the data now")
        """
    @property
    def is_muted(self) -> bool:
        """
        test if the connection is muted
        """
    @property
    def originator_address(self) -> int:
        """
        originator address of this connection (0-255)
        """
    @originator_address.setter
    def originator_address(self, value: int) -> None:
        """
        assign an originator address for this connection

        Parameters
        ----------
        value: int
            new originator address (0-255)

        Returns
        -------
        None

        Raises
        ------
        ValueError
            not a valid originator address
        """
    @property
    def port(self) -> int:
        """
        remote terminal units (server) port
        """
    @property
    def protocol_parameters(self) -> ProtocolParameters:
        """
        read and update protocol parameters (writes are only allowed while the connection is closed)
        """
    @property
    def state(self) -> ConnectionState:
        """
        current connection state
        """
    @property
    def stations(self) -> tuple[Station, ...]:
        """
        all Station objects
        """
class ConnectionState:
    """
    This enum contains all link states for connection state machine behaviour.
    """
    CLOSED: typing.ClassVar[ConnectionState]
    CLOSED_AWAIT_OPEN: typing.ClassVar[ConnectionState]
    CLOSED_AWAIT_RECONNECT: typing.ClassVar[ConnectionState]
    OPEN: typing.ClassVar[ConnectionState]
    OPEN_AWAIT_CLOSED: typing.ClassVar[ConnectionState]
    OPEN_MUTED: typing.ClassVar[ConnectionState]
    __members__: typing.ClassVar[dict[str, ConnectionState]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
class Cot:
    """
    This enum contains all valid IEC60870 transmission cause identifiers to interpret message context.
    """
    ACTIVATION: typing.ClassVar[Cot]
    ACTIVATION_CON: typing.ClassVar[Cot]
    ACTIVATION_TERMINATION: typing.ClassVar[Cot]
    AUTHENTICATION: typing.ClassVar[Cot]
    BACKGROUND_SCAN: typing.ClassVar[Cot]
    DEACTIVATION: typing.ClassVar[Cot]
    DEACTIVATION_CON: typing.ClassVar[Cot]
    FILE_TRANSFER: typing.ClassVar[Cot]
    INITIALIZED: typing.ClassVar[Cot]
    INTERROGATED_BY_GROUP_1: typing.ClassVar[Cot]
    INTERROGATED_BY_GROUP_10: typing.ClassVar[Cot]
    INTERROGATED_BY_GROUP_11: typing.ClassVar[Cot]
    INTERROGATED_BY_GROUP_12: typing.ClassVar[Cot]
    INTERROGATED_BY_GROUP_13: typing.ClassVar[Cot]
    INTERROGATED_BY_GROUP_14: typing.ClassVar[Cot]
    INTERROGATED_BY_GROUP_15: typing.ClassVar[Cot]
    INTERROGATED_BY_GROUP_16: typing.ClassVar[Cot]
    INTERROGATED_BY_GROUP_2: typing.ClassVar[Cot]
    INTERROGATED_BY_GROUP_3: typing.ClassVar[Cot]
    INTERROGATED_BY_GROUP_4: typing.ClassVar[Cot]
    INTERROGATED_BY_GROUP_5: typing.ClassVar[Cot]
    INTERROGATED_BY_GROUP_6: typing.ClassVar[Cot]
    INTERROGATED_BY_GROUP_7: typing.ClassVar[Cot]
    INTERROGATED_BY_GROUP_8: typing.ClassVar[Cot]
    INTERROGATED_BY_GROUP_9: typing.ClassVar[Cot]
    INTERROGATED_BY_STATION: typing.ClassVar[Cot]
    MAINTENANCE_OF_AUTH_SESSION_KEY: typing.ClassVar[Cot]
    MAINTENANCE_OF_USER_ROLE_AND_UPDATE_KEY: typing.ClassVar[Cot]
    PERIODIC: typing.ClassVar[Cot]
    REQUEST: typing.ClassVar[Cot]
    REQUESTED_BY_GENERAL_COUNTER: typing.ClassVar[Cot]
    REQUESTED_BY_GROUP_1_COUNTER: typing.ClassVar[Cot]
    REQUESTED_BY_GROUP_2_COUNTER: typing.ClassVar[Cot]
    REQUESTED_BY_GROUP_3_COUNTER: typing.ClassVar[Cot]
    REQUESTED_BY_GROUP_4_COUNTER: typing.ClassVar[Cot]
    RETURN_INFO_LOCAL: typing.ClassVar[Cot]
    RETURN_INFO_REMOTE: typing.ClassVar[Cot]
    SPONTANEOUS: typing.ClassVar[Cot]
    UNKNOWN_CA: typing.ClassVar[Cot]
    UNKNOWN_COT: typing.ClassVar[Cot]
    UNKNOWN_IOA: typing.ClassVar[Cot]
    UNKNOWN_TYPE_ID: typing.ClassVar[Cot]
    __members__: typing.ClassVar[dict[str, Cot]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
class DateTime:
    """
    This class represents a CP56Time2a time tag: an instant in time with a timezone and the IEC 60870-5 time quality flags.

    Two DateTime values are equal if they denote the same instant and carry the same flags (substituted, invalid,
    daylight_saving_time); timezone_offset and readonly are not compared. A DateTime is never equal to an object of another
    type, including datetime.datetime. To compare with a datetime.datetime, wrap it: c104.DateTime(value) == point.recorded_at
    compares instant and flags, so a received time tag with the invalid flag set differs from the wrapped value. To compare
    only the instant, compare the value of both: c104.DateTime(value).value == point.recorded_at.value. value is always
    timezone-aware, comparing it with a naive datetime.datetime raises TypeError.
    """
    @staticmethod
    def now() -> DateTime:
        """
        current UTC time without flags

        Returns
        -------
        c104.DateTime
            the current time
        """
    def __eq__(self, other: object) -> bool:
        ...
    def __format__(self, spec: str) -> str:
        ...
    def __init__(self, value: datetime.datetime, substituted: bool = False, invalid: bool = False, daylight_saving_time: bool = False) -> None:
        """
        create a new time tag

        A naive datetime is interpreted as local time of this host (as in c104 v2) and gets timezone_offset 0. A timezone-aware datetime contributes its UTC offset as timezone_offset; a summer
        time part reported by its tzinfo sets daylight_saving_time. The instant never changes when the timezone changes, only the
        wall clock that is transmitted (CP56Time2a carries local wall-clock time).

        Parameters
        ----------
        value: datetime.datetime
            the instant, naive values are local time
        substituted: bool
            the time tag was not taken at the source but substituted by an intermediate device (RES1 bit)
        invalid: bool
            the clock was not synchronized, the time may be inaccurate (IV bit)
        daylight_saving_time: bool
            the wall clock includes summer time (SU bit)

        Raises
        ------
        ValueError
            the wall clock is outside the CP56Time2a range 2000..2099

        Example
        -------
        >>> import datetime
        >>> tag = c104.DateTime(datetime.datetime.now(datetime.timezone.utc), invalid=True)
        """
    def __ne__(self, other: object) -> bool:
        ...
    def __repr__(self) -> str:
        ...
    def __str__(self) -> str:
        ...
    @property
    def daylight_saving_time(self) -> bool:
        """
        the wall clock includes summer time (SU bit), raises ValueError if read-only
        """
    @daylight_saving_time.setter
    def daylight_saving_time(self, value: bool) -> None:
        ...
    @property
    def invalid(self) -> bool:
        """
        the time may be inaccurate (IV bit), raises ValueError if read-only
        """
    @invalid.setter
    def invalid(self, value: bool) -> None:
        ...
    @property
    def readonly(self) -> bool:
        """
        True for time tags received from a peer, they cannot be modified
        """
    @property
    def substituted(self) -> bool:
        """
        the time tag was substituted by an intermediate device (RES1 bit), raises ValueError if read-only
        """
    @substituted.setter
    def substituted(self, value: bool) -> None:
        ...
    @property
    def timezone_offset(self) -> datetime.timedelta:
        """
        offset of the wall clock from UTC, without summer time
        """
    @property
    def value(self) -> datetime.datetime:
        """
        the instant as timezone-aware datetime in the timezone of this time tag
        """
class Debug:
    """
    This enum contains all valid debug bits to interpret and manipulate debug mode.
    """
    All: typing.ClassVar[Debug]
    Callback: typing.ClassVar[Debug]
    Client: typing.ClassVar[Debug]
    Connection: typing.ClassVar[Debug]
    Gil: typing.ClassVar[Debug]
    Message: typing.ClassVar[Debug]
    Point: typing.ClassVar[Debug]
    Server: typing.ClassVar[Debug]
    Station: typing.ClassVar[Debug]
    __members__: typing.ClassVar[dict[str, Debug]]
    def is_any(self) -> bool:
        """
        test if there are any bits set
        """
    def is_none(self) -> bool:
        """
        test if no bits are set
        """
    @property
    def value(self) -> int:
        """
        combined bits in integer representation
        """
    @property
    def name(self) -> str:
        ...
    def __init__(self, value: int = 0) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
    def __and__(self, other: Debug) -> Debug:
        ...
    def __or__(self, other: Debug) -> Debug:
        ...
    def __xor__(self, other: Debug) -> Debug:
        ...
    def __contains__(self, flag: Debug) -> bool:
        ...
class Double:
    """
    This enum contains all valid IEC60870 double point values to interpret and send double point information and commands.
    """
    INDETERMINATE: typing.ClassVar[Double]
    INTERMEDIATE: typing.ClassVar[Double]
    OFF: typing.ClassVar[Double]
    ON: typing.ClassVar[Double]
    __members__: typing.ClassVar[dict[str, Double]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
class DoubleCmd(Information):
    """
    This class represents all specific double command information
    """
    def __init__(self, state: Double, qualifier: Qoc | int = Qoc.NONE, recorded_at: DateTime | datetime.datetime | None = None) -> None:
        """
        create a double command

        Parameters
        ----------
        state: c104.Double
            Double command value, OFF or ON (INTERMEDIATE and INDETERMINATE raise ValueError, IEC 60870-5-101 7.2.6.16)
        qualifier: c104.Qoc | int
            Qualifier of command, 0..31 (4..31 are reserved)
        recorded_at: c104.DateTime | datetime.datetime, optional
            Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

        Example
        -------
        >>> double_cmd = c104.DoubleCmd(state=c104.Double.ON, qualifier=c104.Qoc.SHORT_PULSE, recorded_at=datetime.datetime.now(datetime.timezone.utc))
        """
    @property
    def qualifier(self) -> Qoc | int:
        """
        the command qualifier information, int for the reserved values 4..31
        """
    @property
    def quality(self) -> None:
        """
        This information does not contain quality information.
        """
    @property
    def state(self) -> Double:
        """
        the value
        """
    @property
    def value(self) -> Double:
        """
        references property ``state``

        The setter is available via point.value=xyz
        """
class DoubleInfo(Information):
    """
    This class represents all specific double point information
    """
    def __init__(self, state: Double, quality: Quality = Quality(), recorded_at: DateTime | datetime.datetime | None = None) -> None:
        """
        create double information

        Parameters
        ----------
        state: c104.Double
            Double point status value
        quality: c104.Quality
            Quality information
        recorded_at: c104.DateTime | datetime.datetime, optional
            Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

        Example
        -------
        >>> double_info = c104.DoubleInfo(state=c104.Double.ON, quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
        """
    @property
    def quality(self) -> Quality:
        """
        the quality

        The setter is available via point.quality=xyz
        """
    @property
    def state(self) -> Double:
        """
        the value
        """
    @property
    def value(self) -> Double:
        """
        references property ``state``

        The setter is available via point.value=xyz
        """
class EventState:
    """
    This enum contains all valid IEC60870 event states to interpret and send event messages.
    """
    INDETERMINATE: typing.ClassVar[EventState]
    INTERMEDIATE: typing.ClassVar[EventState]
    OFF: typing.ClassVar[EventState]
    ON: typing.ClassVar[EventState]
    __members__: typing.ClassVar[dict[str, EventState]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
class Frz:
    """
    This enum contains all valid IEC60870 freeze behaviour for a counter interrogation command.
    """
    READ: typing.ClassVar[Frz]
    FREEZE_WITHOUT_RESET: typing.ClassVar[Frz]
    FREEZE_WITH_RESET: typing.ClassVar[Frz]
    COUNTER_RESET: typing.ClassVar[Frz]
    __members__: typing.ClassVar[dict[str, Frz]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
class IncomingMessage:
    """
    This class represents incoming messages and provides access to structured properties interpreted from incoming messages
    """
    def confirm(self, negative: bool = False) -> bool:
        """
        answer a command with its confirmation, sent to the sender of the command only

        For a command whose **Point.on_receive** returned ``c104.ResponseState.NONE``: the server sent no confirmation, the
        application sends it now or later, from any thread. The confirmation mirrors the command (type, addresses,
        originator address, test flag, information) with cause ACTIVATION_CON, or DEACTIVATION_CON for a deactivation.

        Parameters
        ----------
        negative: bool
            confirm negatively (P/N bit): the command is refused

        Returns
        -------
        bool
            True if the confirmation was queued; False if the server is not running or the sender is no longer connected

        Raises
        ------
        ValueError
            the message was not received by a server, or its cause is neither ACTIVATION nor DEACTIVATION

        Example
        -------
        >>> def on_command(point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState:
        >>>     pending.put(message)  # answered by a worker thread: message.confirm(), then message.terminate()
        >>>     return c104.ResponseState.NONE
        """
    def terminate(self) -> bool:
        """
        end a command with its activation termination (ACT_TERM), sent to the sender of the command only

        Sent by the application after a positive **confirm()** and after the return information, if the command procedure
        of the type ends with a termination.

        Returns
        -------
        bool
            True if the termination was queued; False if the server is not running or the sender is no longer connected

        Raises
        ------
        ValueError
            the message was not received by a server, or its cause is not ACTIVATION

        Example
        -------
        >>> if message.confirm():
        >>>     message.terminate()
        """
    @property
    def peer(self) -> Peer | None:
        """
        the connection a server received the message from, None on a client (read-only)
        """
    def first(self) -> None:
        """
        reset message information element pointer to first position

        Returns
        -------
        None
        """
    def next(self) -> bool:
        """
        move message information element pointer to next position, starting by first one

        Returns
        -------
        bool
            True, if another information element exists, otherwise False

        Messages passed to callbacks are independent copies: moving their element pointer does not affect message processing.
        """
    @property
    def common_address(self) -> int:
        """
        common address (1-65534)
        """
    @property
    def cot(self) -> Cot:
        """
        cause of transmission
        """
    @property
    def info(self) -> Information:
        """
        value
        """
    @property
    def io_address(self) -> int:
        """
        information object address (0-16777215)
        """
    @property
    def is_negative(self) -> bool:
        """
        test if the negative flag is set
        """
    @property
    def is_select_command(self) -> bool:
        """
        test if the message is a point command and has the select flag set
        """
    @property
    def is_sequence(self) -> bool:
        """
        test if the sequence flag is set
        """
    @property
    def is_test(self) -> bool:
        """
        test if the test flag is set
        """
    @property
    def number_of_object(self) -> int:
        """
        represents the number of information objects

        Deprecated: This property is deprecated, still works in version 3 and will be removed in a later version.
        Use ``number_of_objects`` instead.
        """
    @property
    def number_of_objects(self) -> int:
        """
        represents the number of information objects contained in this message
        """
    @property
    def originator_address(self) -> int:
        """
        originator address (0-255)
        """
    @property
    def raw(self) -> bytes:
        """
        the message as APDU: start octet, length, control field filled with zeros, ASDU
        """
    @property
    def raw_explain(self) -> str:
        """
        ASDU message bytes explained
        """
    @property
    def type(self) -> Type:
        """
        IEC60870 message type identifier
        """
class InfoCategory:
    """
    This enum contains the categories of the information classes.
    """
    COMMAND: typing.ClassVar[InfoCategory]
    GENERIC: typing.ClassVar[InfoCategory]
    MONITORING_COUNTER: typing.ClassVar[InfoCategory]
    MONITORING_EVENT: typing.ClassVar[InfoCategory]
    MONITORING_STATUS: typing.ClassVar[InfoCategory]
    PARAMETER: typing.ClassVar[InfoCategory]
    __members__: typing.ClassVar[dict[str, InfoCategory]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
class FileTransferError(RuntimeError):
    """
    A file transfer failed. The attribute ``code`` holds the reason this client found (2 checksum failed, 3 unexpected service, 5 unexpected name of section) or 0 for every other reason, also when the server refused.
    """
    code: int
class FileInfo:
    """
    This class represents an entry of a file directory (file or subdirectory)
    """
    def __init__(self, io_address: int, name_of_file: int, length: int = 0, created_at: DateTime | datetime.datetime | None = None, is_directory: bool = False, status: int = 0) -> None:
        """
        create an entry of a file directory (F_DR_TA_1, IEC 60870-5-101 7.3.6.7)

        Parameters
        ----------
        io_address: int
            information object address of the file
        name_of_file: int
            name of file, 1..65535 (1 transparent, 2 disturbance data, 3 sequences of events, 4 sequences of recorded analogue values, 128..255 private)
        length: int
            length of the file in octets, 0..16777215
        created_at: c104.DateTime | datetime.datetime, optional
            time of creation, None: now
        is_directory: bool
            the name defines a subdirectory (FOR bit)
        status: int
            status of file, 0..31 (passed through)

        Raises
        ------
        ValueError
            a value is out of range
        TypeError
            a value is negative, name_of_file is above 65535 or status is above 255

        Example
        -------
        >>> entry = c104.FileInfo(io_address=100, name_of_file=1, length=1234)
        """
    def __repr__(self) -> str:
        ...
    @property
    def created_at(self) -> DateTime | None:
        """
        time of creation, None: now
        """
    @property
    def io_address(self) -> int:
        """
        information object address
        """
    @property
    def is_directory(self) -> bool:
        """
        the name defines a subdirectory
        """
    @property
    def length(self) -> int:
        """
        length of the file in octets
        """
    @property
    def name_of_file(self) -> int:
        """
        name of file
        """
    @property
    def status(self) -> int:
        """
        status of file, 0..31
        """
class Information:
    """
    This class represents all specialized kinds of information a specific point may have
    """
    @staticmethod
    def from_type(type: Type) -> Information:
        """
        create the default information of a point type

        Information of a type with time tag has ``recorded_at`` set to now.

        Parameters
        ----------
        type: c104.Type
            point type identification

        Returns
        -------
        c104.Information
            a new information object of the matching class

        Raises
        ------
        ValueError
            the type does not describe a point

        Example
        -------
        >>> info = c104.Information.from_type(c104.Type.M_ME_TF_1)
        """
    def as_type(self, timestamp: bool) -> Type:
        """
        type identification of this information class with or without time tag

        Parameters
        ----------
        timestamp: bool
            the form with (True) or without (False) time tag

        Returns
        -------
        c104.Type
            the type identification

        Raises
        ------
        ValueError
            the class has no such form, e.g. protection events without time tag

        Example
        -------
        >>> c104.SingleInfo(on=True).as_type(timestamp=True)
        <Type.M_SP_TB_1: 30>
        """
    @property
    def category(self) -> InfoCategory:
        """
        category of the information class
        """
    @property
    def is_readonly(self) -> bool:
        """
        test if the information is read-only
        """
    @property
    def processed_at(self) -> DateTime:
        """
        timestamp of last local information processing
        """
    @property
    def quality(self) -> typing.Union[None, Quality, BinaryCounterQuality]:
        """
        the quality

        The setter is available via point.quality=xyz
        """
    @property
    def recorded_at(self) -> DateTime | None:
        """
        timestamp transported with the value itself including its time quality flags, or None
        """
    @property
    def value(self) -> None | bool | Double | Step | Int7 | Int16 | int | Byte32 | NormalizedFloat | float | EventState | StartEvents | OutputCircuits | PackedSingle:
        """
        the mapped primary information value property

        The setter is available via point.value=xyz
        """
class Init:
    """
    This enum contains all connection init command options. Everytime the connection is established the client will behave as follows:
    """
    ALL: typing.ClassVar[Init]
    CLOCK_SYNC: typing.ClassVar[Init]
    INTERROGATION: typing.ClassVar[Init]
    MUTED: typing.ClassVar[Init]
    NONE: typing.ClassVar[Init]
    __members__: typing.ClassVar[dict[str, Init]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
class Int16:
    def __init__(self, value: int, /) -> None:
        """
        create an instance from an integer

        Parameters
        ----------
        value: int
            the value

        Raises
        ------
        OverflowError
            value is outside the range of this class
        TypeError
            value is not an integer or exceeds 32 bit
        """
    @property
    def max(self) -> int:
        """
        maximum value
        """
    @property
    def min(self) -> int:
        """
        minimum value
        """
    @property
    def value(self) -> int:
        """
        the numeric value (read-only)
        """
    def __eq__(self, other: object) -> bool:
        ...
    def __ne__(self, other: object) -> bool:
        ...
    def __hash__(self) -> int:
        ...
    def __add__(self, other: Int16 | int) -> int:
        ...
    def __sub__(self, other: Int16 | int) -> int:
        ...
    def __mul__(self, other: Int16 | int) -> int:
        ...
    def __truediv__(self, other: Int16 | int) -> int:
        ...
    def __iadd__(self, other: Int16 | int) -> Int16:
        ...
    def __isub__(self, other: Int16 | int) -> Int16:
        ...
    def __imul__(self, other: Int16 | int) -> Int16:
        ...
    def __itruediv__(self, other: Int16 | int) -> Int16:
        ...
    def __lt__(self, other: Int16 | int) -> bool:
        ...
    def __le__(self, other: Int16 | int) -> bool:
        ...
    def __gt__(self, other: Int16 | int) -> bool:
        ...
    def __ge__(self, other: Int16 | int) -> bool:
        ...
    def __int__(self) -> int:
        ...
    def __float__(self) -> float:
        ...
class Int7:
    def __init__(self, value: int, /) -> None:
        """
        create an instance from an integer

        Parameters
        ----------
        value: int
            the value

        Raises
        ------
        OverflowError
            value is outside the range of this class
        TypeError
            value is not an integer or exceeds 32 bit
        """
    @property
    def max(self) -> int:
        """
        maximum value
        """
    @property
    def min(self) -> int:
        """
        minimum value
        """
    @property
    def value(self) -> int:
        """
        the numeric value (read-only)
        """
    def __eq__(self, other: object) -> bool:
        ...
    def __ne__(self, other: object) -> bool:
        ...
    def __hash__(self) -> int:
        ...
    def __add__(self, other: Int7 | int) -> int:
        ...
    def __sub__(self, other: Int7 | int) -> int:
        ...
    def __mul__(self, other: Int7 | int) -> int:
        ...
    def __truediv__(self, other: Int7 | int) -> int:
        ...
    def __iadd__(self, other: Int7 | int) -> Int7:
        ...
    def __isub__(self, other: Int7 | int) -> Int7:
        ...
    def __imul__(self, other: Int7 | int) -> Int7:
        ...
    def __itruediv__(self, other: Int7 | int) -> Int7:
        ...
    def __lt__(self, other: Int7 | int) -> bool:
        ...
    def __le__(self, other: Int7 | int) -> bool:
        ...
    def __gt__(self, other: Int7 | int) -> bool:
        ...
    def __ge__(self, other: Int7 | int) -> bool:
        ...
    def __int__(self) -> int:
        ...
    def __float__(self) -> float:
        ...
class Kpa:
    """
    This enum contains the kinds of parameter of measured values (IEC 60870-5-101 7.2.6.24).
    """
    HIGH_LIMIT: typing.ClassVar[Kpa]
    LOW_LIMIT: typing.ClassVar[Kpa]
    NOT_USED: typing.ClassVar[Kpa]
    SMOOTHING_FACTOR: typing.ClassVar[Kpa]
    THRESHOLD: typing.ClassVar[Kpa]
    __members__: typing.ClassVar[dict[str, Kpa]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
class NormalizedParameter(Information):
    """
    This class represents a parameter of measured values, normalized value (P_ME_NA_1)
    """
    def __init__(self, value: NormalizedFloat | float, kind: Kpa) -> None:
        """
        create a parameter of measured values, normalized value (P_ME_NA_1) (IEC 60870-5-101 7.3.5)

        A server answers a parameter activation with the value in operation; a parameter has no time tag and no quality.

        Parameters
        ----------
        value: c104.NormalizedFloat
            Parameter value [-1.f, 1.f]
        kind: c104.Kpa
            Kind of parameter: THRESHOLD, SMOOTHING_FACTOR, LOW_LIMIT or HIGH_LIMIT

        Raises
        ------
        ValueError
            kind is NOT_USED or undefined

        Example
        -------
        >>> parameter = c104.NormalizedParameter(value=c104.NormalizedFloat(0.25), kind=c104.Kpa.THRESHOLD)
        """
    @property
    def kind(self) -> Kpa:
        """
        the kind of parameter
        """
    @property
    def quality(self) -> None:
        """
        This information does not contain quality information.
        """
    @property
    def value(self) -> NormalizedFloat:
        """
        the parameter value

        The setter is available via point.value=xyz
        """
class ScaledParameter(Information):
    """
    This class represents a parameter of measured values, scaled value (P_ME_NB_1)
    """
    def __init__(self, value: Int16 | int, kind: Kpa) -> None:
        """
        create a parameter of measured values, scaled value (P_ME_NB_1) (IEC 60870-5-101 7.3.5)

        A server answers a parameter activation with the value in operation; a parameter has no time tag and no quality.

        Parameters
        ----------
        value: c104.Int16
            Parameter value [-32768, 32767]
        kind: c104.Kpa
            Kind of parameter: THRESHOLD, SMOOTHING_FACTOR, LOW_LIMIT or HIGH_LIMIT

        Raises
        ------
        ValueError
            kind is NOT_USED or undefined

        Example
        -------
        >>> parameter = c104.ScaledParameter(value=c104.Int16(100), kind=c104.Kpa.THRESHOLD)
        """
    @property
    def kind(self) -> Kpa:
        """
        the kind of parameter
        """
    @property
    def quality(self) -> None:
        """
        This information does not contain quality information.
        """
    @property
    def value(self) -> Int16:
        """
        the parameter value

        The setter is available via point.value=xyz
        """
class ShortParameter(Information):
    """
    This class represents a parameter of measured values, short floating point value (P_ME_NC_1)
    """
    def __init__(self, value: float, kind: Kpa) -> None:
        """
        create a parameter of measured values, short floating point value (P_ME_NC_1) (IEC 60870-5-101 7.3.5)

        A server answers a parameter activation with the value in operation; a parameter has no time tag and no quality.

        Parameters
        ----------
        value: float
            Parameter value in 32-bit precision
        kind: c104.Kpa
            Kind of parameter: THRESHOLD, SMOOTHING_FACTOR, LOW_LIMIT or HIGH_LIMIT

        Raises
        ------
        ValueError
            kind is NOT_USED or undefined

        Example
        -------
        >>> parameter = c104.ShortParameter(value=0.5, kind=c104.Kpa.THRESHOLD)
        """
    @property
    def kind(self) -> Kpa:
        """
        the kind of parameter
        """
    @property
    def quality(self) -> None:
        """
        This information does not contain quality information.
        """
    @property
    def value(self) -> float:
        """
        the parameter value

        The setter is available via point.value=xyz
        """
class NormalizedCmd(Information):
    """
    This class represents all specific normalized set point command information
    """
    def __init__(self, target: NormalizedFloat | float, qualifier: UInt7 | int = UInt7(0), recorded_at: DateTime | datetime.datetime | None = None) -> None:
        """
        create a normalized set point command

        Parameters
        ----------
        target: c104.NormalizedFloat
            Target set-point value [-1.f, 1.f]
        qualifier: c104.UInt7
            Qualifier of set-point command
        recorded_at: c104.DateTime | datetime.datetime, optional
            Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

        Example
        -------
        >>> normalized_cmd = c104.NormalizedCmd(target=c104.NormalizedFloat(0.2345), qualifier=c104.UInt7(123), recorded_at=datetime.datetime.now(datetime.timezone.utc))
        """
    @property
    def qualifier(self) -> UInt7:
        """
        the command qualifier information
        """
    @property
    def quality(self) -> None:
        """
        This information does not contain quality information.
        """
    @property
    def target(self) -> NormalizedFloat:
        """
        the value
        """
    @property
    def value(self) -> NormalizedFloat:
        """
        references property ``target``

        The setter is available via point.value=xyz
        """
class NormalizedFloat:
    def __init__(self, value: int | float, /) -> None:
        """
        create a fixed-length float instance

        Parameters
        ----------
        value: int | float
            the value

        Raises
        ------
        OverflowError
            value is outside -1.0..1.0 or NaN
        """
    @property
    def max(self) -> float:
        """
        maximum value
        """
    @property
    def min(self) -> float:
        """
        minimum value
        """
    @property
    def value(self) -> float:
        """
        the numeric value (read-only)
        """
    @typing.overload
    def __add__(self, other: NormalizedFloat) -> NormalizedFloat:
        ...
    @typing.overload
    def __add__(self, other: int | float) -> float:
        ...
    @typing.overload
    def __sub__(self, other: NormalizedFloat) -> NormalizedFloat:
        ...
    @typing.overload
    def __sub__(self, other: int | float) -> float:
        ...
    @typing.overload
    def __mul__(self, other: NormalizedFloat) -> NormalizedFloat:
        ...
    @typing.overload
    def __mul__(self, other: int | float) -> float:
        ...
    @typing.overload
    def __truediv__(self, other: NormalizedFloat) -> NormalizedFloat:
        ...
    @typing.overload
    def __truediv__(self, other: int | float) -> float:
        ...
    def __eq__(self, other: object) -> bool:
        ...
    def __ne__(self, other: object) -> bool:
        ...
    def __hash__(self) -> int:
        ...
    def __iadd__(self, other: NormalizedFloat | int | float) -> NormalizedFloat:
        ...
    def __isub__(self, other: NormalizedFloat | int | float) -> NormalizedFloat:
        ...
    def __imul__(self, other: NormalizedFloat | int | float) -> NormalizedFloat:
        ...
    def __itruediv__(self, other: NormalizedFloat | int | float) -> NormalizedFloat:
        ...
    def __lt__(self, other: NormalizedFloat | int | float) -> bool:
        ...
    def __le__(self, other: NormalizedFloat | int | float) -> bool:
        ...
    def __gt__(self, other: NormalizedFloat | int | float) -> bool:
        ...
    def __ge__(self, other: NormalizedFloat | int | float) -> bool:
        ...
    def __int__(self) -> int:
        ...
    def __float__(self) -> float:
        ...
class NormalizedInfo(Information):
    """
    This class represents all specific normalized measurement point information
    """
    def __init__(self, actual: NormalizedFloat | float, quality: Quality = Quality(), recorded_at: DateTime | datetime.datetime | None = None) -> None:
        """
        create normalized measurement information

        Parameters
        ----------
        actual: c104.NormalizedFloat
            Actual measurement value [-1.f, 1.f]
        quality: c104.Quality
            Quality information
        recorded_at: c104.DateTime | datetime.datetime, optional
            Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

        Example
        -------
        >>> normalized_info = c104.NormalizedInfo(actual=c104.NormalizedFloat(0.2345), quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
        """
    @property
    def actual(self) -> NormalizedFloat:
        """
        the value
        """
    @property
    def quality(self) -> Quality:
        """
        the quality

        The setter is available via point.quality=xyz
        """
    @property
    def value(self) -> NormalizedFloat:
        """
        references property ``actual``

        The setter is available via point.value=xyz
        """
class NormalizedValueInfo(NormalizedInfo):
    """
    This class represents normalized measured values without quality descriptor (M_ME_ND_1). The quality is never transmitted and the type exists without time tag only.
    """
    def __init__(self, actual: NormalizedFloat | float) -> None:
        """
        create normalized measurement information without quality

        Parameters
        ----------
        actual: c104.NormalizedFloat | float
            Actual measurement value [-1.f, 1.f]

        Example
        -------
        >>> info = c104.NormalizedValueInfo(actual=0.25)
        """
class OutputCircuits:
    """
    This enum contains all Output Circuit bits to interpret and manipulate protection equipment messages.
    """
    General: typing.ClassVar[OutputCircuits]
    PhaseL1: typing.ClassVar[OutputCircuits]
    PhaseL2: typing.ClassVar[OutputCircuits]
    PhaseL3: typing.ClassVar[OutputCircuits]
    __members__: typing.ClassVar[dict[str, OutputCircuits]]
    def is_any(self) -> bool:
        """
        test if there are any bits set
        """
    def is_none(self) -> bool:
        """
        test if no bits are set
        """
    @property
    def value(self) -> int:
        """
        combined bits in integer representation
        """
    @property
    def name(self) -> str:
        ...
    def __init__(self, value: int = 0) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
    def __and__(self, other: OutputCircuits) -> OutputCircuits:
        ...
    def __or__(self, other: OutputCircuits) -> OutputCircuits:
        ...
    def __xor__(self, other: OutputCircuits) -> OutputCircuits:
        ...
    def __contains__(self, flag: OutputCircuits) -> bool:
        ...
class PackedSingle:
    """
    This enum contains all State bits to interpret and manipulate status with change detection messages.
    """
    I0: typing.ClassVar[PackedSingle]
    I1: typing.ClassVar[PackedSingle]
    I10: typing.ClassVar[PackedSingle]
    I11: typing.ClassVar[PackedSingle]
    I12: typing.ClassVar[PackedSingle]
    I13: typing.ClassVar[PackedSingle]
    I14: typing.ClassVar[PackedSingle]
    I15: typing.ClassVar[PackedSingle]
    I2: typing.ClassVar[PackedSingle]
    I3: typing.ClassVar[PackedSingle]
    I4: typing.ClassVar[PackedSingle]
    I5: typing.ClassVar[PackedSingle]
    I6: typing.ClassVar[PackedSingle]
    I7: typing.ClassVar[PackedSingle]
    I8: typing.ClassVar[PackedSingle]
    I9: typing.ClassVar[PackedSingle]
    __members__: typing.ClassVar[dict[str, PackedSingle]]
    def is_any(self) -> bool:
        """
        test if there are any bits set
        """
    def is_none(self) -> bool:
        """
        test if no bits are set
        """
    @property
    def value(self) -> int:
        """
        combined bits in integer representation
        """
    @property
    def name(self) -> str:
        ...
    def __init__(self, value: int = 0) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
    def __and__(self, other: PackedSingle) -> PackedSingle:
        ...
    def __or__(self, other: PackedSingle) -> PackedSingle:
        ...
    def __xor__(self, other: PackedSingle) -> PackedSingle:
        ...
    def __contains__(self, flag: PackedSingle) -> bool:
        ...
class Peer:
    """
    This class represents one open connection of a client to a server. The server creates it; it is passed to **Server.on_receive_asdu**, listed in **Server.peers** and accepted by **Server.send_asdu** and **Server.send_raw**. After the connection ended it stays readable, but nothing is sent through it anymore.
    """
    def __repr__(self) -> str:
        ...
    @property
    def ip(self) -> str:
        """
        ip address of the client (read-only)
        """
    @property
    def is_open(self) -> bool:
        """
        the connection is still open (read-only)
        """
    @property
    def port(self) -> int:
        """
        tcp port of the client (read-only)
        """
class Point:
    """
    This class represents command and measurement data point of a station and provides access to structured properties of points
    """
    def set_periodic_transmission(self, enabled: bool, wait_for_response: bool = True) -> bool:
        """
        activate or deactivate the periodic transmission (report_ms) of a state, measured value or counter point (IEC 60870-5-101 7.4.9, P_AC_NA_1 with QPA 3)

        A client-sided point sends the parameter activation with cause ACTIVATION or DEACTIVATION to the server. A server-sided point switches its own periodic transmission for all clients.

        Parameters
        ----------
        enabled: bool
            True activates, False deactivates the periodic transmission
        wait_for_response: bool
            client only: wait for the confirmation (ACT_CON or DEACT_CON)

        Returns
        -------
        bool
            True if the server confirmed positively (client) or the transmission was switched (server)

        Raises
        ------
        ValueError
            the point is no state, measured value or counter point, or the connection reference is invalid
        RuntimeError
            wait_for_response is True in a callback, or the same command is waiting for its response in another thread

        Example
        -------
        >>> cl_measurement_point.set_periodic_transmission(enabled=False)
        """
    def cancel_selection(self) -> bool:
        """
        cancel the selection of a client command point in SELECT_AND_EXECUTE mode: send the command with cause DEACTIVATION and wait for the DEACTIVATION_CON (IEC 60870-5-101 7.4.7)

        A server answers positively only if this connection holds a valid selection of the point; the selected command can then no longer be executed.

        Returns
        -------
        bool
            True if the server confirmed the cancel positively, False otherwise (no selection, foreign or expired selection, timeout)

        Raises
        ------
        ValueError
            the point is server-sided, no command point, not in SELECT_AND_EXECUTE mode, or the connection reference is invalid
        RuntimeError
            called in a callback, which blocks the thread that called it until the response; call it from another thread
        RuntimeError
            the same command is waiting for its response in another thread

        Example
        -------
        >>> cl_single_command_point.cancel_selection()
        """
    def freeze(self, reset: bool = False) -> None:
        """
        freeze a server-sided counter point locally: copy the running value to the frozen reading, which is transmitted from now on in counter interrogation responses and reports (IEC 60870-5-101 7.4.8)

        The sequence number is incremented, carry and adjusted flags are computed since the previous freeze. With ``transmit_on_freeze`` the frozen reading is sent to all clients with cause SPONTANEOUS (mode A), otherwise clients read it by counter interrogation (mode B).

        Parameters
        ----------
        reset: bool
            set the running value to 0 after the freeze

        Raises
        ------
        ValueError
            the point is no server-sided counter

        Example
        -------
        >>> sv_counter_point.transmit_on_freeze = True
        >>> sv_counter_point.freeze(reset=True)
        """
    def on_before_auto_transmit(self, callable: collections.abc.Callable[[Point], None]) -> None:
        """
        set python callback that will be called right before a periodic report (report_ms) or a background scan of the point

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Point], None]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly, or the point is client-sided

        **Callable signature**

        Callable Parameters
        -------------------
        point: c104.Point
            point instance

        Callable Returns
        ----------------
        None

        Warning
        -------
        The difference between **on_before_read** and **on_before_auto_transmit** is the calling context.
        **on_before_read** is called when a client sends a command to report a point (interrogation or read).
        **on_before_auto_transmit** is called when the server reports a measured value interval-based.

        Note
        ----
        Interval-based (``report_ms``-driven) dispatch only happens while the server has at least one active
        client connection. With no connected client the periodic timers do not fire and this callback is not
        called until a client is connected again.

        The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
        response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
        **Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
        **Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
        thread after the call returned.

        Example
        -------
        >>> def on_before_auto_transmit_step(point: c104.Point) -> None:
        >>>     print("SV] {0} PERIODIC TRANSMIT on IOA: {1}".format(point.type, point.io_address))
        >>>     point.value = c104.Int7(random.randint(-64,63))  # import random
        >>>
        >>> step_point = sv_station_2.add_point(io_address=31, info=c104.StepInfo(c104.Int7(0)), timestamped=True, report_ms=2000)
        >>> step_point.on_before_auto_transmit(callable=on_before_auto_transmit_step)
        """
    def on_before_read(self, callable: collections.abc.Callable[[Point], None]) -> None:
        """
        set python callback that will be called right before the point is sent as answer to an interrogation, a counter interrogation
        or a read command, or in a batch, to support polling

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Point], None]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly, or the point is client-sided

        **Callable signature**

        Callable Parameters
        -------------------
        point: c104.Point
            point instance

        Callable Returns
        ----------------
        None

        The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
        response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
        **Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
        **Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
        thread after the call returned.

        Example
        -------
        >>> def on_before_read_steppoint(point: c104.Point) -> None:
        >>>     print("SV] {0} READ COMMAND on IOA: {1}".format(point.type, point.io_address))
        >>>     point.value = random.randint(-64,63)  # import random
        >>>
        >>> step_point = sv_station_2.add_point(io_address=31, info=c104.StepInfo(c104.Int7(0)), timestamped=True, report_ms=2000)
        >>> step_point.on_before_read(callable=on_before_read_steppoint)
        """
    def on_receive(self, callable: collections.abc.Callable[[Point, Information, IncomingMessage], ResponseState]) -> None:
        """
        set python callback that will be executed on every incoming message
        this can be either a command or a monitoring message

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Point, c104.Information, c104.IncomingMessage], c104.ResponseState]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        point: c104.Point
            point instance
        previous_info: c104.Information
            Information object containing the state of the point before the command took effect
        message: c104.IncomingMessage
            new command message

        Callable Returns
        ----------------
        c104.ResponseState
            send command SUCCESS or FAILURE response

        If the callable returns FAILURE, raises an exception or returns an invalid value, the previous information is restored in the point afterwards and the callable stays registered.
        SUCCESS and NONE keep the received value. Exceptions are passed to **sys.unraisablehook** with the callable as object.

        A magic point (**Station.add_magic_point**) takes the information of every command it receives. On a server it confirms in the type of the request and, after a positive execute, sends the commanded state in the matching monitoring type at the same address: with cause RETURN_INFO_REMOTE for single, double and step position, else SPONTANEOUS. A select is confirmed without keeping a selection. On a client it takes every monitoring type and every parameter of measured values that arrives at its address, also the return information of a command it sent itself. **previous_info** is None while the point had no information.

        The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
        response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
        **Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
        **Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
        thread after the call returned.

        Example
        -------
        >>> def on_setpoint_command(point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState:
        >>>     print("SV] {0} SETPOINT COMMAND on IOA: {1}, new: {2}, prev: {3}, cot: {4}, quality: {5}".format(point.type, point.io_address, point.value, previous_info, message.cot, point.quality))
        >>>     if point.related_io_address:
        >>>         print("SV] -> RELATED IO ADDRESS: {}".format(point.related_io_address))
        >>>         related_point = sv_station_2.get_point(point.related_io_address)
        >>>         if related_point:
        >>>             print("SV] -> RELATED POINT VALUE UPDATE")
        >>>             related_point.value = point.value
        >>>         else:
        >>>             print("SV] -> RELATED POINT NOT FOUND!")
        >>>     return c104.ResponseState.SUCCESS
        >>>
        >>> sv_measurement_point = sv_station_2.add_point(io_address=11, info=c104.ShortInfo(0.0), report_ms=1000)
        >>> sv_measurement_point.value = 12.34
        >>> sv_command_point = sv_station_2.add_point(io_address=12, info=c104.ShortCmd(0.0), related_io_address=sv_measurement_point.io_address, related_io_autoreturn=True, command_mode=c104.CommandMode.SELECT_AND_EXECUTE)
        >>> sv_command_point.on_receive(callable=on_setpoint_command)
        """
    def on_timer(self, callable: collections.abc.Callable[[Point], None], interval_ms: int) -> None:
        """
        set python callback that will be called in a fixed delay (timer_ms)

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Point], None]
            callback function reference
        interval_ms: int
            interval between two callback executions in milliseconds, a positive multiple of tick_rate_ms of the server or client

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly, or interval_ms is not a positive multiple of tick_rate_ms

        **Callable signature**

        Callable Parameters
        -------------------
        point: c104.Point
            point instance

        Callable Returns
        ----------------
        None

        Note
        ----
        The timer callback only fires while the server has at least one active client connection. With no
        connected client the periodic timer is not dispatched and this callback is not called until a client
        is connected again.

        The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
        response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
        **Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
        **Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
        thread after the call returned.

        Example
        -------
        >>> def on_timer(point: c104.Point) -> None:
        >>>     print("SV] {0} TIMER on IOA: {1}".format(point.type, point.io_address))
        >>>     point.value = random.uniform(-1.0, 1.0)  # import random
        >>>
        >>> nv_point = sv_station_2.add_point(io_address=31, info=c104.NormalizedInfo(c104.NormalizedFloat(0.0)), timestamped=True)
        >>> nv_point.on_timer(callable=on_timer, interval_ms=1000)
        """
    def read(self) -> bool:
        """
        send read command

        Returns
        -------
        bool
            True if the command was successfully accepted by the server, otherwise False

        Raises
        ------
        ValueError
            parent station or connection reference is invalid or called from remote terminal unit (server) context
        RuntimeError
            called in a callback, which blocks the thread that called it until the response; call it from another thread
        RuntimeError
            the same command is waiting for its response in another thread

        Example
        -------
        >>> if cl_step_point.read():
        >>>     print("read command successful")
        """
    def transmit(self, cause: Cot, originator: int = 0, timestamp: bool | None = None, strict: bool = True, test: bool = False) -> bool:
        """
        **Server-side point**
        report a measurement value to connected clients

        **Client-side point**
        send the command point to the server

        Parameters
        ----------
        cause: c104.Cot
            cause of the transmission
        originator: int
            server context: originator address written into the message, which still goes to every client; client context: an originator address other than 0 replaces that of the connection for this command
        timestamp: bool, optional
            send with (True) or without (False) time tag, None follows ``timestamped``. Causes PERIODIC, BACKGROUND_SCAN and the interrogation causes never carry a time tag (IEC 60870-5-104 clause 9).
        strict: bool
            reject a cause that the type does not allow (IEC 60870-5-104 clause 9); commands of a client allow ACTIVATION and DEACTIVATION only. False only for test tools.
        test: bool
            server only: set the test bit (T), the data was generated during a test and must not affect the process (IEC 60870-5-101 7.2.3)

        Raises
        ------
        ValueError
            parent station, server or connection reference is invalid
        ValueError
            timestamp is True for a cause that forbids a time tag, or the information class has no form with time tag
        ValueError
            strict is True and the cause is not allowed for the type
        ValueError
            test is True for a client-sided point (a server refuses commands with the test bit)
        RuntimeError
            called in a callback, which blocks the thread that called it until the response; call it from another thread
        ValueError
            the point is a magic point without information
        RuntimeError
            the same command is waiting for its response in another thread

        Returns
        -------
        bool
            True if the command was successfully send (server-side) or accepted by the server (client-side), otherwise False

        Example
        -------
        >>> sv_measurement_point.transmit(cause=c104.Cot.SPONTANEOUS)
        >>> sv_measurement_point.transmit(cause=c104.Cot.SPONTANEOUS, timestamp=True)
        >>> cl_single_command_point.transmit(cause=c104.Cot.ACTIVATION)
        """
    @property
    def command_mode(self) -> CommandMode:
        """
        command transmission mode (direct or select-and-execute). Raises ValueError if SELECT_AND_EXECUTE is set for a point that is no command, for a bitstring command or a magic point.
        """
    @command_mode.setter
    def command_mode(self, value: CommandMode) -> None:
        """
        set command transmission mode (direct or select-and-execute)

        Parameters
        ----------
        value: c104.CommandMode
            new command transmission mode

        Returns
        -------
        None
        """
    @property
    def info(self) -> Information | None:
        """
        current information; None for a magic point without information
        """
    @info.setter
    def info(self, value: Information) -> None:
        """
        assign new information

        Parameters
        ----------
        value: c104.Information
            new information

        Returns
        -------
        None

        Raises
        ------
        ValueError
            new information type does not match current information type (a magic point accepts every class that can define a point)
        """
    @property
    def io_address(self) -> int:
        """
        information object address
        """
    @property
    def is_magic(self) -> bool:
        """
        the information class of this point is not fixed, see ``c104.Station.add_magic_point``
        """
    @property
    def processed_at(self) -> DateTime:
        """
        timestamp of last local information processing
        """
    @property
    def quality(self) -> None | Quality | BinaryCounterQuality:
        """
        the quality

        this is just a shortcut to point.info.quality
        """
    @quality.setter
    def quality(self, value: None | Quality | BinaryCounterQuality) -> None:
        """
        assign new quality

        Parameters
        ----------
        value: typing.Union[None, c104.Quality, c104.BinaryCounterQuality]
            new quality

        Returns
        -------
        None

        Raises
        ------
        ValueError
            new quality type does not match current quality type
        """
    @property
    def recorded_at(self) -> DateTime | None:
        """
        timestamp transported with the value itself including its time quality flags, or None
        """
    @property
    def related_io_address(self) -> int | None:
        """
        io_address of a related monitoring point or None. Raises ValueError for a client-sided or magic point and for an address above 16777215.
        """
    @related_io_address.setter
    def related_io_address(self, value: int | None) -> None:
        """
        assign new related point identified by its information object address

        Parameters
        ----------
        value: int | None
            information object address of related point

        Returns
        -------
        None

        Raises
        ------
        ValueError
            invalid information object address
        """
    @property
    def related_io_autoreturn(self) -> bool:
        """
        automatic transmission of return info remote messages for related point on incoming client command (only for control points). The related point is sent with RETURN_INFO_REMOTE if it is a single, double or step position point, else with SPONTANEOUS (IEC 60870-5-104 clause 9).
        """
    @related_io_autoreturn.setter
    def related_io_autoreturn(self, value: bool) -> None:
        """
        enabled or disable automatic transmission of return info remote messages for related point on incoming client command (only for control points)

        Parameters
        ----------
        value: bool
            state of automatic related response

        Returns
        -------
        None
        """
    @property
    def periodic_transmission(self) -> bool:
        """
        the periodic transmission (report_ms) of this server-sided point is activated, default True. A client deactivates or activates it with Point.set_periodic_transmission() (P_AC_NA_1, IEC 60870-5-101 7.4.9) if Server.on_parameter_activation accepts it. Raises ValueError for client-sided points.
        """
    @property
    def report_ms(self) -> int:
        """
        interval in milliseconds between periodic transmission

        0 = no periodic transmission. Measured values are sent with PERIODIC, states with BACKGROUND_SCAN and counters with SPONTANEOUS (IEC 60870-5-104 clause 9). Raises ValueError if the value is no multiple of tick_rate_ms of the server, and for a point that is client-sided, magic or no state, measured value or counter.
        """
    @report_ms.setter
    def report_ms(self, value: int) -> None:
        """
        set periodic transmission interval

        Parameters
        ----------
        value: int
            interval in milliseconds between periodic transmission, 0 = no periodic transmission

        Returns
        -------
        None

        Raises
        ------
        ValueError
            not a positive integer multiple of tick_rate_ms
        ValueError
            not a monitoring point
        ValueError
            not a local point
        """
    @property
    def selected_by(self) -> int | None:
        """
        originator address (0-255) or None
        """
    @property
    def station(self) -> Station | None:
        """
        parent Station object
        """
    @property
    def timer_ms(self) -> int:
        """
        interval in milliseconds between timer callbacks, 0 = no timer callback
        """
    @property
    def groups(self) -> tuple[int, ...]:
        """
        interrogation groups 1..16 (states, measured values and parameters of measured values) or counter interrogation groups 1..4 (counters) of this server-sided point, ascending; assign a list or tuple of int. Raises ValueError for other points or groups out of range.
        """
    @groups.setter
    def groups(self, value: list[int] | tuple[int, ...]) -> None:
        ...
    @property
    def interrogation_enabled(self) -> bool:
        """
        include the point in interrogation responses (default True). Objects that are only transmitted periodically need not be part of them (IEC 60870-5-101 7.4.5).
        """
    @interrogation_enabled.setter
    def interrogation_enabled(self, value: bool) -> None:
        ...
    @property
    def spontaneous_on_change(self) -> bool:
        """
        assigning a different value or quality (Point.value, Point.quality, Point.info) sends this server-sided state or measured value point with cause SPONTANEOUS (default False). A measured value with parameter points (related_io_address = this point) is sent only when the change since its last spontaneous transmission reaches the THRESHOLD parameter or the value crosses a LOW_LIMIT or HIGH_LIMIT parameter (IEC 60870-5-101 7.2.6.24); a quality change is always sent. Raises ValueError for other points.
        """
    @spontaneous_on_change.setter
    def spontaneous_on_change(self, value: bool) -> None:
        ...
    @property
    def double_transmission(self) -> bool:
        """
        every spontaneous transmission of this server-sided point is sent twice, first without and then with time tag (double transmission, IEC 60870-5-104 9.6), default False. Raises ValueError for points other than single, double and step position information, bitstrings and the measured values that exist with and without time tag.
        """
    @double_transmission.setter
    def double_transmission(self, value: bool) -> None:
        ...
    @property
    def transmit_on_freeze(self) -> bool:
        """
        transmit the frozen reading with cause SPONTANEOUS after every freeze, local (Point.freeze) or by counter interrogation command (default False, IEC 60870-5-101 7.4.8 modes A and D). The time tag follows ``timestamped`` and is the time of the freeze. Raises ValueError for points other than server-sided counters.
        """
    @transmit_on_freeze.setter
    def transmit_on_freeze(self, value: bool) -> None:
        ...
    @property
    def timestamped(self) -> bool:
        """
        transmit with time tag (CP56Time2a) unless a transmission says otherwise. Periodic and background transmissions and responses to a station or group interrogation never carry one, responses to a counter interrogation follow this setting. Raises ValueError if the information class has no such form, e.g. c104.StatusWithChangeDetection with time tag.
        """
    @timestamped.setter
    def timestamped(self, value: bool) -> None:
        ...
    @property
    def type(self) -> Type | None:
        """
        IEC60870 type identifier of the point's information class, in the form with time tag if ``timestamped`` is True, else without; None for a magic point without information
        """
    @property
    def value(self) -> None | bool | Double | Step | Int7 | Int16 | int | Byte32 | NormalizedFloat | float | EventState | StartEvents | OutputCircuits | PackedSingle:
        """
        the primary information value

        this is just a shortcut to point.info.value
        """
    @value.setter
    def value(self, value: None | bool | Double | Step | Int7 | Int16 | int | Byte32 | NormalizedFloat | float | EventState | StartEvents | OutputCircuits | PackedSingle) -> None:
        """
        update the primary information value

        Parameters
        ----------
        value: typing.Union[None, bool, c104.Double, c104.Step, c104.Int7, c104.Int16, int, c104.Byte32, c104.NormalizedFloat, float, c104.EventState, c104.StartEvents, c104.OutputCircuits, c104.PackedSingle]
            new primary information value, please use the value type fitting to your point

        Returns
        -------
        None

        Raises
        ------
        ValueError
            new value type does not match current value type
        """
class ProtectionCircuitInfo(Information):
    """
    This class represents all specific protection equipment output circuit point information
    """
    def __init__(self, circuits: OutputCircuits, relay_operating_ms: UInt16 | int = UInt16(0), quality: Quality = Quality(), recorded_at: DateTime | datetime.datetime | None = None) -> None:
        """
        create output circuits information raised by protection equipment

        Parameters
        ----------
        circuits: c104.OutputCircuits
            Set of output circuits
        relay_operating_ms: c104.UInt16 | int
            Time in milliseconds of relay operation, 0..59999
        quality: c104.Quality
            Quality information
        recorded_at: c104.DateTime | datetime.datetime, optional
            Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

        Example
        -------
        >>> output_circuits = c104.ProtectionCircuitInfo(circuits=c104.OutputCircuits.PhaseL1|c104.OutputCircuits.PhaseL2, relay_operating_ms=35000, quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
        """
    @property
    def circuits(self) -> OutputCircuits:
        """
        the output circuits
        """
    @property
    def quality(self) -> Quality:
        """
        the quality

        The setter is available via point.quality=xyz
        """
    @property
    def relay_operating_ms(self) -> UInt16:
        """
        the relay operation duration information
        """
    @property
    def value(self) -> OutputCircuits:
        """
        references property ``circuits``

        The setter is available via point.value=xyz
        """
class ProtectionEventInfo(Information):
    """
    This class represents all specific protection equipment single event point information
    """
    def __init__(self, state: EventState, elapsed_ms: UInt16 | int = UInt16(0), quality: Quality = Quality(), recorded_at: DateTime | datetime.datetime | None = None) -> None:
        """
        create event information raised by protection equipment

        Parameters
        ----------
        state: c104.EventState
            State of the event
        elapsed_ms: c104.UInt16 | int
            Time in milliseconds elapsed, 0..59999
        quality: c104.Quality
            Quality information
        recorded_at: c104.DateTime | datetime.datetime, optional
            Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

        Example
        -------
        >>> single_event = c104.ProtectionEventInfo(state=c104.EventState.ON, elapsed_ms=c104.UInt16(35000), quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
        """
    @property
    def elapsed_ms(self) -> UInt16:
        """
        the elapsed time in milliseconds
        """
    @property
    def quality(self) -> Quality:
        """
        the quality

        The setter is available via point.quality=xyz
        """
    @property
    def state(self) -> EventState:
        """
        the state
        """
    @property
    def value(self) -> EventState:
        """
        references property ``state``

        The setter is available via point.value=xyz
        """
class ProtectionStartInfo(Information):
    """
    This class represents all specific protection equipment packed start events point information
    """
    def __init__(self, events: StartEvents, relay_duration_ms: UInt16 | int = UInt16(0), quality: Quality = Quality(), recorded_at: DateTime | datetime.datetime | None = None) -> None:
        """
        create packed event start information raised by protection equipment

        Parameters
        ----------
        events: c104.StartEvents
            Set of start events
        relay_duration_ms: c104.UInt16 | int
            Time in milliseconds of relay duration, 0..59999
        quality: c104.Quality
            Quality information
        recorded_at: c104.DateTime | datetime.datetime, optional
            Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

        Example
        -------
        >>> start_events = c104.ProtectionStartInfo(events=c104.StartEvents.General, relay_duration_ms=c104.UInt16(35000), quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
        """
    @property
    def events(self) -> StartEvents:
        """
        the started events
        """
    @property
    def quality(self) -> Quality:
        """
        the quality

        The setter is available via point.quality=xyz
        """
    @property
    def relay_duration_ms(self) -> UInt16:
        """
        the relay duration information
        """
    @property
    def value(self) -> StartEvents:
        """
        references property ``events``

        The setter is available via point.value=xyz
        """
class ProtocolParameters:
    """
    This class is used to configure protocol parameters for server and client.
    Values are validated against the IEC 60870-5-104 ranges and can only be modified
    while the owning server is stopped or the owning connection is closed: a value outside its range raises ValueError, a change while running raises RuntimeError.
    """
    @property
    def confirm_interval(self) -> int:
        """
        maximum interval to acknowledge received messages (seconds) (property name: t2), range 1..255, smaller than message_timeout, default 10
        """
    @confirm_interval.setter
    def confirm_interval(self, value: int) -> None:
        """
        set send acknowledge timeout (property name: t2)

        Parameters
        ----------
        value: int
            new timeout in seconds, range 1..255, smaller than message_timeout (t1)

        Returns
        -------
        None

        Raises
        ------
        ValueError
            value is out of range or not smaller than message_timeout
        RuntimeError
            the owning server is running or the owning connection is not closed
        """
    @property
    def connection_timeout(self) -> int:
        """
        socket connection timeout (seconds) (property name: t0), range 1..255, default 30
        """
    @connection_timeout.setter
    def connection_timeout(self, value: int) -> None:
        """
        set socket connection timeout (property name: t0)

        Parameters
        ----------
        value: int
            new timeout in seconds, range 1..255

        Returns
        -------
        None

        Raises
        ------
        ValueError
            value is out of range
        RuntimeError
            the owning server is running or the owning connection is not closed
        """
    @property
    def keep_alive_interval(self) -> int:
        """
        maximum interval without communication, send test frame messages to prove liveness (seconds) (property name: t3), range 1..172800, default 20
        """
    @keep_alive_interval.setter
    def keep_alive_interval(self, value: int) -> None:
        """
        set timeout to send test frame messages to prove liveness if connection silent (property name: t3)

        Parameters
        ----------
        value: int
            new timeout in seconds, range 1..172800 (48 hours)

        Returns
        -------
        None

        Raises
        ------
        ValueError
            value is out of range
        RuntimeError
            the owning server is running or the owning connection is not closed
        """
    @property
    def message_timeout(self) -> int:
        """
        timeout for sent messages to be acknowledged by counterparty (seconds) (property name: t1), range 1..255, larger than confirm_interval, default 15
        """
    @message_timeout.setter
    def message_timeout(self, value: int) -> None:
        """
        set timeout for sent messages to be acknowledged by counterparty (property name: t1)

        Parameters
        ----------
        value: int
            new timeout in seconds, range 1..255, larger than confirm_interval (t2)

        Returns
        -------
        None

        Raises
        ------
        ValueError
            value is out of range or not larger than confirm_interval
        RuntimeError
            the owning server is running or the owning connection is not closed
        """
    @property
    def receive_window_size(self) -> int:
        """
        threshold of unconfirmed incoming messages to send acknowledgments (property name: w), range 1..32767 and not larger than send_window_size, default 8; IEC 60870-5-104 recommends at most two thirds of send_window_size
        """
    @receive_window_size.setter
    def receive_window_size(self, value: int) -> None:
        """
        set threshold of unconfirmed incoming messages to send acknowledgments (property name: w)

        Parameters
        ----------
        value: int
            new threshold, range 1..32767 and not larger than send_window_size (k)

        Returns
        -------
        None

        Raises
        ------
        ValueError
            value is out of range or larger than send_window_size
        RuntimeError
            the owning server is running or the owning connection is not closed
        """
    @property
    def send_window_size(self) -> int:
        """
        threshold of unconfirmed outgoing messages, before waiting for acknowledgments (property name: k), range 1..32767 and not smaller than receive_window_size, default 12; on a connection it can be changed only before the first connect
        """
    @send_window_size.setter
    def send_window_size(self, value: int) -> None:
        """
        set threshold of unconfirmed outgoing messages, before waiting for acknowledgments (property name: k)

        Parameters
        ----------
        value: int
            new threshold, range 1..32767 and not smaller than receive_window_size (w)

        Returns
        -------
        None

        Raises
        ------
        ValueError
            value is out of range or smaller than receive_window_size
        RuntimeError
            the owning server is running or the owning connection is not closed
        """
class Qoc:
    """
    This enum contains all valid IEC60870 qualifier of command duration options.
    """
    LONG_PULSE: typing.ClassVar[Qoc]
    NONE: typing.ClassVar[Qoc]
    PERSISTENT: typing.ClassVar[Qoc]
    SHORT_PULSE: typing.ClassVar[Qoc]
    __members__: typing.ClassVar[dict[str, Qoc]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
class Qoi:
    """
    This enum contains all valid IEC60870 qualifier for an interrogation command.
    """
    GROUP_1: typing.ClassVar[Qoi]
    GROUP_10: typing.ClassVar[Qoi]
    GROUP_11: typing.ClassVar[Qoi]
    GROUP_12: typing.ClassVar[Qoi]
    GROUP_13: typing.ClassVar[Qoi]
    GROUP_14: typing.ClassVar[Qoi]
    GROUP_15: typing.ClassVar[Qoi]
    GROUP_16: typing.ClassVar[Qoi]
    GROUP_2: typing.ClassVar[Qoi]
    GROUP_3: typing.ClassVar[Qoi]
    GROUP_4: typing.ClassVar[Qoi]
    GROUP_5: typing.ClassVar[Qoi]
    GROUP_6: typing.ClassVar[Qoi]
    GROUP_7: typing.ClassVar[Qoi]
    GROUP_8: typing.ClassVar[Qoi]
    GROUP_9: typing.ClassVar[Qoi]
    STATION: typing.ClassVar[Qoi]
    __members__: typing.ClassVar[dict[str, Qoi]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
class Qrp:
    """
    This enum contains all valid IEC60870 qualifier for a reset process command.
    """
    GENERAL_RESET: typing.ClassVar[Qrp]
    NOT_USED: typing.ClassVar[Qrp]
    RESET_PENDING_INFO_WITH_TIME_TAG: typing.ClassVar[Qrp]
    __members__: typing.ClassVar[dict[str, Qrp]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
class Quality:
    """
    This enum contains all quality issue bits to interpret and manipulate measurement quality.
    """
    Blocked: typing.ClassVar[Quality]
    ElapsedTimeInvalid: typing.ClassVar[Quality]
    Invalid: typing.ClassVar[Quality]
    NonTopical: typing.ClassVar[Quality]
    Overflow: typing.ClassVar[Quality]
    Substituted: typing.ClassVar[Quality]
    __members__: typing.ClassVar[dict[str, Quality]]
    def is_any(self) -> bool:
        """
        test if there are any bits set
        """
    def is_good(self) -> bool:
        """
        test if no quality problems are set
        """
    @property
    def value(self) -> int:
        """
        combined bits in integer representation
        """
    @property
    def name(self) -> str:
        ...
    def __init__(self, value: int = 0) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
    def __and__(self, other: Quality) -> Quality:
        ...
    def __or__(self, other: Quality) -> Quality:
        ...
    def __xor__(self, other: Quality) -> Quality:
        ...
    def __contains__(self, flag: Quality) -> bool:
        ...
class ResponseState:
    """
    This enum contains all command response states, that add the ability to control the server command response behaviour via python callbacks return value.
    """
    FAILURE: typing.ClassVar[ResponseState]
    NONE: typing.ClassVar[ResponseState]
    SUCCESS: typing.ClassVar[ResponseState]
    __members__: typing.ClassVar[dict[str, ResponseState]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
class Rqt:
    """
    This enum contains all valid IEC60870 qualifier for a counter interrogation command.
    """
    GENERAL: typing.ClassVar[Rqt]
    GROUP_1: typing.ClassVar[Rqt]
    GROUP_2: typing.ClassVar[Rqt]
    GROUP_3: typing.ClassVar[Rqt]
    GROUP_4: typing.ClassVar[Rqt]
    __members__: typing.ClassVar[dict[str, Rqt]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
class ScaledCmd(Information):
    """
    This class represents all specific scaled set point command information
    """
    def __init__(self, target: Int16 | int, qualifier: UInt7 | int = UInt7(0), recorded_at: DateTime | datetime.datetime | None = None) -> None:
        """
        create a scaled set point command

        Parameters
        ----------
        target: c104.Int16
            Target set-point value [-32768, 32767]
        qualifier: c104.UInt7
            Qualifier of set-point command
        recorded_at: c104.DateTime | datetime.datetime, optional
            Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

        Example
        -------
        >>> scaled_cmd = c104.ScaledCmd(target=c104.Int16(-2345), qualifier=c104.UInt7(123), recorded_at=datetime.datetime.now(datetime.timezone.utc))
        """
    @property
    def qualifier(self) -> UInt7:
        """
        the command qualifier information
        """
    @property
    def quality(self) -> None:
        """
        This information does not contain quality information.
        """
    @property
    def target(self) -> Int16:
        """
        the value
        """
    @property
    def value(self) -> Int16:
        """
        references property ``target``

        The setter is available via point.value=xyz
        """
class ScaledInfo(Information):
    """
    This class represents all specific scaled measurement point information
    """
    def __init__(self, actual: Int16 | int, quality: Quality = Quality(), recorded_at: DateTime | datetime.datetime | None = None) -> None:
        """
        create scaled measurement information

        Parameters
        ----------
        actual: c104.Int16
            Actual measurement value [-32768, 32767]
        quality: c104.Quality
            Quality information
        recorded_at: c104.DateTime | datetime.datetime, optional
            Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

        Example
        -------
        >>> scaled_info = c104.ScaledInfo(actual=c104.Int16(-2345), quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
        """
    @property
    def actual(self) -> Int16:
        """
        the value
        """
    @property
    def quality(self) -> Quality:
        """
        the quality

        The setter is available via point.quality=xyz
        """
    @property
    def value(self) -> Int16:
        """
        references property ``actual``

        The setter is available via point.value=xyz
        """
class Server:
    """
    This class represents a local server and provides access to meta-information and containing stations
    """
    def __init__(self, ip: str = "0.0.0.0", port: int = 2404, tick_rate_ms: int = 100, select_timeout_ms: int = 10000, max_connections: int = 0, transport_security: TransportSecurity | None = None, mode: ServerMode = ServerMode.CONNECTION_IS_REDUNDANCY_GROUP) -> None:
        """
        create a c104 communication server

        Parameters
        ----------
        ip: str
            listening server ip address
        port:int
            listening server port
        tick_rate_ms: int
            server thread update interval
        select_timeout_ms: int
            execution for points in SELECT_AND_EXECUTE mode must arrive within this interval to succeed
        max_connections: int
            maximum number of clients allowed to connect, 0 and 101..255 = 100, the limit of lib60870
        transport_security: c104.TransportSecurity, optional
            TLS configuration object
        mode: c104.ServerMode
            redundancy mode (IEC 60870-5-104 clause 10), fixed for the lifetime of the server:
            CONNECTION_IS_REDUNDANCY_GROUP (default) gives every connection its own event buffer, events raised while no
            connection is started are not sent and unconfirmed events are lost with the connection;
            SINGLE_REDUNDANCY_GROUP shares one process image and one event buffer between all connections, only the
            connection that received STARTDT last carries user data;
            MULTIPLE_REDUNDANCY_GROUPS does the same per redundancy group, see add_redundancy_group

        Raises
        ------
        ValueError
            ip is no IPv4 address, port is not in 1..65535, tick_rate_ms is below 50
        TypeError
            a number is negative or max_connections is above 255

        Example
        -------
        >>> my_server = c104.Server(ip="0.0.0.0", port=2404, tick_rate_ms=100, select_timeout_ms=10000, max_connections=0)
        """
    def add_redundancy_group(self, name: str, allowed_clients: list[str]) -> None:
        """
        add a redundancy group (IEC 60870-5-104 clause 10), only in mode MULTIPLE_REDUNDANCY_GROUPS and only while the server is stopped

        The connections of a client whose IP address is listed join the group. They share one event buffer; only the connection that received STARTDT last carries user data. A group without addresses takes every client that no other group lists. Without any group, all clients form one group. A client that matches no group is refused. Add the groups before the first start: a server that was started without a group keeps the group for all clients.

        Parameters
        ----------
        name: str
            name of the group, 1..64 characters, unique
        allowed_clients: list[str]
            IPv4 addresses of the clients of this group, empty: every other client

        Returns
        -------
        None

        Raises
        ------
        ValueError
            wrong mode, invalid or duplicate name, invalid address, an address in two groups or a second group without addresses
        RuntimeError
            the server is running

        Example
        -------
        >>> my_server = c104.Server(mode=c104.ServerMode.MULTIPLE_REDUNDANCY_GROUPS)
        >>> my_server.add_redundancy_group(name="scada-a", allowed_clients=["192.168.1.10", "192.168.1.11"])
        >>> my_server.add_redundancy_group(name="scada-b", allowed_clients=["192.168.2.10"])
        """
    def add_station(self, common_address: int) -> Station | None:
        """
        add a station to this server and return the station object

        Parameters
        ----------
        common_address: int
            station common address (value between 1 and 65534)

        Returns
        -------
        c104.Station, optional
            station object, if station was added, else None (a station with this common address exists)

        Raises
        ------
        ValueError
            common address 0 (not used) or 65535 (global address)

        Example
        -------
        >>> station_1 = my_server.add_station(common_address=15)
        """
    def get_station(self, common_address: int) -> Station | None:
        """
        get a station object via common address

        Parameters
        ----------
        common_address: int
            station common address (value between 1 and 65534)

        Returns
        -------
        c104.Station, optional
            station object, if found, else None

        Example
        -------
        >>> station_2 = my_server.get_station(common_address=14)
        """
    def on_clock_sync(self, callable: collections.abc.Callable[[Server, str, DateTime], ResponseState]) -> None:
        """
        set python callback that will be executed on incoming clock sync command

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Server, str, c104.DateTime], c104.ResponseState]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        server: c104.Server
            server instance
        ip: str
            ip address of the client, without port
        date_time: c104.DateTime
            clients current clock time (time tag of the clock synchronization command, read-only)

        Callable Returns
        ----------------
        c104.ResponseState
            success or failure of clock sync command

        If the callable raises an exception or returns an invalid value, the clock sync command is answered with a negative confirmation and the callable stays registered.
        The exception is passed to **sys.unraisablehook** with the callable as object.

        Without a registered callable every clock synchronization command is answered with a negative confirmation, because
        nothing synchronizes the clock. The confirmation carries the server's clock reading taken before the callable ran, in
        the timezone of the addressed station (one confirmation per station for the global common address). Returning
        c104.ResponseState.NONE sends no confirmation. A command with an information object address other than 0 is rejected
        (negative confirmation and COT 47). date_time is decoded in the timezone of the addressed station, UTC for the global
        common address.

        The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
        response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
        **Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
        **Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
        thread after the call returned.

        Example
        -------
        >>> def sv_on_clock_sync(server: c104.Server, ip: str, date_time: c104.DateTime) -> c104.ResponseState:
        >>>     print("->@| Time {0} from {1} | SERVER {2}:{3}".format(date_time.value, ip, server.ip, server.port))
        >>>     return c104.ResponseState.SUCCESS
        >>>
        >>> my_server.on_clock_sync(callable=sv_on_clock_sync)
        """
    def on_connect(self, callable: collections.abc.Callable[[Server, str], bool]) -> None:
        """
        set python callback that will be executed on incoming connection requests

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Server, str], bool]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        server: c104.Server
            server instance
        ip: str
            ip address of the client, without port

        Callable Returns
        ----------------
        bool
            accept or reject the connection request

        If the callable raises an exception or returns a non-bool value, the connection request is rejected and the callable stays registered.
        The exception is passed to **sys.unraisablehook** with the callable as object.

        The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
        response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
        **Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
        **Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
        thread after the call returned.

        Example
        -------
        >>> def sv_on_connect(server: c104.Server, ip: str) -> bool:
        >>>     print("<->| {0} | SERVER {1}:{2}".format(ip, server.ip, server.port))
        >>>     return ip == "127.0.0.1"
        >>>
        >>> my_server.on_connect(callable=sv_on_connect)
        """
    def on_receive_raw(self, callable: collections.abc.Callable[[Server, bytes], None]) -> None:
        """
        set python callback that will be executed on incoming messages

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Server, bytes], None]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        server: c104.Server
            server instance
        data: bytes
            raw message bytes

        Callable Returns
        ----------------
        None

        The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
        response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
        **Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
        **Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
        thread after the call returned.

        Notifications are delivered in order by an internal thread. If the callable cannot keep up and 10000 notifications
        of this server are pending (on_receive_raw, on_send_raw, on_unexpected_message, on_late_command and the on_file_*
        notifications combined), further notifications are dropped and a warning is printed to stderr at most every 10 seconds.

        Example
        -------
        >>> def sv_on_receive_raw(server: c104.Server, data: bytes) -> None:
        >>>     print("-->| {1} [{0}] | SERVER {2}:{3}".format(data.hex(), c104.explain_bytes(apdu=data), server.ip, server.port))
        >>>
        >>> my_server.on_receive_raw(callable=sv_on_receive_raw)
        """
    def on_file_directory(self, callable: collections.abc.Callable[[Server, Station, int], list[FileInfo]]) -> None:
        """
        set python callback that answers a call of the file directory (F_SC_NA_1 with cause REQUEST, IEC 60870-5-101 7.4.11)

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Server, c104.Station, int], list[c104.FileInfo]]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        server: c104.Server
            server instance
        station: c104.Station
            addressed station
        io_address: int
            information object address of the call

        Callable Returns
        ----------------
        list[c104.FileInfo]
            the directory; the module sets LFD on the last entry and FA on files in transfer

        Without a registered callable, if it raises or returns another type, the call is answered negatively.
        File transfer must be enabled with **Server.file_transfer_enabled**.

        The callable runs on the server's internal run thread, never on a communication thread, and must not wait: **Server.stop()**, **Client.stop()**
        and every call that waits for a response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.

        Example
        -------
        >>> def sv_on_file_directory(server: c104.Server, station: c104.Station, io_address: int) -> list[c104.FileInfo]:
        >>>     return [c104.FileInfo(io_address=100, name_of_file=1, length=1234)]
        >>>
        >>> my_server.on_file_directory(callable=sv_on_file_directory)
        """
    def on_file_request(self, callable: collections.abc.Callable[[Server, Station, int, int], list[bytes] | None]) -> None:
        """
        set python callback that hands over a file a client selects (F_SC_NA_1 SCQ 1, monitor direction, IEC 60870-5-101 7.4.11.2.6)

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Server, c104.Station, int, int], list[bytes] | None]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        server: c104.Server
            server instance
        station: c104.Station
            addressed station
        io_address: int
            information object address of the file
        name_of_file: int
            name of file (1..65535)

        Callable Returns
        ----------------
        list[bytes] | None
            the file as sections (each 1..16777215 octets, at most max_file_sections, together at most max_file_size), or None to refuse

        Without a registered callable, if it raises, returns None, an empty section or more than the limits allow, the selection is answered with a negative file ready (F_FR_NA_1). The module splits the sections into segments, computes the checksums and serves section and file requests until the client acknowledges the file.
        File transfer must be enabled with **Server.file_transfer_enabled**.

        The callable runs on the server's internal run thread, never on a communication thread, and must not wait: **Server.stop()**, **Client.stop()**
        and every call that waits for a response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.

        Example
        -------
        >>> def sv_on_file_request(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int) -> list[bytes] | None:
        >>>     return [b"first section", b"second section"]
        >>>
        >>> my_server.on_file_request(callable=sv_on_file_request)
        """
    def on_file_announced(self, callable: collections.abc.Callable[[Server, Station, int, int, int], bool]) -> None:
        """
        set python callback that decides on a file a client announces (F_FR_NA_1, control direction, IEC 60870-5-104 7.11)

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Server, c104.Station, int, int, int], bool]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        server: c104.Server
            server instance
        station: c104.Station
            addressed station
        io_address: int
            information object address of the file
        name_of_file: int
            name of file
        length: int
            announced length of the file in octets

        Callable Returns
        ----------------
        bool
            True to receive the file

        Without a registered callable every upload is refused (negative F_FR_NA_1), as is a file longer than max_file_size, without calling the callable. Received sections are bounded by the announced length, max_file_size and max_file_sections while they arrive.
        File transfer must be enabled with **Server.file_transfer_enabled**.

        The callable runs on the server's internal run thread, never on a communication thread, and must not wait: **Server.stop()**, **Client.stop()**
        and every call that waits for a response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.

        Example
        -------
        >>> def sv_on_file_announced(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, length: int) -> bool:
        >>>     return length < 100000
        >>>
        >>> my_server.on_file_announced(callable=sv_on_file_announced)
        """
    def on_file_received(self, callable: collections.abc.Callable[[Server, Station, int, int, list[bytes]], ResponseState]) -> None:
        """
        set python callback that receives an uploaded file after all sections arrived and every checksum matched

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Server, c104.Station, int, int, list[bytes]], c104.ResponseState]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        server: c104.Server
            server instance
        station: c104.Station
            addressed station
        io_address: int
            information object address of the file
        name_of_file: int
            name of file
        sections: list[bytes]
            the received sections

        Callable Returns
        ----------------
        c104.ResponseState
            SUCCESS acknowledges the file positively, anything else negatively

        Without a registered callable or if it raises, the file is acknowledged negatively.
        File transfer must be enabled with **Server.file_transfer_enabled**.

        The callable runs on the server's internal run thread, never on a communication thread, and must not wait: **Server.stop()**, **Client.stop()**
        and every call that waits for a response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.

        Example
        -------
        >>> def sv_on_file_received(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, sections: list[bytes]) -> c104.ResponseState:
        >>>     print(b"".join(sections))
        >>>     return c104.ResponseState.SUCCESS
        >>>
        >>> my_server.on_file_received(callable=sv_on_file_received)
        """
    def on_file_delete(self, callable: collections.abc.Callable[[Server, Station, int, int], bool]) -> None:
        """
        set python callback that decides on deleting a file (F_SC_NA_1 SCQ 4); the answer is a positive or negative file ready (F_FR_NA_1)

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Server, c104.Station, int, int], bool]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        server: c104.Server
            server instance
        station: c104.Station
            addressed station
        io_address: int
            information object address of the file
        name_of_file: int
            name of file

        Callable Returns
        ----------------
        bool
            True if the file was deleted

        Without a registered callable or if it raises, the deletion is refused.
        File transfer must be enabled with **Server.file_transfer_enabled**.

        The callable runs on the server's internal run thread, never on a communication thread, and must not wait: **Server.stop()**, **Client.stop()**
        and every call that waits for a response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.

        Example
        -------
        >>> def sv_on_file_delete(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int) -> bool:
        >>>     return False
        >>>
        >>> my_server.on_file_delete(callable=sv_on_file_delete)
        """
    def on_file_query(self, callable: collections.abc.Callable[[Server, Station, int, int, DateTime | None, DateTime | None], bool]) -> None:
        """
        set python callback for a QueryLog (F_SC_NB_1, IEC 60870-5-104 8.9): the client requests the part of an archive file between start and stop

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Server, c104.Station, int, int, c104.DateTime | None, c104.DateTime | None], bool]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        server: c104.Server
            server instance
        station: c104.Station
            addressed station
        io_address: int
            information object address of the file
        name_of_file: int
            name of file
        start: c104.DateTime | None
            start of the range, None for the beginning
        stop: c104.DateTime | None
            stop of the range, None for the end

        Callable Returns
        ----------------
        bool
            True to accept the range (positive file ready without length); the client then selects the file as usual and on_file_request delivers the content of the range

        Without a registered callable a QueryLog is answered with cause UNKNOWN_TYPE_ID (44); a False answer is a negative file ready. The application remembers the range for the following on_file_request.
        File transfer must be enabled with **Server.file_transfer_enabled**.

        The callable runs on the server's internal run thread, never on a communication thread, and must not wait: **Server.stop()**, **Client.stop()**
        and every call that waits for a response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.

        Example
        -------
        >>> def sv_on_file_query(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, start: c104.DateTime | None, stop: c104.DateTime | None) -> bool:
        >>>     return True
        >>>
        >>> my_server.on_file_query(callable=sv_on_file_query)
        """
    def on_parameter_activation(self, callable: collections.abc.Callable[[Server, Point, bool], ResponseState]) -> None:
        """
        set python callback that decides on parameter activations (P_AC_NA_1): a client activates or deactivates the periodic transmission (report_ms) of a state, measured value or counter point (IEC 60870-5-101 7.4.9, QPA 3)

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Server, c104.Point, bool], c104.ResponseState]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        server: c104.Server
            server instance
        point: c104.Point
            addressed point
        enabled: bool
            True for an activation, False for a deactivation

        Callable Returns
        ----------------
        c104.ResponseState
            SUCCESS switches the periodic transmission of the point for all clients (Point.periodic_transmission) and confirms positively, FAILURE confirms negatively, NONE sends no confirmation

        If the callable raises an exception or returns an invalid value, the activation is answered with a negative confirmation and the callable stays registered.
        The exception is passed to **sys.unraisablehook** with the callable as object.

        Without a registered callable every parameter activation is answered with a negative confirmation, as are the
        qualifiers other than 3 and points other than states, measured values and counters; the callable is not called for them.

        The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
        response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.

        Example
        -------
        >>> def sv_on_parameter_activation(server: c104.Server, point: c104.Point, enabled: bool) -> c104.ResponseState:
        >>>     print("->@| Periodic transmission of IOA {0}: {1}".format(point.io_address, enabled))
        >>>     return c104.ResponseState.SUCCESS
        >>>
        >>> my_server.on_parameter_activation(callable=sv_on_parameter_activation)
        """
    def on_reset_process(self, callable: collections.abc.Callable[[Server, Station | None, Qrp], ResponseState]) -> None:
        """
        set python callback that will be executed on incoming reset process commands (C_RP_NA_1)

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Server, c104.Station | None, c104.Qrp], c104.ResponseState]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        server: c104.Server
            server instance
        station: c104.Station | None
            addressed station, None for the global common address (all stations)
        qualifier: c104.Qrp
            GENERAL_RESET or RESET_PENDING_INFO_WITH_TIME_TAG

        Callable Returns
        ----------------
        c104.ResponseState
            success or failure of the reset process command

        If the callable raises an exception or returns an invalid value, the command is answered with a negative confirmation and the callable stays registered.
        The exception is passed to **sys.unraisablehook** with the callable as object.

        Without a registered callable every reset process command is answered with a negative confirmation, as are the
        qualifiers NOT_USED and 3..255. The confirmation goes to the requesting client only (one per station for the global
        common address). Returning c104.ResponseState.NONE sends no confirmation. A command with an information object address
        other than 0 is rejected (negative confirmation and COT 47).

        Resetting the application state is the job of the callable. After a positive confirmation of GENERAL_RESET the server
        closes the requesting connection and sends an end of initialization (c104.Coi.REMOTE_RESET) for the reset station(s)
        on the next started connection (IEC 60870-5-104 7.1). RESET_PENDING_INFO_WITH_TIME_TAG has no effect besides the
        callable: messages already queued for transmission are not dropped.

        The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
        response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.

        Example
        -------
        >>> def sv_on_reset_process(server: c104.Server, station: c104.Station | None, qualifier: c104.Qrp) -> c104.ResponseState:
        >>>     print("->@| Reset process {0} for {1}".format(qualifier, station))
        >>>     return c104.ResponseState.SUCCESS
        >>>
        >>> my_server.on_reset_process(callable=sv_on_reset_process)
        """
    def on_receive_asdu(self, callable: collections.abc.Callable[[Server, Peer, bytes], bool]) -> None:
        """
        set python callback that sees every received ASDU before the server handles it

        The callable gets the octets of the ASDU, from the type identification to the last information object, and the
        connection they arrived on. If it returns True it claims the ASDU: the server does nothing with it, sends no
        confirmation and no negative reply, calls no point callback and no **on_unexpected_message**. The answer, if any, is the
        caller's business (**Server.send_asdu**). If it returns False, raises or returns anything else, the server handles the
        ASDU as without callback.

        This covers every type identification, also those without information class (interrogation, clock synchronization,
        test command, file transfer, the private range). Two answers are given before the callable is asked: a test command
        C_TS_TA_1 to an unknown common address or with another cause than activation is answered negative. Frames without
        ASDU (S and U format) are not shown, see **on_receive_raw**. The sequence numbers are counted and acknowledged as
        for every I frame.

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Server, c104.Peer, bytes], bool]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        server: c104.Server
            server instance
        peer: c104.Peer
            connection the ASDU arrived on
        asdu: bytes
            octets of the ASDU

        Callable Returns
        ----------------
        bool
            True claims the ASDU, False leaves it to the server

        The callable runs on the communication thread of the connection and blocks it until it returns: no further message
        of this connection is handled meanwhile. **Server.stop()**, **Client.stop()** and every call that waits for a response
        of the remote side raise a **RuntimeError** in a callable.

        Example
        -------
        >>> def sv_on_receive_asdu(server: c104.Server, peer: c104.Peer, asdu: bytes) -> bool:
        >>>     if asdu[0] == c104.Type.C_IC_NA_1.value:
        >>>         # answer the interrogation with an ASDU of our own
        >>>         server.send_asdu(asdu=my_reply, peer=peer)
        >>>         return True
        >>>     return False
        >>>
        >>> my_server.on_receive_asdu(callable=sv_on_receive_asdu)
        """
    def send_asdu(self, asdu: bytes, peer: Peer | None = None) -> bool:
        """
        send the octets of an ASDU as they are

        Only the length is checked. Type identification, number of objects, cause of transmission, addresses and the
        information objects are sent unchanged, valid or not: this is a tool for conformance and security tests and for
        gateways. The server wraps the ASDU into an I frame and counts the sequence numbers.

        Parameters
        ----------
        asdu: bytes
            octets of the ASDU, from the type identification on
        peer: c104.Peer, optional
            send to this connection only (high priority queue). Without peer the ASDU is queued for every master like a spontaneous message (low priority queue)

        Returns
        -------
        bool
            True if the ASDU was queued; False if the server is not running; with peer: it is closed or not started or its queue is full; without peer: no connection is started and the mode has no event buffer. A full event buffer drops its oldest entries, the call returns True

        Raises
        ------
        ValueError
            the length is below the ASDU header (6 octets with the standard address sizes) or above 249 octets

        Example
        -------
        >>> # single point information ON at IOA 11, common address 47, spontaneous
        >>> my_server.send_asdu(asdu=bytes.fromhex("01 01 03 00 2f 00 0b 00 00 01"))
        """
    def send_raw(self, frame: bytes, peer: Peer) -> bool:
        """
        write octets to the socket of one connection as they are

        Nothing is checked and nothing is counted: start octet, length, control field and ASDU are the caller's business, and
        the octets may hold a part of an APDU or several of them. They pass through TLS if the connection uses it and are
        shown by **on_send_raw**. This is a tool for conformance and security tests.

        Warning
        -------
        The server does not count the frame. An I format frame leaves both sides with different sequence numbers, the
        client then closes the connection (wrong send sequence number) or does so once t1 expired for a frame the server
        never acknowledges. Use **send_asdu** to send an ASDU within the sequence.

        Parameters
        ----------
        frame: bytes
            octets to write, 1 to 65535
        peer: c104.Peer
            the connection to write to

        Returns
        -------
        bool
            True if all octets were written; False if the server is not running or the peer is closed

        Raises
        ------
        ValueError
            the frame is empty or longer than 65535 octets

        Example
        -------
        >>> # test frame activation (U format, TESTFR act)
        >>> my_server.send_raw(frame=bytes.fromhex("68 04 43 00 00 00"), peer=my_server.peers[0])
        """
    def on_send_raw(self, callable: collections.abc.Callable[[Server, bytes], None]) -> None:
        """
        set python callback that will be executed on outgoing message

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Server, bytes], None]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        server: c104.Server
            server instance
        data: bytes
            raw message bytes

        Callable Returns
        ----------------
        None

        The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
        response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
        **Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
        **Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
        thread after the call returned.

        Notifications are delivered in order by an internal thread. If the callable cannot keep up and 10000 notifications
        of this server are pending (on_receive_raw, on_send_raw, on_unexpected_message, on_late_command and the on_file_*
        notifications combined), further notifications are dropped and a warning is printed to stderr at most every 10 seconds.

        Example
        -------
        >>> def sv_on_send_raw(server: c104.Server, data: bytes) -> None:
        >>>     print("<--| {1} [{0}] | SERVER {2}:{3}".format(data.hex(), c104.explain_bytes(apdu=data), server.ip, server.port))
        >>>
        >>> my_server.on_send_raw(callable=sv_on_send_raw)
        """
    def on_late_command(self, callable: collections.abc.Callable[[Server, IncomingMessage, datetime.timedelta], None]) -> None:
        """
        set python callback that will be executed when a time-tagged command (C_SC_TA_1 .. C_BO_TA_1) is dropped because its time tag lies outside **Server.max_command_delay** (IEC 60870-5-104 clause 8)

        The command is never executed and no protocol answer is sent; this callback is the only trace of it.

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Server, c104.IncomingMessage, datetime.timedelta], None]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        server: c104.Server
            server instance
        message: c104.IncomingMessage
            the dropped command
        delay: datetime.timedelta
            server clock minus the time tag of the command; negative if the time tag lies in the future

        Callable Returns
        ----------------
        None

        The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
        response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.

        Notifications are delivered in order by an internal thread. If the callable cannot keep up and 10000 notifications
        of this server are pending (on_receive_raw, on_send_raw, on_unexpected_message, on_late_command and the on_file_*
        notifications combined), further notifications are dropped and a warning is printed to stderr at most every 10 seconds.

        Example
        -------
        >>> def sv_on_late_command(server: c104.Server, message: c104.IncomingMessage, delay: datetime.timedelta) -> None:
        >>>     print("->!| late command {0} at IOA {1}, delay {2}".format(message.type, message.io_address, delay))
        >>>
        >>> my_server.on_late_command(callable=sv_on_late_command)
        """
    def on_unexpected_message(self, callable: collections.abc.Callable[[Server, IncomingMessage, Umc], None]) -> None:
        """
        set python callback that will be executed on unexpected incoming messages

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.Server, c104.IncomingMessage, c104.Umc], None]
            callback function reference

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        server: c104.Server
            server instance
        message: c104.IncomingMessage
            incoming message
        cause: c104.Umc
            unexpected message cause

        Callable Returns
        ----------------
        None

        The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
        response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
        **Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
        **Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
        thread after the call returned.

        Notifications are delivered in order by an internal thread. If the callable cannot keep up and 10000 notifications
        of this server are pending (on_receive_raw, on_send_raw, on_unexpected_message, on_late_command and the on_file_*
        notifications combined), further notifications are dropped and a warning is printed to stderr at most every 10 seconds.

        Example
        -------
        >>> def sv_on_unexpected_message(server: c104.Server, message: c104.IncomingMessage, cause: c104.Umc) -> None:
        >>>     print("->?| {1} from CLIENT OA {0} | SERVER {2}:{3}".format(message.originator_address, cause, server.ip, server.port))
        >>>
        >>> my_server.on_unexpected_message(callable=sv_on_unexpected_message)
        """
    def remove_station(self, common_address: int) -> bool:
        """
        removes an existing station from this server

        Parameters
        ----------
        common_address: int
            station common address (value between 1 and 65534)

        Returns
        -------
        bool
            True if the station was successfully removed, otherwise False.

        Example
        -------
        >>> my_server.remove_station(common_address=12)
        """
    def start(self) -> None:
        """
        open local server socket for incoming connections

        Raises
        ------
        RuntimeError
            server thread failed to start

        Example
        -------
        >>> my_server.start()
        """
    def stop(self) -> None:
        """
        stop local server socket

        Raises
        ------
        RuntimeError
            if called from a callback, of this server or of another object: stop() waits for threads, and a callback must not wait

        Example
        -------
        >>> my_server.stop()
        """
    def transmit_batch(self, batch: Batch) -> bool:
        """
        transmit a batch object

        Parameters
        ----------
        batch: c104.Batch
            batch object to transmit

        Returns
        -------
        bool
            True if the batch was queued; False if it is empty, the server is not running, or no connection is started and the mode has no event buffer

        Example
        -------
        >>> success = my_server.transmit_batch(c104.Batch(cause=c104.Cot.SPONTANEOUS, points=[point1, point2, point3]))
        """
    @property
    def active_connection_count(self) -> int:
        """
        get number of active (open and not muted) connections to clients
        """
    @property
    def peers(self) -> tuple[Peer, ...]:
        """
        the open connections of clients (read-only)
        """
    @property
    def has_active_connections(self) -> bool:
        """
        test if the server has active (open and not muted) connections to clients
        """
    @property
    def has_open_connections(self) -> bool:
        """
        test if the server has open connections to clients
        """
    @property
    def has_stations(self) -> bool:
        """
        test if the server has at least one station
        """
    @property
    def ip(self) -> str:
        """
        ip address the server will accept connections on, "0.0.0.0" = any
        """
    @property
    def is_running(self) -> bool:
        """
        test if the server is running
        """
    @property
    def mode(self) -> ServerMode:
        """
        redundancy mode (IEC 60870-5-104 clause 10), fixed at construction (read-only)
        """
    @property
    def queued_message_count(self) -> int:
        """
        number of ASDUs waiting in the event buffers of the redundancy groups, summed over all groups; always 0 in mode CONNECTION_IS_REDUNDANCY_GROUP and before the first start (read-only)
        """
    @property
    def redundancy_groups(self) -> list[str]:
        """
        names of the redundancy groups added by add_redundancy_group (read-only)
        """
    @property
    def max_connections(self) -> int:
        """
        maximum number of open connections, 0 and 101..255 = 100, the limit of lib60870. While the server is running, a lower limit applies to new connections immediately, a higher limit takes effect at the next start(). Raises TypeError above 255.
        """
    @max_connections.setter
    def max_connections(self, value: int) -> None:
        """
        set maximum number of open connections

        Parameters
        ----------
        value: int
            maximum number of open connections, 0 = no limit

        Returns
        -------
        None

        Raises
        ------
        ValueError
            not a positive integer
        """
    @property
    def open_connection_count(self) -> int:
        """
        represents the number of open connections to clients
        """
    @property
    def port(self) -> int:
        """
        port number the server will accept connections on
        """
    @property
    def protocol_parameters(self) -> ProtocolParameters:
        """
        read and update protocol parameters (writes are only allowed while the server is stopped)
        """
    @property
    def stations(self) -> tuple[Station, ...]:
        """
        all local Station objects
        """
    @property
    def tick_rate_ms(self) -> int:
        """
        the servers tick rate in milliseconds
        """
    @property
    def select_timeout_ms(self) -> int:
        """
        how long the selection of a select-and-execute command stays valid, in milliseconds, fixed at construction (read-only)
        """
    def get_redundancy_group_clients(self, name: str) -> list[str]:
        """
        the client addresses a redundancy group was added with

        Parameters
        ----------
        name: str
            name of the redundancy group, as in ``redundancy_groups``

        Returns
        -------
        list[str]
            the allowed client addresses, empty for the group that takes every other client

        Raises
        ------
        ValueError
            no redundancy group has this name

        Example
        -------
        >>> my_server.get_redundancy_group_clients(name="control-centre")
        """
    @property
    def counter_freeze_enabled(self) -> bool:
        """
        accept counter interrogation commands that freeze or reset counters (FRZ 1..3), default False. **Any connected master can then freeze and reset the counters of this server.** Reading counters (FRZ 0) is always accepted.
        """
    @counter_freeze_enabled.setter
    def counter_freeze_enabled(self, value: bool) -> None:
        ...
    @property
    def send_activation_termination(self) -> bool:
        """
        send the activation termination (ACT_TERM) after the positive ACT_CON of executed direct commands too, default True (IEC 60870-5-101 7.4.7). False restores the behaviour before c104 3.0: ACT_TERM for select-and-execute commands only. ACT_TERM is built from the EXECUTE command and follows the ACT_CON and the return information; it is never sent after a negative ACT_CON, a SELECT or a select timeout, and not when on_receive returned c104.ResponseState.NONE.
        """
    @send_activation_termination.setter
    def send_activation_termination(self, value: bool) -> None:
        ...
    @property
    def setpoint_activation_termination(self) -> bool:
        """
        set-point commands get an activation termination, default True (optional in IEC 60870-5-101 7.4.7)
        """
    @setpoint_activation_termination.setter
    def setpoint_activation_termination(self, value: bool) -> None:
        ...
    @property
    def bitstring_activation_termination(self) -> bool:
        """
        bitstring commands (C_BO) get an activation termination, default False
        """
    @bitstring_activation_termination.setter
    def bitstring_activation_termination(self, value: bool) -> None:
        ...
    @property
    def max_command_delay(self) -> datetime.timedelta | None:
        """
        maximum allowed delay of time-tagged commands (C_SC_TA_1 .. C_BO_TA_1), default None = no check as before c104 3.0. A command whose time tag is older than the server clock minus this value, lies further in the future than this value, or is flagged invalid (IV) is dropped without any answer (IEC 60870-5-104 clause 8): no confirmation, no selection is created or consumed, on_receive is not called, only on_late_command is notified. Clock synchronization commands are not checked. Must be positive, otherwise ValueError is raised.
        """
    @max_command_delay.setter
    def max_command_delay(self, value: datetime.timedelta | None) -> None:
        ...
    @property
    def require_command_time_tag(self) -> bool:
        """
        refuse commands without time tag (C_SC_NA_1 .. C_BO_NA_1) with a negative mirror, cause UNKNOWN_TYPE_ID (44), default False. IEC 60870-5-104 9.5: towards a station either the commands without or with time tag are used, not both.
        """
    @require_command_time_tag.setter
    def require_command_time_tag(self, value: bool) -> None:
        ...
    @property
    def file_transfer_enabled(self) -> bool:
        """
        handle file transfer requests (types 120..127, IEC 60870-5-101 7.4.11), default False: they are answered with cause UNKNOWN_TYPE_ID (44) as before c104 3.0. One transfer at a time per connection, in either direction; frames of a transfer are accepted only from the connection that owns it.
        """
    @file_transfer_enabled.setter
    def file_transfer_enabled(self, value: bool) -> None:
        ...
    @property
    def max_file_size(self) -> int:
        """
        largest file in octets that is sent or received, default 1048576 (1 MiB), 1..16777215. Received data is bounded while it arrives. Raises ValueError outside the range.
        """
    @max_file_size.setter
    def max_file_size(self, value: int) -> None:
        ...
    @property
    def max_file_sections(self) -> int:
        """
        largest number of sections of a file, default 255, 1..255. Raises ValueError outside the range.
        """
    @max_file_sections.setter
    def max_file_sections(self, value: int) -> None:
        ...
    @property
    def file_transfer_timeout_ms(self) -> int:
        """
        supervision time of a file transfer step in milliseconds, default 3000; when it elapses the server aborts the transfer (as sender with LSQ 2, as receiver with SCQ 3, IEC 60870-5-101 7.4.11.2.7). Raises ValueError for 0.
        """
    @file_transfer_timeout_ms.setter
    def file_transfer_timeout_ms(self, value: int) -> None:
        ...
    @property
    def auto_end_of_initialization(self) -> bool:
        """
        every station sends an end of initialization (M_EI_NA_1, cause LOCAL_POWER_ON) when the first connection is started after start(), default True (IEC 60870-5-101 7.4.1, IEC 60870-5-104 10.3). Stations announcing a remote reset send REMOTE_RESET instead. False: LOCAL_POWER_ON is not sent, as before c104 3.0; REMOTE_RESET after a reset process command is still sent.
        """
    @auto_end_of_initialization.setter
    def auto_end_of_initialization(self, value: bool) -> None:
        ...
class ServerMode:
    """
    This enum contains the redundancy modes of a server (IEC 60870-5-104 clause 10): every connection is its own redundancy group with its own event buffer (default), all connections form one redundancy group, or the connections form redundancy groups by client IP address.
    """
    CONNECTION_IS_REDUNDANCY_GROUP: typing.ClassVar[ServerMode]
    MULTIPLE_REDUNDANCY_GROUPS: typing.ClassVar[ServerMode]
    SINGLE_REDUNDANCY_GROUP: typing.ClassVar[ServerMode]
    __members__: typing.ClassVar[dict[str, ServerMode]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
class ShortCmd(Information):
    """
    This class represents all specific short set point command information
    """
    def __init__(self, target: float, qualifier: UInt7 | int = UInt7(0), recorded_at: DateTime | datetime.datetime | None = None) -> None:
        """
        create a short set point command

        Parameters
        ----------
        target: float
            Target set-point value in 32-bit precision
        qualifier: c104.UInt7
            Qualifier of set-point command
        recorded_at: c104.DateTime | datetime.datetime, optional
            Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

        Example
        -------
        >>> short_cmd = c104.ShortCmd(target=-23.45, qualifier=c104.UInt7(123), recorded_at=datetime.datetime.now(datetime.timezone.utc))
        """
    @property
    def qualifier(self) -> UInt7:
        """
        the command qualifier information
        """
    @property
    def quality(self) -> None:
        """
        This information does not contain quality information.
        """
    @property
    def target(self) -> float:
        """
        the value

        Transmitted as IEEE-754 single precision (32 bit), so values that are not
        exactly representable lose precision (e.g. 23.45 becomes
        23.450000762939453). Compare with a tolerance (e.g. assertAlmostEqual).
        """
    @property
    def value(self) -> float:
        """
        references property ``target``

        The setter is available via point.value=xyz
        """
class ShortInfo(Information):
    """
    This class represents all specific short measurement point information
    """
    def __init__(self, actual: float, quality: Quality = Quality(), recorded_at: DateTime | datetime.datetime | None = None) -> None:
        """
        create short measurement information

        Parameters
        ----------
        actual: float
            Actual measurement value in 32-bit precision
        quality: c104.Quality
            Quality information
        recorded_at: c104.DateTime | datetime.datetime, optional
            Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

        Example
        -------
        >>> short_info = c104.ShortInfo(actual=23.45, quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
        """
    @property
    def actual(self) -> float:
        """
        the value

        Transmitted as IEEE-754 single precision (32 bit), so values that are not
        exactly representable lose precision (e.g. 23.45 becomes
        23.450000762939453). Compare with a tolerance (e.g. assertAlmostEqual).
        """
    @property
    def quality(self) -> Quality:
        """
        the quality

        The setter is available via point.quality=xyz
        """
    @property
    def value(self) -> float:
        """
        references property ``actual``

        The setter is available via point.value=xyz
        """
class SingleCmd(Information):
    """
    This class represents all specific single command information
    """
    def __init__(self, on: bool, qualifier: Qoc | int = Qoc.NONE, recorded_at: DateTime | datetime.datetime | None = None) -> None:
        """
        create a single command

        Parameters
        ----------
        on: bool
            Single command value
        qualifier: c104.Qoc | int
            Qualifier of command, 0..31 (4..31 are reserved)
        recorded_at: c104.DateTime | datetime.datetime, optional
            Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

        Example
        -------
        >>> single_cmd = c104.SingleCmd(on=True, qualifier=c104.Qoc.SHORT_PULSE, recorded_at=datetime.datetime.now(datetime.timezone.utc))
        """
    @property
    def on(self) -> bool:
        """
        the value
        """
    @property
    def qualifier(self) -> Qoc | int:
        """
        the command qualifier information, int for the reserved values 4..31
        """
    @property
    def quality(self) -> None:
        """
        This information does not contain quality information.
        """
    @property
    def value(self) -> bool:
        """
        references property ``on``

        The setter is available via point.value=xyz
        """
class SingleInfo(Information):
    """
    This class represents all specific single point information
    """
    def __init__(self, on: bool, quality: Quality = Quality(), recorded_at: DateTime | datetime.datetime | None = None) -> None:
        """
        create single information

        Parameters
        ----------
        on: bool
            Single status value
        quality: c104.Quality
            Quality information
        recorded_at: c104.DateTime | datetime.datetime, optional
            Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

        Example
        -------
        >>> single_info = c104.SingleInfo(on=True, quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
        """
    @property
    def on(self) -> bool:
        """
        the value
        """
    @property
    def quality(self) -> Quality:
        """
        the quality

        The setter is available via point.quality=xyz
        """
    @property
    def value(self) -> bool:
        """
        references property ``on``

        The setter is available via point.value=xyz
        """
class StartEvents:
    """
    This enum contains all start event bits to interpret and manipulate protection equipment messages.
    """
    General: typing.ClassVar[StartEvents]
    InEarthCurrent: typing.ClassVar[StartEvents]
    PhaseL1: typing.ClassVar[StartEvents]
    PhaseL2: typing.ClassVar[StartEvents]
    PhaseL3: typing.ClassVar[StartEvents]
    ReverseDirection: typing.ClassVar[StartEvents]
    __members__: typing.ClassVar[dict[str, StartEvents]]
    def is_any(self) -> bool:
        """
        test if there are any bits set
        """
    def is_none(self) -> bool:
        """
        test if no bits are set
        """
    @property
    def value(self) -> int:
        """
        combined bits in integer representation
        """
    @property
    def name(self) -> str:
        ...
    def __init__(self, value: int = 0) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
    def __and__(self, other: StartEvents) -> StartEvents:
        ...
    def __or__(self, other: StartEvents) -> StartEvents:
        ...
    def __xor__(self, other: StartEvents) -> StartEvents:
        ...
    def __contains__(self, flag: StartEvents) -> bool:
        ...
class Station:
    """
    This class represents local or remote stations and provides access to meta information and containing points
    """
    def add_magic_point(self, io_address: int) -> Point | None:
        """
        add a magic point to this station and return the point object

        A magic point has a fixed information object address, but no fixed information class: ``point.info``
        accepts every class that can define a point, and ``point.type`` follows it. Before the first assignment
        ``point.info`` and ``point.type`` are None. A magic point takes no part in interrogation, counter
        interrogation, periodic transmission, background scan and batches; ``report_ms``, ``groups``,
        ``related_io_address``, ``command_mode`` SELECT_AND_EXECUTE and the transmission options are refused.
        It is a tool for conformance and security tests, not for regular operation.

        Parameters
        ----------
        io_address: int
            point information object address (value between 0 and 16777215)

        Returns
        -------
        c104.Point, optional
            point object, if point was added, otherwise None

        Raises
        ------
        ValueError
            io_address is invalid
        RuntimeError
            the station's server or client no longer exists

        Example
        -------
        >>> magic = sv_station_1.add_magic_point(io_address=99)
        >>> magic.info = c104.SingleInfo(True)
        >>> magic.type
        <Type.M_SP_NA_1: 1>
        >>> magic.info = c104.ShortInfo(1.5, recorded_at=c104.DateTime.now())
        >>> magic.type
        <Type.M_ME_TF_1: 36>
        """
    def add_point(self, io_address: int, info: Information | None = None, report_ms: int = 0, related_io_address: int | None = None, related_io_autoreturn: bool = False, command_mode: CommandMode = CommandMode.DIRECT, type: Type | None = None, timestamped: bool | None = None) -> Point | None:
        """
        add a point to this station and return the point object

        The class of ``info`` defines the point; the point stores a copy of it. Exactly one of ``info`` and ``type`` must be given. A ``c104.Type`` passed as second positional argument (v2 call style) is taken as ``type``.

        Parameters
        ----------
        io_address: int
            point information object address (value between 0 and 16777215)
        info: c104.Information, optional
            initial information of the point, its class defines the point type
        report_ms: int
            automatic reporting interval in milliseconds (monitoring points server-sided only), 0 = disabled
        related_io_address: int, optional
            related monitoring point identified by information object address, that should be auto transmitted on incoming client command (for control points server-sided only)
        related_io_autoreturn: bool
            transmit the related point automatically after an accepted client command (for control points server-sided only)
        command_mode: c104.CommandMode
            command transmission mode (direct or select-and-execute)
        type: c104.Type, optional
            **deprecated**, emits a DeprecationWarning: equals ``info=c104.Information.from_type(type)`` with ``timestamped`` True for types with time tag
        timestamped: bool, optional
            transmit with time tag by default, see ``c104.Point.timestamped``. None: True if ``info.recorded_at`` is set or the class exists with time tag only, for ``type`` True if the type carries a time tag

        Returns
        -------
        c104.Point, optional
            point object, if point was added, else None

        Raises
        ------
        TypeError
            neither or both of info and type are given
        ValueError
            io_address, info or type is invalid, or the information class has no form as requested by timestamped
        ValueError
            report_ms is set, but the point is client-sided or no state, measured value or counter, or report_ms is not a multiple of tick_rate_ms of the server
        ValueError
            related_io_autoreturn is set, but related_io_address is not set
        ValueError
            related_io_autoreturn is set, but the point is not a command, or related_io_address is set on a client-sided point
        RuntimeError
            the station's server or client no longer exists

        Example
        -------
        >>> point_1 = sv_station_1.add_point(io_address=10, info=c104.ShortInfo(0.0))
        >>> point_2 = sv_station_1.add_point(io_address=11, info=c104.ShortInfo(0.0), report_ms=1000)
        >>> point_3 = sv_station_1.add_point(io_address=12, info=c104.ShortCmd(0.0), related_io_address=point_2.io_address, related_io_autoreturn=True, command_mode=c104.CommandMode.SELECT_AND_EXECUTE)
        >>> point_4 = sv_station_1.add_point(io_address=13, info=c104.SingleInfo(False), timestamped=True)
        """
    def get_group(self, group: int, counter: bool = False) -> tuple[Point, ...]:
        """
        points of an interrogation group or a counter interrogation group

        Parameters
        ----------
        group: int
            interrogation group 1..16, or counter interrogation group 1..4 if counter is True
        counter: bool
            select a counter interrogation group

        Returns
        -------
        tuple[c104.Point, ...]
            members ascending by information object address

        Raises
        ------
        ValueError
            group is out of range

        Example
        -------
        >>> members = sv_station_1.get_group(group=3)
        """
    def get_point(self, io_address: int) -> Point | None:
        """
        get a point object via information object address

        Parameters
        ----------
        io_address: int
            point information object address (value between 0 and 16777215)

        Returns
        -------
        c104.Point, optional
            point object, if found, else None

        Example
        -------
        >>> point_11 = my_station.get_point(io_address=11)
        """
    def remove_point(self, io_address: int) -> bool:
        """
        remove an existing point from this station

        Parameters
        ----------
        io_address: int
            point information object address (value between 0 and 16777215)

        Returns
        -------
        bool
            True if the point was successfully removed, otherwise False.

        Example
        -------
        >>> sv_station_1.remove_point(io_address=17)
        """
    def transmit_file_directory(self, entries: list[FileInfo]) -> None:
        """
        send the file directory of this server-sided station spontaneously (F_DR_TA_1, cause SPONTANEOUS) to all clients, for example after a file was created or deleted (IEC 60870-5-101 7.4.11.1.2)

        Runs of consecutive information object addresses share an ASDU (sequence flag, 101 7.3.6.7); the module sets LFD on the last entry and FA on files in transfer.

        Parameters
        ----------
        entries: list[c104.FileInfo]
            files and subdirectories

        Returns
        -------
        None

        Raises
        ------
        ValueError
            the station is client-sided or its server no longer exists

        Example
        -------
        >>> sv_station.transmit_file_directory(entries=[c104.FileInfo(io_address=100, name_of_file=1, length=1234)])
        """
    def signal_initialized(self, cause: Coi) -> None:
        """
        signal end of initialization for this station to connected clients

        Parameters
        ----------
        cause: c104.Coi
            what caused the (re-)initialization procedure

        Returns
        -------
        None

        Raises
        ------
        RuntimeError
            the station is client-sided

        Example
        -------
        >>> my_station.signal_initialized(cause=c104.Coi.REMOTE_RESET)
        """
    @property
    def auto_time_substituted(self) -> bool:
        """
        time tags the module takes from processed_at because a point has no recorded_at are flagged substituted (default: False)
        """
    @auto_time_substituted.setter
    def auto_time_substituted(self, value: bool) -> None:
        ...
    @property
    def clock_sync_timeout(self) -> datetime.timedelta | None:
        """
        clock synchronization supervision of a server station (IEC 60870-5-104 7.6, default: None = not supervised). While no clock synchronization was accepted since the server started, or the last one is older than this interval, every outgoing time tag of the station is flagged invalid. Raises ValueError if not positive or set on a client station.
        """
    @clock_sync_timeout.setter
    def clock_sync_timeout(self, value: datetime.timedelta | None) -> None:
        ...
    @property
    def clock_synchronized(self) -> bool:
        """
        a clock synchronization was accepted (on_clock_sync returned SUCCESS) since the server started and, if clock_sync_timeout is set, not longer ago than clock_sync_timeout
        """
    @property
    def common_address(self) -> int:
        """
        common address of this station (1-65534)
        """
    @property
    def connection(self) -> Connection | None:
        """
        parent Connection of non-local station
        """
    @property
    def daylight_saving_time(self) -> bool:
        """
        the station's wall clock currently includes summer time (+1 h); set and reset it at the transitions (default: False)
        """
    @daylight_saving_time.setter
    def daylight_saving_time(self, value: bool) -> None:
        ...
    @property
    def has_points(self) -> bool:
        """
        test if the station has at least one point
        """
    @property
    def is_local(self) -> bool:
        """
        test if the station is local (has sever) or remote (has connection) one
        """
    @property
    def points(self) -> tuple[Point, ...]:
        """
        all Point objects
        """
    @property
    def server(self) -> Server | None:
        """
        parent Server of local station
        """
    @property
    def background_scan_ms(self) -> int:
        """
        interval in milliseconds of the background scan of this server-sided station, 0 = off (default). Every state and measured value point without a report_ms of its own and with interrogation_enabled is sent with cause BACKGROUND_SCAN, without time tag, with low priority (IEC 60870-5-101 7.4.13). Raises ValueError for client-sided stations.
        """
    @background_scan_ms.setter
    def background_scan_ms(self, value: int) -> None:
        ...
    @property
    def time_day_of_week(self) -> bool:
        """
        fill the day-of-week field of outgoing time tags, else it is 0 (not used) (default: False, IEC 60870-5-104 9.6)
        """
    @time_day_of_week.setter
    def time_day_of_week(self, value: bool) -> None:
        ...
    @property
    def time_summer_bit(self) -> bool:
        """
        send the SU bit of outgoing time tags; when False the SU bit is 0, summer time is only part of the wall clock, and incoming wall clocks without SU bit are assumed to include summer time while daylight_saving_time is set (default: False, IEC 60870-5-104 9.6)
        """
    @time_summer_bit.setter
    def time_summer_bit(self, value: bool) -> None:
        ...
    @property
    def timezone_offset(self) -> datetime.timedelta:
        """
        offset of the station's wall clock from UTC, without summer time (default: 0, UTC). Outgoing time tags are expressed in this timezone (same instant), incoming time tags are decoded with it. Raises ValueError outside -24 h..+24 h or for fractions of a second.
        """
    @timezone_offset.setter
    def timezone_offset(self, value: datetime.timedelta) -> None:
        ...
class StatusAndChanged(Information):
    """
    This class represents all specific packed status point information with change detection
    """
    def __init__(self, status: PackedSingle, changed: PackedSingle = PackedSingle(), quality: Quality = Quality(), recorded_at: DateTime | datetime.datetime | None = None) -> None:
        """
        create packed status information with change detection

        Parameters
        ----------
        status: c104.PackedSingle
            Set of current single values
        changed: c104.PackedSingle
            Set of changed single values
        quality: c104.Quality
            Quality information
        recorded_at: c104.DateTime | datetime.datetime, optional
            Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

        Example
        -------
        >>> status_and_changed = c104.StatusAndChanged(status=c104.PackedSingle.I0|c104.PackedSingle.I5, changed=c104.PackedSingle(15), quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
        """
    @property
    def changed(self) -> PackedSingle:
        """
        the changed information
        """
    @property
    def quality(self) -> Quality:
        """
        the quality

        The setter is available via point.quality=xyz
        """
    @property
    def status(self) -> PackedSingle:
        """
        the current status
        """
    @property
    def value(self) -> PackedSingle:
        """
        references property ``status``

        The setter is available via point.value=xyz
        """
class Step:
    """
    This enum contains all valid IEC60870 step command values to interpret and send step commands.
    """
    HIGHER: typing.ClassVar[Step]
    INVALID_0: typing.ClassVar[Step]
    INVALID_3: typing.ClassVar[Step]
    LOWER: typing.ClassVar[Step]
    __members__: typing.ClassVar[dict[str, Step]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
class StepCmd(Information):
    """
    This class represents all specific step command information
    """
    def __init__(self, direction: Step, qualifier: Qoc | int = Qoc.NONE, recorded_at: DateTime | datetime.datetime | None = None) -> None:
        """
        create a step command

        Parameters
        ----------
        direction: c104.Step
            Step command direction value, LOWER or HIGHER (INVALID_0 and INVALID_3 raise ValueError, IEC 60870-5-101 7.2.6.17)
        qualifier: c104.Qoc | int
            Qualifier of command, 0..31 (4..31 are reserved)
        recorded_at: c104.DateTime | datetime.datetime, optional
            Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

        Example
        -------
        >>> step_cmd = c104.StepCmd(direction=c104.Step.HIGHER, qualifier=c104.Qoc.SHORT_PULSE, recorded_at=datetime.datetime.now(datetime.timezone.utc))
        """
    @property
    def direction(self) -> Step:
        """
        the value
        """
    @property
    def qualifier(self) -> Qoc | int:
        """
        the command qualifier information, int for the reserved values 4..31
        """
    @property
    def quality(self) -> None:
        """
        This information does not contain quality information.
        """
    @property
    def value(self) -> Step:
        """
        references property ``direction``

        The setter is available via point.value=xyz
        """
class StepInfo(Information):
    """
    This class represents all specific step point information
    """
    def __init__(self, position: Int7 | int, transient: bool = False, quality: Quality = Quality(), recorded_at: DateTime | datetime.datetime | None = None) -> None:
        """
        create step information

        Parameters
        ----------
        position: c104.Int7
            Current transformer step position value
        transient: bool
            Indicator, if transformer is currently in step change procedure
        quality: c104.Quality
            Quality information
        recorded_at: c104.DateTime | datetime.datetime, optional
            Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

        Example
        -------
        >>> step_info = c104.StepInfo(position=c104.Int7(2), transient=False, quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
        """
    @property
    def position(self) -> Int7:
        """
        the value
        """
    @property
    def quality(self) -> Quality:
        """
        the quality

        The setter is available via point.quality=xyz
        """
    @property
    def transient(self) -> bool:
        """
        if the position is transient
        """
    @property
    def value(self) -> Int7:
        """
        references property ``position``

        The setter is available via point.value=xyz
        """
class TlsCipher:
    """
    This enum contains all TLS cipher suites known to mbedtls. Only a subset is compiled into the bundled mbedtls,
    suites without encryption (*_WITH_NULL_*) are rejected by TransportSecurity.set_ciphers().
    """
    RSA_WITH_NULL_MD5: typing.ClassVar[TlsCipher]
    RSA_WITH_NULL_SHA: typing.ClassVar[TlsCipher]
    PSK_WITH_NULL_SHA: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_NULL_SHA: typing.ClassVar[TlsCipher]
    RSA_PSK_WITH_NULL_SHA: typing.ClassVar[TlsCipher]
    RSA_WITH_AES_128_CBC_SHA: typing.ClassVar[TlsCipher]
    DHE_RSA_WITH_AES_128_CBC_SHA: typing.ClassVar[TlsCipher]
    RSA_WITH_AES_256_CBC_SHA: typing.ClassVar[TlsCipher]
    DHE_RSA_WITH_AES_256_CBC_SHA: typing.ClassVar[TlsCipher]
    RSA_WITH_NULL_SHA256: typing.ClassVar[TlsCipher]
    RSA_WITH_AES_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    RSA_WITH_AES_256_CBC_SHA256: typing.ClassVar[TlsCipher]
    RSA_WITH_CAMELLIA_128_CBC_SHA: typing.ClassVar[TlsCipher]
    DHE_RSA_WITH_CAMELLIA_128_CBC_SHA: typing.ClassVar[TlsCipher]
    DHE_RSA_WITH_AES_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    DHE_RSA_WITH_AES_256_CBC_SHA256: typing.ClassVar[TlsCipher]
    RSA_WITH_CAMELLIA_256_CBC_SHA: typing.ClassVar[TlsCipher]
    DHE_RSA_WITH_CAMELLIA_256_CBC_SHA: typing.ClassVar[TlsCipher]
    PSK_WITH_AES_128_CBC_SHA: typing.ClassVar[TlsCipher]
    PSK_WITH_AES_256_CBC_SHA: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_AES_128_CBC_SHA: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_AES_256_CBC_SHA: typing.ClassVar[TlsCipher]
    RSA_PSK_WITH_AES_128_CBC_SHA: typing.ClassVar[TlsCipher]
    RSA_PSK_WITH_AES_256_CBC_SHA: typing.ClassVar[TlsCipher]
    RSA_WITH_AES_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    RSA_WITH_AES_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    DHE_RSA_WITH_AES_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    DHE_RSA_WITH_AES_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    PSK_WITH_AES_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    PSK_WITH_AES_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_AES_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_AES_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    RSA_PSK_WITH_AES_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    RSA_PSK_WITH_AES_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    PSK_WITH_AES_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    PSK_WITH_AES_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    PSK_WITH_NULL_SHA256: typing.ClassVar[TlsCipher]
    PSK_WITH_NULL_SHA384: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_AES_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_AES_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_NULL_SHA256: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_NULL_SHA384: typing.ClassVar[TlsCipher]
    RSA_PSK_WITH_AES_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    RSA_PSK_WITH_AES_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    RSA_PSK_WITH_NULL_SHA256: typing.ClassVar[TlsCipher]
    RSA_PSK_WITH_NULL_SHA384: typing.ClassVar[TlsCipher]
    RSA_WITH_CAMELLIA_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    DHE_RSA_WITH_CAMELLIA_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    RSA_WITH_CAMELLIA_256_CBC_SHA256: typing.ClassVar[TlsCipher]
    DHE_RSA_WITH_CAMELLIA_256_CBC_SHA256: typing.ClassVar[TlsCipher]
    ECDH_ECDSA_WITH_NULL_SHA: typing.ClassVar[TlsCipher]
    ECDH_ECDSA_WITH_AES_128_CBC_SHA: typing.ClassVar[TlsCipher]
    ECDH_ECDSA_WITH_AES_256_CBC_SHA: typing.ClassVar[TlsCipher]
    ECDHE_ECDSA_WITH_NULL_SHA: typing.ClassVar[TlsCipher]
    ECDHE_ECDSA_WITH_AES_128_CBC_SHA: typing.ClassVar[TlsCipher]
    ECDHE_ECDSA_WITH_AES_256_CBC_SHA: typing.ClassVar[TlsCipher]
    ECDH_RSA_WITH_NULL_SHA: typing.ClassVar[TlsCipher]
    ECDH_RSA_WITH_AES_128_CBC_SHA: typing.ClassVar[TlsCipher]
    ECDH_RSA_WITH_AES_256_CBC_SHA: typing.ClassVar[TlsCipher]
    ECDHE_RSA_WITH_NULL_SHA: typing.ClassVar[TlsCipher]
    ECDHE_RSA_WITH_AES_128_CBC_SHA: typing.ClassVar[TlsCipher]
    ECDHE_RSA_WITH_AES_256_CBC_SHA: typing.ClassVar[TlsCipher]
    ECDHE_ECDSA_WITH_AES_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    ECDHE_ECDSA_WITH_AES_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    ECDH_ECDSA_WITH_AES_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    ECDH_ECDSA_WITH_AES_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    ECDHE_RSA_WITH_AES_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    ECDHE_RSA_WITH_AES_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    ECDH_RSA_WITH_AES_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    ECDH_RSA_WITH_AES_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    ECDHE_ECDSA_WITH_AES_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    ECDHE_ECDSA_WITH_AES_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    ECDH_ECDSA_WITH_AES_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    ECDH_ECDSA_WITH_AES_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    ECDHE_RSA_WITH_AES_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    ECDHE_RSA_WITH_AES_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    ECDH_RSA_WITH_AES_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    ECDH_RSA_WITH_AES_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    ECDHE_PSK_WITH_AES_128_CBC_SHA: typing.ClassVar[TlsCipher]
    ECDHE_PSK_WITH_AES_256_CBC_SHA: typing.ClassVar[TlsCipher]
    ECDHE_PSK_WITH_AES_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    ECDHE_PSK_WITH_AES_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    ECDHE_PSK_WITH_NULL_SHA: typing.ClassVar[TlsCipher]
    ECDHE_PSK_WITH_NULL_SHA256: typing.ClassVar[TlsCipher]
    ECDHE_PSK_WITH_NULL_SHA384: typing.ClassVar[TlsCipher]
    RSA_WITH_ARIA_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    RSA_WITH_ARIA_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    DHE_RSA_WITH_ARIA_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    DHE_RSA_WITH_ARIA_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    ECDHE_ECDSA_WITH_ARIA_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    ECDHE_ECDSA_WITH_ARIA_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    ECDH_ECDSA_WITH_ARIA_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    ECDH_ECDSA_WITH_ARIA_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    ECDHE_RSA_WITH_ARIA_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    ECDHE_RSA_WITH_ARIA_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    ECDH_RSA_WITH_ARIA_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    ECDH_RSA_WITH_ARIA_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    RSA_WITH_ARIA_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    RSA_WITH_ARIA_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    DHE_RSA_WITH_ARIA_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    DHE_RSA_WITH_ARIA_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    ECDHE_ECDSA_WITH_ARIA_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    ECDHE_ECDSA_WITH_ARIA_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    ECDH_ECDSA_WITH_ARIA_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    ECDH_ECDSA_WITH_ARIA_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    ECDHE_RSA_WITH_ARIA_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    ECDHE_RSA_WITH_ARIA_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    ECDH_RSA_WITH_ARIA_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    ECDH_RSA_WITH_ARIA_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    PSK_WITH_ARIA_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    PSK_WITH_ARIA_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_ARIA_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_ARIA_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    RSA_PSK_WITH_ARIA_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    RSA_PSK_WITH_ARIA_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    PSK_WITH_ARIA_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    PSK_WITH_ARIA_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_ARIA_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_ARIA_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    RSA_PSK_WITH_ARIA_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    RSA_PSK_WITH_ARIA_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    ECDHE_PSK_WITH_ARIA_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    ECDHE_PSK_WITH_ARIA_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    ECDHE_ECDSA_WITH_CAMELLIA_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    ECDHE_ECDSA_WITH_CAMELLIA_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    ECDH_ECDSA_WITH_CAMELLIA_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    ECDH_ECDSA_WITH_CAMELLIA_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    ECDHE_RSA_WITH_CAMELLIA_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    ECDHE_RSA_WITH_CAMELLIA_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    ECDH_RSA_WITH_CAMELLIA_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    ECDH_RSA_WITH_CAMELLIA_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    RSA_WITH_CAMELLIA_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    RSA_WITH_CAMELLIA_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    DHE_RSA_WITH_CAMELLIA_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    DHE_RSA_WITH_CAMELLIA_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    ECDHE_ECDSA_WITH_CAMELLIA_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    ECDHE_ECDSA_WITH_CAMELLIA_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    ECDH_ECDSA_WITH_CAMELLIA_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    ECDH_ECDSA_WITH_CAMELLIA_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    ECDHE_RSA_WITH_CAMELLIA_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    ECDHE_RSA_WITH_CAMELLIA_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    ECDH_RSA_WITH_CAMELLIA_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    ECDH_RSA_WITH_CAMELLIA_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    PSK_WITH_CAMELLIA_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    PSK_WITH_CAMELLIA_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_CAMELLIA_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_CAMELLIA_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    RSA_PSK_WITH_CAMELLIA_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    RSA_PSK_WITH_CAMELLIA_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    PSK_WITH_CAMELLIA_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    PSK_WITH_CAMELLIA_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_CAMELLIA_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_CAMELLIA_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    RSA_PSK_WITH_CAMELLIA_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    RSA_PSK_WITH_CAMELLIA_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    ECDHE_PSK_WITH_CAMELLIA_128_CBC_SHA256: typing.ClassVar[TlsCipher]
    ECDHE_PSK_WITH_CAMELLIA_256_CBC_SHA384: typing.ClassVar[TlsCipher]
    RSA_WITH_AES_128_CCM: typing.ClassVar[TlsCipher]
    RSA_WITH_AES_256_CCM: typing.ClassVar[TlsCipher]
    DHE_RSA_WITH_AES_128_CCM: typing.ClassVar[TlsCipher]
    DHE_RSA_WITH_AES_256_CCM: typing.ClassVar[TlsCipher]
    RSA_WITH_AES_128_CCM_8: typing.ClassVar[TlsCipher]
    RSA_WITH_AES_256_CCM_8: typing.ClassVar[TlsCipher]
    DHE_RSA_WITH_AES_128_CCM_8: typing.ClassVar[TlsCipher]
    DHE_RSA_WITH_AES_256_CCM_8: typing.ClassVar[TlsCipher]
    PSK_WITH_AES_128_CCM: typing.ClassVar[TlsCipher]
    PSK_WITH_AES_256_CCM: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_AES_128_CCM: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_AES_256_CCM: typing.ClassVar[TlsCipher]
    PSK_WITH_AES_128_CCM_8: typing.ClassVar[TlsCipher]
    PSK_WITH_AES_256_CCM_8: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_AES_128_CCM_8: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_AES_256_CCM_8: typing.ClassVar[TlsCipher]
    ECDHE_ECDSA_WITH_AES_128_CCM: typing.ClassVar[TlsCipher]
    ECDHE_ECDSA_WITH_AES_256_CCM: typing.ClassVar[TlsCipher]
    ECDHE_ECDSA_WITH_AES_128_CCM_8: typing.ClassVar[TlsCipher]
    ECDHE_ECDSA_WITH_AES_256_CCM_8: typing.ClassVar[TlsCipher]
    ECJPAKE_WITH_AES_128_CCM_8: typing.ClassVar[TlsCipher]
    ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256: typing.ClassVar[TlsCipher]
    ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256: typing.ClassVar[TlsCipher]
    DHE_RSA_WITH_CHACHA20_POLY1305_SHA256: typing.ClassVar[TlsCipher]
    PSK_WITH_CHACHA20_POLY1305_SHA256: typing.ClassVar[TlsCipher]
    ECDHE_PSK_WITH_CHACHA20_POLY1305_SHA256: typing.ClassVar[TlsCipher]
    DHE_PSK_WITH_CHACHA20_POLY1305_SHA256: typing.ClassVar[TlsCipher]
    RSA_PSK_WITH_CHACHA20_POLY1305_SHA256: typing.ClassVar[TlsCipher]
    TLS1_3_AES_128_GCM_SHA256: typing.ClassVar[TlsCipher]
    TLS1_3_AES_256_GCM_SHA384: typing.ClassVar[TlsCipher]
    TLS1_3_CHACHA20_POLY1305_SHA256: typing.ClassVar[TlsCipher]
    TLS1_3_AES_128_CCM_SHA256: typing.ClassVar[TlsCipher]
    TLS1_3_AES_128_CCM_8_SHA256: typing.ClassVar[TlsCipher]
    __members__: typing.ClassVar[dict[str, TlsCipher]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
class TlsEventLevel:
    """
    This enum contains the severity levels of TLS security events.
    """
    INFO: typing.ClassVar[TlsEventLevel]
    WARNING: typing.ClassVar[TlsEventLevel]
    INCIDENT: typing.ClassVar[TlsEventLevel]
    __members__: typing.ClassVar[dict[str, TlsEventLevel]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
class TlsVersion:
    """
    This enum contains all TLS versions known to lib60870. Only TLS_1_2 and TLS_1_3 are supported by the bundled
    mbedtls, older versions are rejected by TransportSecurity.set_version().
    """
    NOT_SELECTED: typing.ClassVar[TlsVersion]
    SSL_3_0: typing.ClassVar[TlsVersion]
    TLS_1_0: typing.ClassVar[TlsVersion]
    TLS_1_1: typing.ClassVar[TlsVersion]
    TLS_1_2: typing.ClassVar[TlsVersion]
    TLS_1_3: typing.ClassVar[TlsVersion]
    __members__: typing.ClassVar[dict[str, TlsVersion]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
class TransportSecurity:
    """
    This class is responsible for configuring transport layer security (TLS) for both servers and clients.
    Once an instance is assigned to a client or server, it becomes read-only and cannot be modified further.
    An instance can be shared by several servers or by several clients, but not by a server and a client (ValueError).
    """
    def __init__(self, validate: bool = True, only_known: bool = True) -> None:
        """
        Create a transport layer configuration

        Parameters
        ----------
        validate: bool
            validate the certificate chain of communication partners against the configured CA certificates, including the validity period
        only_known: bool
            accept communication only from partners with certificate added to the list of allowed remote certificates

        **Warning:** ``validate=False`` together with ``only_known=False`` performs **no peer authentication** at all: any peer
        presenting a certificate chain is accepted, which is equivalent to anonymous TLS. Keep at least one of both enabled.

        With ``validate=True`` and ``only_known=False`` every device holding a certificate issued by one of the configured CAs is
        accepted, so any device certified by the same CA can impersonate the partner. Clients should additionally call
        **set_hostname_verification()** to bind the connection to the expected server certificate, or use ``only_known=True``
        together with **add_allowed_remote_certificate()**.

        Example
        -------
        >>> tls = c104.TransportSecurity(validate=True, only_known=False)
        >>> tls.set_ca_certificate(cert="certs/ca.crt")
        >>> tls.set_hostname_verification(hostname="server.example.com")
        """
    def add_allowed_remote_certificate(self, cert: str) -> None:
        """
        add a trusted communication partners x509 certificate from file

        Parameters
        ----------
        cert: str
            path to trusted communication partners certificate file

        Returns
        -------
        None

        Raises
        ------
        ValueError
            config is readonly and cannot be modified further
        ValueError
            failed to load the certificate file

        Example
        -------
        >>> tls = c104.TransportSecurity(validate=True, only_known=False)
        >>> tls.add_allowed_remote_certificate(cert="certs/client2.crt")
        """
    def on_event(self, callable: collections.abc.Callable[[TransportSecurity, TlsEventLevel, int, str, str], None]) -> None:
        """
        set python callback that will be executed on TLS security events

        TLS security events are reported for failed handshakes (e.g. certificate not trusted, expired or revoked, common name
        mismatch, no shared cipher), insecure TLS versions, and session establishment, renegotiation and resumption.
        The callback only reports events, it cannot change the decision taken by the TLS layer. Unlike the other settings,
        the callback can also be set or changed after the configuration has been passed to a client or server.
        The callback runs on a thread of its own, shortly after the event, and events arrive in the order they were raised.
        The TLS layer raises them while it holds internal locks, so the callback is not called from there: it may send without waiting and disconnect.

        Parameters
        ----------
        callable: collections.abc.Callable[[c104.TransportSecurity, c104.TlsEventLevel, int, str, str], None]
            callback function reference, or None to remove the callback

        Returns
        -------
        None

        Raises
        ------
        ValueError
            callable signature does not match exactly

        **Callable signature**

        Callable Parameters
        -------------------
        tls: c104.TransportSecurity
            transport security instance
        level: c104.TlsEventLevel
            severity of the event
        code: int
            lib60870 TLS event code (TLS_EVENT_CODE_* in lib60870's tls_config.h), e.g. 14 for certificate not trusted
        message: str
            human-readable description of the event
        peer: str
            address of the remote peer, or an empty string if unknown

        Callable Returns
        ----------------
        None

        If the callable raises an exception, the exception is passed to **sys.unraisablehook** with the callable as object and
        the callable stays registered.

        The callable runs on an internal thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
        response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
        **Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
        **Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
        thread after the call returned.

        Dropping the last reference to the **c104.TransportSecurity** instance, the **c104.Server**, the **c104.Client** or a
        **c104.Connection** from within the callable is safe. The TLS layer reports events from its handshake and connection
        threads, which the library cannot attribute to a single owner, so the handler holds a wildcard thread-owner marker: the
        teardown is deferred to a neutral thread and the TLS configuration stays alive until the native teardown completed. The
        callable also stays registered and can be invoked again for later events of the same configuration.

        Example
        -------
        >>> def tls_on_event(tls: c104.TransportSecurity, level: c104.TlsEventLevel, code: int, message: str, peer: str) -> None:
        >>>     print("TLS {0} ({1}) from {2}: {3}".format(level, code, peer, message))
        >>>
        >>> tls = c104.TransportSecurity(validate=True, only_known=False)
        >>> tls.on_event(callable=tls_on_event)
        """
    def set_ca_certificate(self, cert: str) -> None:
        """
        load x509 certificate of trusted authority from file

        Parameters
        ----------
        cert: str
            path to certificate authorities certificate file

        Returns
        -------
        None

        Raises
        ------
        ValueError
            config is readonly and cannot be modified further
        ValueError
            failed to load the certificate file

        Example
        -------
        >>> tls = c104.TransportSecurity(validate=True, only_known=False)
        >>> tls.set_ca_certificate(cert="certs/ca.crt")
        """
    def set_certificate(self, cert: str, key: str, passphrase: str = "") -> None:
        """
        load x509 certificate from file with (optional encrypted) key from file used to encrypt the connection

        Parameters
        ----------
        cert: str
            path to certificate file
        key: str
            path to certificates private key file
        passphrase: str
            password required to decrypt the certificates private key file

        Returns
        -------
        None

        Raises
        ------
        ValueError
            config is readonly and cannot be modified further
        ValueError
            failed to load the certificate file, the private key file or failed decrypting the private key
        ValueError
            a certificate has already been set, or a previous attempt failed after the private key was loaded

        The own certificate can be set only once per instance, it cannot be replaced. If loading the certificate fails after
        the private key was accepted, the instance becomes unusable: further calls raise and passing it to a client or server
        raises a ValueError. Create a new **c104.TransportSecurity** instance in both cases.

        Example
        -------
        >>> tls = c104.TransportSecurity(validate=True, only_known=False)
        >>> tls.set_certificate(cert="certs/server.crt", key="certs/server.key")
        """
    def set_ciphers(self, ciphers: list[TlsCipher]) -> None:
        """
        set the list of accepted TLS cipher suites

        When configuring minimum and maximum TLS versions together with cipher suites, it's crucial to ensure that the selected cipher suites are **compatible** with the specified TLS versions.

        Parameters
        ----------
        ciphers: list[c104.TlsCipher]
            accepted TLS cipher suites

        Returns
        -------
        None

        Raises
        ------
        ValueError
            config is readonly and cannot be modified further
        ValueError
            list is empty or contains a cipher suite without encryption (``*_WITH_NULL_*``)

        Only cipher suites compiled into the bundled mbedtls can be negotiated, others are skipped during the handshake. If none
        of the configured suites is available, every handshake fails.

        Example
        -------
        >>> tls = c104.TransportSecurity(validate=True, only_known=False)
        >>> tls.set_ciphers(ciphers=[
        >>>   c104.TlsCipher.ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,
        >>>   c104.TlsCipher.ECDHE_RSA_WITH_AES_128_GCM_SHA256,
        >>>   c104.TlsCipher.ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,
        >>>   c104.TlsCipher.ECDHE_RSA_WITH_AES_256_GCM_SHA384,
        >>>   c104.TlsCipher.ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
        >>>   c104.TlsCipher.ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
        >>>   c104.TlsCipher.DHE_RSA_WITH_AES_128_GCM_SHA256,
        >>>   c104.TlsCipher.DHE_RSA_WITH_AES_256_GCM_SHA384,
        >>>   c104.TlsCipher.DHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
        >>>   c104.TlsCipher.TLS1_3_AES_128_GCM_SHA256,
        >>>   c104.TlsCipher.TLS1_3_AES_256_GCM_SHA384,
        >>>   c104.TlsCipher.TLS1_3_CHACHA20_POLY1305_SHA256
        >>> ])
        """
    def set_hostname_verification(self, hostname: str | None = None) -> None:
        """
        set up hostname verification

        Configure a hostname to verify the peers certificate by validating the SAN records, or the CN if the certificate has no SAN records (with wildcard support).

        Parameters
        ----------
        hostname: str, optional
            The hostname that belongs to the peers certificate. If ``None``, verification is disabled.

        Returns
        -------
        None

        Raises
        ------
        ValueError
            config is readonly and cannot be modified further
        ValueError
            empty string provided, use ``None`` to disable hostname validation

        Example
        -------
        >>> tls = c104.TransportSecurity(validate=True, only_known=False)
        >>> tls.set_hostname_verification(hostname="example.com")
        """
    def set_renegotiation_time(self, interval: datetime.timedelta | None = None) -> None:
        """
        sets the renegotiation interval

        This defines how often the TLS connection should renegotiate. If no interval is
        specified (None), it disables automatic, locally initiated renegotiation.
        Per default no automatic renegotiation is performed.

        **Note:** this setting only controls the periodic renegotiation initiated by this side. Renegotiation requested by the
        peer is still accepted by the underlying TLS library (lib60870 offers no option to refuse it), including peers that do not
        support secure renegotiation (RFC 5746). TLS 1.3 connections are not affected, TLS 1.3 has no renegotiation.

        Parameters
        ----------
        interval: datetime.timedelta, optional
            The interval as a ``datetime.timedelta`` object. If ``None``, automatic renegotiation is disabled.

        Returns
        -------
        None

        Raises
        ------
        ValueError
            config is readonly and cannot be modified further
        ValueError
            interval is not between 5 minutes and 1 day

        Example
        -------
        >>> tls = c104.TransportSecurity(validate=True, only_known=False)
        >>> tls.set_renegotiation_time(interval=datetime.timedelta(minutes=30))
        """
    def set_resumption_interval(self, interval: datetime.timedelta | None = None) -> None:
        """
        sets the session resumption interval for the TLS configuration.

        This interval determines the frequency at which session resumption can occur,
        allowing faster reconnections. If no interval is specified (None), session
        resumption will be disabled.
        Per default session resumption is set to 6 hours.

        Parameters
        ----------
        interval: datetime.timedelta, optional
            The interval as a ``datetime.timedelta`` object. If ``None``, session resumption is disabled.

        Returns
        -------
        None

        Raises
        ------
        ValueError
            config is readonly and cannot be modified further
        ValueError
            interval is not between 5 minutes and 7 days

        Example
        -------
        >>> tls = c104.TransportSecurity(validate=True, only_known=False)
        >>> tls.set_resumption_interval(interval=datetime.timedelta(hours=6))
        """
    def set_version(self, min: TlsVersion = ..., max: TlsVersion = ...) -> None:
        """
        sets the supported min and/or max TLS version

        When configuring minimum and maximum TLS versions together with cipher suites, it's crucial to ensure that the selected cipher suites are **compatible** with the specified TLS versions.

        Parameters
        ----------
        min: c104.TlsVersion
            minimum required TLS version for communication, ``NOT_SELECTED`` keeps the TLS 1.2 floor
        max: c104.TlsVersion
            maximum allowed TLS version for communication, ``NOT_SELECTED`` means no upper limit

        Returns
        -------
        None

        Raises
        ------
        ValueError
            config is readonly and cannot be modified further
        ValueError
            a version below TLS 1.2 is requested (not supported by the bundled mbedtls) or max is lower than min

        Example
        -------
        >>> tls = c104.TransportSecurity(validate=True, only_known=False)
        >>> tls.set_version(min=c104.TlsVersion.TLS_1_2, max=c104.TlsVersion.TLS_1_3)
        """
class Type:
    """
    This enum contains the IEC60870 message types. Only types of process information, commands and parameters of measured values can be used to create points; types with a CP24Time2a time tag are not supported by IEC 60870-5-104.
    """
    C_BO_NA_1: typing.ClassVar[Type]
    C_BO_TA_1: typing.ClassVar[Type]
    C_CD_NA_1: typing.ClassVar[Type]
    C_CI_NA_1: typing.ClassVar[Type]
    C_CS_NA_1: typing.ClassVar[Type]
    C_DC_NA_1: typing.ClassVar[Type]
    C_DC_TA_1: typing.ClassVar[Type]
    C_IC_NA_1: typing.ClassVar[Type]
    C_RC_NA_1: typing.ClassVar[Type]
    C_RC_TA_1: typing.ClassVar[Type]
    C_RD_NA_1: typing.ClassVar[Type]
    C_RP_NA_1: typing.ClassVar[Type]
    C_SC_NA_1: typing.ClassVar[Type]
    C_SC_TA_1: typing.ClassVar[Type]
    C_SE_NA_1: typing.ClassVar[Type]
    C_SE_NB_1: typing.ClassVar[Type]
    C_SE_NC_1: typing.ClassVar[Type]
    C_SE_TA_1: typing.ClassVar[Type]
    C_SE_TB_1: typing.ClassVar[Type]
    C_SE_TC_1: typing.ClassVar[Type]
    C_TS_NA_1: typing.ClassVar[Type]
    C_TS_TA_1: typing.ClassVar[Type]
    M_BO_NA_1: typing.ClassVar[Type]
    M_BO_TA_1: typing.ClassVar[Type]
    M_BO_TB_1: typing.ClassVar[Type]
    M_DP_NA_1: typing.ClassVar[Type]
    M_DP_TA_1: typing.ClassVar[Type]
    M_DP_TB_1: typing.ClassVar[Type]
    M_EI_NA_1: typing.ClassVar[Type]
    M_EP_TA_1: typing.ClassVar[Type]
    M_EP_TB_1: typing.ClassVar[Type]
    M_EP_TC_1: typing.ClassVar[Type]
    M_EP_TD_1: typing.ClassVar[Type]
    M_EP_TE_1: typing.ClassVar[Type]
    M_EP_TF_1: typing.ClassVar[Type]
    M_IT_NA_1: typing.ClassVar[Type]
    M_IT_TA_1: typing.ClassVar[Type]
    M_IT_TB_1: typing.ClassVar[Type]
    M_ME_NA_1: typing.ClassVar[Type]
    M_ME_NB_1: typing.ClassVar[Type]
    M_ME_NC_1: typing.ClassVar[Type]
    M_ME_ND_1: typing.ClassVar[Type]
    M_ME_TA_1: typing.ClassVar[Type]
    M_ME_TB_1: typing.ClassVar[Type]
    M_ME_TC_1: typing.ClassVar[Type]
    M_ME_TD_1: typing.ClassVar[Type]
    M_ME_TE_1: typing.ClassVar[Type]
    M_ME_TF_1: typing.ClassVar[Type]
    M_PS_NA_1: typing.ClassVar[Type]
    M_SP_NA_1: typing.ClassVar[Type]
    M_SP_TA_1: typing.ClassVar[Type]
    M_SP_TB_1: typing.ClassVar[Type]
    M_ST_NA_1: typing.ClassVar[Type]
    M_ST_TA_1: typing.ClassVar[Type]
    M_ST_TB_1: typing.ClassVar[Type]
    P_ME_NA_1: typing.ClassVar[Type]
    P_ME_NB_1: typing.ClassVar[Type]
    P_ME_NC_1: typing.ClassVar[Type]
    P_AC_NA_1: typing.ClassVar[Type]
    F_AF_NA_1: typing.ClassVar[Type]
    F_DR_TA_1: typing.ClassVar[Type]
    F_FR_NA_1: typing.ClassVar[Type]
    F_LS_NA_1: typing.ClassVar[Type]
    F_SC_NA_1: typing.ClassVar[Type]
    F_SC_NB_1: typing.ClassVar[Type]
    F_SG_NA_1: typing.ClassVar[Type]
    F_SR_NA_1: typing.ClassVar[Type]
    __members__: typing.ClassVar[dict[str, Type]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
class UInt16:
    def __init__(self, value: int, /) -> None:
        """
        create an instance from an integer

        Parameters
        ----------
        value: int
            the value

        Raises
        ------
        OverflowError
            value is outside the range of this class
        TypeError
            value is not an integer or exceeds 32 bit
        """
    @property
    def max(self) -> int:
        """
        maximum value
        """
    @property
    def min(self) -> int:
        """
        minimum value
        """
    @property
    def value(self) -> int:
        """
        the numeric value (read-only)
        """
    def __eq__(self, other: object) -> bool:
        ...
    def __ne__(self, other: object) -> bool:
        ...
    def __hash__(self) -> int:
        ...
    def __add__(self, other: UInt16 | int) -> int:
        ...
    def __sub__(self, other: UInt16 | int) -> int:
        ...
    def __mul__(self, other: UInt16 | int) -> int:
        ...
    def __truediv__(self, other: UInt16 | int) -> int:
        ...
    def __iadd__(self, other: UInt16 | int) -> UInt16:
        ...
    def __isub__(self, other: UInt16 | int) -> UInt16:
        ...
    def __imul__(self, other: UInt16 | int) -> UInt16:
        ...
    def __itruediv__(self, other: UInt16 | int) -> UInt16:
        ...
    def __lt__(self, other: UInt16 | int) -> bool:
        ...
    def __le__(self, other: UInt16 | int) -> bool:
        ...
    def __gt__(self, other: UInt16 | int) -> bool:
        ...
    def __ge__(self, other: UInt16 | int) -> bool:
        ...
    def __int__(self) -> int:
        ...
    def __float__(self) -> float:
        ...
class UInt5:
    def __init__(self, value: int, /) -> None:
        """
        create an instance from an integer

        Parameters
        ----------
        value: int
            the value

        Raises
        ------
        OverflowError
            value is outside the range of this class
        TypeError
            value is not an integer or exceeds 32 bit
        """
    @property
    def max(self) -> int:
        """
        maximum value
        """
    @property
    def min(self) -> int:
        """
        minimum value
        """
    @property
    def value(self) -> int:
        """
        the numeric value (read-only)
        """
    def __eq__(self, other: object) -> bool:
        ...
    def __ne__(self, other: object) -> bool:
        ...
    def __hash__(self) -> int:
        ...
    def __add__(self, other: UInt5 | int) -> int:
        ...
    def __sub__(self, other: UInt5 | int) -> int:
        ...
    def __mul__(self, other: UInt5 | int) -> int:
        ...
    def __truediv__(self, other: UInt5 | int) -> int:
        ...
    def __iadd__(self, other: UInt5 | int) -> UInt5:
        ...
    def __isub__(self, other: UInt5 | int) -> UInt5:
        ...
    def __imul__(self, other: UInt5 | int) -> UInt5:
        ...
    def __itruediv__(self, other: UInt5 | int) -> UInt5:
        ...
    def __lt__(self, other: UInt5 | int) -> bool:
        ...
    def __le__(self, other: UInt5 | int) -> bool:
        ...
    def __gt__(self, other: UInt5 | int) -> bool:
        ...
    def __ge__(self, other: UInt5 | int) -> bool:
        ...
    def __int__(self) -> int:
        ...
    def __float__(self) -> float:
        ...
class UInt7:
    def __init__(self, value: int, /) -> None:
        """
        create an instance from an integer

        Parameters
        ----------
        value: int
            the value

        Raises
        ------
        OverflowError
            value is outside the range of this class
        TypeError
            value is not an integer or exceeds 32 bit
        """
    @property
    def max(self) -> int:
        """
        maximum value
        """
    @property
    def min(self) -> int:
        """
        minimum value
        """
    @property
    def value(self) -> int:
        """
        the numeric value (read-only)
        """
    def __eq__(self, other: object) -> bool:
        ...
    def __ne__(self, other: object) -> bool:
        ...
    def __hash__(self) -> int:
        ...
    def __add__(self, other: UInt7 | int) -> int:
        ...
    def __sub__(self, other: UInt7 | int) -> int:
        ...
    def __mul__(self, other: UInt7 | int) -> int:
        ...
    def __truediv__(self, other: UInt7 | int) -> int:
        ...
    def __iadd__(self, other: UInt7 | int) -> UInt7:
        ...
    def __isub__(self, other: UInt7 | int) -> UInt7:
        ...
    def __imul__(self, other: UInt7 | int) -> UInt7:
        ...
    def __itruediv__(self, other: UInt7 | int) -> UInt7:
        ...
    def __lt__(self, other: UInt7 | int) -> bool:
        ...
    def __le__(self, other: UInt7 | int) -> bool:
        ...
    def __gt__(self, other: UInt7 | int) -> bool:
        ...
    def __ge__(self, other: UInt7 | int) -> bool:
        ...
    def __int__(self) -> int:
        ...
    def __float__(self) -> float:
        ...
class Umc:
    """
    This enum contains all unexpected message cause identifier to interpret error context.
    """
    INVALID_COT: typing.ClassVar[Umc]
    INVALID_TYPE_ID: typing.ClassVar[Umc]
    MISMATCHED_TYPE_ID: typing.ClassVar[Umc]
    NO_ERROR_CAUSE: typing.ClassVar[Umc]
    UNIMPLEMENTED_GROUP: typing.ClassVar[Umc]
    UNKNOWN_CA: typing.ClassVar[Umc]
    UNKNOWN_COT: typing.ClassVar[Umc]
    UNKNOWN_IOA: typing.ClassVar[Umc]
    UNKNOWN_TYPE_ID: typing.ClassVar[Umc]
    __members__: typing.ClassVar[dict[str, Umc]]
    @property
    def name(self) -> str:
        ...
    @property
    def value(self) -> int:
        ...
    def __init__(self, value: int) -> None:
        ...
    def __int__(self) -> int:
        ...
    def __index__(self) -> int:
        ...
def disable_debug(mode: Debug) -> None:
    """
    disable debugging modes

    Parameters
    ----------
    mode: c104.Debug
        debug mode bitset

    Example
    -------
    >>> c104.set_debug_mode(mode=c104.Debug.Client|c104.Debug.Connection|c104.Debug.Callback|c104.Debug.Gil)
    >>> c104.disable_debug(mode=c104.Debug.Callback|c104.Debug.Gil)
    >>> c104.get_debug_mode() == c104.Debug.Client|c104.Debug.Connection
    """
def enable_debug(mode: Debug) -> None:
    """
    enable additional debugging modes

    Parameters
    ----------
    mode: c104.Debug
        debug mode bitset

    Example
    -------
    >>> c104.set_debug_mode(mode=c104.Debug.Client|c104.Debug.Connection)
    >>> c104.enable_debug(mode=c104.Debug.Callback|c104.Debug.Gil)
    >>> c104.get_debug_mode() == c104.Debug.Client|c104.Debug.Connection|c104.Debug.Callback|c104.Debug.Gil
    """
def explain_bytes(apdu: bytes) -> str:
    """
    analyze protocol APDU bytes and convert it into a human-readable interpretation

    Parameters
    ----------
    apdu: bytes
        APDU protocol bytes

    Returns
    -------
    str
        information about provided APDU in str representation

    Example
    -------
    >>> def sv_on_receive_raw(server: c104.Server, data: bytes) -> None:
    >>>    print("SV] -->| {1} [{0}] | SERVER {2}:{3}".format(data.hex(), c104.explain_bytes(apdu=data), server.ip, server.port))
    """
def explain_bytes_dict(apdu: bytes) -> dict[str, typing.Any]:
    """
    analyze protocol APDU bytes and extract information into a dictionary

    Parameters
    ----------
    apdu: bytes
        APDU protocol bytes

    Returns
    -------
    dict
        information about APDU in dictionary :code:`{"format":str, "type":str, "cot":str, "rx": Optional[int],
        "tx": Optional[int], "numberOfObjects": Optional[int], "sequence": Optional[bool], "negative": Optional[bool],
        "test": Optional[bool], "commonAddress": Optional[int], "originatorAddress": Optional[int],
        "firstInformationObjectAddress": Optional[int], "elements": Optional[str]}`

    Example
    -------
    >>> def sv_on_receive_raw(server: c104.Server, data: bytes) -> None:
    >>>    print("SV] -->| {1} [{0}] | SERVER {2}:{3}".format(data.hex(), c104.explain_bytes_dict(apdu=data), server.ip, server.port))
    """
def get_debug_mode() -> Debug:
    """
    get current debug mode

    Returns
    ----------
    c104.Debug
        debug mode bitset

    Example
    -------
    >>> mode = c104.get_debug_mode()
    """
def set_debug_mode(mode: Debug) -> None:
    """
    set the debug mode

    Parameters
    ----------
    mode: c104.Debug
        debug mode bitset

    Example
    -------
    >>> c104.set_debug_mode(mode=c104.Debug.Client|c104.Debug.Connection)
    """
__version__: str = '2.2.2'
