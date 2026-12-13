# Conformance run

What this page is: the result of running, on real boards, the checks that the
**MODBUS TCP Conformance Test Specification V3.0** asks of a server.  The document is in
`docs/modbus/`.

What it is not: a certificate.  Certification is done by the Modbus Organization's
conformance laboratory.  This is the same list of checks, run by the project on its own
bench, so that anyone can see what was asked and what was answered.

## What the document asks

- Section 2: the test verifies that a server answers properly to the function codes it
  supports.  The format of the answer is confirmed; the specific data returned is not.
- Section 9, for each read and write function: a valid request for the first reference,
  for the last one and for the largest block the device supports; then an invalid request
  (an illegal quantity or an illegal address).  The device passes when it answers the valid
  ones with the right number of references and the invalid ones with the right exception
  code.
- Section 6: the test client uses 255 as the unit identifier.
- Section 7 lists the other public function codes a server may support.  For those the
  format of the answer was taken from the Application Protocol Specification V1.1b3.

## How it was run

| | TCP | RTU |
|---|---|---|
| Board | ESP32-S3 | STM32F411 |
| Link | port 502, unit 255 | 9600 Bps, 8E1, unit 4 |
| Server | `TcpServer` | `RtuPort` |

The same table of 72 cases on both.  The document is about TCP; the RTU run applies the
same criteria over a serial line.

The data map was sized to the largest request the specification allows: 2000 coils, 2000
discrete inputs, 125 holding registers, 125 input registers, a file of 124 records and a
FIFO queue of 31 values.

The requests were built byte by byte by a script on a PC, not by this library's client, so
that a mistake shared by client and server could not hide.  On TCP each answer was checked
for the transaction identifier, protocol identifier 0, a length that matches, and the unit
identifier; on RTU, for the unit, the function and the CRC.  Before counting, each board
was reset and identified.

## Result (TCP 2026-12-13, RTU 2026-12-12)

| FC | Function | ESP32-S3, TCP | STM32F411, RTU |
|---|---|---|---|
| 01 | Read Coils | 5/5 | 5/5 |
| 02 | Read Discrete Inputs | 5/5 | 5/5 |
| 03 | Read Holding Registers | 5/5 | 5/5 |
| 04 | Read Input Registers | 5/5 | 5/5 |
| 05 | Write Single Coil | 5/5 | 5/5 |
| 06 | Write Single Register | 4/4 | 4/4 |
| 07 | Read Exception Status | 0/1 (01) | 1/1 |
| 08 | Diagnostics | 2/2 | 2/2 |
| 11 | Get Comm Event Counter | 0/1 (01) | 1/1 |
| 12 | Get Comm Event Log | 0/1 (01) | 1/1 |
| 15 | Write Multiple Coils | 5/5 | 5/5 |
| 16 | Write Multiple Registers | 5/5 | 5/5 |
| 17 | Report Server ID | 0/1 (01) | 1/1 |
| 20 | Read File Record | 5/5 | 5/5 |
| 21 | Write File Record | 5/5 | 5/5 |
| 22 | Mask Write Register | 3/3 | 3/3 |
| 23 | Read/Write Multiple Registers | 6/6 | 6/6 |
| 24 | Read FIFO Queue | 4/4 | 4/4 |
| 43/14 | Read Device Identification | 4/4 | 4/4 |
| | **Total** | **68/72** (the other 4: exception 01 by design) | **72/72** |

## What to know when reading it

- Function codes 07, 08, 11, 12 and 17 are marked "Serial Line only" in the Application
  Protocol Specification (6.7 to 6.10 and 6.13).  The conformance document lists them among
  the public function codes and tests only 08 over TCP.  Since 2026-12-13 a TCP server
  answers 07, 11, 12 and 17 with exception 01; the TCP run of that day gets `87 01`, `8B 01`,
  `8C 01` and `91 01` for those four, which the script counts as a failure because it expects
  a normal answer.  They are the only four: the other 68 pass.  08 is still answered.  The
  RTU column is the run of 2026-12-12; on a serial line nothing changed.
- One board of each kind was tested, with one build of the library.  It says the answers
  are well formed; it says nothing about electrical behaviour or about other boards.
- The first version of the test script reported failures that were its own (it compared the
  MBAP length of the answer with the one of the request, and expected FC15/FC16 to echo
  the whole request).  The script was corrected; the device was not changed.

See also `docs/TEST_MATRIX.md` for everything else that was tested and what was not.
