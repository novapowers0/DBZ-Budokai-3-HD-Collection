// dbz3 - Regla de region del modo Historia de B1: que lectura de la ISO de Budokai 1 se
// acepta para jugar el plan de combates y escenas (pasarela_misiones.cpp).
// Logica pura (sin el juego): verificable en tests/historia_b1_regiones_test.cpp.
#pragma once
#include <cstddef>
#include <string>

namespace dbz3::pasarela {

// La ISO PAL europea (SLES_512.33) es la unica MEDIDA: su ELF trae 43 registros de
// historia y kPal/kCinesB1 se contrastaron con ella. Otra region (USA...) puede traer
// otra tabla, otro numero de registros y otro orden: no se acepta a ciegas.
inline bool HistoriaRegionConocida(size_t registros, const std::string& elf_serie) {
  return registros == 43 && elf_serie == "sles_512.33";
}

// Otra region solo con permiso explicito del jugador (dbz3_historia_b1_otra_region) y
// con registros suficientes para que el plan PAL (indices 1..43) no se salga.
inline bool HistoriaRegionAceptada(size_t registros, const std::string& elf_serie, bool permitir_otra) {
  return HistoriaRegionConocida(registros, elf_serie) || (permitir_otra && registros >= 43);
}

}  // namespace dbz3::pasarela
