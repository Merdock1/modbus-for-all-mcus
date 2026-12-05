"""Full RTU slave battery: every function, exceptions, silence and throughput."""
import argparse, struct, sys, time

import serial

from modbus_rtu import Rtu

ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('port', help='serial adapter wired to the board Modbus UART')
ap.add_argument('--board', default='wroom', choices=['nano', 'wroom', 'f411'],
                help='which register map the flashed sketch publishes')
ap.add_argument('--parity', default='even', choices=['even', 'none'],
                help='even for a hardware UART (8E1), none for SoftwareSerial (8N1)')
ap.add_argument('--unit', type=int, default=1)
args = ap.parse_args()
PORT, BOARD, UNIT = args.port, args.board, args.unit
# Register maps per board (see each sketch).
if BOARD == 'nano':
    H0, I0 = 0x3000, 0x4000
    NCOIL, NDISC, DI = 8, 4, 0x0F
elif BOARD == 'f411':
    H0, I0 = 0x1000, 0x2000
    NCOIL, NDISC, DI = 16, 8, 0xAA
else:
    H0, I0 = 0x1000, 0x2000
    NCOIL, NDISC, DI = 16, 8, 0xAA
PARITY = serial.PARITY_NONE if args.parity == 'none' else serial.PARITY_EVEN
r = Rtu(PORT, parity=PARITY)
results = []

# The board keeps its values between runs: a previous battery leaves coils and
# registers written.  Save what is there, put a known state, and restore at the
# end so the battery can run twice with the same result (H-1).
_saved_holding = None
_saved_coils = None


NHOLD = 8 if BOARD == 'nano' else 16


def snapshot():
    global _saved_holding, _saved_coils
    d, ok, _ = r.read(UNIT, 3, 0, NHOLD)
    if ok and len(d) >= 3 + 2 * NHOLD:
        _saved_holding = struct.unpack(">" + "H" * NHOLD, d[3:3 + 2 * NHOLD])
    nbytes = (NCOIL + 7) // 8
    d, ok, _ = r.read(UNIT, 1, 0, NCOIL)
    if ok and len(d) >= 3 + nbytes:
        _saved_coils = int.from_bytes(d[3:3 + nbytes], 'little')


def prepare():
    """Put the slave in a state the expectations below can assume."""
    snapshot()
    r.write_coils(UNIT, 0, [0] * NCOIL)
    # Restore the per-board start values in the holding block.
    # HR0 carries the board identity (0xB0xx) and is left alone: the battery
    # uses it to say which board answered.
    if BOARD == 'nano':
        for a in range(1, 8):
            r.write_single_reg(UNIT, a, 0x3000 + a)
    else:
        for a in range(1, 16):
            r.write_single_reg(UNIT, a, 0x1000 + a)
    time.sleep(0.1)


def report_identity():
    """HR0 = 0xB0xx names the board; print it so a log says who answered."""
    d, ok, _ = r.read(UNIT, 3, 0, 1)
    if not ok or len(d) < 5:
        return
    hr0 = struct.unpack(">H", d[3:5])[0]
    if (hr0 & 0xFF00) != 0xB000:
        return
    names = {0x01: "Arduino Nano", 0x02: "ESP32-WROOM", 0x03: "ESP32-S3",
             0x04: "STM32F411", 0x08: "*_maxregs sketch"}
    who = names.get(hr0 & 0xFF, f"id 0x{hr0 & 0xFF:02X}")
    print(f"  INFO  board identity                          {who} (HR0=0x{hr0:04X})")


def restore():
    """Leave the slave as it was found, so a second run sees the same state."""
    if _saved_holding:
        r.write_regs(UNIT, 0, list(_saved_holding))
    if _saved_coils is not None:
        r.write_coils(UNIT, 0, [( _saved_coils >> i) & 1 for i in range(8)])

def check(name, cond, detail=""):
    results.append((name, bool(cond), detail))
    print(f"  {'PASS' if cond else 'FAIL'}  {name:44s} {detail}")

print(f"=== RTU slave battery: {BOARD} via {PORT} (unit {UNIT}) ===")
report_identity()
prepare()

# FC03 holding
d, ok, dt = r.read(UNIT, 3, 0, 4)
vals = struct.unpack(">HHHH", d[3:11]) if ok else ()
# HR0 holds the board identity (0xB0xx), so the start values are checked from HR1.
_identity = (vals[0] & 0xFF00) == 0xB000 if len(vals) == 4 else False
check("FC03 read 4 holding", ok and (vals[1:] == (H0 + 1, H0 + 2, H0 + 3)),
      f"{[hex(v) for v in vals]} {dt:.1f}ms" + ("  (HR0 = board id)" if _identity else ""))

# FC04 input registers
d, ok, dt = r.read(UNIT, 4, 0, 4)
vals = struct.unpack(">HHHH", d[3:11]) if ok else ()
check("FC04 read 4 inputs", ok and vals == (I0, I0+1, I0+2, I0+3), f"{[hex(v) for v in vals]}")

# FC01 / FC02
d, ok, _ = r.read(UNIT, 1, 0, NCOIL)
check("FC01 read coils (idle)", ok and d[3] == 0x00, f"byte={d[3]:#04x} of {NCOIL}")
d, ok, _ = r.read(UNIT, 2, 0, NDISC)
check("FC02 read discretes", ok and d[3] == DI, f"byte={d[3]:#04x} (expect {DI:#04x})")

# FC05 + FC01, echo included
echo, eok, _ = r.write_coil(UNIT, 3, True)
check("FC05 echo", eok and echo[1] == 5 and struct.unpack(">H", echo[2:4])[0] == 3, echo[:8].hex(' '))
d, ok, _ = r.read(UNIT, 1, 0, 8)
check("FC05 coil 3 on -> FC01", ok and (d[3] & 0x08), f"byte={d[3]:#04x}")
r.write_coil(UNIT, 3, False)

# FC06 + FC03, checking the echo as well
echo, eok, _ = r.write_single_reg(UNIT, 5, 0xABCD)
check("FC06 echo", eok and echo[1] == 6 and echo[2:4] == b'\x00\x05'
      and struct.unpack(">H", echo[4:6])[0] == 0xABCD, echo[:8].hex(' '))
d, ok, _ = r.read(UNIT, 3, 5, 1)
check("FC06 write reg 5 -> FC03", ok and struct.unpack(">H", d[3:5])[0] == 0xABCD)

# FC15 multiple coils + FC01
r.write_coils(UNIT, 0, [1,0,1,1,0,0,1,0][:NCOIL])
d, ok, _ = r.read(UNIT, 1, 0, NCOIL)
check("FC15 write 8 coils -> FC01", ok and d[3] == 0b01001101, f"byte={d[3]:#04x}")

# FC16 multiple registers + FC03
echo, eok, _ = r.write_regs(UNIT, 4, [0xAAAA, 0xBBBB, 0xCCCC])
check("FC16 echo", eok and echo[1] == 16 and struct.unpack(">HH", echo[2:6]) == (4, 3), echo[:8].hex(' '))
d, ok, _ = r.read(UNIT, 3, 4, 3)
vals = struct.unpack(">HHH", d[3:9]) if ok else ()
check("FC16 write 3 regs -> FC03", ok and vals == (0xAAAA, 0xBBBB, 0xCCCC), f"{vals}")

# FC22 mask write: (reg & and) | (or & ~and)
r.write_single_reg(UNIT, 6, 0xF0F0)
r.mask_write(UNIT, 6, 0xFF00, 0x00FF)
d, ok, _ = r.read(UNIT, 3, 6, 1)
v = struct.unpack(">H", d[3:5])[0] if ok else None
check("FC22 mask write", ok and v == 0xF0FF, f"0x{v:04X} (expect 0xF0FF)" if v is not None else "no answer")

# FC23 read/write
d, ok, _ = r.read_write(UNIT, 0, 2, 5, [0x1234])
vals = struct.unpack(">HH", d[3:7]) if ok else ()
d2, ok2, _ = r.read(UNIT, 3, 5, 1)
v12 = struct.unpack(">H", d2[3:5])[0] if ok2 else None
check("FC23 read+write in one", ok and ok2 and v12 == 0x1234, f"read={vals} reg12=0x{v12:04X}")

# Exceptions
d, ok, _ = r.read(UNIT, 3, 100, 1)
check("FC03 unmapped address -> exc 02", r.exception_code(d) == 2, f"exc={r.exception_code(d)}")
d, ok, _ = r.read(UNIT, 3, 0, 200)
check("FC03 count>125 -> exc 03", r.exception_code(d) == 3, f"exc={r.exception_code(d)}")
d, ok, _ = r.raw(bytes([UNIT, 0x63, 0, 0, 0, 1]), 9)
check("unknown FC 0x63 -> exc 01", r.exception_code(d) == 1, f"exc={r.exception_code(d)}")
d, ok, _ = r.read(9, 3, 0, 1)
check("wrong unit 9 -> silence", len(d) == 0, f"{len(d)} bytes")
time.sleep(0.3)
r.ser.reset_input_buffer()
r.ser.write(b'\x01\x03\x00\x00\x00\x02' + b'\x00\x00'); r.ser.flush()
time.sleep(0.35)
d = r.ser.read(128)
check("bad CRC -> silence", len(d) == 0, f"{len(d)} bytes")

# broadcast write (unit 0): no answer, value applied
before = struct.unpack(">H", r.read(UNIT, 3, 1, 1)[0][3:5])[0]
from modbus_rtu import crc16 as _crc
pdu = bytes([0, 6, 0, 1, 0x5A, 0x5A])
r.ser.reset_input_buffer(); r.ser.write(pdu + _crc(pdu)); r.ser.flush()
time.sleep(0.25)
ans = r.ser.read(64)
after = struct.unpack(">H", r.read(UNIT, 3, 1, 1)[0][3:5])[0]
check("broadcast FC06 (unit 0)", len(ans) == 0 and after == 0x5A5A, f"answer={len(ans)}B reg1=0x{after:04X}")

# Throughput
good, times = 0, []
for _ in range(100):
    d, ok, dt = r.read(UNIT, 3, 0, 2)
    if ok:
        good += 1; times.append(dt)
times.sort()
check("100 back-to-back FC03", good == 100,
      f"{good}/100 valid, median {times[len(times)//2]:.1f} ms")

restore()
r.close()
passed = sum(1 for _, ok, _ in results if ok)
print(f"\n  RESULT: {passed}/{len(results)} passed")
sys.exit(0 if passed == len(results) else 1)
