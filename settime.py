"""Set the ticket counter's clock from this computer (use this if you skipped Wi-Fi).

    .venv/bin/python settime.py
"""
import sys
import time

import serial
from serial.tools import list_ports

port = sys.argv[1] if len(sys.argv) > 1 else next(
    (p.device for p in list_ports.comports()
     if p.vid in (0x303A, 0x1A86, 0x10C4)), None)  # ESP32 USB, CH340, CP210x
if not port:
    sys.exit("Couldn't find the ticket counter. Is it plugged in?")

offset = -time.altzone if time.localtime().tm_isdst > 0 else -time.timezone
with serial.Serial(port, 115200, timeout=2) as s:
    time.sleep(0.5)
    s.write(f"T{int(time.time())},{offset}\n".encode())
    print(s.readline().decode().strip() or "Sent (no reply)")
