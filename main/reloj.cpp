// reloj.cpp
#include "reloj.h"
#include "config.h"
#include <Wire.h>
#include <RTClib.h>

static RTC_DS3231 rtc;
static bool hayDS3231 = false;
static bool horaValida = false;

bool relojIniciar() {
  Wire.beginTransmission(I2C_DS3231);
  hayDS3231 = Wire.endTransmission() == 0 && rtc.begin();
  horaValida = hayDS3231 && !rtc.lostPower() && rtc.now().year() >= 2025;
  if (hayDS3231) rtc.disable32K();          // ahorra energía
  return horaValida;
}

bool relojTieneDS3231() { return hayDS3231; }

uint32_t relojAhora(const EstadoRTC &estado, uint16_t &err) {
  if (horaValida) return rtc.now().unixtime();
  err |= ERR_HORA_APROX;
  return estado.epoch_estimado;             // 0 si nunca se sincronizó
}

void relojAjustar(uint32_t epoch) {
  if (hayDS3231) {
    rtc.adjust(DateTime(epoch));
    horaValida = true;
  }
}
