// =====================================================================
//  Estación de monitoreo de la microcuenca — firmware ESP8266 (NodeMCU v3)
//
//  Cada despertar ejecuta una PILA DE TAREAS (ver tareas.h):
//    encender -> medir (temp, aire, calidad, campo) -> apagar -> lluvia
//    -> apilar en memoria RTC  [prioridad: la muestra queda guardada]
//    -> (cada 2 h o antes de usar la red) volcar a flash
//    -> (cada 6 h) ping de monitoreo con el estado de cada sensor
//    -> (final del día / reintento / pedido del servidor) subir la cola
//    -> logs de errores pendientes (después de los datos)
//    -> dormir
//
//  Módulos: config.h (pines y calibración), tipos.h, registro (formato
//  binario de 32 B), sensores, almacenamiento (cola en LittleFS), red,
//  monitoreo (ping), reloj, tareas. Credenciales en secrets.h.
// =====================================================================
#include <Wire.h>
#include "config.h"
#include "tipos.h"
#include "registro.h"
#include "sensores.h"
#include "red.h"
#include "reloj.h"
#include "tareas.h"
#include "logs.h"

static const uint32_t MAGIA_ESTADO = 0x4D435533;   // "MCU3" (cambia si cambia EstadoRTC)
static EstadoRTC estado;
static Contexto ctx;

static bool leerEstado() {
  ESP.rtcUserMemoryRead(0, (uint32_t *)&estado, sizeof(estado));
  if (estado.magia == MAGIA_ESTADO &&
      estado.crc == crc32((const uint8_t *)&estado, offsetof(EstadoRTC, crc)) &&
      estado.n_pila <= PILA_RTC_MAX) {
    return true;
  }
  memset(&estado, 0, sizeof(estado));
  estado.magia = MAGIA_ESTADO;
  return false;                                     // arranque en frío
}

void setup() {
  Serial.begin(115200);
  redApagarRadio();                                 // el WiFi solo se enciende si hace falta

  ctx.enFrio = !leerEstado();
  Serial.printf("\n[inicio] estación %s fw %s, ciclo %lu, %s, pila RTC %u, reset: %s\n",
                ESTACION_ID, FW_VERSION, (unsigned long)estado.ciclo,
                ctx.enFrio ? "arranque en frío" : "despertar", estado.n_pila,
                ESP.getResetReason().c_str());

  pinMode(PIN_LED_ESTADO, OUTPUT);
  digitalWrite(PIN_LED_ESTADO, LOW); delay(30); digitalWrite(PIN_LED_ESTADO, HIGH);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  sensoresIniciar(estado.ciclo);
  ctx.horaValida = relojIniciar();

  tareasIniciar(ctx, estado);
  logRegistrarReinicio();                           // crash, watchdog o corte de energía -> log
  tareasEjecutar();                                 // termina en deep sleep / reinicio
}

void loop() {
  // No se usa: cada despertar termina en T_DORMIR.
}
