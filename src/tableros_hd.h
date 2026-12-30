// SPDX-License-Identifier: MIT
// Recetas de los tableros. Solo se componen las imagenes al crear la textura.
#pragma once
#include "pasarela.h"
#include <algorithm>
#include <cstring>

namespace dbz3::pasarela::tableros {

// Los ultimos 64 px de las filas de II y VI son negro opaco. La medida
// util viene de YDW +0x0C/10; +0x14 solo sirve para el salto entre filas.
inline Imagen Mosaico(const Imagen* piezas, size_t n, int cols, int w, int h, int tw, int th, int margen) {
  if (!piezas || tw <= 0 || th <= 0 || tw > 2048 || th > 2048 || margen < 0 || margen > 2048 ||
      w < 640 || w > 2048 || h < 448 || h > 2048 || cols < (w + tw - 1) / tw || cols > 8 ||
      size_t(cols * ((h + th - 1) / th)) > n) return {};
  Imagen a;
  a.w = w + 2 * margen;
  a.h = h;
  a.rgba.resize(size_t(a.w) * h * 4);
  for (int y = 0; y < h; y += th) {
    for (int x = 0; x < w; x += tw) {
      const auto& p = piezas[(y / th) * cols + x / tw];
      if (p.w != tw || p.h != th || p.rgba.size() != size_t(tw * th * 4)) return {};
      for (int j = 0; j < std::min(th, h - y); ++j)
        std::memcpy(a.rgba.data() + ((y + j) * a.w + x + margen) * 4,
                    p.rgba.data() + j * tw * 4, std::min(tw, w - x) * 4);
    }
  }
  return a;
}

// Mezclar en alfa premultiplicado; devolver RGBA recto para ImGui. t=0..255.
inline void Mezcla(uint8_t* dst, const uint8_t* a, const uint8_t* b, int t) {
  const int p = (255 - t) * a[3], q = t * b[3], suma = p + q;
  for (int i = 0; i < 3; ++i)
    dst[i] = suma ? uint8_t((a[i] * p + b[i] * q + suma / 2) / suma) : a[i];
  dst[3] = uint8_t((suma + 127) / 255);
}

constexpr int kAla = 256;  // 107 px por lado a 16:9, 240 a 21:9 y 254 a 3440x1440.
constexpr int kSolape = 64;
constexpr int kParche = kAla + kSolape;
constexpr int kBorde = 3;  // dos pixeles de mezcla y uno intacto a cada lado

// M255: con 104 px libres caben 28 px a la izquierda del disco y 76
// hasta el retrato. Dejar tambien 28 px entre el ancla y el borde inferior.
constexpr bool EncuadrarDende(float margen, float x, float y, float w, float h, float& cx, float& cy) {
  if (margen < 104.f || w < 640.f || h < 448.f) return false;
  const float u = std::clamp(x + 320.f + 76.f, 320.f, w - 320.f);
  const float v = std::clamp(std::max(cy, y - 224.f + 28.f), 224.f, h - 224.f);
  if (x - u + 320.f < 28.f - margen || x - u + 320.f > -76.f || y - v > 196.f) return false;
  cx = u;
  cy = v;
  return true;
}

// Los dos parches se solapan. Recorrer la franja buscando un camino continuo
// de menor diferencia RGBA, en lugar de cortar abetos, edificios, etc. en recto.
// Si se intercambian pasos X/Y, sirve tambien para las uniones horizontales.
struct Franja {
  const uint8_t* base;
  int dx, dy;
  const uint8_t* P(int x, int y) const { return base + x * dx + y * dy; }
};
inline void Coser(uint8_t* dst, Franja a, Franja b, int w, int h) {
  // Escribir sobre la franja del parche, que tiene un paso distinto del atlas.
  const Franja& salida = dst == a.base ? a : b;
  // Reservar el radio de mezcla y un pixel intacto de cada donante. Si el
  // camino toca el borde se corta el degradado y aparece una linea recta.
  constexpr int borde = kBorde;
  if (w <= 2 * borde || h <= 0) return;
  std::vector<int> coste(w), fila(w), pasos(w * h);
  for (int y = 0; y < h; ++y) {
    for (int x = borde; x < w - borde; ++x) {
      int k = std::max(borde, x - 1);
      for (int j = k + 1; j <= std::min(w - borde - 1, x + 1); ++j)
        if (coste[j] < coste[k]) k = j;
      pasos[y * w + x] = k;
      fila[x] = coste[k];
      const auto* p = a.P(x, y);
      const auto* q = b.P(x, y);
      const int alfa = p[3] - q[3];
      fila[x] += alfa * alfa;
      // El RGB invisible del Santuario no debe decidir el contorno.
      for (int i = 0; i < 3; ++i) {
        const int d = (p[i] * p[3] - q[i] * q[3]) / 255;
        fila[x] += d * d;
      }
    }
    coste.swap(fila);
  }
  int x = int(std::min_element(coste.begin() + borde, coste.end() - borde) - coste.begin());
  for (int y = h - 1; y >= 0; --y) {
    for (int j = 0; j < w; ++j) {
      auto* p = dst + j * salida.dx + y * salida.dy;
      if (j < x - 2 || j > x + 2) {
        const auto* src = j < x ? a.P(j, y) : b.P(j, y);
        if (p != src) std::memcpy(p, src, 4);
      } else Mezcla(p, a.P(j, y), b.P(j, y), 128 + (j - x) * 42);
    }
    x = pasos[y * w + x];
  }
}

// CMN 371: continuar el contorno transparente de la isla con el cesped de
// arriba, el talud bajo la escalinata y el perfil de la roca oeste a dos escalas.
inline void Santuario(const Imagen& a, uint8_t* ala, int lado) {
  auto pixel = [&](int x, int y) { return a.rgba.data() + (y * a.w + kAla + x) * 4; };
  for (int y = 0; y < a.h; ++y) {
    for (int j = 0; j < kParche; ++j, ala += 4) {
      const int d = lado ? j - kSolape : kAla - j;
      const int v = y + (lado ? j * 3 / 4 : 101 + (d + 64) / 2);
      const int t = y - (lado ? 269 + j / 3 : 570 + (d + 64) / 3);
      if (v >= 1040 || t < -10 || (t < 8 && !pixel(778 + j % 18, 250 + t)[3])) continue;
      const auto* talud = pixel(370 + j / 2, v);
      if (v < 900) Mezcla(ala, pixel(493 + j, 585 + (t + 50) % 141), talud, std::max(0, v - 869) * 8);
      else std::memcpy(ala, talud, 4);
      if (!lado || v >= 990) continue;
      auto pico = [&](int inicio, int alto, int u) {
        if (y < inicio || y >= inicio + alto || u < 32 || u >= 210) return;
        const int r = (y - inicio) * 208 / alto;
        const auto* roca = pixel(u, 410 + r);
        const int peso = std::min({255, 13 * (208 - r), 10 * (210 - u), 18 * (990 - v),
                                   std::max({0, 140 + r / 3 - u, r - 64}) * 16});
        if (roca[3]) Mezcla(ala, ala, roca, peso);
      };
      pico(582, 124, 85 + d);
      pico(748, 184, 100 + d);
    }
  }
}

// El filtro bilineal de ImGui interpola RGB antes de aplicar el alfa. Extender
// un texel el color de los contornos evita un halo al desplazar la cámara.
// Los donantes tienen alfa distinto de cero, incluso al recorrer in situ.
inline void ContornoTerrenoB2(Imagen& a) {
  for (int y = 0; y < a.h; ++y) for (int x = 0; x < a.w; ++x) {
    auto* p = a.rgba.data() + (y * a.w + x) * 4;
    if (p[3]) continue;
    int rgb[3]{}, peso = 0;
    for (int j = std::max(y - 1, 0); j <= std::min(y + 1, a.h - 1); ++j)
      for (int i = std::max(x - 1, 0); i <= std::min(x + 1, a.w - 1); ++i) {
        const auto* q = a.rgba.data() + (j * a.w + i) * 4;
        if (!q[3]) continue;
        peso += q[3];
        for (int k = 0; k < 3; ++k) rgb[k] += q[k] * q[3];
      }
    if (peso) for (int k = 0; k < 3; ++k) p[k] = uint8_t((rgb[k] + peso / 2) / peso);
  }
}

inline Imagen TerrenoB2(const std::vector<Imagen>& piezas, int fase, int cols, float ancho, float alto) {
  struct Corte { int fase, lado, y, hasta, u, v; };
  static constexpr Corte cortes[] = {
#include "tableros_cortes.inl"
  };
  if (fase < 0 || fase >= 9 || !(ancho >= 640 && ancho <= 2048 && alto >= 448 && alto <= 2048)) return {};
  const int w = int(ancho);
  auto a = Mosaico(piezas.data(), piezas.size(), cols, w, int(alto), 256, 256, kAla);
  if (!a) return {};
  // Acabar las dos alas antes de retocar ningun borde donante.
  const int fila = a.w * 4, paso = kParche * 4;
  std::vector<uint8_t> alas(2 * paso * a.h);
  for (int lado = 0; lado < 2; ++lado) {
    auto* ala = alas.data() + lado * paso * a.h;
    if (fase == 5 && w == 960 && a.h == 1040) {
      Santuario(a, ala, lado);
      continue;
    }
    int fin = 0;
    for (auto c : cortes) {
      if (c.fase != fase + 1 || c.lado != lado) continue;
      if (c.y < 0 || (fin ? fin - c.y <= 2 * kBorde : c.y != 0) || fin >= c.hasta || c.hasta > a.h ||
          c.u < 0 || c.u + kParche > w ||
          c.v < 0 || c.v + c.hasta - c.y > a.h) return {};
      const auto* src = a.rgba.data() + c.v * fila + (kAla + c.u) * 4;
      if (fin > c.y) {
        auto* p = ala + c.y * paso;
        Coser(p, {p, paso, 4}, {src, fila, 4}, fin - c.y, kParche);
      }
      for (int y = fin; y < c.hasta; ++y) std::memcpy(ala + y * paso, src + (y - c.y) * fila, paso);
      fin = c.hasta;
    }
    if (fin != a.h) return {};
  }
  auto* izq = alas.data();
  auto* der = izq + paso * a.h;
  auto* centro = a.rgba.data() + kAla * 4;
  Coser(izq + kAla * 4, {izq + kAla * 4, 4, paso}, {centro, 4, fila}, kSolape, a.h);
  Coser(der, {centro + (w - kSolape) * 4, 4, fila}, {der, 4, paso}, kSolape, a.h);
  for (int y = 0; y < a.h; ++y) {
    std::memcpy(a.rgba.data() + y * fila, izq + y * paso, paso);
    std::memcpy(a.rgba.data() + (y + 1) * fila - paso, der + y * paso, paso);
  }
  // En CMN 356, 361, 366 y 371 hay transparencia. También admite otras
  // ediciones del atlas sin depender del número de fase.
  ContornoTerrenoB2(a);
  return a;
}

// IW 334/3: la cuadricula tiene paso 16. Hacer que los dos extremos
// compartan una misma tira de mar/cielo, en fase, tambien en las esquinas.
inline Imagen TerrenoIW(const Imagen (&piezas)[4], int mapa) {
  auto a = Mosaico(piezas, 4, 2, 1280, 960, 640, 480, 0);
  if (!a) return {};
  auto unir = [](uint8_t* base, int n, int paso, int corte) {
    for (int i = -96; i < 32; ++i) {
      auto* dst = base + (i < 0 ? n + i : i) * paso;
      Mezcla(dst, dst, base + (corte + i) * paso, i < 0 ? (96 + i) * 255 / 95 : (31 - i) * 255 / 31);
    }
  };
  // En Namek la tira de poniente contiene la luna; usar el mar oriental.
  for (int y = 0; y < a.h; ++y) unir(a.rgba.data() + 4 * y * a.w, a.w, 4, mapa == 1 ? 1088 : 96);
  for (int x = 0; x < a.w; ++x) unir(a.rgba.data() + 4 * x, a.h, 4 * a.w, 96);
  return a;
}

}  // namespace dbz3::pasarela::tableros
