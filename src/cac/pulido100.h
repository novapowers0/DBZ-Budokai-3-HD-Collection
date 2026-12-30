#pragma once

namespace dbz3::pulido100 {
inline bool Activo() {
#ifdef REXCVAR_QUERY
  return REXCVAR_QUERY(bool, dbz3_cac100_pulido);
#else
  // Herramientas de lectura de fichas sin el runtime de ReX.
  return false;
#endif
}

// Compatibilidad con el enlace inicial de Héroe. La clave debe representar
// TODA la selección. Sólo el montador conoce la geometría del destino.
constexpr bool Injerto(int, int, int) { return false; }
template <typename Heroe>
void Filtrar(const Heroe&, int) {}
}  // namespace dbz3::pulido100
