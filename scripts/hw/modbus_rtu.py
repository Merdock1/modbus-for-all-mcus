"""Reusable Modbus RTU client for the hardware battery."""
import serial, time, struct

def crc16(d):
    c = 0xFFFF
    for b in d:
        c ^= b
        for _ in range(8):
            c = (c >> 1) ^ 0xA001 if c & 1 else c >> 1
    return bytes([c & 0xFF, (c >> 8) & 0xFF])

class Rtu:
    def __init__(self, port, baud=9600, parity=serial.PARITY_EVEN, timeout=0.5):
        self.ser = serial.Serial(port, baud, timeout=timeout, parity=parity,
                                 stopbits=1, bytesize=8)
        self.baud = baud

    def raw(self, adu, expected=None, wait=None):
        """Send a PDU and read `expected` bytes (or until timeout)."""
        t0 = time.perf_counter()
        self.ser.reset_input_buffer()
        self.ser.write(adu + crc16(adu))
        self.ser.flush()
        if expected is not None:
            data = self.ser.read(expected)
        else:
            if wait is None:
                wait = max(0.15, 11 * 2 * (3 + 2) / (self.baud / 10.0))
            time.sleep(wait)
            data = self.ser.read(512)
        dt = (time.perf_counter() - t0) * 1000
        ok = len(data) >= 5 and crc16(data[:-2]) == data[-2:]
        return data, ok, dt

    def read(self, unit, fc, addr, count):
        exp = 3 + 2 * count + 2 if fc in (3, 4) else 3 + (count + 7) // 8 + 2
        return self.raw(bytes([unit, fc, addr >> 8, addr & 0xFF, count >> 8, count & 0xFF]), exp)

    def write_single_reg(self, unit, addr, value):
        return self.raw(bytes([unit, 6, addr >> 8, addr & 0xFF, value >> 8, value & 0xFF]), 8)

    def write_coil(self, unit, addr, on):
        v = 0xFF00 if on else 0x0000
        return self.raw(bytes([unit, 5, addr >> 8, addr & 0xFF, v >> 8, v & 0xFF]), 8)

    def write_regs(self, unit, addr, values):
        n = len(values)
        pdu = bytes([unit, 16, addr >> 8, addr & 0xFF, n >> 8, n & 0xFF, n * 2])
        for v in values:
            pdu += struct.pack(">H", v)
        return self.raw(pdu, 8)

    def write_coils(self, unit, addr, bits):
        n = len(bits)
        nbytes = (n + 7) // 8
        pdu = bytes([unit, 15, addr >> 8, addr & 0xFF, n >> 8, n & 0xFF, nbytes])
        data = bytearray(nbytes)
        for i, b in enumerate(bits):
            if b:
                data[i // 8] |= 1 << (i % 8)
        return self.raw(pdu + bytes(data), 8)

    def mask_write(self, unit, addr, and_m, or_m):
        return self.raw(bytes([unit, 22, addr >> 8, addr & 0xFF,
                               and_m >> 8, and_m & 0xFF, or_m >> 8, or_m & 0xFF]), 10)

    def read_write(self, unit, raddr, rcount, waddr, wvals):
        n = len(wvals)
        pdu = bytes([unit, 23, raddr >> 8, raddr & 0xFF, rcount >> 8, rcount & 0xFF,
                     waddr >> 8, waddr & 0xFF, n >> 8, n & 0xFF, n * 2])
        for v in wvals:
            pdu += struct.pack(">H", v)
        return self.raw(pdu, 3 + 2 * rcount + 2)

    def exception_code(self, data):
        if len(data) >= 5 and data[1] & 0x80:
            return data[2]
        return None

    def close(self):
        self.ser.close()
