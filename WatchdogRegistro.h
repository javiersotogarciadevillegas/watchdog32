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

// La zona de ficheros tiene 32 sectores de 4 KB: registro, escenas y vacaciones, foto del panel y botones copiados
#define SECTORES_REGISTRO 11        // hasta la v4.6 eran 15
#define SECTORES_CAJON    4
#define FOTO_MAX          40960
uint32_t fotoInfo(uint32_t* huella);
bool     fotoLeer(uint32_t desde, uint8_t* b, uint32_t n);
bool     fotoGuardar(const uint8_t* d, uint32_t n);
#define LISTA_MAX         12272     // los botones copiados de los tableros, dos copias
bool     listaGuardar(const char* d, uint32_t n);
uint32_t listaLeer(char* d);         // d con sitio para LISTA_MAX + 1; devuelve cuántas letras
#endif
