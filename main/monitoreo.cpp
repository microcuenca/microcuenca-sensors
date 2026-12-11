// monitoreo.cpp
#include "monitoreo.h"
#include "sensores.h"

// Escritor acotado sobre un búfer fijo.
struct Escritor {
  char *buf; size_t cap; size_t n = 0; bool ok = true;
  void f(const char *fmt, ...) {
    if (!ok) return;
    va_list ap; va_start(ap, fmt);
    int k = vsnprintf(buf + n, cap - n, fmt, ap);
    va_end(ap);
    if (k < 0 || (size_t)k >= cap - n) { ok = false; return; }
    n += k;
  }
  void num(float v, int dec) {      // NaN -> null (JSON válido)
    if (isnan(v) || isinf(v)) f("null"); else f("%.*f", dec, v);
  }
};

size_t construirPing(char *buf, size_t cap, const Contexto &ctx, const EstadoRTC &e,
                     uint32_t pendientes, uint32_t fsUsado, uint32_t fsTotal) {
  Escritor w{buf, cap};
  w.f("{\"estacion\":\"%s\",\"fw\":\"%s\",\"chip\":\"%06x\",\"ciclo\":%lu,\"ts\":%lu,",
      ESTACION_ID, FW_VERSION, ESP.getChipId(), (unsigned long)e.ciclo, (unsigned long)ctx.m.ts);
  w.f("\"hora_valida\":%s,\"rssi\":%ld,\"heap\":%u,\"fs_usado\":%lu,\"fs_total\":%lu,",
      ctx.horaValida ? "true" : "false", (long)ctx.rssi, ESP.getFreeHeap(),
      (unsigned long)fsUsado, (unsigned long)fsTotal);
  w.f("\"pendientes\":%lu,\"pila_rtc\":%u,\"fallos_envio\":%u,\"ultimo_envio_ok\":%lu,",
      (unsigned long)pendientes, e.n_pila, e.fallos_envio, (unsigned long)e.ultimo_envio_ok);
  w.f("\"reset\":\"%s\",\"bat\":", ESP.getResetReason().c_str());
  w.num(ctx.m.bateria, 2);
  w.f(",\"sensores\":[");
  for (uint8_t i = 0; i < N_SENSORES; i++) {
    const Diag &d = ctx.diag[i];
    w.f("%s{\"id\":\"%s\",\"estado\":\"%s\",\"valor\":", i ? "," : "", nombreSensor(i), nombreEstado(d.estado));
    w.num(d.valor, 3);
    w.f(",\"crudo\":");
    w.num(d.crudo, 4);
    w.f(",\"fallos\":%u}", e.fallos_sensor[i]);
  }
  w.f("]}");
  return w.ok ? w.n : 0;
}
