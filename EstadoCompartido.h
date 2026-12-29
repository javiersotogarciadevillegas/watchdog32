#ifndef ESTADO_COMPARTIDO_H
#define ESTADO_COMPARTIDO_H
#include <stdint.h>
#include <string.h>

// ============================================================================
// 💡 LUCES COMPARTIDAS ENTRE LOS TABLEROS Y EL WATCHDOG
// Mismo archivo en tablero31_2, tablero-223 y watchdog32.
//
// La luz va con el ENCHUFE, no con el número del botón. Si el B1 de un tablero y el
// B14 de otro mandan el mismo ESP-NOW (o el mismo código RF), se encienden los dos.
// Si el B1 de cada uno manda una cosa distinta, no se tocan.
//
// Cada luz lleva apuntado CUÁNDO cambió: gana el cambio más reciente. Aquí solo se
// ponen luces: nunca se manda una orden a un enchufe.
//
// Mensaje (por WiFi y por ESP-NOW): 0xB4 0x5A tipo cuántas, y 13 bytes por luz:
//   marcas (1 = encendida, 2 = lo ha confirmado el enchufe) · clave · hora · contador
// Nunca mide 4, 8, 12, 14, 16 ni 20 bytes: esos tamaños son de otras cosas.
// ============================================================================
#define LUZ_MARCA0      0xB4
#define LUZ_MARCA1      0x5A
#define LUZ_ESTADO      0
#define LUZ_PETICION    1          // «acabo de arrancar, contadme»
#define LUZ_ENTRADA     13
#define LUZ_POR_MENSAJE 18         // 4 + 18 × 13 = 238 (ESP-NOW admite 250)
#define LUZ_MAX_MENSAJE (4 + LUZ_POR_MENSAJE * LUZ_ENTRADA)
#define LUZ_PUERTO      4215       // UDP, a toda la red de casa

inline uint32_t claveEspNow(uint32_t id) { return id >= 1 && id <= 255 ? (1UL << 30) | id : 0; }
inline uint32_t claveRF(uint32_t cod)    { return cod && cod <= 0xFFFFFF ? (2UL << 30) | cod : 0; }

struct LuzCompartida {
  uint32_t clave[2];               // qué enchufe es (0 = ninguna)
  uint32_t hora, contador;         // cuándo cambió (0 y 0 = no se sabe)
  bool     on, conf, mandar;
};

inline bool luzMasNueva(uint32_t hA, uint32_t cA, uint32_t hB, uint32_t cB) {
  if (hA && hB && hA != hB) return hA > hB;
  return cA > cB;
}
inline bool esMensajeLuces(const uint8_t* d, int n) {
  return n >= 4 + LUZ_ENTRADA && n <= LUZ_MAX_MENSAJE && d[0] == LUZ_MARCA0 && d[1] == LUZ_MARCA1 && d[3] >= 1 && n == 4 + d[3] * LUZ_ENTRADA;
}

template <int N> class EstadoCompartido {
 public:
  LuzCompartida l[N] = {};
  uint32_t contador = 0;           // el más alto que se ha visto
  bool     porGuardar = false;     // las horas han cambiado: guardarlas

  // Lo que pone cada aparato
  virtual bool     leer(int i) = 0;                       // ¿está encendida ahora?
  virtual void     poner(int i, bool on, bool conf) = 0;  // cambiar solo la luz
  virtual void     enviar(const uint8_t* d, int n) = 0;
  virtual uint32_t horaAhora() = 0;                       // segundos desde 1970, 0 = no se sabe
  virtual uint32_t azar(uint32_t max) = 0;
  virtual bool     seSabe(int) { return true; }           // false = no se sabe cómo está: vale lo que digan

  // Qué enchufe es la luz i. Si ha cambiado, lo que se sabía ya no vale
  void claves(int i, uint32_t a, uint32_t b) {
    if (a == b) b = 0;
    if (l[i].clave[0] == a && l[i].clave[1] == b) return;
    memset(&l[i], 0, sizeof(l[i]));
    l[i].clave[0] = a; l[i].clave[1] = b;
    l[i].on = leer(i);
  }

  void iniciar(uint32_t ahora) {
    for (int i = 0; i < N; i++) l[i].on = leer(i);
    tArranque = tTodo = ahora;
    peticiones = 0; contestado = false;
  }

  // El enchufe ha confirmado cómo está (la luz ya está puesta así)
  void confirmado(int i) {
    if (l[i].on != leer(i)) return;                       // el cambio aún no se ha apuntado: paso() lo verá
    if (l[i].conf) return;
    l[i].conf = true;
    if (l[i].hora || l[i].contador) { l[i].mandar = true; pronto = true; }
  }

  // En cada vuelta de loop()
  void paso(uint32_t ahora) {
    for (int i = 0; i < N; i++) {
      bool on = leer(i);
      if (on == l[i].on) continue;
      l[i].on = on; l[i].conf = false;
      uint32_t h = horaAhora();                           // nunca más viejo que lo que ya se sabía
      if (h > l[i].hora) l[i].hora = h;
      l[i].contador = ++contador;
      porGuardar = true;
      if (!l[i].clave[0] && !l[i].clave[1]) continue;     // solo mía (infrarrojos)
      LuzCompartida x = l[i];
      for (int k = 0; k < 2; k++) if (x.clave[k]) aplicar(x.clave[k], x, i);   // otro botón de aquí con el mismo enchufe
      l[i].mandar = true;
      if (!repetir) tCambio = ahora;
      repetir = 3;
    }
    if (pronto) { pronto = false; if (!repetir) tCambio = ahora; if (repetir < 2) repetir = 2; }
    // El cambio se manda a los 60 ms, y se repite a los 300 ms y a los 900 ms por si se pierde
    if (repetir && ahora - tCambio >= (repetir == 3 ? 60u : repetir == 2 ? 300u : 900u)) {
      repetir--;
      mandar(LUZ_ESTADO, false);
      if (!repetir) for (int i = 0; i < N; i++) l[i].mandar = false;
    }
    if (tRespuesta && (int32_t)(ahora - tRespuesta) >= 0) { tRespuesta = 0; tTodo = ahora; mandar(LUZ_ESTADO, true); }
    static const uint32_t cuando[3] = {3000, 12000, 40000};
    if (peticiones < 3 && !contestado && ahora - tArranque > cuando[peticiones]) { peticiones++; mandar(LUZ_PETICION, true); }
    if (ahora - tTodo > 60000) { tTodo = ahora - azar(5000); mandar(LUZ_ESTADO, true); }
  }

  void recibir(const uint8_t* d, int n, uint32_t ahora) {
    if (!esMensajeLuces(d, n)) return;
    if (d[2] == LUZ_PETICION) { if (!tRespuesta) { tRespuesta = ahora + 100 + azar(500); if (!tRespuesta) tRespuesta = 1; } }
    else contestado = true;
    for (int k = 0; k < d[3]; k++) {
      const uint8_t* p = d + 4 + k * LUZ_ENTRADA;
      LuzCompartida x = {};
      uint32_t clave;
      x.on = p[0] & 1; x.conf = p[0] & 2;
      memcpy(&clave, p + 1, 4); memcpy(&x.hora, p + 5, 4); memcpy(&x.contador, p + 9, 4);
      if (clave && (x.hora || x.contador)) aplicar(clave, x, -1);
    }
  }

 private:
  uint32_t tCambio = 0, tTodo = 0, tArranque = 0, tRespuesta = 0;
  int      repetir = 0, peticiones = 0;
  bool     contestado = false, pronto = false;

  void aplicar(uint32_t clave, const LuzCompartida& x, int menos) {
    if (x.contador > contador) contador = x.contador;
    for (int i = 0; i < N; i++) {
      LuzCompartida& y = l[i];
      if (i == menos || (y.clave[0] != clave && y.clave[1] != clave)) continue;
      bool ahora = leer(i);
      if (ahora != y.on) continue;                        // acaba de cambiar aquí: paso() lo apunta y lo cuenta
      bool suya = luzMasNueva(x.hora, x.contador, y.hora, y.contador), mia = luzMasNueva(y.hora, y.contador, x.hora, x.contador);
      if (suya || (!mia && x.on && !y.on)) {
        bool nada = ahora == x.on && y.conf == x.conf;
        y.on = x.on; y.conf = x.conf; y.hora = x.hora; y.contador = x.contador;
        porGuardar = true;
        if (!nada || !seSabe(i)) poner(i, x.on, x.conf);
        y.on = leer(i);
        if (y.clave[1]) {                                 // va por ESP-NOW y por RF: contarlo también por el otro lado
          LuzCompartida z = y;
          y.mandar = true; pronto = true;
          aplicar(z.clave[z.clave[0] == clave ? 1 : 0], z, i);
        }
      } else if (!mia && x.on == y.on && x.conf && !y.conf) {
        y.conf = true;
        poner(i, x.on, true);
      } else if (mia && x.on != y.on) { y.mandar = true; pronto = true; }
    }
  }

  void mandar(uint8_t tipo, bool todas) {
    uint8_t d[LUZ_MAX_MENSAJE] = {LUZ_MARCA0, LUZ_MARCA1, tipo, 0};
    bool alguno = false;
    for (int i = 0; i < N; i++) for (int k = 0; k < 2; k++) {
      const LuzCompartida& x = l[i];
      if (!x.clave[k] || (!todas && !x.mandar) || (!x.hora && !x.contador)) continue;
      uint8_t* p = d + 4 + d[3] * LUZ_ENTRADA;
      p[0] = (x.on ? 1 : 0) | (x.conf ? 2 : 0);
      memcpy(p + 1, &x.clave[k], 4); memcpy(p + 5, &x.hora, 4); memcpy(p + 9, &x.contador, 4);
      if (++d[3] == LUZ_POR_MENSAJE) { enviar(d, LUZ_MAX_MENSAJE); d[3] = 0; alguno = true; }
    }
    if (d[3]) enviar(d, 4 + d[3] * LUZ_ENTRADA);
    else if (tipo == LUZ_PETICION && !alguno) {           // no sé nada: una entrada vacía, para poder preguntar
      memset(d + 4, 0, LUZ_ENTRADA);
      d[3] = 1;
      enviar(d, 4 + LUZ_ENTRADA);
    }
  }
};
#endif
