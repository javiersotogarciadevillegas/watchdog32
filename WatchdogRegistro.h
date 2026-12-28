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
#endif
