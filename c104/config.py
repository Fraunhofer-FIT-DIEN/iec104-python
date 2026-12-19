"""
Save and load the configuration of servers and clients: stations, points and settings.

The configuration is a ``dict`` of plain values (``to_dict``, ``from_dict``) that is written and read as YAML
(``dumps``, ``loads``, ``save``, ``load``). The YAML functions need PyYAML (``pip install c104[yaml]``).

>>> import c104.config
>>> c104.config.save("plant.yaml", my_server)
>>> my_server = c104.config.load("plant.yaml").servers[0]

Not part of a configuration: callbacks, the transport security (TLS) and files. They are assigned in the program,
after the configuration was loaded.
"""

from __future__ import annotations

import datetime
import os
from typing import Any, Callable, Iterable, Optional, Union

import c104

__all__ = ["VERSION", "Config", "ConfigError", "to_dict", "from_dict", "dumps", "loads", "save", "load"]

#: version of the configuration format, written as ``version``
VERSION = 1


class ConfigError(ValueError):
    """a configuration cannot be applied; the message starts with the place, for example ``servers[0].stations[1]``"""


class Config:
    """the servers and clients created from a configuration, in the order of the file; none of them is started"""

    def __init__(self, servers: list[c104.Server], clients: list[c104.Client]) -> None:
        self.servers = servers
        self.clients = clients

    def __repr__(self) -> str:
        return "<c104.config.Config servers={0}, clients={1}>".format(len(self.servers), len(self.clients))


# settings that are given to the constructor and cannot be changed afterwards
_SERVER_FIXED = ("ip", "port", "tick_rate_ms", "select_timeout_ms", "max_connections", "mode")
_SERVER_SETTINGS = (
    "auto_end_of_initialization",
    "send_activation_termination",
    "setpoint_activation_termination",
    "bitstring_activation_termination",
    "require_command_time_tag",
    "max_command_delay",
    "counter_freeze_enabled",
    "file_transfer_enabled",
    "file_transfer_timeout_ms",
    "max_file_size",
    "max_file_sections",
)
_CLIENT_FIXED = ("tick_rate_ms", "command_timeout_ms")
_CLIENT_SETTINGS = ("originator_address",)
_CONNECTION_FIXED = ("ip", "port", "init", "local_ip", "local_port")
_CONNECTION_SETTINGS = (
    "originator_address",
    "await_activation_termination",
    "await_setpoint_termination",
    "await_bitstring_termination",
    "reinit_on_end_of_initialization",
    "accept_test_frames",
    "max_file_size",
)
_PROTOCOL = (
    "send_window_size",
    "receive_window_size",
    "connection_timeout",
    "message_timeout",
    "confirm_interval",
    "keep_alive_interval",
)
_STATION_SETTINGS = (
    "timezone_offset",
    "daylight_saving_time",
    "time_summer_bit",
    "time_day_of_week",
    "auto_time_substituted",
    "clock_sync_timeout",
    "background_scan_ms",
)
_POINT_SETTINGS = (
    "report_ms",
    "spontaneous_on_change",
    "double_transmission",
    "interrogation_enabled",
    "groups",
    "transmit_on_freeze",
    "related_io_address",
    "related_io_autoreturn",
    "command_mode",
)
_ENUMS = {"mode": c104.ServerMode, "init": c104.Init, "command_mode": c104.CommandMode}
# written as seconds
_DURATIONS = ("timezone_offset", "clock_sync_timeout", "max_command_delay")
# a refused assignment raises one of these
_REFUSED = (ValueError, TypeError, RuntimeError, AttributeError, OverflowError)


def _plain(name: str, value: Any) -> Any:
    """a setting as a value YAML can hold"""
    if value is None:
        return None
    if name in _ENUMS:
        return value.name
    if isinstance(value, datetime.timedelta):
        seconds = value.total_seconds()
        return int(seconds) if seconds == int(seconds) else seconds
    if isinstance(value, tuple):
        return list(value)
    return value


def _typed(name: str, value: Any) -> Any:
    """the value of a setting as the module expects it"""
    if value is None:
        return None
    if name in _ENUMS:
        return _member(_ENUMS[name], value)
    if name in _DURATIONS:
        if isinstance(value, bool) or not isinstance(value, (int, float)):
            raise ValueError("{0} is a number of seconds, got {1!r}".format(name, value))
        return datetime.timedelta(seconds=value)
    return value


def _member(enum: type, name: Any) -> Any:
    if isinstance(name, str) and name in enum.__members__:
        return enum.__members__[name]
    names = list(enum.__members__)
    if len(names) > 8:
        names = names[:3] + ["..."]
    raise ValueError("{0!r} is not a member of c104.{1} ({2})".format(name, enum.__name__, ", ".join(names)))


def _plain_value(value: Any) -> Any:
    """the value of a point: number, bool, name of an enum member, or the names of the set flags"""
    if value is None or isinstance(value, (bool, int, float)):
        return value
    members = getattr(type(value), "__members__", None)
    if members is not None:
        name = getattr(value, "name", None)
        if isinstance(name, str) and name in members:
            return name
        return [name for name, flag in members.items() if flag in value]
    if hasattr(value, "__float__"):
        number = float(value)
        return int(number) if isinstance(getattr(value, "value", None), int) else number
    return int(value)


def _typed_value(current: Any, value: Any) -> Any:
    """the value of a point from its plain form; current is the present value and tells the type"""
    if current is None or isinstance(current, (bool, int, float)):
        return value
    members = getattr(type(current), "__members__", None)
    if members is None:
        # a number class such as c104.Int7 or c104.Byte32
        return type(current)(value)
    if isinstance(value, bool) and "ON" in members and "OFF" in members:
        # YAML 1.1 reads an unquoted ON or OFF as a boolean
        return members["ON" if value else "OFF"]
    if isinstance(value, str):
        return _member(type(current), value)
    if isinstance(value, list):
        flags = type(current)()
        for name in value:
            flags = flags | _member(type(current), name)
        return flags
    raise ValueError("expected a name or a list of names of {0}".format(type(current).__name__))


def _quality_names(quality: Any) -> list[str]:
    return [name for name, flag in type(quality).__members__.items() if flag in quality]


class _Defaults:
    """objects that were never changed: a setting equal to theirs is not written"""

    def __init__(self) -> None:
        self.server = c104.Server()
        self.client = c104.Client()
        self.connection = self.client.add_connection(ip="127.0.0.1", port=1, init=c104.Init.ALL)
        self.stations = {True: self.server.add_station(1), False: self.connection.add_station(1)}
        self.points: dict[tuple[bool, str], c104.Point] = {}

    def point(self, local: bool, type_name: str) -> c104.Point:
        key = (local, type_name)
        if key not in self.points:
            info = c104.Information.from_type(c104.Type.__members__[type_name])
            self.points[key] = self.stations[local].add_point(io_address=len(self.points) + 1, info=info)
        return self.points[key]


class _FlowMapping(dict):
    """a mapping that is written on one line"""


def _settings(obj: Any, names: Iterable[str], default: Any, full: bool) -> dict:
    result = {}
    for name in names:
        value = getattr(obj, name)
        if full or default is None or value != getattr(default, name):
            result[name] = _plain(name, value)
    return result


def _protocol_to_dict(obj: Any, default: Any, full: bool) -> dict:
    return _settings(obj.protocol_parameters, _PROTOCOL, default.protocol_parameters, full)


def _point_to_dict(point: c104.Point, local: bool, defaults: _Defaults, values: bool, full: bool) -> dict:
    result: dict = _FlowMapping(io_address=point.io_address)
    if point.is_magic:
        result["magic"] = True
        if point.type is not None:
            result["type"] = point.type.name
    else:
        result["type"] = point.type.name
        default = defaults.point(local, point.type.name)
        result.update(_settings(point, _POINT_SETTINGS, default, full))
        kind = getattr(point.info, "kind", None)
        if kind is not None and (full or kind != default.info.kind):
            result["kind"] = kind.name
    if values and point.info is not None:
        result["value"] = _plain_value(point.value)
        if point.quality is not None and (full or _quality_names(point.quality)):
            result["quality"] = _quality_names(point.quality)
    return result


def _station_to_dict(station: c104.Station, defaults: _Defaults, values: bool, full: bool) -> dict:
    local = station.is_local
    result = {"common_address": station.common_address}
    result.update(_settings(station, _STATION_SETTINGS, defaults.stations[local], full))
    result["points"] = [_point_to_dict(point, local, defaults, values, full) for point in station.points]
    return result


def _server_to_dict(server: c104.Server, defaults: _Defaults, values: bool, full: bool) -> dict:
    result = _settings(server, _SERVER_FIXED, defaults.server, full)
    # the address identifies the server: always written
    result = {"ip": server.ip, "port": server.port, **{k: v for k, v in result.items() if k not in ("ip", "port")}}
    result.update(_settings(server, _SERVER_SETTINGS, defaults.server, full))
    protocol = _protocol_to_dict(server, defaults.server, full)
    if protocol:
        result["protocol_parameters"] = protocol
    groups = [
        {"name": name, "allowed_clients": server.get_redundancy_group_clients(name)}
        for name in server.redundancy_groups
    ]
    if groups:
        result["redundancy_groups"] = groups
    result["stations"] = [_station_to_dict(station, defaults, values, full) for station in server.stations]
    return result


def _connection_to_dict(connection: c104.Connection, group: Optional[int], defaults: _Defaults, values, full) -> dict:
    result = {"ip": connection.ip, "port": connection.port}
    for name in _CONNECTION_FIXED[2:]:
        value = getattr(connection, name)
        if full or value != getattr(defaults.connection, name):
            result[name] = _plain(name, value)
    result.update(_settings(connection, _CONNECTION_SETTINGS, defaults.connection, full))
    protocol = _protocol_to_dict(connection, defaults.connection, full)
    if protocol:
        result["protocol_parameters"] = protocol
    if group is not None:
        result["redundancy_group"] = group
    result["stations"] = [_station_to_dict(station, defaults, values, full) for station in connection.stations]
    return result


def _client_to_dict(client: c104.Client, defaults: _Defaults, values: bool, full: bool) -> dict:
    result = _settings(client, _CLIENT_FIXED, defaults.client, full)
    result.update(_settings(client, _CLIENT_SETTINGS, defaults.client, full))
    groups = client.redundancy_groups
    connections = []
    for connection in client.connections:
        group = next((number for number, members in enumerate(groups, 1) if connection in members), None)
        connections.append(_connection_to_dict(connection, group, defaults, values, full))
    result["connections"] = connections
    return result


def to_dict(*objects: Union[c104.Server, c104.Client], values: bool = False, full: bool = False) -> dict:
    """
    the configuration of servers and clients as a dict of plain values

    Parameters
    ----------
    objects: c104.Server | c104.Client
        the servers and clients to describe, with all their connections, stations and points
    values: bool
        also write the present value and quality of every point
    full: bool
        write every setting; by default a setting that still has its default value is left out

    Returns
    -------
    dict
        ``{"version": 1, "servers": [...], "clients": [...]}``

    Raises
    ------
    TypeError
        an object is neither a server nor a client
    """
    defaults = _Defaults()
    result: dict = {"version": VERSION}
    servers = []
    clients = []
    for obj in objects:
        if isinstance(obj, c104.Server):
            servers.append(_server_to_dict(obj, defaults, values, full))
        elif isinstance(obj, c104.Client):
            clients.append(_client_to_dict(obj, defaults, values, full))
        else:
            raise TypeError("Expected c104.Server or c104.Client, got {0}".format(type(obj).__name__))
    if servers:
        result["servers"] = servers
    if clients:
        result["clients"] = clients
    return result


class _Reader:
    """a mapping of the configuration whose keys must all be used"""

    def __init__(self, data: Any, path: str) -> None:
        if not isinstance(data, dict):
            raise ConfigError("{0}: expected a mapping, got {1}".format(path, type(data).__name__))
        self.data = dict(data)
        self.path = path

    def take(self, name: str, default: Any = None, required: bool = False) -> Any:
        if name not in self.data:
            if required:
                raise ConfigError("{0}: {1} is missing".format(self.path, name))
            return default
        return self.data.pop(name)

    def items(self, name: str) -> list:
        """a list of mappings, each with its place"""
        entries = self.take(name, [])
        if entries is None:
            return []
        if not isinstance(entries, list):
            raise ConfigError("{0}.{1}: expected a list".format(self.path, name))
        return [(entry, "{0}.{1}[{2}]".format(self.path, name, index)) for index, entry in enumerate(entries)]

    def call(self, what: str, function: Callable[[], Any]) -> Any:
        try:
            return function()
        except ConfigError:
            raise
        except _REFUSED as error:
            reason = (str(error).splitlines() or [type(error).__name__])[0]
            if isinstance(error, TypeError):
                reason = "the value has the wrong type"
            raise ConfigError("{0}: {1}: {2}".format(self.path, what, reason)) from error

    def apply(self, obj: Any, names: Iterable[str]) -> None:
        """assign the settings that are present and differ from the present value"""
        for name in names:
            if name in self.data:
                raw = self.data.pop(name)
                value = self.call(name, lambda: _typed(name, raw))
                current = getattr(obj, name)
                if isinstance(current, tuple) and isinstance(value, list):
                    current = list(current)
                if current != value:
                    self.call(name, lambda: setattr(obj, name, value))

    def fixed(self, names: Iterable[str]) -> dict:
        """the constructor arguments that are present"""
        result = {}
        for name in names:
            if name in self.data:
                raw = self.data.pop(name)
                result[name] = self.call(name, lambda: _typed(name, raw))
        return result

    def done(self) -> None:
        if self.data:
            raise ConfigError("{0}: unknown setting {1}".format(self.path, ", ".join(sorted(map(str, self.data)))))


def _add_point(station: c104.Station, data: Any, path: str) -> None:
    reader = _Reader(data, path)
    io_address = reader.take("io_address", required=True)
    type_name = reader.take("type")
    info = None
    if type_name is not None:
        point_type = reader.call("type", lambda: _member(c104.Type, type_name))
        info = reader.call("type", lambda: c104.Information.from_type(point_type))
    kind = reader.take("kind")
    if kind is not None:
        if not hasattr(info, "kind"):
            raise ConfigError("{0}: kind is a setting of the parameter types P_ME_NA_1 to P_ME_NC_1".format(path))
        info = reader.call("kind", lambda: type(info)(info.value, _member(c104.Kpa, kind)))
    if reader.take("magic", False):
        point = reader.call("io_address", lambda: station.add_magic_point(io_address=io_address))
    elif info is None:
        raise ConfigError("{0}: type is missing".format(path))
    else:
        point = reader.call("io_address", lambda: station.add_point(io_address=io_address, info=info))
    if point is None:
        raise ConfigError("{0}: the station has a point with io_address {1} already".format(path, io_address))
    if point.is_magic and info is not None:
        reader.call("type", lambda: setattr(point, "info", info))
    reader.apply(point, _POINT_SETTINGS)
    if "value" in reader.data:
        if point.info is None:
            raise ConfigError("{0}: a value needs a type".format(path))
        raw = reader.take("value")
        reader.call("value", lambda: setattr(point, "value", _typed_value(point.value, raw)))
    if "quality" in reader.data:
        if point.info is None or point.quality is None:
            raise ConfigError("{0}: this point has no quality".format(path))
        raw = reader.take("quality")
        reader.call("quality", lambda: setattr(point, "quality", _typed_value(point.quality, raw)))
    reader.done()


def _add_stations(owner: Any, reader: _Reader) -> None:
    for data, path in reader.items("stations"):
        entry = _Reader(data, path)
        common_address = entry.take("common_address", required=True)
        station = entry.call("common_address", lambda: owner.add_station(common_address=common_address))
        if station is None:
            raise ConfigError("{0}: a station with common_address {1} exists already".format(path, common_address))
        entry.apply(station, _STATION_SETTINGS)
        for point, point_path in entry.items("points"):
            _add_point(station, point, point_path)
        entry.done()


def _apply_protocol(obj: Any, reader: _Reader) -> None:
    data = reader.take("protocol_parameters")
    if data is not None:
        protocol = _Reader(data, reader.path + ".protocol_parameters")
        protocol.apply(obj.protocol_parameters, _PROTOCOL)
        protocol.done()


def _add_server(data: Any, path: str, transport_security: Any) -> c104.Server:
    reader = _Reader(data, path)
    arguments = reader.fixed(_SERVER_FIXED)
    server = reader.call("server", lambda: c104.Server(transport_security=transport_security, **arguments))
    reader.apply(server, _SERVER_SETTINGS)
    _apply_protocol(server, reader)
    for group, group_path in reader.items("redundancy_groups"):
        entry = _Reader(group, group_path)
        name = entry.take("name", required=True)
        allowed = entry.take("allowed_clients", [])
        entry.call("redundancy group", lambda: server.add_redundancy_group(name=name, allowed_clients=allowed or []))
        entry.done()
    _add_stations(server, reader)
    reader.done()
    return server


def _add_client(data: Any, path: str, transport_security: Any) -> c104.Client:
    reader = _Reader(data, path)
    arguments = reader.fixed(_CLIENT_FIXED)
    client = reader.call("client", lambda: c104.Client(transport_security=transport_security, **arguments))
    reader.apply(client, _CLIENT_SETTINGS)
    groups: dict[Any, list[c104.Connection]] = {}
    for item, item_path in reader.items("connections"):
        entry = _Reader(item, item_path)
        if "ip" not in entry.data:
            raise ConfigError("{0}: ip is missing".format(item_path))
        arguments = entry.fixed(_CONNECTION_FIXED)
        connection = entry.call("connection", lambda: client.add_connection(**arguments))
        if connection is None:
            raise ConfigError(
                "{0}: a connection to {1} port {2} exists already".format(
                    item_path, arguments["ip"], arguments.get("port", 2404)
                )
            )
        entry.apply(connection, _CONNECTION_SETTINGS)
        _apply_protocol(connection, entry)
        group = entry.take("redundancy_group")
        if group is not None:
            groups.setdefault(group, []).append(connection)
        _add_stations(connection, entry)
        entry.done()
    for group, members in groups.items():
        reader.call("redundancy_group {0}".format(group), lambda: client.add_redundancy_group(connections=members))
    reader.done()
    return client


def from_dict(data: dict, transport_security: Optional[c104.TransportSecurity] = None) -> Config:
    """
    create the servers and clients a configuration describes; none of them is started

    Parameters
    ----------
    data: dict
        a configuration, as ``to_dict`` returns it
    transport_security: c104.TransportSecurity, optional
        TLS settings for every server and client of the configuration

    Returns
    -------
    c104.config.Config
        the new objects in ``servers`` and ``clients``

    Raises
    ------
    c104.config.ConfigError
        a setting is unknown, missing or refused; the message names the place
    """
    reader = _Reader(data, "configuration")
    version = reader.take("version", VERSION)
    if version != VERSION:
        raise ConfigError("configuration: version {0!r} is not supported, expected {1}".format(version, VERSION))
    servers = [_add_server(item, path, transport_security) for item, path in _entries(reader, "servers")]
    clients = [_add_client(item, path, transport_security) for item, path in _entries(reader, "clients")]
    reader.done()
    return Config(servers, clients)


def _entries(reader: _Reader, name: str) -> list:
    entries = reader.take(name, [])
    if entries is None:
        return []
    if not isinstance(entries, list):
        raise ConfigError("{0}: expected a list".format(name))
    return [(entry, "{0}[{1}]".format(name, index)) for index, entry in enumerate(entries)]


def _yaml() -> Any:
    try:
        import yaml
    except ImportError as error:
        raise ImportError(
            "The YAML functions of c104.config need PyYAML: pip install c104[yaml]. "
            "to_dict and from_dict work without it"
        ) from error
    return yaml


def dumps(*objects: Union[c104.Server, c104.Client], values: bool = False, full: bool = False) -> str:
    """
    the configuration of servers and clients as YAML text; arguments as for ``to_dict``

    Each point takes one line.
    """
    yaml = _yaml()

    class Dumper(yaml.SafeDumper):
        pass

    Dumper.add_representer(
        _FlowMapping,
        lambda dumper, data: dumper.represent_mapping("tag:yaml.org,2002:map", data.items(), flow_style=True),
    )
    data = to_dict(*objects, values=values, full=full)
    return yaml.dump(data, Dumper=Dumper, sort_keys=False, default_flow_style=False, allow_unicode=True, width=4096)


def loads(text: str, transport_security: Optional[c104.TransportSecurity] = None) -> Config:
    """
    create the servers and clients a YAML text describes; arguments and result as for ``from_dict``

    The text is read with the safe loader of PyYAML: it cannot create objects or run code.
    """
    yaml = _yaml()
    try:
        data = yaml.safe_load(text)
    except yaml.YAMLError as error:
        raise ConfigError("configuration: not valid YAML: {0}".format(error)) from error
    return from_dict(data, transport_security=transport_security)


def save(
    path: Union[str, os.PathLike], *objects: Union[c104.Server, c104.Client], values: bool = False, full: bool = False
) -> None:
    """write the configuration of servers and clients to a YAML file (UTF-8); further arguments as for ``to_dict``"""
    text = dumps(*objects, values=values, full=full)
    with open(path, "w", encoding="utf-8", newline="\n") as file:
        file.write(text)


def load(path: Union[str, os.PathLike], transport_security: Optional[c104.TransportSecurity] = None) -> Config:
    """create the servers and clients a YAML file describes; arguments and result as for ``from_dict``"""
    with open(path, "r", encoding="utf-8") as file:
        return loads(file.read(), transport_security=transport_security)
