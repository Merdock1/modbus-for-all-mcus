# Modbus for All MCUs — Revisión de los ejemplos (observaciones del propietario)

- **Fecha:** 2026-12-03
- **Código revisado:** `examples/` y `src/` del árbol de trabajo posterior a `5.0.0-beta.2`.
- **Origen:** cuatro observaciones del propietario al leer los ejemplos. El auditor las comprobó contra el código.
- **Destinatario:** agente editor/mantenedor. El auditor no modifica código fuente.

Criterio del propietario que aplica aquí: la librería es para personas; los ejemplos tienen que ser claros, fáciles y documentados. Un ejemplo que solo llama a `task()` no enseña a usar la librería.

## 1. Resultado por observación

| # | Observación del propietario | Veredicto | Evidencia |
|---|---|---|---|
| 1 | El pin DE debe ser opcional | **Ya es opcional en el código, pero los ejemplos no lo explican** | `RtuPort(stream, dePin = -1, …)`; todo el manejo está bajo `if (dePin_ >= 0)`. Los ejemplos usan `#define MB_DE_PIN -1` sin decir qué significa, y la cabecera de `RtuServer.ino` describe el cableado "DE/RE -> GPIO (MB_DE_PIN)" como si fuera obligatorio |
| 2 | No se ve cómo cambiar los valores de HR o coils | **Correcto: ningún ejemplo lo muestra** | En `RtuServer.ino` el `loop()` es solo `server.task();`. Los registros son los arreglos del sketch (`holdingValues[]`, `coilValues[]`) y se leen o escriben directamente, pero eso no está dicho en ningún lado |
| 3 | Hay `delay()` y es bloqueante | **Correcto en los ejemplos de cliente; la librería no usa `delay()`** | `delay(100)` en el `loop()` de `RtuClient`, `AsciiClient`, `TcpClient` y `TlsClient`. Detalle en §2 |
| 4 | No hay comentarios en `setup()` ni en `loop()` | **Correcto** | Entre 2 y 6 líneas de comentario `//` por ejemplo, casi todas fuera de `setup()`/`loop()`. En `RtuServer.ino` hay una sola dentro de `setup()` y ninguna en `loop()` |

## 2. Sobre `delay()` y el bloqueo

**En los ejemplos de cliente** el patrón actual es:

```cpp
void loop() {
    client.readHolding(MB_SLAVE, 0, 1, &value);
    client.task();
    delay(100);
}
```

Problemas, además del bloqueo en sí:

- `client.task()` se ejecuta una vez cada 100 ms, así que la respuesta se procesa con hasta 100 ms de retraso y cualquier otra tarea del sketch queda detenida ese tiempo.
- Se pide una lectura en cada vuelta sin mirar el resultado. Si la anterior sigue pendiente, la llamada devuelve `false` (`Busy`) y el ejemplo lo ignora.
- No se usa callback ni `lastError()`, así que el ejemplo no enseña a saber si la lectura salió bien.
- En un servidor, un `delay()` del usuario en el `loop()` retrasa las respuestas y puede hacer que el maestro dé timeout.

Los `delay(200)` de `setup()` mientras conecta el WiFi son aceptables: ocurren una vez, antes de empezar.

**En la librería** no hay ninguna llamada a `delay()`. Sí hay tres esperas cortas al transmitir por línea serie, que conviene documentar para que nadie se sorprenda:

| Espera | Dónde | Duración |
|---|---|---|
| Silencio t3.5 antes de transmitir | `RtuPort::send` | hasta ≈4 ms a 9600 bps; 1,75 ms por encima de 19200 bps |
| Margen del pin DE | `RtuPort::send`, `AsciiPort::send` | 50 µs antes y 50 µs después, solo si se usa pin DE |
| `Serial.flush()` hasta que sale la trama completa | `RtuPort::send`, `AsciiPort::send` | proporcional al tamaño: una respuesta típica de 8 bytes ≈ 9 ms a 9600 bps; la trama RTU máxima (256 bytes) ≈ 293 ms a 9600 bps y ≈ 24 ms a 115200 bps |

La tercera es la que importa: durante ese tiempo `task()` no retorna. Es el hallazgo M3 de la primera auditoría, que sigue abierto en esa parte. Con el pin DE es inevitable esperar al último bit para soltar la línea; sin pin DE (`-1`) se podría no bloquear. No se pide cambiarlo ahora, sí documentarlo.

## 3. Cambios pedidos

### E-1 — Explicar el pin DE en todos los ejemplos serie
- **Archivos:** `RtuServer`, `RtuClient`, `AsciiServer`, `AsciiClient`, `Gateway*` con puerto serie, `Aggregator`, `examples/README.md`, `docs/PLATFORMS.md` y traducciones.
- **Cambio:** junto al valor, un comentario que diga las dos opciones: `-1` = sin pin DE (módulos RS-485 con control automático de dirección, solo TX/RX); `n` = GPIO conectado a DE y /RE (MAX485 y similares). Corregir el texto de cableado de las cabeceras para mostrar las dos variantes. En los ejemplos que hoy escriben `-1` literal (`AsciiClient`, `AsciiServer`, `Gateway*`, `Aggregator`), usar un `#define` con nombre como en `RtuServer`.
- **No cambia código de la librería.**

### E-2 — Mostrar cómo se leen y escriben los registros
- **Archivos:** `RtuServer`, `AsciiServer`, `TcpServer`, `TlsServer`.
- **Cambio:** el `loop()` debe mostrar las dos direcciones con algo visible: el sketch escribe un valor que el maestro lee (por ejemplo una entrada analógica y un contador en HR) y el sketch usa un valor que el maestro escribió (por ejemplo un coil que enciende el LED). Decir en un comentario que los registros son los arreglos del propio sketch. Modelo en §4.
- **Documentar también en `docs/API.md` y traducción** las tres formas de acceder a un valor desde el sketch: el arreglo directamente, `bank.read()` / `bank.update()`, y `StaticBank` (que no expone el arreglo, por lo que ahí solo sirven `read()`/`update()`).
- **Falta en la API, a decidir por el propietario:** no hay un aviso "el maestro escribió este registro". Hoy el sketch tiene que comparar valores en cada vuelta, o usar el `WriteValidator`, que no fue pensado para eso. Un callback `onWrite(area, address, count)` simple resolvería el caso de uso más común en Arduino.

### E-3 — Quitar `delay()` del `loop()` de los ejemplos de cliente
- **Archivos:** `RtuClient`, `AsciiClient`, `TcpClient`, `TlsClient`.
- **Cambio:** `client.task()` en cada vuelta; sondeo periódico con `millis()`; callback que registra si la lectura salió bien; comprobar el valor de retorno de `readHolding()`. Buffers de resultado globales (MF-18). Modelo en §4.
- **Regla para todos los ejemplos:** ningún `delay()` dentro de `loop()`.

### E-4 — Comentar `setup()` y `loop()`
- **Archivos:** los 13 ejemplos.
- **Cambio:** una línea de comentario por paso: qué hace cada llamada de `setup()` y por qué va en ese orden (`Serial.begin` con 8E1, `addBlock`, `begin()`), y qué hace cada bloque de `loop()`. En inglés, como el resto del código (D-7). Sin párrafos largos: el que lee es alguien que está aprendiendo.

### E-5 — Documentar las esperas de transmisión
- **Archivos:** `docs/PROTOCOL.md` o `docs/API.md`, y traducción.
- **Cambio:** incluir la tabla de §2 y la consecuencia práctica: `task()` puede tardar lo que tarda en salir la respuesta.

### Criterio de cierre
- `scripts/build_examples.sh` 19/19 y `scripts/avr_budget.sh` OK.
- Ningún `delay(` dentro de un `loop()` en `examples/`.
- Cada ejemplo de servidor modifica y usa al menos un registro en `loop()`.
- Cada ejemplo serie explica `-1` en el pin DE.

## 4. Modelos propuestos

Los dos compilan para Arduino Uno contra el código actual: servidor 676 B de RAM (4 más que el ejemplo actual), cliente 984 B (5 más). No se probaron en hardware. El editor puede adaptarlos; lo que debe conservarse es lo que enseñan.

### Servidor RTU

```cpp
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>

// ---------------- USER SETTINGS ----------------
#define MB_SERIAL Serial
#define MB_BAUD   9600
#define MB_UNIT   1        // slave address, 1..247
// DE/RE pin of the RS-485 transceiver.
//   -1 : not used. Modules with automatic direction control (only TX/RX/VCC/GND).
//   n  : GPIO wired to DE and /RE together (MAX485 and similar).
#define MB_DE_PIN -1
#define LED_PIN   LED_BUILTIN
// -----------------------------------------------

// The registers are plain arrays that belong to the sketch.
// The master reads and writes these same variables.
uint16_t holdingValues[2] = {0, 0};   // HR0 = analog input, HR1 = seconds counter
uint16_t coilValues[1]    = {0};      // coil 0 = LED

modbus::RegisterBank::Block blocks[2];
modbus::RegisterBank bank(blocks, 2);
modbus::RtuPort port(MB_SERIAL, MB_DE_PIN, true, MB_BAUD);
modbus::Server server(port, bank, MB_UNIT);

void setup() {
    pinMode(LED_PIN, OUTPUT);
    // Modbus RTU default format: 8 data bits, even parity, 1 stop bit.
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1);
    // Publish the arrays: holding registers 0..1 and coil 0.
    bank.addBlock(modbus::Area::Holding, 0, holdingValues, 2);
    bank.addBlock(modbus::Area::Coil, 0, coilValues, 1);
    // Nothing is answered until begin() succeeds.
    server.begin();
}

void loop() {
    // 1) Serve Modbus. Call it on every pass; do not use delay() in loop().
    server.task();

    // 2) Sketch -> master: write the array, the master sees the new value.
    static uint32_t lastUpdate = 0;
    if (millis() - lastUpdate >= 1000) {
        lastUpdate = millis();
        holdingValues[0] = analogRead(A0);
        holdingValues[1]++;
    }

    // 3) Master -> sketch: read the array, it holds what the master wrote.
    digitalWrite(LED_PIN, coilValues[0] ? HIGH : LOW);
}
```

### Cliente RTU

```cpp
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>

#define MB_SERIAL Serial
#define MB_BAUD   9600
#define MB_SLAVE  1
#define MB_DE_PIN -1       // -1 = module without DE pin
#define LED_PIN   LED_BUILTIN
#define POLL_MS   500

modbus::RtuPort port(MB_SERIAL, MB_DE_PIN, true, MB_BAUD);
modbus::Client client(port, millis, 1000);

// Result buffers must outlive the request: keep them global.
uint16_t value = 0;
bool lastOk = false;

// Runs from client.task() when the answer (or the timeout) arrives.
void onRead(void*, modbus::Result result, const modbus::Frame&) {
    lastOk = (result == modbus::Result::Ok);   // value is valid only when Ok
}

void setup() {
    pinMode(LED_PIN, OUTPUT);
    MB_SERIAL.begin(MB_BAUD, SERIAL_8E1);
    client.begin();
}

void loop() {
    // Process answers and timeouts on every pass (no delay()).
    client.task();

    // Start one request every POLL_MS.
    static uint32_t lastPoll = 0;
    if (millis() - lastPoll >= POLL_MS) {
        lastPoll = millis();
        if (!client.readHolding(MB_SLAVE, 0, 1, &value, onRead)) {
            lastOk = false;                    // see client.lastError()
        }
    }
    digitalWrite(LED_PIN, (lastOk && value > 512) ? HIGH : LOW);
}
```

## 5. Relación con decisiones pendientes

Estas observaciones son la misma carencia que el informe integral llamó nivel "fácil" de la API. Los cambios E-1 a E-5 son solo de ejemplos y documentación y se pueden hacer ya. El callback `onWrite` (E-2) y un maestro que espere la respuesta y devuelva el resultado en una sola llamada son cambios de API y siguen esperando decisión del propietario.
