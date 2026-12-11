// monitoreo.h — JSON del ping de monitoreo (auditoría remota por sensor)
#pragma once
#include "tipos.h"

// Escribe el JSON en buf (sin memoria dinámica). Devuelve el largo o 0 si no cupo.
size_t construirPing(char *buf, size_t cap, const Contexto &ctx, const EstadoRTC &e,
                     uint32_t pendientes, uint32_t fsUsado, uint32_t fsTotal);
