// tareas.h — Pila de tareas del despertar
//
// Cada despertar se resuelve como una PILA de acciones (LIFO). Cada tarea usa
// solo los recursos que necesita y los libera antes de la siguiente, así la RAM
// se mantiene constante. Las tareas pueden apilar otras: por ejemplo T_APILAR
// decide si hace falta volcar a flash o usar la red, y T_PING puede apilar
// T_SUBIR si el servidor lo pide.
//
// Prioridad: las mediciones se apilan arriba y se ejecutan primero; la muestra
// queda guardada en memoria RTC antes de encender el WiFi. La red solo usa el
// tiempo y la batería que sobran (PRESUPUESTO_RED_MS, BAT_MIN_RED_V).
#pragma once
#include "tipos.h"

void tareasIniciar(Contexto &ctx, EstadoRTC &e);   // apila las tareas de medición
void tareasEjecutar();                             // ejecuta hasta T_DORMIR (no retorna)
void tareasGuardarEstado();                        // persiste el estado en memoria RTC
