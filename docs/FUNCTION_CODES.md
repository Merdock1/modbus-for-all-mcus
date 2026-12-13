# The Modbus function codes, one by one

A page for whoever is meeting Modbus for the first time.  It says what each function does,
shows the bytes that travel, and names the call that sends it from this library.  Every
example below is the one printed in the official document, *MODBUS Application Protocol
Specification V1.1b3* (`docs/modbus/modbusprotocolspecification.pdf`), with its section
number, so you can read the two side by side.

Spanish: [es/FUNCTION_CODES.md](es/FUNCTION_CODES.md).

## Four tables and one message shape

A Modbus device shows its data as four tables (specification, section 4.3):

| Table | One item is | The master can | Read with | Written with |
|---|---|---|---|---|
| Coils | 1 bit | read and write | 01 | 05, 15 |
| Discrete inputs | 1 bit | read | 02 | — |
| Holding registers | 16 bits | read and write | 03 | 06, 16, 22, 23 |
| Input registers | 16 bits | read | 04 | — |

Every request is **one function byte followed by data**; that pair is the PDU.  The answer
repeats the function byte and carries the result.  What goes around the PDU depends on the
wire:

- RTU: `address` + PDU + `CRC` (2 bytes), frames separated by silence.
- ASCII: `:` + address and PDU written as hexadecimal text + `LRC` + CR LF.
- TCP: a 7-byte MBAP header (transaction, protocol 0, length, unit) + PDU.  No CRC.

Three things trip up almost everybody once:

1. **Addresses in the message start at 0.**  The item people call "register 108" travels as
   107 (`00 6B`).  The specification's examples are written that way and so are the ones here.
2. **16-bit values go high byte first.**  `02 2B` is 0x022B = 555.
3. **Bits are packed low bit first.**  In a byte of coil states, the first coil asked for is
   bit 0.

## When the slave says no: exceptions

If a request arrives intact but cannot be carried out, the slave answers with the function
byte plus 0x80 and one exception code (specification, section 7):

| Code | Name | Typical cause |
|---|---|---|
| 01 | Illegal Function | The device does not implement that function |
| 02 | Illegal Data Address | Some address in the request does not exist in the device |
| 03 | Illegal Data Value | A quantity out of range, or a malformed request |
| 04 | Server Device Failure | The device failed while doing it |
| 05 | Acknowledge | Accepted, but it will take a long time |
| 06 | Server Device Busy | Try again later |
| 08 | Memory Parity Error | Only with file records (20 and 21) |
| 0A | Gateway Path Unavailable | A gateway has no route to that unit |
| 0B | Gateway Target Device Failed to Respond | A gateway asked and nobody answered |

Example: reading a coil that does not exist.  Request `01 04 A1 00 01`, answer `81 02`.

A request that arrives **damaged** (bad CRC or LRC, wrong parity) gets no answer at all: the
master finds out by its time-out.  A **broadcast** (address 0 on a serial line) is obeyed and
never answered.

## Reading

### 01 (0x01) Read Coils — section 6.1

Reads 1 to 2000 coils.  Request: function, starting address (2 bytes), quantity (2 bytes).
Answer: function, byte count, then the states, eight per byte.

Read coils 20–38:

    request   01 00 13 00 13
    response  01 03 CD 6B 05

`CD` = 1100 1101 is coils 27…20, the lowest one in bit 0.  In this library: `readCoils`.

### 02 (0x02) Read Discrete Inputs — section 6.2

The same for the read-only bits.  1 to 2000.

Read inputs 197–218:

    request   02 00 C4 00 16
    response  02 03 AC DB 35

In this library: `readDiscreteInputs`.

### 03 (0x03) Read Holding Registers — section 6.3

Reads 1 to 125 registers.  The answer carries two bytes per register.

Read registers 108–110:

    request   03 00 6B 00 03
    response  03 06 02 2B 00 00 00 64

Register 108 holds 0x022B (555), 109 holds 0 and 110 holds 0x0064 (100).  In this library:
`readHolding`.

### 04 (0x04) Read Input Registers — section 6.4

The same for the read-only registers.  1 to 125.

Read input register 9:

    request   04 00 08 00 01
    response  04 02 00 0A

In this library: `readInputRegisters`.

## Writing

### 05 (0x05) Write Single Coil — section 6.5

The value is `FF 00` for ON and `00 00` for OFF; anything else is exception 03.  The answer
is an echo of the request.

Turn coil 173 on:

    request   05 00 AC FF 00
    response  05 00 AC FF 00

In this library: `writeCoil`.

### 06 (0x06) Write Single Register — section 6.6

The answer is an echo of the request.

Write 0x0003 to register 2:

    request   06 00 01 00 03
    response  06 00 01 00 03

In this library: `writeSingle`.

### 15 (0x0F) Write Multiple Coils — section 6.11

Writes 1 to 1968 coils.  Request: function, starting address, quantity, byte count, the
bits.  The answer repeats the address and the quantity.

Write 10 coils starting at coil 20:

    request   0F 00 13 00 0A 02 CD 01
    response  0F 00 13 00 0A

In this library: `writeCoils`.

### 16 (0x10) Write Multiple Registers — section 6.12

Writes 1 to 123 registers.

Write 0x000A and 0x0102 starting at register 2:

    request   10 00 01 00 02 04 00 0A 01 02
    response  10 00 01 00 02

In this library: `writeHolding`.

### 22 (0x16) Mask Write Register — section 6.16

Changes some bits of one register and leaves the others alone, in a single message:
`result = (current AND and_mask) OR (or_mask AND NOT and_mask)`.

Register 5, and-mask 0x00F2, or-mask 0x0025:

    request   16 00 04 00 F2 00 25
    response  16 00 04 00 F2 00 25

If the register held 0x12 it now holds 0x17.  In this library: `maskWrite`.

### 23 (0x17) Read/Write Multiple Registers — section 6.17

One message that writes up to 121 registers and reads up to 125.  **The write is done
first**, then the read, so reading the registers just written returns the new values.  In this
library: `readWriteHolding`.

## Diagnostics and identification

The specification marks five of these "(Serial Line only)" in their titles: 07, 08, 11, 12 and
17.  The official *MODBUS TCP Conformance Test Specification V3.0* lists them among the public
function codes, but tests only 08 over TCP (and also covers serial devices reached through a
gateway).  This library follows the Application Protocol: over TCP the server answers 07, 11,
12 and 17 with exception 01 and answers 08; on a serial line it answers all five.  A gateway
still forwards them to its serial slaves.

### 07 (0x07) Read Exception Status — section 6.7

Returns eight bits whose meaning the device decides.  Request `07`, answer `07 6D` in the
specification's example.  In this library the sketch supplies the byte through a hook;
without it the slave answers exception 01.  Master call: `readExceptionStatus`.

### 08 (0x08) Diagnostics — section 6.8

A family of sub-functions for checking the line itself: 00 echoes what it is sent, 01
restarts the communications port, 04 puts the slave in listen-only mode, 10 clears the
counters, 11 to 18 read them.

Echo of `A5 37`:

    request   08 00 00 A5 37
    response  08 00 00 A5 37

In this library it is a build option, `MODBUS_ENABLE_DIAGNOSTICS`, off on boards with 2 KB of
RAM; a slave built without it answers exception 01.  Master call: `diagnostics`.

### 11 (0x0B) Get Comm Event Counter and 12 (0x0C) Get Comm Event Log — sections 6.9, 6.10

A status word and the count of messages completed successfully; function 12 adds the last
events, up to 64.  Same build option as function 08.  Master calls: `readCommEventCounter`,
`readCommEventLog`.

### 17 (0x11) Report Server ID — section 6.13

The device describes itself: bytes of its own choosing and a run indicator, `FF` for ON and
`00` for OFF.  The sketch supplies them through a hook.  Master call: `reportServerId`.

### 43 / 14 (0x2B / 0x0E) Read Device Identification — section 6.21

Vendor name, product code and revision as text, plus optional objects.  It travels inside
function 43, with the type byte 0x0E.  Build option `MODBUS_ENABLE_DEVICE_ID` and a hook.
Master call: `readDeviceId`.  The other use of function 43, type 0x0D (CANopen), is not
implemented and answers exception 01.

## Files and queues

### 20 (0x14) Read File Record and 21 (0x15) Write File Record — sections 6.14, 6.15

A "file" is a block of up to 10 000 records of 16 bits each, for data that does not fit the
four tables.  One request can carry several groups, each with reference type 6, file number,
record number and record length.  A reference type other than 6 is exception 02.  Build
option `MODBUS_ENABLE_FILE_RECORDS` and hooks.  Master calls: `readFileRecord`,
`writeFileRecord`.

### 24 (0x18) Read FIFO Queue — section 6.18

Reads a queue of registers without emptying it: a count followed by up to 31 values.  A
queue with more than 31 is exception 03.  Hook.  Master call: `readFifo`.

## Where to go next

- The table of which functions a slave answers and when: [README](../README.md).
- A slave that answers all of them: `examples/ServerAllFunctions`.
- What each exception and each error means in the library: [ERRORS.md](ERRORS.md).
- The limits and the timing the library applies, with the section of the specification for
  each: [PROTOCOL.md](PROTOCOL.md).
