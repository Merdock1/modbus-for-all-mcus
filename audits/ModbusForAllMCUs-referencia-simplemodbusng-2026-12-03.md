# Modbus for All MCUs — SimpleModbusNG como guía de simplicidad de uso

- **Fecha:** 2026-12-03
- **Referencia revisada:** `https://github.com/angeloc/simplemodbusng`, commit `1079f44` (28-04-2021), propuesta por el propietario.
- **Complementa a:** `audits/ModbusForAllMCUs-mejoras-y-simplificacion-2026-12-03.md` (§4, capa fácil).
- **Prototipo actualizado:** `audits/prototipo-ModbusEasy.h` (versión 2). Es una prueba del auditor para medir; no es parte de la librería.
- **Autor:** auditor (Claude). No modifica código fuente.

## 1. Conclusión

Sirve como guía de **cómo se usa**, no de **cómo está hecha**. Tiene tres ideas de uso que conviene adoptar y que mejoran la propuesta anterior del auditor, sobre todo en el maestro. Su implementación no es una referencia: el propio autor aclara en la cabecera que no cumple la especificación.

**Licencia:** SimpleModbusNG es GPL-3.0 y esta librería es BSD-3-Clause. Se pueden tomar las ideas; **no se puede copiar código**, porque obligaría a relicenciar. El prototipo del auditor está escrito desde cero sobre las clases de esta librería.

## 2. Qué la hace simple

| Idea | Cómo lo hace SimpleModbusNG | Valor |
|---|---|---|
| **Dos llamadas** | Esclavo: `modbus_configure(...)` en `setup()` y `modbus_update(regs)` en `loop()`. No hay objetos, plantillas ni espacios de nombres | El usuario no necesita saber C++ |
| **Registros con nombre** | Un `enum { ADC0, LED_STATE, …, TOTAL_REGS_SIZE }` y un solo arreglo. Agregar un registro es agregar una palabra; el tamaño se ajusta solo | El mapa de registros se lee de un vistazo y no hay números sueltos |
| **El ejemplo usa los datos** | El `loop()` lee entradas analógicas a registros y maneja un LED desde un registro | Responde en el propio ejemplo a "cómo cambio los valores" |
| **Maestro por tabla** | Se declara una lista de "paquetes": esclavo, función, dirección, cantidad y arreglo destino. `modbus_update()` los recorre solo, a un ritmo fijo, sin bloquear | El sketch no lanza peticiones ni escribe callbacks: usa los arreglos como variables |
| **Estado por paquete** | Cada paquete lleva contadores de errores, reintentos y una marca de conexión; un esclavo que no responde se deja de consultar para no frenar a los demás | El sketch sabe qué dato es confiable. Es lo que en esta librería falta en el `Aggregator` (MF-24) y en el cliente (reintentos) |

## 3. Qué no conviene copiar

| Limitación | Evidencia |
|---|---|
| No cumple la especificación | Lo dice su cabecera: "This implementation DOES NOT fully comply with the Modbus specifications", en particular los tiempos de trama |
| Solo funciones 3, 6 y 16 sobre un único arreglo de holding registers | `SimpleModbusSlave.cpp`; no hay coils, entradas ni registros de entrada |
| Un solo puerto, fijo en `Serial`, y una sola instancia | Funciones globales con `Serial.` escrito en el código; hay una copia entera de la librería para `SoftwareSerial` |
| Formato serie 8N1 fijo | `Serial.begin(baud)`; el formato por defecto de Modbus RTU es 8E1 |
| Parámetros numéricos sin nombre | `modbus_configure(115200, 2, 2, TOTAL_REGS_SIZE, 0)`: no se sabe qué es cada número sin leer el comentario |
| El pin de transmisión se desactiva con un truco | "use any value < 2", porque 0 y 1 son RX y TX |
| El ejemplo de maestro no compila | Usa `led_on`, que no está definido en ningún archivo del repositorio |
| Comentarios de 60 líneas repetidos | El mismo bloque sobre tamaños de buffer aparece en cada cabecera y en cada ejemplo; tapa el código |

El ejemplo de maestro de SimpleModbusNG tiene 153 líneas, la mayoría comentario.

## 4. Cómo se traduce a esta librería

Se mantienen las clases (permiten varios puertos, cualquier `Stream` y todas las funciones Modbus) y se adoptan las tres ideas de uso. Los sketches siguientes compilan con el prototipo.

### Esclavo: registros con nombre

```cpp
#include <ModbusEasy.h>

// One name per register; the first one is address 0.
enum { ANALOG_IN, COUNTER, SETPOINT, TOTAL_REGISTERS };
uint16_t reg[TOTAL_REGISTERS];

ModbusRtuSlave slave(Serial, 1);   // Serial port, slave address 1, no DE pin

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);
    slave.holding(0, reg, TOTAL_REGISTERS);
    slave.begin(9600);
}

void loop() {
    slave.task();
    reg[ANALOG_IN] = analogRead(A0);                  // the master reads this
    digitalWrite(LED_BUILTIN, reg[SETPOINT] > 0);     // the master writes this
}
```

### Maestro: tabla de sondeo, sin bloquear y sin callbacks

```cpp
#include <ModbusEasy.h>

uint16_t sensors[9];             // read from slave 2, registers 0..8
uint16_t command[1];             // written to slave 2, register 6

ModbusRtuPoller master(Serial);  // Serial port, no DE pin
int8_t readSensors, writeCommand;

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);
    readSensors  = master.read(2, 0, 9, sensors, 200);    // every 200 ms
    writeCommand = master.write(2, 6, 1, command, 1000);  // every second
    master.begin(9600);
}

void loop() {
    master.task();                               // never blocks
    command[0] = sensors[0] > 512;               // use the data like variables
    digitalWrite(LED_BUILTIN, !master.ok(readSensors));   // LED on = slave not answering
}
```

Hace lo mismo que el ejemplo de maestro de SimpleModbusNG en 20 líneas.

### Costo medido en Arduino Uno

| Sketch | RAM | Flash | Comparación |
|---|---|---|---|
| Esclavo fácil con `enum` | 692 B | 10804 B | `RtuServer` actual: 676 B / 10670 B |
| Maestro por tabla (4 entradas, 10 registros de datos) | 1070 B | 11006 B | `RtuClient` actual: 984 B / 10040 B |

Cada entrada de la tabla cuesta 16 B de RAM. Ambos compilan también para ESP32. Compilado, no ejecutado: el comportamiento del sondeo no se probó ni en host ni en hardware.

## 5. Cambios a la recomendación anterior

1. **El maestro fácil principal pasa a ser el de tabla** (`ModbusRtuPoller` en el prototipo), en lugar del maestro bloqueante. Es igual de fácil de leer, no detiene el sketch y resuelve dos pendientes de la lista de funcionalidad: reintentos y saber si un dato es actual. El maestro bloqueante queda como complemento para una lectura suelta.
2. **Todos los ejemplos de servidor usan `enum` para nombrar registros.** No requiere ningún cambio en la librería y se puede hacer ya, junto con J-1.
3. **`task()` del esclavo fácil podría devolver el contador de errores**, como `modbus_update()`, para publicarlo en un registro. Es un detalle útil para diagnóstico desde el maestro.
4. **Aplicar lo mismo al `Aggregator`:** su lista de esclavos ya es una tabla; le falta el estado por entrada (`ok`, fallos consecutivos, último resultado). Es MF-24.
5. **Un solo comentario corto por ejemplo.** No repetir bloques largos; los detalles van en `docs/`.

Pendiente de definir si se aprueba, además de lo ya listado en el informe anterior:

- Tabla con funciones distintas de holding (coils, registros de entrada).
- Política ante un esclavo que no responde: seguir consultando a ritmo reducido en vez de detenerse del todo, que es lo que hace SimpleModbusNG y obliga al sketch a reactivarlo a mano.
- Tamaño de la tabla por macro (`MODBUS_EASY_POLLS`, 4 por defecto en el prototipo), para que en un Uno se pague solo lo que se usa.

## 6. Decisión del propietario

Se suma una opción a la decisión 1 del informe anterior:

- **1a.** Capa fácil con esclavo (`ModbusRtuSlave`) y maestro por tabla (`ModbusRtuPoller`). **Recomendada.**
- **1b.** Además, lecturas sueltas bloqueantes en el maestro fácil. Opcional; cuesta flash, no RAM.
- **1c.** Nombres definitivos de clases y métodos. Los del prototipo son provisorios.

Las demás decisiones del informe anterior no cambian.
