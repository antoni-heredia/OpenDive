// Pruebas en el PC, sin placa:  pio test -e pc
#include <unity.h>
#include <math.h>
#include <string>
#include <vector>
#include "deco.h"
#include "dive.h"
#include "ms5837.h"
#include "power.h"
#include "rv3028.h"
#include "divelog.h"

void setUp() {}
void tearDown() {}

static const float SEA = 1.013f;
static float at(float m, float surf = SEA) { return surf + m * DECO_BAR_M; }

// Referencia aparte, en doble precisión y con pasos de 10 ms
struct Ref {
  double p[DECO_N];
  Ref(double surf = SEA) { for (double& x : p) x = (surf - 0.0627) * 0.7902; }
  void run(double pAmb, double s) {
    double alv = (pAmb - 0.0627) * 0.7902;
    for (int i = 0; i < DECO_N; i++) {
      double k = log(2.0) / DECO_HT[i] / 60.0 * 0.01;
      for (long n = 0; n < (long)(s * 100); n++) p[i] += (alv - p[i]) * k;
    }
  }
};

void test_tejidos_contra_referencia() {
  Ref r; DecoEngine e; e.init(SEA);
  r.run(at(30), 1200); for (int i = 0; i < 1200; i++) e.update(at(30), 1.0f, GAS_AIR);
  r.run(at(5), 600);   for (int i = 0; i < 600; i++)  e.update(at(5), 1.0f, GAS_AIR);
  for (int i = 0; i < DECO_N; i++) TEST_ASSERT_FLOAT_WITHIN(0.002f, (float)r.p[i], e.pN2[i]);
}

// El fallo que había: cada vuelta tarda ~140 ms y se contaban 100
void test_tiempo_real_con_vueltas_irregulares() {
  DiveCore a, b;
  a.engine.init(SEA); b.engine.init(SEA);
  double t = 0; unsigned seed = 7; float limitA = 0, limitB = 0;
  while (t < 3600) {
    seed = seed * 1103515245 + 12345; float dt = 0.10f + (seed >> 16) % 80 / 1000.0f;
    t += dt; a.feed(at(18), dt, false);
    if (!limitA && a.deco.in_deco) limitA = t / 60;
  }
  for (int i = 0; i < 3600; i++) { b.feed(at(18), 1.0f, false); if (!limitB && b.deco.in_deco) limitB = i / 60.0f; }
  TEST_ASSERT_FLOAT_WITHIN(0.1f, limitB, limitA);
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 42.5f, limitA);
}

void test_limites_sin_descompresion() {
  const float T[][2] = {{12, 121}, {18, 42.5f}, {21, 28}, {24, 20}, {30, 12}, {40, 6.8f}};
  DecoEngine e; e.init(SEA);
  for (auto& x : T) TEST_ASSERT_FLOAT_WITHIN(x[1] * 0.04f + 0.1f, x[1], e.ndl(at(x[0]), SEA, GAS_AIR));
  TEST_ASSERT_EQUAL_FLOAT(NDL_MAX, e.ndl(SEA, SEA, GAS_AIR));
}

void test_el_limite_anunciado_se_cumple() {
  DecoEngine e; e.init(SEA);
  float n = e.ndl(at(25), SEA, GAS_AIR);
  e.update(at(25), n * 60 - 5, GAS_AIR); TEST_ASSERT_FALSE(e.calculate(at(25), SEA, GAS_AIR).in_deco);
  e.update(at(25), 10, GAS_AIR);         TEST_ASSERT_TRUE(e.calculate(at(25), SEA, GAS_AIR).in_deco);
}

// Seguir el plan debe dejar salir sin saltarse nunca el techo
void test_plan_de_paradas() {
  for (float d : {30.0f, 40.0f}) for (int m : {20, 35, 60}) {
    DecoEngine e; e.init(SEA); e.update(at(d), m * 60, GAS_AIR);
    DecoResult r = e.calculate(at(d), SEA, GAS_AIR);
    TEST_ASSERT_TRUE(r.in_deco && r.stop_min >= 1 && r.tts_min > r.stop_min);
    float depth = d, total = 0;
    while (r.in_deco) {
      if (depth > r.stop_m) { float t = (depth - r.stop_m) / DECO_ASC_MIN; e.update(at((depth + r.stop_m) / 2), t * 60, GAS_AIR); total += t; depth = r.stop_m; }
      else { e.update(at(depth), 60, GAS_AIR); total += 1; }
      r = e.calculate(at(depth), SEA, GAS_AIR);
      TEST_ASSERT_TRUE(r.ceiling_m <= depth + 0.01f);
      TEST_ASSERT_TRUE(total < 300);
    }
    DecoEngine f; f.init(SEA); f.update(at(d), m * 60, GAS_AIR);
    TEST_ASSERT_INT_WITHIN(3, (int)ceilf(total + depth / DECO_ASC_MIN), f.calculate(at(d), SEA, GAS_AIR).tts_min);
  }
}

void test_segunda_inmersion_cuenta_la_primera() {
  DecoEngine e; e.init(SEA);
  float fresh = e.ndl(at(18), SEA, GAS_AIR);
  e.update(at(18), 40 * 60, GAS_AIR); e.update(SEA, 3600, GAS_AIR);
  TEST_ASSERT_TRUE(e.residual(SEA));
  float second = e.ndl(at(18), SEA, GAS_AIR);
  TEST_ASSERT_TRUE(second < fresh - 2);
  e.update(SEA, 72 * 3600, GAS_AIR);
  TEST_ASSERT_FALSE(e.residual(SEA));
  TEST_ASSERT_FLOAT_WITHIN(0.3f, fresh, e.ndl(at(18), SEA, GAS_AIR));
}

// Apagar 2 h, encender sin hora, bucear 10 min y entonces abrir el móvil = haberlo sabido desde el principio
void test_descontar_superficie_mas_tarde() {
  DecoEngine know; know.init(SEA); know.update(at(25), 1500, GAS_AIR);
  DecoEngine late = know; float start[DECO_N]; memcpy(start, know.pN2, sizeof(start));
  know.update(SEA, 7200, GAS_AIR);
  auto dive = [](DecoEngine& e) { e.update(SEA, 300, GAS_AIR); e.update(at(15), 600, GAS_AIR); };
  dive(know); dive(late);
  TEST_ASSERT_TRUE(late.pN2[3] > know.pN2[3]);            // sin hora, del lado seguro
  late.creditGap(start, 7200, 900, SEA);
  for (int i = 0; i < DECO_N; i++) TEST_ASSERT_FLOAT_WITHIN(0.001f, know.pN2[i], late.pN2[i]);
}

void test_altitud() {
  DecoEngine sea, lake; sea.init(SEA); lake.init(0.90f);
  TEST_ASSERT_TRUE(lake.ndl(at(18, 0.90f), 0.90f, GAS_AIR) < sea.ndl(at(18), SEA, GAS_AIR) - 3);
}

void test_nitrox_alarga_el_limite() {
  DecoEngine e; e.init(SEA); Gas ean32 = {0.32f};
  TEST_ASSERT_TRUE(e.ndl(at(25), SEA, ean32) > e.ndl(at(25), SEA, GAS_AIR) * 1.4f);
  for (float d : {18.0f, 24.0f, 30.0f}) {     // profundidad equivalente en aire: el mismo nitrógeno, el mismo límite
    float pEq = (at(d) - DECO_PH2O) * 0.68f / GAS_AIR.fN2() + DECO_PH2O;
    TEST_ASSERT_FLOAT_WITHIN(0.1f, e.ndl(pEq, SEA, GAS_AIR), e.ndl(at(d), SEA, ean32));
  }
}

void test_profundidad_maxima_del_gas() {
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 33.4f, Gas{0.32f}.mod(PPO2_MAX, SEA));   // tablas: 33 m
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 28.6f, Gas{0.36f}.mod(PPO2_MAX, SEA));   // 28 m
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 24.7f, Gas{0.40f}.mod(PPO2_MAX, SEA));   // 24 m
  TEST_ASSERT_FLOAT_WITHIN(0.002f, 1.4f, Gas{0.32f}.ppO2(at(Gas{0.32f}.mod(PPO2_MAX, SEA))));
}

static void dive(DiveCore& c, float m, int minutes) {
  for (int i = 0; i < minutes * 60; i++) c.feed(at(m), 1, false);
}

void test_nitrox_solo_bajo_el_agua() {
  DiveCore n, a; n.engine.init(SEA); a.engine.init(SEA);
  TEST_ASSERT_FALSE(n.setGas(21)); TEST_ASSERT_FALSE(n.setGas(41)); TEST_ASSERT_FALSE(n.setGas(-1));
  TEST_ASSERT_TRUE(n.setGas(32)); TEST_ASSERT_EQUAL(32, DiveCore::gasPercent(n.gas));
  dive(n, 0, 600);                                             // esperar en el barco con el nitrox puesto
  for (int i = 0; i < DECO_N; i++) TEST_ASSERT_FLOAT_WITHIN(0.001f, a.engine.pN2[i], n.engine.pN2[i]);
  dive(n, 25, 20); dive(a, 25, 20);
  TEST_ASSERT_TRUE(n.deco.ndl_min > a.deco.ndl_min + 10);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.128f, n.ppO2);
  TEST_ASSERT_FALSE(n.setGas(0)); TEST_ASSERT_EQUAL(32, DiveCore::gasPercent(n.gas));   // buceando no se cambia
  dive(n, 0, 20); TEST_ASSERT_EQUAL(32, DiveCore::gasPercent(n.gas));                   // salir un rato no lo pierde
  dive(n, 0, 12); TEST_ASSERT_EQUAL(0, DiveCore::gasPercent(n.gas));                    // pero para la siguiente, aire
  TEST_ASSERT_TRUE(n.setGas(36)); dive(n, 0, 60); TEST_ASSERT_EQUAL(36, DiveCore::gasPercent(n.gas));   // recién elegido, se queda
}

void test_reloj_de_oxigeno() {
  OxygenClock o;
  for (int i = 0; i < 45 * 60; i++) o.update(1.6f, 1, false);  TEST_ASSERT_FLOAT_WITHIN(0.3f, 100, o.pct);
  for (int i = 0; i < 90 * 60; i++) o.update(0.21f, 1, true);  TEST_ASSERT_FLOAT_WITHIN(0.3f, 50, o.pct);
  OxygenClock b; for (int i = 0; i < 75 * 60; i++) b.update(1.4f, 1, false); TEST_ASSERT_FLOAT_WITHIN(0.2f, 50, b.pct);
  // descontar tres horas apagado, sabiéndolo una hora después de encender = haberlas contado
  OxygenClock x, y; x.pct = y.pct = 60;
  y.update(0.21f, 3 * 3600, true); y.update(0.21f, 3600, true);
  x.update(0.21f, 3600, true); x.creditGap(60, 3 * 3600, 3600); TEST_ASSERT_FLOAT_WITHIN(0.01f, y.pct, x.pct);
  for (float p = 0.5f; p < 2.1f; p += 0.05f) TEST_ASSERT_TRUE(OxygenClock::limitMin(p) >= OxygenClock::limitMin(p + 0.05f));
}

void test_tiempo_para_volar() {
  DiveCore c; c.engine.init(SEA); const double H = 3600;
  dive(c, 0, 5); TEST_ASSERT_TRUE(c.fly.left_s == 0);
  dive(c, 15, 30); dive(c, 0, 4);                              // una suelta: 12 h desde que se sale
  TEST_ASSERT_EQUAL(NoFly::SINGLE, c.fly.why); TEST_ASSERT_FLOAT_WITHIN(3, 12 * H - 240, c.fly.left_s);
  dive(c, 0, 120); dive(c, 12, 30); dive(c, 0, 4);             // otra el mismo día: 18 h
  TEST_ASSERT_EQUAL(NoFly::REPEATED, c.fly.why); TEST_ASSERT_FLOAT_WITHIN(3, 18 * H - 240, c.fly.left_s);
  dive(c, 30, 40); dive(c, 5, 40); dive(c, 0, 4);              // con descompresión: 24 h
  TEST_ASSERT_EQUAL(NoFly::DECO, c.fly.why); TEST_ASSERT_FLOAT_WITHIN(3, 24 * H - 240, c.fly.left_s);
  dive(c, 0, 2 * 60); dive(c, 6, 10); dive(c, 0, 4);           // una corta después no la acorta
  TEST_ASSERT_EQUAL(NoFly::DECO, c.fly.why); TEST_ASSERT_FLOAT_WITHIN(5, 24 * H - 240 - 7200 - 840, c.fly.left_s);
  dive(c, 0, 24 * 60); TEST_ASSERT_TRUE(c.fly.left_s == 0); TEST_ASSERT_EQUAL(NoFly::NONE, c.fly.why);

  NoFly f; f.dived(false, 0); f.pass(47 * H); f.dived(false, 0); TEST_ASSERT_EQUAL(NoFly::REPEATED, f.why);
  NoFly g; g.dived(false, 0); g.pass(49 * H); g.dived(false, 0); TEST_ASSERT_EQUAL(NoFly::SINGLE, g.why);
}

void test_volar_con_el_aparato_apagado() {
  NoFly a; a.left_s = 18 * 3600; a.since_s = 0; a.why = NoFly::REPEATED;        // lo guardado al apagar
  a.pass(600); a.creditGap(10 * 3600); TEST_ASSERT_FLOAT_WITHIN(1, 8 * 3600 - 600, a.left_s);
  // se bucea antes de saber la hora: lo que estuvo apagado no puede acortar la espera de esta inmersión
  NoFly b; b.left_s = 100; b.since_s = 0; b.why = NoFly::SINGLE;
  b.pass(3600); b.dived(false, 180); double w = b.left_s; b.creditGap(72 * 3600.0); TEST_ASSERT_TRUE(b.left_s == w);
}

// Apagarlo nada más salir, antes de los 3 min: la inmersión cuenta y el tiempo apagado se descuenta
void test_volar_apagado_al_salir() {
  NoFly a; a.divedBeforeOff(false); TEST_ASSERT_EQUAL(NoFly::SINGLE, a.why); TEST_ASSERT_TRUE(a.left_s == 12 * 3600.0);
  a.creditGap(5 * 3600); TEST_ASSERT_FLOAT_WITHIN(1, 7 * 3600, a.left_s);
  NoFly b; b.divedBeforeOff(true); TEST_ASSERT_EQUAL(NoFly::DECO, b.why);
}

void test_presion_de_superficie() {
  SurfacePressure s; s.bar = 1.013f;
  for (int i = 0; i < 600; i++) s.follow(1.005f, 1);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.005f, s.bar);
  for (int i = 0; i < 600; i++) s.follow(1.09f, 1);         // a 80 cm de profundidad: no es el tiempo
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.005f, s.bar);
  float p = 0.90f; s.bar = p;                             // bajar 1000 m en coche en 20 min
  for (int i = 0; i < 1200; i++) { p += 0.113f / 1200; s.follow(p, 1); }
  for (int i = 0; i < 300; i++) s.follow(p, 1);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.013f, s.bar);
}

// Durmiendo se mide cada 3 s: el descenso de un avión no puede parecer una inmersión
void test_dormido_en_un_avion() {
  for (float step : {1.0f, 3.05f}) {
    DiveCore c; c.surface.bar = 0.76f; c.engine.init(0.76f);
    float p = 0.76f, worst = 0;
    for (float t = 0; t < 20 * 60; t += step) { p += 0.253f / 1200 * step; c.feed(p, step, false); worst = fmaxf(worst, c.depth); }
    TEST_ASSERT_FALSE(c.session.active); TEST_ASSERT_TRUE(worst < WAKE_DEPTH_M);
    for (float t = 0; t < 600; t += step) c.feed(p, step, false);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, p, c.surface.bar);
  }
}

// Entrar en el agua dormido: se nota en la primera medida y el nitrógeno es el mismo que despierto
void test_empezar_a_bucear_dormido() {
  DiveCore a, b; a.engine.init(SEA); b.engine.init(SEA);
  auto depth = [](float t) { return t < 100 ? 0.0f : fminf((t - 100) * 0.35f, 25.0f); };   // 21 m/min
  for (float t = 1; t <= 700; t += 1) a.feed(at(depth(t)), 1, false);
  float t = 0, woke = 0; bool asleep = true;
  while (t < 700) {
    float dt = asleep ? 3.04f : 1.0f; t += dt; b.feed(at(depth(t)), dt, false);
    if (asleep && b.depth > WAKE_DEPTH_M) { asleep = false; woke = depth(t); }
  }
  TEST_ASSERT_TRUE(woke > 0 && woke < 1.6f);
  TEST_ASSERT_TRUE(b.session.active); TEST_ASSERT_FLOAT_WITHIN(4, a.session.time_s, b.session.time_s);
  for (int i = 0; i < DECO_N; i++) TEST_ASSERT_FLOAT_WITHIN(0.006f, a.engine.pN2[i], b.engine.pN2[i]);
}

void test_velocidad_de_subida() {
  AscentRate a; float d = 20;
  for (int i = 0; i < 12; i++) { a.add(d, 1.1f); d -= 10.0f / 60 * 1.1f; }
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 10.0f, a.rate());
  AscentRate b;                                           // levantar el brazo medio metro
  float worst = 0;
  for (int i = 0; i < 40; i++) { float x = i < 20 ? 15.0f : 14.5f; b.add(x, 1.0f); worst = fmaxf(worst, b.rate()); }
  TEST_ASSERT_TRUE(worst < ASCENT_WARN);
  for (int i = 0; i < 10; i++) b.add(20.0f + i * 0.3f, 1.0f);
  TEST_ASSERT_TRUE(b.rate() < 0);
}

void test_parada_de_seguridad() {
  SafetyStop s;
  for (int i = 0; i < 100; i++) s.update(8, 1, false);
  TEST_ASSERT_FALSE(s.armed());                           // a 8 m no toca
  s.update(12, 1, false); TEST_ASSERT_TRUE(s.armed()); TEST_ASSERT_FALSE(s.visible(12));
  for (int i = 0; i < 100; i++) s.update(5, 1, false);
  TEST_ASSERT_TRUE(s.visible(5)); TEST_ASSERT_FLOAT_WITHIN(0.1f, 80, s.left());
  for (int i = 0; i < 50; i++) s.update(2, 1, false);     // demasiado arriba: se para la cuenta
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 80, s.left());
  for (int i = 0; i < 81; i++) s.update(5, 1, false);
  TEST_ASSERT_TRUE(s.done()); TEST_ASSERT_FALSE(s.visible(5));
  s.update(15, 1, false); TEST_ASSERT_FALSE(s.done());    // volver a bajar obliga a repetirla
}

void test_inicio_y_fin() {
  DiveSession s;
  s.update(0.8f, 1); TEST_ASSERT_FALSE(s.active);
  s.update(1.2f, 1); TEST_ASSERT_TRUE(s.active && s.started);
  for (int i = 0; i < 600; i++) s.update(10, 1);
  for (int i = 0; i < 120; i++) s.update(0, 1);           // asomar 2 min no la termina
  TEST_ASSERT_TRUE(s.active); TEST_ASSERT_FLOAT_WITHIN(1, 600, s.shown());
  for (int i = 0; i < 60; i++) s.update(5, 1);
  for (int i = 0; i < 180; i++) s.update(0.2f, 1);
  TEST_ASSERT_FALSE(s.active); TEST_ASSERT_TRUE(s.ended);
  TEST_ASSERT_FLOAT_WITHIN(2, 780, s.time_s); TEST_ASSERT_TRUE(s.worthKeeping());
}

void test_prioridad_de_avisos() {
  AlertInput in; TEST_ASSERT_EQUAL(ALERT_NONE, chooseAlert(in));
  in.gapUnknown = true; TEST_ASSERT_EQUAL(ALERT_NO_CLOCK, chooseAlert(in));
  in.diving = true; in.depth = 5; TEST_ASSERT_EQUAL(ALERT_NONE, chooseAlert(in));
  in.safetyVisible = true; TEST_ASSERT_EQUAL(ALERT_SAFETY, chooseAlert(in));
  in.deco.in_deco = true; in.deco.ceiling_m = 2.4f; in.deco.stop_m = 3; TEST_ASSERT_EQUAL(ALERT_DECO, chooseAlert(in));
  in.ascent = 10; TEST_ASSERT_EQUAL(ALERT_FASTISH, chooseAlert(in));
  in.ascent = 0; in.cnsHigh = true; TEST_ASSERT_EQUAL(ALERT_CNS, chooseAlert(in));
  in.ppO2 = 1.45f; TEST_ASSERT_EQUAL(ALERT_O2, chooseAlert(in)); TEST_ASSERT_FALSE(alertIsUrgent(ALERT_O2));
  in.ppO2 = 1.62f; TEST_ASSERT_EQUAL(ALERT_O2_HIGH, chooseAlert(in)); TEST_ASSERT_TRUE(alertIsUrgent(ALERT_O2_HIGH));
  in.ascent = 15; TEST_ASSERT_EQUAL(ALERT_FAST, chooseAlert(in));
  in.depth = 2; TEST_ASSERT_EQUAL(ALERT_CEILING, chooseAlert(in));
  in.sensorLost = true; TEST_ASSERT_EQUAL(ALERT_SENSOR, chooseAlert(in));
}

void test_sensor_perdido_sigue_contando() {
  DiveCore a, b; a.engine.init(SEA); b.engine.init(SEA);
  for (int i = 0; i < 600; i++) { a.feed(at(20), 1, false); b.feed(at(20), 1, i > 300); }
  TEST_ASSERT_EQUAL_FLOAT(a.engine.pN2[2], b.engine.pN2[2]);
  TEST_ASSERT_TRUE(b.session.active); TEST_ASSERT_FLOAT_WITHIN(1, 599, b.session.time_s);
}

void test_seguir_tras_un_apagon() {
  DiveCore a, b; a.engine.init(SEA); b.engine.init(SEA);
  a.setGas(32); b.setGas(32);
  for (int i = 0; i < 1200; i++) a.feed(at(22), 1, false);
  b.oxygen.pct = a.oxygen.pct;
  memcpy(b.engine.pN2, a.engine.pN2, sizeof(a.engine.pN2));
  b.resume(at(22), a.session.time_s, a.session.maxDepth, 45);
  TEST_ASSERT_TRUE(b.session.active && b.safety.armed());
  TEST_ASSERT_FLOAT_WITHIN(1.5f, a.deco.ndl_min, b.deco.ndl_min);   // desde el primer instante
  b.feed(at(22), 1, false);
  for (int i = 0; i < 46; i++) a.feed(at(22), 1, false);  // el mismo buceo, sin apagón
  TEST_ASSERT_FLOAT_WITHIN(1.0f, a.session.time_s, b.session.time_s);
  for (int i = 0; i < DECO_N; i++) TEST_ASSERT_FLOAT_WITHIN(0.0005f, a.engine.pN2[i], b.engine.pN2[i]);
  TEST_ASSERT_FLOAT_WITHIN(0.02f, a.oxygen.pct, b.oxygen.pct);
}

void test_apagon_con_reloj() {
  const int64_t T = 1798600000;
  TEST_ASSERT_EQUAL_FLOAT(45, lostUnderwater(T, 0));              // sin hora
  TEST_ASSERT_EQUAL_FLOAT(45, lostUnderwater(0, T));
  TEST_ASSERT_EQUAL_FLOAT(45, lostUnderwater(T, T - 10));         // un reloj que va para atrás no vale
  TEST_ASSERT_EQUAL_FLOAT(130, lostUnderwater(T, T + 130));
  TEST_ASSERT_EQUAL_FLOAT(900, lostUnderwater(T, T + 7200));
}

void test_reloj() {
  uint8_t b[4]; Rv3028Math::toBytes(1798600000u, b);
  TEST_ASSERT_EQUAL_HEX8(0x6B, b[3]); TEST_ASSERT_EQUAL_UINT32(1798600000u, Rv3028Math::fromBytes(b));
  // de fábrica: 37h = x001 0000 y 35h = 1100 0000. Se conserva el bit 7, que es del ajuste del cristal
  TEST_ASSERT_EQUAL_HEX8(0x9C, Rv3028Math::backup(0x90)); TEST_ASSERT_EQUAL_HEX8(0x1C, Rv3028Math::backup(0x10));
  TEST_ASSERT_EQUAL_HEX8(0x1C, Rv3028Math::backup(0x7F));         // cargador y avisos, apagados
  TEST_ASSERT_EQUAL_HEX8(0x40, Rv3028Math::clkout(0xC0));
  TEST_ASSERT_FALSE(Rv3028Math::trusted(0, 0)); TEST_ASSERT_FALSE(Rv3028Math::trusted(946684800, 0));
  TEST_ASSERT_TRUE(Rv3028Math::trusted(1798600000, 0)); TEST_ASSERT_TRUE(Rv3028Math::trusted(1798600000, 1798500000));
  TEST_ASSERT_FALSE(Rv3028Math::trusted(1798500000, 1798600000)); // va por detrás de lo último guardado
}

void test_ahorro() {
  const uint32_t T0 = 0xFFFFFFFFu - 30000;                        // con millis() a punto de dar la vuelta
  PowerPlan p; p.portal(T0);
  TEST_ASSERT_EQUAL(100, p.light(T0 + 299000, false)); TEST_ASSERT_TRUE(p.wifi(T0 + 299000));
  TEST_ASSERT_FALSE(p.wifi(T0 + 300000));                         // 5 min sin usarlo
  TEST_ASSERT_EQUAL(100, p.light(T0 + 340000, false));            // y un minuto más de pantalla
  TEST_ASSERT_EQUAL(25, p.light(T0 + 350000, false)); TEST_ASSERT_EQUAL(0, p.light(T0 + 360000, false));
  p.use(T0 + 400000); TEST_ASSERT_EQUAL(100, p.light(T0 + 401000, false));
  for (uint32_t t = 0; t < 3600000; t += 1000) TEST_ASSERT_EQUAL(100, p.light(T0 + 401000 + t, true));   // buceando, siempre
  TEST_ASSERT_EQUAL(100, p.light(T0 + 4010000, false));
  p.portal(5000); p.wifiOff(); TEST_ASSERT_FALSE(p.wifi(5001));
}

void test_agua_o_golpecitos() {
  WetOrTap w; uint32_t t = 1000; int taps = 0;
  auto run = [&](uint32_t ms, bool low, bool ours) { for (uint32_t e = t + ms; t < e; t += 50) taps += w.update(low, false, ours, t); };
  run(3000, false, false); TEST_ASSERT_EQUAL(0, taps);
  run(150, true, true); run(2000, false, false); TEST_ASSERT_EQUAL(1, taps); TEST_ASSERT_FALSE(w.wet());
  taps += w.update(false, true, false, t); TEST_ASSERT_EQUAL(2, taps);          // tan corto que solo quedó la marca
  run(1900, true, false); run(100, false, false); TEST_ASSERT_FALSE(w.wet());   // una gota que pasa
  taps = 0; run(2100, true, false); TEST_ASSERT_TRUE(w.wet()); TEST_ASSERT_EQUAL(0, taps);
  run(5000, false, false); TEST_ASSERT_TRUE(w.wet());                           // el aviso se queda
  WetOrTap v; v.ignore(500); TEST_ASSERT_FALSE(v.update(true, true, true, 600)); // el que despierta no enciende también el WiFi
  TEST_ASSERT_TRUE(v.update(true, true, true, 1400));
  WetOrTap x; x.update(true, false, false, 90000); TEST_ASSERT_FALSE(x.wet());  // al encender no da agua sin esperar
}

void test_estado_guardado() {
  SavedState s; TEST_ASSERT_FALSE(s.valid());
  s.magic = SavedState::MAGIC; for (float& p : s.pN2) p = 0.75f; TEST_ASSERT_TRUE(s.valid());
  s.o2 = 32; TEST_ASSERT_TRUE(s.valid()); s.o2 = 60; TEST_ASSERT_FALSE(s.valid()); s.o2 = 0;
  s.fly_s = NAN; TEST_ASSERT_FALSE(s.valid()); s.fly_s = 0;
  s.pN2[4] = NAN; TEST_ASSERT_FALSE(s.valid());
}

void test_sensor_ejemplo_de_la_hoja_de_datos() {
  uint16_t C[7] = {0, 34982, 36352, 20328, 22354, 26646, 26146};
  float bar, t; Ms5837Math::convert(C, 4958179, 6815414, bar, t);
  TEST_ASSERT_FLOAT_WITHIN(0.02f, 19.81f, t); TEST_ASSERT_FLOAT_WITHIN(0.005f, 3.9998f, bar);
  C[0] |= Ms5837Math::crc4(C) << 12; TEST_ASSERT_TRUE(Ms5837Math::promOk(C));
  C[3] ^= 4; TEST_ASSERT_FALSE(Ms5837Math::promOk(C));
  uint16_t zero[7] = {0}, ones[7]; memset(ones, 0xFF, sizeof(ones));
  TEST_ASSERT_FALSE(Ms5837Math::promOk(zero)); TEST_ASSERT_FALSE(Ms5837Math::promOk(ones));
  Median3 m; m.add(2.0f); m.add(2.01f); TEST_ASSERT_EQUAL_FLOAT(2.01f, m.add(25.0f)); TEST_ASSERT_EQUAL_FLOAT(2.02f, m.add(2.02f));
}

struct Str : Sink { std::string s; void write(const char* p, size_t n) override { s.append(p, n); } };

void test_registro() {
  LogRow r; char b[64];
  TEST_ASSERT_TRUE(r.parse("125,12.3,16.5,271,38,0.0")); TEST_ASSERT_EQUAL(125, r.t); TEST_ASSERT_EQUAL_FLOAT(38, r.ndl);
  r.print(b, sizeof(b)); TEST_ASSERT_EQUAL_STRING("125,12.3,16.5,271,38,0.0", b);
  LogRow o; TEST_ASSERT_TRUE(o.parse("5,3.0,24.5,90.0")); TEST_ASSERT_EQUAL_FLOAT(0, o.ceiling);
  TEST_ASSERT_FALSE(o.parse(LOG_HEADER)); TEST_ASSERT_FALSE(o.parse("5,3.0"));

  DiveStats s; LogRow w; w.temp = 16;
  for (int i = 0; i < 700; i++) {                         // 10 min a 20 m, asoma 20 s, 5 min a 5 m y 3 min fuera
    w.t = i * 5; w.depth = i < 120 ? 20 : i < 124 ? 0 : i < 184 ? 5 : 0; w.heading = i % 2 ? 350 : 10;
    if (i < 220) s.add(w);
  }
  TEST_ASSERT_EQUAL(183 * 5, s.end_t); TEST_ASSERT_EQUAL(184, s.rows);
  TEST_ASSERT_EQUAL_FLOAT(20, s.maxDepth); TEST_ASSERT_EQUAL_FLOAT(5, s.minDepth);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, (120 * 20 + 60 * 5) / 184.0f, s.avgDepth());
  float h = s.avgHeading(); TEST_ASSERT_TRUE(h < 2 || h > 358);
  TEST_ASSERT_TRUE(s.miniN >= 24 && s.miniN <= 48);
}

void test_ficha_y_exportacion() {
  DiveMeta m; m.id = 12;
  m.setSite("La \"Herradura\" & <cueva>\n"); m.setStart("2026-12-30T10:05"); m.safety = 1; m.o2 = 32; m.cns = 14;
  char b[224]; m.print(b, sizeof(b));
  DiveMeta c; c.id = 12; char* p = strtok(b, "\n"); while (p) { c.readLine(p); p = strtok(nullptr, "\n"); }
  TEST_ASSERT_EQUAL_STRING(m.site, c.site); TEST_ASSERT_EQUAL_STRING(m.start, c.start); TEST_ASSERT_EQUAL(1, c.safety);
  TEST_ASSERT_EQUAL(32, c.o2); TEST_ASSERT_EQUAL(14, c.cns);
  c.setStart("ayer"); TEST_ASSERT_EQUAL_STRING("", c.start);
  std::string lng(62, 'a'); lng += "ñoño"; c.setSite(lng.c_str()); TEST_ASSERT_EQUAL(62, strlen(c.site));
  c.setStartUtc(1798624800, 60); TEST_ASSERT_EQUAL_STRING("2026-12-30T11:00", c.start);

  DiveStats s; LogRow r; Str j, u; uddfOpen(u, 1ULL << 32); uddfSite(u, m); uddfDiveOpen(u, m);
  for (int i = 0; i < 5; i++) { r.t = i * 5; r.depth = 3 + i; r.temp = 16; s.add(r); uddfSample(u, m, r, i == 0); }
  uddfDiveClose(u, s); jsonDive(j, m, s);
  TEST_ASSERT_TRUE(j.s.find("La \\\"Herradura\\\" & <cueva>\"") != std::string::npos);
  TEST_ASSERT_TRUE(u.s.find("La &quot;Herradura&quot; &amp; &lt;cueva&gt;") != std::string::npos);
  TEST_ASSERT_TRUE(u.s.find("<datetime>2026-12-30T10:05:00</datetime>") != std::string::npos);
  TEST_ASSERT_TRUE(u.s.find("<mix id=\"gas-32\"><name>EAN32</name><o2>0.32</o2><n2>0.68</n2>") != std::string::npos);
  TEST_ASSERT_TRUE(u.s.find("<divetime>0</divetime><switchmix ref=\"gas-32\"/>") != std::string::npos);
  TEST_ASSERT_TRUE(j.s.find("\"o2\":32,\"cns\":14") != std::string::npos);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_tejidos_contra_referencia);
  RUN_TEST(test_tiempo_real_con_vueltas_irregulares);
  RUN_TEST(test_limites_sin_descompresion);
  RUN_TEST(test_el_limite_anunciado_se_cumple);
  RUN_TEST(test_plan_de_paradas);
  RUN_TEST(test_segunda_inmersion_cuenta_la_primera);
  RUN_TEST(test_descontar_superficie_mas_tarde);
  RUN_TEST(test_altitud);
  RUN_TEST(test_nitrox_alarga_el_limite);
  RUN_TEST(test_profundidad_maxima_del_gas);
  RUN_TEST(test_nitrox_solo_bajo_el_agua);
  RUN_TEST(test_reloj_de_oxigeno);
  RUN_TEST(test_tiempo_para_volar);
  RUN_TEST(test_volar_con_el_aparato_apagado);
  RUN_TEST(test_volar_apagado_al_salir);
  RUN_TEST(test_presion_de_superficie);
  RUN_TEST(test_dormido_en_un_avion);
  RUN_TEST(test_empezar_a_bucear_dormido);
  RUN_TEST(test_velocidad_de_subida);
  RUN_TEST(test_parada_de_seguridad);
  RUN_TEST(test_inicio_y_fin);
  RUN_TEST(test_prioridad_de_avisos);
  RUN_TEST(test_sensor_perdido_sigue_contando);
  RUN_TEST(test_seguir_tras_un_apagon);
  RUN_TEST(test_apagon_con_reloj);
  RUN_TEST(test_reloj);
  RUN_TEST(test_ahorro);
  RUN_TEST(test_agua_o_golpecitos);
  RUN_TEST(test_estado_guardado);
  RUN_TEST(test_sensor_ejemplo_de_la_hoja_de_datos);
  RUN_TEST(test_registro);
  RUN_TEST(test_ficha_y_exportacion);
  return UNITY_END();
}
