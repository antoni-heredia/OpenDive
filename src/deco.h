// Motor de descompresión Bühlmann ZHL-16C (compartimentos de N2)
// Sin Arduino, sin memoria dinámica: se compila igual en el ESP32 y en el PC (ver test/).
// Referencia: Bühlmann A.A. "Tauchmedizin" 5ª ed.; tabla ZH-L16C de Wikipedia.
//
// Trabaja con presiones absolutas en bar, no con metros: así vale en altitud y en agua dulce.
//
//   DecoEngine eng;
//   eng.init(pSurf);                           // saturado de aire en superficie
//   eng.update(pAmb, dt_s, gas);               // dt_s = tiempo REAL transcurrido, medido
//   DecoResult r = eng.calculate(pAmb, pSurf, gas);
#pragma once
#include <math.h>

static const int   DECO_N       = 16;
static const float DECO_PH2O    = 0.0627f;   // vapor de agua a 37 °C (bar)
static const float DECO_GF      = 0.85f;     // factor de gradiente (recreativo moderado)
static const float DECO_BAR_M   = 0.1005182f; // bar por metro de agua de mar (1025 kg/m3)
static const float DECO_STOP_M  = 3.0f;      // paradas cada 3 m
static const float DECO_ASC_MIN = 9.0f;      // velocidad de subida del plan (m/min)
static const float DECO_LN2     = 0.6931472f;
static const float NDL_MAX      = 999.0f;    // "sin límite"

// Gas que se respira: aire o nitrox. Para trimix harían falta otros 16 compartimentos de helio: no están.
struct Gas {
  float fO2;
  float fN2() const { return 1.0f - fO2; }
  float ppO2(float pAmb) const { return pAmb * fO2; }
  // Profundidad (m) a la que se llega a esa presión parcial de oxígeno
  float mod(float limit, float pSurf) const { return fmaxf(0.0f, (limit / fO2 - pSurf) / DECO_BAR_M); }
};
static const Gas GAS_AIR = {0.2098f};        // N2 + gases nobles = 0,7902

// Semiperiodos N2 (min) y coeficientes a (bar) y b
static const float DECO_HT[DECO_N] = {
    5.0f,   8.0f,  12.5f,  18.5f,  27.0f,  38.3f,  54.3f,  77.0f,
  109.0f, 146.0f, 187.0f, 239.0f, 305.0f, 390.0f, 498.0f, 635.0f
};
static const float DECO_A[DECO_N] = {
  1.1696f, 1.0000f, 0.8618f, 0.7562f, 0.6200f, 0.5043f, 0.4410f, 0.4000f,
  0.3750f, 0.3500f, 0.3295f, 0.3065f, 0.2835f, 0.2610f, 0.2480f, 0.2327f
};
static const float DECO_B[DECO_N] = {
  0.5578f, 0.6514f, 0.7222f, 0.7825f, 0.8126f, 0.8434f, 0.8693f, 0.8910f,
  0.9092f, 0.9222f, 0.9319f, 0.9403f, 0.9477f, 0.9544f, 0.9602f, 0.9653f
};

struct DecoResult {
  float ceiling_m;  // no subir por encima de esto (m); 0 = se puede salir
  float ndl_min;    // minutos que quedan sin descompresión; 0 si ya la hay
  bool  in_deco;
  float stop_m;     // parada: el techo llevado al múltiplo de 3 m más hondo
  int   stop_min;   // minutos en esa parada
  int   tts_min;    // minutos hasta la superficie, subida y paradas incluidas
};
static const DecoResult DECO_CLEAR = {0.0f, NDL_MAX, false, 0.0f, 0, 0};

class DecoEngine {
public:
  float pN2[DECO_N];  // presión parcial de N2 en cada tejido (bar)

  void init(float pSurf) {
    float p0 = (pSurf - DECO_PH2O) * GAS_AIR.fN2();
    for (int i = 0; i < DECO_N; i++) pN2[i] = p0;
  }

  // Ecuación de Haldane con el tiempo real transcurrido. Es exacta a presión constante, así que
  // vale igual para un segundo de buceo que para varias horas de superficie.
  void update(float pAmb, float dt_s, const Gas& gas) {
    if (!(dt_s > 0.0f)) return;
    float pAlv = (pAmb - DECO_PH2O) * gas.fN2();
    for (int i = 0; i < DECO_N; i++)
      pN2[i] += (pAlv - pN2[i]) * -expm1f(-DECO_LN2 / DECO_HT[i] * dt_s / 60.0f);
  }

  // Descuenta un intervalo en superficie que no se conocía al arrancar (el móvil da la hora más tarde).
  // start[] = tejidos con los que se arrancó; since_s = segundos desde entonces.
  // La ecuación es lineal: lo que sobraba al arrancar se ha ido reduciendo al mismo ritmo que todo.
  void creditGap(const float start[DECO_N], float gap_s, float since_s, float pSurf) {
    if (!(gap_s > 0.0f)) return;
    float pAlv = (pSurf - DECO_PH2O) * GAS_AIR.fN2();
    for (int i = 0; i < DECO_N; i++) {
      float k = DECO_LN2 / DECO_HT[i] / 60.0f;
      pN2[i] -= (start[i] - pAlv) * -expm1f(-k * gap_s) * expf(-k * since_s);
    }
  }

  // ¿Queda nitrógeno de más respecto a un cuerpo saturado en superficie?
  bool residual(float pSurf) const {
    float p0 = (pSurf - DECO_PH2O) * GAS_AIR.fN2();
    for (int i = 0; i < DECO_N; i++) if (pN2[i] > p0 + 0.02f) return true;
    return false;
  }

  // Carga de un tejido (%): 0 = saturado en superficie, 100 = el máximo con el que se puede salir
  float loading(int i, float pSurf) const {
    float p0 = (pSurf - DECO_PH2O) * GAS_AIR.fN2(), m = limitAt(i, pSurf);
    return pN2[i] > p0 ? (pN2[i] - p0) / (m - p0) * 100.0f : 0.0f;
  }

  // Techo en metros:  P_techo = (pN2 - GF·a) / (1 + GF·(1/b - 1))
  float ceiling(float pSurf) const {
    float c = 0.0f;
    for (int i = 0; i < DECO_N; i++) {
      float p = (pN2[i] - DECO_GF * DECO_A[i]) / (1.0f + DECO_GF * (1.0f / DECO_B[i] - 1.0f));
      if (p > c) c = p;
    }
    return c > pSurf ? (c - pSurf) / DECO_BAR_M : 0.0f;
  }

  // Minutos hasta que algún tejido llegue al máximo admitido en superficie
  float ndl(float pAmb, float pSurf, const Gas& gas) const {
    float pAlv = (pAmb - DECO_PH2O) * gas.fN2();
    float best = NDL_MAX;
    for (int i = 0; i < DECO_N; i++) {
      float mSurf = limitAt(i, pSurf);
      if (pN2[i] >= mSurf) return 0.0f;
      if (pAlv <= mSurf) continue;             // a esta presión nunca llega
      float t = -log1pf(-(mSurf - pN2[i]) / (pAlv - pN2[i])) * DECO_HT[i] / DECO_LN2;
      if (t < best) best = t;
    }
    return best;
  }

  DecoResult calculate(float pAmb, float pSurf, const Gas& gas) const {
    DecoResult r = DECO_CLEAR;
    r.ceiling_m = ceiling(pSurf);
    r.ndl_min   = ndl(pAmb, pSurf, gas);
    r.in_deco   = r.ceiling_m > 0.0f;
    if (r.in_deco) { r.ndl_min = 0.0f; plan(pAmb, pSurf, gas, r); }
    return r;
  }

private:
  // Presión de N2 máxima admitida en el tejido i con esa presión ambiente
  static float limitAt(int i, float p) { return p + DECO_GF * (DECO_A[i] + p * (1.0f / DECO_B[i] - 1.0f)); }

  static float stopFor(float ceiling_m) {
    return ceiling_m > 0.0f ? ceilf(ceiling_m / DECO_STOP_M) * DECO_STOP_M : 0.0f;
  }

  // Simula la subida con una copia de los tejidos, minuto a minuto en cada parada
  void plan(float pAmb, float pSurf, const Gas& gas, DecoResult& r) const {
    DecoEngine e = *this;
    float depth = (pAmb - pSurf) / DECO_BAR_M;
    if (depth < 0.0f) depth = 0.0f;
    float total = 0.0f;
    float stop  = stopFor(r.ceiling_m);
    r.stop_m = stop;
    bool first = true;
    while (stop > 0.0f && total < 300.0f) {
      if (depth > stop) {                      // subir hasta la parada
        float t = (depth - stop) / DECO_ASC_MIN;
        e.update(pSurf + (depth + stop) * 0.5f * DECO_BAR_M, t * 60.0f, gas);
        total += t;
      }
      depth = stop;
      float next = stop - DECO_STOP_M;
      int mins = 0;
      while (e.ceiling(pSurf) > next && total < 300.0f) {
        e.update(pSurf + stop * DECO_BAR_M, 60.0f, gas);
        mins++; total += 1.0f;
      }
      if (first) { r.stop_min = mins > 0 ? mins : 1; first = false; }
      stop = next;
    }
    total += depth / DECO_ASC_MIN;
    r.tts_min = (int)ceilf(total);
  }
};
