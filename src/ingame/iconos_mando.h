// dbz3 - Iconos de boton segun el mando. Solo calculo (sin ImGui ni SDL), para poder probarlo suelto:
// que juego de iconos toca, como se llama cada boton en un mando de PlayStation y el dibujo de cada icono.
// El dibujo es nuestro (formas hechas por codigo): no hay arte del juego ni de terceros.
#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace dbz3::iconos {

// ---------- que juego de iconos ----------

// Mandos enchufados. xinput = alguna plaza de XInput ocupada; sony/nintendo = dispositivo HID de esa marca.
struct Mandos { bool xinput = false, sony = false, nintendo = false; };

// "Automatico": que mando es. Manda el ultimo que se toca; con uno solo, ese aunque no se haya tocado.
// Dos jugadores con mandos distintos comparten pantalla: se ve el del ultimo que pulso.
// Con Steam Input o DS4Windows el mando llega como XInput (Xbox): no se adivina, se elige a mano.
inline std::string_view Reconocer(std::string_view antes, const Mandos& hay, bool toca_xinput, bool toca_otro) {
  const std::string_view otro = hay.sony ? "playstation" : hay.nintendo ? "switch" : "xbox";
  if (toca_xinput) return "xbox";
  if (toca_otro) return otro;
  if (!hay.xinput) return otro;
  if (!hay.sony && !hay.nintendo) return "xbox";
  return antes;
}

// Lo que se dibuja: con el teclado en la mano, teclas; si no, lo elegido ("auto" = el mando reconocido).
inline std::string_view Resolver(std::string_view ajuste, bool teclado, std::string_view real) {
  if (teclado || ajuste == "keyboard") return "keyboard";
  return ajuste == "auto" ? real : ajuste;
}

// ---------- nombres ----------

// Nombre de PlayStation del boton que esta en la MISMA posicion fisica. Vacio = se llama igual.
inline std::string_view NombrePS(std::string_view xbox) {
  constexpr std::pair<std::string_view, std::string_view> kNombres[] = {
      {"A", "\xC3\x97"},      // cruz (signo de multiplicar, esta en todas las fuentes)
      {"B", "\xE2\x97\x8B"},  // circulo
      {"X", "\xE2\x96\xA1"},  // cuadrado
      {"Y", "\xE2\x96\xB3"},  // triangulo
      {"LB", "L1"}, {"RB", "R1"}, {"LT", "L2"}, {"RT", "R2"}, {"LS", "L3"}, {"BACK", "SELECT"}};
  for (const auto& [x, ps] : kNombres)
    if (x == xbox) return ps;
  return {};
}

// Lo mismo para Nintendo: las caras van cambiadas de sitio.
inline std::string_view NombreNintendo(std::string_view xbox) {
  constexpr std::pair<std::string_view, std::string_view> kNombres[] = {
      {"A", "B"}, {"B", "A"}, {"X", "Y"}, {"Y", "X"}, {"LB", "L"}, {"RB", "R"}, {"LT", "ZL"}, {"RT", "ZR"},
      {"BACK", "-"}, {"SELECT", "-"}, {"START", "+"}};
  for (const auto& [x, n] : kNombres)
    if (x == xbox) return n;
  return {};
}

// Los textos escriben SELECT (nombre de PlayStation); con mando de Xbox ese boton es BACK. Falso si no habia.
inline bool SelectEsBack(std::string& s) {
  const auto letra = [&](size_t i) { return i < s.size() && std::isalnum(static_cast<unsigned char>(s[i])); };
  bool cambiado = false;
  for (size_t i = s.find("SELECT"); i != std::string::npos; i = s.find("SELECT", i + 1))
    if (!(i && letra(i - 1)) && !letra(i + 6)) s.replace(i, 6, "BACK"), cambiado = true;
  return cambiado;
}

// Al reves: si `v` empieza por un nombre de PlayStation, el de Xbox y cuantos bytes ocupa.
inline std::pair<std::string_view, size_t> DeNombrePS(std::string_view v) {
  for (std::string_view x : {"A", "B", "X", "Y", "LB", "RB", "LT", "RT", "LS"}) {
    const std::string_view ps = NombrePS(x);
    if (v.starts_with(ps)) return {x, ps.size()};
  }
  return {{}, 0};
}

// ---------- dibujo (estilo PlayStation de la epoca, con el canto y el brillo de los iconos del juego) ----------

struct Lienzo {
  int w = 0, h = 0;
  std::vector<uint8_t> rgba;   // alfa sin premultiplicar
};

namespace detalle {

struct Color { float r, g, b, a = 1.0f; };

inline void Poner(Lienzo& l, int x, int y, Color c, float cubre) {
  const float a = c.a * std::clamp(cubre, 0.0f, 1.0f);
  if (a <= 0) return;
  uint8_t* p = &l.rgba[(size_t(y) * l.w + x) * 4];
  const float da = p[3] / 255.0f, sa = a + da * (1 - a);
  const float src[3] = {c.r, c.g, c.b};
  for (int k = 0; k < 3; ++k) p[k] = uint8_t(std::lround((src[k] * a + p[k] * da * (1 - a)) / sa));
  p[3] = uint8_t(std::lround(sa * 255));
}

// Rellena donde dist(x, y) < 0, con un pixel de suavizado. color(x, y) permite degradados.
template <class D, class C>
void Forma(Lienzo& l, D dist, C color) {
  for (int y = 0; y < l.h; ++y)
    for (int x = 0; x < l.w; ++x) {
      const float px = x + 0.5f, py = y + 0.5f, d = dist(px, py);
      if (d < 0.5f) Poner(l, x, y, color(px, py), 0.5f - d);
    }
}

// Caja redondeada (con radio = semilado menor sale un circulo o una pastilla).
inline auto Caja(float cx, float cy, float hx, float hy, float radio) {
  return [=](float x, float y) {
    const float qx = std::fabs(x - cx) - hx + radio, qy = std::fabs(y - cy) - hy + radio;
    return std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - radio;
  };
}

inline float Segmento(float x, float y, float ax, float ay, float bx, float by) {
  const float dx = bx - ax, dy = by - ay, n = dx * dx + dy * dy;
  const float t = n > 0 ? std::clamp(((x - ax) * dx + (y - ay) * dy) / n, 0.0f, 1.0f) : 0.0f;
  return std::hypot(x - ax - t * dx, y - ay - t * dy);
}

inline auto Lisa(Color c) {
  return [c](float, float) { return c; };
}
inline auto Degradado(Color arriba, Color abajo, float y0, float y1) {
  return [=](float, float y) {
    const float t = std::clamp((y - y0) / (y1 - y0), 0.0f, 1.0f);
    return Color{arriba.r + (abajo.r - arriba.r) * t, arriba.g + (abajo.g - arriba.g) * t,
                 arriba.b + (abajo.b - arriba.b) * t, arriba.a + (abajo.a - arriba.a) * t};
  };
}

// El boton oscuro: borde negro, canto plateado, cara oscura y brillo arriba.
inline void Boton(Lienzo& l, float cx, float cy, float hx, float hy, float radio) {
  const float m = std::min(hx, hy), negro = m * 0.10f, canto = m * 0.13f;
  Forma(l, Caja(cx, cy, hx, hy, radio), Lisa({8, 8, 10}));
  Forma(l, Caja(cx, cy, hx - negro, hy - negro, std::max(radio - negro, 0.0f)),
        Degradado({236, 238, 244}, {96, 98, 110}, cy - hy, cy + hy));
  const float r = std::max(radio - negro - canto, 0.0f);
  Forma(l, Caja(cx, cy, hx - negro - canto, hy - negro - canto, r),
        Degradado({78, 80, 90}, {20, 20, 26}, cy - hy * 0.7f, cy + hy * 0.7f));
}

inline void Brillo(Lienzo& l, float cx, float cy, float hx, float hy) {
  Forma(l, Caja(cx, cy - hy * 0.40f, hx * 0.62f, hy * 0.24f, hy * 0.24f),
        Degradado({255, 255, 255, 0.36f}, {255, 255, 255, 0.02f}, cy - hy * 0.64f, cy - hy * 0.16f));
}

// Trazos (lista de puntos x,y; NaN corta la linea) con sombra negra debajo.
inline void Trazos(Lienzo& l, const std::vector<float>& p, float grueso, Color c) {
  const auto dist = [&](float borde) {
    return [&p, borde](float x, float y) {
      float d = 1e9f;
      for (size_t i = 0; i + 3 < p.size(); i += 2)
        if (!std::isnan(p[i]) && !std::isnan(p[i + 2])) d = std::min(d, Segmento(x, y, p[i], p[i + 1], p[i + 2], p[i + 3]));
      return d - borde;
    };
  };
  Forma(l, dist(grueso * 0.5f + grueso * 0.35f), Lisa({0, 0, 0, 0.85f}));
  Forma(l, dist(grueso * 0.5f), Lisa(c));
}

// Letras de palo en una rejilla de 4x6: pares "xy"; ';' levanta el lapiz.
inline const char* Letra(char c) {
  switch (c) {
    case 'L': return "00 06 46";
    case 'R': return "06 00 30 41 42 33 03;23 46";
    case 'S': return "41 30 10 01 02 13 33 44 45 36 16 05";
    case 'E': return "40 00 06 46;03 33";
    case 'C': return "41 30 10 01 05 16 36 45";
    case 'T': return "00 40;20 26";
    case 'A': return "06 02 20 42 46;04 44";
    case 'B': return "06 00 30 41 42 33 03;33 44 45 36 06";
    case 'X': return "00 46;40 06";
    case 'Y': return "00 23 40;23 26";
    case '1': return "11 20 26;16 36";
    case '2': return "01 10 30 41 42 06 46";
    case '3': return "00 30 41 42 33 13;33 44 45 36 06";
    default: return "";
  }
}

// Texto centrado en (cx, cy) con altura de letra `alto`; se estrecha si no cabe en `ancho`.
inline void Texto(Lienzo& l, std::string_view t, float cx, float cy, float ancho, float alto) {
  const float n = float(t.size());
  float u = alto / 6.0f;                      // unidad de la rejilla
  const float total = n * 4 + (n - 1) * 2;    // letras de 4 y huecos de 2
  float ux = std::min(u, ancho / total);
  std::vector<float> p;
  float x0 = cx - total * ux * 0.5f;
  for (const char c : t) {
    for (const char* s = Letra(c); *s; ++s) {
      if (*s == ';') { p.insert(p.end(), {NAN, NAN}); continue; }
      if (*s == ' ') continue;
      p.insert(p.end(), {x0 + (s[0] - '0') * ux, cy - alto * 0.5f + (s[1] - '0') * u});
      ++s;
    }
    p.insert(p.end(), {NAN, NAN});
    x0 += 6 * ux;
  }
  Trazos(l, p, std::max(1.2f, std::min(u, ux * 1.4f) * 1.15f), {246, 246, 250});
}

}  // namespace detalle

// Proporcion ancho/alto de cada icono.
inline float Proporcion(std::string_view b) {
  if (b == "LB" || b == "RB" || b == "LT" || b == "RT") return 1.35f;
  if (b == "START" || b == "BACK" || b == "SELECT") return 1.75f;
  return 1.0f;
}

// Icono de PlayStation para el boton con nombre de Xbox, centrado en un lienzo w x h. Vacio si no lo hay.
// nintendo: las caras (y sus ovalos) con la letra que Nintendo pone en esa posicion.
inline Lienzo DibujarPS(std::string_view b, int w, int h, bool nintendo = false) {
  using namespace detalle;
  Lienzo l{w, h, std::vector<uint8_t>(size_t(w) * h * 4, 0)};
  if (b.starts_with("OVAL")) {
    const bool pulsado = b.starts_with("OVALP");
    const float alto = h * (pulsado ? 0.86f : 0.80f), a = w * 0.5f - 0.5f, e = alto * 0.5f - 0.5f;
    const auto elipse = [&](float yc) {
      return [=](float x, float y) { return (std::hypot((x - w * 0.5f) / a, (y - yc) / e) - 1.0f) * std::min(a, e); };
    };
    Forma(l, elipse(h - alto * 0.5f), Lisa({8, 8, 10}));
    Forma(l, [=, d = elipse(h - alto * 0.5f)](float x, float y) { return d(x, y) + 1.6f; },
          Degradado({88, 90, 100}, {40, 40, 48}, alto * 0.5f, float(h)));
    const Lienzo cara = DibujarPS(b.substr(b.size() - 1), w, w, nintendo);
    const int ha = int(std::lround(alto));
    for (int y = 0; y < ha; ++y)
      for (int x = 0; x < w; ++x) {
        const int y0 = y * w / ha, y1 = std::max(y0 + 1, (y + 1) * w / ha);
        float c[4] = {};
        for (int k = y0; k < y1; ++k) {
          const uint8_t* q = &cara.rgba[(size_t(k) * w + x) * 4];
          for (int i = 0; i < 3; ++i) c[i] += q[i] * float(q[3]);
          c[3] += q[3];
        }
        if (c[3] > 0) Poner(l, x, y, {c[0] / c[3], c[1] / c[3], c[2] / c[3], c[3] / (y1 - y0) / 255.0f}, 1.0f);
      }
    return l;
  }
  const float cx = w * 0.5f, cy = h * 0.5f, aspecto = Proporcion(b);
  // el icono entra entero en el lienzo conservando su forma
  const float hh = std::min(h * 0.5f, w * 0.5f / aspecto), hw = hh * aspecto;
  const float r = hh;
  if (b == "A" || b == "B" || b == "X" || b == "Y") {
    Boton(l, cx, cy, r, r, r);
    const float q = r * 0.36f, g = std::max(1.3f, r * 0.15f);
    if (nintendo) {
      Texto(l, b == "A" ? "B" : b == "B" ? "A" : b == "X" ? "Y" : "X", cx, cy, r, r * 0.95f);
    } else if (b == "A") {
      Trazos(l, {cx - q, cy - q, cx + q, cy + q, NAN, NAN, cx - q, cy + q, cx + q, cy - q}, g, {124, 176, 255});
    } else if (b == "B") {
      std::vector<float> p;
      for (int i = 0; i <= 32; ++i) {
        const float t = 6.2831853f * i / 32;
        p.insert(p.end(), {cx + q * 1.18f * std::cos(t), cy + q * 1.18f * std::sin(t)});
      }
      Trazos(l, p, g, {255, 98, 104});
    } else if (b == "X") {
      Trazos(l, {cx - q, cy - q, cx + q, cy - q, cx + q, cy + q, cx - q, cy + q, cx - q, cy - q}, g, {255, 134, 214});
    } else {
      const float y0 = cy - q * 1.38f, y1 = cy + q * 0.78f, m = q * 1.25f;
      Trazos(l, {cx, y0, cx + m, y1, cx - m, y1, cx, y0}, g, {60, 226, 160});
    }
    Brillo(l, cx, cy, r, r);
    return l;
  }
  if (b.starts_with("PAD")) {   // cruceta: cuatro flechas sueltas; en naranja las que senala la ayuda
    Boton(l, cx, cy, r, r, r);
    const bool lr = b == "PAD_LR" || b == "PAD_4", ud = b == "PAD_UD" || b == "PAD_4";
    for (int i = 0; i < 4; ++i) {   // arriba, derecha, abajo, izquierda
      const float ux = i == 1 ? 1.0f : i == 3 ? -1.0f : 0.0f, uy = i == 0 ? -1.0f : i == 2 ? 1.0f : 0.0f;
      const Color c = (i % 2 ? lr : ud) ? Color{255, 148, 40} : Color{222, 224, 232};
      Forma(l, [=](float x, float y) {
        const float largo = (x - cx) * ux + (y - cy) * uy, lado = std::fabs((x - cx) * uy - (y - cy) * ux);
        const float punta = (r * 0.16f - largo + lado * 0.95f) * 0.72f;   // lado que mira al centro
        return std::max({punta, lado - r * 0.20f, largo - r * 0.64f});
      }, Lisa(c));
    }
    Brillo(l, cx, cy, r, r);
    return l;
  }
  const bool stick = b == "LS" || b == "RS" || b == "R3";
  const char* txt = b == "LB" ? "L1" : b == "RB" ? "R1" : b == "LT" ? "L2" : b == "RT" ? "R2" : b == "START" ? "START"
                    : b == "BACK" || b == "SELECT" ? "SELECT" : b == "LS" ? "L3" : b == "R3" ? "R3" : b == "RS" ? "R" : nullptr;
  if (!txt) return {};
  if (stick) {
    Boton(l, cx, cy, r, r, r);
    Forma(l, [=](float x, float y) { return std::fabs(std::hypot(x - cx, y - cy) - r * 0.60f) - r * 0.035f; },
          Lisa({150, 152, 166, 0.9f}));
    Texto(l, txt, cx, cy, r * 1.0f, r * 0.62f);
    Brillo(l, cx, cy, r, r);
    return l;
  }
  const bool pequeno = aspecto > 1.5f;   // START y SELECT: pastilla baja, como en el mando
  const float ph = pequeno ? hh * 0.72f : hh * 0.90f;
  Boton(l, cx, cy, hw, ph, pequeno ? ph : ph * 0.55f);
  Texto(l, txt, cx, cy, hw * (pequeno ? 1.52f : 1.30f), ph * (pequeno ? 0.72f : 0.90f));
  Brillo(l, cx, cy, hw, ph);
  return l;
}

// Dibujo del mando de la pantalla de controles (512x256, trazo verde como el del juego). Los botones estan
// en los mismos puntos que en el original para que las lineas del juego sigan apuntando bien; la cruceta
// pasa arriba y el stick abajo, como en un mando de PlayStation.
inline Lienzo DibujarMandoPS(int w, int h) {
  using namespace detalle;
  Lienzo l{w, h, std::vector<uint8_t>(size_t(w) * h * 4, 0)};
  const float k = w / 512.0f;
  const Color fondo{17, 55, 22}, linea{151, 219, 62};
  const auto trazo = [&](auto dist, bool relleno) {
    if (relleno) Forma(l, dist, Lisa(fondo));
    Forma(l, [=](float x, float y) { return std::fabs(dist(x, y)) - 0.8f * k; }, Lisa(linea));
  };
  const auto caja = [&](float x, float y, float hx, float hy, float r) { return Caja(x * k, y * k, hx * k, hy * k, r * k); };
  const auto disco = [&](float x, float y, float r) { return caja(x, y, r, r, r); };
  const auto pata = [&](float ax, float ay, float bx, float by, float r) {
    return [=](float x, float y) { return Segmento(x, y, ax * k, ay * k, bx * k, by * k) - r * k; };
  };
  for (float x : {76.0f, 270.0f}) {   // L2/R2 y L1/R1
    trazo(caja(x, 24, 27, 15, 7), true);
    trazo(caja(x, 46, 36, 9, 6), true);
  }
  const auto cuerpo = [a = caja(173, 108, 112, 56, 26), b = disco(76, 108, 62), c = disco(272, 108, 62),
                       d = pata(62, 130, 36, 208, 30), e = pata(286, 130, 312, 208, 30)](float x, float y) {
    return std::min({a(x, y), b(x, y), c(x, y), d(x, y), e(x, y)});
  };
  trazo(cuerpo, true);
  trazo(disco(76, 104, 34), false);   // cruceta
  for (int i = 0; i < 4; ++i) {
    const float ux = i == 1 ? 1.0f : i == 3 ? -1.0f : 0.0f, uy = i == 0 ? -1.0f : i == 2 ? 1.0f : 0.0f;
    trazo(caja(76 + ux * 17, 104 + uy * 17, ux ? 10.0f : 7.0f, uy ? 10.0f : 7.0f, 2), false);
  }
  for (float x : {124.0f, 220.0f}) {   // sticks
    trazo(disco(x, 156, 30), true);
    trazo(disco(x, 156, 20), false);
  }
  trazo(caja(136, 110, 9, 5, 2), false);    // SELECT
  trazo(caja(210, 110, 9, 6, 6), false);    // START
  trazo(disco(173, 128, 6), false);         // boton analogico
  struct { float x, y; const char* b; } const caras[] = {{274, 93, "Y"}, {250, 119, "X"}, {300, 119, "B"}, {274, 145, "A"}};
  for (const auto& c : caras) {
    const int s = int(26 * k);
    const Lienzo cara = DibujarPS(c.b, s, s);
    for (int y = 0; y < s; ++y)
      for (int x = 0; x < s; ++x) {
        const uint8_t* p = &cara.rgba[(size_t(y) * s + x) * 4];
        Poner(l, int(c.x * k) - s / 2 + x, int(c.y * k) - s / 2 + y, {float(p[0]), float(p[1]), float(p[2]), p[3] / 255.0f}, 1.0f);
      }
  }
  return l;
}

// ---------- texturas originales del juego ----------

// Zona de un boton dentro de una textura del juego (tabla en iconos_texturas_tabla.h).
struct ZonaBoton { const char* tipo; uint16_t x, y, w, h; };

// La palabra BACK pintada dentro de una frase de la ayuda pasa a SELECT: letra propia como la del juego y las
// dos partes de la linea se apartan para hacerle sitio. b = caja de la palabra vieja, canto incluido.
inline void PalabraSelect(Lienzo& l, const ZonaBoton& b, int k) {
  static const std::pair<char, float> kLetras[] = {{'S', 12}, {'E', 11.5f}, {'L', 11}, {'E', 11.5f}, {'C', 15}, {'T', 13.5f}};
  constexpr float kHueco = 7.0f, kMargen = 5.5f, kAlto = 15.5f;
  float ancho = 2 * kMargen - kHueco;
  for (const auto& [c, a] : kLetras) ancho += a + kHueco;
  const int x0 = b.x * k, x1 = (b.x + b.w) * k, mas = int(ancho * k + 0.5f) - (x1 - x0), izq = mas / 2, der = mas - izq;
  for (int y = b.y * k; y < std::min(l.h, (b.y + b.h) * k); ++y) {
    uint8_t* fila = &l.rgba[size_t(y) * l.w * 4];
    const std::vector<uint8_t> vieja(fila, fila + size_t(l.w) * 4);
    std::fill(fila + size_t(std::max(0, x0 - izq)) * 4, fila + size_t(l.w) * 4, uint8_t(0));
    std::copy(vieja.begin() + size_t(izq) * 4, vieja.begin() + size_t(x0) * 4, fila);
    std::copy(vieja.begin() + size_t(x1) * 4, vieja.end() - size_t(der) * 4, fila + size_t(x1 + der) * 4);
  }
  std::vector<float> p;
  float x = float(x0 - izq) + kMargen * k;
  const float arriba = float(b.y + 6) * k;
  for (const auto& [c, a] : kLetras) {
    for (const char* s = detalle::Letra(c); *s; ++s) {
      if (*s == ';') { p.insert(p.end(), {NAN, NAN}); continue; }
      if (*s == ' ') continue;
      p.insert(p.end(), {x + (s[0] - '0') * a * k / 4, arriba + (s[1] - '0') * kAlto * k / 6});
      ++s;
    }
    p.insert(p.end(), {NAN, NAN});
    x += (a + kHueco) * k;
  }
  const auto trazo = [&p](float radio) {
    return [&p, radio](float px, float py) {
      float d = 1e9f;
      for (size_t i = 0; i + 3 < p.size(); i += 2)
        if (!std::isnan(p[i]) && !std::isnan(p[i + 2])) d = std::min(d, detalle::Segmento(px, py, p[i], p[i + 1], p[i + 2], p[i + 3]));
      return d - radio;
    };
  };
  detalle::Forma(l, trazo(4.6f * k), detalle::Lisa({0, 0, 0, 1.0f}));
  detalle::Forma(l, trazo(1.35f * k), detalle::Lisa({246, 246, 250}));
}

// La textura al doble, con los botones de sus zonas cambiados por los de PlayStation. El resto (letras,
// marcos) es la del jugador. No toca el original: devuelve otra imagen.
// k = aumento (1 o 2).
inline Lienzo Sustituir(const uint8_t* rgba, int w, int h, const ZonaBoton* z, int n, int k = 2, bool nintendo = false) {
  Lienzo l{w * k, h * k, std::vector<uint8_t>(size_t(w) * h * 4 * k * k, 0)};
  for (int y = 0; y < l.h; ++y)
    for (int x = 0; x < l.w; ++x) {
      const float u = std::clamp((x + 0.5f) / k - 0.5f, 0.0f, w - 1.0f), v = std::clamp((y + 0.5f) / k - 0.5f, 0.0f, h - 1.0f);
      const int u0 = int(u), v0 = int(v);
      float c[4] = {};
      for (int j = 0; j < 4; ++j) {
        const int px = std::min(u0 + (j & 1), w - 1), py = std::min(v0 + (j >> 1), h - 1);
        const float peso = ((j & 1) ? u - u0 : 1 - (u - u0)) * ((j >> 1) ? v - v0 : 1 - (v - v0));
        const uint8_t* q = &rgba[(size_t(py) * w + px) * 4];
        for (int i = 0; i < 3; ++i) c[i] += q[i] * (q[3] * peso);
        c[3] += q[3] * peso;
      }
      uint8_t* p = &l.rgba[(size_t(y) * l.w + x) * 4];
      for (int i = 0; i < 3; ++i) p[i] = c[3] > 0 ? uint8_t(std::lround(c[i] / c[3])) : 0;
      p[3] = uint8_t(std::lround(c[3]));
    }
  const auto en_zona = [&](const ZonaBoton& b, int margen, auto f) {
    for (int y = std::max(0, (b.y - margen) * k); y < std::min(l.h, (b.y + b.h + margen) * k); ++y)
      for (int x = std::max(0, (b.x - margen) * k); x < std::min(l.w, (b.x + b.w + margen) * k); ++x) f(x, y);
  };
  for (int i = 0; i < n; ++i) if (std::string_view(z[i].tipo) == "PALABRA") PalabraSelect(l, z[i], k);
  for (int i = 0; i < n; ++i)   // primero se borran todas (hay iconos que se tocan), luego se pintan
    if (std::string_view(z[i].tipo) != "PALABRA") en_zona(z[i], 1, [&](int x, int y) { std::fill_n(&l.rgba[(size_t(y) * l.w + x) * 4], 4, uint8_t(0)); });
  for (int i = 0; i < n; ++i) {
    const ZonaBoton& b = z[i];
    const std::string_view tipo = b.tipo;
    if (tipo == "PALABRA") continue;
    const Lienzo icono = tipo == "MANDO" ? DibujarMandoPS(b.w * k, b.h * k) : DibujarPS(tipo, b.w * k, b.h * k, nintendo);
    if (icono.rgba.empty()) continue;
    en_zona(b, 0, [&](int x, int y) {
      const uint8_t* q = &icono.rgba[(size_t(y - b.y * k) * icono.w + (x - b.x * k)) * 4];
      detalle::Poner(l, x, y, {float(q[0]), float(q[1]), float(q[2]), q[3] / 255.0f}, 1.0f);
    });
  }
  return l;
}

// DDS RGBA sin comprimir, como los que lee el plugin en una carpeta de texturas.
inline std::vector<uint8_t> Dds(const Lienzo& l) {
  std::vector<uint8_t> d(128, 0);
  const auto pon = [&](size_t en, uint32_t v) { for (int i = 0; i < 4; ++i) d[en + i] = uint8_t(v >> (8 * i)); };
  pon(0, 0x20534444u);
  pon(4, 124);
  pon(8, 0x1007);
  pon(12, uint32_t(l.h));
  pon(16, uint32_t(l.w));
  pon(76, 32);
  pon(80, 0x41);
  pon(88, 32);
  pon(92, 0x000000FFu);
  pon(96, 0x0000FF00u);
  pon(100, 0x00FF0000u);
  pon(104, 0xFF000000u);
  pon(108, 0x1000);
  d.insert(d.end(), l.rgba.begin(), l.rgba.end());
  return d;
}

}  // namespace dbz3::iconos
