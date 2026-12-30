// Pruebas en el PC, sin placa:  pio test -e pc
#include <unity.h>
#include <math.h>
#include <string>
#include <vector>
#include "deco.h"
#include "dive.h"
#include "ms5837.h"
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
}

void test_presion_de_superficie() {
  SurfacePressure s; s.bar = 1.013f;
  for (int i = 0; i < 600; i++) s.follow(1.005f);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.005f, s.bar);
  for (int i = 0; i < 600; i++) s.follow(1.09f);          // a 80 cm de profundidad: no es el tiempo
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.005f, s.bar);
  float p = 0.90f; s.bar = p;                             // bajar 1000 m en coche en 20 min
  for (int i = 0; i < 1200; i++) { p += 0.113f / 1200; s.follow(p); }
  for (int i = 0; i < 300; i++) s.follow(p);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.013f, s.bar);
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
  for (int i = 0; i < 1200; i++) a.feed(at(22), 1, false);
  memcpy(b.engine.pN2, a.engine.pN2, sizeof(a.engine.pN2));
  b.resume(at(22), a.session.time_s, a.session.maxDepth, 45);
  TEST_ASSERT_TRUE(b.session.active && b.safety.armed());
  TEST_ASSERT_TRUE(b.deco.ndl_min < 10);                  // desde el primer instante
  b.feed(at(22), 1, false);
  for (int i = 0; i < 46; i++) a.feed(at(22), 1, false);  // el mismo buceo, sin apagón
  TEST_ASSERT_FLOAT_WITHIN(1.0f, a.session.time_s, b.session.time_s);
  for (int i = 0; i < DECO_N; i++) TEST_ASSERT_FLOAT_WITHIN(0.0005f, a.engine.pN2[i], b.engine.pN2[i]);
}

void test_estado_guardado() {
  SavedState s; TEST_ASSERT_FALSE(s.valid());
  s.magic = SavedState::MAGIC; for (float& p : s.pN2) p = 0.75f; TEST_ASSERT_TRUE(s.valid());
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
  m.setSite("La \"Herradura\" & <cueva>\n"); m.setStart("2026-12-30T10:05"); m.safety = 1;
  char b[224]; m.print(b, sizeof(b));
  DiveMeta c; c.id = 12; char* p = strtok(b, "\n"); while (p) { c.readLine(p); p = strtok(nullptr, "\n"); }
  TEST_ASSERT_EQUAL_STRING(m.site, c.site); TEST_ASSERT_EQUAL_STRING(m.start, c.start); TEST_ASSERT_EQUAL(1, c.safety);
  c.setStart("ayer"); TEST_ASSERT_EQUAL_STRING("", c.start);
  std::string lng(62, 'a'); lng += "ñoño"; c.setSite(lng.c_str()); TEST_ASSERT_EQUAL(62, strlen(c.site));
  c.setStartUtc(1798624800, 60); TEST_ASSERT_EQUAL_STRING("2026-12-30T11:00", c.start);

  DiveStats s; LogRow r; Str j, u; uddfOpen(u); uddfSite(u, m); uddfDiveOpen(u, m);
  for (int i = 0; i < 5; i++) { r.t = i * 5; r.depth = 3 + i; r.temp = 16; s.add(r); uddfSample(u, r, i == 0); }
  uddfDiveClose(u, s); jsonDive(j, m, s);
  TEST_ASSERT_TRUE(j.s.find("La \\\"Herradura\\\" & <cueva>\"") != std::string::npos);
  TEST_ASSERT_TRUE(u.s.find("La &quot;Herradura&quot; &amp; &lt;cueva&gt;") != std::string::npos);
  TEST_ASSERT_TRUE(u.s.find("<datetime>2026-12-30T10:05:00</datetime>") != std::string::npos);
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
  RUN_TEST(test_presion_de_superficie);
  RUN_TEST(test_velocidad_de_subida);
  RUN_TEST(test_parada_de_seguridad);
  RUN_TEST(test_inicio_y_fin);
  RUN_TEST(test_prioridad_de_avisos);
  RUN_TEST(test_sensor_perdido_sigue_contando);
  RUN_TEST(test_seguir_tras_un_apagon);
  RUN_TEST(test_estado_guardado);
  RUN_TEST(test_sensor_ejemplo_de_la_hoja_de_datos);
  RUN_TEST(test_registro);
  RUN_TEST(test_ficha_y_exportacion);
  return UNITY_END();
}
