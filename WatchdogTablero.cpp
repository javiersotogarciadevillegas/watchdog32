#include "WatchdogWeb.h"
#include <HTTPClient.h>
#include <Preferences.h>
#include <esp_task_wdt.h>

// ============================================================
// 📥 COPIAR LOS 36 BOTONES DE CADA TABLERO
// El tablero los da en /botonesLista (Tablero_Extra.cpp), una línea por botón:
//   número|encendido|ESP-NOW encender|apagar|RF encender|RF apagar|infrarrojo|nombre
// Cada tablero tiene su propia lista (puede tener otros botones: está en otra parte de la casa).
// Manda el tablero: nombre, número y códigos se quedan como los tenga él. Los hechos a mano
// se conservan, salvo que sean lo mismo que uno del tablero.
// ============================================================
#define N_TAB 36

TableroLeido leidos[MAX_LEIDOS];

// Lo mismo que hay en botones[], sin textos: lo miran también la vigilancia y la radio
static uint8_t  espDe[MAX_LEIDOS][N_TAB + 1];    // nº ESP-NOW de los que solo mandan ESP-NOW
static uint32_t rfDe[MAX_LEIDOS][N_TAB + 1][2];
static uint8_t  bitDe[256], idDe[19];
static bool     compartida[19];

String leidosTexto() {                           // "ip,fecha;ip,fecha;;"
  String t;
  for (int s = 0; s < MAX_LEIDOS; s++) t += (s ? ";" : "") + (leidos[s].ip.length() ? leidos[s].ip + "," + String(leidos[s].fecha) : String());
  return t;
}

void ponerLeidos(const String& texto) {
  int a = 0;
  for (int s = 0; s < MAX_LEIDOS; s++) {
    int f = texto.indexOf(';', a);
    if (f < 0) f = texto.length();
    String l = a < f ? texto.substring(a, f) : String();
    a = f + 1;
    int c = l.indexOf(',');
    IPAddress ip;
    bool bien = c > 0 && ip.fromString(l.substring(0, c));
    xSemaphoreTake(watchdogMutex, portMAX_DELAY);
    leidos[s].ip    = bien ? l.substring(0, c) : String();
    leidos[s].fecha = bien ? strtoul(l.substring(c + 1).c_str(), nullptr, 10) : 0;
    xSemaphoreGive(watchdogMutex);
  }
}

int tableroDe(int s) {
  int r = -1;
  xSemaphoreTake(watchdogMutex, portMAX_DELAY);
  for (int i = 0; i < numTableros && r < 0; i++) if (leidos[s].ip.length() && tableros[i].ip == leidos[s].ip) r = i;
  xSemaphoreGive(watchdogMutex);
  return r;
}

void refrescarRutas() {
  static uint8_t esp[MAX_LEIDOS][N_TAB + 1];
  static uint32_t rf[MAX_LEIDOS][N_TAB + 1][2];
  memset(esp, 0, sizeof(esp));
  memset(rf, 0, sizeof(rf));
  const BotonWeb* uno[19] = {};
  bool igual[19], hay = false;
  uint8_t nBit[256] = {}, nId[19] = {};
  for (int n = 0; n < 19; n++) igual[n] = true;
  for (int k = 0; k < numBotones; k++) {
    const BotonWeb& b = botones[k];
    if (b.tab == 0) continue;
    hay = true;
    if (b.tipo == BOTON_ESPNOW) esp[b.nt][b.tab] = b.id;
    if (b.tipo == BOTON_RF || b.tipo == BOTON_AMBOS) { rf[b.nt][b.tab][0] = b.rfon; rf[b.nt][b.tab][1] = b.rfoff; }
    if (b.tab > 18) continue;
    const BotonWeb*& u = uno[b.tab];
    if (!u) u = &b;
    else if (u->tipo != b.tipo || u->id != b.id || u->rfon != b.rfon || u->rfoff != b.rfoff) igual[b.tab] = false;
  }
  // Los tableros se pasan entre ellos las luces de los botones 1 a 18, sin decir de qué enchufe son
  for (int n = 1; n <= 18; n++) {
    if (hay && !uno[n]) igual[n] = false;
    int id = !hay ? n : igual[n] ? idEsp(*uno[n]) : 0;
    nId[n] = id;
    if (id && !nBit[id]) nBit[id] = n;
  }
  memcpy(espDe, esp, sizeof(espDe)); memcpy(rfDe, rf, sizeof(rfDe));
  memcpy(bitDe, nBit, sizeof(bitDe)); memcpy(idDe, nId, sizeof(idDe));
  memcpy(compartida, igual, sizeof(compartida));
}

int  bitDeId(int id)      { return id < 1 || id > 255 ? 0 : bitDe[id]; }
int  idDeBit(int n)       { return n < 1 || n > 18 ? 0 : idDe[n]; }
bool luzCompartida(int n) { return n >= 1 && n <= 18 && compartida[n]; }
int  rutaEsp(int s, int id) {
  for (int n = 1; n <= N_TAB; n++) if (espDe[s][n] == id) return n;
  return 0;
}
bool rutaRF(int s, uint32_t codigo) {
  for (int n = 1; n <= N_TAB; n++) if (codigo && (rfDe[s][n][0] == codigo || rfDe[s][n][1] == codigo)) return true;
  return false;
}

// Qué tiene que hacer aquí un botón para mandar lo mismo que en el tablero
static bool traducir(const String& linea, int n, BotonWeb& b, bool& on) {
  uint32_t v[7];
  int a = 0;
  for (int k = 0; k < 7; k++) {
    int f = linea.indexOf('|', a);
    if (f < 0) return false;
    v[k] = strtoul(linea.substring(a, f).c_str(), nullptr, 10);
    a = f + 1;
  }
  if ((int)v[0] != n) return false;
  on = v[1];
  b = BotonWeb();
  b.nombre = linea.substring(a);
  b.nombre = nombreValido(b.nombre);
  if (b.nombre.length() == 0) b.nombre = "Botón " + String(n);
  b.tab = n;
  uint32_t id = v[3] / 2;
  bool hayEsp = v[2] || v[3], esp = hayEsp && v[3] == id * 2 && v[2] + 1 == v[3] && id >= 1 && id <= 255 && id != 64 && id != 127;
  bool rf = (v[4] || v[5]) && v[4] <= 0xFFFFFF && v[5] <= 0xFFFFFF;
  if (v[6] || (hayEsp && !esp) || (!esp && !rf)) { b.tipo = BOTON_TABLERO; b.id = n; b.rfoff = esp ? id : 0; }   // eso solo lo sabe hacer él
  else {
    b.tipo = esp && rf ? BOTON_AMBOS : esp ? BOTON_ESPNOW : BOTON_RF;
    b.id   = esp ? id : n;
    if (rf) { b.rfon = v[4]; b.rfoff = v[5]; }
  }
  return true;
}

// ¿Es el botón de siempre? Lo mismo que manda ya lo manda este
static bool mandanLoMismo(const BotonWeb& v, const BotonWeb& n) {
  bool rfV = esRF(v.tipo) || v.tipo == BOTON_AMBOS, rfN = esRF(n.tipo) || n.tipo == BOTON_AMBOS;
  if (v.tipo == BOTON_TABLERO && !v.tab) return v.id == n.tab;
  if (v.tipo == BOTON_TABLERO && n.tipo == BOTON_TABLERO && v.id == n.id) return true;
  return (idEsp(v) && idEsp(v) == idEsp(n)) || (rfV && rfN && (v.rfoff ? v.rfoff : v.rfon) == (n.rfoff ? n.rfoff : n.rfon));
}

static bool seLlamaB(const String& nombre, int n) {      // «B7-LAMP PIE»
  String p = "B" + String(n);
  return nombre.startsWith(p) && nombre.length() > p.length() && !isdigit((unsigned char)nombre[p.length()]);
}

static void apuntarNombre(String& lista, int& cuantos, const String& n) {
  if (cuantos++ < 8) lista += (lista.length() ? ", " : "") + n;
}

// Pide la lista a un tablero. Devuelve "" o qué ha fallado
static String pedirLista(const TableroWeb& tb, BotonWeb* nuevo, bool* encendido, int espera) {
  if (WiFi.status() != WL_CONNECTED) return "No hay WiFi";
  esp_task_wdt_reset();
  HTTPClient http;
  http.begin("http://" + tb.ip + "/botonesLista");
  http.setReuse(false);
  http.setAuthorization("admin", tb.clave.c_str());
  http.setConnectTimeout(espera);
  http.setTimeout(espera * 3);
  int cod = http.GET();
  String txt = cod == 200 ? http.getString() : String();
  http.end();
  esp_task_wdt_reset();
  if (cod < 0)    return tb.nombre + " (" + tb.ip + ") no contesta. ¿Está encendido?";
  if (cod == 401) return "La contraseña de " + tb.nombre + " no es correcta. Ponla en 🧩 Periféricos";
  if (cod == 404 || (cod == 200 && !txt.startsWith("BOTONES 1\n"))) return tb.nombre + " lleva un programa antiguo. Actualízalo a la versión del 29/12/2026 o más nueva";
  if (cod != 200) return tb.nombre + " ha contestado con el error " + String(cod);
  int pos = txt.indexOf('\n') + 1;
  for (int n = 0; n < N_TAB; n++) {
    int fin = txt.indexOf('\n', pos);
    if (fin < 0 || !traducir(txt.substring(pos, fin), n + 1, nuevo[n], encendido[n])) return "La lista de " + tb.nombre + " ha llegado mal. Vuelve a probar";
    pos = fin + 1;
  }
  if (!txt.substring(pos).startsWith("FIN")) return "La lista de " + tb.nombre + " ha llegado cortada. Vuelve a probar";
  return "";
}

static BotonWeb nuevo[N_TAB];
static bool     encendido[N_TAB];

static bool iguales(const BotonWeb& a, const BotonWeb& b) {
  return a.nombre == b.nombre && a.tipo == b.tipo && a.rfon == b.rfon && a.rfoff == b.rfoff && a.id == b.id;
}

static void ponerEstados(int s) {
  for (int k = 0; k < numBotones; k++) {
    BotonWeb& b = botones[k];
    if (b.tab == 0 || b.nt != s) continue;
    uint8_t e = encendido[b.tab - 1] ? EST_ON : EST_OFF;
    b.estado = e;
    if (idEsp(b) && estadoID[idEsp(b)] == EST_NOSE) estadoID[idEsp(b)] = e;
  }
}

// La lista nueva: los demás tableros igual, el s con «n» (nullptr = se quita) y los hechos a mano
static String montar(int s, const BotonWeb* n, const int* de, const int* para, int* propios, int* quitan, String* nQuitan) {
  String lista;
  auto mete = [&](const BotonWeb& b, int viejo) { lista += (lista.length() ? ";" : "") + lineaBoton(b) + "|" + String(viejo); };
  for (int t = 0; t < MAX_LEIDOS; t++) {
    if (t == s) { if (n) for (int k = 0; k < N_TAB; k++) mete(n[k], de[k]); continue; }
    for (int k = 0; k < numBotones; k++) if (botones[k].tab && botones[k].nt == t) mete(botones[k], k);
  }
  for (int k = 0; k < numBotones; k++) {
    BotonWeb v = botones[k];
    if ((v.tab && v.nt != s) || (para && para[k] >= 0)) continue;
    bool queda = v.tab == 0 && (!n || !deFabrica(v));
    if (v.tab) {                                 // el enchufe de un aparato con IP no se pierde
      int a = aparatoDeBoton(v);
      bool otro = false;
      if (n) for (int q = 0; q < N_TAB; q++) otro |= mismoEnchufe(dispositivos[a < 0 ? 0 : a], n[q]);
      for (int q = 0; q < numBotones; q++) otro |= a >= 0 && (botones[q].tab == 0 || botones[q].nt != s) && mismoEnchufe(dispositivos[a], botones[q]);
      queda = a >= 0 && dispositivos[a].ip.length() && !otro && v.tipo != BOTON_TABLERO;
      if (queda) for (int q = 0; q < k; q++) if (botones[q].tab && botones[q].nt == s && (!para || para[q] < 0) && mismoMando(botones[q], v)) queda = false;
    }
    if (queda) { v.tab = 0; mete(v, k); (*propios)++; }
    else if (deFabrica(v)) (*quitan)++;
    else apuntarNombre(*nQuitan, *quitan, v.nombre);
  }
  return lista;
}

// hacer=false: solo cuenta qué cambiaría. Devuelve "" y el resumen, o qué ha fallado.
String leerTablero(int t, bool hacer, String& resumen) {
  if (t < 0 || t >= numTableros) return "Ese tablero ya no está en 🧩 Periféricos";
  TableroWeb tb = tableros[t];
  String error = pedirLista(tb, nuevo, encendido, 2000);
  if (error.length()) return error;
  int s = -1;
  for (int k = 0; k < MAX_LEIDOS; k++) if (leidos[k].ip == tb.ip) s = k;
  for (int k = 0; k < MAX_LEIDOS && s < 0; k++) if (leidos[k].ip.length() == 0) s = k;
  if (s < 0) return "Ya tienes los botones de " + String(MAX_LEIDOS) + " tableros, que es el máximo. Entra en uno que no uses y pulsa 🗑️ Olvidar";
  for (int n = 0; n < N_TAB; n++) nuevo[n].nt = s;

  // Emparejar cada botón del tablero con el que ya había aquí (suyo o hecho a mano)
  int de[N_TAB], para[MAX_BOTONES];
  for (int k = 0; k < numBotones; k++) para[k] = -1;
  for (int n = 0; n < N_TAB; n++) de[n] = -1;
  for (int vuelta = 0; vuelta < 3; vuelta++)
    for (int n = 0; n < N_TAB; n++) for (int k = 0; k < numBotones && de[n] < 0; k++) {
      const BotonWeb& v = botones[k];
      if (para[k] >= 0 || deFabrica(v) || (v.tab && v.nt != s)) continue;
      bool sitio = v.tab == n + 1, es = vuelta == 0 ? mandanLoMismo(v, nuevo[n]) && (v.nombre == nuevo[n].nombre || sitio) : vuelta == 1 && mandanLoMismo(v, nuevo[n]);
      if (vuelta == 2) {
        es = sitio || (v.tab == 0 && seLlamaB(v.nombre, n + 1));
        // Otro nombre y otro enchufe: ya no es lo mismo. Al aparato vigilado no se le cambia el suyo
        int a = es && v.nombre != nuevo[n].nombre ? aparatoDeBoton(v) : -1;
        if (a >= 0 && dispositivos[a].ip.length()) es = false;
      }
      if (es) { de[n] = k; para[k] = n; }
    }

  String nNuevos, nCambian, nQuitan;
  int nuevos = 0, cambian = 0, quitan = 0, propios = 0;
  for (int n = 0; n < N_TAB; n++) {
    if (de[n] < 0) { if (deFabrica(nuevo[n])) nuevos++; else apuntarNombre(nNuevos, nuevos, nuevo[n].nombre); }
    else if (!iguales(botones[de[n]], nuevo[n]) && !(botones[de[n]].tab == 0 && esRF(nuevo[n].tipo) && mandanLoMismo(botones[de[n]], nuevo[n]) && botones[de[n]].nombre == nuevo[n].nombre)) apuntarNombre(nCambian, cambian, nuevo[n].nombre);
  }
  String lista = montar(s, nuevo, de, para, &propios, &quitan, &nQuitan);
  if (propios > MAX_A_MANO) return "No caben: hay " + String(propios) + " botones hechos a mano. Quita alguno";

  auto parte = [](const char* que, int c, const String& n) { return c ? "\n" + String(que) + ": " + String(c) + (n.length() ? " (" + n + (c > 8 ? "..." : "") + ")" : String()) : String(); };
  resumen = "36 botones de " + tb.nombre + parte("➕ Nuevos", nuevos, nNuevos) + parte("✏️ Cambian", cambian, nCambian) + parte("🗑️ Se quitan", quitan, nQuitan) + parte("✋ Hechos a mano, se quedan", propios, "");
  if (nuevos + cambian + quitan == 0) resumen += "\n✅ Ya está todo igual";
  if (!hacer) return "";

  TableroLeido antes = leidos[s];
  time_t ya = time(nullptr);
  xSemaphoreTake(watchdogMutex, portMAX_DELAY);
  leidos[s].ip = tb.ip;
  leidos[s].fecha = ya > 1700000000 ? (uint32_t)ya : 0;
  xSemaphoreGive(watchdogMutex);
  int nAntes = numBotones;
  error = guardarBotonesWeb(lista);
  if (error.length()) {
    if (numBotones == nAntes && (numBotones == 0 || antes.ip.length() == 0) && lista.length() && botones[0].tab == 0) leidos[s] = antes;
    return error;
  }
  ponerEstados(s);
  anadirLog("BOTONES", "📥 Copiados de " + tb.nombre + ": " + String(nuevos) + " nuevos, " + String(cambian) + " cambiados, " + String(quitan) + " quitados");
  return "";
}

// Quitar los botones copiados de un tablero (no toca el tablero)
String olvidarTablero(int s) {
  if (leidos[s].ip.length() == 0) return "Ese tablero no está copiado";
  int propios = 0, quitan = 0;
  String nombres, ip = leidos[s].ip;
  String error = guardarBotonesWeb(montar(s, nullptr, nullptr, nullptr, &propios, &quitan, &nombres));
  if (error.length()) return error;
  xSemaphoreTake(watchdogMutex, portMAX_DELAY);
  leidos[s] = TableroLeido();
  xSemaphoreGive(watchdogMutex);
  guardarBotonesNVS();
  anadirLog("BOTONES", "🗑️ Olvidados los del tablero " + ip);
  return "";
}

// Con su pestaña abierta: cómo están sus luces y si allí ha cambiado algo desde que se copió
int mirarTablero(int s) {
  int t = tableroDe(s);
  if (t < 0 || pedirLista(tableros[t], nuevo, encendido, 1200).length()) return 0;
  int bien = 0;
  for (int k = 0; k < numBotones; k++) if (botones[k].tab && botones[k].nt == s) bien += iguales(botones[k], nuevo[botones[k].tab - 1]) ? 1 : -1000;
  if (bien == N_TAB) ponerEstados(s);
  return bien == N_TAB ? 1 : 2;
}
