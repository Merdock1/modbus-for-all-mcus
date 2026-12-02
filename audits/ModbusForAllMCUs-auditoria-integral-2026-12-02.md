# Modbus for All MCUs — Auditoría integral

- **Fecha:** 2026-12-02
- **Versión auditada:** `5.0.0-beta.1`, rama `main`, último commit `feat!: 5.0.0-beta.1 — D-2 block bank, D-7 English code comments`
- **Informes previos** (en `audits/`): auditoría inicial (2026-11-30), requisitos y plan (2026-11-30), re-auditoría y tercera auditoría (2026-12-01)
- **Fuente normativa:** PDF de `docs/modbus/`. **APP** = Application Protocol V1.1b3, **SL** = Serial Line V1.02, **TCP** = Messaging on TCP/IP V1.0b, **SEC** = MODBUS/TCP Security, **CONF** = Conformance Test Spec V3.0
- **Alcance pedido por el propietario:** análisis total; qué hay y qué falta; optimización, mejoras, seguridad, cumplimiento de la norma; cada plataforma (AVR, ESP8266, ESP32, STM32) y cada entorno (Arduino, PlatformIO, ESP-IDF, RTOS); uso simple y educativo y, a la vez, profesional e industrial; recortes o reimplementaciones según el procesador

Marcas: **[V]** verificado con ejecución o compilación · **[L]** lectura de código · **[?]** no verificado.

---

## 1. Resumen ejecutivo

**El núcleo serie y TCP es sólido y está listo para pruebas en hardware. La librería en conjunto todavía no cumple el alcance pedido.**

| Área | Estado | Comentario |
|---|---|---|
| Seguridad de memoria | **Bien** | Sin críticos ni altos abiertos. 68 tests y 31 sondas en verde con ASan/UBSan |
| Conformidad RTU / ASCII / TCP | **Bien** | Funciones públicas, excepciones, broadcast, diagnóstico y eventos según la norma. Quedan 8 puntos medios o bajos |
| Compila en todas las placas objetivo | **Bien** [V] | Uno, Mega 2560, Blue Pill (STM32F103), ESP8266 y ESP32: 21 compilaciones, todas correctas |
| Memoria en AVR | **Bien** | Servidor RTU 1155 B y ASCII 908 B de 2048 en Uno. Hay 500–800 B más por ganar (§7) |
| TLS (Modbus/TCP Security) | **Insuficiente** | Experimental. Sin rol, sin servidor ESP32, sin ninguna conexión probada |
| ESP-IDF y RTOS | **Ausente** | No hay puertos nativos, ni archivos de componente, ni protección entre tareas |
| Seguridad de aplicación | **Insuficiente** | No hay registros de sólo lectura ni validación de escrituras; la autorización no puede ver IP ni rol |
| Facilidad de uso | **Regular** | El banco por bloques ahorra RAM pero complicó el primer ejemplo; el cliente sigue sin decir por qué falló |
| Documentación bilingüe | **Insuficiente** | Español: 7 kB de resúmenes frente a 28 kB en inglés. Sin referencia de API |
| Pruebas en hardware | **Ausente** | Ninguna prueba en equipo real en todo el proyecto |

**Recomendación:** no ampliar funciones todavía. El orden que más valor da es: (1) probar en hardware lo que hay, (2) seguridad de aplicación y API amigable, (3) documentación, (4) TLS y ESP-IDF como proyectos propios con su diseño previo.

---

## 2. Cómo se verificó

| Método | Resultado |
|---|---|
| Suite del proyecto | `native` 54/54, `native-transport` 14/14 → **68/68** con ASan/UBSan [V] |
| Tests previos | Los 66 anteriores siguen; 1 renombrado con justificación (se quitó el código heredado 07); 2 nuevos [V] |
| Sondas del auditor | 29 anteriores re-ejecutadas + 2 nuevas (50, 51). Fuente: `audits/auditoria4-probes.cpp` [V] |
| Compilación estricta | `-Wall -Wextra -Wconversion -Wsign-conversion -Wshadow -Werror` en `core/`, `services/`, `transport/`: 0 errores [V] |
| `scripts/avr_budget.sh` | Pasa. `scripts/interop_test.sh`: `INTEROP OK` [V] |
| Matriz de compilación | 21 combinaciones placa × ejemplo (tabla del anexo A) [V]. Es la primera ronda en que el auditor compila ESP32, ESP8266 y STM32 |
| Medición | Tamaño de objetos y marcos de pila con `avr-g++` y `arm-none-eabi-g++ -fstack-usage` (anexo A) [V] |
| Lectura | Todo `src/`, ejemplos, documentación, CI, metadatos |

**No verificado [?]:** nada en hardware real; ningún *handshake* TLS; IDE de Arduino / `arduino-cli`; Ethernet cableado (W5x00, STM32Ethernet); ESP-IDF; comportamiento con RTOS; ESP32-C3/S3, RP2040, SAMD, UNO R4.

---

## 3. Qué hay

**Transportes:** RTU (CRC, t3.5, DE/RE), ASCII (LRC, 7E1 en ejemplos, delimitador final configurable), TCP servidor y cliente por plantilla sobre `Server`/`Client` de Arduino, TLS cliente (ESP32, ESP8266) y servidor (ESP8266) experimentales.

**Servicios:** `Server`, `Client`, `Gateway` (cola TCP→serie, política serie/TCP), `Aggregator` (sólo *holding*).

**Funciones, servidor y cliente:** 01, 02, 03, 04, 05, 06, 07, 08 (sub 00, 01, 02, 03, 04, 0A, 0B–12, 14), 0B, 0C, 0F, 10, 11, 14, 15, 16, 17, 18, 2B/0E.

**Excepciones:** se emiten y se reciben con nombre 01, 02, 03, 04, 05, 06, 08, 0A, 0B; cualquier otro código recibido se entrega crudo.

**Infraestructura:** 68 tests de host; guardia de RAM y pila AVR en CI; interoperabilidad contra un cliente independiente; compilación estricta; `CHANGELOG` con IDs de auditoría; macros para desactivar grupos de funciones; `docs/PLATFORMS.md`; PDF oficiales con su licencia.

**Arquitectura:** `core/` y `services/` no incluyen ningún encabezado de plataforma [V]. Sin memoria dinámica en ningún camino. Es la mejor decisión del proyecto y lo que hace viable todo lo que se propone en §8.

---

## 4. Estado de los hallazgos anteriores

**Tercera auditoría (S1–S6): todos cerrados [V].** S1: dos tramas ASCII en un `task()` conservan la primera (sonda 40). S2: FC0B/0C ya no se cuentan (sonda 33: 3, 3, 3). S3: conformidad 81/82/83 (queda T5). S4: `begin()` rechaza unidad 0 en serie; FC08/01 limpia eventos (sonda 41). S6: código 07 eliminado.

**Hallazgos originales (36):** 27 cerrados · 1 parcial · 8 abiertos.

| ID | Estado | Detalle |
|---|---|---|
| M5, N4, M9 | **Cerrados en esta ronda** [V] | M9 por el nuevo `RegisterBank` de bloques (decisión D-2) |
| M2 | Parcial | t3.5 medido en el *polling*; sin t1.5; ejemplos de cliente con `delay(100)` |
| M3 | Abierto | `send()` bloquea hasta vaciar la UART; no se garantiza t3.5 antes de transmitir |
| M4 | Abierto | Ejemplos RTU en `SERIAL_8N1`; SL §2.5.1 fija paridad par por defecto. La librería no configura ni comprueba el formato |
| M8 | Abierto | `serverId()` sin capacidad de buffer; FC07 sin hooks devuelve 0 |
| N1 | Abierto | Una respuesta tardía en RTU puede aceptarse como respuesta de la petición siguiente |
| N3 | Abierto | FC14/15 no valida archivo (1–0xFFFF) ni registro (0–0x270F) |
| N5 | Abierto | El callback se invoca dentro de `submit()` y además se devuelve `false` |
| N6 | Abierto | Un único *timeout* para todas las peticiones |
| N7 | Abierto | En FC11 el indicador de marcha va después de los datos adicionales |

---

## 5. Hallazgos nuevos

| ID | Prioridad | Hallazgo | Evidencia |
|---|---|---|---|
| T1 | Media | **La autorización no puede decidir por IP ni por rol.** `onAuthorize(ctx, peer, function, address)` recibe un identificador opaco de conexión. El puerto TCP no expone la IP remota y el de TLS no expone el certificado. `Server.h` y `docs/TLS.md` dicen que sirve para "IP allow-list" y "TLS role": hoy no es posible | [L] |
| T2 | Media | **Todo lo mapeado es escribible y no se puede validar.** No hay bloques de sólo lectura, ni aviso de escritura, ni forma de rechazar un valor fuera de rango con excepción 03 o un equipo ocupado con 06. Para un uso industrial es una carencia de primer orden | [L] |
| T3 | Media | **Sin soporte para ESP-IDF ni RTOS.** Los transportes dependen de `Arduino.h`, `Stream`, `millis()`, `micros()`, `pinMode()`. No hay `CMakeLists.txt` ni `idf_component.yml`. Ningún objeto es seguro entre tareas: el banco apunta a variables del usuario que otra tarea puede estar modificando | [L] |
| T4 | Baja | `Server::begin()` devuelve `false` con unidad 0 en serie, pero si el usuario ignora el retorno, `task()` atiende igual a cualquier dirección | [V] sonda 41 |
| T5 | Baja | FC2B/0E: el nivel de conformidad se deduce del **código pedido**, no de lo que el equipo soporta (APP §6.21: es una propiedad del equipo, igual en todas las respuestas). Un objeto de más de 246 caracteres nunca entra en un PDU: la primera página anuncia "sigue" y la siguiente devuelve excepción 02, dejando inalcanzables los objetos posteriores | [V] sondas 36, 50 |
| T6 | Baja | Los ejemplos TLS no sincronizan la hora; la validación de vigencia de certificados la necesita | [L] |
| T7 | Baja | `README.md`: el ejemplo de servidor no llama a `Serial.begin()` y usa `port.begin()` en lugar de `server.begin()`, que es quien valida la unidad | [L] |
| T8 | Proceso | El editor adoptó D-2 y D-7 y subió la versión a `beta.1`. Eran las recomendaciones del auditor, pero la decisión era del propietario: debe confirmarlas. D-2 rompe la API anterior | — |

---

## 6. Cumplimiento de especificaciones

### 6.1 Protocolo de aplicación (APP)

| Punto | Estado |
|---|---|
| FC 01–06, 0F, 10, 16, 17: formato, límites, orden de excepciones, atomicidad | **Conforme** [V] con los vectores de la norma |
| FC 07, 11 | Funcional; M8 y N7 pendientes |
| FC 08: todas las sub-funciones públicas, modo escucha, contadores | **Conforme** [V] |
| FC 0B, 0C: contador y registro de eventos | **Conforme** [V] |
| FC 14, 15 | Conforme en formato y límites; falta N3 |
| FC 18 | **Conforme** [V] |
| FC 2B/0E | Funcional con paginación; T5 pendiente |
| FC 2B/0D (CANopen) | **Falta.** Proponer un hook genérico de MEI |
| Códigos definidos por el usuario (65–72, 100–110, APP §5) | **Falta** en el servidor; el cliente dispone de `requestRaw` |
| Excepciones 01–06, 08, 0A, 0B | **Conforme** [V] |

### 6.2 Línea serie (SL)

| Punto | Estado |
|---|---|
| CRC-16, LRC, tramas máximas (256 bytes RTU, 513 caracteres ASCII) | **Conforme** [V] |
| Direcciones 1–247, broadcast sin respuesta, *turnaround* | **Conforme** [V]; T4 menor |
| t3.5 entre tramas | Aproximado: se mide al sondear, no al llegar el byte (M2) |
| t1.5 dentro de la trama | **No implementado** (SL §2.5.1.1) |
| Silencio t3.5 antes de transmitir | **No garantizado** (M3) |
| Formato 11 bits, paridad par por defecto, 8N2 sin paridad | **Fuera del control de la librería** (M4): lo fija el sketch |
| Clase *Regular* (RTU + ASCII, baudrate y paridad configurables) | ASCII sí; configuración de formato no |
| Contadores de diagnóstico (apéndice A) | **Conforme** [V] |

### 6.3 TCP

| Punto | Estado |
|---|---|
| MBAP, puerto 502, longitud y protocolo | **Conforme** [V] |
| Respuesta por la conexión de origen | **Conforme** [V] |
| *Unit Identifier* 0xFF para equipo directo | **Conforme** [V]. El valor 0, "también aceptado" (TCP §4.4.1.2), no se acepta si el servidor tiene unidad fija |
| Gestión de conexiones: cierre de la más antigua, inactividad | Implementado; la comparación de antigüedad no contempla el desborde de `millis()` (≈49 días). *Timeout* de inactividad desactivado por defecto |
| Pasarela: 0A, 0B, cola hacia el bus serie | **Conforme** [V]; lo encolado no vence |
| Prueba de conformidad CONF §9 | Cubierta por tests del editor, incluido *Unit ID* 255 |

### 6.4 Seguridad (SEC)

| Requisito | Estado |
|---|---|
| Puerto 802; MBAP sin cambios dentro de TLS (R-05) | Hecho |
| TLS ≥ 1.2 (R-01, R-32, R-34) | Sólo en el ejemplo de ESP8266; la librería no lo impone |
| Autenticación mutua X.509v3 (R-02, R-06…R-10, R-41, R-44) | Queda a cargo del sketch; sin prueba |
| Cifrados mínimos y prohibidos (R-14, R-37, R-50…R-55) | Sin configurar ni verificar |
| Fragmento máximo de 512 bytes, renegociación (R-57, R-58, R-60) | Sin tratar |
| Rol en el certificado y autorización (R-16…R-31, R-65) | **Falta**; con la API actual no es posible (T1) |
| Servidor TLS | Sólo ESP8266 |

**No debe anunciarse como "Modbus/TCP Security".** La documentación del editor ya lo advierte correctamente.

---

## 7. Optimización

### 7.1 Memoria (medido, anexo A)

| Objeto en AVR | Bytes | Observación |
|---|---|---|
| `Frame` | 264 | PDU completo de 253 |
| `RtuPort` | 578 | Buffer de recepción (256) **más** un `Frame` (264) |
| `AsciiPort` | 324 | Decodifica al vuelo sobre un único `Frame` |
| `Server` | 329 | Otro `Frame` propio |
| `Client` | 666 | Dos `Frame` (petición y respuesta) |
| `Gateway` | 1790 | Cola de 4 `Frame` |
| `Aggregator` | 1088 | 4 × 125 palabras |

| Propuesta | Ahorro estimado en Uno | Dificultad |
|---|---|---|
| **O1.** `RtuPort` recibe directamente sobre el `Frame`, como ya hace `AsciiPort` (el CRC se valida al final) | ≈ 256 B | Baja |
| **O2.** `receive()` entrega una referencia al `Frame` del puerto en lugar de copiarlo; `Server` deja de tener el suyo. Elimina además una copia de 264 B por petición | ≈ 264 B | Media (cambia `Port`) |
| **O3.** Cliente serie con un solo `Frame` para petición y respuesta (en serie nunca coexisten) | ≈ 264 B | Media |
| **O4.** FC11: que el hook escriba directamente en la trama. `Pdu::process` baja de 273 B de pila a unos 30 B en ATmega328P | 240 B de pila | Baja |
| **O5.** FC14/15: procesar sobre la trama; hoy `Pdu::process` usa 526 B de pila en Mega y 600 B en ARM | ≈ 500 B de pila | Media |
| **O6.** Bobinas y entradas discretas empaquetadas en bits. Hoy cada punto ocupa 2 bytes: 2000 bobinas = 4 kB | 15/16 de la RAM de bobinas | Media |
| **O7.** `MODBUS_MAX_PDU` reducible en esclavos mínimos (p. ej. 64). La norma permite que un servidor atienda cantidades menores respondiendo excepción 03; las tramas más largas se descartan contando el error | hasta ≈ 190 B por `Frame` | Media; documentarlo como perfil reducido |
| **O8.** `Aggregator`: tamaño del buffer por esclavo configurable en lugar de 125 palabras fijas | ≈ 240 B por esclavo | Baja |
| **O9.** `PortStats` con contadores de 16 bits en AVR | 18 B por puerto | Baja |
| **O10.** Textos de `toString()` en *flash* (`PROGMEM`) en AVR | RAM estática de los textos | Baja |

Con O1 + O2 un servidor RTU en Uno bajaría de 1155 B a unos **630 B** estáticos, y con O4 la pila necesaria de ≈ 310 B a ≈ 70 B. Eso deja espacio real para el programa del usuario, que es el objetivo declarado en `PLATFORMS.md`.

### 7.2 CPU

- `RegisterBank` busca el bloque **por cada registro**, y `Pdu` lo recorre dos veces (comprobar y luego leer). Con 125 registros y 16 bloques son hasta 4000 comparaciones por petición. **O11:** resolver el bloque una vez por petición y copiar por tramo.
- CRC bit a bit: 8 iteraciones por byte. **O12:** tabla de 16 entradas (32 B de *flash*) ≈ 3× más rápido; tabla de 256 entradas (512 B) donde sobre *flash*.
- `Gateway::task` y `onUpstream` copian `Frame` completos varias veces (547 B de pila). Aceptable en ESP32; a revisar si se quiere pasarela en Mega.

---

## 8. Plataformas y entornos

### 8.1 Por procesador

| Plataforma | Verificado | Uso recomendado | Recortar | Reimplementar o agregar |
|---|---|---|---|---|
| **ATmega328P / 168** (Uno, Nano; 2 kB) | Compila; RTU 1155 B, ASCII 908 B, cliente RTU 1470 B [V] | **Un solo rol serie**: servidor **o** cliente, RTU **o** ASCII. Mapa chico | TCP, TLS, pasarela, agregador, FC14/15, FC08, FC2B (ya desactivados). No combinar cliente + servidor | O1, O2, O4, O7, O10. Advertir que `Serial` (pines 0/1) se comparte con el USB: no se puede depurar por el mismo puerto |
| **ATmega2560 / 1284** (Mega; 8–16 kB) | Compila; 1220 B con todo activado [V] | Todo lo serie, incluida pasarela RTU↔RTU con sus 4 UART. TCP con W5100/W5500 | TLS. Limitar conexiones al número de sockets del chip | Ejemplo con `Ethernet.h` (hoy no existe y no se compiló nunca [?]); O5 |
| **STM32F1** (Blue Pill; 20 kB) | Compila; 2–3 kB [V] | Todo lo serie con holgura; TCP con W5500 | TLS | Usar la detección de línea inactiva o el *timeout* de recepción de la USART para t3.5 exacto; control DE por hardware donde la USART lo tenga |
| **STM32F4 / F7 / H7** | [?] | Todo, incluido Ethernet integrado (LwIP) | — | Puerto TCP sobre STM32Ethernet; TLS con mbedTLS como desarrollo aparte |
| **ESP8266** (80 kB, ~40 kB libres) | Compila TCP y TLS [V] | Servidor/cliente TCP; pasarela TCP↔RTU; TLS **de a una conexión** | Con TLS, `MODBUS_MAX_TCP_CLIENTS` a 1 o 2: cada sesión BearSSL consume varios kB y el *handshake* RSA tarda segundos | La UART0 es el USB: usar `Serial.swap()` o `Serial1` (sólo TX) y documentarlo. Ceder el control (`yield`) en esperas largas |
| **ESP32** (clásico) | Compila los 9 ejemplos [V] | Todo. Plataforma de referencia para pasarela, agregador y TLS | Nada | Servidor TLS (no existe en el núcleo Arduino: hace falta `esp-tls`/mbedTLS directo). Modo RS-485 del *driver* UART y su *timeout* de recepción para t3.5 exacto y DE automático |
| **ESP32-C3 / S3, RP2040, SAMD, UNO R4** | [?] | — | — | Agregarlas a la matriz de CI antes de declararlas soportadas |

### 8.2 Por entorno

| Entorno | Estado | Qué falta |
|---|---|---|
| **PlatformIO** | **Funciona** [V]: `library.json`, tests nativos, matriz de ejemplos | Actualizar la versión fijada en CI (6.2.0, de 2022); declarar plataformas concretas en lugar de `*` |
| **IDE de Arduino / arduino-cli** | [?] Hay encabezado raíz `ModbusForAllMCUs.h` y `library.properties` | Compilar cada carpeta de ejemplo con `arduino-cli` en CI; `keywords.txt`; publicar en el gestor de librerías |
| **ESP-IDF** | **No soportado** (T3) | Opción A, rápida: documentar el uso con "Arduino como componente". Opción B, correcta: puertos nativos (`uart` con modo RS-485, *sockets* LwIP, `esp-tls`), `CMakeLists.txt` e `idf_component.yml`. El núcleo no necesita cambios |
| **RTOS** (FreeRTOS, CMSIS-RTOS, Zephyr) | **No contemplado** (T3) | Ver §8.3 |

### 8.3 Lo que hace falta para RTOS y ESP-IDF

1. **Regla documentada de uso:** todos los `task()` de un mismo puerto se llaman desde una sola tarea.
2. **Protección del banco:** *hooks* opcionales `lock()` / `unlock()` alrededor de cada acceso (un *mutex* en RTOS, nada en bucle simple). Sin eso, una lectura de 2 registros que forman un valor de 32 bits puede salir partida.
3. **Reloj inyectable también en los puertos:** hoy `RtuPort`, `AsciiPort` y `TcpPort` llaman a `millis()`/`micros()` directamente; los servicios ya reciben un `Clock`.
4. **Capa de plataforma mínima** (`modbus::hal`): tiempo, GPIO de DE y flujo de bytes. Los puertos actuales pasan a ser "la implementación Arduino" de esa capa.
5. **`task()` con bloqueo opcional:** en RTOS conviene esperar un evento de UART o de *socket* en vez de girar en vacío.
6. **Nada de estado global:** hoy sólo existe un `static const PortStats` de sólo lectura; mantenerlo así.

---

## 9. Seguridad

Modbus no tiene autenticación ni cifrado; quien llega al puerto 502 o al bus puede leer y escribir. La librería debe dar al integrador las herramientas para limitar el daño.

| ID | Riesgo | Estado | Recomendación |
|---|---|---|---|
| G1 | Escritura de cualquier registro mapeado | **Sin defensa** (T2) | Marca de sólo lectura por bloque; aviso de escritura con posibilidad de rechazo (03, 04, 06); modo global "sólo lectura" |
| G2 | Autorización por origen | **Incompleta** (T1) | Entregar al callback una estructura con IP, puerto, índice de conexión y, en TLS, el rol |
| G3 | Funciones peligrosas a través de la pasarela (FC08/01 reinicio, FC08/04 silenciar un equipo, códigos de usuario) | **Sin filtro** | Lista de funciones permitidas por ruta; por defecto, bloquear FC08 y códigos no públicos |
| G4 | Agotamiento de conexiones TCP | Mitigado: se expulsa la más antigua | Un atacante puede expulsar a clientes legítimos abriendo conexiones. Reservar *slots* para IP prioritarias (TCP §4.2.1.1 describe esa lista); activar por defecto el *timeout* de inactividad |
| G5 | Tramas malformadas | **Bien**: límites verificados en RTU, ASCII, TCP y PDU | Pasar de la prueba aleatoria actual (5000 tramas) a *fuzzing* guiado por cobertura sobre `Pdu::process`, `RtuPort`, `AsciiPort` y el analizador MBAP |
| G6 | Hooks que desbordan (`serverId`) | Abierto (M8) | Capacidad explícita en toda función que reciba un buffer |
| G7 | Datos equivocados en el maestro RTU (N1) | Abierto | Vaciar la recepción antes de cada envío; descartar respuestas fuera de ventana |
| G8 | TLS mal configurado por el usuario | Riesgo alto en cuanto se use | La librería debe imponer TLS ≥ 1.2, verificación de certificados y autenticación mutua; el sketch sólo aporta certificados. Sin `setInsecure()` (hoy se cumple) |
| G9 | Claves privadas en el código fuente | Los ejemplos usan marcadores | Guía de provisión (NVS, sistema de archivos) y sincronización de hora (T6) |
| G10 | Broadcast | **Bien**: nunca se responde; lecturas rechazadas | — |

---

## 10. Uso por humanos: educativo y profesional a la vez

**El problema.** El primer ejemplo de servidor pasó de una línea por registro a esto:

```cpp
uint16_t holdingValues[2] = {1234, 5678};
modbus::RegisterBank::Block blocks[2];
modbus::RegisterBank bank(blocks, 2);
...
bank.addBlock(modbus::Area::Holding, 0, holdingValues, 2);
```

Es correcto y eficiente, pero un estudiante debe entender tres objetos y la relación entre ellos antes de leer su primer registro. Y el cliente sigue así: `client.readHolding(1, 0, 1, &value)` devuelve `bool`, el valor llega más tarde, y los ejemplos no muestran ni el valor ni el error.

**La propuesta: dos niveles sobre el mismo núcleo, sin duplicar código.**

*Nivel 1 — "fácil" (educativo).* Encabezado aparte con clases de fachada. Meta: 10 líneas y sin punteros.

```cpp
#include <ModbusEasy.h>

uint16_t registros[8];
ModbusRtuSlave esclavo(Serial1, /*unidad*/ 1);

void setup() {
  esclavo.begin(9600);                 // configura 8E1 y calcula t3.5
  esclavo.holding(0, registros, 8);    // "estos 8 registros empiezan en la dirección 0"
}
void loop() { esclavo.poll(); }
```

```cpp
ModbusRtuMaster maestro(Serial1);
uint16_t valor;
if (maestro.readHolding(1, 0, valor)) Serial.println(valor);
else Serial.println(maestro.errorText());   // "timeout", "illegal data address"…
```

La versión bloqueante del maestro es la adecuada para aprender; internamente llama al cliente asíncrono hasta que termina.

*Nivel 2 — "pro" (industrial).* La API actual, con estas mejoras: resultados con motivo en lugar de `bool`; configuración con nombres (`RtuConfig`); *timeout* y reintentos por petición; callbacks de escritura; bloqueo para RTOS; estadísticas (ya existen); sin bloqueos.

**Otras mejoras de uso:**

- `begin(baud)` del puerto que configure el formato serie: elimina M4 y el baudrate declarado dos veces.
- Ejemplos de cliente que impriman valor y error, sin `delay()`.
- Un ejemplo por caso real: DE/RE con MAX485, registros de 32 bits y `float` (orden de palabras), sólo lectura, pasarela con filtro, Ethernet con W5500, FreeRTOS en ESP32.
- Tabla "dirección Modbus ↔ número 4xxxx" y guía de cableado RS-485 (terminación, polarización, masa).
- Mensajes de error con causa probable y qué revisar.

---

## 11. Documentación

| Punto | Estado |
|---|---|
| Inglés | Correcta y al día: `README`, `ARCHITECTURE`, `PROTOCOL`, `ERRORS`, `PLATFORMS`, `AVR`, `TLS`, `STATUS`, `TEST_MATRIX`, `CHANGELOG` |
| Español | **Resúmenes** que remiten al inglés: 7 kB frente a 28 kB. `CHANGELOG.es.md` cubre sólo la versión actual. No cumple "documentación en español y en inglés" |
| Referencia de API | **No existe.** 10 comentarios de documentación en todo `src/`. Ningún método público indica unidades, rangos, valor de retorno ni sección de la norma |
| Código de la documentación compilado en CI | No |
| Guías | Faltan: primeros pasos, introducción a Modbus, migración desde 4.x, ESP-IDF/RTOS, seguridad |
| Ejemplos | Con cabecera y `USER SETTINGS`, en inglés. Siguen en 8N1 (RTU) y sin salida en los clientes |
| Coherencia | `README.md` todavía describe `transport/` sin ASCII ni TLS y su ejemplo de servidor no arranca (T7) |

---

## 12. Lo que falta, por prioridad

**A. Antes de llamarlo "listo para producción" (núcleo serie y TCP)**

1. Pruebas en hardware: Uno + MAX485, ESP32 + RS-485, ESP8266 TCP, STM32, contra un maestro y un esclavo comerciales.
2. T2 y G1: protección y validación de escrituras.
3. T1 y G2: información de origen en la autorización.
4. N1, M3, M2: robustez del maestro RTU y tiempos de trama.
5. M4: formato serie bajo control de la librería.
6. M8, N3, N5, N6, N7, T4, T5.
7. `arduino-cli` en CI y PlatformIO actualizado.

**B. Para cumplir "simple y educativo"**

8. Nivel "fácil" (§10) y ejemplos que muestren resultados.
9. Resultados con motivo en la API actual.

**C. Para cumplir "documentado en inglés y español"**

10. Referencia de API generada del código.
11. Traducción completa con paridad verificada en CI.

**D. Optimización**

12. O1, O2, O4 (mayor efecto en AVR); luego O6, O11, O12.

**E. Alcance ampliado (proyectos con diseño previo)**

13. TLS conforme a SEC: imposición en la librería, rol, servidor ESP32, prueba contra OpenSSL.
14. Capa de plataforma, puertos ESP-IDF y soporte RTOS (§8.3).
15. Ethernet cableado: W5x00 en AVR/STM32 y Ethernet integrado en STM32.
16. Hook MEI (2B/0D), códigos de usuario, agregador para las cuatro áreas con indicador de calidad.
17. Más placas en la matriz: ESP32-C3/S3, RP2040, SAMD, UNO R4.

---

## 13. Decisiones para el propietario

| # | Decisión | Recomendación del auditor |
|---|---|---|
| 1 | Confirmar D-2 (banco por bloques) y D-7 (código en inglés), ya aplicadas por el editor | Confirmar ambas |
| 2 | ¿Se mantiene la etiqueta `beta.1`? | Sí, aclarando "núcleo serie/TCP"; TLS sigue experimental |
| 3 | ¿Nivel "fácil" con clases de fachada y maestro bloqueante? | Sí; es lo que hace la librería apta para enseñar |
| 4 | ESP-IDF: ¿"Arduino como componente" documentado, o puertos nativos? | Empezar por lo primero; puertos nativos como etapa siguiente |
| 5 | Perfil reducido con `MODBUS_MAX_PDU` menor en AVR (O7) | Sí, opcional y documentado como desvío consciente |
| 6 | Alcance de TLS: ¿sólo ESP32 y ESP8266, o también STM32? | ESP32 primero (cliente y servidor), ESP8266 cliente; STM32 después |
| 7 | ¿Qué placas hay disponibles para probar en hardware? | Mínimo Uno, ESP32 y un adaptador USB–RS-485 |

---

## Anexo A — Mediciones

**Compilación de ejemplos (PlatformIO, RAM estática y *flash*):**

| Placa | Ejemplo | RAM | *Flash* |
|---|---|---|---|
| Uno | RtuServer | 1155 / 2048 | 8270 |
| Uno | RtuClient | 1470 / 2048 | 8924 |
| Uno | AsciiServer | 908 / 2048 | 8888 |
| Uno | AsciiClient | 1234 / 2048 | 9594 |
| Mega 2560 | RtuServer (todo activado) | 1220 / 8192 | 10860 |
| Blue Pill F103C8 | RtuServer | 2304 / 20480 | 17940 |
| Blue Pill F103C8 | RtuClient | 3012 / 20480 | 16240 |
| Blue Pill F103C8 | AsciiServer | 2032 / 20480 | 18100 |
| ESP8266 (NodeMCU v2) | RtuServer | 29196 / 81920 | 272751 |
| ESP8266 | TcpServer | 29104 | 280191 |
| ESP8266 | TcpClient | 29652 | 275387 |
| ESP8266 | TlsServer | 29768 | 403611 |
| ESP32 DevKit | RtuServer | 24248 / 327680 | 294065 |
| ESP32 | GatewayRtuToRtu | 26720 | 293429 |
| ESP32 | TcpServer | 50564 | 934377 |
| ESP32 | TcpClient | 51028 | 928009 |
| ESP32 | GatewayTcpToTcp | 52836 | 934657 |
| ESP32 | GatewayRtuToTcp | 53200 | 961397 |
| ESP32 | GatewayTcpToRtu | 53448 | 965281 |
| ESP32 | Aggregator | 53864 | 969861 |
| ESP32 | TlsClient | 51648 | 1029521 (78 % de la partición por defecto) |

En ESP8266 y ESP32 la cifra incluye el núcleo y la pila de red; la librería aporta 1–3 kB.

**Marcos de pila más grandes (bytes):**

| Función | ATmega328P | ATmega2560 | Cortex-M3 |
|---|---|---|---|
| `Gateway::task` | 547 | 548 | 576 |
| `Pdu::process` | 273 | 526 | 600 |
| `Gateway::pump` | 284 | 285 | 304 |
| `Gateway::onUpstream` | 274 | 275 | 296 |
| `Server::task`, `Client::task` | 37–39 | 36–40 | — |

## Anexo B — Sondas

Fuente: `audits/auditoria4-probes.cpp` (todas las anteriores adaptadas al banco por bloques, más 50 y 51). Compilar desde la raíz:

```bash
g++ -std=gnu++11 -g -fsanitize=address,undefined -Isrc -Itest/stubs audits/auditoria4-probes.cpp \
    src/modbus/core/*.cpp src/modbus/services/*.cpp \
    src/modbus/transport/RtuPort.cpp src/modbus/transport/AsciiPort.cpp -o probes4
./probes4 <n>
```

| Sonda | Tema | Salida actual | Salida esperada |
|---|---|---|---|
| 41, línea 1 | T4 | Servidor serie con unidad 0, sin comprobar `begin()`: responde a la unidad 77 | No responde |
| 36 | T5 | Conformidad `82` al pedir regular y `83` al pedir extendido, en el mismo equipo | El mismo valor en todas las respuestas, según lo que el equipo soporta |
| 50 | T5 | Objeto de 250 caracteres: página 1 anuncia "sigue, objeto 01"; página 2 devuelve excepción 02 | Excepción 04 o truncado documentado, sin bloquear los objetos siguientes |
| 51 | Banco | Lectura que cruza dos bloques contiguos: `03 08 00 01 00 02 00 03 00 04` | Correcto (control) |
