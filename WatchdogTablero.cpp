#include "WatchdogWeb.h"
#include <HTTPClient.h>
#include <Preferences.h>
#include <esp_task_wdt.h>

// ============================================================
// 📥 COPIAR LOS 36 BOTONES DE UN TABLERO
// El tablero los da en /botonesLista (Tablero_Extra.cpp), una línea por botón:
//   número|encendido|ESP-NOW encender|apagar|RF encender|RF apagar|infrarrojo|nombre
// Manda el tablero: nombre, número y códigos se quedan como los tenga él. Se conservan
// los botones hechos a mano que no estén en el tablero, y la posición de los que ya había.
// ============================================================
#define N_TAB 36

String   refTabIP, refTabNombre;                 // de qué tablero son los botones de ahora
uint32_t refTabFecha = 0;

static void guardarRef() {
  Preferences p;
  if (!p.begin("wdestado", false)) return;
  p.putString("reftab", refTabIP + "|" + String(refTabFecha) + "|" + refTabNombre);
  p.end();
}

void cargarRefTablero() {
  Preferences p;
  if (!p.begin("wdestado", true)) return;
  String t = p.isKey("reftab") ? p.getString("reftab", "") : String();
  p.end();
  int a = t.indexOf('|'), b = t.indexOf('|', a + 1);
  if (a < 0 || b < 0) return;
  refTabIP     = t.substring(0, a);
  refTabFecha  = strtoul(t.substring(a + 1, b).c_str(), nullptr, 10);
  refTabNombre = t.substring(b + 1);
}

static String lineaBoton(const BotonWeb& b) {
  return b.nombre + "|" + String(b.tipo) + "|" + String(b.id) + "|" + String(b.rfon) + "|" + String(b.rfoff) + "|" + String(b.tab);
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

// hacer=false: solo cuenta qué cambiaría. Devuelve "" y el resumen, o qué ha fallado.
String leerTablero(int t, bool hacer, String& resumen) {
  if (t < 0 || t >= numTableros) return "Ese tablero ya no está en 🧩 Periféricos";
  TableroWeb tb = tableros[t];
  if (WiFi.status() != WL_CONNECTED) return "No hay WiFi";
  esp_task_wdt_reset();
  HTTPClient http;
  http.begin("http://" + tb.ip + "/botonesLista");
  http.setReuse(false);
  http.setAuthorization("admin", tb.clave.c_str());
  http.setConnectTimeout(2000);
  http.setTimeout(8000);
  int cod = http.GET();
  String txt = cod == 200 ? http.getString() : String();
  http.end();
  esp_task_wdt_reset();
  if (cod < 0)    return tb.nombre + " (" + tb.ip + ") no contesta. ¿Está encendido?";
  if (cod == 401) return "La contraseña de " + tb.nombre + " no es correcta. Ponla en 🧩 Periféricos";
  if (cod == 404 || (cod == 200 && !txt.startsWith("BOTONES 1\n"))) return tb.nombre + " lleva un programa antiguo. Actualízalo a la versión del 29/12/2026 o más nueva";
  if (cod != 200) return tb.nombre + " ha contestado con el error " + String(cod);

  static BotonWeb nuevo[N_TAB];
  static bool     encendido[N_TAB];
  int pos = txt.indexOf('\n') + 1;
  for (int n = 0; n < N_TAB; n++) {
    int fin = txt.indexOf('\n', pos);
    if (fin < 0 || !traducir(txt.substring(pos, fin), n + 1, nuevo[n], encendido[n])) return "La lista de " + tb.nombre + " ha llegado mal. Vuelve a probar";
    pos = fin + 1;
  }
  if (!txt.substring(pos).startsWith("FIN")) return "La lista de " + tb.nombre + " ha llegado cortada. Vuelve a probar";

  // Emparejar cada botón del tablero con el que ya había aquí
  int de[N_TAB], para[MAX_BOTONES];
  bool leidoAntes = false;
  for (int k = 0; k < numBotones; k++) { para[k] = -1; leidoAntes |= botones[k].tab > 0; }
  for (int n = 0; n < N_TAB; n++) de[n] = -1;
  for (int vuelta = 0; vuelta < 3; vuelta++)
    for (int n = 0; n < N_TAB; n++) for (int k = 0; k < numBotones && de[n] < 0; k++) {
      const BotonWeb& v = botones[k];
      if (para[k] >= 0 || deFabrica(v)) continue;
      bool es = vuelta == 0 ? mandanLoMismo(v, nuevo[n]) && (v.nombre == nuevo[n].nombre || v.tab == n + 1)
              : vuelta == 1 ? mandanLoMismo(v, nuevo[n])
              : (v.tab == n + 1 && refTabIP == tb.ip) || (v.tab == 0 && seLlamaB(v.nombre, n + 1));
      if (es) { de[n] = k; para[k] = n; }
    }

  String lista, nNuevos, nCambian, nQuitan;
  int nuevos = 0, cambian = 0, quitan = 0, propios = 0;
  auto mete = [&](const BotonWeb& b, int viejo) { lista += (lista.length() ? ";" : "") + lineaBoton(b) + "|" + String(viejo); };
  auto delTablero = [&](int n) {
    if (de[n] < 0) { if (deFabrica(nuevo[n])) nuevos++; else apuntarNombre(nNuevos, nuevos, nuevo[n].nombre); }
    else {
      const BotonWeb& v = botones[de[n]];
      if (v.nombre != nuevo[n].nombre || v.tipo != nuevo[n].tipo || v.rfon != nuevo[n].rfon || v.rfoff != nuevo[n].rfoff || (v.id != nuevo[n].id && !esRF(v.tipo)))
        apuntarNombre(nCambian, cambian, nuevo[n].nombre);
    }
    mete(nuevo[n], de[n]);
  };
  if (!leidoAntes) for (int n = 0; n < N_TAB; n++) delTablero(n);        // la primera vez, de B1 a B36
  for (int k = 0; k < numBotones; k++) {
    if (para[k] >= 0) { if (leidoAntes) delTablero(para[k]); continue; }
    BotonWeb v = botones[k];
    int a = aparatoDeBoton(v);
    bool vigilado = a >= 0 && dispositivos[a].ip.length();
    if ((v.tab == 0 && !deFabrica(v)) || vigilado) { v.tab = 0; mete(v, k); propios++; }   // hecho a mano: se queda
    else if (deFabrica(v)) quitan++;
    else apuntarNombre(nQuitan, quitan, v.nombre);
  }
  if (leidoAntes) for (int n = 0; n < N_TAB; n++) if (de[n] < 0) delTablero(n);
  if (N_TAB + propios > MAX_BOTONES) return "No caben: el tablero tiene 36 y aquí hay " + String(propios) + " hechos a mano (caben " + String(MAX_BOTONES) + " en total). Quita alguno";

  auto parte = [](const char* que, int c, const String& n) { return c ? "\n" + String(que) + ": " + String(c) + (n.length() ? " (" + n + (c > 8 ? "..." : "") + ")" : String()) : String(); };
  resumen = "36 botones de " + tb.nombre + parte("➕ Nuevos", nuevos, nNuevos) + parte("✏️ Cambian", cambian, nCambian) + parte("🗑️ Se quitan", quitan, nQuitan) + parte("✋ Hechos a mano, se quedan", propios, "");
  if (!hacer) return "";

  String error = guardarBotonesWeb(lista);
  if (error.length()) return error;
  for (int k = 0; k < numBotones; k++) {         // cómo están ahora mismo
    BotonWeb& b = botones[k];
    if (b.tab == 0) continue;
    uint8_t e = encendido[b.tab - 1] ? EST_ON : EST_OFF;
    b.estado = e;
    if ((b.tipo == BOTON_ESPNOW || b.tipo == BOTON_AMBOS) && estadoID[b.id] == EST_NOSE) estadoID[b.id] = e;
  }
  refTabIP = tb.ip; refTabNombre = tb.nombre;
  time_t ya = time(nullptr);
  refTabFecha = ya > 1700000000 ? (uint32_t)ya : 0;
  guardarRef();
  anadirLog("BOTONES", "📥 Copiados de " + tb.nombre + ": " + String(nuevos) + " nuevos, " + String(cambian) + " cambiados, " + String(quitan) + " quitados");
  return "";
}
