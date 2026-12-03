# Modbus for All MCUs — Instrucción: ajustes a la API actual y textos de error en flash

- **Fecha:** 2026-12-03
- **Estado:** **aprobado por el propietario.** Son cambios de API pública autorizados; el editor puede implementarlos.
- **Destinatario:** agente editor/mantenedor. El auditor no modifica código fuente.
- **Antecedente:** `audits/ModbusForAllMCUs-mejoras-y-simplificacion-2026-12-03.md` (S-2 a S-6 y F-1).
- **Relación con otras instrucciones:** es independiente de `…-instruccion-capa-facil-2026-12-03.md`. Puede hacerse antes o después; si se hace antes, la capa fácil y los ejemplos nuevos ya pueden usar estos ajustes.

## 1. Decisiones del propietario registradas

| Tema | Decisión |
|---|---|
| Año del titular en `LICENSE.txt` | **2026.** Ya está así; no hay nada que cambiar |
| Ajustes chicos a la API actual (S-2 a S-6) | **Aprobados** → §2 |
| Textos de error en flash (F-1) | **Aprobado** → §3 |
| Coils empaquetados en bits (F-2) | **Pospuesto.** No implementar. Se reconsidera después de la 5.0 |

Regla común a todo lo que sigue: **ningún sketch existente deja de compilar ni cambia de comportamiento**, con la única excepción descrita en §3. Todo lo que se agrega convive con lo actual.

---

## 2. Ajustes a la API actual

### S-2 — Un solo `#include` para el caso serie

- **Cambio:** `src/ModbusForAllMCUs.h` incluye también `modbus/RtuPort.h` y `modbus/AsciiPort.h`.
- **No tocar `modbus/Modbus.h`:** los tests de host lo incluyen sin Arduino y debe seguir sin depender de él.
- **TCP y TLS no se incluyen** desde la cabecera raíz: arrastran las librerías WiFi y solo existen en algunas placas.
- **Comprobación:** un sketch que hoy incluye las dos cabeceras debe medir lo mismo en RAM y flash incluyendo solo `ModbusForAllMCUs.h`.

### S-3 — Reloj por defecto en Arduino

- **Cambio:** bajo `#if defined(ARDUINO)`, constructores que usan `millis` sin que el usuario lo escriba:

```cpp
explicit Client(Port& port);                    // millis, 1000 ms
Gateway(Port& downstream, Port& upstream);      // millis, 1000 ms
explicit Aggregator(Server& local);             // millis
```

- **No agregar** un constructor `Client(Port&, uint32_t timeoutMs)`: `Client(port, 0)` sería ambiguo con el constructor actual, porque `0` también vale como puntero nulo. El timeout se cambia con `setTimeout()`, que ya existe.
- Los constructores actuales con reloj explícito se conservan; los tests de host los siguen usando.

### S-4 — Polaridad del pin DE con nombre

- **Cambio:** un enumerado y constructores adicionales en `RtuPort` y `AsciiPort`:

```cpp
enum class DePolarity : uint8_t { ActiveHigh, ActiveLow };

RtuPort(Stream& stream, int16_t dePin, DePolarity polarity, uint32_t baud = 9600);
RtuPort(HardwareSerial& stream, int16_t dePin, DePolarity polarity, uint32_t baud = 9600);
```

- `ActiveHigh` equivale al `true` actual (transmite con el pin en alto, que es lo normal en un MAX485).
- Los constructores con `bool` se conservan. Los ejemplos pasan a usar el enumerado, o a omitir el parámetro cuando no hay pin DE.

### S-5 — Atajos para registrar bloques

- **Cambio:** en `RegisterBank`, cuatro funciones en línea que llaman a `addBlock`:

```cpp
bool addHolding  (uint16_t first, uint16_t* values, uint16_t count, BlockAccess access = BlockAccess::ReadWrite);
bool addCoils    (uint16_t first, uint16_t* values, uint16_t count, BlockAccess access = BlockAccess::ReadWrite);
bool addInputs   (uint16_t first, uint16_t* values, uint16_t count);
bool addDiscretes(uint16_t first, uint16_t* values, uint16_t count);
```

- `addBlock` se conserva.

### S-6 — Acceso al almacenamiento de cualquier banco

Al propietario se le describió como "acceso por índice en `StaticBank`". Se especifica en una forma mejor definida, que cumple el mismo fin y además elimina una limitación documentada:

```cpp
/** Storage of a mapped address, or nullptr if it is not mapped. */
uint16_t* RegisterBank::pointer(Address address);
```

- Con esto las variables con nombre y `modbus::Coil` funcionan también con `StaticBank`:

```cpp
uint16_t& setpoint = *bank.pointer(modbus::holding(2));
```

- El puntero sigue siendo válido mientras el bloque exista; documentar que `removeBlock()` y `clear()` lo invalidan.
- Es acceso del dueño: no pasa por `ReadOnly` ni por el validador, igual que `update()`.
- Actualizar en la documentación la frase que dice que las referencias no sirven con `StaticBank`.
- Si el editor encuentra un problema con esta forma, lo informa antes de sustituirla por otra.

### Pruebas de §2

- S-3: en `test/` no hay Arduino, así que se comprueba por compilación de los ejemplos.
- S-4: `test_rtu` y `test_ascii`: con `ActiveHigh` y `ActiveLow` el pin toma el nivel correcto antes y después de transmitir.
- S-5: cada atajo registra en su área; `addInputs` y `addDiscretes` no pueden ser escritos por el maestro.
- S-6: puntero correcto en el primer y último elemento de un bloque, con bloque que no empieza en 0, `nullptr` fuera de rango y en área sin mapear; funciona con `StaticBank`.

---

## 3. F-1 — Textos de error en flash

### Problema medido

En Arduino Uno, usar `modbus::toString()` una vez sube la RAM de 979 a 1315 B, porque las 30 y tantas cadenas se copian a RAM al arrancar.

### Cambio

En AVR las cadenas se guardan en flash y `toString()` devuelve el tipo que `Serial.print` ya sabe leer desde ahí. En el resto de las plataformas no cambia nada.

Forma probada por el auditor (compila para Uno y ESP32, y los archivos de `core/` y `services/` compilan en host con `-Wall -Wextra -Werror`):

```cpp
#if defined(ARDUINO) && defined(__AVR__)
  #include <Arduino.h>
  #define MODBUS_TEXT(s) F(s)
namespace modbus { typedef const __FlashStringHelper* Text; }
#else
  #define MODBUS_TEXT(s) (s)
namespace modbus { typedef const char* Text; }
#endif

inline Text toString(Result r) {
    switch (r) {
        case Result::Ok: return MODBUS_TEXT("ok");
        // ...
    }
}
```

Lo mismo para `toString(Exception)`.

### Resultado medido con esa forma

| Arduino Uno, maestro que imprime el error | RAM | Flash |
|---|---|---|
| Hoy | 1315 B | 11104 B |
| Con textos en flash | **983 B** | 11102 B |
| Mismo sketch sin imprimir errores | 979 B | 10444 B |

Ahorro: 332 B de RAM. El costo de poder imprimir errores baja de 336 B a 4 B.

### Compatibilidad

- **No cambia:** `Serial.println(modbus::toString(result));` funciona igual en todas las placas. Es el uso normal.
- **Cambia, solo en AVR:** guardar el resultado en un `const char*` (por ejemplo para `strcmp` o `sprintf("%s")`) deja de compilar. Quien lo necesite declara `modbus::Text` e imprime con `Serial.print`. Documentarlo en `docs/API.md`, `docs/AVR.md` y en el CHANGELOG como cambio que rompe compatibilidad en AVR.
- En el repositorio no hay hoy ningún uso de `toString()` fuera de su definición, así que nada interno se rompe.
- ESP8266 también guarda las cadenas en RAM, pero ahí la memoria sobra; no extender el cambio sin pedido.

### Pruebas y cierre de §3

- Los tests de host existentes no cambian (en host `Text` sigue siendo `const char*`). Agregar uno que recorra todos los valores de `Result` y de `Exception` y compruebe que ninguno devuelve texto vacío ni nulo, y que un valor desconocido devuelve el texto de "unknown".
- Agregar a `scripts/avr_budget.sh` un programa que imprima `toString()` con un límite de RAM que detecte una regresión (por ejemplo, no más de 16 B sobre el mismo programa sin imprimir).
- Mostrar el uso en un ejemplo que tenga un puerto libre para imprimir: en Uno el `Serial` es el de Modbus, así que conviene hacerlo en un ejemplo de ESP32 o Mega, o con `SoftwareSerial`, y decirlo.
- Publicar la medición en `docs/AVR.md` y su traducción.

---

## 4. Documentación y cierre general

| Archivo | Qué actualizar |
|---|---|
| `docs/API.md` y `docs/es/API.md` | Constructores nuevos, `DePolarity`, atajos de `RegisterBank`, `pointer()`, `modbus::Text` |
| `docs/AVR.md` y traducción | Medición de F-1; confirmación de que S-2 a S-6 no cuestan RAM si no se usan |
| `README.md`, `README.es.md`, `examples/` | Usar un solo `#include`, el reloj por defecto y `DePolarity` o el parámetro omitido |
| `CHANGELOG.md` y `CHANGELOG.es.md` | "Added" para §2; "Changed" con aviso de compatibilidad en AVR para §3 |
| `keywords.txt` | Los nombres nuevos |
| Comentarios | Cada función nueva con su comentario `/** … */` en inglés |

Cierre: suite completa (`pio test -e native`, `-e native-transport`), compilación estricta, `avr_budget.sh`, `interop_test.sh` y `build_examples.sh`. Los ejemplos que no usan lo nuevo deben medir lo mismo que antes. Un commit por ajuste, con su identificador (S-2 … S-6, F-1).

## 5. Pendientes que quedan después de esto

Sin decisión tomada, no implementar:

- Coils empaquetados en bits (pospuesto por el propietario).
- Ayuda para valores de 32 bits y `float`.
- Lecturas sueltas bloqueantes en el maestro fácil.
- Transmisión sin bloqueo, reintentos y calidad de dato fuera de la capa fácil, filtro de funciones en el Gateway, política de desalojo TCP.
- Proyectos grandes: TLS según la especificación de seguridad, ESP-IDF y RTOS, y las pruebas en hardware, que siguen sin hacerse.
