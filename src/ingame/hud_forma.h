// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <cstring>
#include <span>

namespace dbz3::ingame::native_ui {
// Los bancos del marcador empiezan en #AZT. Cada entrada apunta a un DDS
// diferente. Una forma ausente no debe terminar usando la primera cara.
inline std::span<const uint8_t> FormaHud(std::span<const uint8_t> b, int forma) {
  const auto be = [&](size_t i) {
    return (uint32_t(b[i]) << 24) | (uint32_t(b[i + 1]) << 16) | (uint32_t(b[i + 2]) << 8) | b[i + 3];
  };
  if (b.size() < 24 || std::memcmp(b.data(), "#AZT", 4) || forma < 0) return {};
  const size_t cuenta = be(16), tabla = be(20);
  if (cuenta > 8 || size_t(forma) >= cuenta || tabla < 24 || tabla > b.size() ||
      cuenta > (b.size() - tabla) / 4) return {};
  const size_t e = be(tabla + 4 * size_t(forma));
  if (e > b.size() || b.size() - e < 28) return {};
  const size_t pos = be(e + 20), n = be(e + 24);
  if (n < 128 || pos > b.size() || n > b.size() - pos || std::memcmp(b.data() + pos, "DDS ", 4))
    return {};
  return b.subspan(pos, n);
}
}  // namespace dbz3::ingame::native_ui
