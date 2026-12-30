// SPDX-License-Identifier: MIT
#pragma once
#include "datos.h"
#include <algorithm>
#include <string_view>

namespace dbz3::another_road::dialogo {
inline constexpr float kSalida = .14f;
inline constexpr float kEntrada = .20f;
inline constexpr float kRelevo = .15f;

inline float Suave(float t) {
  t = std::clamp(t, 0.f, 1.f);
  return t * t * (3.f - 2.f * t);
}

// La puntuación cierra el grupo de palabras. El jugador controla la pausa final.
inline size_t Prefijo(std::string_view texto, float segundos, std::string_view gesto, bool inicio) {
  const float paso = gesto == "grito" ? .022f : gesto == "herido" ? .034f : .026f;
  float tiempo = inicio ? .08f : .04f;
  size_t i = 0;
  while (i < texto.size()) {
    const size_t antes = i;
    do { ++i; } while (i < texto.size() && (texto[i] & 0xc0) == 0x80);
    tiempo += paso;
    if (tiempo > segundos) return antes;
    const auto letra = texto.substr(antes, i - antes);
    if (letra == "…") tiempo += .24f;
    else if (letra == ",") tiempo += .075f;
    else if (letra == "." || letra == "!" || letra == "?") tiempo += .13f;
  }
  return i;
}

inline bool Visible(const std::string& id) { return !id.empty() && id != "nar"; }

struct Plano {
  bool derecha = false;
  const LineaDialogo* escucha = nullptr;
  std::string_view gesto = "normal";
};

// En dos mitades de un interludio, quien repite conserva su lado.
inline Plano Encuadre(const EscenaDialogo& escena, int fila, const EscenaDialogo* anterior) {
  const auto& lineas = escena.lineas;
  const auto& voz = lineas[fila].hablante;
  Plano p;
  if (!Visible(voz)) return p;
  for (const auto& l : lineas)
    if (Visible(l.hablante)) {
      p.derecha = l.hablante != voz;
      break;
    }
  for (int k = 1; k < int(lineas.size()) && !p.escucha; ++k)
    for (int j : {fila - k, fila + k}) {
      if (j < 0 || j >= int(lineas.size())) continue;
      const auto& l = lineas[j];
      if (!Visible(l.hablante) || l.hablante == voz) continue;
      p.escucha = &l;
      // Nunca adelantar el grito o la sorpresa de la siguiente intervención.
      if (j < fila && (l.expresion == "sonrisa" || l.expresion == "herido" || l.expresion == "enfadado"))
        p.gesto = l.expresion;
      break;
    }
  if (anterior) {
    bool lado = false;
    for (const auto& l : anterior->lineas) {
      if (!Visible(l.hablante)) continue;
      if (l.hablante == voz) { p.derecha = lado; break; }
      if (p.escucha && l.hablante == p.escucha->hablante) { p.derecha = !lado; break; }
      lado = true;
    }
  }
  return p;
}

struct Pose {
  float margen, descenso;
  int luz;
};

inline Pose Colocar(float edad, float salida, bool inicio, bool activo, bool relevo) {
  const float entra = inicio ? 1.f - Suave(edad / kEntrada) : 0.f;
  const float sale = salida < 0 ? 0.f : Suave((edad - salida) / kSalida);
  const float peso = relevo ? Suave(edad / kRelevo) : 1.f;
  const float foco = activo ? peso : 1.f - peso;
  return {24.f * entra + 32.f * sale, 12.f * entra + 24.f * sale + 6.f * (1.f - foco),
          int((255.f - 44.f * entra - 86.f * sale) * (.72f + .28f * foco))};  // quien escucha, algo más oscuro
}
}  // namespace dbz3::another_road::dialogo
