// CAC100: interfaz entre la ficha, los archivos validados por el montador y el selector.
#pragma once
#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace dbz3::heroe::cac100 {
struct Entrada {
  std::string id, nombre, sello;
  int cuerpo = -1, traje = -1;
};
struct Sesion {
  int raza, cuerpo, traje, estilo, moveset, deseos;
  bool abierto, cerrado;
  std::string nombre;
};
Sesion Capturar();
void Restaurar(const Sesion& s);
std::vector<Entrada> Plantillas();
bool Disponible(const std::string& hex, int id, int traje);

inline constexpr bool Id(std::string_view s) {
  return !s.empty() && s.size() <= 96 && s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == s.npos;
}
inline constexpr std::string_view digitos = "0123456789abcdef";
inline std::string Codigo(const std::string& id) {
  if (!Id(id)) return {};
  std::string hex;
  for (unsigned char c : "{\"id\":\"" + id + "\",\"ajustes\":{}}") {
    hex += digitos[c >> 4];
    hex += digitos[c & 15];
  }
  return hex;
}

// Los ficheros ya los valida Python. Leer únicamente escalares del nivel superior:
// no confundir id/cuerpo/aprobada anidados en piezas o destinos con los de la receta.
using Campos = std::map<std::string_view, std::string_view>;
inline Campos Cabecera(std::string_view s) {
  Campos campos;
  auto blanco = [&] { s.remove_prefix(std::min(s.size(), s.find_first_not_of(" \t\r\n"))); };
  auto comer = [&](char c) {
    blanco();
    if (s.empty() || s.front() != c) return false;
    s.remove_prefix(1);
    return true;
  };
  if (!comer('{')) return {};
  do {
    if (!comer('"')) return {};
    auto n = s.find_first_of("\"\\");
    if (n == s.npos || s[n] != '"') return {};
    auto key = s.substr(0, n);
    s.remove_prefix(n + 1);
    if (!comer(':')) return {};
    blanco();
    bool cadena = false;
    std::string cierres;
    for (n = 0; n < s.size(); ++n) {
      const char c = s[n];
      if (cadena && c == '\\') { ++n; continue; }
      if (c == '"') cadena = !cadena;
      if (cadena) continue;
      if (cierres.empty() && (c == ',' || c == '}')) break;
      if (c == '[' || c == '{') cierres += c == '[' ? ']' : '}';
      if (c == ']' || c == '}') {
        if (cierres.empty() || cierres.back() != c) return {};
        cierres.pop_back();
      }
      if (cierres.size() > 32) return {};
    }
    if (!n || n >= s.size()) return {};
    auto value = s.substr(0, n);
    if (!campos.emplace(key, value.substr(0, value.find_last_not_of(" \t\r\n") + 1)).second) return {};
    s.remove_prefix(n);
  } while (comer(','));
  if (!comer('}')) return {};
  blanco();
  return s.empty() ? campos : Campos{};
}
inline std::string Texto(std::string_view v) {
  if (v.size() < 2 || v.front() != '"' || v.back() != '"') return {};
  const auto t = v.substr(1, v.size() - 2);
  if (t.find_first_of("\"\\") != t.npos || std::any_of(t.begin(), t.end(), [](unsigned char c) { return c < 32; })) return {};
  return std::string(t);
}
inline int Entero(std::string_view v) {
  if (v.empty()) return -1;
  int i = -1;
  const auto [p, ec] = std::from_chars(v.data(), v.data() + v.size(), i);
  return ec == std::errc{} && p == v.data() + v.size() ? i : -1;
}
inline std::string IdFicha(std::string_view hex) {
  if (hex.empty() || hex.size() > 8192 || (hex.size() & 1) || hex.find_first_not_of(digitos) != hex.npos) return {};
  std::string json;
  for (size_t i = 0; i < hex.size(); i += 2)
    json += char(digitos.find(hex[i]) * 16 + digitos.find(hex[i+1]));
  auto campos = Cabecera(json);
  auto id = Texto(campos["id"]);
  return Id(id) ? id : std::string{};
}
inline Entrada Leer(const std::filesystem::path& dir, const std::string& id) {
  if (!Id(id)) return {};
  std::error_code ec;
  const auto path = dir / (id + ".json"), ok = dir / (id + ".ok");
  const auto size = std::filesystem::file_size(path, ec);
  if (ec || size > 512 * 1024 || std::filesystem::file_size(ok, ec) > 1024 || ec) return {};
  const auto stamp = std::filesystem::last_write_time(ok, ec);
  if (ec || std::filesystem::last_write_time(path, ec) > stamp || ec) return {};
  std::string text(size, '\0'), sello;
  if (!std::ifstream(path, std::ios::binary).read(text.data(), size)) return {};
  std::ifstream validado(ok);
  if (!std::getline(validado, sello) || sello.size() != 64 || sello.find_first_not_of(digitos) != sello.npos) return {};
  auto c = Cabecera(text);
  if (c["version"] != "1" || c["aprobada"] != "true" || Texto(c["id"]) != id) return {};
  const int cuerpo = Entero(c["cuerpo"]), traje = Entero(c["traje"]);
  if (cuerpo < 0 || traje < 0) return {};
  auto nombre = Texto(c["nombre"]);
  if (nombre.empty()) nombre = Texto(c["name"]);
  if (nombre.empty() || nombre.size() > 100) {
    nombre = id;
    std::replace(nombre.begin(), nombre.end(), '_', ' ');
  }
  return {id, nombre, sello, cuerpo, traje};
}

// Las columnas inexistentes en la última fila se saltan, sin desplazar el cursor a la columna vecina.
inline constexpr int Mover(int actual, int n, int columnas, int dx, int dy) {
  if (n <= 1) return 0;
  if (!dy) return (actual + dx + n) % n;
  const int col = actual % columnas;
  const int filas = 1 + (n - 1 - col) / columnas;
  return col + ((actual / columnas + dy + filas) % filas) * columnas;
}
} // namespace dbz3::heroe::cac100
