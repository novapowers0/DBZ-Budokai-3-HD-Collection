#pragma once
#include <cstdint>

namespace dbz3::modelo_grande {
// true (y avisa) si el modelo del #AMB `amb`, ya preparado por el juego, tiene mas huesos de los que se pueden montar.
bool Imposible(uint8_t* base, uint32_t amb);
}  // namespace dbz3::modelo_grande
