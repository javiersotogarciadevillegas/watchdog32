// ============================================================
// 📋 REGISTRO QUE NO SE PIERDE AL REINICIAR
// Guarda los últimos ~750 sucesos en la zona de ficheros de la flash (partición
// "spiffs", que el Watchdog no usaba). Cada suceso ocupa 256 bytes fijos y se
// escribe dando vueltas: el más nuevo pisa al más viejo.
// (Se hace así, sin LittleFS, porque LittleFS no cabía en el programa.)
// Quien llame tiene que tener cogido logMutex.
// ============================================================
#include "WatchdogRegistro.h"
#include <esp_partition.h>
#include <string.h>

#define SECTOR      4096
#define POR_SECTOR  (SECTOR / sizeof(RegistroFlash))
#define MARCA_REG   0x57444C31UL   // "WDL1"

static_assert(sizeof(RegistroFlash) == 256, "el registro tiene que medir 256 bytes");

static const esp_partition_t* part = nullptr;
static uint32_t huecos = 0, siguiente = 0, orden = 0;

// Copia sin dejar una tilde o un emoji partido por la mitad
static void copiar(char* dst, const char* src, size_t tam) {
  strncpy(dst, src, tam - 1);
  dst[tam - 1] = 0;
  if (strlen(src) < tam) return;
  size_t n = tam - 1;
  while (n && (src[n] & 0xC0) == 0x80) n--;   // retrocede hasta el principio de una letra
  dst[n] = 0;
}

bool registroIniciar() {
  part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
  if (!part) return false;
  uint32_t sectores = part->size / SECTOR;
  if (sectores > SECTORES_REGISTRO) sectores = SECTORES_REGISTRO;
  if (sectores < 2) { part = nullptr; return false; }
  huecos = sectores * POR_SECTOR;
  siguiente = 0; orden = 0;
  for (uint32_t i = 0; i < huecos; i++) {
    uint32_t cab[2];
    if (esp_partition_read(part, i * sizeof(RegistroFlash), cab, sizeof(cab)) != ESP_OK) continue;
    if (cab[0] == MARCA_REG && cab[1] >= orden) { orden = cab[1] + 1; siguiente = (i + 1) % huecos; }
  }
  return true;
}

void registroEscribir(const char* disp, const char* evento, uint32_t hora) {
  if (!part) return;
  // Buscar hueco limpio (si se fue la luz a media escritura, ese hueco se salta)
  for (int k = 0; k < (int)POR_SECTOR; k++) {
    if (siguiente % POR_SECTOR == 0) {
      if (esp_partition_erase_range(part, siguiente * sizeof(RegistroFlash), SECTOR) != ESP_OK) return;
      break;
    }
    uint8_t b[sizeof(RegistroFlash)];
    if (esp_partition_read(part, siguiente * sizeof(RegistroFlash), b, sizeof(b)) != ESP_OK) return;
    bool limpio = true;
    for (uint8_t x : b) if (x != 0xFF) { limpio = false; break; }
    if (limpio) break;
    siguiente = (siguiente + 1) % huecos;
  }
  RegistroFlash r;
  memset(&r, 0, sizeof(r));
  r.marca = MARCA_REG; r.orden = orden; r.hora = hora;
  copiar(r.disp, disp, sizeof(r.disp));
  copiar(r.evento, evento, sizeof(r.evento));
  uint32_t dir = siguiente * sizeof(RegistroFlash);
  // La marca va al final: si se corta la luz a medias, el suceso no cuenta
  if (esp_partition_write(part, dir + 4, (uint8_t*)&r + 4, sizeof(r) - 4) != ESP_OK) return;
  esp_partition_write(part, dir, &r.marca, 4);
  orden++;
  siguiente = (siguiente + 1) % huecos;
}

uint32_t registroHuecos() { return part ? huecos : 0; }

// n = 0 es el hueco más viejo; devuelve false si está vacío
bool registroLeer(uint32_t n, RegistroFlash& r) {
  if (!part || n >= huecos) return false;
  uint32_t i = (siguiente + n) % huecos;
  if (esp_partition_read(part, i * sizeof(RegistroFlash), &r, sizeof(r)) != ESP_OK || r.marca != MARCA_REG) return false;
  r.disp[sizeof(r.disp) - 1] = 0;
  r.evento[sizeof(r.evento) - 1] = 0;
  return true;
}

void registroBorrar() {
  if (!part) return;
  esp_partition_erase_range(part, 0, huecos * sizeof(RegistroFlash));
  siguiente = 0;
}
