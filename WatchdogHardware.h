#ifndef WATCHDOG_HARDWARE_H
#define WATCHDOG_HARDWARE_H
#include <stdint.h>

// ============================================================
// PINES (ESP32 de 30 o 38 patas)
// ============================================================
#define RF_TX_PIN      4    // DATOS del FS1000A, o GDO0 del CC1101
#define CC1101_SCK_PIN 18
#define CC1101_MISO_PIN 19
#define CC1101_MOSI_PIN 23
#define CC1101_CSN_PIN 5
#define IR_TX_PIN      27   // LED infrarrojo (con transistor)
#define IR_RX_PIN      26   // receptor infrarrojo de 38 kHz
#define TEMP_PIN       25   // sensor de temperatura DHT22 (AM2302) o DHT11

// ── Lo que toca los pines (WatchdogHardware.cpp) ─────────────
bool hwCC1101Iniciar();                       // true si el chip contesta
void hwRFEnviar(uint32_t codigo, bool cc1101);
void hwIREnviar(uint32_t codigo);             // NEC, 38 kHz
void hwIREscuchar(bool si);
int  hwIRRecibido(uint16_t* us, int max);     // tiempos entre flancos, 0 = nada nuevo
int  hwTempTiempos(uint16_t* us, int max, bool dht11);

// Pregunta a toda la red «¿quién tiene esta IP?» (ARP), como hacen los escáneres de red.
// Contesta cualquier cosa encendida, aunque su cortafuegos no deje pasar los pings.
bool hwEnRed(const uint8_t ip[4], uint8_t mac[6]);

// Las luces que se cuentan los tableros y el Watchdog, por el WiFi de casa (UDP a toda la red)
void hwLucesEnviar(const uint8_t* d, int n);
int  hwLucesLeer(uint8_t* d, int max);        // bytes, 0 = nada nuevo

// ── Entender los tiempos (sin tocar pines: se puede probar en el PC) ──
// NEC: cabecera de 13,5 ms y 32 bits de 1,12 ms (0) o 2,25 ms (1). 0 = no es NEC
inline uint32_t decodificarNEC(const uint16_t* us, int n) {
  if (n < 33 || us[0] < 12000 || us[0] > 15000) return 0;
  uint32_t v = 0;
  for (int i = 1; i <= 32; i++) {
    if (us[i] < 850 || us[i] > 2700) return 0;
    v = (v << 1) | (us[i] > 1690 ? 1 : 0);
  }
  return v;
}

// DHT: los últimos 40 tiempos son los bits, ~76 µs (0) o ~120 µs (1)
inline bool decodificarDHT(const uint16_t* us, int n, bool dht11, float* t, float* h) {
  if (n < 40) return false;
  us += n - 40;
  uint8_t b[5] = {};
  for (int i = 0; i < 40; i++) {
    if (us[i] < 55 || us[i] > 170) return false;
    b[i / 8] = (b[i / 8] << 1) | (us[i] > 100 ? 1 : 0);
  }
  if ((uint8_t)(b[0] + b[1] + b[2] + b[3]) != b[4]) return false;
  if (dht11) {
    *h = b[0] + b[1] * 0.1f;
    *t = b[2] + (b[3] & 0x7F) * 0.1f;
    if (b[3] & 0x80) *t = -*t;
  } else {
    *h = ((b[0] << 8) | b[1]) * 0.1f;
    *t = (((b[2] & 0x7F) << 8) | b[3]) * 0.1f;
    if (b[2] & 0x80) *t = -*t;
  }
  // Todo a cero = cable suelto o en corto
  return !(b[0] == 0 && b[1] == 0 && b[2] == 0 && b[3] == 0) && *h <= 100.0f && *t >= -40.0f && *t <= 80.0f;
}
#endif
