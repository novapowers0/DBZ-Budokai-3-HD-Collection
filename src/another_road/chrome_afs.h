// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <span>
#include <rex/hash.h>

namespace dbz3::another_road::chrome {
enum class Pieza { Esfera, Capsula, Versus, Destello, Inicio, Placa, Total };
struct Ficha {
  bool comun;
  int entrada;
  unsigned ordinal;
  int w, h, x, y, ancho, alto;
  uint64_t hash;
};
// Sólo bloque #AZT 0. Rectángulos en píxeles, límite superior excluido.
// La firma se calcula sobre el nivel base, igual que native_ui.
inline constexpr std::array<Ficha, size_t(Pieza::Total)> piezas{{
    {false, 2045, 27, 128, 128, 4, 3, 88, 81, 0x7E84F2B3B86A667Dull},
    {false, 2064, 7, 256, 128, 3, 7, 32, 84, 0x109EBFC124CBEB25ull},
    {false, 2047, 23, 256, 128, 0, 4, 237, 100, 0xEEC9E52D040DC990ull},
    {true, 504, 15, 64, 64, 4, 2, 57, 59, 0x47355D0DC97D7DE8ull},
    {false, 2062, 48, 64, 64, 10, 4, 38, 29, 0xE56FC5E5DEFE917Bull},
    {false, 1985, 16, 512, 128, 20, 2, 365, 64, 0x7F77DF0EA4CA5830ull},
}};

inline const char* Archivo(const Ficha& f, bool eu) {
  return f.comun ? "data_cmn.afs" : eu ? "data_eng.afs" : "data_usi.afs";
}

// Los offsets de tabla, registro y DDS son relativos al inicio de #AZT.
inline std::span<const uint8_t> Localizar(std::span<const uint8_t> datos, const Ficha& f) {
  constexpr std::array<uint8_t, 4> firma{'#', 'A', 'Z', 'T'};
  auto pos = std::search(datos.begin(), datos.end(), firma.begin(), firma.end());
  auto b = datos.subspan(size_t(pos - datos.begin()));
  if (b.size() < 24) return {};
  auto be = [&](size_t i) -> size_t {
    return (uint32_t(b[i]) << 24) | (uint32_t(b[i + 1]) << 16) | (uint32_t(b[i + 2]) << 8) | b[i + 3];
  };
  const auto n = be(16), tabla = be(20);
  if (n <= f.ordinal || n >= 2048 || tabla > b.size() || n > (b.size() - tabla) / 4) return {};
  const auto reg = be(tabla + 4 * f.ordinal);
  if (reg > b.size() || b.size() - reg < 28) return {};
  const auto inicio = be(reg + 20), bytes = be(reg + 24);
  const size_t nivel = size_t(f.w) * f.h * (f.comun ? 1 : 4);
  if (inicio > b.size() || bytes > b.size() - inicio || bytes != 128 + nivel) return {};
  auto dds = b.subspan(inicio, bytes);
  auto le = [&](size_t i) {
    return uint32_t(dds[i]) | (uint32_t(dds[i + 1]) << 8) | (uint32_t(dds[i + 2]) << 16) |
           (uint32_t(dds[i + 3]) << 24);
  };
  if (std::memcmp(dds.data(), "DDS ", 4) || le(4) != 124 || le(12) != unsigned(f.h) || le(16) != unsigned(f.w))
    return {};
  if (f.comun ? !(le(80) & 4) || std::memcmp(dds.data() + 84, "DXT3", 4) : (le(80) & 4) || le(88) != 32)
    return {};
  if (XXH3_64bits(dds.data() + 128, nivel) != f.hash) return {};
  return dds;
}
}  // namespace dbz3::another_road::chrome
