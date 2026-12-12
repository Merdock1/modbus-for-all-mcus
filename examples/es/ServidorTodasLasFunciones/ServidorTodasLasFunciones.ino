/*
 * ServidorTodasLasFunciones -- un esclavo que responde a toda la tabla de funciones Modbus.
 *
 * Vocabulario: esclavo = servidor (responde), maestro = cliente (pregunta).
 *
 * Cargalo en una placa, cableá un módulo RS-485, y cualquier maestro Modbus (un programa
 * de PC, un PLC, el ejemplo ClienteTodasLasFunciones) puede probar en él cada código de
 * función público.
 *
 * LA TABLA (MODBUS Application Protocol V1.1b3, sección 5.1)
 *
 *   FC  hex   Nombre                          Qué necesita este sketch
 *   --  ----  ------------------------------  ----------------------------------------
 *    1  0x01  Leer bobinas                    siempre disponible
 *    2  0x02  Leer entradas discretas         siempre disponible
 *    3  0x03  Leer registros holding          siempre disponible
 *    4  0x04  Leer registros de entrada       siempre disponible
 *    5  0x05  Escribir una bobina             siempre disponible
 *    6  0x06  Escribir un registro            siempre disponible
 *    7  0x07  Leer estado de excepción        ganchos (exceptionStatus)
 *    8  0x08  Diagnóstico                     opción de compilación MODBUS_ENABLE_DIAGNOSTICS
 *   11  0x0B  Contador de eventos             opción de compilación MODBUS_ENABLE_DIAGNOSTICS
 *   12  0x0C  Registro de eventos             opción de compilación MODBUS_ENABLE_DIAGNOSTICS
 *   15  0x0F  Escribir varias bobinas         siempre disponible
 *   16  0x10  Escribir varios registros       siempre disponible
 *   17  0x11  Informar ID del servidor        ganchos (serverId, runIndicator)
 *   20  0x14  Leer registro de archivo        opción MODBUS_ENABLE_FILE_RECORDS + ganchos
 *   21  0x15  Escribir registro de archivo    opción MODBUS_ENABLE_FILE_RECORDS + ganchos
 *   22  0x16  Escribir registro con máscara   siempre disponible
 *   23  0x17  Leer/escribir varios registros  siempre disponible
 *   24  0x18  Leer cola FIFO                  ganchos (readFifo)
 *   43  0x2B  Leer identificación             opción MODBUS_ENABLE_DEVICE_ID + ganchos
 *             (subfunción 14; la subfunción 13, CANopen, no está implementada)
 *
 *   "siempre disponible": lo responde el banco de registros, no hay nada que escribir.
 *   "ganchos" (hooks):    la respuesta no es un registro, así que el sketch la da en una
 *                         clase chica (Ganchos, más abajo).  Sin ganchos el esclavo
 *                         responde excepción 01 "función ilegal", y esa es una respuesta
 *                         Modbus válida.
 *   "opción de compilación": viene compilada por defecto en ESP8266, ESP32 y STM32; viene
 *                         APAGADA por defecto en las placas con 2 KB de RAM.
 *
 * EN UN UNO O UN NANO
 *   Por defecto 8, 11, 12, 20, 21 y 43 responden excepción 01.  Todo lo demás funciona.
 *   Para encenderlas, la opción se le da a la COMPILACIÓN, nunca con un #define en el
 *   sketch (la librería se compila aparte y no lo vería; la compilación se detiene con un
 *   error de enlace que nombra la opción).  En docs/es/AVR.md está cómo hacerlo en
 *   PlatformIO, arduino-cli y el IDE de Arduino.  Lo que cuesta cada una en un Uno, medido:
 *
 *     MODBUS_ENABLE_DIAGNOSTICS=1    +962 B de flash   +65 B de RAM
 *     MODBUS_ENABLE_DEVICE_ID=1      +410 B de flash    +0 B de RAM
 *     MODBUS_ENABLE_FILE_RECORDS=1  +1010 B de flash    +0 B de RAM, y unos 440 B más de
 *                                    pila mientras se responde un pedido de archivo
 *
 * LOS DATOS QUE TIENE ESTE ESCLAVO (para saber qué esperar al leerlo)
 *   bobinas              0..15   lectura y escritura, arrancan en 0; la 0 maneja el LED
 *   entradas discretas   0..15   patrón fijo: bytes 0xA5, 0x3C
 *   registros holding    0..15   lectura y escritura, arrancan en 0
 *   registros de entrada 0..7    0x1000 + dirección
 *   FC 7                 las bobinas 0..7 empaquetadas en un byte
 *   FC 17                el nombre de la placa en ASCII, indicador de marcha 0xFF
 *   FC 24                puntero 200: cuatro valores; 201: treinta y uno (el máximo);
 *                        202: una cola que dice tener 32 (excepción 03); otro: excepción 02
 *   FC 20 / 21           archivo 1, registros 0..9; cualquier otro archivo: excepción 02
 *   FC 43/14             objeto 0 fabricante, 1 nombre de placa, 2 versión de la librería
 *
 * CABLEADO (mínimo)
 *   Módulo RS-485: RO -> RX del puerto de abajo, DI -> TX del puerto de abajo, VCC, GND, y
 *   A/B al bus, 120 ohmios en los dos extremos.  9600 baudios, 8 bits, paridad par, 1 stop.
 *   En un Uno o Nano el bus está en D0/D1: desenchufá el módulo para cargar el programa.
 */
#include <Arduino.h>
#include <string.h>
#include <ModbusForAllMCUs.h>
#include <modbus/RtuPort.h>

#ifndef LED_BUILTIN
  #define LED_BUILTIN 2    // algunos cores no nombran el LED de la placa (ESP32 Dev Module: GPIO2)
#endif

// AJUSTES DEL USUARIO -------------------------------------------------------------------
#ifndef MB_UNIT
  #define MB_UNIT 1        // la dirección de este esclavo en el bus, 1..247
#endif
#define MB_BAUD 9600

// El puerto donde está cableado el módulo RS-485, y el nombre que informa esta placa.
//   Uno / Nano   Serial  = D0/D1
//   ESP8266      Serial  = RX0/TX0
//   ESP32        Serial1 en los dos pines de abajo (la consola USB sigue funcionando)
//   STM32        Serial1 = PA10/PA9 en una Black Pill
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
#define NOMBRE_FABRICANTE "ExampleVendor"   // poné acá tu propio nombre
#define VERSION_LIBRERIA "5.0.0-beta.3"

// LAS CUATRO ÁREAS DE DATOS ---------------------------------------------------------------
// Arreglos comunes del sketch.  La librería sólo guarda su dirección: escribir una de estas
// variables ES actualizar lo que lee el maestro, y una escritura del maestro cambia la variable.
enum : uint16_t { N_BOBINAS = 16, N_DISCRETAS = 16, N_REGISTROS = 16, N_ENTRADAS = 8 };
uint16_t bobinas[N_BOBINAS];        // FC 1, 5, 15      un bit cada una, guardado como 0 o 1
uint16_t discretas[N_DISCRETAS];    // FC 2             sólo lectura para el maestro
uint16_t registros[N_REGISTROS];    // FC 3, 6, 16, 22, 23
uint16_t entradas[N_ENTRADAS];      // FC 4             sólo lectura para el maestro

// LO QUE NO ES UN REGISTRO: LOS GANCHOS ----------------------------------------------------
enum : uint16_t { ARCHIVO = 1, N_REGISTROS_ARCHIVO = 10 };
#if MODBUS_ENABLE_FILE_RECORDS
uint16_t archivo[N_REGISTROS_ARCHIVO];   // el único "archivo" que tiene este esclavo
#endif

class Ganchos : public modbus::DeviceHooks {
  public:
    // FC 7 Leer estado de excepción.  Devolvé ocho bits de estado; su significado es tuyo.
    // Acá: las bobinas 0..7, bit 0 = bobina 0.
    uint8_t exceptionStatus() override {
        uint8_t estado = 0;
        for (uint8_t i = 0; i < 8; ++i) {
            if (bobinas[i]) estado = static_cast<uint8_t>(estado | (1U << i));
        }
        return estado;
    }

    // FC 17 Informar ID del servidor.  Copiá en `data` la identificación que elijas, nunca
    // más de `capacity` bytes, y decí cuántos en `length`.
    modbus::Result serverId(uint8_t* data, uint16_t capacity, uint16_t& length) override {
        const uint16_t largo = static_cast<uint16_t>(strlen(NOMBRE_PLACA));
        if (largo > capacity) return modbus::Result::ServerFailure;
        memcpy(data, NOMBRE_PLACA, largo);
        length = largo;
        return modbus::Result::Ok;
    }

    // FC 17 otra vez: el byte "indicador de marcha".  0xFF = en marcha, 0x00 = detenido.
    uint8_t runIndicator() override { return 0xFF; }

    // FC 24 Leer cola FIFO.  `pointer` es la dirección que pidió el maestro.  Escribí hasta
    // 31 valores y poné `count`.  Con más de 31 la librería responde excepción 03.
    modbus::Result readFifo(uint16_t pointer, uint16_t* values, uint16_t& count) override {
        if (pointer == 200) {
            for (uint16_t i = 0; i < 4; ++i) values[i] = static_cast<uint16_t>(0x0101 * (i + 1));
            count = 4;
        } else if (pointer == 201) {
            for (uint16_t i = 0; i < 31; ++i) values[i] = static_cast<uint16_t>(i + 1);
            count = 31;
        } else if (pointer == 202) {
            count = 32;                                   // una cola demasiado larga para informar
        } else {
            return modbus::Result::IllegalAddress;        // excepción 02
        }
        return modbus::Result::Ok;
    }

#if MODBUS_ENABLE_FILE_RECORDS
    // FC 20 Leer registro de archivo.  Copiá `length` palabras de `file`, desde `record`.
    modbus::Result readFile(uint16_t file, uint16_t record, uint16_t length,
                            uint16_t* values) override {
        if (file != ARCHIVO || record + length > N_REGISTROS_ARCHIVO) {
            return modbus::Result::IllegalAddress;        // excepción 02
        }
        memcpy(values, archivo + record, length * sizeof(uint16_t));
        return modbus::Result::Ok;
    }

    // FC 21 Escribir registro de archivo.  El sentido contrario; la librería ya revisó
    // el pedido completo antes de llamar a esto.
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
    // FC 43/14 Leer identificación.  Devolvé el texto del objeto `id`, o nullptr si este
    // equipo no lo tiene.  Los objetos 0, 1 y 2 son obligatorios.
    const char* deviceId(uint8_t id) override {
        if (id == 0) return NOMBRE_FABRICANTE;            // VendorName
        if (id == 1) return NOMBRE_PLACA;                 // ProductCode
        if (id == 2) return VERSION_LIBRERIA;             // MajorMinorRevision
        return nullptr;
    }

    // 0x81 = "básico": sólo los tres objetos obligatorios, leídos en serie o de a uno.
    uint8_t deviceIdConformity() override { return 0x81; }
#endif
};

// LAS PIEZAS -----------------------------------------------------------------------------
Ganchos ganchos;
modbus::RtuPort puerto(MB_SERIAL, -1, modbus::DePolarity::ActiveHigh, MB_BAUD);
modbus::RegisterBank::Block bloques[4];
modbus::RegisterBank banco(bloques);
modbus::Server esclavo(puerto, banco, MB_UNIT, &ganchos);   // nullptr acá = sin ganchos

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);

    // El contenido fijo descrito arriba.
    for (uint16_t i = 0; i < N_DISCRETAS; ++i) {
        discretas[i] = ((i < 8 ? 0xA5 : 0x3C) >> (i % 8)) & 1;
    }
    for (uint16_t i = 0; i < N_ENTRADAS; ++i) entradas[i] = static_cast<uint16_t>(0x1000 + i);

    // Entregar los arreglos, un bloque por área.
    banco.addCoils(0, bobinas, N_BOBINAS);
    banco.addDiscretes(0, discretas, N_DISCRETAS);
    banco.addHolding(0, registros, N_REGISTROS);
    banco.addInputs(0, entradas, N_ENTRADAS);

#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1);    // acá el UART es tarea del sketch
#endif
    esclavo.begin();
}

void loop() {
    esclavo.task();                                     // todo Modbus pasa acá adentro

    digitalWrite(LED_BUILTIN, bobinas[0] ? HIGH : LOW); // tu programa: usar lo que se escribió
}
