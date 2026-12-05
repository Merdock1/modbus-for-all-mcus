# Modbus for All MCUs — Recepción RTU con bucle lento y ejecución del banco

Fecha: 2026-12-05 · Autor: auditor (Claude) · Destinatario: propietario y editor
Código revisado: el del repositorio al 2026-12-05 (141 pruebas de host en verde).

## 1. Estado de las pruebas sobre las placas

El auditor **no ejecutó nada sobre las placas**. Esta sesión corre en la nube y con la PC
sólo tiene tres operaciones: listar, leer y escribir archivos de la carpeta del repositorio.
No tiene terminal en la PC, y desde la nube no se llega a `/dev/ttyUSB*` ni a `192.168.1.23`.
En `audits/hw/results/` no hay todavía ninguna corrida del banco.

Lo que sí queda listo es un comando único que corre todo y guarda la evidencia:

```
cd ~/Documentos/deepseek-harness/Mi_GitHub/modbus-for-all-mcus
bash audits/hw/run_bench.sh
```

Lo puede ejecutar el propietario o el editor. Tarda unos minutos. Deja en
`audits/hw/results/<fecha-hora>/` el entorno (commit, `lsusb`, puertos), la salida de cada
batería, las tramas enviadas y recibidas y un resumen `00-summary.txt`. Con esa carpeta el
auditor escribe el informe de resultados.

Qué corre, con el banco tal como está conectado:

| Paso | Camino | Qué prueba |
|---|---|---|
| 10 | PC → TCP 192.168.1.23:502 → ESP32-S3 → RS-485 (2× XY-K485) → STM32F411 | batería del auditor a través de la pasarela |
| 11, 12 | mismo camino | baterías del editor (`scripts/hw/`) |
| 20, 21 | PC → `/dev/ttyUSB3` → Arduino Nano (SoftwareSerial 8N1) | batería del auditor y la del editor |
| 30, 31 | PC → ESP32-WROOM | sólo si se define `WROOM_PORT`; hoy la placa corre el cliente TLS |
| 40 | pasarela otra vez | que siga sana después de todo lo anterior |

Variables para otro cableado: `GATEWAY`, `GATEWAY_PORT`, `NANO_PORT`, `WROOM_PORT`, `SOAK`.
Requisito en la PC: `python3` con `pyserial`.

Correcciones a mis propios archivos en esta entrega:

- `auditor_battery.py`: en la prueba de bus compartido contaba como "registro cambiado" una
  lectura de control que no recibió respuesta. Ahora reintenta una vez y cuenta por separado
  "lectura sin respuesta" y "valor cambiado".
- `run_bench.sh` (nuevo): comprueba la pasarela con una conexión TCP, no con `ping`.

Validación: el runner completo pasó contra el simulador de la librería (pasarela 36/36 dos
veces, RTU 51/51). La batería del editor para el Nano falla en el simulador porque espera el
mapa de registros de su firmware; eso es esperado y no dice nada de la placa.

## 2. Hallazgo R8-1 (alto): la recepción RTU falla si `loop()` tarda más que un carácter

`RtuPort::task()` mide los silencios t1.5 y t3.5 con la hora en que **lee** cada byte, no con
la hora en que llegó. Entre dos lecturas pasa una vuelta de `loop()`. Si esa vuelta dura más
de 1,5 caracteres, la librería ve un "hueco" que en la línea no existe y descarta la trama.
Si dura más de 3,5, parte la trama en dos y falla el CRC.

Medido con `audits/auditoria8-probes.cpp` (50 pedidos FC03 válidos, bytes entregados a la
velocidad real de la línea, `task()` llamado cada N microsegundos):

| Velocidad | `loop()` cada | Respondidos hoy | Con el prototipo |
|---|---|---|---|
| 9600 | 0,1 ms | 50/50 | 50/50 |
| 9600 | 1 ms | **0/50** | 50/50 |
| 9600 | 2 ms | **0/50** | 50/50 |
| 9600 | 3 ms | **0/50** | 50/50 |
| 9600 | 5 ms | **0/50** | 50/50 |
| 9600 | 10 ms | 50/50 | 50/50 |
| 9600 | 20 ms | 50/50 | 50/50 |
| 115200 | 0,05 ms | 50/50 | 50/50 |
| 115200 | 0,2 ms | **0/50** | 50/50 |
| 115200 | 0,5 ms | **0/50** | 50/50 |
| 115200 | 1 ms | 50/50 | 50/50 |

Con bucles muy lentos vuelve a funcionar sólo porque la trama de 8 bytes entra entera en una
lectura; con tramas más largas la zona de fallo se extiende.

Por qué importa: los firmware del banco tienen un `loop()` casi vacío y caen en la primera
fila, por eso las baterías pasan. Un programa real que lea un sensor I2C, refresque un
display o escriba por `Serial` tarda 1 a 5 ms por vuelta, y a 9600 deja de responder sin
ningún aviso salvo los contadores `framingErrors` y `crcErrors`. `docs/PROTOCOL.md` pide
mantener el bucle rápido, pero no dice que el límite es un carácter (1,1 ms a 9600, 95 µs a
115200), y a 115200 ese límite es casi imposible de cumplir en un Uno.

Corrección propuesta (prototipo en `audits/prototipo-RtuPort-recepcion.diff`, 1 `bool` de RAM):

1. Un silencio sólo cuenta cuando `task()` encuentra el buffer **vacío**. Ahí se decide el fin
   de trama (≥ t3.5) y se anota el hueco intermedio (> t1.5), que pasa a error de trama sólo
   si después llegan más bytes.
2. Si hay bytes esperando y pasó más de t3.5 desde la última lectura, la situación es ambigua
   (misma trama o trama nueva). Se resuelve con el CRC: si lo ya leído es una trama completa
   y válida se entrega y se empieza otra; si no, se sigue acumulando.

Verificado sobre una copia: sonda 12/12 filas, 113 + 28 pruebas de host en verde (incluida
`test_rtu_pending_frame_is_not_overwritten`, la del defecto MF-31), batería del auditor 51/51.

Pedido al editor: aplicar la corrección, agregar una prueba de host con bytes entregados a
velocidad de línea y `task()` espaciado (la sonda sirve de base), y escribir en
`docs/PROTOCOL.md` el límite real que quede.

Prueba en placa que lo confirma: en el firmware esclavo del Nano o del F411 agregar
`delay(2);` en `loop()` y correr la batería. Hoy debería dejar de responder; con la
corrección debería pasar.

## 3. R8-2 (a confirmar en placa): ESP32 por encima de 57600 con tramas de más de 120 bytes

El núcleo Arduino-ESP32 entrega los bytes de la UART de a uno hasta 57600. Por encima de esa
velocidad los entrega en bloques de 120, o al cortarse la línea. Una trama de más de 120
bytes llegaría entonces en dos bloques separados por unos 11 ms a 115200, más que t3.5, y la
recepción actual la partiría. El repositorio no llama a `setRxFIFOFull()` en ningún lado.

Esto sale de leer el comportamiento del núcleo, **no está medido**. El banco no lo ejercita:
el F411 tiene 16 registros (tramas de 41 bytes como mucho) y el enlace va a 9600. Para
probarlo hace falta un esclavo ESP32 a 115200 con 64 o más registros y una lectura FC03 de
más de 58 registros. La corrección de R8-1 punto 2 lo cubre en buena parte; aun así conviene
documentar `Serial1.setRxFIFOFull(1)` para ESP32 a alta velocidad si la prueba lo confirma.

## 4. Lo que sigue sin probar en hardware

Pin DE con transceptor manual (los XY-K485 conmutan solos), varios esclavos en el mismo bus,
UART de hardware del AVR en 8E1, ASCII, capa fácil y `PollTable` en placa, TLS (el cliente del
WROOM sigue rechazando el certificado, error `-9984`).
