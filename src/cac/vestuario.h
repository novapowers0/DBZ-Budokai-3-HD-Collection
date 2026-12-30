// Vestuario por zonas del creador. Texto guardado en Heroe::vestuario:
//   zona:PIEZA[:hsv/hsv~N*hsv/hsv]+zona:PIEZA...      (gramática en CONTRATO_VESTUARIO.md)
// El montaje lo hace `mod center hd/cac/vestuario.py`; aquí solo se lee el catálogo y se edita el texto.
#pragma once

#include <algorithm>
#include <array>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <toml++/toml.hpp>

#include "cac.h"

namespace dbz3::vestuario {

enum Zona { kTorso, kPiernas, kManos, kPies, kCabeza, kExtras, kNumZonas };
inline constexpr const char* kZona[kNumZonas] = {"torso", "piernas", "manos", "pies", "cabeza", "extras"};
inline constexpr int kIdiomas = 7;          // es en fr de it ja pt
inline constexpr size_t kMaxConjuntos = 12;  // del jugador
inline constexpr int kMaxCanales = 4, kMaxForma = 7;

struct Pieza {
  std::string id, familia, nombre[kIdiomas];
  int zona = 0;
  std::vector<int> cuerpos;
  std::vector<std::string> canales, rgb;
  bool Vale(int cuerpo) const { return std::find(cuerpos.begin(), cuerpos.end(), cuerpo) != cuerpos.end(); }
};
struct Conjunto {
  std::string nombre[kIdiomas], vestuario;
  std::vector<int> cuerpos;  // vacío = todos (los del jugador)
  bool propio = false;
};

// --- texto <-> datos ---------------------------------------------------------
struct Puesto {
  std::string id;
  std::map<int, std::vector<cac::Hsv>> color;  // forma (0 = base) -> un color por canal
};
using Partes = std::array<Puesto, kNumZonas>;

inline std::vector<std::string_view> Trozos(std::string_view s, char c) {
  std::vector<std::string_view> r;
  for (size_t i = 0;; ) {
    const size_t j = s.find(c, i);
    r.push_back(s.substr(i, j == s.npos ? s.npos : j - i));
    if (j == s.npos) return r;
    i = j + 1;
  }
}
inline bool IdValido(std::string_view id) {
  return !id.empty() && id.size() <= 32 &&
         id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") == id.npos;
}
inline bool Entero(std::string_view s, int& valor) {
  if (s.empty()) return false;
  auto r = std::from_chars(s.data(), s.data() + s.size(), valor);
  return r.ec == std::errc() && r.ptr == s.data() + s.size();
}
// Lo que no se entiende se salta; nunca lanza. `texto` puede venir de un archivo editado a mano.
inline Partes Leer(std::string_view texto) {
  Partes p;
  if (texto.empty() || texto.size() > 2048) return p;
  for (auto t : Trozos(texto, '+')) {
    const auto c = Trozos(t, ':');
    if (c.size() < 2 || c.size() > 3 || !IdValido(c[1])) continue;
    for (int z = 0; z < kNumZonas; ++z) {
      if (c[0] != kZona[z] || !p[z].id.empty()) continue;
      p[z].id = c[1];
      if (c.size() < 3) break;
      for (auto f : Trozos(c[2], '~')) {
        int forma = 0;
        if (const size_t k = f.find('*'); k != f.npos) {
          if (!Entero(f.substr(0, k), forma)) continue;
          f = f.substr(k + 1);
          if (forma < 1 || forma > kMaxForma) continue;
        }
        std::vector<cac::Hsv> v;
        for (auto h : Trozos(f, '/')) {
          const auto n = Trozos(h, ',');
          if (n.size() != 3 || v.size() == size_t(kMaxCanales)) break;
          int tono, sat, brillo;
          if (!Entero(n[0], tono) || !Entero(n[1], sat) || !Entero(n[2], brillo)) break;
          v.push_back({std::clamp(tono, 0, 360), std::clamp(sat, -100, 100), std::clamp(brillo, -100, 100)});
        }
        if (!v.empty()) p[z].color[forma] = std::move(v);
      }
      break;
    }
  }
  return p;
}
inline bool Cero(const std::vector<cac::Hsv>& v) {
  return std::all_of(v.begin(), v.end(), [](const cac::Hsv& c) { return !c.h && !c.s && !c.v; });
}
inline std::string Escribir(const Partes& p) {
  std::string s;
  for (int z = 0; z < kNumZonas; ++z) {
    if (p[z].id.empty()) continue;
    s += (s.empty() ? "" : "+") + std::string(kZona[z]) + ":" + p[z].id;
    char sep = ':';
    for (const auto& [forma, v] : p[z].color) {
      if (v.empty() || (forma == 0 && Cero(v))) continue;
      s += sep;
      sep = '~';
      if (forma) s += std::to_string(forma) + "*";
      for (size_t i = 0; i < v.size(); ++i)
        s += (i ? "/" : "") + std::to_string(v[i].h) + "," + std::to_string(v[i].s) + "," + std::to_string(v[i].v);
    }
  }
  return s;
}
// Lo que se guarda y lo que viaja a Python: siempre en forma canónica, sin caracteres extraños.
inline std::string Limpio(std::string_view texto) { return Escribir(Leer(texto)); }

// --- catálogo ----------------------------------------------------------------
struct Catalogo {
  std::vector<Pieza> piezas;
  std::vector<Conjunto> conjuntos;
  int revision = 0;            // cambia con las recetas o el montador: la vista guardada de antes ya no vale
};
inline void LeerNombre(const toml::table& t, std::string (&n)[kIdiomas]) {
  if (auto uno = t["nombre"].value<std::string>()) {
    for (auto& x : n) x = *uno;
  } else if (auto* a = t["nombre"].as_array()) {
    for (int i = 0; i < kIdiomas; ++i) {
      if (size_t(i) < a->size()) n[i] = (*a)[i].value_or(std::string());
      if (n[i].empty()) n[i] = n[i ? 1 : 0];  // sin traducir: inglés
    }
  }
}
inline std::vector<int> LeerInts(const toml::table& t, const char* k) {
  std::vector<int> r;
  if (auto* a = t[k].as_array())
    for (auto& x : *a)
      if (auto v = x.value<int>()) r.push_back(*v);
  return r;
}
inline std::vector<std::string> LeerTextos(const toml::table& t, const char* k) {
  std::vector<std::string> r;
  if (auto* a = t[k].as_array())
    for (auto& x : *a)
      if (auto v = x.value<std::string>()) r.push_back(*v);
  return r;
}
inline std::vector<Conjunto> LeerConjuntos(const toml::table& doc, bool propio) {
  std::vector<Conjunto> r;
  if (auto* a = doc["conjunto"].as_array())
    for (auto& x : *a)
      if (auto* t = x.as_table()) {
        Conjunto c;
        LeerNombre(*t, c.nombre);
        c.vestuario = Limpio((*t)["vestuario"].value_or(std::string()));
        c.cuerpos = LeerInts(*t, "cuerpos");
        c.propio = propio;
        if (!c.vestuario.empty() && !c.nombre[0].empty()) r.push_back(std::move(c));
      }
  return r;
}
inline toml::table Doc(const std::filesystem::path& f) {
  std::ifstream i(f, std::ios::binary);
  if (!i) return {};
  try {
    return toml::parse(i);
  } catch (const toml::parse_error&) {
    return {};
  }
}
inline Catalogo CargarCatalogo(const std::filesystem::path& ruta) {
  Catalogo c;
  const auto doc = Doc(ruta);
  c.revision = int(doc["revision"].value_or(int64_t{0}));
  if (auto* a = doc["pieza"].as_array())
    for (auto& x : *a)
      if (auto* t = x.as_table()) {
        Pieza p;
        p.id = (*t)["id"].value_or(std::string());
        p.familia = (*t)["familia"].value_or(std::string());
        const std::string zona = (*t)["zona"].value_or(std::string());
        p.zona = int(std::find(kZona, kZona + kNumZonas, zona) - kZona);
        LeerNombre(*t, p.nombre);
        p.cuerpos = LeerInts(*t, "cuerpos");
        p.canales = LeerTextos(*t, "canales");
        p.rgb = LeerTextos(*t, "rgb");
        if (p.canales.size() > size_t(kMaxCanales)) p.canales.resize(kMaxCanales);
        if (IdValido(p.id) && p.zona < kNumZonas && !p.nombre[0].empty()) c.piezas.push_back(std::move(p));
      }
  c.conjuntos = LeerConjuntos(doc, false);
  return c;
}

// --- lo que usa la pantalla (vestuario.cpp) ------------------------------------
bool Activo();  // interruptor dbz3_vestuario y catálogo con piezas
std::vector<const Pieza*> Piezas(Zona z, int cuerpo);
const Pieza* Puesta(const std::string& v, Zona z);  // nullptr = Base
void Poner(std::string& v, Zona z, const std::string& id);  // "" = Base; la misma pieza conserva sus colores
cac::Hsv Color(const std::string& v, Zona z, int canal, int forma);  // forma 0 = base; hereda
void PonerColor(std::string& v, Zona z, int canal, int forma, cac::Hsv c);
std::vector<Conjunto> Conjuntos(int cuerpo);  // los del juego y luego los del jugador
bool Disponible(int cuerpo);
int Revision();
bool GuardarConjunto(const std::string& nombre, const std::string& v);
bool RenombrarConjunto(int propio, const std::string& nombre);
bool BorrarConjunto(int propio);  // índice entre los del jugador

}  // namespace dbz3::vestuario
