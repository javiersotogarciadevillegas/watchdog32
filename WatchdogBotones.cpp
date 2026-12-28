#include "WatchdogWeb.h"
#include <Preferences.h>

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
  enGracia[i]          = !apagado;      // al encenderlo, tiempo para arrancar
  tiempoReinicio[i]    = millis();
  confirmado[i]        = 0;
  xSemaphoreGive(watchdogMutex);
  guardarAdrede();
}

// ── Guardar y leer: "nombre|tipo|id|rfon|rfoff;nombre|..." ───
String botonesTexto() {
  String t;
  for (int i = 0; i < numBotones; i++) {
    const BotonWeb& b = botones[i];
    if (i) t += ";";
    t += b.nombre + "|" + String(b.tipo) + "|" + String(b.id) + "|" + String(b.rfon) + "|" + String(b.rfoff);
  }
  return t;
}

// Devuelve "" si todo está bien, o qué está mal (y entonces no cambia nada)
String ponerBotones(const String& texto) {
  static BotonWeb nuevos[MAX_BOTONES];
  int n = 0, ini = 0;
  while (ini < (int)texto.length()) {
    int fin = texto.indexOf(';', ini);
    if (fin < 0) fin = texto.length();
    String linea = texto.substring(ini, fin);
    ini = fin + 1;
    if (n >= MAX_BOTONES) return "Caben " + String(MAX_BOTONES) + " botones como mucho";
    String c[5];
    int campo = 0, a = 0;
    for (int k = 0; k <= (int)linea.length() && campo < 5; k++)
      if (k == (int)linea.length() || linea[k] == '|') { c[campo++] = linea.substring(a, k); a = k + 1; }
    BotonWeb b;
    b.nombre = limpiarTexto(c[0]);
    b.tipo   = c[1].toInt() == 1 ? BOTON_RF : BOTON_ESPNOW;
    long id  = c[2].toInt();
    b.rfon   = strtoul(c[3].c_str(), nullptr, 10);
    b.rfoff  = strtoul(c[4].c_str(), nullptr, 10);
    b.estado = 0;
    if (b.nombre.length() == 0)  return "Hay un botón sin nombre";
    if (b.nombre.length() > 72)  return "El nombre «" + b.nombre + "» es demasiado largo";
    if (b.tipo == BOTON_ESPNOW && (id < 1 || id > 255)) return "«" + b.nombre + "»: el número de enchufe va del 1 al 255";
    if (b.tipo == BOTON_ESPNOW && (id == 64 || id == 127)) return "«" + b.nombre + "»: el " + String(id) + " lo usan los tableros para otra cosa. Pon otro número";
    if (b.tipo == BOTON_RF && b.rfon == 0 && b.rfoff == 0) return "«" + b.nombre + "»: falta el código RF";
    if (b.rfon > 0xFFFFFF || b.rfoff > 0xFFFFFF) return "«" + b.nombre + "»: el código RF es demasiado grande";
    b.id = b.tipo == BOTON_ESPNOW ? id : 0;
    // Conservar lo que se sabía de los de RF que no han cambiado
    for (int k = 0; k < numBotones; k++)
      if (b.tipo == BOTON_RF && botones[k].tipo == BOTON_RF && botones[k].rfon == b.rfon && botones[k].rfoff == b.rfoff) b.estado = botones[k].estado;
    nuevos[n++] = b;
  }
  for (int i = 0; i < n; i++) botones[i] = nuevos[i];
  numBotones = n;
  return "";
}

bool guardarBotonesNVS() {
  Preferences p;
  if (!p.begin("wdestado", false)) return false;
  bool ok = true;
  if (numBotones) ok = p.putString("botones", botonesTexto()) > 0;
  else if (p.isKey("botones")) ok = p.remove("botones");
  p.end();
  return ok;
}

void cargarBotonesNVS() {
  Preferences p;
  if (!p.begin("wdestado", true)) return;
  String t = p.isKey("botones") ? p.getString("botones", "") : String();
  uint64_t m = 0;
  if (p.isKey("adrede64")) p.getBytes("adrede64", &m, sizeof(m));
  p.end();
  ponerBotones(t);
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) apagadoAdrede[i] = (m & (1ULL << i)) != 0;
}

// ── ¿Qué aparatos vigilados alimenta el enchufe de este botón? ─
static bool esSuEnchufe(const BotonWeb& b, const Dispositivo& d) {
  if (d.ip.length() == 0) return false;
  if (b.tipo == BOTON_ESPNOW) return d.usarESPNOW && d.numBoton == b.id;
  // RF: solo con dos códigos distintos se sabe si se está encendiendo o apagando
  return d.usarRF && d.codigoRF && b.rfon && b.rfoff && b.rfon != b.rfoff && d.codigoRF == b.rfoff;
}

// Pulsar un botón. Devuelve "" si se ha mandado, o por qué no.
String pulsarBoton(int n, bool encender, bool* confirma, String& aviso) {
  *confirma = false;
  const BotonWeb& b = botones[n];
  bool afecta[MAX_DISPOSITIVOS] = {}, alimenta[MAX_DISPOSITIVOS] = {};
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    const Dispositivo& d = dispositivos[i];
    if (!esSuEnchufe(b, d)) continue;
    if (esperandoReencender[i] || pedirReinicio[i]) return "«" + d.nombre + "» se está reiniciando ahora mismo. Espera unos segundos";
    afecta[i]   = true;
    alimenta[i] = b.tipo == BOTON_RF ? encender : encender == d.estadoESP;
  }
  // Primero se apunta que lo apagas tú y luego se corta: así la vigilancia no se adelanta
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) if (afecta[i] && !alimenta[i]) {
    ponerAdrede(i, true);
    aviso = "Mientras esté apagado, «" + dispositivos[i].nombre + "» no se vigila";
  }

  bool enviado = true;
  if (b.tipo == BOTON_ESPNOW) {
    enviado = enviarESPNOWseguro(b.id * 2 - (encender ? 1 : 0), confirma);
  } else {
    uint32_t cod = encender ? (b.rfon ? b.rfon : b.rfoff) : (b.rfoff ? b.rfoff : b.rfon);
    enviarRF(cod);
    botones[n].estado = b.rfon && b.rfoff && b.rfon != b.rfoff ? (encender ? EST_ON : EST_OFF) : EST_NOSE;
  }
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) if (afecta[i] && alimenta[i]) ponerAdrede(i, false);
  anadirLog(b.nombre, String("🎛️ ") + (encender ? "Encendido" : "Apagado") + " desde los botones" +
            (b.tipo == BOTON_ESPNOW ? (*confirma ? " (confirmado)" : " (el enchufe no ha confirmado)") : ""));
  return enviado ? "" : "No se ha podido mandar la orden";
}
