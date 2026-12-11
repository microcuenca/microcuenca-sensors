// sensores.cpp — Lectura y conversión de sensores
#include "sensores.h"
#include <Wire.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Adafruit_ADS1X15.h>

static Adafruit_ADS1115 adsCalidad;
static Adafruit_ADS1115 adsCampo;
static OneWire oneWire(PIN_ONEWIRE);
static DallasTemperature ds18b20(&oneWire);
[[maybe_unused]] static bool hayAdsCalidad = false;
[[maybe_unused]] static bool hayAdsCampo = false;
[[maybe_unused]] static bool haySht31 = false;
static uint32_t cicloActual = 0;   // solo para la simulación

static const char *const NOMBRES[N_SENSORES] = {
  "t_agua", "ph", "ec", "turb", "od", "irr", "nivel", "lluvia", "bat", "aire", "reloj"};
static const char *const ESTADOS[] = {"ok", "sin_respuesta", "fuera_de_rango", "no_instalado", "simulado"};

// OD de saturación (µg/L) de 0 a 40 °C, agua dulce a nivel del mar.
static const uint16_t OD_SATURACION[41] PROGMEM = {
  14460, 14220, 13820, 13440, 13090, 12740, 12420, 12110, 11810, 11530,
  11260, 11010, 10770, 10530, 10300, 10080,  9860,  9660,  9460,  9270,
   9080,  8900,  8730,  8570,  8410,  8250,  8110,  7960,  7820,  7690,
   7560,  7430,  7300,  7180,  7070,  6950,  6840,  6730,  6630,  6530, 6410};

const char *nombreSensor(uint8_t id) { return id < N_SENSORES ? NOMBRES[id] : "?"; }
const char *nombreEstado(uint8_t e) { return e <= SE_SIMULADO ? ESTADOS[e] : "?"; }
bool sensorInstalado(uint8_t id) { return (SENSORES_INSTALADOS >> id) & 1; }

// ---------------------------------------------------------------------
[[maybe_unused]] static bool i2cPresente(uint8_t dir) {
  Wire.beginTransmission(dir);
  return Wire.endTransmission() == 0;
}

static void ordenar(float *v, int n) {
  for (int i = 1; i < n; i++) {
    float x = v[i]; int j = i - 1;
    while (j >= 0 && v[j] > x) { v[j + 1] = v[j]; j--; }
    v[j + 1] = x;
  }
}

// Mediana de N lecturas; canal 0..3 = simple, 255 = diferencial A0-A1.
[[maybe_unused]] static float mediana(Adafruit_ADS1115 &ads, uint8_t canal) {
  float v[LECTURAS_POR_CANAL];
  for (int i = 0; i < LECTURAS_POR_CANAL; i++) {
    int16_t c = canal == 255 ? ads.readADC_Differential_0_1() : ads.readADC_SingleEnded(canal);
    v[i] = ads.computeVolts(c);
    delay(10);
  }
  ordenar(v, LECTURAS_POR_CANAL);
  return v[LECTURAS_POR_CANAL / 2];
}

// Registra el resultado de un sensor: valor válido, fuera de rango o sin respuesta.
static void anotar(Contexto &ctx, uint8_t id, uint8_t estado, float crudo, float valor,
                   float *destino, uint16_t bitError) {
  Diag &d = ctx.diag[id];
  d.crudo = crudo;
  d.valor = valor;
  d.estado = estado;
  if (estado == SE_OK || estado == SE_SIMULADO) {
    if (destino) *destino = valor;
  } else if (estado != SE_NO_INSTALADO) {
    ctx.m.err |= bitError;
  }
}

// ------------------------- Conversiones ------------------------------
float convertirPH(float v, float tempC) {
  float pendiente25 = (PH_V_4 - PH_V_7) / 3.0f;                  // V por unidad de pH
  float pendiente = pendiente25 * (tempC + 273.15f) / 298.15f;   // Nernst
  return 7.0f + (PH_V_7 - v) / pendiente;
}

float convertirTDS(float v, float tempC) {
  float vc = v / (1.0f + 0.02f * (tempC - 25.0f));
  float tds = (133.42f * vc * vc * vc - 255.86f * vc * vc + 857.39f * vc) * 0.5f;
  return tds * TDS_K_CAL;
}

float convertirTurbidez(float v) {
  if (v >= 4.2f) return 0.0f;
  if (v < 2.5f) return RANGO_TURB_MAX;
  float ntu = -1120.4f * v * v + 5742.3f * v - 4352.9f;
  return ntu < 0 ? 0 : ntu;
}

float convertirOD(float v, float tempC) {
  int t = constrain((int)lroundf(tempC), 0, 40);
  float vSatMv = OD_V_CAL_MV + 35.0f * (tempC - OD_T_CAL_C);
  if (vSatMv <= 0) return NAN;
  return (v * 1000.0f) * pgm_read_word(&OD_SATURACION[t]) / vSatMv / 1000.0f;
}

float convertirNivel(float vShunt, bool &lazoAbierto) {
  float mA = vShunt / SHUNT_NIVEL_OHM * 1000.0f;
  lazoAbierto = mA < 3.5f;
  if (lazoAbierto) return NAN;
  return (mA - 4.0f) / 16.0f * NIVEL_RANGO_M + NIVEL_OFFSET_M;
}

// ---------------------------- Simulación -----------------------------
#if SIMULAR_SENSORES
static float solSimulado() {
  float h = fmodf(cicloActual * (INTERVALO_MUESTREO_S / 3600.0f), 24.0f);
  return max(0.0f, sinf((h - 6.0f) / 12.0f * PI));
}
static float ruido(int a) { return random(-a, a + 1) / 100.0f; }
#define SIM(id, crudo, valor, destino) anotar(ctx, id, SE_SIMULADO, crudo, valor, destino, 0)
#endif

// ---------------------------------------------------------------------
void sensoresIniciar(uint32_t ciclo) {
  cicloActual = ciclo;
  pinMode(PIN_PWR_SENSORES, OUTPUT);
  pinMode(PIN_PWR_12V, OUTPUT);
  digitalWrite(PIN_PWR_SENSORES, LOW);
  digitalWrite(PIN_PWR_12V, LOW);
#if !SIMULAR_SENSORES
  hayAdsCalidad = i2cPresente(I2C_ADS_CALIDAD) && adsCalidad.begin(I2C_ADS_CALIDAD);
  hayAdsCampo = i2cPresente(I2C_ADS_CAMPO) && adsCampo.begin(I2C_ADS_CAMPO);
  haySht31 = i2cPresente(I2C_SHT31);
  if (hayAdsCalidad) adsCalidad.setGain(GAIN_ONE);   // ±4.096 V
  ds18b20.begin();
#endif
}

void sensoresEncender() {
#if !SIMULAR_SENSORES
  digitalWrite(PIN_PWR_SENSORES, HIGH);
  digitalWrite(PIN_PWR_12V, HIGH);
  delay(ESTABILIZACION_MS);
#endif
}

void sensoresApagar() {
  digitalWrite(PIN_PWR_SENSORES, LOW);
  digitalWrite(PIN_PWR_12V, LOW);
}

void medirTempAgua(Contexto &ctx) {
  if (!sensorInstalado(S_TEMP_AGUA)) return;
#if SIMULAR_SENSORES
  float t = 17.0f + 3.0f * solSimulado() + ruido(20);
  SIM(S_TEMP_AGUA, NAN, t, &ctx.m.temp_agua);
#else
  ds18b20.requestTemperatures();
  float t = ds18b20.getTempCByIndex(0);
  if (t == DEVICE_DISCONNECTED_C) anotar(ctx, S_TEMP_AGUA, SE_SIN_RESPUESTA, NAN, NAN, nullptr, ERR_TEMP);
  else if (t == 85.0f || t < RANGO_TEMP_MIN || t > RANGO_TEMP_MAX)
    anotar(ctx, S_TEMP_AGUA, SE_FUERA_RANGO, t, t, nullptr, ERR_TEMP);
  else anotar(ctx, S_TEMP_AGUA, SE_OK, t, t, &ctx.m.temp_agua, ERR_TEMP);
#endif
}

#if !SIMULAR_SENSORES
static uint8_t crc8Sht(const uint8_t *d, int n) {
  uint8_t crc = 0xFF;
  for (int i = 0; i < n; i++) {
    crc ^= d[i];
    for (int b = 0; b < 8; b++) crc = (crc & 0x80) ? (crc << 1) ^ 0x31 : crc << 1;
  }
  return crc;
}
#endif

// SHT31: medición única, alta repetibilidad, sin clock stretching (0x2400).
void medirAire(Contexto &ctx) {
  if (!sensorInstalado(S_AIRE)) return;
#if SIMULAR_SENSORES
  float sol = solSimulado();
  SIM(S_AIRE, 80.0f - 25.0f * sol, 16.0f + 9.0f * sol + ruido(30), &ctx.m.temp_aire);
  ctx.m.humedad = ctx.diag[S_AIRE].crudo;
#else
  uint8_t b[6];
  bool ok = haySht31;
  if (ok) {
    Wire.beginTransmission(I2C_SHT31);
    Wire.write(0x24); Wire.write(0x00);
    ok = Wire.endTransmission() == 0;
    delay(20);
    ok = ok && Wire.requestFrom((uint8_t)I2C_SHT31, (uint8_t)6) == 6;
    for (int i = 0; ok && i < 6; i++) b[i] = Wire.read();
    ok = ok && crc8Sht(b, 2) == b[2] && crc8Sht(b + 3, 2) == b[5];
  }
  if (!ok) { anotar(ctx, S_AIRE, SE_SIN_RESPUESTA, NAN, NAN, nullptr, ERR_AIRE); return; }
  float t = -45.0f + 175.0f * ((b[0] << 8) | b[1]) / 65535.0f;
  float hr = 100.0f * ((b[3] << 8) | b[4]) / 65535.0f;
  anotar(ctx, S_AIRE, SE_OK, hr, t, &ctx.m.temp_aire, ERR_AIRE);
  ctx.m.humedad = hr;
#endif
}

void medirCalidad(Contexto &ctx) {
#if SIMULAR_SENSORES
  float sol = solSimulado();
  if (sensorInstalado(S_PH)) SIM(S_PH, 2.48f, 7.2f + ruido(15), &ctx.m.ph);
  if (sensorInstalado(S_EC)) {
    SIM(S_EC, 0.45f, 320.0f + random(-30, 31), &ctx.m.ec);
    ctx.m.tds = ctx.m.ec * TDS_FACTOR_EC;
  }
  if (sensorInstalado(S_TURBIDEZ)) SIM(S_TURBIDEZ, 4.1f, 12.0f + random(0, 80) / 10.0f, &ctx.m.turbidez);
  if (sensorInstalado(S_OD)) SIM(S_OD, 1.2f, 8.4f - 0.8f * sol + ruido(10), &ctx.m.od);
#else
  float tComp = isnan(ctx.m.temp_agua) ? TEMP_RESPALDO_C : ctx.m.temp_agua;
  if (!hayAdsCalidad) {
    for (uint8_t id : {S_PH, S_EC, S_TURBIDEZ, S_OD})
      if (sensorInstalado(id)) anotar(ctx, id, SE_SIN_RESPUESTA, NAN, NAN, nullptr, ERR_ADS_CALIDAD);
    return;
  }
  if (sensorInstalado(S_PH)) {
    float v = mediana(adsCalidad, CH_PH) * DIV_PH;
    float ph = convertirPH(v, tComp);
    anotar(ctx, S_PH, (ph < 0 || ph > 14) ? SE_FUERA_RANGO : SE_OK, v, ph, &ctx.m.ph, ERR_PH);
  }
  if (sensorInstalado(S_EC)) {
    float v = mediana(adsCalidad, CH_EC) * DIV_EC;
    float tds = convertirTDS(v, tComp);
    float ec = tds / TDS_FACTOR_EC;
    anotar(ctx, S_EC, (tds < 0 || ec > RANGO_EC_MAX) ? SE_FUERA_RANGO : SE_OK, v, ec, &ctx.m.ec, ERR_EC);
    if (ctx.diag[S_EC].estado == SE_OK) ctx.m.tds = tds;
  }
  if (sensorInstalado(S_TURBIDEZ)) {
    float v = mediana(adsCalidad, CH_TURBIDEZ) * DIV_TURBIDEZ;
    float ntu = convertirTurbidez(v);
    anotar(ctx, S_TURBIDEZ, ntu >= RANGO_TURB_MAX ? SE_FUERA_RANGO : SE_OK, v, ntu, &ctx.m.turbidez, ERR_TURBIDEZ);
  }
  if (sensorInstalado(S_OD)) {
    float v = mediana(adsCalidad, CH_OD) * DIV_OD;
    float od = convertirOD(v, tComp);
    bool malo = isnan(od) || od < 0 || od > RANGO_OD_MAX;
    anotar(ctx, S_OD, malo ? SE_FUERA_RANGO : SE_OK, v, od, &ctx.m.od, ERR_OD);
  }
#endif
}

void medirCampo(Contexto &ctx) {
#if SIMULAR_SENSORES
  float sol = solSimulado();
  if (sensorInstalado(S_IRRADIANCIA)) {
    float irr = 950.0f * sol * (random(60, 101) / 100.0f);
    SIM(S_IRRADIANCIA, irr / IRR_W_M2_POR_MV, irr, &ctx.m.irradiancia);
  }
  if (sensorInstalado(S_NIVEL)) SIM(S_NIVEL, 8.6f, 0.45f + ruido(5), &ctx.m.nivel);
  if (sensorInstalado(S_BATERIA)) {
    float v = 12.6f + 0.4f * sol;
    SIM(S_BATERIA, v / DIV_BATERIA, v, &ctx.m.bateria);
  }
#else
  if (!hayAdsCampo) {
    for (uint8_t id : {S_IRRADIANCIA, S_NIVEL, S_BATERIA})
      if (sensorInstalado(id)) anotar(ctx, id, SE_SIN_RESPUESTA, NAN, NAN, nullptr, ERR_ADS_CAMPO);
    return;
  }
  if (sensorInstalado(S_IRRADIANCIA)) {
    adsCampo.setGain(GAIN_EIGHT);                     // ±0.512 V para el piranómetro
    float mv = mediana(adsCampo, 255) * 1000.0f;
    // Un piranómetro no da más de ~1800 W/m²; mucho negativo = polaridad invertida.
    float irr = max(0.0f, mv * IRR_W_M2_POR_MV);
    bool malo = mv < -5.0f || irr > 1800.0f;
    anotar(ctx, S_IRRADIANCIA, malo ? SE_FUERA_RANGO : SE_OK, mv, irr, &ctx.m.irradiancia, 0);
  }
  adsCampo.setGain(GAIN_ONE);
  if (sensorInstalado(S_NIVEL)) {
    float v = mediana(adsCampo, CH_NIVEL);
    bool abierto;
    float h = convertirNivel(v, abierto);
    float mA = v / SHUNT_NIVEL_OHM * 1000.0f;
    anotar(ctx, S_NIVEL, abierto ? SE_SIN_RESPUESTA : SE_OK, mA, h, &ctx.m.nivel, ERR_NIVEL);
  }
  if (sensorInstalado(S_BATERIA)) {
    float v = mediana(adsCampo, CH_BATERIA);
    float bat = v * DIV_BATERIA;
    bool malo = bat < RANGO_BAT_MIN || bat > RANGO_BAT_MAX;
    anotar(ctx, S_BATERIA, malo ? SE_FUERA_RANGO : SE_OK, v, bat, &ctx.m.bateria, 0);
  }
#endif
}

// ------------------------- PCF8583 (lluvia) --------------------------
#if !SIMULAR_SENSORES
static uint8_t bcd2dec(uint8_t b) { return (b >> 4) * 10 + (b & 0x0F); }

static bool leerContadorLluvia(uint32_t &conteo) {
  Wire.beginTransmission(I2C_PCF8583);
  Wire.write(0x00);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom((uint8_t)I2C_PCF8583, (uint8_t)4) < 4) return false;
  uint8_t control = Wire.read();
  uint8_t b0 = Wire.read(), b1 = Wire.read(), b2 = Wire.read();
  if ((control & 0x30) != 0x20) {          // no está en modo contador: configurar
    Wire.beginTransmission(I2C_PCF8583);
    Wire.write(0x00); Wire.write(0x20); Wire.write(0); Wire.write(0); Wire.write(0);
    Wire.endTransmission();
    conteo = 0;
    return true;
  }
  conteo = bcd2dec(b0) + bcd2dec(b1) * 100UL + bcd2dec(b2) * 10000UL;
  return true;
}
#endif

void medirLluvia(Contexto &ctx, EstadoRTC &e) {
  if (!sensorInstalado(S_LLUVIA)) return;
#if SIMULAR_SENSORES
  (void)e;
  float mm = random(0, 10) < 1 ? random(1, 15) * LLUVIA_MM_POR_PULSO : 0.0f;
  SIM(S_LLUVIA, mm / LLUVIA_MM_POR_PULSO, mm, &ctx.m.lluvia);
#else
  uint32_t conteo;
  if (!leerContadorLluvia(conteo)) {
    anotar(ctx, S_LLUVIA, SE_SIN_RESPUESTA, NAN, NAN, nullptr, ERR_LLUVIA);
    return;
  }
  float mm = NAN;
  if (!ctx.enFrio) {
    uint32_t delta = conteo >= e.conteo_lluvia ? conteo - e.conteo_lluvia
                                               : conteo + 1000000UL - e.conteo_lluvia;  // desborde
    mm = delta * LLUVIA_MM_POR_PULSO;
  }
  e.conteo_lluvia = conteo;
  anotar(ctx, S_LLUVIA, SE_OK, conteo, mm, &ctx.m.lluvia, ERR_LLUVIA);
#endif
}
