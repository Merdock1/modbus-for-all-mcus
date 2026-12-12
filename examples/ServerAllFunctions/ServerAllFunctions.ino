/*
 * ServerAllFunctions -- one slave that answers the whole Modbus function table.
 *
 * Vocabulary: slave = server (it answers), master = client (it asks).
 *
 * Load it on a board, wire an RS-485 module, and any Modbus master (a PC tool, a PLC,
 * the ClientAllFunctions example) can try every public function code on it.
 *
 * THE TABLE (MODBUS Application Protocol V1.1b3, section 5.1)
 *
 *   FC  hex   Name                            What this sketch needs
 *   --  ----  ------------------------------  ----------------------------------------
 *    1  0x01  Read Coils                      always there
 *    2  0x02  Read Discrete Inputs            always there
 *    3  0x03  Read Holding Registers          always there
 *    4  0x04  Read Input Registers            always there
 *    5  0x05  Write Single Coil               always there
 *    6  0x06  Write Single Register           always there
 *    7  0x07  Read Exception Status           hooks   (exceptionStatus)
 *    8  0x08  Diagnostics                     build option MODBUS_ENABLE_DIAGNOSTICS
 *   11  0x0B  Get Comm Event Counter          build option MODBUS_ENABLE_DIAGNOSTICS
 *   12  0x0C  Get Comm Event Log              build option MODBUS_ENABLE_DIAGNOSTICS
 *   15  0x0F  Write Multiple Coils            always there
 *   16  0x10  Write Multiple Registers        always there
 *   17  0x11  Report Server ID                hooks   (serverId, runIndicator)
 *   20  0x14  Read File Record                build option MODBUS_ENABLE_FILE_RECORDS + hooks
 *   21  0x15  Write File Record               build option MODBUS_ENABLE_FILE_RECORDS + hooks
 *   22  0x16  Mask Write Register             always there
 *   23  0x17  Read/Write Multiple Registers   always there
 *   24  0x18  Read FIFO Queue                 hooks   (readFifo)
 *   43  0x2B  Read Device Identification      build option MODBUS_ENABLE_DEVICE_ID + hooks
 *             (sub-function 14; sub-function 13, CANopen, is not implemented)
 *
 *   "always there": the register bank answers it, nothing to write.
 *   "hooks":        the answer is not a register, so the sketch supplies it in a small
 *                   class (Ganchos, below).  Without hooks the slave answers exception
 *                   01 "illegal function", and that is a valid Modbus answer.
 *   "build option": compiled in by default on ESP8266, ESP32 and STM32; compiled OUT by
 *                   default on boards with 2 KB of RAM.
 *
 * ON AN UNO OR A NANO
 *   By default 8, 11, 12, 20, 21 and 43 answer exception 01.  Everything else works.
 *   To turn them on, give the option to the BUILD, never with a #define in the sketch
 *   (the library is compiled apart and would not see it; the build stops with a link
 *   error that names the option).  See docs/AVR.md for PlatformIO, arduino-cli and the
 *   Arduino IDE.  What each one costs on an Uno, measured:
 *
 *     MODBUS_ENABLE_DIAGNOSTICS=1    +962 B flash   +65 B RAM
 *     MODBUS_ENABLE_DEVICE_ID=1      +410 B flash    +0 B RAM
 *     MODBUS_ENABLE_FILE_RECORDS=1  +1010 B flash    +0 B RAM, and about 440 B more
 *                                    stack while a file request is being answered
 *
 * THE DATA THIS SLAVE HOLDS (so you know what to expect when you read it)
 *   coils             0..15   read/write, start at 0; coil 0 drives the on-board LED
 *   discrete inputs   0..15   fixed pattern: bytes 0xA5, 0x3C
 *   holding registers 0..15   read/write, start at 0
 *   input registers   0..7    0x1000 + address
 *   FC 7              coils 0..7 packed in one byte
 *   FC 17             the board name in ASCII, run indicator 0xFF
 *   FC 24             pointer 200: four values; 201: thirty-one values (the maximum);
 *                     202: a queue that claims 32 (exception 03); any other: exception 02
 *   FC 20 / 21        file 1, records 0..9; any other file: exception 02
 *   FC 43/14          object 0 vendor, 1 board name, 2 library version
 *
 * WIRING (minimum)
 *   RS-485 module: RO -> RX of the port below, DI -> TX of the port below, VCC, GND, and
 *   A/B to the bus, 120 ohm at both ends.  9600 baud, 8 data bits, even parity, 1 stop.
 *   On an Uno or Nano the bus is on D0/D1: unplug the module to upload.
 */
#include <Arduino.h>
#include <string.h>
#include <ModbusForAllMCUs.h>
#include <modbus/RtuPort.h>

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2    // some cores do not name the on-board LED (ESP32 Dev Module: GPIO2)
#endif

// USER SETTINGS -----------------------------------------------------------------------
#ifndef MB_UNIT
  #define MB_UNIT 1        // this slave's address on the bus, 1..247
#endif
#define MB_BAUD 9600

// The port the RS-485 module is wired to, and the name this board reports.
//   Uno / Nano   Serial  = D0/D1
//   ESP8266      Serial  = RX0/TX0
//   ESP32        Serial1 on the two pins below (the USB console keeps working)
//   STM32        Serial1 = PA10/PA9 on a Black Pill
#if defined(ARDUINO_ARCH_STM32)
  #define MB_SERIAL Serial1
  #define NOMBRE_PLACA "STM32"
#elif defined(ESP32)
  #define MB_SERIAL Serial1
  #ifndef MB_RX
    #define MB_RX 18         // GPIO18 = U1RXD
  #endif
  #ifndef MB_TX
    #define MB_TX 17         // GPIO17 = U1TXD
  #endif
  #define NOMBRE_PLACA "ESP32"
#elif defined(ESP8266)
  #define MB_SERIAL Serial
  #define NOMBRE_PLACA "ESP8266"
#else
  #define MB_SERIAL Serial
  #define NOMBRE_PLACA "AVR"
#endif
#define NOMBRE_FABRICANTE "ExampleVendor"   // put your own name here
#define VERSION_LIBRERIA "5.0.0-beta.3"

// THE FOUR DATA AREAS --------------------------------------------------------------------
// Plain arrays of the sketch.  The library only keeps their address: writing one of these
// variables IS updating what the master reads, and a master write changes the variable.
enum : uint16_t { N_BOBINAS = 16, N_DISCRETAS = 16, N_REGISTROS = 16, N_ENTRADAS = 8 };
uint16_t bobinas[N_BOBINAS];        // FC 1, 5, 15      one bit each, stored as 0 or 1
uint16_t discretas[N_DISCRETAS];    // FC 2             read-only for the master
uint16_t registros[N_REGISTROS];    // FC 3, 6, 16, 22, 23
uint16_t entradas[N_ENTRADAS];      // FC 4             read-only for the master

// WHAT IS NOT A REGISTER: THE HOOKS --------------------------------------------------------
enum : uint16_t { ARCHIVO = 1, N_REGISTROS_ARCHIVO = 10 };
#if MODBUS_ENABLE_FILE_RECORDS
uint16_t archivo[N_REGISTROS_ARCHIVO];   // the one "file" this slave has
#endif

class Ganchos : public modbus::DeviceHooks {
  public:
    // FC 7 Read Exception Status.  Return eight status bits; their meaning is yours.
    // Here: coils 0..7, bit 0 = coil 0.
    uint8_t exceptionStatus() override {
        uint8_t estado = 0;
        for (uint8_t i = 0; i < 8; ++i) {
            if (bobinas[i]) estado = static_cast<uint8_t>(estado | (1U << i));
        }
        return estado;
    }

    // FC 17 Report Server ID.  Copy an identification of your choice into `data`, never
    // more than `capacity` bytes, and say how many in `length`.
    modbus::Result serverId(uint8_t* data, uint16_t capacity, uint16_t& length) override {
        const uint16_t largo = static_cast<uint16_t>(strlen(NOMBRE_PLACA));
        if (largo > capacity) return modbus::Result::ServerFailure;
        memcpy(data, NOMBRE_PLACA, largo);
        length = largo;
        return modbus::Result::Ok;
    }

    // FC 17 again: the "run indicator" byte.  0xFF = running, 0x00 = stopped.
    uint8_t runIndicator() override { return 0xFF; }

    // FC 24 Read FIFO Queue.  `pointer` is the address the master asked for.  Write up to
    // 31 values and set `count`.  A count above 31 makes the library answer exception 03.
    modbus::Result readFifo(uint16_t pointer, uint16_t* values, uint16_t& count) override {
        if (pointer == 200) {
            for (uint16_t i = 0; i < 4; ++i) values[i] = static_cast<uint16_t>(0x0101 * (i + 1));
            count = 4;
        } else if (pointer == 201) {
            for (uint16_t i = 0; i < 31; ++i) values[i] = static_cast<uint16_t>(i + 1);
            count = 31;
        } else if (pointer == 202) {
            count = 32;                                   // a queue too long to report
        } else {
            return modbus::Result::IllegalAddress;        // exception 02
        }
        return modbus::Result::Ok;
    }

#if MODBUS_ENABLE_FILE_RECORDS
    // FC 20 Read File Record.  Copy `length` words of `file`, starting at `record`.
    modbus::Result readFile(uint16_t file, uint16_t record, uint16_t length,
                            uint16_t* values) override {
        if (file != ARCHIVO || record + length > N_REGISTROS_ARCHIVO) {
            return modbus::Result::IllegalAddress;        // exception 02
        }
        memcpy(values, archivo + record, length * sizeof(uint16_t));
        return modbus::Result::Ok;
    }

    // FC 21 Write File Record.  The opposite direction; the library has already checked
    // the whole request before calling this.
    modbus::Result writeFile(uint16_t file, uint16_t record, uint16_t length,
                             const uint16_t* values) override {
        if (file != ARCHIVO || record + length > N_REGISTROS_ARCHIVO) {
            return modbus::Result::IllegalAddress;
        }
        memcpy(archivo + record, values, length * sizeof(uint16_t));
        return modbus::Result::Ok;
    }
#endif

#if MODBUS_ENABLE_DEVICE_ID
    // FC 43/14 Read Device Identification.  Return the text of object `id`, or nullptr
    // when this device does not have it.  Objects 0, 1 and 2 are mandatory.
    const char* deviceId(uint8_t id) override {
        if (id == 0) return NOMBRE_FABRICANTE;            // VendorName
        if (id == 1) return NOMBRE_PLACA;                 // ProductCode
        if (id == 2) return VERSION_LIBRERIA;             // MajorMinorRevision
        return nullptr;
    }

    // 0x81 = "basic": only the three mandatory objects, read as a stream or one by one.
    uint8_t deviceIdConformity() override { return 0x81; }
#endif
};

// THE PIECES -----------------------------------------------------------------------------
Ganchos ganchos;
modbus::RtuPort puerto(MB_SERIAL, -1, modbus::DePolarity::ActiveHigh, MB_BAUD);
modbus::RegisterBank::Block bloques[4];
modbus::RegisterBank banco(bloques);
modbus::Server esclavo(puerto, banco, MB_UNIT, &ganchos);   // nullptr here = no hooks

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);

    // The fixed contents described at the top.
    for (uint16_t i = 0; i < N_DISCRETAS; ++i) {
        discretas[i] = ((i < 8 ? 0xA5 : 0x3C) >> (i % 8)) & 1;
    }
    for (uint16_t i = 0; i < N_ENTRADAS; ++i) entradas[i] = static_cast<uint16_t>(0x1000 + i);

    // Hand over the arrays, one block per area.
    banco.addCoils(0, bobinas, N_BOBINAS);
    banco.addDiscretes(0, discretas, N_DISCRETAS);
    banco.addHolding(0, registros, N_REGISTROS);
    banco.addInputs(0, entradas, N_ENTRADAS);

#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1);    // the UART is the sketch's job here
#endif
    esclavo.begin();
}

void loop() {
    esclavo.task();                                     // all of Modbus happens in here

    digitalWrite(LED_BUILTIN, bobinas[0] ? HIGH : LOW); // your program: use what was written
}
