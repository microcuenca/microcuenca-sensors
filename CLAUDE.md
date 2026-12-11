# microcuenca-sensors — Firmware de la estación (ESP8266)

Proyecto UVG: 4 estaciones de monitoreo en una microcuenca. Cada estación mide, guarda y sube datos a un servidor que analiza, audita sensores y exporta a WEAP.
Repositorios: https://github.com/microcuenca/microcuenca-sensors (este) · https://github.com/microcuenca/microcuenca-server (carpeta local `servidor/`, repo aparte e ignorado aquí).
Documentos de origen: `Propuesta_Sensores.pdf` y `Presupuesto 2026.pdf` (la propuesta habla de ESP32; el prototipo usa ESP8266).

## Estructura
- `main/` — sketch Arduino (la carpeta debe llamarse igual que `main.ino`). Ver README para cada módulo.
- `docs/` — ARQUITECTURA, PROTOCOLO (contrato con el servidor) y PINOUT (PCB). **Compartida con microcuenca-server: si cambia, copiarla al otro repo.**
- `pruebas/blink/` — prueba de comunicación.

## Hardware y entorno (verificado 2026-12-11)
- NodeMCU v3 (Lolin, ESP8266EX / ESP-12E, 4 MB), USB CH340, chip id 643D31, **COM6** (COM3/4/5/7 son Bluetooth).
- FQBN `esp8266:esp8266:nodemcuv2` (core 3.1.2). arduino-cli en `C:\Program Files\Arduino CLI\arduino-cli.exe` (no está en el PATH).
- Librerías: OneWire, DallasTemperature, Adafruit ADS1X15, RTClib.
- Compilar las DOS variantes antes de entregar cambios (ambas sin advertencias con `--warnings all`):
  - prueba: `compile --fqbn esp8266:esp8266:nodemcuv2 main`
  - campo: `... --build-property "compiler.cpp.extra_flags=-DSIMULAR_SENSORES=0 -DUSAR_DEEP_SLEEP=1"`
- Servidor: sin Rust en la PC; todo con Docker dentro de `servidor/` (ver su CLAUDE.md).

## Diseño (ver docs/ARQUITECTURA.md)
- **Pila de tareas** por despertar (`tareas.cpp`): una acción a la vez, RAM constante (~34 KB/80 KB). Las tareas pueden apilar otras.
- **Prioridad a los sensores**: medir → guardar en pila RTC → (red solo con batería y tiempo de sobra). Nada se borra de flash sin `procesados == N` del servidor.
- Registro binario de 32 B (`tipos.h`/`registro.cpp`), pila RTC de 12, volcado a flash cada 8, cola `/cola.bin` + `/cola.ptr` (~500 días).
- Subida al final del día (23:00 local), backoff 1→6 h, streaming desde flash con CRC-32; ping cada 6 h con diagnóstico por sensor.
- Solo 1 ADC ⇒ dos ADS1115 (0x48 calidad, 0x49 campo). SHT31 0x44 (aire, WEAP). PCF8583 0x50 (lluvia mientras duerme). DS3231 0x68.
- Deep sleep: puente D0→RST. Pines de arranque: D3/D4 en alto, D8 en bajo.

## Reglas
- Español en código, comentarios y documentación.
- Cambios al registro binario, bits de error o rutas ⇒ actualizar `docs/PROTOCOLO.md`, `src/modelo.rs` del servidor y el firmware juntos; cambiar `MAGIA_ESTADO` en `main.ino` si cambia `EstadoRTC`.
- Mantener `docs/PINOUT.md` sincronizado con `config.h`.
- **Pedir confirmación antes de subir (flashear) a la placa.** `secrets.h` nunca se versiona.
- **Hacer commit y push de cada cambio terminado** (compilado/probado), en el repo que corresponda, con mensajes en español. Revisar antes que no entren secretos.
- Firmware actual en la placa (2026-12-11): modo simulado, tiempos normales (15 min, ping cada 6 h), sin deep sleep.
- No inventar precios ni modelos: lo no cotizado se marca "por cotizar".

## Pendientes
- Modelos definitivos (turbidez, OD, nivel, pluviómetro, piranómetro) y cotizaciones.
- Módem celular/eSIM y migración a ESP32 para campo; power budget con consumos medidos.
- Servidor en AWS con HTTPS y certificado fijado en el firmware (`setTrustAnchors`).
