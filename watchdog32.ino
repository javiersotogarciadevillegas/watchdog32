// Con el reparto de memoria de fábrica el programa ya no cabe (v3.2)
#if defined(ARDUINO_ARCH_ESP32) && !defined(ARDUINO_PARTITION_min_spiffs)
#error "CAMBIA EL REPARTO DE MEMORIA: menu Herramientas > Partition Scheme > Minimal SPIFFS (1.9MB APP with OTA/128KB SPIFFS)"
#endif

#include "WatchdogWeb.h"
#include <esp_task_wdt.h>
#include "WatchdogWeb.h"
#if CON_OTA_ARDUINO
#include <ArduinoOTA.h>
#endif

// ============================================================
// VARIABLES GLOBALES — definidas aquí, extern en .h
// ============================================================
Dispositivo    dispositivos[MAX_DISPOSITIVOS];
LogEntry       logEventos[MAX_LOG];
int            logIndex = 0;
WebServer      server(80);
Preferences    prefs;
RCSwitch       rf;

// Estado en RAM
uint8_t        fallosActuales[MAX_DISPOSITIVOS];
unsigned long  tiempoUltimoOK[MAX_DISPOSITIVOS];
unsigned long  tiempoReinicio[MAX_DISPOSITIVOS];
bool           enGracia[MAX_DISPOSITIVOS];
bool           esperandoReencender[MAX_DISPOSITIVOS];
unsigned long  tiempoApagado[MAX_DISPOSITIVOS];
uint8_t        reiniciosSeguidos[MAX_DISPOSITIVOS];
uint16_t       tApagadoReal[MAX_DISPOSITIVOS];
bool           rfUsada[MAX_DISPOSITIVOS];
bool           estabaVivo[MAX_DISPOSITIVOS];
int8_t         ultimoResultado[MAX_DISPOSITIVOS];
uint16_t       latenciaMs[MAX_DISPOSITIVOS];
unsigned long  tiempoMirado[MAX_DISPOSITIVOS];
bool           enRed[MAX_DISPOSITIVOS];
uint8_t        historia[MAX_DISPOSITIVOS], nHistoria[MAX_DISPOSITIVOS];
uint32_t       totalMiradas[MAX_DISPOSITIVOS], totalOK[MAX_DISPOSITIVOS];
uint8_t        confirmado[MAX_DISPOSITIVOS];
uint8_t        reenviosOn[MAX_DISPOSITIVOS];
volatile bool  pedirReinicio[MAX_DISPOSITIVOS];
const char*    reinicioDe[MAX_DISPOSITIVOS];
unsigned long  pausaDesde[MAX_DISPOSITIVOS], pausaMs[MAX_DISPOSITIVOS];
unsigned long  pausaTodoDesde = 0, pausaTodoMs = 0;
uint16_t       reiniciosTotales[MAX_DISPOSITIVOS];
uint32_t       fechaReinicio[MAX_DISPOSITIVOS];
uint8_t        ordenVista[MAX_ORDEN];
String         tituloGrupo[MAX_GRUPOS];
bool           ordenPorIP = false;
volatile uint8_t estadoRed = RED_BIEN;
volatile bool  otaEnCurso = false, escaneando = false;
volatile unsigned long ultimoEscaneo = 0;
volatile unsigned long ultimoSinRed = 0;

String         cfgTgToken, cfgTgChat;
bool           cfgTgActivo = false;

// Configuración global
String         cfgSSID      = DEF_SSID;
String         cfgPass      = DEF_PASS;
String         cfgWebPass   = DEF_WEBPASS;
String         cfgIP        = DEF_IP;
String         cfgGW        = DEF_GW;
String         cfgSN        = DEF_SN;
String         cfgDNS       = DEF_DNS;
int            cfgIntervalo = DEF_INTERVALO;

// ✅ Variables multi-red WiFi
String         wifiSSIDs[WIFI_MAX_SLOTS];
String         wifiPasses[WIFI_MAX_SLOTS];
int            wifiPref = 0;

// ✅ MUTEX — protege variables compartidas entre Core 0 (web) y Core 1 (ping)
SemaphoreHandle_t watchdogMutex = NULL;
// ✅ MUTEX del log — anadirLog() se llama desde los dos núcleos
SemaphoreHandle_t logMutex = NULL;
// Una orden a los enchufes cada vez (la web y la vigilancia pueden coincidir)
SemaphoreHandle_t ordenMutex = NULL;

// Handle de la tarea de ping en Core 1
TaskHandle_t TareaPing = NULL;

// ============================================================
// CONFIRMACIONES DE LOS ENCHUFES (ACK)
// Al hacer una orden, el receptor contesta a todos: 0xAC, ID, estado, 0
// ============================================================
static volatile uint8_t  ackId = 0, ackEstado = 0;
static volatile bool     ackLlego = false;

static volatile uint8_t avisoEnchufe[256];     // 1 = apagado y 2 = encendido por otro: lo atiende loop()

static void apuntarEstado(uint8_t id, bool on, bool conf) {
  uint8_t antes = estadoID[id];
  if (conf) estadoID[id] = on ? EST_ON_CONF : EST_OFF_CONF;
  else if (antes == EST_NOSE || (antes == EST_ON || antes == EST_ON_CONF) != on) estadoID[id] = on ? EST_ON : EST_OFF;
}

void OnDataRecv(const esp_now_recv_info_t* info, const uint8_t* datos, int len) {
  if (sincroRecibir(datos, len) || len != (int)sizeof(struct_ack)) return;
  if (datos[0] != 0xAC || datos[1] == 0 || datos[3] != 0) {
    // Una orden de un tablero, la Alexa...: sirve para saber cómo han quedado los enchufes
    int32_t v;
    memcpy(&v, datos, sizeof(v));
    if (v >= 1 && v <= 510) { luzOrden((v + 1) / 2, v % 2); apuntarEstado((v + 1) / 2, v % 2, false); }
    return;
  }
  luzConfirmada(datos[1], datos[2]);
  apuntarEstado(datos[1], datos[2], true);
  if (datos[1] != ackId) avisoEnchufe[datos[1]] = datos[2] ? 2 : 1;   // lo ha cambiado otro (un tablero, la Alexa...)
  if (datos[1] == ackId && datos[2] == ackEstado) ackLlego = true;
}

// ============================================================
// INICIALIZAR DISPOSITIVOS CON VALORES POR DEFECTO
// ============================================================
void inicializarDispositivosPorDefecto() {
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    dispositivos[i].nombre     = "";
    dispositivos[i].ip         = "";
    for (int j = 0; j < 6; j++) dispositivos[i].mac[j] = 0;
    dispositivos[i].numBoton   = 1;     // botón 1 por defecto
    dispositivos[i].estadoESP  = true; // relé ON con el aparato funcionando
    dispositivos[i].codigoRF   = 0;
    dispositivos[i].usarESPNOW = false;
    dispositivos[i].usarRF     = false;
    dispositivos[i].activo     = false;
    dispositivos[i].maxFallos  = DEF_MAX_FALLOS;
    dispositivos[i].tApagado   = DEF_T_APAGADO;
    dispositivos[i].tGracia    = DEF_T_GRACIA;
    dispositivos[i].codigoRFon = 0;
    dispositivos[i].tipo       = TIPO_WEB;
    dispositivos[i].puerto     = 80;
    ultimoResultado[i]         = R_SIN_MIRAR;
    if (i == 0) for (int k = 0; k < MAX_ORDEN; k++) ordenVista[k] = k;

    // Estado RAM
    fallosActuales[i]       = 0;
    tiempoUltimoOK[i]       = 0;
    tiempoReinicio[i]       = 0;
    enGracia[i]             = false;
    esperandoReencender[i]  = false;
    tiempoApagado[i]        = 0;
    reiniciosSeguidos[i]    = 0;
  }

  // Log vacío
  for (int i = 0; i < MAX_LOG; i++) {
    logEventos[i].valido = false;
  }
}

// ============================================================
// INICIALIZAR ESP-NOW
// ============================================================
void iniciarESPNOW() {
  if (esp_now_init() != ESP_OK) {
    Serial.println("❌ Error iniciando ESP-NOW");
    return;
  }
  esp_now_register_recv_cb(OnDataRecv);
  Serial.println("✅ ESP-NOW iniciado");
}

// ============================================================
// REGISTRAR PEER ESP-NOW DINÁMICO
// ============================================================
bool registrarPeer(const uint8_t* mac) {
  // Si ya existe como peer, no lo añadimos de nuevo
  if (esp_now_is_peer_exist(mac)) return true;

  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, mac, 6);
  peer.channel = 0;    // canal actual
  peer.encrypt = false;
  return (esp_now_add_peer(&peer) == ESP_OK);
}

// ============================================================
// ENVIAR ESP-NOW EN BROADCAST — FF:FF:FF:FF:FF:FF
// Todos los enchufes escuchan, no hace falta la MAC de cada uno
// ============================================================
bool enviarESPNOW(int controlValue) {
  uint8_t broadcast[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
  registrarPeer(broadcast);
  struct_message msg;
  msg.controlValue = controlValue;
  return esp_now_send(broadcast, (uint8_t*)&msg, sizeof(msg)) == ESP_OK;
}

// Manda la orden 3 veces seguidas y espera la confirmación; si no llega, repite
// (hasta 3 rondas). Repetir no hace daño: la orden dice ENCENDER o APAGAR, no «cambia».
bool enviarESPNOWseguro(int controlValue, bool* confirma) {
  *confirma = false;
  xSemaphoreTake(ordenMutex, portMAX_DELAY);
  ackLlego  = false;
  ackId     = (controlValue + 1) / 2;
  ackEstado = controlValue % 2;
  bool enviado = false;
  for (int ronda = 0; ronda < 3 && !ackLlego; ronda++) {
    // Copias muy juntas (8 ms, como los tableros). Con 30 ms, la última llegaba DESPUÉS de
    // la confirmación del enchufe: el tablero volvía a esperarla y apagaba la luz a los 4 s
    for (int c = 0; c < 3; c++) { luzOrden(ackId, ackEstado); enviado |= enviarESPNOW(controlValue); delay(8); }
    for (int t = 0; t < 70 && !ackLlego; t++) delay(10);
  }
  *confirma = ackLlego;
  if (!ackLlego && enviado) estadoID[ackId] = ackEstado ? EST_ON : EST_OFF;
  ackId = 0;
  xSemaphoreGive(ordenMutex);
  return enviado;
}

// El enchufe no ha contestado: puede que el Watchdog no llegue. Se le pide a los tableros que
// tienen ese enchufe en alguno de sus botones, empezando por «suyo». todos = seguir hasta que conteste.
// No hace daño repetir: la orden dice ENCENDER o APAGAR, no «cambia».
bool espPorTablero(int id, bool on, int suyo, bool todos, bool* confirma, String& quien) {
  bool hecho = false;
  xSemaphoreTake(ordenMutex, portMAX_DELAY);
  for (int v = 0; v < MAX_LEIDOS && !*confirma && (!hecho || todos); v++) {
    int s = (suyo + v) % MAX_LEIDOS, b = rutaEsp(s, id);
    if (!b) continue;
    String nombre;
    ackLlego = false; ackEstado = on; ackId = id;
    if (pedirAlTablero(s, "/botonPon?b=" + String(b) + "&on=" + (on ? "1" : "0"), nombre) != ENVIO_SI) continue;   // si hay duda, repetirlo no hace daño
    for (int t = 0; t < 120 && !ackLlego; t++) delay(10);
    *confirma = ackLlego;
    hecho = true;
    quien = nombre;
  }
  ackId = 0;
  xSemaphoreGive(ordenMutex);
  if (hecho && !*confirma) estadoID[id] = on ? EST_ON : EST_OFF;
  return hecho;
}

bool rfFalta[MAX_DISPOSITIVOS];

// Un enchufe ha confirmado una orden que no era nuestra: si alguien ha apagado a
// propósito un aparato vigilado, no hay que volver a encenderlo.
void atenderAvisosEnchufe() {
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    const Dispositivo& d = dispositivos[i];
    if (!d.activo || !d.usarESPNOW || !avisoEnchufe[d.numBoton] || esperandoReencender[i] || enGracia[i]) continue;
    bool corriente = (avisoEnchufe[d.numBoton] == 2) == d.estadoESP;
    if (!corriente && !apagadoAdrede[i]) {
      ponerAdrede(i, true);
      anadirLog(d.nombre, vuelveSolo(i) ? "🔒 Lo han apagado desde otro sitio (tablero, Alexa...): se vuelve a encender en 1 minuto"
                                        : "🎛️ Apagado desde otro sitio (tablero, Alexa...): no se vigila hasta que se encienda");
    } else if (corriente && apagadoAdrede[i]) ponerAdrede(i, false);
  }
  for (int k = 0; k < 256; k++) if (avisoEnchufe[k]) avisoEnchufe[k] = 0;
}

// ============================================================
// ORDEN AL ENCHUFE — alimentar=true da corriente, false la corta.
// Devuelve true si el enchufe ha confirmado por ESP-NOW.
// ============================================================
bool ordenEnchufe(int idx, const Dispositivo& d, bool alimentar, bool conRF) {
  bool conf = false;
  for (int k = 0; k < 100 && escaneando; k++) delay(100);   // buscando redes: la radio está en otro canal
  if (d.usarESPNOW) {
    bool on = alimentar ? d.estadoESP : !d.estadoESP;
    int cv = (d.numBoton * 2) - (on ? 1 : 0);
    enviarESPNOWseguro(cv, &conf);
    String porQuien;
    if (!conf && espPorTablero(d.numBoton, on, 0, true, &conf, porQuien)) anadirLog(d.nombre, "📡 El enchufe no contesta al Watchdog: la orden la ha mandado también " + porQuien + (conf ? " y ha confirmado" : ""));
    confirmado[idx] = conf ? 1 : 2;
    Serial.printf("📡 %s: B%d→%s (%d) %s\n", d.nombre.c_str(), d.numBoton, on ? "ON" : "OFF", cv,
                  conf ? "CONFIRMADO por el enchufe" : "sin confirmación");
  }
  if (conRF && d.codigoRF) {
    bool unSoloCodigo = d.codigoRFon == 0 || d.codigoRFon == d.codigoRF;
    // Con un solo código la RF «cambia» el estado: si el enchufe ya ha confirmado el
    // corte por ESP-NOW, mandarla lo volvería a encender. Entonces no se usa.
    if (!alimentar && conf && unSoloCodigo) rfUsada[idx] = false;
    else {
      String quien;
      int r = enviarRF(alimentar && !unSoloCodigo ? d.codigoRFon : d.codigoRF, quien);
      if (r != ENVIO_SI) anadirLog(d.nombre, "📻 RF " + String(alimentar ? "de encender" : "de apagar") + (r == ENVIO_NO ? " sin mandar: " : ": ") + quien);
      else Serial.printf("📻 %s: RF por %s\n", d.nombre.c_str(), quien.c_str());
      if (alimentar) rfFalta[idx] = r == ENVIO_NO;             // se volverá a intentar
      else if (r == ENVIO_NO) rfUsada[idx] = false;            // no se cortó: no hay que «encender»
    }
  }
  return conf;
}

// ============================================================
// REVISAR TEMPORIZADORES — reencendido tras apagado y fin de gracia
// Se llama cada TICK_TAREA_MS desde la tarea de vigilancia (y también
// entre comprobación y comprobación), así los tiempos se cumplen
// aunque el intervalo sea de 30 s o más.
// ============================================================
void revisarTemporizadores() {
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    // 🔒 Siempre encendido: alguien lo ha apagado, así que se le devuelve la corriente
    if (vuelveSolo(i) && millis() - adredeDesde[i] >= ESPERA_SIEMPRE_MS) {
      Dispositivo s = dispositivos[i];
      ponerAdrede(i, false);                         // le da su tiempo para arrancar y se vuelve a vigilar
      reenviosOn[i] = 0;
      rfFalta[i]    = false;
      bool conf = ordenEnchufe(i, s, true, s.usarRF && s.codigoRFon && s.codigoRFon != s.codigoRF);
      anadirLog(s.nombre, String(s.siempre ? "🔒 Siempre encendido" : "⏰ Por su horario") + ": lo habían apagado y lo he vuelto a encender" + (conf ? " (confirmado por el enchufe)" : ""));
      avisar("🔒 " + s.nombre + ": lo habían apagado y lo he vuelto a encender.");
      continue;
    }
    bool reencender = false, finGracia = false, repetirOn = false;
    Dispositivo d;

    if (xSemaphoreTake(watchdogMutex, pdMS_TO_TICKS(100)) != pdTRUE) continue;
    if (esperandoReencender[i]) {
      reencender = millis() - tiempoApagado[i] >= tApagadoReal[i] * 1000UL;
    } else if (enGracia[i]) {
      unsigned long t = millis() - tiempoReinicio[i];
      bool insistir = rfFalta[i] && reenviosOn[i] < 10;         // la RF de encender no salió
      finGracia = t >= dispositivos[i].tGracia * 1000UL && !insistir;
      if (finGracia) enGracia[i] = false;
      // El enchufe no confirmó que ha dado corriente: se le repite a los 5, 10 y 15 s
      else if ((insistir || (dispositivos[i].usarESPNOW && confirmado[i] == 2 && reenviosOn[i] < 3)) && t >= (reenviosOn[i] + 1) * 5000UL) {
        reenviosOn[i]++;
        repetirOn = true;
      }
    }
    if (reencender || finGracia || repetirOn) d = dispositivos[i]; // copia para usar fuera del mutex
    xSemaphoreGive(watchdogMutex);

    if (reencender) {
      // Si estaba vivo al apagarlo (botón «Reiniciar») y SIGUE contestando, el enchufe no ha cortado
      bool noCorto = estabaVivo[i] && WiFi.status() == WL_CONNECTED && pingICMP(d.ip, 2);
      estabaVivo[i] = false;
      bool unSoloCodigo = d.codigoRFon == 0 || d.codigoRFon == d.codigoRF;
      // ...y con un solo código de RF, mandarlo otra vez lo apagaría: mejor no
      bool conf = ordenEnchufe(i, d, true, rfUsada[i] && !(noCorto && unSoloCodigo));

      xSemaphoreTake(watchdogMutex, portMAX_DELAY);
      esperandoReencender[i] = false;
      enGracia[i]            = true;
      tiempoReinicio[i]      = millis();
      fallosActuales[i]      = 0;
      reenviosOn[i]          = 0;
      xSemaphoreGive(watchdogMutex);
      guardarPendientesNVS();

      if (noCorto) {
        anadirLog(d.nombre, "❗ Seguía encendido: el enchufe NO ha cortado la corriente. Revisa el nº de botón, el código y el canal");
        avisar("❗ " + d.nombre + ": el enchufe no ha cortado la corriente. Revisa su configuración.");
      } else {
        anadirLog(d.nombre, "🔛 Corriente devuelta tras " + String(tApagadoReal[i]) + " s" + (conf ? " (confirmado por el enchufe)" : ""));
      }
    }

    if (repetirOn) ordenEnchufe(i, d, true, rfFalta[i]);
    if (finGracia) Serial.printf("✅ %s — fin de gracia, vigilancia reanudada\n", d.nombre.c_str());
  }
}

// Botón «Reiniciar» de la web: se hace aquí, en la tarea de vigilancia
static void atenderPeticiones() {
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    if (!pedirReinicio[i]) continue;
    pedirReinicio[i] = false;
    if (esperandoReencender[i]) continue;
    ponerAdrede(i, false);
    xSemaphoreTake(watchdogMutex, portMAX_DELAY);
    Dispositivo d = dispositivos[i];
    enGracia[i] = false;
    reiniciosSeguidos[i] = 0;
    xSemaphoreGive(watchdogMutex);
    estabaVivo[i] = d.ip.length() && WiFi.status() == WL_CONNECTED && pingICMP(d.ip, 2);
    actuarSobreDispositivo(i, reinicioDe[i] ? reinicioDe[i] : "pedido desde la web");
    reinicioDe[i] = nullptr;
  }
}

// ============================================================
// TAREA DE VIGILANCIA — comprobaciones + reencendido/gracia
// Es una tarea aparte para no bloquear el servidor web, que va en loop()
// La reconexión WiFi la hace solo chequearCambioWiFi() en loop()
// ============================================================
void TareaPingCodigo(void* pvParameters) {
  esp_task_wdt_add(NULL); // vigilar también esta tarea
  bool primerCiclo = true;
  unsigned long ultimoCicloPing = 0;

  for (;;) {
    esp_task_wdt_reset();

    if (otaEnCurso) { vTaskDelay(pdMS_TO_TICKS(TICK_TAREA_MS)); continue; }  // grabando programa
    atenderPeticiones();
    atenderMirar();

    // Ciclo de ping cada cfgIntervalo segundos
    if (WiFi.status() == WL_CONNECTED &&
        (primerCiclo || millis() - ultimoCicloPing >= (unsigned long)cfgIntervalo * 1000UL)) {
      primerCiclo = false;
      ultimoCicloPing = millis();
      if (!reservaCallada()) { ejecutarCicloPing(); atenderSalud(); }
    }

    reservaPreguntar();

    // Comprobar reencendidos y fin de gracia (cada medio segundo)
    revisarTemporizadores();

    vTaskDelay(pdMS_TO_TICKS(TICK_TAREA_MS));
  }
}

// ============================================================
// WATCHDOG HARDWARE — si el programa se cuelga, el ESP32 se reinicia
// ============================================================
void iniciarWatchdogHardware() {
  esp_task_wdt_config_t cfg = {};
  cfg.timeout_ms     = WDT_TIMEOUT_S * 1000;
  cfg.idle_core_mask = 0;      // no vigilar las tareas idle
  cfg.trigger_panic  = true;   // reiniciar al saltar
  if (esp_task_wdt_reconfigure(&cfg) != ESP_OK) esp_task_wdt_init(&cfg);
  esp_task_wdt_add(NULL);      // vigilar loop()
  Serial.printf("✅ Watchdog hardware activo (%ds)\n", WDT_TIMEOUT_S);
}

// ============================================================
// OTA — actualizar el programa por WiFi desde el IDE de Arduino
// Herramientas → Puerto → "watchdog32 at 192.168.1.250"
// Contraseña: la misma que la de la web
// ============================================================
void iniciarOTA() {
#if CON_OTA_ARDUINO
  ArduinoOTA.setHostname(OTA_HOSTNAME);
  ArduinoOTA.setPassword(cfgWebPass.c_str());
  ArduinoOTA.onStart([]() {
    Serial.println("⬆️ OTA: actualización iniciada");
    otaEnCurso = true;                        // no actuar sobre enchufes mientras tanto
  });
  ArduinoOTA.onProgress([](unsigned int, unsigned int) { esp_task_wdt_reset(); });
  ArduinoOTA.onEnd([]()   { Serial.println("✅ OTA: terminada, reiniciando"); });
  ArduinoOTA.onError([](ota_error_t e) {
    Serial.printf("❌ OTA error %u\n", e);
    otaEnCurso = false;
  });
  ArduinoOTA.begin();
  Serial.println("✅ OTA lista — host: " OTA_HOSTNAME);
#endif
}

// ============================================================
// SETUP
// ============================================================
static const char* motivoArranque() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:  return "encendido (o corte de luz)";
    case ESP_RST_SW:       return "reinicio pedido por el programa";
    case ESP_RST_PANIC:    return "💥 fallo del programa";
    case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: return "⏱️ el programa se había bloqueado";
    case ESP_RST_BROWNOUT: return "⚡ bajada de tensión (fuente o cable)";
    default:               return "otro";
  }
}

SET_LOOP_TASK_STACK_SIZE(16 * 1024);   // el Telegram de prueba (conexión segura) necesita más pila

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n🐕 WATCHDOG ESP32 " VERSION_WD " — Arrancando...");

  // 1. LED de estado
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH);

  // 2. Crear mutex ANTES de nada (el log y las tareas los usan)
  watchdogMutex = xSemaphoreCreateMutex();
  logMutex      = xSemaphoreCreateMutex();
  ordenMutex    = xSemaphoreCreateMutex();
  if (watchdogMutex == NULL || logMutex == NULL || ordenMutex == NULL) {
    Serial.println("❌ Error creando mutex — reiniciando");
    delay(1000); ESP.restart();
  }
  Serial.println("✅ Mutex creados");

  // 3. Watchdog hardware
  iniciarWatchdogHardware();

  // 4. Inicializar dispositivos con defaults
  inicializarDispositivosPorDefecto();

  // 5. Migrar NVS si viene de versión antigua (11 claves → 1 clave por dispositivo)
  //    Si ya está en formato nuevo no hace nada — seguro llamarlo siempre
  migrarNVSsiNecesario();

  // 6. Cargar NVS
  cargarTodoNVS();
  Serial.println("✅ NVS cargado");

  // Registro guardado, contadores y aparatos que se quedaron apagados
  iniciarRegistro();
  cargarPendientesNVS();
  cargarBotonesNVS();
  cargarPerifNVS();
  cargarHorarios();
  cargarVacaciones();
  cargarEscenas();
  cargarSalud();
  cargarReserva();
  cargarVoz();
  enlazarAlArrancar();
  cargarSincro();

  // 7. Conectar WiFi — multi-red
  conectarWiFiMultiRed();
  esp_task_wdt_reset();

  // 8. Hora real por internet (se sincroniza sola en segundo plano)
  configTzTime(NTP_TZ, NTP_SERVER);

  // 9. Iniciar ESP-NOW
  iniciarESPNOW();

  // 10. RF, infrarrojos y temperatura (solo lo marcado en 🧩 Periféricos)
  iniciarPerifericos();
  Serial.println("✅ RF propia: " + String(emisorRF()[0] ? emisorRF() : "no (se pide a los tableros)"));

  // 11. Las órdenes se mandan «a todos» (broadcast): basta con apuntar esa dirección.
  //     (El ESP32 solo admite 20; apuntar la MAC de cada aparato las agotaría)
  const uint8_t aTodos[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
  if (!registrarPeer(aTodos)) Serial.println("❌ ESP-NOW: no se pudo preparar el envío a los enchufes");

  // 12. Iniciar servidor web y OTA
  iniciarServidorWeb();
  Serial.println("✅ Servidor web en http://" + WiFi.localIP().toString());
  iniciarOTA();

  // 13. Lanzar la tarea de vigilancia
  xTaskCreatePinnedToCore(
    TareaPingCodigo,  // función
    "TareaPing",      // nombre
    10240,            // stack (HTTP + escribir el registro en la flash)
    NULL,             // parámetros
    1,                // prioridad
    &TareaPing,       // handle
    1                 // Core 1
  );
  Serial.println("✅ Tarea de vigilancia lanzada");

  iniciarAvisos();
  iniciarVoz();
  anadirLog("SISTEMA", "Watchdog " VERSION_WD " arrancado: " + String(motivoArranque()) + ". IP: " + WiFi.localIP().toString() + ", canal " + String(WiFi.channel()));
  avisar("🐕 Watchdog en marcha: " + String(motivoArranque()));
  digitalWrite(LED_PIN, LOW);
  Serial.println("--- SISTEMA LISTO ---");
}

// ============================================================
// LOOP — servidor web, OTA y WiFi
// ============================================================
void loop() {
  esp_task_wdt_reset();
  procesarWeb();
  atenderPerifericos();
  atenderAvisosEnchufe();
  atenderSincro();
  atenderHorarios();
  atenderVacaciones();
  atenderEscenas();
  atenderReserva();
  atenderParte();
  atenderOrdenes();
  atenderVoz();
#if CON_OTA_ARDUINO
  ArduinoOTA.handle();
#endif
  chequearCambioWiFi(); // reconexión y auto-switch si señal mala
  delay(2);
}
