// OC5 19/12: limite de entradas por particion AFS sin dbz3_rueda_sin_topes (sub_82083618, roster_ext.cpp).
// Header puro (sin dependencias) para poder probarlo sin juego: tests/form_selection_test.cpp.
#pragma once
#include <cstdint>

namespace dbz3::roster {

constexpr int64_t kNarrowEntries = 8192;   // entradas por particion con la rueda estrecha (por defecto)

// true si el fid cabe en la particion. -1 / 0xFFFFFFFF = "sin recurso", no es un fid. Con la rueda ancha no se limita aqui.
constexpr bool FidFits(int64_t v, bool wide, bool portrait = false) {
  // Antes de extraer el fid del retrato, conservar el marcador de recurso ausente.
  if (wide || v < 0 || v == 0xFFFFFFFFll) return true;
  return (portrait ? (v & 0xFFFF) : v) < kNarrowEntries;
}

}  // namespace dbz3::roster
