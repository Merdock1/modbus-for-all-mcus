# Plataformas y presupuesto de funciones

El mismo código compila para todas las placas, pero las funciones opcionales se
recortan cuando quitarían RAM al sketch. El objetivo es que el protocolo deje
espacio para la aplicación, sobre todo en AVR de 2 KB.

| Función | ATmega328P (Nano/Uno) | ATmega2560 (Mega) | STM32 / RP2040 / SAMD | ESP8266 / ESP32 |
|---|---|---|---|---|
| Servidor/cliente RTU | sí | sí | sí | sí |
| Servidor/cliente ASCII | sí (677/995 B) | sí | sí | sí |
| TCP | no (sin pila integrada) | todavía no (Ethernet, previsto para la 5.1) | todavía no (solo WiFi en ESP) | sí (WiFi) |
| TLS | **no** (límite físico) | no práctico | según pila | cliente; servidor ESP8266 |
| Holding registers | bloque del usuario (32) | bloque | bloque | bloque |
| FC14/15 file records | fuera | sí | sí | sí |
| FC08 diagnóstico | fuera | sí | sí | sí |
| FC2B device ID | fuera | sí | sí | sí |
| Copias de trama | servidor: cero (trama del puerto); cliente: una petición | igual | igual | igual |
| Memoria dinámica en datos | ninguna | ninguna | ninguna | ninguna |

El pin DE/RE de RS-485 es opcional: `RtuPort(stream, -1, ...)` sirve para
módulos con control automático de dirección; usa un GPIO con MAX485. Ver
`examples/README.md`.

## Por qué estos valores

El ATmega328P tiene 2048 B de RAM. `scripts/avr_budget.sh` arma `Server` + `RtuPort` con un
registro holding y mide **666 B** estáticos; el cliente RTU mide **984 B** y ASCII **677 B
servidor / 995 B cliente** (`docs/es/STATUS.md`). Cada registro holding suma 2 B: un bloque de
128 registros son 256 B más su descriptor, un octavo de la RAM antes de que el sketch tenga
nada propio. Por eso:

- los ejemplos usan un bloque de 32 valores y `MODBUS_MAX_PENDING=2`;
- `MODBUS_ENABLE_FILE_RECORDS=0`;
- `MODBUS_ENABLE_DEVICE_ID=0`;
- `MODBUS_ENABLE_DIAGNOSTICS=0`;
- el compilador emite `#warning` si la aplicación reactiva esas funciones en un
  328P (siguen funcionando, pero la RAM es responsabilidad del usuario).

Cualquiera de esas macros se cambia como opción de compilación que llegue a todos los
archivos (`build_flags` en PlatformIO, `--build-property` en arduino-cli), no con un `#define`
en el sketch: un interruptor escrito solo en el sketch no llega a la librería, y la compilación
se corta a propósito con un error de enlazado (`scripts/check_abi_guard.sh`). `scripts/avr_budget.sh` falla si el servidor/cliente RTU o ASCII supera
1600 B estáticos o 400 B de peor marco de pila.

## Qué no está pensado para Nano

- TLS y TCP: necesitan pila de red, certificados y búferes fuera de 2 KB.
- Diagnóstico avanzado completo: la prioridad son los holding registers y las
  funciones básicas de lectura/escritura.
- Tablas grandes de file records: se compilan fuera; usar Mega o 32 bits.

## ESP-IDF y RTOS

El soporte nativo de ESP-IDF **no está implementado**. Los transportes actuales
dependen de `Stream`, `millis()`/`micros()` y `pinMode()` de Arduino, y no hay
`CMakeLists.txt` ni `idf_component.yml`.

Dos opciones, por orden de esfuerzo:

1. **Arduino como componente de ESP-IDF** (primera etapa recomendada). Se
   conserva el núcleo Arduino y sirven los ejemplos actuales; hay que documentar
   el registro del componente y la configuración de la UART. No añade puertos
   nativos, pero desbloquea proyectos ESP-IDF hoy.
2. **Puertos nativos** (proyecto separado). Añadir una capa mínima
   `modbus::hal` para tiempo, GPIO DE/RE y flujo de bytes; implementar `UartPort`
   sobre el driver UART de IDF (modo RS-485 y timeout de recepción para t3.5) y
   `SocketPort`/`TlsPort` sobre LwIP/esp-tls. El núcleo y los servicios no
   necesitan cambios.

Reglas para RTOS con la librería actual:

- llamar a todos los `task()` de un mismo puerto desde una sola tarea;
- el banco apunta a variables de la aplicación: proteger los valores de varios
  registros con el mutex de la aplicación (no hay hooks `lock`/`unlock`);
- los transportes llaman a `millis()`/`micros()` directamente; todavía no hay
  reloj inyectable en los puertos;
- la librería no usa estado global mutable.

## RP2040: usá el núcleo de Earle Philhower

RTU en una RP2040 funcionó con el **núcleo de Earle Philhower** (arduino-pico), y no con el
núcleo oficial basado en Mbed y el `RtuPort` de esta librería.  Medido en una Waveshare RP2040 Zero a 9600 8E1 (2026-12-13):

| Núcleo | Cómo llegan los bytes al sketch | Maestro | Esclavo |
|---|---|---|---|
| Earle Philhower | de a uno, cada ~1,15 ms | contesta, 0 errores | contesta FC03/06/05 |
| Mbed (oficial) | de a cuatro, cada ~4,4 ms | no contesta | no confirmado (la unidad de la sonda está en duda) |

Las dos columnas se midieron en el sketch, tal como `Serial1.available()` ve los bytes, no
en el par A/B.  Con el núcleo Mbed no aparece ningún byte nuevo durante unos 4,4 ms en medio
de una trama, más que t3.5 a 9600 (3,5 × 11 bits / 9600 = 4,01 ms).  Serial Line V1.02,
2.5.1.1 define ese silencio en la línea; `RtuPort` no ve la línea, solo
`Stream::available()`, así que toma la pausa por el fin de la trama.  Un receptor con la
hora de llegada de cada byte o con eventos de UART inactivo podría distinguirlos; esta
librería no lo tiene.  En el núcleo de Earle, `Serial1` es un `HardwareSerial`,
así que la librería abre el UART sola; los sketches de la guía ponen el bus en `Serial1` (GP1
RX, GP0 TX) y dejan el USB para el monitor.  La placa es de 3,3 V: alimentá el módulo RS-485
desde 3V3.  CI no la compila (la plataforma está en otro repositorio);
`MODBUS_MATRIX_RP2040=1 scripts/build_examples.sh` sí.

## Añadir una plataforma

1. Implementar `Port` en `transport/` usando sólo `Client`/`Server`/`Stream` de
   Arduino.
2. Mantener `core/` y `services/` sin encabezados de plataforma.
3. Añadir la placa a `scripts/build_examples.sh` y medir RAM/flash.
4. Registrar las cifras en este archivo y en [`AVR.md`](AVR.md).
5. No anunciar una función para una placa hasta que compile y quepa dejando
   reserva para la aplicación.

### ESP32 por WiFi: desactivar el ahorro de energía del módem

`WiFi.setSleep(false)` en `setup()`, antes de arrancar el servidor.  El ahorro de energía
aparca la radio entre balizas, así que una petición puede esperar al siguiente despertar.
Medido en una ESP32-CAM sirviendo Modbus TCP, una conexión:

| | mediana | p95 | p99 | max | atascos >100 ms |
|---|---|---|---|---|---|
| ahorro activo (por defecto) | 7,12 ms | 13,76 | 20,56 | 127,3 ms | 1 |
| ahorro desactivado | 7,08 ms | 13,38 | 19,22 | 84,8 ms | 0 |

Sobre 10 000 peticiones la diferencia está en la cola, que es donde duele:

| | caudal | max de las últimas 500 | errores |
|---|---|---|---|
| ahorro activo | 117,6 pet/s | **1055,2 ms** | 0 |
| ahorro desactivado | 121,5 pet/s | **27,2 ms** | 0 |

La mediana apenas se mueve; el atasco de un segundo desaparece.  Cualquier ESP32 que
responda Modbus por WiFi debería desactivar el ahorro del módem — servidor o pasarela.
No cuesta nada y es una línea en el sketch, no en la librería.
