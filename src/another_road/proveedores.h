// SPDX-License-Identifier: MIT
#pragma once
#include "../roster_ext.h"
#include "../ids_registry.h"
#include <toml++/toml.hpp>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>

namespace dbz3::roster { std::string NombreLocalizado(std::string_view nombre); }   // roster_ext.h; aqui para compila_inc.py, como en tagteam_panel.cpp

namespace dbz3::another_road::proveedores {
using std::string;
using std::string_view;
namespace fs = std::filesystem;

inline string Minusculas(string s) {
  for (auto& c : s) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
  return s;
}

// Igualdad completa. No borrar números ni calificativos (Xeno, GT, adulto, etc.).
inline string_view Alias(string s) {
  s = Minusculas(s);
  for (string_view u : {"ū", "û", "Ū", "Û"}) {
    auto i = s.find(u);
    if (i != s.npos) s.replace(i, u.size(), "u");
  }
  std::erase_if(s, [](char c) { return c == ' ' || c == '_' || c == '-' || c == '(' || c == ')'; });
  if (s.starts_with("c:")) s.erase(0, 2);
  for (string_view m : {"imp", "port", "sdbh", "iw", "sb2", "sb1"}) {
    if (s.starts_with(m)) s.erase(0, m.size());
    if (s.ends_with(m)) s.resize(s.size() - m.size());
  }
  if (s == "ghf" || s == "futuregohan" || s == "gohandelfuturo" || s == "gohanfuturo" || s == "gohanfuture")
    return "ghf";
  if (s == "pkh" || s == "pikkon" || s == "paikuhan" || s == "pikuhan" || s == "paikhan") return "pkh";
  if (s == "jnb" || s == "janemba" || s == "janenba" || s == "superjanemba") return "jnb";
  if (s == "bab" || s == "babidi") return "bab";  // sólo conversa
  return {};
}

inline int Prioridad(string_view ar, string fuente, string clave) {
  fuente = Minusculas(fuente);
  clave = Minusculas(clave);
  if (ar.empty()) return -1;
  if (fuente == "iw")
    return ((ar == "jnb" && clave == "c:janemba") || (ar == "pkh" && clave == "c:pikkon")) ? 3 : -1;
  if (fuente.empty() && clave.empty()) return 4;  // paquete antiguo con rótulo exacto
  if (clave != ar) return -1;
  if (fuente == "sb2" || (fuente.empty() && ar == "ghf")) return 0;
  if (fuente == "sdbh") return 1;
  return fuente == "sb1" ? 2 : -1;
}

struct Ficha {
  string clave, nombre;
  int id, prioridad, formas;
  int hud = -1;
  int retrato[2] = {-1, -1};  // selección P1/P2, sólo identidad o forma base
  std::vector<int> modelos;  // entrada de data_cmn de cada forma, en mods/_roster
};

inline bool Plaza(int id) {
  const auto& plazas = ids::kProxyCandidates;
  return std::find(plazas.begin(), plazas.end(), id) != plazas.end();
}
inline bool Activo(const fs::path& dir) {
  std::error_code ec;
  return !Minusculas(dir.filename().string()).ends_with(".disabled") && fs::is_directory(dir, ec) &&
         !fs::exists(dir / ".disabled", ec) && !ec;
}
inline bool Entrada(const fs::path& cmn, int fid) {
  std::error_code ec;
  if (fid < 0) return false;
  const auto bytes = fs::file_size(cmn / std::to_string(fid) / "geom.bin", ec);
  return !ec && bytes > 0;
}

// Los modelos y animaciones de GHF son independientes por forma. Varios pueden
// compartir técnicas y cámara. Nunca deducir las formas a partir del donante.
inline int Formas(const toml::table& t, const fs::path& cmn, string_view ar) {
  auto* modelos = t["modelos"].as_array();
  auto* anm = t["anm"].as_array();
  if (!modelos || !anm || !Entrada(cmn, t["tecnicas"].value_or(-1)) || !Entrada(cmn, t["cam"].value_or(-1))) return 0;
  int n = 0;
  const int limite = (std::min)(ar == "ghf" ? 4 : 1, t["formas"].value_or(1));
  for (; n < limite && n < int(anm->size()); ++n) {
    const int modelo = t["modelo_forma"][size_t(n)].value_or(n == 0 ? 0 : -1);
    if (modelo < 0 || modelo >= int(modelos->size()) ||
        !Entrada(cmn, (*modelos)[modelo].value_or(-1)) || !Entrada(cmn, (*anm)[n].value_or(-1))) break;
    for (int i = 0; i < n; ++i) {
      const auto previo = t["modelo_forma"][size_t(i)].value_or(0);
      if ((*modelos)[modelo].value_or(-1) == (*modelos)[previo].value_or(-1) ||
          (*anm)[n].value_or(-1) == (*anm)[i].value_or(-1)) return n;
    }
  }
  return n;
}

// El formato antiguo sólo guarda la carpeta en el comentario contiguo al ID.
// Misma convención que LeerRoster de IW. Nunca usar el id solicitado del mod.
inline string Carpeta(const toml::table& t, const std::vector<string>& lineas) {
  string mod = t["mod_rueda"].value_or(string{});
  auto* id = t.get("id");
  size_t linea = id ? id->source().begin.line : 0;
  if (mod.empty() && linea >= 2 && linea <= lineas.size()) {
    const string& comentario = lineas[linea - 2];
    auto pos = comentario.rfind(" (mod ");
    if (comentario.starts_with("# ") && pos != string::npos && comentario.ends_with(')'))
      mod = comentario.substr(pos + 6, comentario.size() - pos - 7);
  }
  if (mod.empty() || mod == "." || mod == ".." || mod.find_first_of("\\/:") != string::npos ||
      mod.find('\0') != string::npos) return {};
  return mod;
}

inline std::vector<Ficha> Leer(const fs::path& raiz) {
  std::vector<Ficha> fichas;
  const auto dir = raiz / "_roster";
  if (!Activo(dir)) return {};
  std::ifstream in(dir / "roster.toml");
  if (!in) return {};
  std::vector<string> lineas;
  std::ostringstream texto;
  for (string s; std::getline(in, s);) {
    if (s.ends_with('\r')) s.pop_back();
    lineas.push_back(s);
    texto << s << '\n';
  }
  if (in.bad()) return {};
  toml::table doc;
  try { doc = toml::parse(texto.str()); }
  catch (const toml::parse_error&) { return {}; }
  auto* filas = doc["personaje"].as_array();
  if (!filas) return {};
  std::unordered_map<int, int> apariciones, retratos;
  for (const auto& fila : *filas) {
    const auto* t = fila.as_table();
    if (!t || (*t)["traje_formas"]) continue;
    ++apariciones[(*t)["id"].value_or(-1)];
    if (auto* par = (*t)["retrato"].as_array())
      for (const auto& entrada : *par) ++retratos[entrada.value_or(-1)];
  }
  for (const auto& fila : *filas) {
    const auto* t = fila.as_table();
    if (!t) continue;
    const auto nombre = (*t)["nombre"].value_or(string{});
    const auto ar = Alias(nombre);
    const int id = (*t)["id"].value_or(-1);
    if (ar.empty() || apariciones[id] != 1 || (*t)["traje_formas"] || (id < 64 && !Plaza(id)) || (*t)["ficha_nativa"].value_or(0) ||
        (*t)["equipo"] || (*t)["traje_extra"].value_or(false)) continue;
    const auto mod = Carpeta(*t, lineas);
    if (mod.empty()) continue;
    try {
      const auto carpeta = raiz / fs::path(std::u8string(mod.begin(), mod.end()));
      if (!Activo(carpeta)) continue;
      std::ifstream fichero(carpeta / "personaje.toml");
      if (!fichero) continue;
      auto meta = toml::parse(fichero);
      auto p = meta["personaje"];
      if (!p.is_table() || Alias(p["nombre"].value_or(mod)) != ar) continue;
      if ((p["origen_clave"] && !p["origen_clave"].is_string()) ||
          (p["origen_fuente"] && !p["origen_fuente"].is_string())) continue;
      int rango = Prioridad(ar, p["origen_fuente"].value_or(string{}), p["origen_clave"].value_or(string{}));
      if (rango < 0) continue;
      const int formas = Formas(*t, dir / "us/data_cmn.afs", ar);
      if (formas <= 0) continue;
      Ficha f{string(ar), nombre, id, rango, formas, (*t)["hud_cara"].value_or(-1)};
      for (int n = 0; n < formas; ++n)
        f.modelos.push_back((*t)["modelos"][size_t((*t)["modelo_forma"][size_t(n)].value_or(0))].value_or(-1));
      // Una entrada compartida o sin lado definido no identifica al autor del retrato.
      if (auto* par = (*t)["retrato"].as_array(); par && par->size() == 2) {
        for (size_t lado = 0; lado < 2; ++lado) {
          const int fid = (*par)[lado].value_or(-1);
          if (fid >= 0 && retratos[fid] == 1) f.retrato[lado] = fid;
        }
      }
      fichas.push_back(std::move(f));
    } catch (const toml::parse_error&) {
      continue;
    } catch (const fs::filesystem_error&) {
      continue;
    }
  }
  std::sort(fichas.begin(), fichas.end(), [](const auto& a, const auto& b) {
    if (a.formas != b.formas) return a.formas > b.formas;
    if (a.prioridad != b.prioridad) return a.prioridad < b.prioridad;
    return a.id < b.id;
  });
  return fichas;
}

inline bool Registrada(const Ficha& f) {
  if (f.id >= 64)
    return roster::DynamicRosterEnabled() && roster::DynamicRosterPageCount() > 0 &&
           roster::IsLogicalRosterId(f.id) && roster::HeroRosterName(f.id) == roster::NombreLocalizado(f.nombre);
  return Plaza(f.id) && roster::LogicalForProxy(f.id) < 0 &&
         roster::IdPorNombre(f.nombre) == f.id && (roster::ExtraUnlockMask() & (uint64_t{1} << f.id)) &&
         roster::CostumeCountOf(f.id) > 0 && !roster::FichaNativa(f.id) && !roster::TeamSize(f.id);
}

inline int Fisica(const Ficha& f) {
  if (!Registrada(f)) return -1;
  if (f.id < 64) return f.id;
  const int plaza = roster::ActiveGuestForLogical(f.id);
  if (!Plaza(plaza) || roster::LogicalForProxy(plaza) != f.id ||
      !(roster::ExtraUnlockMask() & (uint64_t{1} << plaza)) || !roster::CostumeCountOf(plaza) ||
      roster::FichaNativa(plaza) || roster::TeamSize(plaza)) return -1;
  return plaza;
}

inline const Ficha* Buscar(const std::vector<Ficha>& lista, string_view ar, int forma) {
  for (const auto& f : lista)
    if (f.clave == ar && forma >= 0 && forma < f.formas && Registrada(f)) return &f;
  return nullptr;
}

// Sólo en el menú, hilo del juego. Conservar SIEMPRE el ID lógico del
// primero al cambiar de página, incluso si ya tenía plaza al entrar.
inline bool Vincular(const Ficha* a, const Ficha* b, int& j, int& r) {
  auto montar = [](const Ficha* f, int conservar, int& plaza) {
    if (!f) return plaza >= 0 && plaza < 105;
    if (!Registrada(*f)) return false;
    plaza = f->id < 64 ? f->id : roster::BindLogicalForLaunch(f->id, conservar);
    return plaza >= 0 && Fisica(*f) == plaza;
  };
  if (!montar(a, -1, j) || !montar(b, a && a->id >= 64 ? a->id : -1, r)) return false;
  if (j == r && (!a || !b || a->id != b->id)) return false;
  return (!a || Fisica(*a) == j) && (!b || Fisica(*b) == r);
}
}  // namespace dbz3::another_road::proveedores
