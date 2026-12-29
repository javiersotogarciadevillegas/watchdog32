#include "WatchdogWeb.h"
#include <Preferences.h>
#include <esp_now.h>

// ============================================================
// 🔄 ESTADO COMPARTIDO CON LOS TABLEROS — «gana el cambio más reciente»
// Los tableros (V_31_14) se pasan entre ellos qué botones (1-18) están encendidos, con
// la hora y un contador. El Watchdog participa como uno más: si apagas algo sin ningún
// tablero encendido, lo guarda y se lo pasa al primero que aparezca. El tablero solo
// pone sus luces: NO vuelve a mandar la orden a los enchufes.
// Hasta oír a un tablero por primera vez no se manda ningún estado: el Watchdog no
// conoce los otros botones y se los apagaría.
// ============================================================
struct __attribute__((packed)) PaqueteSincro {   // 14 bytes, igual que en los tableros
  uint8_t  tipo;                                 // 0xB1 estado, 0xB2 petición al arrancar
  uint8_t  marca;                                // 0x5A
  uint32_t mascara, hora, contador;              // bit i = botón i+1 encendido
};

static struct Memoria {
  uint32_t mascara, hora, contador;              // lo acordado con los tableros
  uint32_t cambiados, valor;                     // cambios vistos aquí y sin pasar todavía
  uint32_t base;                                 // 1 = ya se ha oído a un tablero
  uint8_t  id[256], boton[MAX_BOTONES];          // lo último que se sabe de cada enchufe y botón
} mem, guardada;

static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static PaqueteSincro cola[6];                    // varios tableros pueden hablar casi a la vez
static volatile int  enCola = 0;
static unsigned long tCambio = 0, tEnvio = 0, tOido = 0, tGuardado = 0;
static bool oido = false;
static int  peticiones = 0;

static uint8_t sinConfirmar(uint8_t e) { return e == EST_ON_CONF ? EST_ON : e == EST_OFF_CONF ? EST_OFF : e; }
static bool encendido(uint8_t e) { return e == EST_ON || e == EST_ON_CONF; }

// Segundos desde el último mensaje de un tablero (-1 = ninguno)
long sincroOido() { return oido ? (long)((millis() - tOido) / 1000) : -1; }

// Una orden (nuestra o de otro) o una confirmación: apuntar el cambio
void sincroCambio(int id, bool on) {
  int n = bitDeId(id);
  if (!n) return;
  uint32_t bit = 1UL << (n - 1);
  portENTER_CRITICAL(&mux);
  mem.cambiados |= bit;
  if (on) mem.valor |= bit; else mem.valor &= ~bit;
  tCambio = millis();
  portEXIT_CRITICAL(&mux);
}

// Desde OnDataRecv: solo se copia, lo mira loop(). true = era de los tableros
bool sincroRecibir(const uint8_t* d, int len) {
  if (len != (int)sizeof(PaqueteSincro) || (d[0] != 0xB1 && d[0] != 0xB2) || d[1] != 0x5A) return false;
  portENTER_CRITICAL(&mux);
  if (enCola == 6) { memmove(&cola[0], &cola[1], sizeof(cola[0]) * 5); enCola = 5; }   // llena: fuera el más viejo
  memcpy(&cola[enCola], d, sizeof(cola[0]));
  enCola = enCola + 1;
  portEXIT_CRITICAL(&mux);
  return true;
}

static bool masNuevo(uint32_t hA, uint32_t cA, uint32_t hB, uint32_t cB) {
  return hA && hB && hA != hB ? hA > hB : cA > cB;
}

static void enviar(uint8_t tipo) {
  PaqueteSincro p = {tipo, 0x5A, mem.mascara, mem.hora, mem.contador};
  uint8_t todos[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  registrarPeer(todos);
  esp_now_send(todos, (uint8_t*)&p, sizeof(p));
  tEnvio = millis();
}

// ============================================================
// 💡 QUE LA LUZ DEL TABLERO NO SE APAGUE SOLA
// Tras cada orden (suya o de otro), el tablero espera la confirmación del enchufe. Si no
// la oye en 4 segundos, apaga su luz y se lo cuenta a todos, aunque el enchufe esté
// encendido. Dos remedios:
//  1. Repetir a los tableros la confirmación que el enchufe YA ha mandado (nunca una inventada).
//  2. Si aun así un tablero dice «apagado» justo después de que el enchufe haya confirmado
//     «encendido» y sin orden de apagar, manda el enchufe: se corrige al tablero.
// ============================================================
static struct Luz {
  unsigned long tOrden, tConf;
  bool    activa, on, conf, defender;
  uint8_t repetidas;
} luz[17];                                       // botones 1-16: los que esperan confirmación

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

// Botones que el tablero da por apagados y el enchufe acaba de confirmar encendidos
static uint32_t apagadosPorError(uint32_t mascara) {
  uint32_t m = 0;
  portENTER_CRITICAL(&mux);
  for (int id = 1; id <= 16; id++) {
    Luz& l = luz[id];
    int n = bitDeId(id);
    if (!l.defender || !n || (mascara >> (n - 1)) & 1) continue;
    if (millis() - l.tConf < 10000) m |= 1UL << (n - 1);
    else l.defender = false;
  }
  portEXIT_CRITICAL(&mux);
  return m;
}

static void guardar() {
  for (int i = 0; i < 256; i++) mem.id[i] = sinConfirmar(estadoID[i]);
  for (int i = 0; i < MAX_BOTONES; i++) mem.boton[i] = i < numBotones ? botones[i].estado : 0;
  static Memoria copia;                          // no en la pila; solo la usa loop()
  portENTER_CRITICAL(&mux);
  copia = mem;
  portEXIT_CRITICAL(&mux);
  if (memcmp(&copia, &guardada, sizeof(copia)) == 0) return;
  Preferences p;
  if (!p.begin("wdestado", false)) return;
  if (p.putBytes("sincro", &copia, sizeof(copia)) == sizeof(copia)) guardada = copia;
  p.end();
}

// Después de cargarBotonesNVS()
void cargarSincro() {
  Preferences p;
  if (!p.begin("wdestado", true)) return;
  if (p.isKey("sincro") && p.getBytesLength("sincro") == sizeof(mem)) p.getBytes("sincro", &mem, sizeof(mem));
  p.end();
  guardada = mem;
  for (int i = 0; i < 256; i++) estadoID[i] = mem.id[i] <= EST_ON ? mem.id[i] : (uint8_t)EST_NOSE;
  for (int i = 0; i < numBotones; i++) botones[i].estado = mem.boton[i] <= EST_ON ? mem.boton[i] : (uint8_t)EST_NOSE;
}

// Lo que se sabe de un botón, sea del tipo que sea
uint8_t estadoBoton(const BotonWeb& b) {
  if (b.tipo == BOTON_ESPNOW || b.tipo == BOTON_AMBOS) return estadoID[b.id];
  if ((b.tipo == BOTON_TABLERO || b.tipo == BOTON_RF) && b.id >= 1 && b.id <= 18 && mem.base && luzCompartida(b.id)) return (mem.mascara >> (b.id - 1)) & 1 ? EST_ON : EST_OFF;
  return b.estado;
}

// En cada vuelta de loop()
void atenderSincro() {
  unsigned long ahora = millis();
  PaqueteSincro r;
  portENTER_CRITICAL(&mux);
  bool hay = enCola > 0;
  if (hay) {
    r = cola[0];
    enCola = enCola - 1;
    memmove(&cola[0], &cola[1], sizeof(cola[0]) * enCola);
  }
  uint32_t cambiados = mem.cambiados, valor = mem.valor;
  bool reposo = ahora - tCambio > 500;           // medio segundo: el tablero que ha oído la orden lo cuenta antes
  if (reposo && mem.base) mem.cambiados = 0;
  portEXIT_CRITICAL(&mux);

  if (reposo && mem.base && cambiados) {
    uint32_t nueva = (mem.mascara & ~cambiados) | (valor & cambiados);
    if (nueva != mem.mascara) {
      time_t t = time(nullptr);
      mem.mascara = nueva;
      if (t > 1700000000) mem.hora = max((uint32_t)t, mem.hora);
      mem.contador++;
      enviar(0xB1);
    }
    cambiados = 0;
  }

  if (hay) {
    bool volvia = !oido || ahora - tOido > 150000UL;
    oido = true;
    tOido = ahora;
    bool suyo = masNuevo(r.hora, r.contador, mem.hora, mem.contador), mio = masNuevo(mem.hora, mem.contador, r.hora, r.contador);
    if (!mem.base || suyo || (!mio && r.mascara > mem.mascara)) {
      mem.mascara  = r.mascara;
      mem.hora     = r.hora;
      mem.contador = max(mem.contador, r.contador);
      mem.base     = 1;
      uint32_t error = apagadosPorError(r.mascara) & ~cambiados;
      if (error) {                               // se corrige con un cambio más nuevo que el suyo
        time_t t = time(nullptr);
        r.mascara |= error;
        mem.mascara = r.mascara;
        if (t > 1700000000) mem.hora = max((uint32_t)t, mem.hora);
        mem.contador++;
        enviar(0xB1);
      }
      for (int i = 0; i < 18; i++) {
        bool on = (r.mascara >> i) & 1;
        if ((cambiados >> i) & 1) continue;      // aquí se sabe algo más nuevo: se lo pasamos ahora
        int id = idDeBit(i + 1);                 // si los tableros no coinciden en ese botón, no dice nada
        if (id && (estadoID[id] == EST_NOSE || encendido(estadoID[id]) != on)) estadoID[id] = on ? EST_ON : EST_OFF;
      }
    } else if ((mio || r.mascara != mem.mascara) && ahora - tEnvio > 1000) {
      if (volvia && r.mascara != mem.mascara) anadirLog("TABLERO", "🔄 Se ha encendido un tablero: le paso lo que ha cambiado mientras tanto");
      enviar(0xB1);
    }
  }

  repetirConfirmaciones();

  // Al arrancar, preguntar a los tableros; después, recordar el estado cada minuto
  static const unsigned long cuando[3] = {5000, 15000, 40000};
  if (peticiones < 3 && !oido && ahora > cuando[peticiones]) { peticiones++; enviar(0xB2); }
  if (mem.base && ahora - tEnvio > 60000UL) enviar(0xB1);

  if (ahora - tGuardado > 3000) { tGuardado = ahora; guardar(); }
}
