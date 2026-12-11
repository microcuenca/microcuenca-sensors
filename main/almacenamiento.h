// almacenamiento.h — Cola binaria de registros en LittleFS
//
//  /cola.bin  registros de 32 B en orden de llegada
//  /cola.ptr  cuántos bytes del inicio ya confirmó el servidor
//
// Un registro solo se elimina cuando el servidor confirma que lo recibió.
#pragma once
#include "tipos.h"
#include <FS.h>

bool colaMontar();
// Agrega n registros al final. Si no hay espacio descarta los más antiguos
// (los datos nuevos tienen prioridad) y devuelve true en 'descarto'.
bool colaVolcar(const Registro *regs, uint8_t n, bool &descarto);
uint32_t colaPendientes();                       // registros sin confirmar
// Abre la cola en el primer registro pendiente y calcula el CRC-32 de los
// siguientes n (n <= max). El archivo queda posicionado para enviarse.
bool colaAbrirLote(File &f, uint32_t max, uint32_t &n, uint32_t &crc, uint32_t &indice);
void colaConfirmar(uint32_t n);                  // el servidor aceptó n registros
void colaUso(uint32_t &usados, uint32_t &total); // bytes del sistema de archivos
