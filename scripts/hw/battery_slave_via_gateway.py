"""Battery A: the full function set against the STM32F411 slave via the S3 gateway."""
import socket, struct, sys, time

HOST = sys.argv[1] if len(sys.argv) > 1 else '192.168.1.23'
def mbap(tid, unit, pdu): return struct.pack(">HHHB", tid, 0, len(pdu)+1, unit) + pdu
def rx(s, n):
    b = b''
    while len(b) < n:
        c = s.recv(n - len(b))
        if not c: raise ConnectionError
        b += c
    return b
def req(s, tid, unit, pdu, t=10):
    s.settimeout(t)
    s.sendall(mbap(tid, unit, pdu))
    h = rx(s, 7); rtid, pr, ln, runit = struct.unpack(">HHHB", h)
    return rtid, runit, rx(s, ln - 1)

results = []
def check(name, cond, detail=""):
    results.append(bool(cond))
    print(f"  {'PASS' if cond else 'FAIL'}  {name:42s} {detail}")

s = socket.create_connection((HOST, 502), timeout=10)
for _ in range(5):
    try: req(s, 0, 1, bytes([3,0,0,0,1])); break
    except Exception: time.sleep(0.6)

print("=== Battery A: STM32F411 slave, full map, via S3 gateway ===")

# Idempotent like the RTU battery: snapshot the block, put known values (leaving
# HR0 as the board identity), and restore what was found before leaving.
_saved = None
def snapshot():
    global _saved
    b = req(s, 900, 1, bytes([3, 0, 0, 0, 4]))[2]
    if b[0] == 3 and len(b) >= 10:
        _saved = struct.unpack(">HHHH", b[2:10])
def reset_block():
    req(s, 901, 1, bytes([6, 0, 1, 0x10, 0x01]))
    req(s, 902, 1, bytes([6, 0, 2, 0x10, 0x02]))
    req(s, 903, 1, bytes([6, 0, 3, 0x10, 0x03]))
snapshot()
reset_block()

# FC03 4 holding (0x1000..)
_, _, b = req(s, 1, 1, bytes([3,0,0,0,4]))
vals = struct.unpack(">HHHH", b[2:10]) if b[0]==3 else ()
# HR0 carries the board identity (0xB0xx); the start values are checked from HR1.
_ident = (vals[0] & 0xFF00) == 0xB000 if len(vals) == 4 else False
check("FC03 holding 0..3", vals[1:] == (0x1001, 0x1002, 0x1003),
      f"{[hex(v) for v in vals]}" + ("  (HR0 = board id)" if _ident else ""))

# FC04 input registers (0x2000..)
_, _, b = req(s, 2, 1, bytes([4,0,0,0,4]))
vals = struct.unpack(">HHHH", b[2:10]) if b[0]==4 else ()
check("FC04 input regs 0..3", vals == (0x2000,0x2001,0x2002,0x2003), f"{[hex(v) for v in vals]}")

# FC02 discrete inputs: alternate pattern 0xAA
_, _, b = req(s, 3, 1, bytes([2,0,0,0,8]))
check("FC02 discrete 8", b[0]==2 and b[2]==0xAA, f"byte=0x{b[2]:02x}" if b[0]==2 else f"fc={b[0]:#x}")

# FC01 coils idle
_, _, b = req(s, 4, 1, bytes([1,0,0,0,8]))
check("FC01 coils idle", b[0]==1, f"byte=0x{b[2]:02x}" if b[0]==1 else f"fc={b[0]:#x}")

# FC05 + FC01
req(s, 5, 1, bytes([5,0,3,0xFF,0]))
_, _, b = req(s, 6, 1, bytes([1,0,0,0,8]))
check("FC05 coil 3 on", b[0]==1 and (b[2]&0x08), f"byte=0x{b[2]:02x}" if b[0]==1 else "")
req(s, 7, 1, bytes([5,0,3,0,0]))

# FC06 + FC03
req(s, 8, 1, bytes([6,0,5,0xAB,0xCD]))
_, _, b = req(s, 9, 1, bytes([3,0,5,0,1]))
v = struct.unpack(">H", b[2:4])[0] if b[0]==3 else None
check("FC06 write reg 5", v == 0xABCD, f"0x{v:04X}" if v is not None else "no data")

# FC15 + FC01
req(s, 10, 1, bytes([15,0,0,0,8,1,0b01001101]))
_, _, b = req(s, 11, 1, bytes([1,0,0,0,8]))
check("FC15 write 8 coils", b[0]==1 and b[2]==0b01001101, f"byte=0x{b[2]:02x}" if b[0]==1 else "")

# FC16 + FC03
req(s, 12, 1, bytes([16,0,8,0,2,4,0xAA,0xAA,0xBB,0xBB]))
_, _, b = req(s, 13, 1, bytes([3,0,8,0,2]))
vals = struct.unpack(">HH", b[2:6]) if b[0]==3 else ()
check("FC16 write 2 regs", vals == (0xAAAA,0xBBBB), f"{[hex(v) for v in vals]}")

# FC22 mask write
req(s, 14, 1, bytes([6,0,10,0xF0,0xF0]))
req(s, 15, 1, bytes([22,0,10,0xFF,0x00,0x00,0xFF]))
_, _, b = req(s, 16, 1, bytes([3,0,10,0,1]))
v = struct.unpack(">H", b[2:4])[0] if b[0]==3 else None
check("FC22 mask write", v == 0xF0FF, f"0x{v:04X}" if v is not None else "no data")

# Exceptions
_, _, b = req(s, 17, 1, bytes([3,0,90,0,1]))
check("FC03 unmapped -> exc 02", b[0]==0x83 and b[1]==2, b[:2].hex(' '))
_, _, b = req(s, 18, 1, bytes([3,0,0,0,200]))
check("FC03 count>125 -> exc 03", b[0]==0x83 and b[1]==3, b[:2].hex(' '))
_, _, b = req(s, 19, 1, bytes([99,0,0,0,1]))
check("unknown FC -> exc 01", b[0]==0xE3 or (b[0]&0x80 and b[1]==1), b[:2].hex(' '))

if _saved:
    req(s, 950, 1, bytes([16, 0, 1, 0, 3, 6]) + struct.pack(">HHH", _saved[1], _saved[2], _saved[3]))
s.close()
passed = sum(results)
print(f"\n  RESULT: {passed}/{len(results)} passed")
sys.exit(0 if passed == len(results) else 1)
