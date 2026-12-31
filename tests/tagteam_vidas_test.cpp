// Standalone checks for native group life counters during Tag Team swaps (#90).
#include "../src/tagteam_vidas.h"
#include <cstdio>

using dbz3::tag::VidasGrupo;

constexpr bool igual(VidasGrupo a, VidasGrupo b) {
  return a.cantidad == b.cantidad && a.inicial == b.inicial && a.maxima == b.maxima;
}

constexpr bool idaYVuelta(uint32_t titular, VidasGrupo vidas, uint32_t total) {
  VidasGrupo equipo;
  auto seleccion = vidas;
  if (!equipo.Relevo(titular, 18, seleccion) || !igual(seleccion, {1, total, total})) return false;
  if (equipo.Relevo(18, 11, seleccion) || !igual(seleccion, {1, total, total})) return false;
  if (!equipo.Relevo(11, titular, seleccion) || !igual(seleccion, vidas)) return false;
  return equipo.Relevo(titular, 18, seleccion) && igual(seleccion, {1, total, total});
}

constexpr bool intacta(uint32_t antes, uint32_t despues, VidasGrupo vidas) {
  VidasGrupo equipo;
  auto seleccion = vidas;
  return !equipo.Relevo(antes, despues, seleccion) && igual(seleccion, vidas);
}

static_assert(idaYVuelta(42, {3, 1000, 1000}, 3000));
static_assert(idaYVuelta(43, {3, 750, 1000}, 2750));
static_assert(idaYVuelta(42, {2, 1, 1000}, 1001));
static_assert(intacta(42, 43, {3, 1000, 1000}));
static_assert(intacta(18, 11, {3, 1000, 1000}));
static_assert(intacta(18, 42, {1, 2000, 3000}));
static_assert(intacta(42, 18, {1, 1000, 1000}));
static_assert(intacta(43, 18, {0xffff, 500, 1000}));
static_assert(intacta(42, 18, {2, 1000, 1500}));
static_assert(intacta(42, 18, {2, 0, 1000}));
static_assert(intacta(42, 18, {2, 1001, 1000}));

int main() { std::puts("Tag Team life counters OK"); }
