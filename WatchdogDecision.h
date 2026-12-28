#ifndef WATCHDOG_DECISION_H
#define WATCHDOG_DECISION_H
// ============================================================
// 🧠 LAS DECISIONES — cuándo se corta la corriente y cuándo NO
// Aquí solo hay cuentas (nada de WiFi ni de pines): así se pueden
// probar en un ordenador sin arriesgar ningún aparato.
// ============================================================
#include <stdint.h>

#define MAX_REINICIOS_SEGUIDOS  3                    // después de estos, pausas cada vez más largas
#define PAUSA_BASE_MS     (30UL * 60UL * 1000UL)     // 30 min, 1 h, 2 h, 4 h y 6 h como mucho
#define PAUSA_MAX_MS      (6UL * 60UL * 60UL * 1000UL)
#define ESPERA_CAIDA_GENERAL_MS (10UL * 60UL * 1000UL) // si caen muchos a la vez, esperar 10 min
#define T_APAGADO_MAX_S   120

// Resultado de comprobar un aparato
enum Resultado : int8_t {
  R_SIN_MIRAR = -1,
  R_MUERTO    = 0,   // no contesta a nada
  R_VIVO      = 1,
  R_A_MEDIAS  = 2    // contesta al ping, pero su página o puerto no
};

enum EstadoRed : uint8_t { RED_BIEN = 0, RED_SIN_ROUTER = 1, RED_CAIDA_GENERAL = 2 };

// Fallos seguidos que hacen falta. Si contesta al ping quizá solo está ocupado
// (una cámara con varias personas mirando): se le da el doble de margen.
inline int fallosNecesarios(int maxFallos, bool contestaPing) {
  return contestaPing ? maxFallos * 2 : maxFallos;
}

// Cuánto hay que esperar desde el último reinicio según cuántos lleva sin recuperarse
inline uint32_t pausaTrasReinicios(int reinicios) {
  if (reinicios < MAX_REINICIOS_SEGUIDOS) return 0;
  uint32_t p = PAUSA_BASE_MS;
  for (int i = MAX_REINICIOS_SEGUIDOS; i < reinicios && p < PAUSA_MAX_MS; i++) p *= 2;
  return p < PAUSA_MAX_MS ? p : PAUSA_MAX_MS;
}

// Cada intento sin éxito deja el aparato más rato apagado (se descargan los condensadores)
inline int segundosApagado(int tApagado, int reiniciosAnteriores) {
  int veces = reiniciosAnteriores < 2 ? reiniciosAnteriores + 1 : 3;
  int s = tApagado * veces;
  return s < T_APAGADO_MAX_S ? s : T_APAGADO_MAX_S;
}

// ¿El problema es de la red o de los aparatos?
//   comprobados / vivos: de los que normalmente funcionan, cuántos se han mirado y cuántos contestan
//   yaHabiaCaida: la vuelta anterior ya era caída general (sigue siéndolo mientras no conteste nadie)
//   msCaida: cuánto hace que empezó la caída general (0 si acaba de empezar)
inline EstadoRed juzgarRed(bool routerContesta, bool routerContestoAntes,
                           int comprobados, int vivos, bool yaHabiaCaida, uint32_t msCaida) {
  if (vivos == 0 && !routerContesta && routerContestoAntes) return RED_SIN_ROUTER;
  bool general = (comprobados >= 2 && vivos == 0) || (comprobados >= 3 && vivos * 2 < comprobados)
              || (yaHabiaCaida && vivos == 0);
  if (general && msCaida < ESPERA_CAIDA_GENERAL_MS) return RED_CAIDA_GENERAL;
  return RED_BIEN;   // o ya se ha esperado bastante: se reinician de uno en uno
}

// ¿Toca cortarle la corriente ya?
//   fallos: comprobaciones malas seguidas   mudas: de ellas, las últimas en que ni el ping contestó
// Si en la racha ha contestado alguna vez al ping, está vivo: se le da el doble de margen.
inline bool tocaReiniciar(int fallos, int mudas, int maxFallos,
                          int reiniciosSeguidos, uint32_t msDesdeReinicio) {
  if (mudas < maxFallos && fallos < fallosNecesarios(maxFallos, true)) return false;
  return reiniciosSeguidos == 0 || msDesdeReinicio >= pausaTrasReinicios(reiniciosSeguidos);
}

#endif
