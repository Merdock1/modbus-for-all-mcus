# Modbus for All MCUs — Instrucción: aviso de escritura `Server::onWrite`

- **Fecha:** 2026-12-03
- **Estado:** **aprobado por el propietario.** Es un cambio de API pública autorizado; el editor puede implementarlo.
- **Origen:** punto E-2 de `audits/ModbusForAllMCUs-ejemplos-2026-12-03.md`.
- **Destinatario:** agente editor/mantenedor. El auditor no modifica código fuente.

## 1. Decisión del propietario

1. Agregar un aviso opcional que informe al sketch cuando el maestro escribió registros.
2. Debe poder **apagarse al compilar**, con costo cero cuando está apagado. Motivo textual: "en el Uno o Nano cada byte cuenta".
3. Debe quedar **documentado**, incluido cómo apagarlo y cuánto cuesta.

Valor por defecto: el auditor recomendó dejarlo **encendido en todas las placas** y el propietario aprobó la propuesta con el agregado del interruptor. Si la medición de §5 da un costo mayor al esperado en ATmega328P, informarlo al propietario antes de cerrar; no cambiar el valor por defecto por cuenta propia.

## 2. Para qué sirve

Hoy la librería guarda el valor y responde, sin avisar al sketch. Para acciones que deben ocurrir una sola vez por escritura (guardar un setpoint en EEPROM, ejecutar un comando, reconfigurar una salida) el sketch tiene que comparar valores en cada vuelta, y no detecta una escritura que repite el valor anterior. `WriteValidator` no sirve como aviso: se llama antes de guardar, una vez por registro, y aunque la escritura completa termine rechazada.

## 3. Especificación

### API

```cpp
// Server.h
typedef void (*WriteCallback)(void* context, Area area, uint16_t address, uint16_t count);
void onWrite(WriteCallback callback, void* context = nullptr);
```

Uso esperado:

```cpp
void onMasterWrite(void*, modbus::Area area, uint16_t address, uint16_t count) {
    if (area == modbus::Area::Holding && address == 0) {
        EEPROM.put(0, holdingValues[0]);   // the master changed the setpoint
    }
}

void setup() {
    // ...
    server.onWrite(onMasterWrite);
}
```

### Cuándo se llama

| Regla | Detalle |
|---|---|
| Funciones que lo disparan | FC05 y FC0F (`Area::Coil`); FC06, FC10, FC16 y la parte de escritura de FC17 (`Area::Holding`) |
| Una llamada por petición | Con `address` = primera dirección escrita y `count` = cantidad (1 en FC05, FC06 y FC16) |
| Después de guardar | Los valores ya están en el banco cuando se ejecuta |
| Solo si la escritura fue aceptada | Ninguna llamada si la petición termina en excepción, si la autorización la rechaza, o si la trama es inválida |
| Aunque el valor no cambie | Escribir el mismo valor que ya había también avisa |
| Broadcast | También avisa (la escritura se aplica aunque no haya respuesta) |
| Después de enviar la respuesta | Para que una acción lenta del sketch (EEPROM) no retrase la respuesta al maestro. `address` y `count` deben tomarse de la petición antes de procesarla, porque la respuesta se construye sobre el mismo `Frame` |

### Cuándo no se llama

- Cambios hechos por el propio sketch con `bank.write()`, `bank.update()` o escribiendo el arreglo.
- Actualizaciones del `Aggregator`.
- FC15 (archivos): ya tiene su propio punto de extensión en `DeviceHooks::writeFile`.
- Servidor en modo solo escucha (listen-only): las peticiones no se procesan.
- Servidor sin `begin()` exitoso.

### Restricciones a documentar para el usuario

- El callback se ejecuta dentro de `server.task()`. No debe llamar a `server.task()`.
- Puede leer y modificar el banco.
- Mientras se ejecuta no se atienden peticiones; debe ser breve.

### Interruptor de compilación

- Macro `MODBUS_ENABLE_ON_WRITE` en `Config.h`, con el mismo estilo que `MODBUS_ENABLE_DIAGNOSTICS`, `MODBUS_ENABLE_FILE_RECORDS` y `MODBUS_ENABLE_DEVICE_ID`. Valor por defecto `1` en todas las plataformas.
- Con `0`: no se compila ni el puntero, ni el contexto, ni el código que lo invoca. **Costo cero en RAM y en flash**, comprobable comparando tamaños.
- Con `0`, `Server::onWrite` no existe: un sketch que lo use falla al compilar con un error claro, en vez de compilar y no avisar nunca. Si se puede, agregar un `#error` o `static_assert` con un mensaje que nombre la macro.
- A diferencia de las otras tres macros, esta no lleva `#warning` en AVR.

### Implementación sugerida (no obligatoria)

`Server.cpp` ya tiene `buildAuthRequest()`, que extrae `isWrite`, `writeAddress` y `writeCount` de la petición. Reutilizarlo evita duplicar el análisis de las funciones de escritura. El área sale de la función: FC05/FC0F → `Coil`, el resto → `Holding`.

## 4. Lo que no debe cambiar

- Comportamiento, RAM y flash de un sketch que no llama a `onWrite` con la macro en `1`: solo se acepta el costo del puntero y el contexto.
- Orden y contenido de las respuestas Modbus.
- `WriteValidator`, `onAuthorize*` y `DeviceHooks` siguen funcionando igual.

## 5. Pruebas y criterio de cierre

Tests nuevos en `test/test_core` (cada uno debe fallar si se quita la llamada):

1. FC06 aceptado → una llamada con `Holding`, dirección correcta, `count=1`; el valor ya está guardado al entrar al callback.
2. FC10 de 3 registros → una sola llamada con `count=3`.
3. FC05 y FC0F → `Area::Coil`.
4. FC16 → una llamada, `count=1`.
5. FC17 → una llamada con el rango de **escritura**, no el de lectura.
6. FC06 con el mismo valor que ya había → una llamada.
7. Escritura rechazada (dirección no mapeada, bloque `ReadOnly`, `WriteValidator` que rechaza, autorización que rechaza) → cero llamadas. En FC10 con un registro rechazado en el medio → cero llamadas y banco intacto.
8. Broadcast de FC06 → una llamada y ninguna respuesta.
9. `bank.update()`, `bank.write()` y el `Aggregator` → cero llamadas.
10. Servidor en solo escucha → cero llamadas.
11. La respuesta ya fue enviada cuando se ejecuta el callback.

Verificación de tamaño, obligatoria por la decisión del propietario:

- Compilar `examples/RtuServer` para `uno` con `MODBUS_ENABLE_ON_WRITE=1` y con `=0`, y publicar los cuatro números (RAM y flash en cada caso) en `docs/AVR.md` y su traducción.
- Con `=0` los tamaños deben ser **idénticos** a los de antes de este cambio.
- `scripts/avr_budget.sh` debe seguir pasando; agregar al script o a CI una compilación con `=0` para que el interruptor no se rompa sin que nadie lo note.

Cierre: los 11 tests, la suite completa (`pio test -e native`, `-e native-transport`), compilación estricta, `avr_budget.sh`, `interop_test.sh` y `build_examples.sh`.

## 6. Documentación

| Archivo | Qué agregar |
|---|---|
| `docs/API.md` y `docs/es/API.md` | Firma, tabla de cuándo se llama y cuándo no, restricciones del callback, ejemplo, y la macro `MODBUS_ENABLE_ON_WRITE` |
| `docs/AVR.md` y `docs/es/AVR.md` | Costo medido en Uno con la macro en 1 y en 0, y cómo apagarla (en PlatformIO: `build_flags = -DMODBUS_ENABLE_ON_WRITE=0`; en Arduino IDE: indicar el mecanismo que la librería ya documenta para las otras macros) |
| `src/modbus/Config.h` | Comentario junto a la macro |
| `CHANGELOG.md` y `CHANGELOG.es.md` | Entrada en "Added" |
| `README.md` y `README.es.md` | Una línea en la lista de funciones |
| Ejemplos | Mostrar `onWrite` en un ejemplo de servidor, con comentarios, sin quitar la forma simple (leer el arreglo en `loop()`) que pide E-2. Preferible un ejemplo aparte, por ejemplo `RtuServerOnWrite`, para que el ejemplo mínimo siga siendo mínimo; si se agrega, sumarlo a `scripts/build_examples.sh` |

## 7. Relación con otros pendientes

- Cierra la decisión que quedaba abierta en E-2 del informe de ejemplos. E-1, E-3, E-4 y E-5 de ese informe siguen pendientes y no dependen de esto.
- Siguen esperando ratificación del propietario los cuatro cambios de API ya implementados (`update()`, `onAuthorizeRequest`, `count()` de 32 bits, callback de broadcast inmediato), y las observaciones V-1 a V-3 del informe de verificación.
