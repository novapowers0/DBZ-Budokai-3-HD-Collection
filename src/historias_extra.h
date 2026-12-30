// historias_extra.bin: bloques DU (4624 B) de las casillas de mods, que el juego no guarda.
// DBZ3DU1 = [casilla u32 BE][bloque] (dos mods en la misma casilla se pisan).
// DBZ3DU2 = [largo u8][id del mod][casilla u32 BE][bloque]; id vacio = venia de un DU1 sin dueño.
#pragma once
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace dbz3::historias {
constexpr size_t kBloque = 4624;
using Clave = std::pair<uint32_t, std::string>;   // (casilla, id del mod)
using Mapa = std::map<Clave, std::vector<char>>;

// Lee DU1 o DU2. version = 0 si no hay archivo o no se reconoce. Un registro cortado se descarta.
// Al actualizar, distinguir EOF entre registros de una lectura incompleta. Al cargar
// seguimos devolviendo los bloques enteros incluso si el último está cortado.
inline Mapa Leer(const std::filesystem::path& ruta, int* version = nullptr, bool* completo = nullptr) {
  Mapa m;
  std::ifstream in(ruta, std::ios::binary);
  char magic[8] = {};
  const int v = !in.read(magic, 8) ? 0 : !std::memcmp(magic, "DBZ3DU1", 8) ? 1 : !std::memcmp(magic, "DBZ3DU2", 8) ? 2 : 0;
  if (version) *version = v;
  if (completo) *completo = false;
  bool duplicado = false;
  while (v) {
    if (completo && in.peek() == std::char_traits<char>::eof()) {
      *completo = in.eof() && !in.bad() && !duplicado;
      break;
    }
    std::string id;
    if (v == 2) {
      const int n = in.get();
      if (n < 0) break;
      id.resize(size_t(n));
      if (n && !in.read(id.data(), n)) break;
    }
    unsigned char b[4];
    std::vector<char> blk(kBloque);
    if (!in.read(reinterpret_cast<char*>(b), 4) || !in.read(blk.data(), kBloque)) break;
    const uint32_t casilla = uint32_t(b[0]) << 24 | uint32_t(b[1]) << 16 | uint32_t(b[2]) << 8 | b[3];
    if (!m.insert_or_assign(Clave{casilla, std::move(id)}, std::move(blk)).second) duplicado = true;
  }
  return m;
}

// Nunca sustituir una copia anterior. Una .bak ya existente solo sirve si
// corresponde al DU1 actual (puede ser de otro perfil o de una migración previa).
inline bool RespaldarDU1(const std::filesystem::path& ruta, const Mapa& original) {
  auto bak = ruta;
  bak += ".du1.bak";
  std::error_code ec;
  std::filesystem::copy_file(ruta, bak, std::filesystem::copy_options::skip_existing, ec);
  if (ec || !std::filesystem::is_regular_file(bak, ec)) return false;
  int version = 0;
  bool completo = false;
  const auto copia = Leer(bak, &version, &completo);
  return completo && version == 1 && copia == original;
}

inline bool Escribir(const std::filesystem::path& ruta, const Mapa& m, int version) {
  std::ofstream out(ruta, std::ios::binary | std::ios::trunc);
  out.write(version == 2 ? "DBZ3DU2" : "DBZ3DU1", 8);
  for (const auto& [clave, blk] : m) {
    const auto& [casilla, id] = clave;
    if (version == 2) {
      out.put(char(id.size() > 255 ? 255 : id.size()));
      out.write(id.data(), std::streamsize(id.size() > 255 ? 255 : id.size()));
    }
    const char b[4] = {char(casilla >> 24), char(casilla >> 16), char(casilla >> 8), char(casilla)};
    out.write(b, 4);
    out.write(blk.data(), kBloque);
  }
  out.close();
  return bool(out);
}

// El bloque de (casilla, mod); si no lo hay, el heredado de un DU1 (id vacio). nullptr = sin avance.
inline const std::vector<char>* Buscar(const Mapa& m, uint32_t casilla, const std::string& id) {
  auto it = m.find({casilla, id});
  if (it == m.end()) it = m.find({casilla, std::string()});
  return it == m.end() ? nullptr : &it->second;
}

// Guarda el bloque de (casilla, mod); el heredado de esa casilla queda convertido (se quita).
inline void Poner(Mapa& m, uint32_t casilla, const std::string& id, const char* bloque) {
  if (!id.empty()) m.erase({casilla, std::string()});
  m[{casilla, id}].assign(bloque, bloque + kBloque);
}
}  // namespace dbz3::historias
