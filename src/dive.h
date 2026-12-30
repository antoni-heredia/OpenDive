// Lógica de la inmersión: presión de superficie, velocidad de subida, parada de seguridad,
// inicio y fin, y qué aviso enseñar. Sin Arduino: se prueba en el PC (ver test/).
#pragma once
#include <math.h>
#include <stdint.h>
#include "deco.h"

static const float DIVE_START_M      = 1.0f;    // empieza la inmersión
static const float DIVE_END_M        = 0.7f;    // por encima de esto se cuenta como superficie
static const float DIVE_END_S        = 180.0f;  // en superficie este tiempo → inmersión terminada
static const float DIVE_MIN_S        = 60.0f;   // más corta que esto no se guarda
static const float ASCENT_WARN       = 9.0f;    // m/min
static const float ASCENT_ALARM      = 12.0f;
static const float SAFETY_FROM_M     = 10.0f;   // con esta profundidad máxima se recomienda parar
static const float SAFETY_TIME_S     = 180.0f;
static const float SAFETY_TOP_M      = 3.0f;    // la cuenta corre entre estas dos profundidades
static const float SAFETY_BOTTOM_M   = 6.0f;
static const float SENSOR_LOST_S     = 3.0f;    // sin lecturas buenas este tiempo → aviso

inline float depthFrom(float pAmb, float pSurf) {
  float d = (pAmb - pSurf) / DECO_BAR_M;
  return d > 0.0f ? d : 0.0f;
}

// Presión de superficie. Se mide, no se supone: a 1000 m de altitud es un 11 % menor.
struct SurfacePressure {
  float bar = 1.013f;

  static bool plausible(float p) { return p > 0.55f && p < 1.10f; }

  // Con la inmersión cerrada, una vez por segundo. Sigue al tiempo y a los viajes en coche,
  // pero no un salto brusco hacia arriba, que sería estar metiendo el sensor en el agua.
  void follow(float p) {
    if (!plausible(p)) return;
    float d = p - bar;
    if (d < 0.02f) bar += d * 0.02f;
  }
};

// Velocidad de subida: recta de mínimos cuadrados sobre los últimos 8 s, para que
// levantar el brazo no dispare el aviso.
class AscentRate {
  static const int N = 8;
  float d_[N], t_[N], now_ = 0.0f;
  int   n_ = 0, i_ = 0;
public:
  void reset() { n_ = 0; i_ = 0; now_ = 0.0f; }
  void add(float depth, float dt_s) {           // una muestra por segundo, más o menos
    now_ += dt_s;
    d_[i_] = depth; t_[i_] = now_; i_ = (i_ + 1) % N; if (n_ < N) n_++;
  }
  float rate() const {                          // m/min, positivo = subiendo
    if (n_ < N) return 0.0f;
    float dm = 0.0f, tm = 0.0f, sxy = 0.0f, sxx = 0.0f;
    for (int k = 0; k < N; k++) { dm += d_[k] / N; tm += (t_[k] - now_) / N; }
    for (int k = 0; k < N; k++) { float x = t_[k] - now_ - tm; sxy += x * (d_[k] - dm); sxx += x * x; }
    return sxx > 0.0f ? -sxy / sxx * 60.0f : 0.0f;
  }
};

class SafetyStop {
  bool  armed_ = false, done_ = false;
  float left_ = SAFETY_TIME_S;
public:
  void reset() { armed_ = done_ = false; left_ = SAFETY_TIME_S; }
  void update(float depth, float dt_s, bool in_deco) {
    if (depth >= SAFETY_FROM_M) { armed_ = true; done_ = false; left_ = SAFETY_TIME_S; }
    if (!armed_ || done_ || in_deco) return;
    if (depth >= SAFETY_TOP_M && depth <= SAFETY_BOTTOM_M) {
      left_ -= dt_s;
      if (left_ <= 0.0f) { left_ = 0.0f; done_ = true; }
    }
  }
  bool  armed()   const { return armed_; }
  bool  done()    const { return done_; }
  float left()    const { return left_; }
  bool  visible(float depth) const {            // en cuanto se llega cerca de la zona
    return armed_ && !done_ && depth <= SAFETY_BOTTOM_M + 0.5f && depth >= DIVE_START_M;
  }
};

// Una inmersión abierta. Llamar una vez por segundo.
struct DiveSession {
  bool  active = false;
  float time_s = 0.0f;       // desde el inicio, parada en superficie sin contar al cerrar
  float maxDepth = 0.0f;
  float surface_s = 0.0f;
  bool  started = false, ended = false;   // solo durante la llamada en que ocurre

  void update(float depth, float dt_s) {
    started = ended = false;
    if (!active) {
      if (depth < DIVE_START_M) return;
      active = started = true;
      time_s = surface_s = 0.0f; maxDepth = depth;
      return;
    }
    time_s += dt_s;
    if (depth > maxDepth) maxDepth = depth;
    if (depth < DIVE_END_M) {
      surface_s += dt_s;
      if (surface_s >= DIVE_END_S) { active = false; ended = true; time_s -= surface_s; }
    } else surface_s = 0.0f;
  }
  // tiempo que se enseña: se para al salir
  float shown() const { return active ? time_s - surface_s : 0.0f; }
  bool  worthKeeping() const { return time_s >= DIVE_MIN_S; }
};

// Todo lo que calcula depthTask. Se le da cada lectura con el tiempo real que ha pasado desde la anterior;
// por dentro integra una vez por segundo.
class DiveCore {
  float acc_ = 0.0f, accP_ = 0.0f;
public:
  DecoEngine      engine;
  SurfacePressure surface;
  DiveSession     session;
  SafetyStop      safety;
  AscentRate      ascent;
  DecoResult      deco = DECO_CLEAR;
  float           depth = 0.0f;

  // lost = el sensor no contesta y pAmb es la última presión buena: se sigue contando a esa profundidad
  void feed(float pAmb, float dt_s, bool lost) {
    depth = depthFrom(pAmb, surface.bar);
    acc_ += dt_s; accP_ += pAmb * dt_s;
    if (acc_ < 1.0f) return;
    engine.update(accP_ / acc_, acc_, GAS_AIR);
    if (!session.active && !lost) surface.follow(pAmb);
    session.update(depth, acc_);
    if (session.started) safety.reset();
    if (lost) ascent.reset(); else ascent.add(depth, acc_);
    deco = engine.calculate(pAmb, surface.bar, GAS_AIR);
    if (session.active && !lost) safety.update(depth, acc_, deco.in_deco);
    acc_ = accP_ = 0.0f;
  }
  // Seguir la misma inmersión tras un apagón bajo el agua; lost_s = lo que pudo pasar sin contar
  void resume(float pAmb, float time_s, float maxDepth, float lost_s) {
    engine.update(pAmb, lost_s, GAS_AIR);
    session.active = true; session.time_s = time_s + lost_s; session.maxDepth = maxDepth;
    if (maxDepth >= SAFETY_FROM_M) safety.update(maxDepth, 0.0f, false);
    deco = engine.calculate(pAmb, surface.bar, GAS_AIR);
  }
};

// Por orden de prioridad: gana el primero
enum Alert : uint8_t {
  ALERT_NONE = 0,
  ALERT_SENSOR,       // el sensor de presión no contesta
  ALERT_LEAK,         // agua dentro de la carcasa
  ALERT_CEILING,      // por encima del techo de descompresión
  ALERT_FAST,         // subida demasiado rápida
  ALERT_FASTISH,      // subida algo rápida
  ALERT_DECO,         // hay que parar
  ALERT_SAFETY,       // parada de seguridad
  ALERT_BATTERY,
  ALERT_NO_CLOCK,     // nitrógeno de la última inmersión sin descontar la superficie
};

struct AlertInput {
  bool  sensorLost = false, leak = false, diving = false;
  float depth = 0.0f, ascent = 0.0f;
  DecoResult deco = DECO_CLEAR;
  bool  safetyVisible = false;
  bool  batteryLow = false, gapUnknown = false;
};

inline Alert chooseAlert(const AlertInput& in) {
  if (in.sensorLost) return ALERT_SENSOR;
  if (in.leak)       return ALERT_LEAK;
  if (in.diving) {
    if (in.deco.in_deco && in.depth < in.deco.ceiling_m - 0.2f) return ALERT_CEILING;
    if (in.depth > DIVE_START_M) {
      if (in.ascent > ASCENT_ALARM) return ALERT_FAST;
      if (in.ascent > ASCENT_WARN)  return ALERT_FASTISH;
    }
    if (in.deco.in_deco)  return ALERT_DECO;
    if (in.safetyVisible) return ALERT_SAFETY;
  }
  if (in.batteryLow)                return ALERT_BATTERY;
  if (!in.diving && in.gapUnknown)  return ALERT_NO_CLOCK;
  return ALERT_NONE;
}
inline bool alertIsUrgent(Alert a) { return a >= ALERT_SENSOR && a <= ALERT_FAST; }

// Batería LiPo de una celda: porcentaje aproximado a partir de los milivoltios
inline int batteryPercent(int mv) {
  static const int T[][2] = {{3400,0},{3500,5},{3600,15},{3700,30},{3800,50},{3900,70},{4000,85},{4150,100}};
  const int n = sizeof(T) / sizeof(T[0]);
  if (mv <= T[0][0]) return 0;
  for (int i = 1; i < n; i++)
    if (mv <= T[i][0])
      return T[i-1][1] + (mv - T[i-1][0]) * (T[i][1] - T[i-1][1]) / (T[i][0] - T[i-1][0]);
  return 100;
}

// Lo que se guarda en la memoria del ESP32 para no olvidar el nitrógeno al apagar
struct SavedState {
  static const uint32_t MAGIC = 0x42554332;   // "BUC2"
  uint32_t magic = 0;
  float    pN2[DECO_N];
  float    pSurf = 1.013f;
  float    pAmb = 1.013f;
  int64_t  utc = 0;          // cuándo se guardó; 0 = sin hora
  uint32_t dive_s = 0;
  float    maxDepth = 0.0f;
  uint16_t diveId = 0;
  uint8_t  inDive = 0;

  bool valid() const {
    if (magic != MAGIC || !SurfacePressure::plausible(pSurf)) return false;
    for (int i = 0; i < DECO_N; i++) if (!(pN2[i] > 0.2f && pN2[i] < 10.0f)) return false;
    return true;
  }
};
