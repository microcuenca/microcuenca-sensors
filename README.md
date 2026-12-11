# microcuenca-sensors

Firmware de las estaciones de monitoreo de la microcuenca (UVG), para NodeMCU v3 (ESP8266) en Arduino.

Cada estación hace lo siguiente:

- Mide calidad de agua, clima y nivel del río cada 15 minutos.
- Guarda las muestras en una pila de memoria RTC mientras duerme.
- Pasa las muestras a la flash por bloques.
- Sube todo al final del día al [servidor](https://github.com/microcuenca/microcuenca-server) y solo lo borra cuando el servidor confirma que lo recibió.
- Cada 6 horas envía un ping de monitoreo con el estado de cada sensor.

Documentación (compartida con el servidor):

- [docs/ARQUITECTURA.md](docs/ARQUITECTURA.md): pila de tareas, prioridades y autonomía.
- [docs/PROTOCOLO.md](docs/PROTOCOLO.md): registro binario, webhook y ping.
- [docs/PINOUT.md](docs/PINOUT.md): pines y conexiones para el PCB.

## Compilar y subir

```powershell
$cli = "C:\Program Files\Arduino CLI\arduino-cli.exe"
copy main\secrets.example.h main\secrets.h        # WiFi, URL del servidor y token de la estación
& $cli core install esp8266:esp8266               # requiere la URL del board manager de ESP8266
& $cli lib install OneWire DallasTemperature "Adafruit ADS1X15" RTClib
& $cli compile --fqbn esp8266:esp8266:nodemcuv2 main
& $cli upload -p COM6 --fqbn esp8266:esp8266:nodemcuv2 main
& $cli monitor -p COM6 -c baudrate=115200
```

Por defecto compila en modo de **prueba**: sensores simulados y sin deep sleep. Para compilar la versión de campo:

```powershell
& $cli compile --fqbn esp8266:esp8266:nodemcuv2 main --build-property "compiler.cpp.extra_flags=-DSIMULAR_SENSORES=0 -DUSAR_DEEP_SLEEP=1"
```

El deep sleep requiere unir **D0 con RST**.

Para pruebas de banco se pueden acortar los tiempos (muestra cada minuto, ping cada 3 ciclos):

```powershell
& $cli compile --fqbn esp8266:esp8266:nodemcuv2 main -u -p COM6 --build-property "compiler.cpp.extra_flags=-DINTERVALO_MUESTREO_S=60UL -DCICLOS_POR_PING=3"
```

## Estructura

```
main/main.ino          arranque: estado RTC -> pila de tareas
main/tareas.*          pila de tareas (medir, apilar, volcar, ping, subir, dormir)
main/sensores.*        lectura y conversión por grupo de sensores
main/registro.*        registro binario de 32 B y CRC
main/almacenamiento.*  cola en LittleFS con confirmación del servidor
main/red.*             WiFi, NTP, ping y subida en streaming
main/monitoreo.*       JSON del ping (auditoría por sensor)
main/logs.*            logs de errores (cambios de estado, crashes) enviados al servidor
main/reloj.*           DS3231 / hora estimada
main/config.h          pines, tiempos, calibración, prioridades
pruebas/blink/         prueba de comunicación con la placa
docs/                  arquitectura, protocolo, pines
```
