# Windows

Everything except the C++ host tests works directly on Windows. Follow the [Quick Start](../README.md#quick-start) with the differences below.

## 1. Install the tools

- **Python 3.9 or newer** from [python.org](https://www.python.org/downloads/windows/). Tick **Add python.exe to PATH** in the installer.
- **Git** from [git-scm.com](https://git-scm.com/download/win). The default options are fine.
- **VS Code** with the **PlatformIO IDE** extension, if you will flash boards. Restart VS Code after installing it.
- **USB driver** for your board's USB chip: [CP210x](https://www.silabs.com/developers/usb-to-uart-bridge-vcp-drivers) or [CH340](https://www.wch-ic.com/downloads/CH341SER_EXE.html). The chip name is printed next to the USB connector.

Check the install in a new terminal with `python --version` and `git --version`.

If `python` opens the Microsoft Store, turn off the two `python` aliases in **Settings → Apps → Advanced app settings → App execution aliases**, or use `py` instead.

## 2. Use `python`, not `python3`

```powershell
python sim\server.py
python tools\setup.py 1
pip install pyserial
```

Forward slashes (`sim/server.py`) also work.

## 3. Create `.env` by hand (optional)

`python tools\setup.py` is easiest. Otherwise copy the template (`Copy-Item .env.example .env` in PowerShell, `copy .env.example .env` in Command Prompt), fill it in, and create a group key with:

```powershell
python -c "import secrets; print(secrets.token_hex(16))"
```

## 4. Run `pio` from the PlatformIO terminal

The extension does not add `pio` to your normal terminal. Either open **PlatformIO (ant icon) → Miscellaneous → New Terminal**, or use the **Build** (✓), **Upload** (→) and **Serial Monitor** (plug) buttons in the status bar.

## 5. Find the board's COM port

Open **Device Manager → Ports (COM & LPT)**. The board shows up as `Silicon Labs CP210x ... (COM3)` or `USB-SERIAL CH340 (COM5)`. Then:

```powershell
python sim\server.py --port COM3 --echo
```

If the board is missing or has a yellow warning sign, install the driver and try another cable (some only carry power). Only one program can use a COM port: close the Serial Monitor before starting the simulator, and stop the simulator before uploading.

## 6. Tests on Windows

The tests need `sh`, `g++`, OpenSSL and `pty`, so run them in [WSL](https://learn.microsoft.com/windows/wsl/install):

```bash
sudo apt update && sudo apt install -y python3 python3-pip g++ libssl-dev
cd /mnt/c/Users/<your-name>/path/to/resq-plan
pip install pyserial
sh host_test/run_sim.sh
python3 sim/test_sim.py
```

You do not have to run them locally. GitHub runs all tests on every pull request.
