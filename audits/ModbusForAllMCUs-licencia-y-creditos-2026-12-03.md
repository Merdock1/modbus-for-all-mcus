# Modbus for All MCUs — Verificación de origen del código, licencia y créditos

- **Fecha:** 2026-12-03
- **Pedido del propietario:** verificar cuánto queda del código original y actualizar licencia y créditos a lo más conveniente.
- **Autor:** auditor (Claude). Por instrucción expresa del propietario, esta vez el auditor modificó cinco archivos fuera de `audits/` (§4). No tocó código fuente.
- **Aviso:** el auditor no es abogado. Esto es una verificación técnica y una recomendación, no asesoramiento legal.

## 1. Resultado

**No queda código de los proyectos originales en el repositorio actual.** La licencia sigue siendo BSD de 3 cláusulas, ahora a nombre del propietario, y los autores originales pasan de titulares a agradecimientos.

## 2. Cómo se verificó

Se comparó todo el repositorio actual contra las dos librerías de origen, descargadas en su último estado público:

| Origen | Estado comparado |
|---|---|
| `emelianov/modbus-esp8266` (igual a la línea 4.x en `Merdock1/modbus-esp8266`) | commit `73f1911`, 27-10-2024 |
| `andresarmento/modbus-arduino` | commit `c1ae76a`, 11-11-2015 |

En total 71 archivos de código original contra todos los `.h`, `.cpp` e `.ino` actuales (`src/`, `examples/`, `test/`), sin comentarios. Tres pruebas, de menos a más exigente:

| Prueba | Qué detecta | Coincidencia |
|---|---|---|
| Secuencias de 8 símbolos idénticos | Fragmentos cortos copiados | 0,96 % |
| Secuencias de 15 símbolos idénticos | Líneas o bloques copiados | **0,07 %** (30 de 40166) |
| Secuencias de 25 símbolos con los nombres de variables y funciones borrados | Código copiado y luego renombrado | **0,12 %** (48 de 39700) |

Las pocas coincidencias se revisaron una por una y son expresiones comunes de Arduino, no código del proyecto original:

- `void setup() { Serial.begin(115200); Serial1.begin(…` en el ejemplo `Aggregator`.
- `WiFi.begin("SSID", "PASSWORD"); while (WiFi.…` en ejemplos con WiFi.
- `#if defined(ESP8266) #include <ESP8266WiFi.h> #elif …` en `TcpPort.h`.
- `#include <ESP8266WiFi.h> #include <time.h>` en `TlsServer`.
- En la prueba con nombres borrados, la estructura repetitiva de `Address.h` (cuatro funciones de una línea) y de la lista de resultados en `Result.h`.

Además se compararon 1637 líneas de texto de documentación, scripts y archivos de configuración: **ninguna** es igual a una de los originales.

Coincide con lo observado en las auditorías: la versión 5.0 tiene otra arquitectura (núcleo, transportes y servicios separados, banco por bloques, espacio de nombres `modbus`), otros nombres y otro cálculo de CRC.

## 3. Límites de la verificación

- No se puede leer el historial de `git`, así que no se comprobó cuándo ni cómo se reemplazó cada archivo.
- La comparación detecta copia literal y copia renombrada; no detecta código reescrito a mano siguiendo el original línea por línea. No hay indicios de eso, pero la prueba no lo descarta.
- Los PDF de `docs/modbus/` son de la Modbus Organization y tienen sus propios términos (`docs/modbus/modbus-eula.txt`); no forman parte de este cambio.
- La línea 4.x, en `Merdock1/modbus-esp8266`, **sí** contiene el código original y debe conservar su licencia y sus avisos tal como están.

## 4. Qué se cambió

| Archivo | Antes | Ahora |
|---|---|---|
| `LICENSE.txt` | BSD-3-Clause, copyright de Barbosa (2015) y Emelianov (2017) | BSD-3-Clause, `Copyright (c) 2026, Merdock1`. Las tres cláusulas y el descargo no cambian. Pasa de Latin-1 a UTF-8 |
| `ACKNOWLEDGMENTS.md` | no existía | Nuevo, en inglés y español: origen del proyecto (Barbosa, Emelianov, con enlace a la línea 4.x), ideas tomadas de SimpleModbusNG (aclarando que no se copió código) y especificaciones Modbus |
| `library.properties` | `author=Andre Sarmento Barbosa, Alexander Emelianov, Merdock1` | `author=Merdock1` |
| `library.json` | tres autores | `Merdock1` como autor y mantenedor; `"license": "BSD-3-Clause"` sin cambios |
| `README.md`, sección License | "Original credits: …" | Remite a `LICENSE.txt` y a `ACKNOWLEDGMENTS.md` |

## 5. Por qué esta opción

- **BSD-3-Clause se mantiene** porque es la que mejor sirve al objetivo del proyecto: uso educativo y también profesional. Permite usar la librería en un producto sin obligar a publicar el firmware. GPL lo impediría en la práctica para uso industrial, y no hace falta: de SimpleModbusNG se toman ideas, que no tienen licencia, no código.
- **El titular pasa a ser el propietario** porque el código actual es suyo. Mantener como titulares a personas que no escribieron nada de lo que hay sería inexacto, y además les atribuye un código que no revisaron.
- **Los autores originales se reconocen en un archivo aparte**, no dentro de la licencia, para que el texto de `LICENSE.txt` quede estándar y las herramientas (GitHub, PlatformIO, Arduino) lo identifiquen bien.

## 6. Decisiones que quedan para el propietario

1. **Nombre del titular.** Se usó `Merdock1`, que es el que ya figuraba en el repositorio. Si se prefiere nombre y apellido, hay que cambiarlo en `LICENSE.txt`, `library.properties` y `library.json`. Para un reclamo de autoría, un nombre real es más sólido que un alias.
2. **Año.** Se puso 2026. Si la reescritura empezó antes, puede ponerse el rango.

## 7. Pendiente para el editor

- `README.es.md`: agregar la sección de licencia equivalente a la de `README.md`.
- `CHANGELOG.md` y `CHANGELOG.es.md`: anotar el cambio de titular y el archivo nuevo.
- Opcional: una línea `// SPDX-License-Identifier: BSD-3-Clause` al inicio de cada archivo de `src/`.
- No agregar código de terceros sin anotarlo en `ACKNOWLEDGMENTS.md` con su licencia. Código GPL (por ejemplo de SimpleModbusNG) no puede entrar mientras la licencia sea BSD.
