// SPDX-License-Identifier: MIT
#pragma once
#include <cmath>
#include <cstdint>

namespace dbz3::tableros_iw {
inline float Delta(float d, float periodo) { return d - periodo * std::floor(d / periodo + .5f); }

// EU 2FE270 ya ha resuelto velocidad, direccion, botones y ordenes. 2F9280
// recorta ANTES de 2F8200. Trasladar el origen temporalmente para que la
// misma proyeccion y seleccion trabajen con la copia visible del nodo.
template <typename EE, typename Camara>
bool Vuelta(EE& e, uint32_t m, uint32_t ctx, Camara camara) {
  const auto modulo = [](float p, float n) { return p - n * std::floor(p / n); };
  const float x = modulo(e.Rf(m + 0x1D0), 1280.f), y = modulo(e.Rf(m + 0x1D4), 960.f);
  if (!std::isfinite(x) || !std::isfinite(y)) return false;
  auto centrar = [&](float u, float v) {
    e.Wf(m + 0x1D0, u); e.Wf(m + 0x1D4, v);
    e.Wf(m + 0x29C, u); e.Wf(m + 0x2A0, v);
  };
  if (x >= 300 && x <= 980 && y >= 225 && y <= 735) return camara();
  struct Nodo { uint32_t dir; float x, y; } guardados[128];
  int cuenta = 0;
  centrar(640, 480);
  for (uint32_t i = 0; i < 128; ++i) {
    const uint32_t n = ctx + i * 0x30;
    if ((e.R32(n + 4) & 7) != 3) continue;
    const Nodo nodo{n, e.Rf(n + 0x18), e.Rf(n + 0x1C)};
    guardados[cuenta++] = nodo;
    e.Wf(n + 0x18, 640 + Delta(nodo.x - x, 1280));
    e.Wf(n + 0x1C, 480 + Delta(nodo.y - y, 960));
  }
  const bool ok = camara();
  for (int i = 0; i < cuenta; ++i) {
    const auto& n = guardados[i];
    e.Wf(n.dir + 0x18, n.x); e.Wf(n.dir + 0x1C, n.y);
  }
  centrar(x, y);
  return ok;
}
}  // namespace dbz3::tableros_iw
