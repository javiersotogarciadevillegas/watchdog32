// ============================================================
// 🐕 WATCHDOG MINI — el de reserva, para ESP8266
// Placa: NodeMCU 1.0 (ESP-12E Module)   Flash Size: 4MB (FS:2MB OTA:~1019KB)
// Vale igual para el NodeMCU normal y para el LoLin V3 grande.
// Aquí no hay que escribir ninguna contraseña: se ponen en su página, desde el móvil.
// ============================================================
#if !defined(ESP8266)
#error "ESTE PROGRAMA ES PARA EL ESP8266: menu Herramientas > Placa > ESP8266 > NodeMCU 1.0 (ESP-12E Module)"
#endif
#include "Mini.h"
#include <ESP8266WiFi.h>
#include <LittleFS.h>
#include <Ticker.h>

#define LUZ 2                                            // GPIO2: la luz azul del módulo, igual en las dos placas
Config cfg;
bool   enRescate = false;
std::vector<Apunte> registro;
String fallosTelegram;
void   iniciarRadio();

const char marca[] PROGMEM = MARCA_MINI;                 // la mira /update antes de grabar nada

// ── Ajustes: una línea para cada uno ──
void cargarConfig() {
  String t = hwLeer("/mini.txt"), v[7];
  for (int i = 0, a = 0; i < 7 && a < (int)t.length(); i++) {
    int f = t.indexOf('\n', a);
    if (f < 0) f = t.length();
    v[i] = t.substring(a, f);
    a = f + 1;
  }
  cfg.ssid = v[0]; cfg.pass = v[1];
  cfg.ip = v[2].length() ? v[2] : T("192.168.1.252");
  cfg.gw = v[3].length() ? v[3] : T("192.168.1.1");
  cfg.principal = v[4].length() ? v[4] : T("192.168.1.250");
  cfg.clave = v[5];
  cfg.huella = strtoul(v[6].c_str(), nullptr, 10);
}
bool guardarConfig() {
  return hwEscribir("/mini.txt", cfg.ssid + "\n" + cfg.pass + "\n" + cfg.ip + "\n" + cfg.gw + "\n" + cfg.principal + "\n" + cfg.clave + "\n" + String(cfg.huella) + "\n");
}

// ── Registro y avisos ──
void anotar(const String& texto) {
  Serial.println(texto);
  if (registro.size() >= 25) registro.erase(registro.begin());
  registro.push_back({horaYa(), millis(), texto});
}

static std::vector<String> cola;
void avisar(const String& texto) {
  if (!tgActivo || !mando || tgToken.length() < 20 || tgChat.length() < 3) return;
  char h[24] = "";
  if (uint32_t ya = horaYa()) { time_t t = ya; struct tm tm; localtime_r(&t, &tm); strftime(h, sizeof(h), " (%d/%m %H:%M)", &tm); }
  if (cola.size() >= 8) cola.erase(cola.begin());
  cola.push_back(texto + h);
}
void atenderAvisos() {
  static unsigned long ultimo = 0;
  static int veces = 0;
  if (cola.empty() || !hwRed() || !horaYa() || (ultimo && millis() - ultimo < (veces ? 30000UL : 1000UL))) return;
  int cod = hwTelegram(cola.front());
  ultimo = ahoraMs();
  bool seguir = cod < 0 || cod == 429 || cod >= 500;              // sin internet: media hora probando
  fallosTelegram = cod == 200 ? "" : cod == -100 ? T("falta memoria") : seguir ? T("no contesta") : T("no admite el token o el Chat ID");
  if (cod == 200 || !seguir || ++veces >= 60) { cola.erase(cola.begin()); veces = 0; }
}

// ── WiFi: primero la suya; si no puede, las que tenga guardadas el principal ──
static int cual = 0;
static void probarRed() {
  const String& s = cual ? redes[cual - 1].ssid : cfg.ssid;
  const String& p = cual ? redes[cual - 1].pass : cfg.pass;
  IPAddress ip, gw;
  ip.fromString(cfg.ip); gw.fromString(cfg.gw);
  WiFi.disconnect();
  WiFi.config(ip, gw, IPAddress(255, 255, 255, 0), gw, IPAddress(8, 8, 8, 8));
  WiFi.begin(s.c_str(), p.c_str());
}

static void atenderWiFi() {
  static bool antes = false, probando = false;
  static unsigned long tPrueba = 0, tSin = 0;
  static bool primera = true;
  bool red = hwRed();
  if (red) {
    if (!antes) {
      if (enRescate) { enRescate = false; WiFi.softAPdisconnect(true); WiFi.mode(WIFI_STA); }
      iniciarRadio();
      anotar(T("📶 Conectado a ") + WiFi.SSID() + ", IP " + hwMiIP() + T(", canal ") + String(WiFi.channel()));
    }
    antes = true; probando = false; primera = false;
    tSin = 0;
    return;
  }
  if (antes) { antes = false; cual = 0; probando = false; }
  if (!tSin) tSin = ahoraMs();
  bool puesta = cfg.ssid.length();
  if (!enRescate && (!puesta || millis() - tSin > 90000UL)) {
    enRescate = true;
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
    WiFi.softAP(AP_SSID, AP_PASS);
    anotar("🆘 Sin WiFi: he creado la red " AP_SSID);
  }
  if (!puesta) return;
  if (!primera && millis() - tSin > 3600000UL) ESP.restart();     // una hora sin WiFi
  // Con el móvil conectado a su red no se prueban otras: se cortaría
  if (enRescate && WiFi.softAPgetStationNum() > 0) { if (probando) { probando = false; WiFi.disconnect(); } tPrueba = millis(); return; }
  if (probando ? millis() - tPrueba < 20000UL : enRescate && millis() - tPrueba < 60000UL && tPrueba) return;
  if (probando && enRescate) { probando = false; WiFi.disconnect(); tPrueba = millis(); cual = (cual + 1) % (redes.size() + 1); return; }
  if (probando) cual = (cual + 1) % (redes.size() + 1);
  if (cual > (int)redes.size()) cual = 0;
  probando = true;
  tPrueba = millis();
  probarRed();
}

// ── Luz de la placa (se enciende con LOW) ──
static void luz() {
  unsigned long t = millis();
  bool on = !hwRed() || !cfg.clave.length() ? t % 300 < 150 : mando ? t % 1600 < 800 : t % 3000 < 60;
  digitalWrite(LUZ, on ? LOW : HIGH);
}

// Si el programa se queda dando vueltas en algún sitio 4 minutos, se reinicia solo
static Ticker guardian;
static volatile unsigned long vuelta = 0;

void setup() {
  Serial.begin(115200);
  Serial.println();
  Serial.println(F("🐕 Watchdog Mini " VERSION_MINI " " FECHA_MINI));
  Serial.println(FPSTR(marca));
  pinMode(LUZ, OUTPUT);
  if (!LittleFS.begin()) { LittleFS.format(); LittleFS.begin(); }
  cargarConfig();
  if (!cargarCopia()) cfg.huella = 0;
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.hostname("watchdog-mini");
  WiFi.setSleepMode(WIFI_NONE_SLEEP);                             // para oír siempre a los enchufes
  configTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org", "time.google.com");
  iniciarWeb();
  recuperarPendientes();
  anotar("🐕 Watchdog Mini " VERSION_MINI " arrancado (" + ESP.getResetReason() + ")");
  vuelta = millis();
  guardian.attach(10, []() { if (millis() - vuelta > 240000UL) ESP.restart(); });
}

void loop() {
  vuelta = millis();
  luz();
  atenderWeb();
  atenderWiFi();
  if (hwRed()) {
    atenderEnchufes();
    revisarTemporizadores();
    preguntarAlPrincipal();
    atenderMando();
    cicloVigilancia();
    atenderHoras();
    atenderAvisos();
  }
  delay(5);
}
