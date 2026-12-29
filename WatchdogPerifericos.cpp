#include "WatchdogWeb.h"
#include "WatchdogHardware.h"
#include <Preferences.h>
#include <esp_task_wdt.h>

extern SemaphoreHandle_t ordenMutex;      // una sola orden de radio a la vez

// ============================================================
// 🧩 PERIFÉRICOS — qué tiene conectado el Watchdog (página /perifericos) y a
// qué tableros pide la radiofrecuencia si él no tiene emisor. Lo que no está
// marcado ni se mira.
// ============================================================
Perifericos perif;
TableroWeb  tableros[MAX_TABLEROS];
int         numTableros = 0;
bool        ccPresente = false;
bool        tempValida = false;
float       tempC = 0, tempH = 0;
uint32_t    irUltimo = 0, irCuenta = 0;       // irUltimo 0 con irCuenta > 0 = mando que no es NEC

static uint8_t       fallosTemp = 0;
static unsigned long ultimaTemp = 0;
static bool          tempPrimera = true;

// ── Guardar: "rf|modelo|irtx|irrx|temp|dht11" y "nombre|ip|clave|activo;..." ──
static String proteger(const String& s) {
  String r = s;
  r.replace("%", "%25"); r.replace("|", "%7C"); r.replace(";", "%3B");
  return r;
}
static String desproteger(const String& s) {
  String r = s;
  r.replace("%7C", "|"); r.replace("%3B", ";"); r.replace("%25", "%");
  return r;
}

String perifTexto() {
  return String(perif.rf) + "|" + String(perif.rfModelo) + "|" + String(perif.irTx) + "|" + String(perif.irRx) + "|" + String(perif.temp) + "|" + String(perif.dht11);
}

void ponerPerif(const String& t) {
  int v[6] = {}, k = 0, ini = 0;
  while (k < 6 && ini <= (int)t.length()) {
    int fin = t.indexOf('|', ini);
    if (fin < 0) fin = t.length();
    v[k++] = t.substring(ini, fin).toInt();
    ini = fin + 1;
  }
  perif.rf = v[0] == 1;
  perif.rfModelo = v[1] >= 0 && v[1] <= 2 ? v[1] : RF_AUTO;
  perif.irTx = v[2] == 1;
  perif.irRx = v[3] == 1;
  perif.temp = v[4] == 1;
  perif.dht11 = v[5] == 1;
}

String tablerosTexto() {
  String t;
  for (int i = 0; i < numTableros; i++)
    t += (i ? ";" : "") + tableros[i].nombre + "|" + tableros[i].ip + "|" + proteger(tableros[i].clave) + "|" + String(tableros[i].activo);
  return t;
}

// Una clave vacía conserva la que ya tenía esa IP. "" = bien; si no, qué está mal
String ponerTableros(const String& texto) {
  static TableroWeb nuevos[MAX_TABLEROS];
  int n = 0, ini = 0;
  while (ini < (int)texto.length()) {
    int fin = texto.indexOf(';', ini);
    if (fin < 0) fin = texto.length();
    String linea = texto.substring(ini, fin), c[4];
    ini = fin + 1;
    if (n >= MAX_TABLEROS) return "Caben " + String(MAX_TABLEROS) + " tableros como mucho";
    int campo = 0, a = 0;
    for (int k = 0; k <= (int)linea.length() && campo < 4; k++)
      if (k == (int)linea.length() || linea[k] == '|') { c[campo++] = linea.substring(a, k); a = k + 1; }
    TableroWeb t;
    IPAddress ip;
    t.nombre = limpiarTexto(c[0]);
    t.ip     = limpiarTexto(c[1]);
    t.clave  = desproteger(c[2]);
    t.activo = c[3] == "1";
    if (!ip.fromString(t.ip)) return "La IP «" + t.ip + "» no es correcta";
    if (t.nombre.length() == 0) t.nombre = "Tablero " + t.ip;
    if (t.nombre.length() > 72 || t.clave.length() > 64) return "«" + t.ip + "»: el nombre o la contraseña son demasiado largos";
    if (t.clave.length() == 0)
      for (int k = 0; k < numTableros; k++) if (tableros[k].ip == t.ip) t.clave = tableros[k].clave;
    nuevos[n++] = t;
  }
  xSemaphoreTake(watchdogMutex, portMAX_DELAY);
  for (int i = 0; i < MAX_TABLEROS; i++) tableros[i] = i < n ? nuevos[i] : TableroWeb();
  numTableros = n;
  xSemaphoreGive(watchdogMutex);
  return "";
}

bool guardarPerifNVS() {
  Preferences p;
  if (!p.begin("wdestado", false)) return false;
  bool ok = p.putString("perif", perifTexto()) > 0;
  String t = tablerosTexto();
  if (t.length()) ok &= p.putString("tableros", t) > 0;
  else { p.remove("tableros"); ok &= p.putBool("sintabs", true) > 0; }
  p.end();
  return ok;
}

void cargarPerifNVS() {
  Preferences p;
  String a, t;
  if (p.begin("wdestado", true)) {
    if (p.isKey("perif")) a = p.getString("perif", "");
    if (p.isKey("tableros")) t = p.getString("tableros", "");
    else if (!p.isKey("sintabs"))      // de fábrica, por orden de prioridad (el .225 aún no existe)
      t = "Tablero 225|192.168.1.225||0;Tablero 224|192.168.1.224||1;Tablero 223|192.168.1.223||1;Tablero 222|192.168.1.222||1";
    p.end();
  }
  ponerPerif(a);
  ponerTableros(t);
}

// Preparar lo que haya marcado (al arrancar y al guardar la página)
void iniciarPerifericos() {
  xSemaphoreTake(ordenMutex, portMAX_DELAY);
  ccPresente = perif.rf && perif.rfModelo != RF_FS1000A && hwCC1101Iniciar();
  xSemaphoreGive(ordenMutex);
  hwIREscuchar(perif.irRx);
  tempValida = false; tempPrimera = true; fallosTemp = 0;
}

// Emisor de RF propio: "" si no hay
const char* emisorRF() {
  if (!perif.rf) return "";
  if (ccPresente) return "CC1101";
  return perif.rfModelo == RF_CC1101 ? "" : "FS1000A";
}

// ── Pedir algo a un tablero, por orden de prioridad ──────────
// Si uno no contesta, se prueba el siguiente. Pero si ha recibido la orden y no se sabe
// si la ha hecho, se para: repetirla en otro podría encender y apagar.
static int pedirAUno(int i, const String& ruta, String& quien, String* respuesta) {
  xSemaphoreTake(watchdogMutex, portMAX_DELAY);
  TableroWeb t = tableros[i];
  xSemaphoreGive(watchdogMutex);
  esp_task_wdt_reset();
  HTTPClient http;
  http.begin("http://" + t.ip + ruta);
  http.setReuse(false);
  http.setAuthorization("admin", t.clave.c_str());
  http.setConnectTimeout(1500);
  http.setTimeout(8000);
  int cod = http.GET();
  String texto = cod == 200 ? http.getString() : String();
  bool ok = texto.indexOf("\"ok\":true") >= 0;
  http.end();
  esp_task_wdt_reset();
  if (ok) { quien = t.nombre; if (respuesta) *respuesta = texto; return ENVIO_SI; }
  if (cod < 0 && cod != HTTPC_ERROR_CONNECTION_REFUSED) { quien = t.nombre + " no ha contestado a tiempo: puede que lo haya hecho o no"; return ENVIO_DUDA; }
  quien = t.nombre + ": " + (cod < 0 ? "no contesta" : cod == 401 ? "contraseña incorrecta" : cod == 404 || cod == 200 ? "hay que actualizar su programa (necesita la versión del 28/12/2026 o más nueva)" : "error " + String(cod));
  return ENVIO_NO;
}

int pedirATablero(const String& ruta, String& quien, String* respuesta) {
  if (WiFi.status() != WL_CONNECTED) { quien = "No hay WiFi"; return ENVIO_NO; }
  String fallos;
  for (int i = 0; i < numTableros; i++) {
    if (!tableros[i].activo) continue;
    int r = pedirAUno(i, ruta, quien, respuesta);
    if (r != ENVIO_NO) return r;
    fallos += (fallos.length() ? "; " : "") + quien;
  }
  quien = fallos.length() ? fallos : String("no hay ningún tablero marcado en 🧩 Periféricos");
  return ENVIO_NO;
}

// Solo a ese: el tablero del que se copió el botón
int pedirAlTablero(int s, const String& ruta, String& quien) {
  int i = tableroDe(s);
  if (i < 0) { quien = "su tablero ya no está en 🧩 Periféricos"; return ENVIO_NO; }
  if (WiFi.status() != WL_CONNECTED) { quien = "No hay WiFi"; return ENVIO_NO; }
  return pedirAUno(i, ruta, quien, nullptr);
}

// Emitir un código RF: con el emisor propio o, si no hay, con un tablero
int enviarRF(uint32_t codigo, String& quien, int quiere, int* boton, bool* queda, int por) {
  if (boton) *boton = 0;
  const char* propio = emisorRF();
  if (por == RF_POR_WATCHDOG && !propio[0]) {
    quien = "el Watchdog no tiene emisor de radiofrecuencia. Márcalo en 🧩 Periféricos, o cambia el botón a «Un TABLERO emite radiofrecuencia»";
    return ENVIO_NO;
  }
  if (propio[0] && por != RF_POR_TABLERO) {
    xSemaphoreTake(ordenMutex, portMAX_DELAY);
    hwRFEnviar(codigo, ccPresente);
    xSemaphoreGive(ordenMutex);
    quien = propio;
    return ENVIO_SI;
  }
  String r;
  String ruta = "/rfCodigo?c=" + String(codigo) + (quiere < 0 ? String() : "&on=" + String(quiere));
  int res = ENVIO_NO;
  // Primero, el tablero que tiene ese código en un botón: es el que está cerca del enchufe
  for (int s = 0; s < MAX_LEIDOS && res == ENVIO_NO && WiFi.status() == WL_CONNECTED; s++) {
    int t = rutaRF(s, codigo) ? tableroDe(s) : -1;
    if (t >= 0) res = pedirAUno(t, ruta, quien, &r);
  }
  if (res == ENVIO_NO) res = pedirATablero(ruta, quien, &r);
  // {"ok":true,"b":9,"on":1}: el código es el del botón 9 del tablero, que queda encendido
  int p = r.indexOf("\"b\":");
  if (res == ENVIO_SI && p >= 0 && boton) {
    int b = r.substring(p + 4).toInt();
    if (b >= 1 && b <= 36) { *boton = b; if (queda) *queda = r.indexOf("\"on\":1") >= 0; }
  }
  return res;
}

int enviarIR(uint32_t codigo, String& quien) {
  if (!perif.irTx) { quien = "el emisor de infrarrojos no está marcado en 🧩 Periféricos"; return ENVIO_NO; }
  xSemaphoreTake(ordenMutex, portMAX_DELAY);
  hwIREscuchar(false);                         // para no oírse a sí mismo
  hwIREnviar(codigo);
  hwIREscuchar(perif.irRx);
  xSemaphoreGive(ordenMutex);
  quien = "infrarrojos";
  return ENVIO_SI;
}

// En cada vuelta de loop(): mando a distancia y temperatura
void atenderPerifericos() {
  uint16_t us[45];
  if (perif.irRx) {
    int n = hwIRRecibido(us, 45);
    if (n > 0) { irUltimo = decodificarNEC(us, n); irCuenta++; }
  }
  if (perif.temp && (tempPrimera ? millis() > 3000 : millis() - ultimaTemp > 30000UL)) {
    tempPrimera = false;
    ultimaTemp = millis();
    float t, h;
    if (decodificarDHT(us, hwTempTiempos(us, 45, perif.dht11), perif.dht11, &t, &h)) {
      tempC = t; tempH = h; tempValida = true; fallosTemp = 0;
    } else if (fallosTemp < 255 && ++fallosTemp >= 4) tempValida = false;   // 2 minutos sin leer
  }
}
