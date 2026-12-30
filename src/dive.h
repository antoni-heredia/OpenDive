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
static const int   NITROX_MIN        = 22;      // % de oxígeno que se puede elegir
static const int   NITROX_MAX        = 40;
static const float PPO2_MAX          = 1.4f;    // bar; marca la profundidad máxima del gas
static const float PPO2_ALARM        = 1.6f;
static const float CNS_WARN          = 80.0f;   // % del reloj de oxígeno
static const float GAS_KEEP_S        = 1800.0f; // tras bucear, el nitrox se olvida pasado este tiempo

inline float depthFrom(float pAmb, float pSurf) {
  float d = (pAmb - pSurf) / DECO_BAR_M;
  return d > 0.0f ? d : 0.0f;
}

// Presión de superficie. Se mide, no se supone: a 1000 m de altitud es un 11 % menor.
struct SurfacePressure {
  float bar = 1.013f;

  static bool plausible(float p) { return p > 0.55f && p < 1.10f; }

  // Con la inmersión cerrada. Sigue al tiempo y a los viajes en coche o en avión, pero no un salto brusco
  // hacia arriba, que sería estar metiendo el sensor en el agua. Va por tiempo: durmiendo se mide cada 3 s.
  void follow(float p, float dt_s) {
    if (!plausible(p)) return;
    float d = p - bar;
    if (d < 0.02f) bar += d * fminf(1.0f, 0.02f * dt_s);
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

// Oxígeno acumulado (reloj CNS), en % del tiempo máximo de la tabla de la NOAA.
// En superficie baja a la mitad cada 90 minutos.
class OxygenClock {
public:
  float pct = 0.0f;

  static float limitMin(float ppO2) {           // minutos admitidos a esa presión parcial
    static const float T[][2] = {{0.5f,900},{0.6f,720},{0.7f,570},{0.8f,450},{0.9f,360},{1.0f,300},{1.1f,240},{1.2f,210},
                                 {1.3f,180},{1.4f,150},{1.5f,120},{1.6f,45},{1.7f,17},{1.8f,6},{2.0f,1}};   // desde 1,7 no es NOAA: extrapolado
    const int n = sizeof(T) / sizeof(T[0]);
    if (ppO2 <= T[0][0]) return T[0][1];
    for (int i = 1; i < n; i++)
      if (ppO2 <= T[i][0]) return T[i-1][1] + (ppO2 - T[i-1][0]) * (T[i][1] - T[i-1][1]) / (T[i][0] - T[i-1][0]);
    return T[n-1][1];
  }
  void update(float ppO2, float dt_s, bool surface) {
    if (surface)          pct *= half(dt_s);
    else if (ppO2 > 0.5f) pct += dt_s / 60.0f / limitMin(ppO2) * 100.0f;
  }
  // Como DecoEngine::creditGap: descuenta un rato en superficie que se conoce más tarde
  void creditGap(float start, float gap_s, float since_s) {
    pct = fmaxf(0.0f, pct - start * (1.0f - half(gap_s)) * half(since_s));
  }
private:
  static float half(float s) { return expf(-DECO_LN2 * s / 5400.0f); }
};

// Tiempo hasta poder volar, con las reglas de DAN: 12 h tras una inmersión suelta, 18 h si hay varias
// (contamos las de las últimas 48 h) y 24 h si hubo descompresión.
class NoFly {
public:
  enum Why : uint8_t { NONE = 0, SINGLE, REPEATED, DECO };
  double  left_s = 0;                           // lo que falta
  double  since_s = NEVER;                      // desde que se salió de la última
  uint8_t why = NONE;
  static constexpr double NEVER = 1e9;

  void reset() { left_s = 0; since_s = NEVER; why = NONE; }
  void pass(double s) {
    left_s -= s; since_s += s;
    if (left_s <= 0) { left_s = 0; why = NONE; }
  }
  // Al terminar una inmersión; surfaced_s = lo que ya lleva fuera del agua
  void dived(bool deco, double surfaced_s) {
    uint8_t w = deco ? DECO : since_s < 48 * 3600.0 ? REPEATED : SINGLE;
    double  s = (w == DECO ? 24 : w == REPEATED ? 18 : 12) * 3600.0 - surfaced_s;
    if (s > left_s) { left_s = s; why = w; }    // lo que quedara de antes manda si es más
    since_s = surfaced_s;
    fresh_ = true;
  }
  // Se apagó ya fuera del agua, antes de que diera la inmersión por terminada: cuenta igual, y el tiempo apagado también
  void divedBeforeOff(bool deco) { dived(deco, 0); fresh_ = false; }
  // Tiempo apagado que se conoce más tarde. Si ya se ha vuelto a bucear, la espera es la de esa inmersión: no se toca
  void creditGap(double gap_s) { if (!fresh_) pass(gap_s); }
private:
  bool fresh_ = false;                          // se ha buceado desde que se encendió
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
  bool  gasUsed_ = false;                       // el gas elegido ya se ha gastado en una inmersión
public:
  Gas             gas = GAS_AIR;                // el elegido; en superficie se respira aire
  DecoEngine      engine;
  SurfacePressure surface;
  DiveSession     session;
  SafetyStop      safety;
  AscentRate      ascent;
  OxygenClock     oxygen;
  NoFly           fly;
  DecoResult      deco = DECO_CLEAR;
  float           depth = 0.0f, ppO2 = 0.0f;
  bool            hadDeco = false;              // en algún momento de esta inmersión

  static int  gasPercent(const Gas& g) { return g.fO2 < 0.215f ? 0 : (int)(g.fO2 * 100.0f + 0.5f); }   // 0 = aire
  static bool gasValid(int pct)        { return pct == 0 || (pct >= NITROX_MIN && pct <= NITROX_MAX); }
  bool setGas(int pct) {                        // 0 = aire; buceando no se cambia
    if (session.active || !gasValid(pct)) return false;
    gas = pct ? Gas{pct / 100.0f} : GAS_AIR;
    gasUsed_ = false;
    return true;
  }

  // lost = el sensor no contesta y pAmb es la última presión buena: se sigue contando a esa profundidad
  void feed(float pAmb, float dt_s, bool lost) {
    depth = depthFrom(pAmb, surface.bar);
    acc_ += dt_s; accP_ += pAmb * dt_s;
    if (acc_ < 1.0f) return;
    const Gas&  in = session.active && depth >= DIVE_END_M ? gas : GAS_AIR;
    const float p  = accP_ / acc_;
    ppO2 = in.ppO2(pAmb);
    engine.update(p, acc_, in);
    oxygen.update(in.ppO2(p), acc_, !session.active);
    fly.pass(acc_);
    if (!session.active && !lost) surface.follow(pAmb, acc_);
    session.update(depth, acc_);
    if (session.started) { safety.reset(); hadDeco = false; }
    if (lost) ascent.reset(); else ascent.add(depth, acc_);
    deco = engine.calculate(pAmb, surface.bar, session.active ? gas : GAS_AIR);
    if (session.active) {
      if (deco.in_deco) hadDeco = true;
      if (!lost) safety.update(depth, acc_, deco.in_deco);
    } else if (session.ended && session.worthKeeping()) {
      fly.dived(hadDeco, session.surface_s);
      gasUsed_ = true;
    } else if (gasUsed_ && fly.since_s > GAS_KEEP_S) { gas = GAS_AIR; gasUsed_ = false; }
    acc_ = accP_ = 0.0f;
  }
  // Seguir la misma inmersión tras un apagón bajo el agua; lost_s = lo que pudo pasar sin contar
  void resume(float pAmb, float time_s, float maxDepth, float lost_s) {
    engine.update(pAmb, lost_s, gas);
    ppO2 = gas.ppO2(pAmb);
    oxygen.update(ppO2, lost_s, false);
    session.active = true; session.time_s = time_s + lost_s; session.maxDepth = maxDepth;
    if (maxDepth >= SAFETY_FROM_M) safety.update(maxDepth, 0.0f, false);
    deco = engine.calculate(pAmb, surface.bar, gas);
  }
};

// Segundos que pudo estar apagado bajo el agua antes de seguir la misma inmersión. Sin reloj se supone lo que tarda en
// guardar y arrancar. Con reloj se sabe, pero más de un cuarto de hora ya no es un apagón: ha salido y ha vuelto a entrar.
inline float lostUnderwater(int64_t saved, int64_t now) {
  if (saved <= 0 || now < saved) return 45.0f;
  return fminf((float)(now - saved), 900.0f);
}

// Por orden de prioridad: gana el primero
enum Alert : uint8_t {
  ALERT_NONE = 0,
  ALERT_SENSOR,       // el sensor de presión no contesta
  ALERT_LEAK,         // agua dentro de la carcasa
  ALERT_CEILING,      // por encima del techo de descompresión
  ALERT_FAST,         // subida demasiado rápida
  ALERT_O2_HIGH,      // presión parcial de oxígeno peligrosa
  ALERT_FASTISH,      // subida algo rápida
  ALERT_O2,           // por debajo de la profundidad máxima del gas
  ALERT_CNS,          // mucho oxígeno acumulado
  ALERT_DECO,         // hay que parar
  ALERT_SAFETY,       // parada de seguridad
  ALERT_BATTERY,
  ALERT_NO_CLOCK,     // nitrógeno de la última inmersión sin descontar la superficie
};

struct AlertInput {
  bool  sensorLost = false, leak = false, diving = false;
  float depth = 0.0f, ascent = 0.0f, ppO2 = 0.0f;
  DecoResult deco = DECO_CLEAR;
  bool  safetyVisible = false, cnsHigh = false;
  bool  batteryLow = false, gapUnknown = false;
};

inline Alert chooseAlert(const AlertInput& in) {
  if (in.sensorLost) return ALERT_SENSOR;
  if (in.leak)       return ALERT_LEAK;
  if (in.diving) {
    if (in.deco.in_deco && in.depth < in.deco.ceiling_m - 0.2f) return ALERT_CEILING;
    if (in.depth > DIVE_START_M) {
      if (in.ascent > ASCENT_ALARM) return ALERT_FAST;
      if (in.ppO2 >= PPO2_ALARM)    return ALERT_O2_HIGH;
      if (in.ascent > ASCENT_WARN)  return ALERT_FASTISH;
      if (in.ppO2 > PPO2_MAX)       return ALERT_O2;
    }
    if (in.cnsHigh)       return ALERT_CNS;
    if (in.deco.in_deco)  return ALERT_DECO;
    if (in.safetyVisible) return ALERT_SAFETY;
  }
  if (in.batteryLow)                return ALERT_BATTERY;
  if (!in.diving && in.gapUnknown)  return ALERT_NO_CLOCK;
  return ALERT_NONE;
}
inline bool alertIsUrgent(Alert a) { return a >= ALERT_SENSOR && a <= ALERT_O2_HIGH; }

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
  static const uint32_t MAGIC = 0x42554333;   // "BUC3"
  uint32_t magic = 0;
  float    pN2[DECO_N];
  float    pSurf = 1.013f;
  float    pAmb = 1.013f;
  int64_t  utc = 0;          // cuándo se guardó; 0 = sin hora
  uint32_t dive_s = 0;
  float    maxDepth = 0.0f;
  uint16_t diveId = 0;
  uint8_t  inDive = 0;
  uint8_t  o2 = 0;           // % del gas elegido, 0 = aire; solo cuenta si se apagó buceando
  uint8_t  hadDeco = 0;
  uint8_t  flyWhy = 0;
  float    cns = 0.0f;
  double   fly_s = 0, since_s = NoFly::NEVER;

  bool valid() const {
    if (magic != MAGIC || !SurfacePressure::plausible(pSurf)) return false;
    if (!DiveCore::gasValid(o2) || !(cns >= 0.0f && cns < 1000.0f) || !(fly_s >= 0 && fly_s <= 24 * 3600.0) || !(since_s >= 0)) return false;
    for (int i = 0; i < DECO_N; i++) if (!(pN2[i] > 0.2f && pN2[i] < 10.0f)) return false;
    return true;
  }
};
