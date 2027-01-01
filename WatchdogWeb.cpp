#include "WatchdogWeb.h"
#include <esp_task_wdt.h>
#include <Update.h>
#include "WatchdogRegistro.h"
#include "WatchdogPaginas.h"

// ============================================================
// HELPER: verificar autenticación
// ============================================================
bool checkAuth() {
  if (!server.authenticate("admin", cfgWebPass.c_str())) {
    server.requestAuthentication();
    return false;
  }
  return true;
}

// ============================================================
// HELPER: formatear timestamp millis() → "Xh Xm Xs"
// ============================================================
String formatUptime(unsigned long ms) {
  unsigned long seg = ms / 1000;
  unsigned long min = seg / 60;
  unsigned long hor = min / 60;
  seg %= 60; min %= 60;
  return String(hor) + "h " + String(min) + "m " + String(seg) + "s";
}

// ============================================================
// PÁGINAS FIJAS — los estilos van en /estilo.css (el navegador los guarda)
// ============================================================
static String getCSS() { return "<link rel='stylesheet' href='" CSS_ENLACE "'><script defer src='" JS_ENLACE "'></script>"; }

// Las páginas van comprimidas (gzip) y las abre el navegador. Se cambian en paginas/paginas.h
// En el de reserva no se cambia nada: se copia del principal
static const char* EN_EL_PRINCIPAL = "Este es el Watchdog de reserva: eso se cambia en el principal y aquí se copia solo";
static bool soloEnElPrincipal() {
  if (!reservaCallada()) return false;
  server.send(409, "text/plain; charset=utf-8", EN_EL_PRINCIPAL);
  return true;
}
static bool paginaDelPrincipal() {
  if (!reservaCallada()) return false;
  if (!checkAuth()) return true;
  String url = "http://" + cfgPrincipal;
  server.send(200, "text/html; charset=utf-8", "<!DOCTYPE html><html lang='es'><head><meta charset='UTF-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>🐕🐕 De reserva</title>" + getCSS() + "</head><body><h1>🐕🐕 Watchdog de reserva</h1>" MENU_HTML "<div class='card' style='text-align:center'><p>Esto se cambia en el Watchdog principal. Aquí se copia solo, en un par de minutos.</p><p style='margin-top:14px'><a class='btn btn-green' style='text-decoration:none;display:inline-block' href='" + htmlEscape(url) + "'>Ir al principal (" + htmlEscape(cfgPrincipal) + ")</a></p></div></body></html>");
  return true;
}
template <size_t N> static void paginaFija(const uint8_t (&gz)[N]) {
  if (!checkAuth()) return;
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("Content-Encoding", "gzip");
  server.send_P(200, "text/html; charset=utf-8", (const char*)gz, N);
}
void handleRaiz()         { paginaFija(PAG_PANEL); }
void handleDispositivos() { if (!paginaDelPrincipal()) paginaFija(PAG_APARATOS); }
void handleUpdate()       { paginaFija(PAG_UPDATE); }
void handleAyuda()        { paginaFija(PAG_AYUDA); }

// Respuestas largas (con 50 aparatos son unos 15 KB): se mandan por trozos,
// para no necesitar toda esa memoria de golpe.
static void empezarJSON() {
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "application/json; charset=utf-8", "");
}
static void mandarTrozo(String& j, bool fin = false) {
  if (j.length() < 1200 && !fin) return;
  if (j.length()) server.sendContent(j);
  j = "";
  if (fin) server.sendContent("");
}

// ============================================================
// DATOS DE LOS APARATOS (para la página 📡 Aparatos)
// ============================================================
void handleApiDispositivos() {
  if (!checkAuth()) return;
  server.sendHeader("Cache-Control", "no-store");
  empezarJSON();
  String j = "{\"grupos\":[";
  j.reserve(1800);
  uint8_t pos[MAX_ORDEN];
  for (int k = 0; k < MAX_ORDEN; k++) pos[ordenVista[k]] = k;
  for (int g = 0; g < MAX_GRUPOS; g++)
    j += String(g ? "," : "") + "{\"t\":\"" + jsonEscape(tituloGrupo[g]) + "\",\"pos\":" + String(pos[MAX_DISPOSITIVOS + g]) + "}";
  j += "],\"bots\":[";
  for (int n = 0; n < numBotones; n++) {
    const BotonWeb& b = botones[n];
    j += String(n ? "," : "") + "{\"n\":\"" + jsonEscape(b.nombre) + "\",\"t\":" + String(b.tipo) + ",\"id\":" + String(idEsp(b)) + ",\"on\":" + String(b.rfon) + ",\"off\":" + String(b.rfoff) + ",\"tab\":" + String(b.tab) + ",\"fab\":" + String(deFabrica(b) ? 1 : 0) + "}";
    mandarTrozo(j);
  }
  j += "],\"aps\":[";
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    const Dispositivo& d = dispositivos[i];
    if (i) j += ",";
    j += "{\"nom\":\"" + jsonEscape(d.nombre) + "\",\"ip\":\"" + jsonEscape(d.ip) + "\",\"mac\":\"" + macToString(d.mac) + "\"";
    j += ",\"tipo\":" + String(d.tipo) + ",\"pto\":" + String(d.puerto) + ",\"bot\":" + String(d.numBoton) + ",\"est\":" + String(d.estadoESP ? 1 : 0);
    j += ",\"rf\":" + String(d.codigoRF) + ",\"rfon\":" + String(d.codigoRFon);
    j += ",\"uESP\":" + String(d.usarESPNOW ? "true" : "false") + ",\"uRF\":" + String(d.usarRF ? "true" : "false") + ",\"act\":" + String(d.activo ? "true" : "false") + ",\"smp\":" + String(d.siempre ? "true" : "false");
    j += ",\"mFal\":" + String(d.maxFallos) + ",\"tAp\":" + String(d.tApagado) + ",\"tGr\":" + String(d.tGracia) + ",\"pos\":" + String(pos[i]) + "}";
    mandarTrozo(j);
  }
  j += "]}";
  mandarTrozo(j, true);
}

// ============================================================
// GUARDAR DISPOSITIVOS — POST. La página solo manda los que han cambiado.
// ============================================================
void handleGuardarDispositivos() {
  if (!checkAuth() || soloEnElPrincipal()) return;
  int guardados = 0;
  bool cabe = true;
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    String pre = "d" + String(i) + "_";
    if (!server.hasArg(pre + "nom")) continue;

    // 1. Leer el formulario en una copia (sin tocar todavía el original)
    Dispositivo d = dispositivos[i];
    Dispositivo antes = d;
    String ipAntes = d.ip;
    uint8_t botonAntes = d.numBoton;
    d.nombre = limpiarTexto(server.arg(pre + "nom"));
    d.ip     = limpiarTexto(server.arg(pre + "ip"));
    String macStr = server.arg(pre + "mac");
    if (macStr.length() > 0) stringToMac(macStr, d.mac);
    d.numBoton   = (uint8_t) constrain((int)server.arg(pre + "bot").toInt(),  1, MAX_BOTON);
    d.estadoESP  = (server.arg(pre + "est") == "1");
    d.codigoRF   = (uint32_t)strtoul(server.arg(pre + "rf").c_str(), nullptr, 10) & 0xFFFFFF; // RF usa 24 bits
    d.codigoRFon = (uint32_t)strtoul(server.arg(pre + "rfon").c_str(), nullptr, 10) & 0xFFFFFF;
    d.tipo       = (uint8_t) constrain((int)server.arg(pre + "tipo").toInt(), 0, 3);
    d.puerto     = (uint16_t)constrain((int)server.arg(pre + "pto").toInt(), 1, 65535);
    d.usarESPNOW = server.hasArg(pre + "uESP");
    d.usarRF     = server.hasArg(pre + "uRF");
    d.activo     = server.hasArg(pre + "act");
    d.siempre    = server.hasArg(pre + "smp");
    d.maxFallos  = (uint8_t) constrain((int)server.arg(pre + "mFal").toInt(), 1, MAX_FALLOS_LIM);
    d.tApagado   = (uint8_t) constrain((int)server.arg(pre + "tAp").toInt(),  1, MAX_T_APAGADO);
    d.tGracia    = (uint16_t)constrain((int)server.arg(pre + "tGr").toInt(),  MIN_T_GRACIA, MAX_T_GRACIA);

    // 2. Copiarlo al original con el mutex (la tarea de vigilancia lo está leyendo)
    xSemaphoreTake(watchdogMutex, portMAX_DELAY);
    dispositivos[i] = d;
    fallosActuales[i] = 0;
    reiniciosSeguidos[i] = 0;
    ultimoResultado[i] = R_SIN_MIRAR;
    nHistoria[i] = 0;
    if (d.ip != ipAntes) { totalMiradas[i] = totalOK[i] = 0; tiempoUltimoOK[i] = 0; }
    bool otroEnchufe = d.numBoton != botonAntes;
    bool huecoNuevo = d.ip != ipAntes && (ipAntes.length() == 0 || d.ip.length() == 0);
    if (huecoNuevo) { reiniciosTotales[i] = 0; fechaReinicio[i] = 0; confirmado[i] = 0; pausaMs[i] = 0; }
    xSemaphoreGive(watchdogMutex);

    // 3. Guardar en NVS (fuera del mutex, tarda un poco)
    if (!guardarDispositivoNVS(i)) { cabe = false; anadirLog(d.nombre, "❌ No se ha podido guardar en la memoria: se perderá al reiniciar"); }
    if (huecoNuevo) guardarContadoresNVS();
    if (huecoNuevo || otroEnchufe) ponerAdrede(i, false);
    aparatoCambiado(i, antes);
    guardados++;
  }
  if (server.hasArg("fin")) enlazarTodo();         // al llegar el último lote
  if (guardados) anadirLog("SISTEMA", "Aparatos cambiados desde la web: " + String(guardados));
  server.send(cabe ? 200 : 500, "application/json", cabe ? "{\"ok\":true}" : "{\"ok\":false}");
}

// ============================================================
// ACCIONES DEL PANEL — reiniciar un aparato, pausar o reanudar
// ============================================================
void handleAccion() {
  if (!checkAuth()) return;
  String a = server.arg("a");
  int i = server.arg("i").toInt();
  static const char* SOLO_PRINCIPAL[] = {"pausa", "porip", "orden", "parte", "escenas", "vaca", "horario", "crono", "pausab", "leertab", "olvidatab", "decir", "grupo", "aposta", "alreves"};
  for (auto s : SOLO_PRINCIPAL) if (a == s && soloEnElPrincipal()) return;
  if (a == "reiniciar" && server.hasArg("i") && i >= 0 && i < MAX_DISPOSITIVOS) {
    pedirReinicio[i] = true;                    // lo hace la tarea de vigilancia
  } else if (a == "pausa") {
    int min = constrain((int)server.arg("min").toInt(), -1, MAX_PAUSA_MIN);
    if (i < 0) {
      pausaTodoDesde = millis(); pausaTodoMs = constrain(min, 0, 24 * 60) * 60000UL;
      anadirLog("SISTEMA", min ? "⏸️ Vigilancia en pausa " + duracion(min) : String("▶️ Vigilancia reanudada"));
    } else if (i < MAX_DISPOSITIVOS) {
      ponerPausa(i, min);
    }
  } else if (a == "porip" || a == "orden") {      // cómo se enseñan los aparatos
    if (a == "porip") ordenPorIP = server.arg("v") == "1";
    else if (!ponerOrden(server.arg("v"))) { server.send(400, "text/plain", "Orden no valido"); return; }
    else if (server.hasArg("t")) ponerTitulos(server.arg("t"));
    if (!guardarOrdenNVS()) { server.send(500, "text/plain", "No se ha podido guardar"); return; }
  } else if (a == "mirar") {
    if (!server.hasArg("i") || i < 0 || i >= MAX_DISPOSITIVOS || dispositivos[i].ip.length() == 0) { server.send(409, "text/plain; charset=utf-8", "Ese aparato no tiene IP"); return; }
    if (mirarI >= 0) { server.send(409, "text/plain; charset=utf-8", "Ya se está comprobando otro. Espera un momento"); return; }
    mirarTexto = "";
    mirarI = i;
    server.send(200, "text/plain", "ok");
    return;
  } else if (a == "mirado") {                     // vacío = todavía no ha terminado
    server.send(200, "text/plain; charset=utf-8", mirarI >= 0 ? String() : mirarTexto);
    return;
  } else if (a == "corriente") {
    if (!server.hasArg("i") || i < 0 || i >= MAX_DISPOSITIVOS || dispositivos[i].ip.length() || botonDeAparato(dispositivos[i]) < 0) {
      server.send(409, "application/json", "{\"error\":\"Ese aparato ha cambiado: recarga la página\"}"); return;
    }
    bool conf;
    String aviso, error = pulsarAparato(i, server.arg("v") == "1", &conf, aviso);
    if (error.length()) { server.send(409, "application/json", "{\"error\":\"" + jsonEscape(error) + "\"}"); return; }
    server.send(200, "application/json", "{\"ok\":true}");
    return;
  } else if (a == "boton") {
    // Se comprueba también el nombre, por si los botones se han cambiado desde otro sitio
    if (!server.hasArg("i") || i < 0 || i >= numBotones || server.arg("n") != botones[i].nombre) {
      server.send(409, "application/json", "{\"error\":\"Los botones han cambiado: recarga la página\"}"); return;
    }
    bool conf;
    String aviso, error = pulsarBoton(i, server.arg("v") == "1", &conf, aviso);
    if (error.length()) { server.send(409, "application/json", "{\"error\":\"" + jsonEscape(error) + "\"}"); return; }
    server.send(200, "application/json", "{\"ok\":true,\"conf\":" + String(conf ? "true" : "false") + ",\"aviso\":\"" + jsonEscape(aviso) + "\"}");
    return;
  } else if (a == "alreves") {                    // 🔃 la luz está al revés: se corrige sin mandar nada
    int n = server.arg("de") == "boton" ? i : i >= 0 && i < MAX_DISPOSITIVOS && dispositivos[i].ip.length() == 0 ? botonDeAparato(dispositivos[i]) : -1;
    String nombre = server.arg("de") == "boton" ? (n >= 0 && n < numBotones ? botones[n].nombre : String()) : n >= 0 ? dispositivos[i].nombre : String();
    String error = !server.hasArg("i") || n < 0 || n >= numBotones || server.arg("n") != nombre ? String("Los botones han cambiado: recarga la página") : corregirEstado(n, server.arg("v") == "1");
    server.send(error.length() ? 409 : 200, "text/plain; charset=utf-8", error);
    return;
  } else if (a == "grupo") {                      // 🏷️ los títulos del Panel
    int cual = -1, v = server.arg("v").toInt();
    String error = server.arg("op") == "mete" && (!server.hasArg("v") || v < 0 || v >= MAX_DISPOSITIVOS) ? String("Aparato desconocido") : cambiarGrupo(server.arg("op"), server.hasArg("g") ? server.arg("g").toInt() : -1, v, server.arg("t"), &cual);
    server.send(error.length() ? 409 : 200, "text/plain; charset=utf-8", error.length() ? error : String(cual));
    return;
  } else if (a == "aposta") {                     // 🔍 repetidos que son a propósito
    bool ok = ponerAposta(server.arg("v"));
    server.send(ok ? 200 : 409, "text/plain; charset=utf-8", ok ? "" : "No se ha podido guardar: hay demasiados");
    return;
  } else if (a == "decir") {                      // 🎤 la casilla del Panel: «apaga el botón 15»
    String r = server.arg("t").length() > 200 ? String("Esa frase es demasiado larga") : cumplirOrden(server.arg("t"), CANAL_WEB);
    server.send(200, "text/plain; charset=utf-8", r.length() ? r : String("🎬 En marcha"));
    return;
  } else if (a == "parte") {                      // 📰 v = "1,540": activo y minuto del día
    String v = server.arg("v"), error = ponerParte(v.startsWith("1"), v.substring(v.indexOf(',') + 1).toInt());
    server.send(error.length() ? 409 : 200, "text/plain; charset=utf-8", error);
    return;
  } else if (a == "escena" || a == "escenas") {    // 🎬 hacer una, o guardarlas todas
    String error = a == "escenas" ? cambiarEscenas(server.arg("v")) : server.arg("n") != nombreEscena(i) ? String("Las escenas han cambiado: recarga la página") : hacerEscena(i, "desde la web", false);
    server.send(error.length() ? 409 : 200, "text/plain; charset=utf-8", error);
    return;
  } else if (a == "vaca") {                       // 🏖️
    String error = cambiarVacaciones(server.arg("v"));
    server.send(error.length() ? 409 : 200, "text/plain; charset=utf-8", error);
    return;
  } else if (a == "parteya") {
    bool tg = cfgTgToken.length() >= 20 && cfgTgChat.length() >= 3, ok = tg && avisarSiempre(parteTexto(false));
    server.send(ok ? 200 : 409, "text/plain; charset=utf-8", ok ? "" : tg ? "Hay varios avisos esperando a salir. Prueba en un rato" : "Primero pon el Telegram en ⚙️ Config (token y Chat ID)");
    return;
  } else if (a == "horario" || a == "crono" || a == "pausab") {   // ⏰ de un botón
    int min = constrain((int)server.arg("min").toInt(), a == "crono" ? 0 : -1, MAX_PAUSA_MIN);
    String aviso, error = a == "horario" ? cambiarHorario(server.arg("k"), server.arg("v")) : a == "crono" ? ponerTemporizador(server.arg("k"), server.arg("v") == "1", min, aviso) : pausarMando(server.arg("k"), min);
    server.send(error.length() ? 409 : 200, "text/plain; charset=utf-8", error.length() ? error : aviso);
    return;
  } else if (a == "leertab") {                    // 📥 copiar los botones de un tablero
    if (i < 0 || i >= numTableros || server.arg("ip") != tableros[i].ip) { server.send(409, "text/plain; charset=utf-8", "Los tableros han cambiado: recarga la página"); return; }
    String resumen, error = leerTablero(i, server.arg("hacer") == "1", resumen);
    server.send(error.length() ? 409 : 200, "text/plain; charset=utf-8", error.length() ? error : resumen);
    return;
  } else if (a == "olvidatab") {
    int s = server.arg("s").toInt();
    if (s < 0 || s >= MAX_LEIDOS || server.arg("ip") != leidos[s].ip) { server.send(409, "text/plain; charset=utf-8", "Los tableros han cambiado: recarga la página"); return; }
    String error = olvidarTablero(s);
    server.send(error.length() ? 409 : 200, "text/plain; charset=utf-8", error);
    return;
  } else if (a == "miratab") {                    // cómo están sus luces y si ha cambiado algo
    int s = server.arg("s").toInt();
    server.send(200, "text/plain", String(s >= 0 && s < MAX_LEIDOS && leidos[s].ip.length() ? mirarTablero(s) : 0));
    return;
  } else if (a == "probartab") {                  // ¿contesta el tablero y vale la contraseña?
    if (!server.hasArg("i") || i < 0 || i >= numTableros) { server.send(400, "text/plain", "Tablero desconocido"); return; }
    HTTPClient http;
    http.begin("http://" + tableros[i].ip + "/status");
    http.setReuse(false);
    http.setAuthorization("admin", tableros[i].clave.c_str());
    http.setConnectTimeout(1500);
    http.setTimeout(4000);
    int cod = http.GET();
    http.end();
    server.send(200, "text/plain; charset=utf-8", cod == 200 ? "✅ Contesta y la contraseña es correcta" : cod == 401 ? "🔑 Contesta, pero la contraseña no es correcta" : cod < 0 ? "❌ No contesta" : "⚠️ Contesta con el error " + String(cod));
    return;
  } else if (a == "quitarfoto") {
    if (!fotoGuardar(nullptr, 0)) { server.send(500, "text/plain", "No se ha podido quitar"); return; }
  } else { server.send(400, "text/plain", "Orden desconocida"); return; }
  server.send(200, "application/json", "{\"ok\":true}");
}

// ============================================================
// PÁGINA CONFIGURACIÓN GLOBAL
// ============================================================
void handleConfiguracion() {
  if (!checkAuth()) return;
  bool guardado = server.hasArg("ok");

  String html = "<!DOCTYPE html><html lang='es'><head><meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width,initial-scale=1.0'>";
  html += "<title>⚙️ Config Watchdog</title>" + getCSS() + "</head><body>";
  html += "<div style='max-width:760px;margin:0 auto'>";
  html += "<h1>⚙️ CONFIGURACIÓN</h1>" MENU_HTML;
  if (guardado) html += "<div class='ok-msg'>✅ Guardado — reiniciando...</div>";

  if (server.hasArg("importError"))
    html += "<div class='aviso'>❌ No se pudo importar: el fichero no es un backup válido del Watchdog</div>";

  // ✅ FIX: antes el formulario de importar estaba DENTRO del de guardar.
  // Eso no se puede hacer en HTML: el botón "Importar" enviaba a /guardarConfig
  // y el botón "GUARDAR Y REINICIAR" quedaba fuera de cualquier formulario.
  // Ahora el backup es una tarjeta aparte.
  html += "<div class='card'>";
  html += "<h2>💾 BACKUP / RESTAURACIÓN</h2>";
  html += "<div class='form2' style='margin-bottom:15px'>";

  // Exportar
  html += "<div style='background:#0f172a;border:1px solid #334155;border-radius:10px;padding:12px;text-align:center'>";
  html += "<div style='color:#22c55e;font-weight:bold;font-size:0.85rem;margin-bottom:6px'>📥 EXPORTAR</div>";
  html += "<div style='color:#64748b;font-size:0.72rem;margin-bottom:10px'>Descarga un fichero .json con toda la configuración actual</div>";
  html += "<a href='/exportNVS' class='btn btn-green' style='display:block;text-decoration:none'>💾 Descargar config.json</a>";
  html += "</div>";

  // Importar
  html += "<div style='background:#0f172a;border:1px solid #334155;border-radius:10px;padding:12px;text-align:center'>";
  html += "<div style='color:#38bdf8;font-weight:bold;font-size:0.85rem;margin-bottom:6px'>📤 IMPORTAR</div>";
  html += "<div style='color:#64748b;font-size:0.72rem;margin-bottom:10px'>Sube un fichero .json exportado anteriormente</div>";
  html += "<form action='/importNVS' method='POST' enctype='multipart/form-data'>";
  html += "<input type='file' name='nvs' accept='.json' style='width:100%;background:#1e293b;border:1px solid #334155;border-radius:6px;color:#e2e8f0;padding:5px;margin-bottom:8px;font-size:0.72rem;box-sizing:border-box'>";
  html += "<button type='submit' class='btn btn-blue' style='width:100%'>📤 Importar y reiniciar</button>";
  html += "</form></div>";

  html += "</div>";
  html += "<div style='color:#f97316;font-size:0.7rem;text-align:center'>⚠️ El fichero exportado contiene tus contraseñas: no lo subas a GitHub</div>";
  html += "</div>"; // fin tarjeta backup

  html += "<div class='card'><form action='/guardarConfig' method='POST'>";
  html += "<h2>📶 WiFi (red por defecto)</h2>";
  html += "<div class='form2'>";
  html += "<div><label>SSID</label><input class='cfg' type='text' name='ssid' value='" + htmlEscape(cfgSSID) + "'></div>";
  html += "<div><label>Contraseña WiFi</label><input class='cfg' type='password' name='pass' placeholder='(sin cambios)'></div>";
  html += "</div>";
  html += "<div style='color:#64748b;font-size:0.7rem;margin-top:4px'>Deja la contraseña vacía para mantener la actual. Para varias redes usa 📶 WIFI.</div>";

  html += "<h2>🌐 Red (IP fija del Watchdog)</h2>";
  html += "<div class='form2'>";
  html += "<div><label>IP Watchdog</label><input class='cfg' type='text' name='ip' value='" + htmlEscape(cfgIP) + "'></div>";
  html += "<div><label>Gateway</label><input class='cfg' type='text' name='gw' value='" + htmlEscape(cfgGW) + "'></div>";
  html += "<div><label>Máscara</label><input class='cfg' type='text' name='sn' value='" + htmlEscape(cfgSN) + "'></div>";
  html += "<div><label>DNS</label><input class='cfg' type='text' name='dns' value='" + htmlEscape(cfgDNS) + "'></div>";
  html += "</div>";

  html += "<h2>🐕 Watchdog</h2>";
  html += "<label>Intervalo entre pings (seg, 5-300)</label>";
  html += "<input class='cfg' type='number' name='intervalo' value='" + String(cfgIntervalo) + "' min='5' max='300'>";

  html += "<h2>🔐 Acceso web</h2>";
  html += "<label>Nueva contraseña (usuario: admin) — también se usa para OTA</label>";
  html += "<input class='cfg' type='password' name='webpass' placeholder='(sin cambios)'>";

  html += "<br><br><h2>✈️ Avisos por Telegram (opcional)</h2>";
  html += "<label class='chk'><input type='checkbox' name='tgon' value='1'" + String(cfgTgActivo ? " checked" : "") + "><span>Avisarme cuando reinicie algo, cuando vuelva a funcionar o cuando no haya manera</span></label>";
  html += "<label>Token del bot<input class='cfg' type='password' name='tgtoken' autocomplete='off' placeholder='" + String(cfgTgToken.length() ? "(guardado, sin cambios)" : "123456789:ABC...") + "'></label>";
  html += "<label>Chat ID<input class='cfg' type='text' name='tgchat' value='" + htmlEscape(cfgTgChat) + "'></label>";
  html += "<label class='chk'><input type='checkbox' name='tgmando' value='1'" + String(cfgTgMando ? " checked" : "") + "><span>📱 Hacer caso a lo que yo le escriba al bot («apaga salón», «estado»...). Solo obedece a tu Chat ID</span></label>";
  if (cfgTgMando) html += "<p style='color:#94a3b8;margin:8px 0'>Mandar por Telegram: " + htmlEscape(mandoEstado) + "</p>";
  html += "<small>Para los avisos puedes usar el mismo bot que en las cámaras. <a href='/ayuda#telegram' style='color:#38bdf8'>Cómo se manda por Telegram</a></small>";

  html += "<br><br><h2>🎤 App de voz (opcional)</h2>";
  html += "<label class='chk'><input type='checkbox' name='vozon' value='1' onchange='voz.hidden=!this.checked'" + String(cfgVoz ? " checked" : "") + "><span>Hacer caso a la app de voz del móvil («apaga el botón 15»)</span></label>";
  html += "<div id='voz'" + String(cfgVoz ? "" : " hidden") + "><label>Puerto (solo para órdenes de voz)<input class='cfg' type='number' name='vozpuerto' min='1024' max='65535' value='" + String(cfgVozPuerto) + "'></label>";
  if (cfgVoz) html += "<label class='chk'><input type='checkbox' name='vozotra' value='1'><span>Cambiar la clave (si pierdes un móvil). Luego hay que volver a conectar la app</span></label><p style='color:#94a3b8;margin:8px 0'>Ahora: " + htmlEscape(vozEstado) + "</p>";
  html += "</div><small><a href='/ayuda#vozapp' style='color:#38bdf8'>Cómo se pone</a> · <a href='/ayuda#voz' style='color:#38bdf8'>Qué puedes decir</a> · <a href='/ayuda#vozfuera' style='color:#38bdf8'>Fuera de casa: el router</a> · <a href='/ayuda#vozfallos' style='color:#38bdf8'>Si no funciona</a></small>";

  html += "<br><br><h2>🐕🐕 Watchdog de reserva (opcional)</h2>";
  html += "<label>Este Watchdog es<select class='cfg' name='papel' id='papel' onchange=\"document.getElementById('prin').hidden=this.value!='1'\"><option value='0'>El principal (el de siempre)</option><option value='1'" + String(cfgReserva ? " selected" : "") + ">El de reserva: copia al principal y manda solo si él falla</option></select></label>";
  html += "<div id='prin'" + String(cfgReserva ? "" : " hidden") + "><div class='form2'><div><label>IP del principal<input class='cfg' type='text' name='prinip' value='" + htmlEscape(cfgPrincipal.length() ? cfgPrincipal : String(DEF_IP)) + "'></label></div>";
  html += "<div><label>Contraseña de la web del principal<input class='cfg' type='password' name='princlave' autocomplete='off' placeholder='" + String(cfgPrinClave.length() ? "(guardada, sin cambios)" : "la que usas para entrar en él") + "'></label></div></div>";
  html += "<small style='color:#fbbf24'>⚠️ Los aparatos, botones y horarios que tenga este se cambian por los del principal. La IP, el WiFi, la contraseña y los periféricos de este no se tocan.</small></div>";
  if (reservaEstado().length()) html += "<p style='color:#94a3b8;margin:8px 0'>" + String(cfgReserva ? "Ahora: " : "De reserva: ") + htmlEscape(reservaEstado()) + "</p>";
  html += "<small><a href='/ayuda#reserva' style='color:#38bdf8'>Cómo se monta</a></small>";

  html += "<br><br><button type='submit' class='btn btn-green' style='width:100%'>💾 GUARDAR Y REINICIAR</button>";
  html += "</form></div>";
  html += "<div class='card'><button type='button' id='tgp' class='btn btn-blue' style='width:100%'>✈️ Mandar un Telegram de prueba (con lo ya guardado)</button><p id='tgr' style='margin-top:10px' role='status'></p></div>";
  html += R"js(<script>(()=>{const b=document.getElementById('tgp'),r=document.getElementById('tgr'),q=n=>document.querySelector('[name='+n+']'),z=t=>new Promise(k=>setTimeout(k,t));
b.onclick=async()=>{if(q('tgtoken').value||q('tgchat').value!=q('tgchat').defaultValue){r.textContent='⚠️ Has cambiado el token o el Chat ID y no lo has guardado. Pulsa antes GUARDAR Y REINICIAR.';return}
b.disabled=true;r.textContent='⏳ Mandando... Puede tardar medio minuto.';let t='❌ El Watchdog no contesta. Prueba otra vez.';
try{const p=await fetch('/probarTelegram',{method:'POST'});if(!p.ok)t='❌ '+(await p.text()||'Error '+p.status);else{t='❌ Lleva mucho rato sin terminar. Mira 📋 Registro dentro de un minuto.';for(let i=0;i<50;i++){await z(1500);const j=await fetch('/probarTelegram').then(x=>x.json()).catch(()=>0);if(j&&j.e>2){t=j.e==3?'✅ Enviado: mira el móvil.':'❌ No ha salido: '+j.error;break}}}}catch(e){}
r.textContent=t;b.disabled=false}})()</script>)js";
  html += "</div></body></html>";

  server.send(200, "text/html; charset=utf-8", html);
}

// ============================================================
// GUARDAR CONFIGURACIÓN GLOBAL
// ============================================================
void handleGuardarConfig() {
  if (!checkAuth()) return;
  IPAddress tmp;
  if (server.hasArg("papel")) {                    // lo primero: si no vale, no se guarda nada
    long pv = server.arg("vozpuerto").toInt();
    String error;
    if (server.hasArg("vozon") && (pv < 1024 || pv > 65535)) error = "El puerto de la app de voz tiene que estar entre 1024 y 65535";
    if (error.length() == 0) error = ponerReserva(server.arg("papel") == "1", limpiarTexto(server.arg("prinip")), server.arg("princlave"), tmp.fromString(server.arg("ip")) ? server.arg("ip") : cfgIP);
    if (error.length()) {
      server.send(400, "text/html; charset=utf-8", "<!DOCTYPE html><html lang='es'><head><meta charset='UTF-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Config</title>" + getCSS() + "</head><body><h1>⚠️ No se ha guardado</h1><div class='card' style='text-align:center'><p>" + htmlEscape(error) + ".</p><p style='margin-top:14px'><button class='btn-green' onclick='history.back()'>Volver y corregirlo</button></p></div></body></html>");
      return;
    }
  }
  if (server.hasArg("vozpuerto")) ponerVoz(server.hasArg("vozon"), server.arg("vozpuerto").toInt(), server.hasArg("vozotra"));
  if (server.hasArg("ssid") && server.arg("ssid").length() > 0) cfgSSID = server.arg("ssid");
  // Contraseñas: si el campo llega vacío se mantiene la actual
  if (server.arg("pass").length() > 0)    cfgPass    = server.arg("pass");
  if (server.arg("webpass").length() > 0) cfgWebPass = server.arg("webpass");
  // IPs: solo se aceptan si tienen formato válido
  if (tmp.fromString(server.arg("ip")))  cfgIP  = server.arg("ip");
  if (tmp.fromString(server.arg("gw")))  cfgGW  = server.arg("gw");
  if (tmp.fromString(server.arg("sn")))  cfgSN  = server.arg("sn");
  if (tmp.fromString(server.arg("dns"))) cfgDNS = server.arg("dns");
  if (server.hasArg("intervalo")) cfgIntervalo = constrain((int)server.arg("intervalo").toInt(), 5, 300);
  cfgTgActivo = server.hasArg("tgon");
  cfgTgMando  = server.hasArg("tgmando");
  if (server.arg("tgtoken").length() > 0) cfgTgToken = limpiarTexto(server.arg("tgtoken"));
  if (server.hasArg("tgchat")) cfgTgChat = limpiarTexto(server.arg("tgchat"));
  guardarConfigNVS();
  anadirLog("SISTEMA", "Configuración global actualizada — SSID:" + cfgSSID + " IP:" + cfgIP);
  Serial.println("💾 Config guardada: SSID=" + cfgSSID + " IP=" + cfgIP);
  server.send(200,"text/html; charset=utf-8",
    "<html><body style='background:#0f172a;color:#22c55e;text-align:center;padding-top:60px'>"
    "<h2>✅ Guardado</h2><p style='color:#94a3b8'>Reiniciando...</p></body></html>");
  delay(2000); ESP.restart();
}

// ============================================================
// PÁGINA LOG
// ============================================================
void handleLog() {
  if (!checkAuth()) return;

  String html = "<!DOCTYPE html><html lang='es'><head><meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width,initial-scale=1.0'>";
  html += "<title>📋 Log Watchdog</title>" + getCSS() + "</head><body>";
  html += "<h1>📋 LOG DE EVENTOS</h1>";
  html += MENU_HTML "<div class='fila' style='justify-content:center;margin-bottom:12px'><a class='btn btn-blue' style='text-decoration:none' href='/log.txt'>⬇️ Descargar completo</a>";
  html += "<form action='/borrarLog' method='POST' onsubmit=\"return confirm('¿Borrar todo el registro?')\"><button class='btn-red'>🗑️ Borrar</button></form></div>";

  html += "<div class='card'>";
  html += "<table style='min-width:300px'><thead><tr><th>Hora</th><th>Dispositivo</th><th>Evento</th></tr></thead><tbody>";

  int count = 0;
  xSemaphoreTake(logMutex, portMAX_DELAY);
  for (int i = 0; i < MAX_LOG; i++) {
    int idx = ((logIndex - 1 - i) + MAX_LOG) % MAX_LOG;
    if (!logEventos[idx].valido) continue;
    html += "<tr>";
    html += "<td style='color:#64748b;white-space:nowrap'>" + formatHoraLog(logEventos[idx]) + "</td>";
    html += "<td style='color:#fbbf24'>" + htmlEscape(logEventos[idx].dispositivo) + "</td>";
    html += "<td>" + htmlEscape(logEventos[idx].evento) + "</td>";
    html += "</tr>";
    count++;
  }
  xSemaphoreGive(logMutex);
  if (count == 0)
    html += "<tr><td colspan='3' style='color:#475569;text-align:center'>Sin eventos</td></tr>";

  html += "</tbody></table></div></body></html>";
  server.send(200, "text/html; charset=utf-8", html);
}

// ============================================================
// BORRAR LOG
// ============================================================
void handleBorrarLog() {
  if (!checkAuth()) return;
  xSemaphoreTake(logMutex, portMAX_DELAY);
  for (int i = 0; i < MAX_LOG; i++) logEventos[i].valido = false;
  logIndex = 0;
  registroBorrar();
  xSemaphoreGive(logMutex);
  server.sendHeader("Location", "/log");
  server.send(303);
}

// Registro completo de la flash, con la fecha legible
void handleLogTxt() {
  if (!checkAuth()) return;
  server.sendHeader("Content-Disposition", "attachment; filename=\"watchdog_registro.txt\"");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/plain; charset=utf-8", "\xEF\xBB\xBF");
  RegistroFlash r;
  for (uint32_t n = 0; n < registroHuecos(); ) {
    // Por trozos y soltando el mutex: así la vigilancia puede seguir apuntando
    String t;
    xSemaphoreTake(logMutex, portMAX_DELAY);
    for (int k = 0; k < 16 && n < registroHuecos(); k++, n++) {
      if (!registroLeer(n, r)) continue;
      char fecha[24] = "(sin hora)         ";
      time_t h = r.hora;
      if (h) { struct tm tm; localtime_r(&h, &tm); strftime(fecha, sizeof(fecha), "%d/%m/%Y %H:%M:%S", &tm); }
      t += String(fecha) + "  " + r.disp + ": " + r.evento + "\r\n";
    }
    xSemaphoreGive(logMutex);
    if (t.length()) server.sendContent(t);
    esp_task_wdt_reset();
  }
  server.sendContent("");
}

// ============================================================
// STATUS JSON — para que otros vigilen al Watchdog
// ============================================================
void handleStatus() {
  String json = "{\"status\":\"ok\",\"uptime\":" + String(millis()/1000) + "}";
  server.send(200, "application/json", json);
}

// ============================================================
// TEST MANUAL RF
// ============================================================
void handleTestRF() {
  if (!checkAuth()) return;
  if (server.hasArg("codigoRF")) {
    unsigned long cod = strtoul(server.arg("codigoRF").c_str(), nullptr, 10);
    if (cod > 0) {
      String quien;
      int r = enviarRF(cod & 0xFFFFFF, quien);
      anadirLog("TEST", "📻 RF " + String(cod) + (r == ENVIO_SI ? " enviado por " : r == ENVIO_NO ? " sin enviar: " : ": ") + quien);
    }
  }
  server.sendHeader("Location", "/log");
  server.send(303);
}

// ============================================================
// TEST MANUAL ESP-NOW — broadcast sin MAC
// ============================================================
void handleTestESP() {
  if (!checkAuth()) return;
  if (server.hasArg("codigo")) {
    int cod = server.arg("codigo").toInt();
    // ✅ Broadcast: FF:FF:FF:FF:FF:FF — todos los enchufes escuchan
    bool conf = false;
    String resultado = enviarESPNOWseguro(cod, &conf) ? (conf ? "✅ el enchufe confirma" : "⚠️ enviado, pero nadie confirma") : "❌ Error";
    Serial.printf("🧪 Test ESP-NOW broadcast cod=%d → %s\n", cod, resultado.c_str());
    anadirLog("TEST", "📡 ESP-NOW broadcast cod=" + String(cod) + " → " + resultado);
  }
  server.sendHeader("Location", "/log");
  server.send(303);
}

// ============================================================
// ESTADO JSON — lo pide el panel cada 3 s
// ============================================================
// Vacía si todavía no se sabe
static String horaCorta() {
  time_t t = time(nullptr);
  if (t < 1700000000) return "";
  struct tm tm; localtime_r(&t, &tm);
  char b[8]; strftime(b, sizeof(b), "%H:%M", &tm);
  return b;
}

static uint32_t restanS(unsigned long desde, unsigned long dura) {
  unsigned long t = millis() - desde;
  return dura && t < dura ? (dura - t) / 1000 + 1 : 0;
}

// Lo que se enseña de algo que solo se enciende y se apaga
static String soloJSON(const BotonWeb& b) {
  return ",\"t\":" + String(b.tipo) + ",\"num\":" + String(b.id) + ",\"uno\":" + (esRF(b.tipo) && !b.id && (!b.rfon || !b.rfoff || b.rfon == b.rfoff) ? "true" : "false");
}
// De qué tablero es, si está de vacaciones y en cuántas escenas sale (para el mapa)
static String mandoJSON(const BotonWeb& b) {
  String k = claveBoton(b), j;
  if (b.tab) j += ",\"tb\":" + String(b.tab) + ",\"nt\":" + String(b.nt);
  if (deVacaciones(k)) j += ",\"va\":1";
  int n = escenasCon(k);
  if (n) j += ",\"es\":" + String(n);
  return j;
}
static const char* dudaDeBoton(const BotonWeb& b, uint8_t e) {
  if (e != EST_ON && e != EST_OFF) return "";
  return b.tipo == BOTON_ESPNOW || b.tipo == BOTON_AMBOS ? "se mandó la orden, pero el enchufe no la ha confirmado" : "es lo último que se mandó: así no llega confirmación";
}
void handleEstado() {
  if (!checkAuth()) return;
  server.sendHeader("Cache-Control", "no-store");
  empezarJSON();
  String j = "{\"uptime\":\"" + formatUptime(millis()) + "\",\"ver\":\"" VERSION_WD "\",\"ip\":\"" + WiFi.localIP().toString() + "\"";
  j.reserve(1800);
  j += ",\"ssid\":\"" + jsonEscape(WiFi.SSID()) + "\",\"rssi\":" + String(WiFi.RSSI()) + ",\"canal\":" + String(WiFi.channel());
  if (perif.temp) j += ",\"temp\":" + (tempValida ? "[" + String(tempC, 1) + "," + String(tempH, 0) + "]" : String("[]"));
  uint32_t huella;
  uint32_t tamFoto = fotoInfo(&huella);
  j += ",\"foto\":" + String(tamFoto ? huella : 0);
  if (numeroDeEscenas()) j += ",\"esc\":" + escenasPanel();
  if (vacacionesActivas()) j += ",\"vaca\":true";
  j += ",\"res\":" + reservaJSON();
  j += ",\"porip\":" + String(ordenPorIP ? "true" : "false") + ",\"red\":" + String(estadoRed) + ",\"clave1234\":" + String(cfgWebPass == "1234" ? "true" : "false");
  j += ",\"hora\":\"" + horaCorta() + "\",\"pausa\":" + String(restanS(pausaTodoDesde, pausaTodoMs)) + ",\"arranque\":" + String(restanS(0, ESPERA_ARRANQUE_MS)) + ",\"aps\":[";
  bool primero = true;
  for (int k = 0; k < MAX_ORDEN; k++) {
    int i = ordenVista[k];                       // en el orden que ha colocado el usuario
    if (i >= MAX_DISPOSITIVOS) {                 // título de un grupo
      const String& t = tituloGrupo[i - MAX_DISPOSITIVOS];
      if (t.length() == 0) continue;
      if (!primero) j += ",";
      primero = false;
      j += "{\"i\":" + String(i) + ",\"gr\":" + String(i - MAX_DISPOSITIVOS) + ",\"g\":\"" + jsonEscape(t) + "\"}";
      continue;
    }
    const Dispositivo& d = dispositivos[i];
    if (d.nombre.length() == 0 && d.ip.length() == 0) continue;
    int n = botonDeAparato(d);
    bool solo = d.ip.length() == 0 && n >= 0;             // sin IP: solo se enciende y se apaga
    uint8_t e = solo ? estadoBoton(botones[n]) : d.usarESPNOW ? estadoID[d.numBoton] : EST_NOSE;
    int corriente = e == EST_NOSE ? 0 : (e == EST_ON || e == EST_ON_CONF) == (solo || d.estadoESP) ? 2 : 1;
    const char* est = solo ? "solo" : esperandoReencender[i] ? "apagado" : vuelveSolo(i) ? "vuelve" : apagadoAdrede[i] ? "adrede" : enGracia[i] ? "gracia" : !d.activo ? "inactivo" : d.ip.length() == 0 ? "sinip" : reservaCallada() ? "reserva"
                    : enPausa(i) ? "pausa" : ultimoResultado[i] == R_VIVO ? "ok" : ultimoResultado[i] == R_A_MEDIAS ? "medias"
                    : ultimoResultado[i] == R_MUERTO ? (enRed[i] ? "enred" : "caido") : "esperando";
    String fecha;
    if (fechaReinicio[i]) { time_t t = fechaReinicio[i]; struct tm tm; localtime_r(&t, &tm); char b[20]; strftime(b, sizeof(b), "%d/%m/%Y %H:%M", &tm); fecha = b; }
    if (!primero) j += ",";
    primero = false;
    j += "{\"i\":" + String(i) + ",\"nombre\":\"" + jsonEscape(d.nombre) + "\",\"ip\":\"" + jsonEscape(d.ip) + "\",\"est\":\"" + est + "\"";
    if (d.usarESPNOW || solo) j += ",\"enc\":" + String(corriente);
    if (solo) j += soloJSON(botones[n]);
    else if (n >= 0 && seSabeComoQueda(botones[n])) j += ",\"bt\":" + String(n) + ",\"bn\":\"" + jsonEscape(botones[n].nombre) + "\"";   // para encenderlo y apagarlo
    if (n >= 0) j += mandoJSON(botones[n]);
    if (d.ip.length() && d.activo) j += d.siempre ? ",\"vg\":1,\"smp\":1" : ",\"vg\":1";
    j += ",\"fallos\":" + String(fallosActuales[i]) + ",\"lim\":" + String(fallosNecesarios(d.maxFallos, ultimoResultado[i] == R_A_MEDIAS)) + ",\"ms\":" + String(latenciaMs[i]);
    j += ",\"disp\":" + String(totalMiradas[i] ? (int)((uint64_t)totalOK[i] * 100 / totalMiradas[i]) : -1);
    j += ",\"uok\":\"" + (tiempoUltimoOK[i] ? "hace " + formatUptime(millis() - tiempoUltimoOK[i]) : String("—")) + "\"";
    String duda;
    if (solo) duda = dudaDeBoton(botones[n], e);
    else if (!strcmp(est, "ok") || !strcmp(est, "medias") || !strcmp(est, "caido") || !strcmp(est, "enred")) duda = dudaDe(i);
    String sal = d.activo && d.ip.length() ? saludAviso(i) : String();
    if (sal.length()) j += ",\"sal\":\"" + jsonEscape(sal) + "\"";
    if (duda.length()) j += ",\"dud\":\"" + duda + "\"";
    j += ",\"mir\":" + String(tiempoMirado[i] ? (long)((millis() - tiempoMirado[i]) / 1000) : -1L);
    j += ",\"tot\":" + String(reiniciosTotales[i]) + ",\"fecha\":\"" + fecha + "\",\"enchufe\":" + String(confirmado[i]);
    j += ",\"metodo\":" + String(d.usarESPNOW || (d.usarRF && d.codigoRF) ? "true" : "false") + ",\"pausa\":" + String(pausaMs[i] == PAUSA_SIN_FIN ? -1L : (long)restanS(pausaDesde[i], pausaMs[i])) + (n >= 0 ? horarioJSON(botones[n]) : String()) + "}";
    mandarTrozo(j);
  }
  // Los botones con nombre que no son el enchufe de ningún aparato. El mismo enchufe en varios tableros sale una vez
  j += "],\"tabs\":[";
  for (int s = 0; s < MAX_LEIDOS; s++) {
    int t = tableroDe(s);
    j += String(s ? "," : "") + "\"" + jsonEscape(t >= 0 ? tableros[t].nombre : "Tablero " + leidos[s].ip) + "\"";
  }
  j += "],\"bot\":[";
  std::unique_ptr<uint8_t[]> puestos(new (std::nothrow) uint8_t[MAX_BOTONES]);
  int np = 0;
  for (int n = 0; puestos && n < numBotones; n++) {
    const BotonWeb& b = botones[n];
    if (deFabrica(b) || aparatoDeBoton(b) >= 0) continue;
    bool ya = false;
    for (int k = 0; k < np && !ya; k++) ya = mismoMando(botones[puestos[k]], b);
    if (ya) continue;
    puestos[np++] = n;
    uint8_t e = estadoBoton(b);
    j += String(np > 1 ? "," : "") + "{\"i\":" + String(n) + ",\"b\":1,\"nombre\":\"" + jsonEscape(b.nombre) + "\",\"est\":\"solo\",\"enc\":" + String(e == EST_NOSE ? 0 : e == EST_ON || e == EST_ON_CONF ? 2 : 1) + soloJSON(b);
    String duda = dudaDeBoton(b, e);
    if (duda.length()) j += ",\"dud\":\"" + duda + "\"";
    j += mandoJSON(b) + horarioJSON(b) + "}";
    mandarTrozo(j);
  }
  j += "]}";
  mandarTrozo(j, true);
}

// ============================================================
// 🎛️ BOTONES
// ============================================================
void handleApiBotones() {
  if (!checkAuth()) return;
  server.sendHeader("Cache-Control", "no-store");
  empezarJSON();
  // s = tablero leído (0-3) o «m», los hechos a mano. Sin él, todos
  bool todos = !server.hasArg("s"), mano = server.arg("s") == "m";
  int s = server.arg("s").toInt(), n = 0;
  for (int i = 0; i < numBotones; i++) n += botones[i].tab == 0;
  String j = "{\"max\":" + String(MAX_A_MANO) + ",\"n\":" + String(numBotones) + ",\"mano\":" + String(n) + ",\"tab\":" + String(sincroOido()) + ",\"rf\":" + (emisorRF()[0] ? "true" : "false") + ",\"hora\":\"" + horaCorta() + "\",\"tabs\":[";
  int cuantos = 0;
  for (int i = 0; i < numTableros + MAX_LEIDOS; i++) {   // los de 🧩 Periféricos y los leídos que ya no están ahí
    int de = -1;
    if (i < numTableros) { for (int k = 0; k < MAX_LEIDOS; k++) if (leidos[k].ip == tableros[i].ip) de = k; }
    else { de = i - numTableros; if (!leidos[de].ip.length() || tableroDe(de) >= 0) continue; }
    char fecha[20] = "";
    if (de >= 0 && leidos[de].fecha) { time_t t = leidos[de].fecha; struct tm tm; localtime_r(&t, &tm); strftime(fecha, sizeof(fecha), "%d/%m/%Y %H:%M", &tm); }
    j += String(cuantos++ ? "," : "") + "{\"n\":\"" + jsonEscape(i < numTableros ? tableros[i].nombre : "Tablero " + leidos[de].ip) + "\",\"ip\":\"" + jsonEscape(i < numTableros ? tableros[i].ip : leidos[de].ip);
    j += "\",\"i\":" + String(i < numTableros ? i : -1) + ",\"s\":" + String(de) + ",\"f\":\"" + fecha + "\"}";
  }
  j += "],\"b\":[";
  bool primero = true;
  for (int i = 0; i < numBotones; i++) {
    const BotonWeb& b = botones[i];
    if (!todos && (mano ? b.tab > 0 : b.tab == 0 || b.nt != s)) continue;
    j += String(primero ? "" : ",") + "{\"i\":" + String(i) + ",\"n\":\"" + jsonEscape(b.nombre) + "\",\"t\":" + String(b.tipo) + ",\"id\":" + String(b.id);
    primero = false;
    j += ",\"on\":" + String(b.rfon) + ",\"off\":" + String(b.rfoff) + ",\"e\":" + String(estadoBoton(b)) + ",\"tab\":" + String(b.tab) + ",\"nt\":" + String(b.nt);
    int k = aparatoDeBoton(b);
    if (k >= 0 && dispositivos[k].ip.length()) j += ",\"ap\":\"" + jsonEscape(dispositivos[k].nombre.length() ? dispositivos[k].nombre : dispositivos[k].ip) + "\"";
    j += horarioJSON(b) + "}";
    mandarTrozo(j);
  }
  j += "]}";
  mandarTrozo(j, true);
}

// ============================================================
// 🩺 SALUD
// ============================================================
void handleApiSalud() {
  if (!checkAuth()) return;
  server.sendHeader("Cache-Control", "no-store");
  empezarJSON();
  String j = "{\"hoy\":\"" + saludDesde(false) + "\",\"ayer\":\"" + saludDesde(true) + "\",\"mem\":[" + String(memoriaLibre() / 1024) + "," + String(memoriaMinima() / 1024) + "],\"aj\":" + String(ajustesOcupados()) + ",\"up\":\"" + formatUptime(millis()) + "\",\"parte\":" + String(parteActivo ? "true" : "false") + ",\"hora\":" + String(parteHora) +
             ",\"tg\":" + String(cfgTgToken.length() >= 20 && cfgTgChat.length() >= 3 ? "true" : "false") + ",\"txt\":\"" + jsonLineas(parteTexto(false)) + "\",\"aps\":[";
  bool primero = true;
  for (int k = 0; k < MAX_ORDEN; k++) {
    int i = ordenVista[k];
    if (i >= MAX_DISPOSITIVOS || !dispositivos[i].activo || dispositivos[i].ip.length() == 0) continue;
    j += (primero ? "" : ",") + saludJSON(i);
    primero = false;
    mandarTrozo(j);
  }
  j += "]}";
  mandarTrozo(j, true);
}

void handleGuardarBotones() {
  if (!checkAuth() || soloEnElPrincipal()) return;
  if (!server.hasArg("b")) { server.send(400, "text/plain; charset=utf-8", "Faltan los datos"); return; }
  if (server.hasArg("n") && server.arg("n").toInt() != numBotones) { server.send(409, "text/plain; charset=utf-8", "Los botones han cambiado desde otra página. Recárgala y repite"); return; }
  // La página solo manda los hechos a mano: los de los tableros se quedan como están
  String lista;
  for (int i = 0; i < numBotones; i++) if (botones[i].tab) lista += (lista.length() ? ";" : "") + lineaBoton(botones[i]) + "|" + String(i);
  if (server.arg("b").length()) lista += (lista.length() ? ";" : "") + server.arg("b");
  String error = guardarBotonesWeb(lista);
  if (error.length()) { server.send(400, "text/plain; charset=utf-8", error); return; }
  server.send(200, "text/plain", "ok");
}

// ============================================================
// 🧩 PERIFÉRICOS
// ============================================================
void handleApiPerifericos() {
  if (!checkAuth()) return;
  server.sendHeader("Cache-Control", "no-store");
  String j = "{\"p\":[" + perifTexto() + "],\"rf\":\"" + emisorRF() + "\",\"cc\":" + String(ccPresente ? "true" : "false");
  j.replace("|", ",");
  j += ",\"temp\":" + (tempValida ? "[" + String(tempC, 1) + "," + String(tempH, 0) + "]" : String("[]"));
  j += ",\"ir\":" + String(irUltimo) + ",\"irn\":" + String(irCuenta) + ",\"max\":" + String(MAX_TABLEROS) + ",\"t\":[";
  // La contraseña no sale nunca: solo si la hay
  for (int i = 0; i < numTableros; i++)
    j += String(i ? "," : "") + "{\"n\":\"" + jsonEscape(tableros[i].nombre) + "\",\"ip\":\"" + jsonEscape(tableros[i].ip) + "\",\"c\":" + (tableros[i].clave.length() ? "true" : "false") + ",\"a\":" + (tableros[i].activo ? "true" : "false") + "}";
  server.send(200, "application/json", j + "]}");
}

void handleGuardarPerifericos() {
  if (!checkAuth()) return;
  if (!server.hasArg("p") || !server.hasArg("t")) { server.send(400, "text/plain; charset=utf-8", "Faltan los datos"); return; }
  String error = ponerTableros(server.arg("t"));
  if (error.length()) { server.send(400, "text/plain; charset=utf-8", error); return; }
  ponerPerif(server.arg("p"));
  iniciarPerifericos();
  if (!guardarPerifNVS()) { server.send(500, "text/plain; charset=utf-8", "No caben en la memoria: se perderán al reiniciar"); return; }
  server.send(200, "text/plain", "ok");
}

// ============================================================
// 📷 FOTO DEL PANEL
// ============================================================
void handleFoto() {
  if (!checkAuth()) return;
  uint32_t huella, tam = fotoInfo(&huella);
  if (tam == 0) { server.send(404, "text/plain", "Sin foto"); return; }
  server.sendHeader("Cache-Control", "private, max-age=31536000");   // la dirección cambia con cada foto
  server.setContentLength(tam);
  server.send(200, "image/jpeg", "");
  uint8_t b[1024];
  for (uint32_t i = 0; i < tam; i += sizeof(b)) {
    uint32_t n = min((uint32_t)sizeof(b), tam - i);
    if (!fotoLeer(i, b, n)) return;
    server.sendContent((const char*)b, (size_t)n);
  }
}

static uint8_t* fotoBuf = nullptr;
static uint32_t fotoTam = 0;
static String   fotoError;

static void soltarFoto() { free(fotoBuf); fotoBuf = nullptr; fotoTam = 0; }

void handleFotoSubida() {
  HTTPUpload& up = server.upload();
  esp_task_wdt_reset();
  if (up.status == UPLOAD_FILE_START) {
    soltarFoto();
    fotoError = "";
    if (!server.authenticate("admin", cfgWebPass.c_str())) { fotoError = "Contraseña incorrecta"; return; }
    fotoBuf = (uint8_t*)malloc(FOTO_MAX);
    if (!fotoBuf) fotoError = "No hay memoria libre ahora mismo. Prueba otra vez";
  } else if (up.status == UPLOAD_FILE_WRITE && fotoBuf) {
    if (fotoTam + up.currentSize > FOTO_MAX) { soltarFoto(); fotoError = "La foto pesa demasiado"; return; }
    memcpy(fotoBuf + fotoTam, up.buf, up.currentSize);
    fotoTam += up.currentSize;
  } else if (up.status == UPLOAD_FILE_ABORTED) soltarFoto();
}

void handleFotoFin() {
  if (!checkAuth()) { soltarFoto(); return; }
  if (fotoError.length() == 0) {
    if (!fotoBuf || fotoTam < 100 || fotoBuf[0] != 0xFF || fotoBuf[1] != 0xD8) fotoError = "Ese fichero no es una foto JPG";
    else if (!fotoGuardar(fotoBuf, fotoTam)) fotoError = "No se ha podido guardar la foto";
  }
  soltarFoto();
  if (fotoError.length()) server.send(400, "text/plain; charset=utf-8", fotoError);
  else server.send(200, "text/plain", "ok");
  fotoError = "";
}

// ============================================================
// TELEGRAM DE PRUEBA
// ============================================================
void handleProbarTelegram() {
  if (!checkAuth()) return;
  if (server.method() == HTTP_POST) { bool ok = pedirPrueba(); server.send(ok ? 200 : 500, "text/plain; charset=utf-8", ok ? "" : "la parte de Telegram no ha arrancado"); return; }
  String error;
  int e = estadoPrueba(error);
  server.send(200, "application/json", "{\"e\":" + String(e) + ",\"error\":\"" + jsonEscape(error) + "\"}");
}

// ============================================================
// GRABAR EL PROGRAMA DESDE EL NAVEGADOR (/update)
// Solo se da por bueno si el fichero lleva dentro la marca del Watchdog:
// así no se le puede meter por error el programa de una cámara.
// ============================================================
static String otaError;
static bool   otaMarca = false, otaLlego = false;
static char   otaCola[sizeof(MARCA_FIRMWARE)];   // final del trozo anterior (la marca puede venir partida)
static size_t otaColaN = 0;

static bool tieneMarca(const uint8_t* d, size_t n) {
  const size_t L = sizeof(MARCA_FIRMWARE) - 1;
  for (size_t i = 0; i + L <= n; i++) if (d[i] == '@' && memcmp(d + i, MARCA_FIRMWARE, L) == 0) return true;
  return false;
}

static void buscarMarca(const uint8_t* d, size_t n) {
  const size_t L = sizeof(MARCA_FIRMWARE) - 1;
  uint8_t u[2 * sizeof(MARCA_FIRMWARE)];
  size_t k = min(n, L - 1);
  memcpy(u, otaCola, otaColaN);
  memcpy(u + otaColaN, d, k);
  if (tieneMarca(u, otaColaN + k) || tieneMarca(d, n)) { otaMarca = true; return; }
  if (n >= L - 1) { otaColaN = L - 1; memcpy(otaCola, d + n - otaColaN, otaColaN); }
  else {                                          // trozo muy corto: se añade a lo que había
    size_t t = otaColaN + n, q = t > L - 1 ? t - (L - 1) : 0;
    otaColaN = t - q; memcpy(otaCola, u + q, otaColaN);
  }
}

void handleUpdateSubida() {
  HTTPUpload& up = server.upload();
  esp_task_wdt_reset();
  if (up.status == UPLOAD_FILE_START) {
    otaError = ""; otaMarca = false; otaLlego = true; otaColaN = 0;
    if (!server.authenticate("admin", cfgWebPass.c_str())) { otaError = "Contraseña incorrecta"; return; }
    otaEnCurso = true;                            // la vigilancia se detiene mientras se graba
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) otaError = Update.errorString();
  } else if (up.status == UPLOAD_FILE_WRITE && otaError.length() == 0) {
    // El byte 12 de un programa dice para qué chip es: 0 = ESP32 normal, 9 = ESP32-S3 (cámaras)
    if (up.totalSize == 0 && (up.currentSize < 16 || up.buf[0] != 0xE9)) otaError = "Ese fichero no es un programa de ESP32";
    else if (up.totalSize == 0 && up.buf[12] != 0) otaError = "Ese programa es para otra placa (¿el de una cámara?)";
    if (otaError.length()) { Update.abort(); return; }
    if (!otaMarca) buscarMarca(up.buf, up.currentSize);
    if (Update.write(up.buf, up.currentSize) != up.currentSize) { otaError = Update.errorString(); Update.abort(); }
  } else if (up.status == UPLOAD_FILE_END && otaError.length() == 0) {
    if (!otaMarca) { otaError = "Ese programa no es el del Watchdog"; Update.abort(); }
    else if (!Update.end(true)) otaError = Update.errorString();
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    otaEnCurso = false;
  }
}

void handleUpdateFin() {
  if (!checkAuth()) { otaEnCurso = false; return; }
  if (!otaLlego) otaError = "No ha llegado ningún fichero";
  otaLlego = false;
  if (otaError.length()) {
    otaEnCurso = false;
    anadirLog("SISTEMA", "⬆️ Actualización rechazada: " + otaError);
    server.send(400, "text/plain; charset=utf-8", "❌ " + otaError + ". Sigue el programa de antes.");
    return;
  }
  anadirLog("SISTEMA", "⬆️ Programa actualizado desde la web");
  server.send(200, "text/plain; charset=utf-8", "✅ Actualizado. Reiniciando: la página vuelve sola en unos segundos.");
  delay(1500);
  ESP.restart();
}

// ============================================================
// EXPORTAR NVS → JSON descargable
// ============================================================
static void mandarTrozo2(String& j, bool fin) { mandarTrozo(j, fin); }
void handleExportNVS() {
  if (!checkAuth()) return;

  server.sendHeader("Content-Disposition", "attachment; filename=\"watchdog_config.json\"");
  empezarJSON();
  exportarConfig(mandarTrozo2);
  Serial.println("📥 Config NVS exportada como JSON");
}

// La misma configuración sirve para la copia de seguridad y para el Watchdog de reserva
void exportarConfig(void (*manda)(String&, bool)) {
  String json = "{\n";

  // ── Config global ─────────────────────────────────────────
  json += "  \"config\": {\n";
  json += "    \"ssid\": \""     + jsonEscape(cfgSSID)    + "\",\n";
  json += "    \"pass\": \""     + jsonEscape(cfgPass)    + "\",\n";
  json += "    \"webpass\": \""  + jsonEscape(cfgWebPass) + "\",\n";
  json += "    \"ip\": \""       + jsonEscape(cfgIP)      + "\",\n";
  json += "    \"gw\": \""       + jsonEscape(cfgGW)      + "\",\n";
  json += "    \"sn\": \""       + jsonEscape(cfgSN)      + "\",\n";
  json += "    \"dns\": \""      + jsonEscape(cfgDNS)     + "\",\n";
  json += "    \"porip\": "      + String(ordenPorIP ? "true" : "false") + ",\n";
  json += "    \"orden\": \""    + ordenTexto() + "\",\n";
  json += "    \"aposta\": \""   + aposta + "\",\n";
  json += "    \"titulos\": \""  + jsonEscape(titulosTexto()) + "\",\n";
  json += "    \"leidos\": \""  + leidosTexto() + "\",\n";
  json += "    \"botones\": \""  + jsonEscape(botonesTexto()) + "\",\n";
  json += "    \"escenas\": \""   + jsonEscape(escenasTexto()) + "\",\n";
  json += "    \"vacaciones\": \"" + vacacionesTexto() + "\",\n";
  json += "    \"horarios\": \"" + horariosTexto() + "\",\n";
  json += "    \"parte\": \""    + String(parteActivo ? "1," : "0,") + String(parteHora) + "\",\n";
  json += "    \"perif\": \""    + perifTexto() + "\",\n";
  json += "    \"tableros\": \"" + jsonEscape(tablerosTexto()) + "\",\n";
  json += "    \"tgactivo\": "   + String(cfgTgActivo ? "true" : "false") + ",\n";
  json += "    \"tgmando\": "    + String(cfgTgMando ? "true" : "false") + ",\n";
  json += "    \"voz\": \""      + vozTexto() + "\",\n";
  json += "    \"tgtoken\": \""  + jsonEscape(cfgTgToken) + "\",\n";
  json += "    \"tgchat\": \""   + jsonEscape(cfgTgChat) + "\",\n";
  json += "    \"intervalo\": "  + String(cfgIntervalo) + "\n";
  json += "  },\n";

  // ── Redes WiFi guardadas (multi-red) ──────────────────────
  json += "  \"wifiPref\": " + String(wifiPref) + ",\n";
  json += "  \"redes\": [\n";
  for (int i = 0; i < WIFI_MAX_SLOTS; i++) {
    json += "    { \"ssid\": \"" + jsonEscape(wifiSSIDs[i]) + "\", \"pass\": \"" + jsonEscape(wifiPasses[i]) + "\" }";
    if (i < WIFI_MAX_SLOTS - 1) json += ",";
    json += "\n";
  }
  json += "  ],\n";

  // ── Dispositivos ──────────────────────────────────────────
  json += "  \"dispositivos\": [\n";
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    json += "    {";
    json += "\"nombre\": \""    + jsonEscape(dispositivos[i].nombre) + "\",";
    json += "\"ip\": \""        + jsonEscape(dispositivos[i].ip)     + "\",";
    json += "\"mac\": \""       + macToString(dispositivos[i].mac) + "\",";
    json += "\"numBoton\": "    + String(dispositivos[i].numBoton)  + ",";
    json += "\"estadoESP\": "   + String(dispositivos[i].estadoESP  ? "true" : "false") + ",";
    json += "\"codigoRF\": "    + String(dispositivos[i].codigoRF)  + ",";
    json += "\"usarESPNOW\": "  + String(dispositivos[i].usarESPNOW ? "true" : "false") + ",";
    json += "\"usarRF\": "      + String(dispositivos[i].usarRF     ? "true" : "false") + ",";
    json += "\"activo\": "      + String(dispositivos[i].activo     ? "true" : "false") + ",";
    json += "\"siempre\": "     + String(dispositivos[i].siempre    ? "true" : "false") + ",";
    json += "\"maxFallos\": "   + String(dispositivos[i].maxFallos) + ",";
    json += "\"tApagado\": "    + String(dispositivos[i].tApagado)  + ",";
    json += "\"codigoRFon\": "  + String(dispositivos[i].codigoRFon) + ",";
    json += "\"tipo\": "        + String(dispositivos[i].tipo)      + ",";
    json += "\"puerto\": "      + String(dispositivos[i].puerto)    + ",";
    json += "\"tGracia\": "     + String(dispositivos[i].tGracia);
    json += "}";
    if (i < MAX_DISPOSITIVOS - 1) json += ",";
    json += "\n";
    manda(json, false);
  }
  json += "  ]\n";
  json += "}\n";
  manda(json, true);
}

// ============================================================
// IMPORTAR NVS ← JSON subido
// ============================================================

// ── Lector JSON sencillo ─────────────────────────────────────
// Acepta espacios/saltos de línea donde sea y comillas escapadas (\")
static bool esEspacio(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

// Devuelve la posición del valor de "clave" (justo después de ':') o -1
static int buscarValor(const String& j, const char* clave) {
  String k = String("\"") + clave + "\"";
  int i = j.indexOf(k);
  if (i < 0) return -1;
  i += k.length();
  while (i < (int)j.length() && esEspacio(j[i])) i++;
  if (i >= (int)j.length() || j[i] != ':') return -1;
  i++;
  while (i < (int)j.length() && esEspacio(j[i])) i++;
  return (i < (int)j.length()) ? i : -1;
}

// j[abre] es '{' o '[' — devuelve dónde se cierra (saltando lo que va entre comillas)
static int cerrarBloque(const String& j, int abre) {
  int nivel = 0;
  bool enTexto = false;
  for (int i = abre; i < (int)j.length(); i++) {
    char c = j[i];
    if (enTexto) {
      if (c == '\\') i++;            // saltar el carácter escapado
      else if (c == '"') enTexto = false;
    } else if (c == '"') enTexto = true;
    else if (c == '{' || c == '[') nivel++;
    else if (c == '}' || c == ']') { if (--nivel == 0) return i; }
  }
  return -1;
}

// Devuelve el bloque {..} o [..] de "clave" (vacío si no existe)
static String bloqueJSON(const String& j, const char* clave, char tipo) {
  int i = buscarValor(j, clave);
  if (i < 0 || j[i] != tipo) return "";
  int fin = cerrarBloque(j, i);
  return (fin > i) ? j.substring(i, fin + 1) : "";
}

// Recorre los objetos {..} de un array: devuelve el siguiente o "" si no hay más
static String siguienteObjeto(const String& arr, int& pos) {
  int abre = arr.indexOf('{', pos);
  if (abre < 0) return "";
  int fin = cerrarBloque(arr, abre);
  if (fin < 0) return "";
  pos = fin + 1;
  return arr.substring(abre, fin + 1);
}

static bool jsonStr(const String& j, const char* clave, String& out) {
  int i = buscarValor(j, clave);
  if (i < 0 || j[i] != '"') return false;
  String r;
  for (i++; i < (int)j.length(); i++) {
    char c = j[i];
    if (c == '\\' && i + 1 < (int)j.length()) { r += j[++i]; continue; }
    if (c == '"') { out = r; return true; }
    r += c;
  }
  return false;
}

static bool jsonLong(const String& j, const char* clave, long& out) {
  int i = buscarValor(j, clave);
  if (i < 0) return false;
  const char* ini = j.c_str() + i;
  char* fin;
  long v = strtol(ini, &fin, 10);
  if (fin == ini) return false;
  out = v;
  return true;
}

static bool jsonBool(const String& j, const char* clave, bool& out) {
  int i = buscarValor(j, clave);
  if (i < 0) return false;
  if (j.startsWith("true", i))  { out = true;  return true; }
  if (j.startsWith("false", i)) { out = false; return true; }
  return false;
}

// ── Aplicar el JSON a la configuración ───────────────────────
bool aplicarImportJSON(const String& json, bool copia) {
  String cfg  = bloqueJSON(json, "config", '{');
  String devs = bloqueJSON(json, "dispositivos", '[');
  if (cfg.length() == 0 || devs.length() == 0) {
    Serial.println("❌ Import: el JSON no tiene 'config' o 'dispositivos'");
    return false;
  }

  // Config global
  String v; long n; IPAddress tmp;
  if (!copia) {
    if (jsonStr(cfg, "ssid", v)    && v.length() > 0) cfgSSID    = v;
    if (jsonStr(cfg, "pass", v))                      cfgPass    = v;
    if (jsonStr(cfg, "webpass", v) && v.length() > 0) cfgWebPass = v;
    if (jsonStr(cfg, "ip",  v) && tmp.fromString(v))  cfgIP  = v;
    if (jsonStr(cfg, "gw",  v) && tmp.fromString(v))  cfgGW  = v;
    if (jsonStr(cfg, "sn",  v) && tmp.fromString(v))  cfgSN  = v;
    if (jsonStr(cfg, "dns", v) && tmp.fromString(v))  cfgDNS = v;
  }
  bool tg;
  if (jsonBool(cfg, "tgactivo", tg)) cfgTgActivo = tg;
  if (jsonBool(cfg, "tgmando", tg)) cfgTgMando = tg;
  if (jsonBool(cfg, "porip", tg)) ordenPorIP = tg;
  if (jsonStr(cfg, "titulos", v)) ponerTitulos(v);
  if (jsonStr(cfg, "aposta", v)) ponerAposta(v);
  if (jsonStr(cfg, "orden", v) && ponerOrden(ordenAlDia(v))) guardarOrdenNVS();
  { Preferences p; if (p.begin("wdestado", false)) { if (p.isKey("unidos")) p.remove("unidos"); p.end(); } }   // al arrancar se vuelve a juntar lo repetido
  if (jsonStr(cfg, "leidos", v)) ponerLeidos(v);
  else ponerLeidos("");
  if (jsonStr(cfg, "botones", v) && ponerBotones(v).length() == 0) guardarBotonesNVS();
  ponerEscenas(jsonStr(cfg, "escenas", v) ? v : String());
  ponerVacaciones(jsonStr(cfg, "vacaciones", v) ? v : String());
  ponerHorarios(jsonStr(cfg, "horarios", v) ? v : String());
  bool hayPerif = !copia && jsonStr(cfg, "perif", v);     // lo que tiene conectado cada placa es suyo
  if (hayPerif) ponerPerif(v);
  if (jsonStr(cfg, "tableros", v)) hayPerif |= ponerTableros(v).length() == 0;
  if (hayPerif) { guardarPerifNVS(); iniciarPerifericos(); }
  if (jsonStr(cfg, "voz", v)) ponerVozTexto(v);
  if (jsonStr(cfg, "tgtoken", v)) cfgTgToken = limpiarTexto(v);
  if (jsonStr(cfg, "tgchat", v))  cfgTgChat  = limpiarTexto(v);
  if (jsonStr(cfg, "parte", v)) ponerParte(v.startsWith("1"), v.substring(v.indexOf(',') + 1).toInt());
  if (jsonLong(cfg, "intervalo", n)) cfgIntervalo = constrain((int)n, 5, 300);
  guardarConfigNVS();
  Serial.println("✅ Config global importada");

  // Redes WiFi (los backups antiguos no las tienen: entonces no se tocan)
  String redes = copia ? String() : bloqueJSON(json, "redes", '[');
  if (redes.length() > 0) {
    int pos = 0;
    for (int i = 0; i < WIFI_MAX_SLOTS; i++) {
      String obj = siguienteObjeto(redes, pos);
      if (obj.length() == 0) break;
      String ssid, pass;
      jsonStr(obj, "ssid", ssid);
      jsonStr(obj, "pass", pass);
      wifiSSIDs[i]  = ssid;
      wifiPasses[i] = pass;
      guardarRedWiFiNVS(i);
    }
    if (jsonLong(json, "wifiPref", n) && n >= 0 && n < WIFI_MAX_SLOTS) {
      wifiPref = n;
      guardarWiFiPrefNVS();
    }
    Serial.println("✅ Redes WiFi importadas");
  }

  // Dispositivos
  int pos = 0;
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    String obj = siguienteObjeto(devs, pos);
    if (obj.length() == 0) break;

    Dispositivo d = dispositivos[i];
    bool b;
    if (jsonStr(obj, "nombre", v)) d.nombre = limpiarTexto(v);
    if (jsonStr(obj, "ip", v))     d.ip     = limpiarTexto(v);
    if (jsonStr(obj, "mac", v))    stringToMac(v, d.mac);
    if (jsonLong(obj, "numBoton", n))  d.numBoton  = (uint8_t) constrain((int)n, 1, MAX_BOTON);
    if (jsonBool(obj, "estadoESP", b)) d.estadoESP = b;
    if (jsonLong(obj, "codigoRF", n))  d.codigoRF  = (uint32_t)n & 0xFFFFFF;
    if (jsonBool(obj, "usarESPNOW", b)) d.usarESPNOW = b;
    if (jsonBool(obj, "usarRF", b))     d.usarRF     = b;
    if (jsonBool(obj, "activo", b))     d.activo     = b;
    if (jsonBool(obj, "siempre", b))    d.siempre    = b;
    if (jsonLong(obj, "maxFallos", n)) d.maxFallos = (uint8_t) constrain((int)n, 1, MAX_FALLOS_LIM);
    if (jsonLong(obj, "tApagado", n))  d.tApagado  = (uint8_t) constrain((int)n, 1, MAX_T_APAGADO);
    if (jsonLong(obj, "codigoRFon", n)) d.codigoRFon = (uint32_t)n & 0xFFFFFF;
    if (jsonLong(obj, "tipo", n))      d.tipo      = (uint8_t) constrain((int)n, 0, 3);
    if (jsonLong(obj, "puerto", n))    d.puerto    = (uint16_t)constrain((int)n, 1, 65535);
    if (jsonLong(obj, "tGracia", n))   d.tGracia   = (uint16_t)constrain((int)n, MIN_T_GRACIA, MAX_T_GRACIA);

    xSemaphoreTake(watchdogMutex, portMAX_DELAY);
    dispositivos[i] = d;
    xSemaphoreGive(watchdogMutex);
    guardarDispositivoNVS(i);
    Serial.printf("  ✅ Disp %d: %s\n", i, d.nombre.c_str());
  }
  Serial.println("✅ Dispositivos importados");
  return true;
}

// ── Subida del fichero ───────────────────────────────────────
static String importBuffer;
static bool   importAutorizado = false;
static bool   importDemasiadoGrande = false;

// Se llama varias veces mientras llega el fichero (START, WRITE, END)
void handleImportNVS() {
  HTTPUpload& upload = server.upload();

  if (upload.status == UPLOAD_FILE_START) {
    // ✅ FIX SEGURIDAD: antes este paso no comprobaba la contraseña y
    // cualquiera de la red podía cambiar la config. Ahora se comprueba
    // al empezar la subida (las cabeceras ya han llegado).
    importAutorizado      = server.authenticate("admin", cfgWebPass.c_str());
    importDemasiadoGrande = false;
    importBuffer          = "";
    if (importAutorizado) importBuffer.reserve(4096);
    Serial.printf("📤 Importando config NVS... %s\n", importAutorizado ? "" : "(SIN AUTORIZACIÓN — se ignora)");
  }
  else if (upload.status == UPLOAD_FILE_WRITE) {
    if (!importAutorizado || importDemasiadoGrande) return;
    if (importBuffer.length() + upload.currentSize > MAX_IMPORT_BYTES) {
      importDemasiadoGrande = true;
      importBuffer = "";
      return;
    }
    if (!importBuffer.concat((const char*)upload.buf, upload.currentSize)) { importDemasiadoGrande = true; importBuffer = ""; }   // sin memoria: mejor nada que a medias
  }
}

// Se llama una vez al terminar la subida: aquí se aplica y se responde
void handleImportNVSFin() {
  if (!checkAuth()) { importBuffer = ""; return; }

  Serial.printf("📤 JSON recibido: %d bytes\n", importBuffer.length());
  bool ok = importAutorizado && !importDemasiadoGrande && aplicarImportJSON(importBuffer, cfgReserva);   // el de reserva conserva su IP
  importBuffer = "";

  if (!ok) {
    server.sendHeader("Location", "/config?importError=1");
    server.send(303);
    return;
  }

  anadirLog("SISTEMA", "Config importada desde JSON — reiniciando");
  server.send(200, "text/html; charset=utf-8",
    "<html><body style='background:#0f172a;color:#22c55e;text-align:center;padding-top:60px'>"
    "<h2>✅ Config importada</h2>"
    "<p style='color:#94a3b8'>Reiniciando para aplicar...</p>"
    "</body></html>");
  delay(2000);
  ESP.restart();
}

// ============================================================
// WIFI MULTI-RED — variables internas
// ============================================================
static bool    wifiReconectarPendiente = false;
static String  wifiSsidPendiente       = "";
static String  wifiPassPendiente       = "";
static unsigned long ultimoCheckWiFi   = 0;

bool apRescateActivo = false;

// ── Motivo de la última desconexión (lo da el propio ESP32) ──
static volatile uint8_t razonDesconexion = 0;

static void onWiFiDesconectado(arduino_event_id_t event, arduino_event_info_t info) {
  razonDesconexion = info.wifi_sta_disconnected.reason;
}

// Traduce el código de error del WiFi a algo entendible
static String explicarRazon(uint8_t r) {
  switch (r) {
    case 0:
      return "sin respuesta del router";
    case WIFI_REASON_NO_AP_FOUND:
      return "no se encuentra esa red (¿apagada, lejos o nombre mal escrito?)";
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_AUTH_EXPIRE:
      return "CONTRASEÑA INCORRECTA (¿la has cambiado en el router?)";
    case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
    case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
      return "el router usa una seguridad que el ESP32 no acepta (pon WPA2 en el router)";
    case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
      return "señal demasiado débil";
    case WIFI_REASON_ASSOC_FAIL:
      return "el router rechaza la conexión (¿filtro MAC o demasiados equipos?)";
    default:
      return "código de error " + String(r);
  }
}

// Mientras busca redes, la radio salta de canal y un aparato sano puede parecer caído:
// se apunta para que la vigilancia no cuente esas comprobaciones.
static int escanearRedes(bool ocultas) {
  escaneando = true;
  int n = WiFi.scanNetworks(false, ocultas);
  ultimoEscaneo = millis();
  escaneando = false;
  return n;
}

// Esperar a que conecte, sin que salte el watchdog hardware
static bool esperarConexion(unsigned long maxMs) {
  unsigned long inicio = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - inicio < maxMs) {
    delay(300); Serial.print(".");
    esp_task_wdt_reset();
  }
  Serial.println();
  return WiFi.status() == WL_CONNECTED;
}

// Recién conectado: radio siempre despierta (si duerme se pierden las confirmaciones
// de los enchufes) y aviso si ha cambiado el canal, que es el que usa ESP-NOW.
static void alConectar() {
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  int canal = WiFi.channel();
  Preferences p;
  if (!p.begin("wdestado", false)) return;
  int antes = p.getInt("canal", 0);
  if (antes != canal) p.putInt("canal", canal);
  p.end();
  if (antes && antes != canal) {
    String t = "📶 El WiFi ha pasado del canal " + String(antes) + " al " + String(canal) + ": los enchufes ESP-NOW tienen que estar en ese canal";
    anadirLog("WIFI", t);
    avisar(t);
  }
}

// Intentar una red concreta. Devuelve true si conecta.
static bool intentarRed(const String& ssid, const String& pass) {
  WiFi.disconnect(false);
  delay(100);
  razonDesconexion = 0;
  WiFi.begin(ssid.c_str(), pass.c_str());
  if (esperarConexion(10000)) {
    Serial.printf("✅ Conectado a: %s  IP: %s\n", ssid.c_str(), WiFi.localIP().toString().c_str());
    alConectar();
    return true;
  }
  String motivo = explicarRazon(razonDesconexion);
  Serial.printf("❌ No conectó a %s → %s\n", ssid.c_str(), motivo.c_str());
  anadirLog("WIFI", "No conecta a " + ssid + ": " + motivo);
  return false;
}

// ── Modo rescate: WiFi propia del Watchdog ───────────────────
static void activarAPRescate() {
  if (apRescateActivo) return;
  WiFi.mode(WIFI_AP_STA);
  // En el último canal bueno: así los enchufes ESP-NOW siguen oyendo las órdenes
  int canal = 1;
  Preferences p;
  if (p.begin("wdestado", true)) { canal = constrain((int)p.getInt("canal", 1), 1, 13); p.end(); }
  if (WiFi.softAP(AP_RESCATE_SSID, AP_RESCATE_PASS, canal)) {
    apRescateActivo = true;
    Serial.println("🆘 MODO RESCATE: conéctate a la WiFi \"" AP_RESCATE_SSID "\" (clave: " AP_RESCATE_PASS ")");
    Serial.println("🆘 y entra en http://" + WiFi.softAPIP().toString() + " → 📶 WIFI para corregir las redes");
    anadirLog("WIFI", "🆘 Modo rescate activo: WiFi " AP_RESCATE_SSID " → http://" + WiFi.softAPIP().toString());
  }
}

static void desactivarAPRescate() {
  if (!apRescateActivo) return;
  WiFi.softAPdisconnect(true); // apaga solo el punto de acceso, la conexión al router sigue
  apRescateActivo = false;
  Serial.println("✅ Modo rescate desactivado");
  anadirLog("WIFI", "Modo rescate desactivado — conectado a " + WiFi.SSID());
}

// Guarda en un slot la red que ha funcionado (actualiza la contraseña si ya existía)
static void recordarRed(const String& ssid, const String& pass) {
  int slot = -1;
  for (int i = 0; i < WIFI_MAX_SLOTS && slot < 0; i++) if (wifiSSIDs[i] == ssid) slot = i;
  for (int i = 0; i < WIFI_MAX_SLOTS && slot < 0; i++) if (wifiSSIDs[i].length() == 0) slot = i;
  if (slot < 0) slot = WIFI_MAX_SLOTS - 1;
  wifiSSIDs[slot]  = ssid;
  wifiPasses[slot] = pass;
  guardarRedWiFiNVS(slot);
  anadirLog("WIFI", "Red " + ssid + " guardada en slot " + String(slot + 1) + " con la contraseña nueva");
}

// ============================================================
// CONECTAR WIFI — intenta preferida primero, luego el resto,
// luego las redes de CONFIG y de secrets.h. Si nada funciona,
// activa el MODO RESCATE.
// ============================================================
void conectarWiFiMultiRed() {
  static bool eventoRegistrado = false;
  if (!eventoRegistrado) {
    WiFi.onEvent(onWiFiDesconectado, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    eventoRegistrado = true;
  }

  // El modo hay que ponerlo ANTES de configurar la IP
  WiFi.mode(apRescateActivo ? WIFI_AP_STA : WIFI_STA);

  // Aplicar IP estática antes de conectar
  IPAddress ip, gw, sn, dns;
  if (!ipPuesta) {                                // placa nueva: el router le da una, y atenderReserva() elige la fija
  } else if (ip.fromString(cfgIP) && gw.fromString(cfgGW) &&
      sn.fromString(cfgSN) && dns.fromString(cfgDNS)) {
    WiFi.config(ip, gw, sn, dns);
  } else {
    IPAddress dIP(192,168,1,250), dGW(192,168,1,1);
    IPAddress dSN(255,255,255,0), dDNS(8,8,8,8);
    WiFi.config(dIP, dGW, dSN, dDNS);
  }

  // Cargar redes guardadas desde NVS
  prefs.begin(NVS_NAMESPACE, true);
  for (int i = 0; i < WIFI_MAX_SLOTS; i++) {
    wifiSSIDs[i]  = prefs.getString(("wssid" + String(i)).c_str(), "");
    wifiPasses[i] = prefs.getString(("wpass" + String(i)).c_str(), "");
  }
  wifiPref = constrain(prefs.getInt("wifiPref", 0), 0, WIFI_MAX_SLOTS - 1);
  prefs.end();

  // Orden: preferida primero, luego el resto
  int orden[WIFI_MAX_SLOTS];
  orden[0] = wifiPref;
  int k = 1;
  for (int i = 0; i < WIFI_MAX_SLOTS; i++)
    if (i != wifiPref) orden[k++] = i;

  for (int t = 0; t < WIFI_MAX_SLOTS; t++) {
    int idx = orden[t];
    if (wifiSSIDs[idx].length() == 0) continue;
    Serial.printf("📶 Intentando slot %d: %s\n", idx, wifiSSIDs[idx].c_str());
    if (intentarRed(wifiSSIDs[idx], wifiPasses[idx])) { desactivarAPRescate(); return; }
  }

  // Redes extra: la de CONFIG y la de secrets.h (por si has cambiado la
  // contraseña del router y las guardadas tienen la antigua)
  String extraSSID[2] = { cfgSSID, String(DEF_SSID) };
  String extraPass[2] = { cfgPass, String(DEF_PASS) };
  for (int e = 0; e < 2; e++) {
    if (extraSSID[e].length() == 0) continue;
    if (e == 1 && extraSSID[1] == extraSSID[0] && extraPass[1] == extraPass[0]) continue;
    bool yaProbada = false;
    for (int i = 0; i < WIFI_MAX_SLOTS; i++)
      if (wifiSSIDs[i] == extraSSID[e] && wifiPasses[i] == extraPass[e]) yaProbada = true;
    if (yaProbada) continue;
    Serial.printf("📶 Intentando red de %s: %s\n", e == 0 ? "CONFIG" : "secrets.h", extraSSID[e].c_str());
    if (intentarRed(extraSSID[e], extraPass[e])) {
      recordarRed(extraSSID[e], extraPass[e]);
      desactivarAPRescate();
      return;
    }
  }

  Serial.println("⚠️ No se pudo conectar a ninguna red.");
  activarAPRescate();
}

// ============================================================
// CHEQUEO PERIÓDICO WIFI — llamar desde loop()
// ============================================================
void chequearCambioWiFi() {
  // Mucho rato sin WiFi y nadie configurándolo: empezar de cero suele arreglarlo
  static unsigned long ultimaConexion = 0;
  if (WiFi.status() == WL_CONNECTED) ultimaConexion = millis();
  else if (millis() - ultimaConexion > SIN_WIFI_REINICIO_MS && WiFi.softAPgetStationNum() == 0) {
    anadirLog("WIFI", "Una hora sin WiFi: el Watchdog se reinicia");
    delay(500);
    ESP.restart();
  }
  if (wifiReconectarPendiente) {
    wifiReconectarPendiente = false;
    Serial.printf("🔀 Reconectando a: %s\n", wifiSsidPendiente.c_str());
    WiFi.disconnect(false); delay(200);
    WiFi.begin(wifiSsidPendiente.c_str(), wifiPassPendiente.c_str());
    if (esperarConexion(12000)) alConectar(); else conectarWiFiMultiRed();
    return;
  }
  // En modo rescate se reintenta menos a menudo, para que dé tiempo a usar la web
  unsigned long intervalo = apRescateActivo ? WIFI_RETRY_RESCATE_MS : WIFI_CHECK_INTERVAL;
  if (millis() - ultimoCheckWiFi < intervalo) return;
  ultimoCheckWiFi = millis();
  // Reconexión si se ha caído (antes también lo hacía la tarea de Core 1,
  // y las dos podían pisarse)
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("⚠️ WiFi caído, reconectando...");
    conectarWiFiMultiRed();
    return;
  }
  int rssiActual = WiFi.RSSI();
  if (rssiActual > WIFI_SWITCH_THRESHOLD) return;
  Serial.printf("📉 Señal débil (%d dBm), buscando mejor...\n", rssiActual);
  int n = escanearRedes(true);
  int mejorSlot = -1, mejorRSSI = rssiActual + WIFI_MIN_IMPROVEMENT;
  String ssidActual = WiFi.SSID();
  for (int i = 0; i < n; i++) {
    String sc = WiFi.SSID(i);
    if (sc == ssidActual) continue;
    for (int s = 0; s < WIFI_MAX_SLOTS; s++)
      if (wifiSSIDs[s] == sc && WiFi.RSSI(i) > mejorRSSI)
        { mejorSlot = s; mejorRSSI = WiFi.RSSI(i); }
  }
  WiFi.scanDelete();
  if (mejorSlot >= 0) {
    wifiSsidPendiente = wifiSSIDs[mejorSlot];
    wifiPassPendiente = wifiPasses[mejorSlot];
    wifiReconectarPendiente = true;
  }
}

// ============================================================
// PÁGINA WIFI MULTI-RED
// ============================================================
void handleConfigWiFi() {
  if (!checkAuth()) return;
  String ssidActual = WiFi.SSID();
  int    rssiActual = WiFi.RSSI();
  bool   conectado  = (WiFi.status() == WL_CONNECTED);

  int rssiSlot[WIFI_MAX_SLOTS];
  for (int i = 0; i < WIFI_MAX_SLOTS; i++) rssiSlot[i] = -100;
  if (conectado) {
    for (int i = 0; i < WIFI_MAX_SLOTS; i++)
      if (wifiSSIDs[i] == ssidActual) rssiSlot[i] = rssiActual;
    int n = escanearRedes(true);
    for (int i = 0; i < n; i++) {
      String sc = WiFi.SSID(i);
      for (int s = 0; s < WIFI_MAX_SLOTS; s++)
        if (wifiSSIDs[s].length()>0 && wifiSSIDs[s]==sc && wifiSSIDs[s]!=ssidActual)
          rssiSlot[s] = WiFi.RSSI(i);
    }
    WiFi.scanDelete();
  }

  String html = "<!DOCTYPE html><html lang='es'><head><meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width,initial-scale=1.0'>";
  html += "<title>📶 WiFi Watchdog</title>" + getCSS();
  html += "<style>";
  html += ".red-card{background:#0f172a;border:2px solid #334155;border-radius:12px;padding:12px;margin-bottom:10px;}";
  html += ".red-card.conectada{border-color:#22c55e;background:rgba(34,197,94,0.05);}";
  html += ".red-card.preferida{border-color:#fbbf24;}";
  html += ".badge{display:inline-block;padding:2px 8px;border-radius:6px;font-size:0.65rem;font-weight:bold;margin-left:6px;}";
  html += ".badge-ok{background:#052e16;color:#22c55e;} .badge-pref{background:#451a03;color:#fbbf24;}";
  html += "</style></head><body>";
  html += "<h1>📶 WIFI MANAGER</h1><div class='sub'>Watchdog · Multi-Red</div>";

  html += "<div class='ip-bar'>Estado: <span>" + String(conectado?"✅ Conectado":"❌ Sin conexión") + "</span>";
  if (conectado) {
    html += " &nbsp;|&nbsp; Red: <span>" + htmlEscape(ssidActual) + "</span>";
    html += " &nbsp;|&nbsp; IP: <span>" + WiFi.localIP().toString() + "</span>";
    html += " &nbsp;|&nbsp; <span>" + String(rssiActual) + " dBm</span>";
  }
  html += "</div>";
  html += MENU_HTML;
  if (apRescateActivo)
    html += "<div class='aviso'>🆘 <b>MODO RESCATE</b>: no conecta a ninguna red. Corrige la contraseña de tu red abajo (mismo slot) y pulsa GUARDAR: lo intentará en unos segundos. Mira el 📋 LOG para ver por qué falla cada red.</div>";

  html += "<div class='card'><h2>📡 REDES GUARDADAS</h2>";
  for (int i = 0; i < WIFI_MAX_SLOTS; i++) {
    bool esCon  = (wifiSSIDs[i]==ssidActual && conectado && wifiSSIDs[i].length()>0);
    bool esPref = (i==wifiPref && wifiSSIDs[i].length()>0);
    String cls  = String("red-card") + (esCon?" conectada":(esPref?" preferida":""));
    html += "<div class='" + cls + "'>";
    html += "<div style='display:flex;justify-content:space-between;align-items:center;flex-wrap:wrap;gap:6px'><div>";
    html += "<div style='font-size:0.7rem;color:#64748b'>Slot " + String(i+1) + "</div>";
    if (wifiSSIDs[i].length()>0) {
      html += "<div style='font-size:0.9rem;font-weight:bold'>" + htmlEscape(wifiSSIDs[i]);
      if (esCon)  html += "<span class='badge badge-ok'>✅ CONECTADA</span>";
      if (esPref) html += "<span class='badge badge-pref'>⭐ PREFERIDA</span>";
      html += "</div>";
      int r=rssiSlot[i], barras=(r>-50)?4:(r>-65)?3:(r>-75)?2:(r>-85)?1:0;
      html += "<div style='font-size:0.72rem;color:#64748b;margin-top:3px'>" + String(r) + " dBm ";
      for (int b=0;b<4;b++) {
        int h2=4+b*3;
        html += "<span style='display:inline-block;width:4px;height:"+String(h2)+"px;background:"+(b<barras?"#22c55e":"#334155")+";border-radius:1px;margin-left:2px;vertical-align:bottom'></span>";
      }
      html += "</div>";
    } else { html += "<div style='color:#475569'>— Vacío —</div>"; }
    html += "</div><div style='display:flex;gap:6px;flex-wrap:wrap'>";
    if (wifiSSIDs[i].length()>0 && !esPref) {
      html += "<form action='/setPreferida' method='POST' style='margin:0'>";
      html += "<input type='hidden' name='slot' value='" + String(i) + "'>";
      html += "<button type='submit' class='btn' style='background:#451a03;color:#fbbf24;padding:6px 10px;font-size:0.72rem'>⭐</button></form>";
    }
    if (wifiSSIDs[i].length()>0)
      html += "<form action='/borrarWiFi' method='POST' style='margin:0' onsubmit=\"return confirm('¿Borrar esta red?')\"><input type='hidden' name='slot' value='" + String(i) + "'><button class='btn' style='background:#7f1d1d;color:#fca5a5;padding:6px 10px;font-size:0.72rem'>🗑️</button></form>";
    html += "</div></div></div>";
  }
  html += "</div>";

  html += "<div class='card'><h2>➕ AÑADIR / MODIFICAR RED</h2>";
  html += "<form action='/guardarWiFi' method='POST'>";
  html += "<label>Slot</label><select name='slot' class='cfg'>";
  for (int i=0;i<WIFI_MAX_SLOTS;i++) {
    html += "<option value='"+String(i)+"'>Slot "+String(i+1);
    if (wifiSSIDs[i].length()>0) html += " — "+htmlEscape(wifiSSIDs[i]);
    html += "</option>";
  }
  html += "</select>";
  html += "<label>SSID</label><input type='text' name='ssid' class='cfg' placeholder='NombreRed'>";
  html += "<div style='margin:8px 0'><button type='button' class='btn btn-gray' style='width:100%;margin-bottom:6px' onclick='escanear()'>🔍 ESCANEAR</button>";
  html += "<div id='scanResult' style='font-size:0.75rem;color:#64748b'></div></div>";
  html += "<label>Contraseña</label><input type='password' name='pass' class='cfg' placeholder='Contraseña'>";
  html += "<br><br><button type='submit' class='btn btn-green' style='width:100%'>💾 GUARDAR RED</button></form></div>";

  html += "<script>";
  html += "function escanear(){document.getElementById('scanResult').innerHTML='🔍 Escaneando...';";
  // Se construye con textContent: así un nombre de red raro no puede meter código en la página
  html += "fetch('/scanWiFi').then(r=>r.json()).then(data=>{let box=document.getElementById('scanResult');box.innerHTML='';";
  html += "data.redes.forEach(r=>{let d=document.createElement('div');";
  html += "d.style.cssText='cursor:pointer;padding:6px 10px;margin:3px 0;background:#1e293b;border-radius:8px;display:flex;justify-content:space-between;align-items:center';";
  html += "let a=document.createElement('span');a.textContent=(r.secure?'🔒 ':'🔓 ')+r.ssid;";
  html += "let b=document.createElement('span');b.style.cssText='color:#64748b;font-size:0.7rem';b.textContent=r.rssi+' dBm';";
  html += "d.appendChild(a);d.appendChild(b);d.onclick=()=>selRed(r.ssid);box.appendChild(d);});";
  html += "}).catch(()=>{document.getElementById('scanResult').innerHTML='❌ Error';});}";
  html += "function selRed(s){document.querySelector('input[name=ssid]').value=s;}";
  html += "</script></body></html>";
  server.send(200, "text/html; charset=utf-8", html);
}

void handleGuardarWiFi() {
  if (!checkAuth()) return;
  if (server.hasArg("ssid") && server.hasArg("pass") && server.hasArg("slot")) {
    int slot = server.arg("slot").toInt();
    if (slot>=0 && slot<WIFI_MAX_SLOTS) {
      wifiSSIDs[slot]  = server.arg("ssid");
      wifiPasses[slot] = server.arg("pass");
      guardarRedWiFiNVS(slot);
      anadirLog("WIFI","Red guardada slot "+String(slot+1)+": "+wifiSSIDs[slot]);
      // Sin conexión (p. ej. en modo rescate): probar la red nueva en unos segundos
      if (WiFi.status() != WL_CONNECTED) ultimoCheckWiFi = millis() - WIFI_RETRY_RESCATE_MS + 5000;
    }
  }
  server.sendHeader("Location","/configWiFi"); server.send(303);
}

void handleBorrarWiFi() {
  if (!checkAuth()) return;
  int slot = server.hasArg("slot") ? server.arg("slot").toInt() : -1;
  if (slot>=0 && slot<WIFI_MAX_SLOTS) {
    wifiSSIDs[slot]=""; wifiPasses[slot]="";
    guardarRedWiFiNVS(slot);
    anadirLog("WIFI","Red slot "+String(slot+1)+" borrada");
  }
  server.sendHeader("Location","/configWiFi"); server.send(303);
}

void handleSetPreferidaWiFi() {
  if (!checkAuth()) return;
  int slot = server.arg("slot").toInt();
  if (slot>=0 && slot<WIFI_MAX_SLOTS) {
    wifiPref = slot;
    guardarWiFiPrefNVS();
    anadirLog("WIFI","Preferida slot "+String(slot+1)+" — "+wifiSSIDs[slot]);
  }
  server.sendHeader("Location","/configWiFi"); server.send(303);
}

void handleScanWiFi() {
  if (!checkAuth()) return;
  int n = escanearRedes(false);
  String json = "{\"redes\":[";
  for (int i=0;i<n&&i<20;i++) {
    if(i>0) json+=",";
    json+="{\"ssid\":\""+jsonEscape(WiFi.SSID(i))+"\",\"rssi\":"+String(WiFi.RSSI(i))+",\"secure\":"+String(WiFi.encryptionType(i)!=WIFI_AUTH_OPEN?1:0)+"}";
  }
  json+="]}";
  WiFi.scanDelete();
  server.send(200,"application/json",json);
}

// ============================================================
// INICIAR SERVIDOR WEB
// ============================================================
void iniciarServidorWeb() {
  server.on("/",                    HTTP_GET,  handleRaiz);
  server.on("/guardarDispositivos", HTTP_POST, handleGuardarDispositivos);
  server.on("/config",              HTTP_GET,  handleConfiguracion);
  server.on("/guardarConfig",       HTTP_POST, handleGuardarConfig);
  server.on("/log",                 HTTP_GET,  handleLog);
  server.on("/borrarLog",           HTTP_POST, handleBorrarLog);
  server.on("/status",              HTTP_GET,  handleStatus);
  server.on("/estado",              HTTP_GET,  handleEstado);
  server.on("/testRF",              HTTP_POST, handleTestRF);
  server.on("/testESP",             HTTP_POST, handleTestESP);
  server.on("/exportNVS",           HTTP_GET,  handleExportNVS);
  server.on("/importNVS",           HTTP_POST, handleImportNVSFin, handleImportNVS);
  server.on("/configWiFi",          HTTP_GET,  handleConfigWiFi);
  server.on("/guardarWiFi",         HTTP_POST, handleGuardarWiFi);
  server.on("/borrarWiFi",          HTTP_POST, handleBorrarWiFi);
  server.on("/scanWiFi",            HTTP_GET,  handleScanWiFi);
  server.on("/setPreferida",        HTTP_POST, handleSetPreferidaWiFi);
  server.on("/ayuda",               HTTP_GET,  handleAyuda);
  server.on("/dispositivos",        HTTP_GET,  handleDispositivos);
  server.on("/api/dispositivos",    HTTP_GET,  handleApiDispositivos);
  server.on("/accion",              HTTP_POST, handleAccion);
  server.on("/log.txt",             HTTP_GET,  handleLogTxt);
  server.on("/probarTelegram",      HTTP_POST, handleProbarTelegram);
  server.on("/probarTelegram",      HTTP_GET,  handleProbarTelegram);
  server.on("/update",              HTTP_GET,  handleUpdate);
  server.on("/update",              HTTP_POST, handleUpdateFin, handleUpdateSubida);
  server.on("/perifericos",         HTTP_GET,  []() { paginaFija(PAG_PERIFERICOS); });
  server.on("/perifericos",         HTTP_POST, handleGuardarPerifericos);
  server.on("/api/perifericos",     HTTP_GET,  handleApiPerifericos);
  server.on("/vigilar",             HTTP_GET,  []() { if (!paginaDelPrincipal()) paginaFija(PAG_VIGILAR); });
  server.on("/botones",             HTTP_GET,  []() { if (!paginaDelPrincipal()) paginaFija(PAG_BOTONES); });
  server.on("/botones",             HTTP_POST, handleGuardarBotones);
  server.on("/api/voz",             HTTP_GET,  []() { if (!checkAuth()) return; server.sendHeader("Cache-Control", "no-store"); server.send(200, "application/json", vozJSON()); });
  server.on("/api/reserva",         HTTP_GET,  []() { if (!checkAuth()) return; if (cfgReserva) { server.send(409, "text/plain", "reserva"); return; } server.send(200, "application/json", reservaRespuesta(server.arg("ip"))); });
  server.on("/escenas",             HTTP_GET,  []() { if (!paginaDelPrincipal()) paginaFija(PAG_ESCENAS); });
  server.on("/api/escenas",         HTTP_GET,  []() { if (!checkAuth()) return; server.sendHeader("Cache-Control", "no-store"); empezarJSON(); escenasJSON([](String& j, bool fin) { mandarTrozo(j, fin); }); });
  server.on("/vacaciones",          HTTP_GET,  []() { if (!paginaDelPrincipal()) paginaFija(PAG_VACACIONES); });
  server.on("/api/vacaciones",      HTTP_GET,  []() { if (!checkAuth()) return; server.sendHeader("Cache-Control", "no-store"); empezarJSON(); vacacionesJSON([](String& j, bool fin) { mandarTrozo(j, fin); }); });
  server.on("/salud",               HTTP_GET,  []() { paginaFija(PAG_SALUD); });
  server.on("/api/salud",           HTTP_GET,  handleApiSalud);
  server.on("/comparar",            HTTP_GET,  []() { if (!paginaDelPrincipal()) paginaFija(PAG_COMPARAR); });
  server.on("/api/aposta",          HTTP_GET,  []() { if (!checkAuth()) return; server.sendHeader("Cache-Control", "no-store"); server.send(200, "text/plain", aposta); });
  server.on("/api/tablero",         HTTP_GET,  []() {   // los 36 botones, tal como los da el tablero
    if (!checkAuth()) return;
    int i = server.arg("i").toInt();
    server.sendHeader("Cache-Control", "no-store");
    if (!server.hasArg("i") || i < 0 || i >= numTableros || server.arg("ip") != tableros[i].ip) { server.send(409, "text/plain; charset=utf-8", "Los tableros han cambiado: recarga la página"); return; }
    String txt, error = listaDeTablero(i, txt);
    server.send(error.length() ? 409 : 200, "text/plain; charset=utf-8", error.length() ? error : txt);
  });
  server.on("/ayuditas.js",         HTTP_GET,  []() {
    server.sendHeader("Cache-Control", "max-age=604800");
    server.sendHeader("Content-Encoding", "gzip");
    server.send_P(200, "text/javascript; charset=utf-8", (const char*)JS_AYUDITAS, sizeof(JS_AYUDITAS));
  });
  server.on("/api/botones",         HTTP_GET,  handleApiBotones);
  server.on("/foto",                HTTP_GET,  handleFoto);
  server.on("/foto",                HTTP_POST, handleFotoFin, handleFotoSubida);
  server.on("/ayuda/pantallas",     HTTP_GET,  []() {   // las pantallas de ejemplo de la ayuda
    if (!checkAuth()) return;
    server.sendHeader("Cache-Control", "private, max-age=604800");
    server.sendHeader("Content-Encoding", "gzip");
    server.send_P(200, "text/plain; charset=utf-8", (const char*)PANTALLAS_AYUDA, sizeof(PANTALLAS_AYUDA));
  });
  server.on("/estilo.css",          HTTP_GET,  []() {
    server.sendHeader("Cache-Control", "max-age=604800");
    server.sendHeader("Content-Encoding", "gzip");
    server.send_P(200, "text/css; charset=utf-8", (const char*)CSS_FICHERO, sizeof(CSS_FICHERO));
  });
  server.onNotFound([](){
    server.send(404, "text/plain", "No encontrado");
  });
  server.begin();
}

// ============================================================
// PROCESAR WEB
// ============================================================
void procesarWeb() {
  server.handleClient();
}
