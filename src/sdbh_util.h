#pragma once
// Piezas de sdbh.inl que se prueban sin el juego (tools/test_escenas_biblioteca.py).
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

namespace dbz3::sdbh {

// Palabras del juego cambiadas solo mientras se dibuja. Devolver() repone las suyas antes de que las lea la lógica.
template <uint32_t N, uint32_t (*Sitio)(uint32_t)> struct Prestado {
  uint32_t x=0, antes[N]{}, puesto[N]{};
  static uint32_t Fila(uint32_t j) { return Sitio(j); }
  template <class Lee, class Pon> void Devolver(Lee lee, Pon pon) {
    if (!x) return;
    bool mio=true;   // si el juego ya los rehizo, valen los suyos
    for (uint32_t j=0;j<N;++j) mio=mio && lee(x+Fila(j))==puesto[j];
    if (mio) for (uint32_t j=0;j<N;++j) pon(x+Fila(j),antes[j]);
    x=0;
  }
  template <class Lee, class Pon> void Aplicar(uint32_t base, const uint32_t (&nuevo)[N], Lee lee, Pon pon) {
    Devolver(lee,pon);
    x=base;
    for (uint32_t j=0;j<N;++j) {
      antes[j]=lee(x+Fila(j));
      pon(x+Fila(j),puesto[j]=nuevo[j]);
    }
  }
};
constexpr uint32_t SitioMatriz(uint32_t j) { return j/3*16+j%3*4; }
constexpr uint32_t SitioOscuro(uint32_t j) { return 35176+4*j; }
using Giro=Prestado<12,SitioMatriz>;    // filas de giro y posición de un luchador
using Oscuro=Prestado<3,SitioOscuro>;   // del gestor: color, cuánto y fundido con que el modo hiper apaga el escenario

// Un avatar del editor y los personajes de otros formatos también ocupan casillas.
// Comprobar solo mods activos. La biblioteca registra el nombre de la ficha en la primera
// columna, así que para el aviso no hace falta abrir rutas externas ni releer el índice por mod.
template <class Lista>
bool EsperaEscenas(const std::filesystem::path& mods, const Lista& lista) {
  bool tiene_reparto = false;
  std::error_code ec;
  for (const auto& m : lista) {
    if (!m.enabled) continue;
    if (m.name == "_roster") tiene_reparto = true;
    if (std::filesystem::is_regular_file(mods / std::filesystem::u8path(m.name) / "moveset" / "heroes.sdb", ec))
      return true;
  }
  if (!tiene_reparto) return false;
  std::ifstream in(mods / "_roster" / "escenas_biblioteca.txt", std::ios::binary);
  for (std::string linea; std::getline(in, linea);) {
    const auto tab = linea.find('\t');
    if (!tab || tab == std::string::npos || tab+1 == linea.size()) continue;
    for (const auto& m : lista)
      if (m.enabled && linea.compare(0, tab, m.name) == 0) return true;
  }
  return false;
}

// Carpeta con los datos de Heroes de un mod: la suya o, si en mods/ solo está la ficha, la de la biblioteca local.
// roster_build.py deja esas rutas en _roster/escenas_biblioteca.txt: carpeta, tabulador, ruta absoluta.
inline std::filesystem::path CarpetaEscena(const std::filesystem::path& mods, const std::string& carpeta) {
  const auto propia=mods/std::filesystem::u8path(carpeta);
  std::error_code ec;
  if (std::filesystem::exists(propia/"moveset"/"heroes.sdb",ec)) return propia;
  std::ifstream in(mods/"_roster"/"escenas_biblioteca.txt",std::ios::binary);
  for (std::string l; std::getline(in,l);) {
    const auto t=l.find('\t');
    if (t==std::string::npos || l.compare(0,t,carpeta)) continue;
    const auto ruta=std::filesystem::u8path(l.substr(t+1));
    if (ruta.is_absolute() && ruta.filename()==std::filesystem::u8path(carpeta)) return ruta;
  }
  return propia;
}

} // namespace dbz3::sdbh
