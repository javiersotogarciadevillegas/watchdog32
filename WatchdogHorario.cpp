#include "WatchdogWeb.h"
#include <Preferences.h>
#include "WatchdogRegistro.h"

// ============================================================
// ⏰ HORARIOS, TEMPORIZADORES Y PAUSAS
// Un horario es del ENCHUFE (nº ESP-NOW o código), no del botón: si se vuelve a leer un
// tablero no se pierde, y vale para todos los botones que mandan lo mismo.
// Las órdenes salen de loop(), como las de la página 🎛️ Botones.
// ============================================================
struct __attribute__((packed)) Horario {
  uint8_t  cl;          // clase de la clave: 0 ESP-NOW, 1 RF, 2 infrarrojos, 3 botón del tablero
  uint32_t cod;
  uint8_t  modo;        // H_...  (0 = sin horario)
  uint16_t de, a;       // minutos del día
  uint8_t  dias;        // bit 0 = lunes
  uint8_t  hecho;       // lo último que se ha puesto por horario: 0 apagado, 1 encendido, 2 nada
  uint8_t  tOn;         // temporizador: qué hacer
  uint32_t tFin;        // y cuándo (0 = no hay)
  uint32_t pFin;        // en pausa hasta (0 = no; SIN_FIN = hasta que se quite). Los que tienen IP usan pausaMs
};
static const uint32_t SIN_FIN = 0xFFFFFFFFUL;

// Lo que no hace falta guardar
struct Marcha {
  unsigned long intento;     // última orden
  unsigned long espera;      // cuánto esperar para la siguiente (0 = ya)
  unsigned long desde;       // desde cuándo está como no debe (0 = está bien)
  unsigned long bien;        // última corrección
  uint8_t       fallos, corregido, repetir;
  bool          visto;       // ya se ha comprobado desde que arrancó el Watchdog
};

static Horario horarios[MAX_HORARIOS];
static Marcha  marcha[MAX_HORARIOS];
static int     numHorarios = 0;
bool           repasarHorarios = false;
const char*    origenOrden = "desde los botones";
volatile uint8_t exigido[MAX_DISPOSITIVOS];     // EXIGE_...: lo mira también la tarea de vigilancia

static uint32_t pausaFin[MAX_DISPOSITIVOS];     // hora a la que acaba la pausa, para recordarla si se va la luz
static bool     pausaPorAjustar = false;        // recién arrancado: falta saber qué hora es

static uint32_t horaYa() { time_t t = time(nullptr); return t > 1700000000 ? (uint32_t)t : 0; }

// ── La clave de un botón ─────────────────────────────────────
static void claveDe(const BotonWeb& b, uint8_t& cl, uint32_t& cod) {
  if (b.tipo == BOTON_TABLERO && (!b.tab || !b.rfoff)) { cl = 3; cod = b.tab ? 1000 + b.nt * 100 + b.tab : b.id; }
  else if (idEsp(b)) { cl = 0; cod = idEsp(b); }
  else { cl = b.tipo == BOTON_IR ? 2 : 1; cod = b.rfoff ? b.rfoff : b.rfon; }
}

// Con un solo código no se sabe si se enciende o se apaga
static bool sePuede(const BotonWeb& b) {
  return b.tab || b.tipo == BOTON_ESPNOW || b.tipo == BOTON_AMBOS || b.tipo == BOTON_TABLERO ||
         (b.rfon && b.rfoff && b.rfon != b.rfoff) || (b.tipo == BOTON_RF && b.id);
}

bool   seSabeComoQueda(const BotonWeb& b) { return sePuede(b); }
String claveBoton(const BotonWeb& b) { uint8_t cl; uint32_t cod; claveDe(b, cl, cod); return String(cl) + ":" + String(cod); }

static int botonDeClave(uint8_t cl, uint32_t cod) {
  for (int n = 0; n < numBotones; n++) {
    uint8_t c; uint32_t k;
    claveDe(botones[n], c, k);
    if (c == cl && k == cod && sePuede(botones[n])) return n;
  }
  return -1;
}

static int buscar(uint8_t cl, uint32_t cod) {
  for (int i = 0; i < numHorarios; i++) if (horarios[i].cl == cl && horarios[i].cod == cod) return i;
  return -1;
}

bool esPrioritario(uint8_t cl, uint32_t cod) { int i = buscar(cl, cod); return i >= 0 && (horarios[i].modo & H_PRIORITARIO); }

// "0:15" → clave
static bool leerClave(const String& k, uint8_t& cl, uint32_t& cod) {
  int p = k.indexOf(':');
  if (p < 1) return false;
  cl  = k.substring(0, p).toInt();
  cod = strtoul(k.c_str() + p + 1, nullptr, 10);
  return cl <= 3 && cod;
}

int botonDeClave(const String& k) { uint8_t cl; uint32_t cod; return leerClave(k, cl, cod) ? botonDeClave(cl, cod) : -1; }

// ── Guardar y leer ───────────────────────────────────────────
static bool guardar() {
  Preferences p;
  if (!p.begin("wdestado", false)) return false;
  bool ok = true;
  if (numHorarios) ok = p.putBytes("horarios", horarios, numHorarios * sizeof(Horario)) == numHorarios * sizeof(Horario);
  else if (p.isKey("horarios")) ok = p.remove("horarios");
  p.end();
  return ok;
}

static bool vale(const Horario& h) {
  return h.cl <= 3 && h.cod && h.modo < 32 && h.de < 1440 && h.a <= 1440 && h.dias < 128 && h.hecho <= 2 && h.tOn <= 1 && (!(h.modo & H_HAY) || (h.dias && h.de != h.a));
}

static void quitarHueco(int i) {
  for (int k = i; k + 1 < numHorarios; k++) { horarios[k] = horarios[k + 1]; marcha[k] = marcha[k + 1]; }
  numHorarios--;
}

// Los que ya no dicen nada no ocupan sitio
static void limpiar() {
  for (int i = numHorarios - 1; i >= 0; i--) if (!horarios[i].modo && !horarios[i].tFin && !horarios[i].pFin) quitarHueco(i);
}

void cargarHorarios() {
  numHorarios = 0;
  memset(marcha, 0, sizeof(marcha));
  memset(pausaFin, 0, sizeof(pausaFin));
  Preferences p;
  if (!p.begin("wdestado", true)) return;
  if (p.isKey("horarios")) {
    size_t n = p.getBytesLength("horarios");
    if (n % sizeof(Horario) == 0 && n <= sizeof(horarios)) { p.getBytes("horarios", horarios, n); numHorarios = n / sizeof(Horario); }
  }
  if (p.isKey("pausas") && p.getBytesLength("pausas") == sizeof(pausaFin)) p.getBytes("pausas", pausaFin, sizeof(pausaFin));
  p.end();
  for (int i = numHorarios - 1; i >= 0; i--) if (!vale(horarios[i])) quitarHueco(i);
  // Lo que estaba en pausa sigue en pausa; cuando se sepa la hora, se ajusta lo que le queda
  pausaPorAjustar = false;
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) if (pausaFin[i]) { pausaDesde[i] = millis(); pausaMs[i] = PAUSA_SIN_FIN; pausaPorAjustar |= pausaFin[i] != SIN_FIN; }
}

// Para la copia de seguridad
String horariosTexto() {
  String t;
  for (int i = 0; i < numHorarios; i++) {
    const Horario& h = horarios[i];
    if (h.modo) t += (t.length() ? ";" : "") + String(h.cl) + ":" + String(h.cod) + ":" + String(h.modo) + ":" + String(h.de) + ":" + String(h.a) + ":" + String(h.dias);
  }
  return t;
}

void ponerHorarios(const String& texto) {
  numHorarios = 0;
  int ini = 0;
  while (ini < (int)texto.length() && numHorarios < MAX_HORARIOS) {
    int fin = texto.indexOf(';', ini);
    if (fin < 0) fin = texto.length();
    unsigned long cl, cod, modo, de, a, dias;
    if (sscanf(texto.substring(ini, fin).c_str(), "%lu:%lu:%lu:%lu:%lu:%lu", &cl, &cod, &modo, &de, &a, &dias) == 6 && cl <= 3 && modo < 32 && de < 1440 && a <= 1440 && dias < 128) {
      Horario h = {};
      h.cl = cl; h.cod = cod; h.modo = modo; h.de = de; h.a = a; h.dias = dias; h.hecho = 2;
      if (vale(h) && buscar(h.cl, h.cod) < 0) { marcha[numHorarios] = Marcha(); horarios[numHorarios++] = h; }
    }
    ini = fin + 1;
  }
  guardar();
}

// ── Qué toca ahora: 1 encendido, 0 apagado, -1 nada ──────────
static int toca(const Horario& h, uint32_t ya) {
  if (!(h.modo & H_HAY) || !ya) return -1;
  time_t t = ya;
  struct tm tm;
  localtime_r(&t, &tm);
  int m = tm.tm_hour * 60 + tm.tm_min, hoy = (tm.tm_wday + 6) % 7, ayer = (hoy + 6) % 7;
  bool eshoy = h.dias >> hoy & 1, esayer = h.dias >> ayer & 1;
  bool dentro = h.de < h.a ? eshoy && m >= h.de && m < h.a          // el mismo día
                           : (eshoy && m >= h.de) || (esayer && m < h.a);   // pasa de medianoche: cuenta el día en que empieza
  bool on = !(h.modo & H_APAGADO);
  return dentro ? on : h.modo & H_RESTO_LIBRE ? -1 : !on;
}

bool todoEnPausa() { return pausaTodoMs && millis() - pausaTodoDesde < pausaTodoMs; }

// El aparato vigilado que cuelga de ese botón (-1 = ninguno)
static int vigiladoDe(const BotonWeb& b) {
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) if (esSuEnchufe(b, dispositivos[i])) return i;
  return -1;
}

static bool encendido(uint8_t e) { return e == EST_ON || e == EST_ON_CONF; }

// Manda la orden. Si no sale, lo vuelve a intentar a 1, 2, 4... 32 minutos
static bool ordenar(int i, int n, bool on, const char* origen) {
  Marcha& m = marcha[i];
  if (m.espera && millis() - m.intento < m.espera) return false;
  bool conf = false;
  String aviso;
  origenOrden = origen;
  String error = pulsarBoton(n, on, &conf, aviso);
  origenOrden = "desde los botones";
  m.intento = millis();
  m.desde   = 0;
  m.visto   = true;
  if (error.length()) {
    m.espera = 60000UL << min((int)m.fallos, 5);
    if (++m.fallos == 3) avisar("⏰ No consigo " + String(on ? "encender" : "apagar") + " «" + botones[n].nombre + "»: " + error);
    if (m.fallos > 200) m.fallos = 200;
    return false;
  }
  m.fallos = 0;
  m.espera = 0;
  // El enchufe no ha confirmado: se repite 2 veces más, por si no lo ha oído
  if (botones[n].tipo == BOTON_ESPNOW && !conf) m.repetir = m.repetir ? m.repetir - 1 : 2;
  else m.repetir = 0;
  return true;
}

static void atenderPausas(uint32_t ya) {
  bool cambia = false;
  if (pausaPorAjustar && (ya || millis() > 600000UL)) {        // sin hora en 10 minutos, se deja de esperar
    pausaPorAjustar = false;
    for (int i = 0; i < MAX_DISPOSITIVOS; i++) if (pausaFin[i] && pausaFin[i] != SIN_FIN) {
      pausaDesde[i] = millis();
      pausaMs[i]    = ya && pausaFin[i] > ya ? min(pausaFin[i] - ya, (uint32_t)MAX_PAUSA_MIN * 60) * 1000UL : 1;
    }
  }
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    if (pausaMs[i] && pausaMs[i] != PAUSA_SIN_FIN && millis() - pausaDesde[i] >= pausaMs[i]) {
      pausaMs[i] = 0;
      anadirLog(dispositivos[i].nombre, "▶️ Fin de la pausa");
    }
    if (!pausaMs[i] && pausaFin[i]) { pausaFin[i] = 0; cambia = true; }
  }
  if (cambia) {
    Preferences p;
    if (p.begin("wdestado", false)) { p.putBytes("pausas", pausaFin, sizeof(pausaFin)); p.end(); }
  }
}

// min = 0 la quita; -1 = hasta que se quite
void ponerPausa(int i, int minutos) {
  uint32_t ya = horaYa();
  pausaDesde[i] = millis();
  pausaMs[i]    = minutos < 0 ? PAUSA_SIN_FIN : minutos * 60000UL;
  pausaFin[i]   = minutos < 0 ? SIN_FIN : minutos && ya ? ya + minutos * 60UL : 0;
  Preferences p;
  if (p.begin("wdestado", false)) { p.putBytes("pausas", pausaFin, sizeof(pausaFin)); p.end(); }
  anadirLog(dispositivos[i].nombre, minutos ? "⏸️ En pausa " + duracion(minutos) : String("▶️ Reanudado"));
}

String duracion(int minutos) {
  if (minutos < 0) return "hasta que la quites";
  if (minutos < 60) return String(minutos) + " min";
  String t = String(minutos / 60) + " h";
  return minutos % 60 ? t + " " + String(minutos % 60) + " min" : t;
}

// El de reserva toma el mando: solo le toca lo que haya cambiado desde que el principal calló
void horariosTomar(uint32_t desde) {
  if (!desde) return;
  for (int i = 0; i < numHorarios; i++) {
    int q = toca(horarios[i], desde);
    horarios[i].hecho = q < 0 ? 2 : q;
    marcha[i] = Marcha();
  }
}

// En cada vuelta de loop(). Una orden como mucho cada vez: así no se encienden todos de golpe
void atenderHorarios() {
  static unsigned long ultima = 0;
  if (otaEnCurso || millis() - ultima < 1000) return;
  ultima = millis();
  uint32_t ya = horaYa();
  atenderPausas(ya);
  if (reservaCallada()) { memset((void*)exigido, 0, sizeof(exigido)); return; }

  bool cambia = false, mandado = false;
  uint8_t ahora[MAX_DISPOSITIVOS] = {};
  if (repasarHorarios) {                          // han cambiado los botones: ¿sigue habiendo quien lo mande?
    repasarHorarios = false;
    for (int i = numHorarios - 1; i >= 0; i--) if (botonDeClave(horarios[i].cl, horarios[i].cod) < 0) {
      anadirLog("HORARIOS", "⏰ Quitado un horario: " + (horarios[i].cl ? String("su botón") : "el enchufe nº " + String(horarios[i].cod)) + " ya no está en 🎛️ Botones");
      quitarHueco(i);
      cambia = true;
    }
  }

  bool preparado = millis() > 30000UL && ya;      // recién arrancado, primero se escucha cómo está todo
  for (int i = 0; i < numHorarios; i++) {
    Horario& h = horarios[i];
    Marcha&  m = marcha[i];
    int n = botonDeClave(h.cl, h.cod);
    if (n < 0) continue;
    BotonWeb& b = botones[n];
    int v = vigiladoDe(b), q = toca(h, ya);

    if (h.pFin && h.pFin != SIN_FIN && ya >= h.pFin) { h.pFin = 0; cambia = true; anadirLog(b.nombre, "▶️ Fin de la pausa"); }
    bool parado = h.pFin || todoEnPausa() || (v >= 0 && enPausa(v));
    if (deVacaciones(String(h.cl) + ":" + String(h.cod))) { h.hecho = 2; m.desde = 0; continue; }   // al volver, se pone como diga el horario
    bool ocupado = false, loHaceLaTarea = false;
    for (int k = 0; k < MAX_DISPOSITIVOS; k++) if (esSuEnchufe(b, dispositivos[k])) {
      ocupado |= esperandoReencender[k] || pedirReinicio[k];
      loHaceLaTarea |= vuelveSolo(k);
    }

    if (!preparado || parado || ocupado || mandado) m.desde = mandado ? m.desde : 0;
    else if (h.tFin && ya >= h.tFin) {            // ⏲️ temporizador
      if (!m.espera || millis() - m.intento >= m.espera) {
        bool on = h.tOn;
        mandado = true;
        if (ordenar(i, n, on, "por el temporizador") || m.fallos >= 5) { h.tFin = 0; m.fallos = 0; m.espera = 0; cambia = true; }
      }
    } else if (q < 0) {
      if ((h.modo & H_HAY) && h.hecho != 2) { h.hecho = 2; cambia = true; }
      m.desde = 0;
    } else if (h.hecho != q) {                    // cambio de franja (o uno que se perdió con el Watchdog apagado)
      if (!m.espera || millis() - m.intento >= m.espera) {
        mandado = true;
        m.corregido = 0;
        m.repetir   = 0;
        if (ordenar(i, n, q, "por su horario")) { h.hecho = q; cambia = true; }
      }
    } else if (m.repetir && millis() - m.intento >= 60000UL) {
      if (encendido(estadoBoton(b)) == (q > 0)) { mandado = true; ordenar(i, n, q, "por su horario (repetido)"); }
      else m.repetir = 0;
    } else if (h.modo & H_OBLIGATORIO) {          // 🔒 ¿lo ha cambiado alguien?
      uint8_t e = estadoBoton(b);
      bool mal = e == EST_NOSE ? !m.visto : encendido(e) != (q > 0);
      if (e != EST_NOSE) m.visto = true;
      if (!mal || loHaceLaTarea) { m.desde = 0; if (m.corregido && millis() - m.bien > 600000UL) m.corregido = 0; }
      else if (!m.desde) m.desde = millis();
      // Si alguien (otra automatización) se empeña en lo contrario, no pelearse cada minuto
      else if (millis() - m.desde >= (m.corregido < 5 ? ESPERA_SIEMPRE_MS : 1800000UL) && (!m.espera || millis() - m.intento >= m.espera)) {
        mandado = true;
        if (ordenar(i, n, q, "por su horario: lo habían cambiado")) { m.bien = millis(); if (m.corregido < 5) m.corregido++; }
      }
    }

    // Lo que tiene que saber la vigilancia: en las horas de apagado no hay que encenderlo
    if (q >= 0) for (int k = 0; k < MAX_DISPOSITIVOS; k++) {
      const Dispositivo& d = dispositivos[k];
      if (!esSuEnchufe(b, d)) continue;
      bool corriente = esRF(b.tipo) ? q : (q > 0) == d.estadoESP;
      ahora[k] = !corriente || h.hecho != q ? EXIGE_APAGADO : h.modo & H_OBLIGATORIO ? EXIGE_ENCENDIDO : EXIGE_NADA;
    }
  }
  for (int k = 0; k < MAX_DISPOSITIVOS; k++) exigido[k] = ahora[k];
  if (cambia) { limpiar(); guardar(); }
}

// ── Desde la web ─────────────────────────────────────────────
static String preparar(const String& clave, int& i, int& n) {
  uint8_t cl; uint32_t cod;
  if (!leerClave(clave, cl, cod) || (n = botonDeClave(cl, cod)) < 0) return "Ese botón ha cambiado: recarga la página";
  i = buscar(cl, cod);
  if (i >= 0) return "";
  if (numHorarios >= MAX_HORARIOS) return "Caben " + String(MAX_HORARIOS) + " horarios como mucho";
  i = numHorarios++;
  horarios[i] = Horario();
  horarios[i].cl = cl; horarios[i].cod = cod; horarios[i].hecho = 2;
  marcha[i] = Marcha();
  return "";
}

static String acabar() {
  limpiar();
  return guardar() ? "" : "No se ha podido guardar en la memoria: se perderá al reiniciar";
}

// v = "modo,de,a,dias"; modo 0 lo quita. claves = "0:15,1:9188...": el mismo horario para todas
String cambiarHorario(const String& claves, const String& v) {
  unsigned modo, de, a, dias;
  if (sscanf(v.c_str(), "%u,%u,%u,%u", &modo, &de, &a, &dias) != 4 || modo > 31 || de >= 1440 || a > 1440 || dias > 127) return "Datos no válidos";
  if (modo & H_PRIORITARIO) modo |= H_OBLIGATORIO;
  if (a == 0) a = 1440;                                         // «hasta las 00:00» es hasta medianoche
  if ((modo & H_HAY) && !dias) return "Marca al menos un día";
  if ((modo & H_HAY) && de == a) return "La hora de empezar y la de acabar no pueden ser la misma";
  // Primero se mira que quepan y existan todos: o se ponen todos, o ninguno
  int nuevos = 0, cuantos = 0;
  for (int vuelta = 0; vuelta < 2; vuelta++) {
    int ini = 0;
    while (ini < (int)claves.length()) {
      int fin = claves.indexOf(',', ini);
      if (fin < 0) fin = claves.length();
      String clave = claves.substring(ini, fin);
      ini = fin + 1;
      uint8_t cl; uint32_t cod;
      if (!leerClave(clave, cl, cod) || botonDeClave(cl, cod) < 0) return "Los botones han cambiado: recarga la página";
      if (vuelta == 0) { cuantos++; nuevos += buscar(cl, cod) < 0; continue; }
      int i, n;
      String error = preparar(clave, i, n);
      if (error.length()) return error;
      Horario& h = horarios[i];
      bool habia = h.modo;
      h.modo = modo & H_HAY ? modo : 0; h.de = de; h.a = a; h.dias = dias;
      if (h.modo & H_PRIORITARIO) h.tFin = 0;       // 👑 ni el temporizador
      marcha[i] = Marcha();
      // Obligatorio: se pone bien ahora mismo. Si no, empieza en el próximo cambio de hora
      int q = toca(h, horaYa());
      h.hecho = q >= 0 && !(h.modo & H_OBLIGATORIO) ? q : 2;
      anadirLog(botones[n].nombre, h.modo ? String(habia ? "⏰ Horario cambiado" : "⏰ Horario puesto") : String("⏰ Horario quitado"));
    }
    if (!cuantos) return "Marca al menos un botón";
    if (numHorarios + nuevos > MAX_HORARIOS) return "Caben " + String(MAX_HORARIOS) + " horarios como mucho: quedan " + String(MAX_HORARIOS - numHorarios) + " libres";
  }
  return acabar();
}

// ⏲️ Dentro de «min» minutos, encender o apagar. 0 = quitarlo
String ponerTemporizador(const String& clave, bool on, int minutos, String& aviso) {
  int i, n;
  uint32_t ya = horaYa();
  if (minutos && !ya) return "El Watchdog todavía no sabe qué hora es (la coge de internet). Espera un momento";
  String error = preparar(clave, i, n);
  if (error.length()) return error;
  Horario& h = horarios[i];
  if (minutos && (h.modo & H_PRIORITARIO)) return "Está en 👑 Prioritario y manda su regla. Quítale esa marca antes de ponerle un temporizador";
  h.tOn = on;
  h.tFin = minutos ? ya + minutos * 60UL : 0;
  marcha[i].espera = 0;
  marcha[i].fallos = 0;
  int v = vigiladoDe(botones[n]), q = toca(h, h.tFin);
  if (minutos && (h.modo & H_OBLIGATORIO) && q >= 0 && q != on) aviso = "Ojo: a esa hora su horario obligatorio dice lo contrario y lo cambiará al minuto";
  else if (minutos && !on && v >= 0 && dispositivos[v].siempre && dispositivos[v].activo && q != 0) aviso = "Ojo: está en 🔒 Siempre encendido y volverá al minuto. Quítale esa marca en 👁️ Qué se vigila";
  anadirLog(botones[n].nombre, minutos ? "⏲️ Se " + String(on ? "encenderá" : "apagará") + " dentro de " + duracion(minutos) : String("⏲️ Temporizador quitado"));
  return acabar();
}

String pausarMando(const String& clave, int minutos) {
  int i, n;
  uint8_t cl; uint32_t cod;
  if (!leerClave(clave, cl, cod) || (n = botonDeClave(cl, cod)) < 0) return "Ese botón ha cambiado: recarga la página";
  bool vigilado = false;
  for (int k = 0; k < MAX_DISPOSITIVOS; k++) if (esSuEnchufe(botones[n], dispositivos[k])) { ponerPausa(k, minutos); vigilado = true; }
  if (vigilado) return "";
  uint32_t ya = horaYa();
  if (minutos > 0 && !ya) return "El Watchdog todavía no sabe qué hora es (la coge de internet). Espera un momento";
  String error = preparar(clave, i, n);
  if (error.length()) return error;
  horarios[i].pFin = minutos < 0 ? SIN_FIN : minutos ? ya + minutos * 60UL : 0;
  anadirLog(botones[n].nombre, minutos ? "⏸️ Su horario, en pausa " + duracion(minutos) : String("▶️ Reanudado"));
  return acabar();
}

// Lo que necesitan las páginas de un botón: clave, horario, temporizador y pausa
String horarioJSON(const BotonWeb& b) {
  if (!sePuede(b)) return "";
  uint8_t cl; uint32_t cod;
  claveDe(b, cl, cod);
  String j = ",\"k\":\"" + String(cl) + ":" + String(cod) + "\"";
  int i = buscar(cl, cod), v = vigiladoDe(b);
  uint32_t ya = horaYa();
  long p = 0;
  if (v >= 0) p = !pausaMs[v] || millis() - pausaDesde[v] >= pausaMs[v] ? 0 : pausaMs[v] == PAUSA_SIN_FIN ? -1 : (long)((pausaMs[v] - (millis() - pausaDesde[v])) / 60000UL + 1);
  else if (i >= 0 && horarios[i].pFin) p = horarios[i].pFin == SIN_FIN ? -1 : horarios[i].pFin > ya ? (long)((horarios[i].pFin - ya) / 60 + 1) : 0;
  if (p) j += ",\"p\":" + String(p);
  if (i < 0) return j;
  const Horario& h = horarios[i];
  if (h.modo) j += ",\"h\":[" + String(h.modo) + "," + String(h.de) + "," + String(h.a) + "," + String(h.dias) + "," + String(toca(h, ya)) + "]";
  if (h.tFin) {
    time_t t = h.tFin; struct tm tm; localtime_r(&t, &tm);
    char s[20]; strftime(s, sizeof(s), "%d/%m %H:%M", &tm);
    j += ",\"tf\":\"" + String(s) + "\",\"to\":" + String(h.tOn);
  }
  return j;
}

// Al pulsar un botón a mano: ¿se lo va a cambiar su horario?
String avisoHorario(const BotonWeb& b, bool on) {
  uint8_t cl; uint32_t cod;
  claveDe(b, cl, cod);
  int i = buscar(cl, cod);
  if (i < 0 || horarios[i].pFin || !(horarios[i].modo & H_OBLIGATORIO)) return "";
  int q = toca(horarios[i], horaYa());
  return q < 0 || q == on ? "" : "⏰ Su horario obligatorio lo volverá a " + String(q ? "encender" : "apagar") + " en 1 minuto. Si no quieres, ponlo en pausa";
}
