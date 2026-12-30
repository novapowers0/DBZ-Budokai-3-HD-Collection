// Regla común del viaje y del relevo. Los índices devueltos son de kEstilos.
#pragma once

#include <cstddef>
#include <set>
#include <string>
#include <string_view>

namespace dbz3::heroe::rutas {

inline int MaestroDeApoyo(int etapa, std::string_view opcional, std::string_view camino) {
  if (etapa == 0 && opcional == "opc_namek") {
    if (camino == "camino_nave") return 4;
    if (camino == "camino_vegeta") return 1;
  } else if (etapa == 1 && opcional == "opc_tierra") {
    if (camino == "camino_lab") return 2;
    if (camino == "camino_ciudad") return 3;
  }
  return -1;
}

inline bool PuedeAcompanar(int slot, int ficha, int tramo, int total, int siguiente, std::size_t cruce) {
  return slot >= 35 && slot <= 37 && slot == ficha && tramo >= 0 && tramo < total &&
         siguiente == -1 && cruce == 0;
}

// Al cambiar de estilo en el menú, el compañero del capítulo en curso sigue siendo el del guion.
template <std::size_t N>
int Acompanante(std::string_view papel, int etapa, std::string_view opcional, const std::string& camino,
                const std::string& condicion, const std::set<std::string>& marcas,
                const char* const (&maestros)[N]) {
  if (papel == "apoyo" && etapa == 1 && marcas.count(camino))
    return MaestroDeApoyo(etapa, opcional, camino);
  if (papel != "maestro" || etapa != 2) return -1;
  int elegido = -1;
  for (std::size_t i = 0; i < N; ++i) {
    const std::string marca = std::string("maestro_") + maestros[i];
    if (!marcas.count(marca)) continue;
    if (elegido >= 0 || ("|" + condicion + "|").find("|" + marca + "|") == std::string::npos) return -1;
    elegido = static_cast<int>(i);
  }
  return elegido;
}

template <class Combates>
bool SinConflictos(int id, const Combates& combates) {
  // El acompañante se mantiene todo el tramo. Reservar los duelos de entrenamiento y las derrotas de guion.
  if (id < 0 || combates.empty()) return false;
  for (const auto& c : combates)
    if (c.rival == id || c.alt == id || c.alt2 == id || c.nota == "pierde" || c.nota == "maestro") return false;
  return true;
}

}  // namespace dbz3::heroe::rutas
