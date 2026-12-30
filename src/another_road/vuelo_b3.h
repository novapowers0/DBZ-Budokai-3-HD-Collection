// SPDX-License-Identifier: MIT
#pragma once
#include <string_view>
namespace dbz3::another_road {
// El catálogo normal termina en 43. El banco de GTX pertenece a la ficha de
// fusión 64, independiente de las plazas dinámicas de los mods.
// Los luchadores de mod no tienen plaza fija: en el mapa usan kVueloMod + su puesto en kClavesMod.
constexpr int kVueloMod = 1000;
constexpr std::string_view kClavesMod[] = {"ghf", "pkh", "jnb"};
// Los dos Trunks de la campaña comparten la ficha 8 de B3: el 8 dibuja la armadura y este, la chaqueta con espada.
constexpr int kVueloChaqueta = kVueloMod + 3;
constexpr int FichaVuelo(int id) { return id == kVueloChaqueta ? 8 : id; }
constexpr bool TieneBancoVuelo(int id) {
  return (id >= 0 && id < 44 && (id < 22 || id > 26) && id != 31) || id == 64 || id == 68 || id == 72 ||
         (id >= kVueloMod && id <= kVueloChaqueta);
}
// B3 no trae vuelo para estos cinco. Lo presta el nativo con los mismos huesos y padres en el cuerpo
// (sólo se toman giros: las medidas son las del modelo propio).
constexpr int DonanteVuelo(int id) {
  switch (id) {
    case 68: return 4;              // Gogeta: Gohan adulto, que además anima el fajín
    case 72: return 7;              // Vegetto: Vegeta
    case kVueloMod: return 4;       // Gohan del futuro: Gohan adulto
    case kVueloMod + 1: return 11;  // Pikkon: Piccolo
    case kVueloMod + 2: return 10;  // Super Janemba: Krilin, su esqueleto de origen
    default: return id;
  }
}

// Ritmo del vuelo (tablero G1). Único sitio: lo usan la simulación y las figuras.
// El giro va por paso de 1/60 s, con 65536 por vuelta.
constexpr int kGiroCrucero = 288;     // 95 grados por segundo
constexpr int kGiroRapido = 96;       // 32 grados por segundo
constexpr int kCuadrosArranque = 21;  // 0,35 s
constexpr int kCuadrosFrenado = 20;   // 0,33 s
constexpr float kFrenoVuelo = .90f;   // velocidad que queda tras cada paso del frenado
// Choque con un rival: las figuras se encuentran a los 0,2 s y la onda se disipa en 0,6 s.
constexpr float kChoquePico = .2f, kChoqueS = .8f;
}  // namespace dbz3::another_road
