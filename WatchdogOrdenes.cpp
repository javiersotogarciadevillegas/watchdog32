#include "WatchdogWeb.h"
#include <NetworkClientSecure.h>
#include <Preferences.h>

// ============================================================
// 📱 ENTENDER LO QUE SE PIDE, Y MANDAR DESDE TELEGRAM
// (la app de voz y la casilla del Panel usan lo mismo: cumplirOrden)
// Se le escribe al bot «apaga salón» o «estado» y contesta. Solo hace caso al Chat ID de
// ⚙️ Config. La tarea «avisos» lee los mensajes; lo que piden se hace en loop(), que es de
// donde salen todas las órdenes a los enchufes.
// Un mensaje de hace más de 2 minutos no se cumple: si el Watchdog estaba apagado, no va a
// apagar ahora algo que se pidió anoche.
// ============================================================
#define TAM_MENSAJE   6144
#define VIEJO_S       120
#define PAUSA_NORMAL  60            // minutos, si no se dice cuánto

bool cfgTgMando = false;
const char* mandoEstado = "todavía no ha mirado";
static QueueHandle_t pedidos = NULL;
static int64_t ultimoId = 0;        // el último mensaje leído (se recuerda al reiniciar)

static uint32_t horaYa() { time_t t = time(nullptr); return t > 1700000000 ? (uint32_t)t : 0; }

// ── JSON: el valor de una clave del primer nivel de un objeto ─
// Se recorre de verdad (nada de buscar el texto): así nadie puede colar un «chat» falso
// escribiéndolo dentro de su mensaje. Devuelve "" si no está o si viene cortado.
static const char* finValor(const char* p, const char* fin) {
  int nivel = 0;
  bool dentro = false;
  for (; p < fin; p++) {
    if (dentro) { if (*p == '\\') p++; else if (*p == '"') { dentro = false; if (!nivel) return p + 1; } continue; }
    if (*p == '"') dentro = true;
    else if (*p == '{' || *p == '[') nivel++;
    else if (*p == '}' || *p == ']') { if (!nivel) return p; if (!--nivel) return p + 1; }
    else if (*p == ',' && !nivel) return p;
  }
  return nullptr;
}

struct Trozo { const char* p = nullptr; const char* fin = nullptr; };
static Trozo campo(Trozo o, const char* clave) {
  Trozo r;
  if (!o.p || o.p >= o.fin || *o.p != '{') return r;
  const char* p = o.p + 1;
  size_t n = strlen(clave);
  while (p < o.fin && *p == '"') {
    const char* k = p + 1;
    const char* fk = finValor(p, o.fin);
    if (!fk || fk >= o.fin || *fk != ':') return r;
    const char* fv = finValor(fk + 1, o.fin);
    if ((size_t)(fk - 1 - k) == n && !memcmp(k, clave, n)) { if (fv) { r.p = fk + 1; r.fin = fv; } return r; }
    if (!fv || fv >= o.fin || *fv != ',') return r;
    p = fv + 1;
  }
  return r;
}
static int64_t entero(Trozo t) { return t.p ? strtoll(t.p, nullptr, 10) : 0; }

static void letra(String& s, uint32_t c) {
  char b[5] = "";
  if (c < 0x80) b[0] = c;
  else if (c < 0x800) { b[0] = 0xC0 | c >> 6; b[1] = 0x80 | (c & 63); }
  else if (c < 0x10000) { b[0] = 0xE0 | c >> 12; b[1] = 0x80 | (c >> 6 & 63); b[2] = 0x80 | (c & 63); }
  else { b[0] = 0xF0 | c >> 18; b[1] = 0x80 | (c >> 12 & 63); b[2] = 0x80 | (c >> 6 & 63); b[3] = 0x80 | (c & 63); }
  s += b;
}

static String cadena(Trozo t, size_t max) {
  String s;
  if (!t.p || *t.p != '"') return s;
  for (const char* p = t.p + 1; p < t.fin - 1 && s.length() < max; p++) {
    if (*p != '\\') { s += *p; continue; }
    if (++p >= t.fin - 1) break;
    if (*p == 'n' || *p == 't' || *p == 'r') s += ' ';
    else if (*p == 'u' && p + 4 < t.fin) {
      char h[5] = {p[1], p[2], p[3], p[4], 0};
      uint32_t c = strtoul(h, nullptr, 16);
      p += 4;
      if (c >= 0xD800 && c < 0xDC00 && p + 6 < t.fin && p[1] == '\\' && p[2] == 'u') {
        char g[5] = {p[3], p[4], p[5], p[6], 0};
        c = 0x10000 + ((c - 0xD800) << 10) + ((strtoul(g, nullptr, 16) - 0xDC00) & 0x3FF);
        p += 6;
      }
      if (c) letra(s, c);
    } else s += *p;
  }
  return s;
}

// Lo que contesta Telegram (un mensaje como mucho). Devuelve el texto si hay que cumplirlo
String leerMensaje(const char* json, size_t n, uint32_t ya, int64_t& id) {
  Trozo todo{json, json + n};
  id = 0;
  const char* p = strstr(json, "\"result\":[");
  if (!p || p > json + 40) return "";
  Trozo uno{p + 10, todo.fin};
  if (*uno.p != '{') return "";
  id = entero(campo(uno, "update_id"));           // va el primero: se sabe aunque el mensaje no quepa entero
  Trozo m = campo(uno, "message");
  if (!m.p) return "";
  String chat = String((long long)entero(campo(campo(m, "chat"), "id")));
  if (chat == "0" || chat != cfgTgChat) {
    static unsigned long dicho = 0;
    if (!dicho || millis() - dicho > 3600000UL) { dicho = millis() | 1; anadirLog("SISTEMA", "✈️ Alguien que no eres tú ha escrito al bot. No se le hace caso"); }
    return "";
  }
  int64_t hora = entero(campo(m, "date"));
  if (hora + VIEJO_S < (int64_t)ya) return "";
  return cadena(campo(m, "text"), 200);
}

// ── Entender lo que se pide ──────────────────────────────────
// Minúsculas, sin tildes ni signos, y separando letras de números: «B9-Lámpara» → «b 9 lampara»
static String llano(const String& s) {
  String r;
  int antes = 0;                                  // 0 espacio, 1 letra, 2 número
  for (size_t i = 0; i < s.length(); i++) {
    uint8_t c = s[i];
    char x = 0;
    if (c < 0x80) x = isalnum(c) ? tolower(c) : ' ';
    else if (c == 0xC3 && i + 1 < s.length()) {
      uint8_t d = (uint8_t)s[++i] | 0x20;
      x = d >= 0xA0 && d <= 0xA5 ? 'a' : d == 0xA7 ? 'c' : d >= 0xA8 && d <= 0xAB ? 'e' : d >= 0xAC && d <= 0xAF ? 'i' : d == 0xB1 ? 'n' : d >= 0xB2 && d <= 0xB6 ? 'o' : d >= 0xB9 && d <= 0xBC ? 'u' : ' ';
    } else { while (i + 1 < s.length() && ((uint8_t)s[i + 1] & 0xC0) == 0x80) i++; x = ' '; }
    int clase = x == ' ' ? 0 : isdigit((uint8_t)x) ? 2 : 1;
    if (r.length() && r[r.length() - 1] != ' ' && clase != antes) r += ' ';
    if (clase) r += x;
    antes = clase;
  }
  r.trim();
  return r;
}

static String palabra(String& s) {
  int p = s.indexOf(' ');
  String w = p < 0 ? s : s.substring(0, p);
  s = p < 0 ? String() : s.substring(p + 1);
  s.trim();
  return w;
}

static bool vacia(const String& w) {
  for (const char* x : {"el", "la", "los", "las", "de", "del", "al", "un", "una", "mi", "por", "favor", "porfa", "me", "lo", "que", "esta", "como", "ya", "durante", "en"}) if (w == x) return true;
  return false;
}

// ¿Están todas las palabras pedidas en el nombre? Los números, exactos: «10» no es «101»
static bool encaja(String pide, const String& nombre) {
  bool alguna = false;
  while (pide.length()) {
    String w = palabra(pide), n = nombre;
    if (vacia(w)) continue;
    bool esta = false;
    while (n.length() && !esta) { String x = palabra(n); esta = x == w || (w.length() >= 3 && !isdigit((uint8_t)w[0]) && x.startsWith(w)); }
    if (!esta) return false;
    alguna = true;
  }
  return alguna;
}

// ── Números dichos con letras ────────────────────────────────
static int numeroDe(const String& w) {
  static const char* U[] = {"cero", "uno", "dos", "tres", "cuatro", "cinco", "seis", "siete", "ocho", "nueve", "diez", "once", "doce", "trece", "catorce", "quince", "dieciseis", "diecisiete", "dieciocho", "diecinueve", "veinte", "veintiuno", "veintidos", "veintitres", "veinticuatro", "veinticinco", "veintiseis", "veintisiete", "veintiocho", "veintinueve"};
  static const char* D[] = {"treinta", "cuarenta", "cincuenta", "sesenta", "setenta", "ochenta", "noventa"};
  for (int i = 0; i < 30; i++) if (w == U[i]) return i;
  for (int i = 0; i < 7; i++) if (w == D[i]) return 30 + i * 10;
  return -1;
}
// «lampara treinta y dos» → «lampara 32»
static String conCifras(String s) {
  String r;
  while (s.length()) {
    String w = palabra(s);
    int n = numeroDe(w);
    if (n >= 30 && s.startsWith("y ")) {
      String q = s.substring(2), u = palabra(q);
      int k = numeroDe(u);
      if (k > 0 && k < 10) { n += k; s = q; }
    }
    r += (r.length() ? " " : "") + (n < 0 ? w : String(n));
  }
  return r;
}
// Junto a un número: la palabra «boton», o una B mal oída
static bool esBoton(const String& w) { return w == "boton" || w == "numero"; }
static bool esBe(const String& w) { return w == "be" || w == "ve" || w == "uve"; }
static bool soloCifras(const String& w) { return w.length() && strspn(w.c_str(), "0123456789") == w.length(); }
// Cambia lo que va delante de un número («boton 15») por otra cosa («b 15», o nada)
static String delante(String s, bool (*es)(const String&), const char* por) {
  String r;
  while (s.length()) {
    String w = palabra(s);
    int e = s.indexOf(' ');
    if (es(w) && soloCifras(e < 0 ? s : s.substring(0, e))) w = por;
    if (w.length()) r += (r.length() ? " " : "") + w;
  }
  return r;
}

static String limpio(String s) { String r; while (s.length()) { String w = palabra(s); if (!vacia(w)) r += (r.length() ? " " : "") + w; } return r; }

struct Cosa { int ap, bot; };                     // aparato y botón (-1 = no tiene)
#define MAX_PARECIDOS 8

static String nombreDe(const Cosa& c) {
  if (c.ap >= 0) return dispositivos[c.ap].nombre.length() ? dispositivos[c.ap].nombre : dispositivos[c.ap].ip;
  return botones[c.bot].nombre;
}

// Si hay varios, se apunta lo que se pidió y basta con contestar el número
static struct { String orden; Cosa v[MAX_PARECIDOS]; int n; unsigned long t; int canal; } duda = {};
static String ordenActual;
static int canal = CANAL_TG;                      // por dónde ha llegado la que se está haciendo
static const char* const DESDE[] = {"desde Telegram", "desde la app de voz", "desde el Panel, escrito"};
static const char* const PEDIDO[] = {"pedido por Telegram", "pedido con la app de voz", "pedido desde el Panel"};
static const char* const PEDIDA[] = {"pedida por Telegram", "pedida con la app de voz", "pedida desde el Panel"};
static const Cosa* elegida = nullptr;

// De qué se habla. Si hay duda no se toca nada: se dice cuáles se parecen
static bool cual(const String& pide, Cosa& c, String& error, bool soloAparatos = false) {
  if (elegida) { c = *elegida; elegida = nullptr; return true; }
  Cosa v[MAX_PARECIDOS];
  int n = 0, exactos = 0, unExacto = 0;
  const String dicho = limpio(pide);
  String p = dicho;
  if (p.length() == 0) { error = canal == CANAL_TG ? "¿Cuál? Escribe también el nombre. Con /lista los ves todos" : "¿Cuál? Di también el nombre. Con «lista» los ves todos"; return false; }
  auto mete = [&](int ap, int bot, bool exacto) {
    for (int k = 0; k < min(n, MAX_PARECIDOS); k++) if ((ap >= 0 && v[k].ap == ap) || (bot >= 0 && v[k].bot >= 0 && claveBoton(botones[v[k].bot]) == claveBoton(botones[bot]) && (ap < 0 || v[k].ap < 0))) { if (exacto && !exactos) { exactos = 1; unExacto = k; } return; }
    if (n < MAX_PARECIDOS) { v[n] = {ap, bot}; if (exacto) { exactos++; unExacto = n; } }
    n++;
  };
  // Primero tal cual. Si no hay nada así: «quince» es 15, «boton 15» y «ve 15» son B15, y
  // si no, lo que lleve un 15 en el nombre
  const String cifras = conCifras(dicho), intento[] = {dicho, cifras, delante(delante(cifras, esBoton, "b"), esBe, "b"), delante(cifras, esBoton, "")};
  bool boton = intento[3] != cifras;
  for (int q = 0; q < 4 && !n; q++) {
    if (q == 3 && boton && !soloAparatos && soloCifras(intento[3])) {   // el que ocupa ese sitio en un tablero, aunque no lleve el número en el nombre
      int t = intento[3].toInt();
      for (int vez = 0; vez < 2 && !n; vez++) for (int k = 0; k < numBotones; k++) if (t && botones[k].tab == t && deFabrica(botones[k]) == (vez == 1)) mete(aparatoDeBoton(botones[k]), k, false);
      if (n) break;
    }
    if (q && intento[q] == intento[q - 1]) continue;
    p = intento[q];
    bool numero = p.length() <= 3 && soloCifras(p) && !boton;
    for (int vez = numero ? 0 : 1; vez < 2 && !n; vez++) {        // un número solo: primero, el final de la IP
      for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
        const Dispositivo& d = dispositivos[i];
        if (d.nombre.length() + d.ip.length() == 0) continue;
        String nom = limpio(llano(d.nombre));
        if (vez ? encaja(p, nom) : d.ip.endsWith("." + p)) mete(i, botonDeAparato(d), nom == p);
      }
      if (vez && !soloAparatos) for (int k = 0; k < numBotones; k++) {
        if (deFabrica(botones[k])) continue;
        String nom = limpio(llano(botones[k].nombre));
        if (encaja(p, nom)) mete(aparatoDeBoton(botones[k]), k, nom == p);
      }
    }
  }
  if (n == 1 || exactos == 1) { c = v[n == 1 ? 0 : unExacto]; return true; }
  if (!n) { error = "No encuentro «" + pide + (canal == CANAL_TG ? "». Con /lista ves los nombres" : "». Con «lista» ves los nombres"); return false; }
  error = "Hay varios que se parecen. Contéstame con el número:";
  duda.orden = ordenActual;
  duda.n = min(n, MAX_PARECIDOS);
  duda.t = millis();
  duda.canal = canal;
  memcpy(duda.v, v, sizeof(v));
  for (int k = 0; k < duda.n; k++) {
    String nom = nombreDe(v[k]);
    for (int q = 0; q < duda.n; q++) if (q != k && v[k].bot >= 0 && v[q].bot >= 0 && llano(nombreDe(v[q])) == llano(nom)) {   // se llaman igual: decir en qué se distinguen
      const BotonWeb& b = botones[v[k].bot];
      if (b.tab && botones[v[q].bot].tab && b.nt != botones[v[q].bot].nt) nom += " (" + nombreLeido(b.nt) + ")";
      else nom += idEsp(b) ? " (enchufe " + String(idEsp(b)) + ")" : esRF(b.tipo) ? String(" (radiofrecuencia)") : String(" (otro)");
      break;
    }
    error += "\n" + String(k + 1) + ". " + nom;
  }
  if (n > MAX_PARECIDOS) error += "\n… y " + String(n - MAX_PARECIDOS) + " más";
  return false;
}

// «salon 2 h» → «salon» y 120. Quita del texto el tiempo
static int tiempo(String& s, int si_no) {
  if (s.endsWith("media hora")) { s = s.substring(0, s.length() - 10); s.trim(); return 30; }
  int u = s.lastIndexOf(' ');
  if (u < 0) return si_no;
  String uni = s.substring(u + 1), resto = s.substring(0, u);
  int por = uni == "h" || uni == "hora" || uni == "horas" ? 60 : uni == "min" || uni == "m" || uni == "minuto" || uni == "minutos" ? 1 : uni == "dia" || uni == "dias" ? 1440 : 0;
  if (!por) return si_no;
  int q = resto.lastIndexOf(' ');
  String num = resto.substring(q + 1);
  long n = num == "un" || num == "una" ? 1 : conCifras(num).toInt();
  if (n <= 0 || n > MAX_PAUSA_MIN) return si_no;
  s = q < 0 ? String() : resto.substring(0, q);
  return min(n * por, (long)MAX_PAUSA_MIN);
}

// ── Lo que contesta ──────────────────────────────────────────
static bool encendidoYa(uint8_t e) { return e == EST_ON || e == EST_ON_CONF; }

static String comoEsta(int i) {
  const Dispositivo& d = dispositivos[i];
  if (d.ip.length() == 0) {
    int n = botonDeAparato(d);
    uint8_t e = n >= 0 ? estadoBoton(botones[n]) : (uint8_t)EST_NOSE;
    return e == EST_NOSE ? "❔ no se sabe si está encendido" : encendidoYa(e) ? "🔵 encendido" : "⚪ apagado";
  }
  if (esperandoReencender[i]) return "🔄 reiniciándose";
  if (apagadoAdrede[i]) return vuelveSolo(i) ? "🔒 lo han apagado, vuelve en un minuto" : "🎛️ apagado a propósito";
  if (enGracia[i]) return "⏳ arrancando";
  if (!d.activo) return "👁️ no se vigila";
  if (enPausa(i)) return "⏸️ en pausa";
  String s = saludAviso(i);
  return ultimoResultado[i] == R_VIVO ? (s.length() ? "🩺 funciona, pero " + s : String("✅ funciona")) : ultimoResultado[i] == R_A_MEDIAS ? "⚠️ responde a medias" : ultimoResultado[i] == R_MUERTO ? "❌ no responde" : "🔎 sin comprobar todavía";
}

static String estadoTodo() {
  String malos, t;
  int bien = 0;
  for (int k = 0; k < MAX_ORDEN; k++) {
    int i = ordenVista[k];
    if (i >= MAX_DISPOSITIVOS || dispositivos[i].ip.length() == 0 || !dispositivos[i].activo) continue;
    String c = comoEsta(i);
    if (c.startsWith("✅")) bien++;
    else malos += "\n• " + nombreDe({i, -1}) + ": " + c;
  }
  t = malos.length() ? "👀 Para mirar:" + malos + "\n\n" : String();
  t += "✅ Funcionando bien: " + String(bien);
  if (vacacionesActivas()) t += "\n🏖️ El modo vacaciones está puesto";
  if (todoEnPausa()) t += "\n⏸️ La vigilancia está en pausa";
  if (estadoRed != RED_BIEN) t += "\n🌐 La red está fallando";
  if (perif.temp && tempValida) t += "\n🌡️ " + String(tempC, 1) + " °C, " + String(tempH, 0) + " % de humedad";
  return t + "\n🐕 Encendido desde hace " + formatUptime(millis());
}

static String listar(bool soloEncendidos) {
  String t;
  int mas = 0;
  auto pon = [&](const String& x) { if (t.length() < 3300) t += "\n• " + x; else mas++; };
  for (int k = 0; k < MAX_ORDEN; k++) {
    int i = ordenVista[k];
    if (i >= MAX_DISPOSITIVOS || dispositivos[i].nombre.length() + dispositivos[i].ip.length() == 0) continue;
    int n = botonDeAparato(dispositivos[i]);
    if (soloEncendidos && (dispositivos[i].ip.length() || n < 0 || !encendidoYa(estadoBoton(botones[n])))) continue;
    pon(nombreDe({i, -1}));
  }
  for (int n = 0; n < numBotones; n++) {
    if (deFabrica(botones[n]) || aparatoDeBoton(botones[n]) >= 0 || (soloEncendidos && !encendidoYa(estadoBoton(botones[n])))) continue;
    bool visto = false;                           // el mismo enchufe, en otro tablero
    for (int m = 0; m < n && !visto; m++) visto = !deFabrica(botones[m]) && botones[m].nombre == botones[n].nombre && claveBoton(botones[m]) == claveBoton(botones[n]);
    if (!visto) pon(botones[n].nombre);
  }
  if (mas) t += "\n… y " + String(mas) + " más";
  if (soloEncendidos) return t.length() ? "🔵 Encendido ahora (sin contar lo que se vigila):" + t : String("⚪ No me consta nada encendido, aparte de lo que se vigila");
  return t.length() ? "📋 Lo que puedo manejar:" + t : String("Todavía no hay nada apuntado");
}

static String ayuda() {
  if (canal != CANAL_TG) return "Puedes decir, por ejemplo:\n• apaga lámpara salón\n• enciende el botón 15\n• estado\n• qué hay encendido\n• reinicia el 101 (el final de su IP)\n• pausa el 101 dos horas\n• el nombre de una escena";
  return "🐕 Puedes escribirme:\n"
         "/estado – cómo está todo\n"
         "/encendidos – qué hay encendido\n"
         "/lista – los nombres\n"
         "/parte – el resumen del día\n\n"
         "Y también:\n"
         "• estado salón\n"
         "• enciende lámpara / apaga lámpara\n"
         "• reinicia 101 (el final de su IP)\n"
         "• pausa 101 2 h / reanuda 101\n"
         "• pausa todo 1 h / reanuda todo\n"
         "• vacaciones sí / vacaciones 10 días / vacaciones no\n"
         "• el nombre de una escena (/escenas)\n\n"
         "No hace falta el nombre entero ni las tildes.";
}

static struct { int ap; unsigned long t; } vuelta = {-1, 0};   // al que se ha pedido reiniciar, para decir si vuelve

static String enchufar(const String& pide, bool on) {
  Cosa c;
  String error, aviso;
  if (!cual(pide, c, error)) return error;
  if (c.bot < 0) return "«" + nombreDe(c) + "» no tiene enchufe apuntado";
  const BotonWeb b = botones[c.bot];
  bool conf = false;                             // enciende o apaga el ENCHUFE, igual que el tablero y 🎛️ Botones
  origenOrden = DESDE[canal];
  error = pulsarBoton(c.bot, on, &conf, aviso);
  origenOrden = "desde los botones";
  if (error.length()) return "❌ " + nombreDe(c) + ": " + error;
  if (!seSabeComoQueda(b)) return "📤 " + nombreDe(c) + ": orden mandada. Su mando solo tiene un código que cambia de encendido a apagado, así que no sé cómo ha quedado";
  String t = (on ? "🟢 " : "⚪ ") + nombreDe(c) + (on ? ": encendido" : ": apagado");
  if (conf) t += " ✅ (lo confirma el enchufe)";
  return aviso.length() ? t + "\n" + aviso : t;
}

static String reiniciar(const String& pide) {
  Cosa c;
  String error;
  if (!cual(pide, c, error, true)) return error;
  const Dispositivo& d = dispositivos[c.ap];
  if (d.ip.length() == 0) return "«" + d.nombre + "» no tiene IP: solo se puede encender o apagar";
  if (!d.usarESPNOW && !(d.usarRF && d.codigoRF)) return "«" + d.nombre + "» no tiene enchufe apuntado: no lo puedo reiniciar";
  if (esperandoReencender[c.ap] || pedirReinicio[c.ap]) return "«" + d.nombre + "» ya se está reiniciando";
  reinicioDe[c.ap] = PEDIDO[canal];
  pedirReinicio[c.ap] = true;
  if (canal != CANAL_TG) return "🔄 Reiniciando " + nombreDe(c) + ". Tarda un par de minutos. Luego pregúntame: estado " + nombreDe(c);
  vuelta = {c.ap, millis()};
  return "🔄 Reiniciando " + nombreDe(c) + ". Te digo si vuelve";
}

static String pausar(String pide, bool pausa) {
  int m = pausa ? tiempo(pide, PAUSA_NORMAL) : 0;
  String p = limpio(pide);
  if (p.length() == 0 || p == "todo" || p == "todos" || p == "vigilancia") {
    if (p.length() == 0 && pausa) return "¿Qué pongo en pausa? Escribe «pausa 101 2 h» o «pausa todo 1 h»";
    m = min(m, 24 * 60);
    pausaTodoDesde = millis(); pausaTodoMs = m * 60000UL;
    anadirLog("SISTEMA", m ? "⏸️ Vigilancia en pausa " + duracion(m) + ", " + DESDE[canal] : String("▶️ Vigilancia reanudada, ") + DESDE[canal]);
    return m ? "⏸️ Toda la vigilancia, en pausa " + duracion(m) : String("▶️ Vigilancia en marcha");
  }
  Cosa c;
  String error;
  if (!cual(p, c, error)) return error;
  if (c.ap >= 0 && dispositivos[c.ap].ip.length()) ponerPausa(c.ap, m);
  else if (c.bot < 0) return "«" + nombreDe(c) + "» no tiene enchufe apuntado";
  else error = pausarMando(claveBoton(botones[c.bot]), m);
  if (error.length()) return "❌ " + error;
  return m ? "⏸️ " + nombreDe(c) + ", en pausa " + duracion(m) + ". Mientras dura no lo toco" : "▶️ " + nombreDe(c) + ": pausa quitada";
}

// Contestar a una duda: «2», «el dos», «la segunda»
static int elNumero(const String& s) {
  String t;                                       // «elijo la opción dos» → «2»
  for (String r = limpio(conCifras(s)); r.length();) {
    String w = palabra(r);
    bool sobra = esBoton(w);
    for (const char* x : {"elijo", "escojo", "quiero", "opcion", "respuesta", "pues", "si"}) sobra = sobra || w == x;
    if (!sobra) t += (t.length() ? " " : "") + w;
  }
  if (t.length() == 0 && s.endsWith("una")) return 1;
  static const char* O[] = {"primer", "segund", "tercer", "cuart", "quint", "sext", "septim", "octav"};
  for (int i = 0; i < 8; i++) if (t.startsWith(O[i]) && t.indexOf(' ') < 0) return i + 1;
  return t.length() == 1 && soloCifras(t) ? t.toInt() : 0;
}

// ── Los botones de la app del móvil ──────────────────────────
// «#botones» los pide todos; «#on 0:15 1 15» y «#off ...» mandan uno: su clave, y qué
// tablero y sitio, para que lo mande ese tablero; «#escena Buenas noches» hace una,
// y «#vacaciones sí» o «no»
static String botonesApp() {
  String t;
  t.reserve(1024 + numBotones * 48);
  t = "#1\n";
  for (int s = 0; s < MAX_LEIDOS; s++) if (leidos[s].ip.length()) t += "T|" + String(s) + "|" + nombreLeido(s) + "\n";
  for (int i = 0; i < numeroDeEscenas(); i++) t += "E|" + nombreEscena(i) + "\n";
  for (int n = 0; n < numBotones; n++) {
    const BotonWeb& b = botones[n];
    int que = (seSabeComoQueda(b) ? 0 : 1) + (deFabrica(b) ? 4 : 0);
    for (int q = 0; q < MAX_DISPOSITIVOS; q++) if (esSuEnchufe(b, dispositivos[q]) && dispositivos[q].activo) { que += 2; break; }
    t += "B|" + claveBoton(b) + "|" + String(b.nt) + "|" + String(b.tab) + "|" + String(estadoBoton(b)) + "|" + String(que) + "|" + b.nombre + "\n";
  }
  return t + "V|" + String(vacacionesActivas() ? 1 : 0) + "|" + vacacionesHasta();
}

static String ordenApp(const String& s) {
  if (s == "#botones") return botonesApp();
  if (s.startsWith("#escena ")) {
    for (int i = 0; i < numeroDeEscenas(); i++) if (nombreEscena(i) == s.substring(8)) { String e = hacerEscena(i, PEDIDA[canal], false); return e.length() ? "❌ " + e : e; }
    return "Esa escena ya no existe";
  }
  if (s == "#vacaciones sí" || s == "#vacaciones no") {
    bool pon = s != "#vacaciones no";
    String e = activarVacaciones(pon);
    return e.length() ? "❌ " + e : pon ? "🏖️ Modo vacaciones puesto " + (vacacionesHasta().length() ? vacacionesHasta() : String("hasta que lo quites")) : String("🏠 Modo vacaciones quitado");
  }
  bool on = s.startsWith("#on ");
  char k[24];
  int nt, tab;
  if ((!on && !s.startsWith("#off ")) || sscanf(s.c_str() + (on ? 4 : 5), "%23s %d %d", k, &nt, &tab) != 3) return "No entiendo esa orden. ¿Está al día la app?";
  static Cosa c;
  c.bot = -1;
  for (int n = 0; n < numBotones && c.bot < 0; n++) if (botones[n].nt == nt && botones[n].tab == tab && claveBoton(botones[n]) == k) c.bot = n;
  if (c.bot < 0) return "Los botones han cambiado: pulsa 🔄 para verlos como están ahora";
  c.ap = aparatoDeBoton(botones[c.bot]);
  elegida = &c;
  String r = enchufar("", on);
  elegida = nullptr;
  return r;
}

String cumplirOrden(const String& texto, int por) {
  canal = por;
  if (canal == CANAL_APP && texto.startsWith("#")) return ordenApp(texto);
  String s = texto;
  int arroba = s.indexOf('@');                    // en los grupos llega «/estado@mibot»
  if (s.startsWith("/") && arroba > 0) { int e = s.indexOf(' '); if (e < 0) s = s.substring(0, arroba); else if (arroba < e) s = s.substring(0, arroba) + s.substring(e); }
  s = llano(s);
  int num = duda.n && duda.canal == canal && millis() - duda.t < 300000UL ? elNumero(s) : 0;
  if (num >= 1 && num <= duda.n) {
    static Cosa c;
    c = duda.v[num - 1];
    duda.n = 0;
    if ((c.ap >= 0 && dispositivos[c.ap].nombre.length() + dispositivos[c.ap].ip.length() == 0) || c.bot >= numBotones) return "Eso ha cambiado. Pídemelo otra vez";
    elegida = &c;
    String r = cumplirOrden(String(duda.orden), por);
    elegida = nullptr;
    return r;
  }
  duda.n = 0;
  ordenActual = texto;
  for (int i = 0; i < numeroDeEscenas(); i++) {   // el nombre de una escena, tal cual
    String e = llano(nombreEscena(i));
    String q = limpio(s), r = q, v = palabra(r);   // «buenas noches», «pon buenas noches», «escena buenas noches»
    if (v == "escena" || v == "pon" || v == "haz" || v == "activa") { if (r.startsWith("escena ")) palabra(r); } else r = "";
    if (e.length() && (q == limpio(e) || r == limpio(e))) { String error = hacerEscena(i, PEDIDA[canal], canal == CANAL_TG); return error.length() ? "❌ " + error : String(); }
  }
  String v = palabra(s);
  while (vacia(v) && s.length() && v != "como") v = palabra(s);
  auto es = [&](std::initializer_list<const char*> l) { for (const char* x : l) if (v.startsWith(x)) return true; return false; };
  if (es({"encendid"}) || (v == "hay" && limpio(s).startsWith("encendid"))) return listar(true);
  if (es({"encien", "encend", "prend", "conecta", "activa"})) return enchufar(s, true);
  if (es({"apag", "desconecta", "desactiva"})) return enchufar(s, false);
  if (es({"reinici", "resete"})) return reiniciar(s);
  if (es({"quita"}) && limpio(s).startsWith("pausa")) { s = limpio(s); palabra(s); return pausar(s, false); }
  if (es({"paus"})) return pausar(s, true);
  if (es({"reanud", "sigue"})) return pausar(s, false);
  if (es({"escena"})) {
    if (!numeroDeEscenas()) return "Todavía no hay escenas. Se crean en 🎬 Escenas";
    String t = s.length() ? "No encuentro esa escena. Las que hay:" : "🎬 Escribe el nombre de una:";
    for (int i = 0; i < numeroDeEscenas(); i++) t += "\n• " + nombreEscena(i);
    return t;
  }
  if (es({"vacacion"})) {                          // «vacaciones», «vacaciones sí», «vacaciones no»
    s = limpio(s);
    if (s.length() == 0) return vacacionesActivas() ? "🏖️ El modo vacaciones está puesto. Para quitarlo: «vacaciones no»" : "🏖️ El modo vacaciones está quitado. Para ponerlo: «vacaciones sí»";
    int dias = 0;                                 // «vacaciones diez días», «vacaciones sí 10 días»
    { String r = conCifras(s), antes; while (r.length()) { String w = palabra(r); if (w.startsWith("dia") && antes.toInt() > 0) dias = antes.toInt(); antes = w; } }
    bool on = dias || s == "si" || s == "on" || s.startsWith("pon") || s.startsWith("empieza");
    if (!on && s != "no" && s != "off" && !s.startsWith("quita") && !s.startsWith("fin") && !s.startsWith("acaba")) return "Escribe «vacaciones sí», «vacaciones 10 días» o «vacaciones no»";
    String error = activarVacaciones(on, dias);
    return error.length() ? "❌ " + error : on ? "🏖️ Modo vacaciones puesto" + (vacacionesHasta().length() ? " " + vacacionesHasta() : String()) + ". ¡Buen viaje!" : String("🏠 Modo vacaciones quitado");
  }
  if (es({"parte", "resumen"})) return parteTexto(false);
  if (es({"lista", "boton", "aparato"})) return listar(false);
  if (es({"estado", "como"})) {
    s = limpio(s);
    if (s.length() == 0 || s == "todo" || s == "va") return estadoTodo();
    Cosa c;
    String error;
    if (!cual(s, c, error)) return error;
    if (c.ap >= 0) return nombreDe(c) + ": " + comoEsta(c.ap);
    uint8_t e = estadoBoton(botones[c.bot]);
    return nombreDe(c) + ": " + (e == EST_NOSE ? "❔ no se sabe si está encendido" : encendidoYa(e) ? "🔵 encendido" : "⚪ apagado");
  }
  if (es({"ayuda", "start", "help", "hola"})) return ayuda();
  return (canal == CANAL_TG ? String("No te he entendido 🙈\n\n") : "No he entendido «" + texto + "». ") + ayuda();
}

// ── En loop() ────────────────────────────────────────────────
void atenderOrdenes() {
  char* txt;
  if (pedidos && xQueueReceive(pedidos, &txt, 0) == pdTRUE) {
    String t = txt;
    free(txt);
    t = cumplirOrden(t);
    if (t.length()) avisarSiempre(t);             // las escenas contestan al acabar
  }
  if (vuelta.ap < 0 || pedirReinicio[vuelta.ap] || esperandoReencender[vuelta.ap] || millis() - vuelta.t < 5000) return;
  int i = vuelta.ap;
  bool vuelve = ultimoResultado[i] == R_VIVO && !enGracia[i] && tiempoReinicio[i] && tiempoUltimoOK[i] && (long)(tiempoUltimoOK[i] - tiempoReinicio[i]) > 0;
  if (!vuelve && millis() - vuelta.t < 420000UL) return;
  vuelta.ap = -1;
  if (vuelve && cfgTgActivo) return;              // ya lo dice la vigilancia
  avisarSiempre(vuelve ? "✅ " + nombreDe({i, -1}) + " ha vuelto y funciona" : "❌ " + nombreDe({i, -1}) + " sigue sin contestar. Está: " + comoEsta(i));
}

// ── En la tarea «avisos» ─────────────────────────────────────
static NetworkClientSecure* cli = nullptr;        // la conexión se queda abierta: abrirla cuesta mucho
static HTTPClient* web = nullptr;

void cerrarOrdenes() {
  if (web) { web->end(); delete web; web = nullptr; }
  if (cli) { cli->stop(); delete cli; cli = nullptr; }
}

void iniciarOrdenes() {
  Preferences p;
  if (p.begin("wdestado", true)) { ultimoId = strtoll(p.getString("tgultimo", "0").c_str(), nullptr, 10); p.end(); }
  pedidos = xQueueCreate(4, sizeof(char*));
}

// Mira si hay mensajes (Telegram contesta en cuanto llega uno, o a los 10 s).
// Devuelve cuánto esperar antes de volver a mirar
uint32_t mirarOrdenes() {
  uint32_t ya = horaYa();
  if (!cfgTgMando || cfgTgToken.length() < 20 || cfgTgChat.length() < 3 || !pedidos) { cerrarOrdenes(); return 60000; }
  if (!leeTelegram()) { cerrarOrdenes(); mandoEstado = "los mensajes los lee el Watchdog principal"; return 3000; }
  if (otaEnCurso || WiFi.status() != WL_CONNECTED || !ya) { cerrarOrdenes(); mandoEstado = ya ? "sin WiFi" : "esperando a saber la hora"; return 5000; }
  if (!cli && memoriaLibre() < MEMORIA_TELEGRAM) { mandoEstado = "el Watchdog anda justo de memoria: reintentando"; return 30000; }
  if (!cli) { cli = new NetworkClientSecure(); cli->setCACert(certificadosTelegram()); web = new HTTPClient(); web->setReuse(true); web->setConnectTimeout(8000); web->setTimeout(16000); }
  int cod = -1;
  if (web->begin(*cli, "https://api.telegram.org/bot" + cfgTgToken + "/getUpdates?limit=1&timeout=10&allowed_updates=%5B%22message%22%5D" + (ultimoId ? "&offset=" + String((long long)(ultimoId + 1)) : String()))) cod = web->GET();
  if (cod != 200) {
    if (cod < 0) otroCertificado(cli->lastError(nullptr, 0));
    cerrarOrdenes();
    mandoEstado = cod == 401 || cod == 404 ? "el token no es correcto" : cod == 409 ? "otro aparato está leyendo los mensajes de ese bot: hace falta un bot solo para el Watchdog" : "Telegram no contesta";
    return cod > 0 ? 60000 : 15000;
  }
  int largo = web->getSize();
  char* b = (char*)malloc(TAM_MENSAJE + 1);
  if (!b || largo < 0) { free(b); cerrarOrdenes(); return 15000; }
  size_t n = web->getStreamPtr()->readBytes(b, min(largo, TAM_MENSAJE));
  b[n] = 0;
  web->end();
  if (largo > TAM_MENSAJE) cerrarOrdenes();        // el resto no interesa
  mandoEstado = "funcionando ✅";
  int64_t id;
  String t = leerMensaje(b, n, ya, id);
  free(b);
  if (!id) return 0;
  // Se apunta ANTES de cumplirlo: si algo falla a medias, no se repite al volver a arrancar
  ultimoId = id;
  Preferences p;
  if (p.begin("wdestado", false)) { p.putString("tgultimo", String((long long)id)); p.end(); }
  if (t.length() == 0) return 0;
  char* c = strdup(t.c_str());
  if (c && xQueueSend(pedidos, &c, 0) != pdTRUE) free(c);
  return 6000;                                     // se espera a la respuesta, para mandarla en cuanto esté
}
