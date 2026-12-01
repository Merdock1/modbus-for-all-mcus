#!/usr/bin/env python3
"""External interoperability client for the POSIX server."""
import socket
import struct
import subprocess
import sys
import time

PORT = 15020


def recv_exact(sock, n):
    data = b""
    while len(data) < n:
        chunk = sock.recv(n - len(data))
        if not chunk:
            raise RuntimeError("connection closed")
        data += chunk
    return data


def request(sock, tid, unit, pdu):
    sock.sendall(struct.pack(">HHHB", tid, 0, len(pdu) + 1, unit) + pdu)
    header = recv_exact(sock, 7)
    _, _, length, unit = struct.unpack(">HHHB", header)
    return unit, recv_exact(sock, length - 1)


def main():
    server = subprocess.Popen([sys.argv[1], str(PORT)], stdout=subprocess.PIPE, text=True)
    try:
        line = server.stdout.readline().strip()
        if line != "interop-server-ready":
            raise RuntimeError(line)
        deadline = time.time() + 5
        sock = None
        while time.time() < deadline:
            try:
                sock = socket.create_connection(("127.0.0.1", PORT), timeout=1)
                break
            except OSError:
                time.sleep(0.05)
        if sock is None:
            raise RuntimeError("server did not accept")
        sock.settimeout(2)

        # FC03 read 2 holding registers at 0
        unit, pdu = request(sock, 1, 1, bytes([0x03, 0x00, 0x00, 0x00, 0x02]))
        assert unit == 1 and pdu[0] == 0x03 and pdu[1] == 4, pdu.hex()
        assert struct.unpack(">HH", pdu[2:6]) == (1234, 0), pdu.hex()

        # FC06 write register 1
        unit, pdu = request(sock, 2, 1, bytes([0x06, 0x00, 0x01, 0x10, 0xE1]))
        assert pdu[0] == 0x06 and pdu[1:3] == b"\x00\x01", pdu.hex()
        unit, pdu = request(sock, 3, 1, bytes([0x03, 0x00, 0x01, 0x00, 0x01]))
        assert struct.unpack(">H", pdu[2:4])[0] == 0x10E1, pdu.hex()

        # FC01 read coils, FC05 write coil
        unit, pdu = request(sock, 4, 1, bytes([0x01, 0x00, 0x00, 0x00, 0x04]))
        assert pdu[0] == 0x01 and pdu[1] == 1, pdu.hex()
        unit, pdu = request(sock, 5, 1, bytes([0x05, 0x00, 0x02, 0xFF, 0x00]))
        assert pdu[0] == 0x05, pdu.hex()

        # FC08 diagnostics / FC2B device identification
        unit, pdu = request(sock, 6, 1, bytes([0x08, 0x00, 0x00, 0x12, 0x34]))
        assert pdu[0] == 0x08 and pdu[3:5] == b"\x12\x34", pdu.hex()
        unit, pdu = request(sock, 7, 1, bytes([0x2B, 0x0E, 0x01, 0x00]))
        assert pdu[0] == 0x2B or pdu[0] == 0xAB, pdu.hex()

        sock.close()
        print("INTEROP OK")
    finally:
        server.terminate()
        server.wait(timeout=5)


if __name__ == "__main__":
    main()
