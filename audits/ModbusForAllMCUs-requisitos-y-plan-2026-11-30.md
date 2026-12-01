# Modbus for All MCUs — Requisitos del propietario, brechas y plan de trabajo

- **Fecha:** 2026-11-30
- **Autor:** auditor. **Destinatario:** agente editor.
- **Documento compañero:** `audits/ModbusForAllMCUs-auditoria-2026-11-30.md` (rev. 3). Aquél describe los defectos del código actual; éste define **hacia dónde va la librería, qué falta, en qué orden hacerlo y cómo se va a evaluar**.
- **Precedencia:** si los dos documentos se contradicen, vale éste. En particular quedan resueltas las "decisiones explícitas" que la auditoría dejaba abiertas en A9 y A11 (ver §4).
- **Fuente normativa:** los PDF de `docs/modbus/`. Abreviaturas: **APP** (`modbusprotocolspecification.pdf`, V1.1b3), **SL** (`modbusoverserial.pdf`, V1.02), **TCP** (`messagingimplementationguide.pdf`, V1.0b), **SEC** (`modbussecurityprotocol.pdf`, MODBUS/TCP Security), **CONF** (`tcpconformancetestspecv3.0.pdf`). Todo lo citado aquí fue leído en esos archivos el 2026-11-30.

## 1. Requisitos del propietario

Dictados por el dueño del proyecto. No son negociables por el editor; si alguno resulta inviable, se informa con evidencia y no se recorta en silencio.

| ID | Requisito |
|---|---|
| RQ-1 | Cubrir todas las implementaciones del protocolo: **línea serie (RTU), TCP/IP y TLS** (MODBUS/TCP Security) |
| RQ-2 | Cubrir **todas las opciones del protocolo**, incluidos todos los mensajes de error (respuestas de excepción) |
| RQ-3 | Respetar siempre la información técnica oficial de Modbus |
| RQ-4 | Pensada para **humanos**: clara, fácil, transparente y documentada |
| RQ-5 | Documentación **en inglés y en español**; el inglés es el idioma principal |
| RQ-6 | **Todo documentado, incluidos los cambios** |
| RQ-7 | Funcionar en **Arduino, ESP32, STM32 y, en general, todas las MCU del ecosistema Arduino** |
| RQ-8 | Reparto de roles: un agente edita, otro audita |

## 2. Qué significan en la práctica (lectura del auditor)

### 2.1 RQ-1: transportes

| Transporte | Norma | Estado | Observación |
|---|---|---|---|
| RTU | SL §2.5.1 | Existe, con defectos (C2, M2, M3, M4) | Obligatorio en todo equipo serie |
| **ASCII** | SL §2.5.2 | **No existe** | El propietario nombró "rtu, tcp/ip, TLS". Sin embargo SL §5 define dos clases de implementación: *Basic* (sólo RTU) y *Regular* (**RTU + ASCII**, paridad configurable, baudrates configurables). "Todas las implementaciones" (RQ-1) y "todas las opciones" (RQ-2) apuntan a la clase *Regular*. **Recomendación: incluirlo** como otro `Port` (trama `:` … CR LF, LRC, 7 bits de datos, tiempo entre caracteres de 1 s, hasta 513 caracteres). Ver decisión abierta D-1 |
| TCP | TCP completo | Existe, con defectos (A8, M6, N2, N11) | |
| **TLS** | SEC | **No existe** | Ver §2.3 |

### 2.2 RQ-2: inventario completo de opciones del protocolo

"Hay" significa que existe código, no que sea conforme: los defectos están en la auditoría.

**Funciones públicas (APP §5.1 y §6).** Lado servidor / lado cliente:

| FC | Función | Servidor | Cliente | Qué falta |
|---|---|---|---|---|
| 01–06 | Lecturas y escrituras simples | Hay | Hay | Validación de eco en cliente (A6) |
| 07 | Read Exception Status | Hay (hook) | **Falta** | Método de cliente |
| 08 | Diagnostics | Parcial | **Falta** | Ver tabla siguiente |
| 0B | Get Comm Event Counter | **Falta** (hoy excepción 01) | **Falta** | Palabra de estado + contador de eventos (APP §6.9) |
| 0C | Get Comm Event Log | **Falta** (hoy excepción 01) | **Falta** | Estado, contador de eventos, contador de mensajes y registro de hasta 64 bytes de eventos (APP §6.10) |
| 0F, 10 | Escrituras múltiples | Hay | Hay | Atomicidad FC10 (A2) |
| 11 | Report Server ID | Hay (hook) | **Falta** | Orden de campos (N7); método de cliente |
| 14, 15 | File Record | Hay (hook) | Hay, 1 sub-petición | Límites (C3, A10, N3); varias sub-peticiones en el cliente |
| 16 | Mask Write | Hay | Hay | |
| 17 | Read/Write Multiple | Hay | Hay | Límite 121 (C4), atomicidad (A2) |
| 18 | Read FIFO Queue | Hay, formato incorrecto | **Falta** | A1; método de cliente |
| 2B/0D | CANopen General Reference | **Falta** | **Falta** | Encapsulado; la norma remite a la especificación CiA. Proponer un hook genérico de MEI para que la aplicación lo implemente |
| 2B/0E | Read Device Identification | Parcial | **Falta** | A11 completo (§4); método de cliente con paginación automática |
| 65–72, 100–110 | Códigos definidos por el usuario (APP §5) | **Falta** | Sólo `requestRaw` | Hook para registrar manejadores propios en el servidor |

**Diagnóstico FC08 (APP §6.8.1, SL apéndice A).** Deben existir todas las sub-funciones públicas:

| Sub | Nombre | Hoy |
|---|---|---|
| 00 | Return Query Data (eco de N×2 bytes) | Sólo 2 bytes |
| 01 | Restart Communications Option (reinicia puerto y contadores; única salida del modo escucha) | Sólo eco |
| 02 | Return Diagnostic Register | Excepción 01 |
| 03 | Change ASCII Input Delimiter | Excepción 01 (requiere ASCII) |
| 04 | Force Listen Only Mode | No entra en modo escucha |
| 0A | Clear Counters and Diagnostic Register | Vía hook; sin hook finge éxito |
| 0B–12 | Ocho contadores de línea serie (mensajes en bus, errores de comunicación, excepciones, mensajes al esclavo, sin respuesta, NAK, ocupado, desborde de caracteres) | Vía hook; sin hook devuelve 0 |
| 14 | Clear Overrun Counter and Flag | Excepción 01 |
| 05–09, 13, ≥15 | Reservados | Deben dar excepción |

Los ocho contadores deben llevarlos la propia librería según el diagrama de SL apéndice A (§6.1.2), no un hook: la información ya existe en `PortStats` y `ServerStats`.

**Mensajes de error (APP §7).** Los nueve códigos deben poder **emitirse** (servidor, pasarela, hooks) y **recibirse con nombre** (cliente): 01, 02, 03, 04, 05, 06, 08, 0A, 0B. Además, cualquier código no estándar recibido se entrega crudo, sin confundirse con un error local (A5). Texto legible para cada código y cada error local en inglés, y en español como opción de compilación (ver §6.4).

**Otras opciones de la norma que hoy faltan o están incompletas:**

- Broadcast correcto en cliente, servidor y pasarela (A3, A7), con *turnaround delay* (SL §2.4.1).
- Formato serie configurable: 8E1 por defecto, 8O1, 8N2 (SL §2.5.1); baudrate por defecto 19200 en clase *Regular* (SL §5).
- t1.5 dentro de la trama RTU (SL §2.5.1.1): hoy documentado como "no se aplica".
- Gestión de conexiones TCP: cierre de la más antigua sin uso, *timeout* de inactividad (TCP §4.2.1.1); *Unit Identifier* 0xFF y 0 (TCP §4.4.1.2).
- Pasarela con cola y con las excepciones 0A/0B (A3, A4).
- Reintentos del cliente: la norma los deja a la aplicación; ofrecerlos como opción explícita y apagada por defecto, nunca para escrituras salvo que el usuario lo pida.

### 2.3 RQ-1: TLS — lo que exige la norma (SEC)

Requisitos MUST que la implementación tiene que cumplir para poder llamarse "Modbus/TCP Security" (*mbaps*):

| Tema | Requisito | Ref. |
|---|---|---|
| Puerto | 802 (el 502 queda para TCP sin cifrar) | SEC §6 |
| Versión | TLS 1.2 o superior; prohibido negociar TLS 1.1, 1.0 o SSL | R-01, R-32, R-34, R-35 |
| Autenticación | **Mutua**, con certificados X.509v3. El servidor **debe** pedir certificado al cliente y **debe** rechazar el *handshake* si no lo recibe | R-02, R-03, R-06, R-07, R-08, R-10, R-41, R-44 |
| Cifrado mínimo | `TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256` con clave RSA; con ECC, curva P-256 y `TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256` | R-14, R-39, R-61, R-62 |
| Prohibido | `TLS_NULL_WITH_NULL_NULL`, HMAC-MD5, HMAC-SHA-1 | R-37, R-50, R-51, R-54 |
| Obligatorio | HMAC-SHA-256 (MAC y PRF); enviar la cadena completa de certificados; compresión nula | R-46, R-52, R-55, R-59 |
| Extensiones | *Maximum Fragment Length* con posibilidad de negociar 512 bytes; *Renegotiation Indication* | R-57, R-58, R-60 |
| Autorización por rol | Recomendada (SHOULD). Si se ofrece: el rol viaja en una extensión del certificado del cliente, OID `1.3.6.1.4.1.50316.802.1`, UTF8String, un solo rol; sin rol → rol nulo; la tabla roles→permisos es configurable y **no** puede estar fija en el código; el rechazo responde **excepción 01** | R-16…R-31, R-65 |
| Protocolo | El ADU MBAP no cambia por ir dentro de TLS | R-05 |

Consecuencia de diseño: TLS es un `Port` más (igual que anticipa `ARCHITECTURE.md`), pero el servidor necesita entregar al `Server` el **rol del cliente** asociado a cada conexión, y el `Server` necesita un punto de autorización previo a `Pdu::process`.

### 2.4 RQ-7: "todas las MCU" — qué es posible y qué no

El requisito se cumple con **un mismo código fuente y niveles de capacidad declarados**, no con todas las funciones en todas las placas. Hay un límite físico que el editor no puede resolver y que debe quedar documentado:

- **TLS no es viable en AVR de 8 bits** (Uno, Nano, Mega): el *handshake* exigido por SEC (ECDHE + RSA o ECDSA, AES-GCM, validación de cadena X.509) necesita decenas de kB de RAM; el Uno tiene 2 kB. Declararlo como límite conocido.
- **TCP en AVR** depende de un *shield* (W5x00) y deja poco margen en el Uno.
- Hoy ni siquiera el servidor RTU entra en el Uno (C5).

Niveles propuestos (el editor debe confirmar cada celda compilando, no suponiendo):

| Nivel | Ejemplos de placas | RTU / ASCII | TCP | TLS |
|---|---|---|---|---|
| S — 8 bits, ≤ 2,5 kB RAM | Uno, Nano, Pro Mini, Leonardo | Sí (tras C5) | Sólo con *shield* y mapa reducido | No (límite físico) |
| M — 8 bits, ≥ 8 kB RAM | Mega 2560, Nano Every | Sí | Con *shield* Ethernet | No |
| L — 32 bits sin red integrada | STM32 (Blue Pill, Nucleo), SAMD21, Due, Teensy, UNO R4 Minima, RP2040 | Sí | Con Ethernet externo o integrado | Según exista pila TLS con autenticación mutua para esa placa |
| X — 32 bits con red integrada | ESP8266, ESP32 (todas las variantes), Pico W, UNO R4 WiFi, Nano 33 IoT, Portenta, Opta | Sí | Sí | Sí, objetivo principal |

Reglas de portabilidad que el código debe cumplir:

1. `core/` y `services/` sin ningún `#include` de plataforma (ya se cumple; mantenerlo y verificarlo en CI).
2. Todo lo dependiente de plataforma vive en `transport/` detrás de `Port`, con plantillas sobre los tipos `Client`/`Server`/`Stream` de Arduino, sin `#if defined(ESP32)` fuera de los alias de conveniencia.
3. C++11 estricto (AVR), sin excepciones, sin RTTI, sin `std::function`, sin STL en el código de la librería (los tests de host pueden usarla).
4. Sin memoria dinámica en el camino de datos; hoy `TcpServerPort` usa `new` por conexión (N8).
5. Tamaños configurables por macros documentadas (`MODBUS_MAX_*`), con valores por defecto que entren en el nivel S.
6. Funciones opcionales desactivables en compilación (`MODBUS_ENABLE_FILE_RECORDS`, `…_DIAGNOSTICS`, `…_DEVICE_ID`, `…_ASCII`, `…_TLS`) para que el nivel S no pague lo que no usa. Activadas por defecto donde entren.
7. Textos constantes en *flash* (`PROGMEM`/`F()`) en AVR.

**Riesgos técnicos de TLS por plataforma, a investigar por el editor antes de diseñar** (el auditor no los verificó; son puntos de partida, no hechos):

- Servidor TLS con petición obligatoria de certificado de cliente: no todas las bibliotecas Arduino lo ofrecen. Puede hacer falta usar la pila subyacente (mbedTLS, BearSSL) directamente.
- Lectura de una extensión X.509 personalizada (el rol) del certificado del par: suele no estar expuesta por las clases `…ClientSecure`.
- Negociación de *Maximum Fragment Length* y fijación de TLS ≥ 1.2 y de la lista de cifrados.
- Reloj real para validar vigencia de certificados (NTP o RTC).
- Almacenamiento y provisión de claves y certificados sin dejarlos en el código fuente.

Entregable previo a escribir código TLS: `docs/en/design/TLS.md` con, por cada plataforma del nivel X, qué pila se usa y cuáles de los requisitos R-01…R-67 se pueden cumplir, con evidencia.

### 2.5 RQ-4, RQ-5, RQ-6: documentación

Ver §6. Resumen: hoy la documentación está sólo en inglés, no coincide con el código, no hay registro de cambios ni referencia de API.

## 3. Qué hay y qué falta — resumen ejecutivo

**Conservar** (está bien resuelto): la separación `core` / `transport` / `services`; `Port` como única costura; núcleo sin dependencias de plataforma; ausencia de memoria dinámica en núcleo y servicios; CRC y cálculo de t3.5; validación MBAP; estadísticas por puerto y servicio; tests de host con ASan/UBSan; los PDF oficiales y su licencia dentro del repositorio.

**Corregir** (existe y está mal): los 5 críticos, 11 desvíos, 9 medios y 11 observaciones de la auditoría.

**Construir** (no existe):

1. Transporte ASCII (si se aprueba D-1).
2. Transporte TLS conforme a SEC, con autorización por rol.
3. FC0B, FC0C, FC08 completo con contadores propios, FC2B/0E completo, hook MEI genérico (2B/0D), manejadores de códigos de usuario.
4. Métodos de cliente para 07, 08, 0B, 0C, 11, 18 y 2B/0E; varias sub-peticiones en 14/15.
5. Modo escucha, contadores de línea serie, registro de eventos de comunicación.
6. Formato serie configurable y t1.5.
7. Gestión de conexiones TCP conforme a la guía.
8. Cola en la pasarela; agregador para las cuatro áreas de datos con indicador de calidad.
9. Niveles de capacidad por plataforma, macros de activación y matriz de compilación real.
10. Documentación bilingüe, referencia de API, guías, registro de cambios, guía de migración desde 4.x.
11. Tests de conformidad, de límites, *fuzzing* e interoperabilidad.

## 4. Decisiones ya tomadas

| Tema | Decisión | Origen |
|---|---|---|
| A9 — FC08 | **Opción completa**: todas las sub-funciones públicas, modo escucha real, contadores llevados por la librería | RQ-2 |
| A11 — FC2B/0E | **Completo**: básico, regular y extendido (0x80–0xFF), acceso individual, paginación; nivel de conformidad calculado según lo que la aplicación registre (hasta 0x83) | RQ-2 |
| FC0B / FC0C | Se implementan; dejan de responder excepción 01 | RQ-2 |
| TLS | Entra en el alcance de 5.0, no es "fase posterior" | RQ-1 |
| Idiomas | Inglés principal, español completo | RQ-5 |
| AVR | Se mantiene como plataforma soportada para serie; por eso C5 es bloqueante | RQ-7 |

## 5. Decisiones abiertas — el editor debe elevarlas al propietario, no resolverlas solo

| ID | Pregunta | Recomendación del auditor |
|---|---|---|
| D-1 | ¿Se incluye el modo ASCII? | Sí. Lo exige la clase *Regular* de SL §5 y habilita FC08/03. Es un `Port` pequeño |
| D-2 | ¿Se acepta romper la API de `RegisterBank` (bloques contiguos sobre arreglos del usuario)? | Sí, ahora: 5.0 está en alfa y es el cambio que hace entrar la librería en el nivel S |
| D-3 | ¿Autorización por rol en TLS (SHOULD en SEC)? | Sí; sin ella TLS sólo cifra y autentica, no limita qué puede hacer cada cliente |
| D-4 | ¿Suite sólo-autenticación `TLS_RSA_WITH_NULL_SHA256` (R-67, SHOULD)? | Ofrecerla desactivada por defecto |
| D-5 | ¿Textos de error en español dentro del firmware o sólo en la documentación? | Opción de compilación (`MODBUS_LANG_ES`), inglés por defecto: no gasta *flash* a quien no lo pide |
| D-6 | ¿Qué placas concretas forman la matriz oficial de CI y cuáles se declaran "probadas en hardware"? | Mínimo: Uno, Mega 2560, Blue Pill, Nucleo-F4 con Ethernet, ESP8266, ESP32, ESP32-C3, Pico W, UNO R4 WiFi |
| D-7 | ¿Los comentarios del código y los identificadores van sólo en inglés? | Sí; el español vive en `docs/es/` |

## 6. Documentación exigida (RQ-4, RQ-5, RQ-6)

### 6.1 Estructura

```
README.md                  inglés (principal)
README.es.md               español; cada uno enlaza al otro en la primera línea
CHANGELOG.md               inglés
CHANGELOG.es.md            español
docs/
  en/                      idioma principal: fuente de verdad
    getting-started.md     instalar, cablear, primer servidor y primer cliente
    modbus-primer.md       el protocolo para quien no lo conoce
    api/                   una página por clase pública
    transports/            rtu.md, ascii.md, tcp.md, tls.md
    services/              server.md, client.md, gateway.md, aggregator.md
    errors.md              todos los códigos: significado, causa probable, qué hacer
    platforms.md           matriz de niveles, memoria, límites conocidos
    configuration.md       todas las macros MODBUS_*
    conformance.md         función × sección de la norma × test × desvíos
    migration-4x.md
    design/                architecture.md, tls.md, decisiones
  es/                      misma estructura, mismos nombres de archivo
  modbus/                  PDF oficiales + EULA (ya existe)
```

Los actuales `docs/ARCHITECTURE.md`, `ERRORS.md`, `PROTOCOL.md` y `TEST_MATRIX.md` se migran a `docs/en/` corregidos y se traducen.

### 6.2 Reglas

1. **Paridad de idiomas:** todo archivo de `docs/en/` tiene su par en `docs/es/`. Un cambio de comportamiento actualiza ambos en el mismo commit. CI falla si falta un par o si el par en español es más antiguo que el inglés (comparar un encabezado `<!-- source-rev: <hash corto del archivo en inglés> -->`).
2. **El código de la documentación compila:** cada bloque marcado `cpp` se extrae y se compila en CI contra la librería.
3. **Referencia de API generada del código:** comentarios Doxygen en inglés en cada clase, método, parámetro y macro pública: qué hace, unidades, rango válido, valor por defecto, qué devuelve, cuándo falla, sección de la norma.
4. **Cada error tiene tres cosas:** nombre en el código, texto corto en el firmware, y en `errors.md` causa probable y acción recomendada.
5. **Cada ejemplo** tiene bloque `USER SETTINGS`, diagrama de cableado en comentario, salida por `Serial` del resultado y del error, y un `README` en los dos idiomas.
6. **Términos:** glosario único inglés–español en `docs/es/glosario.md`; no traducir identificadores ni nombres de funciones de la norma.

### 6.3 Registro de cambios (RQ-6)

- Formato *Keep a Changelog* y versionado semántico. Secciones: *Added*, *Changed*, *Fixed*, *Removed*, *Security*, *Breaking*.
- **Todo commit que cambie comportamiento, API, límites o documentación agrega su línea en `[Unreleased]`** de ambos archivos. CI falla si un PR toca `src/` y no toca `CHANGELOG.md`.
- Cada entrada de corrección cita el ID de la auditoría: `Fixed: FC18 response byte count is now 2 bytes (audit A1, APP §6.18)`.
- Mensajes de commit en inglés, estilo *Conventional Commits* (el repositorio ya lo usa).
- Decisiones de diseño con impacto (D-1…D-7 y las que surjan) en `docs/en/design/decisions/NNNN-titulo.md` con contexto, decisión y consecuencias; traducidas.

### 6.4 Mensajes de error

`toString(Status)` y `toString(ExceptionCode)` en inglés con los nombres exactos de APP §7. Con `MODBUS_LANG_ES` (si se aprueba D-5), los mismos en español. En AVR, almacenados en *flash*.

## 7. Plan de trabajo

Reemplaza y amplía el §7 de la auditoría. **Orden estricto**; una fase no empieza hasta que el auditor cierre la anterior. Cada fase termina en una etiqueta `5.0.0-alpha.N`.

| Fase | Contenido | Hallazgos / requisitos | Se cierra cuando |
|---|---|---|---|
| **0 — Seguridad de memoria** | Críticos; presupuesto de pila; `Frame` único por camino | C1–C5, N10 | Sondas 1–4 con la salida esperada; presupuesto de pila AVR en CI; `RtuServer` corre en Uno |
| **1 — Conformidad de lo existente** | Desvíos y medios; separación `Status` / excepción; eco en cliente; broadcast; pasarela; identidad de conexión TCP | A1–A8, A10, M1–M9, N1–N7, N9, N11 | Anexo B de la auditoría completo; vectores del Anexo D como tests; lista CONF §9 en verde |
| **2 — API estable** | Configuración con nombres; resultados con motivo; `RegisterBank` por bloques (D-2); niveles y macros de activación; encabezado raíz | RQ-4, RQ-7, §2.4 | Revisión de API aprobada por el propietario; compila en toda la matriz D-6; `arduino-cli` compila cada carpeta de ejemplo |
| **3 — Protocolo completo** | FC08 completo con contadores y modo escucha; FC0B, FC0C; FC2B/0E completo; hook MEI; códigos de usuario; métodos de cliente faltantes; 8E1/8O1/8N2; t1.5; ASCII (D-1) | RQ-2, A9, A11, §2.2 | `conformance.md` sin celdas "no soportado" salvo las justificadas por nivel de plataforma; un test por función y por sub-función con vector de la norma |
| **4 — TCP completo** | Gestión de conexiones; *timeouts*; conexiones en arreglo fijo; adaptadores Ethernet y WiFi por plantilla | M6, N8, RQ-7 | Tests con sockets simulados; compila con Ethernet (W5x00, STM32) y WiFi (ESP, Pico W, R4) |
| **5 — TLS** | Documento de diseño; `TlsPort` cliente y servidor; autenticación mutua; rol y autorización; provisión de certificados | RQ-1, §2.3, D-3, D-4 | Tabla R-01…R-67 con estado y evidencia por plataforma; interoperabilidad contra un par de referencia en PC con OpenSSL (puerto 802, mTLS, rol) |
| **6 — Documentación bilingüe** | Estructura §6; referencia de API; guías; ejemplos completos; migración 4.x | RQ-4, RQ-5, RQ-6 | Reglas §6.2 automatizadas en CI y en verde |
| **7 — Validación y publicación** | *Fuzzing*; interoperabilidad con `pymodbus`/`libmodbus`; pruebas en hardware de la matriz; metadatos; `5.0.0-beta.1` | Todos | Informe de pruebas por placa; auditoría final sin hallazgos críticos ni altos |

La documentación no se deja toda para la fase 6: desde la fase 0, **cada cambio actualiza el registro de cambios y los documentos que toca** (§6.3). La fase 6 completa lo que falte y traduce.

## 8. Cómo se evalúa el trabajo

### 8.1 Definición de terminado, por cada cambio

Un cambio se considera terminado sólo si cumple todo:

1. Referencia el ID que resuelve (auditoría o RQ) en el mensaje de commit y en el registro de cambios.
2. Trae un test que **fallaba antes y pasa después**; el editor pega en el PR la salida de ambas ejecuciones.
3. `pio test -e native` y `pio test -e native-transport` en verde con ASan/UBSan.
4. Compilación estricta (`-Wall -Wextra -Wconversion -Wsign-conversion -Wshadow -Werror`) de `core/`, `services/` **y `transport/`**.
5. Compila en la matriz de placas vigente; se informa el uso de RAM y *flash* antes y después en al menos Uno y ESP32.
6. No aumenta el presupuesto de pila AVR ni agrega memoria dinámica en el camino de datos.
7. Documentación en inglés y español actualizada; ejemplos afectados recompilados.
8. Si toca comportamiento normativo, cita documento y sección de `docs/modbus/`.
9. No modifica ni elimina un test existente salvo que el test validara un comportamiento incorrecto, y en ese caso lo justifica con la sección de la norma.

### 8.2 Qué entrega el editor al cerrar una fase

- Lista de IDs cerrados, con el commit de cada uno.
- IDs **no** cerrados y por qué (no se omiten en silencio).
- Salida completa de tests y de la matriz de compilación.
- Tabla de memoria por placa.
- Desvíos respecto de este plan y decisiones tomadas, con su registro en `design/decisions/`.

### 8.3 Qué hará el auditor al recibirla

- Volver a ejecutar las sondas (`audits/auditoria-probes.cpp`, adaptadas si cambió la API) y comparar con el Anexo B.
- Leer el diff completo, no sólo el resumen.
- Verificar contra los PDF cada afirmación normativa nueva.
- Escribir sondas nuevas para lo agregado en la fase.
- Emitir `audits/…-fase-N-<fecha>.md` con veredicto: cerrada, cerrada con observaciones o devuelta.

### 8.4 Señales de alarma — motivo de devolución inmediata

- Tests debilitados, desactivados o adaptados para que pase un comportamiento no conforme.
- Funciones que responden "éxito" sin hacer lo que la norma dice (el patrón de FC08/04 y de los contadores sin hook).
- Documentación que describe una API distinta de la real, o sólo en un idioma.
- Plataforma declarada "soportada" sin compilación en CI, o "probada" sin informe de hardware.
- `#if defined(<placa>)` dentro de `core/` o `services/`.
- Cambios sin entrada en el registro de cambios.
- TLS con autenticación de un solo lado, verificación de certificados desactivada (`setInsecure()` o equivalente) en código o ejemplos, o claves privadas dentro del repositorio.

## 9. Riesgos principales

| Riesgo | Efecto | Mitigación |
|---|---|---|
| TLS conforme a SEC no disponible en alguna placa del nivel X | RQ-1 incumplido en esa placa | Documento de diseño antes de codificar; declarar por placa qué requisitos R-xx se cumplen; no llamar "Modbus Security" a lo que no lo sea |
| Protocolo completo no entra en el nivel S | RQ-2 y RQ-7 chocan | Macros de activación; `platforms.md` indica qué funciones entran en cada nivel |
| Dos idiomas que divergen | RQ-5 degradado con el tiempo | Paridad verificada en CI (§6.2, regla 1) |
| Alcance grande con API todavía inestable | Retrabajo | Congelar la API en la fase 2 antes de agregar protocolo y TLS |
| Dos agentes sobre el mismo repositorio | Cambios pisados | El auditor sólo escribe en `audits/`; el editor no modifica `audits/` |
