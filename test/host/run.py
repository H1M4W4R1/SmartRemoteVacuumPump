"""Compile and run production firmware with deterministic hardware substitutes."""
from pathlib import Path
import shutil
import subprocess

root = Path(__file__).resolve().parents[2]
compiler = shutil.which("g++")
if not compiler:
    raise SystemExit("Install a C++17 g++ compiler and add it to PATH.")
out = root / ".pio" / "host-tests"
out.mkdir(parents=True, exist_ok=True)
exe = out / "firmware_tests.exe"
sources = sorted((root / "src").rglob("*.cpp"))
sources += [root / "lib/BLECommand/BluetoothCommandAPI.cpp", root / "test/host/test_firmware.cpp"]
command = [compiler, "-std=c++17", "-Wall", "-Wextra", "-Werror", "-DBLUETOOTH_COMMAND_API_MAX_COMMANDS=20"]
for include in ["test/host/stubs", "include", "lib/BLECommand"]:
    command += ["-I", str(root / include)]
subprocess.run(command + [str(p) for p in sources] + ["-o", str(exe)], check=True, cwd=root)
subprocess.run([str(exe)], check=True, cwd=root)

for scenario in ["startup-failure", "sensor-failure", "watchdog-reboot", "power-on"]:
    subprocess.run([str(exe), scenario], check=True, cwd=root)
