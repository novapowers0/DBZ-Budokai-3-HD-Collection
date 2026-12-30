// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <cstdint>

namespace dbz3::comp::aura {
// El dibujo y el combate leen el mismo estado del luchador, incluso al resimular.
struct Estado {
  bool burn = false;
  bool escudo = false;
  constexpr explicit operator bool() const { return burn || escudo; }
};
Estado Leer(uint8_t* base, uint32_t lado);

// Emite luz IW temporal en x+6256..6291 durante sub_82109D90 sin duplicar el hook de gigantes.cpp.
struct LuzScope {
  uint8_t* base = nullptr;
  uint32_t x = 0;
  std::array<uint8_t, 36> luces{};
  bool activo = false;
#if defined(DBZ3_EU_VARIANT)
  LuzScope(uint8_t*, uint32_t) {}
  ~LuzScope() = default;
#else
  LuzScope(uint8_t* b, uint32_t fighter_x);
  ~LuzScope();
#endif
};
}
