"""Capture real USART diagnostics. Uses PlatformIO's Python/pyserial environment."""
import argparse
import time
from pathlib import Path
import serial
parser = argparse.ArgumentParser()
parser.add_argument("--port", default="COM4")
parser.add_argument("--seconds", type=int, default=60)
parser.add_argument("--out", default="evidence/serial.txt")
args = parser.parse_args()
with serial.Serial(args.port, 115200, timeout=.2) as port, Path(args.out).open("wb") as out:
    end = time.monotonic()+args.seconds
    while time.monotonic()<end:
        data = port.read(4096)
        out.write(data)
        out.flush()
print(f"Saved {args.seconds}s of actual serial output to {args.out}")
