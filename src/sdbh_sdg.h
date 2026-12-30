#pragma once
// SDG1, little endian, generado por awo_tools/sdbh_sdg.py: los efectos de una definitiva de Heroes ya simulados, tic a tic.
// Espacio de la escena: ejes y base del atacante, rival nominal en z=30. Sin rutas internas ni punteros guest.
#include <cstdint>
#include <istream>
#include <vector>

namespace dbz3::sdbh {
struct CapaEscena {
  struct Textura { uint32_t w, h; bool repite; std::vector<uint8_t> rgba; };
  struct Tic { uint8_t oscuro, velo[4], tinte[2][4], _[3]; uint32_t lote, lotes; };
  struct Lote { uint32_t v0, nv, i0, ni; uint16_t tex; uint8_t suma, _; };
  struct Vertice { int16_t p[3]; uint8_t peso, _; int16_t u, v; uint8_t c[4]; };
  static_assert(sizeof(Tic)==24 && sizeof(Lote)==20 && sizeof(Vertice)==16);
  float escala=0;
  std::vector<Textura> texturas;
  std::vector<Tic> tics;
  std::vector<Lote> lotes;
  std::vector<Vertice> vertices;
  std::vector<uint16_t> indices;

  bool Leer(std::istream& archivo) {
    size_t libre=32*1024*1024;
    auto leer=[&](void* p, size_t n) {
      if (n>libre) return false;
      libre-=n;
      return !n || bool(archivo.read(static_cast<char*>(p),std::streamsize(n)));
    };
    uint32_t h[6];
    if (!leer(h,sizeof h) || !leer(&escala,4) || h[0]!=0x31474453 || !h[1] || h[1]>4096 || h[2]>256 || h[3]>65536 ||
        h[4]>(1u<<21) || h[5]>(1u<<23) || !(escala>0 && escala<1)) return false;
    texturas.resize(h[2]);
    for (auto& t : texturas) {
      struct { uint16_t w, h; uint8_t repite, _[3]; } c;
      if (!leer(&c,8) || !c.w || !c.h || c.w>1024 || c.h>1024) return false;
      t.w=c.w; t.h=c.h; t.repite=c.repite!=0;
      t.rgba.resize(size_t(t.w)*t.h*4);
      if (!leer(t.rgba.data(),t.rgba.size())) return false;
    }
    auto tabla=[&](auto& v, size_t n) { v.resize(n); return leer(v.data(),n*sizeof(v[0])); };
    if (!tabla(tics,h[1]) || !tabla(lotes,h[3]) || !tabla(vertices,h[4]) || !tabla(indices,h[5]) ||
        archivo.peek()!=std::char_traits<char>::eof()) return false;
    for (const auto& t : tics) if (t.lote>h[3] || t.lotes>h[3]-t.lote) return false;
    for (const auto& l : lotes) {
      if (l.v0>h[4] || l.nv>h[4]-l.v0 || l.i0>h[5] || l.ni>h[5]-l.i0 || l.ni%3 || l.tex>=h[2]) return false;
      for (uint32_t j=0;j<l.ni;++j) if (indices[l.i0+j]>=l.nv) return false;
    }
    return true;
  }
};
} // namespace dbz3::sdbh
