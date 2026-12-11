// reloj.h — Hora UTC: DS3231 si existe; si no, estimación guardada en memoria RTC.
#pragma once
#include "tipos.h"

bool relojIniciar();                       // true si hay DS3231 con hora válida
// Devuelve la hora actual (epoch UTC). Marca ERR_HORA_APROX si es estimada.
uint32_t relojAhora(const EstadoRTC &estado, uint16_t &err);
void relojAjustar(uint32_t epoch);         // tras sincronizar por NTP
bool relojTieneDS3231();
