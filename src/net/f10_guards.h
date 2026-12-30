// F10: reglas puras del banco offline. El llamador las activa con dbz3_net_validacion_f10 (false).
#pragma once
#include <array>
#include <cstdint>
#include <span>

namespace dbz3::net::f10 {

// START V1. El catalogo de mods puede superar al inventario fisico de la
// partida. Nunca aceptar que n_caps desborde ese campo ni leer sus vecinos.
inline constexpr uint32_t kInventoryLimit = 2048;
inline constexpr uint8_t kCustomSlots = 38, kCustomSkills = 7;
inline constexpr size_t kEstadoMax = 4 + kInventoryLimit + kCustomSlots * (2 + 2 * kCustomSkills);
struct SaveEstado {
  std::span<const uint8_t> inventory;
  std::array<std::array<uint16_t, kCustomSkills>, kCustomSlots> custom;
};

// Sin acceso al guest. Solo se publica la vista si se consumio todo el bloque.
// Las plazas de los equipos pertenecen a kTeam. Las otras sin lista van vacias.
inline bool SaveEstadoOk(std::span<const uint8_t> data, uint32_t count,
                         uint64_t team_slots = 0, SaveEstado* out = nullptr) {
  if (data.size() < 4 || data.size() > kEstadoMax || data[0] != 1) return false;
  const uint32_t n = data[1] | (uint32_t(data[2]) << 8);
  if (!n || n > count || n > kInventoryLimit || data.size() < 4 + n) return false;
  SaveEstado parsed;
  parsed.inventory = data.subspan(3, n);
  for (auto& list : parsed.custom) list.fill(0xFFFF);
  const uint8_t m = data[3 + n];
  if (m > kCustomSlots) return false;
  size_t pos = 4 + n;
  for (unsigned q = 0; q < m; ++q) {
    if (data.size() - pos < 2) return false;
    const unsigned slot = data[pos++], len = data[pos++];
    if (slot >= kCustomSlots || (team_slots & (1ull << slot)) || !len ||
        len > kCustomSkills || data.size() - pos < 2 * len) return false;
    team_slots |= 1ull << slot;
    for (unsigned i = 0; i < len; ++i, pos += 2) {
      const uint16_t id = uint16_t(data[pos] | (data[pos + 1] << 8));
      if (!id || id == 0xFFFF || id >= count) return false;
      parsed.custom[slot][i] = id;
    }
  }
  if (pos != data.size()) return false;
  if (out) *out = parsed;
  return true;
}

// El emisor usa trozos de 1000 B y un ultimo trozo exacto; nunca huecos ni solapes.
constexpr bool SnapshotChunkOk(uint32_t total, uint32_t idx, uint32_t cnt, uint32_t n) {
  return total > 0u && total <= 262144u && cnt == (total + 999u) / 1000u &&
         idx < cnt && n > 0u && n <= 1000u && idx * 1000u + n <= total &&
         (idx * 1000u + n == total || n == 1000u);
}

// No permitir que una suma ajena pise otra vuelta de la casilla modulo 256.
constexpr bool SumTickOk(uint32_t tick, uint32_t now) {
  return tick != 0xFFFFFFFFu && uint64_t(tick) + 255u >= now &&
         uint64_t(tick) <= uint64_t(now) + 32u;
}

// WLog::Has exige edad estrictamente menor que kTicks, ademas de cada etiqueta de tick.
constexpr bool HistoryRangeOk(uint32_t oldest, uint32_t now, uint32_t capacity) {
  return oldest < now && now - oldest < capacity;
}

// La suma solo vale fuera del periodo de gracia de una reparacion anterior.
constexpr bool StopOnBadSum(bool enabled, bool rollback, uint32_t tick, uint32_t ignore_until) {
  return enabled && rollback && tick > ignore_until;
}

}  // namespace dbz3::net::f10
