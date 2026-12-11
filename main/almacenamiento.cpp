// almacenamiento.cpp
#include "almacenamiento.h"
#include "registro.h"
#include <LittleFS.h>

static const uint32_t TAM = sizeof(Registro);

static uint32_t leerPuntero() {
  File f = LittleFS.open(ARCHIVO_PUNTERO, "r");
  uint32_t p = 0;
  if (f && f.read((uint8_t *)&p, 4) != 4) p = 0;
  if (f) f.close();
  return p - (p % TAM);
}

static void escribirPuntero(uint32_t p) {
  File f = LittleFS.open(ARCHIVO_PUNTERO, "w");
  if (!f) return;
  f.write((const uint8_t *)&p, 4);
  f.close();
}

static uint32_t tamCola() {
  File f = LittleFS.open(ARCHIVO_COLA, "r");
  if (!f) return 0;
  uint32_t n = f.size();
  f.close();
  return n - (n % TAM);   // ignora un registro incompleto por corte de energía
}

// Reescribe la cola sin la parte ya confirmada.
static void compactar(uint32_t desde) {
  File origen = LittleFS.open(ARCHIVO_COLA, "r");
  File tmp = LittleFS.open(ARCHIVO_TEMP, "w");
  if (!origen || !tmp) return;
  origen.seek(desde, SeekSet);
  uint8_t buf[256];
  while (origen.available()) {
    size_t n = origen.read(buf, sizeof(buf));
    tmp.write(buf, n);
    yield();
  }
  origen.close();
  tmp.close();
  LittleFS.remove(ARCHIVO_COLA);
  LittleFS.rename(ARCHIVO_TEMP, ARCHIVO_COLA);
  escribirPuntero(0);
}

bool colaMontar() {
  return LittleFS.begin();   // formatea si no hay sistema de archivos
}

void colaUso(uint32_t &usados, uint32_t &total) {
  FSInfo i;
  if (LittleFS.info(i)) { usados = i.usedBytes; total = i.totalBytes; }
  else { usados = total = 0; }
}

uint32_t colaPendientes() {
  uint32_t t = tamCola(), p = leerPuntero();
  return t > p ? (t - p) / TAM : 0;
}

bool colaVolcar(const Registro *regs, uint8_t n, bool &descarto) {
  descarto = false;
  if (n == 0) return true;
  uint32_t t = tamCola();
  uint32_t p = leerPuntero();
  if (t + n * TAM > MAX_BYTES_COLA) {
    // Sin espacio: se pierden los registros más antiguos, nunca los nuevos.
    uint32_t exceso = t + n * TAM - MAX_BYTES_COLA;
    exceso = (exceso + TAM - 1) / TAM * TAM;   // redondear a registros completos
    p = min(t, max(p, exceso));
    escribirPuntero(p);
    descarto = true;
  }
  if (p >= COMPACTAR_DESDE || descarto) compactar(p);

  File f = LittleFS.open(ARCHIVO_COLA, "a");
  if (!f) return false;
  size_t escrito = f.write((const uint8_t *)regs, n * TAM);
  f.close();
  return escrito == n * TAM;
}

bool colaAbrirLote(File &f, uint32_t max, uint32_t &n, uint32_t &crc, uint32_t &indice) {
  uint32_t t = tamCola(), p = leerPuntero();
  if (t <= p) return false;
  n = min(max, (t - p) / TAM);
  indice = p / TAM;
  f = LittleFS.open(ARCHIVO_COLA, "r");
  if (!f) return false;
  // CRC del lote leyendo en bloques pequeños: la RAM no depende del tamaño del lote.
  f.seek(p, SeekSet);
  uint8_t buf[128];
  uint32_t resta = n * TAM;
  crc = 0;
  while (resta) {
    size_t k = f.read(buf, min<uint32_t>(sizeof(buf), resta));
    if (k == 0) { f.close(); return false; }
    crc = crc32(buf, k, crc);
    resta -= k;
  }
  f.seek(p, SeekSet);
  return true;
}

void colaConfirmar(uint32_t n) {
  uint32_t t = tamCola();
  uint32_t p = leerPuntero() + n * TAM;
  if (p >= t) {                       // todo confirmado: vaciar la cola
    LittleFS.remove(ARCHIVO_COLA);
    LittleFS.remove(ARCHIVO_PUNTERO);
  } else {
    escribirPuntero(p);
  }
}
