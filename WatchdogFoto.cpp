// ============================================================
// 📷 FOTO DEL PANEL — una imagen JPG pequeña (el navegador la reduce antes de
// mandarla). Va en la zona de ficheros de la flash, detrás del registro.
// ============================================================
#include "WatchdogRegistro.h"
#include <esp_partition.h>
#include <string.h>

#define INICIO_FOTO   (SECTORES_REGISTRO * 4096)
#define SECTORES_FOTO 11
#define MARCA_FOTO    0x4F544F46UL

struct CabeceraFoto { uint32_t marca, tam, huella, libre; };
static_assert(sizeof(CabeceraFoto) + FOTO_MAX <= SECTORES_FOTO * 4096, "la foto no cabe en sus sectores");

static const esp_partition_t* part() {
  const esp_partition_t* p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
  return p && p->size >= INICIO_FOTO + SECTORES_FOTO * 4096 ? p : nullptr;
}

// Tamaño (0 = no hay foto) y huella, que cambia con cada foto
uint32_t fotoInfo(uint32_t* huella) {
  static bool leida = false;
  static CabeceraFoto c;
  if (huella == nullptr) { leida = false; return 0; }   // olvidar lo leído
  if (!leida) {
    const esp_partition_t* p = part();
    if (!p || esp_partition_read(p, INICIO_FOTO, &c, sizeof(c)) != ESP_OK || c.marca != MARCA_FOTO || c.tam > FOTO_MAX) { c.tam = 0; c.huella = 0; }
    leida = true;
  }
  *huella = c.huella;
  return c.tam;
}

bool fotoLeer(uint32_t desde, uint8_t* b, uint32_t n) {
  const esp_partition_t* p = part();
  return p && esp_partition_read(p, INICIO_FOTO + sizeof(CabeceraFoto) + desde, b, n) == ESP_OK;
}

bool fotoGuardar(const uint8_t* d, uint32_t n) {
  const esp_partition_t* p = part();
  if (!p || n > FOTO_MAX) return false;
  fotoInfo(nullptr);
  if (esp_partition_erase_range(p, INICIO_FOTO, SECTORES_FOTO * 4096) != ESP_OK) return false;
  if (n == 0) return true;                               // solo borrar
  CabeceraFoto c = { MARCA_FOTO, n, 2166136261UL, 0 };
  for (uint32_t i = 0; i < n; i++) c.huella = (c.huella ^ d[i]) * 16777619UL;
  if (c.huella == 0) c.huella = 1;
  // La marca al final: si se va la luz a medias, es como si no hubiera foto
  if (esp_partition_write(p, INICIO_FOTO + sizeof(c), d, n) != ESP_OK) return false;
  if (esp_partition_write(p, INICIO_FOTO + 4, (uint8_t*)&c + 4, sizeof(c) - 4) != ESP_OK) return false;
  return esp_partition_write(p, INICIO_FOTO, &c.marca, 4) == ESP_OK;
}
