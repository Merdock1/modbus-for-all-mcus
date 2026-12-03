#pragma once
/**
 * Single include for the serial-line case.
 *
 * Brings the core, the services and the two serial transports (RTU and ASCII),
 * so a sketch that talks over a UART needs only this header.  TCP and TLS are
 * deliberately excluded: they pull in the platform WiFi stacks, which only
 * exist on some boards.  Include <modbus/TcpPort.h> or <modbus/TlsPort.h>
 * explicitly when you need them.
 */
#include "modbus/Modbus.h"
#include "modbus/RtuPort.h"
#include "modbus/AsciiPort.h"
