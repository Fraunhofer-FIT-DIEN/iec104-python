"""c104 in an asyncio program.

Step 1: wait without blocking the event loop
Step 2: calls that wait for an answer run in a thread
Step 3: from a callback into the event loop
Step 4: answer a command from a coroutine
"""

import asyncio
import functools
import time

import c104

PORT = 2404


# --- the server of steps 1 to 3: an ordinary device that knows nothing about asyncio ----------------------------


def on_fan(
    point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
) -> c104.ResponseState:
    """server: a slow device, the answer takes a second"""
    time.sleep(1.0)
    return c104.ResponseState.SUCCESS


def build_server() -> c104.Server:
    server = c104.Server(ip="127.0.0.1", port=PORT)
    station = server.add_station(common_address=47)
    station.add_point(io_address=100, info=c104.ShortInfo(230.0)).spontaneous_on_change = True
    station.add_point(io_address=300, info=c104.SingleCmd(False)).on_receive(callable=on_fan)
    # step 4: two breakers, each with a command and a state
    for command_address, state_address in BREAKERS.items():
        station.add_point(io_address=state_address, info=c104.DoubleInfo(c104.Double.OFF))
        station.add_point(io_address=command_address, info=c104.DoubleCmd(c104.Double.OFF))
    return server


def build_client() -> tuple:
    client = c104.Client(command_timeout_ms=5000)
    connection = client.add_connection(ip="127.0.0.1", port=PORT, init=c104.Init.NONE)
    station = connection.add_station(common_address=47)
    station.add_point(io_address=100, info=c104.ShortInfo(0.0))
    station.add_point(io_address=300, info=c104.SingleCmd(False))
    for command_address, state_address in BREAKERS.items():
        station.add_point(io_address=state_address, info=c104.DoubleInfo(c104.Double.OFF))
        station.add_point(io_address=command_address, info=c104.DoubleCmd(c104.Double.OFF))
    return client, connection


# --- step 1 ------------------------------------------------------------------------------------------------------


async def wait_for(condition, timeout_s: float = 10.0) -> None:
    """wait until condition() is true and let the event loop work meanwhile"""
    deadline = time.monotonic() + timeout_s
    while not condition():
        if time.monotonic() > deadline:
            raise TimeoutError("gave up waiting")
        await asyncio.sleep(0.05)


async def step_1(connection: c104.Connection) -> None:
    print("--- step 1: wait without blocking")
    # Client.start and Server.start return at once: the connection is opened by a thread of c104
    await wait_for(lambda: connection.state == c104.ConnectionState.OPEN)
    print("CL  connected: {0}".format(connection.state))


# --- step 2 ------------------------------------------------------------------------------------------------------


async def heartbeat(beats: list) -> None:
    """something else the program does: it must not stop while a command is on its way"""
    while True:
        beats.append(time.monotonic())
        await asyncio.sleep(0.1)


async def step_2(station: c104.Station) -> None:
    print("--- step 2: a call that waits runs in a thread")
    beats = []
    other_work = asyncio.create_task(heartbeat(beats))

    voltage = station.get_point(io_address=100)
    # read() waits for the answer of the server: in a thread, so that the event loop stays free
    if await asyncio.to_thread(voltage.read):
        print("CL  voltage read: {0} V".format(voltage.value))

    fan = station.get_point(io_address=300)
    fan.value = True
    started = time.monotonic()
    confirmed = await asyncio.to_thread(fan.transmit, cause=c104.Cot.ACTIVATION)
    seconds = time.monotonic() - started
    beats_meanwhile = len([beat for beat in beats if beat > started])
    print("CL  fan on: {0} after {1:.1f} s".format("confirmed" if confirmed else "REFUSED", seconds))
    print("CL  the event loop kept running meanwhile: {0}".format(beats_meanwhile >= 5))
    other_work.cancel()


# --- step 3 ------------------------------------------------------------------------------------------------------


def on_voltage(
    point: c104.Point,
    previous_info: c104.Information,
    message: c104.IncomingMessage,
    loop: asyncio.AbstractEventLoop,
    values: asyncio.Queue,
) -> c104.ResponseState:
    """client: called in a thread of c104, NOT in the event loop"""
    # an asyncio.Queue is not thread-safe: the event loop must do the put
    loop.call_soon_threadsafe(values.put_nowait, (point.io_address, point.value, message.cot))
    return c104.ResponseState.SUCCESS


async def step_3(station: c104.Station, server: c104.Server) -> None:
    print("--- step 3: from a callback into the event loop")
    values = asyncio.Queue()
    voltage = station.get_point(io_address=100)
    # functools.partial binds the two extra parameters, the callback keeps the signature c104 expects
    voltage.on_receive(callable=functools.partial(on_voltage, loop=asyncio.get_running_loop(), values=values))

    process = server.get_station(common_address=47).get_point(io_address=100)
    for reading in (231.5, 229.0, 230.5):
        process.value = reading  # assigning a value does not wait: no thread needed
        io_address, value, cause = await asyncio.wait_for(values.get(), timeout=10)
        print("CL  <-- IOA {0} {1}: {2} V (handled in the event loop)".format(io_address, cause, value))


# --- step 4 ------------------------------------------------------------------------------------------------------

# command address -> address of the state
BREAKERS = {310: 200, 311: 201}


async def operate_breaker(station: c104.Station, message: c104.IncomingMessage) -> None:
    """server: a coroutine operates the breaker and answers the command when it is done"""
    wanted = message.info.value
    print("SV  breaker {0}: operating ...".format(message.io_address))
    await asyncio.sleep(1.0)  # the drive runs; any awaitable fits here: a device driver, a database, a web service
    # the confirmation goes to the client that sent the command
    if message.confirm(negative=False):
        state = station.get_point(io_address=BREAKERS[message.io_address])
        state.value = wanted
        state.transmit(cause=c104.Cot.RETURN_INFO_REMOTE)
        message.terminate()
    print("SV  breaker {0}: {1}".format(message.io_address, wanted))


def log_failure(future) -> None:
    """an exception in a coroutine started from a callback would otherwise vanish"""
    if not future.cancelled() and future.exception() is not None:
        print("SV  coroutine failed: {0!r}".format(future.exception()))


def on_breaker(
    point: c104.Point,
    previous_info: c104.Information,
    message: c104.IncomingMessage,
    loop: asyncio.AbstractEventLoop,
) -> c104.ResponseState:
    """server: called in a thread of c104; hands the command to the event loop and returns at once"""
    future = asyncio.run_coroutine_threadsafe(operate_breaker(point.station, message), loop)
    future.add_done_callback(log_failure)
    # NONE: the server sends no confirmation now, the coroutine does it later
    return c104.ResponseState.NONE


async def step_4(station: c104.Station, server: c104.Server) -> None:
    print("--- step 4: answer a command from a coroutine")
    loop = asyncio.get_running_loop()
    for command_address in BREAKERS:
        command = server.get_station(common_address=47).get_point(io_address=command_address)
        command.on_receive(callable=functools.partial(on_breaker, loop=loop))

    commands = [station.get_point(io_address=command_address) for command_address in BREAKERS]
    for command in commands:
        command.value = c104.Double.ON
    started = time.monotonic()
    # both commands are on their way at the same time
    results = await asyncio.gather(
        *(asyncio.to_thread(command.transmit, cause=c104.Cot.ACTIVATION) for command in commands)
    )
    seconds = time.monotonic() - started
    print("CL  two breakers: confirmed {0} after {1:.1f} s".format(results, seconds))
    # the new state is reported after the confirmation: wait for it
    states = [station.get_point(io_address=state_address) for state_address in BREAKERS.values()]
    await wait_for(lambda: all(state.value == c104.Double.ON for state in states))
    print("CL  states: {0}".format(", ".join(str(state.value) for state in states)))


# --- the program -------------------------------------------------------------------------------------------------


async def run() -> None:
    server = build_server()
    client, connection = build_client()
    server.start()
    client.start()
    try:
        await step_1(connection)
        station = connection.get_station(common_address=47)
        await step_2(station)
        await step_3(station, server)
        await step_4(station, server)
    finally:
        # stop() waits for the threads of c104
        await asyncio.to_thread(client.stop)
        await asyncio.to_thread(server.stop)


def main():
    asyncio.run(run())


if __name__ == "__main__":
    main()
