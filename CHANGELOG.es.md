# Registro de cambios

## [Sin publicar]

- **Corregido (quinta revisión externa):**
  - FC08/0A (Clear Counters and Diagnostic Register) ahora también pone en cero el contador de
    eventos que lee FC11, y el borrado mismo no se cuenta (APP 6.9). FC12 informa como cuenta de
    mensajes la de FC08/0B (APP 6.10); el contador aparte desaparece (−2 B de RAM en AVR).
  - El cliente comprueba que una respuesta FC08 repita la subfunción, y el dato en las
    subfunciones que lo repiten (00, 01, 03, 0A, 14) (APP 6.8.1).
  - El cliente comprueba el byte count de FC24 (2 + 2 × cantidad) y que no siga nada después de
    los valores (APP 6.18), y lo mismo en FC12 (byte count de al menos 6, APP 6.10) y FC17
    (APP 6.13).
- **Corregido (sexta revisión externa):** `AsciiPort` cuenta los caracteres que de verdad
  manda (2 × tamaño + 7: dos puntos, unidad, PDU, LRC, CR, LF; decía + 5), y un `:` en medio de
  una trama cuenta la trama abandonada como error de trama (Serial Line 2.5.2.1). Los sketches de
  la guía se cortan con un `#error` claro en una RP2040 con el núcleo Mbed, y la guía dice que el
  LED de la RP2040 Zero es un NeoPixel en GP16 (los sketches usan GP2). La fila 1 de
  `docs/es/TEST_MATRIX.md` coincide con la página en inglés.
- **Documentación (quinta revisión externa):** la sección RP2040 y este registro limitan el
  resultado de Mbed a la combinación medida; la guía enlaza la guía de instalación de Earle
  Philhower y extiende el renglón de consola de A5 a la Mega y la RP2040; los interruptores se
  cambian como opción de compilación, no con un `#define` en el sketch; las cifras AVR nombran el
  programa que las mide; la corrida ASCII del Nano queda marcada como prueba de compatibilidad
  fuera de Serial Line 2.5.2.

- **Documentación (cuarta revisión externa):** `docs/es/PLATFORMS.md` dice qué muestra la
  medición de la RP2040 con Mbed (la pausa que ve `Stream::available()`, no el silencio en la
  línea de Serial Line 2.5.1.1) y tiene las cifras AVR actuales; la guía nombra la RP2040 Zero y
  su paquete, suma la Mega y la RP2040 a la lista de placas y a la comprobación de consola; el
  README y el README de ejemplos ya no ofrecen Ethernet por cable en esta versión (previsto para
  la 5.1); `docs/es/TEST_MATRIX.md` dice que el Nano corrió ASCII en 8N1, no 7E1, y marca la
  etiqueta vieja LGT8F328P; `docs/es/BENCH.md` dice que el Nano 8N1 en el par 8E1 está fuera de
  Serial Line 2.5.

- **Agregado: RP2040 en la guía de primeros pasos** (núcleo de Earle Philhower): el bus en
  `Serial1` (GP1 RX, GP0 TX) y el USB libre para el monitor.  `docs/es/PLATFORMS.md` explica por
  qué RTU no funcionó con el núcleo Mbed y el `RtuPort` de esta librería (el sketch ve los bytes
  de a cuatro, separados 4,4 ms, más que t3.5 a 9600).  `MODBUS_MATRIX_RP2040=1 scripts/build_examples.sh` compila los cuatro sketches de
  la guía para una RP2040 Zero; CI no.  `docs/es/PLATFORMS.md` ya no dice que hay Modbus TCP por
  shield Ethernet: por ahora TCP es solo WiFi.
- **Agregado: Arduino Mega 2560 en la guía de primeros pasos y en la matriz.**  En una Mega,
  los sketches RTU de la guía ponen el bus en `Serial1` (pin 19 RX, pin 18 TX) y el USB queda
  libre para el monitor serie; 4 compilaciones más (175).
- **Documentación: `docs/BENCH.md` lista los nueve equipos del banco como son** (los dos Nano
  son ATmega328P, no clones LGT8F328P; el MAX485 con DE, el ESP8266, la Mega y la RP2040 están en
  el banco), el cableado describe el bus como está hoy y la versión en español tiene las
  secciones que le faltaban.  `docs/TEST_MATRIX.md` saca de "sin medir" lo que ya se midió y dice
  qué placas corrieron cada sketch de la guía.
- **Corregido (tercera revisión externa): tiempos y controles del cliente.**
  - Un broadcast que termina con el reloj exactamente en 0 conserva todo su turnaround
    (indicador explícito; el cliente RTU/ASCII usa 1 B más de RAM en AVR).
  - El tiempo de espera de respuesta empieza cuando el pedido ya se envió, no antes (Serial
    Line V1.02, 2.4.1).  Con `MODBUS_RTU_BACKGROUND_TX=1` también cubre la transmisión.
  - Los transaction id de TCP saltan un id que todavía espera respuesta cuando el contador
    da la vuelta (TCP Implementation Guide V1.0b, 4.4.1.2), también en las páginas de
    identificación.
  - FC21: la respuesta tiene que ser el eco del pedido entero; FC20: se comprueba el conteo
    global de bytes (APP 6.14, 6.15).
  - FC43/14 `readDeviceIdAll()` empieza en el objeto 0 y sigue el Next Object Id, 0xFF
    incluido (APP 6.21).
  - ASCII: `send()` falla si algún carácter de la trama no se pudo escribir (Serial Line
    V1.02, 2.5.2.1).
- **Corregido: los clientes serie dejaban de enviar durante 24,8 días después de 24,8 días
  encendidos.**  El turnaround de broadcast se guardaba como un vencimiento comparado con una
  resta con signo; cuando el reloj pasaba más de 2^31 ms de él (también desde el arranque, sin
  ningún broadcast) toda petición serie contestaba `Busy`.  Ahora es un tiempo transcurrido
  desde un inicio, que conserva su duración cuando millis() da la vuelta.
- **Corregido: el turnaround de broadcast empieza cuando la trama ya salió** (Serial Line
  V1.02, 2.4.1), no antes de `send()`.  Con `MODBUS_RTU_BACKGROUND_TX=1` un broadcast va por
  el camino bloqueante para que ese momento sea el fin real de la trama.
- **Corregido: una línea broadcast de la tabla que falla en forma definitiva (enlace perdido)
  termina ese pedido** en lugar de volver a la cola en cada vuelta: `pending()` pasa a falso y
  la falla cuenta una vez.  `Busy` (turnaround) la sigue dejando en cola sin contar falla.
- **Documentación: columna TCP de CONFORMANCE.md vuelta a correr el 2026-12-13.**  Pasan 68 de
  72; las otras cuatro (07, 11, 12, 17) dan la excepción 01 a propósito (solo línea serie).  La
  columna RTU no cambia.
- **Documentación: guía de primeros pasos y README revisados para principiantes.**  Pasos más
  cortos; cómo cargar, abrir el monitor serie y abrir un ejemplo; cómo alimentar el módulo
  RS-485 (5 V o 3,3 V, con MAX3485/SP3485 en placas de 3,3 V); la resistencia de 120 ohm que
  traen los módulos, marcada 121; el puerto COM en Windows; el README manda primero a la guía y
  marca las funciones 07, 0B, 0C y 11 como solo de línea serie.
- **Cambiado: por TCP el servidor contesta las funciones 07, 11 (0x0B), 12 (0x0C) y 17 (0x11)
  con la excepción 01.**  MODBUS Application Protocol V1.1b3, 6.7, 6.9, 6.10 y 6.13, las marca
  "Serial Line only"; un equipo que sigue la norma no las manda por TCP.  La función 08 se
  sigue contestando por TCP (la prueba de conformidad TCP, V3.0 sección 9, la prueba).  En
  línea serie no cambia nada, una pasarela TCP a RTU las sigue reenviando a sus esclavos serie,
  y el cliente las puede seguir mandando para ese caso.
- **Agregado: `Aggregator::addInput()`.**  Lee registros de entrada de un esclavo (FC04) hacia
  registros de entrada del mapa local, la misma tabla que tienen en el esclavo (APP V1.1b3,
  4.3); un SCADA los lee con FC04.  Hasta ahora el agregador solo leía registros holding.  La
  documentación también aclara que el agregador es una aplicación de `Server` y `Client`, no
  algo que definan los documentos de MODBUS, y remite a `Gateway` para leer y escribir los
  esclavos mismos.

- **Corregido: un `#define` de un tamaño en el sketch compilaba sin aviso con la forma
  equivocada.**  `MODBUS_MAX_PENDING`, `MODBUS_EASY_POLLS`, `MODBUS_MAX_ROUTES`,
  `MODBUS_MAX_SLAVES` y `MODBUS_GATEWAY_PENDING` dimensionan arreglos declarados en los
  encabezados y recorridos por el código de la librería; un valor distinto en el sketch hacía
  que no coincidieran (con un valor menor, la librería escribía fuera del arreglo del sketch).
  Ahora forman parte de `MODBUS_ABI`, y `Client`, `PollTable`, `Gateway` y `Aggregator` viven en
  ese espacio de nombres, así que el error es de enlazado, como con las opciones
  `MODBUS_ENABLE_*`.  Los nombres quedan `cfg_fr…_id…_dg…_ow…_bt…_mp…_ep…_mr…_ms…_gp…`.  Sin
  cambio de RAM ni de flash.

- **Guía de primeros pasos: índice del arreglo contra dirección Modbus.**  A3 explica que
  `aEscribir[0]` va al registro holding 2 porque `writeHolding()` ata el arreglo a la dirección
  2 (un lector esperaba `aEscribir[2]`), y A7 muestra cómo leer y escribir registros que no están
  seguidos (una línea por registro o por grupo seguido, escrituras a pedido con `request()`, o
  `client().writeSingle()`), porque un rango Modbus tiene que ser continuo y un hueco en él
  responde la excepción 02 (APP V1.1b3, 6.3, 6.12, 7).

- **Guía de primeros pasos, A5 y A6, por la prueba de A6 en el banco.**  El renglón "sigue sin
  contestar" de A5 pedía `SERIAL_8E1` en las dos placas, mientras que A6 pone todos los equipos
  en 8N1; ahora nombra el formato de cada parte.  A6 dice qué pasa cuando un MAX485 trae DE y RE
  en pines separados y no se unen (el receptor queda apagado y el esclavo nunca contesta,
  medido).

- **Guía de primeros pasos: nombres para el mapa y retornos comprobados.**  Los doce sketches
  de la guía (`First*` y `es/Primer*`) nombran el mapa con un `enum` (`REG_SEGUNDOS`,
  `REG_VALOR`, …), usan referencias (`segundos`, `valor`) y `modbus::Coil` para la bobina 0, y
  comprueban lo que devuelven `holding()`, `coils()`, `begin()` y las líneas de la tabla: si
  algo falla, el LED parpadea rápido (medido con `millis()`) y A5/B5 de la guía dicen qué
  significa.  La guía también avisa que los primeros renglones del maestro TCP pueden decir
  `el esclavo no contesta` o `escrituras aceptadas: no` mientras arranca, como se vio en el
  banco.  RAM en un Uno: de +1 a +3 B.

- **Agregado: transmisión RTU en segundo plano, opcional y apagada por defecto.**  Opción de
  compilación `MODBUS_RTU_BACKGROUND_TX=1`: `RtuPort::send()` deja la trama en el búfer del UART
  y vuelve, y `task()` suelta el pin de habilitación del driver cuando salió el último bit de
  parada (MODBUS over Serial Line V1.02, 2.5.1.1), así el `loop()` no queda quieto lo que dura
  la trama.  Solo si la trama entera entra en el búfer del UART; si no, y con 0, `send()`
  bloquea como antes.  Con 0 el código y la RAM no cambian; el interruptor forma parte de
  `MODBUS_ABI`, así que los nombres de espacio terminan en `_bt0`/`_bt1`.  Ver
  `docs/es/PROTOCOL.md`.

- **Documentación: citas verificadas contra los documentos oficiales.**  `docs/es/TLS.md`: la
  regla de la excepción 01 ante un rechazo de autorización es R-31 (decía R-65, que es "un solo
  rol por certificado"); se agregan R-48/49 y R-53.  El 8N1 de SoftwareSerial se rotula igual en
  todos lados, como fuera de MODBUS over Serial Line V1.02, 2.5.1.  `docs/es/PROTOCOL.md`:
  FC07, 08, 0B, 0C y 11 por TCP son una extensión de compatibilidad (APP las marca "Serial Line
  only"), y cómo funcionan los tiempos RTU con un `Stream&`.
- **ESP8266: sin aviso de obsoleto con el núcleo 3.x.**  `TcpServer` usa
  `WiFiServer::accept()` donde el núcleo lo tiene; el envoltorio sobre `available()` queda para
  el núcleo 2.x.

- **Documentación: cifras al día y verificadas.**  Cliente RTU en AVR 983 B (`docs/AVR.md` decía
  980 y la página en español 979), STATUS en español 668/983/679/994 B (decía 665/980/676/991),
  171 compilaciones de ejemplos (decía 26/26), fila de hardware con la corrida de conformidad
  del 2026-12-12.  `scripts/check_figures.sh` ahora controla también STATUS y README en
  español, la línea del cliente de `docs/AVR.md` en los dos idiomas y la cantidad de pruebas
  distintas.

- **Pruebas: los diagnósticos de UBSan ahora hacen fallar la prueba.**  Los entornos de host
  compilan con `-fno-sanitize-recover=undefined`; antes UBSan imprimía un `runtime error`
  solo en la salida detallada y el trabajo seguía en verde.  El primero que atrapó estaba en
  los auxiliares de las pruebas (`memcpy` desde un puntero nulo con tamaño 0), ya protegido.

- **Corregido: el ejemplo `Aggregator`.**  Su espejo era un bloque holding de lectura y
  escritura, así que lo que escribía un SCADA lo pisaba el sondeo siguiente sin aviso; ahora es
  `BlockAccess::ReadOnly` y una escritura responde la excepción 02 (APP V1.1b3, 4.3 y 7; la
  librería lo refresca con `update()`).  En ESP32 abría `Serial1` sin pines (en un ESP32
  clásico caen en los pines de la flash): ahora GPIO18/17 con `#ifndef MB_RX/MB_TX`, como los
  demás ejemplos; en ESP8266 usaba `Serial1`, que solo transmite: ahora `Serial`.  Las
  credenciales WiFi usan `#ifndef WIFI_SSID/WIFI_PASSWORD`.  Los ejemplos que pasaban `true`
  como polaridad de DE ahora dicen `modbus::DePolarity::ActiveHigh` (mismo valor).

- **Corregido: un pedido en la cola de la pasarela podía trabar la cola.**  Si el cliente de
  subida lo rechazaba por algo que no fuera `Busy` (por ejemplo, se cortó el enlace de
  subida), quedaba en la cabeza de la cola y nunca se respondía.  Ahora se responde con la
  excepción 04, como ya hacía el camino directo, y se descarta.

- **Corregido: el servidor ejecutaba broadcast que no eran escrituras.**  MODBUS over Serial
  Line V1.02, 2.1: los pedidos broadcast "son necesariamente órdenes de escritura".  Un FC08/04
  en broadcast ponía a todos los servidores en solo escucha y un FC17 en broadcast escribía.
  Ahora el servidor ejecuta en broadcast solo FC05/06/0F/10/15/16 e ignora el resto.  El
  cliente también permite FC15 (escribir registro de archivo) en broadcast, porque es una
  escritura.  Lo encontró una revisión externa de `ab6c8d0`.

- **Corregido: ASCII aceptaba una trama con medio byte antes de CR LF.**  MODBUS over Serial
  Line V1.02, 2.5.2: cada byte se manda como dos caracteres hexadecimales.  Una cantidad
  impar de caracteres ahora es error de trama, aunque el LRC de los bytes completos sea
  correcto.  Lo encontró una revisión externa de `ab6c8d0`.

- **Corregido: el cliente TCP exigía que la unidad de la respuesta coincidiera también con la
  unidad 0xFF.**  MODBUS Messaging on TCP/IP Implementation Guide V1.0b, 4.4.1.3: con un
  servidor conectado directo a TCP/IP, el Unit Identifier "no es significativo (valor 0xFF) y
  debe descartarse".  Ahora se acepta un servidor que contesta a 0xFF con otra unidad; a
  través de una pasarela la unidad tiene que coincidir.
- **Corregido: se aceptaba una respuesta de excepción de más de dos bytes.**  APP V1.1b3, 7:
  la respuesta de excepción es el código de función y el código de excepción.  Ahora es
  `BadFrame`.  Los dos los encontró una revisión externa de `ab6c8d0`.

- **Corregido: aviso de parámetro sin usar en `Pdu::process()` en ATmega328P**
  (diagnósticos fuera) cuando un sketch compila con `-Wextra`.

- **Documentado: `request()` no cuenta.**  Las llamadas hechas antes de que la línea salga
  se funden en un solo turno; una llamada hecha mientras la línea está en el bus agrega un
  turno más.  `docs/es/API.md` explica cómo mandar cada orden una vez (esperar a que
  `pending()` sea `false`, mirar `ok()`), y una prueba de host fija el comportamiento.  Lo
  encontró una revisión externa de `ab6c8d0`.

- **Corregido: un maestro serie mandaba peticiones a las unidades 248-255.**  MODBUS over
  Serial Line V1.02, 2.2, reserva esas direcciones.  `Client` ahora las rechaza en línea
  serie con `InvalidArgument` y no manda nada; por TCP la unidad 255 sigue permitida.  Lo
  encontró una revisión externa de `ab6c8d0`.

- **Corregido: el acceso por flujo de FC43/14 no reiniciaba en el objeto 0 ante un Object Id
  desconocido.**  MODBUS Application Protocol V1.1b3, 6.21: si el Object Id no coincide con
  ningún objeto conocido, el servidor responde como si se hubiera pedido el objeto 0.  El
  servidor empezaba en el id pedido y devolvía los objetos siguientes, o la excepción 02.
  Un read code por encima del nivel de conformidad ahora se responde al nivel real, como
  pide 6.21.  `deviceIdConformity()` por defecto ya no declara 0x83 para cualquier equipo:
  sigue los objetos que devuelve `deviceId()` (0x81, 0x82 o 0x83).  Un equipo que lo
  redefine conserva su valor.  Lo encontró una revisión externa de `ab6c8d0`.

- **Cambiado: escribir en un bloque de sólo lectura o con el banco bloqueado responde la
  excepción 02, no la 03.**  MODBUS Application Protocol V1.1b3, sección 7: 02 significa que
  la dirección no es permitida para esa petición y 03 que la petición está mal formada; la
  misma sección aclara que 03 no significa que un valor enviado para guardar esté fuera de
  lo que espera la aplicación.  Un maestro que esperaba 03 en un registro de sólo lectura
  tiene que esperar 02.  La documentación de `WriteValidator` ahora dice que el protocolo no
  tiene excepción para un valor rechazado por una regla de la aplicación, que 06 significa
  ocupado (reintentar más tarde) y 04 un fallo real, y sugiere informar el rechazo en un
  registro de estado.  Lo encontró una revisión externa de `ab6c8d0`.

- **Corregido: `EasyRtuMaster` y `EasyRtuSlave` no andaban juntos tal como venían.**  El
  maestro le pedía a la unidad 2 HR0–HR8 y escribía HR6; el esclavo es la unidad 1 con
  HR0–HR2 y COIL0, y `examples/README.md` decía que corrían uno contra el otro.  Ahora los
  dos son la unidad 1, el maestro lee HR0–HR2 y ordena COIL0, y en ESP32 los dos usan
  `Serial1` en GPIO18/17 como los demás ejemplos.  La orden del maestro cuenta como
  entregada solo cuando el esclavo la confirma, con hasta `MAX_TRIES` intentos separados por
  `RETRY_MS` (MODBUS over Serial Line V1.02, 2.4.1; TCP Implementation Guide V1.0b,
  4.4.1.4); antes, una escritura fallida no se volvía a mandar nunca.  Lo encontró una
  revisión externa de `ab6c8d0`.

- **Corregido: `request()` en una línea periódica no hacía nada.**  Devolvía `true`, pero la
  tabla solo miraba el pedido en las líneas a pedido, así que la demanda del sketch no
  generaba ni un pedido ni una respuesta hasta que vencía el período.  El modelo de cliente
  de la MODBUS Messaging on TCP/IP Implementation Guide (V1.0b, 4.4.1, figura 11) convierte
  cada demanda de la aplicación en un pedido y una confirmación; la guía de línea serie
  (V1.02, 2.4.1) manda un pedido a la vez.  Ahora `request()` le da a una línea periódica un
  turno extra apenas el bus está libre, también cuando la línea está frenada por fallas, y
  el período sigue desde ahí.  Lo encontró una revisión externa de `ab6c8d0`.
- **Nuevo: `pending(line)`** en `PollTable` y `ModbusRtuMaster`: `true` desde `request()`
  hasta que llega la respuesta o vence el tiempo, para que el sketch sepa cuándo `ok()` y
  `lastResult()` describen el pedido que hizo.  Sin RAM en AVR: lee las marcas que la línea
  ya tiene.

- **Guía de primeros pasos, sección A6: dejar el USB libre en un Uno o un Nano.**  Un
  estudiante quiere el monitor serie mientras aprende, y un Uno o un Nano solo tienen el
  puerto serie del USB.  El par nuevo `FirstRtuSlaveSoftSerial` / `FirstRtuMasterSoftSerial`
  (en español: `es/PrimerEsclavoRtuSoftSerial` / `es/PrimerMaestroRtuSoftSerial`) pone el bus
  en SoftwareSerial y muestra en el monitor.  La guía dice el precio sin vueltas:
  SoftwareSerial solo manda 8N1, el estándar pide 8E1 u 8N2, así que todos los equipos de ese
  bus tienen que estar en 8N1, y es para aprender, no para un bus real.  `docs/PINS.md` y
  `docs/API.md` citan ahora la última medición de SoftwareSerial en lugar de la anterior
  (57600 funcionó).  Matriz: 8 más (171).

- **Guía nueva `docs/es/GETTING_STARTED.md`** (inglés: `docs/GETTING_STARTED.md`): un esclavo
  con cuatro registros y cuatro bobinas y un maestro que los lee y los escribe, paso a paso,
  por RS-485 (parte A) y por WiFi (parte B), con qué tenés que ver y qué revisar si no
  funciona.  Cuatro pares de ejemplos nuevos son los sketches terminados: `FirstRtuSlave`,
  `FirstRtuMaster`, `FirstTcpSlave`, `FirstTcpMaster` (en español: `es/PrimerEsclavoRtu`,
  `es/PrimerMaestroRtu`, `es/PrimerEsclavoTcp`, `es/PrimerMaestroTcp`).  Antes no había un
  maestro TCP en la familia de lectura y escritura.  Los sketches RTU tienen `MB_DE_PIN` para
  un módulo MAX485, y los cuatro `MB_LED` para placas cuyo LED no es un LED común.  `scripts/check_guide.sh`, que corre
  dentro de `check_examples.sh`, falla cuando el código de la guía deja de ser el de los
  ejemplos.  La matriz compila 36 más (163).
- **Corregido: `SlaveReadWrite` y `SlaveReadWriteCore` no le daban los pines al ESP32.**
  Abrían `Serial1` sin ellos, así que en un ESP32 el bus quedaba en los pines por defecto del
  núcleo, no en GPIO18/17 como los demás ejemplos.  Lo mismo en los pares en español.

- **Página nueva `docs/es/CONFORMANCE.md`** (inglés: `docs/CONFORMANCE.md`): las
  comprobaciones de la MODBUS TCP Conformance Test Specification V3.0 corridas en una
  ESP32-S3 por TCP y, con los mismos criterios, en una STM32F411 por RTU.  72 de 72 casos
  en cada una.  Es una corrida del proyecto, no un certificado.

- **Corregido: una conexión cortada con reset podía dejar mudo a un servidor TCP en ESP32.**
  `connected()` en Arduino-ESP32 responde mirando `errno`, y una llamada que falla en un socket
  deja su error ahí para la próxima pregunta sobre cualquier otro.  Después de un reset, el
  servidor podía tomar por cerrada una conexión recién aceptada (el cliente recibía un reset),
  darle a una nueva el lugar de un cliente vivo, o leer un pedido y no contestarlo.  Ahora el
  servidor limpia `errno` antes de preguntar, y un lugar está libre solo cuando la librería lo
  liberó.  Con el pool lleno, primero cede su lugar un cliente que ya se fue, contado en
  `disconnects()`, antes de cualquier desalojo.  Tres pruebas en host lo reproducen; fallan con
  el código anterior.
- **Ejemplo nuevo `ClienteTodasLasFunciones`** (inglés: `ClientAllFunctions`): un maestro RTU
  que manda todos los códigos de función públicos una vez, contra `ServidorTodasLasFunciones`,
  e informa cada respuesta por consola o, en las placas que no tienen, en el LED.  Sin
  `delay()`; 1143 B de RAM en un Uno.  Doce compilaciones más en la matriz.

- **Página nueva `docs/es/FUNCTION_CODES.md`** (inglés: `docs/FUNCTION_CODES.md`), para quien se
  encuentra con Modbus por primera vez: las cuatro tablas, la forma de un mensaje, las
  excepciones, y cada función con los bytes del ejemplo impreso en la especificación y su
  número de sección.  Enlazada desde el README junto a la tabla de funciones soportadas.

- **El time-out entre caracteres de RTU por encima de 19200 Bps es el de 750 us de la
  especificación.**  *MODBUS over Serial Line* V1.02, 2.5.1.1: por encima de 19200 Bps "se
  recomienda usar un valor de 750 us para el time-out entre caracteres (t1.5) y un valor de
  1,750 ms para el retardo entre tramas (t3.5)".  El retardo entre tramas ya lo seguía; t1.5
  seguía siendo 1,5 tiempos de carácter, 143 us a 115200, así que una pausa de 400 us dentro
  de una trama la descartaba.  Sin costo de RAM.
- `docs/es/API.md`: el formato serie tal como lo fija el mismo documento (paridad par por
  defecto, dos bits de parada sin paridad) y qué implica para SoftwareSerial.

- **Servidor TCP puesto en línea con la Guía de Implementación de Mensajería sobre TCP/IP
  (V1.0b)**, leída sección por sección contra el código:
  - *Identificador de Unidad* (4.4.1.2): un servidor al que se llega directo por TCP ahora
    contesta la unidad 0 además de la 0xFF y la propia.  La guía: "el valor 0 también se acepta
    para comunicarse directamente con un dispositivo MODBUS/TCP".  Antes se quedaba callado, y
    en TCP el silencio es un timeout del cliente.
  - *Identificador de Protocolo* (4.4.2.2): un mensaje con identificador de protocolo distinto
    de 0 "simplemente se descarta" — se lee hasta el final y se tira — y la conexión sigue
    abierta.  Antes se cerraba la conexión.  Un largo fuera de 2..254 la sigue cerrando.
  - *Keep-alive* (4.3.2): "se recomienda habilitar la opción KEEPALIVE en las conexiones de
    cliente y de servidor".  Las conexiones aceptadas y las salientes lo llevan en ESP8266 y
    ESP32, con las cifras de la guía (dos horas de inactividad, una sonda cada 75 s, ocho
    sondas).  `setKeepAlive()` nuevo en los puertos de servidor y de cliente;
    `setKeepAlive(0)` lo apaga.
  - La sección citada para "se cierra la conexión más vieja sin uso" es la 4.2.1, no la 4.3.2.

- **Cambio: un servidor TCP lleno cierra la conexión más vieja sin uso**, como recomienda la
  Guía de Implementación de Mensajería MODBUS sobre TCP/IP (V1.0b, 4.2.1: "se cierra la
  conexión más vieja sin uso").  Antes, a un quinto cliente se lo rechazaba salvo que alguna
  conexión llevara 30 s inactiva; en el banco, a clientes que conectan, preguntan y se van en
  ráfaga se los rechazaba más o menos una vez de cada diez (32 de 300), porque el servidor
  todavía no había notado que los anteriores ya no estaban.  Una conexión en medio de una
  petición nunca es la que se cierra.  `evictIdleMs` conserva su lugar en el constructor pero
  su valor por defecto ahora es 0 (cualquier conexión que no esté en medio de una petición
  cuenta como sin uso) y **0 ya no significa "nunca"**: para eso está
  `setEvictIdleMs(kNeverEvict)`, y `setEvictIdleMs(30000)` da el comportamiento anterior.
  Contador nuevo `evictions()`.

- **Una respuesta TCP sale en una sola escritura.**  La cabecera MBAP y el PDU eran dos
  llamadas a `write()`; con Nagle apagado son dos segmentos, y un cliente que lee una vez veía 7
  bytes y daba la respuesta por incompleta (medido en una ESP32-S3).  Servidor y cliente mandan
  ahora la ADU entera en una llamada.  Las placas con 2 KB de RAM conservan las dos escrituras,
  para ahorrar 260 bytes de pila.  Un cliente correcto igual tiene que leer hasta completar el
  largo que anuncia la cabecera.
- **`RegisterBank bank(blocks);`** — la capacidad sale del arreglo.  Escribirla dos veces
  permitía declarar `blocks[4]` y `bank(blocks, 5)`; el banco escribía fuera del arreglo y una
  ESP32-S3 se colgaba en `begin()`.  Los ejemplos y la documentación usan la forma nueva.  El
  constructor de dos argumentos queda para almacenamiento que no es un arreglo, sin argumentos
  por defecto; `RegisterBank()` es el banco vacío.  Sin cambio de RAM en AVR.
- **Ejemplos: la clave del WiFi y los pines del UART se pueden fijar desde la compilación.**
  `WIFI_SSID`, `WIFI_PASSWORD`, `MB_RX` y `MB_TX` están ahora con `#ifndef`, en 23 ejemplos
  (`-DMB_RX=4 -DMB_TX=5`).  En ESP32 el valor por defecto es GPIO18/17 en todos; los ejemplos de
  pasarela usaban GPIO16/17, que en una ESP32-CAM o una WROVER son de la PSRAM, y el README de
  los ejemplos lo dice.
- `docs/es/AVR.md`: SoftwareSerial medido en un Nano: sin errores hasta 57600 baudios, 6 fallos
  en 200 consultas a 115200.

- **Corregido: un cliente que mandaba parte de la cabecera MBAP y se iba se quedaba con su
  ranura TCP.**  El PDU ya tenía plazo (`frameTimeoutMs`, 1 s); la cabecera de 7 bytes no tenía
  ninguno.  Cuatro clientes así llenaban las cuatro ranuras y el servidor rechazaba toda conexión
  nueva hasta que el desalojo por inactividad de 30 segundos liberaba una.  Medido en una
  ESP32-S3 con el ejemplo `TcpServer` tal como está publicado: ocho conexiones que mandan 4
  bytes y después cinco consultas normales, contestó 0 de 5 y volvió a los 30 s.  En
  Arduino-ESP32 `connected()` no informa el cierre mientras haya bytes sin leer, así que sólo un
  reloj puede liberar la ranura.  Ahora la cabecera tiene el mismo plazo que el PDU, contado
  desde su primer byte; un cliente que conecta y se queda callado no se ve afectado.  Tres
  pruebas de host nuevas; las dos que describen la falla fallan con el código viejo.

- **No queda ningún `delay()` en los ejemplos.**  Quince de los ejemplos viejos lo usaban en
  tres lugares: esperando el WiFi en `setup()` (un sketch sin red quedaba colgado ahí para
  siempre), esperando la hora en los dos ejemplos de TLS, y haciendo parpadear el LED después de
  un `begin()` fallido.  Ahora la parte de red arranca desde `loop()`, una vez, cuando el WiFi
  está arriba; la espera de la hora es una ventana de diez segundos que se revisa en cada pasada;
  y el parpadeo de error se calcula con `millis()`.  La librería nunca tuvo un `delay()`.
- Control nuevo `scripts/check_no_delay.sh`, que corre `check_examples.sh`: un `delay()` en un
  ejemplo o en `src/` hace fallar la compilación.  `delayMicroseconds()` sigue permitido sólo en
  los transportes serie, para los tiempos de bus que describe `docs/es/PROTOCOL.md`.

## [5.0.0-beta.3] — 2026-12-11

Todo lo publicado entre el 2026-12-02 y el 2026-12-11, cerrado como una sola versión.  Los
bloques de abajo van en orden inverso, el más nuevo primero, cada uno con el día en que se hizo.

### 2026-12-11 — un esclavo que responde a toda la tabla de funciones

- **Ejemplo nuevo `ServerAllFunctions`** (en español: `es/ServidorTodasLasFunciones`).  Un esclavo
  RTU con la tabla de la sección 5.1 arriba y, por fila, qué necesita: nada, ganchos, o una
  opción de compilación.  La clase de ganchos tiene un comentario por método que dice qué código
  de función lo llama.  Compila en Uno, Nano, ESP8266, ESP32, ESP32-S3 y Black Pill F411; en un
  Uno usa 838 B de RAM con las opciones por defecto y 945 B con los tres grupos opcionales
  encendidos.
- **F-20, corregido.**  Leer registro de archivo (FC 20) y Escribir registro de archivo (FC 21)
  respondían excepción 03 a un subpedido con tipo de referencia distinto de 6.  Los diagramas de
  estado de la especificación (APP, figuras 24 y 25) ponen el tipo de referencia junto al número
  de archivo y de registro: excepción 02.  Ahora la librería responde 02.  Lo encontró la
  batería de tramas armadas a mano sobre placas reales, y fue el único desvío que encontró en
  toda la tabla.  Un maestro que envía un tipo de referencia válido no nota ningún cambio.
- `README.md` y `README.es.md` ahora traen arriba la tabla de funciones soportadas: los 19
  códigos públicos, qué necesita el esclavo para cada uno (nada, ganchos o una opción de
  compilación) y la llamada del maestro que lo envía.
- `ACKNOWLEDGMENTS.md` y los dos README nombran toda la cadena de la que sale la línea 4.x, con
  enlaces: el original de André Sarmento Barbosa, la bifurcación de Alexander Emelianov, y la
  bifurcación que este autor hizo de la de Emelianov.  Antes el texto apuntaba sólo a la última,
  como si fuera el origen.
- `examples/es/README.md`: los cuatro ejemplos RTU nuevos figuran como aptos para STM32.  Dos de
  ellos corrieron en una Black Pill F411 real el 2026-12-11, tal como están publicados.

### 2026-12-11 — una opción de compilación escrita en el sketch ya no compila

- **T-1, seguro.**  `MODBUS_ENABLE_FILE_RECORDS`, `_DEVICE_ID`, `_DIAGNOSTICS` y `_ON_WRITE`
  sólo funcionan como opciones de compilación.  Escritas como `#define` en el sketch llegaban al
  sketch y no a la librería, y los dos quedaban en desacuerdo sobre `sizeof(modbus::Server)`
  (82 B contra 147 B en un Uno) sin ningún mensaje.  Ahora `modbus::Server` vive en un espacio de
  nombres en línea cuyo nombre sale de las cuatro opciones (`MODBUS_ABI`), y esa compilación se
  detiene en el enlazador con
  ``undefined reference to `modbus::cfg_fr0_id0_dg1_ow1::Server::Server(...)'``.  El código que
  escribe `modbus::Server` no cambia.  Costo en un Uno: 0 B de RAM, 0 B de flash.
  `scripts/check_abi_guard.sh` lo mantiene cierto en el CI.
- **E-7.**  Todo ejemplo que maneja el LED de la placa compila en "ESP32 Dev Module", cuyo
  núcleo no define `LED_BUILTIN`.
- **E-8.**  En STM32 los ejemplos nuevos usan `Serial1`, que existe sin opciones de compilación,
  e imprimen por consola sólo cuando la placa tiene activado el USB CDC.

### 2026-12-10 — historia reescrita, y qué es este repositorio

La historia de este proyecto se reescribió el 2026-12-10, antes de volver a publicar el
repositorio con el mismo nombre.  Se quitaron cuatro cosas de todos los commits:

- una **clave privada** del cliente TLS del laboratorio, que se había commiteado por error; la CA
  que la respaldaba queda abandonada y se generó una nueva, así que ningún certificado de la
  historia vieja lleva a ningún lado;
- la **evidencia de banco** (182 archivos con números de serie USB, una MAC y rutas locales);
- un **PDF de terceros** que no es un documento de la Modbus Organization;
- el **material de auditoría y las herramientas de banco**: informes, sondas, estado de los
  hallazgos, firmwares de banco, baterías y scripts de medición.

El alcance de este repositorio ahora es explícito: la librería, sus ejemplos, su documentación y
los controles que las compilan.  La auditoría y el banco quedan con sus autores; `CONTRIBUTING.md`
explica por qué.

**Todos los identificadores de commit citados antes de esta fecha cambiaron.**  Nada más del
código cambió: el árbol en este commit es el mismo código que se probó, con los mismos resultados.

### 2026-12-10 — ejemplos bilingües y el arreglo de ESP8266

Seis ejemplos en inglés y español, la guía de migración, y el primer defecto que encontró la
matriz de ejemplos.

#### Corregido

- **A12-1** `ModbusEasy.h` no compilaba en ESP8266.  Las dos sobrecargas de `begin()` de la
  capa fácil le pasaban un `config` de 32 bits a `uart_->begin()`, donde el parámetro es el
  `enum class SerialConfig` de 8 bits.  El arreglo es la conversión que
  `RtuPort::configureSerial()` ya hacía.
- Los ejemplos núcleo armaban el puerto sobre `Serial` y abrían `MB_SERIAL`, lo que en un AVR
  dejaba el `DE` del MAX485 flotante y tumbaba el bus entero.  `check_examples.sh` ahora falla
  si los dos no coinciden.
- Faltaba `pinMode(LED_BUILTIN, OUTPUT)` en todos los ejemplos de esclavo, así que la línea
  READ movía una resistencia de pull-up en vez de un LED.
- Los ejemplos de maestro imprimían por `Serial` donde `Serial` es el bus, y eso mandaba texto
  al par RS-485.  Donde el bus es dueño de `Serial` la consola ahora no hace nada y el
  resultado se ve en `LED_BUILTIN`.

#### Agregado

- `SlaveReadWrite`, `SlaveReadWriteCore`, `MasterReadWrite`, `MasterReadWriteCore`,
  `TcpSlaveReadWrite` y `RtuToTcpBridge`, cada uno en inglés y en español.  Las dos variantes
  de un par corren el mismo `loop()`.
- `docs/MIGRATION.md` y `docs/es/MIGRATION.md`: la tabla desde `modbus-esp8266`,
  `SimpleModbusSlave` y `SimpleModbusMaster` hasta esta librería.
- `scripts/check_examples.sh`: el par existe en los dos idiomas, el `loop()` entra en 25 líneas
  de código, los dos idiomas tienen la misma cantidad de líneas de código, el puerto serie y
  `begin()` nombran el mismo objeto, y los comentarios en español están en español.

#### Medido en placa

- ejemplo de esclavo: ESP8266 **5/5**, Nano por SoftwareSerial **5/5**
- ejemplo de maestro: **7198 tramas en 10 minutos, 0 errores de CRC, 0 líneas en fallo**
- esclavo TCP: ESP32-CAM **6/6**

### 2026-12-05 — sesión de banco y auditoría 9

Dos defectos de la librería encontrados al correrla en cuatro placas, y el banco
el banco que los encontró, el 2026-12-05.  Los informes que describen el método no se
publican; lo que cambió cada hallazgo está abajo.

#### Corregido

- **R8-1** el receptor RTU ya no ata los límites de trama al período del `loop()`
  del sketch.  `task()` medía t1.5/t3.5 desde el momento en que **leía** cada byte,
  así que un `loop()` de más de 1,5 caracteres parecía un hueco en la línea y la
  trama se descartaba: a 9600 bps bastaban 1,7 ms de bucle para dejar de responder,
  y a 115200 el límite era de 142 us.  Un sketch que sondea un sensor no funciona
  así.  Ahora el silencio se mide sólo cuando el búfer de recepción está vacío, y
  en el caso ambiguo decide el CRC.  **Cambio de comportamiento:** un sketch con
  `loop()` lento empieza a responder; el límite pasa a ser el búfer de recepción
  de la UART (64 B en AVR, 256 B en ESP32), documentado en `docs/es/PROTOCOL.md`.
  Confirmado en hardware: un esclavo con `delay(2)` en `loop()` pasa 36 de 36 de
  la batería de auditoría y 200 de 200 peticiones, donde el receptor anterior
  respondía 0 de 50 en cuanto el bucle tardaba 1 ms.
  Coste: un `bool` de RAM.
- **A9-2** `TcpServerPort` consulta `connected()` sólo cuando todavía no llegó el
  trozo de trama que se espera.  En Arduino-ESP32 `connected()` lee `errno` tras un
  `recv()` de longitud cero, y un `recv()` que devuelve datos no lo limpia, así que
  un socket con bytes pendientes podía cerrarse por un error de otra conexión: una
  petición partida en dos escrituras TCP se reseteaba de forma intermitente.
  Medido después del cambio: 30 de 30 rondas del escenario que fallaba.  El nuevo
  `PortStats::disconnects` cuenta los cierres que la librería no pidió.
- **E-1** `SERIAL_8E1` vale 1041 en STM32 y un parámetro `uint8_t` lo truncaba a
  17, así que la UART se configuraba mal en ARM.  El parámetro de formato serie es
  `uint32_t` en toda la cadena.  **Compatibilidad:** cualquier sketch que pase un
  formato de más de 8 bits ahora funciona; los valores más estrechos se comportan
  igual que antes.

#### Corregido

- **Los puertos RTU y ASCII no configuran ningún pin de la línea serie.**
  `pinMode()` sobre un pin que un UART usa lo desconecta del periférico: en ESP32
  el pin sale de la matriz GPIO y la línea queda muda; en STM32 sale de la función
  alternativa y el receptor no ve nada.  Medido con un ESP32-S3 por TTL directo a
  un STM32F411: con la llamada, 0 de 198 peticiones respondidas; sin ella, 1000 de
  1000.  `test_rtu_does_not_touch_uart_pins` lo fija.

#### Corregido

- **El interruptor de RAM pequeña ya no depende del nombre del chip.**  `Config.h`
  decidía si compilar ficheros, identificación de dispositivo y diagnósticos con
  `#if defined(__AVR_ATmega328P__) || defined(__AVR_ATmega168__)`.  Un clon no
  define eso: un LGT8F328P tiene los mismos 2 KB de RAM que un ATmega328P pero otro
  core, así que las protecciones no se aplicaban y los ficheros seguían activos en
  una placa que no puede pagarlo.  Ahora se le pregunta al compilador:
  `((RAMEND - RAMSTART) <= 2048)`, que cubre el ATmega328P, el ATmega168 y
  cualquier clon con el mismo presupuesto.  Verificado compilando el mismo sketch
  para `atmelavr` y para `lgt8fx`: en las dos da RAM pequeña 1 y ficheros apagados.
  Un Nano genuino no cambia (665 / 980 / 676 / 991 B).

#### Añadido

- **`RtuPort::setReceiverEnablePin()` para módulos MAX485 con DE y RE separados.**
  La librería sólo manejaba un pin de driver-enable, así que un módulo que saca RE
  por su propia patilla había que puentearlo a mano, y un RE flotante deja el
  receptor en estado indefinido: el transceptor nunca entregaba RO al
  microcontrolador.  Ahora `RE` se mueve junto con `DE` (MAX485: DE activo alto, RE
  activo bajo, así que un mismo nivel gobierna los dos), con opción para módulos que
  lo invierten.  Medido en un Nano con MAX485 por RS-485: `auditor_battery.py` 51 de
  51 y un soak de 500 peticiones sin un solo error (mediana 23,3 ms, p95 29,2 ms).

- `PortStats::disconnects`: cierres de conexión que el servidor TCP no pidió.
- Dos pruebas de regresión para R8-1 (`test_rtu_slow_loop_still_receives_*`) que
  fallan contra el receptor anterior.
- Un banco de once firmwares, cada uno identificando su placa en HR0 y
  en su etiqueta de consola, más `whois.py`, `check_identities.sh`,
  `check_no_secrets.sh`, las baterías y el banco de TLS.
- `docs/es/BENCH.md`: las placas, el cableado y las trampas del banco.

### 2026-12-03 — informe externo "Gemini" / G7

Correcciones del informe externo `informe_de_auditor_a_y_mejoras_librer_a_modbus
geminis.md`, reproducidas sonda por sonda; la evaluación está en
el informe de contraste externo del 2026-12-03, que no se publica.

#### Corregido

- **G7-1** `PollTable::add()` aplica el límite de protocolo de cada operación
  (`kMaxReadWords` 125, `kMaxReadBits` 2000, `kMaxWriteWords` 123,
  `kMaxWriteBits` 1968) y rechaza un bloque que termina más allá del registro
  0xFFFF.  Antes se aceptaba una línea imposible de servir y fallaba en cada
  pasada sin aviso; en broadcast construía la trama a mano y desbordaba el
  `Frame::pdu` de 253 bytes (stack-buffer-overflow).  `startBroadcast()` ahora
  dimensiona su PDU antes de escribir.
- **G7-2** FC2B `readDeviceIdAll()` termina con `BadFrame` cuando una página
  dice "sigue" pero no trae objetos o repite el identificador.  Un servidor
  defectuoso mantenía al cliente pidiendo para siempre con el bus ocupado.  El
  timeout cubre toda la identificación en vez de reiniciarse en cada página.
- **G7-3** `Server::setUnit()` aplica la regla de `begin()`: 1..247 en línea
  serie, cualquier valor en TCP.  Devuelve `bool` y un valor rechazado deja la
  unidad anterior, así que `setUnit(0)` ya no convierte un servidor serie en
  comodín.  **Compatibilidad:** el tipo de retorno cambió de `void` a `bool`.
- **G7-4** `Aggregator::addHolding()` rechaza bloques cuyo `to + count` o
  `from + count` da la vuelta al espacio de 16 bits; antes se aceptaban y luego
  fallaban en silencio en cada sondeo.
- **G7-5** `TcpServerPort::task()` acepta como mucho `kMaxTcpClients` conexiones
  por llamada y una tabla llena ya no cierra al cliente más antiguo: la
  conexión nueva se rechaza (cuenta en `overrunErrors`) salvo que la más antigua
  lleve inactiva más de `evictIdleMs` (30 s por defecto, `setEvictIdleMs()`, 0
  desactiva el desalojo).
- **G7-10** los contextos del Gateway se dimensionan y recorren con
  `MODBUS_GATEWAY_PENDING` (por defecto `MODBUS_MAX_PENDING`) en vez de
  `MODBUS_MAX_ROUTES`.

#### Cambiado

- **G7-6** `PollTable` recibe el reloj en el constructor
  (`PollTable(client, clock)`, `millis` por defecto en Arduino) y lo guarda como
  miembro; el `setClock()` estático compartido desaparece, así que dos tablas
  pueden usar relojes distintos.  **Compatibilidad:** se eliminó
  `PollTable::setClock()`.
- **E7-1** `ModbusRtuSlave` y `ModbusRtuMaster` incorporan
  `begin(baud, config, rxPin, txPin)` en ESP32.
- **E7-2** la línea interna de sondeo ocupa **17 B en AVR** (antes 22):
  `everyMs` es de 16 bits y los cuatro indicadores comparten un byte.
  `EasyRtuMaster` en Uno baja de 1099 a 1079 B.  Un `static_assert` vigila el
  límite de 20 bytes.

#### Documentación

- **G7-7** "nunca bloquea" se sustituye por la verdad: no espera respuestas ni
  usa `delay()`, pero una trama serie se escribe dentro de la llamada (unos
  290 ms para la ADU máxima a 9600 bps).  Nueva nota de tiempos en
  `docs/es/API.md`.
- **G7-8** aviso de seguridad: `onAuthorize`/`onAuthorizePeer` reciben solo la
  primera dirección; para políticas por rango usa `onAuthorizeRequest`.
- **G7-9** `serverId(data, length)` queda obsoleta (no conoce la capacidad).

### 2026-12-03 — capa fácil y ergonomía de la API

#### Añadido

- **Capa fácil** (`ModbusEasy.h`): `ModbusRtuSlave` (banco + puerto + servidor
  en un objeto) y `ModbusRtuMaster` (tabla de sondeo). Dos ejemplos nuevos:
  `EasyRtuSlave`, `EasyRtuMaster`.
- **`modbus::PollTable`**: tabla de peticiones periódicas con estado por línea,
  reparto justo, sondeo lento de un esclavo caído, líneas a pedido y broadcast.
- **`modbus::Coil`**: un coil del arreglo del sketch usado como `bool` (2 B en AVR).
- **S-2** `ModbusForAllMCUs.h` incluye `RtuPort.h` y `AsciiPort.h`: un solo
  include para el caso serie. `modbus/Modbus.h` sigue sin depender de Arduino.
  Nuevo `keywords.txt`.
- **S-3** Constructores de conveniencia: `Client(Port&)`,
  `Gateway(downstream, upstream)` y `Aggregator(local)` usan `millis`.
- **S-4** `modbus::DePolarity` (`ActiveHigh`/`ActiveLow`) en `RtuPort` y
  `AsciiPort`; se conserva la forma con `bool`.
- **S-5** `RegisterBank::addHolding/addCoils/addInputs/addDiscretes`.
- **S-6** `RegisterBank::pointer(Address)` devuelve el almacenamiento de una
  dirección mapeada, así las referencias y `Coil` también sirven con `StaticBank`.

#### Cambiado

- **F-1 (sólo AVR)** `toString(Result)` y `toString(Exception)` devuelven
  `modbus::Text`. En AVR los literales viven en flash y el tipo es
  `const __FlashStringHelper*`; en el resto `const char*`.
  `Serial.print(toString(r))` no cambia. **Rompe compatibilidad en AVR:**
  guardar el resultado en `const char*` deja de compilar; declara
  `modbus::Text`. Coste medido: 1 B de RAM por leer un diagnóstico (antes
  177 B al imprimirlo con `Serial`), vigilado por `scripts/avr_budget.sh`.
- Los ejemplos usan un solo include, `begin(baud, config)`, `DePolarity`,
  registros con nombre y `Coil`.
- Métodos públicos de `Client`, `Server`, `RtuPort` y `Pdu` documentados con
  `/** */`, incluida cada función que implementa el analizador.

#### Añadido

- Baterías de prueba de hardware: batería completa de esclavo
  RTU (todas las funciones, excepciones, casos de silencio, rendimiento), barrido
  de velocidades y comprobación de pasarela de extremo a extremo, con las
  mediciones que produjeron.

#### Corregido

- **Formato de UART truncado en STM32.** `SERIAL_8E1` vale 1041 (0x411) en
  STM32, más ancho que 8 bits, y la librería lo recibía en un `uint8_t`: se
  truncaba a 17, un valor inválido, así que el formato por defecto se aplicaba
  mal en ARM. El parámetro es `uint32_t` en `Port::configureSerial`, `RtuPort`,
  `AsciiPort`, `Server::begin`, `Client::begin` y la capa fácil. Se detectó
  compilando para `blackpill_f411ce`; compatible con las llamadas existentes.
- Capa fácil sobre un `Stream`: los constructores de `Stream&` no guardan la
  UART, así que `begin(baud, config)` no puede reconfigurar la velocidad; la
  documentación lo dice en vez de insinuar que la llamada cambia el baudrate.
- `TcpClient` reintenta la conexión como mucho cada `RECONNECT_MS` en vez de en
  cada vuelta, y el comentario coincide con el comportamiento.
- La cabecera de `TcpServer` describía un coil que no publicaba; ahora lo publica.
- Los ejemplos de cliente y servidor reaccionan a un `begin()` fallido en vez de
  quedarse mudos.

### 2026-12-02 — contraste auditoría 5

#### Añadido

- `Server::onWrite()` avisa una vez por escritura aceptada del maestro, después
  de la respuesta, con `Area`, primera dirección y cantidad. Se controla con
  `MODBUS_ENABLE_ON_WRITE` (por defecto 1; 0 = coste cero en RAM/flash). Nuevo
  ejemplo `RtuServerOnWrite`.
- Ratificación del propietario (2026-12-03) de `RegisterBank::update()`,
  `Server::onAuthorizeRequest()`, `count()` de 32 bits y el contrato de callback
  de broadcast inmediato.

#### Corregido

- **MF-31**: `RtuPort` no sobrescribe una trama no entregada; `AsciiPort` tiene
  la misma guarda. Regresión de la optimización O1.
- **MF-01**: IPv4 usa `IPAddress::operator[]`; se corrige la dirección invertida
  en AVR/ESP y el stub del host usa la unión de bytes real.
- **MF-02**: una escritura TCP/TLS parcial cierra la conexión y cuenta error de
  protocolo en vez de dejar un socket desincronizado.
- **MF-03**: el broadcast del Gateway pasa por `Client`, con pendiente,
  turnaround, rechazo de lecturas y reintento por FIFO.
- **MF-04**: `Server` queda bloqueado hasta un `begin()` correcto.
- **MF-05**: el contador de overrun de FC08 se acumula por diferencia y
  sobrevive a los clears 0x14/0x0A/0x01.
- **MF-06**: `RegisterBank::update()` permite al propietario refrescar un mapa
  de sólo lectura; la escritura remota sigue respondiendo 03.
- **MF-07**: FC15 valida todos los subpedidos antes de llamar a `writeFile()`.
- **MF-08**: FC08 valida longitud/datos por subfunción y delimitadores ASCII.
- **MF-10/MF-11**: slots TCP rotatorios; `peer==0` se rechaza.
- **MF-12**: se rechaza el cruce multiregistro; `count()` es de 32 bits.
- **MF-13**: la TX RTU actualiza `lastByteUs_`; la colisión con trama pendiente
  cuenta como overrun.
- **MF-15**: el CR ASCII sólo vale antes del delimitador final.
- **MF-16**: argumentos inválidos del cliente fijan `lastError()`.
- **MF-20/MF-21**: TLS informa el puerto real; se elimina el campo muerto.
- **V-1**: FC08/0x0001 registra siempre el evento de reinicio; `0000` conserva
  el log anterior y `FF00` lo borra primero.
- **V-2**: documentado el requisito de ruta/cola del broadcast en Gateway.
- **V-3**: ASCII conserva la siguiente trama completa en vez de vaciarla.

#### Documentado

- MF-17/18/19: inmediatez del callback broadcast, vida útil de búferes y
  contadores lógicos/físicos.
- MF-14, MF-24–MF-27, MF-29, MF-30 y MF-32 quedan en la hoja de ruta.

## [5.0.0-beta.2] — auditoría 2026-12-02

### Añadido

- **T1/G2**: `Server::onAuthorizePeer` recibe `PeerInfo` (IPv4, puerto remoto,
  slot, TLS y rol de aplicación). Los puertos TCP/TLS implementan
  `Port::peerInfo`; `TlsClientPort::setRole` guarda un rol definido por la
  aplicación tras validar el certificado.
- **T2/G1**: `BlockAccess::ReadOnly`, `RegisterBank::setReadOnly()` y
  `WriteValidator`. FC05/06/0F/10/16/17 responden 03/04/06 antes de cambiar el
  banco; las escrituras múltiples se validan de forma atómica.
- **M8**: `serverId(data, capacity, length)` con capacidad; `runIndicator()` y
  `additionalData()` separan los campos de FC11.
- **T5**: `deviceIdConformity()` es propiedad del equipo (mismo byte en todas
  las respuestas); los objetos demasiado grandes se omiten sin crear una página
  inalcanzable.
- **N6**: `Client::setNextTimeout(ms)` por petición y `setTimeout(ms)` global.
- **O1/O2/O3**: RTU recibe en su `Frame`; el `Server` no guarda otra trama; el
  `Client` sólo guarda la petición.

### Cambiado

- **API**: `Port::receive()` devuelve `Frame*` (trama propiedad del puerto) en
  vez de copiar. Los servicios la procesan in situ. Los puertos propios deben
  actualizar la firma.
- **T4**: un `begin()` rechazado (unidad 0/fuera de rango o fallo del puerto)
  bloquea `task()` hasta un begin correcto.
- **M4**: ejemplos RTU en 8E1; `begin(baud, config)` configura un
  `HardwareSerial` cuando está disponible.
- **T6**: los ejemplos TLS sincronizan el reloj antes del handshake; el ejemplo
  del README llama a `server.begin()` (T7).

### Corregido

- **N1**: se descarta la entrada serie antes de una nueva petición.
- **N3**: FC14/15 validan archivo 1..0xFFFF y registro 0..0x270F (excepción 02).
- **N5**: un fallo de envío se informa una vez y no invoca el callback.
- **N7**: FC11 escribe Server ID, run indicator y datos adicionales en orden;
  desaparece el búfer de 249 B en pila.
- **M2/M3**: guarda t1.5 intra-trama y silencio t3.5 antes de DE/RE.
- **M8/FC07**: sin hooks, el servidor responde 01 en vez de 0.

### Medido

- Nano: servidor RTU **664 B** (antes 1155), cliente RTU **979 B** (antes 1470),
  servidor ASCII **663 B**, cliente ASCII **990 B**; pila de `Pdu::process`
  **90 B** (antes 273). Tests host: **79**.

## [5.0.0-beta.1]

### Añadido

- D-2: `RegisterBank` usa bloques contiguos sobre arreglos del usuario;
  `StaticBank<N,B>` queda como comodidad para tests/sketches.
- D-7: comentarios del código y ejemplos en inglés; documentación en español.

### Corregido

- R1/R2: límite ASCII y decodificación en streaming; ASCII entra en Nano.
- R3: FC08/03 cambia el delimitador final.
- R4/R5/R6: modo escucha, contador/log de eventos y contadores 0B–12.
- R7/R8: broadcast sin respuesta y turnaround/pendiente.
- R9/M1/M5/R11: excepciones de hooks, FC inválidas, unidad serie, Busy.
- S1: dos tramas ASCII en un `task()` conservan la primera.
- S2/S3/S4/S6: FC0B/0C no se autocuentan; conformidad FC2B 81/82/83;
  unidad 0 serie rechazada; reinicio limpia eventos.

### Límites

TLS experimental; sin handshake OpenSSL, rol X.509 ni servidor ESP32.
Sin pruebas de hardware. Ver `CHANGELOG.md` para el detalle completo.
