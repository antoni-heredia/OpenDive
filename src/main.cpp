#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <esp_timer.h>
#include <esp_sleep.h>
#include <driver/gpio.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_HMC5883_U.h>
#include <Adafruit_LIS2MDL.h>
#include <Adafruit_LSM303_Accel.h>
#include <Adafruit_NeoPixel.h>
#include <SD.h>
#include "deco.h"
#include "dive.h"
#include "ms5837.h"
#include "rv3028.h"
#include "power.h"
#include "divelog.h"
#include "screen.h"
#include "web.h"

// ---------------------------------------------------------------------------
// Pines del ESP32-S3 (los mismos en el montaje de pruebas y en las placas v3 y v4)
// ---------------------------------------------------------------------------
#define TFT_CS   11
#define TFT_RST  9
#define TFT_DC   10
#define TFT_MOSI 3
#define TFT_SCLK 4
#define SD_CS    6            // comparte bus SPI con la pantalla
#define SD_MISO  5
#define MS5837_SDA_PIN 8      // Wire1 — solo Core 0
#define MS5837_SCL_PIN 13
#define RGB_LED_PIN    48     // LED integrado del ESP32-S3
// Solo en las placas
#define BATTERY_PIN    7      // mitad de la tensión de la batería
#define LEAK_PIN       12     // nivel bajo = agua dentro; en la v4, también dos golpecitos en la carcasa
#define LED_DESCENT    43     // v3
#define LED_30M        44     // v3
#define EDGE_LEDS      43     // v4: alto = rojo, bajo = blanco, sin salida = apagados
#define BACKLIGHT      44     // v4: bajo = pantalla encendida. ¡El mismo pin que LED_30M en la v3!

SET_LOOP_TASK_STACK_SIZE(16 * 1024);    // el portal lee la tarjeta y monta las respuestas desde loop()

Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);
static Screen             screen(tft);
static Adafruit_NeoPixel  rgbLed(1, RGB_LED_PIN, NEO_GRB + NEO_KHZ800);

// Brújula: HMC5883 en el montaje de pruebas, LSM303AGR (= LIS2MDL) en las placas. Se detecta al arrancar.
static Adafruit_HMC5883_Unified     magHmc(12345);
static Adafruit_LIS2MDL             magLis(12345);
static Adafruit_LSM303_Accel_Unified accel(54321);
enum MagChip { MAG_NONE, MAG_HMC5883, MAG_LIS2MDL };
static MagChip s_mag     = MAG_NONE;
static bool    s_accelOk = false;
enum Board { BOARD_NONE = 0, BOARD_V3 = 3, BOARD_V4 = 4 };   // BOARD_NONE = montaje de pruebas
static Board   s_board   = BOARD_NONE;
static bool    s_hasBattery = false;

static Ms5837  sensor;
static Rv3028  rtc;                               // solo en la v4
static PowerPlan power;
static WetOrTap  wetOrTap;
static DiveLog diveLog;
Preferences    prefs;
WebServer      server(80);
DNSServer      dnsServer;

// ---------------------------------------------------------------------------
// Datos compartidos: depthTask (Core 0) escribe, loop() (Core 1) lee
// ---------------------------------------------------------------------------
struct Shared {
  float       pAmb = 1.013f, pSurf = 1.013f, depth = 0, tempC = 0, ascent = 0;
  DecoResult  deco = DECO_CLEAR;
  float       pN2[DECO_N];
  bool        residual = false, sensorLost = false, hadDeco = false;
  Gas         gas = GAS_AIR;
  float       ppO2 = 0, cns = 0;
  NoFly       fly;
  DiveSession session;
  SafetyStop  safety;
  uint32_t    beat = 0;                 // millis() de la última vuelta
};
static Shared            g_shared;
static SemaphoreHandle_t g_mutex = nullptr;
// Órdenes de loop() a depthTask, también bajo g_mutex
static float g_creditGap_s = -1.0f;
static bool  g_clearN2     = false;

static DiveCore core;                             // solo lo toca depthTask una vez arrancada
static float    s_bootN2[DECO_N];                 // tejidos y oxígeno con los que se arrancó
static float    s_bootCns = 0;

static bool       s_sim        = false;           // sin sensor: inmersión simulada para pruebas
static bool       s_gapUnknown = false;           // hay nitrógeno guardado y no se sabe cuánto hace
static SavedState s_boot;                         // lo que había en memoria al encender
static bool       s_haveBoot   = false;
static uint32_t   s_bootId     = 0;
static uint16_t   s_diveId     = 0;               // inmersión abierta en la tarjeta (0 = ninguna)
static uint16_t   s_firstId    = 0;               // primera inmersión de este encendido
static bool       s_open       = false;           // hay una inmersión en curso
static bool       s_dived      = false;           // ya se ha buceado en este encendido
static int        s_batteryPct = -1;
static bool       s_leak       = false;
static bool       s_wifiOn     = false;
static bool       s_tapsWork   = false;           // ya ha reconocido golpecitos alguna vez: sin eso no se duerme
static bool       s_flip       = false;           // imagen girada 180°
static volatile bool s_pinFell = false;           // LEAK_PIN ha bajado desde la última vez que se miró
static volatile bool s_dozing  = false;           // depthTask duerme entre lecturas y loop() espera
static TaskHandle_t  s_loopTask = nullptr;
float             g_heading    = -1;

static Shared snapshot() {
  Shared s;
  xSemaphoreTake(g_mutex, portMAX_DELAY);
  s = g_shared;
  xSemaphoreGive(g_mutex);
  return s;
}

// ---------------------------------------------------------------------------
// Hora. La da el móvil al abrir la web y se cuenta desde ahí. En la v4 además la guarda el reloj con el aparato apagado.
// ---------------------------------------------------------------------------
static int64_t s_utcAtBoot = 0;                   // 0 = no se sabe
static int     s_tzMin     = 0;
static inline int64_t upSeconds() { return esp_timer_get_time() / 1000000LL; }
static inline int64_t utcNow()    { return s_utcAtBoot ? s_utcAtBoot + upSeconds() : 0; }

// ---------------------------------------------------------------------------
// Nitrógeno: se guarda en la memoria interna para no perderlo al apagar
// ---------------------------------------------------------------------------
static void loadState() {
  prefs.begin("buceo", false);
  s_bootId = prefs.getUInt("arranque", 0) + 1;
  prefs.putUInt("arranque", s_bootId);
  s_tzMin    = (int)prefs.getUInt("huso", 840) - 840;    // sin signo, para usar siempre el mismo tipo
  s_tapsWork = prefs.getUInt("toques", 0);
  s_flip     = prefs.getUInt("giro", 0);
  s_haveBoot = prefs.getBytesLength("estado") == sizeof(SavedState) &&
               prefs.getBytes("estado", &s_boot, sizeof(SavedState)) == sizeof(SavedState) && s_boot.valid();
  prefs.end();
}
static void writeSetting(const char* key, uint32_t v) {
  prefs.begin("buceo", false);
  if (prefs.getUInt(key, ~0u) != v) prefs.putUInt(key, v);
  prefs.end();
}
static void writeState(const SavedState& st) {
  prefs.begin("buceo", false);
  prefs.putBytes("estado", &st, sizeof(st));
  prefs.end();
}
// ¿Hay algo de la última inmersión pendiente de descontar el tiempo apagado?
static bool gapMatters(const Shared& s) { return s_gapUnknown && (s.residual || s.fly.left_s > 0); }

static void saveState(const Shared& s) {
  if (s_sim) return;                              // lo simulado nunca se guarda
  // Sin hora y sin haber buceado, lo guardado antes es más exacto: conserva cuándo se guardó
  if (!s_utcAtBoot && !s_dived) return;
  SavedState st;
  st.magic = SavedState::MAGIC;
  memcpy(st.pN2, s.pN2, sizeof(st.pN2));
  st.pSurf = s.pSurf; st.pAmb = s.pAmb; st.utc = utcNow();
  st.inDive = s.session.active; st.dive_s = (uint32_t)s.session.time_s;
  st.maxDepth = s.session.maxDepth; st.diveId = s_diveId;
  st.o2 = DiveCore::gasPercent(s.gas); st.hadDeco = s.hadDeco; st.cns = s.cns;
  st.fly_s = s.fly.left_s; st.since_s = s.fly.since_s; st.flyWhy = s.fly.why;
  writeState(st);
}

static void setClock(int64_t utc, int tzMin) {
  if (tzMin != s_tzMin) writeSetting("huso", tzMin + 840);
  s_tzMin = tzMin;
  s_utcAtBoot = utc - upSeconds();
  if (s_gapUnknown && s_boot.utc > 0) {           // ya se sabe cuánto hace de la última
    int64_t gap = s_utcAtBoot - s_boot.utc;
    if (gap >= 0) {
      xSemaphoreTake(g_mutex, portMAX_DELAY);
      g_creditGap_s = (float)gap;
      xSemaphoreGive(g_mutex);
      s_gapUnknown = false;
    }
  }
  // Poner fecha a las inmersiones de este encendido
  for (int i = diveLog.count() - 1; i >= 0 && s_firstId && diveLog.id(i) >= s_firstId; i--) {
    DiveMeta m = diveLog.readMeta(diveLog.id(i));
    if (m.boot != s_bootId || m.start[0]) continue;
    m.setStartUtc(s_utcAtBoot + m.bootSec, s_tzMin);
    diveLog.writeMeta(m);
  }
}

// ---------------------------------------------------------------------------
// Perfil de inmersión simulada: ~30 m
//
// Keyframes de un buceo recreativo real:
//   0 s   →   0 m  superficie
// 180 s   →  30 m  bajada 10 m/min (3 min)
// 1080 s  →  30 m  fondo 15 min (NDL Bühlmann ≈ 17 min a 30 m, GF 0.85)
// 1260 s  →   5 m  ascenso 8 m/min (~3 min)
// 1440 s  →   5 m  parada de seguridad 3 min
// 1500 s  →   0 m  superficie
// 3300 s  →   0 m  intervalo superficie 30 min (ciclo)
// ---------------------------------------------------------------------------
static float diveProfile(uint32_t t_s) {
  static const struct { uint32_t t; float d; } KF[] = {
    {    0,  0.0f},
    {  180, 30.0f},
    { 1080, 30.0f},
    { 1260,  5.0f},
    { 1440,  5.0f},
    { 1500,  0.0f},
    { 3300,  0.0f},
  };
  static const int N = (int)(sizeof(KF) / sizeof(KF[0]));

  t_s = t_s % 3300u;  // ciclo 55 min: 25 min inmersión + 30 min superficie

  if (t_s >= KF[N-1].t) return KF[N-1].d;
  for (int i = 1; i < N; i++) {
    if (t_s <= KF[i].t) {
      float alpha = (float)(t_s - KF[i-1].t) / (float)(KF[i].t - KF[i-1].t);
      return KF[i-1].d + alpha * (KF[i].d - KF[i-1].d);
    }
  }
  return 0.0f;
}

// ---------------------------------------------------------------------------
// Core 0 — profundidad, descompresión y avisos.
// Todo se integra con el tiempo real medido, no con el que debería tardar cada vuelta.
// ---------------------------------------------------------------------------
static void publish(float pAmb, float tempC, bool lost) {      // con g_mutex cogido
  g_shared.pAmb = pAmb;            g_shared.pSurf = core.surface.bar;
  g_shared.depth = core.depth;     g_shared.tempC = tempC;
  g_shared.ascent = core.ascent.rate();
  g_shared.deco = core.deco;       g_shared.sensorLost = lost;
  g_shared.session = core.session; g_shared.safety = core.safety;
  memcpy(g_shared.pN2, core.engine.pN2, sizeof(core.engine.pN2));
  g_shared.residual = core.engine.residual(core.surface.bar);
  g_shared.gas = core.gas;         g_shared.ppO2 = core.ppO2;
  g_shared.cns = core.oxygen.pct;  g_shared.fly = core.fly;
  g_shared.hadDeco = core.hadDeco;
  g_shared.beat = millis();
}

void depthTask(void* /*param*/) {
  static Median3 median;
  float pAmb = g_shared.pAmb, tempC = g_shared.tempC;
  int64_t last = esp_timer_get_time(), lastGood = last, lastRetry = last;

  for (;;) {
    float b, t;
    bool  good;
    if (s_sim) {
      vTaskDelay(pdMS_TO_TICKS(40));
      b = core.surface.bar + diveProfile((uint32_t)upSeconds()) * DECO_BAR_M;
      t = 24.5f; good = true;
    } else good = sensor.read(b, t);

    int64_t now = esp_timer_get_time();
    float   dt  = (now - last) / 1e6f;
    last = now;
    if (s_dozing && !s_sim) {                      // recién despertado y solo hay una lectura: si es rara, asegurarse
      for (int i = 0; !good && i < 3; i++) good = sensor.read(b, t);
      median.reset();
      for (int i = 0; good && i < 2 && depthFrom(b, core.surface.bar) > WAKE_DEPTH_M; i++) { median.add(b); good = sensor.read(b, t); }
    }
    if (good) { pAmb = median.add(b); tempC = t; lastGood = now; }
    else if (now - lastGood > 1000000LL && now - lastRetry > 1000000LL) {
      lastRetry = now; median.reset(); sensor.init();          // puede ser un falso contacto: reintentar
    }
    bool lost = now - lastGood > (int64_t)(SENSOR_LOST_S * 1e6f);

    xSemaphoreTake(g_mutex, portMAX_DELAY);
    if (g_creditGap_s >= 0.0f) {
      core.engine.creditGap(s_bootN2, g_creditGap_s, (float)upSeconds(), core.surface.bar);
      core.oxygen.creditGap(s_bootCns, g_creditGap_s, (float)upSeconds());
      core.fly.creditGap(g_creditGap_s);
      g_creditGap_s = -1.0f;
    }
    if (g_clearN2) {
      core.engine.init(core.surface.bar); core.oxygen.pct = 0; core.fly.reset();
      g_clearN2 = false;
    }
    core.feed(pAmb, dt, lost);
    publish(pAmb, tempC, lost);
    const bool wake = s_dozing && (lost || core.session.active || core.depth > WAKE_DEPTH_M || digitalRead(LEAK_PIN) == LOW);
    xSemaphoreGive(g_mutex);

    if (!s_dozing) vTaskDelay(pdMS_TO_TICKS(60));
    else if (wake) { s_dozing = false; xTaskNotifyGive(s_loopTask); }
    else esp_light_sleep_start();                  // hasta SLEEP_MS, o antes si baja LEAK_PIN
  }
}

// ---------------------------------------------------------------------------
// Calibración de la brújula (hard-iron + soft-iron)
// ---------------------------------------------------------------------------
const char* AP_SSID = "Brujula-Calib";
const char* AP_PASS = "";   // red abierta; pon una clave de 8 letras o más para protegerla

struct Calibration {
  float ox = 0, oy = 0, oz = 0;   // offsets hard-iron (uT)
  float sx = 1, sy = 1, sz = 1;   // escalas soft-iron
} cal;

struct CalState {
  bool  collecting = false;
  long  samples = 0;
  float minX = 0, minY = 0, minZ = 0;
  float maxX = 0, maxY = 0, maxZ = 0;
} calState;

void loadCalibration(void) {
  prefs.begin("compass", true);
  cal.ox = prefs.getFloat("ox", 0); cal.oy = prefs.getFloat("oy", 0); cal.oz = prefs.getFloat("oz", 0);
  cal.sx = prefs.getFloat("sx", 1); cal.sy = prefs.getFloat("sy", 1); cal.sz = prefs.getFloat("sz", 1);
  prefs.end();
  Serial.printf("Calibracion cargada: off=(%.2f,%.2f,%.2f) scale=(%.3f,%.3f,%.3f)\n",
                cal.ox, cal.oy, cal.oz, cal.sx, cal.sy, cal.sz);
}

void saveCalibration(void) {
  prefs.begin("compass", false);
  prefs.putFloat("ox", cal.ox); prefs.putFloat("oy", cal.oy); prefs.putFloat("oz", cal.oz);
  prefs.putFloat("sx", cal.sx); prefs.putFloat("sy", cal.sy); prefs.putFloat("sz", cal.sz);
  prefs.end();
}

float calculateHeading(sensors_event_t magEvent, sensors_event_t accEvent) {
  // Montaje físico: sensor-X=abajo, sensor-Y=izquierda, sensor-Z=adelante
  // Remapeo a marco de fórmula: X=adelante, Y=izquierda, Z=arriba
  float ax = -accEvent.acceleration.z;
  float ay =  accEvent.acceleration.y;
  float az = -accEvent.acceleration.x;

  // Calibración en marco del sensor, luego remapeo
  float mx = -(magEvent.magnetic.z - cal.oz) * cal.sz;
  float my =  (magEvent.magnetic.y - cal.oy) * cal.sy;
  float mz = -(magEvent.magnetic.x - cal.ox) * cal.sx;

  float pitch = atan2(-ax, sqrt(ay * ay + az * az));
  float roll  = atan2(ay, az);

  float Xh = mx * cos(pitch) + mz * sin(pitch);
  float Yh = mx * sin(roll) * sin(pitch) + my * cos(roll) - mz * sin(roll) * cos(pitch);

  float heading = atan2(Yh, Xh);

  float declinationAngle = -0.011;
  heading += declinationAngle;

  if (heading < 0) heading += 2 * PI;
  if (heading > 2 * PI) heading -= 2 * PI;

  return heading * 180.0 / PI;
}

// Registros sueltos del LSM303AGR que su librería no cubre (acelerómetro 0x19, brújula 0x1E)
static void lsmWrite(uint8_t addr, uint8_t reg, uint8_t v) {
  Wire.beginTransmission(addr); Wire.write(reg); Wire.write(v); Wire.endTransmission();
}
static uint8_t lsmRead(uint8_t addr, uint8_t reg) {
  Wire.beginTransmission(addr); Wire.write(reg);
  if (Wire.endTransmission() != 0 || Wire.requestFrom(addr, (uint8_t)1) != 1) return 0;
  return (uint8_t)Wire.read();
}
static bool i2cPresent(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}
static bool hmcPresent() {                        // el begin() de su librería siempre dice que sí
  Wire.beginTransmission(0x1E); Wire.write(0x0A);
  if (Wire.endTransmission() != 0 || Wire.requestFrom((uint8_t)0x1E, (uint8_t)3) != 3) return false;
  return Wire.read() == 'H' && Wire.read() == '4' && Wire.read() == '3';
}
static void setupCompass(void) {
  if (magLis.begin())                       s_mag = MAG_LIS2MDL;
  else if (hmcPresent() && magHmc.begin())  s_mag = MAG_HMC5883;
  s_accelOk = accel.begin(0x19) || accel.begin(0x18);
  Serial.printf("Brujula: %s, acelerometro: %s\n",
                s_mag == MAG_LIS2MDL ? "LSM303AGR" : s_mag == MAG_HMC5883 ? "HMC5883" : "NO", s_accelOk ? "OK" : "NO");
}

// Rumbo en grados, o -1 si falta la brújula o el acelerómetro: el resto sigue funcionando
static float readCompass(void) {
  static unsigned long s_checkMs = 0;
  static bool s_alive = true;
  if (s_mag == MAG_NONE || !s_accelOk) return -1;
  if (millis() - s_checkMs > 1000UL) { s_checkMs = millis(); s_alive = i2cPresent(0x1E); }
  if (!s_alive) return -1;

  sensors_event_t magEv, accEv;
  accel.getEvent(&accEv);
  if (s_mag == MAG_LIS2MDL) magLis.getEvent(&magEv); else magHmc.getEvent(&magEv);
  if (calState.collecting) {
    float mx = magEv.magnetic.x, my = magEv.magnetic.y, mz = magEv.magnetic.z;
    if (mx < calState.minX) calState.minX = mx;
    if (my < calState.minY) calState.minY = my;
    if (mz < calState.minZ) calState.minZ = mz;
    if (mx > calState.maxX) calState.maxX = mx;
    if (my > calState.maxY) calState.maxY = my;
    if (mz > calState.maxZ) calState.maxZ = mz;
    calState.samples++;
  }
  float h = calculateHeading(magEv, accEv);
  return isnan(h) ? -1 : h;
}

// ---------------------------------------------------------------------------
// Portal web
// ---------------------------------------------------------------------------
// Junta la respuesta en bloques de 1 KB: mandar cada fila suelta era lentísimo
struct WebSink : Sink {
  char b[1024]; size_t n = 0;
  WebSink(const char* type) { server.setContentLength(CONTENT_LENGTH_UNKNOWN); server.send(200, type, ""); }
  void write(const char* s, size_t len) override {
    while (len) {
      size_t k = min(len, sizeof(b) - n);
      memcpy(b + n, s, k); n += k; s += k; len -= k;
      if (n == sizeof(b)) flush();
    }
  }
  void flush() { if (n) { server.sendContent(b, n); n = 0; } }
  void end()   { flush(); server.sendContent(""); }
};
static void sendOk(bool ok) { server.send(ok ? 200 : 400, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false}"); }
static uint16_t argId() {
  long v = server.arg("id").toInt();
  return v > 0 && v < 65535 && diveLog.has((uint16_t)v) ? (uint16_t)v : 0;
}

void handleRoot(void) { server.send_P(200, "text/html", PAGE_HTML); }

// Lista de inmersiones, sin las muestras
void handleDives(void) {
  server.sendHeader("Cache-Control", "no-cache");
  server.sendHeader("Access-Control-Allow-Origin", "*");
  WebSink o("application/json");
  o.str("{\"dives\":[");
  bool first = true;
  for (int i = 0; i < diveLog.count(); i++) {
    DiveStats st = diveLog.stats(diveLog.id(i));
    if (!st.rows) continue;
    if (!first) o.str(",");
    first = false;
    jsonDive(o, diveLog.readMeta(diveLog.id(i)), st);
  }
  o.str("]}"); o.end();
}

void handleDive(void) {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  uint16_t id = argId(); if (!id) { sendOk(false); return; }
  uint32_t end = diveLog.stats(id).end_t; bool first = true;
  WebSink o("application/json");
  o.str("{\"samples\":[");
  diveLog.rows(id, [&](LogRow& r) { if (r.t > end) return false; jsonSample(o, r, first); first = false; return true; });
  o.str("]}"); o.end();
}

void handleCsv(void) {
  uint16_t id = argId(); if (!id) { sendOk(false); return; }
  char p[24]; DiveLog::path(p, id, "csv");
  File f = SD.open(p);
  if (!f) { server.send(404, "text/plain", "Sin datos"); return; }
  server.streamFile(f, "text/csv");
  f.close();
}

// Una inmersión (?id=N) o todas las reales que tengan fecha
void handleUddf(void) {
  uint16_t only = server.hasArg("id") ? argId() : 0;
  if (server.hasArg("id") && !only) { sendOk(false); return; }
  char name[64];
  if (only) snprintf(name, sizeof(name), "attachment; filename=\"buceo-%u.uddf\"", only);
  else      snprintf(name, sizeof(name), "attachment; filename=\"buceos.uddf\"");
  server.sendHeader("Content-Disposition", name);
  WebSink o("application/octet-stream");
  uint64_t gases = 0;
  auto each = [&](void (*fn)(Sink&, const DiveMeta&)) {
    for (int i = 0; i < diveLog.count(); i++) {
      if (only && diveLog.id(i) != only) continue;
      DiveMeta m = diveLog.readMeta(diveLog.id(i));
      if (only || (!m.sim && m.start[0])) fn(o, m);   // sin fecha no las admite ningún programa
    }
  };
  for (int i = 0; i < diveLog.count(); i++)
    if (!only || only == diveLog.id(i)) gases |= 1ULL << diveLog.readMeta(diveLog.id(i)).o2;
  uddfOpen(o, gases);
  bool sites = false;
  for (int i = 0; i < diveLog.count() && !sites; i++) sites = (!only || only == diveLog.id(i)) && diveLog.readMeta(diveLog.id(i)).site[0];
  if (sites) { o.str("<divesite>\n"); each(uddfSite); o.str("</divesite>\n"); }
  o.str("<profiledata>\n");
  each([](Sink& s, const DiveMeta& m) {
    DiveStats st = diveLog.stats(m.id);
    if (!st.rows) return;
    uddfDiveOpen(s, m);
    bool first = true;
    diveLog.rows(m.id, [&](LogRow& r) { if (r.t > st.end_t) return false; uddfSample(s, m, r, first); first = false; return true; });
    uddfDiveClose(s, st);
  });
  o.str("</profiledata>\n</uddf>\n"); o.end();
}

void handleMeta(void) {
  uint16_t id = argId(); if (!id) { sendOk(false); return; }
  DiveMeta m = diveLog.readMeta(id);
  m.setSite(server.arg("location").c_str());
  m.setStart(server.arg("starttime").c_str());
  sendOk(diveLog.writeMeta(m));
}

void handleClearLog(void) {
  if (s_open) { sendOk(false); return; }
  diveLog.clear();
  sendOk(true);
}

// El móvil da la hora: utc en segundos, tz en minutos respecto a UTC
void handleClock(void) {
  int64_t utc = strtoll(server.arg("utc").c_str(), nullptr, 10);
  int     tz  = server.arg("tz").toInt();
  if (utc < 1767225600LL || tz < -840 || tz > 840) { sendOk(false); return; }   // anterior a 2026: no vale
  setClock(utc, tz);
  if (rtc.ok() && !rtc.set(utc)) Serial.println("Reloj: no se ha podido poner en hora");
  sendOk(true);
}

// Gas de la próxima inmersión: o2 = 0 (aire) o de 22 a 40
void handleGas(void) {
  const String a = server.arg("o2");
  int pct = a.length() ? a.toInt() : -1;
  xSemaphoreTake(g_mutex, portMAX_DELAY);
  bool ok = !s_open && core.setGas(pct);
  g_shared.gas = core.gas;
  xSemaphoreGive(g_mutex);
  sendOk(ok);
}

// "Hace más de 48 h que no buceo": empezar de cero
void handleClearN2(void) {
  if (s_open) { sendOk(false); return; }
  xSemaphoreTake(g_mutex, portMAX_DELAY);
  g_clearN2 = true;
  xSemaphoreGive(g_mutex);
  s_gapUnknown = false; s_haveBoot = false;
  prefs.begin("buceo", false); prefs.remove("estado"); prefs.end();
  sendOk(true);
}

static void applyFlip(void) {
  tft.setRotation(s_flip ? 3 : 1);                // apaisada: 160×128
  screen.frame();
}
// Según cómo quede montada, la pantalla puede salir del revés
void handleScreen(void) {
  const String a = server.arg("giro");
  if (a.length() != 1 || (a[0] != '0' && a[0] != '1')) { sendOk(false); return; }
  s_flip = a[0] == '1';
  writeSetting("giro", s_flip);
  applyFlip();
  sendOk(true);
}

void handleStart(void) {
  calState.collecting = true;
  calState.samples = 0;
  calState.minX = calState.minY = calState.minZ =  1e9;
  calState.maxX = calState.maxY = calState.maxZ = -1e9;
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleStop(void) {
  calState.collecting = false;
  if (calState.samples > 50 && !server.hasArg("cancel")) {   // solo con datos suficientes y sin cancelar
    float cx = (calState.maxX - calState.minX) / 2.0f;
    float cy = (calState.maxY - calState.minY) / 2.0f;
    float cz = (calState.maxZ - calState.minZ) / 2.0f;
    cal.ox = (calState.maxX + calState.minX) / 2.0f;
    cal.oy = (calState.maxY + calState.minY) / 2.0f;
    cal.oz = (calState.maxZ + calState.minZ) / 2.0f;
    float avg = (cx + cy + cz) / 3.0f;    // radio medio -> escalas soft-iron
    cal.sx = (cx > 0.1f) ? avg / cx : 1.0f;
    cal.sy = (cy > 0.1f) ? avg / cy : 1.0f;
    cal.sz = (cz > 0.1f) ? avg / cz : 1.0f;
    saveCalibration();
  }
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleReset(void) {
  cal = Calibration();                    // offsets=0, escalas=1
  saveCalibration();
  server.send(200, "application/json", "{\"ok\":true}");
}

void handleStatus(void) {
  power.portal(millis());                         // la página lo pide cada 5 s mientras se mira: que no se apague el WiFi
  Shared s = snapshot();
  char buf[1152], tis[DECO_N * 5]; int n = 0;
  DecoEngine e; memcpy(e.pN2, s.pN2, sizeof(e.pN2));
  for (int i = 0; i < DECO_N; i++) n += snprintf(tis + n, sizeof(tis) - n, i ? ",%.0f" : "%.0f", fminf(e.loading(i, s.pSurf), 999.0f));
  snprintf(buf, sizeof(buf),
    "{\"state\":\"%s\",\"samples\":%ld,"
    "\"min\":[%.1f,%.1f,%.1f],\"max\":[%.1f,%.1f,%.1f],"
    "\"offset\":[%.2f,%.2f,%.2f],\"scale\":[%.3f,%.3f,%.3f],"
    "\"heading\":%.1f,"
    "\"depth\":%.1f,\"ndl\":%.0f,\"ceiling\":%.1f,\"in_deco\":%s,"
    "\"temp\":%.1f,\"surface\":%.3f,\"sensor\":%s,\"sim\":%s,\"sd\":%s,\"battery\":%d,\"leak\":%s,"
    "\"clock\":%s,\"residual\":%s,\"gapUnknown\":%s,"
    "\"diving\":%s,\"o2\":%d,\"mod\":%.1f,\"ppO2\":%.2f,\"cns\":%.0f,\"fly\":%.0f,\"flyWhy\":%d,"
    "\"board\":%d,\"rtc\":%s,\"taps\":%s,\"flip\":%s,\"tissues\":[%s]}",
    calState.collecting ? "calibrating" : "idle", calState.samples,
    calState.minX, calState.minY, calState.minZ,
    calState.maxX, calState.maxY, calState.maxZ,
    cal.ox, cal.oy, cal.oz, cal.sx, cal.sy, cal.sz, g_heading,
    s.depth, s.deco.ndl_min, s.deco.ceiling_m, s.deco.in_deco ? "true" : "false",
    s.tempC, s.pSurf, s_sim || s.sensorLost ? "false" : "true", s_sim ? "true" : "false",
    diveLog.ok ? "true" : "false", s_batteryPct, s_leak ? "true" : "false",
    s_utcAtBoot ? "true" : "false", s.residual ? "true" : "false", gapMatters(s) ? "true" : "false",
    s.session.active ? "true" : "false", DiveCore::gasPercent(s.gas), s.gas.mod(PPO2_MAX, s.pSurf), s.ppO2, s.cns,
    s.fly.left_s, s.fly.why, (int)s_board, rtc.ok() ? "true" : "false", s_tapsWork ? "true" : "false",
    s_flip ? "true" : "false", tis);
  server.send(200, "application/json", buf);
}

static void setupRoutes(void) {
  server.on("/",              handleRoot);
  server.on("/start",         handleStart);
  server.on("/stop",          handleStop);
  server.on("/reset",         handleReset);
  server.on("/status",        handleStatus);
  server.on("/data",          handleCsv);
  server.on("/api/dives",     handleDives);
  server.on("/api/dive",      handleDive);
  server.on("/api/uddf",      handleUddf);
  server.on("/api/meta",      HTTP_POST, handleMeta);
  server.on("/api/hora",      HTTP_POST, handleClock);
  server.on("/api/gas",       HTTP_POST, handleGas);
  server.on("/api/nitrogeno", HTTP_POST, handleClearN2);
  server.on("/api/pantalla",  HTTP_POST, handleScreen);
  server.on("/clearlog",      HTTP_POST, handleClearLog);

  // Captive portal: redirigir detección de conectividad de cada SO a la página principal
  auto redir = []() {
    server.sendHeader("Location", "http://192.168.4.1/");
    server.send(302, "text/plain", "");
  };
  server.on("/generate_204",             redir);  // Android Chrome
  server.on("/gen_204",                  redir);  // Android alternativo
  server.on("/hotspot-detect.html",      redir);  // iOS / macOS
  server.on("/library/test/success.html",redir);  // macOS Safari
  server.on("/redirect",                 redir);  // Windows 11
  server.on("/connecttest.txt", []() { server.send(200,"text/plain","Microsoft Connect Test"); });
  server.on("/ncsi.txt",        []() { server.send(200,"text/plain","Microsoft NCSI"); });
  server.onNotFound(redir);
}

// El WiFi se apaga al bucear (bajo el agua no llega y gasta mucha batería) y vuelve al terminar.
// Con él apagado sobra velocidad: el procesador baja a 80 MHz, que no afecta a los buses.
static void wifiStart(void) {
  setCpuFrequencyMhz(240);
  WiFi.persistent(false);
  WiFi.disconnect(true);
  delay(200);
  WiFi.mode(WIFI_AP);
  WiFi.setTxPower(s_board == BOARD_V4 ? WIFI_POWER_8_5dBm : WIFI_POWER_19_5dBm);   // el móvil está al lado
  WiFi.setSleep(false);
  delay(200);
  bool ok = WiFi.softAP(AP_SSID, strlen(AP_PASS) ? AP_PASS : nullptr, 1);  // canal 1
  Serial.printf("WiFi \"%s\" %s -> http://%s\n", AP_SSID, ok ? "OK" : "FALLO", WiFi.softAPIP().toString().c_str());
  server.begin();
  dnsServer.start(53, "*", WiFi.softAPIP());       // cualquier dominio → captive portal
  s_wifiOn = true;
  power.portal(millis());
}
static void wifiStop(void) {
  dnsServer.stop();
  server.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  s_wifiOn = false;
  power.wifiOff();
  setCpuFrequencyMhz(80);
}

// ---------------------------------------------------------------------------
// LED: rojo a 30 m, verde parpadeante en bajada constante, rojo parpadeante con un aviso urgente.
// En las placas lo repiten los dos LED del borde, porque el del ESP32 queda bajo la pantalla.
// ---------------------------------------------------------------------------
static void edgeLeds(bool red, bool white) {
  if (s_board == BOARD_V3) { digitalWrite(LED_30M, red); digitalWrite(LED_DESCENT, white); }
  if (s_board != BOARD_V4) return;
  if (!red && !white) { pinMode(EDGE_LEDS, INPUT); return; }
  digitalWrite(EDGE_LEDS, red);                    // antes de activar la salida, para que no asome el otro color
  pinMode(EDGE_LEDS, OUTPUT);
}
static void updateLeds(float depth, bool urgent, bool blink) {
  static float         depthPrev = 0.0f, velPrev = 0.0f;
  static unsigned long sampleMs  = 0;
  static bool          ready = false, constDescent = false;
  static int           shown = -1;
  unsigned long now = millis();

  if (now - sampleMs >= 2000UL) {                  // velocidad cada 2 s (m/s, positivo = bajando)
    float vel = (depth - depthPrev) * 1000.0f / (now - sampleMs);
    if (ready) {
      float avg = (fabsf(vel) + fabsf(velPrev)) * 0.5f;
      constDescent = vel > 0.05f && fabsf(vel - velPrev) < avg * 0.4f + 0.03f;
    }
    ready = true; velPrev = vel; depthPrev = depth; sampleMs = now;
  }

  bool red   = urgent ? blink : depth >= 30.0f;
  bool green = !red && !urgent && constDescent && blink;
  int  want  = red ? 1 : green ? 2 : 0;
  if (want == shown) return;
  shown = want;
  rgbLed.setPixelColor(0, red ? rgbLed.Color(255, 0, 0) : green ? rgbLed.Color(0, 255, 0) : 0);
  rgbLed.show();
  edgeLeds(red, green);
}

// ---------------------------------------------------------------------------
// Las placas: batería, agua dentro y, en la v4, luz de la pantalla y golpecitos
// ---------------------------------------------------------------------------
static void IRAM_ATTR onPinFell() { s_pinFell = true; }

// Luz de la pantalla de la v4. Al 100 % no hay PWM de por medio: el pin se queda fijo a nivel bajo.
static void backlight(int pct) {
  static int shown = -1;
  if (s_board != BOARD_V4 || pct == shown) return;
  if (shown > 0 && shown < 100) ledcDetach(BACKLIGHT);
  shown = pct;
  if (pct > 0 && pct < 100) { ledcAttach(BACKLIGHT, 1000, 8); ledcWrite(BACKLIGHT, 255 - 255 * pct / 100); return; }
  digitalWrite(BACKLIGHT, pct ? LOW : HIGH);
  pinMode(BACKLIGHT, OUTPUT);
  digitalWrite(BACKLIGHT, pct ? LOW : HIGH);
}

// Si el reloj no contesta también hay que saber que es una v4: con el pin 44 de la v3 se apagaría la pantalla a 30 m.
// Ahí la v4 lleva una resistencia a 3,3 V y la v3 un LED a masa.
static bool backlightPullup(void) {
  pinMode(BACKLIGHT, INPUT_PULLDOWN); delay(5);
  pinMode(BACKLIGHT, INPUT);          delay(5);
  return digitalRead(BACKLIGHT) == HIGH;
}

// Doble golpe en cualquier eje → INT1 → LEAK_PIN a nivel bajo mientras dura TIME_LATENCY.
// Falta ajustar el umbral con la carcasa de verdad.
static void setupTaps(void) {
  static const uint8_t CFG[][2] = {
    {0x20, 0x77},                                  // CTRL_REG1: 400 Hz, los tres ejes (un golpe dura pocos ms)
    {0x21, 0x04},                                  // CTRL_REG2: filtro paso alto solo para los golpes: quita la gravedad
    {0x3A, 64},                                    // umbral: 64 × 16 mg = 1 g
    {0x3B, 10},                                    // cada golpe, 25 ms como mucho
    {0x3C, 40},                                    // 100 ms sin mirar tras el primero
    {0x3D, 200},                                   // el segundo, en los 500 ms siguientes
    {0x38, 0x2A},                                  // CLICK_CFG: doble en X, Y y Z
    {0x22, 0x80},                                  // CTRL_REG3: los golpes salen por INT1
  };
  for (auto& r : CFG) lsmWrite(0x19, r[0], r[1]);
}

static void setupBoard(void) {
  // Con el divisor de la placa el pin vuelve solo a media batería; sin nada conectado se queda a cero
  pinMode(BATTERY_PIN, INPUT_PULLDOWN); delay(5);
  pinMode(BATTERY_PIN, INPUT);          delay(300);
  s_hasBattery = analogReadMilliVolts(BATTERY_PIN) > 1300;
  if (rtc.begin())                                   s_board = BOARD_V4;
  else if (s_hasBattery || s_mag == MAG_LIS2MDL)     s_board = backlightPullup() ? BOARD_V4 : BOARD_V3;
  Serial.printf("Placa: %s, reloj: %s\n", s_board == BOARD_V4 ? "v4" : s_board == BOARD_V3 ? "v3" : "montaje de pruebas",
                rtc.ok() ? "OK" : "NO");
  if (s_board == BOARD_NONE) return;
  pinMode(LEAK_PIN, INPUT);                        // la placa ya lleva la resistencia
  pinMode(LED_DESCENT, s_board == BOARD_V3 ? OUTPUT : INPUT);
  if (s_board == BOARD_V3) { pinMode(LED_30M, OUTPUT); return; }
  if (s_accelOk) setupTaps();
  attachInterrupt(LEAK_PIN, onPinFell, FALLING);
}

static void onTap(void) {
  if (s_open) return;                              // buceando la pantalla no se toca: siempre encendida
  backlight(25); delay(120); backlight(100);       // un parpadeo: te he oído
  if (s_wifiOn) power.portal(millis()); else wifiStart();
}

static void readBoard(void) {
  static unsigned long batMs = 0;
  unsigned long now = millis();
  if (s_hasBattery && (batMs == 0 || now - batMs > 5000UL)) {
    batMs = now;
    uint32_t mv = 0;
    for (int i = 0; i < 16; i++) mv += analogReadMilliVolts(BATTERY_PIN);
    s_batteryPct = batteryPercent(mv / 8);         // media de 16, por 2 del divisor
  }
  if (s_board == BOARD_NONE) return;
  const bool low  = digitalRead(LEAK_PIN) == LOW;
  const bool ours = low && s_board == BOARD_V4 && s_accelOk && (lsmRead(0x19, 0x39) & 0x40);   // CLICK_SRC: ha sido él
  const bool fell = s_pinFell;
  if (!low || ours) s_pinFell = false;
  if (ours && !s_tapsWork) { s_tapsWork = true; writeSetting("toques", 1); }
  const bool tap = wetOrTap.update(low, fell, ours, now);
  s_leak = wetOrTap.wet();
  if (tap && s_board == BOARD_V4) onTap();
}

// ---------------------------------------------------------------------------
// Dormir en superficie (solo v4): todo apagado, y depthTask despierta cada SLEEP_MS a medir la presión.
// Se vuelve con dos golpecitos, al meterlo en el agua o si falla el sensor.
// ---------------------------------------------------------------------------
static void sleepAtSurface(const Shared& s) {
  static const uint8_t KEEP[] = {TFT_CS, TFT_RST, TFT_DC, TFT_MOSI, TFT_SCLK, SD_CS, RGB_LED_PIN, BACKLIGHT, LEAK_PIN};
  saveState(s);
  backlight(0);
  tft.enableSleep(true);
  const uint8_t mag = lsmRead(0x1E, 0x60);         // CFG_REG_A_M: la brújula, parada
  if (mag) lsmWrite(0x1E, 0x60, mag | 0x03);

  for (uint8_t p : KEEP) gpio_sleep_sel_dis((gpio_num_t)p);          // que durmiendo no suelte estos pines
  detachInterrupt(LEAK_PIN);
  gpio_wakeup_enable((gpio_num_t)LEAK_PIN, GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup();
  esp_sleep_enable_timer_wakeup(SLEEP_MS * 1000ULL);
  ulTaskNotifyTake(pdTRUE, 0);
  s_dozing = true;
  ulTaskNotifyTake(pdTRUE, portMAX_DELAY);         // aquí se queda hasta que depthTask avise
  gpio_wakeup_disable((gpio_num_t)LEAK_PIN);
  attachInterrupt(LEAK_PIN, onPinFell, FALLING);

  if (mag) lsmWrite(0x1E, 0x60, mag);
  tft.enableSleep(false); delay(120);
  const int64_t t = rtc.now();                     // el contador del ESP32 se desvía algo durmiendo
  if (t && s_utcAtBoot) s_utcAtBoot = t - upSeconds();
  s_pinFell = false;
  wetOrTap.ignore(millis());
  power.use(millis());
}

static void showSplash(void) {
  tft.fillScreen(ST77XX_BLACK);

  // Bandera de buceo: rectángulo rojo con franja blanca diagonal (sup-izq → inf-der)
  const int FX = 40, FY = 10, FW = 80, FH = 50, ST = 10;
  tft.fillRect(FX, FY, FW, FH, ST77XX_RED);
  // Franja blanca: quad (FX,FY)-(FX+ST,FY)-(FX+FW,FY+FH)-(FX+FW-ST,FY+FH)
  tft.fillTriangle(FX, FY, FX+ST, FY, FX+FW-ST, FY+FH, ST77XX_WHITE);
  tft.fillTriangle(FX, FY, FX+FW-ST, FY+FH, FX+FW, FY+FH, ST77XX_WHITE);

  // Nombre centrado
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  int16_t bx, by; uint16_t bw, bh;
  tft.getTextBounds("Toni Heredia", 0, 0, &bx, &by, &bw, &bh);
  tft.setCursor((tft.width() - (int)bw) / 2, 72);
  tft.print("Toni Heredia");

  delay(2500);
  tft.fillScreen(ST77XX_BLACK);
}

static void setupTFT(bool splash) {
  SPI.begin(TFT_SCLK, SD_MISO, TFT_MOSI);
  tft.initR(INITR_BLACKTAB);
  applyFlip();
  backlight(100);
  if (splash) showSplash();
  screen.frame();
}

// ---------------------------------------------------------------------------
// Inicio y fin de cada inmersión: fichero en la tarjeta, WiFi y memoria
// ---------------------------------------------------------------------------
static void openDive(const Shared& s) {
  s_open = true; s_dived = true;
  if (!s_diveId && diveLog.ok) {
    DiveMeta m;
    m.sim = s_sim; m.o2 = DiveCore::gasPercent(s.gas); m.boot = s_bootId; m.bootSec = (int32_t)(upSeconds() - (int64_t)s.session.time_s);
    if (s_utcAtBoot) m.setStartUtc(s_utcAtBoot + m.bootSec, s_tzMin);
    s_diveId = diveLog.create(m);
    if (!s_firstId) s_firstId = s_diveId;
  }
  if (s_wifiOn && !s_sim) wifiStop();
  saveState(s);
}

static void closeDive(const Shared& s) {
  if (s_diveId) {
    if (s.session.worthKeeping()) {
      DiveMeta m = diveLog.readMeta(s_diveId);
      m.safety = s.safety.armed() ? s.safety.done() : -1;
      m.cns = (int16_t)(s.cns + 0.5f);
      diveLog.writeMeta(m);
    } else diveLog.remove(s_diveId);
  }
  s_open = false; s_diveId = 0;
  saveState(s);
  if (!s_wifiOn) wifiStart();
}

static void logSample(const Shared& s) {
  static unsigned long lastMs = 0;
  if (!s_open || !s_diveId || s.sensorLost || (lastMs && millis() - lastMs < 5000UL)) return;
  lastMs = millis();
  LogRow r;
  r.t = (uint32_t)s.session.time_s; r.depth = s.depth; r.temp = s.tempC;
  r.heading = g_heading; r.ndl = s.deco.ndl_min; r.ceiling = s.deco.ceiling_m;
  diveLog.append(s_diveId, r);
}

void setup(void) {
  Serial.begin(115200);
  g_mutex = xSemaphoreCreateMutex();
  loadState();
  const bool wasDiving = s_haveBoot && s_boot.inDive;   // ¿se apagó en mitad de una inmersión?

  rgbLed.begin(); rgbLed.setBrightness(80); rgbLed.clear(); rgbLed.show();
  Wire.begin(I2C_SDA, I2C_SCL);                         // pines definidos en platformio.ini
  setupCompass();
  setupBoard();                                         // antes que la pantalla: hay que saber quién manda en su luz
  setupTFT(!wasDiving);
  loadCalibration();

  // Hora del reloj de la placa, si es de fiar
  const int64_t rtcNow = rtc.now();
  if (Rv3028Math::trusted(rtcNow, s_haveBoot ? s_boot.utc : 0)) s_utcAtBoot = rtcNow - upSeconds();

  float bar = 0.0f, tempC = 0.0f, b, t;
  bool sensorOk = sensor.begin(MS5837_SDA_PIN, MS5837_SCL_PIN), haveBar = false;
  for (int i = 0; sensorOk && i < 3; i++) if (sensor.read(b, t)) { bar = b; tempC = t; haveBar = true; }
  s_sim = !sensorOk && !wasDiving;                      // nunca simular si se estaba buceando
  Serial.printf("MS5837: %s\n", sensorOk ? "OK" : s_sim ? "NO, inmersion simulada" : "NO");

  // Presión de superficie: la medida al encender, salvo que ya esté bajo el agua
  float pAmb = haveBar ? bar : wasDiving ? s_boot.pAmb : 1.013f;
  const bool submerged = wasDiving && pAmb > s_boot.pSurf + DIVE_START_M * DECO_BAR_M;
  if (!submerged && haveBar && SurfacePressure::plausible(bar)) core.surface.bar = bar;
  else if (s_haveBoot) core.surface.bar = s_boot.pSurf;

  // Nitrógeno: el guardado, sin descontar nada hasta saber la hora (se queda en el lado seguro)
  core.engine.init(core.surface.bar);
  if (s_haveBoot && !s_sim) {
    memcpy(core.engine.pN2, s_boot.pN2, sizeof(core.engine.pN2));
    core.oxygen.pct = s_boot.cns;
    core.fly.left_s = s_boot.fly_s; core.fly.since_s = s_boot.since_s; core.fly.why = s_boot.flyWhy;
    s_gapUnknown = true;
  }
  memcpy(s_bootN2, core.engine.pN2, sizeof(s_bootN2));
  s_bootCns = core.oxygen.pct;

  if (!diveLog.begin(SD_CS)) Serial.println("SD: no detectada");

  if (submerged) {                                      // seguir la misma inmersión, con el mismo gas
    core.setGas(s_boot.o2);
    core.resume(pAmb, s_boot.dive_s, s_boot.maxDepth, lostUnderwater(s_boot.utc, utcNow()));
    core.hadDeco = s_boot.hadDeco;
    s_gapUnknown = false;                               // el apagón ha sido bajo el agua: no hay superficie que descontar
    s_open = s_dived = true;
    if (diveLog.has(s_boot.diveId)) s_diveId = s_boot.diveId;
  } else if (wasDiving) {                               // se apagó ya fuera, sin darla por terminada: cuenta para volar
    if (s_boot.dive_s >= DIVE_MIN_S) core.fly.divedBeforeOff(s_boot.hadDeco);
    s_boot.inDive = 0;
    s_boot.fly_s = core.fly.left_s; s_boot.since_s = core.fly.since_s; s_boot.flyWhy = core.fly.why;
    writeState(s_boot);
  }
  if (s_utcAtBoot) setClock(utcNow(), s_tzMin);         // descuenta el tiempo apagado, como cuando la da el móvil
  core.depth = depthFrom(pAmb, core.surface.bar);
  publish(pAmb, tempC, false);

  setupRoutes();
  if (submerged) setCpuFrequencyMhz(80); else wifiStart();

  s_loopTask = xTaskGetCurrentTaskHandle();
  xTaskCreatePinnedToCore(depthTask, "depthTask", 8192, nullptr, 2, nullptr, 0);   // Core 0
  Serial.println("Listo");
}

void loop(void) {
  if (s_wifiOn) { dnsServer.processNextRequest(); server.handleClient(); }

  float heading = readCompass();
  g_heading = heading;
  readBoard();

  Shared s = snapshot();
  if (millis() - s.beat > 3000UL) s.sensorLost = true;  // la tarea de profundidad se ha parado

  if (s.session.active && !s_open) openDive(s);
  if (!s.session.active && s_open) closeDive(s);
  logSample(s);

  // Guardar el nitrógeno: cada 30 s buceando, cada 5 min mientras quede de más
  static unsigned long savedMs = 0;
  static bool pending = true;
  if (millis() - savedMs > (s_open ? 30000UL : 300000UL)) {
    savedMs = millis();
    bool keep = s_open || s.residual || s.fly.left_s > 0 || s.cns >= 1.0f;
    if (keep || pending) { saveState(s); pending = keep; }
  }

  const bool blink = (millis() / 500UL) & 1;
  AlertInput in;
  in.sensorLost = s.sensorLost; in.leak = s_leak; in.diving = s.session.active;
  in.depth = s.depth; in.ascent = s.ascent; in.ppO2 = s.ppO2; in.deco = s.deco;
  in.cnsHigh = s.cns >= CNS_WARN && (millis() / 1000UL) % 30 < 5;                            // 5 s cada medio minuto
  in.safetyVisible = s.safety.visible(s.depth);
  in.batteryLow = s_batteryPct >= 0 && s_batteryPct <= 15 && (millis() / 1000UL) % 60 < 5;   // 5 s cada minuto
  in.gapUnknown = gapMatters(s);

  ScreenData d;
  d.heading = heading; d.battery = s_batteryPct; d.depth = s.depth; d.tempC = s.tempC; d.ascent = s.ascent;
  d.sensorLost = s.sensorLost; d.sim = s_sim; d.elapsed_s = (long)s.session.shown(); d.deco = s.deco;
  d.o2 = DiveCore::gasPercent(s.gas); d.mod = s.gas.mod(PPO2_MAX, s.pSurf); d.ppO2 = s.ppO2; d.cns = s.cns;
  d.fly_s = s.session.active ? 0 : (long)s.fly.left_s;
  if (s_utcAtBoot && !s.session.active) d.clock_min = (int)(((utcNow() / 60 + s_tzMin) % 1440 + 1440) % 1440);
  d.wifi = s_wifiOn && s_board == BOARD_V4;       // en las demás está siempre
  d.safetyLeft_s = s.safety.left(); d.alert = chooseAlert(in); d.blink = blink;
  screen.draw(d);
  updateLeds(s.depth, alertIsUrgent(d.alert), blink);

  if (s_board == BOARD_V4) {
    // Si nunca ha notado un golpecito no se apaga nada: no habría forma de volver a encenderlo.
    // Con un ordenador enchufado tampoco, o se cortaría el USB al grabar el programa.
    const bool busy = s_open || s.session.active || s_sim || alertIsUrgent(d.alert) || calState.collecting ||
                      !s_accelOk || !s_tapsWork || Serial.isPlugged();
    const int light = power.light(millis(), busy);
    if (s_wifiOn && !busy && !power.wifi(millis())) wifiStop();
    if (light) backlight(light); else sleepAtSurface(s);
  }

  delay(30);
}
