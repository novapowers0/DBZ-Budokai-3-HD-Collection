#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <vector>

namespace dbz3::heroe::cache {
// CRC de transporte de la vista publicada. El almacenamiento incremental
// privado contrasta además SHA-256 del pedido, los binarios y sus fuentes.
inline uint32_t Crc(std::span<const uint8_t> bytes) {
  static constexpr auto tabla = [] {
    std::array<uint32_t, 256> t{};
    for (uint32_t i = 0; i < 256; ++i) {
      auto x = i;
      for (int j = 0; j < 8; ++j) x = (x >> 1) ^ ((x & 1) ? 0xedb88320u : 0u);
      t[i] = x;
    }
    return t;
  }();
  uint32_t x = ~0u;
  for (uint8_t b : bytes) x = (x >> 8) ^ tabla[(x ^ b) & 255];
  return ~x;
}
inline std::vector<uint8_t> Leer(const std::filesystem::path& ruta, size_t maximo) {
  std::ifstream in(ruta, std::ios::binary | std::ios::ate);
  if (!in) return {};
  const auto n = std::streamoff(in.tellg());
  if (n <= 0 || uint64_t(n) > maximo) return {};
  std::vector<uint8_t> datos(static_cast<size_t>(n));
  if (!in.seekg(0).read(reinterpret_cast<char*>(datos.data()), n)) return {};
  return datos;
}
inline bool Verificar(std::filesystem::path ruta, std::span<const uint8_t> datos, bool exigir = false) {
  auto sello = ruta;
  sello += ".crc";
  std::error_code ec;
  if (!std::filesystem::exists(sello, ec)) return !exigir && !ec;
  uint32_t geometria, info;
  std::ifstream in(sello);
  if (!(in >> geometria >> info) || Crc(datos) != geometria) return false;
  const auto json = Leer(ruta.replace_extension(".json"), 1 << 20);
  return !json.empty() && Crc(json) == info;
}
}  // namespace dbz3::heroe::cache
