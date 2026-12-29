#include "WatchdogWeb.h"
#include "WatchdogHardware.h"
#include "EstadoCompartido.h"
#include <Preferences.h>
#include <esp_now.h>
#include <esp_random.h>

// ============================================================
// 🔄 LUCES COMPARTIDAS CON LOS TABLEROS — «gana el cambio más reciente»
// El Watchdog participa como un tablero más (EstadoCompartido.h es el mismo archivo que
// llevan ellos, versiones V_31_14_4 y V_31_5_13_4-223). La luz va con el ENCHUFE (nº ESP-NOW o
// código RF), no con el número del botón: cada tablero puede tener los suyos.
// Si apagas algo sin ningún tablero encendido, se guarda y se le pasa al primero que
// aparezca. Solo se ponen luces: NO se vuelve a mandar la orden a los enchufes.
// ============================================================
#define MAX_LUCES 160                            // enchufes distintos (4 tableros × 36 y los hechos a mano)
#define MAX_LUCES_NVS 100                        // y los que se recuerdan al reiniciar

static uint8_t  idLuz[MAX_LUCES];                // su número ESP-NOW (0 = va por RF)
static uint8_t  estadoRF[MAX_LUCES];             // los de RF: lo que dicen sus botones
static int16_t  luzDeBoton[MAX_BOTONES];         // solo los de RF (-1 = ninguna)
static int      numLuces = 0;
static bool     sabida[MAX_LUCES];               // ya se sabía cómo estaba

static struct Recuerdo {
  uint8_t id[256], boton[MAX_BOTONES];           // lo último que se sabe de cada enchufe y botón
  uint16_t n;
  struct { uint32_t clave[2], hora, contador; uint32_t on; } luz[MAX_LUCES_NVS];
} mem;
static uint32_t guardada = 0;                    // resumen de lo guardado, para no escribir lo mismo

bool repasarYa = true;                           // han cambiado los botones

static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static struct { uint8_t n, d[LUZ_MAX_MENSAJE]; } cola[6];   // varios tableros pueden hablar casi a la vez
static volatile int  enCola = 0;
static unsigned long tOido = 0, tGuardado = 0;
static bool oido = false;

static uint8_t sinConfirmar(uint8_t e) { return e == EST_ON_CONF ? EST_ON : e == EST_OFF_CONF ? EST_OFF : e; }
static bool encendido(uint8_t e) { return e == EST_ON || e == EST_ON_CONF; }

// Segundos desde el último mensaje de un tablero (-1 = ninguno)
long sincroOido() { return oido ? (long)((millis() - tOido) / 1000) : -1; }

// Desde OnDataRecv: solo se copia, lo mira loop(). true = era de los tableros
bool sincroRecibir(const uint8_t* d, int len) {
  if (!esMensajeLuces(d, len)) return false;
  portENTER_CRITICAL(&mux);
  if (enCola < 6) { cola[enCola].n = len; memcpy(cola[enCola].d, d, len); enCola = enCola + 1; }
  portEXIT_CRITICAL(&mux);
  return true;
}

// ============================================================
// 💡 QUE LA LUZ DEL TABLERO NO SE APAGUE SOLA
// Tras cada orden (suya o de otro), el tablero espera la confirmación del enchufe. Si no
// la oye en 4 segundos, apaga su luz y se lo cuenta a todos, aunque el enchufe esté
// encendido. Dos remedios:
//  1. Repetir a los tableros la confirmación que el enchufe YA ha mandado (nunca una inventada).
//  2. Si aun así un tablero dice «apagado» justo después de que el enchufe haya confirmado
//     «encendido» y sin orden de apagar, manda el enchufe: se corrige al tablero (poner()).
// ============================================================
static struct Luz {
  unsigned long tOrden, tConf;
  bool    activa, on, conf, defender;
  uint8_t repetidas;
} luz[17];                                       // enchufes 1-16: los que hacen esperar al tablero

void luzOrden(int id, bool on) {
  if (id < 1 || id > 16) return;
  portENTER_CRITICAL(&mux);
  Luz& l = luz[id];
  if (!l.activa || l.on != on) l.conf = false;   // si solo es otra copia, vale la confirmación
  if (l.on != on) l.defender = false;
  l.activa = true;
  l.on = on;
  l.repetidas = 0;
  l.tOrden = millis();
  portEXIT_CRITICAL(&mux);
}

void luzConfirmada(int id, bool on) {
  if (id < 1 || id > 16) return;
  portENTER_CRITICAL(&mux);
  Luz& l = luz[id];
  if (l.activa && l.on == on) l.conf = true;
  l.on = on;
  l.defender = on;
  l.tConf = millis();
  portEXIT_CRITICAL(&mux);
}

static void repetirConfirmaciones() {
  for (int id = 1; id <= 16; id++) {
    portENTER_CRITICAL(&mux);
    Luz& l = luz[id];
    unsigned long hace = millis() - l.tOrden;
    bool manda = l.activa && l.conf && hace >= (l.repetidas == 0 ? 120UL : l.repetidas == 1 ? 500UL : 1200UL);
    bool on = l.on;
    if (manda) l.repetidas++;
    if (l.repetidas >= 3 || hace > 3500) l.activa = false;
    portEXIT_CRITICAL(&mux);
    if (!manda) continue;
    struct_ack a = {0xAC, (uint8_t)id, (uint8_t)on, 0};
    uint8_t todos[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    registrarPeer(todos);
    esp_now_send(todos, (uint8_t*)&a, sizeof(a));
  }
}

class LucesWatchdog : public EstadoCompartido<MAX_LUCES> {
 public:
  uint8_t corregir = 0;                          // enchufe que un tablero ha apagado por error

  uint8_t estado(int i) { return i >= numLuces ? (uint8_t)EST_NOSE : idLuz[i] ? (uint8_t)estadoID[idLuz[i]] : estadoRF[i]; }
  bool seSabe(int i) override { return estado(i) != EST_NOSE; }
  bool leer(int i) override { uint8_t e = estado(i); return e == EST_NOSE ? l[i].on : encendido(e); }   // si no se sabe, no ha cambiado

  void poner(int i, bool on, bool conf) override {
    uint8_t e = on ? (conf ? EST_ON_CONF : EST_ON) : (conf ? EST_OFF_CONF : EST_OFF);
    if (i >= numLuces) return;
    if (!idLuz[i]) { ponerRF(i, on); return; }
    int id = idLuz[i];
    if (!on && !conf && id <= 16 && estadoID[id] == EST_ON_CONF && luz[id].defender) {
      if (millis() - luz[id].tConf < 10000) corregir = id;
      luz[id].defender = false;
    }
    estadoID[id] = e;
  }

  void ponerRF(int i, bool on) {
    estadoRF[i] = on ? EST_ON : EST_OFF;
    for (int k = 0; k < numBotones; k++) if (luzDeBoton[k] == i) botones[k].estado = estadoRF[i];
  }

  void enviar(const uint8_t* d, int n) override {
    const uint8_t todos[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    registrarPeer(todos);
    esp_now_send(todos, d, n);
    if (WiFi.status() == WL_CONNECTED) hwLucesEnviar(d, n);
  }

  uint32_t horaAhora() override { time_t t = time(nullptr); return t > 1700000000 ? (uint32_t)t : 0; }
  uint32_t azar(uint32_t max) override { return esp_random() % max; }

  // ¿Hay algo que contarle al tablero que acaba de aparecer?
  bool pendiente() { for (int i = 0; i < numLuces; i++) if (l[i].mandar) return true; return false; }
};
static LucesWatchdog luces;

// Qué luces hay: una por cada enchufe distinto de los botones y los aparatos
static void repasarLuces() {
  static uint8_t ids[MAX_LUCES], rf[MAX_LUCES];
  static int16_t de[MAX_BOTONES];
  int n = 0;
  LuzCompartida* nuevas = (LuzCompartida*)calloc(MAX_LUCES, sizeof(LuzCompartida));   // solo un momento
  if (!nuevas) return;
  repasarYa = false;
  auto apunta = [&](uint32_t a, uint32_t b, uint8_t id) {
    if (a == b) b = 0;
    if (!a) return -1;
    for (int i = 0; i < n; i++) if (nuevas[i].clave[0] == a && nuevas[i].clave[1] == b) return i;
    if (n >= MAX_LUCES) return -1;
    nuevas[n].clave[0] = a; nuevas[n].clave[1] = b;
    ids[n] = id; rf[n] = EST_NOSE;
    return n++;
  };
  for (int k = 0; k < numBotones; k++) {
    const BotonWeb& b = botones[k];
    uint8_t id = idEsp(b);
    de[k] = -1;
    if (id) apunta(claveEspNow(id), b.tipo == BOTON_AMBOS ? claveRF(b.rfoff ? b.rfoff : b.rfon) : 0, id);
    else if (esRF(b.tipo)) {
      uint32_t x = claveRF(b.rfon), y = claveRF(b.rfoff);
      de[k] = x ? apunta(x, y, 0) : apunta(y, 0, 0);
      if (de[k] >= 0 && b.estado != EST_NOSE) rf[de[k]] = sinConfirmar(b.estado);
    }
  }
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) if (dispositivos[i].usarESPNOW && dispositivos[i].nombre.length() + dispositivos[i].ip.length()) apunta(claveEspNow(dispositivos[i].numBoton), 0, dispositivos[i].numBoton);

  bool igual = n == numLuces && memcmp(ids, idLuz, n) == 0 && memcmp(de, luzDeBoton, sizeof(de[0]) * numBotones) == 0;
  for (int i = 0; i < n && igual; i++) igual = nuevas[i].clave[0] == luces.l[i].clave[0] && nuevas[i].clave[1] == luces.l[i].clave[1];
  if (igual) { free(nuevas); return; }
  for (int i = 0; i < n; i++) {                  // se conserva lo que se sabía de cada enchufe
    bool visto = false;
    for (int k = 0; k < numLuces && !visto; k++) if (luces.l[k].clave[0] == nuevas[i].clave[0] && luces.l[k].clave[1] == nuevas[i].clave[1]) { nuevas[i] = luces.l[k]; visto = true; }
    if (!visto) nuevas[i].on = encendido(ids[i] ? (uint8_t)estadoID[ids[i]] : rf[i]);
  }
  memcpy(luces.l, nuevas, sizeof(luces.l));
  free(nuevas);
  memcpy(idLuz, ids, sizeof(ids));
  memcpy(estadoRF, rf, sizeof(rf));
  memcpy(luzDeBoton, de, sizeof(de));
  numLuces = n;
  for (int i = 0; i < n; i++) sabida[i] = (ids[i] ? (uint8_t)estadoID[ids[i]] : rf[i]) != EST_NOSE;
  for (int k = 0; k < numBotones; k++) if (de[k] >= 0 && rf[de[k]] != EST_NOSE) botones[k].estado = rf[de[k]];
}

// Los botones de RF guardan su estado cada uno: si uno ha cambiado, el de su enchufe y los que mandan lo mismo
static void recogerRF() {
  for (int k = 0; k < numBotones; k++) {
    int i = luzDeBoton[k];
    if (i < 0) continue;
    uint8_t e = sinConfirmar(botones[k].estado);
    if (e == estadoRF[i]) continue;
    if (e != EST_NOSE) { luces.ponerRF(i, e == EST_ON); continue; }
    estadoRF[i] = EST_NOSE;                      // no se sabe si la última orden ha salido
    for (int q = 0; q < numBotones; q++) if (luzDeBoton[q] == i) botones[q].estado = EST_NOSE;
  }
}

static uint32_t resumen(size_t largo) {           // FNV-1a
  uint32_t h = 2166136261UL;
  for (size_t i = 0; i < largo; i++) h = (h ^ ((const uint8_t*)&mem)[i]) * 16777619UL;
  return h;
}

static void guardar() {
  memset(&mem, 0, sizeof(mem));
  for (int i = 0; i < 256; i++) mem.id[i] = sinConfirmar(estadoID[i]);
  for (int i = 0; i < numBotones; i++) mem.boton[i] = botones[i].estado;
  for (int i = 0; i < numLuces && mem.n < MAX_LUCES_NVS; i++) {
    const LuzCompartida& x = luces.l[i];
    if (!x.hora && !x.contador) continue;
    auto& g = mem.luz[mem.n++];
    memcpy(g.clave, x.clave, sizeof(g.clave));
    g.hora = x.hora; g.contador = x.contador; g.on = x.on;
  }
  size_t largo = offsetof(Recuerdo, luz) + mem.n * sizeof(mem.luz[0]);
  uint32_t r = resumen(largo);
  if (r == guardada) return;
  Preferences p;
  if (!p.begin("wdestado", false)) return;
  if (p.isKey("sincro")) p.remove("sincro");     // el de las versiones 2.5 a 3.2, que iba por número de botón
  if (p.putBytes("luces", &mem, largo) == largo) guardada = r;
  p.end();
}

// Después de cargarBotonesNVS()
void cargarSincro() {
  memset(&mem, 0, sizeof(mem));
  Preferences p;
  if (!p.begin("wdestado", true)) return;
  size_t largo = p.isKey("luces") ? p.getBytesLength("luces") : 0;
  if (largo >= offsetof(Recuerdo, luz) && largo <= sizeof(mem)) p.getBytes("luces", &mem, largo);
  p.end();
  if (offsetof(Recuerdo, luz) + mem.n * sizeof(mem.luz[0]) != largo) memset(&mem, 0, sizeof(mem));
  guardada = resumen(largo);
  for (int i = 0; i < 256; i++) estadoID[i] = mem.id[i] <= EST_ON ? mem.id[i] : (uint8_t)EST_NOSE;
  for (int i = 0; i < numBotones; i++) botones[i].estado = mem.boton[i] <= EST_ON ? mem.boton[i] : (uint8_t)EST_NOSE;
  numLuces = 0;
  repasarLuces();
  for (int i = 0; i < numLuces; i++) for (int k = 0; k < mem.n; k++) {
    LuzCompartida& x = luces.l[i];
    if (memcmp(x.clave, mem.luz[k].clave, sizeof(x.clave)) || (x.on != (mem.luz[k].on != 0) && luces.seSabe(i))) continue;
    x.on = mem.luz[k].on; x.hora = mem.luz[k].hora; x.contador = mem.luz[k].contador;
    luces.contador = max(luces.contador, x.contador);
  }
  luces.iniciar(millis());
}

// Lo que se sabe de un botón, sea del tipo que sea
uint8_t estadoBoton(const BotonWeb& b) {
  if (idEsp(b) && (b.tipo != BOTON_TABLERO || b.tab)) return estadoID[idEsp(b)];
  // «El botón N del tablero», hecho a mano: si se ha leído un tablero, se sabe qué enchufe es
  if (b.tipo == BOTON_TABLERO && !b.tab) for (int t = 0; t < numTableros; t++) for (int k = 0; k < numBotones; k++)
    if (botones[k].tab == b.id && tableroDe(botones[k].nt) == t && (idEsp(botones[k]) || esRF(botones[k].tipo))) return estadoBoton(botones[k]);
  return b.estado;
}

static void escuchar(const uint8_t* d, int n) {
  if (!esMensajeLuces(d, n)) return;
  bool volvia = !oido || millis() - tOido > 150000UL, nada = !luces.pendiente();
  oido = true;
  tOido = millis();
  luces.recibir(d, n, millis());
  if (volvia && nada && luces.pendiente()) anadirLog("TABLERO", "🔄 Se ha encendido un tablero: le paso lo que ha cambiado mientras tanto");
}

// En cada vuelta de loop()
void atenderSincro() {
  static unsigned long tRepaso = 0;
  if (repasarYa || millis() - tRepaso > 3000) { tRepaso = millis(); repasarLuces(); }
  recogerRF();
  for (int i = 0; i < numLuces; i++) {           // no se sabía y ahora sí: también es un cambio, aunque sea «apagado»
    bool s = luces.seSabe(i);
    if (s && !sabida[i] && !luces.l[i].hora && !luces.l[i].contador) luces.l[i].on = !luces.leer(i);
    sabida[i] = s;
  }
  luces.paso(millis());

  uint8_t d[LUZ_MAX_MENSAJE + 2];
  while (true) {                                 // lo que ha llegado por ESP-NOW
    int n = 0;
    portENTER_CRITICAL(&mux);
    if (enCola > 0) { n = cola[0].n; memcpy(d, cola[0].d, n); enCola = enCola - 1; memmove(&cola[0], &cola[1], sizeof(cola[0]) * enCola); }
    portEXIT_CRITICAL(&mux);
    if (!n) break;
    escuchar(d, n);
  }
  for (int k = 0; k < 8 && WiFi.status() == WL_CONNECTED; k++) {   // y por el WiFi
    int n = hwLucesLeer(d, sizeof(d));
    if (n <= 0) break;
    escuchar(d, n);
  }
  if (luces.corregir) { estadoID[luces.corregir] = EST_ON_CONF; luces.corregir = 0; }

  // Los enchufes que han confirmado: contárselo a los tableros que no lo hayan oído
  for (int i = 0; i < numLuces; i++) {
    uint8_t e = idLuz[i] ? (uint8_t)estadoID[idLuz[i]] : (uint8_t)EST_NOSE;
    if ((e == EST_ON_CONF || e == EST_OFF_CONF) && !luces.l[i].conf) luces.confirmado(i);
  }

  repetirConfirmaciones();
  if (millis() - tGuardado > 3000) { tGuardado = millis(); guardar(); }
}
