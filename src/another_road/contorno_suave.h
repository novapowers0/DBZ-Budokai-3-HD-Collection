// Pinta una figura de ps2::Escena con la silueta suavizada. La lista de ImGui va sin multimuestreo: el contorno negro y el
// cuerpo salían dentados. Cada borde de silueta (arista que solo tiene un triángulo) lleva una franja de 1 px que se
// desvanece, emitida justo detrás de su triángulo para respetar el orden de pintor (un brazo suaviza sobre el torso).
#pragma once
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <vector>
#include <imgui.h>
#include <imgui_internal.h>
#include "../ps2_modelo.h"

namespace dbz3::another_road::contorno {
// Tabla abierta que se vacía cambiando de vuelta: sin reservar memoria ni borrar por figura.
template <class K, class V>
struct Tabla {
  struct Hueco { K k; uint32_t vuelta; V v; };
  std::vector<Hueco> h;
  uint32_t vuelta = 0;
  void Empezar(size_t n) {
    size_t t = 1024;
    while (t < n * 2) t *= 2;
    if (h.size() < t) h.assign(t, {}), vuelta = 0;
    if (!++vuelta) h.assign(h.size(), {}), vuelta = 1;
  }
  V& operator[](K k) { return h[Sitio(k)].v; }
  // El hueco no se mueve hasta el siguiente Empezar: quien lo guarde se ahorra volver a buscar.
  uint32_t Sitio(K k) {
    size_t i = size_t((uint64_t(k) * 0x9E3779B97F4A7C15ull) >> 32) & (h.size() - 1);
    while (h[i].vuelta == vuelta && h[i].k != k) i = (i + 1) & (h.size() - 1);
    if (h[i].vuelta != vuelta) h[i] = {k, vuelta, V{}};
    return uint32_t(i);
  }
};

// Vértice en octavos de píxel (une los cortes de la rampa) y capa: 1 = contorno negro, 0 = cuerpo.
inline uint32_t Clave(ImVec2 p, uint32_t capa) {
  auto q = [](float v, float lim) { return uint32_t(std::clamp(v * 8.f + 4096.5f, 0.f, lim)); };
  return q(p.x, 65535.f) << 16 | q(p.y, 32767.f) << 1 | capa;
}
inline uint64_t Arista(uint32_t a, uint32_t b) { return uint64_t(std::min(a, b)) << 32 | std::max(a, b); }

inline void Pintar(ps2::Escena& escena, ImDrawList* dl) {
  static ImDrawList crudo(nullptr);   // hilo de dibujo
  crudo._Data = ImGui::GetDrawListSharedData();
  crudo._ResetForNewFrame();
  crudo.Flags = ImDrawListFlags_AllowVtxOffset;
  crudo.PushClipRect(dl->GetClipRectMin(), dl->GetClipRectMax());
  escena.Pintar(&crudo);
  struct Cara { const ImDrawVert* v[3]; uint32_t k[3], arista[3]; int8_t capa; uint8_t silueta; };   // capa -1: de espaldas, sin franja; silueta: un bit por arista
  static std::vector<Cara> caras;
  static Tabla<uint64_t, uint32_t> aristas;
  static Tabla<uint32_t, ImVec2> normales;
  caras.clear();
  const size_t nt = size_t(crudo.IdxBuffer.Size) / 3;
  aristas.Empezar(nt * 3 / 2);   // cada arista interior es de dos triángulos
  bool mezcla = false;
  for (const auto& c : crudo.CmdBuffer) {
    mezcla |= c.UserCallback != nullptr;
    if (c.UserCallback) continue;
    const ImDrawVert* vtx = crudo.VtxBuffer.Data + c.VtxOffset;
    const ImDrawIdx* idx = crudo.IdxBuffer.Data + c.IdxOffset;
    for (unsigned i = 0; i < c.ElemCount; i += 3) {
      Cara f;
      f.silueta = 0;
      for (int j = 0; j < 3; ++j) f.v[j] = vtx + idx[i + j];
      const ImVec2 a = f.v[0]->pos, b = f.v[1]->pos, q = f.v[2]->pos;
      const float area = (b.x - a.x) * (q.y - a.y) - (b.y - a.y) * (q.x - a.x);
      const bool negro = f.v[0]->col == IM_COL32_BLACK && f.v[0]->uv.x == .5f && f.v[1]->uv.x == .5f && f.v[2]->uv.x == .5f;
      const bool opaca = (f.v[0]->col >> 24) == 255;
      f.capa = negro ? 1 : area < 0 && opaca ? 0 : -1;
      if (f.capa >= 0) {
        for (int j = 0; j < 3; ++j) f.k[j] = Clave(f.v[j]->pos, uint32_t(f.capa));
        for (int j = 0; j < 3; ++j)
          if (f.k[j] != f.k[(j + 1) % 3])
            ++aristas.h[f.arista[j] = aristas.Sitio(Arista(f.k[j], f.k[(j + 1) % 3]))].v;
      }
      caras.push_back(f);
    }
  }
  // Normal hacia fuera de cada arista de silueta; sumada por vértice para que las franjas vecinas casen en las esquinas.
  auto fuera = [](const Cara& f, int j) {
    const ImVec2 a = f.v[j]->pos, b = f.v[(j + 1) % 3]->pos, q = f.v[(j + 2) % 3]->pos;
    ImVec2 n{b.y - a.y, a.x - b.x};
    const float l = std::sqrt(n.x * n.x + n.y * n.y);
    const float s = l < 1e-4f ? 0.f : (n.x * (q.x - a.x) + n.y * (q.y - a.y) > 0 ? -1.f : 1.f) / l;
    return ImVec2(n.x * s, n.y * s);
  };
  size_t franjas = 0;
  for (auto& f : caras)
    for (int j = 0; f.capa >= 0 && j < 3; ++j) {
      if (f.k[j] != f.k[(j + 1) % 3] && aristas.h[f.arista[j]].v == 1) f.silueta |= uint8_t(1 << j), ++franjas;
    }
  normales.Empezar(franjas * 2);
  for (const auto& f : caras)
    for (int j = 0; f.silueta && j < 3; ++j)
      if (f.silueta >> j & 1) {
        const ImVec2 n = fuera(f, j);
        for (int e : {j, (j + 1) % 3}) { auto& s = normales[f.k[e]]; s.x += n.x, s.y += n.y; }
      }
  // Sin sitio en una lista de 16 bits, o con mezclas especiales: el dibujo de siempre.
  const size_t nv = caras.size() * 3 + franjas * 4;
  if (mezcla || (!(dl->Flags & ImDrawListFlags_AllowVtxOffset) && dl->_VtxCurrentIdx + nv > 65535)) {
    const auto flags = dl->Flags;
    dl->Flags &= ~ImDrawListFlags_AntiAliasedFill;
    escena.Pintar(dl);
    dl->Flags = flags;
    return;
  }
  size_t it = 0;
  for (const auto& c : crudo.CmdBuffer) {
    if (!c.ElemCount) continue;
    dl->PushTextureID(c.GetTexID());
    int hueco = 0;   // reservar por tramos: una reserva por triángulo costaba más que el resto
    for (const size_t fin = it + c.ElemCount / 3; it < fin; ++it) {
      const Cara& f = caras[it];
      if (!hueco) {
        hueco = int(std::min<size_t>(fin - it, 512));
        int s = 0;
        for (int i = 0; i < hueco; ++i) s += std::popcount(caras[it + i].silueta);
        dl->PrimReserve(hueco * 3 + s * 6, hueco * 3 + s * 4);
      }
      --hueco;
      for (const auto* v : f.v) dl->PrimVtx(v->pos, v->uv, v->col);
      for (int j = 0; f.silueta && j < 3; ++j) {
        if (!(f.silueta >> j & 1)) continue;
        const int e[2] = {j, (j + 1) % 3};
        const ImVec2 n = fuera(f, j);
        const auto base = ImDrawIdx(dl->_VtxCurrentIdx);
        for (int i : {0, 1, 2, 0, 2, 3}) dl->PrimWriteIdx(ImDrawIdx(base + i));
        ImVec2 o[2];
        for (int i = 0; i < 2; ++i) {
          const ImVec2 s = normales[f.k[e[i]]];
          const float d = s.x * n.x + s.y * n.y;   // inglete: 1 px medido en perpendicular, con tope de 2
          const float m = d > 1e-3f ? std::min(1.f / d, 2.f / std::sqrt(s.x * s.x + s.y * s.y)) : 0.f;
          o[i] = m > 0 ? ImVec2(s.x * m, s.y * m) : n;
        }
        for (int i : {0, 1, 3, 2}) {
          const auto* v = f.v[e[i & 1]];
          const bool lejos = i > 1;
          dl->PrimWriteVtx(lejos ? ImVec2(v->pos.x + o[i & 1].x, v->pos.y + o[i & 1].y) : v->pos, v->uv,
                           lejos ? v->col & ~IM_COL32_A_MASK : v->col);
        }
      }
    }
    dl->PopTextureID();
  }
}
}  // namespace dbz3::another_road::contorno
