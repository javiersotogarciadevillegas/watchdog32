#include "Mini.h"
#include <LittleFS.h>

// ============================================================
// 🐕🐕 LA RESERVA y LA VIGILANCIA
// Es lo mismo que hace el Watchdog grande (WatchdogReserva.cpp y WatchdogPing.cpp), con las
// mismas decisiones (WatchdogDecision.h). Aquí va todo seguido: el ESP8266 solo tiene un núcleo.
// ============================================================
bool   mando = false;
String estadoReserva = "", versionPrin;

static String        adredeDe, pausasDe;
static long          pausaTodoDe = 0;
static unsigned long pausaTodoDesde = 0, pausaTodoMs = 0;
static unsigned long ultima = 0, falta = 0, contactoMs = 0, tCambio = 0, ultimoSinRed = 0, tMando = 0;
static uint32_t      contactoHora = 0, vista = 0;
static int           seguidas = 0, cambios = 0;
static bool          pedirMando = false;
static EstadoRed     estadoRed = RED_BIEN;
static bool          routerAntes = false, hayCaida = false, porCantidad = false;
static unsigned long inicioCaida = 0;

static String valorDe(const String& j, const char* clave) {
  int p = j.indexOf("\"" + String(clave) + "\":");
  if (p < 0) return "";
  p += strlen(clave) + 3;
  if (j[p] == '"') { int f = j.indexOf('"', p + 1); return f < 0 ? String() : j.substring(p + 1, f); }
  int f = p;
  while (f < (int)j.length() && (isdigit(j[f]) || j[f] == '-')) f++;
  return j.substring(p, f);
}

static bool routerVivo() {
  String gw = hwPuerta();
  return hwPing(gw, 3) || hwPuerto(gw, 80, 1500) || hwPuerto(gw, 53, 1500);
}

bool todoEnPausa() { return pausaTodoMs && millis() - pausaTodoDesde < pausaTodoMs; }
bool enPausa(const Aparato& a) { return todoEnPausa() || a.pausaMs == PAUSA_SIN_FIN || (a.pausaMs && millis() - a.pausaDesde < a.pausaMs); }

// ── Preguntar y copiar ───────────────────────────────────────
void preguntarAlPrincipal() {
  if (!cfg.principal.length() || (ultima && millis() - ultima < CADA_PREGUNTA_MS)) return;
  if (!hwRed()) { falta = 0; seguidas = 0; estadoReserva = T("estoy sin WiFi"); return; }
  ultima = ahoraMs();
  String r;
  int cod = hwPide(cfg.principal, T("/api/reserva?ip=") + hwMiIP(), cfg.clave, &r, 2500, 6000);
  if (cod <= 0) {
    seguidas = 0;
    if (!mando) estadoReserva = T("❌ el principal no contesta");
    if (!routerVivo()) { falta = 0; if (!mando) estadoReserva = T("no contesta ni el router: parece la red"); return; }
    if (!falta) falta = ahoraMs();
    if (!mando && cfg.huella && millis() - falta >= SIN_CONTESTAR_MS) pedirMando = true;
    return;
  }
  falta = 0;
  pedirMando = false;
  if (seguidas < 10000) seguidas++;
  contactoMs   = ahoraMs();
  contactoHora = horaYa();
  if (cod != 200) {
    estadoReserva = cod == 401 ? T("🔑 la contraseña del principal no es correcta") : cod == 404 ? T("⚠️ el principal tiene un programa antiguo: ponle la v4.0 o más nueva")
                  : cod == 409 ? T("⚠️ el de esa IP también está puesto de reserva") : T("⚠️ el principal contesta con un error");
    return;
  }
  uint32_t h = strtoul(valorDe(r, "h").c_str(), nullptr, 10);
  versionPrin = valorDe(r, "v");
  adredeDe    = valorDe(r, "ad");
  pausasDe    = valorDe(r, "pa");
  pausaTodoDe = valorDe(r, "todo").toInt();
  bool quieta = h == vista;
  vista = h;
  if (mando) return;
  if (h == cfg.huella) { estadoReserva = T("✅ copiado y pendiente del principal"); return; }
  if (!cfg.huella) estadoReserva = T("copiando la configuración del principal...");
  if (!h || !quieta) return;                                     // si está cambiando, es que lo están editando
  for (const Aparato& a : aparatos) if (a.esperando) return;
  uint32_t suma = 0;
  cod = hwBaja(cfg.principal, "/exportNVS", cfg.clave, "/nueva.json", &suma);
  if (cod != 200 || suma != h) { LittleFS.remove("/nueva.json"); estadoReserva = T("no he podido copiar entera la configuración: reintentando"); return; }
  if (!LittleFS.rename("/nueva.json", "/copia.json")) { estadoReserva = T("⚠️ no puedo guardar la copia en la memoria"); return; }
  cfg.huella = h;
  guardarConfig();
  cargarCopia();
  estadoReserva = T("✅ copiado y pendiente del principal");
  anotar(T("🐕🐕 Copiada la configuración del principal: ") + String(aparatos.size()) + T(" aparatos y ") + String(botones.size()) + T(" botones"));
}

// ── Tomar el mando y devolverlo ──────────────────────────────
static void tomar() {
  pedirMando = false;
  if (tCambio && millis() - tCambio > 3600000UL) cambios = 0;
  cambios++;
  tCambio = ahoraMs();
  long hace = contactoMs ? (millis() - contactoMs) / 1000 : 0;
  String ad = "," + adredeDe + ",", pa = "," + pausasDe + ",";
  for (Aparato& a : aparatos) {                                   // cómo lo tenía todo el principal
    a.fallos = a.mudas = a.reinicios = 0;
    a.gracia = false;
    a.resultado = R_SIN_MIRAR;
    a.adrede = ad.indexOf("," + String(a.idx) + ",") >= 0;
    a.seFue = true;
    a.tAdrede = millis();
    int p = pa.indexOf("," + String(a.idx) + ":");
    long s = p < 0 ? 0 : pa.substring(pa.indexOf(':', p) + 1).toInt();
    a.pausaDesde = millis();
    a.pausaMs = s < 0 ? PAUSA_SIN_FIN : s > hace ? (s - hace) * 1000UL : 0;
  }
  pausaTodoDesde = millis();
  pausaTodoMs    = pausaTodoDe > hace ? (pausaTodoDe - hace) * 1000UL : 0;
  ultimoSinRed = tMando = ahoraMs();                           // 2 minutos mirando antes de reiniciar nada
  estadoRed = RED_BIEN;
  routerAntes = hayCaida = porCantidad = false;
  horasTomar(contactoHora ? contactoHora : horaYa());
  mando = true;
  estadoReserva = T("🐕 mando yo: el principal no contesta");
  anotar(T("🐕🐕 El principal (") + cfg.principal + T(") lleva 5 minutos sin contestar: tomo el mando"));
  avisar(T("🐕🐕 El Watchdog principal (") + cfg.principal + T(") no contesta. Me encargo yo, el mini de reserva (") + hwMiIP() + ").");
}

void atenderMando() {
  if (pedirMando && !mando) { tomar(); return; }
  if (!mando || seguidas < (cambios >= 3 ? 30 : 3)) return;
  for (const Aparato& a : aparatos) if (a.esperando) return;      // a medias de un reinicio, no
  avisar(T("🐕🐕 El Watchdog principal ha vuelto. Le devuelvo el mando."));
  anotar(T("🐕🐕 El principal ha vuelto: le devuelvo el mando"));
  mando = false;
  tCambio = ahoraMs();
  estadoReserva = T("el principal ha vuelto");
}

// ── Dar y quitar corriente ───────────────────────────────────
void ponerAdrede(Aparato& a, bool apagado) {
  if (a.adrede == apagado) return;
  a.adrede = apagado;
  a.tAdrede = a.tReinicio = millis();
  a.fallos = a.mudas = a.reinicios = a.confirmado = 0;
  a.resultado = R_SIN_MIRAR;
  a.seFue = false;
  a.gracia = !apagado;
}

static void guardarPendientes() {
  String t;
  for (const Aparato& a : aparatos) if (a.esperando) t += String(a.idx) + ":" + String(a.rfUsada) + ";";
  if (t.length()) hwEscribir("/pendientes", t);
  else LittleFS.remove("/pendientes");
}

static bool ordenAparato(Aparato& a, bool alimentar, bool conRF) {
  bool conf = false;
  if (a.usarESP) {
    bool on = alimentar == a.estadoESP;
    ordenESPNOW(a.id, on, &conf);
    String por;
    if (!conf && espPorTablero(a.id, on, 0, true, &conf, por)) anotar("📡 " + a.nombre + T(": el enchufe no me contesta, la orden la ha mandado también ") + por + (conf ? T(" y ha confirmado") : ""));
    a.confirmado = conf ? 1 : 2;
  }
  if (conRF && a.rfoff) {
    bool unSolo = a.rfon == 0 || a.rfon == a.rfoff;               // con un solo código, repetirlo «cambia» el estado
    if (!alimentar && conf && unSolo) a.rfUsada = false;
    else {
      String quien;
      int r = enviarRF(alimentar && !unSolo ? a.rfon : a.rfoff, quien, -1, nullptr);
      if (r != ENVIO_SI) anotar("📻 " + a.nombre + T(": RF de ") + (alimentar ? T("encender") : T("apagar")) + (r == ENVIO_NO ? T(" sin mandar: ") : ": ") + quien);
      if (alimentar) a.rfFalta = r == ENVIO_NO;
      else if (r == ENVIO_NO) a.rfUsada = false;
    }
  }
  return conf;
}

static void reiniciar(Aparato& a, const String& motivo) {
  if (!a.usarESP && !(a.usarRF && a.rfoff)) {
    if (a.reinicios == 0) {
      anotar("❗ " + a.nombre + T(": habría que reiniciarlo (") + motivo + T(") pero no tiene enchufe"));
      avisar("❗ " + a.nombre + T(" no responde y no tiene enchufe configurado para reiniciarlo"));
      a.reinicios = 1;                                            // avisar una sola vez
    }
    a.tReinicio = millis();
    a.fallos = 0;
    return;
  }
  // Primero se apunta que queda apagado (también en la memoria) y luego se corta
  a.seg = segundosApagado(a.tApagado, a.reinicios);
  a.esperando = true;
  a.rfUsada = a.usarRF && a.rfoff;
  a.rfFalta = false;
  if (a.reinicios < 255) a.reinicios++;
  guardarPendientes();
  anotar("🚨 " + a.nombre + T(": REINICIO, ") + motivo + T(" (apagado ") + String(a.seg) + " s)");
  bool conf = ordenAparato(a, false, a.rfUsada);
  a.tCorte = millis();
  guardarPendientes();
  if (a.usarESP && !conf) anotar("📡 " + a.nombre + T(": el enchufe no ha confirmado el apagado"));
  avisar(T("🔄 Reiniciando ") + a.nombre + ": " + motivo + (conf ? T(". El enchufe confirma el corte.") : "."));
}

static bool sabeEncender(const Aparato& a) { return a.activo && (a.usarESP || (a.usarRF && a.rfoff && a.rfon && a.rfon != a.rfoff)); }
static bool vuelveSolo(const Aparato& a) {
  return mando && a.adrede && a.exige != EXIGE_APAGADO && (a.siempre || a.exige == EXIGE_ENCENDIDO) && sabeEncender(a) && !enPausa(a);
}

// También sin tener el mando: lo que se ha apagado hay que encenderlo
void revisarTemporizadores() {
  for (Aparato& a : aparatos) {
    if (vuelveSolo(a) && millis() - a.tAdrede >= ESPERA_SIEMPRE_MS) {
      ponerAdrede(a, false);
      a.reenvios = 0;
      a.rfFalta = false;
      bool conf = ordenAparato(a, true, a.usarRF && a.rfon && a.rfon != a.rfoff);
      anotar("🔒 " + a.nombre + T(": lo habían apagado y lo he vuelto a encender") + (conf ? T(" (confirmado por el enchufe)") : ""));
      avisar("🔒 " + a.nombre + T(": lo habían apagado y lo he vuelto a encender."));
    } else if (a.esperando && millis() - a.tCorte >= a.seg * 1000UL) {
      bool conf = ordenAparato(a, true, a.rfUsada);
      a.esperando = false;
      a.gracia = true;
      a.tReinicio = millis();
      a.fallos = a.mudas = a.reenvios = 0;
      guardarPendientes();
      anotar("🔛 " + a.nombre + T(": corriente devuelta tras ") + String(a.seg) + " s" + (conf ? T(" (confirmado por el enchufe)") : ""));
    } else if (a.gracia && !a.esperando) {
      unsigned long t = millis() - a.tReinicio;
      bool insistir = a.rfFalta && a.reenvios < 10;
      if (t >= a.tGracia * 1000UL && !insistir) a.gracia = false;
      else if ((insistir || (a.usarESP && a.confirmado == 2 && a.reenvios < 3)) && t >= (a.reenvios + 1) * 5000UL) { a.reenvios++; ordenAparato(a, true, a.rfFalta); }
    }
  }
}

void recuperarPendientes() {
  String t = hwLeer("/pendientes");
  for (int p = 0; p < (int)t.length(); p = t.indexOf(';', p) + 1) {
    unsigned i, rf;
    if (sscanf(t.c_str() + p, "%u:%u", &i, &rf) != 2) break;
    for (Aparato& a : aparatos) if (a.idx == i) {
      a.esperando = true; a.rfUsada = rf; a.seg = 0; a.tCorte = millis();
      anotar("⚡ " + a.nombre + T(": estaba apagado cuando me reinicié. Le devuelvo la corriente"));
    }
    if (t.indexOf(';', p) < 0) break;
  }
}

// Un enchufe ha confirmado una orden que no es mía: la ha dado un tablero, la Alexa...
void atenderEnchufes() {
  for (int k = 1; k < 256; k++) {
    uint8_t v = avisoEnchufe[k];
    if (!v) continue;
    avisoEnchufe[k] = 0;
    if (!mando) continue;
    for (Aparato& a : aparatos) if (a.activo && a.usarESP && a.id == k && !a.esperando && !a.gracia) {
      bool corriente = (v == 2) == a.estadoESP;
      if (!corriente && !a.adrede) {
        ponerAdrede(a, true);
        anotar(a.nombre + (vuelveSolo(a) ? T(": 🔒 lo han apagado desde otro sitio, se vuelve a encender en 1 minuto") : T(": 🎛️ apagado desde otro sitio, no se vigila hasta que se encienda")));
      } else if (corriente && a.adrede) ponerAdrede(a, false);
    }
  }
}

// ── Comprobar ────────────────────────────────────────────────
static Resultado comprobar(const Aparato& a) {
  for (int vez = 0; vez < 2; vez++) {
    if (vez) for (int k = 0; k < 15; k++) { delay(100); hwRespirar(); }
    if (a.tipo == TIPO_PING   ? hwPing(a.ip, 3)
      : a.tipo == TIPO_PUERTO ? hwPuerto(a.ip, a.puerto, 3000)
      : a.tipo == TIPO_RED    ? hwPing(a.ip, 2) || hwEnRed(a.ip)
      :                         hwWeb(a.ip, a.puerto) > 0) return R_VIVO;
  }
  return a.tipo != TIPO_PING && a.tipo != TIPO_RED && hwPing(a.ip, 3) ? R_A_MEDIAS : R_MUERTO;
}

String comoEsta(const Aparato& a) {
  if (a.esperando) return T("⏳ apagado, ahora vuelve");
  if (a.adrede)    return T("🎛️ apagado a propósito");
  if (!a.activo)   return T("— sin vigilar");
  if (a.gracia)    return T("🛡️ arrancando");
  if (enPausa(a))  return T("⏸️ en pausa");
  return a.resultado == R_VIVO ? T("✅ funciona") : a.resultado == R_A_MEDIAS ? T("⚠️ responde al ping, pero no su página") : a.resultado == R_MUERTO ? T("❌ no responde") : T("sin mirar todavía");
}

void cicloVigilancia() {
  static unsigned long ultimo = 0, delMando = 0;
  if (!mando) return;
  if (!hwRed()) { ultimoSinRed = ahoraMs(); return; }
  if (delMando == tMando && millis() - ultimo < intervalo * 1000UL) return;
  delMando = tMando;
  ultimo = ahoraMs();

  int comprobados = 0, vivos = 0, muertos = 0;
  String router = hwPuerta(), yo = hwMiIP();
  std::vector<int8_t> res(aparatos.size(), R_SIN_MIRAR);

  // 1) Comprobar todos
  for (size_t i = 0; i < aparatos.size(); i++) {
    hwRespirar();
    revisarTemporizadores();
    Aparato& a = aparatos[i];
    if (!a.activo || a.esperando || a.gracia || a.ip == yo) continue;
    bool sinCorte = !a.usarESP && !(a.usarRF && a.rfoff);
    bool cronico  = a.reinicios >= MAX_REINICIOS_SEGUIDOS || (sinCorte && a.reinicios > 0);
    if (a.adrede) {
      if (millis() - a.tAdrede < 30000UL) continue;
      if (!hwPing(a.ip, 2)) { a.seFue = true; continue; }
      bool volvio = a.seFue;
      ponerAdrede(a, false);
      anotar(a.nombre + (volvio ? T(": 👀 vuelve a estar encendido, se vigila otra vez") : T(": ❗ se mandó apagar, pero sigue encendido")));
      continue;
    }
    bool nada = cronico && a.resultado == R_MUERTO && !hwPing(a.ip, 2);   // los que llevan mucho caídos, deprisa
    int8_t r = nada ? R_MUERTO : comprobar(a);
    if (!hwRed()) { ultimoSinRed = ahoraMs(); return; }        // se ha ido MI WiFi: nada de esto vale
    if (a.adrede) continue;
    res[i] = a.resultado = r;
    if (r != R_VIVO) muertos++;
    if (!cronico && a.ip != router) { comprobados++; if (r != R_MUERTO) vivos++; }
    if (r != R_VIVO) continue;
    if (a.reinicios) {
      anotar("✅ " + a.nombre + (sinCorte ? (T(": vuelve a responder")) : T(": recuperado tras ") + String(a.reinicios) + (a.reinicios == 1 ? T(" reinicio") : T(" reinicios"))));
      avisar("✅ " + a.nombre + T(" vuelve a responder"));
    } else if (a.fallos) anotar("✅ " + a.nombre + T(": recuperado solo tras ") + String(a.fallos) + (a.fallos == 1 ? T(" fallo") : T(" fallos")));
    a.fallos = a.mudas = a.reinicios = 0;
  }

  // 2) ¿Es la red?
  bool rv = true;
  if (muertos || !routerAntes) { rv = routerVivo(); if (rv) routerAntes = true; }
  uint32_t msCaida = hayCaida ? millis() - inicioCaida : 0, duro = msCaida;
  EstadoRed red0 = juzgarRed(rv, routerAntes, comprobados, vivos, porCantidad, 0);
  bool general = red0 != RED_BIEN;
  if (general && !hayCaida) { hayCaida = true; inicioCaida = millis(); }
  if (estadoRed == RED_SIN_ROUTER && red0 != RED_SIN_ROUTER) {    // acaba de volver: los demás aún se están conectando
    inicioCaida = millis(); msCaida = 0;
    ultimoSinRed = ahoraMs();
    for (Aparato& a : aparatos) a.fallos = 0;
  }
  porCantidad = red0 == RED_CAIDA_GENERAL;
  EstadoRed red = juzgarRed(rv, routerAntes, comprobados, vivos, porCantidad, msCaida);
  if (red != estadoRed) {
    if (red == RED_SIN_ROUTER) anotar(T("🌐 El router no contesta: no se reinicia nada hasta que vuelva"));
    else if (red == RED_CAIDA_GENERAL) anotar(T("🌐 Han caído varios a la vez (") + String(vivos) + " de " + String(comprobados) + T(" contestan): parece la red, se espera 10 min"));
    else if (general) anotar(T("🌐 Siguen sin contestar: se reinician de uno en uno"));
    else { anotar(T("🌐 La red vuelve a estar bien")); avisar(T("🌐 La red ha estado fallando unos ") + String(duro / 60000UL + 1) + T(" min. Ya está bien.")); }
    estadoRed = red;
  }
  if (!general) hayCaida = false;

  // 3) Contar fallos y elegir a quién le toca: uno cada vez, y antes los que menos se han reiniciado
  int elegido = -1, menos = 255;
  bool hayApagado = false, arrancando = millis() - ultimoSinRed < ESPERA_ARRANQUE_MS;
  for (const Aparato& a : aparatos) hayApagado |= a.esperando;
  for (size_t i = 0; i < aparatos.size(); i++) {
    if (res[i] != R_MUERTO && res[i] != R_A_MEDIAS) continue;
    Aparato& a = aparatos[i];
    bool esRouter = a.ip == router;
    if (arrancando || a.adrede || enPausa(a) || (red == RED_SIN_ROUTER && !esRouter)) continue;
    if (a.fallos == 0) a.mudas = 0;
    if (a.fallos < 255) a.fallos++;
    if (res[i] == R_A_MEDIAS) a.mudas = 0; else if (a.mudas < 255) a.mudas++;
    int hacen = fallosNecesarios(a.maxFallos, res[i] == R_A_MEDIAS);
    if (a.fallos == 1 && !a.reinicios) anotar(T("⚠️ ") + a.nombre + (res[i] == R_A_MEDIAS ? T(": contesta al ping pero no su página (1/") : T(": sin respuesta (1/")) + String(hacen) + ")");
    if (a.fallos == hacen && a.reinicios >= MAX_REINICIOS_SEGUIDOS) {
      anotar(T("⏸️ ") + a.nombre + T(": sigue caído tras ") + String(a.reinicios) + T(" reinicios, pausa de ") + String(pausaTrasReinicios(a.reinicios) / 60000UL) + " min");
      if (a.reinicios == MAX_REINICIOS_SEGUIDOS) avisar("❌ " + a.nombre + T(" sigue sin responder tras ") + String(a.reinicios) + T(" reinicios. Hay que ir a mirarlo."));
    }
    if (red != RED_BIEN && !esRouter) continue;
    if (tocaReiniciar(a.fallos, a.mudas, a.maxFallos, a.reinicios, millis() - a.tReinicio) && a.reinicios < menos) { elegido = i; menos = a.reinicios; }
  }
  if (elegido < 0 || hayApagado) return;
  Aparato& a = aparatos[elegido];
  bool aMedias = res[elegido] == R_A_MEDIAS;
  if (!aMedias) {                                                 // última comprobación antes de cortar
    Resultado r = comprobar(a);
    if (r != R_MUERTO || !routerVivo()) {
      if (r == R_VIVO) a.fallos = 0;
      a.mudas = 0;
      anotar(T("🛡️ ") + a.nombre + T(": iba a reiniciarlo, pero en la última comprobación ha contestado. No se toca"));
      return;
    }
  }
  if (a.adrede) return;
  reiniciar(a, String(a.fallos) + (aMedias ? T(" veces sin contestar su página") : T(" fallos seguidos")));
}
