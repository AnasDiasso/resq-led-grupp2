# resQ – evacuation system with ESP32

resQ helps people find their way out of a building during a fire. Every room has a small board (ESP32) with a button and three lights. When someone presses the button, the board raises an alarm. All boards get the alarm over radio, and the lights show the safest way out.

The boards send messages to each other using Group K's library. A simulator on the computer shows the building. It can connect to real boards, either with a USB cable or over radio through an extra board called the bridge.

This is a school prototype, not a real fire alarm.

## What works? (December 2, 2026)

| What | Status |
|---|---|
| The code can be uploaded to a board | Works, tested on a real board |
| Group K's library starts on the board | Works, tested on a real board |
| Lights, button, alarm and the way out | Works, tested on a real board and on the computer |
| Alarms are sent and received with Group K's library | Works on the computer with a fake radio |
| The bridge and the simulator together | Works on the computer with a fake radio |
| Alarms between two real boards | Not tested yet (needs two boards) |
| Bridge with a real board | Not tested yet (needs two boards) |
| Alarms that jump through several boards | Does not work, Group K's library cannot do it yet |

## Getting started

### Simulator only

You need Python 3.9 or newer.

```bash
python3 sim/server.py
```

Open http://127.0.0.1:8000 and click a room to raise an alarm.

### A real board

You need PlatformIO and a USB cable that can send data, not just charge.

```bash
python3 tools/setup.py 8            # creates the .env file, the board becomes node 8
pio run -e esp32dev -t upload       # builds the code and uploads it
pio device monitor -b 115200        # shows what the board prints
```

If your computer cannot find `pio`, type `~/.platformio/penv/bin/pio` instead. You can also press Upload in VS Code.

Then:

1. When the board starts, it prints its MAC address, for example `MAC: 34:5F:45:32:8C:C0`.
2. Write the address on the board's line in [`src/comm_resq/nodes_mac.h`](src/comm_resq/nodes_mac.h).
3. Upload the code again.

If the address is missing, the board prints `VARNING`. Then the other boards cannot hear it.

All boards must have the same `GROUP_KEY` and the same `nodes_mac.h`. Never put `.env` or `include/secrets.h` on GitHub.

### The bridge

The bridge is an extra board that connects the simulator to the real boards over radio.

```bash
pio run -e bridge -t upload
python3 sim/server.py --bridge /dev/cu.usbserial-XXX
```

Write the bridge's MAC address on the line for number 32 in `nodes_mac.h`. On Windows the port is called something like `COM7`.

## Parts for one board

You need an ESP32-WROOM-32, a button and three lights (LEDs), each with a 220–330 ohm resistor. You can add an mmWave sensor, but it is not needed.

| Part | Pin (GPIO) |
|---|---|
| Button, connected to GND | 4 |
| Red light: alarm | 2 |
| Green light: go this way | 23 |
| Yellow light: do not go this way | 22 |
| mmWave sensor | 16 and 17 |
| Servo signal (only hall nodes 7, 10 and 12) | 18 |

The hall nodes 7, 10 and 12 have a horizontal light on a servo that turns left or right towards the way out. Power the servo from 5 V (VIN or USB), not from the 3V3 pin, and connect its ground to the board's GND. The servo is switched on by `NODE_ID` in `.env`, so the same code works on every board.

## How it works

- **Alarm:** one press on the button starts the alarm, and another press stops it. An alarm ends by itself after 5 minutes.
- **Radio:** the alarm is sent to all boards three times and repeated every 10 seconds. Every message has a secret signature, so boards with the wrong key cannot raise an alarm.
- **The way out:** every board works out the shortest safe way out by itself. The map is in [`topology.json`](topology.json).
- **Numbers:** the rooms have numbers 1–18. In Group K's radio network every board gets its number plus 4, so room 8 is called 12 there. The bridge has number 32. Group K's own boards have numbers 1–4.

### Group K's library

The `comm/` folder comes from Group K. Do not change anything in it.

Group K's library only knew about their own four boards. That is why we have our own list of our boards in `src/comm_resq/`. Group K's four boards are still in the list, unchanged. We have asked Group K to add our boards in their next version.

Group K's library cannot do this yet:

- An alarm only reaches boards that are close enough. It is not passed on through other boards.
- All boards must use radio channel 1.

More information is in [docs/comm_k_integration.md](docs/comm_k_integration.md) and [docs/arende_grupp_k.md](docs/arende_grupp_k.md) (in Swedish).

## The simulator

| Option | What it does |
|---|---|
| `--port <port>` or `--port auto` | Connects a board with a USB cable. A green ring on the map means the board's light is correct. |
| `--bridge <port>` | Connects the bridge. Alarms in the simulator reach the real boards over radio, and the other way around. |
| `--echo` | Shows everything the boards print in the terminal |

Commands you can type to a board:

| Command | What it does |
|---|---|
| `b` | Presses the button |
| `a9` | Pretends that room 9 raises an alarm |
| `d9` | Removes the alarm from room 9 |
| `c` | Removes all alarms |
| `s` | Shows the status |
| `x`, `l`, `r`, `o` | Tests the lights |

## Tests

```bash
sh host_test/run_sim.sh       # 18 boards, the way out and signatures
sh host_test/run_extra.sh     # Group K's library, the bridge and the whole chain
python3 sim/test_sim.py       # the simulator calculates like the boards
python3 sim/test_serial.py    # the USB connection
```

You need `g++`, OpenSSL and `pip install -r sim/requirements.txt`. The tests also run automatically on GitHub. All test cases, and what can only be tested with real boards, are in [docs/testfall_comm.md](docs/testfall_comm.md) (in Swedish).

## Folders

| Folder | Contents |
|---|---|
| `src/` | The code for the boards |
| `src/comm_resq/` | The list of the boards' MAC addresses |
| `src/bridge/` | The code for the bridge |
| `comm/` | Group K's library (do not change) |
| `sim/` | The simulator |
| `host_test/` | Tests that run on the computer |
| `docs/` | Maps and documentation |

## If something does not work

| Problem | What to do |
|---|---|
| `.env saknas` (.env is missing) | Run `python3 tools/setup.py <number>` |
| The board prints `VARNING` about the MAC | Write the board's MAC in `nodes_mac.h` and upload again |
| The boards cannot hear each other | Check that all boards have the same `GROUP_KEY` and the same `nodes_mac.h` |
| The computer cannot find the board | Use a data cable and install the CP210x or CH340 driver |
| The port is busy | Close the other program that uses the port |

## Made by

Anas Diasso, Kelly Li, Martin Vasilevski, Sally Shir Ali and Said Mousa Isman
