#include "Mini.h"

// ============================================================
// 📡 ÓRDENES A LOS ENCHUFES, y lo que va a sus horas: ⏰ 🎬 🏖️
// Las mismas reglas que en el Watchdog grande. Repetir una orden ESP-NOW no hace daño: dice
// ENCENDER o APAGAR, no «cambia».
// ============================================================
volatile uint8_t estadoID[256], avisoEnchufe[256];
static volatile uint8_t ackId = 0, ackOn = 0;
static volatile bool    ackLlego = false;

uint32_t horaYa() { time_t t = time(nullptr); return t > 1700000000 ? (uint32_t)t : 0; }

void recibidoESPNOW(const uint8_t* d, int n) {
  if (n != 4) return;
  if (d[0] != 0xAC || d[1] == 0 || d[3] != 0) {                   // una orden de un tablero, la Alexa...
    int32_t v;
    memcpy(&v, d, 4);
    if (v >= 1 && v <= 510) estadoID[(v + 1) / 2] = v % 2 ? EST_ON : EST_OFF;
    return;
  }
  estadoID[d[1]] = d[2] ? EST_ON : EST_OFF;                       // el enchufe confirma
  if (d[1] != ackId) avisoEnchufe[d[1]] = d[2] ? 2 : 1;
  else if (d[2] == ackOn) ackLlego = true;
}

bool ordenESPNOW(int id, bool on, bool* confirma) {
  int32_t v = id * 2 - (on ? 1 : 0);
  bool enviado = false;
  ackLlego = false; ackOn = on; ackId = id;
  for (int ronda = 0; ronda < 3 && !ackLlego; ronda++) {
    for (int c = 0; c < 3; c++) { enviado |= hwRadio((const uint8_t*)&v, 4); delay(8); }
    for (int t = 0; t < 70 && !ackLlego; t++) delay(10);
  }
  *confirma = ackLlego;
  if (!ackLlego && enviado) estadoID[id] = on ? EST_ON : EST_OFF;
  ackId = 0;
  return enviado;
}

// ── A través de los tableros ─────────────────────────────────
static int tableroDe(int s) {
  for (size_t i = 0; i < tableros.size(); i++) if (leidos[s].length() && tableros[i].ip == leidos[s]) return i;
  return -1;
}

static int pedirAUno(int i, const String& ruta, String& quien, String* resp) {
  const Tablero& t = tableros[i];
  String r;
  int cod = hwPide(t.ip, ruta, t.clave, &r, 1500, 8000);
  if (cod == 200 && r.indexOf(T("\"ok\":true")) >= 0) { quien = t.nombre; if (resp) *resp = r; return ENVIO_SI; }
  if (cod < -1) { quien = t.nombre + T(" no ha contestado a tiempo: puede que lo haya hecho o no"); return ENVIO_DUDA; }   // -1 = ni ha conectado
  quien = t.nombre + ": " + (cod < 0 ? (T("no contesta")) : cod == 401 ? (T("contraseña incorrecta")) : T("error ") + String(cod));
  return ENVIO_NO;
}

static int pedirATablero(const String& ruta, String& quien, String* resp) {
  String fallos;
  for (size_t i = 0; i < tableros.size(); i++) {
    if (!tableros[i].activo) continue;
    int r = pedirAUno(i, ruta, quien, resp);
    if (r != ENVIO_NO) return r;
    fallos += (fallos.length() ? "; " : "") + quien;
  }
  quien = fallos.length() ? fallos : (T("no hay ningún tablero"));
  return ENVIO_NO;
}

static int pedirAlLeido(int s, const String& ruta, String& quien) {
  int i = tableroDe(s);
  if (i < 0) { quien = T("su tablero ya no está"); return ENVIO_NO; }
  return pedirAUno(i, ruta, quien, nullptr);
}

static String rutaBoton(int b, bool on) { return T("/botonPon?b=") + String(b) + "&on=" + (on ? "1" : "0"); }

bool espPorTablero(int id, bool on, int suyo, bool todos, bool* confirma, String& quien) {
  bool hecho = false;
  for (int v = 0; v < 4 && !*confirma && (!hecho || todos); v++) {
    int s = (suyo + v) % 4, tab = 0;
    for (const Boton& b : botones) if (b.tab && b.nt == s && b.tipo == BOTON_ESPNOW && b.id == id) { tab = b.tab; break; }
    if (!tab) continue;
    String nombre;
    ackLlego = false; ackOn = on; ackId = id;
    if (pedirAlLeido(s, rutaBoton(tab, on), nombre) != ENVIO_SI) continue;
    for (int t = 0; t < 120 && !ackLlego; t++) delay(10);
    *confirma = ackLlego;
    hecho = true;
    quien = nombre;
  }
  ackId = 0;
  if (hecho && !*confirma) estadoID[id] = on ? EST_ON : EST_OFF;
  return hecho;
}

static bool esRF(uint8_t t) { return t == BOTON_RF || t == BOTON_RF_PROPIO; }

// El mini no tiene emisor: siempre lo emite un tablero, y antes el que tiene ese código en un botón
int enviarRF(uint32_t codigo, String& quien, int quiere, int* boton) {
  String r, ruta = T("/rfCodigo?c=") + String(codigo) + (quiere < 0 ? String() : "&on=" + String(quiere));
  int res = ENVIO_NO;
  for (int s = 0; s < 4 && res == ENVIO_NO; s++) {
    bool lo = false;
    for (const Boton& b : botones) lo |= b.tab && b.nt == s && (b.tipo == BOTON_RF || b.tipo == BOTON_AMBOS) && (b.rfon == codigo || b.rfoff == codigo);
    int t = lo ? tableroDe(s) : -1;
    if (t >= 0) res = pedirAUno(t, ruta, quien, &r);
  }
  if (res == ENVIO_NO) res = pedirATablero(ruta, quien, &r);
  int p = r.indexOf(T("\"b\":"));
  if (boton) *boton = res == ENVIO_SI && p >= 0 ? r.substring(p + 4).toInt() : 0;
  return res;
}

// ── Los botones ──────────────────────────────────────────────
static uint8_t idEsp(const Boton& b) {
  if (b.tipo == BOTON_ESPNOW || b.tipo == BOTON_AMBOS) return b.id;
  return b.tipo == BOTON_TABLERO ? (b.tab ? b.rfoff : b.id) : 0;
}
static uint32_t codRF(const Boton& b) { return esRF(b.tipo) || b.tipo == BOTON_AMBOS ? (b.rfoff ? b.rfoff : b.rfon) : 0; }
static bool mismoMando(const Boton& a, const Boton& b) { return (idEsp(a) && idEsp(a) == idEsp(b)) || (codRF(a) && codRF(a) == codRF(b)); }
static bool sePuede(const Boton& b) {
  return b.tab || b.tipo == BOTON_ESPNOW || b.tipo == BOTON_AMBOS || b.tipo == BOTON_TABLERO || (b.rfon && b.rfoff && b.rfon != b.rfoff) || (b.tipo == BOTON_RF && b.id);
}
static uint8_t estadoBoton(const Boton& b) { return idEsp(b) && (b.tipo != BOTON_TABLERO || b.tab) ? (uint8_t)estadoID[idEsp(b)] : b.estado; }

static int botonDe(uint8_t cl, uint32_t cod) {
  for (size_t i = 0; i < botones.size(); i++) {
    const Boton& b = botones[i];
    uint8_t c; uint32_t k;
    if (b.tipo == BOTON_TABLERO && (!b.tab || !b.rfoff)) { c = 3; k = b.tab ? 1000 + b.nt * 100 + b.tab : b.id; }
    else if (idEsp(b)) { c = 0; k = idEsp(b); }
    else { c = b.tipo == BOTON_IR ? 2 : 1; k = b.rfoff ? b.rfoff : b.rfon; }
    if (c == cl && k == cod && sePuede(b)) return i;
  }
  return -1;
}

static bool esSuEnchufe(const Boton& b, const Aparato& a) {
  if (idEsp(b)) return a.usarESP && a.id == idEsp(b);
  return esRF(b.tipo) && a.usarRF && a.rfoff && b.rfon && b.rfoff && b.rfon != b.rfoff && a.rfoff == b.rfoff;
}

static int porSuTablero(const Boton& b, bool on, String& quien) {
  int r = pedirAlLeido(b.nt, rutaBoton(b.tab, on), quien);
  String fallos = quien;
  uint8_t visto = 1 << b.nt;
  for (const Boton& o : botones) {
    if (r != ENVIO_NO) return r;
    if (!o.tab || (visto >> o.nt & 1) || !mismoMando(o, b) || o.tipo == BOTON_ESPNOW) continue;
    visto |= 1 << o.nt;
    r = pedirAlLeido(o.nt, rutaBoton(o.tab, on), quien);
    fallos += "; " + quien;
  }
  if (r == ENVIO_NO) quien = fallos;
  return r;
}

// "" = mandado; si no, por qué no
static String pulsar(Boton& b, bool on, bool* conf, const String& origen) {
  *conf = false;
  for (const Aparato& a : aparatos) if (esSuEnchufe(b, a) && a.esperando) return T("se está reiniciando");
  // Primero se apunta y luego se corta: así la vigilancia no se adelanta
  std::vector<bool> antes;
  auto alimenta = [&](const Aparato& a) { return esRF(b.tipo) ? on : on == a.estadoESP; };
  for (Aparato& a : aparatos) { antes.push_back(a.adrede); if (esSuEnchufe(b, a) && !alimenta(a)) ponerAdrede(a, true); }

  int r = ENVIO_NO;
  String quien, otro;
  uint32_t cod = on ? (b.rfon ? b.rfon : b.rfoff) : (b.rfoff ? b.rfoff : b.rfon);
  if (b.tipo == BOTON_ESPNOW) {                                   // el de un tablero lo manda su tablero, que está cerca
    if (b.tab && espPorTablero(b.id, on, b.nt, false, conf, otro)) r = ENVIO_SI;
    if (r == ENVIO_NO) {
      quien = T("la radio no ha podido");
      if (ordenESPNOW(b.id, on, conf)) r = ENVIO_SI;
      if (!b.tab && !*conf && espPorTablero(b.id, on, 0, false, conf, otro)) r = ENVIO_SI;
    }
  } else if (b.tab) {
    r = porSuTablero(b, on, quien);
    if (r == ENVIO_NO && b.tipo == BOTON_AMBOS && ordenESPNOW(b.id, on, conf)) r = ENVIO_SI;
  } else if (b.tipo == BOTON_AMBOS) {
    int boton = 0;
    r = enviarRF(cod, quien, on, &boton);
    if (!boton && ordenESPNOW(b.id, on, conf)) r = ENVIO_SI;
  } else if (b.tipo == BOTON_TABLERO) r = pedirATablero(rutaBoton(b.id, on), quien, nullptr);
  else if (b.tipo == BOTON_IR) quien = T("el mini no tiene emisor de infrarrojos");
  else { int boton; r = enviarRF(cod, quien, on, &boton); }

  size_t i = 0;
  for (Aparato& a : aparatos) { if (esSuEnchufe(b, a)) { if (r == ENVIO_NO && !alimenta(a) && !antes[i]) ponerAdrede(a, false); else if (r == ENVIO_SI && alimenta(a)) ponerAdrede(a, false); } i++; }
  if (r != ENVIO_SI) { b.estado = EST_NOSE; anotar(T("🎛️ ") + nombreBoton(b) + T(": orden sin hacer, ") + quien); return quien; }
  uint8_t e = on ? EST_ON : EST_OFF;
  if (idEsp(b) && b.tipo != BOTON_ESPNOW && (b.tipo != BOTON_TABLERO || b.tab)) estadoID[idEsp(b)] = e;
  for (Boton& o : botones) if (mismoMando(o, b)) o.estado = e;
  b.estado = e;
  anotar(T("🎛️ ") + nombreBoton(b) + (on ? T(": encendido ") : T(": apagado ")) + origen + (*conf ? T(" (confirmado)") : ""));
  return "";
}

// ── ⏰ Horarios ───────────────────────────────────────────────
static int toca(const Horario& h, uint32_t ya) {
  if (!(h.modo & H_HAY) || !ya) return -1;
  time_t t = ya;
  struct tm tm;
  localtime_r(&t, &tm);
  int m = tm.tm_hour * 60 + tm.tm_min, hoy = (tm.tm_wday + 6) % 7, ayer = (hoy + 6) % 7;
  bool eshoy = h.dias >> hoy & 1, esayer = h.dias >> ayer & 1;
  bool dentro = h.de < h.a ? eshoy && m >= h.de && m < h.a : (eshoy && m >= h.de) || (esayer && m < h.a);
  bool on = !(h.modo & H_APAGADO);
  return dentro ? on : h.modo & H_RESTO_LIBRE ? -1 : !on;
}

static bool ordenar(Horario& h, Boton& b, bool on, const String& origen) {
  if (h.espera && millis() - h.intento < h.espera) return false;
  bool conf = false;
  String error = pulsar(b, on, &conf, origen);
  h.intento = millis();
  h.desde = 0;
  h.visto = true;
  if (error.length()) {                                           // a 1, 2, 4... 32 minutos
    h.espera = 60000UL << min((int)h.fallos, 5);
    if (h.fallos < 200) h.fallos++;
    if (h.fallos == 3) avisar(T("⏰ No consigo ") + String(on ? T("encender") : T("apagar")) + " «" + nombreBoton(b) + "»: " + error);
    return false;
  }
  h.fallos = 0;
  h.espera = 0;
  h.repetir = b.tipo == BOTON_ESPNOW && !conf ? (h.repetir ? h.repetir - 1 : 2) : 0;
  return true;
}

static bool deVacaciones(const Horario& h);
static bool pausado(const Boton& b) { for (const Aparato& a : aparatos) if (esSuEnchufe(b, a) && enPausa(a)) return true; return todoEnPausa(); }

static bool unHorario(uint32_t ya) {                              // true = ha mandado una orden
  std::vector<uint8_t> ahora(aparatos.size(), EXIGE_NADA);
  bool mandado = false;
  for (Horario& h : horarios) {
    int n = botonDe(h.cl, h.cod), q = toca(h, ya);
    if (n < 0) continue;
    Boton& b = botones[n];
    if (deVacaciones(h)) { h.hecho = 2; h.desde = 0; continue; }
    bool ocupado = false, tarea = false;
    for (const Aparato& a : aparatos) if (esSuEnchufe(b, a)) { ocupado |= a.esperando; tarea |= a.adrede && a.siempre && a.exige != EXIGE_APAGADO; }
    if (pausado(b) || ocupado || mandado) { if (!mandado) h.desde = 0; }
    else if (q < 0) { h.hecho = 2; h.desde = 0; }
    else if (h.hecho != q) {
      if (!h.espera || millis() - h.intento >= h.espera) { mandado = true; h.corregido = h.repetir = 0; if (ordenar(h, b, q, T("por su horario"))) h.hecho = q; }
    } else if (h.repetir && millis() - h.intento >= 60000UL) {
      if ((estadoBoton(b) == EST_ON) == (q > 0)) { mandado = true; ordenar(h, b, q, T("por su horario (repetido)")); }
      else h.repetir = 0;
    } else if (h.modo & H_OBLIGATORIO) {                          // 🔒 ¿lo ha cambiado alguien?
      uint8_t e = estadoBoton(b);
      bool mal = e == EST_NOSE ? !h.visto : (e == EST_ON) != (q > 0);
      if (e != EST_NOSE) h.visto = true;
      if (!mal || tarea) { h.desde = 0; if (h.corregido && millis() - h.bien > 600000UL) h.corregido = 0; }
      else if (!h.desde) h.desde = ahoraMs();
      else if (millis() - h.desde >= (h.corregido < 5 ? ESPERA_SIEMPRE_MS : 1800000UL) && (!h.espera || millis() - h.intento >= h.espera)) {
        mandado = true;
        if (ordenar(h, b, q, T("por su horario: lo habían cambiado"))) { h.bien = millis(); if (h.corregido < 5) h.corregido++; }
      }
    }
    if (q >= 0) for (size_t k = 0; k < aparatos.size(); k++) if (esSuEnchufe(b, aparatos[k])) {
      bool corriente = esRF(b.tipo) ? q : (q > 0) == aparatos[k].estadoESP;
      ahora[k] = !corriente || h.hecho != q ? EXIGE_APAGADO : h.modo & H_OBLIGATORIO ? EXIGE_ENCENDIDO : EXIGE_NADA;
    }
  }
  for (size_t k = 0; k < aparatos.size(); k++) aparatos[k].exige = ahora[k];
  return mandado;
}

// ── 🎬 Escenas con hora ──────────────────────────────────────
static int      cual = -1, paso = 0;
static uint32_t tomado = 0;

static bool unaEscena(uint32_t ya) {
  if (cual >= 0) {
    const Escena& e = escenas[cual];
    if (paso >= e.n) { cual = -1; return false; }
    const Accion& a = acciones[e.ini + paso++];
    int n = botonDe(a.cl, a.cod);
    bool conf;
    if (n >= 0) pulsar(botones[n], a.on, &conf, T("por la escena «") + e.nombre + "»");
    return true;
  }
  if (todoEnPausa()) return false;
  time_t t = ya;
  struct tm tm;
  localtime_r(&t, &tm);
  int m = tm.tm_hour * 60 + tm.tm_min, hoy = (tm.tm_wday + 6) % 7;
  for (size_t i = 0; i < escenas.size(); i++) {
    Escena& e = escenas[i];
    int hace = (m - e.hora + 1440) % 1440, dia = m >= e.hora ? hoy : (hoy + 6) % 7;
    uint32_t tocaba = ya - tm.tm_sec - hace * 60UL;
    if (tocaba <= tomado || hace >= (ya - tomado < 1800UL ? 30 : 5)) continue;
    if (!(e.dias >> dia & 1) || (e.hecha && ya - e.hecha < 43200UL)) continue;
    e.hecha = ya;
    cual = i; paso = 0;
    anotar("🎬 " + e.nombre + T(", a su hora"));
    return true;
  }
  return false;
}

// ── 🏖️ Vacaciones: las horas salen de la misma cuenta que en el grande, así que son las mismas ──
static bool enMarcha(uint32_t ya) { return vacaCab[0] && !(vacaCab[3] && ya >= vacaCab[3]); }
static bool deVacaciones(const Horario& h) {
  if (!enMarcha(horaYa())) return false;
  for (const LuzVaca& l : vaca) if (l.cl == h.cl && l.cod == h.cod) return true;
  return false;
}
static uint32_t azarFijo(const LuzVaca& l, uint32_t dia, uint32_t que) {
  uint32_t h = (uint32_t)vacaCab[2] ^ 2166136261UL;
  for (uint32_t x : {(uint32_t)l.cl, l.cod, dia, que}) for (int k = 0; k < 4; k++) { h = (h ^ (x >> (8 * k) & 255)) * 16777619UL; h ^= h >> 15; }
  return h;
}
static bool horasDe(const LuzVaca& l, int k, uint32_t dia, int& on, int& off) {
  int mueve = vacaCab[1], v = 2 * mueve + 1, de = l.t[k][0], a = l.t[k][1];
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
static bool unaLuz(uint32_t ya) {
  if (!vacaCab[0] || todoEnPausa()) return false;
  bool sigue = enMarcha(ya);
  uint32_t dia, ayer; int m, x, on, off;
  hoyEs(ya, dia, m);
  hoyEs(ya - m * 60UL - 7200UL, ayer, x);
  for (LuzVaca& l : vaca) {
    int q = 0, n = botonDe(l.cl, l.cod);
    if (!sigue && l.hecho != 1) continue;                         // se han acabado: solo apagar las que yo haya encendido
    for (int k = 0; k < l.n && sigue; k++) if ((horasDe(l, k, dia, on, off) && m >= on && m < off) || (horasDe(l, k, ayer, on, off) && m + 1440 < off)) q = 1;
    bool hay = l.hecho != q ? !l.fallos || millis() - l.intento > 60000UL << min((int)l.fallos, 5) : l.repetir && millis() - l.intento > 60000UL;
    if (n < 0 || !hay) continue;
    bool conf = false;
    String error = pulsar(botones[n], q, &conf, T("por el modo vacaciones"));
    l.intento = millis();
    if (error.length()) { if (l.fallos < 200) l.fallos++; return true; }
    l.fallos = 0;
    l.repetir = conf || botones[n].tipo != BOTON_ESPNOW ? 0 : l.hecho != q ? 2 : l.repetir - 1;
    l.hecho = q;
    return true;
  }
  return false;
}

// Al tomar el mando: solo le toca lo que haya cambiado desde que el principal calló
void horasTomar(uint32_t desde) {
  tomado = desde;
  cual = -1;
  for (Horario& h : horarios) {
    int q = toca(h, desde);
    h.hecho = q < 0 ? 2 : q;
    h.fallos = h.repetir = h.corregido = 0;
    h.visto = false;
    h.intento = h.espera = h.desde = h.bien = 0;
  }
  for (Aparato& a : aparatos) a.exige = EXIGE_NADA;
  for (LuzVaca& l : vaca) { l.hecho = -1; l.fallos = l.repetir = 0; }
}

// En loop(): una orden como mucho cada segundo
void atenderHoras() {
  static unsigned long ultima = 0;
  uint32_t ya = horaYa();
  if (!mando || !ya || !hwRed() || millis() - ultima < 1000) return;
  if (!tomado) tomado = ya;
  if (!unHorario(ya) && !unaEscena(ya)) unaLuz(ya);
  ultima = millis();
}
