#include "WatchdogWeb.h"
#include <Preferences.h>
#include <esp_task_wdt.h>

// ============================================================
// 🐕🐕 WATCHDOG DE RESERVA
// El mismo programa en otra placa. La de reserva copia la configuración del principal y se
// queda callada: no vigila, no manda nada y no escribe por Telegram. Si el principal deja de
// contestar 5 minutos (y el router sí contesta), toma el mando. Cuando el principal vuelve,
// se lo devuelve.
// Quién hace qué: TareaPing (Core 1) pregunta y descarga; loop() copia y cambia el mando.
// ============================================================
#define CADA_PREGUNTA_MS   20000UL
#define SIN_CONTESTAR_MS   300000UL           // para tomar el mando
#define BIEN_SEGUIDAS      3                  // para devolverlo
#define BIEN_SI_FALLA      30                 // ...si va y viene (10 minutos)
#define PERDIDA_MS         600000UL           // el principal avisa si el de reserva deja de preguntar

bool   cfgReserva = false;
String cfgPrincipal, cfgPrinClave;
bool   ipPuesta = true;                       // false = placa recién grabada: todavía no tiene IP elegida

static volatile bool     mando = false;       // el de reserva manda ahora
static volatile bool     pedirMando = false;
static volatile bool     recopiar = false;
static String* volatile  paraCopiar = nullptr;
static volatile uint32_t huellaPara = 0;
static uint32_t          huella = 0;          // de la última copia
static volatile int      seguidas = 0;        // veces seguidas que ha contestado
static volatile uint32_t contactoHora = 0;    // última vez que contestó (hora de 1970)
static volatile unsigned long contactoMs = 0;
static const char* volatile   estado = "todavía no le he preguntado";
static int               cambios = 0;         // veces que ha tomado el mando hace poco
static unsigned long     tCambio = 0;
static unsigned long     ultima = 0, falta = 0;   // última pregunta, y desde cuándo no contesta
static uint32_t          vista = 0;
static String            versionPrin, adredeDe, pausasDe;   // con watchdogMutex
static long              pausaTodoDe = 0;

// En el principal: quién le pregunta
static String            reservaIP;
static unsigned long     reservaVista = 0;
static bool              reservaPerdida = false;

static uint32_t horaYa() { time_t t = time(nullptr); return t > 1700000000 ? (uint32_t)t : 0; }

bool reservaCallada() { return cfgReserva && !mando; }
bool leeTelegram()    { return !cfgReserva || (mando && seguidas == 0); }   // dos a la vez se estorban

// ── Guardar ──────────────────────────────────────────────────
void cargarReserva() {
  Preferences p;
  if (!p.begin("wdreserva", true)) return;
  cfgReserva   = p.getBool("reserva", false);
  cfgPrincipal = p.getString("ip", "");
  cfgPrinClave = p.getString("clave", "");
  huella       = p.getULong("huella", 0);
  p.end();
  mando = false;
  pedirMando = false;
  recopiar = false;
  seguidas = cambios = 0;
  contactoHora = vista = 0;
  contactoMs = ultima = falta = tCambio = 0;
}

static bool guardar() {
  Preferences p;
  if (!p.begin("wdreserva", false)) return false;
  p.putBool("reserva", cfgReserva);
  p.putString("ip", cfgPrincipal);
  p.putString("clave", cfgPrinClave);
  bool ok = p.putULong("huella", huella) == 4;
  p.end();
  return ok;
}

// Desde ⚙️ Config. Clave vacía = la que había
String ponerReserva(bool si, const String& ip, const String& clave, const String& miIP) {
  IPAddress a;
  if (si) {
    if (!a.fromString(ip)) return "Falta la IP del Watchdog principal";
    if (ip == miIP) return "La IP del principal y la de este Watchdog tienen que ser distintas. Pon a este otra, por ejemplo 192.168.1.251";
    if (!clave.length() && !cfgPrinClave.length()) return "Falta la contraseña del Watchdog principal";
    if (!cfgReserva || ip != cfgPrincipal) huella = 0;
    cfgPrincipal = ip;
  }
  if (clave.length()) cfgPrinClave = clave;
  cfgReserva = si;
  guardar();
  return "";
}

// ── Lo que contesta el principal ─────────────────────────────
static uint32_t suma(uint32_t h, const String& t) {              // FNV-1a
  for (size_t i = 0; i < t.length(); i++) h = (h ^ (uint8_t)t[i]) * 16777619UL;
  return h;
}

static uint32_t huellaMia(bool yaMismo = false) {
  static uint32_t h, ultima = 0;
  static unsigned long cuando = 0;
  if (!yaMismo && ultima && millis() - cuando < 15000UL) return ultima;      // son unos 20 KB: no a cada pregunta
  h = 2166136261UL;
  exportarConfig([](String& j, bool) { h = suma(h, j); j = ""; });
  cuando = millis();
  return ultima = h ? h : 1;
}

String reservaRespuesta(const String& quien) {
  IPAddress a;
  if (a.fromString(quien)) {
    if (reservaPerdida) { reservaPerdida = false; anadirLog("RESERVA", "🐕🐕 El Watchdog de reserva vuelve a dar señales"); avisar("🐕🐕 El Watchdog de reserva (" + quien + ") vuelve a dar señales"); }
    else if (reservaIP != quien) anadirLog("RESERVA", "🐕🐕 Hay un Watchdog de reserva en " + quien);
    reservaIP = quien;
    reservaVista = millis();
  }
  String ad, pa;
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    if (apagadoAdrede[i]) ad += (ad.length() ? "," : "") + String(i);
    if (pausaMs[i] == PAUSA_SIN_FIN) pa += (pa.length() ? "," : "") + String(i) + ":-1";
    else if (pausaMs[i] && millis() - pausaDesde[i] < pausaMs[i]) pa += (pa.length() ? "," : "") + String(i) + ":" + String((pausaMs[i] - (millis() - pausaDesde[i])) / 1000);
  }
  long todo = todoEnPausa() ? (pausaTodoMs - (millis() - pausaTodoDesde)) / 1000 : 0;
  return "{\"v\":\"" VERSION_WD "\",\"h\":" + String(huellaMia()) + ",\"ad\":\"" + ad + "\",\"pa\":\"" + pa + "\",\"todo\":" + String(todo) + "}";
}

// ── Preguntar (TareaPing) ────────────────────────────────────
static String valor(const String& j, const char* clave) {
  int p = j.indexOf("\"" + String(clave) + "\":");
  if (p < 0) return "";
  p += strlen(clave) + 3;
  if (j[p] == '"') { int f = j.indexOf('"', p + 1); return f < 0 ? String() : j.substring(p + 1, f); }
  int f = p;
  while (f < (int)j.length() && ((j[f] >= '0' && j[f] <= '9') || j[f] == '-')) f++;
  return j.substring(p, f);
}

static int pide(const String& ruta, String& r, int espera) {
  esp_task_wdt_reset();
  HTTPClient http;
  http.begin("http://" + cfgPrincipal + ruta);
  http.setReuse(false);
  http.setAuthorization("admin", cfgPrinClave.c_str());
  http.setConnectTimeout(2500);
  http.setTimeout(espera);
  int cod = http.GET();
  if (cod == 200) r = http.getString();
  http.end();
  esp_task_wdt_reset();
  return cod;
}

void reservaPreguntar() {
  if (!cfgReserva || otaEnCurso || (ultima && millis() - ultima < CADA_PREGUNTA_MS)) return;
  if (WiFi.status() != WL_CONNECTED) { falta = 0; seguidas = 0; estado = "estoy sin WiFi"; return; }
  ultima = millis() ? millis() : 1;
  String r;
  int cod = pide("/api/reserva?ip=" + WiFi.localIP().toString(), r, 6000);
  if (cod <= 0) {
    seguidas = 0;
    if (!mando) estado = "❌ el principal no contesta";
    if (!routerVivo()) { falta = 0; estado = "no contesta ni el router: parece la red"; return; }   // el raro soy yo
    if (!falta) falta = millis() ? millis() : 1;
    if (!mando && huella && millis() - falta >= SIN_CONTESTAR_MS) pedirMando = true;
    return;
  }
  falta = 0;
  pedirMando = false;
  if (seguidas < 10000) seguidas = seguidas + 1;
  contactoMs   = millis();
  contactoHora = horaYa();
  if (cod != 200) {
    estado = cod == 401 ? "🔑 la contraseña del principal no es correcta" : cod == 404 ? "⚠️ el principal tiene un programa antiguo: ponle la v4.0"
           : cod == 409 ? "⚠️ el de esa IP también está puesto de reserva" : "⚠️ el principal contesta con un error";
    return;
  }
  uint32_t h = strtoul(valor(r, "h").c_str(), nullptr, 10);
  xSemaphoreTake(watchdogMutex, portMAX_DELAY);
  versionPrin = valor(r, "v");
  adredeDe    = valor(r, "ad");
  pausasDe    = valor(r, "pa");
  pausaTodoDe = valor(r, "todo").toInt();
  xSemaphoreGive(watchdogMutex);
  bool igual = h == huella && !recopiar, quieta = h == vista;
  vista = h;
  if (igual) { estado = "✅ copiado y pendiente del principal"; return; }
  if (!huella) estado = "copiando la configuración del principal...";
  // Solo se copia cuando lleva dos preguntas sin cambiar: si no, lo están editando
  if (mando || !h || !quieta || paraCopiar) return;
  String* j = new (std::nothrow) String();
  if (!j) return;
  cod = pide("/exportNVS", *j, 10000);
  if (cod != 200 || j->length() > MAX_IMPORT_BYTES || suma(2166136261UL, *j) != h) { estado = "no he podido copiar entera la configuración: reintentando"; delete j; return; }
  huellaPara = h;
  paraCopiar = j;                                                 // lo aplica loop()
}

// ── Cambiar el mando (loop) ──────────────────────────────────
static uint32_t alTomar = 0;                   // cómo estaba la configuración al tomar el mando
static void tomar() {
  pedirMando = false;
  if (tCambio && millis() - tCambio > 3600000UL) cambios = 0;
  cambios++;
  tCambio = millis() ? millis() : 1;
  uint32_t desde = contactoHora ? contactoHora : horaYa();
  long hace = contactoMs ? (millis() - contactoMs) / 1000 : 0;
  xSemaphoreTake(watchdogMutex, portMAX_DELAY);
  String ad = "," + adredeDe + ",", pa = "," + pausasDe + ",";
  xSemaphoreGive(watchdogMutex);
  if (contactoMs) {                                               // cómo lo tenía todo el principal
    for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
      ponerAdrede(i, ad.indexOf("," + String(i) + ",") >= 0);
      int p = pa.indexOf("," + String(i) + ":");
      long s = p < 0 ? 0 : pa.substring(pa.indexOf(':', p) + 1).toInt();
      pausaDesde[i] = millis();
      pausaMs[i]    = s < 0 ? PAUSA_SIN_FIN : s > hace ? (s - hace) * 1000UL : 0;
    }
    pausaTodoDesde = millis();
    pausaTodoMs    = pausaTodoDe > hace ? (pausaTodoDe - hace) * 1000UL : 0;
  }
  ultimoSinRed = millis() ? millis() : 1;                         // 2 minutos mirando antes de reiniciar nada
  horariosTomar(desde);
  escenasTomar(desde);
  saludTomar(desde);
  alTomar = huellaMia(true);
  mando = true;
  estado = "🐕 mando yo: el principal no contesta";
  anadirLog("RESERVA", "🐕🐕 El principal (" + cfgPrincipal + ") lleva 5 minutos sin contestar: tomo el mando");
  avisar("🐕🐕 El Watchdog principal (" + cfgPrincipal + ") no contesta. Me encargo yo, el de reserva (" + WiFi.localIP().toString() + ").");
}

static void ceder() {
  avisar("🐕🐕 El Watchdog principal ha vuelto. Le devuelvo el mando.");
  mando = false;
  recopiar = huellaMia(true) != alTomar;                          // solo si aquí se ha cambiado algo
  estado = "el principal ha vuelto";
  tCambio = millis() ? millis() : 1;
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) { ultimoResultado[i] = R_SIN_MIRAR; fallosActuales[i] = reiniciosSeguidos[i] = 0; }
  anadirLog("RESERVA", "🐕🐕 El principal ha vuelto: le devuelvo el mando");
}

// Placa recién grabada: si la IP de siempre ya la tiene otro, se coge la siguiente. Así, al
// enchufar la segunda placa no le quita la IP al Watchdog que ya funciona.
static void elegirIP() {
  const char* base = "192.168.1.";
  IPAddress gw = WiFi.gatewayIP();
  String pre = String(gw[0]) + "." + String(gw[1]) + "." + String(gw[2]) + ".", elegida;
  if (String(DEF_IP).indexOf(base) == 0 && pre != base) { ipPuesta = true; return; }   // otra red: se pone a mano
  for (int n = 250; n <= 254 && !elegida.length(); n++) {
    esp_task_wdt_reset();
    String ip = pre + String(n);
    if (!pingICMP(ip, 4)) elegida = ip;
  }
  if (!elegida.length()) { ipPuesta = true; return; }
  if (elegida != DEF_IP) {
    cfgReserva = true;                                            // falta que le pongan la contraseña
    cfgPrincipal = DEF_IP;
    guardar();
  }
  cfgIP = elegida;
  guardarConfigNVS();
  anadirLog("SISTEMA", "📶 Placa nueva: me pongo la IP " + elegida + (cfgReserva ? " y quedo de reserva" : ""));
  delay(500);
  ESP.restart();
}

// En loop()
void atenderReserva() {
  if (otaEnCurso) return;
  if (!ipPuesta && WiFi.status() == WL_CONNECTED && !apRescateActivo) elegirIP();
  bool enMedio = false;
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) enMedio |= esperandoReencender[i] || pedirReinicio[i];

  if (cfgReserva) {
    if (pedirMando && !mando) tomar();
    else if (mando && !enMedio && seguidas >= (cambios >= 3 ? BIEN_SI_FALLA : BIEN_SEGUIDAS)) ceder();
    if (paraCopiar && !mando && !enMedio) {
      String* j = paraCopiar;
      bool ok = aplicarImportJSON(*j, true);
      delete j;
      paraCopiar = nullptr;
      if (!ok) return;
      huella = huellaPara;
      recopiar = false;
      anadirLog("RESERVA", "🐕🐕 Copiada la configuración del principal");
      if (!guardar()) return;                                     // sin poder apuntarlo, reiniciar sería copiar sin parar
      delay(500);
      ESP.restart();                                              // así empieza todo de cero con lo copiado
    }
    return;
  }
  if (reservaIP.length() && !reservaPerdida && millis() - reservaVista > PERDIDA_MS) {
    reservaPerdida = true;
    anadirLog("RESERVA", "🐕🐕 El Watchdog de reserva (" + reservaIP + ") ya no da señales");
    avisar("🐕🐕 El Watchdog de reserva (" + reservaIP + ") lleva 10 minutos sin dar señales. Mira si está encendido.");
  }
}

// ── Para las páginas ─────────────────────────────────────────
String reservaEstado() {
  if (cfgReserva) return String((const char*)estado) + (versionPrin.length() && versionPrin != VERSION_WD ? ". ⚠️ El principal tiene la " + versionPrin + " y este la " VERSION_WD ": pon la misma en los dos" : "");
  if (!reservaIP.length()) return "";
  return reservaPerdida ? "❌ " + reservaIP + " no da señales" : "✅ " + reservaIP + " está pendiente";
}

// 0 = principal sin reserva, 1 = principal con reserva, 2 = reserva callada, 3 = reserva al mando
String reservaJSON() {
  int m = cfgReserva ? (mando ? 3 : 2) : reservaIP.length() ? 1 : 0;
  return "[" + String(m) + ",\"" + jsonEscape(cfgReserva ? cfgPrincipal : reservaIP) + "\",\"" + jsonEscape(reservaEstado()) + "\"]";
}
