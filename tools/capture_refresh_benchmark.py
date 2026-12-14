"""Capture a RockBase benchmark using pyserial after an esptool no-reset flash.

Requires the ESP-IDF Python environment. Toggles RTS to restart the device.
"""
import argparse
import time
from pathlib import Path
import serial

parser = argparse.ArgumentParser()
parser.add_argument('--port', required=True)
parser.add_argument('--output', required=True, type=Path)
args = parser.parse_args()
args.output.parent.mkdir(parents=True, exist_ok=True)
with serial.Serial(args.port, 115200, timeout=.2) as port, args.output.open('wb') as log:
    port.dtr = False
    port.rts = True
    time.sleep(.2)
    port.rts = False
    time.sleep(.2)
    deadline = time.monotonic() + 110
    tail = b''
    while time.monotonic() < deadline:
        chunk = port.read(4096)
        if not chunk:
            continue
        log.write(chunk)
        log.flush()
        print(chunk.decode('utf-8', errors='replace'), end='', flush=True)
        tail = (tail + chunk)[-10000:]
        if b'RockBase benchmark end' in tail:
            break
    else:
        raise SystemExit('Benchmark end not observed before timeout; inspect captured log')
