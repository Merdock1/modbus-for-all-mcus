// Battery: Nano slave on SoftwareSerial D2/D3, hardware UART only for onWrite marker.
#include <Arduino.h>
#include <SoftwareSerial.h>
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>

#define MB_RX 2
#define MB_TX 3

SoftwareSerial bus(MB_RX, MB_TX);
uint16_t hr[8], ir[4], coils[8], di[4];
modbus::RegisterBank::Block blocks[4];
modbus::RegisterBank bank(blocks, 4);
modbus::RtuPort port(bus, -1, modbus::DePolarity::ActiveHigh, 9600);
modbus::Server server(port, bank, 1);
volatile uint16_t wev = 0;

void setup() {
    for (uint8_t i = 0; i < 8; i++) hr[i] = static_cast<uint16_t>(0x3000 + i);
    for (uint8_t i = 0; i < 4; i++) ir[i] = static_cast<uint16_t>(0x4000 + i);
    for (uint8_t i = 0; i < 8; i++) coils[i] = 0;
    for (uint8_t i = 0; i < 4; i++) di[i] = 1;
    bank.addHolding(0, hr, 8);
    bank.addInputs(0, ir, 4);
    bank.addCoils(0, coils, 8);
    bank.addDiscretes(0, di, 4);
#if MODBUS_ENABLE_ON_WRITE
    server.onWrite([](void*, modbus::Area, uint16_t, uint16_t) { ++wev; });
#endif
    bus.begin(9600);
    server.begin();
}

void loop() {
    server.task();
    // Service the onWrite counter into a holding register, owner-side.
    bank.update(modbus::holding(7), wev);
}
