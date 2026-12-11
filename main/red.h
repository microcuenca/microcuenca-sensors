// red.h — WiFi, hora por NTP, ping de monitoreo y subida de registros
#pragma once
#include "tipos.h"
#include <FS.h>

void redApagarRadio();
bool redConectar(int32_t &rssi);
int redEstadoWifi();                     // WiFi.status() del último intento (para logs)
// POST JSON genérico; devuelve el código HTTP y, si se pide, el cuerpo de la respuesta.
int redPostJson(const char *ruta, const char *json, size_t largo, String *respuesta);
void redDesconectar();
bool redSincronizarHora(uint32_t &epoch);

// POST del ping (JSON). Devuelve el código HTTP; forzarEnvio = el servidor
// pide subir los datos pendientes ahora.
int redPing(const char *json, size_t largo, bool &forzarEnvio);

// POST binario de n registros leídos directamente del archivo (streaming).
// Devuelve true solo si el servidor respondió 2xx, verificó el CRC-32 y
// procesó exactamente n registros.
bool redSubirLote(File &datos, uint32_t n, uint32_t crc, uint32_t indice, int &codigo);
