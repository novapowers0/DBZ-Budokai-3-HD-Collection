#pragma once

// ASTRA-12. Sólo se incluye en roster_ext.cpp. La entrada experimental tiene
// nombre propio para que también un exe antiguo la ignore. No se toca el AFS
// nativo: el autor añade FID y un roster independiente para los trajes grandes.
#include <rex/cvar.h>
#include <rex/logging.h>
#include <toml++/toml.hpp>

REXCVAR_DEFINE_BOOL(dbz3_modelo_sin_limites, true, "DBZ3/Mods",
                    "ASTRA-12: admitir trajes adicionales con esqueleto y geometria ampliados");

namespace dbz3::limites {
// Los trajes bloqueados y el traje de evento no son posiciones de la
// rueda. Con 2 desbloqueados y 1 extra el tercero es el índice 5, no el 2.
inline int Siguiente(int n, int nat, int extra, int actual, int paso) {
  const int visibles = n - extra;
  if (nat != 5 || visibles < 1 || visibles > 4 || extra < 1) return -1;
  int pos = actual >= nat ? visibles + actual - nat : (actual == 4 ? 3 : actual);
  pos = ((pos + paso) % n + n) % n;
  return pos >= visibles ? nat + pos - visibles : (pos == 3 ? 4 : pos);
}

inline void ActivarTrajes(toml::table& doc) {
  const auto* ampliados = doc["traje_sin_limites"].as_array();
  if (!ampliados || !REXCVAR_GET(dbz3_modelo_sin_limites)) return;
  // Sólo producir filas de traje extra: ni donante, ni cambios de ficha, ni
  // reemplazo de modelos. El camino normal comprueba id y dbz3_afs_append.
  toml::array filas;
  for (const auto& fila : *ampliados) {
    const auto* t = fila.as_table();
    if (!t) continue;
    auto id = (*t)["id"].value_exact<int64_t>();
    const auto* fids = (*t)["traje_formas"].as_array();
    if (!id || *id < 0 || *id >= 44 || !fids || fids->empty() || fids->size() > 8) continue;
    bool validos = true;
    for (const auto& fid : *fids) {
      auto n = fid.value_exact<int64_t>();
      if (!n || *n < 3990 || *n >= 0xffff) validos = false;
    }
    if (validos) filas.push_back(toml::table{{"id", *id}, {"traje_formas", *fids}});
  }
  if (filas.empty()) return;
  if (!doc.contains("personaje")) doc.insert("personaje", toml::array{});
  if (auto* destino = doc["personaje"].as_array()) {
    REXLOG_INFO("dbz3 modelo sin limites: {} traje(s) extra", filas.size());
    for (auto& f : filas) {
      destino->push_back(std::move(f));
    }
  }
}
}  // namespace dbz3::limites
