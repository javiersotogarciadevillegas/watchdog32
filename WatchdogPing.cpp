#include "WatchdogWeb.h"
#include <esp_task_wdt.h>
#include "WatchdogRegistro.h"
#include "WatchdogHardware.h"
#include <NetworkClient.h>
#include "ping/ping_sock.h"

// ============================================================
// CONVERTIR MAC uint8_t[6] → String "AA:BB:CC:DD:EE:FF"
// ============================================================
String macToString(const uint8_t* mac) {
  char buf[18];
  snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X",
    mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return String(buf);
}

// ============================================================
// CONVERTIR String "AA:BB:CC:DD:EE:FF" → uint8_t[6]
// ============================================================
bool stringToMac(const String& str, uint8_t* mac) {
  if (str.length() != 17) return false;
  for (int i = 0; i < 6; i++) {
    String byte_str = str.substring(i * 3, i * 3 + 2);
    mac[i] = (uint8_t)strtoul(byte_str.c_str(), nullptr, 16);
  }
  return true;
}

// ============================================================
// LIMPIAR TEXTO — quita '|' (separador de la NVS) y caracteres
// de control (saltos de línea, tabuladores...)
// ============================================================
String limpiarTexto(const String& s) {
  String r;
  r.reserve(s.length());
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '|' || (uint8_t)c < 0x20) continue;
    r += c;
  }
  r.trim();
  return r;
}

// ============================================================
// ESCAPAR PARA HTML — evita que un nombre con comillas o < >
// rompa la página
// ============================================================
String htmlEscape(const String& s) {
  String r;
  r.reserve(s.length() + 8);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    switch (c) {
      case '&':  r += "&amp;";  break;
      case '<':  r += "&lt;";   break;
      case '>':  r += "&gt;";   break;
      case '"':  r += "&quot;"; break;
      case '\'': r += "&#39;";  break;
      default:   r += c;
    }
  }
  return r;
}

// ============================================================
// ESCAPAR PARA JSON — comillas y barras invertidas
// ============================================================
String jsonEscape(const String& s) {
  String r;
  r.reserve(s.length() + 4);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') { r += '\\'; r += c; }
    else if ((uint8_t)c >= 0x20) r += c;  // los de control se descartan
  }
  return r;
}

String jsonLineas(const String& s) {
  String r;
  int ini = 0, fin;
  while ((fin = s.indexOf('\n', ini)) >= 0) { r += jsonEscape(s.substring(ini, fin)) + "\\n"; ini = fin + 1; }
  return r + jsonEscape(s.substring(ini));
}

// ============================================================
// HORA DE UNA ENTRADA DEL LOG — fecha real si ya había NTP,
// si no, el tiempo desde el arranque
// ============================================================
String formatHoraLog(const LogEntry& e) {
  if (e.hora > 1600000000) {  // fecha válida (posterior a 2020)
    struct tm t;
    localtime_r(&e.hora, &t);
    char buf[20];
    strftime(buf, sizeof(buf), "%d/%m %H:%M:%S", &t);
    return String(buf);
  }
  return formatUptime(e.timestamp);
}

// ============================================================
// REGISTRO — en pantalla (RAM) y en la flash (WatchdogRegistro.cpp)
// ============================================================
static void ponerEnRam(const String& disp, const String& evento, time_t hora) {
  LogEntry& e = logEventos[logIndex];
  e.dispositivo = disp;
  e.evento      = evento;
  e.timestamp   = millis();
  e.hora        = hora;
  e.valido      = true;
  logIndex = (logIndex + 1) % MAX_LOG; // circular
}

void anadirLog(const String& dispositivo, const String& evento) {
  time_t ahora = time(nullptr);
  if (logMutex) xSemaphoreTake(logMutex, portMAX_DELAY);
  ponerEnRam(dispositivo, evento, ahora);
  registroEscribir(limpiarTexto(dispositivo).c_str(), limpiarTexto(evento).c_str(), ahora > 1600000000 ? (uint32_t)ahora : 0);
  if (logMutex) xSemaphoreGive(logMutex);
  Serial.printf("📋 LOG: [%s] %s\n", dispositivo.c_str(), evento.c_str());
}

void iniciarRegistro() {
  if (!registroIniciar()) { Serial.println("⚠️ Sin partición para el registro: solo se guarda en RAM"); return; }
  RegistroFlash r;
  for (uint32_t n = 0; n < registroHuecos(); n++) {
    if (!registroLeer(n, r)) continue;
    int i = logIndex;
    ponerEnRam(r.disp, r.evento, r.hora);
    if (r.hora == 0) logEventos[i].timestamp = 0;   // de antes y sin hora: que no parezca de ahora
  }
}

// ============================================================
// COMPROBACIONES
// ============================================================
static SemaphoreHandle_t semPing = NULL;
static volatile uint32_t pingRecibidos = 0;

static void finPing(esp_ping_handle_t h, void*) {
  uint32_t n = 0;
  esp_ping_get_profile(h, ESP_PING_PROF_REPLY, &n, sizeof(n));
  pingRecibidos = n;
  xSemaphoreGive(semPing);
}

// Ping de los de verdad (ICMP). Solo se usa desde la tarea de vigilancia.
bool pingICMP(const String& ip, int intentos) {
  IPAddress a;
  if (!a.fromString(ip) && !WiFi.hostByName(ip.c_str(), a)) return false;
  if (!semPing) semPing = xSemaphoreCreateBinary();
  xSemaphoreTake(semPing, 0);

  esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
  IP_ADDR4(&cfg.target_addr, a[0], a[1], a[2], a[3]);
  cfg.count       = intentos;
  cfg.interval_ms = 200;
  cfg.timeout_ms  = 800;
  cfg.task_stack_size = 3072;
  esp_ping_callbacks_t cb = {};
  cb.on_ping_end = finPing;
  esp_ping_handle_t h;
  if (esp_ping_new_session(&cfg, &cb, &h) != ESP_OK) return false;
  pingRecibidos = 0;
  esp_ping_start(h);
  xSemaphoreTake(semPing, pdMS_TO_TICKS(1200UL * intentos + 2000));
  esp_ping_stop(h);
  esp_ping_delete_session(h);
  return pingRecibidos > 0;
}

static bool abrePuerto(const String& ip, uint16_t puerto, int ms) {
  NetworkClient c;
  bool ok = c.connect(ip.c_str(), puerto, ms);
  c.stop();
  return ok;
}

static bool presente(const String& ip, uint8_t mac[6]) {
  IPAddress a;
  if (!a.fromString(ip) && !WiFi.hostByName(ip.c_str(), a)) return false;
  uint8_t b[4] = {a[0], a[1], a[2], a[3]};
  return hwEnRed(b, mac);
}

// Pide http://IP:puerto/status. Cualquier respuesta (200, 401, 404...) es que está vivo.
static int contestaWeb(const String& ip, uint16_t puerto) {
  HTTPClient http;
  http.begin("http://" + ip + (puerto == 80 ? "" : ":" + String(puerto)) + "/status");
  http.setReuse(false);
  http.setConnectTimeout(3000);
  http.setTimeout(4000);
  int codigo = http.GET();
  http.end();
  return codigo;
}

// Comprueba un aparato SIN fiarse de un solo fallo: si no contesta, espera un
// momento y repite; y si sigue sin contestar le hace un ping, para saber si está
// apagado del todo o solo se le ha colgado la página.
Resultado comprobar(const Dispositivo& d, uint16_t* ms) {
  unsigned long inicio = millis();
  *ms = 0;
  uint8_t mac[6];
  for (int vez = 0; vez < 2; vez++) {
    if (vez) { esp_task_wdt_reset(); vTaskDelay(pdMS_TO_TICKS(1500)); }
    unsigned long t0 = millis();
    bool ok = d.tipo == TIPO_PING   ? pingICMP(d.ip, 3)
            : d.tipo == TIPO_PUERTO ? abrePuerto(d.ip, d.puerto, 3000)
            : d.tipo == TIPO_RED    ? (pingICMP(d.ip, 2) || presente(d.ip, mac))
            :                         contestaWeb(d.ip, d.puerto) > 0;
    if (ok) { *ms = (uint16_t)min(millis() - t0, 65535UL); return R_VIVO; }
  }
  esp_task_wdt_reset();
  bool contestaPing = d.tipo != TIPO_PING && d.tipo != TIPO_RED && pingICMP(d.ip, 3);
  // Si a la vez se estaban buscando redes WiFi, este fallo no vale
  if (escaneando || (ultimoEscaneo && ultimoEscaneo - inicio < millis() - inicio + 1)) return R_SIN_MIRAR;
  if (contestaPing) return R_A_MEDIAS;
  return R_MUERTO;
}

// ── ❔ ¿Es seguro lo que dice el panel? ──────────────────────
// Solo se da por seguro lo que se ha visto hace poco, con la red bien y sin contradicciones.
String dudaDe(int i) {
  int8_t r = ultimoResultado[i];
  if (r == R_SIN_MIRAR) return "";                    // ya pone «Sin comprobar todavía»
  if (WiFi.status() != WL_CONNECTED) return "el Watchdog se ha quedado sin WiFi";
  if (r == R_MUERTO && estadoRed == RED_SIN_ROUTER) return "el router no contesta";
  if (r == R_MUERTO && estadoRed == RED_CAIDA_GENERAL) return "han caído varios a la vez: puede ser la red";
  unsigned long hace = (millis() - tiempoMirado[i]) / 1000;
  if (hace > max(240UL, cfgIntervalo * 3UL + 60)) return "hace " + String(hace / 60) + " min que no se ha podido comprobar";
  if (r == R_MUERTO && enRed[i]) return "no contesta, pero hay algo encendido con esa IP";
  int n = nHistoria[i], si = __builtin_popcount(historia[i] & ((1u << n) - 1));
  if (r == R_MUERTO && n > 1 && (historia[i] & 2)) return "solo ha fallado una vez: se está volviendo a mirar";
  if (r == R_MUERTO && n == 1) return "solo se ha mirado una vez";
  // Va y viene: alterna entre contestar y no contestar
  int cambios = 0;
  for (int k = 0; k + 1 < n; k++) cambios += ((historia[i] >> k) & 1) != ((historia[i] >> (k + 1)) & 1);
  if (cambios >= 3) return "va y viene: ha contestado " + String(si) + " de las últimas " + String(n) + " veces (WiFi flojo)";
  return "";
}

// ── 🔎 «Comprobar ahora»: qué contesta exactamente un aparato ──
volatile int mirarI = -1;
String       mirarTexto;

void atenderMirar() {
  int i = mirarI;
  if (i < 0) return;
  xSemaphoreTake(watchdogMutex, portMAX_DELAY);
  Dispositivo d = dispositivos[i];
  xSemaphoreGive(watchdogMutex);
  String t;
  uint8_t mac[6];
  esp_task_wdt_reset();
  pingICMP(d.ip, 4);
  uint32_t pings = pingRecibidos;
  t = "Ping: contesta " + String(pings) + " de 4\n";
  esp_task_wdt_reset();
  bool puerta;
  if (d.tipo == TIPO_PUERTO) {
    puerta = abrePuerto(d.ip, d.puerto, 3000);
    t += "Puerto " + String(d.puerto) + ": " + (puerta ? "abierto" : "no contesta") + "\n";
  } else {
    int c = contestaWeb(d.ip, d.puerto);
    puerta = c > 0;
    t += "Página web: " + (puerta ? "contesta (código " + String(c) + ")" : String("no contesta")) + "\n";
  }
  esp_task_wdt_reset();
  bool red = presente(d.ip, mac);
  t += "En la red: " + (red ? "sí, con la MAC " + macToString(mac) : String("no aparece")) + "\n\n";
  bool apuntada = false;
  for (int k = 0; k < 6; k++) apuntada |= d.mac[k] != 0;
  if (pings || puerta) t += "✅ Hay algo ENCENDIDO en esa IP.";
  else if (red) t += "🟡 Hay algo encendido en esa IP, pero no contesta. Si es un ordenador, un móvil o una tele es normal: en 📡 Aparatos elige «Que esté en la red».";
  else t += "❌ APAGADO o fuera de la red: no ha contestado de ninguna forma.";
  if (red && apuntada && memcmp(mac, d.mac, 6)) t += "\n\n⚠️ La MAC no es la que apuntaste (" + macToString(d.mac) + "): puede que esa IP la tenga ahora otro aparato. Con un repetidor de por medio también puede cambiar.";
  mirarTexto = t;
  mirarI = -1;
}

bool routerVivo() {
  String gw = WiFi.gatewayIP().toString();
  return pingICMP(gw, 3) || abrePuerto(gw, 80, 1500) || abrePuerto(gw, 53, 1500);
}

bool enPausa(int i) {
  return (pausaTodoMs && millis() - pausaTodoDesde < pausaTodoMs) ||
         (pausaMs[i] && millis() - pausaDesde[i] < pausaMs[i]);
}

// ============================================================
// APAGAR UN APARATO (lo vuelve a encender revisarTemporizadores)
// ============================================================
void actuarSobreDispositivo(int idx, const String& motivo) {
  xSemaphoreTake(watchdogMutex, portMAX_DELAY);
  Dispositivo d = dispositivos[idx];
  uint8_t antes = reiniciosSeguidos[idx];
  xSemaphoreGive(watchdogMutex);

  if (!d.usarESPNOW && !(d.usarRF && d.codigoRF)) {
    if (antes == 0) anadirLog(d.nombre, "❗ Habría que reiniciarlo (" + motivo + ") pero no tiene marcado ni ESP-NOW ni RF");
    if (antes == 0) avisar("❗ " + d.nombre + " no responde y no tiene enchufe configurado para reiniciarlo");
    xSemaphoreTake(watchdogMutex, portMAX_DELAY);
    reiniciosSeguidos[idx] = max((int)antes, 1);   // avisar una sola vez
    tiempoReinicio[idx] = millis();
    fallosActuales[idx] = 0;
    xSemaphoreGive(watchdogMutex);
    return;
  }

  int seg = segundosApagado(d.tApagado, antes);
  // Primero se apunta que queda apagado (también en la flash) y luego se corta:
  // pase lo que pase después, siempre se le devolverá la corriente.
  xSemaphoreTake(watchdogMutex, portMAX_DELAY);
  if (apagadoAdrede[idx]) { xSemaphoreGive(watchdogMutex); return; }   // lo acabas de apagar tú con un botón
  esperandoReencender[idx] = true;
  tiempoApagado[idx]       = millis();
  tApagadoReal[idx]        = seg;
  rfUsada[idx]             = d.usarRF && d.codigoRF != 0;
  rfFalta[idx]             = false;
  confirmado[idx]          = 0;
  if (reiniciosSeguidos[idx] < 255) reiniciosSeguidos[idx]++;
  if (reiniciosTotales[idx] < 65535) reiniciosTotales[idx]++;
  time_t t = time(nullptr);
  fechaReinicio[idx] = t > 1600000000 ? (uint32_t)t : 0;
  xSemaphoreGive(watchdogMutex);
  guardarPendientesNVS();
  guardarContadoresNVS();
  saludReinicio(idx);

  anadirLog(d.nombre, "🚨 REINICIO: " + motivo + " (apagado " + String(seg) + " s)");
  bool conf = ordenEnchufe(idx, d, false, rfUsada[idx]);
  xSemaphoreTake(watchdogMutex, portMAX_DELAY);
  tiempoApagado[idx] = millis();          // el rato apagado cuenta desde que sale la orden
  xSemaphoreGive(watchdogMutex);
  guardarPendientesNVS();                 // ordenEnchufe puede haber decidido no usar la RF

  if (d.usarESPNOW && !conf) anadirLog(d.nombre, "📡 El enchufe no ha confirmado el apagado (enchufe antiguo, otro canal o nº de botón equivocado)");
  avisar("🔄 Reiniciando " + d.nombre + ": " + motivo + (conf ? ". El enchufe confirma el corte." : "."));
}

// ============================================================
// CICLO DE VIGILANCIA — cada cfgIntervalo segundos
//   1) se comprueban todos   2) se mira si el problema es la red
//   3) se reinicia como mucho UNO cada vez
// ============================================================
void ejecutarCicloPing() {
  static bool routerContestoAntes = false;
  static bool hayCaidaGeneral = false, porCantidad = false;
  static unsigned long inicioCaida = 0;
  static uint8_t mudas[MAX_DISPOSITIVOS];      // veces seguidas sin contestar ni al ping
  Resultado res[MAX_DISPOSITIVOS];
  int comprobados = 0, vivos = 0, muertos = 0;
  String router = WiFi.gatewayIP().toString();

  // ── 1) Comprobar ──────────────────────────────────────────
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    res[i] = R_SIN_MIRAR;
    esp_task_wdt_reset();
    revisarTemporizadores();
    atenderMirar();
    if (otaEnCurso) return;

    if (xSemaphoreTake(watchdogMutex, pdMS_TO_TICKS(100)) != pdTRUE) continue;
    Dispositivo d = dispositivos[i];
    bool saltar   = esperandoReencender[i] || enGracia[i];
    bool sinCorte = !d.usarESPNOW && !(d.usarRF && d.codigoRF);
    // Lleva mucho caído (o ya se avisó y no se puede reiniciar): no cuenta para juzgar la red
    bool cronico  = reiniciosSeguidos[i] >= MAX_REINICIOS_SEGUIDOS || (sinCorte && reiniciosSeguidos[i] > 0);
    bool seguia   = cronico && ultimoResultado[i] == R_MUERTO;
    xSemaphoreGive(watchdogMutex);
    if (!d.activo || d.ip.length() == 0 || saltar || d.ip == cfgIP) continue;   // a sí mismo no puede vigilarse
    if (apagadoAdrede[i]) {
      // Apagado por ti con un botón: solo se mira si alguien lo ha vuelto a encender
      if (millis() - adredeDesde[i] < 30000UL) continue;
      if (!pingICMP(d.ip, 2)) { seFue[i] = true; continue; }
      bool volvio = seFue[i];
      ponerAdrede(i, false);
      if (volvio) anadirLog(d.nombre, "👀 Vuelve a estar encendido: se vigila otra vez");
      else {
        anadirLog(d.nombre, "❗ Se mandó apagar, pero sigue encendido: ese enchufe no le corta la corriente");
        avisar("❗ " + d.nombre + ": se mandó apagar, pero sigue encendido");
      }
      continue;
    }

    uint16_t ms = 0;
    uint8_t mac[6];
    // Los que llevan mucho apagados se miran deprisa, para no retrasar a los demás
    bool nada = seguia && !escaneando && !pingICMP(d.ip, 2) && !presente(d.ip, mac);
    res[i] = nada ? R_MUERTO : comprobar(d, &ms);
    if (WiFi.status() != WL_CONNECTED) { ultimoSinRed = millis(); return; }  // se ha ido MI WiFi: nada de esto vale
    if (res[i] == R_SIN_MIRAR) continue;
    if (apagadoAdrede[i]) { res[i] = R_SIN_MIRAR; continue; }   // apagado con un botón mientras se comprobaba
    bool vivo = res[i] == R_VIVO;
    // Sin enchufe que reiniciar: mirar si está en la red aunque no conteste (un ordenador con cortafuegos)
    bool hay = res[i] == R_MUERTO && !nada && sinCorte && presente(d.ip, mac);
    if (!vivo) muertos++;
    if (!cronico && d.ip != router) { comprobados++; if (res[i] != R_MUERTO) vivos++; }

    xSemaphoreTake(watchdogMutex, portMAX_DELAY);
    ultimoResultado[i] = res[i];
    tiempoMirado[i] = millis();
    enRed[i] = hay;
    historia[i] = (historia[i] << 1) | (res[i] != R_MUERTO);
    if (nHistoria[i] < 8) nHistoria[i]++;
    latenciaMs[i] = ms;
    totalMiradas[i]++;
    if (vivo) totalOK[i]++;
    uint8_t teniaFallos = fallosActuales[i], teniaReinicios = reiniciosSeguidos[i];
    if (vivo) { fallosActuales[i] = 0; reiniciosSeguidos[i] = 0; tiempoUltimoOK[i] = millis(); }
    // Relé puesto al revés en su ficha: dice que funciona con el enchufe APAGADO, pero contesta con
    // el enchufe ENCENDIDO. Así, al reiniciarlo, lo encendería y a los 5 s lo apagaría.
    static uint8_t alReves[MAX_DISPOSITIVOS];
    bool on = d.usarESPNOW && (estadoID[d.numBoton] == EST_ON || estadoID[d.numBoton] == EST_ON_CONF);
    alReves[i] = vivo && on && !d.estadoESP ? alReves[i] + 1 : 0;
    bool corregir = alReves[i] >= 4 && !dispositivos[i].estadoESP;
    if (corregir) { dispositivos[i].estadoESP = true; alReves[i] = 0; }
    xSemaphoreGive(watchdogMutex);
    saludMirado(i, vivo);
    if (corregir) {
      guardarDispositivoNVS(i);
      anadirLog(d.nombre, "🔧 Tenía el relé puesto al revés en su ficha (por eso se apagaba a los pocos segundos de encenderse). Corregido");
      avisar("🔧 " + d.nombre + ": tenía el relé puesto al revés en su ficha. Lo he corregido.");
    }

    if (vivo && teniaReinicios > 0 && !d.usarESPNOW && !d.usarRF) {
      anadirLog(d.nombre, "✅ Vuelve a responder");
      avisar("✅ " + d.nombre + " vuelve a responder");
    } else if (vivo && teniaReinicios > 0) {
      anadirLog(d.nombre, "✅ Recuperado tras " + String(teniaReinicios) + (teniaReinicios == 1 ? " reinicio" : " reinicios"));
      avisar("✅ " + d.nombre + " vuelve a responder");
    } else if (vivo && teniaFallos > 0) {
      anadirLog(d.nombre, "✅ Recuperado solo tras " + String(teniaFallos) + (teniaFallos == 1 ? " fallo" : " fallos"));
    }
    vTaskDelay(pdMS_TO_TICKS(100));
  }

  // ── 2) ¿Es la red? ────────────────────────────────────────
  bool rv = true;
  if (muertos > 0 || !routerContestoAntes) {
    rv = routerVivo();
    if (rv) routerContestoAntes = true;
  }
  uint32_t msCaida = hayCaidaGeneral ? millis() - inicioCaida : 0;
  uint32_t duracion = msCaida;
  EstadoRed red0 = juzgarRed(rv, routerContestoAntes, comprobados, vivos, porCantidad, 0);
  bool general = red0 != RED_BIEN;
  if (general && !hayCaidaGeneral) { hayCaidaGeneral = true; inicioCaida = millis(); }
  if (estadoRed == RED_SIN_ROUTER && red0 != RED_SIN_ROUTER) {
    // El router acaba de volver: los demás todavía se están conectando. Cuenta nueva.
    inicioCaida = millis(); msCaida = 0;
    ultimoSinRed = millis();
    for (int i = 0; i < MAX_DISPOSITIVOS; i++) fallosActuales[i] = 0;
  }
  porCantidad = red0 == RED_CAIDA_GENERAL;
  EstadoRed red = juzgarRed(rv, routerContestoAntes, comprobados, vivos, porCantidad, msCaida);
  if (red != estadoRed) {
    if (red == RED_SIN_ROUTER)
      anadirLog("RED", "🌐 El router no contesta: no se reinicia nada hasta que vuelva");
    else if (red == RED_CAIDA_GENERAL)
      anadirLog("RED", "🌐 Han caído varios a la vez (" + String(vivos) + " de " + String(comprobados) + " contestan): parece la red, se espera 10 min");
    else if (general)
      anadirLog("RED", "🌐 Siguen sin contestar: se reinician de uno en uno");
    else {
      anadirLog("RED", "🌐 La red vuelve a estar bien");
      avisar("🌐 La red ha estado fallando unos " + String(duracion / 60000UL + 1) + " min. Ya está bien.");
    }
    estadoRed = red;
  }
  if (!general) hayCaidaGeneral = false;

  // ── 3) Contar fallos y elegir a quién le toca ─────────────
  int elegido = -1; uint8_t menosReinicios = 255;
  bool hayApagado = false;
  // Recién encendido, o la red acaba de volver: los demás también se están conectando
  bool arrancando = millis() < ESPERA_ARRANQUE_MS || (ultimoSinRed && millis() - ultimoSinRed < ESPERA_ARRANQUE_MS);
  xSemaphoreTake(watchdogMutex, portMAX_DELAY);
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) if (esperandoReencender[i]) hayApagado = true;
  xSemaphoreGive(watchdogMutex);

  for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    if (res[i] != R_MUERTO && res[i] != R_A_MEDIAS) continue;
    xSemaphoreTake(watchdogMutex, portMAX_DELAY);
    Dispositivo d = dispositivos[i];
    bool esRouter = d.ip == router;
    // Con el router caído, los fallos de los demás no dicen nada: no se cuentan
    bool cuenta = !arrancando && !apagadoAdrede[i] && !enPausa(i) && (red != RED_SIN_ROUTER || esRouter);
    if (fallosActuales[i] == 0) mudas[i] = 0;   // empieza una racha nueva
    if (cuenta && fallosActuales[i] < 255) fallosActuales[i]++;
    if (res[i] == R_A_MEDIAS) mudas[i] = 0;
    else if (cuenta && mudas[i] < 255) mudas[i]++;
    uint8_t fallos = fallosActuales[i], reinicios = reiniciosSeguidos[i];
    uint32_t desde = millis() - tiempoReinicio[i];
    xSemaphoreGive(watchdogMutex);
    if (!cuenta) continue;

    int hacenFalta = fallosNecesarios(d.maxFallos, res[i] == R_A_MEDIAS);
    if (fallos == 1 && reinicios == 0)
      anadirLog(d.nombre, res[i] == R_A_MEDIAS ? "⚠️ Contesta al ping pero no su página (1/" + String(hacenFalta) + ")"
                                               : "⚠️ Sin respuesta (1/" + String(hacenFalta) + ")");
    if (fallos == hacenFalta && reinicios >= MAX_REINICIOS_SEGUIDOS) {
      uint32_t p = pausaTrasReinicios(reinicios) / 60000UL;
      anadirLog(d.nombre, "⏸️ Sigue caído tras " + String(reinicios) + " reinicios: pausa de " + String(p) + " min");
      if (reinicios == MAX_REINICIOS_SEGUIDOS)
        avisar("❌ " + d.nombre + " sigue sin responder tras " + String(reinicios) + " reinicios. Hay que ir a mirarlo.");
    }
    if (red != RED_BIEN && !esRouter) continue;
    if (tocaReiniciar(fallos, mudas[i], d.maxFallos, reinicios, desde) && reinicios < menosReinicios) {
      elegido = i; menosReinicios = reinicios;   // primero los que menos veces se han reiniciado
    }
  }

  if (elegido >= 0 && !hayApagado && !otaEnCurso) {
    estabaVivo[elegido] = false;
    bool aMedias = res[elegido] == R_A_MEDIAS;
    xSemaphoreTake(watchdogMutex, portMAX_DELAY);
    Dispositivo d = dispositivos[elegido];
    xSemaphoreGive(watchdogMutex);
    // Última comprobación antes de cortar: si contesta ahora, no era un cuelgue
    if (!aMedias) {
      uint16_t ms;
      Resultado r = comprobar(d, &ms);
      if (r != R_MUERTO || !routerVivo()) {
        if (r == R_VIVO) fallosActuales[elegido] = 0;
        mudas[elegido] = 0;
        anadirLog(d.nombre, "🛡️ Iba a reiniciarlo, pero en la última comprobación ha contestado: no se toca");
        return;
      }
    }
    actuarSobreDispositivo(elegido, String(fallosActuales[elegido]) + (aMedias ? " veces sin contestar su página" : " fallos seguidos"));
  }
}
