#ifndef WATCHDOG_WEB_H
#define WATCHDOG_WEB_H

#include <Arduino.h>
#include <WebServer.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_now.h>
#include <HTTPClient.h>
#include <RCSwitch.h>
#include <time.h>
#include <esp_heap_caps.h>
#include <memory>
#include <new>
#include "WatchdogDecision.h"

#define VERSION_WD      "v4.9"
#define FECHA_WD        "31/12/2026"
// Marca que lleva dentro el programa: /update solo acepta ficheros que la tengan
#define MARCA_FIRMWARE  "@@WATCHDOG32-FIRMWARE@@"

// ============================================================
// CONFIGURACIÓN HARDWARE
// ============================================================
#define LED_PIN         2       // GPIO2 — LED interno ESP32
#define MAX_GRUPOS      12      // Títulos para separar los aparatos en grupos
#define MAX_LEIDOS      4       // tableros de los que se copian los botones
#define MAX_A_MANO      50      // botones hechos a mano
#define MAX_BOTONES     (MAX_LEIDOS * 36 + MAX_A_MANO)      // Botones de la página 🎛️ Botones
#define MAX_DISPOSITIVOS 64     // Máximo de dispositivos vigilados
#define MAX_LOG         60      // Entradas del registro en pantalla (en la flash se guardan muchas más)

// ============================================================
// CLAVES PRIVADAS — van en secrets.h, que NO se sube a GitHub
// Copia secrets.h.example como secrets.h y pon tus claves.
// Si no existe secrets.h se usan estos valores vacíos/genéricos.
// ============================================================
#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef DEF_SSID
#define DEF_SSID        "esp32"
#endif
#ifndef DEF_PASS
#define DEF_PASS        ""
#endif
#ifndef DEF_WEBPASS
#define DEF_WEBPASS     "1234"
#endif

// ============================================================
// CONFIGURACIÓN POR DEFECTO (se sobreescriben con NVS si existen)
// ============================================================
#define DEF_IP          "192.168.1.250"   // IP fija del watchdog
#define DEF_GW          "192.168.1.1"
#define DEF_SN          "255.255.255.0"
#define DEF_DNS         "8.8.8.8"
#define DEF_INTERVALO   30      // segundos entre pings globales
#define DEF_MAX_FALLOS  3       // fallos consecutivos antes de actuar
#define DEF_T_APAGADO   5       // segundos con relé apagado
#define DEF_T_GRACIA    60      // segundos de gracia tras reinicio (arrancar y conectar al WiFi)
#define NVS_NAMESPACE   "watchdog"

// Límites de los campos (los mismos que en el formulario web)
#define MAX_BOTON       255     // el máximo que admiten los receptores
#define MAX_FALLOS_LIM  10
#define MAX_T_APAGADO   60
#define MIN_T_GRACIA    10
#define MAX_T_GRACIA    300

// Al encender el Watchdog no se actúa hasta pasado este rato: si ha habido un apagón,
// los demás aparatos también están arrancando
#define ESPERA_ARRANQUE_MS  120000UL

// Sin WiFi durante tanto tiempo, el Watchdog se reinicia a sí mismo
#define SIN_WIFI_REINICIO_MS (60UL * 60UL * 1000UL)

// ⏰ Horarios y pausas
#define MAX_HORARIOS    60
#define MAX_PAUSA_MIN   (7 * 24 * 60)
#define PAUSA_SIN_FIN   0xFFFFFFFFUL   // hasta que se quite a mano

// 🔒 Siempre encendido: cuánto se espera antes de volver a encender lo que alguien ha apagado
#define ESPERA_SIEMPRE_MS   60000UL

// Cada cuánto revisa la tarea de Core 1 los temporizadores (apagado/gracia)
#define TICK_TAREA_MS   500

// Watchdog hardware: si el programa se cuelga más de esto, el ESP32 se reinicia
#define WDT_TIMEOUT_S   120

// Hora real por internet (NTP) — zona horaria de España peninsular
#define NTP_SERVER      "pool.ntp.org"
#define NTP_TZ          "CET-1CEST,M3.5.0,M10.5.0/3"

// Nombre del equipo para actualizar por WiFi (OTA) desde el IDE de Arduino
// Actualizar desde el IDE por «puerto de red»: gasta 40 KB y ya está /update. 1 = ponerla
#define CON_OTA_ARDUINO 0
#define OTA_HOSTNAME    "watchdog32"

// Tamaño máximo del fichero JSON que se puede importar
#define MAX_IMPORT_BYTES 32768

// ============================================================
// CONFIGURACIÓN MULTI-RED WIFI
// ============================================================
#define WIFI_MAX_SLOTS        5       // máximo de redes guardadas
#define WIFI_CHECK_INTERVAL   30000   // ms entre chequeos de señal
#define WIFI_SWITCH_THRESHOLD -75     // dBm: si baja de aquí busca mejor red
#define WIFI_MIN_IMPROVEMENT  10      // dBm: mejora mínima para cambiar

// MODO RESCATE: si no conecta a ninguna red, el Watchdog crea su propia WiFi
// Conéctate a ella con el móvil y entra en http://192.168.4.1 para arreglar la config
#ifndef AP_RESCATE_SSID
#define AP_RESCATE_SSID       "Watchdog32-Config"
#endif
#ifndef AP_RESCATE_PASS
#define AP_RESCATE_PASS       "watchdog32"   // mínimo 8 caracteres
#endif
#define WIFI_RETRY_RESCATE_MS 180000  // en modo rescate, reintentar cada 3 min
extern bool apRescateActivo;

// Variables multi-red (definidas en watchdog32.ino)
extern String  wifiSSIDs[WIFI_MAX_SLOTS];
extern String  wifiPasses[WIFI_MAX_SLOTS];
extern int     wifiPref;              // índice de red preferida

// ============================================================
// ESTRUCTURA DE DISPOSITIVO
// ============================================================
enum { TIPO_WEB = 0, TIPO_PING = 1, TIPO_PUERTO = 2, TIPO_RED = 3 };   // RED: basta con que esté en la red (ordenadores, móviles, teles)
struct Dispositivo {
  String   nombre;          // Nombre descriptivo
  String   ip;              // IP a vigilar (HTTP /status)
  uint8_t  mac[6];          // MAC ESP-NOW destino
  uint8_t  numBoton;        // Número de botón del tablero (1-255)
  bool     estadoESP;       // Estado NORMAL del relé (alimentación conectada)
  // Para APAGAR: se envía !estadoESP — Para ENCENDER: se envía estadoESP
  // Ejemplo: relé normalmente ON para alimentar → estadoESP=true
  //          Watchdog apaga enviando OFF, luego enciende enviando ON
  uint32_t codigoRF;        // Código RF 433MHz (24 bits, máx 16777215)
  bool     usarESPNOW;      // Enviar por ESP-NOW al actuar
  bool     usarRF;          // Enviar por RF al actuar
  bool     activo;          // Vigilancia activa para este dispositivo
  uint8_t  maxFallos;       // Fallos antes de actuar
  uint8_t  tApagado;        // Segundos apagado antes de reencender
  uint16_t tGracia;         // Segundos de gracia tras reinicio (10-300, por eso 16 bits)
  uint32_t codigoRFon;      // Código RF para ENCENDER. 0 = el mismo código para las dos cosas
  uint8_t  tipo;            // Cómo se comprueba: TIPO_WEB, TIPO_PING o TIPO_PUERTO
  uint16_t puerto;          // Puerto de la web o del servicio (80 normalmente)
  bool     siempre = false; // 🔒 Siempre encendido: si alguien lo apaga, se vuelve a encender solo
};

// ============================================================
// ESTRUCTURA LOG DE EVENTOS
// ============================================================
struct LogEntry {
  String         dispositivo;   // Nombre del dispositivo
  String         evento;        // Descripción del evento
  unsigned long  timestamp;     // millis() cuando ocurrió
  time_t         hora;          // hora real (NTP) — 0 si aún no había hora
  bool           valido;        // Entrada válida
};

// ============================================================
// ESTRUCTURA ESP-NOW — debe coincidir con el receptor (tablero)
// El tablero espera struct { int controlValue; } = 4 bytes
// ============================================================
typedef struct {
  int controlValue;
} struct_message;

// Los enchufes (receptores v2.3 o más nuevos) contestan con esto cuando han hecho la orden
typedef struct {
  uint8_t tipo;            // siempre 0xAC
  uint8_t idBoton;
  uint8_t estadoRecibido;  // 1 = encendido, 0 = apagado
  uint8_t reservado;       // 0
} struct_ack;

// ============================================================
// MUTEX — protege variables compartidas entre Core 0 y Core 1
// ============================================================
extern SemaphoreHandle_t watchdogMutex;
// Mutex aparte para el log — se usa desde los dos núcleos
extern SemaphoreHandle_t logMutex;

// ============================================================
// VARIABLES GLOBALES — definidas en .ino, extern aquí
// ============================================================
extern Dispositivo     dispositivos[MAX_DISPOSITIVOS];
extern LogEntry        logEventos[MAX_LOG];
extern int             logIndex;           // índice circular del log
extern WebServer       server;
extern Preferences     prefs;
extern RCSwitch        rf;

// Estado en RAM (no se guarda en NVS — se recalcula en cada arranque)
extern uint8_t         fallosActuales[MAX_DISPOSITIVOS];
extern unsigned long   tiempoUltimoOK[MAX_DISPOSITIVOS];
extern unsigned long   tiempoReinicio[MAX_DISPOSITIVOS];
extern bool            enGracia[MAX_DISPOSITIVOS];
extern bool            esperandoReencender[MAX_DISPOSITIVOS];
extern unsigned long   tiempoApagado[MAX_DISPOSITIVOS];
extern uint8_t         reiniciosSeguidos[MAX_DISPOSITIVOS]; // reinicios sin recuperarse
extern uint16_t        tApagadoReal[MAX_DISPOSITIVOS];      // segundos apagado de este intento
extern bool            rfUsada[MAX_DISPOSITIVOS];           // ¿se mandó RF al apagar? (para mandarla al encender)
extern bool            estabaVivo[MAX_DISPOSITIVOS];        // contestaba justo antes de apagarlo
extern int8_t          ultimoResultado[MAX_DISPOSITIVOS];   // Resultado de la última comprobación
extern uint16_t        latenciaMs[MAX_DISPOSITIVOS];
extern unsigned long   tiempoMirado[MAX_DISPOSITIVOS];     // cuándo se comprobó por última vez (0 = nunca)
extern bool            enRed[MAX_DISPOSITIVOS];            // no contesta, pero hay algo en la red con esa IP
extern uint8_t         historia[MAX_DISPOSITIVOS];         // las 8 últimas comprobaciones, un bit cada una (1 = contestó)
extern uint8_t         nHistoria[MAX_DISPOSITIVOS];        // cuántas de esas 8 valen
String dudaDe(int i);                                      // por qué no es seguro lo que dice el panel ("" = es seguro)
extern bool            seFue[MAX_DISPOSITIVOS];            // tras apagarlo a propósito, dejó de contestar
extern volatile int    mirarI;                             // «Comprobar ahora»: qué aparato (-1 = ninguno)
extern String          mirarTexto;
void atenderMirar();
extern uint32_t        totalMiradas[MAX_DISPOSITIVOS], totalOK[MAX_DISPOSITIVOS];
extern uint8_t         confirmado[MAX_DISPOSITIVOS];        // 0 sin datos, 1 el enchufe confirma, 2 no confirma
extern uint8_t         reenviosOn[MAX_DISPOSITIVOS];
extern volatile bool   pedirReinicio[MAX_DISPOSITIVOS];     // botón «Reiniciar» de la web
extern const char*     reinicioDe[MAX_DISPOSITIVOS];        // quién lo pide (nullptr = desde la web)
extern unsigned long   pausaDesde[MAX_DISPOSITIVOS], pausaMs[MAX_DISPOSITIVOS];   // pausa de un aparato
extern unsigned long   pausaTodoDesde, pausaTodoMs;                               // pausa de todos
extern uint16_t        reiniciosTotales[MAX_DISPOSITIVOS];  // de siempre (se guarda en la flash)
extern uint32_t        fechaReinicio[MAX_DISPOSITIVOS];     // fecha del último (0 = ninguno)
#define MAX_ORDEN (MAX_DISPOSITIVOS + MAX_GRUPOS)            // en el orden, los títulos van detrás de los aparatos
extern String          tituloGrupo[MAX_GRUPOS];             // vacío = no se usa
extern uint8_t         ordenVista[MAX_ORDEN];        // en qué orden se enseñan (solo es la vista: cada aparato sigue en su hueco)
extern bool            ordenPorIP;                          // casilla «Ordenar por IP» del panel
extern volatile uint8_t estadoRed;                          // EstadoRed
extern volatile unsigned long ultimoSinRed;                  // última vez sin WiFi o sin router
extern volatile bool   escaneando;                          // buscando redes WiFi ahora mismo
extern volatile unsigned long ultimoEscaneo;
extern volatile bool   otaEnCurso;                          // grabando programa: no actuar

// Avisos por Telegram (opcional)
extern String          cfgTgToken, cfgTgChat;
extern bool            cfgTgActivo;
extern bool            cfgTgMando;                          // 📱 hacer caso a lo que se le escribe al bot

// Configuración global
extern String          cfgSSID;
extern String          cfgPass;
extern String          cfgWebPass;
extern String          cfgIP;
extern String          cfgGW;
extern String          cfgSN;
extern String          cfgDNS;
extern int             cfgIntervalo;

// ============================================================
// PROTOTIPOS — watchdog32.ino (funciones definidas en el .ino)
// ============================================================
bool registrarPeer(const uint8_t* mac);  // registrar peer ESP-NOW dinámico
bool enviarESPNOW(int controlValue);     // enviar por broadcast a todos los enchufes
bool enviarESPNOWseguro(int controlValue, bool* confirma); // repite y espera la confirmación del enchufe

// 🧩 Periféricos (WatchdogPerifericos.cpp)
#define MAX_TABLEROS 8
enum { RF_AUTO = 0, RF_FS1000A = 1, RF_CC1101 = 2 };
enum { ENVIO_NO = 0, ENVIO_SI = 1, ENVIO_DUDA = 2 };         // DUDA: el tablero no contestó a tiempo
struct Perifericos { bool rf = false; uint8_t rfModelo = RF_AUTO; bool irTx = false, irRx = false, temp = false, dht11 = false; };
struct TableroWeb  { String nombre, ip, clave; bool activo = false; };
extern Perifericos perif;
extern TableroWeb  tableros[MAX_TABLEROS];
extern int         numTableros;
extern bool        ccPresente, tempValida;
extern float       tempC, tempH;
extern uint32_t    irUltimo, irCuenta;
extern bool        rfFalta[MAX_DISPOSITIVOS];                // no se pudo mandar la RF de encender
String perifTexto();
void   ponerPerif(const String& t);
String tablerosTexto();
String ponerTableros(const String& texto);
bool   guardarPerifNVS();
void   cargarPerifNVS();
void   iniciarPerifericos();
void   atenderPerifericos();
const char* emisorRF();
int    pedirATablero(const String& ruta, String& quien, String* respuesta = nullptr);
// RF_POR_CUALQUIERA: el emisor del Watchdog si lo tiene y, si no, un tablero
enum { RF_POR_CUALQUIERA, RF_POR_TABLERO, RF_POR_WATCHDOG };
// quien = quién lo ha hecho, o por qué no. quiere: 1 encender, 0 apagar, -1 «cambia».
// Si lo emite un tablero y el código es de un botón suyo: boton (0 = ninguno) y cómo queda.
int    enviarRF(uint32_t codigo, String& quien, int quiere = -1, int* boton = nullptr, bool* queda = nullptr, int por = RF_POR_CUALQUIERA);
int    enviarIR(uint32_t codigo, String& quien);
void   atenderAvisosEnchufe();
bool ordenEnchufe(int idx, const Dispositivo& d, bool alimentar, bool conRF);
bool enPausa(int idx);
void revisarTemporizadores();            // reencendido y fin de gracia (Core 1)
void iniciarServidorWeb();
void procesarWeb();
void handleRaiz();
void handleGuardarDispositivos();
void handleGuardarConfig();
void handleLog();
void handleStatus();
void handleBorrarLog();
void handleConfiguracion();
// Test manual desde la web
void handleTestRF();       // POST /testRF    — enviar código RF manual
void handleTestESP();      // POST /testESP   — enviar código ESP-NOW manual
void handleEstado();       // GET  /estado    — JSON para auto-refresco

// Backup / Restauración NVS
void handleExportNVS();    // GET  /exportNVS — descarga JSON con toda la config
void handleImportNVS();    // POST /importNVS — recibe el fichero JSON (por trozos)
void handleImportNVSFin(); // POST /importNVS — al terminar: aplica la config y reinicia

// WiFi multi-red
void handleConfigWiFi();      // GET  /configWiFi — página gestión multi-red
void handleGuardarWiFi();     // POST /guardarWiFi — guarda red en slot
void handleBorrarWiFi();      // GET  /borrarWiFi  — borra slot
void handleScanWiFi();        // GET  /scanWiFi    — escaneo AJAX
void handleSetPreferidaWiFi();// POST /setPreferida — marca red preferida
void conectarWiFiMultiRed();  // Conectar al arranque — intenta todas las redes
void chequearCambioWiFi();    // Llamar en loop() — auto-switch si señal mala

// Páginas y datos nuevos de la v2
void handleDispositivos();    // GET  /dispositivos      — editar los aparatos
void handleApiDispositivos(); // GET  /api/dispositivos  — sus datos
void handleAccion();          // POST /accion            — reiniciar, pausar...
void handleLogTxt();          // GET  /log.txt           — registro completo
void handleUpdate();          // GET  /update            — grabar programa desde el navegador
void handleUpdateSubida();    // POST /update            — recibe el .bin (por trozos)
void handleUpdateFin();
void handleFoto();            // GET /foto, POST /foto y botones
void handleFotoSubida();
void handleFotoFin();
void handleApiBotones();
void handleGuardarBotones();
void handleApiPerifericos();
void handleGuardarPerifericos();
void handleProbarTelegram();  // /probarTelegram: POST la pide, GET dice cómo va

// Ayuda
void handleAyuda();        // GET  /ayuda — página de documentación

// ============================================================
// PROTOTIPOS — WatchdogNVS.cpp
// ============================================================
void cargarTodoNVS();
bool guardarDispositivoNVS(int idx);
void guardarRedWiFiNVS(int slot);
void guardarWiFiPrefNVS();
void guardarConfigNVS();
void cargarConfigNVS();
void migrarNVSsiNecesario(); // ✅ migración formato antiguo → nuevo

// ============================================================
// PROTOTIPOS — WatchdogPing.cpp
// ============================================================
void ejecutarCicloPing();
Resultado comprobar(const Dispositivo& d, uint16_t* ms); // con repetición, para no equivocarse
bool pingICMP(const String& ip, int intentos);
bool routerVivo();
void iniciarRegistro();                  // el registro sobrevive a los reinicios
void iniciarAvisos();                    // tarea que manda los Telegram
void avisar(const String& texto);        // lo pone en la cola (no espera)
bool avisarSiempre(const String& texto); // lo mismo, aunque los avisos estén quitados y sin límite de largo
bool enviarTelegram(const String& texto, String& error);
bool pedirPrueba();                     // la manda la tarea de los avisos
int  estadoPrueba(String& error);
void hacerPrueba();
void guardarPendientesNVS();             // qué aparatos están apagados AHORA (por si se va la luz)
void cargarPendientesNVS();
void guardarContadoresNVS();
bool ponerOrden(const String& lista);    // "3,0,1,2..." → ordenVista
String ordenTexto();
void ponerTitulos(const String& lista);  // "Cámaras|Tableros..."
String titulosTexto();
String cambiarGrupo(const String& que, int g, int v, String titulo, int* cual);
#define MAX_APOSTA 1500
extern String aposta;                                      // 🔍 repetidos que son a propósito
bool   ponerAposta(const String& t);
String corregirEstado(int n, bool encendido);              // 🔃 lo que pone, sin mandar nada
String listaDeTablero(int t, String& txt);
bool guardarOrdenNVS();

// 🎛️ Botones (WatchdogBotones.cpp)
enum { BOTON_ESPNOW = 0, BOTON_RF = 1, BOTON_IR = 2, BOTON_TABLERO = 3, BOTON_RF_PROPIO = 4, BOTON_AMBOS = 5 };
// BOTON_RF: el código lo emite un tablero. BOTON_RF_PROPIO: lo emite el Watchdog con su emisor.
inline bool esRF(uint8_t tipo) { return tipo == BOTON_RF || tipo == BOTON_RF_PROPIO; }
enum { EST_NOSE = 0, EST_OFF = 1, EST_ON = 2, EST_OFF_CONF = 3, EST_ON_CONF = 4 };
struct BotonWeb {
  String   nombre;
  uint8_t  tipo, id;          // id = número del enchufe ESP-NOW, o botón del tablero (en RF, el que tiene ese código; 0 = no se sabe)
  uint32_t rfon, rfoff;       // códigos RF o IR (con uno solo, la orden «cambia»)
  uint8_t  estado;            // lo último que se mandó (los ESP-NOW van en estadoID)
  uint8_t  tab;               // copiado del botón 1-36 de un tablero (0 = hecho a mano)
  uint8_t  nt;                // de qué tablero: posición en leidos[]
};
extern BotonWeb botones[MAX_BOTONES];
extern int      numBotones;
extern volatile uint8_t estadoID[256];
extern bool          apagadoAdrede[MAX_DISPOSITIVOS];
extern unsigned long adredeDesde[MAX_DISPOSITIVOS];
void   ponerAdrede(int i, bool apagado);
bool   vuelveSolo(int i);                                  // apagado por alguien, pero marcado 🔒 Siempre encendido
String botonesTexto(int cuales = 0);
String ponerBotones(const String& texto);
bool   guardarBotonesNVS();
void   cargarBotonesNVS();
String pulsarBoton(int n, bool encender, bool* confirma, String& aviso);
bool   esSuEnchufe(const BotonWeb& b, const Dispositivo& d);   // aparato CON IP que cuelga de ese botón
// ⏰ Horarios, temporizadores y pausas (WatchdogHorario.cpp)
enum { H_HAY = 1, H_OBLIGATORIO = 2, H_APAGADO = 4, H_RESTO_LIBRE = 8, H_PRIORITARIO = 16 };   // H_APAGADO: en la franja tiene que estar apagado
enum { EXIGE_NADA = 0, EXIGE_APAGADO = 1, EXIGE_ENCENDIDO = 2 };
extern volatile uint8_t exigido[MAX_DISPOSITIVOS];         // qué dice ahora el horario de cada aparato
extern bool             repasarHorarios;                   // los botones han cambiado
extern const char*      origenOrden;                       // para el registro: quién pulsa
void   cargarHorarios();
void   atenderHorarios();
String horariosTexto();
void   ponerHorarios(const String& texto);
String cambiarHorario(const String& clave, const String& v);
String ponerTemporizador(const String& clave, bool on, int minutos, String& aviso);
String pausarMando(const String& clave, int minutos);
void   ponerPausa(int i, int minutos);                     // 0 la quita, -1 hasta que se quite
String horarioJSON(const BotonWeb& b);
String avisoHorario(const BotonWeb& b, bool on);
String duracion(int minutos);
String claveBoton(const BotonWeb& b);                      // "0:15": el enchufe que mueve
int    botonDeClave(const String& clave);                 // -1 = ya no está
bool   seSabeComoQueda(const BotonWeb& b);                 // false = un solo código, que cambia
bool   todoEnPausa();
// 🐕🐕 Watchdog de reserva (WatchdogReserva.cpp)
extern bool   cfgReserva, ipPuesta;
extern String cfgPrincipal, cfgPrinClave;
void   cargarReserva();
void   reservaPreguntar();                                 // en TareaPing
void   atenderReserva();                                   // en loop()
bool   reservaCallada();                                   // es el de reserva y el principal funciona: no hacer nada
bool   leeTelegram();
String ponerReserva(bool si, const String& ip, const String& clave, const String& miIP);
String reservaRespuesta(const String& quien);
String reservaEstado();
String reservaJSON();
void   exportarConfig(void (*manda)(String&, bool));
bool   aplicarImportJSON(const String& json, bool copia = false);   // copia: sin tocar IP, WiFi, contraseña ni 🧩 Periféricos
void   horariosTomar(uint32_t desde);                      // lo que tocaba hasta «desde» ya lo hizo el principal
void   escenasTomar(uint32_t desde);
void   saludTomar(uint32_t desde);
// 🎬 Escenas (WatchdogEscenas.cpp)
void   cargarEscenas();
void   atenderEscenas();                                   // en loop()
String escenasTexto();
void   ponerEscenas(const String& texto);
String cambiarEscenas(const String& texto);
int    numeroDeEscenas();
String nombreEscena(int i);
String hacerEscena(int i, const char* origen, bool telegram);
String escenasPanel();
String escenaAcabada();                                    // "" = todavía se está haciendo
void   escenasJSON(void (*manda)(String&, bool));
void   botonesParaElegir(String& j, void (*manda)(String&, bool));   // todos, con su tablero
String nombreLeido(int s);
// 🏖️ Modo vacaciones (WatchdogVacaciones.cpp)
void   cargarVacaciones();
void   atenderVacaciones();                                // en loop()
bool   vacacionesActivas();
bool   deVacaciones(const String& clave);
int    escenasCon(const String& clave);                    // en cuántas escenas está ese botón
bool   esPrioritario(uint8_t cl, uint32_t cod);            // 👑 su regla gana a todo menos a la pausa
String vacacionesTexto();
void   ponerVacaciones(const String& texto);
String activarVacaciones(bool on, int dias = 0);
String vacacionesHasta();                                  // «hasta el 10/01/2027», o vacío
String cambiarVacaciones(const String& v);
String vacacionesJSON(void (*manda)(String&, bool) = nullptr);
// 📱 Mandar desde Telegram (WatchdogOrdenes.cpp)
extern const char* mandoEstado;
void     iniciarOrdenes();
void     atenderOrdenes();                                 // en loop()
uint32_t mirarOrdenes();                                   // en la tarea «avisos»
void     cerrarOrdenes();
enum { CANAL_TG, CANAL_APP, CANAL_WEB };                    // por dónde llega la orden
String   cumplirOrden(const String& texto, int canal = CANAL_TG);
String   leerMensaje(const char* json, size_t n, uint32_t ya, int64_t& id);
const char* certificadosTelegram();
bool     otroCertificado(int fallo);
uint32_t memoriaLibre();                                    // la que vale para todo, no la de ESP.getFreeHeap()
uint32_t memoriaMinima();
// 🗄️ Lo que no cabe en la memoria de ajustes (WatchdogCajon.cpp)
enum { CAJON_ESCENAS, CAJON_VACACIONES, CAJON_LUCES, CAJON_HOY, CAJON_AYER, N_CAJONES };
#define MAX_CAJON 4080
bool   cajonGuardar(int c, const char* zona, const char* clave, const void* d, size_t n);
size_t cajonLeer(int c, const char* zona, const char* clave, void* d, size_t cabe);   // 0 = no hay nada
bool   cajonPonTexto(int c, const char* clave, const String& t);
String cajonTexto(int c, const char* clave);
int    ajustesOcupados();                                   // en tanto por ciento
#define MEMORIA_TELEGRAM 60000                              // lo que pide una conexión segura (medido: 53 KB con un certificado, y lo que gasta el WiFi al recibir)
// 🎤 App de voz (WatchdogVoz.cpp)
extern bool cfgVoz;
extern uint16_t cfgVozPuerto;
extern const char* vozEstado;
void   cargarVoz();
void   iniciarVoz();
void   atenderVoz();                                       // en loop()
void   ponerVoz(bool on, long puerto, bool otraClave);
String vozTexto();
void   ponerVozTexto(const String& t);
String vozJSON();
String vozPeticion(const String& p);
int    vozFalta(const String& p);
// 🩺 Revisión médica y parte diario (WatchdogSalud.cpp)
extern bool parteActivo;
extern int  parteHora;
void   cargarSalud();
void   saludMirado(int i, bool bien);
void   saludReinicio(int i);
void   atenderSalud();                                    // en la tarea de vigilancia
void   atenderParte();                                    // en loop()
String ponerParte(bool activo, int hora);
String parteTexto(bool deAyer);
String saludAviso(int i);
String saludJSON(int i);
String saludDesde(bool deAyer);
// 🔗 Aparatos y botones unidos (WatchdogEnlace.cpp)
bool   mismoEnchufe(const Dispositivo& d, const BotonWeb& b);
int    botonDeAparato(const Dispositivo& d);             // -1 = ninguno
int    aparatoDeBoton(const BotonWeb& b);                // -1 = ninguno
int    enlazarTodo();
uint8_t idEsp(const BotonWeb& b);                        // nº ESP-NOW que mueve ese botón (0 = ninguno)
bool   deFabrica(const BotonWeb& b);                     // «Botón 7», sin estrenar
String nombreValido(String n);
// 📥 Copiar los botones de un tablero (WatchdogTablero.cpp)
struct TableroLeido { String ip; uint32_t fecha; };      // ip vacía = hueco libre
extern TableroLeido leidos[MAX_LEIDOS];
String leidosTexto();
void   ponerLeidos(const String& texto);
String leerTablero(int t, bool hacer, String& resumen);
String olvidarTablero(int s);
int    mirarTablero(int s);                              // 0 no contesta, 1 igual que la copia, 2 ha cambiado
int    tableroDe(int s);                                 // posición en tableros[] (-1 = ya no está)
int    rutaEsp(int s, int id);                           // botón del tablero s que manda ese ESP-NOW (0 = ninguno)
bool   rutaRF(int s, uint32_t codigo);                   // ¿tiene el tablero s un botón con ese código?
void   refrescarRutas();                                 // después de cambiar botones[]
int    pedirAlTablero(int s, const String& ruta, String& quien);
bool   espPorTablero(int id, bool on, int suyo, bool todos, bool* confirma, String& quien);
String lineaBoton(const BotonWeb& b);
bool   mismoMando(const BotonWeb& a, const BotonWeb& b);
String ordenAlDia(const String& lista);
void   enlazarAlArrancar();
String guardarBotonesWeb(const String& texto);
void   aparatoCambiado(int i, const Dispositivo& antes);
String pulsarAparato(int i, bool corriente, bool* confirma, String& aviso);   // los que no tienen IP
// 🔄 Estado compartido con los tableros (WatchdogSincro.cpp)
bool    sincroRecibir(const uint8_t* d, int len);
void    luzOrden(int id, bool on);
void    luzConfirmada(int id, bool on);
long    sincroOido();
void    cargarSincro();
extern bool repasarYa;                                  // los botones han cambiado: volver a mirar qué luces hay
void    atenderSincro();
uint8_t estadoBoton(const BotonWeb& b);
bool    registrarPeer(const uint8_t* mac);
void actuarSobreDispositivo(int idx, const String& motivo);
void anadirLog(const String& dispositivo, const String& evento);
String macToString(const uint8_t* mac);
bool stringToMac(const String& str, uint8_t* mac);
String limpiarTexto(const String& s);    // quita caracteres que rompen NVS/JSON
String htmlEscape(const String& s);      // para meter texto dentro del HTML
String jsonEscape(const String& s);      // para meter texto dentro de un JSON
String jsonLineas(const String& s);      // lo mismo, conservando los saltos de línea
String formatUptime(unsigned long ms);
String formatHoraLog(const LogEntry& e); // fecha real si hay NTP, si no uptime

#endif
