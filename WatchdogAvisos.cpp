#include "WatchdogWeb.h"
#include <NetworkClientSecure.h>

// ============================================================
// ✈️ AVISOS POR TELEGRAM (opcional) — se configura en ⚙️ CONFIG
// avisar() solo deja el texto en una cola: la vigilancia no espera a internet.
// ============================================================
static QueueHandle_t cola = NULL;

// Certificados raíz para comprobar que es Telegram de verdad: el que usa hoy
// (Go Daddy G2, vale hasta 2037) y dos de reserva por si cambia de proveedor.
// El paquete completo que trae el ESP32 ocupa 65 KB y no cabía. Se carga uno cada vez: los tres
// juntos gastaban 5 KB más de memoria. Si no es de ese, se prueba con el siguiente.
static const char* const CERTIFICADOS[] = {
// Go Daddy G2
R"pem(-----BEGIN CERTIFICATE-----
MIIDxTCCAq2gAwIBAgIBADANBgkqhkiG9w0BAQsFADCBgzELMAkGA1UEBhMCVVMx
EDAOBgNVBAgTB0FyaXpvbmExEzARBgNVBAcTClNjb3R0c2RhbGUxGjAYBgNVBAoT
EUdvRGFkZHkuY29tLCBJbmMuMTEwLwYDVQQDEyhHbyBEYWRkeSBSb290IENlcnRp
ZmljYXRlIEF1dGhvcml0eSAtIEcyMB4XDTA5MDkwMTAwMDAwMFoXDTM3MTIzMTIz
NTk1OVowgYMxCzAJBgNVBAYTAlVTMRAwDgYDVQQIEwdBcml6b25hMRMwEQYDVQQH
EwpTY290dHNkYWxlMRowGAYDVQQKExFHb0RhZGR5LmNvbSwgSW5jLjExMC8GA1UE
AxMoR28gRGFkZHkgUm9vdCBDZXJ0aWZpY2F0ZSBBdXRob3JpdHkgLSBHMjCCASIw
DQYJKoZIhvcNAQEBBQADggEPADCCAQoCggEBAL9xYgjx+lk09xvJGKP3gElY6SKD
E6bFIEMBO4Tx5oVJnyfq9oQbTqC023CYxzIBsQU+B07u9PpPL1kwIuerGVZr4oAH
/PMWdYA5UXvl+TW2dE6pjYIT5LY/qQOD+qK+ihVqf94Lw7YZFAXK6sOoBJQ7Rnwy
DfMAZiLIjWltNowRGLfTshxgtDj6AozO091GB94KPutdfMh8+7ArU6SSYmlRJQVh
GkSBjCypQ5Yj36w6gZoOKcUcqeldHraenjAKOc7xiID7S13MMuyFYkMlNAJWJwGR
tDtwKj9useiciAF9n9T521NtYJ2/LOdYq7hfRvzOxBsDPAnrSTFcaUaz4EcCAwEA
AaNCMEAwDwYDVR0TAQH/BAUwAwEB/zAOBgNVHQ8BAf8EBAMCAQYwHQYDVR0OBBYE
FDqahQcQZyi27/a9BUFuIMGU2g/eMA0GCSqGSIb3DQEBCwUAA4IBAQCZ21151fmX
WWcDYfF+OwYxdS2hII5PZYe096acvNjpL9DbWu7PdIxztDhC2gV7+AJ1uP2lsdeu
9tfeE8tTEH6KRtGX+rcuKxGrkLAngPnon1rpN5+r5N9ss4UXnT3ZJE95kTXWXwTr
gIOrmgIttRD02JDHBHNA7XIloKmf7J6raBKZV8aPEjoJpL1E/QYVN8Gb5DKj7Tjo
2GTzLH4U/ALqn83/B2gX2yKQOC16jdFU8WnjXzPKej17CuPKf1855eJ1usV2GDPO
LPAvTK33sefOT6jEm0pUBsV/fdUID+Ic/n4XuKxe9tQWskMJDE32p2u0mYRlynqI
4uJEvlz36hz1
-----END CERTIFICATE-----
)pem",
// ISRG X1 (Let's Encrypt)
R"pem(-----BEGIN CERTIFICATE-----
MIIFazCCA1OgAwIBAgIRAIIQz7DSQONZRGPgu2OCiwAwDQYJKoZIhvcNAQELBQAw
TzELMAkGA1UEBhMCVVMxKTAnBgNVBAoTIEludGVybmV0IFNlY3VyaXR5IFJlc2Vh
cmNoIEdyb3VwMRUwEwYDVQQDEwxJU1JHIFJvb3QgWDEwHhcNMTUwNjA0MTEwNDM4
WhcNMzUwNjA0MTEwNDM4WjBPMQswCQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJu
ZXQgU2VjdXJpdHkgUmVzZWFyY2ggR3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBY
MTCCAiIwDQYJKoZIhvcNAQEBBQADggIPADCCAgoCggIBAK3oJHP0FDfzm54rVygc
h77ct984kIxuPOZXoHj3dcKi/vVqbvYATyjb3miGbESTtrFj/RQSa78f0uoxmyF+
0TM8ukj13Xnfs7j/EvEhmkvBioZxaUpmZmyPfjxwv60pIgbz5MDmgK7iS4+3mX6U
A5/TR5d8mUgjU+g4rk8Kb4Mu0UlXjIB0ttov0DiNewNwIRt18jA8+o+u3dpjq+sW
T8KOEUt+zwvo/7V3LvSye0rgTBIlDHCNAymg4VMk7BPZ7hm/ELNKjD+Jo2FR3qyH
B5T0Y3HsLuJvW5iB4YlcNHlsdu87kGJ55tukmi8mxdAQ4Q7e2RCOFvu396j3x+UC
B5iPNgiV5+I3lg02dZ77DnKxHZu8A/lJBdiB3QW0KtZB6awBdpUKD9jf1b0SHzUv
KBds0pjBqAlkd25HN7rOrFleaJ1/ctaJxQZBKT5ZPt0m9STJEadao0xAH0ahmbWn
OlFuhjuefXKnEgV4We0+UXgVCwOPjdAvBbI+e0ocS3MFEvzG6uBQE3xDk3SzynTn
jh8BCNAw1FtxNrQHusEwMFxIt4I7mKZ9YIqioymCzLq9gwQbooMDQaHWBfEbwrbw
qHyGO0aoSCqI3Haadr8faqU9GY/rOPNk3sgrDQoo//fb4hVC1CLQJ13hef4Y53CI
rU7m2Ys6xt0nUW7/vGT1M0NPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNV
HRMBAf8EBTADAQH/MB0GA1UdDgQWBBR5tFnme7bl5AFzgAiIyBpY9umbbjANBgkq
hkiG9w0BAQsFAAOCAgEAVR9YqbyyqFDQDLHYGmkgJykIrGF1XIpu+ILlaS/V9lZL
ubhzEFnTIZd+50xx+7LSYK05qAvqFyFWhfFQDlnrzuBZ6brJFe+GnY+EgPbk6ZGQ
3BebYhtF8GaV0nxvwuo77x/Py9auJ/GpsMiu/X1+mvoiBOv/2X/qkSsisRcOj/KK
NFtY2PwByVS5uCbMiogziUwthDyC3+6WVwW6LLv3xLfHTjuCvjHIInNzktHCgKQ5
ORAzI4JMPJ+GslWYHb4phowim57iaztXOoJwTdwJx4nLCgdNbOhdjsnvzqvHu7Ur
TkXWStAmzOVyyghqpZXjFaH3pO3JLF+l+/+sKAIuvtd7u+Nxe5AW0wdeRlN8NwdC
jNPElpzVmbUq4JUagEiuTDkHzsxHpFKVK7q4+63SM1N95R1NbdWhscdCb+ZAJzVc
oyi3B43njTOQ5yOf+1CceWxG1bQVs5ZufpsMljq4Ui0/1lvh+wjChP4kqKOJ2qxq
4RgqsahDYVvTH9w7jXbyLeiNdd8XM2w9U/t7y0Ff/9yi0GE44Za4rF2LN9d11TPA
mRGunUHBcnWEvgJBQl9nJEiU0Zsnvgc/ubhPgXRR4Xq37Z0j4r7g1SgEEzwxA57d
emyPxgcYxn/eR44/KJ4EBs+lVDR3veyJm+kXQ99b21/+jh5Xos1AnX5iItreGCc=
-----END CERTIFICATE-----
)pem",
// DigiCert G2
R"pem(-----BEGIN CERTIFICATE-----
MIIDjjCCAnagAwIBAgIQAzrx5qcRqaC7KGSxHQn65TANBgkqhkiG9w0BAQsFADBh
MQswCQYDVQQGEwJVUzEVMBMGA1UEChMMRGlnaUNlcnQgSW5jMRkwFwYDVQQLExB3
d3cuZGlnaWNlcnQuY29tMSAwHgYDVQQDExdEaWdpQ2VydCBHbG9iYWwgUm9vdCBH
MjAeFw0xMzA4MDExMjAwMDBaFw0zODAxMTUxMjAwMDBaMGExCzAJBgNVBAYTAlVT
MRUwEwYDVQQKEwxEaWdpQ2VydCBJbmMxGTAXBgNVBAsTEHd3dy5kaWdpY2VydC5j
b20xIDAeBgNVBAMTF0RpZ2lDZXJ0IEdsb2JhbCBSb290IEcyMIIBIjANBgkqhkiG
9w0BAQEFAAOCAQ8AMIIBCgKCAQEAuzfNNNx7a8myaJCtSnX/RrohCgiN9RlUyfuI
2/Ou8jqJkTx65qsGGmvPrC3oXgkkRLpimn7Wo6h+4FR1IAWsULecYxpsMNzaHxmx
1x7e/dfgy5SDN67sH0NO3Xss0r0upS/kqbitOtSZpLYl6ZtrAGCSYP9PIUkY92eQ
q2EGnI/yuum06ZIya7XzV+hdG82MHauVBJVJ8zUtluNJbd134/tJS7SsVQepj5Wz
tCO7TG1F8PapspUwtP1MVYwnSlcUfIKdzXOS0xZKBgyMUNGPHgm+F6HmIcr9g+UQ
vIOlCsRnKPZzFBQ9RnbDhxSJITRNrw9FDKZJobq7nMWxM4MphQIDAQABo0IwQDAP
BgNVHRMBAf8EBTADAQH/MA4GA1UdDwEB/wQEAwIBhjAdBgNVHQ4EFgQUTiJUIBiV
5uNu5g/6+rkS7QYXjzkwDQYJKoZIhvcNAQELBQADggEBAGBnKJRvDkhj6zHd6mcY
1Yl9PMWLSn/pvtsrF9+wX3N3KjITOYFnQoQj8kVnNeyIv/iPsGEMNKSuIEyExtv4
NeF22d+mQrvHRAiGfzZ0JFrabA0UWTW98kndth/Jsw1HKj2ZL7tcu7XUIOGZX1NG
Fdtom/DzMNU+MeKNhJ7jitralj41E6Vf8PlwUHBHQRFXGU7Aj64GxJUTFy8bJZ91
8rGOmaFvE7FBcf6IKshPECBV1/MUReXgRPTqh5Uykw7+U0b6LJ3/iyK5S9kJRaTe
pLiaWN0bfVKfjllDiIGknibVb63dDcY3fe0Dkhvld1927jyNxF1WW6LZZm6zNTfl
MrY=
-----END CERTIFICATE-----
)pem"};

static uint8_t cual = 0;                          // solo lo toca la tarea «avisos»
const char* certificadosTelegram() { return CERTIFICADOS[cual]; }
bool otroCertificado(int fallo) {                 // true = ese no era: probar con el siguiente
  if (fallo != -0x2700) return false;
  cual = (cual + 1) % 3;
  return true;
}

// La memoria que vale de verdad. ESP.getFreeHeap() cuenta también unos 36 KB que solo sirven
// para números enteros: en la v4.5 decía «91 KB» cuando quedaban unos 55
uint32_t memoriaLibre()    { return heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); }
uint32_t memoriaMinima()   { return heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); }
static uint32_t trozoLibre() { return heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); }

static bool enviarUna(const String& texto, String& error, int& fallo) {
  if (cfgTgToken.length() < 20 || cfgTgChat.length() < 3) { error = "faltan el token o el Chat ID"; return false; }
  if (WiFi.status() != WL_CONNECTED) { error = "sin WiFi"; return false; }
  NetworkClientSecure cli;
  cli.setCACert(certificadosTelegram());
  HTTPClient http;
  http.setConnectTimeout(8000);
  http.setTimeout(8000);
  if (!http.begin(cli, "https://api.telegram.org/bot" + cfgTgToken + "/sendMessage")) { error = "no se pudo abrir la conexión"; return false; }
  http.addHeader("Content-Type", "application/json");
  uint32_t libre = memoriaLibre(), trozo = trozoLibre();
  int cod = http.POST("{\"chat_id\":\"" + jsonEscape(cfgTgChat) + "\",\"text\":\"" + jsonLineas(texto) + "\"}");
  char detalle[100] = "";
  fallo = cod < 0 ? cli.lastError(detalle, sizeof(detalle)) : 0;      // antes de cerrar
  http.end();
  if (cod == 200) return true;
  if (cod < 0) {                                  // no ha llegado a contestar: ¿por qué?
    IPAddress ip;
    error = !WiFi.hostByName("api.telegram.org", ip) ? "no encuentro api.telegram.org. Mira si hay internet y el DNS de ⚙️ Config (prueba con 8.8.8.8)"
          : libre < MEMORIA_TELEGRAM || trozo < 17000 ? "falta memoria para la conexión segura (quedaban " + String(libre / 1024) + " KB, el trozo mayor de " + String(trozo / 1024) + ", y hacen falta unos " + String(MEMORIA_TELEGRAM / 1024) + "). Reinicia el Watchdog y prueba otra vez"
          : "no hay manera de conectar con Telegram (" + String(cod) + (fallo ? ", " + String(fallo) + " " + detalle : String()) + ", memoria " + String(libre / 1024) + " KB, trozo " + String(trozo / 1024) + ")";
    return false;
  }
  error = cod == 401 || cod == 404 ? "el token no es correcto"
        : cod == 400 || cod == 403 ? "el Chat ID no es correcto (¿le has escrito antes al bot?)"
        : "sin respuesta de Telegram (" + String(cod) + ")";
  return false;
}

bool enviarTelegram(const String& texto, String& error) {
  for (int i = 0; i < 3; i++) {
    int fallo = 0;
    if (enviarUna(texto, error, fallo)) return true;
    if (!otroCertificado(fallo)) return false;
  }
  return false;
}

// ── El Telegram de prueba ────────────────────────────────────
// Lo manda esta misma tarea, cerrando antes la conexión de escuchar órdenes. Hasta la v4.4 lo
// mandaba la página con la otra abierta, y dos conexiones seguras a la vez no caben en la memoria.
static volatile uint8_t prueba = 0;                // 0 nada, 1 pedida, 2 mandando, 3 ha llegado, 4 ha fallado
static String pruebaError;                         // solo se escribe en el estado 2 y solo se lee en el 4

bool pedirPrueba() {
  if (!cola) return false;
  if (prueba != 1 && prueba != 2) prueba = 1;
  return true;
}
int estadoPrueba(String& error) {
  int e = prueba;
  if (e == 4) error = pruebaError;
  return e;
}
void hacerPrueba() {
  if (prueba != 1) return;
  prueba = 2;
  cerrarOrdenes();
  String error;
  bool ok = enviarTelegram("🐕 Prueba del Watchdog: si lees esto, los avisos funcionan ✅", error);
  pruebaError = error;
  anadirLog("SISTEMA", ok ? String("✈️ Telegram de prueba enviado") : "✈️ Telegram de prueba: " + error);
  prueba = ok ? 3 : 4;
}

static void tareaAvisos(void*) {
  char* txt;
  uint32_t espera = 0;
  bool avisado = false;                            // el fallo se apunta una vez, no en cada aviso
  for (;;) {
    hacerPrueba();
    // Mientras no hay nada que mandar, mira si le han escrito
    uint32_t rato = min(espera, (uint32_t)500);
    if (xQueueReceive(cola, &txt, pdMS_TO_TICKS(rato)) != pdTRUE) {
      espera -= rato;
      if (!espera && prueba != 1) espera = mirarOrdenes();
      continue;
    }
    cerrarOrdenes();                               // dos conexiones cifradas a la vez gastan mucha memoria
    // Sin internet se guarda y se reintenta durante unos 30 min
    String error;
    bool ok = false;
    for (int i = 0; i < 60 && !(ok = enviarTelegram(txt, error)); i++) {
      Serial.printf("✈️ Telegram: %s\n", error.c_str());
      if (!avisado) { avisado = true; anadirLog("SISTEMA", "✈️ No sale un aviso por Telegram: " + error); }
      if (error.startsWith("el ") || error.startsWith("faltan")) break;   // repetir no lo arregla
      for (int k = 0; k < 60; k++) { hacerPrueba(); vTaskDelay(pdMS_TO_TICKS(500)); }
    }
    if (ok) avisado = false;
    free(txt);
    espera = 0;
  }
}

void iniciarAvisos() {
  cola = xQueueCreate(8, sizeof(char*));
  iniciarOrdenes();
  if (cola) xTaskCreatePinnedToCore(tareaAvisos, "avisos", 10240, NULL, 1, NULL, 0);
}

bool avisarSiempre(const String& texto) {
  if (!cola) return false;
  char* t = strdup(texto.c_str());
  if (!t) return false;
  if (xQueueSend(cola, &t, 0) == pdTRUE) return true;
  free(t);
  return false;
}

void avisar(const String& texto) {
  if (!cfgTgActivo || reservaCallada()) return;
  time_t t = time(nullptr);
  char hora[24] = "";
  if (t > 1600000000) { struct tm tm; localtime_r(&t, &tm); strftime(hora, sizeof(hora), " (%d/%m %H:%M)", &tm); }
  avisarSiempre(texto + hora);
}
