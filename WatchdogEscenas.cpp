#include "WatchdogWeb.h"
#include <Preferences.h>

// ============================================================
// 🎬 ESCENAS: un botón que hace varias cosas («Buenas noches»)
// Cada una lleva una lista de enchufes y qué hacer con cada uno. Se pueden pulsar en el
// Panel, pedir por Telegram o poner a una hora. En loop() se hace una orden en cada vuelta,
// para que la web siga contestando mientras tanto.
// ============================================================
#define MAX_ESCENAS   10
#define MAX_ACCIONES  40
#define MAX_TEXTO     3900         // lo que cabe guardado, entre todas
#define TARDE_MIN     5            // si a su hora el Watchdog estaba apagado, no se hace después

struct Escena {
  String   nombre;
  int16_t  hora;                   // minuto del día (-1 = solo a mano)
  uint8_t  dias;                   // bit 0 = lunes
  uint8_t  n;
  struct { uint32_t cod; uint8_t cl; bool on; } a[MAX_ACCIONES];
  uint32_t hecha;                  // cuándo se hizo por última vez a su hora
};
static Escena escenas[MAX_ESCENAS];
static int    numEscenas = 0;

// La que se está haciendo
static int    cual = -1, paso = 0, bien = 0;
static const char* quien = "";
static bool   porTelegram = false;
static String mal, ojo, ultimoResumen;

static uint32_t tomado = 0;            // el de reserva: hasta esta hora las hizo el principal
void escenasTomar(uint32_t desde) { tomado = desde; }

static uint32_t horaYa() { time_t t = time(nullptr); return t > 1700000000 ? (uint32_t)t : 0; }

// ── "nombre|hora|dias|cl:cod:1,cl:cod:0;..." ─────────────────
String escenasTexto() {
  String t;
  for (int i = 0; i < numEscenas; i++) {
    const Escena& e = escenas[i];
    t += (i ? ";" : "") + e.nombre + "|" + String(e.hora) + "|" + String(e.dias) + "|";
    for (int k = 0; k < e.n; k++) t += (k ? "," : "") + String(e.a[k].cl) + ":" + String(e.a[k].cod) + ":" + (e.a[k].on ? "1" : "0");
  }
  return t;
}

static String leer(const String& texto, Escena* l, int& n) {
  n = 0;
  if (texto.length() > MAX_TEXTO) return "Son demasiadas cosas entre todas las escenas: quita alguna";
  int ini = 0;
  while (ini < (int)texto.length()) {
    int fin = texto.indexOf(';', ini);
    if (fin < 0) fin = texto.length();
    String t = texto.substring(ini, fin);
    ini = fin + 1;
    if (t.length() == 0) continue;
    int p1 = t.indexOf('|'), p2 = t.indexOf('|', p1 + 1), p3 = t.indexOf('|', p2 + 1);
    if (p1 < 0 || p2 < 0 || p3 < 0) return "Datos no válidos";
    if (n >= MAX_ESCENAS) return "Caben " + String(MAX_ESCENAS) + " escenas como mucho";
    Escena& e = l[n];
    e = Escena();
    e.nombre = nombreValido(t.substring(0, p1));
    e.hora = t.substring(p1 + 1, p2).toInt();
    e.dias = t.substring(p2 + 1, p3).toInt();
    if (e.nombre.length() == 0) return "Ponle nombre a la escena";
    for (int k = 0; k < n; k++) if (l[k].nombre == e.nombre) return "Ya hay una escena que se llama «" + e.nombre + "»";
    if (e.hora < -1 || e.hora > 1439 || e.dias > 127) return "La hora no es válida";
    if (e.hora >= 0 && !e.dias) return "Marca al menos un día para «" + e.nombre + "»";
    int q = p3 + 1;
    while (q < (int)t.length()) {
      int f = t.indexOf(',', q);
      if (f < 0) f = t.length();
      unsigned long cl, cod, on;
      if (sscanf(t.substring(q, f).c_str(), "%lu:%lu:%lu", &cl, &cod, &on) != 3 || cl > 3 || !cod || on > 1) return "Datos no válidos";
      if (e.n >= MAX_ACCIONES) return "En una escena caben " + String(MAX_ACCIONES) + " cosas como mucho";
      e.a[e.n].cl = cl; e.a[e.n].cod = cod; e.a[e.n++].on = on;
      q = f + 1;
    }
    if (!e.n) return "«" + e.nombre + "» no hace nada: elige al menos una cosa";
    n++;
  }
  return "";
}

static bool guardar() {
  return cajonPonTexto(CAJON_ESCENAS, "escenas", escenasTexto());
}

// Todo o nada: si algo no vale, se quedan las que había
static String poner(const String& texto) {
  Escena* l = new (std::nothrow) Escena[MAX_ESCENAS];
  if (!l) return "No hay memoria libre: prueba otra vez";
  int n;
  String error = leer(texto, l, n);
  if (!error.length()) {
    if (n) {                                      // las que ya se han hecho hoy no se repiten por cambiarlas
      for (int i = 0; i < n; i++) for (int k = 0; k < numEscenas; k++) if (l[i].nombre == escenas[k].nombre && l[i].hora == escenas[k].hora) l[i].hecha = escenas[k].hecha;
    }
    for (int i = 0; i < MAX_ESCENAS; i++) escenas[i] = l[i];
    numEscenas = n;
    cual = -1;
  }
  delete[] l;
  return error;
}

String cambiarEscenas(const String& texto) {
  if (cual >= 0) return "Se está haciendo una escena. Espera unos segundos";
  String error = poner(texto);
  if (error.length()) return error;
  return guardar() ? "" : "No se ha podido guardar: apaga y enciende el Watchdog y prueba otra vez";
}
void ponerEscenas(const String& texto) { if (poner(texto).length()) poner(""); guardar(); }

void cargarEscenas() {
  numEscenas = 0;
  cual = -1;
  poner(cajonTexto(CAJON_ESCENAS, "escenas"));
}

// ── Hacerlas ─────────────────────────────────────────────────
int escenasCon(const String& clave) {
  int n = 0;
  for (int i = 0; i < numEscenas; i++) for (int k = 0; k < escenas[i].n; k++)
    if (String(escenas[i].a[k].cl) + ":" + String(escenas[i].a[k].cod) == clave) { n++; break; }
  return n;
}
int numeroDeEscenas() { return numEscenas; }
String nombreEscena(int i) { return i >= 0 && i < numEscenas ? escenas[i].nombre : String(); }

String hacerEscena(int i, const char* origen, bool telegram) {
  if (i < 0 || i >= numEscenas) return "Esa escena ya no existe: recarga la página";
  if (cual >= 0) return "Todavía se está haciendo «" + escenas[cual].nombre + "». Espera unos segundos";
  cual = i; paso = 0; bien = 0;
  quien = origen;
  porTelegram = telegram;
  mal = ojo = "";
  anadirLog("ESCENAS", "🎬 " + escenas[i].nombre + ", " + origen);
  return "";
}

static void unPaso() {
  const Escena& e = escenas[cual];
  if (paso < e.n) {
    const auto& a = e.a[paso++];
    int n = botonDeClave(String(a.cl) + ":" + String(a.cod));
    if (n < 0) { mal += "\n• un botón que ya no está en 🎛️ Botones"; return; }
    String nombre = botones[n].nombre, aviso;
    bool conf = false;
    static String origen;                         // pulsarBoton solo guarda el puntero mientras trabaja
    origen = "por la escena «" + e.nombre + "»";
    origenOrden = origen.c_str();
    String error = pulsarBoton(n, a.on, &conf, aviso);
    origenOrden = "desde los botones";
    if (error.length()) mal += "\n• " + nombre + ": " + error;
    else { bien++; if (aviso.indexOf("🔒") >= 0 && ojo.indexOf(nombre) < 0) ojo += "\n• " + nombre; }
    return;
  }
  ultimoResumen = "🎬 " + e.nombre + ": " + (mal.length() ? "hechas " + String(bien) + " de " + String(e.n) + ". No se ha podido:" + mal : "hecho");
  if (ojo.length()) ultimoResumen += "\n🔒 Volverán a como manda su horario o «Siempre encendido»:" + ojo;
  if (mal.length()) anadirLog("ESCENAS", "⚠️ " + e.nombre + ": hechas " + String(bien) + " de " + String(e.n));
  if (porTelegram) avisarSiempre(ultimoResumen);
  else if (mal.length()) avisar(ultimoResumen);
  cual = -1;
}

// En loop()
void atenderEscenas() {
  static unsigned long ultima = 0;
  if (otaEnCurso) return;
  if (cual >= 0) { unPaso(); return; }
  if (millis() - ultima < 5000) return;
  ultima = millis();
  uint32_t ya = horaYa();
  if (!ya || millis() < 30000UL || todoEnPausa() || reservaCallada()) return;
  time_t t = ya;
  struct tm tm;
  localtime_r(&t, &tm);
  int m = tm.tm_hour * 60 + tm.tm_min, hoy = (tm.tm_wday + 6) % 7;
  for (int i = 0; i < numEscenas; i++) {
    Escena& e = escenas[i];
    if (e.hora < 0) continue;
    int hace = (m - e.hora + 1440) % 1440, dia = m >= e.hora ? hoy : (hoy + 6) % 7;
    uint32_t tocaba = ya - tm.tm_sec - hace * 60UL;
    if (tomado && tocaba <= tomado) continue;
    if (hace >= (tomado && ya - tomado < 1800UL ? 30 : TARDE_MIN)) continue;
    if (!(e.dias >> dia & 1) || (e.hecha && ya - e.hecha < 43200UL)) continue;
    e.hecha = ya;
    hacerEscena(i, "a su hora", false);
    return;
  }
}

// ── Para las páginas ─────────────────────────────────────────
// En el Panel: nombres y, si se está haciendo una, por dónde va
String escenasPanel() {
  String j = "[";
  for (int i = 0; i < numEscenas; i++) j += String(i ? "," : "") + "\"" + jsonEscape(escenas[i].nombre) + "\"";
  return j + "],\"escena\":[" + String(cual) + "," + String(paso) + "," + String(cual >= 0 ? escenas[cual].n : 0) + ",\"" + jsonLineas(cual < 0 ? ultimoResumen : String()) + "\"]";
}

String escenaAcabada() { return cual >= 0 ? String() : ultimoResumen; }

void escenasJSON(void (*manda)(String&, bool)) {
  String j = "{\"max\":" + String(MAX_ESCENAS) + ",\"maxA\":" + String(MAX_ACCIONES) + ",\"hora\":" + String(horaYa() ? "true" : "false") + ",\"n\":" + escenasPanel() + ",\"l\":[";
  for (int i = 0; i < numEscenas; i++) {
    const Escena& e = escenas[i];
    j += String(i ? "," : "") + "{\"n\":\"" + jsonEscape(e.nombre) + "\",\"h\":" + String(e.hora) + ",\"d\":" + String(e.dias) + ",\"a\":[";
    for (int k = 0; k < e.n; k++) j += String(k ? "," : "") + "[\"" + String(e.a[k].cl) + ":" + String(e.a[k].cod) + "\"," + (e.a[k].on ? "1" : "0") + "]";
    j += "]}";
    manda(j, false);
  }
  j += "],";
  botonesParaElegir(j, manda);
  j += "}";
  manda(j, true);
}

// Todos los botones, para elegir en 🎬 Escenas y en 🏖️ Vacaciones:
//   "tabs":[[tablero leído, nombre]],"b":[[clave, nombre, nº en el tablero, tablero, qué pasa, aparato con IP]]
//   qué pasa: 1 = un solo código, 2 = enchufe de un aparato con IP, 3 = y además se vigila
void botonesParaElegir(String& j, void (*manda)(String&, bool)) {
  j += "\"tabs\":[";
  bool primero = true;
  for (int s = 0; s < MAX_LEIDOS; s++) if (leidos[s].ip.length()) {
    j += String(primero ? "" : ",") + "[" + String(s) + ",\"" + jsonEscape(nombreLeido(s)) + "\"]";
    primero = false;
  }
  j += "],\"b\":[";
  for (int n = 0; n < numBotones; n++) {
    const BotonWeb& b = botones[n];
    int pasa = seSabeComoQueda(b) ? 0 : 1, de = -1;
    for (int q = 0; q < MAX_DISPOSITIVOS && pasa != 3; q++) if (esSuEnchufe(b, dispositivos[q])) { pasa = dispositivos[q].activo ? 3 : 2; de = q; }
    j += String(n ? "," : "") + "[\"" + claveBoton(b) + "\",\"" + jsonEscape(b.nombre) + "\"," + String(b.tab) + "," + String(b.nt) + "," + String(pasa) + (de >= 0 ? ",\"" + jsonEscape(dispositivos[de].nombre.length() ? dispositivos[de].nombre : dispositivos[de].ip) + "\"" : String()) + "]";
    if (manda) manda(j, false);
  }
  j += "]";
}
String nombreLeido(int s) { int t = tableroDe(s); return t >= 0 ? tableros[t].nombre : "Tablero " + leidos[s].ip; }
