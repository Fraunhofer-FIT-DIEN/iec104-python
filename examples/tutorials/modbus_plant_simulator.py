"""The plant of the gateway tutorial: a simulated inverter that speaks Modbus TCP on 127.0.0.1:1502.

    python3 modbus_plant_simulator.py          # answers at once
    python3 modbus_plant_simulator.py slow     # every write takes 3 seconds (step 5)

See PlantSimulator in modbus_tcp.py for the registers and coils.
"""

import sys
import threading
import time

from modbus_tcp import PlantSimulator

PLANT = ("127.0.0.1", 1502)


def main():
    slow = len(sys.argv) > 1 and sys.argv[1] == "slow"
    plant = PlantSimulator(*PLANT, write_delay_s=3.0 if slow else 0.0)
    threading.Thread(target=plant.serve_forever, daemon=True).start()
    print("plant on {0}:{1}{2}, stop with Ctrl+C".format(PLANT[0], PLANT[1], ", slow writes" if slow else ""))
    second = 0
    try:
        while True:
            plant.tick(second)
            second += 1
            time.sleep(1)
    except KeyboardInterrupt:
        pass
    finally:
        plant.fail()


if __name__ == "__main__":
    main()
