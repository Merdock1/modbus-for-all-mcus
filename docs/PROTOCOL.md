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
| 0x14 | Read File Record | `DeviceHooks::readFile()`, file 1..0xFFFF / record 0..0x270F; a reference type other than 6 is exception 02 (APP figure 24) |
| 0x15 | Write File Record | all sub-requests validated before `writeFile()`; a reference type other than 6 is exception 02 (APP figure 25); backend failure mid-request is not transactional |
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
- 02 IllegalAddress: missing register, file, object or FIFO, or a write to a
  read-only/locked block.
- 03 IllegalValue: bad quantity, byte count, PDU length or record structure.
- 04 ServerFailure: allocation/internal callback failure.
- PDU <= 253 bytes; RTU ADU <= 256; TCP ADU <= 260; MBAP length 2..254.
- FC01/02 <= 2000 bits; FC03/04 <= 125 words; FC0F <= 1968 bits;
  FC10 <= 123 words; FC17 read <= 125 / write <= 121; FC14 read <= 124
  words; FC15 write <= 122 words and data length <= 251; FIFO <= 31;
  device ID response <= 253.  File records are compiled out on ATmega328P.
- FC2B/0E reports the same conformity byte for every read code (APP §6.21);
  an object longer than 244 characters is skipped and, if no object fits,
  the response is exception 04.  In stream access (read codes 01-03) an Object
  Id that matches no known object restarts at object 0, and a read code above
  the conformity level is answered at the actual level; in individual access
  (04) an unknown object is exception 02.  The default `deviceIdConformity()`
  follows the objects `deviceId()` returns (0x83 if any 0x80-0xFF, else 0x82
  if any 0x03-0x06, else 0x81).  Objects 0x00-0x02 are mandatory: the
  application must return them.

## Transport notes

- RTU and ASCII are serial-line only; 0x0B/0x0C are meaningful there.
- ASCII starts with `:` and ends with CR + an end delimiter (LF by default);
  max 513 characters, no transaction ids. FC08/03 changes the **end**
  delimiter (`CHAR 00`) and is rejected with exception 01 on non-ASCII.
- ASCII requires CR before the end delimiter; a frame terminated only by LF is
  rejected.  Bytes after a completed frame are kept for the next `task()`, so a
  second complete frame is not lost.
- The ASCII inter-character limit (1 s, Serial Line V1.02, 2.5.2.1) is measured
  between `task()` calls that see new characters: a generic `Stream` gives no
  arrival time, so a pause that happened while the sketch was busy, with the next
  characters already buffered, cannot be seen.  Call `task()` often.
- The response time-out (Serial Line V1.02, 2.4.1) starts when `send()` returns.
  With `MODBUS_RTU_BACKGROUND_TX=1` that is before the frame has left, so the
  time-out also covers the transmission (about 290 ms for 253 bytes at 9600).
- TCP uses MBAP; unit id is preserved for gateways.
- TLS is the same PDU layer over a TLS `Port`; experimental, not certified as
  MODBUS/TCP Security.
- On serial lines a broadcast write (unit 0) is sent once, never answered, and
  blocks new requests for 100 ms; broadcast reads are rejected.  The server
  executes a broadcast only if it is a write (FC05/06/0F/10/15/16, Serial Line
  V1.02, 2.1: broadcast requests "are necessarily writing commands"); any other
  broadcast, FC17 and FC08 included, is ignored.  The 100 ms are counted from
  the end of the transmission (`send()` flushes the UART; with
  `MODBUS_RTU_BACKGROUND_TX=1` a broadcast still takes the blocking path).
- A complete RTU frame already buffered while another frame is pending is
  retained for the next `task()`; two complete frames read without a t3.5 gap
  cannot be separated by a polled UART and are dropped by CRC.
- FC07, FC08, FC0B, FC0C and FC11 (decimal 7, 8, 11, 12 and 17) are marked
  "Serial Line only" in the MODBUS Application Protocol V1.1b3 (6.7-6.10,
  6.13).  A server reached over TCP answers FC07, FC0B, FC0C and FC11 with
  exception 01; FC08 is answered, since the TCP conformance test specification
  V3.0 (section 9) exercises it over TCP.  On a serial line all five are
  answered.  A TCP to RTU gateway forwards them to its serial slaves, and the
  client can send them, for that case.
- RTU timing with a `Stream&` (SoftwareSerial, or a port the sketch opened): the
  library only knows the speed given to the constructor or `begin()`.  It times
  t1.5/t3.5 from 11 bits per character (8E1 or 8N2, Serial Line V1.02, 2.5.1.1);
  on an 8N1 Stream the real character is 10 bits, so the silence it waits for
  is about 10 % longer than needed, which is safe.  It sees a byte when it reads
  it from the Stream's buffer, so the gap is measured with the resolution of the
  `task()` calls (see "How slow may the loop be" below).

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

### Background transmission (optional, off by default)

Build option `MODBUS_RTU_BACKGROUND_TX=1` (in `build_flags`, like the other
`MODBUS_*` switches; a `#define` in the sketch is refused at link time).  Then
`RtuPort::send()` hands the frame to the UART buffer and returns, and `task()`
releases the driver-enable pin when the frame is out; `loop()` keeps running
meanwhile (at 9600, a 125-register answer is about 270 ms on the wire).

- The driver stays on until the last stop bit has left (MODBUS over Serial
  Line V1.02, 2.5.1.1).  It is released when **both** hold: the time of the
  frame has passed (11 bits per character: 8E1, 8O1 or 8N2, plus one character),
  and the UART buffer has been seen empty for two characters.  The first covers
  a buffer that hides the hardware FIFO, the second a baud-rate error.
- The frame goes in the background only if the whole ADU fits in the free UART
  buffer at once, so it leaves as one continuous stream (no gap > t1.5).  A
  larger frame, or a port that reports no free space (`availableForWrite()`,
  SoftwareSerial for instance), is sent the blocking way, as with 0.  On an AVR
  `HardwareSerial` the buffer is 63 bytes; on an ESP32 without a transmit ring
  buffer, the 128-byte FIFO.
- One frame at a time: a `send()` while the previous frame is leaving waits for
  it and for t3.5.  Nothing is received while transmitting.
- The driver is released up to about two characters plus one `loop()` period
  after the last bit.  The other device waits at least t3.5 before answering,
  so keep `loop()` shorter than one character time (about 1 ms at 9600) when
  this is on, or leave it off.
- The client starts its response time-out when `send()` returns, so with this
  on the time-out also covers the transmission of the request.
- With an 8N1 port (outside 2.5.1) the 11-bit estimate holds the driver about
  10 % longer than needed: do not use this mode there.
- Cost: none with 0 (same code and RAM); with 1, 13 bytes of RAM per `RtuPort`
  on an Uno.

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
(`test_rtu_slow_loop_still_receives_*`).

A sketch that needs more headroom has three options: lower the baud rate, raise
`SERIAL_RX_BUFFER_SIZE` or `Serial.setRxBufferSize()` before `begin()`, or keep
the loop shorter than the buffer fill time above.


### Wired TTL: the library never touches the UART pins

`RtuPort` and `AsciiPort` configure **no pin on the serial line**.  That is
deliberate.  `pinMode()` on a pin a UART is using detaches the peripheral from it:
on ESP32 the pin leaves the GPIO matrix and the line goes silent, on STM32 it
leaves the alternate function and the receiver stops seeing anything.

Measured on an ESP32-S3 wired TTL to an STM32F411 at 9600 8E1:

| Configuration | Result |
|---|---|
| `pinMode(rx, INPUT_PULLUP)` inside `begin()` | **0 of 198** requests answered |
| no pin touched | **1000 of 1000** |

An RS-485 transceiver drives the controller's pins all the time, so there is
nothing to do either way; a wired TTL line needs the pins left exactly as the
UART set them.  If a board needs a pull-up on a line it does not share with a
peripheral, the sketch sets it, not the library.



## Clones and the small-RAM switch

`Config.h` decides whether the optional function groups (file records, device
identification, diagnostics) are compiled in.  It used to decide by **chip name**:

```c
#if defined(__AVR_ATmega328P__) || defined(__AVR_ATmega168__)
```

That is wrong for clones.  An **LGT8F328P** has the same 2 KB of RAM as an
ATmega328P, but its core does not define `__AVR_ATmega328P__`, so the small-RAM
protections never applied and `MODBUS_ENABLE_FILE_RECORDS` stayed on in a board
that cannot afford it.  Found on a WAVGAT/MiniEVB board on 2026-12-08.

The switch now asks the toolchain for the RAM it has:

```c
#if defined(__AVR__) && defined(RAMEND) && defined(RAMSTART)
  #define MODBUS_SMALL_RAM ((RAMEND - RAMSTART) <= 2048)
#elif defined(__AVR__)
  #define MODBUS_SMALL_RAM 1
#else
  #define MODBUS_SMALL_RAM 0   // not an AVR: full feature set
#endif
```

| Board | RAM | `MODBUS_SMALL_RAM` | File records |
|---|---|---|---|
| ATmega328P (Nano, Uno) | 2 KB | 1 | off |
| ATmega168 | 1 KB | 1 | off |
| **LGT8F328P** (clone) | 2 KB | **1** | **off** |
| ESP32, ESP8266, STM32 | >= 32 KB | 0 | on |

Both configurations were verified by compiling the same sketch for `atmelavr` and
for `lgt8fx`: `MODBUS_SMALL_RAM` is 1 and `MODBUS_ENABLE_FILE_RECORDS` is 0 in both.
Nothing changes on a genuine Nano: the AVR budget was the same in both builds (figures of that day; the current ones are in `docs/STATUS.md`).

A board that is not detected still gets a warning from `Config.h` if it turns the
groups on with a small RAM budget, so the next clone is a compile-time message
instead of a runtime crash.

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

### Speed against throughput, measured

Same firmware, one image per rate, a tight loop with no artificial window, four seconds
per rate.  The board under test is the only variable.

| Baud | STM32F411, 9600 8E1 | Arduino Nano, SoftwareSerial 8N1 |
|---|---|---|
| 9600 | 29.2 req/s, median 26.38 ms | 40.4 req/s, median 24.38 ms |
| 19200 | 67.5 req/s, median 14.55 ms | 73.1 req/s, median 13.50 ms |
| 38400 | 105.0 req/s, median 9.38 ms | 112.0 req/s, median 7.46 ms |
| 57600 | 111.5 req/s, median 7.71 ms | - |
| 115200 | **162.1 req/s, median 6.06 ms** | - |

Raising the rate is the largest optimisation available and it costs no code: **5.5x** from
9600 to 115200 on the F411, **2.8x** from 9600 to 38400 on the Nano.  Above 19200 the
t3.5 silence stops shrinking, which is why the gain flattens between 38400 and 57600.

The 1-3 errors per run are not the board: a gateway was polling the same pair of wires,
so those are collisions: the bench counted them on 2026-12-08 and every one of them
matched a frame sent by the gateway.

The F411 is slower than the Nano at the same rate, and the reason is in its sketch: it
samples four ADC channels on every pass, 222 us each, which is work the plain Nano server
does not do.  Modbus time is not the only cost on a real node.
