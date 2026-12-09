"""Log the device's serial output with timestamps, without resetting the board.

Usage: ~/.platformio/penv/bin/python tools/serial_log.py [port] [logfile]
Leave it running; reconnects if the USB port drops.
"""
import sys, time, datetime, serial

port = sys.argv[1] if len(sys.argv) > 1 else "/dev/cu.usbserial-0001"
out = sys.argv[2] if len(sys.argv) > 2 else "serial.log"

while True:
    try:
        s = serial.Serial()
        s.port, s.baudrate, s.timeout = port, 115200, 1
        s.dtr = False   # DTR/RTS low: opening the port must not reset the ESP32
        s.rts = False
        s.open()
        with open(out, "a", buffering=1) as f:
            f.write(f"{datetime.datetime.now():%Y-%m-%d %H:%M:%S} --- port open\n")
            for raw in iter(s.readline, None):
                if raw:
                    f.write(f"{datetime.datetime.now():%Y-%m-%d %H:%M:%S} {raw.decode(errors='replace').rstrip()}\n")
    except Exception as e:
        try:
            with open(out, "a") as f:
                f.write(f"{datetime.datetime.now():%Y-%m-%d %H:%M:%S} --- {e}\n")
        except Exception:
            pass
        time.sleep(5)
