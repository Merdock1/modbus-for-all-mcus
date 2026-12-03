# Modbus for All MCUs — Contraste del informe externo sobre variables con nombre

- **Fecha:** 2026-12-03
- **Informe evaluado:** `revision_modbus_for_all_mcus_usabilidad_variables_nombradas_2026-12-03.md` (externo; declara que no ejecutó nada).
- **Se contrasta con:** `audits/ModbusForAllMCUs-mejoras-y-simplificacion-2026-12-03.md` y `audits/ModbusForAllMCUs-referencia-simplemodbusng-2026-12-03.md`.
- **Autor:** auditor (Claude). No modifica código fuente.
- **Método:** lectura del código actual y compilación para Arduino Uno de cuatro variantes del mismo sketch (3 holding registers y 2 coils con nombre). Compilado, no ejecutado en hardware.

## 1. Veredicto

El informe externo es correcto en lo que describe y coincide con el auditor en lo principal: nombrar los registros con `enum`, no copiar código de SimpleModbusNG por la licencia, y no usar nombres de texto en el núcleo. Aporta dos ideas que el auditor no había propuesto y que conviene adoptar: **referencias C++ como variables con nombre** y **`namespace` por área**.

Su propuesta central, las clases `HoldingRef` y `CoilRef` enlazadas al banco, **no se recomienda tal como está diseñada**: la medición muestra que cuesta memoria y flash para dar algo que las referencias de C++ ya dan gratis. Hay una variante mucho más barata para el único beneficio real que aportan (que un coil se comporte como `bool`).

El informe cubre solo una parte del problema de usabilidad: no trata el maestro, ni la cantidad de objetos que hay que declarar, ni los comentarios.

## 2. Medición

Mismo servidor RTU, 3 holding registers y 2 coils, Arduino Uno:

| Variante | RAM | Flash | Costo frente a la base |
|---|---|---|---|
| A. `enum` por área y arreglos (nivel 1 del informe) | 680 B | 10802 B | base |
| B. Referencias `uint16_t&` (nivel 2 del informe) | 680 B | 10802 B | **0 B / 0 B** |
| C. `HoldingRef` / `CoilRef` enlazadas al banco (nivel 3 del informe) | 712 B | 11194 B | +32 B RAM, +392 B flash |
| D. Referencias + envoltorio fino `Coil` con semántica `bool` | 682 B | 10808 B | +2 B RAM, +6 B flash |

La variante C cuesta unos 6 B de RAM por variable y, además, cada lectura o escritura recorre la lista de bloques del banco para encontrar la dirección, en vez de acceder a la memoria directamente. El prototipo de C fue escrito por el auditor siguiendo la descripción del informe (puntero al banco más dirección, `bind()`, `get()`, `set()` vía `update()`).

## 3. Contraste punto por punto

| Punto del informe externo | Veredicto | Comentario |
|---|---|---|
| Estado del repositorio (107 tests, 20/20 ejemplos, `onWrite`) | **Correcto** | El auditor lo comprobó por ejecución en la ronda anterior |
| No hay API de nombres; el banco trabaja por dirección | **Correcto** | |
| Cada coil ocupa un `uint16_t`; las escrituras se normalizan a 0/1 | **Correcto** | Coincide con F-2 del auditor (64 coils = 128 B) |
| SimpleModbusNG está centrada en holding registers | **Correcto pero incompleto** | No menciona que su cabecera declara que no cumple la especificación, que usa 8N1 fijo, que solo admite `Serial`, ni que su ejemplo de maestro no compila |
| Licencia GPL-3.0 frente a BSD-3-Clause | **Correcto** | Mismo aviso que el auditor |
| Nivel 1: `enum` dentro de `namespace HR` / `namespace COIL` | **Adoptar** | Mejora la propuesta del auditor (un `enum` suelto): el `namespace` evita choques de nombres entre áreas y hace legible `holdingValues[HR::Setpoint]`. Costo cero |
| Nivel 2: `uint16_t& temperature = holdingValues[HR::Temperature];` | **Adoptar** | Idea nueva y la mejor del informe: el sketch escribe `temperature = 235;`. Costo cero medido. Funciona hoy sin tocar la librería |
| Nivel 3: `HoldingRef` / `CoilRef` con `bind()` al banco | **No recomendado así** | Ver §2 y §4 |
| No usar `String`, `std::map` ni nombres de texto en el núcleo | **Correcto** | |
| `onWrite` para sincronizar coils con salidas físicas, con comprobación de rango `address <= X && address + count > X` | **Correcto** | La comprobación de rango es un buen detalle para el ejemplo: un FC0F que escribe varios coils avisa una sola vez con el rango |
| Advertencia de seguridad: un coil remoto no debería accionar una salida peligrosa sin validaciones | **Correcto** | Conviene decirlo en `docs/`; la herramienta para rechazar es `WriteValidator` |
| Conversión 16/32 bits, `float`, orden de palabras | **Coincide** | Es F-3 del auditor. El propietario ya tiene una librería de conversión; lo razonable es un ejemplo que las combine |
| Escalado a unidades de ingeniería (`setEngineeringValue`) | **Posponer** | Es lógica de aplicación; dentro de la librería obliga a decidir redondeo, rango y tipo por el usuario. Mejor un ejemplo |
| Coils empaquetados, como tarea separada | **Coincide** | |
| Diccionario opcional de nombres para diagnóstico | **Posponer** | Sin caso de uso concreto todavía |
| Criterios de aceptación (§9 del informe) | **Válidos** | En especial medir RAM y flash antes y después, que es lo que hizo el auditor en §2 |

Detalle menor: el informe anuncia "tres niveles" con el tercero como nombres en tiempo de ejecución, pero después llama nivel 3 a las referencias tipadas. No afecta el contenido.

## 4. Por qué no `HoldingRef` / `CoilRef` enlazadas al banco

1. **Cuestan y son más lentas** sin dar nada que la referencia de C++ no dé (§2).
2. **Introducen un modo de fallo nuevo.** Una referencia de C++ no puede quedar sin enlazar; un `HoldingRef` sí, si se olvida `bind()` o la dirección no está mapeada. El propio informe lo reconoce y propone que `set()` devuelva un estado y que `get()` use parámetro de salida, con lo cual se pierde la sintaxis simple (`temperature = 235;`) que era el objetivo.
3. **El argumento de las políticas no aplica.** El informe pide que la API tipada use `update()` para no saltarse `ReadOnly`. Pero `ReadOnly` y `WriteValidator` protegen contra el maestro remoto; el sketch es el dueño de sus arreglos y escribir en ellos directamente ya es la vía legítima.

Lo único que las referencias simples no dan es que un coil sea un `bool` de verdad. Para eso alcanza un envoltorio fino sobre la referencia, sin banco ni `bind()`:

```cpp
struct Coil {
    uint16_t& raw;
    constexpr explicit Coil(uint16_t& r) : raw(r) {}
    operator bool() const { return raw != 0; }
    Coil& operator=(bool v) { raw = v ? 1 : 0; return *this; }
};

uint16_t& temperature = holdingValues[HR::Temperature];
uint16_t& setpoint    = holdingValues[HR::Setpoint];
Coil pumpEnable(coilValues[COIL::PumpEnable]);
Coil alarm(coilValues[COIL::Alarm]);

void loop() {
    server.task();
    temperature = analogRead(A0);
    alarm = temperature > setpoint;
    digitalWrite(LED_BUILTIN, pumpEnable ? HIGH : LOW);
}
```

Es la variante D de la tabla: 2 B de RAM y 6 B de flash para cinco variables. Se enlaza al declarar, así que no puede quedar sin enlazar.

Advertencia que debe ir en la documentación para B y D: las referencias tienen que declararse **después** de los arreglos, y solo sirven con arreglos propios del sketch (no con `StaticBank`, que no expone su almacenamiento).

## 5. Lo que el informe externo no cubre

Está en los informes anteriores del auditor y sigue vigente:

- El lado **maestro**: tabla de sondeo sin bloqueo y sin callbacks, con estado por consulta (medido: 16 B por consulta).
- La **cantidad de piezas** para un esclavo mínimo (cuatro objetos, dos cabeceras, velocidad escrita dos veces) y la capa fácil que lo reduce a un objeto.
- **Comentarios** en el código (K-1 a K-5) y ejemplos de servidor con el `loop()` vacío (J-1 a J-7).
- **Texto de errores**: 336 B de RAM en Uno por usar `toString()`.

## 6. Propuesta unificada

Las dos líneas de trabajo son compatibles y se suman:

1. **Ya, sin tocar la librería** (solo ejemplos y documentación): `enum` dentro de `namespace` por área, y referencias como variables con nombre, en todos los ejemplos de servidor. Un ejemplo con `onWrite` y comprobación de rango que maneje una salida física.
2. **Agregado mínimo a la librería, a aprobar:** el envoltorio `modbus::Coil` (y, si se quiere simetría, un alias `modbus::Holding` que sea simplemente `uint16_t&`). Costo medido: 2 B de RAM por cada cinco variables.
3. **Capa fácil** (`ModbusRtuSlave` y maestro por tabla), que el esclavo fácil usa junto con 1 y 2.
4. **Aparte, cada uno por su cuenta:** coils empaquetados en bits; ejemplo de 32 bits y `float`.
5. **No hacer por ahora:** `HoldingRef`/`CoilRef` enlazadas al banco, escalado a unidades dentro de la librería, diccionario de nombres.

## 7. Decisiones del propietario

1. Adoptar `enum` + `namespace` + referencias como estilo oficial de los ejemplos. Recomendado; no cambia la librería y el editor puede empezar ya.
2. Agregar el envoltorio fino `Coil`. Recomendado.
3. Descartar por ahora `HoldingRef`/`CoilRef` enlazadas al banco. Recomendado, por la medición de §2.
4. Sigue pendiente la decisión sobre la capa fácil (esclavo y maestro por tabla) del informe anterior.
