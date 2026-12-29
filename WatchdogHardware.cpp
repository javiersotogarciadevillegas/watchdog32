// ============================================================
// EMISORES, RECEPTOR Y SENSOR — lo único que toca los pines
// ============================================================
#include "WatchdogWeb.h"
#include "WatchdogHardware.h"
#include <soc/gpio_struct.h>
#include <esp_netif.h>
#include <esp_netif_net_stack.h>
#include <lwip/etharp.h>
#include <lwip/sockets.h>
#include "EstadoCompartido.h"

// ── CC1101 (433,92 MHz, OOK). Mismos ajustes que en los tableros ──
static uint8_t spiByte(uint8_t v) {
  uint8_t r = 0;
  for (int i = 7; i >= 0; i--) {
    digitalWrite(CC1101_MOSI_PIN, (v >> i) & 1);
    delayMicroseconds(1);
    digitalWrite(CC1101_SCK_PIN, HIGH);
    r = (r << 1) | digitalRead(CC1101_MISO_PIN);
    delayMicroseconds(1);
    digitalWrite(CC1101_SCK_PIN, LOW);
  }
  return r;
}

static bool ccAbrir() {
  digitalWrite(CC1101_CSN_PIN, LOW);
  for (int i = 0; i < 2000; i++) {             // el chip baja MISO cuando está listo
    if (digitalRead(CC1101_MISO_PIN) == LOW) return true;
    delayMicroseconds(5);
  }
  digitalWrite(CC1101_CSN_PIN, HIGH);
  return false;
}
static void ccCerrar() { digitalWrite(CC1101_CSN_PIN, HIGH); delayMicroseconds(5); }
static bool ccOrden(uint8_t o) { if (!ccAbrir()) return false; spiByte(o); ccCerrar(); return true; }
static void ccEscribir(uint8_t reg, uint8_t v) { if (!ccAbrir()) return; spiByte(reg); spiByte(v); ccCerrar(); }

bool hwCC1101Iniciar() {
  pinMode(CC1101_CSN_PIN, OUTPUT);  digitalWrite(CC1101_CSN_PIN, HIGH);
  pinMode(CC1101_SCK_PIN, OUTPUT);  digitalWrite(CC1101_SCK_PIN, LOW);
  pinMode(CC1101_MOSI_PIN, OUTPUT); digitalWrite(CC1101_MOSI_PIN, LOW);
  pinMode(CC1101_MISO_PIN, INPUT_PULLUP);      // sin chip se queda en alto
  pinMode(RF_TX_PIN, INPUT);
  delay(5);
  if (!ccOrden(0x30)) return false;            // reiniciar el chip
  delay(2);
  if (!ccAbrir()) return false;
  spiByte(0x31 | 0xC0);                        // versión
  uint8_t ver = spiByte(0);
  ccCerrar();
  if (ver == 0x00 || ver == 0xFF) return false;
  ccEscribir(0x02, 0x2E);                      // GDO0 libre: por ahí entran los datos
  ccEscribir(0x08, 0x32);                      // datos en serie, sin paquetes
  const uint32_t f = 1093707;                  // 433,905 MHz con cristal de 26 MHz, como los tableros
  ccEscribir(0x0D, (f >> 16) & 0xFF); ccEscribir(0x0E, (f >> 8) & 0xFF); ccEscribir(0x0F, f & 0xFF);
  ccEscribir(0x12, 0x30);                      // OOK
  ccEscribir(0x18, 0x18);                      // calibrar al empezar a emitir
  ccEscribir(0x22, 0x11);
  if (ccAbrir()) { spiByte(0x3E | 0x40); spiByte(0x00); spiByte(0xC0); ccCerrar(); }   // +10 dBm
  return ccOrden(0x36);                        // en reposo
}

void hwRFEnviar(uint32_t codigo, bool cc1101) {
  if (cc1101) { ccOrden(0x36); ccOrden(0x35); delay(10); }   // a emitir
  rf.enableTransmit(RF_TX_PIN);
  rf.setProtocol(1);
  rf.setPulseLength(350);
  rf.setRepeatTransmit(cc1101 ? 20 : 10);
  rf.send(codigo, 24);
  digitalWrite(RF_TX_PIN, LOW);
  if (cc1101) ccOrden(0x36);
}

// ── Infrarrojos ──────────────────────────────────────────────
static void IRAM_ATTR esperaHasta(uint32_t desde, uint32_t ciclos) { while (ESP.getCycleCount() - desde < ciclos) {} }

static void IRAM_ATTR irTramo(uint32_t us, bool luz) {
  const uint32_t mhz = 240, periodo = mhz * 1000 / 38;       // 38 kHz
  uint32_t t0 = ESP.getCycleCount(), fin = us * mhz;
  if (luz) for (uint32_t t = 0; t + periodo <= fin; t += periodo) {
    GPIO.out_w1ts = 1UL << IR_TX_PIN;
    esperaHasta(t0, t + periodo / 3);
    GPIO.out_w1tc = 1UL << IR_TX_PIN;
    esperaHasta(t0, t + periodo);
  }
  esperaHasta(t0, fin);
}

void hwIREnviar(uint32_t codigo) {
  digitalWrite(IR_TX_PIN, LOW);
  pinMode(IR_TX_PIN, OUTPUT);
  irTramo(9000, true); irTramo(4500, false);
  for (int b = 31; b >= 0; b--) { irTramo(560, true); irTramo((codigo >> b) & 1 ? 1690 : 560, false); }
  irTramo(560, true);
}

// ── Medir tiempos entre bajadas de un pin (receptor IR y sensor DHT) ──
struct Medidor { volatile uint16_t us[45]; volatile uint8_t n; volatile uint32_t ultimo; volatile bool empezado; };
static Medidor mIR, mTemp;
static bool irOyendo = false;

static void IRAM_ATTR irFlanco() {
  uint32_t t = micros(), d = t - mIR.ultimo;
  if (mIR.n >= 33) return;                                    // hay uno sin leer
  mIR.ultimo = t;
  if (!mIR.empezado || d > 20000) { mIR.empezado = true; mIR.n = 0; return; }
  mIR.us[mIR.n] = d;
  mIR.n = mIR.n + 1;
}

void hwIREscuchar(bool si) {
  if (si == irOyendo) return;
  irOyendo = si;
  if (si) { mIR.n = 0; mIR.empezado = false; pinMode(IR_RX_PIN, INPUT_PULLUP); attachInterrupt(digitalPinToInterrupt(IR_RX_PIN), irFlanco, FALLING); }
  else detachInterrupt(digitalPinToInterrupt(IR_RX_PIN));
}

int hwIRRecibido(uint16_t* us, int max) {
  if (!irOyendo || mIR.n < 33) return 0;
  int n = 0;
  for (; n < mIR.n && n < max; n++) us[n] = mIR.us[n];
  mIR.empezado = false;
  mIR.n = 0;
  return n;
}

static void IRAM_ATTR tempFlanco() {
  uint32_t t = micros(), d = t - mTemp.ultimo;
  mTemp.ultimo = t;
  if (!mTemp.empezado) { mTemp.empezado = true; return; }
  if (mTemp.n < 45) { mTemp.us[mTemp.n] = d > 65535 ? 65535 : d; mTemp.n = mTemp.n + 1; }
}

int hwTempTiempos(uint16_t* us, int max, bool dht11) {
  mTemp.n = 0; mTemp.empezado = false;
  digitalWrite(TEMP_PIN, LOW);
  pinMode(TEMP_PIN, OUTPUT);
  delay(dht11 ? 20 : 2);                                      // despertar al sensor
  pinMode(TEMP_PIN, INPUT_PULLUP);
  delayMicroseconds(5);
  attachInterrupt(digitalPinToInterrupt(TEMP_PIN), tempFlanco, FALLING);
  delay(10);
  detachInterrupt(digitalPinToInterrupt(TEMP_PIN));
  int n = 0;
  for (; n < mTemp.n && n < max; n++) us[n] = mTemp.us[n];
  return n;
}

// ── ¿Hay algo encendido con esa IP? (ARP) ───────────────────
struct PreguntaARP { ip4_addr_t ip; uint8_t mac[6]; bool preguntar, olvidar, esta; };

// Dentro de la tarea de la red (lwIP no deja tocar su tabla desde fuera)
static esp_err_t arpEnRed(void* ctx) {
  PreguntaARP* p = (PreguntaARP*)ctx;
  struct netif* n = (struct netif*)esp_netif_get_netif_impl(WiFi.STA.netif());
  if (!n) return ESP_FAIL;
  if (!ip4_addr_netcmp(&p->ip, netif_ip4_addr(n), netif_ip4_netmask(n))) return ESP_FAIL;   // es de otra red
  if (p->olvidar) etharp_cleanup_netif(n);       // la tabla recuerda 5 minutos: hay que preguntar de nuevo
  if (p->preguntar) etharp_request(n, &p->ip);
  struct eth_addr* e = nullptr;
  const ip4_addr_t* quien = nullptr;
  p->esta = etharp_find_addr(n, &p->ip, &e, &quien) >= 0 && e;
  if (p->esta) memcpy(p->mac, e->addr, 6);
  return ESP_OK;
}

bool hwEnRed(const uint8_t ip[4], uint8_t mac[6]) {
  PreguntaARP p = {};
  IP4_ADDR(&p.ip, ip[0], ip[1], ip[2], ip[3]);
  for (int t = 0; t < 30; t++) {                 // 3 preguntas, medio segundo de espera cada una
    p.olvidar   = t == 0;
    p.preguntar = t % 10 == 0;
    if (esp_netif_tcpip_exec(arpEnRed, &p) != ESP_OK) return false;
    if (p.esta) { memcpy(mac, p.mac, 6); return true; }
    vTaskDelay(pdMS_TO_TICKS(50));
  }
  return false;
}

// ── Luces compartidas: UDP a toda la red ──
static int sockLuces() {
  static int s = -1;
  static unsigned long t = 0;
  if (s >= 0 || (t && millis() - t < 10000)) return s;
  t = millis() | 1;
  int n = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP), si = 1;
  if (n < 0) return -1;
  struct sockaddr_in a = {};
  a.sin_family = AF_INET;
  a.sin_port = htons(LUZ_PUERTO);
  a.sin_addr.s_addr = htonl(INADDR_ANY);
  setsockopt(n, SOL_SOCKET, SO_BROADCAST, &si, sizeof(si));
  if (bind(n, (struct sockaddr*)&a, sizeof(a)) == 0) s = n; else close(n);
  return s;
}

void hwLucesEnviar(const uint8_t* d, int n) {
  int s = sockLuces();
  if (s < 0) return;
  struct sockaddr_in a = {};
  a.sin_family = AF_INET;
  a.sin_port = htons(LUZ_PUERTO);
  a.sin_addr.s_addr = htonl(INADDR_BROADCAST);
  sendto(s, d, n, MSG_DONTWAIT, (struct sockaddr*)&a, sizeof(a));
}

int hwLucesLeer(uint8_t* d, int max) {
  int s = sockLuces();
  int n = s < 0 ? 0 : recv(s, d, max, MSG_DONTWAIT);
  return n > 0 ? n : 0;
}
