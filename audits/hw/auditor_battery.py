#!/usr/bin/env python3
"""Auditor's hardware battery for Modbus for All MCUs.

Complements scripts/hw/: it targets the defect classes found in the audits
(frame overwrite on a shared bus, recovery after noise, boundary and malformed
requests, TCP pipelining and connection isolation) and it keeps a full log of
every frame so the auditor can review the run afterwards.

  python3 audits/hw/auditor_battery.py rtu /dev/ttyUSB3 --parity N --label nano
  python3 audits/hw/auditor_battery.py tcp 192.168.1.23 --label s3-gateway-f411
  python3 audits/hw/auditor_battery.py tcp 192.168.1.22 --direct --label wroom-tcp

Needs pyserial only for the rtu mode.  The register map is discovered at run
time, so no per-board table is needed.  The device under test must publish at
least 7 holding registers starting at address 0 (and 8 coils, if it has coils), and its values are
restored at the end.  Results go to local/bench-results/<date>-<label>.log (outside git).

REQ lines are requirements (PASS/FAIL).  INFO lines record observed behaviour
where the specification leaves room; they never fail the run.
"""
import argparse, os, random, socket, struct, sys, time

LOG = []
RESULTS = []          # (kind, name, ok, detail)

def log(line=""):
    print(line)
    LOG.append(line)

def hexs(b):
    return b.hex(" ") if b else "(nothing)"

def check(name, ok, detail="", kind="REQ"):
    RESULTS.append((kind, name, bool(ok), detail))
    tag = ("PASS" if ok else "FAIL") if kind == "REQ" else "INFO"
    log(f"  {tag}  {name:58s} {detail}")

def info(name, detail):
    check(name, True, detail, kind="INFO")

def crc16(d):
    c = 0xFFFF
    for b in d:
        c ^= b
        for _ in range(8):
            c = (c >> 1) ^ 0xA001 if c & 1 else c >> 1
    return bytes([c & 0xFF, c >> 8])

def resp_len(pdu_head):
    """Length of a response PDU given its first two bytes, or None if unknown."""
    fc = pdu_head[0]
    if fc & 0x80:
        return 2
    if fc in (1, 2, 3, 4, 23):
        return 2 + pdu_head[1]
    if fc in (5, 6, 15, 16):
        return 5
    if fc == 22:
        return 7
    return None

# ---------------------------------------------------------------- transports
class RtuLink:
    kind = "rtu"
    def __init__(self, port, baud, parity, settle=2.5):
        import serial
        par = {"E": serial.PARITY_EVEN, "N": serial.PARITY_NONE, "O": serial.PARITY_ODD}[parity]
        self.ser = serial.Serial(port, baud, bytesize=8, parity=par, stopbits=1, timeout=0)
        self.baud = baud
        self.char_s = 11.0 / baud
        self.t35 = max(0.00175, 3.5 * self.char_s) if baud > 19200 else 3.5 * self.char_s
        # Opening the port toggles DTR, and that resets an Arduino wired through
        # its USB adapter.  Wait for the board to boot instead of retrying
        # requests: a retry would hide a first request that is really lost.
        time.sleep(max(0.3, settle))
        self.drain()

    def drain(self):
        time.sleep(0.02)
        self.ser.reset_input_buffer()

    def write_raw(self, data):
        self.ser.write(data)
        self.ser.flush()

    def read_window(self, first_timeout=1.0, quiet=None):
        """Collect everything that arrives: wait up to first_timeout for the
        first byte, then until the line is quiet."""
        quiet = quiet if quiet is not None else max(0.06, 20 * self.char_s)
        buf = b""
        deadline = time.perf_counter() + first_timeout
        last = None
        while True:
            chunk = self.ser.read(512)
            now = time.perf_counter()
            if chunk:
                buf += chunk
                last = now
                self.last_rx = now
            elif last is not None and now - last > quiet:
                break
            elif last is None and now > deadline:
                break
            else:
                time.sleep(0.001)
        return buf

    @staticmethod
    def split(data):
        """Split a byte run into valid RTU frames; returns (frames, leftover)."""
        frames, i = [], 0
        while len(data) - i >= 5:
            n = resp_len(data[i + 1:i + 3])
            if n is None or len(data) - i < 1 + n + 2:
                break
            adu = data[i:i + 1 + n + 2]
            if crc16(adu[:-2]) != adu[-2:]:
                break
            frames.append(adu)
            i += len(adu)
        return frames, data[i:]

    def xfer(self, unit, pdu, timeout=1.0):
        """One request.  Returns (response pdu or None, all raw bytes, ms)."""
        self.drain()
        adu = bytes([unit]) + pdu
        t0 = time.perf_counter()
        self.write_raw(adu + crc16(adu))
        self.last_rx = None
        raw = self.read_window(timeout)
        dt = ((self.last_rx or time.perf_counter()) - t0) * 1000   # up to the last byte received
        frames, rest = self.split(raw)
        log(f"      > {hexs(adu + crc16(adu))}")
        log(f"      < {hexs(raw)}   [{dt:.1f} ms]")
        if len(frames) == 1 and not rest and frames[0][0] == unit:
            return frames[0][1:-2], raw, dt
        return None, raw, dt

    def close(self):
        self.ser.close()

class TcpLink:
    kind = "tcp"
    def __init__(self, host, port):
        self.host, self.port = host, port
        self.tid = random.randint(1, 30000)
        self.sock = None
        self.connect()

    def connect(self):
        self.sock = socket.create_connection((self.host, self.port), timeout=5)
        self.sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)

    @staticmethod
    def recv_exact(sock, n, timeout):
        sock.settimeout(timeout)
        buf = b""
        while len(buf) < n:
            c = sock.recv(n - len(buf))
            if not c:
                raise ConnectionError("closed by peer")
            buf += c
        return buf

    @staticmethod
    def mbap(tid, unit, pdu):
        return struct.pack(">HHHB", tid, 0, len(pdu) + 1, unit) + pdu

    def xfer(self, unit, pdu, timeout=3.0):
        self.tid = (self.tid % 65000) + 1
        req = self.mbap(self.tid, unit, pdu)
        t0 = time.perf_counter()
        raw = b""
        try:
            self.sock.sendall(req)
            head = self.recv_exact(self.sock, 7, timeout)
            tid, proto, length, runit = struct.unpack(">HHHB", head)
            body = self.recv_exact(self.sock, length - 1, timeout)
            raw = head + body
        except (socket.timeout, ConnectionError, OSError) as e:
            dt = (time.perf_counter() - t0) * 1000
            log(f"      > {hexs(req)}")
            log(f"      < {hexs(raw)}   [{dt:.1f} ms] {type(e).__name__}")
            if not isinstance(e, socket.timeout):
                try:
                    self.sock.close(); self.connect()
                except OSError:
                    pass
            return None, raw, dt
        dt = (time.perf_counter() - t0) * 1000
        log(f"      > {hexs(req)}")
        log(f"      < {hexs(raw)}   [{dt:.1f} ms]")
        if tid != self.tid or proto != 0 or runit != unit:
            return None, raw, dt
        return body, raw, dt

    def close(self):
        try:
            self.sock.close()
        except OSError:
            pass

# ------------------------------------------------------------------ helpers
def rd(link, unit, fc, addr, count):
    return link.xfer(unit, struct.pack(">BHH", fc, addr, count))

def words(pdu):
    return list(struct.unpack(">" + "H" * (pdu[1] // 2), pdu[2:2 + pdu[1]]))

def exc(pdu):
    return pdu[1] if pdu and pdu[0] & 0x80 and len(pdu) == 2 else None

def discover(link, unit, fc):
    """Largest count readable from address 0 (up to 64)."""
    best = 0
    for n in (1, 2, 4, 8, 16, 32, 64):
        p, _, _ = rd(link, unit, fc, 0, n)
        if p and p[0] == fc:
            best = n
        else:
            break
    if best in (0, 64):
        return best
    lo, hi = best, best * 2
    while hi - lo > 1:
        mid = (lo + hi) // 2
        p, _, _ = rd(link, unit, fc, 0, mid)
        if p and p[0] == fc:
            lo = mid
        else:
            hi = mid
    return lo

# ---------------------------------------------------- tests on any transport
def common_tests(link, unit, m):
    nH, nI, nC, nD = m["H"], m["I"], m["C"], m["D"]
    log("\n--- Reads and boundaries")
    for fc, n, name in ((3, nH, "holding"), (4, nI, "input registers"), (1, nC, "coils"), (2, nD, "discrete inputs")):
        if n == 0:
            info(f"FC{fc:02d} {name}", "area not published, skipped")
            continue
        p, _, _ = rd(link, unit, fc, 0, n)
        check(f"FC{fc:02d} read the whole block ({n})", p and p[0] == fc and len(p) == resp_len(p[:2]))
    p, _, _ = rd(link, unit, 3, 0, nH + 1)
    check("FC03 one past the block -> exception 02", exc(p) == 2, f"got {hexs(p)}")
    p, _, _ = rd(link, unit, 3, nH, 1)
    check("FC03 first address after the block -> exception 02", exc(p) == 2, f"got {hexs(p)}")
    p, _, _ = rd(link, unit, 3, 0, 0)
    check("FC03 quantity 0 -> exception 03", exc(p) == 3, f"got {hexs(p)}")
    p, _, _ = rd(link, unit, 3, 0, 126)
    check("FC03 quantity 126 -> exception 03", exc(p) == 3, f"got {hexs(p)}")
    p, _, _ = rd(link, unit, 1, 0, 2001)
    check("FC01 quantity 2001 -> exception 03", exc(p) == 3, f"got {hexs(p)}")
    p, _, _ = link.xfer(unit, bytes([0x63, 0, 0, 0, 1]))
    check("unknown function 0x63 -> exception 01", p == bytes([0xE3, 1]), f"got {hexs(p)}")

    log("\n--- Writes, echoes and read-back")
    r = min(5, nH - 1)
    req = struct.pack(">BHH", 6, r, 0xABCD)
    p, _, _ = link.xfer(unit, req)
    check("FC06 echo equals the request", p == req, f"got {hexs(p)}")
    p, _, _ = rd(link, unit, 3, r, 1)
    check("FC06 value read back", p and p[0] == 3 and words(p) == [0xABCD])
    req = struct.pack(">BHHB", 16, 2, 3, 6) + struct.pack(">HHH", 0x1111, 0x2222, 0x3333)
    p, _, _ = link.xfer(unit, req)
    check("FC16 answer is address + quantity", p == req[:5], f"got {hexs(p)}")
    p, _, _ = rd(link, unit, 3, 2, 3)
    check("FC16 values read back", p and p[0] == 3 and words(p) == [0x1111, 0x2222, 0x3333])
    p, _, _ = link.xfer(unit, struct.pack(">BHHB", 16, 2, 3, 4) + b"\x00" * 6)
    check("FC16 byte count that does not match -> exception 03", exc(p) == 3, f"got {hexs(p)}")
    p, _, _ = link.xfer(unit, struct.pack(">BHHB", 16, nH - 1, 2, 4) + b"\x00" * 4)
    check("FC16 crossing the end of the block -> exception 02", exc(p) == 2, f"got {hexs(p)}")
    p, _, _ = rd(link, unit, 3, nH - 1, 1)
    last_before = words(p)[0] if p and p[0] == 3 else None
    link.xfer(unit, struct.pack(">BHHB", 16, nH - 1, 2, 4) + b"\xDE\xAD\xBE\xEF")
    p, _, _ = rd(link, unit, 3, nH - 1, 1)
    check("rejected FC16 changed nothing (atomic)", p and p[0] == 3 and
          (words(p)[0] != 0xDEAD if (nH - 1) in m.get("V", set()) else words(p)[0] == last_before))
    if nC:
        req = struct.pack(">BHH", 5, 3, 0xFF00)
        p, _, _ = link.xfer(unit, req)
        check("FC05 echo equals the request", p == req, f"got {hexs(p)}")
        p, _, _ = rd(link, unit, 1, 0, 8)
        check("FC05 coil read back", p and p[0] == 1 and p[2] & 0x08)
        p, _, _ = link.xfer(unit, struct.pack(">BHH", 5, 3, 0x1234))
        check("FC05 value other than FF00/0000 -> exception 03", exc(p) == 3, f"got {hexs(p)}")
        p, _, _ = link.xfer(unit, struct.pack(">BHHBB", 15, 0, 8, 1, 0b01001101))
        check("FC15 answer is address + quantity", p == struct.pack(">BHH", 15, 0, 8), f"got {hexs(p)}")
        p, _, _ = rd(link, unit, 1, 0, 8)
        check("FC15 coils read back", p and p[0] == 1 and p[2] == 0b01001101)
        link.xfer(unit, struct.pack(">BHHBB", 15, 0, 8, 1, 0))
    link.xfer(unit, struct.pack(">BHH", 6, 6, 0xF0F0))
    req = struct.pack(">BHHH", 22, 6, 0xFF00, 0x00FF)
    p, _, _ = link.xfer(unit, req)
    check("FC22 echo equals the request", p == req, f"got {hexs(p)}")
    p, _, _ = rd(link, unit, 3, 6, 1)
    check("FC22 result (reg AND FF00) OR (00FF AND NOT FF00)", p and p[0] == 3 and words(p) == [0xF0FF])
    p, _, _ = link.xfer(unit, struct.pack(">BHHHHB", 23, 4, 2, 4, 1, 2) + struct.pack(">H", 0x4321))
    check("FC23 writes first, then reads the new value", p and p[0] == 23 and words(p)[0] == 0x4321, f"got {hexs(p)}")

def soak(link, unit, m, count):
    log(f"\n--- Soak: {count} mixed requests with verification")
    nH = m["H"]
    vol = m.get("V", set())
    shadow = {}
    bad, lat = 0, []
    saved = LOG[:]             # keep the log small: only failures are kept
    for i in range(count):
        mark = len(LOG)
        a = random.randrange(0, min(nH, 8))
        op = random.random()
        ok = True
        if op < 0.4:
            v = random.randrange(0, 65536)
            p, _, dt = link.xfer(unit, struct.pack(">BHH", 6, a, v))
            ok = p == struct.pack(">BHH", 6, a, v)
            if ok:
                shadow[a] = v
        elif op < 0.6 and a + 2 <= nH:
            v = [random.randrange(0, 65536) for _ in range(2)]
            p, _, dt = link.xfer(unit, struct.pack(">BHHB", 16, a, 2, 4) + struct.pack(">HH", *v))
            ok = p == struct.pack(">BHH", 16, a, 2)
            if ok:
                shadow[a], shadow[a + 1] = v
        else:
            p, _, dt = rd(link, unit, 3, a, 1)
            ok = bool(p) and p[0] == 3 and (a in vol or a not in shadow or words(p)[0] == shadow[a])
        if ok:
            lat.append(dt)
            del LOG[mark:]
        else:
            bad += 1
            LOG.append(f"      ^ soak request {i} FAILED")
    lat.sort()
    detail = f"{count - bad}/{count} correct"
    if lat:
        detail += f", ms: median {lat[len(lat)//2]:.1f}, p95 {lat[int(len(lat)*.95)]:.1f}, max {lat[-1]:.1f}"
    check(f"soak of {count} requests without a single error", bad == 0, detail)

# ------------------------------------------------------------- RTU specific
def rtu_tests(link, unit, m):
    nH = m["H"]
    other = unit + 1 if unit < 247 else unit - 1
    def alive(name):
        p, _, _ = rd(link, unit, 3, 0, 1)
        check(name, p and p[0] == 3, f"got {hexs(p)}")

    log("\n--- Silence cases")
    p, raw, _ = rd(link, other, 3, 0, 1)
    check(f"request for unit {other} -> silence", raw == b"", f"got {hexs(raw)}")
    link.drain(); link.write_raw(bytes([unit, 3, 0, 0, 0, 1, 0, 0])); raw = link.read_window(0.5)
    log(f"      < {hexs(raw)}")
    check("request with a wrong CRC -> silence", raw == b"", f"got {hexs(raw)}")
    p, raw, _ = rd(link, 0, 3, 0, 1)
    check("broadcast read (unit 0, FC03) -> silence", raw == b"", f"got {hexs(raw)}")
    p, raw, _ = link.xfer(0, struct.pack(">BHH", 6, 1, 0x5A5A))
    p2, _, _ = rd(link, unit, 3, 1, 1)
    check("broadcast write -> silence and value applied", raw == b"" and p2 and words(p2) == [0x5A5A], f"answer {hexs(raw)}")
    alive("still answering after the silence cases")

    log("\n--- Malformed and oversized frames")
    p, raw, _ = link.xfer(unit, bytes([3, 0, 0]))
    info("FC03 with a truncated PDU and a valid CRC", f"answer {hexs(raw)}")
    p, raw, _ = link.xfer(unit, bytes([0x00, 0, 0, 0, 1]))
    info("function code 0x00", f"answer {hexs(raw)}")
    p, raw, _ = link.xfer(unit, bytes([0x83, 0x02]))
    info("a response-like frame (FC 0x83) sent as a request", f"answer {hexs(raw)}")
    big = bytes([unit, 16]) + bytes(random.randrange(256) for _ in range(296))
    link.drain(); link.write_raw(big + crc16(big)); raw = link.read_window(0.6)
    log(f"      > 300-byte frame with a valid CRC\n      < {hexs(raw)}")
    check("300-byte frame with a valid CRC -> silence", raw == b"", f"got {hexs(raw)}")
    alive("still answering after the oversized frame")
    noise = bytes(random.randrange(256) for _ in range(64))
    link.drain(); link.write_raw(noise); raw = link.read_window(0.4)
    log(f"      > 64 random bytes\n      < {hexs(raw)}")
    info("64 random bytes", f"answer {hexs(raw)}")
    alive("still answering after random noise")

    log("\n--- Frames for another unit followed by ours (shared-bus case, audit MF-31)")
    stable = [i for i in range(nH - 1, 1, -1) if i not in m.get("V", set())]
    r7, r1 = (min(7, nH - 1) if min(7, nH - 1) in stable else stable[0]), 1
    p, _, _ = rd(link, unit, 3, r7, 1)
    base7 = words(p)[0] if p and p[0] == 3 else None
    foreign_req = bytes([other]) + struct.pack(">BHH", 6, r7, 0x0063)
    foreign_rsp = bytes([other, 3, 2, 0x12, 0x34])
    for label, foreign in (("request", foreign_req), ("response", foreign_rsp)):
        for mult in (1.5, 3, 8, 20):
            gap = link.t35 * mult
            spurious = wrong = lost = unread = 0
            for i in range(10):
                val = 0x4000 + i
                mine = bytes([unit]) + struct.pack(">BHH", 6, r1, val)
                link.drain()
                link.write_raw(foreign + crc16(foreign))
                time.sleep(gap)
                link.write_raw(mine + crc16(mine))
                raw = link.read_window(0.8)
                frames, rest = link.split(raw)
                if raw == mine + crc16(mine):
                    pass
                elif raw == b"":
                    lost += 1
                else:
                    spurious += 1
                    log(f"      ! gap {gap*1000:.1f} ms: sent {hexs(mine)}, bus answered {hexs(raw)}")
                # Read the register back.  "No answer" is not "changed": retry
                # once and count an unanswered read apart from a changed value.
                p, _, _ = rd(link, unit, 3, r7, 1)
                if not (p and p[0] == 3):
                    time.sleep(0.2)
                    p, _, _ = rd(link, unit, 3, r7, 1)
                if not (p and p[0] == 3):
                    unread += 1
                    log(f"      ! read-back of register {r7} not answered (twice)")
                elif words(p)[0] != base7:
                    wrong += 1
                    log(f"      ! register {r7} changed by a frame addressed to unit {other}: {hexs(p)}")
                    link.xfer(unit, struct.pack(">BHH", 6, r7, base7 or 0))
            name = f"foreign {label}, then ours after {mult:g} x t3.5 ({gap*1000:.1f} ms)"
            check(name + ": no foreign data applied, no wrong answer", wrong == 0 and spurious == 0,
                  f"10 runs: {spurious} wrong answers, {wrong} foreign writes applied")
            if unread:
                check(name + ": read-back answered", False, f"{unread}/10 read-backs not answered")
            if mult >= 3:
                check(name + ": our request answered", lost == 0, f"{10 - lost}/10 answered")
            else:
                info(name + ": our request answered", f"{10 - lost}/10 (the gap may shrink below t3.5 on a USB adapter)")
    alive("still answering after the shared-bus sequences")

    log("\n--- Timing")
    a = bytes([unit]) + struct.pack(">BHH", 3, 0, 1); a += crc16(a)
    link.drain(); link.write_raw(a + a); raw = link.read_window(0.8)
    frames, rest = link.split(raw)
    log(f"      > two requests back to back, no gap\n      < {hexs(raw)}")
    info("two requests with no silence between them", f"{len(frames)} valid answers, {len(rest)} other bytes")
    alive("still answering after back-to-back requests")
    link.drain(); link.write_raw(a[:4]); time.sleep(link.t35 * 10); link.write_raw(a[4:]); raw = link.read_window(0.6)
    log(f"      > one request with a pause of 10 x t3.5 in the middle\n      < {hexs(raw)}")
    info("request split by a long pause", f"answer {hexs(raw)} (the specification asks to discard it)")
    alive("still answering after the split request")
    t = []
    for _ in range(50):
        p, _, dt = rd(link, unit, 3, 0, 2)
        if p:
            t.append(dt)
    del LOG[-100:]
    wire = (8 + 9) * link.char_s * 1000
    if t:
        t.sort()
        info("round trip of FC03 x2", f"min {t[0]:.1f} ms, median {t[len(t)//2]:.1f} ms, on the wire {wire:.1f} ms")

# ------------------------------------------------------------- TCP specific
def tcp_tests(link, unit, m, direct):
    host, port = link.host, link.port
    def fresh():
        s = socket.create_connection((host, port), timeout=5)
        s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        return s
    def one(s, tid, pdu, timeout=3.0, u=None):
        s.sendall(TcpLink.mbap(tid, unit if u is None else u, pdu))
        head = TcpLink.recv_exact(s, 7, timeout)
        rtid, proto, length, runit = struct.unpack(">HHHB", head)
        return rtid, runit, TcpLink.recv_exact(s, length - 1, timeout)
    def alive(name):
        try:
            s = fresh(); rtid, _, body = one(s, 7, struct.pack(">BHH", 3, 0, 1)); s.close()
            check(name, rtid == 7 and body[0] == 3)
        except (OSError, ConnectionError) as e:
            check(name, False, f"{type(e).__name__}: {e}")

    log("\n--- Connection behaviour")
    try:
        s = fresh(); t0 = time.perf_counter()
        rtid, _, body = one(s, 1, struct.pack(">BHH", 3, 0, 1), timeout=5); dt = (time.perf_counter() - t0) * 1000
        s.close()
        check("first request on a new connection is answered (no warm-up)", rtid == 1 and body[0] == 3, f"{dt:.0f} ms")
    except (OSError, ConnectionError) as e:
        check("first request on a new connection is answered (no warm-up)", False, f"{type(e).__name__}")
    p, _, _ = link.xfer(77, struct.pack(">BHH", 3, 0, 1))
    if direct:
        info("request for unit 77 on a direct TCP server", f"answer {hexs(p)}")
    else:
        check("unit without a route -> exception 0A", p == bytes([0x83, 0x0A]), f"got {hexs(p)}")

    log("\n--- Pipelining and isolation")
    try:
        s = fresh()
        for i in range(4):
            link.xfer(unit, struct.pack(">BHH", 6, i, 0x0A00 + i))
        s.sendall(b"".join(TcpLink.mbap(100 + i, unit, struct.pack(">BHH", 3, i, 1)) for i in range(4)))
        got = {}
        for _ in range(4):
            head = TcpLink.recv_exact(s, 7, 6)
            rtid, _, length, _ = struct.unpack(">HHHB", head)
            got[rtid] = TcpLink.recv_exact(s, length - 1, 6)
        s.close()
        good = all(got.get(100 + i) == bytes([3, 2]) + struct.pack(">H", 0x0A00 + i) for i in range(4))
        check("4 requests sent at once: 4 answers, each with its own transaction id", good,
              ", ".join(f"{k}:{hexs(v)}" for k, v in sorted(got.items())))
    except (OSError, ConnectionError) as e:
        check("4 requests sent at once: 4 answers, each with its own transaction id", False, f"{type(e).__name__}: {e}")
    try:
        a, b = fresh(), fresh(); mixed = 0
        link.xfer(unit, struct.pack(">BHH", 6, 0, 0xAAAA)); link.xfer(unit, struct.pack(">BHH", 6, 1, 0xBBBB))
        for i in range(20):
            a.sendall(TcpLink.mbap(500 + i, unit, struct.pack(">BHH", 3, 0, 1)))
            b.sendall(TcpLink.mbap(500 + i, unit, struct.pack(">BHH", 3, 1, 1)))
            ra = TcpLink.recv_exact(a, 11, 6); rb = TcpLink.recv_exact(b, 11, 6)
            if ra[9:] != b"\xAA\xAA" or rb[9:] != b"\xBB\xBB":
                mixed += 1
                log(f"      ! same transaction id on two connections: A got {hexs(ra)}, B got {hexs(rb)}")
        a.close(); b.close()
        check("two connections using the same transaction ids never get each other's answer", mixed == 0, f"{mixed}/20 mixed")
    except (OSError, ConnectionError) as e:
        check("two connections using the same transaction ids never get each other's answer", False, f"{type(e).__name__}: {e}")

    log("\n--- Malformed MBAP and partial frames")
    for name, frame in (("protocol id 1", struct.pack(">HHHB", 9, 1, 6, unit) + struct.pack(">BHH", 3, 0, 1)),
                        ("length 0", struct.pack(">HHHB", 9, 0, 0, unit)),
                        ("length 300", struct.pack(">HHHB", 9, 0, 300, unit) + b"\x03" * 20)):
        try:
            s = fresh(); s.sendall(frame); s.settimeout(3)
            try:
                d = s.recv(64)
                info(f"MBAP with {name}", "connection closed by the device" if d == b"" else f"answer {hexs(d)}")
            except socket.timeout:
                info(f"MBAP with {name}", "no answer, connection left open")
            except ConnectionError:
                info(f"MBAP with {name}", "connection closed by the device")
            s.close()
        except OSError as e:
            info(f"MBAP with {name}", f"{type(e).__name__}")
        alive(f"still serving after MBAP with {name}")
    try:
        s = fresh(); f = TcpLink.mbap(21, unit, struct.pack(">BHH", 3, 0, 1))
        s.sendall(f[:7]); time.sleep(0.2); s.sendall(f[7:])
        head = TcpLink.recv_exact(s, 7, 4); s.close()
        check("frame sent in two parts 200 ms apart is answered", struct.unpack(">H", head[:2])[0] == 21)
    except (OSError, ConnectionError) as e:
        check("frame sent in two parts 200 ms apart is answered", False, f"{type(e).__name__}")
    try:
        s = fresh(); s.sendall(TcpLink.mbap(22, unit, struct.pack(">BHH", 3, 0, 1))[:9]); s.settimeout(4)
        try:
            d = s.recv(16)
            info("frame left unfinished for 4 s", "connection closed by the device" if d == b"" else f"answer {hexs(d)}")
        except socket.timeout:
            info("frame left unfinished for 4 s", "connection left open")
        except ConnectionError:
            info("frame left unfinished for 4 s", "connection closed by the device")
        s.close()
    except OSError as e:
        info("frame left unfinished for 4 s", f"{type(e).__name__}")
    alive("still serving after an unfinished frame")

    log("\n--- More connections than slots")
    socks, served = [], 0
    for i in range(6):
        try:
            s = fresh(); socks.append(s)
            rtid, _, body = one(s, 30 + i, struct.pack(">BHH", 3, 0, 1), timeout=3)
            served += body[0] == 3
        except (OSError, ConnectionError):
            pass
    first_alive = False
    try:
        rtid, _, body = one(socks[0], 99, struct.pack(">BHH", 3, 0, 1), timeout=3); first_alive = body[0] == 3
    except (OSError, ConnectionError, IndexError):
        pass
    info("6 more connections opened one after another", f"{served} served (the battery keeps 1 open); the first of them still works afterwards: {first_alive}")
    for s in socks:
        s.close()
    time.sleep(0.5)
    alive("still serving after closing all of them")

# --------------------------------------------------------------------- main
def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="mode", required=True)
    r = sub.add_parser("rtu"); r.add_argument("port"); r.add_argument("--baud", type=int, default=9600)
    r.add_argument("--parity", default="E", choices=["E", "N", "O"])
    r.add_argument("--settle", type=float, default=2.5,
                   help="seconds to wait after opening the port (board reset by DTR); default 2.5")
    t = sub.add_parser("tcp"); t.add_argument("host"); t.add_argument("--port", type=int, default=502)
    t.add_argument("--direct", action="store_true", help="the device is a TCP server, not a gateway")
    for p in (r, t):
        p.add_argument("--unit", type=int, default=1)
        p.add_argument("--soak", type=int, default=1000)
        p.add_argument("--label", default="device")
        p.add_argument("--outdir", default=None,
                       help="folder for the log; default <repo>/local/bench-results")
        p.add_argument("--seed", type=int, default=None)
    a = ap.parse_args()
    seed = a.seed if a.seed is not None else int(time.time())
    random.seed(seed)
    stamp = time.strftime("%Y%m%d-%H%M%S")
    log(f"Modbus for All MCUs - auditor battery   {stamp}   seed {seed}")
    log("command: " + " ".join(sys.argv[1:]))
    link = RtuLink(a.port, a.baud, a.parity, a.settle) if a.mode == "rtu" else TcpLink(a.host, a.port)
    unit = a.unit
    log("\n--- Discovery")
    m = {k: discover(link, unit, fc) for k, fc in (("H", 3), ("I", 4), ("C", 1), ("D", 2))}
    del LOG[3:]
    log(f"map from address 0: {m['H']} holding, {m['I']} input registers, {m['C']} coils, {m['D']} discrete inputs")
    if m["H"] < 7:
        log("STOP: the device does not answer FC03 for 7 holding registers at address 0."
            " Check wiring, speed, parity and unit.")
        code = 2
    else:
        # Registers that the firmware changes by itself (counters, uptime) cannot
        # be used to verify writes: find them before testing.
        snaps = []
        for _ in range(3):
            p, _, _ = rd(link, unit, 3, 0, m["H"])
            snaps.append(words(p) if p and p[0] == 3 else None)
            time.sleep(1.2)
        good = [x for x in snaps if x]
        m["V"] = set(i for i in range(m["H"]) if len(set(x[i] for x in good)) > 1) if good else set()
        if m["V"]:
            log(f"holding registers that change by themselves (not used for verification): {sorted(m['V'])}")
        p, _, _ = rd(link, unit, 3, 0, m["H"]); keep_h = words(p)
        keep_c = None
        if m["C"]:
            p, _, _ = rd(link, unit, 1, 0, m["C"]); keep_c = p[2:]
        try:
            common_tests(link, unit, m)
            if a.mode == "rtu":
                rtu_tests(link, unit, m)
            else:
                tcp_tests(link, unit, m, a.direct)
            soak(link, unit, m, a.soak)
        finally:
            mark = len(LOG)
            link.xfer(unit, struct.pack(">BHHB", 16, 0, len(keep_h), 2 * len(keep_h)) + struct.pack(">" + "H" * len(keep_h), *keep_h))
            if keep_c is not None:
                link.xfer(unit, struct.pack(">BHHB", 15, 0, m["C"], len(keep_c)) + keep_c)
            del LOG[mark:]
        req = [x for x in RESULTS if x[0] == "REQ"]
        failed = [x for x in req if not x[2]]
        log(f"\nRESULT: {len(req) - len(failed)}/{len(req)} requirements passed, "
            f"{len(RESULTS) - len(req)} observations recorded")
        for _, name, _, detail in failed:
            log(f"  FAILED: {name}  {detail}")
        code = 1 if failed else 0
    link.close()
    # Logs carry frames from the owner's bench: they go to local/bench-results/
    # (outside git) unless --outdir says otherwise.
    here = os.path.dirname(os.path.abspath(__file__))
    out = a.outdir or os.path.join(here, "..", "..", "local", "bench-results")
    out = os.path.normpath(out)
    os.makedirs(out, exist_ok=True)
    path = os.path.join(out, f"{stamp}-{a.label}.log")
    with open(path, "w") as f:
        f.write("\n".join(LOG) + "\n")
    print(f"\nlog saved to {path}")
    sys.exit(code)

if __name__ == "__main__":
    main()
