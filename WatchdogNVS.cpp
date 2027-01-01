#include "WatchdogWeb.h"

// ============================================================
// CARGAR CONFIGURACIÓN GLOBAL DESDE NVS
// ============================================================
void cargarConfigNVS() {
  prefs.begin(NVS_NAMESPACE, true); // solo lectura
  cfgSSID      = prefs.getString("ssid",      DEF_SSID);
  cfgPass      = prefs.getString("pass",      DEF_PASS);
  cfgWebPass   = prefs.getString("webpass",   DEF_WEBPASS);
  ipPuesta     = prefs.isKey("ip");
  cfgIP        = prefs.getString("ip",        DEF_IP);
  cfgGW        = prefs.getString("gw",        DEF_GW);
  cfgSN        = prefs.getString("sn",        DEF_SN);
  cfgDNS       = prefs.getString("dns",       DEF_DNS);
  cfgIntervalo = constrain(prefs.getInt("intervalo", DEF_INTERVALO), 5, 300);
  cfgTgToken   = prefs.getString("tgtoken", "");
  cfgTgChat    = prefs.getString("tgchat", "");
  cfgTgActivo  = prefs.getBool("tgon", false);
  cfgTgMando   = prefs.getBool("tgmando", false);
  prefs.end();

  Serial.println("✅ Config global NVS: SSID=" + cfgSSID + " IP=" + cfgIP);
}

// ============================================================
// GUARDAR CONFIGURACIÓN GLOBAL EN NVS
// ============================================================
void guardarConfigNVS() {
  if (!prefs.begin(NVS_NAMESPACE, false)) {
    Serial.println("❌ NVS: no se pudo abrir namespace para escritura");
    return;
  }
  bool ok = true;
  ok &= prefs.putString("ssid",      cfgSSID)      > 0;
  prefs.putString("pass", cfgPass);   // puede estar vacía (red abierta)
  prefs.putString("tgtoken", cfgTgToken);
  prefs.putString("tgchat", cfgTgChat);
  prefs.putBool("tgon", cfgTgActivo);
  prefs.putBool("tgmando", cfgTgMando);
  ok &= prefs.putString("webpass",   cfgWebPass)    > 0;
  ok &= prefs.putString("ip",        cfgIP)         > 0;
  ok &= prefs.putString("gw",        cfgGW)         > 0;
  ok &= prefs.putString("sn",        cfgSN)         > 0;
  ok &= prefs.putString("dns",       cfgDNS)        > 0;
  ok &= prefs.putInt("intervalo",    cfgIntervalo)  > 0;
  prefs.end();

  if (ok) Serial.println("✅ Config global guardada en NVS");
  else    Serial.println("⚠️ NVS: alguna clave no se pudo guardar (NVS lleno?)");
}

// ============================================================
// GUARDAR UN DISPOSITIVO — UNA SOLA CLAVE POR DISPOSITIVO
// Formato: "nombre|ip|mac|numBoton|estadoESP|codigoRF|usarESP|usarRF|activo|maxFallos|tApagado|tGracia"
// v2.0 añade al final "|codigoRFon|tipo|puerto" y v3.4 "|siempre" (lo guardado con versiones anteriores sigue valiendo)
// Los huecos vacíos no se guardan (la memoria NVS es pequeña). Devuelve false si no ha cabido.
// ============================================================
bool guardarDispositivoNVS(int idx) {
  if (idx < 0 || idx >= MAX_DISPOSITIVOS) return false;

  // Serializar todo el dispositivo en un string delimitado por |
  String data = dispositivos[idx].nombre                              + "|";
  data +=       dispositivos[idx].ip                                  + "|";
  data +=       macToString(dispositivos[idx].mac)                    + "|";
  data +=       String(dispositivos[idx].numBoton)                    + "|";
  data +=       String(dispositivos[idx].estadoESP  ? "1" : "0")     + "|";
  data +=       String(dispositivos[idx].codigoRF)                   + "|";
  data +=       String(dispositivos[idx].usarESPNOW ? "1" : "0")     + "|";
  data +=       String(dispositivos[idx].usarRF     ? "1" : "0")     + "|";
  data +=       String(dispositivos[idx].activo     ? "1" : "0")     + "|";
  data +=       String(dispositivos[idx].maxFallos)                  + "|";
  data +=       String(dispositivos[idx].tApagado)                   + "|";
  data +=       String(dispositivos[idx].tGracia)                    + "|";
  data +=       String(dispositivos[idx].codigoRFon)                 + "|";
  data +=       String(dispositivos[idx].tipo)                       + "|";
  data +=       String(dispositivos[idx].puerto)                     + "|";
  data +=       String(dispositivos[idx].siempre    ? "1" : "0");

  String key = "dev" + String(idx); // clave: dev0, dev1 ... dev49

  if (!prefs.begin(NVS_NAMESPACE, false)) {
    Serial.printf("❌ NVS: no se pudo abrir para dispositivo %d\n", idx);
    return false;
  }
  bool ok = true;
  if (dispositivos[idx].nombre.length() == 0 && dispositivos[idx].ip.length() == 0) {
    if (prefs.isKey(key.c_str())) ok = prefs.remove(key.c_str());
    prefs.end();
    return ok;
  }
  ok = prefs.putString(key.c_str(), data) > 0;
  prefs.end();

  if (ok) Serial.printf("✅ Dispositivo %d guardado en NVS (%d bytes)\n", idx, data.length());
  else    Serial.printf("⚠️ NVS: dispositivo %d no se pudo guardar\n", idx);
  return ok;
}

// ============================================================
// GUARDAR UNA RED WIFI (slot 0-4) Y LA RED PREFERIDA
// ============================================================
void guardarRedWiFiNVS(int slot) {
  if (slot < 0 || slot >= WIFI_MAX_SLOTS) return;
  if (!prefs.begin(NVS_NAMESPACE, false)) return;
  prefs.putString(("wssid" + String(slot)).c_str(), wifiSSIDs[slot]);
  prefs.putString(("wpass" + String(slot)).c_str(), wifiPasses[slot]);
  prefs.end();
}

void guardarWiFiPrefNVS() {
  if (!prefs.begin(NVS_NAMESPACE, false)) return;
  prefs.putInt("wifiPref", wifiPref);
  prefs.end();
}

// ============================================================
// CARGAR UN DISPOSITIVO INDIVIDUAL DESDE NVS
// ============================================================
void cargarDispositivoNVS(int idx) {
  if (idx < 0 || idx >= MAX_DISPOSITIVOS) return;

  String key = "dev" + String(idx);

  prefs.begin(NVS_NAMESPACE, true);
  String data = prefs.getString(key.c_str(), "");
  prefs.end();

  if (data.length() == 0) return; // sin datos guardados — mantener defaults

  // Deserializar — separar por |
  String campos[16];
  int campo = 0;
  int start = 0;
  for (int i = 0; i <= (int)data.length() && campo < 16; i++) {
    if (i == (int)data.length() || data[i] == '|') {
      campos[campo++] = data.substring(start, i);
      start = i + 1;
    }
  }

  if (campo < 12) {
    Serial.printf("⚠️ Dispositivo %d: datos incompletos en NVS (%d campos)\n", idx, campo);
    return;
  }

  dispositivos[idx].nombre    = campos[0];
  dispositivos[idx].ip        = campos[1];
  if (campos[2].length() > 0) stringToMac(campos[2], dispositivos[idx].mac);
  dispositivos[idx].numBoton  = (uint8_t)constrain((int)campos[3].toInt(), 1, MAX_BOTON);
  dispositivos[idx].estadoESP = (campos[4] == "1");
  dispositivos[idx].codigoRF  = (uint32_t)campos[5].toInt();
  dispositivos[idx].usarESPNOW= (campos[6] == "1");
  dispositivos[idx].usarRF    = (campos[7] == "1");
  dispositivos[idx].activo    = (campos[8] == "1");
  dispositivos[idx].maxFallos = (uint8_t) constrain((int)campos[9].toInt(),  1, MAX_FALLOS_LIM);
  dispositivos[idx].tApagado  = (uint8_t) constrain((int)campos[10].toInt(), 1, MAX_T_APAGADO);
  dispositivos[idx].tGracia   = (uint16_t)constrain((int)campos[11].toInt(), MIN_T_GRACIA, MAX_T_GRACIA);
  // Huecos vacíos: con los valores de fábrica de ahora (antes el relé salía en OFF)
  if (dispositivos[idx].nombre.length() == 0 && dispositivos[idx].ip.length() == 0) {
    dispositivos[idx].estadoESP = true;
    dispositivos[idx].tGracia   = DEF_T_GRACIA;
  }
  if (campo >= 15) {   // campos nuevos de la v2.0
    dispositivos[idx].codigoRFon = (uint32_t)campos[12].toInt();
    dispositivos[idx].tipo       = (uint8_t) constrain((int)campos[13].toInt(), 0, 3);
    dispositivos[idx].puerto     = (uint16_t)constrain((int)campos[14].toInt(), 1, 65535);
  }
  dispositivos[idx].siempre = campo >= 16 && campos[15] == "1";
}

// ============================================================
// APARATOS APAGADOS AHORA MISMO Y CONTADORES
// Si se va la luz (o se graba el programa) justo mientras un aparato está
// apagado, al volver el Watchdog lo sabe y le devuelve la corriente.
// Usan su propio Preferences porque se llaman desde la tarea de vigilancia.
// ============================================================
static_assert(MAX_DISPOSITIVOS <= 64, "los pendientes se guardan en 64 bits");
void guardarPendientesNVS() {
  uint64_t m = 0, r = 0;
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    if (!esperandoReencender[i]) continue;
    m |= 1ULL << i;
    if (rfUsada[i]) r |= 1ULL << i;
  }
  Preferences p;
  if (!p.begin("wdestado", false)) return;
  p.putBytes("pend64", &m, sizeof(m));
  p.putBytes("pendrf64", &r, sizeof(r));
  p.end();
}

void guardarContadoresNVS() {
  Preferences p;
  if (!p.begin("wdestado", false)) return;
  p.putBytes("tot", reiniciosTotales, sizeof(reiniciosTotales));
  p.putBytes("fecha", fechaReinicio, sizeof(fechaReinicio));
  p.end();
}

// ============================================================
// ORDEN EN QUE SE ENSEÑAN LOS APARATOS (lo coloca el usuario en 📡 Aparatos)
// ============================================================
// Hasta la v3.0 cabían 50 aparatos y los títulos eran los números 50-61: ahora van más atrás
String ordenAlDia(const String& lista) {
  int n = 1;
  for (unsigned i = 0; i < lista.length(); i++) n += lista[i] == ',';
  if (n != 50 + MAX_GRUPOS) return lista;
  String t;
  for (int ini = 0; ini < (int)lista.length();) {
    int fin = lista.indexOf(',', ini);
    if (fin < 0) fin = lista.length();
    int v = lista.substring(ini, fin).toInt();
    t += (t.length() ? "," : "") + String(v >= 50 ? v - 50 + MAX_DISPOSITIVOS : v);
    ini = fin + 1;
  }
  return t;
}

// Acepta solo números de hueco válidos y sin repetir; los que falten van al final
bool ponerOrden(const String& lista) {
  bool visto[MAX_ORDEN] = {};
  uint8_t nuevo[MAX_ORDEN];
  int n = 0, ini = 0;
  while (ini < (int)lista.length()) {
    int fin = lista.indexOf(',', ini);
    if (fin < 0) fin = lista.length();
    String t = lista.substring(ini, fin);
    ini = fin + 1;
    int v = t.toInt();
    if (t.length() == 0 || !isdigit((unsigned char)t[0]) || v >= MAX_ORDEN || visto[v]) return false;
    visto[v] = true;
    nuevo[n++] = v;
  }
  if (n == 0) return false;
  for (int i = 0; i < MAX_ORDEN; i++) if (!visto[i]) nuevo[n++] = i;
  memcpy(ordenVista, nuevo, sizeof(ordenVista));
  return true;
}

String ordenTexto() {
  String t;
  for (int i = 0; i < MAX_ORDEN; i++) t += (i ? "," : "") + String(ordenVista[i]);
  return t;
}

// Títulos de los grupos: "Cámaras|Tableros||..." (el hueco vacío no se usa)
void ponerTitulos(const String& lista) {
  int g = 0, ini = 0;
  for (; g < MAX_GRUPOS && ini <= (int)lista.length(); g++) {
    int fin = lista.indexOf('|', ini);
    if (fin < 0) fin = lista.length();
    tituloGrupo[g] = limpiarTexto(lista.substring(ini, fin));
    if (tituloGrupo[g].length() > 72) tituloGrupo[g] = "Grupo";
    ini = fin + 1;
  }
  for (; g < MAX_GRUPOS; g++) tituloGrupo[g] = "";
}

// ── 🏷️ Los títulos, desde el Panel ───────────────────────────
static int sitioDe(int v) { int k = 0; while (k < MAX_ORDEN - 1 && ordenVista[k] != v) k++; return k; }
static bool esTitulo(int k) { return ordenVista[k] >= MAX_DISPOSITIVOS && tituloGrupo[ordenVista[k] - MAX_DISPOSITIVOS].length(); }

// Pasa los sitios [a, b) a que empiecen donde ahora está «pon»
static void moverTramo(int a, int b, int pon) {
  uint8_t t[MAX_ORDEN];
  int n = 0;
  for (int k = 0; k <= MAX_ORDEN; k++) {
    if (k == pon) for (int q = a; q < b; q++) t[n++] = ordenVista[q];
    if (k < MAX_ORDEN && (k < a || k >= b)) t[n++] = ordenVista[k];
  }
  memcpy(ordenVista, t, sizeof(ordenVista));
}

static int finDeGrupo(int k) { for (k++; k < MAX_ORDEN && !esTitulo(k); k++); return k; }

// que: nuevo (titulo), nombre (g, titulo), quitar (g), mueve (g, v = -1 sube, 1 baja), mete (el aparato v en g; -1 = sin grupo)
String cambiarGrupo(const String& que, int g, int v, String titulo, int* cual) {
  titulo = limpiarTexto(titulo);
  titulo.replace("|", " ");
  titulo.trim();
  if (que == "nuevo" || que == "nombre") {
    if (titulo.length() == 0) return "Escribe un título";
    if (titulo.length() > 72) return "Ese título es demasiado largo";
  }
  if (que == "nuevo") {
    for (g = 0; g < MAX_GRUPOS && tituloGrupo[g].length(); g++);
    if (g == MAX_GRUPOS) return "Ya tienes " + String(MAX_GRUPOS) + " títulos, que es el máximo. Quita alguno";
    tituloGrupo[g] = titulo;
    int k = sitioDe(MAX_DISPOSITIVOS + g);
    moverTramo(k, k + 1, MAX_ORDEN);               // al final: así no se queda con los aparatos de otro
  } else if (que == "mete" && g < 0) {
    int k = sitioDe(v), p = 0;
    while (p < MAX_ORDEN && !esTitulo(p)) p++;
    moverTramo(k, k + 1, p);
  } else {
    if (g < 0 || g >= MAX_GRUPOS || tituloGrupo[g].length() == 0) return "Ese título ya no está: recarga la página";
    int k = sitioDe(MAX_DISPOSITIVOS + g), f = finDeGrupo(k);
    if (que == "nombre") tituloGrupo[g] = titulo;
    else if (que == "quitar") tituloGrupo[g] = "";
    else if (que == "mete") { int a = sitioDe(v); moverTramo(a, a + 1, f); }
    else if (que == "mueve" && v > 0) { if (f < MAX_ORDEN) moverTramo(k, f, finDeGrupo(f)); }
    else if (que == "mueve") { int a = k - 1; while (a >= 0 && !esTitulo(a)) a--; if (a >= 0) moverTramo(k, f, a); }
    else return "Orden desconocida";
  }
  if (cual) *cual = g;
  return guardarOrdenNVS() ? "" : "No se ha podido guardar";
}

// ── 🔍 Comparar: los avisos que el usuario ha dicho que son a propósito ──
String aposta;                                   // "clave;clave;..."
bool ponerAposta(const String& t) {
  if (t.length() > MAX_APOSTA) return false;
  for (unsigned i = 0; i < t.length(); i++) if (!isalnum((unsigned char)t[i]) && !strchr("./*_;-", t[i])) return false;
  Preferences p;
  if (!p.begin("wdestado", false)) return false;
  bool ok = true;
  if (t.length()) ok = p.putString("aposta", t) == t.length();
  else if (p.isKey("aposta")) ok = p.remove("aposta");
  p.end();
  if (ok) aposta = t;
  return ok;
}

String titulosTexto() {
  int ult = -1;
  for (int g = 0; g < MAX_GRUPOS; g++) if (tituloGrupo[g].length()) ult = g;
  String t;
  for (int g = 0; g <= ult; g++) t += (g ? "|" : "") + tituloGrupo[g];
  return t;
}

bool guardarOrdenNVS() {
  Preferences p;
  if (!p.begin("wdestado", false)) return false;
  bool ok = p.putBytes("orden", ordenVista, sizeof(ordenVista)) > 0;
  ok &= p.putBool("porip", ordenPorIP) > 0;
  String t = titulosTexto();
  if (t.length()) ok &= p.putString("titulos", t) > 0;
  else if (p.isKey("titulos")) p.remove("titulos");
  p.end();
  return ok;
}

void cargarPendientesNVS() {
  Preferences p;
  if (!p.begin("wdestado", true)) return;   // la primera vez no existe
  uint64_t m = 0, r = 0;
  if (p.isKey("pend64")) { p.getBytes("pend64", &m, sizeof(m)); p.getBytes("pendrf64", &r, sizeof(r)); }
  else { m = p.getUInt("pend", 0); r = p.getUInt("pendrf", 0); }   // guardado por la v2.0 (16 aparatos)
  ordenPorIP = p.getBool("porip", false);
  if (p.isKey("titulos")) ponerTitulos(p.getString("titulos", ""));
  if (p.isKey("aposta")) aposta = p.getString("aposta", "");
  if (p.isKey("orden")) {
    uint8_t o[MAX_ORDEN];
    size_t c = p.getBytesLength("orden");
    if (c > 0 && c <= sizeof(o)) {
      p.getBytes("orden", o, c);
      String t;
      for (size_t i = 0; i < c; i++) t += (i ? "," : "") + String(o[i]);
      ponerOrden(ordenAlDia(t));
    }
  }
  // Lo guardado puede ser de cuando cabían menos aparatos: se lee lo que haya
  size_t n = p.isKey("tot") ? p.getBytesLength("tot") : 0;
  if (n > 0 && n <= sizeof(reiniciosTotales)) p.getBytes("tot", reiniciosTotales, n);
  n = p.isKey("fecha") ? p.getBytesLength("fecha") : 0;
  if (n > 0 && n <= sizeof(fechaReinicio)) p.getBytes("fecha", fechaReinicio, n);
  p.end();
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    if (!(m & (1ULL << i))) continue;
    esperandoReencender[i] = true;
    rfUsada[i]      = (r & (1ULL << i)) != 0;
    tiempoApagado[i] = millis();
    tApagadoReal[i]  = 3;                   // casi enseguida
    anadirLog(dispositivos[i].nombre, "⚡ Estaba apagado cuando el Watchdog se reinició: se le devuelve la corriente");
  }
}

// ============================================================
// MIGRACIÓN NVS — formato antiguo (11 claves) → nuevo (1 clave)
// Se llama al arrancar ANTES de cargarTodoNVS()
// Si encuentra claves antiguas las migra y las borra
// Si no encuentra claves antiguas no hace nada
// ============================================================
void migrarNVSsiNecesario() {
  prefs.begin(NVS_NAMESPACE, true); // solo lectura
  // Comprobamos si existe el formato antiguo buscando la clave "d0_nom"
  bool formatoAntiguo = prefs.isKey("d0_nom");
  prefs.end();

  if (!formatoAntiguo) {
    Serial.println("ℹ️ NVS: formato actual OK, no necesita migración");
    return;
  }

  Serial.println("🔄 NVS: detectado formato antiguo — iniciando migración...");

  // ── Leer y migrar cada dispositivo ───────────────────────
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    String pre = "d" + String(i) + "_";

    prefs.begin(NVS_NAMESPACE, true);
    // Solo migramos si existe la clave de nombre (mínimo indispensable)
    bool existe = prefs.isKey((pre + "nom").c_str());
    if (!existe) {
      prefs.end();
      continue;
    }

    // Leer con claves antiguas
    dispositivos[i].nombre    = prefs.getString((pre + "nom").c_str(), "");
    dispositivos[i].ip        = prefs.getString((pre + "ip").c_str(),  "");
    String macStr             = prefs.getString((pre + "mac").c_str(), "");
    dispositivos[i].numBoton  = prefs.getUChar((pre + "bot").c_str(),  1);
    dispositivos[i].estadoESP = prefs.getBool((pre + "estESP").c_str(),false);
    dispositivos[i].codigoRF  = prefs.getULong((pre + "rf").c_str(),  0);
    dispositivos[i].usarESPNOW= prefs.getBool((pre + "uESP").c_str(), false);
    dispositivos[i].usarRF    = prefs.getBool((pre + "uRF").c_str(),  false);
    dispositivos[i].activo    = prefs.getBool((pre + "act").c_str(),  false);
    dispositivos[i].maxFallos = prefs.getUChar((pre + "mFal").c_str(),DEF_MAX_FALLOS);
    dispositivos[i].tApagado  = prefs.getUChar((pre + "tAp").c_str(), DEF_T_APAGADO);
    dispositivos[i].tGracia   = prefs.getUChar((pre + "tGr").c_str(), DEF_T_GRACIA);
    if (macStr.length() > 0) stringToMac(macStr, dispositivos[i].mac);
    prefs.end();

    // Guardar en nuevo formato (1 clave)
    guardarDispositivoNVS(i);

    // Borrar claves antiguas
    prefs.begin(NVS_NAMESPACE, false);
    prefs.remove((pre + "nom").c_str());
    prefs.remove((pre + "ip").c_str());
    prefs.remove((pre + "mac").c_str());
    prefs.remove((pre + "bot").c_str());
    prefs.remove((pre + "estESP").c_str());
    prefs.remove((pre + "rf").c_str());
    prefs.remove((pre + "uESP").c_str());
    prefs.remove((pre + "uRF").c_str());
    prefs.remove((pre + "act").c_str());
    prefs.remove((pre + "mFal").c_str());
    prefs.remove((pre + "tAp").c_str());
    prefs.remove((pre + "tGr").c_str());
    prefs.end();

    Serial.printf("✅ Dispositivo %d migrado: %s\n", i, dispositivos[i].nombre.c_str());
  }

  Serial.println("✅ Migración NVS completada — formato nuevo activo");
}

// ============================================================
// CARGAR TODO DESDE NVS (config + dispositivos)
// ============================================================
void cargarTodoNVS() {
  cargarConfigNVS();
  for (int i = 0; i < MAX_DISPOSITIVOS; i++) {
    cargarDispositivoNVS(i);
  }
  Serial.println("✅ Todos los dispositivos cargados desde NVS");
}
