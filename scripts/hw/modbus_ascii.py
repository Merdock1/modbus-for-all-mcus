#!/usr/bin/env python3
"""Minimal Modbus ASCII master for the bench.

Modbus ASCII frame: ':' + hex(unit, pdu, lrc) + CR (+ LF).  LRC is the two's
complement of the sum of the raw bytes, sent as two hex characters.
"""
import serial, sys, time


def lrc(data):
    total = sum(data) & 0xFF
    return (-total) & 0xFF


def frame(unit, pdu):
    body = bytes([unit]) + pdu
    return b':' + (body + bytes([lrc(body)])).hex().upper().encode() + b'\r\n'


def crc_free_read(port, unit=1, addr=0, count=2, baud=9600, parity='E', timeout=1.0):
    s = serial.Serial(port, baud, parity=parity, stopbits=1, bytesize=8, timeout=timeout)
    try:
        s.reset_input_buffer()
        s.write(frame(unit, bytes([3, addr >> 8, addr & 0xFF, count >> 8, count & 0xFF])))
        s.flush()
        raw = s.read(256)
    finally:
        s.close()
    return raw


def parse(raw):
    """Return (unit, pdu) or raise with a reason."""
    if not raw or not raw.startswith(b':'):
        raise ValueError(f'no ASCII frame: {raw[:24]!r}')
    end = raw.find(b'\r')
    if end < 0:
        raise ValueError('no CR in the answer')
    hexpart = raw[1:end].decode(errors='replace')
    try:
        data = bytes.fromhex(hexpart)
    except ValueError:
        raise ValueError(f'bad hex: {hexpart!r}')
    if len(data) < 3:
        raise ValueError('frame too short')
    if lrc(data[:-1]) != data[-1]:
        raise ValueError(f'bad LRC: got 0x{data[-1]:02X}, want 0x{lrc(data[:-1]):02X}')
    return data[0], data[1:-1]


if __name__ == '__main__':
    port = sys.argv[1] if len(sys.argv) > 1 else '/dev/ttyUSB1'
    parity = sys.argv[2] if len(sys.argv) > 2 else 'E'
    raw = crc_free_read(port, parity=parity)
    print('raw:', raw[:64])
    try:
        unit, pdu = parse(raw)
        print(f'unit={unit} pdu={pdu.hex(" ")}')
    except ValueError as e:
        print('ERROR:', e)
