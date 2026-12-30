#include "Mini.h"
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <DNSServer.h>

// ============================================================
// 🌐 SU PÁGINA — cómo está, ajustes y poner una versión nueva
// ============================================================
static ESP8266WebServer server(80);
static DNSServer        dns;
static bool             otaMarca = false, otaMal = false;
static unsigned long    reiniciarEn = 0;

static const char PAGINA[] PROGMEM = R"html(<!DOCTYPE html><html lang="es"><head><meta charset="UTF-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Watchdog Mini</title><style>
*{box-sizing:border-box}body{margin:0 auto;max-width:640px;padding:12px;background:#0f172a;color:#e2e8f0;font:16px/1.45 system-ui,sans-serif}h1{color:#38bdf8;font-size:1.35rem;text-align:center}h2{color:#fbbf24;font-size:1.05rem;margin:0 0 8px}
.c{background:#1e293b;border:1px solid #334155;border-radius:12px;padding:14px;margin:12px 0}label{display:block;margin:10px 0 3px;color:#94a3b8;font-size:.9rem}input,select{width:100%;padding:11px;border-radius:8px;border:1px solid #475569;background:#0f172a;color:#e2e8f0;font-size:1rem}
button{padding:12px 16px;border:0;border-radius:8px;background:#0284c7;color:#fff;font-weight:700;font-size:1rem;margin-top:12px;cursor:pointer}.v{background:#15803d}#e{font-size:1.1rem;font-weight:700}.n{color:#94a3b8;font-size:.88rem}li{margin:5px 0}ul,ol{padding-left:20px;margin:6px 0}
#l li,#a li{list-style:none;overflow-wrap:anywhere}#l,#a{padding:0}#l span{color:#94a3b8}summary{cursor:pointer;font-weight:700;color:#fbbf24}#m{font-weight:700}</style></head><body><h1>🐕 Watchdog Mini <small>de reserva</small></h1>
<div class="c"><div id="e">Un momento...</div><div class="n" id="d"></div></div>
<div class="c" id="ca" hidden><h2>📡 Lo que vigilaría</h2><ul id="a"></ul></div>
<div class="c"><h2>⚙️ Ajustes</h2><form id="f"><label>Tu WiFi</label><select id="r"></select><input name="ssid" id="ssid" maxlength="32" placeholder="Nombre de la red" required>
<label>Contraseña del WiFi</label><input name="pass" type="password" maxlength="63" autocomplete="off" id="pass"><label>IP para este Mini (que no la use nadie)</label><input name="ip" id="ip" required><label>IP del router</label><input name="gw" id="gw" required>
<label>IP del Watchdog principal</label><input name="principal" id="principal" required><label>Contraseña del Watchdog principal (la de entrar en su página)</label><input name="clave" type="password" maxlength="64" autocomplete="off" id="clave">
<button class="v">💾 Guardar y reiniciar</button><p id="m"></p></form></div>
<div class="c"><h2>📋 Qué ha pasado</h2><ul id="l"></ul></div>
<details class="c"><summary>⬆️ Poner una versión nueva</summary><p class="n">Elige el fichero <b>watchdog_mini.ino.bin</b>.</p><form id="u"><input type="file" id="fi" accept=".bin" required><button>Actualizar</button><p id="um"></p></form></details>
<details class="c"><summary>📖 Ayuda</summary><ul><li>Copia solo la configuración del Watchdog grande. Aquí no hay que dar de alta nada.</li><li>Si el grande lleva <b>5 minutos</b> sin contestar, sigue él: vigila, reinicia, hace los horarios, las escenas con hora y las vacaciones, y te avisa por Telegram.</li><li>Cuando el grande vuelve, le devuelve el mando en 1 minuto.</li><li>No hace: órdenes por voz o por Telegram, infrarrojos, salud ni parte diario. La radiofrecuencia la pide a los tableros.</li><li>Ten <b>un solo Watchdog de reserva</b>: este o un ESP32, no los dos.</li><li><b>Para probarlo:</b> desenchufa el grande y espera algo más de 5 minutos.</li><li><b>La luz azul:</b> un destello cada 3 segundos, de reserva y bien. Parpadeo lento, tiene el mando. Parpadeo rápido, sin WiFi o sin ajustes.</li><li>Si no encuentra el WiFi crea la red <b>Watchdog-Mini</b> (clave <b>watchdog32</b>): conéctate y abre http://192.168.4.1.</li></ul></details>
<script>const $=i=>document.getElementById(i);let ya=false;
async function ve(){try{const j=await(await fetch('/estado')).json();$('e').textContent=j.e;$('d').textContent=(j.ip?'IP '+j.ip+' · '+j.red+' ('+j.db+' dBm) · canal '+j.canal+' · ':'')+'memoria '+j.mem+' KB · encendido '+j.up+' · '+j.v+(j.tg?' · Telegram: '+j.tg:'');
$('ca').hidden=!j.a.length;$('a').replaceChildren(...j.a.map(x=>{const l=document.createElement('li');l.textContent=x[0]+' ('+x[1]+')'+(j.mando?': '+x[2]:'');return l}));$('l').replaceChildren(...j.l.map(x=>{const l=document.createElement('li'),s=document.createElement('span');s.textContent=x[0]+' ';l.append(s,x[1]);return l}));
if(!ya){ya=true;for(const k of['ssid','ip','gw','principal'])$(k).value=j.c[k];if(j.c.puesta){$('pass').placeholder=$('clave').placeholder='(sin cambios)'}else redes()}}catch(e){$('e').textContent='Sin conexión con el Mini'}}
async function redes(){$('r').replaceChildren(new Option('Buscando redes...',''));for(let n=0;n<12;n++){const j=await(await fetch('/redes')).json().catch(()=>null);if(Array.isArray(j)){$('r').replaceChildren(new Option(j.length?'Elige tu red (o escríbela debajo)':'No veo ninguna: escríbela debajo',''),...j.map(x=>new Option(x[0]+' ('+x[1]+' dBm)',x[0])));return}await new Promise(r=>setTimeout(r,1500))}}
$('r').replaceChildren(new Option('Buscar redes...',''));$('r').onfocus=()=>{if($('r').options.length<2)redes()};$('r').onchange=()=>{if($('r').value)$('ssid').value=$('r').value};
$('f').onsubmit=async e=>{e.preventDefault();$('m').textContent='Guardando...';try{const r=await fetch('/guardar',{method:'POST',body:new URLSearchParams(new FormData($('f')))});$('m').textContent=await r.text()}catch(e){$('m').textContent='No contesta. Prueba otra vez'}};
$('u').onsubmit=e=>{e.preventDefault();const x=new XMLHttpRequest(),d=new FormData();d.append('f',$('fi').files[0]);x.upload.onprogress=p=>$('um').textContent='Subiendo... '+Math.round(p.loaded/p.total*100)+' %';x.onload=()=>$('um').textContent=x.responseText;x.onerror=()=>$('um').textContent='Se ha cortado. Prueba otra vez';x.open('POST','/update');x.send(d)};
ve();setInterval(ve,4000)</script></body></html>)html";

String jsonEscape(const String& s) {
  String r;
  r.reserve(s.length() + 8);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') { r += '\\'; r += c; }
    else if (c == '\n') r += "\\n";
    else if ((uint8_t)c >= 0x20) r += c;
  }
  return r;
}

// Se entra con la misma contraseña que en el principal. Recién grabado todavía no hay ninguna
static bool permiso() {
  if (cfg.clave.length() && !server.authenticate("admin", cfg.clave.c_str())) { server.requestAuthentication(); return false; }
  return true;
}
static bool propia() {                                           // que no lo mande otra página abierta en el navegador
  String o = server.header("Origin");
  return !o.length() || o == "http://" + server.hostHeader();
}

static String hace(unsigned long s) {
  char t[32];
  if (s >= 86400) snprintf(t, sizeof(t), "%lu d %lu h", s / 86400, s % 86400 / 3600);
  else snprintf(t, sizeof(t), "%lu h %lu min", s / 3600, s % 3600 / 60);
  return t;
}

static void estado() {
  if (!permiso()) return;
  bool red = hwRed();
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "application/json", "");
  String j = T("{\"e\":\"") + jsonEscape(!cfg.principal.length() || !cfg.clave.length() ? (T("👋 Rellena los ajustes de abajo")) : estadoReserva) + T("\",\"mando\":") + (mando ? "true" : "false") +
             T(",\"ip\":\"") + (red ? hwMiIP() : String()) + T("\",\"red\":\"") + jsonEscape(WiFi.SSID()) + T("\",\"db\":") + String(WiFi.RSSI()) + T(",\"canal\":") + String(WiFi.channel()) +
             T(",\"mem\":") + String(ESP.getFreeHeap() / 1024) + T(",\"up\":\"") + hace(millis() / 1000) + "\",\"v\":\"" VERSION_MINI + (versionPrin.length() ? T(" (principal ") + jsonEscape(versionPrin) + ")" : String()) +
             T("\",\"tg\":\"") + jsonEscape(fallosTelegram) + T("\",\"c\":{\"ssid\":\"") + jsonEscape(cfg.ssid) + T("\",\"ip\":\"") + cfg.ip + T("\",\"gw\":\"") + cfg.gw + T("\",\"principal\":\"") + cfg.principal + T("\",\"puesta\":") + (cfg.clave.length() ? "true" : "false") + T("},\"a\":[");
  bool primero = true;
  for (const Aparato& a : aparatos) if (a.activo) {
    j += String(primero ? "" : ",") + "[\"" + jsonEscape(a.nombre) + "\",\"" + jsonEscape(a.ip) + "\",\"" + comoEsta(a) + "\"]";
    primero = false;
    if (j.length() > 900) { server.sendContent(j); j = ""; }
  }
  j += T("],\"l\":[");
  for (size_t i = registro.size(); i-- > 0;) {
    const Apunte& r = registro[i];
    char h[24];
    if (r.hora) { time_t t = r.hora; struct tm tm; localtime_r(&t, &tm); strftime(h, sizeof(h), "%d/%m %H:%M", &tm); }
    else snprintf(h, sizeof(h), "+%lu min", r.ms / 60000UL);
    j += String("[\"") + h + "\",\"" + jsonEscape(r.texto) + "\"]" + (i ? "," : "");
    if (j.length() > 900) { server.sendContent(j); j = ""; }
  }
  server.sendContent(j + "]}");
  server.sendContent("");
}

static void guardar() {
  if (!permiso()) return;
  if (!propia()) { server.send(403, "text/plain", "No"); return; }
  auto v = [](const char* k) { String s = server.arg(k); return s; };
  Config n = cfg;
  IPAddress a, b, c;
  n.ssid = v("ssid"); n.ip = v("ip"); n.gw = v("gw"); n.principal = v("principal");
  n.ip.trim(); n.gw.trim(); n.principal.trim();
  if (v("pass").length() || n.ssid != cfg.ssid) n.pass = v("pass");
  if (v("clave").length()) n.clave = v("clave");
  String mal;
  if (!n.ssid.length() || n.ssid.length() > 32) mal = T("Falta el nombre de tu WiFi");
  else if (n.pass.length() && n.pass.length() < 8) mal = T("La contraseña del WiFi tiene al menos 8 letras");
  else if (!a.fromString(n.ip) || !b.fromString(n.gw) || !c.fromString(n.principal)) mal = T("Mira las IP: alguna no está bien escrita");
  else if (n.ip == n.principal || n.ip == n.gw) mal = T("La IP de este Mini tiene que ser distinta de la del principal y la del router");
  else if (a[0] != b[0] || a[1] != b[1] || a[2] != b[2]) mal = T("La IP de este Mini tiene que empezar igual que la del router");
  else if (!n.clave.length()) mal = T("Falta la contraseña del Watchdog principal");
  if (mal.length()) { server.send(400, "text/plain", T("⚠️ ") + mal); return; }
  if (n.principal != cfg.principal) n.huella = 0;
  Config antes = cfg;
  cfg = n;
  if (!guardarConfig()) { cfg = antes; server.send(500, "text/plain", T("⚠️ No se ha podido guardar. ¿Has elegido la memoria «4MB (FS:2MB OTA:~1019KB)» al grabar?")); return; }
  server.send(200, "text/plain", T("✅ Guardado. Me reinicio. Conecta el móvil a tu WiFi de siempre y entra en http://") + cfg.ip + T(" (usuario admin y la contraseña del principal)"));
  reiniciarEn = ahoraMs();
}

// Buscar redes sin parar lo demás: la página pregunta hasta que están
static void buscar() {
  if (!permiso()) return;
  int n = WiFi.scanComplete();
  if (n < 0) {
    if (mando) { server.send(200, "application/json", "[]"); return; }     // mientras manda no se cambia de canal
    if (n != WIFI_SCAN_RUNNING) WiFi.scanNetworks(true);
    server.send(202, "application/json", "{}");
    return;
  }
  String j = "[";
  for (int i = 0; i < n && i < 20; i++) {
    bool ya = !WiFi.SSID(i).length();
    for (int k = 0; k < i; k++) ya |= WiFi.SSID(k) == WiFi.SSID(i);
    if (!ya) j += String(j.length() > 1 ? "," : "") + "[\"" + jsonEscape(WiFi.SSID(i)) + "\"," + String(WiFi.RSSI(i)) + "]";
  }
  WiFi.scanDelete();
  server.send(200, "application/json", j + "]");
}

// Solo admite el programa de este Mini: lleva dentro una marca
static bool otaDeja = false;
static void otaTrozo() {
  static const char MARCA[] = MARCA_MINI;
  static size_t va = 0;
  HTTPUpload& u = server.upload();
  if (u.status == UPLOAD_FILE_START) {
    va = 0; otaMarca = otaMal = false;
    otaDeja = propia() && (!cfg.clave.length() || server.authenticate("admin", cfg.clave.c_str()));
    if (!otaDeja) return;
    for (const Aparato& a : aparatos) if (a.esperando) otaMal = true;
    if (!otaMal && !Update.begin((ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000)) otaMal = true;
  } else if (!otaDeja || otaMal) return;
  else if (u.status == UPLOAD_FILE_WRITE) {
    for (size_t i = 0; i < u.currentSize && !otaMarca; i++) {
      char c = u.buf[i];
      if (c == MARCA[va]) { if (!MARCA[++va]) otaMarca = true; }
      else va = c == MARCA[0] ? (va == 2 && c == '@' ? 2 : 1) : 0;
    }
    if (Update.write(u.buf, u.currentSize) != u.currentSize) otaMal = true;
  } else if (u.status == UPLOAD_FILE_END) {
    if (!otaMarca || !Update.end(true)) { Update.end(false); otaMal = true; }
  } else { Update.end(false); otaMal = true; }
}
static void otaFin() {
  if (!permiso()) return;
  if (!otaDeja) { server.send(403, "text/plain", "No"); return; }
  if (otaMal || !otaMarca) { server.send(400, "text/plain", otaMarca ? T("❌ No se ha podido grabar. Prueba otra vez") : T("❌ Ese fichero no es del Watchdog Mini. Es watchdog_mini.ino.bin")); return; }
  server.send(200, "text/plain", T("✅ Hecho. Me reinicio: recarga la página en medio minuto"));
  reiniciarEn = ahoraMs();
}

void iniciarWeb() {
  server.on("/", HTTP_GET, []() { if (permiso()) server.send_P(200, "text/html; charset=utf-8", PAGINA); });
  server.on("/estado", HTTP_GET, estado);
  server.on("/status", HTTP_GET, []() { server.send(200, "text/plain", "ok"); });      // para que lo pueda vigilar otro
  server.on("/redes", HTTP_GET, buscar);
  server.on("/guardar", HTTP_POST, guardar);
  server.on("/update", HTTP_POST, otaFin, otaTrozo);
  server.onNotFound([]() {
    if (!enRescate) { server.send(404, "text/plain", T("No existe")); return; }
    server.sendHeader("Location", T("http://192.168.4.1/"));        // el móvil abre solo la página
    server.send(302, "text/plain", "");
  });
  server.collectHeaders("Origin");
  server.begin();
}

void atenderWeb() {
  static bool dentro = false, conDns = false;
  if (dentro) return;
  dentro = true;
  if (enRescate != conDns) { conDns = enRescate; if (conDns) dns.start(53, "*", IPAddress(192, 168, 4, 1)); else dns.stop(); }
  if (conDns) dns.processNextRequest();
  server.handleClient();
  dentro = false;
  if (reiniciarEn && millis() - reiniciarEn > 1500) {
    for (const Aparato& a : aparatos) if (a.esperando) return;    // primero, devolver la corriente
    ESP.restart();
  }
}
