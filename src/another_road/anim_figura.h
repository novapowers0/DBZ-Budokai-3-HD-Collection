// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cmath>

#include "vuelo_b3.h"

namespace dbz3::another_road::render {

// Animación visual de un aliado o enemigo del mapa con el banco de vuelo de B3
// (0 reposo, 1 arranque, 2 crucero, 3 frenado, 5 vuelo rápido). Mismas reglas y
// duraciones que el piloto en SimMapa::Paso; no cambia la simulación.
struct AnimFigura {
  int modelo = -1, clip = 0, previo = -1;
  float ahora = 0, inicio = 0, tiempo_previo = 0, rumbo = 0, alabeo = 0;

  float edad() const { return ahora - inicio; }
  float mezcla() const {
    const float k = std::clamp((edad() * 60 + 1) / 8, 0.f, 1.f);
    return k * k * (3 - 2 * k);
  }
  void avanzar(int modelo_nuevo, float t, bool mueve, bool rapido, float rumbo_nuevo) {
    const float dt = t - ahora;
    // Primera vez, otra misión, otra forma o vuelta tras salir de cuadro: sin transición.
    if (modelo != modelo_nuevo || dt < 0 || dt > .5f) {
      *this = {modelo_nuevo, mueve ? (rapido ? 5 : 2) : 0, -1, t, t, 0, rumbo_nuevo, 0};
      return;
    }
    ahora = t;
    if (dt == 0) return;  // pausa
    int c;
    if (mueve)
      c = clip == 0 || (clip == 1 && edad() < kCuadrosArranque / 60.f) ? 1 : rapido ? 5 : 2;
    else
      c = clip == 1 || clip == 2 || clip == 5 || (clip == 3 && edad() < kCuadrosFrenado / 60.f) ? 3 : 0;
    // Acabar la mezcla de 8 cuadros antes de aceptar otro cambio de la IA.
    if (c != clip && (previo < 0 || edad() >= 8 / 60.f)) {
      previo = clip;
      tiempo_previo = edad();
      clip = c;
      inicio = t;
    }
    const float paso = std::remainder(rumbo_nuevo - rumbo, 6.2831853f) * (1 - std::exp(-8 * dt));
    rumbo += paso;
    // Se inclina hacia el interior de la curva, con el tope del piloto.
    alabeo += (std::clamp(-.16f * paso / dt, -.43f, .43f) - alabeo) * (1 - std::exp(-8 * dt));
  }
};
}  // namespace dbz3::another_road::render
