// registro.cpp
#include "registro.h"

uint16_t crc16(const uint8_t *d, size_t n) {
  uint16_t crc = 0xFFFF;
  while (n--) {
    crc ^= (uint16_t)(*d++) << 8;
    for (int i = 0; i < 8; i++) crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1;
  }
  return crc;
}

// Incremental: crc32(b, n2, crc32(a, n1)) == crc32(a+b)
uint32_t crc32(const uint8_t *d, size_t n, uint32_t crc) {
  crc = ~crc;
  while (n--) {
    crc ^= *d++;
    for (int i = 0; i < 8; i++) crc = (crc >> 1) ^ (0xEDB88320 & (0 - (crc & 1)));
  }
  return ~crc;
}

static uint16_t aU16(float v, float escala) {
  if (isnan(v)) return SIN_DATO_U16;
  float x = roundf(v * escala);
  if (x < 0) x = 0;
  if (x > 65534) x = 65534;
  return (uint16_t)x;
}

static int16_t aI16(float v, float escala) {
  if (isnan(v)) return SIN_DATO_I16;
  float x = roundf(v * escala);
  if (x < -32767) x = -32767;
  if (x > 32767) x = 32767;
  return (int16_t)x;
}

void registroSellar(Registro &r) {
  r.crc = crc16((const uint8_t *)&r, offsetof(Registro, crc));
}

bool registroValido(const Registro &r) {
  return r.crc == crc16((const uint8_t *)&r, offsetof(Registro, crc));
}

Registro registroCodificar(const Muestra &m) {
  Registro r;
  r.ts = m.ts;
  r.t_agua = aI16(m.temp_agua, 100);
  r.ph = aU16(m.ph, 100);
  r.ec = aU16(m.ec, 1);
  r.tds = aU16(m.tds, 1);
  r.turb = aU16(m.turbidez, 10);
  r.od = aU16(m.od, 100);
  r.irr = aU16(m.irradiancia, 10);
  r.nivel = aI16(m.nivel, 1000);
  r.lluvia = aU16(m.lluvia, 10);
  r.bat = aU16(m.bateria, 1000);
  r.t_aire = aI16(m.temp_aire, 100);
  r.hr = aU16(m.humedad, 10);
  r.err = m.err;
  registroSellar(r);
  return r;
}
