// sensores.h — Lectura y conversión de sensores, un grupo por tarea
#pragma once
#include "tipos.h"

void sensoresIniciar(uint32_t ciclo);   // detecta periféricos (no los enciende)
void sensoresEncender();                // rieles 5 V y 12 V + estabilización
void sensoresApagar();

// Cada función escribe en ctx.m (valor físico) y ctx.diag (auditoría).
void medirTempAgua(Contexto &ctx);
void medirAire(Contexto &ctx);
void medirCalidad(Contexto &ctx);       // pH, EC/TDS, turbidez, OD
void medirCampo(Contexto &ctx);         // irradiancia, nivel, batería
void medirLluvia(Contexto &ctx, EstadoRTC &e);

bool sensorInstalado(uint8_t id);
const char *nombreSensor(uint8_t id);
const char *nombreEstado(uint8_t estado);

// Conversiones (públicas para poder probarlas por separado)
float convertirPH(float vModulo, float tempC);
float convertirTDS(float vModulo, float tempC);
float convertirTurbidez(float vModulo);
float convertirOD(float vModulo, float tempC);
float convertirNivel(float vShunt, bool &lazoAbierto);
