#include "WatchdogWeb.h"
#include <Preferences.h>
#include <esp_task_wdt.h>

// ============================================================
// 🩺 REVISIÓN MÉDICA Y PARTE DIARIO
// Las cámaras cuentan cómo están en /get_rssi (señal, memoria, cuánto llevan encendidas y
// por qué se reiniciaron). Se les pregunta cada 5 minutos, de una en una, después de la
// ronda normal. Solo se mira y se avisa: por esto NUNCA se corta la corriente.
// Las cuentas se cierran cada día a la hora del parte.
// ============================================================
#define CADA_REVISION_MS  300000UL
#define SENAL_MALA        -78       // dBm
#define MEMORIA_POCA_KB   25        // memoria interna libre
#define TROZO_POCO_KB     8         // el trozo libre más grande
#define SOLOS_AVISO       3         // reinicios por su cuenta en un día para avisar

struct __attribute__((packed)) CuentaDia {
  uint32_t quien;                   // de qué IP son (0 = vacío)
  uint16_t miradas, ok;
  uint8_t  reinicios;               // los que ha hecho el Watchdog
  uint8_t  solos, otros;            // se ha reiniciado solo por un problema / por otra cosa
  uint8_t  avisado;                 // bit 0 reinicios, 1 memoria, 2 señal
  int8_t   senalPeor;
  uint16_t memoriaPeor;             // KB (0 = no se sabe)
  int32_t  senalSuma;
  uint16_t senalN;
};

struct Ahora {                      // lo último que ha contado
  unsigned long mirado, arranque;   // arranque = cuándo se encendió, con nuestro reloj
  uint32_t encendido;               // segundos
  uint16_t memoria, trozo;          // KB (0 = no lo dice)
  int8_t   senal;
  uint8_t  malas[2];                // veces seguidas con poca memoria / mala señal
  bool     sabe, problema;          // problema: el último reinicio fue por un fallo
  char     motivo[80];
  char     version[16];
};

static CuentaDia hoy[MAX_DISPOSITIVOS], ayer[MAX_DISPOSITIVOS];
static Ahora*    datos[MAX_DISPOSITIVOS];        // solo se pide memoria para los que se vigilan
static Ahora     vacio;
static const size_t CAJA = 4 + MAX_DISPOSITIVOS * (1 + sizeof(CuentaDia));     // lo que ocupa al guardar
static uint32_t  noAntes = 0;                    // al cambiar la hora del parte, no mandarlo en ese momento
static uint32_t  hoyDesde = 0, ayerDesde = 0;    // hora de 1970
static bool      hayQueGuardar = false;
bool             parteActivo = false;
int              parteHora = 9 * 60;             // minutos del día

static uint32_t horaYa() { time_t t = time(nullptr); return t > 1700000000 ? (uint32_t)t : 0; }

static uint32_t huellaIP(const String& ip) {
  uint32_t h = 2166136261UL;
  for (size_t i = 0; i < ip.length(); i++) h = (h ^ (uint8_t)ip[i]) * 16777619UL;
  return h ? h : 1;
}

static Ahora& ahora(int i) {
  if (!datos[i]) datos[i] = (Ahora*)calloc(1, sizeof(Ahora));
  return datos[i] ? *datos[i] : vacio;
}

static CuentaDia& cuenta(int i) {
  uint32_t q = huellaIP(dispositivos[i].ip);
  if (hoy[i].quien != q) { hoy[i] = CuentaDia(); hoy[i].quien = q; ahora(i) = Ahora(); }
  return hoy[i];
}

static uint8_t  mas1(uint8_t n)   { return n < 255 ? n + 1 : n; }
static uint16_t mas1(uint16_t n)  { return n < 65535 ? n + 1 : n; }

// ── Desde la vigilancia ──────────────────────────────────────
void saludMirado(int i, bool bien) { CuentaDia& c = cuenta(i); c.miradas = mas1((uint16_t)c.miradas); if (bien) c.ok = mas1((uint16_t)c.ok); }
void saludReinicio(int i)          { CuentaDia& c = cuenta(i); c.reinicios = mas1((uint8_t)c.reinicios); hayQueGuardar = true; }

// ── Guardar: solo los aparatos que tienen algo apuntado ──────
static void guardarCuentas(const char* clave, const CuentaDia* c, uint32_t desde) {
  std::unique_ptr<uint8_t[]> caja(new (std::nothrow) uint8_t[CAJA]);
  uint8_t* b = caja.get();
  if (!b) return;
  size_t n = 4;
  memcpy(b, &desde, 4);
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) if (c[i].quien) { b[n++] = i; memcpy(b + n, &c[i], sizeof(CuentaDia)); n += sizeof(CuentaDia); }
  Preferences p;
  if (!p.begin("wdsalud", false)) return;
  p.putBytes(clave, b, n);
  p.end();
}

static void cargarCuentas(const char* clave, CuentaDia* c, uint32_t& desde) {
  std::unique_ptr<uint8_t[]> caja(new (std::nothrow) uint8_t[CAJA]);
  uint8_t* b = caja.get();
  memset(c, 0, sizeof(CuentaDia) * MAX_DISPOSITIVOS);
  desde = 0;
  if (!b) return;
  Preferences p;
  if (!p.begin("wdsalud", true)) return;
  size_t n = p.isKey(clave) ? p.getBytesLength(clave) : 0;
  if (n >= 4 && n <= CAJA && (n - 4) % (1 + sizeof(CuentaDia)) == 0) {
    p.getBytes(clave, b, n);
    memcpy(&desde, b, 4);
    for (size_t k = 4; k < n; k += 1 + sizeof(CuentaDia)) if (b[k] < MAX_DISPOSITIVOS) memcpy(&c[b[k]], b + k + 1, sizeof(CuentaDia));
  }
  p.end();
}

void cargarSalud() {
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) if (datos[i]) *datos[i] = Ahora();
  cargarCuentas("hoy", hoy, hoyDesde);
  cargarCuentas("ayer", ayer, ayerDesde);
  Preferences p;
  if (!p.begin("wdsalud", true)) return;
  parteActivo = p.getBool("parte", false);
  noAntes     = p.getULong("noantes", 0);
  parteHora   = constrain((int)p.getInt("hora", 9 * 60), 0, 1439);
  p.end();
}

String ponerParte(bool activo, int hora) {
  if (hora < 0 || hora > 1439) return "Esa hora no es válida";
  if (activo && (cfgTgToken.length() < 20 || cfgTgChat.length() < 3)) return "Primero pon el Telegram en ⚙️ Config (token y Chat ID)";
  if (hora != parteHora) noAntes = horaYa();
  parteActivo = activo;
  parteHora   = hora;
  Preferences p;
  if (!p.begin("wdsalud", false)) return "No se ha podido guardar";
  p.putBool("parte", activo);
  p.putInt("hora", hora);
  p.putULong("noantes", noAntes);
  p.end();
  return "";
}

// ── Lo que contesta la cámara ────────────────────────────────
static bool numero(const String& j, const char* clave, long& v) {
  int i = j.indexOf(String("\"") + clave + "\":");
  if (i < 0) return false;
  const char* p = j.c_str() + i + strlen(clave) + 3;
  char* fin;
  v = strtol(p, &fin, 10);
  return fin != p;
}

static void texto(const String& j, const char* clave, char* dst, size_t tam) {
  int i = j.indexOf(String("\"") + clave + "\":\"");
  if (i < 0) return;
  i += strlen(clave) + 4;
  int f = j.indexOf('"', i);
  if (f < 0) return;
  String t = limpiarTexto(j.substring(i, f));
  size_t n = min((size_t)t.length(), tam - 1);
  while (n && n < t.length() && ((uint8_t)t[n] & 0xC0) == 0x80) n--;   // sin partir una tilde
  memcpy(dst, t.c_str(), n);
  dst[n] = 0;
}

static int pide(const String& ip, uint16_t puerto, const char* ruta, String& r) {
  HTTPClient http;
  http.begin("http://" + ip + (puerto == 80 ? "" : ":" + String(puerto)) + ruta);
  http.setReuse(false);
  http.setConnectTimeout(1500);
  http.setTimeout(3000);
  int cod = http.GET();
  if (cod == 200 && http.getSize() < 2000) r = http.getString();
  http.end();
  return cod;
}

static void revisar(int i, const Dispositivo& d) {
  Ahora& a = ahora(i);
  CuentaDia& c = cuenta(i);
  bool primera = !a.mirado;
  a.mirado = millis() ? millis() : 1;               // nunca en el futuro: el tiempo pasado saldría enorme
  String r;
  long v;
  if (pide(d.ip, d.puerto, "/get_rssi", r) != 200 || !numero(r, "uptime_s", v) || v < 0) return;   // no es una cámara, o no ha contestado
  a.sabe = true;
  unsigned long seg = v, arranque = millis() - seg * 1000UL;
  // Si se encendió después de la última vez, es que se ha reiniciado (a los 49 días el reloj de la cámara vuelve a 0)
  bool nuevo = !primera && a.arranque && (long)(arranque - a.arranque) > 20000L && a.encendido < 4200000UL;
  a.arranque  = arranque | 1;
  a.encendido = seg;
  a.problema  = r.indexOf("\"reset_mal\":true") >= 0;
  a.motivo[0] = 0;
  texto(r, "reset", a.motivo, sizeof(a.motivo));
  a.memoria = numero(r, "heap_kb", v) ? constrain(v, 0L, 65535L) : 0;
  a.trozo   = numero(r, "bloque_kb", v) ? constrain(v, 0L, 65535L) : 0;
  a.senal   = numero(r, "rssi", v) && v < 0 ? constrain(v, -100L, -1L) : 0;

  if (primera || nuevo) {
    String w;
    if (pide(d.ip, d.puerto, "/version", w) == 200) texto(w, "version", a.version, sizeof(a.version));
  }
  if (nuevo) {
    // ¿Le hemos cortado la corriente nosotros (o alguien con un botón)? Entonces no es una avería
    bool nuestro = tiempoReinicio[i] && labs((long)(arranque - tiempoReinicio[i])) < 90000L;
    if (!nuestro) {
      if (a.problema) c.solos = mas1((uint8_t)c.solos); else c.otros = mas1((uint8_t)c.otros);
      hayQueGuardar = true;
      anadirLog(d.nombre, (a.problema ? "🩺 Se ha reiniciado por su cuenta: " : "🩺 Se ha vuelto a encender: ") + String(a.motivo[0] ? a.motivo : "no dice por qué"));
      if (c.solos >= SOLOS_AVISO && !(c.avisado & 1)) {
        c.avisado |= 1;
        avisar("🩺 " + d.nombre + " se ha reiniciado por su cuenta " + String(c.solos) + " veces hoy. La última: " + String(a.motivo));
      }
    }
  }
  if (a.senal) {
    if (!c.senalN || a.senal < c.senalPeor) c.senalPeor = a.senal;
    if (c.senalN < 65535) { c.senalSuma += a.senal; c.senalN++; }
  }
  if (a.memoria && (!c.memoriaPeor || a.memoria < c.memoriaPeor)) c.memoriaPeor = a.memoria;

  // Tres veces seguidas (un cuarto de hora) antes de avisar, y una vez al día
  bool poca = (a.memoria && a.memoria < MEMORIA_POCA_KB) || (a.trozo && a.trozo < TROZO_POCO_KB), mala = a.senal && a.senal <= SENAL_MALA;
  a.malas[0] = poca ? min((int)a.malas[0] + 1, 9) : 0;
  a.malas[1] = mala ? min((int)a.malas[1] + 1, 9) : 0;
  if (a.malas[0] >= 3 && !(c.avisado & 2)) {
    c.avisado |= 2;
    anadirLog(d.nombre, "🩺 Le queda poca memoria: " + String(a.memoria) + " KB libres. Puede acabar colgándose");
    avisar("🩺 " + d.nombre + ": le queda poca memoria (" + String(a.memoria) + " KB). Puede acabar colgándose.");
  }
  if (a.malas[1] >= 3 && !(c.avisado & 4)) {
    c.avisado |= 4;
    anadirLog(d.nombre, "🩺 Le llega poca señal WiFi: " + String(a.senal) + " dBm");
    avisar("🩺 " + d.nombre + ": le llega poca señal WiFi (" + String(a.senal) + " dBm).");
  }
}

// Al acabar cada ronda de vigilancia: hasta 3 aparatos, los que hace más que no se miran
void atenderSalud() {
  for (int vez = 0; vez < 3; vez++) {
    int cual = -1;
    unsigned long mas = 0;
    for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
      const Dispositivo& d = dispositivos[i];
      if (!d.activo || d.tipo != TIPO_WEB || d.ip.length() == 0 || ultimoResultado[i] != R_VIVO || enGracia[i] || esperandoReencender[i] || apagadoAdrede[i]) continue;
      cuenta(i);                                                     // si ha cambiado de IP, empieza de cero
      unsigned long hace = ahora(i).mirado ? millis() - ahora(i).mirado : 0xFFFFFFFFUL;
      unsigned long cada = ahora(i).mirado && !ahora(i).sabe ? 3600000UL : CADA_REVISION_MS;   // al que no sabe contestar, una vez por hora
      if (hace >= cada && hace > mas) { mas = hace; cual = i; }
    }
    if (cual < 0 || otaEnCurso || WiFi.status() != WL_CONNECTED) return;
    xSemaphoreTake(watchdogMutex, portMAX_DELAY);
    Dispositivo d = dispositivos[cual];
    xSemaphoreGive(watchdogMutex);
    esp_task_wdt_reset();
    revisar(cual, d);
  }
}

// ── El parte ─────────────────────────────────────────────────
static String horaDe(uint32_t t, const char* como) {
  time_t x = t; struct tm tm; localtime_r(&x, &tm);
  char b[24]; strftime(b, sizeof(b), como, &tm);
  return b;
}

static String veces(int n) { return n == 1 ? "1 vez" : String(n) + " veces"; }

String parteTexto(bool deAyer) {
  const CuentaDia* cs = deAyer ? ayer : hoy;
  uint32_t desde = deAyer ? ayerDesde : hoyDesde, ya = horaYa();
  String malos;
  int bien = 0, sinMirar = 0;
  uint32_t m = 0, o = 0;
  for (int k = 0; k < MAX_ORDEN; k++) {
    int i = ordenVista[k];
    if (i >= MAX_DISPOSITIVOS) continue;
    const Dispositivo& d = dispositivos[i];
    if (d.ip.length() == 0 || (d.nombre.length() == 0 && !d.activo)) continue;
    if (!d.activo) { sinMirar++; continue; }
    const CuentaDia& c = cs[i];
    bool suyo = c.quien == huellaIP(d.ip);
    String t;
    auto y = [&](const String& x) { t += (t.length() ? ", " : "") + x; };
    if (apagadoAdrede[i]) y("apagado a propósito");
    else if (enPausa(i)) y("en pausa");
    else if (ultimoResultado[i] == R_MUERTO && fallosActuales[i] + reiniciosSeguidos[i] > 0) y("ahora mismo NO contesta");
    if (suyo) {
      int p = c.miradas ? (int)((uint32_t)c.ok * 100 / c.miradas) : 100;
      m += c.miradas; o += c.ok;
      if (c.reinicios) y("reiniciado por mí " + veces(c.reinicios) + (fechaReinicio[i] && fechaReinicio[i] >= desde ? " (la última, a las " + horaDe(fechaReinicio[i], "%H:%M") + ")" : String()));
      if (c.solos) y("se ha reiniciado por su cuenta " + veces(c.solos));
      if (c.miradas >= 20 && p < 97) y("ha contestado el " + String(p) + " % de las veces");
      if (c.avisado & 2) y("poca memoria (" + String(c.memoriaPeor) + " KB)");
      if (c.avisado & 4) y("poca señal WiFi (" + String(c.senalPeor) + " dBm)");
    }
    if (t.length()) malos += "\n• " + (d.nombre.length() ? d.nombre : d.ip) + ": " + t;
    else bien++;
  }
  String t = "🐕 Parte del Watchdog" + (ya ? ", " + horaDe(ya, "%d/%m %H:%M") : String());
  if (desde) t += "\nDesde el " + horaDe(desde, "%d/%m a las %H:%M") + ":";
  t += malos.length() ? "\n\n⚠️ Para mirar:" + malos : "\n\n✅ Todo bien, sin nada que mirar.";
  if (bien) t += "\n\n✅ Sin problemas: " + String(bien) + (bien == 1 ? " aparato" : " aparatos");
  if (m) t += "\n📈 Entre todos han contestado el " + String(o * 100.0 / m, 1) + " % de las veces";
  if (sinMirar) t += "\n👁️ Sin vigilar: " + String(sinMirar);
  t += "\n🐕 El Watchdog lleva encendido " + formatUptime(millis()) + ", con señal " + String(WiFi.RSSI()) + " dBm";
  t.replace(".0 %", " %");
  return t;
}

// En loop(): cerrar el día a la hora del parte y guardar cada hora
void saludTomar(uint32_t desde) {               // el de reserva empieza sus cuentas cuando toma el mando
  if (!desde) return;
  memset(hoy, 0, sizeof(hoy));
  hoyDesde = noAntes = desde;
}

void atenderParte() {
  static unsigned long ultimo = 0, guardado = 0;
  if (millis() - ultimo < 1000 || otaEnCurso || reservaCallada()) return;
  ultimo = millis();
  uint32_t ya = horaYa();
  if (!ya) return;
  if (!hoyDesde) { hoyDesde = ya; hayQueGuardar = true; }
  // El último cierre que tocaba: hoy a esa hora o, si aún no ha llegado, ayer
  time_t t = ya;
  struct tm tm;
  localtime_r(&t, &tm);
  tm.tm_sec = 0; tm.tm_min = parteHora % 60; tm.tm_hour = parteHora / 60; tm.tm_isdst = -1;
  time_t cierre = mktime(&tm);
  if (cierre > t) { tm.tm_mday--; tm.tm_isdst = -1; tm.tm_hour = parteHora / 60; tm.tm_min = parteHora % 60; cierre = mktime(&tm); }
  // Recién arrancado espera 3 minutos, para saber cómo está cada uno
  if ((uint32_t)cierre > max(hoyDesde, noAntes) && millis() > ESPERA_ARRANQUE_MS + 60000UL) {
    memcpy(ayer, hoy, sizeof(ayer));
    ayerDesde = hoyDesde;
    memset(hoy, 0, sizeof(hoy));
    hoyDesde = ya;
    guardarCuentas("ayer", ayer, ayerDesde);
    hayQueGuardar = true;
    if (parteActivo) avisarSiempre(parteTexto(true));
  }
  if ((hayQueGuardar && millis() - guardado > 60000UL) || millis() - guardado > 3600000UL) {
    guardado = millis();
    hayQueGuardar = false;
    guardarCuentas("hoy", hoy, hoyDesde);
  }
}

// ── Para la página 🩺 Salud y el panel ───────────────────────
// Qué le pasa, en pocas palabras ("" = nada que decir)
String saludAviso(int i) {
  const Ahora& a = datos[i] ? *datos[i] : vacio;
  const CuentaDia& c = hoy[i];
  if (c.quien != huellaIP(dispositivos[i].ip)) return "";
  String t;
  auto y = [&](const String& x) { t += (t.length() ? ", " : "") + x; };
  if (c.solos) y("se ha reiniciado por su cuenta " + veces(c.solos));
  if (a.malas[0] >= 3) y("poca memoria (" + String(a.memoria) + " KB)");
  if (a.malas[1] >= 3) y("poca señal WiFi (" + String(a.senal) + " dBm)");
  return t;
}

static String cuentaJSON(const CuentaDia& c) {
  return "[" + String(c.miradas) + "," + String(c.ok) + "," + String(c.reinicios) + "," + String(c.solos) + "," + String(c.otros) + "," +
         String(c.senalN ? (int)(c.senalSuma / c.senalN) : 0) + "," + String(c.senalPeor) + "," + String(c.memoriaPeor) + "]";
}

String saludJSON(int i) {
  const Dispositivo& d = dispositivos[i];
  const Ahora& a = datos[i] ? *datos[i] : vacio;
  uint32_t q = huellaIP(d.ip);
  String j = "{\"n\":\"" + jsonEscape(d.nombre.length() ? d.nombre : d.ip) + "\",\"ip\":\"" + jsonEscape(d.ip) + "\",\"r\":" + String(ultimoResultado[i]) + ",\"ms\":" + String(latenciaMs[i]);
  if (apagadoAdrede[i]) j += ",\"off\":true";
  if (hoy[i].quien == q) {
    j += ",\"hoy\":" + cuentaJSON(hoy[i]);
    if (a.sabe) j += ",\"a\":[" + String((millis() - a.mirado) / 1000) + "," + String(a.encendido) + "," + String(a.senal) + "," + String(a.memoria) + "," + String(a.trozo) + "],\"mal\":" + String(a.problema ? "true" : "false") +
                     ",\"por\":\"" + jsonEscape(a.motivo) + "\",\"v\":\"" + jsonEscape(a.version) + "\"";
  }
  if (ayer[i].quien == q) j += ",\"ayer\":" + cuentaJSON(ayer[i]);
  String av = saludAviso(i);
  if (av.length()) j += ",\"av\":\"" + jsonEscape(av) + "\"";
  return j + "}";
}

String saludDesde(bool deAyer) { uint32_t t = deAyer ? ayerDesde : hoyDesde; return t ? horaDe(t, "%d/%m %H:%M") : String(); }
