#ifndef MINI_H
#define MINI_H
#include <Arduino.h>
#include <IPAddress.h>
#include <vector>
#include "WatchdogDecision.h"      // el mismo archivo que lleva el Watchdog grande

// ============================================================
// 🐕 WATCHDOG MINI — el de RESERVA, para ESP8266 (NodeMCU, LoLin V3, D1 mini: 4 MB)
// Copia la configuración del Watchdog grande (ESP32, v4.0 o más nueva) y se queda callado.
// Si el grande pasa 5 minutos sin contestar, y el router sí contesta, sigue él:
//   vigila y reinicia, 🔒 siempre encendido, ⏰ horarios, 🎬 escenas con hora, 🏖️ vacaciones
//   y avisos por Telegram.
// No hace: órdenes por voz o Telegram, infrarrojos, salud ni parte. La radiofrecuencia la
// pide a los tableros.
// ============================================================
#define T(x) String(F(x))         // los textos se quedan en la flash: en la memoria no hay sitio
#define VERSION_MINI   "v1.0"
#define FECHA_MINI     "31/12/2026"
#define MARCA_MINI     "@@WATCHDOG-MINI-8266@@"   // /update solo acepta ficheros que la lleven
#define AP_SSID        "Watchdog-Mini"
#define AP_PASS        "watchdog32"

#define CADA_PREGUNTA_MS   20000UL
#define SIN_CONTESTAR_MS   300000UL
#define ESPERA_ARRANQUE_MS 120000UL
#define ESPERA_SIEMPRE_MS  60000UL
#define PAUSA_SIN_FIN      0xFFFFFFFFUL
#define MAX_COPIA          60000UL

enum { TIPO_WEB = 0, TIPO_PING = 1, TIPO_PUERTO = 2, TIPO_RED = 3 };
enum { BOTON_ESPNOW = 0, BOTON_RF = 1, BOTON_IR = 2, BOTON_TABLERO = 3, BOTON_RF_PROPIO = 4, BOTON_AMBOS = 5 };
enum { EST_NOSE = 0, EST_OFF = 1, EST_ON = 2 };
enum { ENVIO_NO = 0, ENVIO_SI = 1, ENVIO_DUDA = 2 };
enum { H_HAY = 1, H_OBLIGATORIO = 2, H_APAGADO = 4, H_RESTO_LIBRE = 8 };
enum { EXIGE_NADA = 0, EXIGE_APAGADO = 1, EXIGE_ENCENDIDO = 2 };

struct Aparato {
  String   nombre, ip;
  uint8_t  idx = 0, id = 0, maxFallos = 3, tApagado = 5, tipo = 0;
  bool     estadoESP = true, usarESP = false, usarRF = false, activo = false, siempre = false;
  uint16_t tGracia = 60, puerto = 80;
  uint32_t rfoff = 0, rfon = 0;
  // cómo va
  uint8_t  fallos = 0, mudas = 0, reinicios = 0, confirmado = 0, reenvios = 0, exige = 0;
  int8_t   resultado = R_SIN_MIRAR;
  bool     esperando = false, gracia = false, adrede = false, seFue = false, rfUsada = false, rfFalta = false;
  uint16_t seg = 0;
  unsigned long tCorte = 0, tReinicio = 0, tAdrede = 0, pausaDesde = 0, pausaMs = 0;
};
struct Boton   { uint32_t rfon, rfoff, pos; uint8_t tipo, id, tab, nt, estado; };   // pos: dónde está su nombre en la copia
struct Tablero { String nombre, ip, clave; bool activo; };
struct Horario { uint32_t cod; uint16_t de, a; uint8_t cl, modo, dias, hecho, fallos, repetir, corregido; bool visto; unsigned long intento, espera, desde, bien; };
struct Accion  { uint32_t cod; uint8_t cl; bool on; };
struct Escena  { String nombre; int16_t hora; uint8_t dias, n; uint16_t ini; uint32_t hecha; };
struct LuzVaca { uint32_t cod; uint8_t cl, n, fallos, repetir; int8_t hecho; uint16_t t[4][2]; unsigned long intento; };
struct Red     { String ssid, pass; };

// 0 quiere decir «nunca»: por eso no se devuelve
inline unsigned long ahoraMs() { unsigned long t = millis(); return t ? t : 1; }

// ── Lo suyo (se pone en su página) ──
struct Config { String ssid, pass, ip, gw, principal, clave; uint32_t huella = 0; };
extern Config cfg;
bool guardarConfig();
void cargarConfig();

// ── Lo copiado del grande (MiniCopia.cpp) ──
extern std::vector<Aparato> aparatos;
extern std::vector<Boton>   botones;
extern std::vector<Tablero> tableros;
extern std::vector<Horario> horarios;
extern std::vector<Accion>  acciones;
extern std::vector<Escena>  escenas;
extern std::vector<LuzVaca> vaca;
extern std::vector<Red>     redes;
extern String    leidos[4], tgToken, tgChat;
extern bool      tgActivo;
extern int       intervalo;
extern unsigned long vacaCab[4];     // activo, minutos que se mueve, semilla, hasta
bool   cargarCopia();
String nombreBoton(const Boton& b);
uint32_t sumaFNV(uint32_t h, const uint8_t* d, size_t n);

// ── Reserva y vigilancia (MiniVigila.cpp) ──
extern bool   mando;
extern String estadoReserva, versionPrin;
void preguntarAlPrincipal();
void atenderMando();
void cicloVigilancia();
void revisarTemporizadores();
void atenderEnchufes();
void recuperarPendientes();          // si se fue la luz a mitad de un reinicio
void ponerAdrede(Aparato& a, bool apagado);
bool enPausa(const Aparato& a);
bool todoEnPausa();
String comoEsta(const Aparato& a);

// ── Órdenes, horarios, escenas y vacaciones (MiniOrdenes.cpp) ──
extern volatile uint8_t estadoID[256], avisoEnchufe[256];
void   recibidoESPNOW(const uint8_t* d, int n);
bool   ordenESPNOW(int id, bool on, bool* confirma);
bool   espPorTablero(int id, bool on, int suyo, bool todos, bool* confirma, String& quien);
int    enviarRF(uint32_t codigo, String& quien, int quiere, int* boton);
void   horasTomar(uint32_t desde);
void   atenderHoras();
uint32_t horaYa();

// ── Registro y avisos ──
struct Apunte { uint32_t hora; unsigned long ms; String texto; };
extern std::vector<Apunte> registro;
void anotar(const String& texto);
void avisar(const String& texto);
void atenderAvisos();
extern String fallosTelegram;

// ── Lo que toca la placa (MiniPlaca.cpp). En las pruebas del ordenador se cambia por otro ──
bool hwRed();                                                    // ¿hay WiFi?
String hwPuerta(), hwMiIP();
bool hwPing(const String& ip, int veces);
bool hwPuerto(const String& ip, uint16_t puerto, int ms);
int  hwWeb(const String& ip, uint16_t puerto);                   // código que contesta /status
bool hwEnRed(const String& ip);                                  // ARP
int  hwPide(const String& ip, const String& ruta, const String& clave, String* r, int conectar, int espera);
int  hwBaja(const String& ip, const String& ruta, const String& clave, const char* fichero, uint32_t* suma);
bool hwRadio(const uint8_t* d, int n);
int  hwTelegram(const String& texto);                            // 200 = bien; -100 = poca memoria
String hwLeer(const char* fichero);                              // ficheros pequeños
bool hwEscribir(const char* fichero, const String& t);
void hwRespirar();                                               // que la web y el WiFi sigan

// ── Web (MiniWeb.cpp) ──
void iniciarWeb();
void atenderWeb();
extern bool enRescate;
String jsonEscape(const String& s);
#endif
