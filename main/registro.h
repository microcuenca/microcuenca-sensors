// registro.h — Codificación binaria de muestras y CRC
#pragma once
#include "tipos.h"

Registro registroCodificar(const Muestra &m);
void registroSellar(Registro &r);                 // recalcula el CRC-16
bool registroValido(const Registro &r);
uint16_t crc16(const uint8_t *datos, size_t n);   // CRC-16/CCITT-FALSE
uint32_t crc32(const uint8_t *datos, size_t n, uint32_t crc = 0); // CRC-32 (IEEE), incremental
