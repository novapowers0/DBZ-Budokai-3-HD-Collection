#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace dbz3::heroe::skc {

struct Tabla {
  const uint8_t* filas = nullptr;
  uint32_t cantidad = 0;
  const uint8_t* Buscar(int cap) const {
    return filas && cap > 0 && uint32_t(cap) < cantidad ? filas + 40u * uint32_t(cap) : nullptr;
  }
};

// El catálogo ampliado alterna dos reservas fuera de la imagen del juego.
// La cabecera, el inicio de filas y el rango legible deben concordar.
template<class Leer>
Tabla Abrir(uint32_t cab, uint32_t filas, Leer leer) {
  if (cab < 0x10000u || cab > UINT32_MAX - 23u || filas <= cab) return {};
  const uint8_t* p = leer(cab, 24);
  if (!p || std::memcmp(p, "#SKC", 4) != 0) return {};
  auto dato = [](const uint8_t* q) {
    return (uint32_t(q[0]) << 24) | (uint32_t(q[1]) << 16) | (uint32_t(q[2]) << 8) | q[3];
  };
  const uint32_t n = dato(p + 16), inicio = dato(p + 20);
  if (!n || n > 4096 || inicio < 24 || inicio != filas - cab ||
      inicio > 0x100000u - 40u*n || uint64_t(filas) + 40u*n > 0x100000000ull) return {};
  const auto* registros = leer(filas, 40u*n);
  return registros ? Tabla{registros, std::min(n, 2048u)} : Tabla{};
}

// Al heredar un ataque, los personajes adicionales se suman a la máscara.
// No convierten una técnica de un único dueño en un objeto de uso general.
inline uint64_t DuenosDeOrigen(uint32_t cap, uint64_t mascara) {
  constexpr uint64_t nativos = (uint64_t{1} << 44) - 1;
  return cap < 596 && (mascara & nativos) ? mascara & nativos : mascara;
}

}  // namespace dbz3::heroe::skc
