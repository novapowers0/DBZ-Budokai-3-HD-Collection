// SPDX-License-Identifier: MIT
#pragma once
#include "reglas_equipo.h"

namespace dbz3::another_road {
// Información de referencia del selector. No deriva órdenes ni multiplicadores.
// El índice cero de personalidad no se pinta. No hay filas con el índice 4.
enum class Rasgo { Ninguno, ProtegerAliados, ProtegerCiudades, Cercano, Debil, Libre };
struct FichaTactica {
  std::string_view grados;  // fuerza y velocidad de la forma efectiva
  Rasgo primero = Rasgo::Ninguno, segundo = Rasgo::Ninguno;
};

inline FichaTactica FichaDe(const CatalogoAR& cat, const std::string& clave, int forma) {
  struct Referencia {
    std::string_view clave;
    std::array<std::string_view, 6> formas;
    Rasgo primero, segundo;
  };
  // Datos de panel comprobados en CHPARAM y el selector 0891440c.
  // Los grados se muestran por parejas en orden fuerza/velocidad.
  static constexpr Referencia datos[] = {
    {"gok", {"BC", "BB", "AB", "AA", "SA", "ZZ"}, Rasgo::Cercano, Rasgo::ProtegerAliados},
    {"ghl", {"BC", "AB", "AS"}, Rasgo::ProtegerAliados, Rasgo::ProtegerCiudades},
    {"ghm", {"BB", "AB", "AA", "SS"}, Rasgo::ProtegerAliados, Rasgo::ProtegerCiudades},
    {"vgt", {"BC", "AB", "AA", "SA"}, Rasgo::Cercano, Rasgo::Ninguno},
    {"trx", {"AB", "AA"}, Rasgo::ProtegerAliados, Rasgo::ProtegerCiudades},
    {"kll", {"CB", "BA"}, Rasgo::ProtegerAliados, Rasgo::ProtegerCiudades},
    {"pic", {"BC", "AB"}, Rasgo::ProtegerAliados, Rasgo::Cercano},
    {"frz", {"BC", "AB"}, Rasgo::Cercano, Rasgo::Ninguno},
    {"18g", {"AB"}, Rasgo::Libre, Rasgo::Ninguno},
    {"cel", {"AB", "AA"}, Rasgo::Cercano, Rasgo::Ninguno},
    {"bul", {"SS"}, Rasgo::Cercano, Rasgo::Ninguno},
    {"coo", {"BB", "AA", "AB"}, Rasgo::Cercano, Rasgo::Ninguno},
    {"brl", {"AB", "SA"}, Rasgo::Cercano, Rasgo::Ninguno},
    {"gtx", {"AA", "SA", "SS"}, Rasgo::Cercano, Rasgo::ProtegerAliados},
    {"ggt", {"ZS"}, Rasgo::Cercano, Rasgo::ProtegerAliados},
    {"vto", {"SA", "ZS"}, Rasgo::Cercano, Rasgo::ProtegerAliados},
    {"pkh", {"AA"}, Rasgo::ProtegerAliados, Rasgo::ProtegerCiudades},
    {"jnb", {"SS"}, Rasgo::Libre, Rasgo::Ninguno},
    {"ghf", {"BC", "AB", "AA", "SS"}, Rasgo::ProtegerAliados, Rasgo::ProtegerCiudades},
    {"bum", {"SA"}, Rasgo::Libre, Rasgo::Ninguno},
    {"bus", {"SA", "SA", "SS"}, Rasgo::Cercano, Rasgo::Ninguno},
    {"dbr", {"AC"}, Rasgo::Cercano, Rasgo::Ninguno},
    {"bdk", {"AA"}, Rasgo::Cercano, Rasgo::Ninguno},
    {"trf", {"AB", "AA"}, Rasgo::ProtegerAliados, Rasgo::ProtegerCiudades},
  };
  const auto* p = cat.BuscarPersonaje(clave);
  if (!p || p->id < 0 || size_t(p->id) >= std::size(datos)) return {};
  const auto& r = datos[p->id];
  if (clave != r.clave || forma < 0 || size_t(forma) >= r.formas.size() || r.formas[forma].empty()) return {};
  for (const auto& f : p->formas)
    if (f.forma == forma && f.con_hp_base && f.hp_base > 0) return {r.formas[forma], r.primero, r.segundo};
  return {};
}

// Misma regla para la rueda y para la comparación. Una plaza ocupada se intercambia.
inline bool ProponerEquipo(const CampanaAR& c, const DefMision* m, bool post, int plaza,
                           const std::string& clave, std::array<std::string, 3>& eq) {
  const int n = m ? CupoEquipo(*m) : 3;
  if (plaza < 0 || plaza >= n || (m && !Elegible(*m, clave, post))) return false;
  eq = c.Equipo();
  auto fin = eq.begin() + n;
  auto otro = std::find(eq.begin(), fin, clave);
  if (otro != fin) std::swap(*otro, eq[plaza]);
  else eq[plaza] = clave;
  return !m || CompatibleEquipo(*m, eq, post);
}

struct ComparacionAR {
  std::string clave;
  int forma = -1;
  OrdenCampo orden = OrdenCampo::Atacar;

  bool Abrir(const CatalogoAR& cat, const CampanaAR& c, const DefMision& m, int plaza, const std::string& id) {
    std::array<std::string, 3> eq;
    if (!cat.BuscarPersonaje(id) || !ProponerEquipo(c, &m, c.PostJuego(cat), plaza, id, eq)) return false;
    int f = FormaPermitida(cat, c, m, plaza, id, c.FormaElegida(id));
    if (f < 0) return false;
    clave = id;
    forma = f;
    orden = c.OrdenInicial(id);
    return true;
  }
  int SiguienteForma(const CatalogoAR& cat, const CampanaAR& c, const DefMision& m, int plaza) const {
    if (!PuedeCambiar(m, plaza)) return -1;
    for (int i = 1; i < 8; ++i) {
      int f = (forma + i) % 8;
      if (FormaPermitida(cat, c, m, plaza, clave, f) == f) return f;
    }
    return -1;
  }
  bool Aplicar(const CatalogoAR& cat, CampanaAR& c, const DefMision& m, int plaza) const {
    std::array<std::string, 3> eq;
    if (forma < 0 || !ProponerEquipo(c, &m, c.PostJuego(cat), plaza, clave, eq) ||
        FormaPermitida(cat, c, m, plaza, clave, forma) != forma) return false;
    const int original = FormaPermitida(cat, c, m, plaza, clave, c.FormaElegida(clave));
    c.SetEquipo(eq);
    if (forma != original) c.SetFormaElegida(clave, forma);
    if (plaza > 0) c.SetOrdenInicial(clave, orden);
    return true;
  }
};
}  // namespace dbz3::another_road
