#!/usr/bin/env python3
"""Minimal Modbus/TCP-over-TLS server with mutual authentication.

Speaks MBAP on port 802 over TLS, requires a client certificate signed by the
test CA, and answers the function codes the batteries use.
"""
import socket, ssl, struct, sys, threading, time

CA, CERT, KEY = 'local/certs/ca.crt', 'local/certs/server.crt', 'local/certs/server.key'
HR = {i: 0x1000 + i for i in range(16)}
IR = {i: 0x2000 + i for i in range(8)}
COILS = {i: 0 for i in range(16)}
DI = {i: (1 if i & 1 else 0) for i in range(8)}


def exception(unit, fc, code):
    return struct.pack(">BB", fc | 0x80, code)


def handle_pdu(pdu, unit):
    fc = pdu[0]
    if fc in (3, 4):                       # read holding / input
        addr, count = struct.unpack(">HH", pdu[1:5])
        regs = HR if fc == 3 else IR
        if count < 1 or count > 125:
            return exception(unit, fc, 3)
        if addr not in regs or addr + count > max(regs) + 1:
            return exception(unit, fc, 2)
        body = b''.join(struct.pack(">H", regs.get(addr + i, 0)) for i in range(count))
        return bytes([fc, len(body)]) + body
    if fc in (1, 2):                       # read coils / discrete inputs
        addr, count = struct.unpack(">HH", pdu[1:5])
        src = COILS if fc == 1 else DI
        if count < 1 or count > 2000:
            return exception(unit, fc, 3)
        if addr not in src or addr + count > max(src) + 1:
            return exception(unit, fc, 2)
        nbytes = (count + 7) // 8
        data = bytearray(nbytes)
        for i in range(count):
            if src.get(addr + i, 0):
                data[i // 8] |= 1 << (i % 8)
        return bytes([fc, nbytes]) + bytes(data)
    if fc == 5:                            # write single coil
        addr, val = struct.unpack(">HH", pdu[1:5])
        if addr not in COILS:
            return exception(unit, fc, 2)
        COILS[addr] = 1 if val == 0xFF00 else 0
        return pdu[:5]
    if fc == 6:                            # write single register
        addr, val = struct.unpack(">HH", pdu[1:5])
        if addr not in HR:
            return exception(unit, fc, 2)
        HR[addr] = val
        return pdu[:5]
    if fc == 15:                           # write multiple coils
        addr, count, nbytes = struct.unpack(">HHB", pdu[1:6])
        if count < 1 or count > 1968:
            return exception(unit, fc, 3)
        for i in range(count):
            if addr + i not in COILS:
                return exception(unit, fc, 2)
        for i in range(count):
            COILS[addr + i] = 1 if (pdu[6 + i // 8] >> (i % 8)) & 1 else 0
        return pdu[:5]
    if fc == 16:                           # write multiple registers
        addr, count, nbytes = struct.unpack(">HHB", pdu[1:6])
        if count < 1 or count > 123:
            return exception(unit, fc, 3)
        for i in range(count):
            if addr + i not in HR:
                return exception(unit, fc, 2)
        for i in range(count):
            HR[addr + i] = struct.unpack(">H", pdu[6 + 2 * i: 8 + 2 * i])[0]
        return pdu[:5]
    if fc == 22:                           # mask write
        addr, and_m, or_m = struct.unpack(">HHH", pdu[1:7])
        if addr not in HR:
            return exception(unit, fc, 2)
        HR[addr] = (HR[addr] & and_m) | (or_m & ~and_m) & 0xFFFF
        return pdu[:7]
    return exception(unit, fc, 1)


def recv_exact(sock, n):
    buf = b''
    while len(buf) < n:
        chunk = sock.recv(n - len(buf))
        if not chunk:
            return None
        buf += chunk
    return buf


def serve(conn, peer):
    try:
        while True:
            hdr = recv_exact(conn, 7)
            if hdr is None:
                break
            tid, proto, length, unit = struct.unpack(">HHHB", hdr)
            body = recv_exact(conn, length - 1)
            if body is None:
                break
            resp = handle_pdu(body, unit)
            conn.sendall(struct.pack(">HHHB", tid, 0, len(resp) + 1, unit) + resp)
    except (ssl.SSLError, ConnectionError, OSError):
        pass
    finally:
        conn.close()


ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
ctx.load_cert_chain(CERT, KEY)
ctx.load_verify_locations(CA)
ctx.verify_mode = ssl.CERT_REQUIRED           # mutual authentication
ctx.check_hostname = False
ctx.minimum_version = ssl.TLSVersion.TLSv1_2

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 1802
srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
srv.bind(("0.0.0.0", PORT))
srv.listen(5)
print(f"TLS Modbus server listening on {PORT} (mutual auth, CA =", CA, ")", flush=True)

def handshake(raw, peer):
    # A handshake that stalls must not stop the accept loop.
    try:
        raw.settimeout(15)
        conn = ctx.wrap_socket(raw, server_side=True)
        cert = conn.getpeercert()
        subj = cert.get('subject', ()) if cert else ()
        cn = [v for rdn in subj for k, v in rdn if k == 'commonName']
        print(f"client {peer[0]} authenticated, cert CN={cn}", flush=True)
        conn.settimeout(60)
        serve(conn, peer)
    except (ssl.SSLError, OSError) as e:
        print(f"handshake rejected from {peer[0]}: {e}", flush=True)
        try: raw.close()
        except OSError: pass


srv.settimeout(1.0)
while True:
    try:
        raw, peer = srv.accept()
    except socket.timeout:
        continue
    threading.Thread(target=handshake, args=(raw, peer), daemon=True).start()
