#include "WatchdogWeb.h"
#include <Preferences.h>

// ============================================================
// 🔗 APARATOS Y BOTONES, UNIDOS
// Un enchufe se crea UNA vez y sale en el panel, en 📡 Aparatos y en 🎛️ Botones.
// Lo que los une es el propio enchufe: su número ESP-NOW (o el botón del tablero) o su
// código RF. Al crear, cambiar o quitar uno en una página, la otra se pone igual.
//  · Botón sin aparato  → se crea un aparato sin IP (solo se enciende y se apaga).
//  · Aparato sin botón  → se crea su botón.
//  · Aparato CON IP: el botón es su enchufe; cada uno conserva su nombre.
// Los botones de fábrica («Botón 7») no cuentan hasta que se les pone nombre, y los de
// infrarrojos solo están en 🎛️ Botones.
// ============================================================

static uint32_t codigoDe(const BotonWeb& b) { return b.rfoff ? b.rfoff : b.rfon; }
static bool hayAparato(const Dispositivo& d) { return d.nombre.length() || d.ip.length(); }
static bool conEnchufe(const Dispositivo& d) { return hayAparato(d) && (d.usarESPNOW || (d.usarRF && d.codigoRF)); }

// El de un tablero copiado lleva en rfoff su nº ESP-NOW (0 = no manda); el hecho a mano, el del botón
uint8_t idEsp(const BotonWeb& b) {
  if (b.tipo == BOTON_ESPNOW || b.tipo == BOTON_AMBOS) return b.id;
  if (b.tipo == BOTON_TABLERO) return b.tab ? b.rfoff : b.id;
  return 0;
}

bool deFabrica(const BotonWeb& b) {
  if (!b.nombre.startsWith("Botón ")) return false;
  String n = b.nombre.substring(strlen("Botón "));
  return n.length() && String(n.toInt()) == n;
}

// En el texto de los botones «|» y «;» separan, y el nombre tiene un tope
String nombreValido(String n) {
  n.replace("|", " ");
  n.replace(";", " ");
  if (n.length() > 72) {                         // sin partir una letra con tilde o un emoji
    int k = 72;
    while (k > 0 && ((uint8_t)n[k] & 0xC0) == 0x80) k--;
    n = n.substring(0, k);
  }
  n.trim();
  return n;
}

static String nombreBoton(const Dispositivo& d) { return nombreValido(d.nombre.length() ? d.nombre : d.ip); }

// Los de infrarrojos no mueven ningún enchufe
static bool conEnchufe(const BotonWeb& b) { return idEsp(b) || esRF(b.tipo) || b.tipo == BOTON_AMBOS; }

// ¿Es este botón el enchufe de este aparato?
bool mismoEnchufe(const Dispositivo& d, const BotonWeb& b) {
  if (!conEnchufe(d)) return false;
  if (d.usarESPNOW) return idEsp(b) == d.numBoton;
  return (esRF(b.tipo) || b.tipo == BOTON_AMBOS) && codigoDe(b) == d.codigoRF;
}

int botonDeAparato(const Dispositivo& d) {
  int otro = -1;
  for (int n = 0; n < numBotones; n++) if (mismoEnchufe(d, botones[n])) {
    if (botones[n].tipo != BOTON_TABLERO) return n;      // si hay dos, el directo
    if (otro < 0) otro = n;
  }
  return otro;
}

int aparatoDeBoton(const BotonWeb& b) {
  int otro = -1;
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) if (mismoEnchufe(dispositivos[i], b)) {
    if (dispositivos[i].ip.length()) return i;           // mejor el que tiene IP
    if (otro < 0) otro = i;
  }
  return otro;
}

static void ponerEnchufe(Dispositivo& d, const BotonWeb& b) {
  bool rf = esRF(b.tipo) || b.tipo == BOTON_AMBOS;
  d.usarESPNOW = idEsp(b) > 0;
  d.usarRF     = rf || (d.usarRF && d.ip.length());   // un vigilado puede llevar los dos
  if (d.usarESPNOW) d.numBoton = idEsp(b);
  if (rf) { d.codigoRF = codigoDe(b); d.codigoRFon = b.rfoff ? b.rfon : 0; }
}

static void ponerEnchufe(BotonWeb& b, const Dispositivo& d) {
  if (d.usarESPNOW && b.tipo == BOTON_AMBOS) b.id = d.numBoton;
  else if (d.usarESPNOW) {
    if (b.tipo != BOTON_TABLERO || b.tab || d.numBoton > 36) b.tipo = BOTON_ESPNOW;
    b.id = d.numBoton; b.rfon = b.rfoff = 0;
  } else {
    if (!esRF(b.tipo)) b.tipo = perif.rf ? BOTON_RF_PROPIO : BOTON_RF;
    b.id = 0;
    b.rfon  = d.codigoRFon ? d.codigoRFon : d.codigoRF;
    b.rfoff = d.codigoRFon ? d.codigoRF : 0;
  }
  b.estado = EST_NOSE;
  b.tab = 0;                                     // ya no es como en el tablero
}

static Dispositivo vacio() {
  Dispositivo d = {};
  d.numBoton = 1; d.estadoESP = true; d.puerto = 80;
  d.maxFallos = DEF_MAX_FALLOS; d.tApagado = DEF_T_APAGADO; d.tGracia = DEF_T_GRACIA;
  return d;
}

static bool ponerAparato(int i, const Dispositivo& d) {
  xSemaphoreTake(watchdogMutex, portMAX_DELAY);
  dispositivos[i] = d;
  xSemaphoreGive(watchdogMutex);
  return guardarDispositivoNVS(i);
}

static void quitarBoton(int n) {
  for (int k = n; k < numBotones - 1; k++) botones[k] = botones[k + 1];
  numBotones--;
}

static bool usadoPorOtro(const BotonWeb& b, int menos) {
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) if (i != menos && mismoEnchufe(dispositivos[i], b)) return true;
  return false;
}

// El aparato i (o el título) pasa al final de la lista
static void alFinal(int cual) {
  int k = 0;
  while (k < MAX_ORDEN && ordenVista[k] != cual) k++;
  for (; k < MAX_ORDEN - 1; k++) ordenVista[k] = ordenVista[k + 1];
  ordenVista[MAX_ORDEN - 1] = cual;
}

// Los que se crean solos van al grupo «BOTONES» (si se usan grupos), no al último que haya
static void alGrupoBotones(int cual) {
  bool usa = false;
  int g = -1, libre = -1;
  for (int k = 0; k < MAX_GRUPOS; k++) {
    if (tituloGrupo[k].length() == 0) { if (libre < 0) libre = k; continue; }
    usa = true;
    if (tituloGrupo[k] == "BOTONES") g = k;
  }
  if (usa && g < 0 && libre >= 0) { g = libre; tituloGrupo[g] = "BOTONES"; alFinal(MAX_DISPOSITIVOS + g); }
  alFinal(cual);
  if (g < 0) return;
  int p = 0;                                     // hasta el siguiente título, o el primer hueco vacío
  while (ordenVista[p] != MAX_DISPOSITIVOS + g) p++;
  for (p++; p < MAX_ORDEN - 1; p++) {
    int o = ordenVista[p];
    if (o >= MAX_DISPOSITIVOS ? tituloGrupo[o - MAX_DISPOSITIVOS].length() > 0 : !hayAparato(dispositivos[o])) break;
  }
  for (int k = MAX_ORDEN - 1; k > p; k--) ordenVista[k] = ordenVista[k - 1];
  ordenVista[p] = cual;
}

// Crea lo que falte a un lado y a otro. Devuelve cuántas cosas ha creado.
int enlazarTodo() {
  int creados = 0;
  bool orden = false, botonesNuevos = false;
  // Si un aparato con IP ha tomado el enchufe de uno sin IP, eran el mismo
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    if (dispositivos[i].ip.length() || !conEnchufe(dispositivos[i])) continue;
    int n = botonDeAparato(dispositivos[i]);
    if (n >= 0 && dispositivos[aparatoDeBoton(botones[n])].ip.length()) ponerAparato(i, vacio());
  }
  int libres = 0;
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) libres += !hayAparato(dispositivos[i]);
  for (int n = 0; n < numBotones; n++) {
    const BotonWeb& b = botones[n];
    if (deFabrica(b) || !conEnchufe(b) || aparatoDeBoton(b) >= 0) continue;
    if (b.tab && libres <= 10) continue;         // sitio para los que pongas tú; desde 🎛️ Botones funciona igual
    libres--;
    int i = 0;
    while (i < MAX_DISPOSITIVOS && hayAparato(dispositivos[i])) i++;
    if (i == MAX_DISPOSITIVOS) { anadirLog(b.nombre, "⚠️ No cabe en 📡 Aparatos: ya hay " + String(MAX_DISPOSITIVOS)); break; }
    Dispositivo d = vacio();
    d.nombre = b.nombre;
    ponerEnchufe(d, b);
    if (!ponerAparato(i, d)) anadirLog(d.nombre, "❌ No se ha podido guardar en la memoria: se perderá al reiniciar");
    alGrupoBotones(i);
    orden = true;
    creados++;
  }
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    const Dispositivo& d = dispositivos[i];
    if (!conEnchufe(d)) continue;
    int n = botonDeAparato(d);
    if (n >= 0) {                                // un «Botón 7» toma el nombre del aparato
      if (deFabrica(botones[n])) { botones[n].nombre = nombreBoton(d); botonesNuevos = true; }
      continue;
    }
    if (d.usarESPNOW && (d.numBoton == 64 || d.numBoton == 127)) continue;   // los usan los tableros
    if (numBotones >= MAX_BOTONES) { anadirLog(d.nombre, "⚠️ No cabe en 🎛️ Botones: ya hay " + String(MAX_BOTONES)); break; }
    BotonWeb b = {};
    b.nombre = nombreBoton(d);
    b.tipo = d.usarESPNOW ? BOTON_ESPNOW : BOTON_IR;    // el RF lo decide ponerEnchufe
    ponerEnchufe(b, d);
    botones[numBotones++] = b;
    botonesNuevos = true;
    creados++;
  }
  if (orden) guardarOrdenNVS();
  if (botonesNuevos) guardarBotonesNVS();
  return creados;
}

// Al arrancar. La primera vez junta lo que estaba creado por duplicado.
void enlazarAlArrancar() {
  Preferences p;
  if (!p.begin("wdestado", false)) return;
  bool primera = !p.isKey("unidos");
  p.end();
  if (primera) for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    Dispositivo d = dispositivos[i];
    int n = botonDeAparato(d);
    if (d.ip.length() || n < 0) continue;
    int j = 0;                                   // ¿otro aparato sin IP, antes, con este enchufe?
    while (j < i && (dispositivos[j].ip.length() || !mismoEnchufe(dispositivos[j], botones[n]))) j++;
    if (j < i) {
      anadirLog(d.nombre, "🔗 Estaba repetido (mismo enchufe que «" + dispositivos[j].nombre + "»): se queda uno");
      ponerAparato(i, vacio());
    } else if (!deFabrica(botones[n]) && nombreBoton(d) != botones[n].nombre) {
      anadirLog(d.nombre, "🔗 Ahora se llama «" + botones[n].nombre + "», como su botón");
      d.nombre = botones[n].nombre;
      ponerAparato(i, d);
    }
  }
  int c = enlazarTodo();
  if (c) anadirLog("SISTEMA", "🔗 Aparatos y botones unidos: " + String(c) + " que faltaban");
  if (primera && p.begin("wdestado", false)) { p.putBool("unidos", true); p.end(); }
}

// Guardar la página 🎛️ Botones. Cada línea acaba en «|número que tenía» (-1 = nuevo).
String guardarBotonesWeb(const String& texto) {
  std::unique_ptr<BotonWeb[]> antes(new (std::nothrow) BotonWeb[numBotones + 1]);
  if (!antes) return "No hay memoria libre ahora mismo. Prueba otra vez";
  static int16_t suBoton[MAX_DISPOSITIVOS];
  int nAntes = numBotones, ahora[MAX_BOTONES];
  for (int i = 0; i < nAntes; i++) { antes[i] = botones[i]; ahora[i] = -1; }
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) suBoton[i] = botonDeAparato(dispositivos[i]);

  String error = ponerBotones(texto);
  if (error.length()) return error;
  for (int n = 0, ini = 0; n < numBotones; n++) {
    int fin = texto.indexOf(';', ini);
    if (fin < 0) fin = texto.length();
    String linea = texto.substring(ini, fin);
    int barras = 0;
    for (unsigned k = 0; k < linea.length(); k++) barras += linea[k] == '|';
    int de = barras == 6 ? linea.substring(linea.lastIndexOf('|') + 1).toInt() : -1;
    if (de >= 0 && de < nAntes) ahora[de] = n;
    ini = fin + 1;
  }
  // El enchufe de un aparato con IP no se puede quitar: se quedaría sin poder reiniciarse
  for (int i = 0; i < MAX_DISPOSITIVOS && !error.length(); i++) {
    const Dispositivo& d = dispositivos[i];
    if (suBoton[i] < 0 || d.ip.length() == 0) continue;
    int n = ahora[suBoton[i]];
    if (n < 0 && botonDeAparato(d) < 0) error = "«" + antes[suBoton[i]].nombre + "» es el enchufe de «" + (d.nombre.length() ? d.nombre : d.ip) + "». Quítaselo antes en 📡 Aparatos";
    if (n >= 0 && !conEnchufe(botones[n]) && botonDeAparato(d) < 0) error = "«" + botones[n].nombre + "» es el enchufe de «" + (d.nombre.length() ? d.nombre : d.ip) + "»: no puede ir por infrarrojos";
  }
  if (error.length()) {
    for (int i = 0; i < nAntes; i++) botones[i] = antes[i];
    numBotones = nAntes;
    return error;
  }
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    if (suBoton[i] < 0) continue;
    if (ahora[suBoton[i]] >= 0 && !conEnchufe(botones[ahora[suBoton[i]]]) && botonDeAparato(dispositivos[i]) >= 0 && dispositivos[i].ip.length()) continue;   // su enchufe lo lleva ya otro botón
    Dispositivo d = dispositivos[i];
    const BotonWeb& viejo = antes[suBoton[i]];
    int n = ahora[suBoton[i]];
    if (n < 0) {                                 // botón quitado: fuera también su aparato sin IP
      if (d.ip.length() == 0 && botonDeAparato(d) < 0) ponerAparato(i, vacio());
      continue;
    }
    bool cambia = !mismoEnchufe(d, botones[n]) || (d.usarRF && !d.usarESPNOW && (botones[n].rfon != viejo.rfon || botones[n].rfoff != viejo.rfoff));
    if (d.ip.length() == 0 && !conEnchufe(botones[n])) { ponerAparato(i, vacio()); continue; }
    // Otro tablero sigue teniendo ese enchufe: el aparato se queda con él
    if (cambia && botones[n].tab && d.ip.length() == 0 && botonDeAparato(d) >= 0) { n = botonDeAparato(d); cambia = false; }
    if (d.ip.length() == 0 && !cambia) n = botonDeAparato(d);   // con varios tableros, el nombre del primero
    if (cambia && botones[n].tab && d.ip.length() == 0) {        // ese enchufe ya lo tiene otro aparato
      int otro = aparatoDeBoton(botones[n]);
      if (otro >= 0 && otro != i) { ponerAparato(i, vacio()); continue; }
    }
    if (cambia) ponerEnchufe(d, botones[n]);
    bool nombre = d.ip.length() == 0 && nombreBoton(d) != botones[n].nombre;
    if (nombre) d.nombre = botones[n].nombre;
    if (cambia || nombre) { ponerAparato(i, d); if (cambia) ponerAdrede(i, false); }
  }
  bool ok = guardarBotonesNVS();
  enlazarTodo();
  return ok ? String() : String("No caben en la memoria: se perderán al reiniciar");
}

// Después de guardar el aparato i en la página 📡 Aparatos. «antes» = cómo estaba.
// Su botón le sigue si es suyo: el aparato no tiene IP, o se llaman igual. Si el botón
// tiene otro nombre (número cruzado, o un enchufe con más cosas), no se toca.
void aparatoCambiado(int i, const Dispositivo& antes) {
  const Dispositivo& d = dispositivos[i];
  int n = botonDeAparato(antes);
  bool suyo = n >= 0 && (antes.ip.length() == 0 || botones[n].nombre == nombreBoton(antes));
  bool cambio = false;
  if (suyo && !mismoEnchufe(d, botones[n]) && !usadoPorOtro(botones[n], i)) {
    if (!conEnchufe(d)) { for (; n >= 0; n = botonDeAparato(antes)) quitarBoton(n); }   // quitado, de todos los tableros
    else if (botones[n].tab) {}                                      // el del tablero no se toca: manda el tablero
    else if (botonDeAparato(d) >= 0) quitarBoton(n);                 // ya hay uno con el nuevo
    else ponerEnchufe(botones[n], d);                                // otro número o código
    cambio = true;
  }
  n = botonDeAparato(d);
  if (n >= 0) {
    if (botones[n].nombre != nombreBoton(d) && !usadoPorOtro(botones[n], i) && (d.ip.length() == 0 || (suyo && botones[n].nombre == nombreBoton(antes)))) { botones[n].nombre = nombreBoton(d); cambio = true; }
    bool otroCodigo = !d.usarESPNOW && (antes.codigoRF != d.codigoRF || antes.codigoRFon != d.codigoRFon) && botones[n].rfoff != (d.codigoRFon ? d.codigoRF : 0);
    if (!botones[n].tab && (otroCodigo || (!d.usarESPNOW && d.codigoRFon && botones[n].rfon != d.codigoRFon))) { ponerEnchufe(botones[n], d); cambio = true; }
  }
  if (cambio) guardarBotonesNVS();
}
