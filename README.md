# ResQ – Distributed Evacuation System (ESP32)

ESP32 nodes that guide people to the nearest safe exit during an alarm. The nodes talk directly to each other over ESP-NOW (no router, no internet, no central controller), and each node calculates its own route with Dijkstra's algorithm. A Python simulator shows the building in 2D/3D and can connect to real boards.

> Prototype for development and education. Not a certified fire alarm or life-safety system.

**Contents:** [Quick Start](#quick-start) · [Hardware](#hardware) · [How It Works](#how-it-works) · [Simulator](#simulator) · [Testing](#testing) · [Project Structure](#project-structure) · [Troubleshooting](#troubleshooting)

More details: [Windows](docs/windows.md) · [Building topology and lamps](docs/topology.md) · [Sensors](docs/sensors.md)

## Quick Start

Commands use `python3`. On Windows use `python`, and see [docs/windows.md](docs/windows.md).

### Simulator only (no hardware)

Needs Python 3.9+ and a browser. No packages to install.

```bash
git clone https://github.com/AnasDiasso/resq-plan.git
cd resq-plan
python3 sim/server.py
```

Open <http://127.0.0.1:8000> and click a node to trigger an alarm.

### Real ESP32 boards

Needs [PlatformIO](https://platformio.org/install), the [hardware](#hardware) and a USB data cable. For each board:

```bash
python3 tools/setup.py 1          # writes .env (NODE_ID=1); use the next number for the next board
pio run --target upload           # builds and flashes the connected board
pio device monitor                # optional: watch Serial output (115200 baud)
```

`setup.py` creates a random `GROUP_KEY` the first time and keeps it, and `ESPNOW_CHANNEL`, for every later board, so all boards match. Label each board with its node number.

| `.env` value     | Rule |
| ---------------- | ---- |
| `NODE_ID`        | Must exist in `topology.json` (1–18), unique per board |
| `ESPNOW_CHANNEL` | 1–13, same on all boards |
| `GROUP_KEY`      | 32 hex characters, same on all boards |

The build generates `include/secrets.h` and `include/topology.h` automatically. **Never commit `.env` or `include/secrets.h`** (CI fails if you do).

## Hardware

Per node: ESP32-WROOM-32, one push button, three LEDs with 220–330 Ω resistors. Optional: HMMD 24 GHz mmWave sensor and a two-beam laser people counter ([docs/sensors.md](docs/sensors.md)).

### Wiring

| Component         | GPIO   | Connection |
| ----------------- | ------ | ---------- |
| Alarm button      | 4      | Button to GND (internal pull-up) |
| Red LED (alarm)   | 2      | GPIO → resistor → LED → GND |
| Green LED         | 23     | GPIO → resistor → LED → GND |
| Yellow LED        | 22     | GPIO → resistor → LED → GND |
| mmWave TX / RX    | 16 / 17 | Sensor TX → GPIO16, sensor RX → GPIO17, 3V3, GND |

**Red** = alarm, **green** = take this way, **yellow** = do not take this way. What each lamp means per node type is in [docs/topology.md](docs/topology.md#lamps-per-node-type).

## How It Works

1. **Alarm.** Pressing the button raises an alarm: the node lights red and broadcasts it. Pressing again cancels it (the X blinks 3 times, then the cancel is sent). An alarm lasts 5 minutes unless cancelled.
2. **Communication.** ESP-NOW broadcast, 14-byte packets signed with HMAC-SHA256 and a shared group key. Each message is sent three times, alarms are repeated every 10 s, and replayed or wrongly signed packets are rejected.
3. **Routing.** Every node runs Dijkstra over the building map. Alarming nodes, and every node in the same zone (for example a stairwell), are closed. The node lights the lamp towards the fastest open exit, or nothing if there is none.

### Node states

`NodeController` keeps a state that follows the system's events automatically:

| State | When |
| ----- | ---- |
| `ERROR` | A technical error is reported (`reportError()`), for example the node ID is missing from `topology.json`. Highest priority. |
| `EVACUATION` | At least one alarm is active, own or from another node. |
| `ALARM` | Briefly, while the node sends its own alarm (then `EVACUATION`). |
| `NORMAL` | No alarms and no errors. |
| `STARTUP` | From `begin()` until the first `update()`. |

Each change is printed as `Nodens tillstand: ...`. Serial keys `0`–`4` force a state for testing until the next event.

### Serial commands

| Key | Action |
| --- | ------ |
| `b` | Press the button |
| `a<nr>` / `d<nr>` | Simulate / remove a local alarm from node `<nr>` (e.g. `a9`) |
| `c` | Clear all alarms locally |
| `n<nr>` | Make this board node `<nr>` |
| `s` | Show status and state |
| `x` `l` `r` `o` | LED test: X, left, right, off |
| `0`–`4` | Force state: STARTUP, NORMAL, ALARM, EVACUATION, ERROR |

## Simulator

```bash
python3 sim/server.py                       # simulation only
python3 sim/server.py --port auto --echo    # with real boards (recommended)
```

| Option | Meaning |
| ------ | ------- |
| `--port <port>` | Connect a board (`COM3`, `/dev/ttyUSB0`, `/dev/cu.usbserial-0001` or `auto`). Repeat for several boards. Needs `pip install pyserial`. |
| `--echo` | Print every board line in the terminal with a timestamp, and send what you type to the boards (`8:b` = only node 8). |
| `--http <n>` | Web port (default 8000) |
| `--host <addr>` | Listen address (default `127.0.0.1`) |
| `--exec "<cmd>"` | Run a node as a computer program (used by tests) |

Only one program can open a serial port, so close PlatformIO's Serial Monitor first. `--echo` replaces it:

```text
14:32:05.123 [nod 3] Nodens tillstand: EVACUATION
```

In the browser:

- **Click** a node to raise or cancel an alarm. Alarms show as red rings, routes as green arrows. Hover a path to highlight it.
- **Drag** a node off the map to make it unavailable. Routes go around it. A connected board then shows yellow. Double-click or drag it back, or use **Restore All**.
- **3D view** stacks the floors, with a tilt slider.
- **Rings around connected boards:** blue = detected, green = board matches the simulation, red = error or mismatch.

## Testing

| Command | Checks |
| ------- | ------ |
| `sh host_test/run_sim.sh` | Firmware on the computer: 18-node network, packet loss, wrong keys, replay, alarms, cancel, routing, node states. HMAC matches Python. |
| `python3 host_test/compare.py` | C++ routing matches an independent Python Dijkstra |
| `python3 sim/test_sim.py` | Simulator matches the firmware, full server ↔ node chain |
| `python3 sim/test_serial.py` | `pyserial` connection over a virtual serial port |

Needs Python 3, `g++`, OpenSSL (`libssl-dev` / `brew install openssl`) and `pip install -r sim/requirements.txt`. Linux and macOS; on Windows use WSL. GitHub Actions runs all tests and a firmware build on every pull request.

On macOS with Homebrew, if `openssl/evp.h` is not found:

```bash
export CPATH=/opt/homebrew/include LIBRARY_PATH=/opt/homebrew/lib
```

## Project Structure

```text
src/            ESP32 firmware (node_controller, route, protocol, radio_espnow, led_guidance, sensors)
include/        Generated at build time (secrets.h, topology.h)
scripts/        Pre-build scripts (.env → secrets.h, topology.json → topology.h)
tools/          setup.py (creates .env), map and lamp tools
sim/            Python simulator (server.py, routing.py, web/)
host_test/      Firmware compiled and tested on a computer
docs/           Maps, topology, sensors, Windows guide
topology.json   Building map: nodes, edges, exits, lamps
```

## Troubleshooting

| Problem | Fix |
| ------- | --- |
| Build stops with `[load_env]` | Run `tools/setup.py` and read the message |
| Nodes do not hear each other | Same `ESPNOW_CHANNEL` and `GROUP_KEY` on all boards |
| Node shows `ERROR` / wrong arrows | Check that `NODE_ID` exists in `topology.json` |
| Port not found | Data cable (not charge-only), USB driver (CP210x/CH340). Linux: `sudo usermod -aG dialout $USER` |
| Port busy / access denied | Close Serial Monitor or stop the simulator |
| Upload hangs on "Connecting..." | Hold **BOOT** while the upload starts |
| Simulator does not start | Python 3.9+, or try `--http 8080` |
| Red ring around a board | Check node ID; run with `--echo` to see its output |

## Security and Limitations

- Use the random group key from `tools/setup.py`. One compromised node exposes the shared key for the whole network.
- HMAC authenticates messages but does not encrypt them or guarantee delivery.
- Distances are estimated, radio can be disturbed, and the system is not certified. A real deployment would need hardware validation, fault-tolerance testing and safety certification.

## Authors

Anas Diasso ([GitHub](https://github.com/AnasDiasso)) 
 Kelly Li ([GitHub](https://github.com/kellywy)) 
 Martin Vasilevski ([GitHub](https://github.com/MartinVasilevski)) 
 Sally Shir Ali ([GitHub](https://github.com/Sally-zsa)) 
 Said Mousa Isman


