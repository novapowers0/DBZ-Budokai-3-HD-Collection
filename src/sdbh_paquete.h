#pragma once
// SDB1, little endian, generado por awo_tools/sdbh_escena.py. Sin rutas internas ni punteros guest.
#include <cmath>
#include <cstdint>
#include <istream>
#include <vector>

namespace dbz3::sdbh {
struct Imagen { uint32_t w, h; std::vector<uint8_t> rgba; };
struct Codigo { uint32_t codigo, pista, inicio, duracion, reloj; };
struct Efecto {
  uint32_t pista, inicio, fin, clase, imagen, color, vida;
  float escala;
};
struct Sonido { uint32_t pista, inicio, pcm; };
struct Plano { uint32_t cuadro; float ojo[3], objetivo[3], giro, fov; };
static_assert(sizeof(Codigo)==20 && sizeof(Efecto)==32 && sizeof(Sonido)==12 && sizeof(Plano)==36);

struct Paquete {
  std::vector<Imagen> imagenes;
  std::vector<std::vector<int16_t>> pcm;
  std::vector<Codigo> codigos;
  std::vector<Efecto> efectos;
  std::vector<Sonido> sonidos;
  std::vector<Plano> planos;

  bool Leer(std::istream& archivo) {
    size_t libre = 32 * 1024 * 1024;
    auto leer = [&](void* p, size_t n) {
      if (n > libre) return false;
      libre -= n;
      return !n || bool(archivo.read(static_cast<char*>(p), std::streamsize(n)));
    };
    uint32_t h[7];
    if (!leer(h, sizeof h) || h[0]!=0x31424453 || h[1]>256 || h[2]>128 || h[3]>256 ||
        h[4]>4096 || h[5]>512 || h[6]>10000) return false;
    imagenes.resize(h[1]);
    for (auto& im : imagenes) {
      if (!leer(&im.w,4) || !leer(&im.h,4) || !im.w || !im.h || im.w>256 || im.h>256) return false;
      im.rgba.resize(im.w*im.h*4);
      if (!leer(im.rgba.data(),im.rgba.size())) return false;
    }
    pcm.resize(h[2]);
    for (auto& onda : pcm) {
      uint32_t n;
      if (!leer(&n,4) || !n || n>480000) return false;
      onda.resize(n);
      if (!leer(onda.data(),n*2)) return false;
    }
    auto tabla = [&](auto& v, size_t n) {
      v.resize(n);
      return leer(v.data(), n*sizeof(v[0]));
    };
    if (!tabla(codigos,h[3]) || !tabla(efectos,h[4]) || !tabla(sonidos,h[5]) || !tabla(planos,h[6]) ||
        archivo.peek()!=std::char_traits<char>::eof()) return false;
    for (auto& t : codigos)
      if (!t.codigo || t.codigo>4095 || t.pista>2 || !t.reloj || t.reloj>10000 ||
          t.inicio>=t.duracion || t.duracion>65535) return false;
    for (auto& e : efectos)
      if (e.pista>10 || e.inicio>e.fin || e.fin>10000 || e.clase>3 || e.imagen>=imagenes.size() ||
          !e.vida || e.vida>300 || !(e.escala>0 && e.escala<=2)) return false;
    for (auto& s : sonidos) if (s.pista>2 || s.inicio>10000 || s.pcm>=pcm.size()) return false;
    for (auto& p : planos) {
      if (p.cuadro>10000 || !std::isfinite(p.giro) || !std::isfinite(p.fov)) return false;
      for (int j=0;j<3;++j) if (!(std::abs(p.ojo[j])<1000 && std::abs(p.objetivo[j])<1000)) return false;
    }
    return true;
  }
};
} // namespace dbz3::sdbh
