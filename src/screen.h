// Pantalla ST7735, 160×128 apaisada. Solo usa Adafruit_GFX, así que en el PC se dibuja en una imagen (ver test/).
//
//   y   0..15   Rumbo en grados · cardinal · batería
//   y  16..77   PROF · gas · tiempo · profundidad en grande
//   y  78..95   NDL o DECO (en superficie, lo que falta para volar) · temperatura o techo
//   y  96..127  Barra de brújula, o el aviso si lo hay
//
// Cada zona recuerda lo último que pintó y solo se redibuja si cambia.
#pragma once
#include <Adafruit_GFX.h>
#include "dive.h"

struct ScreenData {
  float heading = -1;          // -1 = sin brújula
  int   battery = -1;          // %, -1 = no se mide
  float depth = 0, tempC = 0, ascent = 0;
  bool  sensorLost = false, sim = false;
  long  elapsed_s = 0;
  int   clock_min = -1;        // hora local en minutos, para enseñarla en superficie; -1 = se bucea o no se sabe
  bool  wifi = false;
  int   o2 = 0;                // % del nitrox, 0 = aire
  float mod = 0, ppO2 = 0, cns = 0;
  long  fly_s = 0;             // 0 = ya se puede volar, o se está buceando
  DecoResult deco = DECO_CLEAR;
  float safetyLeft_s = 0;
  Alert alert = ALERT_NONE;
  bool  blink = false;         // cambia dos veces por segundo
};

class Screen {
  static const int W = 160, Y_DEPTH = 16, Y_DATA = 78, Y_CPASS = 96, H_CPASS = 32;
  static constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
  static const uint16_t BLACK = 0x0000, WHITE = 0xFFFF, RED = 0xF800, GREEN = 0x07E0, YELLOW = 0xFFE0,
                        CYAN = 0x07FF, MAGENTA = 0xF81F, DIM = 0x4208, MID = 0xB596, ORANGE = 0xFB00,
                        LIME = 0xC726;
  Adafruit_GFX& g;
  char head_[12] = "", num_[8] = "", time_[8] = "", left_[10] = "", right_[12] = "", ban_[60] = "", gas_[12] = "";
  uint32_t numKey_ = ~0u, leftKey_ = ~0u, simKey_ = ~0u, banKey_ = ~0u;
  int batKey_ = -2, cpass_ = -999;
  bool flyRow_ = false;

  // true si el texto (o la clave de color) ha cambiado
  template <size_t N> static bool changed(char (&old)[N], const char* now) {
    if (!strcmp(old, now)) return false;
    strncpy(old, now, N - 1); old[N - 1] = 0;
    return true;
  }
  void text(int x, int y, int size, uint16_t fg, uint16_t bg, const char* s) {
    g.setTextWrap(false); g.setTextSize(size); g.setTextColor(fg, bg); g.setCursor(x, y); g.print(s);
  }
  void centered(int y, int size, uint16_t fg, uint16_t bg, const char* s) {
    text((W - (int)strlen(s) * 6 * size + size) / 2, y, size, fg, bg, s);
  }

  static const char* cardinal(float h) {
    static const char* C[] = {"N", "NE", "E", "SE", "S", "SO", "O", "NO"};
    return C[(int)((h + 22.5f) / 45.0f) & 7];
  }

  void header(const ScreenData& d) {
    char b[24];
    if (d.heading < 0) snprintf(b, sizeof(b), "---");
    else snprintf(b, sizeof(b), "%3d", ((int)(d.heading + 0.5f)) % 360);
    if (changed(head_, b)) {
      text(2, 4, 1, CYAN, BLACK, b);
      if (d.heading >= 0) text(20, 4, 1, CYAN, BLACK, "\xF7");
      g.fillRect(55, 0, 50, 16, BLACK);
      if (d.heading >= 0) centered(0, 2, WHITE, BLACK, cardinal(d.heading));
    }
    if (d.battery != batKey_) {
      batKey_ = d.battery;
      g.fillRect(108, 0, W - 108, 16, BLACK);
      if (d.battery >= 0) {
        uint16_t c = d.battery <= 15 ? RED : d.battery <= 30 ? YELLOW : GREEN;
        snprintf(b, sizeof(b), "%3d%%", d.battery);
        text(110, 4, 1, c, BLACK, b);
        g.drawRect(137, 3, 18, 10, MID); g.fillRect(155, 6, 2, 4, MID);
        g.fillRect(139, 5, (14 * d.battery + 50) / 100, 6, c);
      }
    }
  }

  void depth(const ScreenData& d) {
    char b[24];
    uint32_t col = d.sensorLost ? RED : d.sim ? MAGENTA : GREEN;
    if (d.sensorLost) snprintf(b, sizeof(b), " --.-"); else snprintf(b, sizeof(b), "%5.1f", d.depth);
    if (changed(num_, b) || col != numKey_) {
      numKey_ = col;
      text(4, Y_DEPTH + 3, 1, MID, BLACK, "PROF");
      text(12, 35, 4, col, BLACK, b);
      text(136, 43, 2, col, BLACK, "m");
    }
    if (d.o2) snprintf(b, sizeof(b), "EAN%d %dm", d.o2, (int)d.mod); else snprintf(b, sizeof(b), "AIRE");
    if (changed(gas_, b)) {                     // el gas y su profundidad máxima, siempre a la vista
      g.fillRect(38, Y_DEPTH + 1, 84, 12, BLACK);
      if (d.o2) g.fillRect(46, Y_DEPTH + 1, 34, 11, LIME);
      if (d.o2) { char* m = strchr(b, ' '); *m = 0; text(48, Y_DEPTH + 3, 1, BLACK, LIME, b); text(85, Y_DEPTH + 3, 1, LIME, BLACK, m + 1); }
      else text(68, Y_DEPTH + 3, 1, MID, BLACK, b);
    }
    long s = d.elapsed_s;
    if (d.clock_min >= 0) snprintf(b, sizeof(b), "%2dh%02d", d.clock_min / 60, d.clock_min % 60);   // con h: que no parezca el tiempo de buceo
    else if (s >= 6000) snprintf(b, sizeof(b), "%3ld m", s / 60); else snprintf(b, sizeof(b), "%02ld:%02ld", s / 60, s % 60);
    if (changed(time_, b)) text(W - 34, Y_DEPTH + 3, 1, WHITE, BLACK, b);
    const uint32_t strip = d.sim ? 1 : d.wifi ? 2 : 0;
    if (strip != simKey_) {                     // que no se confunda con una inmersión de verdad
      simKey_ = strip;
      g.fillRect(0, 68, W, 10, d.sim ? MAGENTA : BLACK);
      if (d.sim) centered(69, 1, BLACK, MAGENTA, "SIMULACION - SIN SENSOR");
      else if (d.wifi) centered(69, 1, CYAN, BLACK, "WIFI  192.168.4.1");
      if (!d.sim) g.drawFastHLine(0, Y_DATA, W, rgb(40, 40, 40));
    }
  }

  void data(const ScreenData& d) {
    char b[24]; uint32_t col;
    const bool fly = d.fly_s > 0 && !d.sensorLost && !d.deco.in_deco;
    if (fly != flyRow_) { flyRow_ = fly; g.fillRect(0, Y_DATA + 1, W, 17, BLACK); left_[0] = right_[0] = 0; }
    if (fly) {
      long m = (d.fly_s + 59) / 60;
      snprintf(b, sizeof(b), "%2ldh%02ld", m / 60, m % 60);
      if (changed(left_, b)) {
        leftKey_ = ~0u;
        text(4, Y_DATA + 1, 1, MID, BLACK, "VOLAR"); text(4, Y_DATA + 10, 1, MID, BLACK, "EN");
        text(40, Y_DATA + 2, 2, CYAN, BLACK, b);
      }
      snprintf(b, sizeof(b), "%.1f\xF7" "C", d.tempC);
      if (changed(right_, b)) { g.fillRect(104, Y_DATA + 1, W - 104, 17, BLACK); text(W - 4 - (int)strlen(b) * 6, Y_DATA + 6, 1, ORANGE, BLACK, b); }
      return;
    }
    if (d.sensorLost)        { snprintf(b, sizeof(b), "NDL --"); col = RED; }
    else if (d.deco.in_deco) { snprintf(b, sizeof(b), "DECO"); col = RED; }
    else {
      int m = (int)d.deco.ndl_min;
      if (m > 99) snprintf(b, sizeof(b), "NDL>99"); else snprintf(b, sizeof(b), "NDL %d", m);
      col = m < 5 ? YELLOW : GREEN;
    }
    if (changed(left_, b) || col != leftKey_) {
      leftKey_ = col;
      g.fillRect(0, Y_DATA + 1, 90, 17, BLACK);
      text(4, Y_DATA + 2, 2, col, BLACK, b);
    }
    if (d.deco.in_deco) snprintf(b, sizeof(b), "Techo %.1f", d.deco.ceiling_m);
    else                snprintf(b, sizeof(b), "%.1f\xF7" "C", d.tempC);
    if (changed(right_, b)) {
      g.fillRect(90, Y_DATA + 1, W - 90, 17, BLACK);
      text(W - 4 - (int)strlen(b) * 6, Y_DATA + 6, 1, d.deco.in_deco ? RED : ORANGE, BLACK, b);
    }
  }

  void compass(const ScreenData& d) {
    int h = d.heading < 0 ? -1 : (int)d.heading;
    if (h == cpass_) return;
    cpass_ = h;
    g.fillRect(0, Y_CPASS + 1, W, H_CPASS - 1, BLACK);
    if (h < 0) { centered(Y_CPASS + 12, 1, MID, BLACK, "SIN BRUJULA"); return; }
    const int cx = W / 2, fov = 90;
    g.fillTriangle(cx, Y_CPASS + 2, cx - 5, Y_CPASS + 11, cx + 5, Y_CPASS + 11, RED);
    for (int i = 0; i < 360; i += 15) {
      int diff = i - h;
      if (diff < -180) diff += 360;
      if (diff > 180) diff -= 360;
      int x = cx + diff * W / fov;
      if (x < 0 || x >= W) continue;
      if (i % 90 == 0) {
        g.drawLine(x, Y_CPASS + 12, x, Y_CPASS + 23, WHITE);
        text(x - 3, Y_CPASS + 24, 1, CYAN, BLACK, cardinal(i));
      } else g.drawLine(x, Y_CPASS + (i % 45 ? 17 : 14), x, Y_CPASS + 23, i % 45 ? DIM : MID);
    }
  }

  // Aviso: una línea pequeña y otra grande (13 letras como mucho) en el sitio de la brújula
  void banner(const ScreenData& d) {
    char a[32] = "", b[24] = ""; uint16_t c = RED;
    int left = (int)ceilf(d.safetyLeft_s);
    switch (d.alert) {
      case ALERT_SENSOR:  snprintf(a, sizeof(a), "SENSOR DE PRESION"); snprintf(b, sizeof(b), "NO RESPONDE"); break;
      case ALERT_LEAK:    snprintf(a, sizeof(a), "SUBE CON CALMA"); snprintf(b, sizeof(b), "AGUA DENTRO"); break;
      case ALERT_CEILING: snprintf(a, sizeof(a), "DESCOMPRESION"); snprintf(b, sizeof(b), "BAJA A %.0f m", d.deco.stop_m); break;
      case ALERT_FAST:    snprintf(a, sizeof(a), "SUBES A %.0f m/min", d.ascent); snprintf(b, sizeof(b), "FRENA"); break;
      case ALERT_O2_HIGH: snprintf(a, sizeof(a), "OXIGENO A %.2f bar", d.ppO2); snprintf(b, sizeof(b), "SUBE A %d m", (int)d.mod); break;
      case ALERT_O2:      snprintf(a, sizeof(a), "OXIGENO A %.2f bar", d.ppO2); snprintf(b, sizeof(b), "MAXIMO %d m", (int)d.mod); c = YELLOW; break;
      case ALERT_CNS:     snprintf(a, sizeof(a), "OXIGENO ACUMULADO"); snprintf(b, sizeof(b), "%.0f %%", d.cns); c = d.cns >= 100 ? RED : YELLOW; break;
      case ALERT_FASTISH: snprintf(a, sizeof(a), "SUBES A %.0f m/min", d.ascent); snprintf(b, sizeof(b), "MAS DESPACIO"); c = YELLOW; break;
      case ALERT_DECO:    snprintf(a, sizeof(a), "PARADA  salida en %d min", d.deco.tts_min);
                          snprintf(b, sizeof(b), "%.0f m  %d min", d.deco.stop_m, d.deco.stop_min); break;
      case ALERT_SAFETY:  snprintf(a, sizeof(a), "PARADA DE SEGURIDAD"); snprintf(b, sizeof(b), "5 m  %d:%02d", left / 60, left % 60); c = GREEN; break;
      case ALERT_BATTERY: snprintf(a, sizeof(a), "BATERIA BAJA"); snprintf(b, sizeof(b), "%d %%", d.battery); c = YELLOW; break;
      case ALERT_NO_CLOCK:snprintf(a, sizeof(a), "HORA DESCONOCIDA"); snprintf(b, sizeof(b), "ABRE LA WEB"); c = YELLOW; break;
      default: break;
    }
    bool inv = !alertIsUrgent(d.alert) || d.blink;     // los urgentes parpadean
    char all[60]; snprintf(all, sizeof(all), "%s|%s", a, b);
    uint32_t key = (uint32_t)c << 1 | inv;
    if (!changed(ban_, all) && key == banKey_) return;
    banKey_ = key;
    uint16_t bg = inv ? c : (uint16_t)BLACK, fg = inv ? (c == RED ? (uint16_t)WHITE : (uint16_t)BLACK) : c;
    g.fillRect(0, Y_CPASS + 1, W, H_CPASS - 1, bg);
    centered(Y_CPASS + 3, 1, fg, bg, a);
    centered(Y_CPASS + 14, 2, fg, bg, b);
  }

public:
  explicit Screen(Adafruit_GFX& gfx) : g(gfx) {}

  void frame() {                                 // en negro, y a pintarlo todo otra vez
    head_[0] = num_[0] = time_[0] = left_[0] = right_[0] = ban_[0] = gas_[0] = 0;
    numKey_ = leftKey_ = simKey_ = banKey_ = ~0u; batKey_ = -2; cpass_ = -999; flyRow_ = false;
    g.fillScreen(BLACK);
    for (int y : {Y_DEPTH, Y_DATA, Y_CPASS}) g.drawFastHLine(0, y, W, rgb(40, 40, 40));
  }
  void draw(const ScreenData& d) {
    header(d); depth(d); data(d);
    if (d.alert == ALERT_NONE) {
      if (banKey_ != ~0u) { banKey_ = ~0u; ban_[0] = 0; cpass_ = -999; }
      compass(d);
    } else banner(d);
  }
};
