// Vidas que el juego reparte al preparar un grupo de Saibaman o de Cell Jr.
#pragma once
#include <cstdint>

namespace dbz3::tag {
struct VidasGrupo {
  uint16_t cantidad = 1;
  uint32_t inicial = 0;
  uint32_t maxima = 0;

  static constexpr bool EsGrupo(uint32_t id) { return id == 42 || id == 43; }

  // sub_821007E8 (EU 821008E8) reparte la vida en tramos de 1000.
  // El primero conserva el resto. Otros modos pueden definir sus propias reglas.
  constexpr bool Repartidas() const {
    return cantidad > 1 && cantidad <= 0x7fff && inicial > 0 && inicial <= 1000 && maxima == 1000;
  }
  constexpr VidasGrupo Para(uint32_t id) const {
    if (EsGrupo(id) || !Repartidas()) return *this;
    const uint32_t total = inicial + (cantidad - 1u) * maxima;
    return {1, total, total};
  }
  // Solo cambia al cruzar la frontera entre un grupo y un luchador individual.
  // El valor que conserva el equipo es siempre el reparto nativo del titular.
  constexpr bool Relevo(uint32_t anterior, uint32_t siguiente, VidasGrupo& seleccion) {
    if (EsGrupo(anterior) && !Repartidas() && seleccion.Repartidas()) *this = seleccion;
    if (!Repartidas() || EsGrupo(anterior) == EsGrupo(siguiente)) return false;
    seleccion = Para(siguiente);
    return true;
  }
};
}  // namespace dbz3::tag
