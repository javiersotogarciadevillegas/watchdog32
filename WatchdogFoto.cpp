// ============================================================
// 📷 FOTO DEL PANEL — una imagen JPG pequeña (el navegador la reduce antes de
// mandarla). Va en la zona de ficheros de la flash, detrás del registro.
// ============================================================
#include "WatchdogRegistro.h"
#include <esp_partition.h>
#include <string.h>

#define INICIO_FOTO   ((SECTORES_REGISTRO + SECTORES_CAJON) * 4096)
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

// ============================================================
// 📥 BOTONES COPIADOS DE LOS TABLEROS — no caben en la memoria de ajustes (NVS).
// Dos copias que se turnan: si se va la luz al guardar, queda la anterior.
// ============================================================
#define INICIO_LISTA   (INICIO_FOTO + SECTORES_FOTO * 4096)
#define TAM_COPIA      (3 * 4096)
#define MARCA_LISTA    0x4C425444UL
struct CabeceraLista { uint32_t marca, orden, tam, huella; };
static_assert(sizeof(CabeceraLista) + LISTA_MAX <= TAM_COPIA, "la lista no cabe en sus sectores");

static const esp_partition_t* partLista() {
  const esp_partition_t* p = part();
  return p && p->size >= INICIO_LISTA + 2 * TAM_COPIA ? p : nullptr;
}

static uint32_t huellaDe(uint32_t h, const uint8_t* d, uint32_t n) {
  while (n--) h = (h ^ *d++) * 16777619UL;
  return h;
}

static bool copiaBuena(const esp_partition_t* p, int c, CabeceraLista& k) {
  uint32_t dir = INICIO_LISTA + c * TAM_COPIA;
  if (esp_partition_read(p, dir, &k, sizeof(k)) != ESP_OK || k.marca != MARCA_LISTA || k.tam > LISTA_MAX) return false;
  uint8_t b[256];
  uint32_t h = 2166136261UL;
  for (uint32_t i = 0; i < k.tam; i += sizeof(b)) {
    uint32_t n = k.tam - i < sizeof(b) ? k.tam - i : sizeof(b);
    if (esp_partition_read(p, dir + sizeof(k) + i, b, n) != ESP_OK) return false;
    h = huellaDe(h, b, n);
  }
  return h == k.huella;
}

static int copiaUltima(const esp_partition_t* p, CabeceraLista& k) {
  CabeceraLista a, b;
  bool ba = copiaBuena(p, 0, a), bb = copiaBuena(p, 1, b);
  if (!ba && !bb) return -1;
  int c = !ba || (bb && b.orden > a.orden) ? 1 : 0;
  k = c ? b : a;
  return c;
}

uint32_t listaLeer(char* d) {
  const esp_partition_t* p = partLista();
  CabeceraLista k;
  int c = p ? copiaUltima(p, k) : -1;
  if (c < 0 || esp_partition_read(p, INICIO_LISTA + c * TAM_COPIA + sizeof(k), d, k.tam) != ESP_OK) k.tam = 0;
  d[k.tam] = 0;
  return k.tam;
}

bool listaGuardar(const char* d, uint32_t n) {
  const esp_partition_t* p = partLista();
  if (!p || n > LISTA_MAX) return false;
  CabeceraLista k, nueva = { MARCA_LISTA, 1, n, huellaDe(2166136261UL, (const uint8_t*)d, n) };
  int c = copiaUltima(p, k);
  if (c >= 0) {
    if (k.tam == n && k.huella == nueva.huella) return true;   // ya está guardada
    nueva.orden = k.orden + 1;
  } else if (n == 0) return true;
  uint32_t dir = INICIO_LISTA + (c == 0 ? 1 : 0) * TAM_COPIA;
  if (esp_partition_erase_range(p, dir, TAM_COPIA) != ESP_OK) return false;
  if (n && esp_partition_write(p, dir + sizeof(nueva), d, n) != ESP_OK) return false;
  if (esp_partition_write(p, dir + 4, (uint8_t*)&nueva + 4, sizeof(nueva) - 4) != ESP_OK) return false;
  return esp_partition_write(p, dir, &nueva.marca, 4) == ESP_OK;
}
