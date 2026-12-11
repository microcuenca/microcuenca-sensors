// logs.h — Registro de errores de la estación y envío al servidor
//
// Los eventos (12 B) se apilan en la memoria RTC, se vuelcan a /logs.bin junto
// con las mediciones y se envían en JSON a /api/v1/logs en la siguiente sesión
// de red, DESPUÉS de los datos de los sensores (que tienen prioridad).
#pragma once
#include "tipos.h"

void logIniciar(Contexto &ctx, EstadoRTC &e);
void logEvento(uint8_t codigo, uint8_t dato = 0, uint16_t aux = 0, uint32_t extra = 0);
void logEventoValor(uint8_t codigo, uint8_t dato, uint16_t aux, float valor);
void logRegistrarReinicio();                 // registra reinicios anormales (crash, corte)
const char *nombreLog(uint8_t codigo);

bool logsVolcar();                           // RTC -> /logs.bin (requiere LittleFS montado)
bool logsHayPendientes();
void logsCorregirHora(uint32_t epoch);       // asigna hora a eventos registrados sin hora
// Envía todos los logs pendientes. Devuelve true si el servidor los confirmó.
bool logsEnviar();
