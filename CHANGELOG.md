# Changelog

All notable changes to this project are documented here.  The format follows
Keep a Changelog and Semantic Versioning.  Audit IDs refer to
the audit of 2026-11-30, which is not published.

## [Unreleased]

- **Fixed (fifth external review):**
  - FC08/0A (Clear Counters and Diagnostic Register) now also resets the event counter that
    FC11 reads, and the clear itself is not counted (APP 6.9).  FC12 reports the FC08/0B bus
    message count as its message count (APP 6.10); the separate counter is gone (−2 B of RAM
    on AVR).
  - The client checks that an FC08 answer echoes the sub-function, and the data for the
    sub-functions that echo it (00, 01, 03, 0A, 14) (APP 6.8.1).
  - The client checks the FC24 byte count (2 + 2 × count) and that nothing follows the values
    (APP 6.18), and the same for FC12 (byte count of at least 6, APP 6.10) and FC17 (APP 6.13).
- **Fixed (sixth external review):** `AsciiPort` counts the characters it really sends
  (2 × size + 7: colon, unit, PDU, LRC, CR, LF; it said + 5), and a `:` in the middle of a frame
  counts the abandoned frame as a framing error (Serial Line 2.5.2.1).  The guide sketches stop
  with a clear `#error` on an RP2040 with the Mbed core, and the guide says the RP2040 Zero's
  own LED is a NeoPixel on GP16 (the sketches use GP2).  `docs/es/TEST_MATRIX.md` row 1 matches
  the English page.
- **Docs (fifth external review):** the RP2040 section and this changelog keep the Mbed result
  to the combination measured; the guide links the Earle Philhower installation guide and
  extends the console row of A5 to the Mega and the RP2040; build switches are changed as a
  build option, not with a `#define` in the sketch; the AVR figures name the program that
  measures them; the Nano ASCII run is marked as a compatibility test outside Serial Line 2.5.2.

- **Docs (fourth external review):** `docs/PLATFORMS.md` says what the RP2040 Mbed measurement
  shows (the pause seen by `Stream::available()`, not the line silence of Serial Line 2.5.1.1)
  and has the current AVR figures; the guide names the RP2040 Zero and its package, adds the
  Mega and the RP2040 to the board list and to the console check; README and the examples
  README no longer offer wired Ethernet in this release (planned for 5.1); `docs/TEST_MATRIX.md`
  says the Nano ran ASCII at 8N1, not 7E1, and marks the old LGT8F328P label; `docs/BENCH.md`
  says the 8N1 Nano on the 8E1 pair is outside Serial Line 2.5.

- **Added: RP2040 in the getting-started guide** (Earle Philhower core): the bus on `Serial1`
  (GP1 RX, GP0 TX), the USB free for the monitor.  `docs/PLATFORMS.md` explains why RTU did not work
  with the Mbed core and this library's `RtuPort` (the sketch sees the bytes four at a time,
  4.4 ms apart, longer than t3.5 at 9600).  `MODBUS_MATRIX_RP2040=1 scripts/build_examples.sh` builds the four guide sketches
  for an RP2040 Zero; CI does not.  `docs/PLATFORMS.md` no longer claims Modbus TCP over an
  Ethernet shield: TCP is WiFi only for now.
- **Added: Arduino Mega 2560 in the getting-started guide and the build matrix.**  The guide's
  RTU sketches put the bus on `Serial1` (pin 19 RX, pin 18 TX) on a Mega, so the USB stays free
  for the serial monitor; 4 more builds (175).
- **Docs: `docs/BENCH.md` lists the nine bench devices as they are** (both Nanos are
  ATmega328P, not LGT8F328P clones; MAX485 with DE, ESP8266, the Mega and the RP2040 are on the
  bench), its wiring section describes the bus as it is today, and the Spanish version has the
  sections it was missing.  `docs/TEST_MATRIX.md` moves what has since been measured out of
  "not measured" and says which boards ran each guide sketch.
- **Fixed (third external review): client timing and checks.**
  - A broadcast that ends with the clock exactly at 0 keeps its full turnaround (explicit
    flag; RTU/ASCII client +1 B of RAM on AVR).
  - The response time-out starts when the request has been sent, not before (Serial Line
    V1.02, 2.4.1).  With `MODBUS_RTU_BACKGROUND_TX=1` it also covers the transmission.
  - TCP transaction ids skip an id still waiting for its answer after the counter wraps
    (TCP Implementation Guide V1.0b, 4.4.1.2), also for device-identification pages.
  - FC21: the response must be the echo of the whole request; FC20: the global byte count
    is checked (APP 6.14, 6.15).
  - FC43/14 `readDeviceIdAll()` starts at object 0 and follows Next Object Id, 0xFF
    included (APP 6.21).
  - ASCII `send()` fails if any character of the frame could not be written (Serial Line
    V1.02, 2.5.2.1).
- **Fixed: serial clients stopped sending for 24.8 days after 24.8 days of uptime.**  The
  broadcast turnaround was kept as a deadline compared with a signed difference; once the
  clock was more than 2^31 ms past it (also from boot, with no broadcast at all) every
  serial request answered `Busy`.  It is now an elapsed time from a start, which keeps its
  length across the millis() wrap.
- **Fixed: the broadcast turnaround starts when the frame has been sent** (Serial Line
  V1.02, 2.4.1), not before `send()`.  With `MODBUS_RTU_BACKGROUND_TX=1` a broadcast takes
  the blocking path so that moment is the real end of the frame.
- **Fixed: a broadcast line of the poll table that fails for good (link lost) ends that
  request** instead of being queued again on every pass: `pending()` turns false and the
  failure counts once.  `Busy` (turnaround) still keeps it queued without a failure.
- **Docs: CONFORMANCE.md TCP column re-run on 2026-12-13.**  68 of 72 pass; the other four
  (07, 11, 12, 17) get exception 01 by design (serial line only).  RTU column unchanged.
- **Docs: getting-started guide and README reviewed for beginners.**  Shorter steps; how to
  upload, open the serial monitor and open an example; how to power the RS-485 module (5 V or
  3.3 V, with MAX3485/SP3485 for 3.3 V boards); the built-in 120 ohm resistor marked 121; the
  COM port on Windows; the README points to the guide first and lists functions 07, 0B, 0C
  and 11 as serial line only.
- **Changed: over TCP the server answers functions 07, 11 (0x0B), 12 (0x0C) and 17 (0x11)
  with exception 01.**  MODBUS Application Protocol V1.1b3, 6.7, 6.9, 6.10 and 6.13, marks
  them "Serial Line only"; a device that follows the standard will not send them over TCP.
  Function 08 is still answered over TCP (the TCP conformance test, V3.0 section 9, exercises
  it).  On a serial line nothing changes, a TCP to RTU gateway still forwards them to its
  serial slaves, and the client can still send them for that case.
- **Added: `Aggregator::addInput()`.**  Reads input registers of a slave (FC04) into input
  registers of the local map, the same table they have on the slave (APP V1.1b3, 4.3); a
  SCADA reads them with FC04.  Until now the aggregator could only read holding registers.
  The documentation also says that the aggregator is an application of `Server` and `Client`,
  not something the MODBUS documents define, and points to `Gateway` for reading and writing
  the slaves themselves.

- **Fixed: a sketch-level `#define` of a size macro built silently with the wrong layout.**
  `MODBUS_MAX_PENDING`, `MODBUS_EASY_POLLS`, `MODBUS_MAX_ROUTES`, `MODBUS_MAX_SLAVES` and
  `MODBUS_GATEWAY_PENDING` size arrays declared in the headers and walked by the library's
  own code; a different value in the sketch made the two disagree (a smaller value meant the
  library wrote past the sketch's array).  They are now part of `MODBUS_ABI`, and `Client`,
  `PollTable`, `Gateway` and `Aggregator` live in that namespace, so the mistake is a link
  error, like the `MODBUS_ENABLE_*` switches.  Names now read
  `cfg_fr…_id…_dg…_ow…_bt…_mp…_ep…_mr…_ms…_gp…`.  No RAM or flash change.

- **Getting-started guide: array index against Modbus address.**  A3 explains that
  `aEscribir[0]` goes to holding register 2 because `writeHolding()` ties the array to address 2
  (a reader expected `aEscribir[2]`), and A7 shows how to read and write registers that are not
  next to each other (one line per register or per group in a row, on-demand writes with
  `request()`, or `client().writeSingle()`), since a Modbus range must be continuous and a gap
  in it answers exception 02 (APP V1.1b3, 6.3, 6.12, 7).

- **Getting-started guide, A5 and A6, from the bench test of A6.**  A5's "still no answer" asked
  for `SERIAL_8E1` on both boards, while A6 runs every device at 8N1; it now names the format of
  each part.  A6 says what happens when a MAX485 has DE and RE on separate pins and they are not
  joined (the receiver stays off and the slave never answers, measured).

- **Getting-started guide: names for the map and checked returns.**  The twelve sketches of
  the guide (`First*` and `es/Primer*`) name the map with an `enum` (`REG_SEGUNDOS`,
  `REG_VALOR`, …), use references (`segundos`, `valor`) and `modbus::Coil` for coil 0, and
  check what `holding()`, `coils()`, `begin()` and the table lines return: if something fails,
  the LED blinks fast (timed with `millis()`) and the guide's A5/B5 say what it means.  The guide
  also warns that the first lines of the TCP master may say `the slave does not answer` or
  `writes accepted: no` while it starts, as seen on the bench.  RAM on an Uno: +1 to +3 B.

- **Added: background RTU transmission, optional and off by default.**  Build option
  `MODBUS_RTU_BACKGROUND_TX=1`: `RtuPort::send()` hands the frame to the UART buffer and
  returns, and `task()` releases the driver-enable pin once the last stop bit is out (MODBUS
  over Serial Line V1.02, 2.5.1.1), so `loop()` is not held for the length of the frame.  Only
  when the whole frame fits in the UART buffer; otherwise, and with 0, `send()` blocks as
  before.  With 0 the code and RAM are unchanged; the switch is part of `MODBUS_ABI`, so
  namespace names now end in `_bt0`/`_bt1`.  See `docs/PROTOCOL.md`.

- **Docs: citations checked against the official documents.**  `docs/TLS.md`: the rule for
  exception 01 on an authorization rejection is R-31 (it said R-65, which is "one role per
  certificate"); R-48/49 and R-53 added.  SoftwareSerial's 8N1 is labelled in the same way
  everywhere as outside MODBUS over Serial Line V1.02, 2.5.1.  `docs/PROTOCOL.md`: FC07, 08,
  0B, 0C and 11 over TCP are a compatibility extension (APP marks them "Serial Line only"), and
  how RTU timing works on a `Stream&`.
- **ESP8266: no deprecation warning with core 3.x.**  `TcpServer` uses `WiFiServer::accept()`
  where the core has it; the wrapper over `available()` stays for core 2.x.

- **Docs: figures brought up to date and checked.**  AVR RTU client 983 B (`docs/AVR.md` said
  980, the Spanish page 979), Spanish STATUS 668/983/679/994 B (said 665/980/676/991), example
  builds 171 (said 26/26), hardware row with the 2026-12-12 conformance run.
  `scripts/check_figures.sh` now also checks the Spanish STATUS and README, the client line of
  `docs/AVR.md` in both languages and the count of distinct tests.

- **Tests: UBSan diagnostics now fail the test.**  The host environments build with
  `-fno-sanitize-recover=undefined`; before, UBSan printed a `runtime error` only in verbose
  output and the job stayed green.  The first one it caught was in the test helpers
  (`memcpy` from a null pointer with size 0), now guarded.

- **Fixed: the `Aggregator` example.**  Its mirror was a read/write holding block, so a value
  a SCADA wrote was overwritten by the next poll without notice; it is now
  `BlockAccess::ReadOnly` and a write answers exception 02 (APP V1.1b3, 4.3 and 7; the library
  refreshes it with `update()`).  On ESP32 it opened `Serial1` without pins (on a classic ESP32
  they fall on the flash pins): now GPIO18/17 with `#ifndef MB_RX/MB_TX`, like the other
  examples; on ESP8266 it used `Serial1`, which can only transmit: now `Serial`.  WiFi
  credentials use `#ifndef WIFI_SSID/WIFI_PASSWORD`.  The examples that passed `true` as the DE
  polarity now say `modbus::DePolarity::ActiveHigh` (same value).

- **Fixed: a queued gateway request could block the queue.**  If the upstream client refused
  it for a reason other than `Busy` (for example the upstream link was lost), it stayed at
  the head of the queue and was never answered.  Now it is answered with exception 04, as
  the direct path already did, and dropped.

- **Fixed: the server executed broadcasts that are not writes.**  MODBUS over Serial Line
  V1.02, 2.1: "The broadcast requests are necessarily writing commands."  A broadcast FC08/04
  put every server in listen-only mode and a broadcast FC17 wrote.  Now the server executes
  only FC05/06/0F/10/15/16 as broadcast and ignores the rest.  The client also allows FC15
  (write file record) as broadcast, since it is a write.  Found by an external review of
  `ab6c8d0`.

- **Fixed: ASCII accepted a frame with a half byte before CR LF.**  MODBUS over Serial Line
  V1.02, 2.5.2: each byte is sent as two hexadecimal characters.  An odd character count is
  now a framing error, even when the LRC of the whole bytes is right.  Found by an external
  review of `ab6c8d0`.

- **Fixed: the TCP client required the response unit to match even for unit 0xFF.**  MODBUS
  Messaging on TCP/IP Implementation Guide V1.0b, 4.4.1.3: for a server directly on TCP/IP the
  Unit Identifier "is not significant (value 0xFF) and must be discarded".  A server that
  answers 0xFF with another unit is now accepted; through a gateway the unit must still match.
- **Fixed: an exception response longer than two bytes was accepted.**  APP V1.1b3, 7: the
  exception response is the function code and the exception code.  Now it is `BadFrame`.
  Both found by an external review of `ab6c8d0`.

- **Fixed: unused-parameter warning in `Pdu::process()` on ATmega328P** (diagnostics
  compiled out) when a sketch builds with `-Wextra`.

- **Documented: `request()` does not count.**  Calls made before the line goes out merge
  into one turn; a call made while the line is on the bus adds one more turn.  `docs/API.md`
  says how to send each order once (wait for `pending()` to be `false`, check `ok()`), and
  a host test pins the behavior.  Found by an external review of `ab6c8d0`.

- **Fixed: a serial master sent requests to units 248-255.**  MODBUS over Serial Line V1.02,
  2.2, reserves those addresses.  `Client` now refuses them on a serial line with
  `InvalidArgument` and sends nothing; over TCP unit 255 is still allowed.  Found by an
  external review of `ab6c8d0`.

- **Fixed: FC43/14 stream access did not restart at object 0 for an unknown Object Id.**
  MODBUS Application Protocol V1.1b3, 6.21: "If the Object Id does not match any known
  object, the server responds as if object 0 were pointed out".  The server started at the
  requested id and returned the next objects, or exception 02.  A read code above the
  conformity level is now answered at the actual level, as 6.21 asks.  The default
  `deviceIdConformity()` no longer claims 0x83 for every device: it follows the objects
  `deviceId()` returns (0x81, 0x82 or 0x83).  A device that overrides it keeps its value.
  Found by an external review of `ab6c8d0`.

- **Changed: a write to a read-only block or to a locked bank answers exception 02, not 03.**
  MODBUS Application Protocol V1.1b3, section 7: 02 means the address is not an allowable
  address for that request, and 03 means a malformed request; the same section says 03
  does not mean that a value submitted for storage is outside what the application
  expects.  A master that tested for 03 on a read-only register must test for 02.  The
  documentation of `WriteValidator` now says that the protocol has no exception for a
  value refused by an application rule, that 06 means busy (retry later) and 04 a real
  failure, and suggests reporting the refusal in a status register.  Found by an external
  review of `ab6c8d0`.

- **Fixed: `EasyRtuMaster` and `EasyRtuSlave` did not work together as they came.**  The
  master asked unit 2 for HR0–HR8 and wrote HR6; the slave is unit 1 with HR0–HR2 and COIL0,
  and `examples/README.md` said they ran against each other.  Now both are unit 1, the master
  reads HR0–HR2 and orders COIL0, and on ESP32 both use `Serial1` on GPIO18/17 like the other
  examples.  The master's order counts as delivered only when the slave confirms it, with up
  to `MAX_TRIES` attempts spaced by `RETRY_MS` (MODBUS over Serial Line V1.02, 2.4.1; TCP
  Implementation Guide V1.0b, 4.4.1.4); before, a failed write was never sent again.  Found
  by an external review of `ab6c8d0`.

- **Fixed: `request()` on a periodic line did nothing.**  It returned `true`, but the table
  only looked at the request on on-demand lines, so the demand of the sketch got neither a
  request nor an answer until the period ran out.  The client model of the MODBUS Messaging
  on TCP/IP Implementation Guide (V1.0b, 4.4.1, figure 11) turns every demand of the
  application into a request and a confirmation; the serial line guide (V1.02, 2.4.1)
  sends one request at a time.  Now `request()` gives a periodic line one extra turn as soon
  as the bus is free, also when the line is slowed down after failures, and the period goes
  on from there.  Found by an external review of `ab6c8d0`.
- **New: `pending(line)`** on `PollTable` and `ModbusRtuMaster`: `true` from `request()`
  until the answer or the time-out arrives, so a sketch knows when `ok()` and `lastResult()`
  describe the request it made.  No RAM on AVR: it reads the flags the line already has.

- **Getting-started guide, section A6: keep the USB free on a Uno or a Nano.**  A student
  wants the serial monitor while learning, and a Uno or a Nano has only the serial port of
  the USB.  New pair `FirstRtuSlaveSoftSerial` / `FirstRtuMasterSoftSerial` (Spanish:
  `es/PrimerEsclavoRtuSoftSerial` / `es/PrimerMaestroRtuSoftSerial`) puts the bus on
  SoftwareSerial and prints to the monitor.  The guide says the price plainly: SoftwareSerial
  only sends 8N1, the standard asks for 8E1 or 8N2, so every device of that bus must be at
  8N1, and it is for learning, not for a real bus.  `docs/PINS.md` and `docs/API.md` now
  quote the latest SoftwareSerial measurement instead of the older one (57600 worked).
  Matrix: 8 more (171).

- **New guide `docs/GETTING_STARTED.md`** (Spanish: `docs/es/GETTING_STARTED.md`): a slave
  with four registers and four coils and a master that reads and writes them, step by step,
  over RS-485 (part A) and over WiFi (part B), with what to expect and what to check when it
  does not work.  Four new example pairs are the finished sketches: `FirstRtuSlave`,
  `FirstRtuMaster`, `FirstTcpSlave`, `FirstTcpMaster` (Spanish: `es/PrimerEsclavoRtu`,
  `es/PrimerMaestroRtu`, `es/PrimerEsclavoTcp`, `es/PrimerMaestroTcp`).  There was no TCP
  master in the read/write family before.  The RTU sketches have `MB_DE_PIN` for a MAX485
  module, and all four `MB_LED` for boards whose own LED is not a plain LED.  `scripts/check_guide.sh`, run by
  `check_examples.sh`, fails when the code in the guide stops being the code of the examples.
  The matrix builds 36 more (163).
- **Fixed: `SlaveReadWrite` and `SlaveReadWriteCore` did not give the ESP32 its pins.**  They
  opened `Serial1` without them, so on an ESP32 the bus was on the core's default pins, not
  on GPIO18/17 as the other examples.  Same fix in the Spanish pairs.

- **New page `docs/CONFORMANCE.md`** (Spanish: `docs/es/CONFORMANCE.md`): the checks of the
  MODBUS TCP Conformance Test Specification V3.0 run on an ESP32-S3 over TCP and, with the
  same criteria, on an STM32F411 over RTU.  72 of 72 cases on each.  It is a run by the
  project, not a certificate.

- **Fixed: one reset connection could silence a TCP server on ESP32.**  `connected()` on
  Arduino-ESP32 answers from `errno`, and a call that fails on one socket leaves its error there
  for the next question about any other.  After a client was reset, the server could take a
  connection it had just accepted for a closed one (the client received a reset), hand the slot
  of a live client to a new one, or read a request and not answer it.  The server now clears
  `errno` before it asks, and a slot is free only when the library freed it.  When the pool is
  full, a client that already left gives its slot first, counted in `disconnects()`, before any
  eviction.  Three host tests reproduce it; they fail on the previous code.
- **New example `ClientAllFunctions`** (Spanish: `es/ClienteTodasLasFunciones`): one RTU master
  that sends every public function code once, against `ServerAllFunctions`, and reports each
  answer on the console or, on boards without one, on the LED.  No `delay()`; 1143 B of RAM on
  an Uno.  Twelve more builds in the matrix.

- **New page `docs/FUNCTION_CODES.md`** (Spanish: `docs/es/FUNCTION_CODES.md`), for whoever is
  meeting Modbus for the first time: the four tables, the shape of a message, the exceptions,
  and every function with the bytes of the example printed in the specification and its
  section number.  Linked from the README next to the table of supported functions.

- **RTU inter-character time-out above 19200 Bps is the 750 us of the specification.**
  *MODBUS over Serial Line* V1.02, 2.5.1.1: above 19200 Bps "it is recommended to use a value
  of 750 us for the inter-character time-out (t1.5) and a value of 1.750 ms for inter-frame
  delay (t3.5)".  The inter-frame delay already followed it; t1.5 was still 1.5 character
  times, 143 us at 115200, so a 400 us pause inside a frame discarded it.  No RAM cost.
- `docs/API.md`: the serial format as the same document states it (even parity by default, two
  stop bits without parity) and what that means for SoftwareSerial.

- **TCP server brought in line with the Messaging on TCP/IP Implementation Guide (V1.0b)**,
  read section by section against the code:
  - *Unit Identifier* (4.4.1.2): a server reached directly over TCP now answers unit 0 as well
    as 0xFF and its own unit.  The guide: "the value 0 is also accepted to communicate directly
    to a MODBUS/TCP device".  It used to stay silent, and on TCP silence is a client timeout.
  - *Protocol Identifier* (4.4.2.2): a message with a protocol id other than 0 is "simply
    discarded" — read to its end and dropped — and the connection stays up.  It used to close
    the connection.  A length outside 2..254 still closes it.
  - *Keep-alive* (4.3.2): "It is recommended to enable the KEEPALIVE option on both client and
    server connection".  Accepted and outgoing connections get it on ESP8266 and ESP32, with
    the guide's figures (two hours idle, a probe every 75 s, eight probes).  New
    `setKeepAlive()` on the server and client ports; `setKeepAlive(0)` turns it off.
  - The section cited for "the oldest unused connection is closed" is 4.2.1, not 4.3.2.

- **Changed: a full TCP server closes the oldest unused connection**, as the MODBUS Messaging
  on TCP/IP Implementation Guide recommends (V1.0b, 4.2.1: "the oldest unused connection is
  closed").  Before, a fifth client was refused unless some connection had been idle for 30 s;
  on the bench, clients that connect, ask and leave in a burst were refused about one time in
  ten (32 of 300), because the server had not yet noticed the earlier ones were gone.  A
  connection in the middle of a request is never the one closed.  `evictIdleMs` keeps its place
  in the constructor but its default is now 0 (any connection not mid-request counts as
  unused) and **0 no longer means "never"**: use `setEvictIdleMs(kNeverEvict)` for that, or
  `setEvictIdleMs(30000)` for the old behaviour.  New counter `evictions()`.

- **A TCP answer leaves in one write.**  The MBAP header and the PDU were two `write()` calls;
  with Nagle off that is two segments, and a client that reads once saw 7 bytes and took the
  answer for incomplete (measured on an ESP32-S3).  Server and client now send the whole ADU in
  one call.  Boards with 2 KB of RAM keep the two writes, to save 260 bytes of stack.  A correct
  client still has to read until it has the length announced in the header.
- **`RegisterBank bank(blocks);`** — the capacity comes from the array.  Writing it twice let a
  sketch declare `blocks[4]` and `bank(blocks, 5)`; the bank wrote past the array and an
  ESP32-S3 crashed in `begin()`.  The examples and the documentation use the new form.  The
  two-argument constructor stays for storage that is not an array, without default arguments;
  `RegisterBank()` is the empty bank.  No change in RAM on AVR.
- **Examples: WiFi credentials and UART pins can be set from the build.**  `WIFI_SSID`,
  `WIFI_PASSWORD`, `MB_RX` and `MB_TX` are now `#ifndef`, in 23 examples
  (`-DMB_RX=4 -DMB_TX=5`).  The ESP32 default is GPIO18/17 everywhere; the gateway examples
  used GPIO16/17, which belong to the PSRAM on an ESP32-CAM or a WROVER, and the examples
  README says so.
- `docs/AVR.md`: SoftwareSerial measured on a Nano: no errors up to 57600 baud, 6 failures in
  200 requests at 115200.

- **Fixed: a client that sent part of the MBAP header and went away kept its TCP slot.**  The
  PDU already had a deadline (`frameTimeoutMs`, 1 s); the 7-byte header had none.  Four such
  clients filled the four slots and the server refused every new connection until the 30-second
  idle eviction freed one.  Measured on an ESP32-S3 with the `TcpServer` example as published:
  eight connections that send 4 bytes, then five normal requests, answered 0 of 5 and came back
  after 30 s.  On Arduino-ESP32 `connected()` does not report the close while unread bytes are
  pending, so only a clock can free the slot.  The header now has the same deadline as the PDU,
  counted from its first byte; a client that connects and stays quiet is not affected.  Three
  new host tests; the two that describe the fault fail on the old code.

- **No `delay()` left in the examples.**  Fifteen of the older examples used it in three places:
  waiting for WiFi in `setup()` (a sketch with no network hung there for ever), waiting for the
  clock in the two TLS examples, and blinking the LED after a failed `begin()`.  The network part
  now starts from `loop()`, once, when WiFi is up; the clock wait is a ten-second window checked
  on every pass; the error blink is computed from `millis()`.  The library never had a `delay()`.
- New check `scripts/check_no_delay.sh`, run by `check_examples.sh`: a `delay()` in an example or
  in `src/` fails the build.  `delayMicroseconds()` stays allowed in the serial transports only,
  for the bus timing described in `docs/PROTOCOL.md`.

## [5.0.0-beta.3] — 2026-12-11

Everything published between 2026-12-02 and 2026-12-11, closed as one version.  The blocks
below are in reverse order, newest first, each with the day it was done.

### 2026-12-11 — one slave that answers the whole function table

- **New example `ServerAllFunctions`** (Spanish: `es/ServidorTodasLasFunciones`).  One RTU slave
  with the table of section 5.1 at the top and, per row, what it needs: nothing, hooks, or a
  build option.  The hooks class has one comment per method saying which function code calls it.
  It builds on Uno, Nano, ESP8266, ESP32, ESP32-S3 and Black Pill F411; on an Uno it uses 838 B
  of RAM with the default options and 945 B with the three optional groups enabled.
- **F-20, fixed.**  Read File Record (FC 20) and Write File Record (FC 21) answered exception 03
  to a sub-request whose reference type is not 6.  The state diagrams of the specification
  (APP figures 24 and 25) put the reference type next to the file and record numbers: exception
  02.  The library now answers 02.  Found by the hand-built test battery on real boards, the only
  deviation it found in the whole table.  A master that sends a valid reference type sees no
  change.
- `README.md` and `README.es.md` now open with the table of supported function codes: the 19
  public codes, what the slave needs for each one (nothing, hooks or a build option) and the
  master call that sends it.
- `ACKNOWLEDGMENTS.md` and both READMEs name the whole chain the 4.x line comes from, with links:
  André Sarmento Barbosa's original, Alexander Emelianov's fork of it, and this author's fork of
  Emelianov's.  The text used to point only at the last one, as if it were the origin.
- `examples/README.md`: the four new RTU examples are marked as running on STM32.  Two of them
  were run on a real Black Pill F411 on 2026-12-11, exactly as published.

### 2026-12-11 — a build switch in the sketch no longer builds

- **T-1, guard.**  `MODBUS_ENABLE_FILE_RECORDS`, `_DEVICE_ID`, `_DIAGNOSTICS` and `_ON_WRITE`
  only work as build options.  Written as a `#define` in the sketch they reached the sketch and
  not the library, and the two disagreed about `sizeof(modbus::Server)` (82 B against 147 B on
  an Uno) without any message.  `modbus::Server` now lives in an inline namespace named after
  the four switches (`MODBUS_ABI`), so that build stops at the linker with
  ``undefined reference to `modbus::cfg_fr0_id0_dg1_ow1::Server::Server(...)'``.  Source code
  that says `modbus::Server` is unaffected.  Cost on an Uno: 0 B of RAM, 0 B of flash.
  `scripts/check_abi_guard.sh` keeps it true in CI.
- **E-7.**  Every example that drives the on-board LED builds on "ESP32 Dev Module", whose core
  does not define `LED_BUILTIN`.
- **E-8.**  On STM32 the new examples use `Serial1`, which exists without build options, and
  print to the console only when the board's USB CDC is enabled.

### 2026-12-10 — history rewritten, and what this repository is

The history of this project was rewritten on 2026-12-10, before the repository was published
again under the same name.  Four things were removed from every commit:

- a **private key** of the laboratory TLS client, which had been committed by mistake; the CA
  that backed it is abandoned and a new one was generated, so no certificate in the old history
  leads anywhere;
- the **bench evidence** (182 files with USB serial numbers, a MAC address and local paths);
- a **third-party PDF** that is not a Modbus Organization document;
- the **audit material and the bench tooling**: reports, probes, finding state, bench firmwares,
  batteries and measurement scripts.

The scope of this repository is now explicit: the library, its examples, its documentation and
the checks that build them.  The audit and the bench stay with their authors; `CONTRIBUTING.md`
says why.

**Every commit identifier quoted before this date changed.**  Nothing else about the code did:
the tree at this commit is the same code that was tested, with the same results.

### 2026-12-10 — bilingual examples and the ESP8266 build fix

Six examples in English and Spanish, the migration guide, and the first defect the example
matrix caught.

#### Fixed

- **A12-1** `ModbusEasy.h` did not compile on ESP8266.  Both easy-layer `begin()` overloads
  passed a 32-bit config to `uart_->begin()`, where the parameter is the 8-bit `SerialConfig`
  enum class.  The fix is the conversion `RtuPort::configureSerial()` already had.
- The core examples built the port on `Serial` while opening `MB_SERIAL`, which on an AVR left
  the MAX485 DE pin floating and took the whole bus down.  `check_examples.sh` now fails if the
  two disagree.
- `pinMode(LED_BUILTIN, OUTPUT)` was missing in every slave example, so the READ line drove a
  pull-up instead of an LED.
- The master examples printed on `Serial` where `Serial` is the bus, which put text on the
  RS-485 pair.  Where the bus owns `Serial` the console is now a no-op and the result is shown
  on `LED_BUILTIN`.

#### Added

- `SlaveReadWrite`, `SlaveReadWriteCore`, `MasterReadWrite`, `MasterReadWriteCore`,
  `TcpSlaveReadWrite` and `RtuToTcpBridge`, each in English and Spanish.  Both variants of a
  pair run the same `loop()`.
- `docs/MIGRATION.md` and `docs/es/MIGRATION.md`: the table from `modbus-esp8266`,
  `SimpleModbusSlave` and `SimpleModbusMaster` to this library.
- `scripts/check_examples.sh`: the pair exists in both languages, `loop()` fits in 25 code
  lines, the two languages have the same number of code lines, the serial port and `begin()`
  name the same object, and the Spanish comments are Spanish.

#### Measured on hardware

- slave example: ESP8266 **5/5**, Nano over SoftwareSerial **5/5**
- master example: **7198 frames in 10 minutes, 0 CRC errors, 0 lines in failure**
- TCP slave: ESP32-CAM **6/6**

### 2026-12-05 — hardware session and audit 9

Two library defects found while running the library on four boards, and the
bench that found them, on 2026-12-05.  The reports that describe the method are not
published; what each finding changed is below.

#### Fixed

- **R8-1** the RTU receiver no longer ties frame boundaries to the sketch's loop
  period.  `task()` timed t1.5/t3.5 from the moment it *read* each byte, so a
  `loop()` longer than 1.5 characters looked like a gap on the wire and the frame
  was dropped: at 9600 bps a loop of 1.7 ms was enough to stop answering, and at
  115200 the limit was 142 us.  A sketch polling a sensor never works.  Silence is
  now measured only when the receive buffer is empty, and in the ambiguous case
  the CRC decides.  **Behaviour change:** a sketch with a slow `loop()` starts
  answering; the limit is now the UART receive buffer (64 B on AVR, 256 B on
  ESP32), documented in `docs/PROTOCOL.md`.  Cost: one `bool` of RAM.
  Confirmed on hardware: a slave with `delay(2)` in `loop()` passes 36 of 36 of
  the audit battery and 200 of 200 requests, where the old receiver answered 0
  of 50 once the loop took 1 ms.
- **A9-2** `TcpServerPort` asks `connected()` only when the next piece of the
  frame has not arrived yet.  On Arduino-ESP32 `connected()` reads `errno` after a
  zero-length `recv()`, and a `recv()` that returns data does not clear it, so a
  socket with pending bytes could be dropped because of an error belonging to
  another connection: a request split into two TCP writes was reset
  intermittently.  Measured after the change: 30 of 30 rounds of the failing
  scenario.  New `PortStats::disconnects` counts closes the library did not ask
  for.
- **E-1** `SERIAL_8E1` is 1041 on STM32 and was truncated to 17 by a `uint8_t`
  parameter, so the UART was configured wrongly on ARM.  The serial-format
  parameter is `uint32_t` throughout.  **Compatibility:** any sketch passing a
  format wider than 8 bits now works; narrower values behave as before.

#### Fixed

- **The RTU and ASCII ports configure no pin of the serial line.**  `pinMode()`
  on a pin a UART is using detaches the peripheral from it: on ESP32 the pin
  leaves the GPIO matrix and the line goes silent, on STM32 it leaves the
  alternate function and the receiver sees nothing.  Measured on an ESP32-S3
  wired TTL to an STM32F411: with the call, 0 of 198 requests answered; without
  it, 1000 of 1000.  `test_rtu_does_not_touch_uart_pins` locks it in.

#### Fixed

- **The small-RAM switch no longer depends on the chip name.**  `Config.h` decided
  whether to compile in file records, device identification and diagnostics with
  `#if defined(__AVR_ATmega328P__) || defined(__AVR_ATmega168__)`.  A clone does
  not define those: an LGT8F328P has the same 2 KB of RAM as an ATmega328P but a
  different core, so the protections never applied and file records stayed on in a
  board that cannot afford them.  It now asks the toolchain:
  `((RAMEND - RAMSTART) <= 2048)`, which covers the ATmega328P, the ATmega168 and
  every clone with the same budget.  Verified by compiling the same sketch for
  `atmelavr` and for `lgt8fx`: both give small-RAM 1 and file records off.  A
  genuine Nano is unaffected (665 / 980 / 676 / 991 B).

#### Added

- **`RtuPort::setReceiverEnablePin()` for MAX485 modules with separate DE and RE.**
  The library only drove a driver-enable pin, so a module that brings RE out on its
  own pin had to be bridged by hand, and a floating RE leaves the receiver in an
  undefined state: the transceiver never delivered RO to the MCU.  `RE` is now
  driven together with `DE` (MAX485: DE active high, RE active low, so one level
  governs both), with an option for modules that invert it.  Measured on a Nano
  with a MAX485 over RS-485: `auditor_battery.py` 51 of 51 and a soak of 500
  requests without a single error (median 23.3 ms, p95 29.2 ms).

- `PortStats::disconnects`: connection closes the TCP server did not request.
- Two regression tests for R8-1 (`test_rtu_slow_loop_still_receives_*`) that fail
  against the previous receiver.
- A bench of eleven firmwares, every one identifying its board in HR0
  and in its console tag, plus `whois.py`, `check_identities.sh`,
  `check_no_secrets.sh`, the batteries and the TLS bench.
- `docs/BENCH.md`: the boards, the wiring and the traps of the bench.

### 2026-12-03 — external "Gemini" report / G7

Fixes for the external report `informe_de_auditor_a_y_mejoras_librer_a_modbus
geminis.md`, reproduced probe by probe; the evaluation is in
the external contrast report of 2026-12-03, which is not published.

#### Fixed

- **G7-1** `PollTable::add()` enforces the protocol limit of each operation
  (`kMaxReadWords` 125, `kMaxReadBits` 2000, `kMaxWriteWords` 123,
  `kMaxWriteBits` 1968) and refuses a block that ends past register 0xFFFF.  A
  line that could never be served used to be accepted and then fail on every
  pass without a diagnostic; on a broadcast it built the request by hand and
  overran the 253-byte `Frame::pdu` (stack-buffer-overflow).
  `startBroadcast()` now sizes its PDU before writing, too.
- **G7-2** FC2B `readDeviceIdAll()` ends with `BadFrame` when a page says "more
  follows" but carries no object or repeats the object id.  A faulty server
  used to keep the client asking for ever with the bus busy.  The timeout
  covers the whole identification instead of restarting on every page.
- **G7-3** `Server::setUnit()` applies the address rule of `begin()`: 1..247 on
  a serial line, any value on TCP.  It returns `bool` and a rejected value
  leaves the previous unit, so `setUnit(0)` can no longer turn a serial server
  into a wildcard.  **Compatibility:** return type changed from `void`.
- **G7-4** `Aggregator::addHolding()` refuses blocks whose `to + count` or
  `from + count` wrap the 16-bit space; they used to be accepted and then fail
  silently on every poll.
- **G7-5** `TcpServerPort::task()` accepts at most `kMaxTcpClients` connections
  per call, and a full table no longer closes the oldest client: the new
  connection is refused (counted in `overrunErrors`) unless the oldest has been
  idle longer than `evictIdleMs` (30 s by default, `setEvictIdleMs()`, 0
  disables eviction).
- **G7-10** Gateway contexts are sized and iterated with
  `MODBUS_GATEWAY_PENDING` (defaults to `MODBUS_MAX_PENDING`) instead of
  `MODBUS_MAX_ROUTES`.

#### Changed

- **G7-6** `PollTable` takes its clock in the constructor
  (`PollTable(client, clock)`, `millis` by default on Arduino) and keeps it as
  a member; the shared static `setClock()` is gone, so two tables can use
  different clocks.  **Compatibility:** `PollTable::setClock()` was removed.
- **E7-1** `ModbusRtuSlave` and `ModbusRtuMaster` gain
  `begin(baud, config, rxPin, txPin)` on ESP32.
- **E7-2** the internal poll line is packed into **17 B on AVR** (was 22):
  `everyMs` is 16 bits and the four state flags share one byte.
  `EasyRtuMaster` on Uno drops from 1099 to 1079 B.  A `static_assert` guards
  the 20-byte budget.

#### Documentation

- **G7-7** "never blocks" replaced by the truth: no waiting for replies and no
  `delay()`, but a serial frame is written inside the call (about 290 ms for a
  maximum ADU at 9600 bps).  New timing note in `docs/API.md`.
- **G7-8** security warning: `onAuthorize`/`onAuthorizePeer` receive only the
  first address; use `onAuthorizeRequest` for range policies.
- **G7-9** `serverId(data, length)` marked obsolete (it cannot know the
  capacity).

### 2026-12-03 — easy layer and API ergonomics

#### Added

- **Easy layer** (`ModbusEasy.h`): `ModbusRtuSlave` (bank + port + server in one
  object) and `ModbusRtuMaster` (polling table).  Two new examples:
  `EasyRtuSlave`, `EasyRtuMaster`.
- **`modbus::PollTable`**: periodic request table with per-line status, fair
  rotation, slow polling for a dead slave, on-demand lines and broadcast writes.
- **`modbus::Coil`**: a coil of the sketch's array used as a `bool` (2 B on AVR).
- **S-2** `ModbusForAllMCUs.h` now includes `RtuPort.h` and `AsciiPort.h`:
  one include for the serial case.  `modbus/Modbus.h` still has no Arduino
  dependency.  New `keywords.txt`.
- **S-3** Arduino convenience constructors: `Client(Port&)`,
  `Gateway(downstream, upstream)` and `Aggregator(local)` use `millis`.
- **S-4** `modbus::DePolarity` (`ActiveHigh`/`ActiveLow`) constructors for
  `RtuPort` and `AsciiPort`; the `bool` form is kept.
- **S-5** `RegisterBank::addHolding/addCoils/addInputs/addDiscretes`.
- **S-6** `RegisterBank::pointer(Address)` returns the storage of a mapped
  address, so references and `Coil` also work with `StaticBank`.

#### Changed

- **F-1 (AVR only)** `toString(Result)` and `toString(Exception)` return
  `modbus::Text`.  On AVR the literals live in flash and the type is
  `const __FlashStringHelper*`; on every other platform it is `const char*`.
  `Serial.print(toString(r))` is unchanged.  **Compatibility break on AVR:**
  storing the result in a `const char*` no longer compiles; declare
  `modbus::Text` instead.  Measured cost: 1 B of RAM for reading a diagnostic
  (previously 177 B when printed through `Serial`), guarded by
  `scripts/avr_budget.sh`.
- Examples use a single include, `begin(baud, config)`, `DePolarity`, named
  registers and `block.dePolarity` only where a pin exists.
- `Client`, `Server`, `RtuPort` and `Pdu` public methods are documented with
  `/** */` comments, including every function code the parser implements.

#### Added

- Hardware test batteries: a full RTU slave battery (every
  function, exceptions, silence cases, throughput), a baud-rate sweep and an
  end-to-end gateway check, with the measurements they produced.

#### Fixed

- **UART format truncated on STM32.** `SERIAL_8E1` is 1041 (0x411) on STM32,
  wider than 8 bits, and the library took it in a `uint8_t`: it was truncated
  to 17, an invalid value, so the default format was applied wrongly on ARM.
  The parameter is `uint32_t` in `Port::configureSerial`, `RtuPort`,
  `AsciiPort`, `Server::begin`, `Client::begin` and the easy layer.  Found by
  compiling for `blackpill_f411ce`; source compatible for every existing call.
- Easy layer on a `Stream`: the `Stream&` constructors keep no UART handle, so
  `begin(baud, config)` cannot reconfigure the speed; the docs now say so
  instead of implying a no-op call changes the baud rate.
- `TcpClient` retries the connection at most every `RECONNECT_MS` instead of on
  every pass, and the comment matches the behaviour.
- `TcpServer` header described a coil it did not publish; it now does.
- Client and server examples react to a failed `begin()` instead of staying
  silent.

### 2026-12-02 — audit-5 contrast

#### Added

- `Server::onWrite()` notifies the sketch once per accepted master write, after
  the response, with `Area`, first address and count.  Controlled by
  `MODBUS_ENABLE_ON_WRITE` (default 1; set to 0 for zero RAM/flash cost).
  New `RtuServerOnWrite` example.
- Owner ratification (2026-12-03) of `RegisterBank::update()`,
  `Server::onAuthorizeRequest()`, 32-bit `RegisterBank::count()` and the
  immediate broadcast callback contract.

#### Fixed

- **MF-31** `RtuPort` no longer overwrites an undelivered frame; `AsciiPort`
  has the same guard.  Regression of the O1 receive-in-place optimization.
- **MF-01** IPv4 text uses `IPAddress::operator[]`, fixing the reversed address
  on AVR/ESP cores; the host stub now has the real byte-union semantics.
- **MF-02** A partial TCP/TLS write closes the connection and counts a protocol
  error instead of leaving a desynchronized socket open.
- **MF-03** Gateway broadcasts go through `Client`, with pending-slot checks,
  turnaround, read rejection and FIFO retry.
- **MF-04** `Server` is blocked until a successful `begin()`.
- **MF-05** FC08 overrun counter is accumulated by delta and survives
  `0x14`/`0x0A`/`0x01` clears.
- **MF-06** `RegisterBank::update()` lets the owner refresh a read-only map;
  remote writes still answer 03.
- **MF-07** FC15 validates every sub-request before calling `writeFile()`.
- **MF-08** FC08 validates per-subfunction length/data and ASCII delimiters.
- **MF-10/MF-11** round-robin TCP slots; `peer==0` is rejected.
- **MF-12** multiregister wrap rejected; `count()` is 32-bit.
- **MF-13** RTU TX updates `lastByteUs_`; pending-frame collision counts as an
  overrun.
- **MF-15** ASCII CR is only legal immediately before the end delimiter.
- **MF-16** invalid client arguments set `lastError()`.
- **MF-20/MF-21** TLS reports the real port; dead client field removed.
- **V-1** FC08/0x0001 always records the restart event, with `0000` preserving
  the previous log and `FF00` clearing it first.
- **V-2** Gateway broadcast route/queue behaviour documented.
- **V-3** ASCII preserves the next complete frame instead of draining it.

#### Documented

- MF-17/18/19: broadcast callback immediacy, client buffer lifetime, and
  logical-vs-frame statistics counters.
- MF-14, MF-24–MF-27, MF-29, MF-30, MF-32 remain roadmap items (hardware
  timing, aggregator freshness, gateway function filter, reconnect, ESP-IDF/
  RTOS, performance, TCP eviction policy).

## [5.0.0-beta.2] — audit 2026-12-02

### Added

- **T1/G2** `Server::onAuthorizePeer` receives `PeerInfo` (dotted IPv4, remote
  port, connection slot, TLS flag and application role).  TCP/TLS ports
  implement `Port::peerInfo`; `TlsClientPort::setRole` records an
  application-defined role after certificate validation.
- **T2/G1** `BlockAccess::ReadOnly`, `RegisterBank::setReadOnly()` and a
  `WriteValidator` callback.  FC05/06/0F/10/16/17 answer 03/04/06 before
  changing the bank; multi-register writes are validated atomically.
- **M8** capacity-aware `DeviceHooks::serverId(data, capacity, length)`;
  `runIndicator()` and `additionalData()` separate the FC11 fields.
- **T5** `deviceIdConformity()` is a device property (same byte for every read
  code); oversized identification objects are skipped instead of generating an
  unreachable page.
- **N6** `Client::setNextTimeout(ms)` for one request; `setTimeout(ms)` for the
  default.
- **O1/O2/O3** memory: RTU receives directly into its `Frame`; `Server` no
  longer owns a request frame; `Client` keeps only the request frame.

### Changed

- **API** `Port::receive()` now returns `Frame*` (the port-owned frame) instead
  of copying into a caller frame.  Services process it in place.  Custom ports
  must update the signature.
- **T4** a rejected `Server::begin()` (unit 0/out of range or port failure)
  blocks `task()` until a successful begin.
- **M4** examples use 8E1 for RTU; `Server::begin(baud, config)` and
  `Client::begin(baud, config)` configure a `HardwareSerial` when available.
- **T6** TLS examples sync the clock before the handshake; README server
  example calls `server.begin()` (T7).

### Fixed

- **N1** serial input is discarded before a new request, so a late answer
  cannot satisfy the next one.
- **N3** FC14/15 validate file 1..0xFFFF and record 0..0x270F (exception 02).
- **N5** a send failure is returned once and does not invoke the callback.
- **N7** FC11 writes Server ID, run indicator and additional data in APP order;
  the 249-byte stack buffer is gone.
- **M2/M3** t1.5 intra-frame guard and t3.5 silence before DE/RE.
- **M8/FC07** without hooks the server answers exception 01 instead of 0.

### Measured

- Arduino Nano: RTU server **664 B** (was 1155), RTU client **979 B** (was
  1470), ASCII server **663 B**, ASCII client **990 B**; `Pdu::process` stack
  **90 B** (was 273).  Host tests: **79**.

## [5.0.0-beta.1]

### Fixed (audit 2026-11-30)

- **C1** FC 0x2B/0x0E object 0xFF no longer wraps the object loop; the server
  returns exception 02 instead of hanging.  Regression test:
  `test_fc2b_object_ff_does_not_hang`.
- **C2** RTU ADU is capped at 256 bytes; 257+ byte frames are dropped and
  counted as framing errors instead of overwriting `Frame::pdu`.
- **C3/C4** Client file-record limits are 124 read / 122 write words and FC17
  writes are capped at 121 words; every request is checked against 253 bytes
  before sending.
- **C5** Server no longer copies a full `Frame` per request and `Pdu` no longer
  uses large temporary arrays for the base functions.  AVR defaults use 32
  registers, 4 pending transactions and file records disabled.  Measured on an
  Uno: RTU server 1144 B static, worst frame 273 B; RTU client 1470 B,
  worst task frame 39 B; ASCII server 908 B, client 1234 B.  See `docs/AVR.md`.
- **A1** FC18 response uses the two-byte byte count required by APP §6.18:
  `18 00 <byte-count> <fifo-count> ...`; more than 31 values returns exception 03.
- **A2** FC10 and FC17 validate every address before writing; a rejected request
  leaves the bank unchanged.
- **A3** Gateway: unknown unit is silent on serial and 0x0A on TCP; broadcast is
  never answered; upstream exceptions are forwarded unchanged; busy is 0x06.
- **A4** Gateway has a FIFO for TCP-to-serial requests and dispatches the next
  queued request when the serial transaction completes.
- **A5** `Client` no longer casts an exception byte to a local `Result`; it
  reports `Result::ExceptionReceived` and exposes the wire code with
  `lastException()`.
- **A6** Client validates the response function code and the echo of writes
  05/06/0F/10/16 before accepting a response.
- **A7** Serial broadcast writes are sent without waiting for a response and
  impose a 100 ms turnaround window; broadcast reads are rejected.
- **A10** FC15 accepts data lengths up to 251 bytes.
- **M1** Address+quantity overflow now returns exception 02 before 03.
- **M7** `Aggregator::addHolding` no longer leaves a slave active when the local
  bank is full.
- **M2** RTU malformed/overwritten frames increment `framingErrors`.
- **N8** `TcpServerPort` uses a fixed `CLIENT` array instead of `new` per
  connection, avoiding heap fragmentation on small MCUs.
- **M6** optional TCP idle timeout and oldest-idle connection replacement when
  the client table is full.
- **A8** TCP server responses use an opaque slot/generation token instead of
  the remote IP, so two clients behind one NAT cannot receive each other's answers.
- **A9** FC08 listen-only now suppresses responses and only FC08/01 exits it;
  event counter counts successful messages, event log is newest-first, and the
  0C CRC/framing counter is synchronized from `PortStats`.  Full APP event-byte
  semantics and counters 10/11/12 remain partial.

### Changed

- `Server::onError` now receives `RequestInfo` (unit, function, address) instead
  of a copy of the full frame.
- `Result` gained `InvalidArgument` and `ExceptionReceived`; local errors no
  longer share the numeric space of Modbus exception codes.
- `Port` exposes `isSerialLine()`, `connected()`, `stats()` and `resetStats()`.
- `Gateway::addRoute` accepts unit 0 for explicit broadcast forwarding.
- `Client` keeps its request/response frames as members; high-level methods no
  longer put two 260-byte frames on the stack.

### Added

- D-2: `RegisterBank` now uses contiguous application-owned blocks (`Block`,
  `addBlock`); `StaticBank<N,B>` is a test/sketch convenience.
- D-7: example code comments are English; documentation stays Spanish.


- Boundary conformance tests for FC03/FC10/FC17 and FC05 validation.
- CONF §9 suite: Unit ID 255, first/last address, overflow and max blocks.
- Deterministic fuzz smoke tests for PDU parsing (5k frames) and RTU
  framing (5k random byte streams) under ASan/UBSan.
- POSIX Modbus/TCP interoperability server and external Python client
  (`scripts/interop_test.sh`); validated locally with pymodbus 3.16.

- `docs/TLS.md`: SEC requirement matrix, platform limits, role authorization
  and OpenSSL test plan.
- Experimental `TlsClientPort` (MBAP over TLS) for ESP32/ESP8266, with an ESP32
  example that provisions CA/client certificate/key.
- `TlsServer` on ESP8266 BearSSL with server certificate/key and client CA
  configuration; ESP32 server is not available in the Arduino core.
- `Server::onAuthorize` policy hook (TLS role/IP policy); denial returns
  exception 01 before any PDU is processed.

- Client helpers for FC07, FC08, FC0B, FC0C, FC11, FC18 and FC2B/0E.
- Multi-subrequest `readFileRecords`/`writeFileRecords` (FC14/15).
- `readDeviceIdAll` automatically follows FC2B/0E pages.
- `Exception` enum and `Client::lastExceptionCode()`; TCP response matching
  now checks the unit id (audit N2).
- FC08/03 ASCII delimiter change, applied to `AsciiPort` after the response;
  rejected with exception 01 on TCP/RTU.
- `scripts/avr_budget.sh`: CI guard for AVR static RAM and worst stack frame
  (C5 regression protection).
- `Result` no longer shares numeric values with Modbus wire exceptions
  (A5): local status values are 0x20-0x23, wire codes live in `Exception`.
- Host TLS-port MBAP/transaction test (handshake still requires OpenSSL/hardware).
- Spanish documentation under `docs/es/`.
- ASCII transport (`AsciiPort`) with LRC, `:`/CRLF framing and `AsciiServer`/
  `AsciiClient` examples for AVR and STM32.
- `FileRecord` descriptor; caller-owned record array must stay alive until the
  callback.
- `ServerState` event log for FC0C.

- `MODBUS_ENABLE_FILE_RECORDS`, `MODBUS_ENABLE_DEVICE_ID`,
  `MODBUS_ENABLE_DIAGNOSTICS`, and memory caps in `Config.h`.  On ATmega328P
  advanced groups default off and re-enabling them emits a `#warning`.
- `docs/PLATFORMS.md` with the per-platform feature/RAM budget.
- Root `ModbusForAllMCUs.h` header for Arduino IDE discovery.
- Nano build in `scripts/build_examples.sh`, `docs/AVR.md`, and this changelog.
- Official Modbus PDFs and EULA under `docs/modbus/`.

### Re-audit 2026-12-01

- Fixed R1 (ASCII PDU limit), R2 (ASCII AVR memory), R3 (FC08/03 end
  delimiter), R4 (listen-only), R5 (event counter/log), R6 (0B-0x12 counters),
  R7 (broadcast authorization), R8 (broadcast pending/turnaround), R9 (hook
  exception codes), R10 (strict transport compile), R11 (no-slot Busy).
- FC2B regular range/extended 0x80, M1 invalid FCs and M5 serial unit filter.
- `Result::ServerNak` removed from the standard wire path (legacy code 07);
  NAK/busy/overrun counters remain where applicable.
- S1: ASCII keeps the first frame when two complete frames arrive in one task;
  later bytes are drained and counted as overrun.
- S2/S3/S4/S6: FC0B/0C are not self-counted; FC2B conformity is 81/82/83;
  serial Server rejects unit 0; restart clears the event log.
- Examples now carry educational headers and `USER SETTINGS`; ASCII uses 7E1.
- Nano path: RTU server 1289 B, client 1466 B, ASCII 1053/1230 B; advanced
  groups off by default with `#warning` if re-enabled.

### Known gaps

- TLS is experimental; OpenSSL handshake and role extraction remain pending.
  FC08/03 is implemented; TCP connection identity is an opaque token (A8 fixed).
