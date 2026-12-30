#include "Mini.h"
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecureBearSSL.h>
#include <LittleFS.h>
#include <espnow.h>
#include <lwip/raw.h>
#include <lwip/icmp.h>
#include <lwip/inet_chksum.h>
#include <lwip/etharp.h>
#include "MiniCertificados.h"

// ============================================================
// Lo que toca la placa: WiFi, radio ESP-NOW, red y ficheros
// ============================================================
bool   hwRed()    { return WiFi.status() == WL_CONNECTED; }
String hwPuerta() { return WiFi.gatewayIP().toString(); }
String hwMiIP()   { return WiFi.localIP().toString(); }

// ── Ping (ICMP). El ESP8266 no trae uno que se pueda parar a medias ──
static volatile uint16_t pingNum = 0;
static volatile bool     pingBien = false;
static uint32_t          pingIP = 0;

static uint8_t pingLlega(void*, raw_pcb*, pbuf* p, const ip_addr_t* de) {
  uint8_t b[60 + 8];
  int n = pbuf_copy_partial(p, b, sizeof(b), 0), cab = (b[0] & 15) * 4;
  if (n < cab + 8 || b[cab] != ICMP_ER || ip_addr_get_ip4_u32(de) != pingIP) return 0;
  if (b[cab + 4] != 0x57 || b[cab + 5] != 0x44 || ((b[cab + 6] << 8) | b[cab + 7]) != pingNum) return 0;
  pingBien = true;
  pbuf_free(p);
  return 1;
}

bool hwPing(const String& ip, int veces) {
  IPAddress a;
  if (!hwRed() || !a.fromString(ip)) return false;
  raw_pcb* pcb = raw_new(IP_PROTO_ICMP);
  if (!pcb) return false;
  pingIP = a.v4();
  pingBien = false;
  raw_recv(pcb, pingLlega, nullptr);
  raw_bind(pcb, IP_ADDR_ANY);
  for (int v = 0; v < veces && !pingBien; v++) {
    pbuf* p = pbuf_alloc(PBUF_IP, 40, PBUF_RAM);
    if (!p) break;
    uint8_t* d = (uint8_t*)p->payload;
    pingNum = pingNum + 1;
    memset(d, 0x20, 40);
    d[0] = ICMP_ECHO; d[1] = d[2] = d[3] = 0; d[4] = 0x57; d[5] = 0x44; d[6] = pingNum >> 8; d[7] = pingNum;
    uint16_t s = inet_chksum(d, 40);
    memcpy(d + 2, &s, 2);
    ip_addr_t dest;
    ip_addr_set_ip4_u32(&dest, pingIP);
    raw_sendto(pcb, p, &dest);
    pbuf_free(p);
    for (int t = 0; t < 80 && !pingBien; t++) delay(10);
  }
  raw_remove(pcb);
  return pingBien;
}

bool hwPuerto(const String& ip, uint16_t puerto, int ms) {
  IPAddress a;
  if (!hwRed() || !a.fromString(ip)) return false;
  WiFiClient c;
  c.setTimeout(ms);
  bool ok = c.connect(a, puerto);
  c.stop();
  return ok;
}

int hwWeb(const String& ip, uint16_t puerto) {
  if (!hwPuerto(ip, puerto, 3000)) return -1;
  WiFiClient c;
  HTTPClient http;
  if (!http.begin(c, ip, puerto, T("/status"))) return -1;
  http.setReuse(false);
  http.setTimeout(4000);
  int cod = http.GET();
  http.end();
  return cod;
}

// ¿Quién tiene esta IP? (ARP). Contesta cualquier cosa encendida, aunque no deje pasar los pings
bool hwEnRed(const String& ip) {
  IPAddress a;
  if (!hwRed() || !a.fromString(ip)) return false;
  ip4_addr_t d;
  d.addr = a.v4();
  netif* n = netif_default;
  if (!n) return false;
  etharp_cleanup_netif(n);                                       // olvidar lo que se sabía: podría ser de antes
  for (int t = 0; t < 30; t++) {
    eth_addr* mac; const ip4_addr_t* suya;
    if (t % 10 == 0) etharp_request(n, &d);
    delay(50);
    if (etharp_find_addr(n, &d, &mac, &suya) >= 0) return true;
  }
  return false;
}

int hwPide(const String& ip, const String& ruta, const String& clave, String* r, int conectar, int espera) {
  if (!hwPuerto(ip, 80, conectar)) return -1;
  WiFiClient c;
  HTTPClient http;
  if (!http.begin(c, T("http://") + ip + ruta)) return -1;
  http.setReuse(false);
  http.setAuthorization("admin", clave.c_str());
  http.setTimeout(espera);
  int cod = http.GET();
  if (cod == 200 && r) *r = http.getString();
  http.end();
  return cod == -1 ? -2 : cod;                                   // -1 solo si no se ha podido ni conectar
}

// Va del WiFi al fichero sin pasar entero por la memoria
class AlFichero : public Stream {
 public:
  File f; uint32_t suma = 2166136261UL, n = 0; bool bien = true;
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* d, size_t t) override {
    n += t;
    if (n > MAX_COPIA || f.write(d, t) != t) { bien = false; return 0; }
    suma = sumaFNV(suma, d, t);
    return t;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
};

int hwBaja(const String& ip, const String& ruta, const String& clave, const char* fichero, uint32_t* suma) {
  WiFiClient c;
  HTTPClient http;
  AlFichero s;
  if (!http.begin(c, T("http://") + ip + ruta)) return -1;
  http.setReuse(false);
  http.setAuthorization("admin", clave.c_str());
  http.setTimeout(10000);
  int cod = http.GET();
  if (cod == 200) {
    s.f = LittleFS.open(fichero, "w");
    if (!s.f || http.writeToStream(&s) < 0 || !s.bien) cod = -3;
    if (s.f) s.f.close();
  }
  http.end();
  *suma = s.suma ? s.suma : 1;
  return cod;
}

// ── Radio ──
static uint8_t TODOS[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static void llega(uint8_t*, uint8_t* d, uint8_t n) { recibidoESPNOW(d, n); }

void iniciarRadio() {                                            // otra vez cada vez que se conecta: usa el canal del WiFi
  esp_now_deinit();
  if (esp_now_init() != 0) { anotar(T("❌ La radio ESP-NOW no arranca")); return; }
  esp_now_set_self_role(ESP_NOW_ROLE_COMBO);
  esp_now_register_recv_cb(llega);
  esp_now_add_peer(TODOS, ESP_NOW_ROLE_COMBO, 0, nullptr, 0);
}

bool hwRadio(const uint8_t* d, int n) { return esp_now_send(TODOS, (uint8_t*)d, n) == 0; }

// ── Telegram ──
int hwTelegram(const String& texto) {
  uint32_t libre = ESP.getFreeHeap(), trozo = ESP.getMaxFreeBlockSize();
  if (libre < 22000 || trozo < 9500) return -100;
  BearSSL::X509List ca(CERTIFICADOS);
  BearSSL::WiFiClientSecure c;
  c.setTrustAnchors(&ca);
  c.setX509Time(time(nullptr));
  c.setBufferSizes(libre > 36000 && trozo > 20000 ? 16384 : 8192, 512);
  HTTPClient http;
  if (!http.begin(c, T("https://api.telegram.org/bot") + tgToken + T("/sendMessage"))) return -1;
  http.setTimeout(8000);
  http.addHeader("Content-Type", "application/json");
  int cod = http.POST(T("{\"chat_id\":\"") + jsonEscape(tgChat) + T("\",\"text\":\"") + jsonEscape(texto) + "\"}");
  http.end();
  return cod;
}

// ── Ficheros ──
String hwLeer(const char* n) {
  File f = LittleFS.open(n, "r");
  if (!f) return "";
  String t = f.readString();
  f.close();
  return t;
}
bool hwEscribir(const char* n, const String& t) {                // primero en otro, por si se va la luz a medias
  File f = LittleFS.open("/tmp", "w");
  if (!f) return false;
  bool ok = f.print(t) == t.length();
  f.close();
  return ok && LittleFS.rename("/tmp", n);
}
void hwRespirar() { atenderWeb(); yield(); }
