#pragma once
#include <cstdint>

namespace dbz3::fusion {
// El modelo y los dos bailes son consecutivos. Los montajes anteriores
// no declaraban su ubicación y reservaban las entradas 5102 a 5104.
constexpr uint32_t BasePrilin(bool declarada, int64_t valor) {
  if (!declarada) return 5102;
  return valor >= 5200 && valor <= 8191 - 2 ? static_cast<uint32_t>(valor) : 0;
}

// La forma de entrada ya está montada al pulsar la cápsula. El cargador
// deja a 1 sus marcas de consumo aunque no haya ninguna lectura en curso.
struct OrigenPrilin {
  uint32_t modelo{}, nodo{}, tecnicas{};
  constexpr bool Montado(OrigenPrilin ahora, uint32_t preparado) const {
    return preparado == 1 && modelo && nodo && tecnicas && modelo == ahora.modelo &&
           nodo == ahora.nodo && tecnicas == ahora.tecnicas;
  }
};
}  // namespace dbz3::fusion
