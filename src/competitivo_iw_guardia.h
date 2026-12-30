// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>

namespace dbz3::combate {
bool EscudoIW(uint8_t* base, uint32_t x);

// Solo la rama de guardia de 8210ED48. r18 conserva el tipo de la colision
// (8211BA48 golpe, 82112730 agarre). Nunca interceptar una llave ni dano de guion.
constexpr bool ReaccionEscudoIW(uint64_t retorno, uint32_t accion, int tipo) {
  return retorno == 0x8210F7F0 && accion == 26 && tipo == 1;
}
constexpr bool DanoEscudoIW(uint64_t retorno, uint32_t flags, int tipo) {
  return retorno == 0x8210F82C && flags == 0x3024 && tipo == 1;
}
}
