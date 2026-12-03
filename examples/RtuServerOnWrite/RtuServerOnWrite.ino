/*
 * RtuServerOnWrite - RTU server that reacts once to a master write.
 *
 * What it does:
 *   Exposes two holding registers (HR0/HR1) and one coil.
 *   HR0 is the sketch's analog input, HR1 a seconds counter and coil 0 an LED.
 *   When the master writes HR0, onWrite() runs once after the response, so the
 *   sketch can save a setpoint or trigger an action without polling values.
 *
 * Wiring (MAX485):
 *   MCU TX -> DI, RX -> RO, DE/RE -> GPIO (MB_DE_PIN), A/B -> bus.
 *   With a module that controls direction automatically, leave MB_DE_PIN = -1.
 *   All bus devices share GND and 120 ohm termination.
 *
 * USER SETTINGS: MB_SERIAL, MB_BAUD, MB_UNIT, MB_DE_PIN and LED_PIN.
 *
 * Cost: on an Uno, onWrite adds 4 B RAM and about 230 B flash versus
 * MODBUS_ENABLE_ON_WRITE=0.  Disable it in build_flags if not needed.
 */
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>

#if defined(ESP32)
  #define MB_SERIAL Serial1
  #define MB_RX 16
  #define MB_TX 17
#elif defined(ARDUINO_ARCH_STM32)
  #define MB_SERIAL Serial1
#else
  #define MB_SERIAL Serial
#endif

// USER SETTINGS: edit the following values
#define MB_BAUD 9600
#define MB_UNIT 1
// -1 = no DE pin (auto-direction RS-485 module, only TX/RX/VCC/GND).
//  n = GPIO wired to DE and /RE together (MAX485 and similar).
#define MB_DE_PIN -1
#define LED_PIN LED_BUILTIN

uint16_t holdingValues[2] = {0, 0};
uint16_t coilValues[1] = {0};
modbus::RegisterBank::Block blocks[2];
modbus::RegisterBank bank(blocks, 2);
modbus::RtuPort port(MB_SERIAL, MB_DE_PIN, true, MB_BAUD);
modbus::Server server(port, bank, MB_UNIT);

// Runs once per accepted master write, after the Modbus response was sent.
// It may read or modify the bank; keep it short because it blocks task().
void onMasterWrite(void* context, modbus::Area area, uint16_t address,
                   uint16_t count) {
    (void)context;
    (void)count;
    if (area == modbus::Area::Holding && address == 0) {
        // The value is already saved in holdingValues[0] here.
        // Example: EEPROM.put(0, holdingValues[0]);  // one write, not a poll
        digitalWrite(LED_PIN, holdingValues[0] ? HIGH : LOW);
    }
}

void setup() {
    pinMode(LED_PIN, OUTPUT);
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1);
#endif
    // The register arrays belong to the sketch and are the live map.
    bank.addBlock(modbus::Area::Holding, 0, holdingValues, 2);
    bank.addBlock(modbus::Area::Coil, 0, coilValues, 1);
    server.onWrite(&onMasterWrite);
    // Nothing is answered until begin() succeeds.
    server.begin();
}

void loop() {
    // 1) Serve Modbus on every pass; never leave a delay() here.
    server.task();

    // 2) Sketch -> master: update HR0 (analog) and HR1 (seconds counter).
    static uint32_t lastUpdate = 0;
    if (millis() - lastUpdate >= 1000) {
        lastUpdate = millis();
        holdingValues[0] = static_cast<uint16_t>(analogRead(A0));
        holdingValues[1]++;
    }

    // 3) Master -> sketch: coil 0 is written by FC05/FC0F.
    digitalWrite(LED_PIN, coilValues[0] ? HIGH : LOW);
}
