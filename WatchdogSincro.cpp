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
static PaqueteSincro recibido;
static volatile bool hayRecibido = false;
static unsigned long tCambio = 0, tEnvio = 0, tOido = 0, tGuardado = 0;
static bool oido = false;
static int  peticiones = 0;

static uint8_t sinConfirmar(uint8_t e) { return e == EST_ON_CONF ? EST_ON : e == EST_OFF_CONF ? EST_OFF : e; }
static bool encendido(uint8_t e) { return e == EST_ON || e == EST_ON_CONF; }

// Segundos desde el último mensaje de un tablero (-1 = ninguno)
long sincroOido() { return oido ? (long)((millis() - tOido) / 1000) : -1; }

// Una orden (nuestra o de otro) o una confirmación: apuntar el cambio
void sincroCambio(int id, bool on) {
  if (id < 1 || id > 18) return;
  uint32_t bit = 1UL << (id - 1);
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
  memcpy(&recibido, d, sizeof(recibido));
  hayRecibido = true;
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
  if (b.tipo == BOTON_ESPNOW) return estadoID[b.id];
  if (b.tipo == BOTON_TABLERO && b.id <= 18 && mem.base) return (mem.mascara >> (b.id - 1)) & 1 ? EST_ON : EST_OFF;
  return b.estado;
}

// En cada vuelta de loop()
void atenderSincro() {
  unsigned long ahora = millis();
  PaqueteSincro r;
  portENTER_CRITICAL(&mux);
  bool hay = hayRecibido;
  r = recibido;
  hayRecibido = false;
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
      for (int i = 0; i < 18; i++) {
        bool on = (r.mascara >> i) & 1;
        if ((cambiados >> i) & 1) continue;      // aquí se sabe algo más nuevo: se lo pasamos ahora
        if (estadoID[i + 1] == EST_NOSE || encendido(estadoID[i + 1]) != on) estadoID[i + 1] = on ? EST_ON : EST_OFF;
      }
    } else if ((mio || r.mascara != mem.mascara) && ahora - tEnvio > 1000) {
      if (volvia && r.mascara != mem.mascara) anadirLog("TABLERO", "🔄 Se ha encendido un tablero: le paso lo que ha cambiado mientras tanto");
      enviar(0xB1);
    }
  }

  // Al arrancar, preguntar a los tableros; después, recordar el estado cada minuto
  static const unsigned long cuando[3] = {5000, 15000, 40000};
  if (peticiones < 3 && !oido && ahora > cuando[peticiones]) { peticiones++; enviar(0xB2); }
  if (mem.base && ahora - tEnvio > 60000UL) enviar(0xB1);

  if (ahora - tGuardado > 3000) { tGuardado = ahora; guardar(); }
}
