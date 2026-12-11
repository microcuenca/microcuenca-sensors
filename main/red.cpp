// red.cpp
#include "red.h"
#include "secrets.h"
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecureBearSSL.h>
#include <time.h>

// Un solo cliente por sesión: la conexión TCP/TLS se reutiliza entre peticiones.
static WiFiClient *cliente = nullptr;
static HTTPClient http;

void redApagarRadio() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_OFF);
  WiFi.forceSleepBegin();
  delay(1);
}

static int estadoWifi = WL_IDLE_STATUS;
int redEstadoWifi() { return estadoWifi; }

bool redConectar(int32_t &rssi) {
  WiFi.forceSleepWake();
  delay(1);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  uint32_t t0 = millis();
  while ((estadoWifi = WiFi.status()) != WL_CONNECTED) {
    if (millis() - t0 > WIFI_TIMEOUT_MS) return false;
    delay(100);
  }
  rssi = WiFi.RSSI();
  if (strncmp(SERVIDOR_BASE, "https", 5) == 0) {
    auto *seguro = new BearSSL::WiFiClientSecure();
    seguro->setInsecure();   // TODO producción: setTrustAnchors() con el certificado del servidor
    cliente = seguro;
  } else {
    cliente = new WiFiClient();
  }
  http.setReuse(true);
  http.setTimeout(HTTP_TIMEOUT_MS);
  Serial.printf("[red] WiFi OK, IP %s, RSSI %d dBm\n", WiFi.localIP().toString().c_str(), rssi);
  return true;
}

void redDesconectar() {
  http.end();
  delete cliente;
  cliente = nullptr;
  WiFi.disconnect(true);
  redApagarRadio();
}

bool redSincronizarHora(uint32_t &epoch) {
  configTime(0, 0, "pool.ntp.org", "time.google.com");    // UTC
  uint32_t t0 = millis();
  time_t ahora;
  while ((ahora = time(nullptr)) < 1700000000) {
    if (millis() - t0 > NTP_TIMEOUT_MS) return false;
    delay(100);
  }
  epoch = (uint32_t)ahora;
  return true;
}

static bool iniciar(const char *ruta) {
  if (!cliente) return false;
  char url[160];
  snprintf(url, sizeof(url), "%s%s", SERVIDOR_BASE, ruta);
  if (!http.begin(*cliente, url)) return false;
  http.addHeader(F("Authorization"), F("Bearer " SERVIDOR_TOKEN));
  http.addHeader(F("X-Estacion"), F(ESTACION_ID));
  return true;
}

int redPostJson(const char *ruta, const char *json, size_t largo, String *respuesta) {
  if (!iniciar(ruta)) return -1;
  http.addHeader(F("Content-Type"), F("application/json"));
  int codigo = http.POST((uint8_t *)json, largo);
  if (respuesta && codigo >= 200 && codigo < 300) *respuesta = http.getString();  // respuestas cortas
  http.end();
  return codigo;
}

int redPing(const char *json, size_t largo, bool &forzarEnvio) {
  String r;
  int codigo = redPostJson(RUTA_PING, json, largo, &r);   // respuesta: {"forzar_envio":true|false}
  forzarEnvio = codigo >= 200 && codigo < 300 && r.indexOf(F("\"forzar_envio\":true")) >= 0;
  Serial.printf("[ping] %u bytes -> HTTP %d%s\n", (unsigned)largo, codigo, forzarEnvio ? " (forzar envío)" : "");
  return codigo;
}

bool redSubirLote(File &datos, uint32_t n, uint32_t crc, uint32_t indice, int &codigo) {
  if (!iniciar(RUTA_LECTURAS)) return false;
  char crcHex[9];
  snprintf(crcHex, sizeof(crcHex), "%08x", crc);
  http.addHeader(F("Content-Type"), F("application/octet-stream"));
  http.addHeader(F("X-Fw"), F(FW_VERSION));
  http.addHeader(F("X-Registros"), String(n));
  http.addHeader(F("X-Indice"), String(indice));
  http.addHeader(F("X-CRC32"), crcHex);

  codigo = http.sendRequest("POST", &datos, n * sizeof(Registro));
  uint32_t procesados = 0;
  if (codigo >= 200 && codigo < 300) {
    // Respuesta: {"procesados":N,"nuevos":..,"duplicados":..,"rechazados":..}
    String r = http.getString();
    int i = r.indexOf(F("\"procesados\":"));
    if (i >= 0) procesados = r.substring(i + 13).toInt();
  }
  http.end();
  bool ok = codigo >= 200 && codigo < 300 && procesados == n;
  Serial.printf("[subida] registros %lu..%lu -> HTTP %d, procesados %lu %s\n",
                (unsigned long)indice, (unsigned long)(indice + n - 1), codigo,
                (unsigned long)procesados, ok ? "OK" : "RECHAZADO");
  return ok;
}
