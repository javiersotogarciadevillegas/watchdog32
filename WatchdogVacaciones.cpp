#include "WatchdogWeb.h"
#include <Preferences.h>
#include <esp_random.h>

// ============================================================
// 🏖️ MODO VACACIONES
// Enciende y apaga las luces elegidas como si hubiera gente: cada una a su hora, movida
// unos minutos distintos cada día, y algún día suelto no se enciende.
// Las horas salen de una cuenta (semilla + luz + día), no de tirar el dado cada vez: si el
// Watchdog se reinicia a media tarde, sigue con las mismas horas de hoy.
// ============================================================
#define MAX_LUCES_VACA 12

struct LuzVaca {
  uint8_t  cl;
  uint32_t cod;
  uint16_t de, a;                  // minutos del día
  int8_t   hecho;                  // lo último que se ha mandado (-1 = nada todavía)
  uint8_t  fallos, repetir;
  unsigned long intento;
};

static LuzVaca  luz[MAX_LUCES_VACA];
static int      numLuz = 0, mueve = 20;
static bool     activo = false;
static uint32_t semilla = 0, hasta = 0;          // hasta = 0: hasta que se quite

static uint32_t horaYa() { time_t t = time(nullptr); return t > 1700000000 ? (uint32_t)t : 0; }

static bool enMarcha() { return activo && !(hasta && horaYa() && horaYa() >= hasta); }
bool vacacionesActivas() { return enMarcha(); }

// Mientras dura, el horario normal de esa luz no cuenta
bool deVacaciones(const String& clave) {
  if (!activo) return false;
  for (int i = 0; i < numLuz; i++) if (String(luz[i].cl) + ":" + String(luz[i].cod) == clave) return true;
  return false;
}

static uint32_t azarFijo(const LuzVaca& l, uint32_t dia, uint32_t que) {
  uint32_t h = semilla ^ 2166136261UL;
  for (uint32_t x : {(uint32_t)l.cl, l.cod, dia, que}) for (int k = 0; k < 4; k++) { h = (h ^ (x >> (8 * k) & 255)) * 16777619UL; h ^= h >> 15; }
  return h;
}

// Las horas de ese día, en minutos desde sus 00:00 (la de apagar puede pasar de 1440). false = ese día no
static bool horasDe(const LuzVaca& l, uint32_t dia, int& on, int& off) {
  int v = 2 * mueve + 1;
  on  = max(0, l.de + (int)(azarFijo(l, dia, 1) % v) - mueve);
  off = l.a + (l.a <= l.de ? 1440 : 0) + (int)(azarFijo(l, dia, 2) % v) - mueve;
  if (off < on + 5) off = on + 5;
  return azarFijo(l, dia, 3) % 7 != 0;
}

static void hoyEs(uint32_t ya, uint32_t& dia, int& m) {
  time_t t = ya;
  struct tm tm;
  localtime_r(&t, &tm);
  dia = (tm.tm_year + 1900) * 1000UL + tm.tm_yday;
  m   = tm.tm_hour * 60 + tm.tm_min;
}
static uint32_t ayerDe(uint32_t ya) { uint32_t d; int m; hoyEs(ya, d, m); uint32_t a; int x; hoyEs(ya - m * 60UL - 7200UL, a, x); return a; }

static bool tocaLuz(const LuzVaca& l, uint32_t ya) {
  uint32_t dia; int m, on, off;
  hoyEs(ya, dia, m);
  if (horasDe(l, dia, on, off) && m >= on && m < off) return true;
  return horasDe(l, ayerDe(ya), on, off) && m + 1440 < off;      // la de ayer que pasa de medianoche
}

static int botonDe(const LuzVaca& l) {
  String k = String(l.cl) + ":" + String(l.cod);
  for (int n = 0; n < numBotones; n++) if (seSabeComoQueda(botones[n]) && claveBoton(botones[n]) == k) return n;
  return -1;
}

// ── Texto: "activo,mueve,semilla,hasta;cl:cod:de:a;..." (para guardar y para la copia) ──
String vacacionesTexto() {
  String t = String(activo ? 1 : 0) + "," + String(mueve) + "," + String(semilla) + "," + String(hasta);
  for (int i = 0; i < numLuz; i++) t += ";" + String(luz[i].cl) + ":" + String(luz[i].cod) + ":" + String(luz[i].de) + ":" + String(luz[i].a);
  return t;
}

static bool guardar() {
  Preferences p;
  if (!p.begin("wdestado", false)) return false;
  bool ok = p.putString("vaca", vacacionesTexto()) > 0;
  p.end();
  return ok;
}

static bool leer(const String& texto, LuzVaca* l, int& n, unsigned long* cab) {
  n = 0;
  int fin = texto.indexOf(';');
  if (sscanf(texto.c_str(), "%lu,%lu,%lu,%lu", &cab[0], &cab[1], &cab[2], &cab[3]) != 4 || cab[0] > 1 || cab[1] > 60) return false;
  while (fin >= 0) {
    int ini = fin + 1;
    fin = texto.indexOf(';', ini);
    unsigned long cl, cod, de, a;
    if (sscanf(texto.substring(ini, fin < 0 ? texto.length() : fin).c_str(), "%lu:%lu:%lu:%lu", &cl, &cod, &de, &a) != 4 || cl > 3 || !cod || de >= 1440 || a >= 1440 || de == a) return false;
    for (int k = 0; k < n; k++) if (l[k].cl == cl && l[k].cod == cod) return false;
    if (n >= MAX_LUCES_VACA) return false;
    l[n] = LuzVaca();
    l[n].cl = cl; l[n].cod = cod; l[n].de = de; l[n].a = a; l[n++].hecho = -1;
  }
  return true;
}

static void poner(const LuzVaca* l, int n, const unsigned long* cab) {
  memcpy(luz, l, sizeof(LuzVaca) * n);
  numLuz = n; activo = cab[0] && n; mueve = cab[1]; semilla = cab[2] ? cab[2] : esp_random() | 1; hasta = cab[3];
}

void ponerVacaciones(const String& texto) {       // de la copia de seguridad
  LuzVaca l[MAX_LUCES_VACA]; int n; unsigned long cab[4] = {0, 20, 0, 0};
  if (!leer(texto, l, n, cab)) { n = 0; cab[0] = 0; cab[1] = 20; cab[2] = cab[3] = 0; }
  poner(l, n, cab);
  guardar();
}

void cargarVacaciones() {
  numLuz = 0; activo = false; mueve = 20; semilla = hasta = 0;
  Preferences p;
  if (!p.begin("wdestado", true)) return;
  String t = p.getString("vaca", "");
  p.end();
  LuzVaca l[MAX_LUCES_VACA]; int n; unsigned long cab[4];
  if (t.length() && leer(t, l, n, cab)) poner(l, n, cab);
}

// Lo que se había encendido por las vacaciones no se deja encendido
static void soltar(LuzVaca& l) {
  int n = botonDe(l);
  if (n >= 0 && l.hecho == 1) {
    bool c; String av;
    origenOrden = "al acabar las vacaciones";
    pulsarBoton(n, false, &c, av);
    origenOrden = "desde los botones";
  }
  l.hecho = -1;
}

static void acabar(const char* por) {
  activo = false;
  anadirLog("VACACIONES", String("🏖️ Modo vacaciones quitado") + por);
  for (int i = 0; i < numLuz; i++) soltar(luz[i]);
}

String activarVacaciones(bool on) {
  if (on == activo && !(on && !enMarcha())) return "";
  if (on && !numLuz) return "Primero elige las luces en 🏖️ Vacaciones";
  if (on) {
    if (hasta && horaYa() >= hasta) hasta = 0;    // la fecha de otras vacaciones
    semilla = esp_random() | 1;
    activo = true;
    for (int i = 0; i < numLuz; i++) luz[i].hecho = -1;
    anadirLog("VACACIONES", "🏖️ Modo vacaciones puesto, con " + String(numLuz) + (numLuz == 1 ? " luz" : " luces"));
  } else acabar("");
  return guardar() ? "" : "No se ha podido guardar en la memoria";
}

// Desde la web: v = "activo,mueve,último día (2027-01-10 o vacío);cl:cod:de:a;..."
String cambiarVacaciones(const String& v) {
  int p1 = v.indexOf(','), p2 = v.indexOf(',', p1 + 1), fin = v.indexOf(';');
  if (fin < 0) fin = v.length();
  if (p1 < 0 || p2 < 0 || p2 > fin) return "Datos no válidos";
  String dia = v.substring(p2 + 1, fin);
  uint32_t h = 0;
  if (dia.length()) {
    int a, m, d;
    if (sscanf(dia.c_str(), "%d-%d-%d", &a, &m, &d) != 3 || a < 2024 || a > 2099 || m < 1 || m > 12 || d < 1 || d > 31) return "Esa fecha no es válida";
    struct tm tm = {};
    tm.tm_year = a - 1900; tm.tm_mon = m - 1; tm.tm_mday = d + 1; tm.tm_hour = 6; tm.tm_isdst = -1;   // la última noche entera
    h = mktime(&tm);
    if (horaYa() && h <= horaYa()) return "Ese día ya ha pasado";
  }
  LuzVaca l[MAX_LUCES_VACA]; int n; unsigned long cab[4];
  if (!leer(v.substring(0, p2) + ",0," + String(h) + v.substring(fin), l, n, cab)) return "Mira las horas: la de encender y la de apagar no pueden ser iguales, y caben " + String(MAX_LUCES_VACA) + " luces";
  if (cab[0] && !n) return "Marca al menos una luz";
  for (int i = 0; i < n; i++) {
    int b = botonDe(l[i]);
    if (b < 0) return "Los botones han cambiado: recarga la página";
    for (int k = 0; k < MAX_DISPOSITIVOS; k++) if (esSuEnchufe(botones[b], dispositivos[k])) return "«" + dispositivos[k].nombre + "» se vigila: no puede estar en las vacaciones";
  }
  bool antes = activo;
  if (antes && !cab[0]) acabar("");
  if (antes && cab[0]) {                          // solo cambia algo: las que siguen, como están
    cab[2] = semilla;
    for (int i = 0; i < numLuz; i++) {
      int k = 0;
      while (k < n && (l[k].cl != luz[i].cl || l[k].cod != luz[i].cod)) k++;
      if (k < n) l[k].hecho = luz[i].hecho; else soltar(luz[i]);
    }
  }
  poner(l, n, cab);
  if (activo && !antes) anadirLog("VACACIONES", "🏖️ Modo vacaciones puesto, con " + String(n) + (n == 1 ? " luz" : " luces"));
  return guardar() ? "" : "No se ha podido guardar en la memoria";
}

// En loop(): como mucho una orden cada vez
void atenderVacaciones() {
  static unsigned long ultima = 0;
  if (!activo || otaEnCurso || millis() - ultima < 1000) return;
  ultima = millis();
  uint32_t ya = horaYa();
  if (!ya || millis() < 30000UL) return;
  if (!enMarcha()) { acabar(": ha llegado el día"); guardar(); avisar("🏖️ Se ha acabado el modo vacaciones"); return; }
  if (todoEnPausa()) return;
  for (int i = 0; i < numLuz; i++) {
    LuzVaca& l = luz[i];
    int q = tocaLuz(l, ya), n = botonDe(l);
    bool toca = l.hecho != q ? !l.fallos || millis() - l.intento > 60000UL << min((int)l.fallos, 5) : l.repetir && millis() - l.intento > 60000UL;
    if (n < 0 || !toca) continue;
    bool conf = false;
    String aviso;
    origenOrden = "por el modo vacaciones";
    String error = pulsarBoton(n, q, &conf, aviso);
    origenOrden = "desde los botones";
    l.intento = millis();
    if (error.length()) { if (l.fallos < 200) l.fallos++; return; }
    l.fallos = 0;
    l.repetir = conf || botones[n].tipo != BOTON_ESPNOW ? 0 : l.hecho != q ? 2 : l.repetir - 1;   // sin confirmar: dos veces más
    l.hecho = q;
    return;
  }
}

// ── Para la página ───────────────────────────────────────────
String vacacionesJSON() {
  uint32_t ya = horaYa(), dia = 0;
  int m = 0;
  if (ya) hoyEs(ya, dia, m);
  String d;
  if (hasta) { time_t t = hasta - 86400UL; struct tm tm; localtime_r(&t, &tm); char b[12]; strftime(b, sizeof(b), "%Y-%m-%d", &tm); d = b; }
  String j = "{\"act\":" + String(enMarcha() ? "true" : "false") + ",\"mueve\":" + String(mueve) + ",\"hasta\":\"" + d + "\",\"max\":" + String(MAX_LUCES_VACA) + ",\"hora\":" + String(ya ? "true" : "false") + ",\"l\":{";
  for (int i = 0; i < numLuz; i++) {
    int on = 0, off = 0;
    bool si = ya && horasDe(luz[i], dia, on, off);
    j += String(i ? "," : "") + "\"" + String(luz[i].cl) + ":" + String(luz[i].cod) + "\":[" + String(luz[i].de) + "," + String(luz[i].a) + "," + String(si ? on : -1) + "," + String(off % 1440) + "," + String(luz[i].hecho) + "," + String(luz[i].fallos) + "]";
  }
  j += "},\"b\":[";
  bool primero = true;
  for (int n = 0; n < numBotones; n++) {
    const BotonWeb& b = botones[n];
    if (!seSabeComoQueda(b) || deFabrica(b)) continue;
    String k = claveBoton(b);
    bool fuera = false;                           // repetido en otro tablero, o de algo que se vigila
    for (int q = 0; q < n && !fuera; q++) fuera = seSabeComoQueda(botones[q]) && !deFabrica(botones[q]) && claveBoton(botones[q]) == k;
    for (int q = 0; q < MAX_DISPOSITIVOS && !fuera; q++) fuera = esSuEnchufe(b, dispositivos[q]);
    if (fuera) continue;
    j += String(primero ? "" : ",") + "[\"" + k + "\",\"" + jsonEscape(b.nombre) + "\"]";
    primero = false;
  }
  return j + "]}";
}
