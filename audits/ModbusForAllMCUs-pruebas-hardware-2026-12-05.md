# Modbus for All MCUs — Pruebas en hardware: batería del auditor y revisión de las existentes

- **Fecha:** 2026-12-05
- **Autor:** auditor (Claude). No modifica código fuente.
- **Destinatario:** propietario (para ejecutar la batería en el banco) y agente editor.
- **Archivos:** `audits/hw/auditor_battery.py`, `audits/hw/hwsim.cpp`, `audits/hw/results-simulador/`.

## 1. Lo que el auditor pudo y no pudo hacer

**El auditor no tiene acceso a las placas.** Esta sesión corre en la nube y con la PC solo puede leer y escribir archivos de la carpeta del repositorio; no puede ejecutar comandos, abrir puertos serie ni llegar a la red local. Por lo tanto **ninguna prueba en hardware de este informe fue ejecutada por el auditor.**

Lo que sí se hizo:

1. Se verificó por ejecución la última ronda de correcciones del editor (§2).
2. Se revisaron las baterías de hardware que el editor agregó en `scripts/hw/` (§3).
3. Se escribió una batería propia que cubre lo que a esas les falta, y se validó contra la librería real corriendo en un simulador en tiempo real (§4).
4. Quedan tres comandos para ejecutar en el banco. Los resultados se guardan solos en `audits/hw/results/` y el auditor los evalúa desde ahí (§5).

## 2. Verificación de la ronda G7

El editor implementó las correcciones del informe del 3 de diciembre. Comprobado por ejecución sobre el código actual:

| Verificación | Resultado |
|---|---|
| `pio test -e native` + `native-transport` (ASan/UBSan) | 113 + 28 = **141/141** |
| Sonda 1 y 11 (desbordamiento y cantidad en `PollTable`) | Línea rechazada al agregarla; sin informe del sanitizador |
| Sonda 2 (bucle de identificación por páginas) | 1 petición, termina con `BadFrame`, el cliente queda libre |
| Sonda 3 (`accept()` sin cota) | 4 conexiones por llamada |
| Sonda 4 (`setUnit(0)` y `setUnit(250)`) | No responde a otras unidades |
| Sonda 5 (vuelta de dirección en `Aggregator`) | Rechazada |
| Sonda 8 (cola de la pasarela) | 8 de 8 reenviadas |
| Sonda 6 (`serverId()` antiguo) | Sigue desbordando si el hook del usuario escribe de más; quedó documentada como obsoleta, que era lo acordado |

El agregado que el editor escribió al final del informe del auditor es exacto. Pedido de proceso: que las notas del editor vayan en un archivo propio, no dentro de los informes del auditor, para que siga claro quién afirma qué.

## 3. Revisión de las baterías existentes (`scripts/hw/`)

Son un buen primer paso: prueban en placas reales las funciones básicas, las excepciones, el broadcast, el barrido de velocidades y la pasarela. Lo que el editor informa en su README (17/17 en WROOM y Nano, 12/12 y 6/6 por la pasarela, 200/200 en todas las velocidades) es coherente con el código de los scripts. El auditor no vio esas ejecuciones.

| ID | Observación | Pedido |
|---|---|---|
| H-1 | **No queda registro de las ejecuciones.** Los resultados están en una tabla escrita a mano en el README; no hay salida guardada, fecha por ejecución ni versión del firmware probado | Guardar la salida de cada batería en un archivo con fecha, placa y commit |
| H-2 | **El firmware de prueba no está en el repositorio.** El README dice que cada batería necesita "el sketch de prueba correspondiente", con mapas de registros específicos (0x1000…, 0x3000…), y esos sketches no están | Agregarlos (por ejemplo en `scripts/hw/firmware/`); sin ellos nadie puede repetir las pruebas |
| H-3 | **La batería de la pasarela esconde un posible fallo.** Antes de medir hace hasta 5 intentos de "calentamiento" ignorando errores, con el comentario de que la pasarela "responde recién cuando el esclavo fue consultado una vez" | Si la primera petición tras conectar falla, es un defecto y hay que verlo. La batería del auditor lo mide sin calentamiento |
| H-4 | **Una comprobación acepta cualquier resultado.** "Unidad TCP sin ruta" pasa tanto si llega un dato como si llega una excepción | Exigir exactamente la excepción `0A` |
| H-5 | Las escrituras se comprueban solo leyendo después; no se verifica el eco de la respuesta. En FC23 no se comprueban los valores leídos | Cubierto por la batería del auditor |
| H-6 | El Nano se probó solo por `SoftwareSerial` a 8N1. El puerto serie de hardware de un AVR a 8E1, que es el caso normal, no se probó | Probar un Uno o Nano por su UART de hardware |
| H-7 | Hallazgo útil del banco: llamar a `begin()` de un servidor TCP antes de que el WiFi esté conectado reinicia el ESP32 en bucle. Ya está en `docs/API.md` | Que todos los ejemplos con WiFi comprueben el retorno y el orden; evaluar si `begin()` puede detectarlo y devolver `false` en vez de abortar |

No cubierto por ninguna batería existente: bus compartido con tramas para otras unidades, recuperación tras ruido o tramas inválidas, varias peticiones TCP juntas, varias conexiones a la vez, cabeceras TCP mal formadas, y una prueba de duración.

## 4. Batería del auditor

`audits/hw/auditor_battery.py`. Un solo archivo; necesita `pyserial` solo para el modo serie. Descubre el mapa de registros del equipo, así que no depende de un firmware en particular: alcanza con que publique al menos 7 holding registers desde la dirección 0. Al terminar restaura los valores que encontró.

Cada línea es **REQ** (requisito: pasa o falla) o **INFO** (comportamiento observado donde la especificación deja margen; nunca hace fallar la ejecución). Guarda en el registro cada trama enviada y recibida.

| Grupo | Qué prueba |
|---|---|
| Lecturas y límites | Bloque completo de cada área; una dirección de más; cantidad 0, 126 y 2001; función desconocida |
| Escrituras | Eco exacto de FC05/06/0F/10/16; lectura posterior; cantidad de bytes que no coincide; escritura que cruza el final del bloque y que no debe cambiar nada; FC16 y FC17 |
| Silencios (serie) | Otra unidad, CRC incorrecto, lectura por broadcast, escritura por broadcast aplicada |
| Tramas inválidas (serie) | Trama de 300 bytes con CRC válido, 64 bytes aleatorios, PDU truncada; después de cada una, que siga respondiendo |
| **Bus compartido (serie)** | Una trama para otra unidad seguida de la propia, con cuatro separaciones distintas, 80 repeticiones: que nunca se aplique el dato ajeno ni salga una respuesta equivocada. Es el defecto MF-31 |
| Tiempos (serie) | Dos peticiones pegadas, petición partida por una pausa larga, tiempo de respuesta |
| Conexión (TCP) | Primera petición sin calentamiento; unidad sin ruta → `0A` |
| Varias a la vez (TCP) | 4 peticiones enviadas juntas con su identificador; dos conexiones con los mismos identificadores que no deben cruzarse |
| Cabeceras inválidas (TCP) | Protocolo distinto de 0, longitud 0 y 300, trama en dos partes, trama sin terminar; que siga atendiendo |
| Más conexiones que lugares (TCP) | 6 conexiones seguidas |
| Duración | 1000 peticiones mezcladas con verificación de cada valor; mediana, percentil 95 y máximo |

### Validación de la batería

Antes de entregarla se ejecutó contra la librería real (`RtuPort`, `TcpServerPort`, `Server`, `Gateway`) corriendo en la PC de la nube con relojes reales, sobre un puerto serie virtual y sockets (`audits/hw/hwsim.cpp`). No es hardware: no hay UART, ni transceptor, ni WiFi.

| Ejecución | Resultado | Registro |
|---|---|---|
| Esclavo RTU, código actual, bucle rápido | 51/51 requisitos | — |
| Esclavo RTU, código actual, bucle lento (6 ms) | 51/51 | `results-simulador/codigo-actual.log` |
| Esclavo RTU, **código de beta.2 (antes de corregir MF-31)**, bucle lento | **Falla**: 20 respuestas equivocadas en el grupo de bus compartido (respuestas duplicadas y excepciones espurias) | `results-simulador/codigo-beta2-con-defecto.log` |
| Pasarela TCP → RTU, código actual | 36/36 | `results-simulador/gateway-codigo-actual.log` |
| Servidor TCP directo, código actual | 35/35 | — |

La tercera fila es la que importa: la batería detecta el defecto conocido cuando está presente y pasa cuando está corregido.

## 5. Qué ejecutar en el banco

Con lo que está conectado hoy, desde la raíz del repositorio:

```bash
pip install pyserial

# 1) STM32F411 a traves de la pasarela del ESP32-S3 (lo que esta corriendo ahora)
python3 audits/hw/auditor_battery.py tcp 192.168.1.23 --label s3-gateway-f411

# 2) Arduino Nano, esclavo en D2/D3 por SoftwareSerial (8N1)
python3 audits/hw/auditor_battery.py rtu /dev/ttyUSB3 --parity N --label nano-d2d3

# 3) ESP32-WROOM como esclavo RTU (hay que cargarle antes el firmware de esclavo;
#    ahora tiene el de cliente TLS)
python3 audits/hw/auditor_battery.py rtu /dev/ttyUSB1 --label wroom-rtu
```

Cada una tarda entre 2 y 4 minutos. Si algo no responde, la batería se detiene con un mensaje y no escribe nada en el equipo.

Antes de ejecutar:

- Conviene **reiniciar cada placa**, y anotar qué firmware y qué commit tiene cargado.
- La batería **escribe en los registros y coils** del equipo. En el banco no importa; no ejecutarla contra un equipo que maneje algo real.
- Las ejecuciones pueden hacerse desde la terminal o pedírselas al asistente editor, que sí tiene acceso a la PC.

Al terminar, los archivos quedan en `audits/hw/results/`. El auditor los lee desde ahí y escribe el informe de resultados.

## 6. Lo que este banco todavía no puede probar

| Falta | Qué haría falta |
|---|---|
| Manejo del pin DE y sus tiempos | Un transceptor manual (tipo MAX485) y un analizador lógico. El XY-K485 conmuta solo |
| Bus con varios esclavos reales | Dos esclavos en el mismo par RS-485. La batería lo simula enviando tramas para otra unidad, que cubre el defecto conocido pero no las colisiones eléctricas |
| UART de hardware de un AVR a 8E1 | Un Uno o Nano con el esclavo en su puerto serie principal |
| Modbus ASCII | Un firmware de esclavo ASCII; la batería no lo cubre todavía |
| Capa fácil y tabla de sondeo | Cargar `EasyRtuSlave` y `EasyRtuMaster` en dos placas enfrentadas |
| TLS | Que el cliente del ESP32 conecte (§7) |

## 7. El error TLS `-9984`

Es el código de mbedTLS `-0x2700`, "falló la verificación del certificado": el ESP32 rechaza el certificado del servidor, y por eso corta antes de enviar el suyo. Causas habituales, en orden de probabilidad:

1. El reloj del ESP32 no está en hora al conectar.
2. Se conecta por dirección IP y el certificado no la incluye.
3. La CA cargada en el ESP32 no es la que firmó el certificado del servidor.
4. El certificado usa un tipo de clave o de firma que ese mbedTLS no trae habilitado.

Para distinguirlas: imprimir la hora antes de conectar, y el texto de error que da el cliente seguro del ESP32 (`lastError`). Que OpenSSL y Python conecten no descarta ninguna. Hasta que conecte no hay ninguna prueba TLS real en una placa, y la parte TLS de la librería sigue siendo experimental.

## 8. Pendientes para el editor

1. H-1 a H-7 de §3.
2. Sumar un firmware de esclavo ASCII y los dos ejemplos fáciles al banco.
3. No tocar los archivos de `audits/` salvo `audits/hw/results/`, que es donde deben quedar los registros.
