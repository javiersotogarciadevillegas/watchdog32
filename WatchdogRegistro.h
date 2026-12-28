#ifndef WATCHDOG_REGISTRO_H
#define WATCHDOG_REGISTRO_H
#include <stdint.h>

struct RegistroFlash {
  uint32_t marca, orden, hora;   // hora 0 = aún no se sabía la hora
  char     disp[44];
  char     evento[200];
};

bool     registroIniciar();
void     registroEscribir(const char* disp, const char* evento, uint32_t hora);
uint32_t registroHuecos();
bool     registroLeer(uint32_t n, RegistroFlash& r);
void     registroBorrar();

#define SECTORES_REGISTRO 48      // detrás va la foto del panel (WatchdogFoto.cpp)
#define FOTO_MAX          40960
uint32_t fotoInfo(uint32_t* huella);
bool     fotoLeer(uint32_t desde, uint8_t* b, uint32_t n);
bool     fotoGuardar(const uint8_t* d, uint32_t n);
#endif
