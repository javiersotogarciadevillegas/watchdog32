// ============================================================
// 🗄️ CAJONES — lo que no cabe en la memoria de ajustes (NVS, solo 20 KB)
// Con los botones de tres tableros, la NVS se llenaba y no dejaba guardar ni una escena.
// Cada cajón tiene varios sectores de 4 KB y se escribe en uno distinto cada vez: si se va la
// luz a medias queda lo anterior, y la flash se gasta por igual.
//  · Escenas y vacaciones: en la zona de ficheros, detrás del registro.
//  · Luces y cuentas de 🩺 Salud: al final de la zona «coredump», que el ESP32 usa desde el
//    principio y solo si el programa se cuelga. Si llegara a pisarlas, se nota en la huella y
//    se vuelven a aprender solas.
// ============================================================
#include "WatchdogWeb.h"
#include "WatchdogRegistro.h"
#include <esp_partition.h>
#include <nvs.h>

#define SECTOR       4096
#define MARCA_CAJON  0x314A4143UL
struct Cabecera { uint32_t marca, orden, tam, huella; };
struct Zona { bool ficheros; uint8_t desde, cuantos; };
static const Zona ZONAS[N_CAJONES] = {
  {true, SECTORES_REGISTRO, 2}, {true, SECTORES_REGISTRO + 2, 2},      // escenas, vacaciones
  {false, 8, 4}, {false, 12, 2}, {false, 14, 2} };                     // luces, salud de hoy y de ayer
static_assert(SECTORES_CAJON == 4, "escenas y vacaciones usan 4 sectores");

static SemaphoreHandle_t cerrojo = nullptr;       // Salud guarda desde la tarea de vigilancia

static const esp_partition_t* parte(int c) {
  const esp_partition_t* p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ZONAS[c].ficheros ? ESP_PARTITION_SUBTYPE_DATA_SPIFFS : ESP_PARTITION_SUBTYPE_DATA_COREDUMP, nullptr);
  return p && p->size >= (uint32_t)(ZONAS[c].desde + ZONAS[c].cuantos) * SECTOR ? p : nullptr;
}

static uint32_t huellaDe(uint32_t h, const uint8_t* d, size_t n) {
  while (n--) h = (h ^ *d++) * 16777619UL;
  return h;
}

static bool bueno(const esp_partition_t* p, uint32_t dir, Cabecera& k) {
  if (esp_partition_read(p, dir, &k, sizeof(k)) != ESP_OK || k.marca != MARCA_CAJON || k.tam > MAX_CAJON) return false;
  uint8_t b[128];
  uint32_t h = 2166136261UL;
  for (uint32_t i = 0; i < k.tam; i += sizeof(b)) {
    uint32_t n = min((uint32_t)sizeof(b), k.tam - i);
    if (esp_partition_read(p, dir + sizeof(k) + i, b, n) != ESP_OK) return false;
    h = huellaDe(h, b, n);
  }
  return h == k.huella;
}

// El sector con lo último que se guardó bien (-1 = nada)
static int ultimo(const esp_partition_t* p, int c, Cabecera& k) {
  int cual = -1;
  for (int s = 0; s < ZONAS[c].cuantos; s++) {
    Cabecera x;
    if (bueno(p, (ZONAS[c].desde + s) * SECTOR, x) && (cual < 0 || x.orden > k.orden)) { k = x; cual = s; }
  }
  return cual;
}

static void coger()  { if (!cerrojo) cerrojo = xSemaphoreCreateMutex(); xSemaphoreTake(cerrojo, portMAX_DELAY); }   // la primera vez, en setup()
static void soltar() { xSemaphoreGive(cerrojo); }

static bool escribir(int c, const uint8_t* d, size_t n) {
  const esp_partition_t* p = parte(c);
  if (!p || n > MAX_CAJON) return false;
  Cabecera k = {}, x = { MARCA_CAJON, 1, (uint32_t)n, huellaDe(2166136261UL, d, n) };
  int s = ultimo(p, c, k);
  if (s >= 0 && k.tam == n && k.huella == x.huella) return true;       // ya está
  if (s >= 0) x.orden = k.orden + 1;
  uint32_t dir = (ZONAS[c].desde + (s + 1) % ZONAS[c].cuantos) * SECTOR;
  if (esp_partition_erase_range(p, dir, SECTOR) != ESP_OK) return false;
  if (n && esp_partition_write(p, dir + sizeof(x), d, n) != ESP_OK) return false;
  if (esp_partition_write(p, dir + 4, (uint8_t*)&x + 4, sizeof(x) - 4) != ESP_OK) return false;
  if (esp_partition_write(p, dir, &x.marca, 4) != ESP_OK) return false;
  return bueno(p, dir, k);
}

static void quitarNVS(const char* zona, const char* clave) {
  Preferences p;
  if (!p.begin(zona, false)) return;
  if (p.isKey(clave)) p.remove(clave);
  p.end();
}

// ── Datos ────────────────────────────────────────────────────
bool cajonGuardar(int c, const char* zona, const char* clave, const void* d, size_t n) {
  coger();
  bool ok = escribir(c, (const uint8_t*)d, n);
  soltar();
  if (ok) { quitarNVS(zona, clave); return true; }
  Preferences p;                                  // sin sitio en la flash: como antes
  if (!p.begin(zona, false)) return false;
  ok = p.putBytes(clave, d, n) == n;
  p.end();
  return ok;
}

size_t cajonLeer(int c, const char* zona, const char* clave, void* d, size_t cabe) {
  Preferences q;                                  // de la v4.6 o anterior: se pasa al cajón
  if (q.begin(zona, true)) {
    size_t n = q.isKey(clave) ? q.getBytesLength(clave) : 0;
    bool hay = n && n <= cabe && q.getBytes(clave, d, n) == n;
    q.end();
    if (hay) { cajonGuardar(c, zona, clave, d, n); return n; }
  }
  Cabecera k = {};
  coger();
  const esp_partition_t* p = parte(c);
  int s = p ? ultimo(p, c, k) : -1;
  bool ok = s >= 0 && k.tam <= cabe && esp_partition_read(p, (ZONAS[c].desde + s) * SECTOR + sizeof(k), d, k.tam) == ESP_OK;
  soltar();
  return ok ? k.tam : 0;
}

// ── Textos ───────────────────────────────────────────────────
bool cajonPonTexto(int c, const char* clave, const String& t) {
  coger();
  bool ok = escribir(c, (const uint8_t*)t.c_str(), t.length());
  soltar();
  if (ok) { quitarNVS("wdestado", clave); return true; }
  Preferences p;
  if (!p.begin("wdestado", false)) return false;
  if (t.length()) ok = p.putString(clave, t) == t.length();
  else ok = !p.isKey(clave) || p.remove(clave);
  p.end();
  return ok;
}

String cajonTexto(int c, const char* clave) {
  Preferences q;
  if (q.begin("wdestado", true)) {
    String t = q.isKey(clave) ? q.getString(clave, "") : String();
    q.end();
    if (t.length()) { cajonPonTexto(c, clave, t); return t; }
  }
  std::unique_ptr<char[]> b(new (std::nothrow) char[MAX_CAJON + 1]);
  if (!b) return "";
  b[cajonLeer(c, "wdestado", clave, b.get(), MAX_CAJON)] = 0;
  return String(b.get());
}

// ── Cuánto queda en la memoria de ajustes ────────────────────
int ajustesOcupados() {                           // en tanto por ciento
  nvs_stats_t e;
  if (nvs_get_stats(nullptr, &e) != ESP_OK || !e.total_entries) return 0;
  // Una página de cada cinco la necesita libre el ESP32 para trabajar
  return min(100, (int)(e.used_entries * 100 / max((int)e.total_entries - 126, 1)));
}
