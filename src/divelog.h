// Registro de inmersiones: formato, estadísticas y exportación (JSON para el portal, UDDF para
// Subsurface, DiveDrop/SSI, etc.). La parte sin tarjeta se compila también en el PC (ver test/).
//
// En la microSD, dos ficheros por inmersión:
//   /buceos/00012.csv   t_s,prof_m,temp_c,rumbo_deg,ndl_min,techo_m   (una fila cada 5 s)
//   /buceos/00012.txt   clave=valor: sitio, inicio, si es simulada…
#pragma once
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "dive.h"

static const char LOG_HEADER[] = "t_s,prof_m,temp_c,rumbo_deg,ndl_min,techo_m";

struct LogRow {
  uint32_t t = 0;
  float depth = 0, temp = 0, heading = -1, ndl = NDL_MAX, ceiling = 0;   // heading -1 = sin brújula

  bool parse(const char* s) {
    char* e;
    t = strtoul(s, &e, 10); if (e == s || *e != ',') return false;
    float* f[] = {&depth, &temp, &heading, &ndl, &ceiling};
    for (int i = 0; i < 5; i++) {
      const char* b = e + 1;
      *f[i] = strtof(b, &e);
      if (e == b) return false;
      if (*e != ',') return i >= 2;             // las antiguas solo traen hasta el rumbo
    }
    return true;
  }
  int print(char* out, size_t n) const {
    return snprintf(out, n, "%lu,%.1f,%.1f,%.0f,%.0f,%.1f", (unsigned long)t, depth, temp, heading, ndl, ceiling);
  }
};

// Se calculan siempre leyendo el fichero: así valen también si se cortó la corriente a medias.
// Las filas del final en superficie no cuentan.
struct DiveStats {
  static const int MINI = 48;
  uint32_t rows = 0, end_t = 0;
  float maxDepth = 0, minDepth = 0, sumDepth = 0, maxTemp = -99, minTemp = 99;
  float hx = 0, hy = 0, maxAscent = 0, maxCeiling = 0;
  uint32_t headings = 0;
  float mini[MINI]; int miniN = 0;

  void add(const LogRow& r) {
    if (r.depth < DIVE_END_M) { pend_++; pendSum_ += r.depth; return; }
    if (!rows) { pend_ = 0; pendSum_ = 0; }
    if (rows && !pend_ && r.t > prevT_) {
      float v = (prevD_ - r.depth) * 60.0f / (float)(r.t - prevT_);
      if (v > maxAscent) maxAscent = v;
    }
    for (; pend_ > 0; pend_--) { rows++; push(0); }
    sumDepth += pendSum_; pendSum_ = 0;
    rows++; push(r.depth); sumDepth += r.depth;
    if (r.depth > maxDepth) maxDepth = r.depth;
    if (minDepth == 0 || r.depth < minDepth) minDepth = r.depth;
    if (r.temp > maxTemp) maxTemp = r.temp;
    if (r.temp < minTemp) minTemp = r.temp;
    if (r.ceiling > maxCeiling) maxCeiling = r.ceiling;
    if (r.heading >= 0) { headings++; hx += cosf(r.heading * RAD); hy += sinf(r.heading * RAD); }
    prevT_ = end_t = r.t; prevD_ = r.depth;
  }
  float avgDepth() const { return rows ? sumDepth / rows : 0; }
  float avgHeading() const {                    // media circular: 350° y 10° dan 0°, no 180°
    if (!headings) return -1;
    float a = atan2f(hy, hx) / RAD;
    return a < 0 ? a + 360.0f : a;
  }
private:
  static constexpr float RAD = 0.01745329f;
  uint32_t pend_ = 0, prevT_ = 0; float pendSum_ = 0, prevD_ = 0;
  uint32_t per_ = 1, inBucket_ = 0;
  // Perfil en miniatura para la lista: al llenarse, junta puntos de dos en dos
  void push(float d) {
    if (inBucket_ == 0) {
      if (miniN == MINI) {
        for (int i = 0; i < MINI / 2; i++) mini[i] = fmaxf(mini[2 * i], mini[2 * i + 1]);
        miniN = MINI / 2; per_ *= 2;
      }
      mini[miniN++] = d;
    } else mini[miniN - 1] = fmaxf(mini[miniN - 1], d);
    if (++inBucket_ >= per_) inBucket_ = 0;
  }
};

struct DiveMeta {
  uint16_t id = 0;
  char     site[64] = "";
  char     start[20] = "";      // hora local, YYYY-MM-DDTHH:MM; vacía si no se sabe
  bool     sim = false;
  int8_t   safety = -1;         // parada de seguridad: 1 hecha, 0 sin acabar, -1 no tocaba
  uint8_t  o2 = 0;              // % de oxígeno del nitrox, 0 = aire
  int16_t  cns = -1;            // reloj de oxígeno al salir (%), -1 = no se sabe
  uint32_t boot = 0;            // para ponerle fecha cuando el móvil dé la hora
  int32_t  bootSec = 0;

  static bool validStart(const char* s) {
    if (strlen(s) != 16) return false;
    const char* m = "dddd-dd-ddTdd:dd";
    for (int i = 0; i < 16; i++)
      if (m[i] == 'd' ? !(s[i] >= '0' && s[i] <= '9') : s[i] != m[i]) return false;
    return true;
  }
  void setStart(const char* s) { if (validStart(s)) strcpy(start, s); else start[0] = 0; }
  void setSite(const char* s) {
    size_t n = 0;
    for (; *s && n < sizeof(site) - 1; s++) if ((uint8_t)*s >= 32) site[n++] = *s;
    if (*s) while (n && ((uint8_t)*s & 0xC0) == 0x80) s = &site[--n];   // no partir una letra con tilde
    site[n] = 0;
  }
  void setStartUtc(int64_t utc, int tzMin) {
    time_t t = (time_t)(utc + tzMin * 60); struct tm g;
    gmtime_r(&t, &g);
    strftime(start, sizeof(start), "%Y-%m-%dT%H:%M", &g);
  }
  void readLine(const char* l) {
    const char* v = strchr(l, '='); if (!v) return;
    size_t k = v++ - l;
    auto is = [&](const char* n) { return strlen(n) == k && !strncmp(l, n, k); };
    if (is("sitio")) setSite(v);
    else if (is("inicio")) setStart(v);
    else if (is("simulada")) sim = atoi(v);
    else if (is("parada")) safety = atoi(v);
    else if (is("o2")) { int v2 = atoi(v); o2 = v2 >= NITROX_MIN && v2 <= NITROX_MAX ? v2 : 0; }
    else if (is("cns")) cns = atoi(v);
    else if (is("arranque")) boot = strtoul(v, nullptr, 10);
    else if (is("segundo")) bootSec = atoi(v);
  }
  int print(char* out, size_t n) const {
    return snprintf(out, n, "sitio=%s\ninicio=%s\nsimulada=%d\nparada=%d\no2=%d\ncns=%d\narranque=%lu\nsegundo=%ld\n",
                    site, start, sim, safety, o2, cns, (unsigned long)boot, (long)bootSec);
  }
};

struct Sink {
  virtual void write(const char* s, size_t n) = 0;
  virtual ~Sink() {}
  void str(const char* s) { write(s, strlen(s)); }
  void fmt(const char* f, ...) {
    char b[256]; va_list a; va_start(a, f); int n = vsnprintf(b, sizeof(b), f, a); va_end(a);
    if (n > 0) write(b, (size_t)n < sizeof(b) ? n : sizeof(b) - 1);
  }
  void json(const char* s) {
    for (; *s; s++) {
      if (*s == '"' || *s == '\\') { char e[2] = {'\\', *s}; write(e, 2); }
      else if ((uint8_t)*s >= 32) write(s, 1);
    }
  }
  void xml(const char* s) {
    for (; *s; s++) switch (*s) {
      case '&': str("&amp;"); break; case '<': str("&lt;"); break;
      case '>': str("&gt;"); break;  case '"': str("&quot;"); break;
      default: write(s, 1);
    }
  }
};

inline void jsonDive(Sink& o, const DiveMeta& m, const DiveStats& s) {
  o.fmt("{\"id\":%u,\"location\":\"", m.id); o.json(m.site);
  o.fmt("\",\"startTime\":\"%s\",\"sim\":%s,\"durationMin\":%.1f,\"maxDepth\":%.1f,\"avgDepth\":%.1f,\"minDepth\":%.1f,",
        m.start, m.sim ? "true" : "false", s.end_t / 60.0f, s.maxDepth, s.avgDepth(), s.minDepth);
  o.fmt("\"tempMax\":%.1f,\"tempMin\":%.1f,\"avgHeading\":%.0f,\"maxAscent\":%.1f,\"o2\":%d,\"cns\":%d,\"hasDeco\":%s,\"safetyStop\":%s,\"mini\":[",
        s.rows ? s.maxTemp : 0.0f, s.rows ? s.minTemp : 0.0f, s.avgHeading(), s.maxAscent, m.o2, m.cns,
        s.maxCeiling > 0 ? "true" : "false", m.safety < 0 ? "null" : m.safety ? "true" : "false");
  for (int i = 0; i < s.miniN; i++) o.fmt(i ? ",%.1f" : "%.1f", s.mini[i]);
  o.str("]}");
}
inline void jsonSample(Sink& o, const LogRow& r, bool first) {
  o.fmt("%s{\"t\":%.2f,\"depth\":%.1f,\"temp\":%.1f,\"heading\":%.0f,\"ndl\":%.0f,\"ceiling\":%.1f}", first ? "" : ",",
        r.t / 60.0f, r.depth, r.temp, r.heading, r.ndl, r.ceiling);
}

// UDDF 3.2: tiempos en segundos, temperaturas en kelvin.
// gases: un bit por cada mezcla que sale en el fichero (bit 0 = aire, bit 32 = EAN32)
inline void uddfOpen(Sink& o, uint64_t gases) {
  o.str("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<uddf xmlns=\"http://www.streit.cc/uddf/3.2/\" version=\"3.2.0\">\n"
        "<generator><name>DiveComputer</name><type>divecomputer</type></generator>\n"
        "<gasdefinitions>");
  if (gases & 1) o.str("<mix id=\"gas-0\"><name>Aire</name><o2>0.21</o2><n2>0.79</n2><he>0.0</he></mix>");
  for (int p = NITROX_MIN; p <= NITROX_MAX; p++)
    if (gases >> p & 1) o.fmt("<mix id=\"gas-%d\"><name>EAN%d</name><o2>0.%d</o2><n2>0.%d</n2><he>0.0</he></mix>", p, p, p, 100 - p);
  o.str("</gasdefinitions>\n");
}
inline void uddfSite(Sink& o, const DiveMeta& m) {
  if (!m.site[0]) return;
  o.fmt("<site id=\"sitio-%u\"><name>", m.id); o.xml(m.site); o.str("</name></site>\n");
}
inline void uddfDiveOpen(Sink& o, const DiveMeta& m) {
  o.fmt("<repetitiongroup id=\"grupo-%u\"><dive id=\"buceo-%u\">\n<informationbeforedive>", m.id, m.id);
  if (m.site[0]) o.fmt("<link ref=\"sitio-%u\"/>", m.id);
  o.fmt("<divenumber>%u</divenumber>", m.id);
  if (m.start[0]) o.fmt("<datetime>%s:00</datetime>", m.start);
  o.str("</informationbeforedive>\n<samples>\n");
}
inline void uddfSample(Sink& o, const DiveMeta& m, const LogRow& r, bool first) {
  char gas[32] = "";
  if (first) snprintf(gas, sizeof(gas), "<switchmix ref=\"gas-%d\"/>", m.o2);
  o.fmt("<waypoint><depth>%.1f</depth><divetime>%lu</divetime>%s<temperature>%.2f</temperature></waypoint>\n",
        r.depth, (unsigned long)r.t, gas, r.temp + 273.15f);
}
inline void uddfDiveClose(Sink& o, const DiveStats& s) {
  o.fmt("</samples>\n<informationafterdive><lowesttemperature>%.2f</lowesttemperature><greatestdepth>%.1f</greatestdepth>"
        "<averagedepth>%.1f</averagedepth><diveduration>%lu</diveduration></informationafterdive>\n</dive></repetitiongroup>\n",
        s.minTemp + 273.15f, s.maxDepth, s.avgDepth(), (unsigned long)s.end_t);
}

#ifdef ARDUINO
#include <SD.h>

class LineReader {
  File& f_; uint8_t b_[512]; size_t n_ = 0, i_ = 0;
public:
  explicit LineReader(File& f) : f_(f) {}
  bool next(char* out, size_t cap) {
    size_t k = 0; bool any = false;
    for (;;) {
      if (i_ == n_) { n_ = f_.read(b_, sizeof(b_)); i_ = 0; if (n_ == 0 || n_ > sizeof(b_)) { n_ = i_ = 0; break; } }
      char c = b_[i_++]; any = true;
      if (c == '\n') break;
      if (c != '\r' && k + 1 < cap) out[k++] = c;
    }
    out[k] = 0;
    return any;
  }
};

class DiveLog {
public:
  static const int MAX_DIVES = 1000;
  bool ok = false;

  bool begin(int cs) {
    ok = SD.begin(cs);
    if (!ok) return false;
    if (!SD.exists("/buceos")) SD.mkdir("/buceos");
    scan();
    if (SD.exists("/dive.csv")) migrate();
    return true;
  }
  int      count() const { return n_; }
  uint16_t id(int i) const { return ids_[i]; }

  uint16_t create(DiveMeta& m) {
    m.id = n_ ? ids_[n_ - 1] + 1 : 1;
    if (!ok || n_ >= MAX_DIVES) return 0;
    char p[24]; path(p, m.id, "csv");
    File f = SD.open(p, FILE_WRITE);
    if (!f) return 0;
    f.println(LOG_HEADER); f.close();
    writeMeta(m);
    ids_[n_++] = m.id;
    return m.id;
  }
  bool append(uint16_t id, const LogRow& r) {
    char p[24], l[64]; path(p, id, "csv"); r.print(l, sizeof(l));
    File f = SD.open(p, FILE_APPEND);
    if (!f) return false;
    f.println(l); f.close();
    return true;
  }
  void remove(uint16_t id) {
    char p[24]; path(p, id, "csv"); SD.remove(p); path(p, id, "txt"); SD.remove(p);
    int k = 0; for (int i = 0; i < n_; i++) if (ids_[i] != id) ids_[k++] = ids_[i];
    n_ = k;
  }
  void clear() { while (n_) remove(ids_[n_ - 1]); }

  bool has(uint16_t id) const { for (int i = 0; i < n_; i++) if (ids_[i] == id) return true; return false; }

  DiveMeta readMeta(uint16_t id) {
    DiveMeta m; m.id = id;
    char p[24], l[96]; path(p, id, "txt");
    File f = SD.open(p);
    if (f) { LineReader r(f); while (r.next(l, sizeof(l))) m.readLine(l); f.close(); }
    return m;
  }
  bool writeMeta(const DiveMeta& m) {           // a un temporal y renombrar: un corte no lo deja a medias
    char p[24], b[224]; int n = m.print(b, sizeof(b));
    File f = SD.open("/buceos/tmp", FILE_WRITE);
    if (!f) return false;
    bool good = f.write((const uint8_t*)b, n) == (size_t)n; f.close();
    if (!good) return false;
    path(p, m.id, "txt"); SD.remove(p);
    return SD.rename("/buceos/tmp", p);
  }
  // Recorre las filas; fn(LogRow&) devuelve false para dejar de leer
  template <class F> void rows(uint16_t id, F fn) {
    char p[24], l[96]; path(p, id, "csv");
    File f = SD.open(p); if (!f) return;
    LineReader r(f); LogRow w;
    while (r.next(l, sizeof(l))) if (w.parse(l) && !fn(w)) break;
    f.close();
  }
  DiveStats stats(uint16_t id) {
    DiveStats s; rows(id, [&](LogRow& r) { s.add(r); return true; });
    return s;
  }
  static void path(char* out, uint16_t id, const char* ext) { snprintf(out, 24, "/buceos/%05u.%s", id, ext); }

private:
  uint16_t ids_[MAX_DIVES]; int n_ = 0;

  void scan() {
    n_ = 0;
    File d = SD.open("/buceos"); if (!d) return;
    for (File f = d.openNextFile(); f && n_ < MAX_DIVES; f = d.openNextFile()) {
      const char* s = strrchr(f.name(), '/'); s = s ? s + 1 : f.name();
      char* e; unsigned long v = strtoul(s, &e, 10);
      if (e != s && !strcmp(e, ".csv") && v > 0 && v < 65535) {
        int i = n_++; for (; i > 0 && ids_[i - 1] > v; i--) ids_[i] = ids_[i - 1];
        ids_[i] = (uint16_t)v;
      }
      f.close();
    }
    d.close();
  }

  // Formato anterior: todo en /dive.csv, con "#SESSION N" que se repetía en cada encendido.
  // Se reparte en ficheros y el original se conserva como /dive-antiguo.csv.
  void migrate() {
    static uint8_t seen[256];                   // cuántas veces sale cada número
    File f = SD.open("/dive.csv"); if (!f) return;
    { LineReader r(f); char l[96]; while (r.next(l, sizeof(l))) if (!strncmp(l, "#SESSION", 8)) { uint8_t& n = seen[atoi(l + 8) & 255]; if (n < 9) n++; } }
    f.close(); f = SD.open("/dive.csv"); if (!f) return;
    LineReader r(f); char l[96]; DiveMeta m; bool open = false, fake = true; float top = 0; File out;
    auto close = [&]() {
      if (!open) return;
      out.close(); open = false;
      if (top == 0) { remove(m.id); return; }
      if (fake && fabsf(top - 30.0f) < 0.05f) { m.sim = true; writeMeta(m); }   // el perfil de pruebas
    };
    while (r.next(l, sizeof(l))) {
      if (!strncmp(l, "#SESSION", 8)) {
        close();
        m = DiveMeta();
        if (seen[atoi(l + 8) & 255] == 1) oldMeta(atoi(l + 8), m);   // repetido: no se sabe de cuál es la fecha
        if (!create(m)) break;
        char p[24]; path(p, m.id, "csv"); out = SD.open(p, FILE_APPEND);
        open = (bool)out; fake = true; top = 0;
        continue;
      }
      const char* c = strchr(l, ','); LogRow w;
      if (!open || !c || !w.parse(c + 1)) continue;
      if (w.depth > top) top = w.depth;
      if (fabsf(w.temp - 24.5f) > 0.01f) fake = false;
      char b[64]; w.print(b, sizeof(b)); out.println(b);
    }
    close(); f.close();
    SD.remove("/dive-antiguo.csv"); SD.rename("/dive.csv", "/dive-antiguo.csv");
  }
  // /meta.txt: "id|sitio|fecha" (como se escribía) o "id|sitio|lat|lng|fecha" (como se leía)
  void oldMeta(int sess, DiveMeta& m) {
    File f = SD.open("/meta.txt"); if (!f) return;
    LineReader r(f); char l[160];
    while (r.next(l, sizeof(l))) {
      if (atoi(l) != sess) continue;
      int k = 0;
      for (char* p = strchr(l, '|'); p; k++) {
        char* v = p + 1; p = strchr(v, '|'); if (p) *p = 0;
        if (k == 0) m.setSite(v); else if (DiveMeta::validStart(v)) m.setStart(v);
      }
    }
    f.close();
  }
};
#endif
