#include "WatchdogWeb.h"
#include <Preferences.h>
#include <esp_random.h>

// ============================================================
// 🏖️ MODO VACACIONES
// Enciende y apaga las luces elegidas como si hubiera gente: cada una a su hora, movida
// unos minutos distintos cada día, y algún día suelto no se enciende. Cada luz puede tener
// varios tramos en el mismo día (por la mañana y por la noche, por ejemplo).
// Las horas salen de una cuenta (semilla + luz + día), no de tirar el dado cada vez: si el
// Watchdog se reinicia a media tarde, sigue con las mismas horas de hoy.
// ============================================================
#define MAX_LUCES_VACA 60
#define MAX_TRAMOS     4
#define MAX_DIAS_VACA  365

struct LuzVaca {
  uint8_t  cl;
  uint32_t cod;
  uint8_t  n;                      // tramos
  struct { uint16_t de, a; } t[MAX_TRAMOS];   // minutos del día
  int8_t   hecho;                  // lo último que se ha mandado (-1 = nada todavía)
  uint8_t  fallos, repetir;
  unsigned long intento;
};

static LuzVaca  luz[MAX_LUCES_VACA];
typedef std::unique_ptr<LuzVaca[]> Borrador;      // se lee aquí antes de cambiar nada, y se devuelve la memoria
static LuzVaca* hazBorrador() { return new (std::nothrow) LuzVaca[MAX_LUCES_VACA](); }
static int      numLuz = 0, mueve = 20;
static bool     activo = false;
static uint32_t semilla = 0, hasta = 0;          // hasta = 0: hasta que se quite

static uint32_t horaYa() { time_t t = time(nullptr); return t > 1700000000 ? (uint32_t)t : 0; }

static bool enMarcha() { return activo && !(hasta && horaYa() && horaYa() >= hasta); }
bool vacacionesActivas() { return enMarcha(); }

// Mientras dura, el horario normal de esa luz no cuenta
bool deVacaciones(const String& clave) {
  if (!activo) return false;
  for (int i = 0; i < numLuz; i++) if (String(luz[i].cl) + ":" + String(luz[i].cod) == clave) return !esPrioritario(luz[i].cl, luz[i].cod);
  return false;
}

static uint32_t azarFijo(const LuzVaca& l, uint32_t dia, uint32_t que) {
  uint32_t h = semilla ^ 2166136261UL;
  for (uint32_t x : {(uint32_t)l.cl, l.cod, dia, que}) for (int k = 0; k < 4; k++) { h = (h ^ (x >> (8 * k) & 255)) * 16777619UL; h ^= h >> 15; }
  return h;
}

// Las horas de un tramo ese día, en minutos desde sus 00:00 (la de apagar puede pasar de 1440). false = ese día no
static bool horasDe(const LuzVaca& l, int k, uint32_t dia, int& on, int& off) {
  int v = 2 * mueve + 1, de = l.t[k].de, a = l.t[k].a;
  on  = max(0, de + (int)(azarFijo(l, dia, 1 + 10 * k) % v) - mueve);
  off = a + (a <= de ? 1440 : 0) + (int)(azarFijo(l, dia, 2 + 10 * k) % v) - mueve;
  if (off < on + 5) off = on + 5;
  return azarFijo(l, dia, 3 + 10 * k) % 7 != 0;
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
  uint32_t ayer = ayerDe(ya);
  for (int k = 0; k < l.n; k++) {
    if (horasDe(l, k, dia, on, off) && m >= on && m < off) return true;
    if (horasDe(l, k, ayer, on, off) && m + 1440 < off) return true;     // la de ayer que pasa de medianoche
  }
  return false;
}

static int botonDe(const LuzVaca& l) { return botonDeClave(String(l.cl) + ":" + String(l.cod)); }

// ── Texto: "activo,mueve,semilla,hasta;cl:cod:de:a:de:a;..." (para guardar y para la copia) ──
String vacacionesTexto() {
  String t = String(activo ? 1 : 0) + "," + String(mueve) + "," + String(semilla) + "," + String(hasta);
  for (int i = 0; i < numLuz; i++) {
    t += ";" + String(luz[i].cl) + ":" + String(luz[i].cod);
    for (int k = 0; k < luz[i].n; k++) t += ":" + String(luz[i].t[k].de) + ":" + String(luz[i].t[k].a);
  }
  return t;
}

static bool guardar() {
  return cajonPonTexto(CAJON_VACACIONES, "vaca", vacacionesTexto());
}

static bool leer(const String& texto, LuzVaca* l, int& n, unsigned long* cab) {
  n = 0;
  int fin = texto.indexOf(';');
  if (sscanf(texto.c_str(), "%lu,%lu,%lu,%lu", &cab[0], &cab[1], &cab[2], &cab[3]) != 4 || cab[0] > 1 || cab[1] > 60) return false;
  while (fin >= 0) {
    int ini = fin + 1;
    fin = texto.indexOf(';', ini);
    String t = texto.substring(ini, fin < 0 ? texto.length() : fin);
    unsigned long cl, cod, de, a;
    int va = 0, mas;
    if (sscanf(t.c_str(), "%lu:%lu%n", &cl, &cod, &va) != 2 || cl > 3 || !cod) return false;
    for (int k = 0; k < n; k++) if (l[k].cl == cl && l[k].cod == cod) return false;
    if (n >= MAX_LUCES_VACA) return false;
    LuzVaca& x = l[n];
    x = LuzVaca();
    x.cl = cl; x.cod = cod; x.hecho = -1;
    while (va < (int)t.length()) {
      if (x.n >= MAX_TRAMOS || sscanf(t.c_str() + va, ":%lu:%lu%n", &de, &a, &mas) != 2 || de >= 1440 || a >= 1440 || de == a) return false;
      x.t[x.n].de = de; x.t[x.n++].a = a;
      va += mas;
    }
    if (!x.n) return false;
    n++;
  }
  return true;
}

static void poner(const LuzVaca* l, int n, const unsigned long* cab) {
  memcpy(luz, l, sizeof(LuzVaca) * n);
  numLuz = n; activo = cab[0] && n; mueve = cab[1]; semilla = cab[2] ? cab[2] : esp_random() | 1; hasta = cab[3];
}

void ponerVacaciones(const String& texto) {       // de la copia de seguridad
  Borrador bo(hazBorrador());
  LuzVaca* l = bo.get();
  if (!l) return;
  int n; unsigned long cab[4] = {0, 20, 0, 0};
  if (!leer(texto, l, n, cab)) { n = 0; cab[0] = 0; cab[1] = 20; cab[2] = cab[3] = 0; }
  poner(l, n, cab);
  guardar();
}

void cargarVacaciones() {
  numLuz = 0; activo = false; mueve = 20; semilla = hasta = 0;
  String t = cajonTexto(CAJON_VACACIONES, "vaca");
  int n; unsigned long cab[4];
  Borrador bo(hazBorrador());
  LuzVaca* l = bo.get();
  if (l && t.length() && leer(t, l, n, cab)) poner(l, n, cab);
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

// La mañana siguiente a la última noche, a las 6. dias = 1: solo esta noche
static uint32_t finEn(int dias) {
  time_t t = horaYa();
  struct tm tm;
  localtime_r(&t, &tm);
  tm.tm_mday += dias; tm.tm_hour = 6; tm.tm_min = tm.tm_sec = 0; tm.tm_isdst = -1;
  return mktime(&tm);
}
static String fechaFin() {                        // el último día, «2027-01-10»
  if (!hasta) return "";
  time_t t = hasta - 86400UL;
  struct tm tm;
  localtime_r(&t, &tm);
  char b[12];
  strftime(b, sizeof(b), "%Y-%m-%d", &tm);
  return b;
}
String vacacionesHasta() { String d = fechaFin(); return d.length() ? "hasta el " + d.substring(8) + "/" + d.substring(5, 7) + "/" + d.substring(0, 4) : String(); }

// dias = 0: hasta la fecha que ya estuviera puesta, o hasta que se quite
String activarVacaciones(bool on, int dias) {
  if (on && dias) {
    if (dias < 0 || dias > MAX_DIAS_VACA) return "Pon entre 1 y " + String(MAX_DIAS_VACA) + " días";
    if (!horaYa()) return "Todavía no sé qué día es. Prueba en un minuto";
    if (numLuz) hasta = finEn(dias);
  }
  if (on == activo && !(on && !enMarcha())) return dias && !guardar() ? "No se ha podido guardar: apaga y enciende el Watchdog y prueba otra vez" : "";
  if (on && !numLuz) return "Primero elige las luces en 🏖️ Vacaciones";
  if (on) {
    if (hasta && horaYa() >= hasta) hasta = 0;    // la fecha de otras vacaciones
    semilla = esp_random() | 1;
    activo = true;
    for (int i = 0; i < numLuz; i++) luz[i].hecho = -1;
    anadirLog("VACACIONES", "🏖️ Modo vacaciones puesto, con " + String(numLuz) + (numLuz == 1 ? " luz" : " luces"));
  } else acabar("");
  return guardar() ? "" : "No se ha podido guardar: apaga y enciende el Watchdog y prueba otra vez";
}

// Desde la web: v = "activo,mueve,último día (2027-01-10), +10 (diez días) o vacío;cl:cod:de:a:de:a;..."
String cambiarVacaciones(const String& v) {
  int p1 = v.indexOf(','), p2 = v.indexOf(',', p1 + 1), fin = v.indexOf(';');
  if (fin < 0) fin = v.length();
  if (p1 < 0 || p2 < 0 || p2 > fin) return "Datos no válidos";
  String dia = v.substring(p2 + 1, fin);
  uint32_t h = 0;
  if (dia.startsWith("+")) {
    int n = dia.substring(1).toInt();
    if (n < 1 || n > MAX_DIAS_VACA) return "Pon entre 1 y " + String(MAX_DIAS_VACA) + " días";
    if (!horaYa()) return "El Watchdog todavía no sabe qué día es. Prueba en un minuto";
    h = finEn(n);
  } else if (dia.length()) {
    int a, m, d;
    if (sscanf(dia.c_str(), "%d-%d-%d", &a, &m, &d) != 3 || a < 2024 || a > 2099 || m < 1 || m > 12 || d < 1 || d > 31) return "Esa fecha no es válida";
    struct tm tm = {};
    tm.tm_year = a - 1900; tm.tm_mon = m - 1; tm.tm_mday = d + 1; tm.tm_hour = 6; tm.tm_isdst = -1;   // la última noche entera
    h = mktime(&tm);
    if (horaYa() && h <= horaYa()) return "Ese día ya ha pasado";
  }
  Borrador bo(hazBorrador());
  LuzVaca* l = bo.get();
  if (!l) return "No hay memoria libre ahora mismo. Prueba otra vez";
  int n; unsigned long cab[4];
  if (!leer(v.substring(0, p2) + ",0," + String(h) + v.substring(fin), l, n, cab)) return "Mira las horas: la de encender y la de apagar no pueden ser iguales. Caben " + String(MAX_LUCES_VACA) + " luces, con " + String(MAX_TRAMOS) + " tramos cada una";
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
  return guardar() ? "" : "No se ha podido guardar: apaga y enciende el Watchdog y prueba otra vez";
}

// En loop(): como mucho una orden cada vez
void atenderVacaciones() {
  static unsigned long ultima = 0;
  if (!activo || otaEnCurso || reservaCallada() || millis() - ultima < 1000) return;
  ultima = millis();
  uint32_t ya = horaYa();
  if (!ya || millis() < 30000UL) return;
  if (!enMarcha()) { acabar(": ha llegado el día"); guardar(); avisar("🏖️ Se ha acabado el modo vacaciones"); return; }
  if (todoEnPausa()) return;
  for (int i = 0; i < numLuz; i++) {
    LuzVaca& l = luz[i];
    int q = tocaLuz(l, ya), n = botonDe(l);
    bool toca = l.hecho != q ? !l.fallos || millis() - l.intento > 60000UL << min((int)l.fallos, 5) : l.repetir && millis() - l.intento > 60000UL;
    if (n < 0 || !toca || esPrioritario(l.cl, l.cod)) continue;      // 👑 manda su regla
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
String vacacionesJSON(void (*manda)(String&, bool)) {
  uint32_t ya = horaYa(), dia = 0;
  int m = 0;
  if (ya) hoyEs(ya, dia, m);
  String j = "{\"act\":" + String(enMarcha() ? "true" : "false") + ",\"mueve\":" + String(mueve) + ",\"hasta\":\"" + fechaFin() + "\",\"max\":" + String(MAX_LUCES_VACA) + ",\"maxT\":" + String(MAX_TRAMOS) + ",\"maxD\":" + String(MAX_DIAS_VACA);
  j += ",\"quedan\":" + String(hasta > ya && ya ? (hasta - ya + 86399UL) / 86400UL : 0) + ",\"hora\":" + String(ya ? "true" : "false") + ",\"l\":{";
  for (int i = 0; i < numLuz; i++) {              // clave: [cómo está, fallos, [[de, a, hoy de, hoy a], ...]]
    const LuzVaca& l = luz[i];
    j += String(i ? "," : "") + "\"" + String(l.cl) + ":" + String(l.cod) + "\":[" + String(l.hecho) + "," + String(l.fallos) + ",[";
    for (int k = 0; k < l.n; k++) {
      int on = 0, off = 0;
      bool si = ya && horasDe(l, k, dia, on, off);
      j += String(k ? "," : "") + "[" + String(l.t[k].de) + "," + String(l.t[k].a) + "," + String(si ? on : -1) + "," + String(off % 1440) + "]";
    }
    j += "]]";
    if (manda) manda(j, false);
  }
  j += "},";
  botonesParaElegir(j, manda);
  j += "}";
  if (manda) manda(j, true);
  return j;
}
