#include "WatchdogWeb.h"
#include <Preferences.h>
#include "WatchdogRegistro.h"

// ============================================================
// 🎛️ BOTONES — encender y apagar periféricos a mano (página /botones)
// Cada botón manda una orden ESP-NOW (el enchufe contesta) o un código RF.
// ============================================================
BotonWeb botones[MAX_BOTONES];
int      numBotones = 0;

// Lo último que se sabe de cada enchufe ESP-NOW, lo cambie quien lo cambie
// (este Watchdog, un tablero, la Alexa...): se escucha en OnDataRecv
volatile uint8_t estadoID[256];

// Aparatos vigilados que has apagado TÚ con un botón: no se vigilan, o el
// Watchdog creería que se han colgado y los volvería a encender
bool          apagadoAdrede[MAX_DISPOSITIVOS];
bool          seFue[MAX_DISPOSITIVOS];
unsigned long adredeDesde[MAX_DISPOSITIVOS];

static void guardarAdrede() {
  uint64_t m = 0;
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) if (apagadoAdrede[i]) m |= 1ULL << i;
  Preferences p;
  if (!p.begin("wdestado", false)) return;
  p.putBytes("adrede64", &m, sizeof(m));
  p.end();
}

void ponerAdrede(int i, bool apagado) {
  if (apagadoAdrede[i] == apagado) return;
  xSemaphoreTake(watchdogMutex, portMAX_DELAY);
  apagadoAdrede[i]     = apagado;
  adredeDesde[i]       = millis();
  fallosActuales[i]    = 0;
  reiniciosSeguidos[i] = 0;
  ultimoResultado[i]   = R_SIN_MIRAR;
  seFue[i]             = false;
  enGracia[i]          = !apagado;      // al encenderlo, tiempo para arrancar
  tiempoReinicio[i]    = millis();
  confirmado[i]        = 0;
  xSemaphoreGive(watchdogMutex);
  guardarAdrede();
}

// Marcado 🔒 Siempre encendido y sabemos encenderlo (con un solo código RF no se sabe si se enciende o se apaga)
static bool sabeEncender(const Dispositivo& d) {
  return d.activo && (d.usarESPNOW || (d.usarRF && d.codigoRF && d.codigoRFon && d.codigoRFon != d.codigoRF));
}

// En las horas en que su horario lo quiere apagado, la marca no vale
bool vuelveSolo(int i) {
  return !reservaCallada() && apagadoAdrede[i] && exigido[i] != EXIGE_APAGADO && (dispositivos[i].siempre || exigido[i] == EXIGE_ENCENDIDO) && sabeEncender(dispositivos[i]) && !enPausa(i);
}

// ── Guardar y leer: "nombre|tipo|id|rfon|rfoff|tab;nombre|..." ───
// tab = tablero × 100 + botón (0 = hecho a mano)
String lineaBoton(const BotonWeb& b) {
  return b.nombre + "|" + String(b.tipo) + "|" + String(b.id) + "|" + String(b.rfon) + "|" + String(b.rfoff) + "|" + String(b.tab ? b.nt * 100 + b.tab : 0);
}

String botonesTexto(int cuales) {                // 0 todos, 1 los de los tableros, 2 los hechos a mano
  String t;
  for (int i = 0; i < numBotones; i++)
    if (cuales == 0 || (botones[i].tab > 0) == (cuales == 1)) t += (t.length() ? ";" : "") + lineaBoton(botones[i]);
  return t;
}

// Devuelve "" si todo está bien, o qué está mal (y entonces no cambia nada)
String ponerBotones(const String& texto) {
  int caben = 1;                                  // solo un momento: fija gastaba 6 KB siempre
  for (unsigned k = 0; k < texto.length(); k++) caben += texto[k] == ';';
  std::unique_ptr<BotonWeb[]> nuevos(new (std::nothrow) BotonWeb[min(caben, MAX_BOTONES)]);
  if (!nuevos) return "No hay memoria libre ahora mismo. Prueba otra vez";
  int n = 0, ini = 0, mano = 0;
  while (ini < (int)texto.length()) {
    int fin = texto.indexOf(';', ini);
    if (fin < 0) fin = texto.length();
    String linea = texto.substring(ini, fin);
    ini = fin + 1;
    String c[6];
    int campo = 0, a = 0;
    for (int k = 0; k <= (int)linea.length() && campo < 6; k++)
      if (k == (int)linea.length() || linea[k] == '|') { c[campo++] = linea.substring(a, k); a = k + 1; }
    BotonWeb b;
    b.nombre = limpiarTexto(c[0]);
    long tipo = c[1].toInt();
    b.tipo   = tipo >= BOTON_ESPNOW && tipo <= BOTON_AMBOS ? tipo : BOTON_ESPNOW;
    long id  = c[2].toInt();
    b.rfon   = strtoul(c[3].c_str(), nullptr, 10);
    b.rfoff  = strtoul(c[4].c_str(), nullptr, 10);
    b.estado = 0;
    int tab  = c[5].toInt();
    b.nt     = constrain(tab / 100, 0, MAX_LEIDOS - 1);
    b.tab    = tab % 100 <= 36 ? tab % 100 : 0;
    if (!b.tab) mano++;
    if (n >= MAX_BOTONES || mano > MAX_A_MANO) return "Caben " + String(MAX_A_MANO) + " botones hechos a mano como mucho";
    bool conId = b.tipo == BOTON_ESPNOW || b.tipo == BOTON_AMBOS;
    if (b.nombre.length() == 0)  return "Hay un botón sin nombre";
    if (b.nombre.length() > 72)  return "El nombre «" + b.nombre + "» es demasiado largo";
    if (conId && (id < 1 || id > 255)) return "«" + b.nombre + "»: el número de enchufe va del 1 al 255";
    if (conId && (id == 64 || id == 127)) return "«" + b.nombre + "»: el " + String(id) + " lo usan los tableros para otra cosa. Pon otro número";
    bool conCodigo = esRF(b.tipo) || b.tipo == BOTON_IR || b.tipo == BOTON_AMBOS;
    if (!conCodigo) { b.rfon = 0; if (b.tipo != BOTON_TABLERO || !b.tab || b.rfoff > 255) b.rfoff = 0; }   // rfoff: ver idEsp()
    if (conCodigo && b.rfon == 0 && b.rfoff == 0) return "«" + b.nombre + "»: falta el código";
    if (b.tipo == BOTON_TABLERO && (id < 1 || id > 36)) return "«" + b.nombre + "»: los botones del tablero van del 1 al 36";
    if ((esRF(b.tipo) || b.tipo == BOTON_AMBOS) && (b.rfon > 0xFFFFFF || b.rfoff > 0xFFFFFF)) return "«" + b.nombre + "»: el código RF es demasiado grande";
    // En RF, el botón del tablero que tiene ese código lo dice el tablero al mandarlo
    b.id = !conCodigo || conId ? id : b.tipo == BOTON_RF && b.tab ? b.tab : (b.tipo == BOTON_RF && numBotones == 0 && id >= 0 && id <= 36) ? id : 0;
    // Conservar lo que se sabía de los que no han cambiado
    for (int k = 0; k < numBotones; k++)
      if (botones[k].tipo == b.tipo && ((conCodigo && !conId) || botones[k].id == b.id) && botones[k].rfon == b.rfon && botones[k].rfoff == b.rfoff && (b.tipo != BOTON_TABLERO || (botones[k].tab > 0) == (b.tab > 0 && botones[k].nt == b.nt))) { b.estado = botones[k].estado; if (!b.tab) b.id = botones[k].id; }
    nuevos[n++] = b;
  }
  for (int i = 0; i < n; i++) botones[i] = nuevos[i];
  numBotones = n;
  refrescarRutas();
  return "";
}

bool guardarBotonesNVS() {
  repasarHorarios = true;
  refrescarRutas();
  Preferences p;
  if (!p.begin("wdestado", false)) return false;
  bool ok = true;
  String t = botonesTexto(2);
  if (t.length()) ok = p.putString("botones", t) > 0;
  else if (p.isKey("botones")) ok = p.remove("botones");
  p.end();
  t = botonesTexto(1);
  t = t.length() || leidosTexto() != ";;;" ? leidosTexto() + "\n" + t : String();
  return listaGuardar(t.c_str(), t.length()) && ok;
}

// La primera vez, completar hasta 30 botones ya hechos: ESP-NOW, con números del 100 en
// adelante que no use nadie (el 127 es de los tableros). Los que ya había no se tocan.
static void crearBotonesDeFabrica() {
  Preferences p;
  if (!p.begin("wdestado", false)) return;
  bool hecho = p.isKey("btn30");
  if (!hecho) p.putBool("btn30", true);
  p.end();
  if (hecho) return;
  for (int id = 100; id < 255 && numBotones < 30; id++) {
    bool usado = id == 127;
    for (int i = 0; i < numBotones; i++) usado |= botones[i].tipo == BOTON_ESPNOW && botones[i].id == id;
    for (int i = 0; i < MAX_DISPOSITIVOS; i++) usado |= dispositivos[i].usarESPNOW && dispositivos[i].numBoton == id;
    if (usado) continue;
    BotonWeb& b = botones[numBotones];
    b.nombre = "Botón " + String(numBotones + 1);
    b.tipo = BOTON_ESPNOW; b.id = id; b.rfon = b.rfoff = 0; b.estado = EST_NOSE; b.tab = b.nt = 0;
    numBotones++;
  }
  guardarBotonesNVS();
}

void cargarBotonesNVS() {
  Preferences p;
  if (!p.begin("wdestado", true)) return;
  String t = p.isKey("botones") ? p.getString("botones", "") : String();
  uint64_t m = 0;
  if (p.isKey("adrede64")) p.getBytes("adrede64", &m, sizeof(m));
  p.end();
  char* l = (char*)malloc(LISTA_MAX + 1);        // no cabe en la pila
  if (l) listaLeer(l);
  String lista = l ? l : "";
  free(l);
  int f = lista.indexOf('\n');
  ponerLeidos(f < 0 ? String() : lista.substring(0, f));
  lista = lista.substring(f + 1);
  ponerBotones(lista + (lista.length() && t.length() ? ";" : "") + t);
  crearBotonesDeFabrica();
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) { apagadoAdrede[i] = (m & (1ULL << i)) != 0; seFue[i] = true; }
}

// ── ¿Qué aparatos vigilados alimenta el enchufe de este botón? ─
bool esSuEnchufe(const BotonWeb& b, const Dispositivo& d) {
  if (d.ip.length() == 0) return false;
  if (idEsp(b)) return d.usarESPNOW && d.numBoton == idEsp(b);
  if (!esRF(b.tipo)) return false;
  // RF: solo con dos códigos distintos se sabe si se está encendiendo o apagando
  return d.usarRF && d.codigoRF && b.rfon && b.rfoff && b.rfon != b.rfoff && d.codigoRF == b.rfoff;
}

// ¿Los dos mueven el mismo enchufe?
bool mismoMando(const BotonWeb& a, const BotonWeb& b) {
  uint32_t ca = esRF(a.tipo) || a.tipo == BOTON_AMBOS ? (a.rfoff ? a.rfoff : a.rfon) : 0;
  uint32_t cb = esRF(b.tipo) || b.tipo == BOTON_AMBOS ? (b.rfoff ? b.rfoff : b.rfon) : 0;
  return (idEsp(a) && idEsp(a) == idEsp(b)) || (ca && ca == cb);
}

// Un botón copiado de un tablero lo pulsa su tablero, que es el que está cerca del aparato.
// Si está apagado, otro que tenga ese mismo enchufe.
static int porSuTablero(const BotonWeb& b, bool encender, String& quien) {
  const char* on = encender ? "&on=1" : "&on=0";
  int r = pedirAlTablero(b.nt, "/botonPon?b=" + String(b.tab) + on, quien);
  if (r != ENVIO_NO) return r;
  String fallos = quien;
  bool visto[MAX_LEIDOS] = {};
  visto[b.nt] = true;
  for (int k = 0; k < numBotones; k++) {
    const BotonWeb& o = botones[k];
    if (!o.tab || visto[o.nt] || !mismoMando(o, b) || o.tipo == BOTON_ESPNOW) continue;
    visto[o.nt] = true;
    r = pedirAlTablero(o.nt, "/botonPon?b=" + String(o.tab) + on, quien);
    if (r != ENVIO_NO) return r;
    fallos += "; " + quien;
  }
  quien = fallos;
  return ENVIO_NO;
}

// Pulsar un botón. Devuelve "" si se ha mandado, o por qué no.
static String pulsar(BotonWeb& b, bool encender, bool* confirma, String& aviso) {
  *confirma = false;
  bool afecta[MAX_DISPOSITIVOS] = {}, alimenta[MAX_DISPOSITIVOS] = {};
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    const Dispositivo& d = dispositivos[i];
    if (!esSuEnchufe(b, d)) continue;
    if (esperandoReencender[i] || pedirReinicio[i]) return "«" + d.nombre + "» se está reiniciando ahora mismo. Espera unos segundos";
    afecta[i]   = true;
    alimenta[i] = esRF(b.tipo) ? encender : encender == d.estadoESP;
  }
  bool antes[MAX_DISPOSITIVOS];
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) antes[i] = apagadoAdrede[i];
  // Primero se apunta que lo apagas tú y luego se corta: así la vigilancia no se adelanta
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) if (afecta[i] && !alimenta[i]) {
    ponerAdrede(i, true);
    aviso = vuelveSolo(i) ? "🔒 «" + dispositivos[i].nombre + "» tiene que estar encendido: volverá solo en 1 minuto. Para dejarlo apagado, ponlo en pausa"
                          : "Mientras esté apagado, «" + dispositivos[i].nombre + "» no se vigila";
  }

  int enviado;
  String quien, porOtro;
  if (b.tipo == BOTON_ESPNOW) {
    // El de un tablero lo manda su tablero, que está cerca; si está apagado, otro que lo tenga o
    // el propio Watchdog. El hecho a mano, al revés: primero el Watchdog
    enviado = b.tab && espPorTablero(b.id, encender, b.nt, false, confirma, porOtro) ? ENVIO_SI : ENVIO_NO;
    if (enviado == ENVIO_NO) {
      quien = "la radio ESP-NOW no ha podido";
      if (enviarESPNOWseguro(b.id * 2 - (encender ? 1 : 0), confirma)) enviado = ENVIO_SI;
      if (b.tab) porOtro = "el Watchdog (su tablero no contesta)";
      else if (!*confirma && espPorTablero(b.id, encender, 0, false, confirma, porOtro)) enviado = ENVIO_SI;
    }
  } else if (b.tab) {
    enviado = porSuTablero(b, encender, quien);
    if (enviado == ENVIO_NO && b.tipo == BOTON_AMBOS && enviarESPNOWseguro(b.id * 2 - (encender ? 1 : 0), confirma)) {
      quien = "el Watchdog, solo por ESP-NOW (la RF no ha salido: " + quien + ")";
      enviado = ENVIO_SI;
    } else if (enviado == ENVIO_SI) {
      if (idEsp(b)) estadoID[idEsp(b)] = encender ? EST_ON : EST_OFF;
      for (int k = 0; k < numBotones; k++) if (mismoMando(botones[k], b)) botones[k].estado = encender ? EST_ON : EST_OFF;
      b.estado = encender ? EST_ON : EST_OFF;
    }
  } else if (b.tipo == BOTON_AMBOS) {
    // Lo hace un tablero, que manda las dos cosas. Si no hay, o en él ese código no es de
    // ningún botón, el ESP-NOW lo manda el Watchdog
    int boton = 0;
    uint32_t cod = encender ? (b.rfon ? b.rfon : b.rfoff) : (b.rfoff ? b.rfoff : b.rfon);
    enviado = enviarRF(cod, quien, encender, &boton, nullptr, RF_POR_CUALQUIERA);
    if (boton) estadoID[b.id] = encender ? EST_ON : EST_OFF;
    else if (enviarESPNOWseguro(b.id * 2 - (encender ? 1 : 0), confirma)) {
      quien = enviado == ENVIO_SI ? "el Watchdog por ESP-NOW y " + quien + " por RF" : "el Watchdog, solo por ESP-NOW (la RF no ha salido: " + quien + ")";
      enviado = ENVIO_SI;
    }
  } else if (b.tipo == BOTON_TABLERO) {
    enviado = pedirATablero("/botonPon?b=" + String(b.id) + "&on=" + (encender ? "1" : "0"), quien);
    if (enviado == ENVIO_SI) b.estado = encender ? EST_ON : EST_OFF;
  } else {
    uint32_t cod = encender ? (b.rfon ? b.rfon : b.rfoff) : (b.rfoff ? b.rfoff : b.rfon);
    bool dosCodigos = b.rfon && b.rfoff && b.rfon != b.rfoff, queda = encender;
    int boton = 0;
    enviado = b.tipo == BOTON_IR ? enviarIR(cod, quien) : enviarRF(cod, quien, dosCodigos || b.id ? encender : -1, &boton, &queda, b.tipo == BOTON_RF ? RF_POR_TABLERO : RF_POR_WATCHDOG);
    if (enviado == ENVIO_SI) {
      b.estado = dosCodigos || boton ? (queda ? EST_ON : EST_OFF) : EST_NOSE;
      if (b.tipo == BOTON_RF && b.id != boton) { b.id = boton; guardarBotonesNVS(); }
    }
  }
  if (enviado != ENVIO_SI) {
    if (enviado == ENVIO_DUDA) b.estado = EST_NOSE;
    // No ha salido: el aparato sigue como estaba, así que se sigue vigilando
    else for (int i = 0; i < MAX_DISPOSITIVOS; i++) if (afecta[i] && !alimenta[i] && !antes[i]) ponerAdrede(i, false);
    anadirLog(b.nombre, "🎛️ Orden sin hacer: " + quien);
    return "No se ha podido: " + quien;
  }
  if (aviso.length() == 0) aviso = avisoHorario(b, encender);
  if (porOtro.length()) aviso = (b.tab ? "Lo ha mandado: " : "El enchufe no contestaba al Watchdog: se lo ha mandado también ") + porOtro + (aviso.length() ? ". " + aviso : "");
  if (b.tipo != BOTON_ESPNOW) aviso = "Lo ha mandado: " + quien + (aviso.length() ? ". " + aviso : "");
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) if (afecta[i] && alimenta[i]) ponerAdrede(i, false);
  // Con un solo código no manda lo que se pide, sino cómo queda (y a veces no se sabe)
  bool codigo = !b.tab && (esRF(b.tipo) || b.tipo == BOTON_IR);
  const char* que = !codigo ? (encender ? "Encendido" : "Apagado") : b.estado == EST_ON ? "Encendido" : b.estado == EST_OFF ? "Apagado" : "Pulsado (no se sabe cómo queda)";
  anadirLog(b.nombre, String("🎛️ ") + que + " " + origenOrden + (b.tipo != BOTON_ESPNOW ? ", por " + quien : porOtro.length() ? (b.tab ? ", por " : ", también por ") + porOtro : String()) +
            (b.tipo == BOTON_ESPNOW ? (*confirma ? " (confirmado)" : " (el enchufe no ha confirmado)") : ""));
  return "";
}

String pulsarBoton(int n, bool encender, bool* confirma, String& aviso) { return pulsar(botones[n], encender, confirma, aviso); }

// 🔃 «Está al revés»: cambia lo que pone, sin mandar nada al enchufe. Las luces compartidas
// (WatchdogSincro.cpp) lo ven como un cambio más y se lo pasan a los tableros
String corregirEstado(int n, bool encendido) {
  BotonWeb& b = botones[n];
  uint8_t e = encendido ? EST_ON : EST_OFF;
  if (!seSabeComoQueda(b)) return "«" + b.nombre + "» tiene un solo código: cambia cada vez y no se sabe cómo está";
  if (idEsp(b) && (b.tipo != BOTON_TABLERO || b.tab)) estadoID[idEsp(b)] = e;
  for (int k = 0; k < numBotones; k++) if (k == n || mismoMando(botones[k], b)) botones[k].estado = e;
  uint8_t queda = estadoBoton(b);
  if ((queda == EST_ON || queda == EST_ON_CONF) != encendido) return "Ese botón lo lleva un tablero: corrígelo en él, en Diagnóstico NVS";
  anadirLog(b.nombre, String("🔃 Corregido a mano, sin mandar nada: está ") + (encendido ? "encendido" : "apagado"));
  return "";
}

// Un aparato sin IP (no se puede vigilar): solo se enciende y se apaga, con su botón
String pulsarAparato(int i, bool encender, bool* confirma, String& aviso) {
  int n = botonDeAparato(dispositivos[i]);
  if (n < 0) return "«" + dispositivos[i].nombre + "» no tiene botón. Guárdalo otra vez en 📡 Aparatos";
  return pulsar(botones[n], encender, confirma, aviso);
}
