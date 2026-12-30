// SPDX-License-Identifier: MIT
#pragma once

#include "campana.h"

#include <string_view>

namespace dbz3::another_road {

// Los duelos de historia leen directamente la primera pareja personaje/forma.
// En vuelo el cupo limita las plazas activas, aunque haya más datos guardados.
inline int CupoEquipo(const DefMision& m) {
  return m.duelo_directo ? 1 : std::clamp(m.plazas_equipo, 1, 3);
}

// SB2 08834708: el puesto fijo se niega siempre, también con la campaña terminada.
inline bool PuedeCambiar(const DefMision& m, int plaza) {
  if (plaza < 0 || plaza >= CupoEquipo(m) || m.duelo_directo) return false;
  return plaza != 0 || (m.id != 9 && m.id != 14 && m.id != 31 && m.id != 35);
}

namespace equipo_ar {
inline const DefUnidadMision* Plantilla(const DefMision& m, int plaza) {
  for (const auto& a : m.aliados)
    if (a.plaza == plaza) return &a;
  return nullptr;
}

// Todas las claves del catálogo tienen tres caracteres. Comparar por tokens
// evita que un fragmento entre dos claves se acepte como otro personaje.
inline bool Contiene(std::string_view lista, std::string_view clave) {
  if (clave.size() != 3) return false;
  for (; lista.size() >= 3; lista.remove_prefix(3))
    if (lista.substr(0, 3) == clave) return true;
  return false;
}

inline bool Conflicto(const std::string& a, const std::string& b, bool post) {
  if (a == b) return true;
  if (post) return false;
  const auto fusion = [](const std::string& c) { return c == "ggt" || c == "vto"; };
  const auto miembro = [](const std::string& c) { return c == "gok" || c == "vgt"; };
  return (fusion(a) && (fusion(b) || miembro(b))) || (fusion(b) && miembro(a));
}
}  // namespace equipo_ar

// Permiso de la misión, independiente del desbloqueo global. La primera
// aparición de un invitado puede preceder al premio que lo hace permanente.
inline bool Elegible(const DefMision& m, const std::string& clave, bool post) {
  if (clave.empty()) return false;
  if (m.duelo_directo) {
    const auto* a = equipo_ar::Plantilla(m, 0);
    return a && a->clave == clave;
  }
  if (post) return true;  // el llamador filtra por catálogo y recursos disponibles
  using equipo_ar::Contiene;
  if (m.id >= 1 && m.id <= 5) return clave == "trf";
  if (m.id == 6) return Contiene("pkhghftrf", clave);
  if (m.id >= 7 && m.id <= 19)
    return Contiene("gokghmkll18gtrf", clave) || (clave == "pic" && m.id != 8) ||
           (clave == "vgt" && m.id != 9);
  if (m.id >= 30 && m.id <= 38)
    return Contiene("gokghmvgtkllpic18gpkhghfbdktrf", clave) ||
           (clave == "ggt" && (m.id == 30 || m.id >= 34)) ||
           (clave == "gtx" && m.id != 30) || (clave == "bum" && m.id >= 34);
  return true;  // misiones propias sin máscara
}

inline bool CompatibleEquipo(const DefMision& m, const std::array<std::string, 3>& eq, bool post) {
  for (int i = 0; i < CupoEquipo(m); ++i) {
    if (!Elegible(m, eq[i], post)) return false;
    if (!PuedeCambiar(m, i)) {
      const auto* a = equipo_ar::Plantilla(m, i);
      if (!a || eq[i] != a->clave) return false;
    }
    for (int j = 0; j < i; ++j)
      if (equipo_ar::Conflicto(eq[i], eq[j], post)) return false;
  }
  return true;
}

// Mayor índice ganado. Las ramas alternativas dan premios repetidos y las
// victorias pueden llegar en cualquier orden. Leer los nodos sirve también
// para las partidas antiguas, que no guardaban una lista de formas.
inline int FormaDesbloqueada(const CatalogoAR& cat, const CampanaAR& partida, const std::string& clave) {
  struct Premio { int mision; const char* clave; int forma; };
  static constexpr Premio premios[] = {
      {1,"trf",1}, {3,"dbr",0}, {4,"cel",1}, {5,"frz",1},
      {7,"gok",2}, {7,"ghm",1}, {7,"vgt",1}, {8,"pic",1},
      {9,"gok",3}, {9,"ghm",2}, {9,"vgt",2},
      {11,"gok",2}, {11,"ghm",1}, {11,"vgt",1},
      {12,"gok",3}, {12,"ghm",2}, {12,"vgt",2},
      {13,"kll",1}, {14,"coo",1}, {15,"trx",1}, {16,"coo",2}, {17,"brl",1},
      {18,"bus",0}, {20,"ghm",3}, {21,"pkh",0}, {22,"ghl",1}, {23,"ghl",2},
      {24,"bdk",0}, {25,"ghf",1}, {26,"ghf",2}, {27,"ghf",3}, {28,"jnb",0},
      {29,"ggt",0}, {30,"gtx",1}, {31,"gtx",1}, {32,"gtx",2}, {33,"vto",1},
      {34,"gok",4}, {34,"gtx",2}, {35,"bus",1}, {36,"bus",2}, {38,"vgt",3}, {38,"gok",5}};
  int maxima = equipo_ar::Contiene("gokghlghmvgttrxkllpicfrz18gcelbulcoobrlghfbumtrf", clave) ? 0 : -1;
  for (const auto& p : premios) {
    if (clave != p.clave || p.forma <= maxima) continue;
    const auto* m = cat.BuscarMision(p.mision);
    if (m && partida.NodoSuperado(m->capitulo, m->rama)) maxima = p.forma;
  }
  return maxima;
}

inline int FormaPermitida(const CatalogoAR& cat, const CampanaAR& partida, const DefMision& m,
                          int plaza, const std::string& clave, int solicitada) {
  const bool post = partida.PostJuego(cat);
  if (plaza < 0 || plaza >= CupoEquipo(m) || !Elegible(m, clave, post)) return -1;
  const auto* p = cat.BuscarPersonaje(clave);
  if (!p) return -1;
  const auto* a = equipo_ar::Plantilla(m, plaza);
  const bool coincide = a && a->clave == clave;
  const auto valida = [&](int id) {
    for (const auto& f : p->formas)
      if (f.forma == id) return f.con_hp_base && f.hp_base > 0;
    return false;
  };
  if (!PuedeCambiar(m, plaza)) return coincide && valida(a->forma) ? a->forma : -1;
  // -1 pide la forma de la plantilla original. Un sustituto no hereda esa forma.
  // Los invitados conservan la forma de guion aunque aún no sea premio permanente.
  if (solicitada >= 0 && valida(solicitada) &&
      (solicitada == 0 || solicitada <= FormaDesbloqueada(cat, partida, clave))) return solicitada;
  if (coincide && valida(a->forma)) return a->forma;
  return valida(0) ? 0 : -1;
}

inline std::array<std::string, 3> ResolverEquipo(const CatalogoAR& cat, const CampanaAR& partida,
                                                const DefMision& m,
                                                const std::array<std::string, 3>& solicitado) {
  const bool post = partida.PostJuego(cat);
  auto eq = solicitado;
  const int n = CupoEquipo(m);
  // Mantener las plazas inactivas de la partida al visitar una misión corta.
  for (int i = 0; i < n; ++i) {
    eq[i].clear();
    if (!PuedeCambiar(m, i))
      if (const auto* a = equipo_ar::Plantilla(m, i)) eq[i] = a->clave;
  }
  const auto admitir = [&](int i, const std::string& clave) {
    if (!Elegible(m, clave, post) || !cat.BuscarPersonaje(clave)) return false;
    for (int j = 0; j < n; ++j)
      if (j != i && !eq[j].empty() && equipo_ar::Conflicto(clave, eq[j], post)) return false;
    eq[i] = clave;
    return true;
  };
  // Primero validar todas las elecciones, luego rellenar los huecos sin
  // desplazar una elección válida que se encuentre en una plaza posterior.
  for (int i = 0; i < n; ++i)
    if (eq[i].empty()) admitir(i, solicitado[i]);
  for (int i = 0; i < n; ++i) {
    if (!eq[i].empty()) continue;
    if (const auto* a = equipo_ar::Plantilla(m, i); a && admitir(i, a->clave)) continue;
    for (const auto& a : m.aliados)
      if (a.plaza < n && admitir(i, a.clave)) break;
    if (eq[i].empty())
      for (const auto& p : cat.personajes)
        if (admitir(i, p.clave)) break;
  }
  return eq;
}

}  // namespace dbz3::another_road
