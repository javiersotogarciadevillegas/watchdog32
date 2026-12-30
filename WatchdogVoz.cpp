#include "WatchdogWeb.h"
#include <Preferences.h>
#include <WiFi.h>
#include <esp_random.h>
#include <mbedtls/md.h>
#include <atomic>

// ============================================================
// 🎤 APP DE VOZ
// La app del móvil manda la frase («apaga el botón 15») a un puerto aparte. Ese puerto se puede
// abrir en el router para usarlo desde fuera: por él solo entran órdenes, no la web.
//   GET  /reto?x=<al azar>   → un número de un solo uso, que caduca a los 20 s
//   POST /orden              → reto, firma y frase, cada uno en su línea
// La clave no viaja nunca: se manda una firma (HMAC-SHA256) hecha con ella. Las respuestas
// también van firmadas, y así la app sabe que habla con este Watchdog.
// La tarea «voz» atiende el puerto; la orden se hace en loop(), como todas.
// ============================================================
#define PUERTO_VOZ    8250
#define RETO_MS       20000UL
#define LEER_MS       3000UL            // para recibir la petición entera
#define ESPERA_MS     45000UL           // para que se haga la orden (una escena tarda)
#define MAX_PETICION  1536
#define MAX_FRASE     200

bool     cfgVoz = false;
uint16_t cfgVozPuerto = PUERTO_VOZ;
String   cfgVozClave;                   // 32 letras y números; se crea al activarla
const char* vozEstado = "apagada";

static uint32_t salto = 0;              // distinto en cada arranque: los retos de antes no valen
static uint32_t ultimoReto = 0, gastado = 0;

// ── Guardar ──────────────────────────────────────────────────
static String claveNueva() {
  char t[33];
  for (int i = 0; i < 4; i++) snprintf(t + i * 8, 9, "%08lx", (unsigned long)esp_random());
  return String(t);
}

static void guardarVoz() {
  Preferences p;
  if (!p.begin("wdvoz", false)) return;
  p.putBool("on", cfgVoz);
  p.putULong("puerto", cfgVozPuerto);
  p.putString("clave", cfgVozClave);
  p.end();
}

void cargarVoz() {
  Preferences p;
  if (!p.begin("wdvoz", true)) return;
  cfgVoz       = p.getBool("on", false);
  cfgVozPuerto = p.getULong("puerto", PUERTO_VOZ);
  cfgVozClave  = p.getString("clave", "");
  p.end();
  if (cfgVozClave.length() != 32) cfgVoz = false;
}

// Desde ⚙️ Config
void ponerVoz(bool on, long puerto, bool otraClave) {
  cfgVoz = on;
  if (on) cfgVozPuerto = puerto;
  if (otraClave || (on && cfgVozClave.length() != 32)) cfgVozClave = claveNueva();
  guardarVoz();
}

// En la copia de seguridad y para el Watchdog de reserva: «1,8250,clave»
String vozTexto() { return String(cfgVoz ? "1," : "0,") + String(cfgVozPuerto) + "," + cfgVozClave; }
void ponerVozTexto(const String& t) {
  int a = t.indexOf(','), b = t.indexOf(',', a + 1);
  if (a != 1 || b < 0) return;
  long puerto = t.substring(2, b).toInt();
  String clave = t.substring(b + 1);
  if (puerto < 1024 || puerto > 65535 || (clave.length() && (clave.length() != 32 || strspn(clave.c_str(), "0123456789abcdef") != 32))) return;
  cfgVoz = t[0] == '1' && clave.length();
  cfgVozPuerto = puerto;
  cfgVozClave = clave;
  guardarVoz();
}

// Lo que la app pregunta una vez, en casa y con la contraseña de la web
String vozJSON() {
  return "{\"wd\":\"" VERSION_WD "\",\"on\":" + String(cfgVoz ? "true" : "false") + ",\"puerto\":" + String(cfgVozPuerto) + ",\"clave\":\"" + (cfgVoz ? cfgVozClave : String()) + "\"}";
}

// ── Firmas ───────────────────────────────────────────────────
static String firma(const String& t) {
  uint8_t h[32];
  char s[65];
  if (mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), (const uint8_t*)cfgVozClave.c_str(), cfgVozClave.length(), (const uint8_t*)t.c_str(), t.length(), h)) return "";
  for (int i = 0; i < 32; i++) snprintf(s + i * 2, 3, "%02x", h[i]);
  return String(s);
}

static bool iguales(const String& a, const String& b) {   // tarda siempre lo mismo: no da pistas
  if (a.length() != b.length() || a.length() == 0) return false;
  uint8_t d = 0;
  for (size_t i = 0; i < a.length(); i++) d |= a[i] ^ b[i];
  return d == 0;
}

// Reto = «número-milisegundos-firma». No hace falta recordarlos: se reconocen por la firma,
// y como cada uno tiene que ser posterior al último usado, ninguno vale dos veces
static String nuevoReto() {
  char t[24];
  snprintf(t, sizeof t, "%lx-%lx", (unsigned long)++ultimoReto, (unsigned long)millis());
  return String(t) + "-" + firma("reto\n" + String(salto) + "\n" + t).substring(0, 32);
}

static bool retoVale(const String& r, uint32_t& n) {
  int a = r.indexOf('-'), b = r.lastIndexOf('-');
  if (a <= 0 || b <= a) return false;
  String t = r.substring(0, b);
  if (!iguales(r.substring(b + 1), firma("reto\n" + String(salto) + "\n" + t).substring(0, 32))) return false;
  n = strtoul(r.c_str(), nullptr, 16);
  return n > gastado && millis() - strtoul(t.c_str() + a + 1, nullptr, 16) < RETO_MS;
}

// ── La orden pasa a loop() y se espera la respuesta ──────────
enum { LIBRE, PEDIDA, HACIENDO, HECHA, OLVIDADA };
static std::atomic<int> turno{LIBRE};
static String pide, responde;           // solo los toca quien tiene el turno

static String pasarALoop(const String& frase, int& cod) {
  int esperado = LIBRE;
  if (turno.load() != LIBRE) { cod = 503; return "Todavía estoy con la orden de antes. Prueba en un momento"; }
  pide = frase;
  turno = PEDIDA;
  unsigned long t = millis();
  while (turno.load() != HECHA) {
    if (millis() - t > (turno.load() == PEDIDA ? ESPERA_MS / 3 : ESPERA_MS)) {
      esperado = PEDIDA;                // aún no ha empezado: se retira
      if (turno.compare_exchange_strong(esperado, LIBRE)) { cod = 503; return "El Watchdog está ocupado y no lo ha hecho. Prueba otra vez"; }
      esperado = HACIENDO;
      if (turno.compare_exchange_strong(esperado, OLVIDADA)) { cod = 200; return "Sigo en ello, pero tarda más de lo normal. Pregúntame «estado» en un momento"; }
    }
    delay(20);
  }
  String r = responde;
  turno = LIBRE;
  cod = 200;
  return r;
}

// En loop()
void atenderVoz() {
  static bool esperaEscena = false;
  int e = turno.load();
  if (e == PEDIDA) {
    int esperado = PEDIDA;
    if (!turno.compare_exchange_strong(esperado, HACIENDO)) return;
    responde = cumplirOrden(pide, CANAL_APP);
    esperaEscena = responde.length() == 0;  // las escenas van por pasos y contestan al acabar
    if (esperaEscena) return;
  } else if (!esperaEscena) return;
  else {
    responde = escenaAcabada();
    if (responde.length() == 0) return;
    esperaEscena = false;
  }
  int esperado = HACIENDO;
  if (!turno.compare_exchange_strong(esperado, HECHA)) turno = LIBRE;   // ya no la espera nadie
}

// ── Lo que contesta el puerto ────────────────────────────────
// Devuelve la respuesta entera, lista para mandar
static String respuesta(int cod, const String& cuerpo, const String& f) {
  return "HTTP/1.1 " + String(cod) + (cod == 200 ? " OK" : " No") + "\r\nContent-Type: text/plain; charset=utf-8\r\nCache-Control: no-store\r\n" + (f.length() ? "X-Firma: " + f + "\r\n" : String()) + "Content-Length: " + String(cuerpo.length()) + "\r\nConnection: close\r\n\r\n" + cuerpo;
}

String vozPeticion(const String& p) {
  int fin = p.indexOf("\r\n\r\n");
  if (fin < 0) return respuesta(400, "", "");
  if (p.startsWith("GET /reto?x=")) {
    String x = p.substring(12, p.indexOf(' ', 12));
    if (x.length() < 8 || x.length() > 64 || strspn(x.c_str(), "0123456789abcdef") != x.length()) return respuesta(400, "", "");
    String c = otaEnCurso ? String("ocupado") : reservaCallada() ? String("reserva") : nuevoReto();   // el de reserva no manda: que pregunte al otro
    return respuesta(200, c, firma("hola\n" + x + "\n" + c));
  }
  if (!p.startsWith("POST /orden ")) return respuesta(404, "", "");
  String c = p.substring(fin + 4);
  int a = c.indexOf('\n'), b = c.indexOf('\n', a + 1);
  if (a <= 0 || b <= a) return respuesta(400, "", "");
  String reto = c.substring(0, a), frase = c.substring(b + 1);
  uint32_t n = 0;
  if (!iguales(c.substring(a + 1, b), firma("orden\n" + reto + "\n" + frase))) return respuesta(403, "", "");
  int cod = 200;
  String r;
  if (!retoVale(reto, n)) { cod = 408; r = "Ha tardado demasiado en llegar. Dilo otra vez"; }
  else {
    gastado = n;                        // antes de hacerla: así no se puede repetir
    frase.trim();
    if (otaEnCurso || reservaCallada()) { cod = 409; r = otaEnCurso ? "Me estoy actualizando. Prueba en un par de minutos" : "Ahora manda el Watchdog principal. Dilo otra vez"; }
    else if (frase.length() == 0 || frase.length() > MAX_FRASE) { cod = 400; r = frase.length() ? "Esa frase es demasiado larga" : "No he oído nada"; }
    else r = pasarALoop(frase, cod);
  }
  return respuesta(cod, r, firma("respuesta\n" + reto + "\n" + String(cod) + "\n" + r));
}

// ¿Ha llegado ya entera? -1 = no vale
int vozFalta(const String& p) {
  int fin = p.indexOf("\r\n\r\n");
  if (fin < 0) return p.length() >= MAX_PETICION ? -1 : 1;
  String cab = p.substring(0, fin);
  cab.toLowerCase();
  int i = cab.indexOf("\r\ncontent-length:");
  long n = i < 0 ? 0 : cab.substring(i + 17).toInt();
  if (n < 0 || n > MAX_PETICION - 200) return -1;
  return max(0L, fin + 4 + n - (long)p.length());
}

static void tareaVoz(void*) {
  NetworkServer puerto(cfgVozPuerto, 2);
  bool abierto = false;
  for (;;) {
    if (WiFi.status() != WL_CONNECTED) { vozEstado = "sin WiFi"; delay(1000); continue; }
    if (!abierto) { puerto.begin(); puerto.setNoDelay(true); abierto = true; }
    vozEstado = "funcionando ✅";
    NetworkClient c = puerto.accept();
    if (!c) { delay(40); continue; }
    String p;
    p.reserve(512);
    unsigned long t = millis();
    int falta = 1;
    while (falta > 0 && c.connected() && millis() - t < LEER_MS) {
      uint8_t b[256];
      int hay = c.available();
      if (hay <= 0) { delay(5); continue; }
      int n = c.read(b, min(hay, (int)sizeof b));
      if (n > 0) { p.concat((const char*)b, n); falta = vozFalta(p); }
    }
    if (falta == 0) { String r = vozPeticion(p); c.write((const uint8_t*)r.c_str(), r.length()); c.clear(); }
    c.stop();
  }
}

void iniciarVoz() {
  salto = esp_random();
  if (!cfgVoz) return;
  vozEstado = "arrancando";
  if (xTaskCreatePinnedToCore(tareaVoz, "voz", 7168, NULL, 1, NULL, 0) != pdPASS) vozEstado = "no hay memoria para arrancarla";
}
