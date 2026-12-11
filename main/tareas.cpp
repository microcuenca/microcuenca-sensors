// tareas.cpp
#include "tareas.h"
#include "sensores.h"
#include "registro.h"
#include "almacenamiento.h"
#include "red.h"
#include "reloj.h"
#include "monitoreo.h"

static const uint8_t MAX_TAREAS = 20;
static Tarea pila[MAX_TAREAS];
static uint8_t tope = 0;
static Contexto *ctx = nullptr;
static EstadoRTC *est = nullptr;

static const char *const NOMBRES_TAREA[] = {
  "dormir", "encender", "medir_temp", "medir_aire", "medir_calidad", "medir_campo",
  "apagar", "medir_lluvia", "apilar", "volcar", "conectar", "sincronizar", "ping",
  "subir", "desconectar"};

static void empujar(Tarea t) {
  if (tope < MAX_TAREAS) pila[tope++] = t;
}

// ---------------------------- Estado RTC ------------------------------
void tareasGuardarEstado() {
  est->crc = crc32((const uint8_t *)est, offsetof(EstadoRTC, crc));
  ESP.rtcUserMemoryWrite(0, (uint32_t *)est, sizeof(EstadoRTC));
}

// --------------------------- Utilidades -------------------------------
static bool bateriaPermiteRed() {
  float v = ctx->m.bateria;
  return isnan(v) || v >= BAT_MIN_RED_V;       // sin medición: no bloquear
}

static bool presupuestoRedAgotado() {
  return ctx->wifi && millis() - ctx->millisRedInicio > PRESUPUESTO_RED_MS;
}

static uint32_t diaLocal(uint32_t ts) { return (ts + ZONA_HORARIA_H * 3600L) / 86400UL; }
static uint8_t horaLocal(uint32_t ts) { return ((ts + ZONA_HORARIA_H * 3600L) % 86400UL) / 3600UL; }

static bool tocaSubir() {
  if (est->forzar_envio) return true;
  if (est->fallos_envio > 0) return est->ciclo >= est->proximo_intento;
  if (ctx->m.ts > 0) {
    // Final del día: a partir de HORA_ENVIO_LOCAL, una vez por día (hora real o estimada).
    return horaLocal(ctx->m.ts) >= HORA_ENVIO_LOCAL && diaLocal(ctx->m.ts) != est->ultimo_dia_envio;
  }
  return est->ciclo % CICLOS_ENVIO_SIN_HORA == 0;
}

static bool tocaPing() {
  return ctx->enFrio || est->ciclo % CICLOS_POR_PING == 0;
}

static void registrarFalloEnvio() {
  est->fallos_envio++;
  uint32_t espera = REINTENTO_MIN_CICLOS << min<uint16_t>(est->fallos_envio - 1, 5);
  est->proximo_intento = est->ciclo + min<uint32_t>(espera, REINTENTO_MAX_CICLOS);
}

// ------------------------------ Tareas --------------------------------
// Después de guardar la muestra decide qué más hacer en este despertar.
static void planificarDespuesDeApilar() {
  bool subir = tocaSubir();
  bool ping = tocaPing() || subir;
  bool sinHora = ctx->m.ts == 0;
  bool red = (subir || ping || sinHora) && bateriaPermiteRed();
  bool bateriaBaja = !isnan(ctx->m.bateria) && ctx->m.bateria < BAT_VOLCAR_YA_V;
  bool volcar = est->n_pila >= PILA_VOLCAR || red || bateriaBaja || subir;

  if ((subir || ping) && !bateriaPermiteRed())
    Serial.printf("[plan] batería %.2f V: sin red, prioridad a las mediciones\n", ctx->m.bateria);

  // Pila LIFO: se empuja en orden inverso al de ejecución.
  if (red) {
    empujar(T_DESCONECTAR);
    if (subir) empujar(T_SUBIR);
    if (ping) empujar(T_PING);
  }
  if (volcar) empujar(T_VOLCAR);     // a flash antes de usar la red
  if (red) {
    empujar(T_SINCRONIZAR);
    empujar(T_CONECTAR);
  }
  ctx->redPlanificada = red;
}

static void tApilar() {
  Muestra &m = ctx->m;
  m.ts = relojAhora(*est, m.err);
  if (m.err & ERR_HORA_APROX && m.ts == 0) Serial.println("[reloj] sin hora todavía");
  if (sensorInstalado(S_RELOJ)) {
    Diag &d = ctx->diag[S_RELOJ];
    d.estado = relojTieneDS3231() ? (ctx->horaValida ? SE_OK : SE_FUERA_RANGO) : SE_SIN_RESPUESTA;
    d.valor = m.ts;
  }

  // Fallos consecutivos por sensor (auditoría)
  for (uint8_t i = 0; i < N_SENSORES; i++) {
    uint8_t s = ctx->diag[i].estado;
    if (s == SE_SIN_RESPUESTA || s == SE_FUERA_RANGO) {
      if (est->fallos_sensor[i] < 255) est->fallos_sensor[i]++;
    } else {
      est->fallos_sensor[i] = 0;
    }
  }

  if (est->n_pila >= PILA_RTC_MAX) {
    // La flash falló varias veces seguidas: se sacrifica el registro más antiguo.
    memmove(&est->pila[0], &est->pila[1], sizeof(Registro) * (PILA_RTC_MAX - 1));
    est->n_pila = PILA_RTC_MAX - 1;
    m.err |= ERR_PILA_DESBORDADA;
  }
  est->pila[est->n_pila++] = registroCodificar(m);
  est->ciclo++;
  tareasGuardarEstado();   // la muestra ya sobrevive a un reinicio antes de usar la red

  Serial.printf("[apilar] ts %lu err 0x%04x pila %u/%u\n", (unsigned long)m.ts, m.err,
                est->n_pila, PILA_RTC_MAX);
  planificarDespuesDeApilar();
}

static void tVolcar() {
  if (est->n_pila == 0) return;
  if (!ctx->fsMontado) ctx->fsMontado = colaMontar();
  if (!ctx->fsMontado) { Serial.println("[volcar] LittleFS no disponible: los datos siguen en RTC"); return; }
  bool descarto;
  if (colaVolcar(est->pila, est->n_pila, descarto)) {
    Serial.printf("[volcar] %u registros a flash%s\n", est->n_pila, descarto ? " (cola llena: se descartaron los más antiguos)" : "");
    est->n_pila = 0;
    tareasGuardarEstado();
  } else {
    Serial.println("[volcar] error de escritura: se reintenta en el próximo ciclo");
  }
}

static void tConectar() {
  ctx->millisRedInicio = millis();
  ctx->wifi = redConectar(ctx->rssi);
  if (!ctx->wifi) {
    Serial.println("[red] sin WiFi");
    if (tocaSubir()) registrarFalloEnvio();
  }
}

static void tSincronizar() {
  if (!ctx->wifi) return;
  uint32_t epoch;
  if (!redSincronizarHora(epoch)) return;
  relojAjustar(epoch);
  ctx->horaValida = true;
  // Corrige la hora de los registros sin hora de la pila (uno por ciclo hacia atrás).
  uint32_t tsActual = epoch - (millis() - ctx->millisMedicion) / 1000;
  for (int8_t i = est->n_pila - 1, k = 0; i >= 0; i--, k++) {
    Registro &r = est->pila[i];
    if (r.ts == 0) {
      r.ts = tsActual - k * INTERVALO_MUESTREO_S;
      r.err |= ERR_HORA_APROX;
      registroSellar(r);
    }
  }
  if (ctx->m.ts == 0) ctx->m.ts = tsActual;
  est->epoch_estimado = epoch;
  Serial.printf("[reloj] NTP %lu\n", (unsigned long)epoch);
}

static void tPing() {
  if (!ctx->wifi || presupuestoRedAgotado()) return;
  if (!ctx->fsMontado) ctx->fsMontado = colaMontar();
  uint32_t pend = ctx->fsMontado ? colaPendientes() : 0, usado = 0, total = 0;
  if (ctx->fsMontado) colaUso(usado, total);
  static char buf[1600];        // estático: no consume la pila de C mientras corre HTTP
  size_t n = construirPing(buf, sizeof(buf), *ctx, *est, pend + est->n_pila, usado, total);
  if (n == 0) return;
  bool forzar = false;
  if (redPing(buf, n, forzar) > 0 && forzar && !est->forzar_envio) {
    est->forzar_envio = 1;
    // Si el servidor lo pide y no estaba planificado, subir en este mismo despertar.
    bool yaPlanificado = false;
    for (uint8_t i = 0; i < tope; i++) yaPlanificado |= pila[i] == T_SUBIR;
    if (!yaPlanificado) empujar(T_SUBIR);
  }
}

static void tSubir() {
  if (!ctx->wifi) return;
  if (!ctx->fsMontado) ctx->fsMontado = colaMontar();
  if (!ctx->fsMontado) { registrarFalloEnvio(); return; }

  uint32_t total = 0;
  bool error = false;
  while (colaPendientes() > 0) {
    if (presupuestoRedAgotado()) {
      // No es un fallo: se termina en el próximo despertar sin quitar tiempo a los sensores.
      Serial.println("[subida] presupuesto de red agotado, continúa en el próximo ciclo");
      est->forzar_envio = 1;
      tareasGuardarEstado();
      return;
    }
    File f;
    uint32_t n, crc, indice;
    if (!colaAbrirLote(f, LOTE_REGISTROS, n, crc, indice)) { error = true; break; }
    bool ok = redSubirLote(f, n, crc, indice);
    f.close();
    if (!ok) { error = true; break; }
    colaConfirmar(n);                   // solo se borra lo que el servidor confirmó
    total += n;
    yield();
  }

  if (error) {
    registrarFalloEnvio();
    Serial.printf("[subida] falló; reintento en el ciclo %lu\n", (unsigned long)est->proximo_intento);
  } else {
    est->fallos_envio = 0;
    est->forzar_envio = 0;
    est->ultimo_envio_ok = ctx->m.ts;
    if (ctx->m.ts) est->ultimo_dia_envio = diaLocal(ctx->m.ts);
    Serial.printf("[subida] %lu registros confirmados, cola vacía\n", (unsigned long)total);
  }
  tareasGuardarEstado();
}

static void tDormir() {
  // Hora estimada del próximo despertar (respaldo cuando no hay DS3231)
  uint32_t activo = millis() / 1000;
  uint32_t espera = INTERVALO_MUESTREO_S > activo + 10 ? INTERVALO_MUESTREO_S - activo : 10;
  if (ctx->m.ts) est->epoch_estimado = ctx->m.ts + (millis() - ctx->millisMedicion) / 1000 + espera;
  tareasGuardarEstado();
  Serial.printf("[dormir] %lu s (activo %lu ms)\n", (unsigned long)espera, millis());
  Serial.flush();
#if USAR_DEEP_SLEEP
  ESP.deepSleep((uint64_t)espera * 1000000ULL, WAKE_RF_DISABLED);
#else
  delay(espera * 1000UL);
  ESP.restart();                       // la memoria RTC se conserva
#endif
}

// ------------------------------ Motor ---------------------------------
void tareasIniciar(Contexto &c, EstadoRTC &e) {
  ctx = &c;
  est = &e;
  tope = 0;
  // Orden de ejecución: encender, medir, apagar, apilar. (LIFO: al revés)
  empujar(T_DORMIR);
  empujar(T_APILAR);
  empujar(T_MEDIR_LLUVIA);
  empujar(T_APAGAR);
  empujar(T_MEDIR_CAMPO);
  empujar(T_MEDIR_CALIDAD);
  empujar(T_MEDIR_AIRE);
  empujar(T_MEDIR_TEMP);
  empujar(T_ENCENDER);
}

void tareasEjecutar() {
  while (tope > 0) {
    Tarea t = pila[--tope];
    uint32_t t0 = millis();
    switch (t) {
      case T_ENCENDER:      sensoresEncender(); break;
      case T_MEDIR_TEMP:    medirTempAgua(*ctx); break;
      case T_MEDIR_AIRE:    medirAire(*ctx); break;
      case T_MEDIR_CALIDAD: medirCalidad(*ctx); break;
      case T_MEDIR_CAMPO:   medirCampo(*ctx); break;
      case T_APAGAR:        sensoresApagar(); ctx->millisMedicion = millis(); break;
      case T_MEDIR_LLUVIA:  medirLluvia(*ctx, *est); break;
      case T_APILAR:        tApilar(); break;
      case T_VOLCAR:        tVolcar(); break;
      case T_CONECTAR:      tConectar(); break;
      case T_SINCRONIZAR:   tSincronizar(); break;
      case T_PING:          tPing(); break;
      case T_SUBIR:         tSubir(); break;
      case T_DESCONECTAR:   if (ctx->wifi) { redDesconectar(); ctx->wifi = false; } break;
      case T_DORMIR:        tDormir(); return;
    }
    Serial.printf("[tarea] %-14s %5lu ms, heap %u\n", NOMBRES_TAREA[t], millis() - t0, ESP.getFreeHeap());
    yield();
  }
}
