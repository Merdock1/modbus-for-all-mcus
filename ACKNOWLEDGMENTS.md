# Acknowledgments

*Español más abajo.*

Modbus for All MCUs 5.0 is a new code base, written for this project and
released under the BSD 3-Clause license (see [LICENSE.txt](LICENSE.txt)).
It does not contain source code from the projects below, but it would not
exist without them.

## Where the project comes from

- **modbus-arduino** by André Sarmento Barbosa (2015) and
  **modbus-esp8266** by Alexander Emelianov (2017 onwards), both BSD
  3-Clause.  This project started as a fork of that library.  The 4.x line,
  which still contains their code under their copyright notice, lives at
  <https://github.com/Merdock1/modbus-esp8266>.

## Ideas

- **SimpleModbusNG** (<https://github.com/angeloc/simplemodbusng>, GPL-3.0),
  based on SimpleModbus by Juan Bester:
  named registers through an `enum`, and a master driven by a table of
  periodic requests.  Only the usage ideas were taken; no code was copied.  The same applies to the
  easy layer (`ModbusEasy.h`) and the polling table: both are written from
  scratch on top of this library's classes.

## AI assistance

- The 5.0 code base was written, audited and verified with the help of AI
  assistants working under the author's direction: **DeepSeek** and
  **Claude** (by Anthropic).  Design decisions, approval of every change and
  responsibility for the result remain with the author, Fernando Montes de
  Oca.

## Specifications

- The MODBUS specifications published by the Modbus Organization
  (<https://modbus.org>) are the reference for the protocol behaviour.
  Copies are kept in `docs/modbus/` under their own terms
  (see `docs/modbus/modbus-eula.txt`).

---

# Agradecimientos

Modbus for All MCUs 5.0 es una base de código nueva, escrita para este
proyecto y publicada bajo la licencia BSD de 3 cláusulas (ver
[LICENSE.txt](LICENSE.txt)).  No contiene código fuente de los proyectos
siguientes, pero no existiría sin ellos.

## De dónde viene el proyecto

- **modbus-arduino**, de André Sarmento Barbosa (2015), y
  **modbus-esp8266**, de Alexander Emelianov (desde 2017), ambas BSD de 3
  cláusulas.  Este proyecto empezó como una bifurcación de esa librería.  La
  línea 4.x, que conserva su código bajo su aviso de copyright, está en
  <https://github.com/Merdock1/modbus-esp8266>.

## Ideas

- **SimpleModbusNG** (<https://github.com/angeloc/simplemodbusng>, GPL-3.0),
  basada en SimpleModbus de Juan Bester:
  registros con nombre mediante un `enum`, y un maestro guiado por una tabla
  de consultas periódicas.  Se tomaron solo las ideas de uso; no se copió
  código.

## Asistencia de IA

- La base de código 5.0 se escribió, auditó y verificó con la ayuda de
  asistentes de IA que trabajaron bajo la dirección del autor: **DeepSeek** y
  **Claude** (de Anthropic).  Las decisiones de diseño, la aprobación de cada
  cambio y la responsabilidad por el resultado son del autor, Fernando Montes
  de Oca.

## Especificaciones

- Las especificaciones MODBUS publicadas por la Modbus Organization
  (<https://modbus.org>) son la referencia del comportamiento del protocolo.
  Las copias de `docs/modbus/` se rigen por sus propios términos
  (ver `docs/modbus/modbus-eula.txt`).
