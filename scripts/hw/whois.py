#!/usr/bin/env python3
"""Ask every serial port and the network who is behind it.

Every bench firmware publishes its identity in holding register 0:

    HR0 = 0xB0xx   xx = 01 Nano, 02 WROOM, 03 S3, 04 F411, 08 *_maxregs

so a port can be mapped to a board without guessing from the register block.
The console line of each firmware starts with the same tag in brackets.
"""
import argparse, socket, struct, sys, time

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    serial = None

BOARDS = {0x01: "Arduino Nano", 0x02: "ESP32-WROOM", 0x03: "ESP32-S3",
          0x04: "STM32F411", 0x08: "*_maxregs sketch"}


def name_of(hr0):
    if (hr0 & 0xFF00) != 0xB000:
        return f"unknown (HR0=0x{hr0:04X}: firmware without an identity)"
    base = hr0 & 0x00FF
    label = BOARDS.get(base, f"unknown id 0x{base:02X}")
    if base == 0x08:
        return label
    return label


def serial_id(port, parities=("E", "N")):
    """Read HR0 and HR1 over Modbus RTU on one port."""
    try:
        s = serial.Serial(port, 9600, parity=serial.PARITY_NONE, timeout=0.4,
                          stopbits=serial.STOPBITS_ONE, bytesize=serial.EIGHTBITS,
                          exclusive=True)
    except TypeError:
        try:
            s = serial.Serial(port, 9600, parity=serial.PARITY_NONE, timeout=0.4)
        except (OSError, serial.SerialException):
            return None
    except (OSError, serial.SerialException):
        return None
    try:
        for par in parities:
            s.parity = serial.PARITY_EVEN if par == "E" else serial.PARITY_NONE
            s.reset_input_buffer()
            for unit in (1,):
                pdu = bytes([unit, 3, 0, 0, 0, 2])
                frame = pdu + struct.pack("<H", crc16(pdu))
                try:
                    s.write(frame)
                    s.flush()
                except (OSError, serial.SerialException):
                    return None
                raw = s.read(64)
                if not raw or len(raw) < 9 or (raw[1] & 0x80):
                    continue
                mine = raw[:9]
                if crc16(mine[:-2]) != struct.unpack("<H", mine[-2:])[0]:
                    continue        # corrupt, or another master talking
                hr0, hr1 = struct.unpack(">HH", mine[3:7])
                return (par + "1", hr0, hr1)
    finally:
        s.close()
    return None


def crc16(data):
    c = 0xFFFF
    for b in data:
        c ^= b
        for _ in range(8):
            c = (c >> 1) ^ 0xA001 if c & 1 else c >> 1
    return c


def tcp_id(ip, port=502, timeout=3):
    try:
        s = socket.create_connection((ip, port), timeout=timeout)
        s.settimeout(timeout)
        s.sendall(struct.pack(">HHHB", 1, 0, 6, 1) + bytes([3, 0, 0, 0, 2]))
        head = s.recv(7)
        if len(head) < 7:
            s.close(); return None
        _, _, length, _ = struct.unpack(">HHHB", head)
        body = s.recv(length - 1)
        s.close()
        if len(body) < 7 or body[0] != 3:
            return ("tcp", None, None, body[:4].hex(" "))
        hr0, hr1 = struct.unpack(">HH", body[2:6])
        return ("tcp", hr0, hr1, None)
    except OSError:
        return None


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--tcp", action="append", default=[],
                    help="gateway IP to ask as well (repeatable)")
    args = ap.parse_args()

    print("=== serial ports ===")
    if serial is None:
        print("  pyserial is not installed")
    else:
        ports = sorted(p.device for p in list_ports.comports()
                       if p.device.startswith("/dev/ttyUSB") or p.device.startswith("/dev/ttyACM"))
        for port in ports:
            got = serial_id(port)
            if got is None:
                print(f"  {port:14s} no Modbus answer (console, or a master, or quiet)")
                continue
            par, hr0, hr1 = got
            print(f"  {port:14s} {par}  HR0=0x{hr0:04X} HR1=0x{hr1:04X}  -> {name_of(hr0)}")

    print("=== network gateways ===")
    for ip in args.tcp:
        got = tcp_id(ip)
        if got is None:
            print(f"  {ip:14s} no answer on 502")
            continue
        kind, hr0, hr1, note = got
        if hr0 is None:
            print(f"  {ip:14s} answered {note}, no data")
        else:
            print(f"  {ip:14s} HR0=0x{hr0:04X} HR1=0x{hr1:04X}  -> {name_of(hr0)}")


if __name__ == "__main__":
    main()
