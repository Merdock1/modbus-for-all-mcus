# Modbus for All MCUs — Mejoras de funcionalidad, comentarios y simplificación de uso

- **Fecha:** 2026-12-03
- **Código revisado:** árbol de trabajo posterior a `5.0.0-beta.2`, con `Server::onWrite` ya incorporado (el auditor no lee `.git`).
- **Autor:** auditor (Claude). No modifica código fuente.
- **Destinatario:** propietario (decisiones de §6) y agente editor (cambios de §2 a §5).
- **Prototipo de medición:** `audits/prototipo-ModbusEasy.h`. Es una prueba del auditor para medir costos; no es parte de la librería.

## 1. Estado actual

El repositorio está sano y el editor cerró lo pedido en las tres instrucciones anteriores.

| Verificación | Resultado |
|---|---|
| `pio test -e native` + `native-transport` (ASan/UBSan) | 84 + 23 = **107/107** |
| `scripts/avr_budget.sh` | OK, incluida la compilación con `MODBUS_ENABLE_ON_WRITE=0` |
| `scripts/build_examples.sh` | **20/20** (Uno: servidor RTU 676 B, con `onWrite` 680 B, cliente 984 B) |
| Sondas de rondas anteriores | Bloque A sigue cerrado; V-1 (evento de reinicio) y V-3 (segunda trama ASCII) corregidos; V-2 documentado en `docs/API.md` |
| `onWrite` | Implementado según la instrucción; 4 B de RAM en Uno, medido por el editor y coincide con mi compilación (676 → 680 B) |

No se probó nada en hardware real. El prototipo de §4 se compiló pero no se ejecutó.

Lo que sigue son mejoras, no defectos bloqueantes.

## 2. Ejemplos: lo que quedó a medias

| ID | Dónde | Problema | Cambio |
|---|---|---|---|
| J-1 | `RtuServer`, `AsciiServer`, `TcpServer`, `TlsServer` | El `loop()` sigue siendo solo `server.task()`. Solo `RtuServerOnWrite` muestra cómo se leen y escriben registros. Es lo que pedía E-2 y es justo el ejemplo que abre primero un principiante | Agregar al `loop()` las dos direcciones (sketch → maestro y maestro → sketch), como en el modelo del informe de ejemplos |
| J-2 | `RtuServerOnWrite` | El LED lo manejan dos cosas a la vez: `onMasterWrite` lo pone según HR0 y el `loop()` lo pisa en cada vuelta según el coil 0. Además HR0 se sobrescribe cada segundo con `analogRead`, así que "el maestro escribe HR0" no tiene efecto duradero | Usar registros distintos: uno que escribe el sketch y otro, de consigna, que escribe el maestro y dispara `onWrite` |
| J-3 | `RtuServerOnWrite` | La cabecera todavía describe el cableado "DE/RE -> GPIO (MB_DE_PIN)" como caso principal | Igualarla a la de `RtuServer` |
| J-4 | `TcpServer` | La cabecera dice "one holding register and one coil"; el código solo publica un holding | Corregir uno de los dos |
| J-5 | `TcpClient` | El comentario dice "Reconnect without blocking", pero `port.connect()` se llama en cada vuelta mientras no hay conexión, y en WiFi esa llamada puede bloquear varios segundos | Reintentar cada N segundos con `millis()` y corregir el comentario |
| J-6 | Todos | Ningún ejemplo comprueba el valor de retorno de `begin()`. Si falla (unidad 0, por ejemplo) el sketch queda mudo sin pista | Mostrar el patrón: si `begin()` devuelve `false`, encender o parpadear el LED |
| J-7 | `README.md`, sección "Client" | El fragmento pide una lectura en cada vuelta del `loop()`, sin `Serial.begin`, sin `begin()` y sin callback: enseña el patrón que se acaba de sacar de los ejemplos | Reemplazarlo por el de `RtuClient` resumido |

## 3. Comentarios en el código

El conteo de comentarios de documentación (`/** */`) por archivo muestra dónde falta:

| Archivo | Líneas | Comentarios de documentación |
|---|---|---|
| `transport/RtuPort.h` | 47 | 0 |
| `core/Frame.h`, `core/Address.h`, `core/Pdu.h` | 22 / 16 / 13 | 0 |
| `Config.h` | 92 | 0 (solo 8 líneas `//`) |
| `services/Client.h` | 149 | 3, para unos 25 métodos públicos |
| `services/Client.cpp` | 719 | 4 líneas de comentario en total |
| `core/Pdu.cpp` | 550 | 16 líneas `//`; ninguno de los 19 `case 0x..` dice qué función Modbus es |

Cambios pedidos:

- **K-1 — Un comentario por método público** en `Client.h`, `Server.h`, `RtuPort.h`, `AsciiPort.h`, `TcpPort.h`, `Gateway.h`, `Aggregator.h` y `RegisterBank.h`: qué hace, qué significa cada parámetro, qué devuelve. En particular lo que hoy hay que adivinar:
  - `RtuPort(stream, dePin, deDirect, baud)`: qué es `deDirect` (el `true` suelto de los ejemplos) y que `-1` es "sin pin DE".
  - `Client(port, clock, timeoutMs)`: que `clock` es `millis`.
  - `Server(port, bank, unit)`: que en TCP `unit = 0` significa "cualquier unidad".
  - Direcciones: que son **base 0** (el registro "40001" de la documentación de un equipo es la dirección 0). Hoy no está dicho en `README.md` ni en `docs/API.md`.
- **K-2 — Nombrar cada función en `Pdu.cpp`:** una línea sobre cada `case`, por ejemplo `// FC03 Read Holding Registers / FC04 Read Input Registers (APP §6.3, §6.4)`. Lo mismo en los bloques `Op::…` de `Client::task()`.
- **K-3 — `Config.h`:** junto a cada macro, qué controla, valor por defecto por plataforma y costo aproximado. Es el archivo que abre quien necesita ahorrar memoria.
- **K-4 — Formato:** usar el estilo `/** … */` que ya está en `RegisterBank.h` y `Port.h`, en inglés (D-7). Permite generar referencia con Doxygen más adelante sin reescribir nada.
- **K-5 — `keywords.txt`:** no existe en la raíz. Es el archivo que hace que el IDE de Arduino coloree los nombres de la librería; es una convención esperada en librerías Arduino.

Criterio de cierre: ningún método público sin comentario; `build_examples.sh` y los tests sin cambios de resultado, porque solo se tocan comentarios.

## 4. Simplificar el uso

### Qué complica hoy

Para un esclavo RTU mínimo el usuario tiene que:

1. Incluir dos cabeceras con ruta (`<modbus/Modbus.h>` y `<modbus/RtuPort.h>`).
2. Declarar cuatro objetos en el orden correcto: arreglo de `Block`, `RegisterBank`, `RtuPort`, `Server`.
3. Escribir la velocidad **dos veces** (en el constructor de `RtuPort` y en `Serial.begin`). Si cambia una sola, el tiempo de silencio entre tramas queda mal calculado y nada lo avisa.
4. Usar nombres largos: `modbus::Area::Holding`, `modbus::RegisterBank::Block`.
5. Pasar un `true` sin nombre al puerto.

Para un maestro, además: toda lectura es asíncrona, con callback y con buffers que deben seguir existiendo hasta que llega la respuesta. Para alguien que está aprendiendo es la parte más difícil de la librería.

### Opción A — Capa "fácil" encima de lo que ya existe (recomendada)

Una cabecera adicional con dos clases que envuelven a las actuales. El sketch completo de un esclavo queda así:

```cpp
#include <ModbusEasy.h>

uint16_t registers[2];           // holding registers 0 and 1
uint16_t led[1];                 // coil 0

ModbusRtuSlave slave(Serial, 1); // Serial port, slave address 1, no DE pin

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);
    slave.holding(0, registers, 2);
    slave.coils(0, led, 1);
    slave.begin(9600);           // opens the UART as 8E1 and starts answering
}

void loop() {
    slave.task();
    registers[0] = analogRead(A0);          // the master reads this
    digitalWrite(LED_BUILTIN, led[0]);      // the master writes this
}
```

Y un maestro, con llamadas que esperan la respuesta y devuelven el resultado:

```cpp
#include <ModbusEasy.h>

ModbusRtuMaster master(Serial);  // Serial port, no DE pin

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);
    master.begin(9600);
}

void loop() {
    uint16_t value;
    if (master.readHolding(1, 0, 1, &value) == modbus::Result::Ok) {
        digitalWrite(LED_BUILTIN, value > 512);
        master.writeCoil(1, 0, value > 512);
    }
    delay(500);
}
```

**Costo medido** (compilado con el prototipo, que son 70 líneas de envoltorio sin lógica propia):

| Placa | Sketch | RAM | Flash | Referencia actual |
|---|---|---|---|---|
| Uno | Esclavo fácil | 692 B | 10840 B | `RtuServer`: 676 B / 10670 B |
| Uno | Maestro fácil | 979 B | 10444 B | `RtuClient`: 984 B / 10040 B |
| Blue Pill | Esclavo / maestro fácil | 1868 B / 2536 B | — | 1832 B / 2540 B |
| ESP32 | Esclavo / maestro fácil | compila | — | — |

Los 16 B de más en el esclavo son por reservar 4 bloques en vez de 2; el envoltorio en sí no cuesta RAM. En flash son 170 y 404 B. Líneas de sketch: 19 y 17, contra 66 y 76 de los ejemplos actuales.

Qué habría que definir al hacerlo en serio (el prototipo no lo resuelve):

- **Maestro bloqueante:** mientras espera, el sketch no hace otra cosa (hasta el timeout, 1 s por defecto). Es aceptable y esperado en un sketch educativo, y hay que decirlo; quien necesite no bloquear usa la API actual, que sigue disponible con `master.client()`.
- **Broadcast:** su callback se ejecuta dentro de la llamada, así que el envoltorio tiene que marcar "no terminado" antes de llamar, no después.
- **ESP32:** `Serial` es el USB; hace falta una variante de `begin()` que reciba los pines RX/TX.
- **Puertos que no son `HardwareSerial`** (`SoftwareSerial`): el envoltorio no puede abrir el puerto; el usuario lo abre y pasa la velocidad.
- **Equivalentes ASCII y TCP:** misma idea; conviene empezar por RTU, que es el caso educativo.

Ventaja principal: no cambia nada de lo existente. Es una cabecera más, opcional, y quien no la incluye no paga nada.

### Opción B — Suavizar la API actual sin capa nueva

Cambios chicos y compatibles, útiles se haga o no la opción A:

| ID | Cambio | Efecto |
|---|---|---|
| S-1 | Que los ejemplos usen `server.begin(baud, config)` y `client.begin(baud, config)`, que **ya existen** y abren el puerto | La velocidad se escribe una sola vez. Hoy ningún ejemplo los usa |
| S-2 | Que `ModbusForAllMCUs.h` incluya también `RtuPort.h` y `AsciiPort.h` (no cuestan nada si no se usan), o documentar una sola línea de inclusión | Un solo `#include` para el caso serie |
| S-3 | Valor por defecto `millis` para el reloj del `Client` en Arduino | `modbus::Client client(port);` |
| S-4 | Reemplazar el `bool deDirect` por un enumerado (`DeActiveHigh` / `DeActiveLow`) manteniendo el constructor actual | Desaparece el `true` sin nombre |
| S-5 | Atajos en `RegisterBank`: `addHolding(first, values, count)`, `addCoils(…)`, `addInputs(…)`, `addDiscretes(…)` | Se evita `modbus::Area::Holding` en el caso común |
| S-6 | Que `StaticBank` sea el camino sugerido para principiantes (ya existe) y exponga acceso por índice | No hay que declarar el arreglo de `Block` |

### Recomendación

Hacer **B completa** (son cambios aditivos de bajo riesgo) y **A para RTU**. Los ejemplos se ordenan entonces en dos carpetas: `Basic/` con la capa fácil y `Advanced/` con la API actual.

## 5. Mejoras de funcionalidad

Ordenadas por valor para el usuario. Las tres primeras tienen medición o evidencia propia; el resto viene de la hoja de ruta y sigue vigente.

| ID | Mejora | Evidencia | Prioridad |
|---|---|---|---|
| F-1 | **Texto de errores en flash (AVR).** `modbus::toString(Result)` guarda todas las cadenas en RAM | En Uno, usar `toString()` una vez sube la RAM de 979 a 1315 B: **336 B**, el 16 % de la placa. Con `PROGMEM` / `F()` el costo en RAM sería casi cero | Alta: es lo que usa cualquiera que quiera imprimir por qué falló una lectura |
| F-2 | **Coils y entradas discretas empaquetados en bits.** Hoy cada coil ocupa un `uint16_t` | 64 coils = 128 B de RAM; empaquetados serían 8 B. En un Uno limita cuántos coils se pueden publicar | Media. Es un tipo de bloque nuevo, opcional, sin romper el actual |
| F-3 | **Valores de 32 bits y `float` en dos registros.** No hay ayuda para leer o escribir un `float`, `uint32_t` o `int32_t`, ni para elegir el orden de palabras | La mayoría de los equipos industriales publican medidas como `float` en dos registros. El propietario ya tiene una librería de conversión (DataConversion); alcanza con un ejemplo que las combine y una nota en la documentación | Media |
| F-4 | **Transmisión sin bloqueo cuando no hay pin DE** | `task()` no retorna hasta que sale la trama: ≈9 ms para una respuesta corta y hasta ≈293 ms para la más larga a 9600 bps (M3, ya documentado) | Media |
| F-5 | **Calidad del dato en el Aggregator** (MF-24) y soporte de las cuatro áreas | Sonda 24: tras 49 timeouts el mapa sigue mostrando el valor viejo, sin forma de saberlo | Media, alta para uso industrial |
| F-6 | **Reintentos en el cliente** | Hoy un timeout se informa y nada más; reintentar N veces es lo que hace casi todo maestro | Media |
| F-7 | **Reconexión TCP con espera entre intentos** dentro del puerto cliente (MF-26) | Ver J-5 | Baja |
| F-8 | **Filtro de funciones en el Gateway** (MF-25) y política de desalojo TCP (MF-32) | Sin cambios | Baja |
| F-9 | **Ejemplo Ethernet W5x00 compilado en CI** | El README lo menciona; no hay ejemplo ni build | Baja |
| F-10 | **TLS según la especificación de seguridad, ESP-IDF/RTOS, pruebas en hardware** | Sin cambios; siguen siendo los pendientes grandes | Proyecto aparte |

También sigue pendiente quitar la versión fija `platformio==6.2.0` de CI y agregar una compilación con `arduino-cli`, que es lo que usa el público del IDE de Arduino.

## 6. Decisiones del propietario

1. **Capa fácil (opción A):** ¿se agrega `ModbusEasy.h` con `ModbusRtuSlave` y `ModbusRtuMaster` bloqueante? Recomendado. Costo medido: ninguno para quien no la usa; 0 a 16 B de RAM para quien la usa.
2. **Opción B (S-1 a S-6):** ¿se autorizan como cambios de API aditivos? Recomendado; ninguno rompe código existente.
3. **F-1 (errores en flash):** recomendado hacerlo ya; cambia la firma de `toString()` en AVR, así que necesita aprobación.
4. **F-2 (coils en bits) y F-3 (32 bits / float):** ¿entran en la versión 5.0 o después?
5. **Nombres:** los ejemplos usan "server/client" y "slave/master" mezclados. La especificación actual usa cliente/servidor; el público Arduino busca maestro/esclavo. Sugerencia: clases en cliente/servidor como hoy, y la capa fácil con `Slave`/`Master`, que es como lo va a buscar un principiante.

## 7. Orden sugerido para el editor

1. §2 (J-1 a J-7): solo ejemplos y README; sin riesgo.
2. §3 (K-1 a K-5): solo comentarios.
3. Opción B, tras aprobación.
4. F-1, tras aprobación.
5. Opción A para RTU, tras aprobación, con sus propios tests (incluido el caso broadcast) y dos ejemplos nuevos en `build_examples.sh`.
6. El resto de §5 según prioridad.

Cada cambio de API con su test, medición en Uno publicada en `docs/AVR.md` y documentación en inglés y español, como en las rondas anteriores.
