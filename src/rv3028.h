// Reloj RV-3028-C7 de la placa v4, en el bus de la brújula (Wire, solo Core 1). Guarda la hora con el aparato apagado.
// Se usa su contador de segundos UNIX; el calendario no hace falta. Hoja de datos: Micro Crystal, rev. 1.4.
#pragma once
#include <stdint.h>

struct Rv3028Math {
  static const uint8_t PORF = 0x01, EEBUSY = 0x80;                 // registro 0Eh
  // CLKOUT apagado (viene encendido a 32 kHz)
  static uint8_t clkout(uint8_t now) { return now & 0x7F; }
  // Paso a batería por nivel (BSM = 11), que viene desactivado; FEDE a 1, como pide la hoja; cargador apagado, porque
  // el respaldo es la propia batería. El bit 7 es del ajuste de fábrica del cristal: no se toca.
  static uint8_t backup(uint8_t now) { return (now & 0x80) | 0x1C; }

  static uint32_t fromBytes(const uint8_t b[4]) { return b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24; }
  static void toBytes(uint32_t t, uint8_t b[4]) { for (int i = 0; i < 4; i++) b[i] = (uint8_t)(t >> 8 * i); }

  // ¿Nos fiamos de esa hora? saved = la última que se guardó con el nitrógeno: si el reloj va por detrás, se ha perdido.
  static bool trusted(int64_t utc, int64_t saved) { return utc >= 1767225600LL && utc < 4102444800LL && utc >= saved; }
};

#ifdef ARDUINO
#include <Wire.h>

class Rv3028 {
  static const uint8_t ADDR = 0x52, UNIX = 0x1B, STATUS = 0x0E, CTRL1 = 0x0F, CTRL2 = 0x10,
                       EEADDR = 0x25, EEDATA = 0x26, EECMD = 0x27, CLKOUT = 0x35, BACKUP = 0x37, EERD = 0x08;
  bool ok_ = false;

  static bool put(uint8_t reg, const uint8_t* b, uint8_t n) {
    Wire.beginTransmission(ADDR); Wire.write(reg);
    while (n--) Wire.write(*b++);
    return Wire.endTransmission() == 0;
  }
  static bool put(uint8_t reg, uint8_t v) { return put(reg, &v, 1); }
  static bool get(uint8_t reg, uint8_t* b, uint8_t n) {
    Wire.beginTransmission(ADDR); Wire.write(reg);
    if (Wire.endTransmission() != 0 || Wire.requestFrom(ADDR, n) != n) return false;
    while (n--) *b++ = (uint8_t)Wire.read();
    return true;
  }
  static bool idle() {                            // al encender tarda unos 66 ms en leer su configuración
    uint8_t s;
    for (int i = 0; i < 40; i++) { if (get(STATUS, &s, 1) && !(s & Rv3028Math::EEBUSY)) return true; delay(5); }
    return false;
  }
  static bool store(uint8_t reg, uint8_t v) {     // un byte a su memoria permanente
    if (!idle() || !put(EEADDR, reg) || !put(EEDATA, v) || !put(EECMD, 0x00) || !put(EECMD, 0x21)) return false;
    delay(20);
    return idle();
  }
  // Una sola vez en la vida de la placa. Se escribe con el paso a batería desactivado, como pide la hoja de datos.
  static bool configure() {
    uint8_t clk, bak, ctl;
    if (!get(CLKOUT, &clk, 1) || !get(BACKUP, &bak, 1)) return false;
    const uint8_t wantClk = Rv3028Math::clkout(clk), wantBak = Rv3028Math::backup(bak);
    if (clk == wantClk && bak == wantBak) return true;
    if (!get(CTRL1, &ctl, 1) || !put(CTRL1, ctl | EERD)) return false;      // que no la relea a medias
    bool ok = idle() && put(BACKUP, bak & 0xF3) && store(CLKOUT, wantClk) && store(BACKUP, wantBak);
    ok = put(CLKOUT, wantClk) && put(BACKUP, wantBak) && ok;                // y en uso desde ya, aunque no se haya guardado
    ok = put(CTRL1, ctl & ~EERD) && ok;
    Serial.printf("Reloj: configurado %s\n", ok ? "OK" : "FALLO");
    return ok;
  }

public:
  bool begin() {
    ok_ = false;
    for (int i = 0; i < 5 && !ok_; i++) { Wire.beginTransmission(ADDR); ok_ = Wire.endTransmission() == 0; if (!ok_) delay(20); }
    if (ok_ && !(idle() && configure())) Serial.println("Reloj: puede perder la hora al apagarlo");
    return ok_;
  }
  bool ok() const { return ok_; }

  // Segundos UTC, o 0 si no hay reloj, no contesta o se quedó sin batería (PORF)
  int64_t now() {
    uint8_t s, a[4], b[4];
    if (!ok_ || !get(STATUS, &s, 1) || (s & Rv3028Math::PORF)) return 0;
    for (int i = 0; i < 4; i++)                   // no se congela al leerlo: dos lecturas iguales
      if (get(UNIX, a, 4) && get(UNIX, b, 4) && !memcmp(a, b, 4)) return Rv3028Math::fromBytes(a);
    return 0;
  }
  bool set(int64_t utc) {
    uint8_t c, s, b[4];
    if (!ok_ || !get(CTRL2, &c, 1) || !put(CTRL2, c | 0x01)) return false;  // RESET: el segundo empieza ahora
    Rv3028Math::toBytes((uint32_t)utc, b);
    if (!put(UNIX, b, 4) || !get(STATUS, &s, 1) || !put(STATUS, s & ~Rv3028Math::PORF)) return false;
    int64_t r = now();
    return r >= utc && r <= utc + 2;
  }
};
#endif
