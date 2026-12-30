// Barras de ki por personaje: reglas puras (sin guest ni ImGui) para el juego, el lanzador y la prueba.
// Texto de dbz3_ki_barras_personajes: "clave=max[/base];..."  clave = ID (nativo o logico) o nombre exacto de un mod;
// max 0 = el general (o el del juego); base ausente = la de la forma.
#pragma once

#include <algorithm>
#include <charconv>
#include <string>
#include <string_view>
#include <vector>

namespace dbz3::ki_barras {

// Tope del juego: la CFG nativa pone rec+48 = 7000 (1 barra = 1000) y ninguna forma pide mas de 7.
inline constexpr int kTope = 7;
inline constexpr int kEntrada = 10;   // 8..10 escritos a mano se aceptan y se recortan a kTope

struct Ajuste {
  std::string clave;
  int max = 0;     // 0 = sin tope propio
  int base = -1;   // -1 = la de la forma
};
struct Barras {
  int max = 0;     // 0 = no tocar el tope
  int base = -1;   // -1 = no tocar la base
};

inline int Tope(int v) { return v <= 0 ? 0 : std::min(v, kTope); }

inline std::string_view Recorta(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
  return s;
}

inline bool Numero(std::string_view s, int& v) {
  const auto r = std::from_chars(s.data(), s.data() + s.size(), v);
  return !s.empty() && r.ec == std::errc() && r.ptr == s.data() + s.size();
}

// Las entradas mal escritas o fuera de 0..10 se ignoran; si una clave se repite gana la ultima.
inline std::vector<Ajuste> Lee(std::string_view texto) {
  std::vector<Ajuste> lista;
  while (!texto.empty()) {
    const size_t fin = texto.find(';');
    const std::string_view entrada = texto.substr(0, fin);
    texto = fin == std::string_view::npos ? std::string_view() : texto.substr(fin + 1);
    const size_t igual = entrada.find('=');
    if (igual == std::string_view::npos) continue;
    Ajuste a;
    a.clave = Recorta(entrada.substr(0, igual));
    const std::string_view valor = entrada.substr(igual + 1);
    const size_t barra = valor.find('/');
    const std::string_view max = Recorta(valor.substr(0, barra));
    int n = 0;
    if (a.clave.empty() || !Numero(max, n) || n < 0 || n > kEntrada) continue;
    a.max = Tope(n);
    if (barra != std::string_view::npos) {
      if (!Numero(Recorta(valor.substr(barra + 1)), n) || n < 0 || n > kEntrada) continue;
      a.base = std::min(n, a.max ? a.max : kTope);
    }
    std::erase_if(lista, [&](const Ajuste& o) { return o.clave == a.clave; });
    lista.push_back(std::move(a));
  }
  return lista;
}

inline std::string Escribe(const std::vector<Ajuste>& lista) {
  std::string texto;
  for (const Ajuste& a : lista) {
    if (!texto.empty()) texto += ';';
    texto += a.clave + '=' + std::to_string(Tope(a.max));
    if (a.base >= 0) texto += '/' + std::to_string(std::min(a.base, a.max ? Tope(a.max) : kTope));
  }
  return texto;
}

// Primero la entrada con el numero del luchador; si no hay, la de su nombre de mod (`es_nombre`).
template <class EsNombre>
Barras Resuelve(int general, const std::vector<Ajuste>& lista, int numero, EsNombre&& es_nombre) {
  const Ajuste* propio = nullptr;
  int n = 0;
  for (const Ajuste& a : lista)
    if (Numero(a.clave, n) && n == numero) propio = &a;
  for (const Ajuste& a : lista)
    if (!propio && !Numero(a.clave, n) && es_nombre(a.clave)) propio = &a;
  Barras b;
  b.max = Tope(propio && propio->max ? propio->max : general);
  b.base = propio ? propio->base : -1;
  if (b.max) b.base = std::min(b.base, b.max);
  return b;
}

// Solo sin conexion y en los modos locales que ya usa «Fusiones solo ki» (1-3, o 5 con un combate del HUB).
inline bool Local(int modo, bool combate_del_hub, bool sin_red) {
  return sin_red && ((modo >= 1 && modo <= 3) || (modo == 5 && combate_del_hub));
}

}  // namespace dbz3::ki_barras
