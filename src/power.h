// Ahorro de batería de la placa v4: cuándo se apagan la pantalla y el WiFi, y cuándo se puede dormir.
// Sin Arduino: se prueba en el PC (ver test/). Los tiempos son de millis() y se restan sin signo, así que da igual que se desborde.
#pragma once
#include <stdint.h>

static const uint32_t SCREEN_ON_MS = 60000;     // sin tocarlo, la pantalla se apaga al minuto
static const uint32_t SCREEN_DIM_MS = 10000;    // los últimos segundos, atenuada: avisa de que se va a apagar
static const uint32_t WIFI_ON_MS   = 300000;    // el WiFi, a los 5 min de la última vez que se usó
static const uint32_t SLEEP_MS     = 3000;      // durmiendo, se mide la presión cada tanto
static const float    WAKE_DEPTH_M = 0.4f;      // más hondo que esto: despertar, puede empezar la inmersión
static const uint32_t WET_MS       = 2000;      // agua seguida este tiempo → aviso
static const uint32_t TAP_GAP_MS   = 800;       // dos avisos de golpecitos más juntos son el mismo

class PowerPlan {
  uint32_t used_ = 0, wifi_ = 0;
  bool     wifiOn_ = false;
public:
  void use(uint32_t now)    { used_ = now; }                           // enciende la pantalla
  void portal(uint32_t now) { wifi_ = used_ = now; wifiOn_ = true; }   // enciende el WiFi, o alguien lo está usando
  void wifiOff()            { wifiOn_ = false; }
  bool wifi(uint32_t now) {
    if (wifiOn_ && now - wifi_ >= WIFI_ON_MS) wifiOn_ = false;
    return wifiOn_;
  }
  // busy = buceando, con un aviso urgente o con algo a medias: ni se atenúa ni se duerme
  int light(uint32_t now, bool busy) {                                 // brillo en %, 0 = a dormir
    if (busy || wifi(now)) used_ = now;
    uint32_t idle = now - used_;
    return idle >= SCREEN_ON_MS ? 0 : idle >= SCREEN_ON_MS - SCREEN_DIM_MS ? 25 : 100;
  }
};

// El GPIO 12 baja con agua entre los contactos y, en la v4, también con dos golpecitos en la carcasa.
// Los golpecitos son un pulso corto y el acelerómetro los reconoce como suyos; el agua se queda.
class WetOrTap {
  uint32_t dry_ = 0, tap_ = 0;
  bool     first_ = true, wet_ = false;
public:
  // low = nivel del pin; fell = ha bajado desde la última llamada; ours = el acelerómetro dice que es él.
  // Devuelve true si han sido unos golpecitos.
  bool update(bool low, bool fell, bool ours, uint32_t now) {
    if (first_) { first_ = false; dry_ = now; tap_ = now - TAP_GAP_MS; }
    if (!low || ours) dry_ = now;
    if (now - dry_ > WET_MS) wet_ = true;                              // una vez mojado, el aviso se queda
    if (!(low ? ours : fell) || now - tap_ < TAP_GAP_MS) return false;
    tap_ = now;
    return true;
  }
  void ignore(uint32_t now) { dry_ = tap_ = now; first_ = false; }     // el que lo acaba de despertar ya ha contado
  bool wet() const { return wet_; }
};
