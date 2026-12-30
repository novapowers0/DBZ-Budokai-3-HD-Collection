// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <cmath>

namespace dbz3::heroe_ui {

// Centro de giro y límites de la cabeza en la postura de edición. La altura
// está normalizada. El centro de la caja de un personaje con cola puede estar
// casi a media talla de la cara.
struct ZonaRetrato {
  float x = 0, z = 0, radio = 0;
  float arriba = 0, abajo = 0;

  template <typename Malla>
  static ZonaRetrato Medir(const Malla& malla, float alto) {
    if (alto < .01f) return {};
    const float inv = 1.f / alto;
    // La media de los vértices superiores localiza el cráneo aunque la punta
    // de la cola de Nácar se eleve por encima del cuello.
    double sx = 0, sz = 0;
    unsigned n = 0;
    for (const auto& t : malla.tris) for (const auto& p : t.p) {
      if (p.y < .84f * alto) continue;
      sx += p.x;
      sz += p.z;
      ++n;
    }
    if (!n) return {};
    const float cx = float(sx / n) * inv, cz = float(sz / n) * inv;
    float x0 = cx, x1 = cx, z0 = cz, z1 = cz;
    ZonaRetrato r;
    r.abajo = 1.f;
    auto esCabeza = [&](const auto& p) {
      const float dx = p.x * inv - cx, dz = p.z * inv - cz;
      return p.y >= .81f * alto && dx * dx + dz * dz < .255f * .255f;
    };
    for (const auto& t : malla.tris) for (const auto& p : t.p) {
      if (!esCabeza(p)) continue;
      const float x = p.x * inv, z = p.z * inv;
      x0 = std::min(x0, x);
      x1 = std::max(x1, x);
      z0 = std::min(z0, z);
      z1 = std::max(z1, z);
      r.arriba = std::max(r.arriba, p.y * inv);
      r.abajo = std::min(r.abajo, p.y * inv);
    }
    r.x = (x0 + x1) * .5f;
    r.z = (z0 + z1) * .5f;
    float radio2 = 0;
    for (const auto& t : malla.tris) for (const auto& p : t.p) {
      if (!esCabeza(p)) continue;
      const float x = p.x * inv - r.x, z = p.z * inv - r.z;
      radio2 = std::max(radio2, x * x + z * z);
    }
    r.radio = std::sqrt(radio2);
    return r;
  }

  // Una distancia para toda la vuelta. Los tres límites se calculan sobre
  // el cilindro del peinado y el rostro, con un margen para el contorno.
  float Distancia(float aspecto, float objetivo, float fov, float grados) const {
    if (radio <= 0 || aspecto <= 0 || fov <= 0) return 0;
    const float a = grados * 3.14159265f / 180.f;
    const float cs = std::cos(a), sn = std::sin(a);
    const float f = 1.f / (.94f * std::tan(.5f * fov));
    const float arribaY = arriba - objetivo, abajoY = abajo - objetivo;
    const float ancho = arribaY * sn + radio * std::hypot(cs, f / aspecto);
    const float techo = arribaY * (sn + cs * f) + radio * std::abs(cs - sn * f);
    const float barbilla = abajoY * (sn - cs * f) + radio * (cs + sn * f);
    return std::max({ancho, techo, barbilla});
  }
};

}  // namespace dbz3::heroe_ui
