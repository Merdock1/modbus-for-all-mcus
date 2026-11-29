#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>

modbus::RegisterBank bank;
modbus::RtuPort port(Serial, /*dePin=*/-1);
modbus::Server server(port, bank, /*unit=*/1);

void setup() {
    bank.add(modbus::holding(0), 1234);
    bank.add(modbus::coil(0), 0);
    port.begin();
}

void loop() {
    server.task();
}
