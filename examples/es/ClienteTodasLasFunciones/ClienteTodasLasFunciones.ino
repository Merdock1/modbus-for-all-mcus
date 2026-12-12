/*
 * ClienteTodasLasFunciones -- un maestro RTU que manda todos los códigos de función
 * públicos, una vez.  Versión en inglés: examples/ClientAllFunctions/
 *
 * Par: examples/es/ServidorTodasLasFunciones/.  Grabá ese sketch en otra placa, cableá las
 * dos al mismo par RS-485, y éste recorre toda la tabla contra aquél: un pedido, su
 * respuesta, el pedido siguiente.  docs/es/FUNCTION_CODES.md explica cada función con los
 * bytes del ejemplo impreso en la especificación.
 *
 * VOCABULARIO
 *   maestro = cliente: pregunta.  esclavo = servidor: responde.  Este sketch es el maestro.
 *
 * CÓMO FUNCIONA
 *   `step` dice qué pedido viene.  loop() lo manda cuando no hay nada en viaje; la
 *   librería llama a done() cuando llega la respuesta, una excepción o vence el tiempo;
 *   done() anota el resultado y pasa al paso siguiente.  No hay ningún delay(): loop()
 *   sigue girando mientras la respuesta viene en camino.
 *
 * QUÉ SE VE
 *   Donde hay consola (ESP32; STM32 con USB CDC), una línea por función:
 *       FC03 ok
 *       FC08 exception 1        <- el esclavo se compiló sin esa función
 *   En todas, en LED_BUILTIN después del último paso: fijo = todas las respuestas fueron
 *   las esperadas; parpadeando = al menos un pedido falló.  "Exception 1" (función ilegal)
 *   cuenta como esperada en los grupos opcionales, porque un esclavo con 2 KB de RAM se
 *   compila sin ellos y así lo dice.
 *
 * AJUSTES DEL USUARIO: MB_UNIT (el esclavo), MB_BAUD, y en ESP32 los dos pines.
 *
 * CABLEADO (mínimo)
 *   Módulo RS-485 RO -> RX, DI -> TX, VCC, GND, A/B al bus con el esclavo, 120 ohm en
 *   los dos extremos.  Una placa de 5 V no debe alimentar directo a una de 3,3 V.
 */
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>

// AJUSTES DEL USUARIO: editá los valores siguientes
#ifndef MB_UNIT
  #define MB_UNIT 1            // el esclavo con el que se habla (ServidorTodasLasFunciones usa 1)
#endif
#ifndef MB_BAUD
  #define MB_BAUD 9600
#endif
#define MB_TIMEOUT 500         // ms de espera por cada respuesta

// El puerto serie del bus.
//   Uno, Nano    Serial (pines 0 y 1); desenchufá el módulo para grabar
//   ESP8266      Serial
//   ESP32        Serial1 en los dos pines de abajo (la consola USB sigue funcionando)
//   STM32        Serial1 = PA10/PA9 en una Black Pill
#if defined(ESP32)
  #define MB_SERIAL Serial1
  #ifndef MB_RX
    #define MB_RX 18         // GPIO18 = U1RXD.  En placas con PSRAM (ESP32-CAM, WROVER) GPIO16/17 están ocupados: elegí pines libres
  #endif
  #ifndef MB_TX
    #define MB_TX 17         // GPIO17 = U1TXD
  #endif
#elif defined(ARDUINO_ARCH_STM32)
  #define MB_SERIAL Serial1
#else
  #define MB_SERIAL Serial
#endif
// La consola sólo se puede usar donde no es el mismo puerto que el bus.
#if defined(ESP32) || (defined(ARDUINO_ARCH_STM32) && defined(USBCON) && defined(USBD_USE_CDC))
  #define MB_CONSOLE Serial
#else
  struct NoConsole {                     // sin consola: Serial ya es del bus
      void begin(unsigned long) {}
      void print(const char*) {}
      void print(uint8_t) {}
      void println(uint8_t) {}
      void println(const char*) {}
  };
  static NoConsole MB_CONSOLE;
#endif
#ifndef LED_BUILTIN
  #define LED_BUILTIN 2
#endif

modbus::RtuPort port(MB_SERIAL, -1, modbus::DePolarity::ActiveHigh, MB_BAUD);
modbus::Client client(port, millis, MB_TIMEOUT);

// Donde caen las respuestas.  Chico a propósito: tiene que entrar en una placa de 2 KB de RAM.
uint16_t words[8];
bool bits[16];
uint8_t bytes[70];             // 70 = la respuesta más larga de FC12: 6 bytes de contadores + 64 eventos
uint16_t length = 0;
uint16_t word1 = 0, word2 = 0;
uint8_t byte1 = 0;
const uint16_t toWrite[2] = {0x000A, 0x0102};
const bool bitsToWrite[4] = {true, false, true, true};

// Una fila por paso: el código de función, para el informe, y si la excepción 1
// ("el esclavo no la implementa") es una respuesta aceptable para esa función.
struct Step { uint8_t fc; bool optional; };
const Step steps[] = {
    {1, false}, {2, false}, {3, false}, {4, false}, {5, false}, {6, false}, {15, false},
    {16, false}, {22, false}, {23, false}, {7, true}, {17, true}, {24, true},
    {8, true}, {11, true}, {12, true}, {20, true}, {21, true}, {43, true},
};
const uint8_t stepCount = sizeof(steps) / sizeof(steps[0]);
uint8_t step = 0;
bool waiting = false;
uint8_t failures = 0;

// La librería llama a esto una vez por pedido, con el resultado.
void done(void*, modbus::Result result, const modbus::Frame&) {
    // Una excepción no es un resultado propio: la librería informa ExceptionReceived y
    // guarda el código que mandó el esclavo.  El código 1 es "función ilegal".
    const bool refused = (result == modbus::Result::ExceptionReceived) &&
                         (client.lastExceptionCode() == modbus::Exception::IllegalFunction);
    const bool good = (result == modbus::Result::Ok) || (refused && steps[step].optional);
    MB_CONSOLE.print("FC");
    MB_CONSOLE.print(steps[step].fc);
    if (result == modbus::Result::Ok) MB_CONSOLE.println(" ok");
    else if (refused) MB_CONSOLE.println(" exception 1");
    else MB_CONSOLE.println(" FAILED");
    if (!good) ++failures;
    ++step;
    waiting = false;
}

// Manda el pedido del paso actual.  Verdadero cuando quedó en cola.
bool sendStep() {
    switch (steps[step].fc) {
        case 1:  return client.readCoils(MB_UNIT, 0, 16, bits, done);
        case 2:  return client.readDiscreteInputs(MB_UNIT, 0, 16, bits, done);
        case 3:  return client.readHolding(MB_UNIT, 0, 8, words, done);
        case 4:  return client.readInputRegisters(MB_UNIT, 0, 8, words, done);
        case 5:  return client.writeCoil(MB_UNIT, 3, true, done);
        case 6:  return client.writeSingle(MB_UNIT, 1, 0x0003, done);
        case 15: return client.writeCoils(MB_UNIT, 4, bitsToWrite, 4, done);
        case 16: return client.writeHolding(MB_UNIT, 2, toWrite, 2, done);
        case 22: return client.maskWrite(MB_UNIT, 4, 0x00F2, 0x0025, done);
        case 23: return client.readWriteHolding(MB_UNIT, 0, 6, 6, toWrite, 2, words, done);
        case 7:  return client.readExceptionStatus(MB_UNIT, &byte1, done);
        case 17: return client.reportServerId(MB_UNIT, bytes, sizeof(bytes), &length, done);
        case 24: return client.readFifo(MB_UNIT, 200, words, 8, &word1, done);
        case 8:  return client.diagnostics(MB_UNIT, 0x0000, 0xA537, &word1, done);
        case 11: return client.readCommEventCounter(MB_UNIT, &word1, &word2, done);
        case 12: return client.readCommEventLog(MB_UNIT, bytes, sizeof(bytes), &length, done);
        case 20: return client.readFileRecord(MB_UNIT, 1, 0, 2, words, done);
        case 21: return client.writeFileRecord(MB_UNIT, 1, 0, 2, toWrite, done);
        default: return client.readDeviceId(MB_UNIT, 0x01, 0x00, bytes, sizeof(bytes), &length, done);
    }
}

void setup() {
    MB_CONSOLE.begin(115200);
    pinMode(LED_BUILTIN, OUTPUT);
#if defined(ESP32)
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1, MB_RX, MB_TX);
#else
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1);
#endif
    port.begin();
}

void loop() {
    client.task();                          // recibe las respuestas y llama a done()
    if (step < stepCount) {
        if (!waiting) {
            if (sendStep()) waiting = true;
            else { ++failures; ++step; }    // ni siquiera se pudo encolar
        }
        return;
    }
    // Terminó el recorrido: luz fija = todo como se esperaba, parpadeo = algo falló.
    digitalWrite(LED_BUILTIN, (failures == 0 || (millis() / 250) % 2) ? HIGH : LOW);
}
