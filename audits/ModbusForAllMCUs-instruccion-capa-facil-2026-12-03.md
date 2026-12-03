# Modbus for All MCUs — Instrucción: variables con nombre, `modbus::Coil` y capa fácil

- **Fecha:** 2026-12-03
- **Estado:** **aprobado por el propietario.** Incluye dos cambios de API pública autorizados (clase `modbus::Coil` y cabecera `ModbusEasy.h`); el editor puede implementarlos.
- **Revisión 2:** el propietario aprobó después la decisión 2 (`modbus::Coil`). Se agregó la Parte C y se ajustó el patrón de la Parte A.
- **Destinatario:** agente editor/mantenedor. El auditor no modifica código fuente.
- **Antecedentes:** `audits/ModbusForAllMCUs-mejoras-y-simplificacion-2026-12-03.md`, `…-referencia-simplemodbusng-2026-12-03.md`, `…-contraste-variables-nombradas-2026-12-03.md`.
- **Prototipo de referencia:** `audits/prototipo-ModbusEasy.h`. Sirve para ver la idea y los costos; **no copiarlo tal cual**: tiene defectos conocidos, listados en §3.4.

## 1. Qué aprobó el propietario y qué no

| Decisión | Estado |
|---|---|
| 1. `enum` + `namespace` + referencias como estilo oficial de los ejemplos | **Aprobada** → Parte A |
| 4. Capa fácil: esclavo RTU en un objeto y maestro RTU por tabla | **Aprobada** → Parte B |
| 2. Envoltorio `Coil` con semántica `bool` | **Aprobada** → Parte C. Los coils con nombre se declaran como `modbus::Coil` |
| 3. `HoldingRef` / `CoilRef` enlazadas al banco | No aprobada. No implementar |
| Lecturas sueltas bloqueantes en el maestro fácil | No aprobada. No implementar |
| Ajustes S-2 a S-6 de la API actual, textos de error en flash (F-1), coils en bits (F-2) | Pendientes de decisión. No implementar |

Nombres de clase: el propietario no indicó otros, así que se usan `ModbusRtuSlave` y `ModbusRtuMaster` (el maestro por tabla; en el prototipo se llama `ModbusRtuPoller`). Si el propietario los cambia, es un renombrado.

Regla general: nada de lo existente cambia de comportamiento. Quien no incluya la cabecera nueva no paga nada en RAM ni en flash.

---

## 2. Parte A — Variables con nombre en los ejemplos

Solo ejemplos y documentación. No toca `src/`.

### A-1. Patrón obligatorio en los ejemplos de servidor

```cpp
// One name per register.  The first name of each area is address 0.
namespace HR   { enum : uint16_t { AnalogIn, Seconds, Setpoint, Count }; }
namespace COIL { enum : uint16_t { Led, Alarm, Count }; }

// The registers are plain arrays that belong to the sketch.
uint16_t holdingValues[HR::Count];
uint16_t coilValues[COIL::Count];

// Named variables: each one IS the register (same memory, no copy).
// Declare them after the arrays.
uint16_t& analogIn = holdingValues[HR::AnalogIn];
uint16_t& setpoint = holdingValues[HR::Setpoint];
modbus::Coil led(coilValues[COIL::Led]);        // behaves like a bool
modbus::Coil alarm(coilValues[COIL::Alarm]);

void loop() {
    server.task();
    analogIn = analogRead(A0);              // sketch -> master
    alarm    = analogIn > setpoint;         // true/false, stored as 1/0
    digitalWrite(LED_BUILTIN, led ? HIGH : LOW);   // master -> sketch
}
```

Costo medido en Arduino Uno frente a usar índices numéricos: 0 B por cada referencia a un holding register y 2 B de RAM por cada `modbus::Coil` (Parte C).

- **Aplicar en:** `RtuServer`, `AsciiServer`, `TcpServer`, `TlsServer`, `RtuServerOnWrite`. Con esto se cierra también J-1 (el `loop()` de los servidores deja de ser solo `task()`).
- **Bloques con dirección inicial distinta de 0:** mostrarlo en un ejemplo y decir que el nombre es la posición dentro del bloque, y la dirección Modbus es `inicio + nombre`.
- **`StaticBank`:** no expone su almacenamiento, así que las referencias no sirven con él. Decirlo en `docs/API.md`.

### A-2. Ejemplo con `onWrite` y salida física

Reescribir `RtuServerOnWrite` (cierra J-2 y J-3):

- Un registro que escribe el sketch y otro, de consigna, que escribe el maestro y dispara `onWrite`. No mezclar los dos papeles en el mismo registro.
- Un coil que maneja una salida, actualizada **solo** desde `onWrite`, no también desde el `loop()`.
- Comprobación de rango, porque una escritura múltiple avisa una vez con el rango completo:

```cpp
if (area == modbus::Area::Coil &&
    address <= COIL::Led && address + count > COIL::Led) {
    digitalWrite(LED_BUILTIN, led ? HIGH : LOW);
}
```

- Un comentario breve de seguridad: una salida que puede causar daño no debe depender solo de lo que escriba el maestro; para rechazar una escritura está `WriteValidator`.

### A-3. Resto de los ejemplos y documentación

- En `RtuServerOnWrite` y en los ejemplos fáciles, los coils con nombre son `modbus::Coil`.
- Los ejemplos de cliente nombran con constantes el esclavo y las direcciones que consultan.
- Usar `server.begin(baud, config)` y `client.begin(baud, config)`, que ya existen, en vez de `Serial.begin` más `begin()`. La velocidad queda escrita una sola vez. En ESP32, donde hacen falta los pines, se mantiene `Serial1.begin(...)` y se comenta por qué.
- Cerrar J-4 a J-7 del informe de mejoras (cabecera de `TcpServer`, reconexión de `TcpClient`, comprobar el retorno de `begin()`, fragmento de cliente del README).
- `docs/API.md` y `docs/es/API.md`: sección "Named registers" con el patrón, la regla de declarar las referencias después de los arreglos, y la aclaración de que las direcciones son base 0.

### Cierre de la Parte A

- `build_examples.sh` completo y `avr_budget.sh` OK.
- Ningún ejemplo de servidor con el `loop()` reducido a `task()`.
- RAM de `RtuServer` en Uno publicada antes y después en `docs/AVR.md`.

---

## 3. Parte B — Capa fácil

### 3.1. Estructura

| Pieza | Dónde | Qué es |
|---|---|---|
| `modbus::PollTable` | `src/modbus/services/` | La lógica de la tabla de sondeo. Trabaja sobre un `modbus::Client&` y un reloj. No depende de Arduino, para poder probarla en host con un puerto falso |
| `ModbusRtuSlave` | `src/ModbusEasy.h` | `RegisterBank` + `RtuPort` + `Server` en un objeto |
| `ModbusRtuMaster` | `src/ModbusEasy.h` | `RtuPort` + `Client` + `PollTable` en un objeto |

`ModbusEasy.h` se agrega a `includes=` de `library.properties` y a `headers` de `library.json`. Las dos clases van fuera del espacio de nombres `modbus`, para que un principiante escriba `ModbusRtuSlave` sin prefijo.

### 3.2. `ModbusRtuSlave`

```cpp
ModbusRtuSlave(HardwareSerial& serial, uint8_t id, int16_t dePin = -1);
ModbusRtuSlave(Stream& stream, uint8_t id, uint32_t baud, int16_t dePin = -1);  // port opened by the sketch

bool holding(uint16_t first, uint16_t* values, uint16_t count);
bool coils(uint16_t first, uint16_t* values, uint16_t count);
bool inputs(uint16_t first, uint16_t* values, uint16_t count);      // read-only for the master
bool discretes(uint16_t first, uint16_t* values, uint16_t count);   // read-only for the master

bool begin(uint32_t baud = 9600, uint8_t config = SERIAL_8E1);
bool begin(uint32_t baud, uint8_t config, int8_t rxPin, int8_t txPin);  // ESP32 only
bool begin();                                                           // Stream constructor

void task();
uint16_t errorCount() const;        // CRC + framing errors seen on the port
void onWrite(modbus::Server::WriteCallback callback, void* context = nullptr);  // if MODBUS_ENABLE_ON_WRITE

modbus::Server& server();           // full API when needed
modbus::RegisterBank& bank();
```

- Cantidad de bloques por macro `MODBUS_EASY_BLOCKS` (4 por defecto). Las funciones de registro devuelven `false` si no queda lugar.
- `begin()` devuelve `false` con dirección 0 o mayor que 247, igual que `Server::begin()`.
- `dePin = -1` significa sin pin DE.

### 3.3. `ModbusRtuMaster` y `modbus::PollTable`

```cpp
ModbusRtuMaster(HardwareSerial& serial, int16_t dePin = -1, uint16_t timeoutMs = 1000);
bool begin(uint32_t baud = 9600, uint8_t config = SERIAL_8E1);   // + ESP32 and Stream variants as in the slave

// Each call adds one line to the table and returns its index, or -1 if the table is full.
int8_t readHolding  (uint8_t id, uint16_t address, uint16_t count, uint16_t* values, uint16_t everyMs);
int8_t readInputs   (uint8_t id, uint16_t address, uint16_t count, uint16_t* values, uint16_t everyMs);
int8_t readCoils    (uint8_t id, uint16_t address, uint16_t count, bool* values, uint16_t everyMs);
int8_t readDiscretes(uint8_t id, uint16_t address, uint16_t count, bool* values, uint16_t everyMs);
int8_t writeHolding (uint8_t id, uint16_t address, uint16_t count, const uint16_t* values, uint16_t everyMs);
int8_t writeCoils   (uint8_t id, uint16_t address, uint16_t count, const bool* values, uint16_t everyMs);

void task();                          // never blocks
bool request(int8_t entry);           // run this line once as soon as the bus is free

bool ok(int8_t entry) const;          // last exchange of this line succeeded
uint8_t fails(int8_t entry) const;    // consecutive failures, 0 = healthy
modbus::Result lastResult(int8_t entry) const;

modbus::Client& client();             // asynchronous API when needed
```

Comportamiento requerido:

| Regla | Detalle |
|---|---|
| Una transacción a la vez | La siguiente línea no sale hasta que la anterior terminó (respuesta, excepción o timeout) |
| Reparto justo | Recorrido rotatorio: una línea con intervalo corto no deja sin turno a las demás |
| `everyMs = 0` | Línea a pedido: solo se ejecuta con `request(entry)`. Es la forma de escribir "cuando cambia" |
| Estado por línea | `ok()` es falso hasta la primera respuesta correcta y después de cualquier fallo. `fails()` cuenta fallos seguidos y vuelve a 0 con el primer éxito |
| Esclavo que no responde | Tras 3 fallos seguidos (`MODBUS_EASY_SLOW_AFTER`) esa línea se consulta como mucho cada 5 s (`MODBUS_EASY_SLOW_MS`) hasta que responda. **Nunca se deja de consultar del todo** |
| Bus ocupado no es fallo | Si `Client` rechaza la petición con `Busy` (por ejemplo, durante los 100 ms posteriores a un broadcast), la línea se reintenta en la próxima `task()` sin contar fallo |
| Broadcast | Con `id = 0` solo se aceptan escrituras; no hay respuesta, y `ok()` pasa a verdadero al enviarse |
| Reloj | Todas las comparaciones de tiempo deben funcionar cuando `millis()` da la vuelta |
| Datos | Los arreglos se actualizan dentro de `task()`. Deben ser globales o estáticos (misma regla de vida útil que el `Client`) |
| Tamaño | Líneas por macro `MODBUS_EASY_POLLS` (4 por defecto). Intervalo máximo 65535 ms |

### 3.4. Defectos del prototipo que no deben pasar a la implementación

1. Cuenta como fallo del esclavo un rechazo por bus ocupado.
2. En un broadcast el aviso de fin llega **dentro** de la llamada a `Client`; el prototipo marca "ocupado" después de la llamada y quedaría esperando para siempre. Hay que marcar el estado antes de llamar.
3. No reduce el ritmo de un esclavo caído.
4. Solo maneja holding registers.
5. No tiene variante para ESP32 con pines ni para `Stream`.
6. No fue ejecutado: solo se comprobó que compila.

### 3.5. Lo que no debe cambiar

- Ningún comportamiento de `Server`, `Client`, `RtuPort` ni `RegisterBank`.
- RAM y flash de los ejemplos existentes que no incluyen `ModbusEasy.h`: idénticos.
- La capa fácil no agrega lógica de protocolo: toda pasa por las clases actuales.

### 3.6. Pruebas

En `test/test_core`, sobre `modbus::PollTable` con puerto falso y reloj controlado. Cada test debe fallar si se quita la regla que cubre:

1. Dos líneas con intervalos distintos se ejecutan con la cadencia pedida.
2. Nunca hay dos peticiones en vuelo.
3. Con una línea muy rápida y otra lenta, la lenta se atiende.
4. Respuesta correcta: datos en el arreglo, `ok()` verdadero, `fails()` 0.
5. Timeout: `ok()` falso, `fails()` 1, `lastResult()` = `Timeout`; el arreglo conserva el valor anterior.
6. Excepción del esclavo: `lastResult()` = `ExceptionReceived`.
7. Tres timeouts seguidos: la línea pasa al ritmo lento; el primer éxito la devuelve al normal.
8. Otra línea del mismo maestro sigue a su ritmo mientras una está caída.
9. Rechazo `Busy`: no cuenta fallo y se reintenta.
10. Escritura broadcast: se envía una vez, no espera respuesta, no bloquea la tabla y respeta la espera posterior.
11. Lectura con `id = 0`: se rechaza al agregarla (devuelve -1).
12. Tabla llena: devuelve -1.
13. Línea a pedido: no sale sola; sale una vez con `request()`.
14. Paso de `millis()` por el máximo: la cadencia no se altera.
15. Coils y entradas discretas: lectura a `bool[]` y escritura desde `bool[]`.

Para `ModbusRtuSlave`, en `test/test_rtu` con el flujo falso: registro de las cuatro áreas, lectura y escritura por el maestro, rechazo de escritura en entradas, quinto bloque rechazado, `begin()` falso con dirección 0.

### 3.7. Ejemplos nuevos

| Ejemplo | Contenido |
|---|---|
| `EasyRtuSlave` | Esclavo con registros con nombre (Parte A), una entrada analógica y un LED. Objetivo: unas 20 líneas de código |
| `EasyRtuMaster` | Maestro que lee un bloque de un esclavo, escribe un registro a pedido y enciende el LED si el esclavo no responde |

Los dos deben funcionar uno contra el otro tal como están, con dos placas y dos módulos RS-485. Agregarlos a `scripts/build_examples.sh` para Uno, Blue Pill y ESP32.

### 3.8. Memoria

Referencia medida con el prototipo en Arduino Uno: esclavo 692 B (`RtuServer` 676 B), maestro con 4 líneas 1070 B (`RtuClient` 984 B), 16 B por línea de la tabla.

- Publicar en `docs/AVR.md` y su traducción la RAM y el flash de los dos ejemplos nuevos, y el costo por bloque y por línea.
- Si el esclavo fácil supera en más de 24 B a `RtuServer`, o una línea de la tabla supera los 20 B, informar al propietario antes de cerrar.
- `avr_budget.sh` debe seguir pasando; agregar los dos ejemplos nuevos al presupuesto.

### 3.9. Documentación

| Archivo | Qué agregar |
|---|---|
| `README.md` y `README.es.md` | La capa fácil como primer ejemplo de la página; la API actual pasa a "uso avanzado" |
| `docs/API.md` y `docs/es/API.md` | Sección "Easy layer": las dos clases, la tabla de reglas de §3.3, las macros y cuándo conviene pasar a la API completa |
| `docs/AVR.md` y traducción | Mediciones de §3.8 |
| `examples/README.md` | Los dos ejemplos nuevos y el cableado entre dos placas |
| `CHANGELOG.md` y `CHANGELOG.es.md` | Entrada en "Added" |
| `ACKNOWLEDGMENTS.md` | Ya menciona a SimpleModbusNG como origen de la idea; no copiar código de ese proyecto (GPL-3.0) |
| `keywords.txt` | Crear el archivo con los nombres de la capa fácil y de la API principal |

Comentarios: cada método público de `ModbusEasy.h` y de `PollTable` con su comentario `/** … */` en inglés.

### Cierre de la Parte B

Los tests de §3.6, la suite completa (`pio test -e native`, `-e native-transport`), compilación estricta, `avr_budget.sh`, `interop_test.sh` y `build_examples.sh`. Los ejemplos anteriores con tamaños idénticos a los de antes del cambio.

---

## 4. Parte C — `modbus::Coil`

Una clase mínima para que un coil del arreglo del sketch se use como `bool`. No consulta el banco ni necesita enlazarse después: se ata a su elemento al declararla, así que no puede quedar sin enlazar.

Definición de referencia. Compila con `-Wall -Wextra -Werror` y para Arduino Uno; el comportamiento se comprobó en host:

```cpp
namespace modbus {
/** A coil (or discrete input) of the sketch's own array, used as a bool. */
class Coil {
  public:
    explicit constexpr Coil(uint16_t& storage) : raw_(storage) {}
    operator bool() const { return raw_ != 0; }
    Coil& operator=(bool value) { raw_ = value ? 1 : 0; return *this; }
    Coil& operator=(const Coil& other) { raw_ = other.raw_ ? 1 : 0; return *this; }
  private:
    uint16_t& raw_;
};
}
```

- **Dónde:** cabecera nueva `src/modbus/core/Coil.h`, incluida desde `modbus/Modbus.h`. No depende de Arduino.
- **La asignación entre dos `Coil` es obligatoria.** Sin ella `alarm = led;` no compila, porque una clase con un miembro referencia no tiene asignación por copia.
- **Sirve también para entradas discretas** (el sketch las escribe, el maestro las lee).
- **No hay clase equivalente para holding registers:** se usa `uint16_t&`, que no cuesta nada. No implementar `HoldingRef`.
- **Límite a documentar:** solo funciona con arreglos del sketch, no con `StaticBank`. Debe declararse después del arreglo.

Costo medido en Arduino Uno: **2 B de RAM por cada `Coil`** (servidor con 3 registros y 2 coils: 680 → 684 B de RAM y 10802 → 10826 B de flash). Si no se usa, no cuesta nada.

Pruebas, en `test/test_core`:

1. Un valor distinto de 0 o 1 en el arreglo se lee como `true`.
2. Asignar `true` / `false` deja exactamente 1 / 0 en el arreglo.
3. `a = b` copia el valor y deja a cada uno atado a su propio elemento.
4. Un FC05 del maestro cambia lo que lee el `Coil`, y lo que el sketch asigna al `Coil` es lo que devuelve un FC01.

Documentación: `docs/API.md` y traducción (junto a "Named registers"), `keywords.txt`, `CHANGELOG`, y la medición en `docs/AVR.md`.

---

## 5. Orden de trabajo

1. Parte C (`modbus::Coil`), porque los ejemplos de la Parte A la usan.
2. Parte A completa.
3. `modbus::PollTable` con sus tests.
4. `ModbusEasy.h` con las dos clases y sus tests.
5. Ejemplos nuevos, mediciones y documentación.

Un commit por paso, con la referencia a esta instrucción. Al terminar, el auditor verifica por ejecución, como en las rondas anteriores.

## 6. Siguen pendientes de decisión del propietario

- Nombres definitivos de las clases, si no son los de esta instrucción.
- Ajustes S-2 a S-6, textos de error en flash, coils en bits, ayuda para `float` y 32 bits.
- Nombre y año del titular en `LICENSE.txt`.
