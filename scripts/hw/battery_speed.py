"""Battery F: speed and stress, per baud rate, against an RTU slave."""
import argparse, statistics, sys, time

import serial

from modbus_rtu import Rtu

CONSOLE = sys.argv[1] if len(sys.argv) > 1 else '/dev/ttyUSB2'
ADAPTER = sys.argv[2] if len(sys.argv) > 2 else '/dev/ttyUSB1'

ctrl = serial.Serial(CONSOLE, 115200, timeout=0.5)
time.sleep(1.5)
ctrl.reset_input_buffer()

def set_baud(baud):
    ctrl.write(f"B{baud}\n".encode()); ctrl.flush()
    time.sleep(0.5)
    ctrl.reset_input_buffer()

print(f"{'baud':>7}  {'valid':>9}  {'median RTT':>11}  {'stdev':>7}  {'req/s':>7}  {'theory':>8}")
for baud in (1200, 2400, 4800, 9600, 19200, 38400, 57600, 115200):
    set_baud(baud)
    try:
        r = Rtu(ADAPTER, baud=baud, timeout=0.5)
    except Exception as e:
        print(f"{baud:>7}  open error {e}"); continue
    # Warm up
    for _ in range(10):
        r.read(1, 3, 0, 2)
    good, lat = 0, []
    for _ in range(200):
        d, ok, dt = r.read(1, 3, 0, 2)
        if ok:
            good += 1; lat.append(dt)
    r.close()
    theory = (8 + 11) * 11 / baud * 1000   # 8B request + 11B answer, 8E1 = 11 bits
    if lat:
        med = statistics.median(lat)
        print(f"{baud:>7}  {good:>4}/200  {med:>9.2f} ms  {statistics.pstdev(lat):>6.2f}  "
              f"{1000/med:>6.1f}  {theory:>6.2f} ms")
    else:
        print(f"{baud:>7}  {good:>4}/200  {'--':>11}  {'--':>7}  {'--':>7}  {theory:>6.2f} ms")
set_baud(9600)
ctrl.close()
