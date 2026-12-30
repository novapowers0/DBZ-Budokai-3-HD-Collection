#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <utility>

// Datos opacos del guest, en orden big endian. Misma disposicion que el bloque
// compacto de 38 filas en sub_821D2BD8. Nunca serializar estructuras del host.
namespace dbz3::ficha98 {
namespace fs = std::filesystem;
using Fila = std::array<uint8_t, 12>;
using Tabla = std::map<std::string, Fila>;
using Partida = std::array<uint8_t, 36>;  // creacion, ultima escritura y contador
constexpr size_t maxBytes = 4 * 1024 * 1024;
inline bool Valida(const Fila& r) {
  return r[0] <= 99 && std::all_of(r.begin()+1, r.begin()+8, [](uint8_t v){return v <= 21;});
}
inline Fila LeerDU(const uint8_t* b) {
  Fila r{};
  std::memcpy(r.data(), b+4583, 8);
  std::memcpy(r.data()+8, b+4608, 4);
  return r;
}
inline void PonerDU(uint8_t* b, const Fila& r) {
  std::memcpy(b+4583, r.data(), 8);
  std::memcpy(b+4608, r.data()+8, 4);
}
inline std::string Hex(const Partida& p) {
  constexpr char abc[] = "0123456789abcdef";
  std::string s;
  for (auto v : p) { s += abc[v >> 4]; s += abc[v & 15]; }
  return s;
}
inline bool Identificada(const Partida& p) {
  return std::any_of(p.begin(), p.begin()+16, [](uint8_t v){return v != 0;});
}
inline uint32_t Control(const std::string& s) {
  uint32_t v = 0xffffffffu;
  for (uint8_t c : s) {
    v ^= c;
    for (int i=0; i<8; ++i) v = (v >> 1) ^ ((v & 1) ? 0xedb88320u : 0u);
  }
  return ~v;
}
inline void U32(std::string& s, uint32_t v) {
  for (int i=24; i>=0; i-=8) s.push_back(char(v >> i));
}
inline uint32_t Numero(const std::string& s, size_t i) {
  uint32_t v = 0;
  for (int n=0; n<4; ++n) v = (v<<8) | uint8_t(s[i+n]);
  return v;
}
inline std::string Serializar(const Partida& p, const Tabla& t) {
  if (!Identificada(p) || t.size()>65535) return {};
  std::string s = "FZ01";
  s.append(reinterpret_cast<const char*>(p.data()),p.size());
  U32(s,uint32_t(t.size()));
  for (const auto& [id,r] : t) {
    if (id.empty() || id.size()>1024 || !Valida(r)) return {};
    U32(s,uint32_t(id.size()));
    s += id;
    s.append(reinterpret_cast<const char*>(r.data()),r.size());
    if (s.size()>maxBytes-4) return {};
  }
  U32(s,Control(s));
  return s;
}
inline bool Decodificar(std::string s, const Partida& p, Tabla& t) {
  if (s.size()<48 || s.size()>maxBytes || s.compare(0,4,"FZ01") ||
      std::memcmp(s.data()+4,p.data(),p.size()) || !Identificada(p)) return false;
  const auto crc = Numero(s,s.size()-4);
  s.resize(s.size()-4);
  if (Control(s)!=crc) return false;
  const auto n = Numero(s,40);
  if (n>65535) return false;
  Tabla tmp;
  size_t at=44;
  for (uint32_t i=0; i<n; ++i) {
    if (at+4>s.size()) return false;
    const auto len=Numero(s,at);
    at+=4;
    Fila r{};
    if (!len || len>1024 || at+len+r.size()>s.size()) return false;
    std::memcpy(r.data(),s.data()+at+len,r.size());
    if (!Valida(r) || !tmp.emplace(s.substr(at,len),r).second) return false;
    at+=len+r.size();
  }
  if (at!=s.size()) return false;
  t.swap(tmp);
  return true;
}
enum class Estado { Vacio, Bien, Recuperado, Danado };
struct Archivo {
  fs::path ruta;
  Partida partida;
  fs::path Con(const char* ext) const { auto p=ruta; p+=ext; return p; }
  bool Leer(const fs::path& path, Tabla& t) const {
    std::error_code ec;
    auto n=fs::file_size(path,ec);
    if (ec || n<48 || n>maxBytes) return false;
    std::string s(size_t(n),'\0');
    std::ifstream in(path,std::ios::binary);
    return in.read(s.data(),std::streamsize(n)) && in.peek()==std::char_traits<char>::eof() &&
           Decodificar(std::move(s),partida,t);
  }
  Estado Abrir(Tabla& t) const {
    if (Leer(ruta,t)) return Estado::Bien;
    if (Leer(Con(".bak"),t)) return Estado::Recuperado;
    std::error_code ec;
    if (fs::exists(ruta,ec) || ec || fs::exists(Con(".bak"),ec) || ec) return Estado::Danado;
    t.clear();
    return Estado::Vacio;
  }
  // Escribir, cerrar, releer y solo entonces sustituir, en el mismo volumen.
  // El juego tiene un unico escritor. Nunca rotar un original ilegible encima del respaldo.
  bool Reemplazar(const fs::path& dst, const Tabla& t) const {
    auto tmp=dst;
    tmp+=".tmp";
    const auto bytes=Serializar(partida,t);
    if (bytes.empty()) return false;
    std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
    out.write(bytes.data(),std::streamsize(bytes.size()));
    out.flush();
    out.close();
    Tabla verifica;
    if (!out || !Leer(tmp,verifica) || verifica!=t) return false;
    std::error_code ec;
    fs::rename(tmp,dst,ec);
    return !ec;
  }
  bool Guardar(const Tabla& t) const {
    if (Serializar(partida,t).empty()) return false;
    std::error_code ec;
    fs::create_directories(ruta.parent_path(),ec);
    if (ec) return false;
    Tabla anterior;
    auto est=Abrir(anterior);
    if (est==Estado::Danado) return false;
    if (est==Estado::Bien && anterior==t) return true;
    if (est!=Estado::Recuperado && !Reemplazar(Con(".bak"),est==Estado::Vacio?t:anterior)) return false;
    return Reemplazar(ruta,t);
  }
};
inline Archivo ArchivoDe(const fs::path& root, const Partida& p) {
  return {root/"fichas_z"/(Hex(p)+".bin"),p};
}
} // namespace dbz3::ficha98
