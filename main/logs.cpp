// logs.cpp
#include "logs.h"
#include "sensores.h"
#include "reloj.h"
#include "red.h"
#include <LittleFS.h>
#include <user_interface.h>

static Contexto *ctx = nullptr;
static EstadoRTC *est = nullptr;

static const char *const NOMBRES[] = {
  "?", "reinicio", "sensor_falla", "sensor_recuperado", "wifi_fallo", "ntp_fallo",
  "subida_fallo", "ping_fallo", "fs_fallo", "pila_desbordada", "memoria_llena",
  "bateria_baja", "logs_perdidos"};

const char *nombreLog(uint8_t c) {
  return c < sizeof(NOMBRES) / sizeof(NOMBRES[0]) ? NOMBRES[c] : "?";
}

void logIniciar(Contexto &c, EstadoRTC &e) {
  ctx = &c;
  est = &e;
}

void logEvento(uint8_t codigo, uint8_t dato, uint16_t aux, uint32_t extra) {
  if (!est) return;
  uint16_t ignorado = 0;
  EventoLog ev{relojAhora(*est, ignorado), codigo, dato, aux, extra};
  if (est->n_logs >= LOGS_RTC_MAX) {          // pila llena: se pierde el más antiguo
    memmove(&est->logs[0], &est->logs[1], sizeof(EventoLog) * (LOGS_RTC_MAX - 1));
    est->n_logs = LOGS_RTC_MAX - 1;
    est->logs_perdidos++;
  }
  est->logs[est->n_logs++] = ev;
  Serial.printf("[log] %s dato=%u aux=%d extra=%lu\n", nombreLog(codigo), dato, (int16_t)aux,
                (unsigned long)extra);
}

void logEventoValor(uint8_t codigo, uint8_t dato, uint16_t aux, float valor) {
  uint32_t bits;
  memcpy(&bits, &valor, 4);
  logEvento(codigo, dato, aux, bits);
}

void logRegistrarReinicio() {
  const rst_info *ri = ESP.getResetInfoPtr();
  // Normales: despertar de deep sleep y reinicio por software (modo de banco).
  if (ri->reason == REASON_DEEP_SLEEP_AWAKE || ri->reason == REASON_SOFT_RESTART) return;
  logEvento(LOG_REINICIO, ri->reason, ri->exccause, ri->epc1);
  if (ri->reason == REASON_WDT_RST || ri->reason == REASON_EXCEPTION_RST || ri->reason == REASON_SOFT_WDT_RST)
    est->banderas |= BANDERA_LOG_CRITICO;      // avisar al servidor en este mismo despertar
}

void logsCorregirHora(uint32_t epoch) {
  for (uint8_t i = 0; i < est->n_logs; i++)
    if (est->logs[i].ts == 0) est->logs[i].ts = epoch;
}

bool logsHayPendientes() {
  return est->n_logs > 0 || est->logs_perdidos > 0 || LittleFS.exists(ARCHIVO_LOGS);
}

bool logsVolcar() {
  if (est->n_logs == 0) return true;
  File f = LittleFS.open(ARCHIVO_LOGS, "r");
  uint32_t tam = f ? f.size() : 0;
  if (f) f.close();
  if (tam + est->n_logs * sizeof(EventoLog) > MAX_BYTES_LOGS) {
    // Los logs son menos importantes que las mediciones: se descartan los guardados.
    est->logs_perdidos += tam / sizeof(EventoLog);
    LittleFS.remove(ARCHIVO_LOGS);
  }
  f = LittleFS.open(ARCHIVO_LOGS, "a");
  if (!f) return false;
  size_t n = est->n_logs * sizeof(EventoLog);
  bool ok = f.write((const uint8_t *)est->logs, n) == n;
  f.close();
  if (ok) est->n_logs = 0;
  return ok;
}

// ------------------------------ JSON ----------------------------------
static size_t agregarEvento(char *buf, size_t cap, size_t n, const EventoLog &e, bool primero) {
  int k = snprintf(buf + n, cap - n, "%s{\"ts\":%lu,\"codigo\":\"%s\",\"dato\":%u,\"aux\":%d",
                   primero ? "" : ",", (unsigned long)e.ts, nombreLog(e.codigo), e.dato, (int16_t)e.aux);
  if (k < 0 || (size_t)k >= cap - n) return 0;
  n += k;
  if (e.codigo == LOG_SENSOR_FALLA || e.codigo == LOG_SENSOR_RECUPERADO)
    k = snprintf(buf + n, cap - n, ",\"sensor\":\"%s\"", nombreSensor(e.dato));
  else
    k = 0;
  if (k < 0 || (size_t)k >= cap - n) return 0;
  n += k;
  if (e.codigo == LOG_SENSOR_FALLA || e.codigo == LOG_BATERIA_BAJA) {
    float v;
    memcpy(&v, &e.extra, 4);
    k = isnan(v) ? snprintf(buf + n, cap - n, "}") : snprintf(buf + n, cap - n, ",\"valor\":%.4f}", v);
  } else if (e.codigo == LOG_REINICIO) {
    k = snprintf(buf + n, cap - n, ",\"epc\":\"0x%08lx\"}", (unsigned long)e.extra);
  } else {
    k = snprintf(buf + n, cap - n, ",\"extra\":%lu}", (unsigned long)e.extra);
  }
  if (k < 0 || (size_t)k >= cap - n) return 0;
  return n + k;
}

bool logsEnviar() {
  if (!logsVolcar()) return false;              // todo pasa por el archivo
  if (!LittleFS.exists(ARCHIVO_LOGS) && est->logs_perdidos == 0) return true;

  static char buf[2048];                          // estático: no usa la pila de C
  File f = LittleFS.open(ARCHIVO_LOGS, "r");
  bool primeraVez = true, ok = true;
  while (ok) {
    size_t n = snprintf(buf, sizeof(buf), "{\"estacion\":\"%s\",\"eventos\":[", ESTACION_ID);
    uint16_t cuenta = 0;
    if (primeraVez && est->logs_perdidos > 0) {   // informar cuántos se perdieron
      uint16_t ignorado = 0;
      EventoLog p{relojAhora(*est, ignorado), LOG_LOGS_PERDIDOS, 0, est->logs_perdidos, 0};
      n = agregarEvento(buf, sizeof(buf), n, p, true);
      cuenta = 1;
    }
    primeraVez = false;
    EventoLog e;
    while (n && cuenta < LOGS_POR_POST && f && f.read((uint8_t *)&e, sizeof(e)) == sizeof(e)) {
      n = agregarEvento(buf, sizeof(buf), n, e, cuenta == 0);
      cuenta++;
    }
    if (n == 0) { ok = false; break; }            // no cupo (no debería pasar)
    if (cuenta == 0) break;                       // no queda nada
    int k = snprintf(buf + n, sizeof(buf) - n, "]}");
    if (k < 0 || (size_t)k >= sizeof(buf) - n) { ok = false; break; }
    n += k;
    String resp;
    int codigo = redPostJson(RUTA_LOGS, buf, n, &resp);
    char esperado[24];
    snprintf(esperado, sizeof(esperado), "\"procesados\":%u", cuenta);
    ok = codigo >= 200 && codigo < 300 && resp.indexOf(esperado) >= 0;
    Serial.printf("[logs] %u eventos -> HTTP %d %s\n", cuenta, codigo, ok ? "OK" : "RECHAZADO");
  }
  if (f) f.close();
  if (ok) {                                       // el servidor deduplica si se reenvían
    LittleFS.remove(ARCHIVO_LOGS);
    est->logs_perdidos = 0;
    est->banderas &= ~BANDERA_LOG_CRITICO;
  }
  return ok;
}
