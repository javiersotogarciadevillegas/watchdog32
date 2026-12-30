#include "Mini.h"
#include <LittleFS.h>

// ============================================================
// 📥 LA COPIA DEL WATCHDOG GRANDE
// Es su misma copia de seguridad (/exportNVS): unos 20 KB. No cabe en la memoria a la vez que lo
// demás, así que se guarda en un fichero y se lee letra a letra, quedándose solo con lo que hace falta.
// ============================================================
std::vector<Aparato> aparatos;
std::vector<Boton>   botones;
std::vector<Tablero> tableros;
std::vector<Horario> horarios;
std::vector<Accion>  acciones;
std::vector<Escena>  escenas;
std::vector<LuzVaca> vaca;
std::vector<Red>     redes;
String    leidos[4], tgToken, tgChat;
bool      tgActivo = false;
int       intervalo = 30;
unsigned long vacaCab[4];

uint32_t sumaFNV(uint32_t h, const uint8_t* d, size_t n) {
  while (n--) h = (h ^ *d++) * 16777619UL;
  return h;
}

static String desproteger(String s) { s.replace("%7C", "|"); s.replace("%3B", ";"); s.replace("%25", "%"); return s; }

static bool ipBuena(const String& s) { IPAddress a; return s.length() && a.fromString(s); }

static int cuantos = 0;            // aparatos leídos, con IP o sin ella

// Un trozo de un valor. En las listas largas va llegando cada cosa por separado (nº 0, 1, 2...)
static void apuntar(const String& donde, const String& clave, const String& v, int num, uint32_t pos) {
  if (donde == "redes") {
    if (clave == "ssid") redes.push_back({v, ""});
    else if (clave == "pass" && redes.size()) redes.back().pass = v;
    return;
  }
  if (donde == "dispositivos") {
    if (clave == "nombre") {                                     // solo interesa lo que tiene IP
      if (cuantos == 0 || aparatos.empty() || aparatos.back().ip.length()) aparatos.push_back(Aparato());
      else aparatos.back() = Aparato();
      aparatos.back().idx = cuantos++;                           // hace falta para saber qué estaba en pausa
    }
    if (aparatos.empty()) return;
    Aparato& a = aparatos.back();
    long n = strtoul(v.c_str(), nullptr, 10);
    bool si = v == "true";
    if      (clave == "nombre")     a.nombre = v;
    else if (clave == "ip")         a.ip = v;
    else if (clave == "numBoton")   a.id = n;
    else if (clave == "estadoESP")  a.estadoESP = si;
    else if (clave == "codigoRF")   a.rfoff = n;
    else if (clave == "codigoRFon") a.rfon = n;
    else if (clave == "usarESPNOW") a.usarESP = si;
    else if (clave == "usarRF")     a.usarRF = si;
    else if (clave == "activo")     a.activo = si;
    else if (clave == "siempre")    a.siempre = si;
    else if (clave == "maxFallos")  a.maxFallos = constrain(n, 1, 10);
    else if (clave == "tApagado")   a.tApagado = constrain(n, 1, 60);
    else if (clave == "tGracia")    a.tGracia = constrain(n, 10, 300);
    else if (clave == "tipo")       a.tipo = n <= 3 ? n : 0;
    else if (clave == "puerto")     a.puerto = n;
    return;
  }
  if (donde != T("config")) return;
  const char* t = v.c_str();
  if (clave == "leidos") { int c = v.indexOf(','); if (num < 4) leidos[num] = c > 0 ? v.substring(0, c) : String(); }
  else if (clave == "botones") {
    int p = v.indexOf('|');
    unsigned tipo, id, tab; unsigned long on, off;
    if (p < 0 || botones.size() >= 200 || sscanf(t + p + 1, "%u|%u|%lu|%lu|%u", &tipo, &id, &on, &off, &tab) != 5 || tipo > 5) return;
    Boton b = {(uint32_t)on, (uint32_t)off, pos, (uint8_t)tipo, (uint8_t)id, (uint8_t)(tab % 100), (uint8_t)min(tab / 100, 3u), EST_NOSE};
    botones.push_back(b);
  }
  else if (clave == "escenas") {
    int p1 = v.indexOf('|'), p2 = v.indexOf('|', p1 + 1), p3 = v.indexOf('|', p2 + 1);
    if (p1 < 0 || p2 < 0 || p3 < 0) return;
    int hora = v.substring(p1 + 1, p2).toInt();
    if (hora < 0) return;                                        // sin hora solo se hace a mano, en el grande
    Escena e = {v.substring(0, p1), (int16_t)hora, (uint8_t)v.substring(p2 + 1, p3).toInt(), 0, (uint16_t)acciones.size(), 0};
    unsigned cl, on; unsigned long cod;
    for (int q = p3 + 1; q > 0 && e.n < 40 && sscanf(t + q, "%u:%lu:%u", &cl, &cod, &on) == 3; q = v.indexOf(',', q) + 1) {
      acciones.push_back({(uint32_t)cod, (uint8_t)cl, on == 1});
      e.n++;
    }
    escenas.push_back(e);
  }
  else if (clave == "vacaciones") {
    if (num == 0) { if (sscanf(t, "%lu,%lu,%lu,%lu", &vacaCab[0], &vacaCab[1], &vacaCab[2], &vacaCab[3]) != 4) vacaCab[0] = 0; return; }
    LuzVaca l = {};
    unsigned cl, de, a; unsigned long cod;
    int va = 0, mas;
    if (sscanf(t, "%u:%lu%n", &cl, &cod, &va) != 2) return;
    while (l.n < 4 && sscanf(t + va, ":%u:%u%n", &de, &a, &mas) == 2) { l.t[l.n][0] = de; l.t[l.n++][1] = a; va += mas; }
    l.cl = cl; l.cod = cod; l.hecho = -1;
    if (l.n) vaca.push_back(l);
  }
  else if (clave == "horarios") {
    unsigned cl, modo, de, a, dias; unsigned long cod;
    if (sscanf(t, "%u:%lu:%u:%u:%u:%u", &cl, &cod, &modo, &de, &a, &dias) != 6 || de >= 1440 || a > 1440 || de == a) return;
    Horario h = {};
    h.cl = cl; h.cod = cod; h.modo = modo; h.de = de; h.a = a; h.dias = dias; h.hecho = 2;
    horarios.push_back(h);
  }
  else if (clave == "tableros") {
    int p1 = v.indexOf('|'), p2 = v.indexOf('|', p1 + 1), p3 = v.indexOf('|', p2 + 1);
    if (p1 < 0 || p2 < 0 || p3 < 0 || !ipBuena(v.substring(p1 + 1, p2))) return;
    tableros.push_back({v.substring(0, p1), v.substring(p1 + 1, p2), desproteger(v.substring(p2 + 1, p3)), v.substring(p3 + 1) == "1"});
  }
  else if (clave == "tgactivo")  tgActivo = v == "true";
  else if (clave == "tgtoken")   tgToken = v;
  else if (clave == "tgchat")    tgChat = v;
  else if (clave == "intervalo") intervalo = constrain(v.toInt(), 5, 300);
}

bool cargarCopia() {
  aparatos.clear(); botones.clear(); tableros.clear(); horarios.clear(); acciones.clear(); escenas.clear(); vaca.clear(); redes.clear();
  for (auto& l : leidos) l = "";
  cuantos = 0;
  tgToken = tgChat = ""; tgActivo = false; intervalo = 30;
  memset(vacaCab, 0, sizeof(vacaCab));
  File f = LittleFS.open("/copia.json", "r");
  if (!f) return false;

  String donde, clave, t;
  bool dentro = false, escapa = false, valor = false, texto = false;
  int num = 0;
  uint32_t pos = 0, desde = 0;
  uint8_t b[256];
  t.reserve(300);
  while (int n = f.read(b, sizeof(b))) {
    if (n < 0) break;
    for (int i = 0; i < n; i++, pos++) {
      char c = b[i];
      if (dentro) {
        if (escapa) { escapa = false; t += c; }
        else if (c == '\\') escapa = true;
        else if (c == '"') {
          dentro = false;
          if (valor) { apuntar(donde, clave, t, num, desde); valor = false; texto = true; }
          else clave = t;
          t = "";
        } else if (c == ';' && valor && donde == "config" && clave != "ssid" && clave != "pass" && clave != T("webpass") && clave != T("titulos")) {
          apuntar(donde, clave, t, num++, desde);
          t = "";
          desde = pos + 1;
        } else if (t.length() < 700) t += c;
        continue;
      }
      switch (c) {
        case '"': dentro = true; desde = pos + 1; t = ""; break;
        case ':': valor = true; texto = false; num = 0; t = ""; break;
        case '{': if (clave == "config" && valor) donde = T("config"); valor = false; break;
        case '[': donde = clave; valor = false; break;
        case ',': case '}': case ']':
          if (valor && !texto && t.length()) apuntar(donde, clave, t, 0, 0);
          valor = false; t = "";
          if (c == ']' || (c == '}' && donde == "config")) donde = "";
          break;
        default: if (valor && c > ' ') t += c;
      }
    }
    yield();
  }
  f.close();
  if (aparatos.size() && !aparatos.back().ip.length()) aparatos.pop_back();
  for (size_t i = redes.size(); i-- > 0;) if (!redes[i].ssid.length()) redes.erase(redes.begin() + i);
  botones.shrink_to_fit(); horarios.shrink_to_fit(); acciones.shrink_to_fit(); escenas.shrink_to_fit(); vaca.shrink_to_fit();
  return true;
}

String nombreBoton(const Boton& b) {
  String r;
  File f = LittleFS.open("/copia.json", "r");
  if (!f) return "?";
  f.seek(b.pos, SeekSet);
  bool escapa = false;
  for (int c; r.length() < 80 && (c = f.read()) >= 0;) {
    if (!escapa && c == '\\') { escapa = true; continue; }
    if (!escapa && (c == '|' || c == ';' || c == '"')) break;
    escapa = false;
    r += (char)c;
  }
  f.close();
  return r;
}
