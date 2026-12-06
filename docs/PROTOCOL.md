# Modbus protocol coverage

Reference: MODBUS Application Protocol Specification V1.1b3 and MODBUS over
Serial Line V1.02.

## Server (slave) function codes

| FC | Name | Implementation |
|---|---|---|
| 0x01 | Read Coils | RegisterBank |
| 0x02 | Read Discrete Inputs | RegisterBank |
| 0x03 | Read Holding Registers | RegisterBank |
| 0x04 | Read Input Registers | RegisterBank |
| 0x05 | Write Single Coil | RegisterBank |
| 0x06 | Write Single Register | RegisterBank |
| 0x07 | Read Exception Status | `DeviceHooks::exceptionStatus()`; exception 01 without hooks |
| 0x08 | Diagnostics | 0x00 echo, 0x01 restart (00 00 preserves event log, FF00 clears; no response in listen-only), 0x02 register, 0x03 ASCII end delimiter (validated), 0x04 listen-only, 0x0A clear, 0x0B-0x12 counters, 0x14 clear overrun; non-echo subfunctions require exactly 5 bytes and data 0 (except 0x01) |
| 0x0B | Get Comm Event Counter | status word + event count from `ServerState` |
| 0x0C | Get Comm Event Log | status, event count, message count and up to 64 event bytes |
| 0x0F | Write Multiple Coils | RegisterBank, limit 1968 |
| 0x10 | Write Multiple Registers | RegisterBank, limit 123 |
| 0x11 | Report Server ID | `serverId()` (capacity-aware), `runIndicator()` and `additionalData()` in APP field order |
| 0x14 | Read File Record | `DeviceHooks::readFile()`, file 1..0xFFFF / record 0..0x270F |
| 0x15 | Write File Record | all sub-requests validated before `writeFile()`; backend failure mid-request is not transactional |
| 0x16 | Mask Write Register | RegisterBank |
| 0x17 | Read/Write Multiple Registers | RegisterBank, read <=125 / write <=121 |
| 0x18 | Read FIFO Queue | `DeviceHooks::readFifo()`, max 31 values; two-byte byte count (APP §6.18) |
| 0x2B/0x0E | Read Device Identification | `deviceId()`, stable `deviceIdConformity()`, skip objects that cannot fit a PDU |

A `Server` without `DeviceHooks` returns IllegalFunction for the hook-based
codes. 0x0B/0x0C return the `ServerState` event and message counters; their
full event-log byte arrays are still pending.

## Client (master) high-level API

| FC | Client method |
|---|---|
| 0x01 | `readCoils` |
| 0x02 | `readDiscreteInputs` |
| 0x03 | `readHolding` |
| 0x04 | `readInputRegisters` |
| 0x05 | `writeCoil` |
| 0x06 | `writeSingle` |
| 0x0F | `writeCoils` |
| 0x10 | `writeHolding` |
| 0x14 | `readFileRecord`, `readFileRecords` |
| 0x15 | `writeFileRecord`, `writeFileRecords` |
| 0x16 | `maskWrite` |
| 0x17 | `readWriteHolding` |
| 0x07 | `readExceptionStatus` |
| 0x08 | `diagnostics` |
| 0x0B | `readCommEventCounter` |
| 0x0C | `readCommEventLog` |
| 0x11 | `reportServerId` |
| 0x18 | `readFifo` |
| 0x2B/0x0E | `readDeviceId`, `readDeviceIdAll` (automatic page accumulation) |

The client now has helpers for 0x07/0x08/0x0B/0x0C/0x11/0x18/0x2B as well as
`requestRaw()` for any custom or future function.  `readDeviceIdAll` follows
the more-follows/next-object fields and accumulates all pages into the caller
buffer; `readDeviceId` returns a single page.

## Exceptions and limits

- 01 IllegalFunction: unknown function code or unsupported optional code.
- 02 IllegalAddress: missing register, file, object or FIFO.
- 03 IllegalValue: bad quantity, byte count, PDU length, record structure, or
  a write to a read-only/locked block.
- 04 ServerFailure: allocation/internal callback failure.
- PDU <= 253 bytes; RTU ADU <= 256; TCP ADU <= 260; MBAP length 2..254.
- FC01/02 <= 2000 bits; FC03/04 <= 125 words; FC0F <= 1968 bits;
  FC10 <= 123 words; FC17 read <= 125 / write <= 121; FC14 read <= 124
  words; FC15 write <= 122 words and data length <= 251; FIFO <= 31;
  device ID response <= 253.  File records are compiled out on ATmega328P.
- FC2B/0E reports the same conformity byte for every read code (APP §6.21);
  an object longer than 244 characters is skipped and, if no object fits,
  the response is exception 04.

## Transport notes

- RTU and ASCII are serial-line only; 0x0B/0x0C are meaningful there.
- ASCII starts with `:` and ends with CR + an end delimiter (LF by default);
  max 513 characters, no transaction ids. FC08/03 changes the **end**
  delimiter (`CHAR 00`) and is rejected with exception 01 on non-ASCII.
- ASCII requires CR before the end delimiter; a frame terminated only by LF is
  rejected.  Bytes after a completed frame are kept for the next `task()`, so a
  second complete frame is not lost.
- TCP uses MBAP; unit id is preserved for gateways.
- TLS is the same PDU layer over a TLS `Port`; experimental, not certified as
  MODBUS/TCP Security.
- On serial lines a broadcast write (unit 0) is sent once, never answered, and
  blocks new requests for 100 ms; broadcast reads are rejected.
- A complete RTU frame already buffered while another frame is pending is
  retained for the next `task()`; two complete frames read without a t3.5 gap
  cannot be separated by a polled UART and are dropped by CRC.

### Transmission waits

`task()` can take as long as the response needs to leave the UART.  These waits
are deliberate and happen inside `send()`:

| Wait | Where | Duration |
|---|---|---|
| t3.5 silence before TX | `RtuPort::send` | up to ≈4 ms at 9600; 1.75 ms above 19200 |
| DE/RE margin | `RtuPort::send`, `AsciiPort::send` | 50 µs before and 50 µs after, only with a DE pin |
| `flush()` | both serial ports | proportional: 8 bytes ≈9 ms at 9600; 256 bytes ≈293 ms at 9600 and ≈24 ms at 115200 |

Consequence: do not put `delay()` in the sketch's `loop()` and keep the loop
fast; a blocking user task delays the response and can make the master time out.

### How slow may the loop be

Since 2026-12-05 the receiver measures silence only when `task()` finds the
receive buffer **empty**, so the loop period is never mistaken for a gap on the
wire.  Before that fix a loop longer than 1.5 characters dropped the frame: at
9600 bps, 1.7 ms of loop was enough to stop answering.

The limit now is the **UART receive buffer**: the loop may not take longer than
the buffer takes to fill, because bytes that arrive once it is full are lost and
the CRC fails.

| Board | RX buffer | Source | At 9600 | At 115200 |
|---|---|---|---|---|
| AVR (hardware UART and SoftwareSerial) | 64 B | `SERIAL_RX_BUFFER_SIZE` | 73 ms | 6 ms |
| ESP32 | 256 B | `_rxBufferSize(256)` in `HardwareSerial.cpp` | 293 ms | 24 ms |

A loop of 100 ms with 209-byte frames answers 20 of 20 on the auditor's probe, so
the practical limit is generous as long as the frame fits the buffer.  Two
regression tests cover the short-frame case at 9600 and 115200
(`test_rtu_slow_loop_still_receives_*`); the probe is
`audits/auditoria8-probes.cpp`.

A sketch that needs more headroom has three options: lower the baud rate, raise
`SERIAL_RX_BUFFER_SIZE` or `Serial.setRxBufferSize()` before `begin()`, or keep
the loop shorter than the buffer fill time above.


### Wired TTL: hold RX and TX at their idle levels

An RS-485 transceiver drives the controller's RX pin all the time and holds the
line in a defined state, so nothing floats.  **Wired TTL board to board has no
such part**: the receiving pin is only driven while the other board transmits,
and in between it is open.  A UART line rests HIGH, so an open pin means noise,
and noise means a stray start bit that eats the frame header.

Measured on an ESP32-S3 (master) wired TTL to an STM32F411 (slave), 9600 8E1,
one request every 50 ms:

| Configuration | Requests answered |
|---|---|
| neither pin defined | **81 %** |
| RX pull-up on the master | 97 % |

The slave was never at fault: it answered 1458 of 1458 requests while the master
reported 19 % of the frames corrupt, and the bytes that went missing were always
the first ones (`01 03 04`).

This is a **configuration option, on by default**:

```cpp
// Config.h.  Set to 0 to compile the handling out.
#define MODBUS_HOLD_SERIAL_PINS_IDLE 1
```

The option needs to know the two pins, so `RtuPort` and `AsciiPort` take them:

```cpp
modbus::RtuPort port(Serial1, -1, modbus::DePolarity::ActiveHigh, 9600);
// ... in setup(), before or after Serial1.begin(): begin() applies them
port.setRxPin(16);   // INPUT_PULLUP: the line rests HIGH
port.setTxPin(17);   // OUTPUT, idle HIGH: never floating
port.begin();
```

| Setting | Effect |
|---|---|
| option `1`, pins given | RX pulled up, TX driven idle HIGH (default) |
| option `1`, pins `-1` | nothing happens: the UART driver owns them, right for a transceiver |
| option `0` | the code is compiled out, whatever the pins say |

Both pins default to `-1`, so a sketch that never calls them behaves exactly as
before."

## Hooks

```cpp
class DeviceHooks {
  virtual Result readFile(uint16_t file, uint16_t record, uint16_t words, uint16_t* out);
  virtual Result writeFile(uint16_t file, uint16_t record, uint16_t words, const uint16_t* in);
  virtual Result readFifo(uint16_t address, uint16_t* out, uint16_t& count);
  virtual uint8_t exceptionStatus();
  virtual Result diagnostics(uint16_t subfunction, uint16_t data, uint16_t& out);
  virtual Result serverId(uint8_t* out, uint16_t capacity, uint16_t& length);
  virtual uint8_t runIndicator();
  virtual Result additionalData(uint8_t* out, uint16_t capacity, uint16_t& length);
  virtual const char* deviceId(uint8_t objectId);
  virtual uint8_t deviceIdConformity();
};
```

The hooks keep files, FIFOs, counters and identity out of the core while the
function-code parser remains complete and auditable in one file
(`src/modbus/core/Pdu.cpp`).
