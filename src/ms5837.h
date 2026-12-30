// MS5837-30BA sobre Wire1. Cada lectura se comprueba: un sensor que falla se nota, no inventa profundidad.
// Protocolo y fórmulas: hoja de datos TE Connectivity MS5837-30BA.
#pragma once
#include <stdint.h>
#include <string.h>

struct Ms5837Math {
  // C[0] lleva el CRC en los 4 bits altos
  static uint8_t crc4(const uint16_t in[7]) {
    uint16_t p[8]; memcpy(p, in, 14); p[0] &= 0x0FFF; p[7] = 0;
    uint16_t rem = 0;
    for (uint8_t i = 0; i < 16; i++) {
      rem ^= (i & 1) ? (uint16_t)(p[i >> 1] & 0x00FF) : (uint16_t)(p[i >> 1] >> 8);
      for (uint8_t b = 8; b > 0; b--) rem = (rem & 0x8000) ? (rem << 1) ^ 0x3000 : (rem << 1);
    }
    return (rem >> 12) & 0x0F;
  }
  // Todo ceros también da CRC correcto: con el cable suelto hay que descartarlo aparte
  static bool promOk(const uint16_t C[7]) {
    for (int i = 1; i < 7; i++) if (C[i] == 0 || C[i] == 0xFFFF) return false;
    return crc4(C) == (C[0] >> 12);
  }
  static void convert(const uint16_t C[7], uint32_t D1, uint32_t D2, float& bar, float& tempC) {
    int32_t dT   = (int32_t)(D2 - (uint32_t)C[5] * 256UL);
    int64_t sens = (int64_t)C[1] * 32768 + (int64_t)C[3] * dT / 256;
    int64_t off  = (int64_t)C[2] * 65536 + (int64_t)C[4] * dT / 128;
    int32_t temp = 2000 + (int32_t)((int64_t)dT * C[6] / 8388608);
    int64_t t2   = (int64_t)(temp - 2000) * (temp - 2000);
    int64_t ti, offi, sensi;
    if (temp < 2000) {
      ti = 3 * (int64_t)dT * dT / 8589934592LL; offi = 3 * t2 / 2; sensi = 5 * t2 / 8;
    } else {
      ti = 2 * (int64_t)dT * dT / 137438953472LL; offi = t2 / 16; sensi = 0;
    }
    temp -= (int32_t)ti; off -= offi; sens -= sensi;
    int32_t p = (int32_t)(((int64_t)D1 * sens / 2097152 - off) / 8192);
    bar = p / 10000.0f;                         // la fórmula da décimas de mbar
    tempC = temp / 100.0f;
  }
  static bool plausible(float bar, float tempC) {
    return bar > 0.5f && bar < 30.0f && tempC > -5.0f && tempC < 60.0f;
  }
};

// Mediana de las 3 últimas: se come una lectura disparatada suelta
struct Median3 {
  float v[3]; int n = 0;
  void reset() { n = 0; }
  float add(float x) {
    if (n < 3) { v[n++] = x; if (n < 3) return x; }
    else { v[0] = v[1]; v[1] = v[2]; v[2] = x; }
    float a = v[0], b = v[1], c = v[2];
    return a > b ? (b > c ? b : (a > c ? c : a)) : (a > c ? a : (b > c ? c : b));
  }
};

#ifdef ARDUINO
#include <Wire.h>

class Ms5837 {
  static const uint8_t ADDR = 0x76;
  uint16_t C_[7];

  static bool command(uint8_t cmd) {
    Wire1.beginTransmission(ADDR);
    Wire1.write(cmd);
    return Wire1.endTransmission() == 0;
  }
  static bool readBytes(uint8_t cmd, uint8_t n, uint32_t& out) {
    if (!command(cmd) || Wire1.requestFrom(ADDR, n) != n) return false;
    out = 0;
    while (n--) out = (out << 8) | (uint8_t)Wire1.read();
    return true;
  }
  static bool adc(uint8_t cmd, uint32_t& out) {
    if (!command(cmd)) return false;
    vTaskDelay(pdMS_TO_TICKS(20));              // OSR 8192 necesita 18 ms
    return readBytes(0x00, 3, out) && out != 0 && out != 0xFFFFFF;
  }

public:
  bool begin(int sda, int scl) {
    Wire1.begin(sda, scl);
    Wire1.setTimeOut(20);
    for (int i = 0; i < 5; i++) { if (init()) return true; delay(100); }
    return false;
  }
  bool init() {
    command(0x1E);                              // reset; puede no contestar
    vTaskDelay(pdMS_TO_TICKS(15));
    for (uint8_t i = 0; i < 7; i++) {
      uint32_t w;
      if (!readBytes(0xA0 + i * 2, 2, w)) return false;
      C_[i] = (uint16_t)w;
    }
    return Ms5837Math::promOk(C_);
  }
  // Tarda unos 40 ms. false = no vale, no usar bar ni tempC.
  bool read(float& bar, float& tempC) {
    uint32_t d1, d2; float b, t;
    if (!adc(0x4A, d1) || !adc(0x5A, d2)) return false;
    Ms5837Math::convert(C_, d1, d2, b, t);
    if (!Ms5837Math::plausible(b, t)) return false;
    bar = b; tempC = t;
    return true;
  }
};
#endif
