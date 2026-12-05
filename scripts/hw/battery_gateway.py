"""Battery E: gateway TCP<->RTU end to end."""
"""End-to-end Modbus/TCP to RTU gateway check."""
import argparse, socket, struct, sys, time

ap = argparse.ArgumentParser(description=__doc__)
ap.add_argument('host', help='IP address of the gateway')
ap.add_argument('--port', type=int, default=502)
args = ap.parse_args()
HOST = args.host
def mbap(tid, unit, pdu): return struct.pack(">HHHB", tid, 0, len(pdu)+1, unit) + pdu
def rx(s, n):
    b = b''
    while len(b) < n:
        c = s.recv(n - len(b))
        if not c: raise ConnectionError("closed")
        b += c
    return b
def transact(s, tid, unit, pdu, timeout=10.0):
    s.settimeout(timeout)
    t0 = time.perf_counter()
    s.sendall(mbap(tid, unit, pdu))
    h = rx(s, 7); rtid, pr, ln, runit = struct.unpack(">HHHB", h)
    body = rx(s, ln - 1)
    return rtid, runit, body, (time.perf_counter()-t0)*1000

results = []
def check(name, cond, detail=""):
    results.append(bool(cond))
    print(f"  {'PASS' if cond else 'FAIL'}  {name:40s} {detail}")

print(f"=== Battery E: gateway TCP:{HOST} -> RTU ===")
s = socket.create_connection((HOST, args.port), timeout=5)

# H-3: the first exchange on a fresh connection is measured, not warmed up.  If
# the gateway cannot answer it, that is a defect to report.
first_ok, first_dt = False, 0.0
try:
    _, _, first_body, first_dt = transact(s, 0, 1, bytes([3, 0, 0, 0, 1]), timeout=10)
    first_ok = bool(first_body) and first_body[0] == 3
except (socket.timeout, ConnectionError, OSError) as e:
    first_body = b''
check("first request on a fresh connection", first_ok,
      f"fc=0x{first_body[0]:02x} in {first_dt:.0f}ms" if first_body else "no answer")

# The RTU side is whatever slave is on the gateway's UART.
tid, unit, body, dt = 0, 0, b'', 0.0
for attempt in range(3):
    try:
        tid, unit, body, dt = transact(s, 1, 1, bytes([3, 0, 0, 0, 4]))
        if body and body[0] == 3: break
    except (socket.timeout, ConnectionError, OSError):
        time.sleep(0.5)
ok = bool(body) and body[0] == 3 and len(body) >= 6
vals = struct.unpack(">HHHH", body[2:10]) if ok else ()
check("TCP FC03 -> RTU FC03", ok, f"{[hex(v) for v in vals]} {dt:.0f}ms")

tid, unit, body, _ = transact(s, 2, 1, bytes([3, 0, 1, 0, 1]))
check("transaction id preserved", tid == 2, f"HR1=0x{struct.unpack('>H', body[2:4])[0]:04X} (expect 0x2222)")

tid, unit, body, _ = transact(s, 3, 2, bytes([3, 0, 0, 0, 1]))
# H-4: the specification says exception 0A (gateway path unavailable); accepting
# "a data answer or any exception" would hide a defect.
is_0a = len(body) >= 2 and body[0] == 0x83 and body[1] == 0x0A
check("unmapped TCP unit 2 -> exception 0A", is_0a,
      f"{body[:2].hex(' ')}" if body else "no answer")

tid, unit, body, _ = transact(s, 4, 1, bytes([99, 0, 0, 0, 1]))
check("unknown function through gateway", body[0] == 0xE3 or body[0] == 0x99 | 0x80, f"fc=0x{body[0]:02x}")

# Write through the gateway
# Write into a register the slave publishes: HR1 is present on every test map.
_, _, before, _ = transact(s, 50, 1, bytes([3, 0, 1, 0, 1]))
old = struct.unpack(">H", before[2:4])[0] if before[0] == 3 else None
transact(s, 5, 1, bytes([6, 0, 1, 0x77, 0x88]))
_, _, body, _ = transact(s, 6, 1, bytes([3, 0, 1, 0, 1]))
check("write through gateway visible", len(body) >= 4 and struct.unpack(">H", body[2:4])[0] == 0x7788,
      f"0x{struct.unpack('>H', body[2:4])[0]:04X}" if len(body) >= 4 else "no answer")

# Throughput through the gateway
t0 = time.perf_counter(); good = 0
for i in range(50):
    try:
        _, _, body, _ = transact(s, 100+i, 1, bytes([3, 0, 0, 0, 2]))
        if body and body[0] == 3: good += 1
    except (socket.timeout, ConnectionError, OSError):
        pass
total = time.perf_counter() - t0
check("50 requests through gateway", good == 50, f"{good}/50, {total*1000/50:.1f} ms each")

# Leave HR1 as it was: the next battery in run_bench.sh expects the start value.
if old is not None:
    try:
        transact(s, 90, 1, bytes([6, 0, 1, old >> 8, old & 0xFF]))
    except (socket.timeout, ConnectionError, OSError):
        pass
s.close()

passed = sum(results)
print(f"\n  RESULT: {passed}/{len(results)} passed")
sys.exit(0 if passed == len(results) else 1)
