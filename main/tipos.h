// tipos.h — Estructuras compartidas del firmware
#pragma once
#include <Arduino.h>
#include "config.h"

// ------------------------- Bits de error por registro --------------------------
// Deben coincidir con ERRORES en el servidor (src/modelo.rs) y docs/PROTOCOLO.md.
enum ErrorBit : uint16_t {
  ERR_ADS_CALIDAD    = 1 << 0,   // ADS1115 0x48 no responde
  ERR_ADS_CAMPO      = 1 << 1,   // ADS1115 0x49 no responde
  ERR_TEMP           = 1 << 2,   // DS18B20 sin lectura válida
  ERR_PH             = 1 << 3,   // pH fuera de rango
  ERR_EC             = 1 << 4,   // EC fuera de rango
  ERR_TURBIDEZ       = 1 << 5,   // turbidez fuera de rango
  ERR_OD             = 1 << 6,   // OD fuera de rango
  ERR_NIVEL          = 1 << 7,   // lazo 4-20 mA abierto (<3.5 mA)
  ERR_LLUVIA         = 1 << 8,   // contador PCF8583 no responde
  ERR_HORA_APROX     = 1 << 9,   // sin RTC: hora estimada
  ERR_MEMORIA_LLENA  = 1 << 10,  // se descartaron registros antiguos por falta de espacio
  ERR_SIMULADO       = 1 << 11,  // datos sintéticos (modo prueba)
  ERR_AIRE           = 1 << 12,  // SHT31 (aire) no responde
  ERR_PILA_DESBORDADA = 1 << 13, // la pila RTC se llenó sin poder volcar a flash
};

// --------------------------- Sensores (auditoría) ------------------------------
enum SensorId : uint8_t {
  S_TEMP_AGUA = 0, S_PH, S_EC, S_TURBIDEZ, S_OD, S_IRRADIANCIA,
  S_NIVEL, S_LLUVIA, S_BATERIA, S_AIRE, S_RELOJ,
  N_SENSORES
};

enum EstadoSensor : uint8_t {
  SE_OK = 0,           // lectura válida
  SE_SIN_RESPUESTA,    // el periférico no contesta
  SE_FUERA_RANGO,      // contesta pero el valor no es físicamente posible
  SE_NO_INSTALADO,     // deshabilitado en SENSORES_INSTALADOS
  SE_SIMULADO,         // modo SIMULAR_SENSORES
};

// Diagnóstico de un sensor en el despertar actual (va en el ping de monitoreo).
struct Diag {
  uint8_t estado = SE_NO_INSTALADO;
  float crudo = NAN;   // magnitud eléctrica: V, mV, mA o pulsos
  float valor = NAN;   // magnitud física convertida
};

// ------------------------- Muestra en unidades físicas -------------------------
struct Muestra {
  uint32_t ts = 0;          // epoch UTC (s); 0 = sin hora
  float temp_agua = NAN;    // °C
  float ph = NAN;
  float ec = NAN;           // µS/cm
  float tds = NAN;          // ppm
  float turbidez = NAN;     // NTU
  float od = NAN;           // mg/L
  float irradiancia = NAN;  // W/m²
  float nivel = NAN;        // m
  float lluvia = NAN;       // mm desde el registro anterior
  float bateria = NAN;      // V
  float temp_aire = NAN;    // °C
  float humedad = NAN;      // %HR
  uint16_t err = 0;
};

// ------------------ Registro binario (32 bytes, little-endian) -----------------
// Formato en flash y en la subida. Ver docs/PROTOCOLO.md. Sin dato: SIN_DATO_*.
#define SIN_DATO_U16  0xFFFF
#define SIN_DATO_I16  ((int16_t)0x8000)

struct __attribute__((packed)) Registro {
  uint32_t ts;        // epoch UTC (s)
  int16_t  t_agua;    // 0.01 °C
  uint16_t ph;        // 0.01 pH
  uint16_t ec;        // 1 µS/cm
  uint16_t tds;       // 1 ppm
  uint16_t turb;      // 0.1 NTU
  uint16_t od;        // 0.01 mg/L
  uint16_t irr;       // 0.1 W/m²
  int16_t  nivel;     // 1 mm
  uint16_t lluvia;    // 0.1 mm
  uint16_t bat;       // 1 mV
  int16_t  t_aire;    // 0.01 °C
  uint16_t hr;        // 0.1 %
  uint16_t err;       // ErrorBit
  uint16_t crc;       // CRC-16/CCITT-FALSE de los 30 bytes anteriores
};
static_assert(sizeof(Registro) == 32, "Registro debe medir 32 bytes");

// ------------------------- Logs de errores (12 bytes) --------------------------
// Solo se registran CAMBIOS de estado (un sensor empieza a fallar / se recupera),
// no cada lectura fallida. Ver docs/PROTOCOLO.md.
enum CodigoLog : uint8_t {
  LOG_REINICIO = 1,       // dato = motivo (rst_info.reason), aux = exccause, extra = epc1
  LOG_SENSOR_FALLA,       // dato = SensorId, aux = EstadoSensor, extra = señal cruda (float)
  LOG_SENSOR_RECUPERADO,  // dato = SensorId, aux = lecturas fallidas que acumuló
  LOG_WIFI_FALLO,         // aux = WiFi.status()
  LOG_NTP_FALLO,
  LOG_SUBIDA_FALLO,       // aux = código HTTP (int16), extra = registros pendientes
  LOG_PING_FALLO,         // aux = código HTTP (int16)
  LOG_FS_FALLO,           // dato = 0 montar, 1 escribir
  LOG_PILA_DESBORDADA,
  LOG_MEMORIA_LLENA,
  LOG_BATERIA_BAJA,       // extra = voltaje (float): se suspende la red
  LOG_LOGS_PERDIDOS,      // aux = eventos descartados por falta de espacio
};

struct __attribute__((packed)) EventoLog {
  uint32_t ts;
  uint8_t  codigo;
  uint8_t  dato;
  uint16_t aux;
  uint32_t extra;
};
static_assert(sizeof(EventoLog) == 12, "EventoLog debe medir 12 bytes");

#define BANDERA_BATERIA_BAJA  0x01   // ya se registró la batería baja (evita repetir)
#define BANDERA_LOG_CRITICO   0x02   // hay un reinicio anormal sin reportar: contactar ya

// -------------------- Estado persistente en memoria RTC ------------------------
// Sobrevive al deep sleep y a reinicios por software (no a un corte de energía).
// Contiene la PILA de mediciones: se acumulan aquí mientras la placa duerme y se
// vuelcan a flash por bloques (menos escrituras, menos energía, RAM constante).
struct EstadoRTC {
  uint32_t magia;
  uint32_t ciclo;              // despertares desde el arranque en frío
  uint32_t epoch_estimado;     // hora estimada al despertar (si no hay DS3231)
  uint32_t conteo_lluvia;      // último conteo del PCF8583
  uint32_t ultimo_envio_ok;    // epoch del último envío completo
  uint32_t ultimo_dia_envio;   // día local (epoch/86400) del último envío diario
  uint32_t proximo_intento;    // ciclo a partir del cual se reintenta subir
  uint16_t fallos_envio;       // envíos fallidos consecutivos
  uint8_t  n_pila;             // registros en la pila RTC
  uint8_t  forzar_envio;       // 1: subir en el próximo despertar (servidor o envío parcial)
  uint8_t  fallos_sensor[12];  // lecturas fallidas consecutivas por SensorId
  uint8_t  n_logs;             // eventos en la pila de logs RTC
  uint8_t  banderas;           // BANDERA_*
  uint16_t logs_perdidos;      // eventos descartados desde el último envío
  EventoLog logs[LOGS_RTC_MAX];
  Registro pila[PILA_RTC_MAX];
  uint32_t crc;
};
static_assert(sizeof(EstadoRTC) <= 512, "La memoria RTC de usuario es de 512 bytes");
static_assert(sizeof(EstadoRTC) % 4 == 0, "La memoria RTC se escribe en bloques de 4 bytes");
static_assert(N_SENSORES <= 12, "fallos_sensor tiene 12 posiciones");

// ------------------------ Contexto del despertar actual ------------------------
struct Contexto {
  Muestra m;
  Diag diag[N_SENSORES];
  bool enFrio = false;
  bool horaValida = false;     // DS3231 con hora válida o NTP en este despertar
  bool wifi = false;
  bool fsMontado = false;
  bool redPlanificada = false;
  uint32_t millisMedicion = 0; // momento de la medición (para corregir la hora tras NTP)
  uint32_t millisRedInicio = 0;
  int32_t rssi = 0;
};

// ------------------------------ Pila de tareas ---------------------------------
enum Tarea : uint8_t {
  T_DORMIR = 0,
  T_ENCENDER, T_MEDIR_TEMP, T_MEDIR_AIRE, T_MEDIR_CALIDAD, T_MEDIR_CAMPO,
  T_APAGAR, T_MEDIR_LLUVIA, T_APILAR,
  T_VOLCAR, T_CONECTAR, T_SINCRONIZAR, T_PING, T_SUBIR, T_LOGS, T_DESCONECTAR,
};
