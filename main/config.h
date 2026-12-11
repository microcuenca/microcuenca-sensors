// =====================================================================
//  config.h — Configuración de la estación (pines, tiempos, calibración)
//  Placa: NodeMCU v3 (ESP8266, ESP-12E). Ver docs/PINOUT.md para el PCB.
// =====================================================================
#pragma once
#include <Arduino.h>

// ---------------------------- Identidad ------------------------------
#define ESTACION_ID        "E1"        // E1..E4, una por punto de la microcuenca
#define FW_VERSION         "0.2.0"

// ---------------------------- Modos ----------------------------------
// Se pueden forzar al compilar:
//  --build-property "compiler.cpp.extra_flags=-DSIMULAR_SENSORES=0 -DUSAR_DEEP_SLEEP=1"
// 1: deep sleep real (requiere puente D0 -> RST). 0: delay + reinicio (mesa de pruebas).
#ifndef USAR_DEEP_SLEEP
#define USAR_DEEP_SLEEP    0
#endif
// 1: valores sintéticos para probar el pipeline sin sensores.
#ifndef SIMULAR_SENSORES
#define SIMULAR_SENSORES   1
#endif

// Sensores instalados (bit = SensorId en tipos.h). Un sensor no instalado no
// genera errores ni alertas. Ej.: sin piranómetro ni SHT31 -> ~((1<<5)|(1<<9))
#define SENSORES_INSTALADOS  0x07FF

// ---------------------------- Tiempos --------------------------------
// (INTERVALO_MUESTREO_S y CICLOS_POR_PING se pueden acortar al compilar para pruebas de banco)
#ifndef INTERVALO_MUESTREO_S
#define INTERVALO_MUESTREO_S   (15UL * 60UL)   // una muestra cada 15 min (96/día)
#endif
#define ZONA_HORARIA_H         (-6)            // Guatemala
#define HORA_ENVIO_LOCAL       23              // subida diaria "al final del día"
#define CICLOS_ENVIO_SIN_HORA  96              // si no hay hora: subir cada 96 ciclos
#ifndef CICLOS_POR_PING
#define CICLOS_POR_PING        24              // ping de monitoreo cada 6 h
#endif
#define ESTABILIZACION_MS      8000            // sensores encendidos antes de medir
#define LECTURAS_POR_CANAL     11              // se toma la mediana

// ------------------- Pila de mediciones (memoria RTC) ----------------
#define PILA_RTC_MAX           12   // capacidad (12 x 32 B); no subir: límite de 512 B
#define PILA_VOLCAR            8    // volcar a flash cada 8 registros (2 h)
#define LOGS_RTC_MAX           6    // pila de logs de errores en RTC (6 x 12 B)

// --------------------- Prioridad de los sensores ---------------------
// La medición y su guardado van SIEMPRE primero; la red solo usa lo que sobra.
#define BAT_MIN_RED_V          11.9f   // por debajo: no se enciende el WiFi
#define BAT_VOLCAR_YA_V        12.0f   // por debajo: volcar a flash en cada ciclo
#define PRESUPUESTO_RED_MS     90000UL // tiempo máximo con WiFi por despertar
#define REINTENTO_MIN_CICLOS   4       // primer reintento a la hora
#define REINTENTO_MAX_CICLOS   24      // backoff exponencial hasta 6 h

// ---------------------------- Red ------------------------------------
#define WIFI_TIMEOUT_MS        20000
#define NTP_TIMEOUT_MS         10000
#define HTTP_TIMEOUT_MS        15000
#define LOTE_REGISTROS         128     // 128 x 32 B = 4 KB por POST (streaming)
#define RUTA_LECTURAS          "/api/v1/lecturas.bin"
#define RUTA_PING              "/api/v1/ping"
#define RUTA_LOGS              "/api/v1/logs"
#define LOGS_POR_POST          16      // eventos por POST de logs

// ---------------------------- Pines ----------------------------------
// D0  GPIO16 -> RST (despertar de deep sleep). NO usar para otra cosa.
#define PIN_I2C_SCL        D1   // GPIO5
#define PIN_I2C_SDA        D2   // GPIO4
#define PIN_LED_ESTADO     D4   // GPIO2, LED integrado (activo en bajo). Pull-up de arranque.
#define PIN_ONEWIRE        D5   // GPIO14, DS18B20 (pull-up 4.7k a 3.3V)
#define PIN_PULSOS_CAUDAL  D6   // GPIO12, YF-201 solo en banco de pruebas
#define PIN_PWR_SENSORES   D7   // GPIO13, MOSFET del riel 5V de sensores analógicos
#define PIN_PWR_12V        D8   // GPIO15, boost 12V del sensor de nivel (pull-down 10k)
// D3 GPIO0: reservado (arranque). A0: reservado. RX/TX: depuración USB.

// ---------------------------- I2C ------------------------------------
#define I2C_ADS_CALIDAD    0x48 // ADS1115 #1, ADDR->GND: pH, EC/TDS, turbidez, OD
#define I2C_ADS_CAMPO      0x49 // ADS1115 #2, ADDR->VDD: piranómetro, nivel, batería
#define I2C_SHT31          0x44 // temperatura y humedad del aire (WEAP)
#define I2C_PCF8583        0x50 // contador de pulsos del pluviómetro (A0->GND)
#define I2C_DS3231         0x68 // reloj (la EEPROM del módulo va en 0x57)

#define CH_PH              0    // ADS #1
#define CH_EC              1
#define CH_TURBIDEZ        2
#define CH_OD              3
#define CH_NIVEL           2    // ADS #2 (A0-A1 diferencial = piranómetro)
#define CH_BATERIA         3

// ------------------- Divisores de entrada -----------------------------
#define DIV_PH             1.5f                // 10k / 20k
#define DIV_EC             1.5f
#define DIV_TURBIDEZ       1.5f
#define DIV_OD             1.5f
#define DIV_BATERIA        (122.0f / 22.0f)    // 100k / 22k, batería 12 V
#define SHUNT_NIVEL_OHM    150.0f              // 4-20 mA -> 0.6-3.0 V

// ---------------------------- Calibración ----------------------------
#define PH_V_7             2.50f     // salida del módulo en buffer pH 7 (25 °C)
#define PH_V_4             3.04f     // salida del módulo en buffer pH 4
#define TDS_K_CAL          1.00f
#define TDS_FACTOR_EC      0.5f      // TDS(ppm) = EC(µS/cm) * 0.5
#define OD_V_CAL_MV        1600.0f   // mV en aire saturado
#define OD_T_CAL_C         25.0f
#define IRR_W_M2_POR_MV    5.0f      // Apogee SP-110-SS: ver certificado
#define NIVEL_RANGO_M      5.0f      // 20 mA = 5 m
#define NIVEL_OFFSET_M     0.0f
#define LLUVIA_MM_POR_PULSO 0.2f
#define TEMP_RESPALDO_C    20.0f

// ---------------------- Rangos de validación --------------------------
#define RANGO_TEMP_MIN     -5.0f
#define RANGO_TEMP_MAX     50.0f
#define RANGO_EC_MAX       20000.0f  // µS/cm
#define RANGO_TURB_MAX     3000.0f   // NTU
#define RANGO_OD_MAX       20.0f     // mg/L
#define RANGO_BAT_MIN      5.0f      // V (menos = divisor desconectado)
#define RANGO_BAT_MAX      16.0f

// ---------------------------- Almacenamiento -------------------------
#define ARCHIVO_COLA       "/cola.bin"   // registros de 32 B pendientes de subir
#define ARCHIVO_PUNTERO    "/cola.ptr"   // bytes ya confirmados por el servidor
#define ARCHIVO_TEMP       "/cola.tmp"
#define MAX_BYTES_COLA     (1536UL * 1024UL)  // ~49 000 registros ≈ 500 días
#define COMPACTAR_DESDE    (64UL * 1024UL)    // compactar cuando lo confirmado pase de 64 KB
#define ARCHIVO_LOGS       "/logs.bin"        // eventos de error pendientes de enviar
#define MAX_BYTES_LOGS     (6UL * 1024UL)     // 512 eventos; si se llena se cuentan como perdidos
