import argparse
import os
import platform
import shutil
from pathlib import Path


def diagnostics():
    yield "Python", platform.python_version()
    yield "Desktop", os.getenv("XDG_CURRENT_DESKTOP") or "unknown"
    yield "Session", os.getenv("XDG_SESSION_TYPE") or "unknown"
    yield "Audio utility", shutil.which("wpctl") or "wpctl not found"
    devices = sorted(path.name for path in Path("/sys/class/backlight").glob("*"))
    yield "Backlight devices", ", ".join(devices) or "none detected"


def main():
    parser = argparse.ArgumentParser(prog="trackpad", description=__doc__)
    parser.add_argument("command", choices=["doctor"], help="Show desktop capabilities")
    parser.parse_args()
    for label, value in diagnostics():
        print(f"{label}: {value}")


if __name__ == "__main__":
    main()
