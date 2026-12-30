// dbz3 - Modelos 3D de PS2 (#AMO/#AMG/#AMT/#AMM de IW, B1, B2) leidos de la copia del jugador y pintados sobre el
// combate con ImGui (frente P4, 2026-10-16; antes dentro de iw_minijuegos.cpp). Ver ps2_modelo.h.
#include "ps2_modelo.h"

#include "ingame/game_style.h"   // L05: GuestImage

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/ui/immediate_drawer.h>
#include <rex/ui/imgui_drawer.h>   // G1572: kImDrawBlendAdditive

#include <algorithm>
#include <cmath>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <unordered_map>

#include "generated/dbz3_init.h"
#include "eu_map.h"
#include "launcher/launcher_state.h"
#include "suelo_iw.h"

// F7 (B2H): los triangulos SIN textura que traen color por vertice (columna de luz, brillos y nubes de la escena de
// Shenron de B2) se pintan con un vertice por color en vez de un color plano por triangulo. El color plano tomaba el
// del primer vertice (alfa 0-1 segun el vertice): bordes duros y velo de un solo tono. Apagado de serie.
REXCVAR_DEFINE_BOOL(dbz3_cac100_vista, false, "DBZ3/Mods",
                    "CaC: neutral preview with combat outline and per-pixel rim ramp");
REXCVAR_DEFINE_BOOL(dbz3_ps2_alfa_vertice, true, "DBZ3/Dev",
                    "Triangulos sin textura con color por vertice interpolados (bordes suaves de la luz de B2)");

namespace dbz3::ps2 {
namespace {
namespace P = dbz3::pasarela;
// Normal unitaria; (0, 0, 0) = "sin normal" (el modelo no la trae, o basura: no finita o enorme, como las de algunas
// listas de pesos de B2, que daban NaN y triangulos por toda la pantalla en el borde del toon)
V3 Unitaria(const V3& v) {
  const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  return std::isfinite(l) && l > 1e-6f && l < 1e6f ? V3{v.x / l, v.y / l, v.z / l} : V3{};
}
float LoadF(uint8_t* base, uint32_t a) {
  const uint32_t u = REX_LOAD_U32(a);
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}
}  // namespace

// Primera pista del #AMM con claves en los cuadros 1, 2... (la del hueso que gira).
Giro LeerGiro(const std::vector<uint8_t>& b) {
  Giro g;
  auto u32 = [&](size_t o) {
    uint32_t v;
    std::memcpy(&v, &b[o], 4);
    return v;
  };
  if (b.size() < 0x40 || std::memcmp(b.data(), "#AMM", 4) != 0) return g;
  constexpr float kVuelta = 6.2831853f / 65536.0f;
  for (size_t o = 0x20; o + 16 <= b.size(); o += 4) {
    if (u32(o + 4) != 1 || u32(o + 12) != 2 || !(u32(o) > 0 && u32(o) < u32(o + 8) && u32(o + 8) < 0x20000)) continue;
    g.claves.push_back({0, 0.0f});
    size_t p = o;
    for (; p + 8 <= b.size(); p += 8) {
      const uint32_t v = u32(p), fr = u32(p + 4);
      if (int(fr) <= g.claves.back().first || fr > 1000) break;
      g.claves.push_back({int(fr), float(v) * kVuelta});
    }
    g.cuadros = g.claves.back().first + 1;
    // cierre: el aro trae 32769 (media vuelta); sin el, una vuelta entera
    const uint32_t cierre = p + 4 <= b.size() ? u32(p) : 0;
    g.vuelta = cierre > 0x4000 && cierre <= 0x10000 ? float(cierre & ~1u) * kVuelta : 6.2831853f;
    break;
  }
  return g;
}

bool LeerAmo(const std::vector<uint8_t>& b, int variante, Malla& out, Esqueleto* esq, bool colores, bool material,
             uint32_t piel_rampas, bool material_b1, bool gs_b2_bolas) {
  auto u32 = [&](size_t o) -> uint32_t {
    if (o + 4 > b.size()) return 0;
    uint32_t v;
    std::memcpy(&v, &b[o], 4);
    return v;
  };
  auto f32 = [&](size_t o) -> float {
    if (o + 4 > b.size()) return 0;
    float v;
    std::memcpy(&v, &b[o], 4);
    return v;
  };
  if (b.size() < 0x40 || std::memcmp(b.data(), "#AMO", 4) != 0) return false;
  const uint32_t tabla = u32(0x14), namg = u32(0x18), amgs = u32(0x1C);
  if (!namg) return false;
  const uint32_t a = u32(amgs + 4 * uint32_t(std::clamp(variante, 0, int(namg) - 1)));
  if (a + 0x20 > b.size() || std::memcmp(&b[a], "#AMG", 4) != 0) return false;
  const uint32_t nb = std::min<uint32_t>(u32(a + 0x10), 255), ejes = u32(a + 0x14);
  std::vector<M34> mundo(nb);
  std::vector<uint32_t> dirs;   // (con esq) direccion de cada vertice de cada triangulo, para casar los pesos
  int siguiente_parte = 0;
  if (esq) esq->padre.assign(nb, -1), esq->local.assign(nb, M34{}), esq->banderas.assign(nb, 0);
  for (uint32_t i = 0; i < nb; ++i) {
    const size_t e = a + ejes + 80 * i;
    if (esq) esq->banderas[i] = u32(e + 0x30);
    const float x = f32(e), y = f32(e + 4), z = f32(e + 8), w = f32(e + 12);
    const float sx = f32(e + 32), sy = f32(e + 36), sz = f32(e + 40);
    M34 l;
    const float r[9] = {1 - 2 * (y * y + z * z), 2 * (x * y - z * w),     2 * (x * z + y * w),
                        2 * (x * y + z * w),     1 - 2 * (x * x + z * z), 2 * (y * z - x * w),
                        2 * (x * z - y * w),     2 * (y * z + x * w),     1 - 2 * (x * x + y * y)};
    for (int f = 0; f < 3; ++f) {
      l.m[f * 4 + 0] = r[f * 3 + 0] * sx;
      l.m[f * 4 + 1] = r[f * 3 + 1] * sy;
      l.m[f * 4 + 2] = r[f * 3 + 2] * sz;
    }
    l.m[3] = f32(e + 16);
    l.m[7] = f32(e + 20);
    l.m[11] = f32(e + 24);
    const uint32_t padre = u32(tabla + 32 * i + 0x10);
    const uint32_t ip = padre >= tabla ? (padre - tabla) / 32 : ~0u;
    mundo[i] = padre && ip < i ? mundo[ip] * l : l;
    if (esq) esq->padre[i] = padre && ip < i ? int(ip) : -1, esq->local[i] = l;
  }
  std::vector<uint8_t> singular(nb, 0);   // OPUS-B1-08B: eje de reposo sin volumen (escala 0)
  for (uint32_t i = 0; i < nb; ++i) {
    const float* m = mundo[i].m;
    const float det = m[0] * (m[5] * m[10] - m[6] * m[9]) - m[1] * (m[4] * m[10] - m[6] * m[8]) + m[2] * (m[4] * m[9] - m[5] * m[8]);
    singular[i] = std::abs(det) < 1e-12f;
  }
  if (esq) esq->singular = singular, esq->rigido_local.clear();
  for (uint32_t i = 0; i < nb; ++i) {
    const uint32_t brazo = u32(a + ejes + 80 * i + 0x34);
    const uint32_t grupo = brazo ? u32(a + brazo + 4) : 0;
    if (!grupo) continue;
    const size_t g = a + grupo;
    const uint32_t n = std::min<uint32_t>(u32(g), 256), t = u32(g + 4);
    for (uint32_t k = 0; k < n; ++k) {
      const size_t po = a + grupo + u32(g + t + 4 * k);
      const uint32_t vtype = u32(po), tex = u32(po + 8), tam = u32(po + 0x90);
      const uint32_t rampa = u32(po + 0x0C);   // indice de su rampa (sombra) en el #AMT
      const bool piel = material && rampa < 32 && (piel_rampas >> rampa & 1);   // IW: piel gris (B2 la hornea: FFD2AA)
      if ((vtype & 0xFFFF) == 0xFFFF || tam < 0x60000000 || tam >= 0x70000000) continue;
      if (material)   // F1: sonda de las partes (Goku del mapa de IW)
        REXLOG_INFO("dbz3 ps2: parte hueso {} vtype 0x{:X} tex {} material {:.2f} {:.2f} {:.2f} {:.2f} | +0x20 {:.2f} {:.2f} "
                    "{:.2f} {:.2f} +0x40 {:.2f} {:.2f} {:.2f} {:.2f}", i, vtype, int32_t(tex), f32(po + 0x30), f32(po + 0x34),
                    f32(po + 0x38), f32(po + 0x3C), f32(po + 0x20), f32(po + 0x24), f32(po + 0x28), f32(po + 0x2C),
                    f32(po + 0x40), f32(po + 0x44), f32(po + 0x48), f32(po + 0x4C));
       const int parte_actual = siguiente_parte++;
       size_t pos = po + 0xA0;
      const size_t fin = std::min(b.size(), pos + size_t(tam - 0x60000000) * 16);
      while (pos + 0x20 <= fin) {
        const uint32_t vif = u32(pos + 0xC), ft = u32(pos + 0x10), cnt = u32(pos + 0x14), num = (vif >> 16) & 0xFF;
        if (cnt == 0 || cnt > 0xFFFF || ((vif >> 24) & 0x7F) != 0x6C || num < 1) break;
        const uint32_t paso = (num - 1) * 16 / cnt;
        const size_t vp = pos + 0x20;
        uint32_t esperado = 16 + (vtype & 1 ? 16 : 0) + (vtype & 2 ? 16 : 0) + (vtype & 4 ? 16 : 0);
        if (esperado != paso || vp + size_t(cnt) * paso > b.size()) break;
        std::vector<std::pair<V3, ImVec2>> vs(cnt);
        std::vector<V3> vl(singular[i] ? cnt : 0);   // OPUS-B1-08B: posicion local (hueso de escala 0)
        std::vector<V3> vn(cnt);          // normales (vtype & 1: xyz tras la posicion), giradas como el hueso
        std::vector<uint32_t> dv(cnt);   // direccion del vertice desde el #AMG (la que llevan los pesos)
        // sin textura (B2: el pelo de Goku, vtype 0x190, textura -1): el color de material de la parte (+0x30, RGBA)
        const bool sin_tex = colores && (!(vtype & 4) || tex == 0xFFFFFFFFu);
        // B1MAT-3 (b1.c FUN_00145c60:43761-43803): unidad RGB 128 con textura (TME) y 255 sin ella; unidad A 255 con highlight2
        // activo ((vtype&0x4000) && !(vtype&0x2000) && (vtype&9)==9) y 128 si no; fuente de material 0x400 = unidad (blanco, A 1)
        const float u_rgb = (vtype & 0x20) ? 128.f : 255.f;
        const float u_a = ((vtype & 0x4000) && !(vtype & 0x2000) && (vtype & 9) == 9) ? 255.f : 128.f;
        const bool mat_unidad = material_b1 && (vtype & 0x700) == 0x400;
        auto mat8 = [&](size_t q2, bool alfa = false) {
           if (mat_unidad) return 255;
           return int(std::clamp(f32(q2)/(material_b1 ? (alfa ? u_a : u_rgb) : 1.f),0.f,1.f)*255.f+0.5f);
         };
        const bool tinte = sin_tex || (material_b1 && !(vtype & 2)) || (colores && material && !(vtype & 2));   // F1: material sobre la textura
        std::vector<ImU32> vc(cnt, piel    ? IM_COL32(255, 210, 170, 255)
                                   : tinte ? IM_COL32(mat8(po + 0x30), mat8(po + 0x34), mat8(po + 0x38), mat8(po + 0x3C, true))
                                           : IM_COL32_WHITE);
        const bool con_color = colores && ((vtype & 2) || tinte || piel);
        // EU1397C0: en 328/7 los vtypes sin bit 8 toman RGBA de +0x30;
        // la cupula (0x800009FD) lleva bit 8: color de la luz VU1 (b2.elf tabla 0x33D200[7] variante 0x4D, tools/vu_dis.py):
        // min(128*(sum Ci*max(0,Li.N) + amb*N.w), 128), material = unidad 128 (no +0x30). En la escena de las Bolas
        // (RAM PCSX2 20835, 0x3B2800-0x3B287F) no hay luces direccionales y amb = 0,8; N.w = 1 en sus 4230 vertices:
        // GS 102 = 203/255 aqui, alfa 128 = 255. El bit 0x80 es niebla, apagada ahi (gp-0x7B58 = 0). fabrica/VU1/INFORME.md
        const ImU32 gs_color = gs_b2_bolas && !(vtype & 8)
            ? IM_COL32(mat8(po + 0x30), mat8(po + 0x34), mat8(po + 0x38), mat8(po + 0x3C, true))
            : gs_b2_bolas ? IM_COL32(203, 203, 203, 255) : IM_COL32_WHITE;
        for (uint32_t x = 0; x < cnt; ++x) {
          const size_t o = vp + size_t(x) * paso;
          const V3 p{f32(o), f32(o + 4), f32(o + 8)};
          size_t q = o + 16 + (vtype & 1 ? 16 : 0) + (vtype & 2 ? 16 : 0);
          const ImVec2 uv = vtype & 4 ? ImVec2(f32(q), f32(q + 4)) : ImVec2(0, 0);
          vs[x] = {mundo[i].por(p), uv};
          if (singular[i]) vl[x] = p;
          dv[x] = uint32_t(o - a);
          if ((vtype & 1) && !(material_b1 && !(vtype & 0x48))) vn[x] = Unitaria(mundo[i].gira(V3{f32(o + 16), f32(o + 20), f32(o + 24)}));
          if (con_color && (vtype & 2)) {   // RGBA en floats 0..1 tras la normal
            const size_t cc = o + 16 + (vtype & 1 ? 16 : 0);
            auto c8 = [&](size_t q2) { return int(std::clamp(f32(q2), 0.0f, 1.0f) * 255.0f + 0.5f); };
            vc[x] = IM_COL32(c8(cc), c8(cc + 4), c8(cc + 8), c8(cc + 12));
          }
        }
        auto tri = [&](uint32_t i0, uint32_t i1, uint32_t i2) {
          Malla::Tri tr;
          for (int c = 0; c < 3; ++c) {
            const uint32_t k = c == 0 ? i0 : c == 1 ? i1 : i2;
            tr.p[c] = vs[k].first;
            tr.uv[c] = vs[k].second;
            tr.col[c] = vc[k];
            tr.n[c] = vn[k];
            if (esq) dirs.push_back(dv[k]);
          }
           tr.tex = int(tex);
           tr.parte = parte_actual;
           if (material_b1 || gs_b2_bolas) {
             tr.b1_flags = vtype;
             tr.b1_alpha = uint64_t(u32(po + 0x60)) | (uint64_t(u32(po + 0x64)) << 32);
             tr.b1_clamp = (u32(po + 0x58) & 0xFF) == 0x08 ? u32(po + 0x50) : 0u;   // CLAMP_1 (registro 0x08)
             tr.b1_centro = mundo[i].por({f32(po+0x10),f32(po+0x14),f32(po+0x18)});
             tr.b1_radio = f32(po+0x1c);
              tr.gs_b2_color = gs_color;
              tr.gs_b2_rampa = gs_b2_bolas && vtype == 0x21b5 && rampa == 1 && u32(po + 4) == 0x29bd &&
                               (u32(po + 0x70) == 1 || u32(po + 0x70) == 5) &&
                               u32(po + 0x78) == 9 && u32(po + 0x80) == 0x44 && u32(po + 0x84) == 0;
           }
          // B2 (colores): el bit alto es mezcla con el alfa de la textura (la carta de las fichas del tablero), opaca; la
          // translucidez de B2 viene del alfa del color de vertice (nubes de la escena de Shenron)
          tr.trans = (vtype & 0x80000000u) != 0 && !colores;
          tr.gs_alpha = u32(po + 0x60);
          { const float a = f32(po + 0x3c); tr.mat_a = std::isfinite(a) && a >= 0.0f && a <= 2.0f ? std::min(a, 1.0f) : 1.0f; }
          tr.con_color = con_color;
          tr.hueso[0] = tr.hueso[1] = tr.hueso[2] = uint8_t(i);
          if (esq && singular[i]) {
            esq->rigido_local.resize(out.tris.size() + 1);
            esq->rigido_local.back() = {vl[i0], vl[i1], vl[i2], V3{f32(po + 0x10), f32(po + 0x14), f32(po + 0x18)}};
          }
          out.tris.push_back(tr);
        };
        if (ft == 1) {
          for (uint32_t x = 0; x + 2 < cnt; ++x) x % 2 ? tri(x + 1, x, x + 2) : tri(x, x + 1, x + 2);
        } else {
          for (uint32_t x = 0; x + 2 < cnt; x += 3) tri(x, x + 1, x + 2);
        }
        pos = vp + size_t(cnt) * paso;
      }
    }
  }
  if (esq && !out.tris.empty()) {
    // Pesos del cuerpo (grupo del hueso 0, en mundo): cada hueso con malla pesada tiene en su eje +0x34 un registro
    // [hueso, 0, lista]; lista (desde el #AMG) = [0, 0, 0, n] + n x [peso f32, vertices, desplazamiento, 0]; en el
    // desplazamiento, por vertice 32 B [x y z en el espacio del hueso, destino u32, normal, 0], con destino = direccion
    // del vertice desde el #AMG (comprobado en Bubbles: las 2382 posiciones pesadas en reposo caen en sus vertices;
    // E:\DBZ3HD_trabajo\P4\pesos_amo2.py). Posicion = suma de peso x eje_animado x local, entre la suma de pesos.
    esq->inv_mundo.resize(nb);
    for (uint32_t i = 0; i < nb; ++i) esq->inv_mundo[i] = mundo[i].Inversa();
    std::unordered_map<uint32_t, int32_t> de;   // destino -> lista de pesos
    for (uint32_t i = 1; i < nb; ++i) {
      const uint32_t br = u32(a + ejes + 80 * i + 0x34), lst = br ? u32(a + br + 8) : 0;
      if (!lst) continue;
      const uint32_t n = std::min<uint32_t>(u32(a + lst + 12), 64);
      for (uint32_t e = 0; e < n; ++e) {
        // trozos de 32 B [peso, n32, loc32, n16, loc16, ...] (awo_tools/amo2awo.py: ch = s + 16 + 32 * c); de 16 en 16
        // se perdian la mitad de las listas y todas las de 16 B: vertices rigidos al hueso 0 y la ropa en rayas
        // (auditoria10/E: 1906 de 2598 destinos en el Goku de B2)
        const size_t en = a + lst + 16 + 32 * e;
        const float w = f32(en);
        const uint32_t nv = std::min<uint32_t>(u32(en + 4), 4096), off = u32(en + 8);
        const uint32_t n16 = std::min<uint32_t>(u32(en + 12), 4096), off16 = u32(en + 16);
        for (uint32_t k = 0; k < n16 && a + off16 + 16 * (k + 1) <= b.size(); ++k) {   // 16 B: xyz local + destino
          const size_t q = a + off16 + 16 * size_t(k);
          auto [it, nuevo] = de.try_emplace(u32(q + 12), int32_t(esq->pesos.size()));
          if (nuevo) esq->pesos.emplace_back();
          esq->pesos[size_t(it->second)].push_back({uint8_t(i), w, V3{f32(q), f32(q + 4), f32(q + 8)}, V3{}});
        }
        for (uint32_t k = 0; k < nv && a + off + 32 * (k + 1) <= b.size(); ++k) {
          const size_t q = a + off + 32 * size_t(k);
          auto [it, nuevo] = de.try_emplace(u32(q + 12), int32_t(esq->pesos.size()));
          if (nuevo) esq->pesos.emplace_back();
          esq->pesos[size_t(it->second)].push_back(
              {uint8_t(i), w, V3{f32(q), f32(q + 4), f32(q + 8)}, V3{f32(q + 16), f32(q + 20), f32(q + 24)}});
        }
      }
    }
    esq->pesos_de.assign(out.tris.size() * 3, -1);
    for (size_t t = 0; t < out.tris.size(); ++t)
      for (int c = 0; c < 3; ++c)
        if (out.tris[t].hueso[c] == 0 && t * 3 + size_t(c) < dirs.size())
          if (auto it = de.find(dirs[t * 3 + size_t(c)]); it != de.end()) esq->pesos_de[t * 3 + size_t(c)] = it->second;
    esq->crudo = out;
  }
  return !out.tris.empty();
}

// Animacion `anim` del #AMM de IW (PS2) para un esqueleto de `nb` huesos (mismo orden; el de Bubbles lo es).
Anim LeerAnim(const std::vector<uint8_t>& b, uint32_t anim, size_t nb) {
  Anim a;
  auto u32 = [&](size_t o) -> uint32_t {
    uint32_t v = 0;
    if (o + 4 <= b.size()) std::memcpy(&v, &b[o], 4);
    return v;
  };
  if (b.size() < 0x20 || std::memcmp(b.data(), "#AMM", 4) != 0 || anim >= u32(0x10) || u32(0x18) != nb) return a;
  const size_t e = u32(0x14) + 16 * size_t(anim);
  const uint32_t fl = u32(e), off = u32(e + 12), per = fl & 0x10 ? 3 : 2;
  a.cuadros = int(u32(e + 8));
  a.ang.resize(nb);
  a.pos.resize(nb);
  for (size_t j = 0; j < nb; ++j) {
    if (const uint32_t p = u32(off + 4 * (per * j)); p) {
      const uint32_t nk = std::min<uint32_t>(u32(p + 8), 4096);
      for (uint32_t k = 0; k < nk && p + 12 + 8 * (k + 1) <= b.size(); ++k) {
        std::array<uint16_t, 4> c;
        std::memcpy(c.data(), &b[p + 12 + 8 * k], 8);
        a.ang[j].push_back(c);
      }
    }
    if (const uint32_t p = u32(off + 4 * (per * j + 1)); p) {
      const uint32_t nk = std::min<uint32_t>(u32(p + 8), 4096);
      for (uint32_t k = 0; k < nk && p + 12 + 16 * (k + 1) <= b.size(); ++k) {
        std::array<float, 4> c;
        std::memcpy(c.data(), &b[p + 12 + 16 * k], 16);
        c[0] = float(u32(p + 12 + 16 * k));   // el cuadro es u32
        a.pos[j].push_back(c);
      }
    }
    if (const uint32_t p = per == 3 ? u32(off + 4 * (per * j + 2)) : 0; p) {   // H1572 #22: pista de escala (mismo formato)
      if (a.esc.size() != nb) a.esc.resize(nb);
      const uint32_t nk = std::min<uint32_t>(u32(p + 8), 4096);
      for (uint32_t k = 0; k < nk && p + 12 + 16 * (k + 1) <= b.size(); ++k) {
        std::array<float, 4> c;
        std::memcpy(c.data(), &b[p + 12 + 16 * k], 16);
        c[0] = float(u32(p + 12 + 16 * k));
        a.esc[j].push_back(c);
      }
    }
  }
  return a;
}

// Malla de `esq` en el cuadro `t` (segundos, en bucle a 60 por segundo) de `an`, con el mismo centro que Centrar en x/z
// (en la animacion el suelo ya es y = 0: la pista de BBR_WAIST lleva la altura).
static void CalcularLocales(const Esqueleto& esq, const Anim& an, float t, std::vector<M34>& locales) {
  const size_t nb = esq.padre.size();
  // cuadro con fraccion: entre dos claves se interpola (antes se quedaba en la ultima clave y la pose iba a saltos;
  // auditoria7/G: Goku y las fichas del tablero de B2, Shenron, el Goku del mapa de IW)
  const float fc = std::fmod(t * 60.0f, float(std::max(an.cuadros, 1)));
  locales.resize(nb);
  for (size_t i = 0; i < nb; ++i) {
    M34 l = esq.local[i];
    if (i < an.ang.size() && !an.ang[i].empty()) {
      const auto& ks = an.ang[i];
      size_t ia = 0;
      while (ia + 1 < ks.size() && float(ks[ia + 1][0]) <= fc) ++ia;
      const size_t ib = ia + 1 < ks.size() ? ia + 1 : ia;
      const float fa = float(ks[ia][0]), fb = float(ks[ib][0]);
      const float u = fb > fa ? std::clamp((fc - fa) / (fb - fa), 0.0f, 1.0f) : 0.0f;
      auto ang = [&](int e) {   // u16 de 1/65536 de vuelta: por el camino corto
        const int d = int(int16_t(uint16_t(ks[ib][size_t(e)] - ks[ia][size_t(e)])));
        return (float(ks[ia][size_t(e)]) + u * float(d)) * 9.5873799e-5f;
      };
      auto euler = [](float x, float y, float z, float* r) {   // Rz Ry Rx
        const float cx = std::cos(x), sx = std::sin(x), cy = std::cos(y), sy = std::sin(y), cz = std::cos(z), sz = std::sin(z);
        const float m[9] = {cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx,
                            sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx,
                            -sy,     cy * sx,                cy * cx};
        std::copy(m, m + 9, r);
      };
      float r[9];
      if (an.cuaternion && u > 0.0f && ib != ia) {
        auto cuat = [&](size_t k, float* q) {   // matriz de la clave -> cuaternion (w, x, y, z)
          float m[9];
          const float e = 9.5873799e-5f;
          euler(float(ks[k][1]) * e, float(ks[k][2]) * e, float(ks[k][3]) * e, m);
          const float tr = m[0] + m[4] + m[8];
          if (tr > 0) { const float s = std::sqrt(tr + 1) * 2; q[0] = s / 4; q[1] = (m[7] - m[5]) / s; q[2] = (m[2] - m[6]) / s; q[3] = (m[3] - m[1]) / s; }
          else if (m[0] > m[4] && m[0] > m[8]) { const float s = std::sqrt(1 + m[0] - m[4] - m[8]) * 2; q[0] = (m[7] - m[5]) / s; q[1] = s / 4; q[2] = (m[1] + m[3]) / s; q[3] = (m[2] + m[6]) / s; }
          else if (m[4] > m[8]) { const float s = std::sqrt(1 + m[4] - m[0] - m[8]) * 2; q[0] = (m[2] - m[6]) / s; q[1] = (m[1] + m[3]) / s; q[2] = s / 4; q[3] = (m[5] + m[7]) / s; }
          else { const float s = std::sqrt(1 + m[8] - m[0] - m[4]) * 2; q[0] = (m[3] - m[1]) / s; q[1] = (m[2] + m[6]) / s; q[2] = (m[5] + m[7]) / s; q[3] = s / 4; }
        };
        float qa[4], qb[4], q[4];
        cuat(ia, qa); cuat(ib, qb);
        const float sg = qa[0] * qb[0] + qa[1] * qb[1] + qa[2] * qb[2] + qa[3] * qb[3] < 0 ? -1.0f : 1.0f;
        float n = 0;
        for (int k = 0; k < 4; ++k) { q[k] = (1 - u) * qa[k] + u * sg * qb[k]; n += q[k] * q[k]; }
        n = n > 0 ? 1 / std::sqrt(n) : 1;
        const float w = q[0] * n, x = q[1] * n, y = q[2] * n, z = q[3] * n;
        const float m[9] = {1 - 2 * (y * y + z * z), 2 * (x * y - z * w),     2 * (x * z + y * w),
                            2 * (x * y + z * w),     1 - 2 * (x * x + z * z), 2 * (y * z - x * w),
                            2 * (x * z - y * w),     2 * (y * z + x * w),     1 - 2 * (x * x + y * y)};
        std::copy(m, m + 9, r);
      } else {
        euler(ang(1), ang(2), ang(3), r);
      }
      if (an.relativa && !an.absoluta) {   // B2: giro de reposo por el de la clave
        const M34& rep = esq.local[i];
        for (int f = 0; f < 3; ++f)
          for (int k = 0; k < 3; ++k)
            l.m[f * 4 + k] = rep.m[f * 4] * r[k] + rep.m[f * 4 + 1] * r[3 + k] + rep.m[f * 4 + 2] * r[6 + k];
      } else {
        for (int f = 0; f < 3; ++f)
          for (int k = 0; k < 3; ++k) l.m[f * 4 + k] = r[f * 3 + k];
      }
    }
    if (i < an.pos.size() && !an.pos[i].empty()) {
      const auto& ks = an.pos[i];
      size_t ia = 0;
      while (ia + 1 < ks.size() && ks[ia + 1][0] <= fc) ++ia;
      const size_t ib = ia + 1 < ks.size() ? ia + 1 : ia;
      const float u = ks[ib][0] > ks[ia][0] ? std::clamp((fc - ks[ia][0]) / (ks[ib][0] - ks[ia][0]), 0.0f, 1.0f) : 0.0f;
      float c[4];
      for (int e = 1; e < 4; ++e) c[e] = ks[ia][size_t(e)] + u * (ks[ib][size_t(e)] - ks[ia][size_t(e)]);
      if (an.relativa && !an.absoluta) {   // B2: la posicion de reposo mas la de la clave
        l.m[3] = esq.local[i].m[3] + c[1], l.m[7] = esq.local[i].m[7] + c[2], l.m[11] = esq.local[i].m[11] + c[3];
      } else {
        l.m[3] = c[1], l.m[7] = c[2], l.m[11] = c[3];
      }
    }
    if (an.escala && i < an.esc.size() && !an.esc[i].empty()) {   // H1572 #22: escala absoluta de la pista (R*S: por columnas)
      const auto& ks = an.esc[i];
      size_t ia = 0;
      while (ia + 1 < ks.size() && ks[ia + 1][0] <= fc) ++ia;
      const size_t ib = ia + 1 < ks.size() ? ia + 1 : ia;
      const float u = ks[ib][0] > ks[ia][0] ? std::clamp((fc - ks[ia][0]) / (ks[ib][0] - ks[ia][0]), 0.0f, 1.0f) : 0.0f;
      for (int e = 0; e < 3; ++e) {
        const float s = ks[ia][size_t(e + 1)] + u * (ks[ib][size_t(e + 1)] - ks[ia][size_t(e + 1)]);
        float n2 = 0;
        for (int f = 0; f < 3; ++f) n2 += l.m[f * 4 + e] * l.m[f * 4 + e];
        const float k = n2 > 1e-12f ? s / std::sqrt(n2) : 0.0f;
        for (int f = 0; f < 3; ++f) l.m[f * 4 + e] *= k;
      }
    }
    locales[i] = l;
  }
}
std::vector<M34> Locales(const Esqueleto& esq, const Anim& an, float t) {
  std::vector<M34> locales;
  CalcularLocales(esq, an, t, locales);
  return locales;
}
void Posar(const Esqueleto& esq, const Anim& an, float t, Malla& out) {
  // La carga y la interfaz pueden posar simultáneamente. Sin punteros al modelo entre cuadros.
  thread_local std::vector<M34> locales;
  CalcularLocales(esq, an, t, locales);
  PosarMatrices(esq, locales, an.relativa, out);
}
void PosarMatrices(const Esqueleto& esq, const std::vector<M34>& locales, bool relativa, Malla& out) {
  const size_t nb = esq.padre.size();
  if(locales.size()!=nb || esq.inv_mundo.size()!=nb) {out.tris.clear();return;}
  thread_local std::vector<M34> w, piel;
  w.resize(nb);
  piel.resize(nb);
  for(size_t i=0;i<nb;++i){
    const M34& l=locales[i];
    w[i] = esq.padre[i] >= 0 ? w[size_t(esq.padre[i])] * l : l;
    piel[i] = w[i] * esq.inv_mundo[i];
  }
  out.tris = esq.crudo.tris;
  for (size_t t = 0; t < out.tris.size(); ++t) {
    Malla::Tri& tr = out.tris[t];
    if (esq.eje_cero_b1 && t < esq.rigido_local.size() && tr.hueso[0] < nb && esq.singular[tr.hueso[0]]) {   // OPUS-B1-08B
      const auto& lc = esq.rigido_local[t];
      const M34& eje = w[tr.hueso[0]];
      for (int c = 0; c < 3; ++c) {
        const V3 p = eje.por(lc[size_t(c)]);
        tr.p[c] = {p.x - esq.centro.x, p.y, p.z - esq.centro.z};   // ponytail: sin normal (las piezas PEFT de escala 0 no la traen)
      }
      tr.b1_centro = eje.por(lc[3]);
      continue;
    }
    if (tr.b1_flags) tr.b1_centro = piel[tr.hueso[0] < nb ? tr.hueso[0] : 0].por(tr.b1_centro);
    for (int c = 0; c < 3; ++c) {
      V3 p, nn;   // posicion y normal (la normal, con el giro del mismo eje)
      const int32_t lp = t * 3 + size_t(c) < esq.pesos_de.size() ? esq.pesos_de[t * 3 + size_t(c)] : -1;
      const M34& rig = piel[tr.hueso[c] < nb ? tr.hueso[c] : 0];
      if (lp >= 0) {   // pesado: suma de peso x eje_animado x local, entre la suma de pesos
        float sw = 0;
        for (const Esqueleto::Peso& q : esq.pesos[size_t(lp)]) {
          const M34& eje = w[q.hueso < nb ? q.hueso : 0];
          const V3 v = eje.por(q.local), vn = eje.gira(q.normal);
          p = {p.x + v.x * q.w, p.y + v.y * q.w, p.z + v.z * q.w};
          nn = {nn.x + vn.x * q.w, nn.y + vn.y * q.w, nn.z + vn.z * q.w};
          sw += q.w;
        }
        if (sw > 1e-6f && sw < 0.999f) {   // peso parcial: el resto, al padre del hueso, en su reposo (auditoria10/E)
          const int pa = esq.padre[esq.pesos[size_t(lp)][0].hueso < nb ? esq.pesos[size_t(lp)][0].hueso : 0];
          const M34& rp = piel[pa >= 0 && size_t(pa) < nb ? size_t(pa) : 0];
          const V3 r = rp.por(tr.p[c]), rn = rp.gira(tr.n[c]);
          const float k = 1.0f - sw;
          p = {p.x + r.x * k, p.y + r.y * k, p.z + r.z * k};
          nn = {nn.x + rn.x * k, nn.y + rn.y * k, nn.z + rn.z * k};
        } else if (sw > 1e-6f) {
          p = {p.x / sw, p.y / sw, p.z / sw};
        } else if ((relativa || esq.peso0_b1) && esq.peso0_al_padre && !esq.pesos[size_t(lp)].empty()) {   // bigotes: primer anillo, peso 0 en la lista
          const int h0 = esq.pesos[size_t(lp)][0].hueso < nb ? esq.pesos[size_t(lp)][0].hueso : 0, pa = esq.padre[h0];
          const M34& rp = piel[pa >= 0 && size_t(pa) < nb ? size_t(pa) : size_t(h0)];
          p = rp.por(tr.p[c]);
          nn = rp.gira(tr.n[c]);
        } else if (relativa) {   // B2 (frente R2): lista sin peso: rigido a su hueso (si no, iba al origen: picos)
          p = rig.por(tr.p[c]);
          nn = rig.gira(tr.n[c]);
        }
      } else {
        p = rig.por(tr.p[c]);
        nn = rig.gira(tr.n[c]);
      }
      if (nn.x == 0 && nn.y == 0 && nn.z == 0) nn = rig.gira(tr.n[c]);   // los de 16 B no traen normal
      tr.p[c] = {p.x - esq.centro.x, p.y, p.z - esq.centro.z};
      tr.n[c] = Unitaria(nn);
    }
  }
}
// Pone el origen en el centro de la base del modelo (centro x/z, y minima): asi se coloca en el suelo de su punto.
void Centrar(Malla& m) {
  float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f, y0 = 1e9f;
  for (const auto& t : m.tris)
    for (const V3& p : t.p) x0 = std::min(x0, p.x), x1 = std::max(x1, p.x), z0 = std::min(z0, p.z), z1 = std::max(z1, p.z),
                            y0 = std::min(y0, p.y);
  const float cx = (x0 + x1) * 0.5f, cz = (z0 + z1) * 0.5f;
  for (auto& t : m.tris)
    for (V3& p : t.p) p = {p.x - cx, p.y - y0, p.z - cz};
}
// #AMO del hijo `amo` de un #AMB y sus texturas (hijo `amt`).
uint32_t RampasPiel(const std::vector<uint8_t>& amt) {
  uint32_t m = 0;
  uint32_t idx = 0;
  if (amt.size() > 0x18) std::memcpy(&idx, &amt[0x14], 4);
  for (int j = 0, n = std::min(P::CuantasAmt(amt), 32); j < n; ++j) {
    uint32_t e = 0, fl = 0;
    if (size_t(idx) + 4 * size_t(j) + 4 <= amt.size()) std::memcpy(&e, &amt[idx + 4 * size_t(j)], 4);
    if (size_t(e) + 8 <= amt.size()) std::memcpy(&fl, &amt[e + 4], 4);
    if (!(fl & 0x80000000u)) continue;   // solo las rampas
    const P::Imagen im = P::TexturaAmt(amt, j);
    double r = 0, bl = 0;
    size_t px = 0;
    for (size_t i = 0; i + 3 < im.rgba.size(); i += 4, ++px) r += im.rgba[i], bl += im.rgba[i + 2];
    if (px && (bl - r) / double(px) >= 40.0) m |= 1u << j;   // azulada = la de la piel (piel 87-98, el resto < 5)
  }
  return m ? m : 1u << 3;
}

// OPUS-B1-08B: textura PSMCT32 del #AMT (RGBA lineal, alfa 0..128; GS TEX0 PSM 0 en el volcado de PCSX2 de 1946c1, el
// resplandor PEFT de Freezer). Textura() de pasarela_b1 solo lee 4/8 bits con paleta y la dejaba vacia (parte sin textura).
static P::Imagen TexturaCt32(const std::vector<uint8_t>& amt, int j) {
  P::Imagen im;
  auto u32 = [&](size_t o) -> uint32_t { uint32_t v = 0; if (o + 4 <= amt.size()) std::memcpy(&v, &amt[o], 4); return v; };
  if (amt.size() < 0x20 || j < 0 || uint32_t(j) >= u32(0x10)) return im;
  const uint32_t e = u32(u32(0x14) + 4 * uint32_t(j));
  if (!e || e + 0x30 > amt.size() || u32(e + 8) != 0) return im;
  const uint32_t w = u32(e + 0x10) & 0xFFFF, h = u32(e + 0x10) >> 16, data = u32(e + 0x14) + 0x20;
  if (!w || !h || w > 2048 || h > 2048 || u32(e + 0x18) < w * h * 4 || data + size_t(w) * h * 4 > amt.size()) return im;
  im.w = int(w), im.h = int(h);
  im.rgba.assign(amt.begin() + data, amt.begin() + data + size_t(w) * h * 4);
  for (size_t i = 3; i < im.rgba.size(); i += 4) im.rgba[i] = uint8_t(std::min(255, im.rgba[i] * 2));
  return im;
}
// #AMO y #AMT sueltos (entradas propias de DATA_CMN: personajes de IW como Bubbles 118/119 o Piccolo 573/574).
Modelo CargarSuelto(const std::vector<uint8_t>& amo, const std::vector<uint8_t>& amt, bool animable, bool colores,
                    bool material, bool opaca_sin_alfa, bool material_b1, bool gs_b2_bolas) {
  Modelo m;
  if (animable) m.esq = std::make_shared<Esqueleto>();
  if (!LeerAmo(amo, 0, m.malla, m.esq.get(), colores, material, material ? RampasPiel(amt) : 0, material_b1, gs_b2_bolas)) return m;
  if (m.esq) {   // el mismo centro x/z que Centrar
    float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
    for (const auto& t : m.malla.tris)
      for (const V3& p : t.p) x0 = std::min(x0, p.x), x1 = std::max(x1, p.x), z0 = std::min(z0, p.z), z1 = std::max(z1, p.z);
    m.esq->centro = {(x0 + x1) * 0.5f, 0, (z0 + z1) * 0.5f};
  }
  Centrar(m.malla);
  for (int j = 0, n = P::CuantasAmt(amt); j < n; ++j) {
    P::Imagen im = P::TexturaAmt(amt, j);
    if (material_b1 && amt_ct32_b1 && im.rgba.empty()) im = TexturaCt32(amt, j);   // OPUS-B1-08B
    uint32_t idx = 0, e = 0, fl = 0x80000000u;
    if (amt.size() > 0x18) {
      std::memcpy(&idx, &amt[0x14], 4);
      if (size_t(idx) + 4 * size_t(j) + 4 <= amt.size()) std::memcpy(&e, &amt[idx + 4 * size_t(j)], 4);
      if (size_t(e) + 8 <= amt.size()) std::memcpy(&fl, &amt[e + 4], 4);
    }
    if (colores && opaca_sin_alfa && !(fl & 0x80000000u))
      for (size_t i = 3; i < im.rgba.size(); i += 4) im.rgba[i] = 255;
    m.tex.push_back(std::move(im));
  }
  return m;
}
Modelo CargarModelo(const std::vector<uint8_t>& amb, uint32_t amo, uint32_t amt, int variante) {
  Modelo m;
  if (!LeerAmo(P::HijoAmb(amb, amo), variante, m.malla)) return m;
  Centrar(m.malla);
  const std::vector<uint8_t> t = P::HijoAmb(amb, amt);
  for (int j = 0, n = P::CuantasAmt(t); j < n; ++j) m.tex.push_back(P::TexturaAmt(t, j));
  m.giro = LeerGiro(P::HijoAmb(amb, amo + 1));   // el #AMM va justo despues del #AMO (887/2, 887/6)
  return m;
}

Modelo CargarDeAfs(pasarela::AfsPs2& afs, size_t amo, size_t amt, bool animable) {
  return CargarSuelto(afs.Entrada(amo), afs.Entrada(amt), animable);
}

// ---- Pintado (hilo de la interfaz) ----
Camara CamaraCombate(uint8_t* base, ImVec2 pantalla) {
  Camara c;
  ImVec2 p0(0, 0);
  const ImGuiIO& io = ImGui::GetIO();
  if (pantalla.x == io.DisplaySize.x && pantalla.y == io.DisplaySize.y) {
    const dbz3::ingame::style::Imagen gi = dbz3::ingame::style::GuestImage(io);   // L05: el 3D, en la imagen del juego
    pantalla = gi.Size();
    p0 = gi.p0;
  }
  const uint32_t mgr = base ? REX_LOAD_U32(dbz3::GA(0x823D6CF4)) : 0;
  if (!mgr) return c;
  for (uint32_t i = 0; i < 16; ++i) c.m[i] = LoadF(base, mgr + 0x60 + 4 * i);   // vista (mgr+0x60)
  const float fov = LoadF(base, mgr + 0x1C4);                                    // fov vertical
  if (fov > 0.1f && fov < 3.0f) c.fov = fov;
  const float cerca = LoadF(base, mgr + 0x20), lejos = LoadF(base, mgr + 0x24);   // planos (Camara::Prof)
  if (cerca > 0.01f && lejos > cerca * 2.0f && lejos < 1.0e7f) c.za = cerca, c.zb = lejos;
  c.c = ImVec2(p0.x + pantalla.x * 0.5f, p0.y + pantalla.y * 0.5f);
  c.h = ImVec2(pantalla.x * 0.5f, pantalla.y * 0.5f);
  c.ok = true;
  dbz3::suelo_iw::Periodos(base,c.periodo_x,c.periodo_z);
  return c;
}

// R15: ImmediateTextureFilter::kDbz3LinearDepth del SDK (rexglue-sdk-0.10/include/rex/ui/immediate_drawer.h): lineal y
// probada contra el z-buffer del juego; sus vertices llevan u = dos mitades (u, v) y v = la profundidad.
constexpr auto kFiltroProf = static_cast<rex::ui::ImmediateTextureFilter>(2);
int EstadoProfundidad() {
  static const bool apagado = std::getenv("DBZ3_SIN_ZBUF") != nullptr;   // pruebas: comparar sin el z-buffer
  static int cuadro = -1, estado = 0;
  const int f = ImGui::GetCurrentContext() ? ImGui::GetFrameCount() : -2;
  if (!apagado && f != cuadro) {
    cuadro = f;
    estado = std::atoi(rex::cvar::GetFlagByName("dbz3_ui_depth_estado").c_str());
  }
  return apagado ? 0 : estado;
}

Tex Crear(const P::Imagen& im, bool prof, bool repetir) {
  Tex x;
  auto* dr = dbz3::launcher::PreviewDrawer();
  if (!im || !dr) return x;
  // Texturas con el alfa de la CLUT a 0 en todos los pixeles (las de cuerpo de Bubbles, DATA_CMN 119 t00/t03/t05/t06):
  // la PS2 las pinta sin alfa (solo RGB); con el alfa tal cual saldrian invisibles. Se dan opacas.
  bool sin_alfa = true;
  for (size_t i = 3; i < im.rgba.size() && sin_alfa; i += 4) sin_alfa = im.rgba[i] == 0;
  std::vector<uint8_t> opaca;
  if (sin_alfa) {
    opaca = im.rgba;
    for (size_t i = 3; i < opaca.size(); i += 4) opaca[i] = 255;
  }
  // repetidas, como el GS de la PS2 por defecto (CLAMP = REPEAT): las UV de los modelos de B2 salen de [0, 1] (el
  // cuerpo de Shenron, v hasta -4.9) y sujetas a la orilla se veian de un color liso (frente R2)
  x.t = dr->CreateTexture(uint32_t(im.w), uint32_t(im.h), prof ? kFiltroProf : rex::ui::ImmediateTextureFilter::kLinear,
                          repetir, sin_alfa ? opaca.data() : im.rgba.data());
  x.w = float(im.w);
  x.h = float(im.h);
  x.prof = prof && x.t;
  return x;
}
std::vector<Tex> Texturas(const Modelo& m) {
  std::vector<Tex> v;
  const bool prof = EstadoProfundidad() >= 1;
  for (const P::Imagen& im : m.tex) v.push_back(Crear(im, prof));
  return v;
}

namespace {
const LuzCombate* g_luz_combate = nullptr;
}
void PonerLuzCombate(const LuzCombate* l) { g_luz_combate = l; }

// Modelo 3D de IW en `pos` (girado `giro` en vertical): sus triangulos, proyectados, a la cola de este cuadro.
void Escena::Poner(const Camara& cam, const Malla& malla, const std::vector<Tex>& tx, const V3& pos, float giro,
                   float esc) {
  PonerT(cam, malla, tx, pos, giro, esc, nullptr);
}
void Escena::Poner(const Camara& cam, const Malla& malla, const std::vector<Tex>& tx, const V3& pos, float giro,
                   float esc, const Toon& toon) {
  PonerT(cam, malla, tx, pos, giro, esc, &toon);
}
void Escena::PonerCine(const Camara& cam, const Malla& malla, const std::vector<Tex>& tx,
                       const Toon* toon, const Entorno& entorno) {
  // Recorte previo a la division perspectiva. El PAL tiene plano cercano .1
  // (335e50+20), no el 1 del combate. Un triangulo cruzado no desaparece entero.
  Camara vis=cam;
  vis.corte_cercano=.099f;  // tolerancia para el redondeo al evaluar el punto recortado
  auto& recortada = recortada_;
  recortada.tris.clear();
  if (recortada.tris.capacity() < malla.tris.size())
    recortada.tris.reserve(std::max(malla.tris.size(), recortada.tris.capacity() * 2));
  const float fy=vis.Foco(), fx=fy*(vis.foco_x/vis.foco_y);
  const float sx=fx/vis.h.x, sy=fy/vis.h.y;
  struct Vert { V3 p,n; ImVec2 uv; ImU32 col; };
  auto distancia=[&](const V3& v,int i) {
    const float d=-(cam.m[2]*v.x+cam.m[6]*v.y+cam.m[10]*v.z+cam.m[14]);
    if (i==0) return d-.1f;
    if (i==1) return 65535.f-d;
    if (i<4) {
      const float x=cam.m[0]*v.x+cam.m[4]*v.y+cam.m[8]*v.z+cam.m[12];
      return d+(i==2 ? sx : -sx)*x;
    }
    const float y=cam.m[1]*v.x+cam.m[5]*v.y+cam.m[9]*v.z+cam.m[13];
    return d+(i==4 ? sy : -sy)*y;
  };
  auto mezclar=[](const Vert& a,const Vert& b,float t) {
    auto v=[&](const V3& q,const V3& r) { return V3{std::lerp(q.x,r.x,t),std::lerp(q.y,r.y,t),std::lerp(q.z,r.z,t)}; };
    ImU32 col=0;
    for (int j=0;j<4;++j) col|=ImU32(std::lerp(float((a.col>>(j*8))&255),float((b.col>>(j*8))&255),t)+.5f)<<(j*8);
    return Vert{v(a.p,b.p),v(a.n,b.n),{std::lerp(a.uv.x,b.uv.x,t),std::lerp(a.uv.y,b.uv.y,t)},col};
  };
  for (const auto& tr:malla.tris) {
    unsigned any=0, all=63;
    for (const auto& p:tr.p) {
      unsigned mask=0;
      for (int i=0;i<6;++i) if (!(distancia(p,i)>=0.f)) mask|=1u<<i;
      any|=mask; all&=mask;
    }
    if (all) continue;
    if (!any) { recortada.tris.push_back(tr); continue; }
    std::array<Vert,10> a{}, b{};
    int n=3;
    for (int j=0;j<3;++j) a[j]={tr.p[j],tr.n[j],tr.uv[j],tr.col[j]};
    for (int i=0;i<6 && n>=3;++i) if (any&(1u<<i)) {
      int m=0;
      for (int j=0;j<n;++j) {
        const auto& p=a[j]; const auto& q=a[(j+1)%n];
        const float d=distancia(p.p,i), e=distancia(q.p,i);
        if (d>=0) b[m++]=p;
        if ((d>=0)!=(e>=0) && std::isfinite(d) && std::isfinite(e)) b[m++]=mezclar(p,q,d/(d-e));
      }
      a.swap(b); n=m;
    }
    for (int j=1;j+1<n;++j) {
      auto t=tr;
      const int ids[]={0,j,j+1};
      for (int c=0;c<3;++c) {
        const auto& v=a[ids[c]]; t.p[c]=v.p; t.n[c]=v.n; t.uv[c]=v.uv; t.col[c]=v.col;
      }
      recortada.tris.push_back(t);
    }
  }
  PonerT(vis,recortada,tx,{},0.f,1.f,toon,&entorno);
}

void Escena::PonerT(const Camara& cam, const Malla& malla, const std::vector<Tex>& tx, const V3& pos, float giro,
                    float esc, const Toon* toon, const Entorno* entorno) {
  const size_t i0 = tris_.size();
  if (i0 + malla.tris.size() > tris_.capacity())
    tris_.reserve(std::max(i0 + malla.tris.size(), tris_.capacity() * 2));
  const float cg = std::cos(giro), sg = std::sin(giro);
  auto amundo = [&](const V3& v) {
    return V3{pos.x + (v.x * cg + v.z * sg) * esc, pos.y + v.y * esc, pos.z + (-v.x * sg + v.z * cg) * esc};
  };
  auto gira = [&](const V3& n) { return V3{n.x * cg + n.z * sg, n.y, -n.x * sg + n.z * cg}; };
  // normal en el espacio de la vista (filas de la vista del combate: (m0 m4 m8), (m1 m5 m9), (m2 m6 m10); delante -z)
  auto vista = [&](const V3& n) {
    return V3{cam.m[0] * n.x + cam.m[4] * n.y + cam.m[8] * n.z, cam.m[1] * n.x + cam.m[5] * n.y + cam.m[9] * n.z,
              cam.m[2] * n.x + cam.m[6] * n.y + cam.m[10] * n.z};
  };
  // luz de B3 en vista (la de los iconos, memoria b3hd-toon-render), o la del combate si la vista previa la pide
  const V3 kLuz = toon && g_luz_combate ? g_luz_combate->luz : V3{-0.4512f, 0.5514f, 0.7018f};
  auto tonado = [](ImU32 c, float f) {
    auto ch = [&](int s) { return ImU32(std::clamp(float((c >> s) & 0xFF) * f, 0.0f, 255.0f)) << s; };
    return ch(0) | ch(8) | ch(16) | (c & 0xFF000000u);
  };
  // R15: los triangulos sin textura (y el borde toon) se prueban contra el z-buffer con una textura blanca
  const bool prof_sin_tex = cam.za > 0 && EstadoProfundidad() >= 1;
  const float foco = cam.Foco();   // una vez por modelo (antes: una tan por vertice y otra por su profundidad)
  const ImVec2 ds = ImGui::GetIO().DisplaySize;
  for (const Malla::Tri& tr : malla.tris) {
    Tri tp;
    V3 mundo[3];   // los vertices ya colocados: la niebla, el borde y las caras de espaldas usan los mismos
    bool ok = true;
    float ks = 0;
    // DS179: centro en mundo del triangulo (media de sus 3 vertices ya colocados). Lo usa la prueba de tapado para
    // exigir que el triangulo este DENTRO de la esfera del luchador en 3D, no solo dentro de su circulo en pantalla.
    V3 wm{};
    for (int c = 0; c < 3 && ok; ++c) {
      float k = 0;
      const V3 w = mundo[c] = amundo(tr.p[c]);
      wm.x += w.x, wm.y += w.y, wm.z += w.z;
      ok = cam.P(w, tp.p[c], k, foco);
      ks += k;
      tp.uv[c] = tr.uv[c];
      tp.z[c] = ok ? cam.Prof(k, foco) : -1.0f;
    }
    // detras de la camara: Camara::P ya corta en el plano cercano (z de vista > -1). Antes tambien se quitaba lo que daba
    // mas de 45 px por unidad (a menos de ~19 de la camara del combate): el disco recien lanzado (R13) no se veia.
    if (!ok) continue;
    if (toon && toon->recortar) {
      const float m = 0.05f * ds.y;   // margen: el borde toon sobresale un poco de su triangulo
      auto fuera = [&](auto f) { return f(tp.p[0]) && f(tp.p[1]) && f(tp.p[2]); };
      if (fuera([&](const ImVec2& q) { return q.x < -m; }) || fuera([&](const ImVec2& q) { return q.x > ds.x + m; }) ||
          fuera([&](const ImVec2& q) { return q.y < -m; }) || fuera([&](const ImVec2& q) { return q.y > ds.y + m; }))
        continue;
    }
    tp.w = {wm.x / 3.0f, wm.y / 3.0f, wm.z / 3.0f};
    tp.k = entorno && entorno->fondo ? -1.f : ks / 3.0f;
    tp.tex = tr.tex >= 0 && tr.tex < int(tx.size()) && tx[size_t(tr.tex)] ? tx[size_t(tr.tex)].id() : ImTextureID{};
    tp.prof = tp.tex ? tx[size_t(tr.tex)].prof : prof_sin_tex;
    tp.tapable = tapable_;   // DS179: la aureola (parte del luchador) no la tapa el propio luchador
    tp.col = tr.trans && !tr.suma ? IM_COL32(255, 255, 255, 110) : IM_COL32_WHITE;
    tp.vcol = tr.con_color;
    tp.suma = tr.suma;
    for (int c = 0; c < 3; ++c) tp.cols[c] = tr.col[c];
    if (tr.suma) {   // G1572: ALPHA 0x48 = Cs*As + Cd; As incluye el alfa del material de la parte
      auto pesa = [&](ImU32 c) { return (c & 0x00FFFFFFu) | (ImU32(float(c >> 24) * tr.mat_a + 0.5f) << 24); };
      tp.col = pesa(tp.col);
      for (int c = 0; c < 3; ++c) tp.cols[c] = pesa(tp.cols[c]);
    }
    auto luz_cine=[&](int c) {
      std::array<float,3> v{1.f,1.f,1.f};
      if (!entorno || entorno->sin_luz) return v;
      const auto n=gira(tr.n[c]);
      if (n.x==0 && n.y==0 && n.z==0) return v;
      v=entorno->ambiente;
      for (int l=0;l<2;++l) {
        const auto& d=entorno->dir[l];
        const float f=std::max(0.f,-(n.x*d[0]+n.y*d[1]+n.z*d[2]));
        for (int i=0;i<3;++i) v[i]+=f*entorno->luz[l][i];
      }
      return v;
    };
    auto color_cine=[&](int c,ImU32 base) {
      const auto v=luz_cine(c);
      auto ch=[&](int i) { return int(std::clamp(float((base>>(8*i))&255)*v[i],0.f,255.f)); };
      return IM_COL32(ch(0),ch(1),ch(2),base>>24);
    };
    // La niebla exacta del GS necesita la muestra de textura. En ImGui usamos
    // una segunda mezcla por vertice solo para superficies opacas.
    if (entorno && entorno->niebla && (!tp.tex || toon) && !tr.trans && !entorno->fondo &&
        (!tr.con_color || ((tr.col[0]&tr.col[1]&tr.col[2])>>24)==255)) {
      const auto rgb=entorno->color;
      for (int c=0;c<3;++c) {
        const V3& w=mundo[c];
        const float d=-(cam.m[2]*w.x+cam.m[6]*w.y+cam.m[10]*w.z+cam.m[14]);
        const auto ds=entorno->distancia, a=entorno->densidad;
        const float f=std::clamp((d-ds[0])/(ds[1]-ds[0]),0.f,1.f);
        tp.fog[c]=IM_COL32(int(rgb[0]*255),int(rgb[1]*255),int(rgb[2]*255),int(a[0]+(a[1]-a[0])*f));
      }
    }
    if (entorno && !toon) {
      tp.vcol=true;
      for (int c=0;c<3;++c) tp.cols[c]=color_cine(c,tr.con_color ? tr.col[c] : tp.col);
    }
    if (toon) {
      // toon: 3 tonos por vertice segun n.l en vista; y el borde: si la cara mira hacia atras (normal media en vista con
      // z < 0), una copia empujada `borde` por las normales, negra y un poco mas lejos (se pinta antes)
      V3 ng[3], nv[3];   // normal girada y en vista
      float luz[3];
      float zm = 0;
      bool normales = true;
      for (int c = 0; c < 3; ++c) {
        const bool con_n = tr.n[c].x != 0 || tr.n[c].y != 0 || tr.n[c].z != 0;
        normales = normales && con_n;
        nv[c] = vista(ng[c] = gira(tr.n[c]));
        zm += nv[c].z;
        const float d = nv[c].x * kLuz.x + nv[c].y * kLuz.y + nv[c].z * kLuz.z;
        luz[c] = 0.5f + 0.5f * d;
        // sin normal (aros, monedas y nave de IW: vtype 0x36/0xB6, sin el bit 1): su color, sin tono ni borde
        const float f = !con_n ? 1.0f : d > toon->cortes[0] ? toon->tonos[0] : d > toon->cortes[1] ? toon->tonos[1] : toon->tonos[2];
        tp.cols[c] = entorno ? color_cine(c,tr.con_color ? tr.col[c] : tp.col)
                              : tonado(tr.con_color ? tr.col[c] : tp.col, f);
      }
      tp.vcol = true;
      if (normales && zm < 0 && !tr.trans && toon->borde > 0) {
        Tri b;
        bool okb = true;
        for (int c = 0; c < 3 && okb; ++c) {
          const V3 &n = ng[c], &w = mundo[c];
          float k;
          okb = cam.P(V3{w.x + n.x * toon->borde * esc, w.y + n.y * toon->borde * esc, w.z + n.z * toon->borde * esc},
                      b.p[c], k, foco);
          b.z[c] = okb ? cam.Prof(k, foco) : -1.0f;
        }
        // por el mismo camino que su triangulo: con camara sin profundidad (za = 0, p. ej. la de R2 para Shenron) el borde
        // iba con AddTriangleFilled entre triangulos de vertices empaquetados (R15) y salian abanicos por toda la pantalla
        b.prof = tp.prof || prof_sin_tex;
        if (okb) {
          b.k = tp.k * 0.995f;
          b.w = tp.w;   // DS179: el borde pertenece al mismo triangulo (misma prueba de tapado en 3D)
          b.tapable = tp.tapable;
          b.vcol = true;
          b.cols[0] = b.cols[1] = b.cols[2] = IM_COL32(0, 0, 0, 255);
          if ((toon->ligero || toon->borde_tex) && tp.tex) b.tex = tp.tex, b.prof = tp.prof;
          tris_.push_back(b);
        }
      }
      if (toon->sin_traseras && normales && zm < 0 && !tr.trans) {   // de espaldas: sin cortar la rampa
        // ...pero de espaldas DE VERDAD: la cara geometrica (orientada como sus normales) tambien mira hacia atras. Con solo las
        // normales de vertice (suavizadas) se quitaban caras visibles de los pliegues y quedaba su borde: cunas negras (13/11).
        const V3 &a = mundo[0], &b1 = mundo[1], &c1 = mundo[2];
        const V3 e1{b1.x - a.x, b1.y - a.y, b1.z - a.z}, e2{c1.x - a.x, c1.y - a.y, c1.z - a.z};
        V3 nf = vista(V3{e1.y * e2.z - e1.z * e2.y, e1.z * e2.x - e1.x * e2.z, e1.x * e2.y - e1.y * e2.x});
        const V3 ns{nv[0].x + nv[1].x + nv[2].x, nv[0].y + nv[1].y + nv[2].y, nv[0].z + nv[1].z + nv[2].z};
        if (nf.x * ns.x + nf.y * ns.y + nf.z * ns.z < 0) nf = V3{-nf.x, -nf.y, -nf.z};
        if (nf.z < 0) {   // de espaldas: un solo trozo (tramo por luz media), sin cortar. Se ve por los huecos de la ropa
          const auto* tr2 = (toon->rampa && tr.tex >= 0 && size_t(tr.tex) < toon->rampa->size()) ? &(*toon->rampa)[size_t(tr.tex)] : nullptr;
          if (tr2 && tr2->size() > 1) {
            float l = 0;
            for (int c = 0; c < 3; ++c) l += (0.5f + 0.5f * (nv[c].x * kLuz.x + nv[c].y * kLuz.y + nv[c].z * kLuz.z)) / 3.0f;
            size_t s2 = 0;
            while (s2 + 1 < tr2->size() && l >= (*tr2)[s2 + 1].first) ++s2;
            const int ti = (*tr2)[s2].second;
            if (ti >= 0 && ti < int(tx.size()) && tx[size_t(ti)]) tp.tex = tx[size_t(ti)].id();
            tp.vcol = false;
          }
          tris_.push_back(tp);
          continue;
        }
      }
      // rampa de B3: el triangulo cortado por los cambios de tramo, cada trozo con la textura cocida de su tramo
      const auto* tramos = (toon->rampa && normales && !tr.trans && tr.tex >= 0 && size_t(tr.tex) < toon->rampa->size())
                               ? &(*toon->rampa)[size_t(tr.tex)] : nullptr;
      if (!entorno && tramos && tramos->size() > 1 && toon->ligero) {
        float l = 0;
        for (int c = 0; c < 3; ++c) l += (0.5f + 0.5f * (nv[c].x * kLuz.x + nv[c].y * kLuz.y + nv[c].z * kLuz.z)) / 3.0f;
        size_t s = 0;
        while (s + 1 < tramos->size() && l >= (*tramos)[s + 1].first) ++s;
        const int ti = (*tramos)[s].second;
        if (ti >= 0 && ti < int(tx.size()) && tx[size_t(ti)]) tp.tex = tx[size_t(ti)].id();
        tp.vcol = false;
        tris_.push_back(tp);
        continue;
      }
      if (!entorno && tramos && tramos->size() > 1) {
        struct Pt { ImVec2 p, uv; float z, l; };
        auto mezcla = [](const Pt& a, const Pt& b, float t) {
          return Pt{ImVec2(a.p.x + (b.p.x - a.p.x) * t, a.p.y + (b.p.y - a.p.y) * t),
                    ImVec2(a.uv.x + (b.uv.x - a.uv.x) * t, a.uv.y + (b.uv.y - a.uv.y) * t), a.z + (b.z - a.z) * t,
                    a.l + (b.l - a.l) * t};
        };
        // poligono convexo en un array fijo (un triangulo cortado por 2 planos: <= 5 vertices); sin memoria dinamica por triangulo
        struct Poli { Pt v[8]; int n = 0; };
        // recorte de un poligono por l >= x (arriba = true) o l < x
        auto corta = [&](const Poli& in, float x, bool arriba) {
          Poli out;
          for (int i = 0; i < in.n; ++i) {
            const Pt& a = in.v[i];
            const Pt& b = in.v[i + 1 == in.n ? 0 : i + 1];
            const bool da = arriba ? a.l >= x : a.l < x, db = arriba ? b.l >= x : b.l < x;
            if (da) out.v[out.n++] = a;
            if (da != db && std::fabs(b.l - a.l) > 1e-9f) out.v[out.n++] = mezcla(a, b, (x - a.l) / (b.l - a.l));
          }
          return out;
        };
        const bool atajo = std::isfinite(luz[0]) && std::isfinite(luz[1]) && std::isfinite(luz[2]);
        const float lmin = atajo ? std::min({luz[0], luz[1], luz[2]}) : 0.0f;
        const float lmax = atajo ? std::max({luz[0], luz[1], luz[2]}) : 0.0f;
        for (size_t s = 0; s < tramos->size(); ++s) {
          const int ti = (*tramos)[s].second;
          const bool hay_inf = s > 0, hay_sup = s + 1 < tramos->size();
          const float inf = hay_inf ? (*tramos)[s].first : 0.0f;
          const float sup = hay_sup ? (*tramos)[s + 1].first : 0.0f;
          if (atajo && hay_inf && lmax < inf) continue;
          const bool cortar_inf = hay_inf && !(atajo && lmin >= inf);
          // Los extremos originales solo aplican al segundo plano si el
          // primero no recortó. Los cruces conservan el cálculo original.
          const bool limites_validos = atajo && !cortar_inf;
          if (limites_validos && hay_sup && lmin >= sup) continue;
          // Sin cruces: el recorte sólo copiaría los tres vértices en el mismo orden.
          // No suponer que los umbrales de una malla externa están ordenados.
          if (limites_validos && (!hay_sup || lmax < sup)) {
            Tri q = tp;
            if (ti >= 0 && ti < int(tx.size()) && tx[size_t(ti)]) q.tex = tx[size_t(ti)].id();
            q.vcol = false;
            tris_.push_back(q);
            continue;
          }
          Poli poli;
          // Materializar el poligono solo cuando haya que recortar.
          for (int c = 0; c < 3; ++c) poli.v[poli.n++] = {tp.p[c], tp.uv[c], tp.z[c], luz[c]};
          if (cortar_inf) poli = corta(poli, inf, true);
          if (hay_sup && cortar_inf && poli.n >= 3) {
            // Después del primer corte cuentan los valores interpolados (redondeo).
            bool fuera = true;
            for (int j = 0; j < poli.n; ++j) fuera &= poli.v[j].l >= sup;
            if (fuera) continue;
          }
          if (hay_sup && poli.n >= 3) poli = corta(poli, sup, false);
          if (poli.n < 3) continue;
          Tri q = tp;
          q.tex = ti >= 0 && ti < int(tx.size()) && tx[size_t(ti)] ? tx[size_t(ti)].id() : tp.tex;
          q.vcol = false;
          for (int k = 1; k + 1 < poli.n; ++k) {
            const Pt* tri3[3] = {&poli.v[0], &poli.v[k], &poli.v[k + 1]};
            for (int c = 0; c < 3; ++c) q.p[c] = tri3[c]->p, q.uv[c] = tri3[c]->uv, q.z[c] = tri3[c]->z;
            tris_.push_back(q);
          }
        }
        continue;
      }
    }
    tris_.push_back(tp);
  }
  // Brillo HD de borde del combate, sumado encima: x = |N.V|, 0,5 (1-x)^2 + 1 si (1-x)^6 >= 0,5. Segunda pasada: con
  // la misma k, el orden de pintor (estable) lo deja justo sobre su triangulo y debajo de los de delante.
  if (toon && g_luz_combate && g_luz_combate->brillo > 0) {
    static const Tex blanco = [] {
      P::Imagen im;
      im.w = im.h = 1;
      im.rgba = {255, 255, 255, 255};
      return Crear(im, false);
    }();
    constexpr float kEscalon = 1.0f - 0.890899f;   // (1-x)^6 = 0,5
    // La coordenada U interpola el coseno con signo. El muestreo por píxel evalúa
    // abs, el escalón y el cuadrado DESPUÉS de interpolar. V es la escala del SDK.
    // Sin textura nueva por cuadro ni un corte geométrico por escalón.
    static const auto rampa = []() -> const Tex& {
      static const Tex tex = [] {
        P::Imagen im;
        im.w = 1024;
        im.h = 129;
        im.rgba.resize(4 * im.w * im.h, 255);
        for (int x = 0; x < im.w; ++x) {
          const float c = std::abs(2.f * x / (im.w - 1) - 1.f);
          const float u = 1.f - c;
          const float f = 0.5f*u*u + (u*u*u*u*u*u >= 0.5f ? 1.f : 0.f);
          for (int y = 0; y < im.h; ++y) {
            const float a = std::min(1.f, f*y/32.f);
            im.rgba[4*(y*im.w+x)+3] = uint8_t(a*255.f+0.5f);
          }
        }
        return Crear(im, false, false);
      }();
      return tex;
    };
    const Tex* pixel = g_luz_combate->por_pixel && g_luz_combate->brillo <= 4.f ? &rampa() : nullptr;
    struct Pt { ImVec2 p; float x; };
    struct Poli { Pt v[8]; int n = 0; };
    for (const Malla::Tri& tr : malla.tris) {
      if (!blanco || tr.trans || tr.suma) continue;
      Tri tp;
      Poli t;
      t.n = 3;
      float ks = 0, zm = 0;
      bool ok = true;
      V3 nv[3];
      for (int c = 0; c < 3 && ok; ++c) {
        ok = tr.n[c].x != 0 || tr.n[c].y != 0 || tr.n[c].z != 0;   // el VS no da brillo sin normal
        nv[c] = vista(gira(tr.n[c]));
        zm += nv[c].z;
      }
      if (!ok || zm < -1.5f) continue;   // de espaldas de verdad: lo tapa lo de delante (antes de proyectar)
      for (int c = 0; c < 3 && ok; ++c) {
        float k = 0;
        const V3 w = amundo(tr.p[c]);
        ok = cam.P(w, t.v[c].p, k, foco);
        if (!ok) break;
        ks += k;
        const V3& n = nv[c];
        const V3 p = vista(w);
        const V3 v{-(p.x + cam.m[12]), -(p.y + cam.m[13]), -(p.z + cam.m[14])};
        const float l = std::sqrt((v.x * v.x + v.y * v.y + v.z * v.z) * (n.x * n.x + n.y * n.y + n.z * n.z));
        const float cosine = l > 1e-6f ? (n.x * v.x + n.y * v.y + n.z * v.z) / l : 1.0f;
        t.v[c].x = pixel && *pixel ? cosine : std::fabs(cosine);
      }
      if (!ok) continue;
      tp.k = ks / 3.0f;
      tp.tex = blanco.id();
      tp.tapable = tapable_;
      tp.vcol = true;
      tp.suma = true;
      if (pixel && *pixel) {
        tp.tex = pixel->id();
        const float v = (0.5f + g_luz_combate->brillo*32.f)/129.f;
        for (int c = 0; c < 3; ++c) {
          const float u = (0.5f + (std::clamp(t.v[c].x, -1.f, 1.f)+1.f)*511.5f)/1024.f;
          tp.p[c] = t.v[c].p;
          tp.uv[c] = ImVec2(u,v);
          tp.cols[c] = IM_COL32_WHITE;
          tp.z[c] = -1.f;
        }
        tris_.push_back(tp);
        continue;
      }
      for (int lado = 0; lado < 2; ++lado) {   // 0: dentro del escalon (x <= kEscalon), 1: fuera
        Poli o;
        for (int i = 0; i < t.n; ++i) {
          const Pt& a = t.v[i];
          const Pt& b = t.v[(i + 1) % t.n];
          const bool da = (a.x <= kEscalon) == (lado == 0), db = (b.x <= kEscalon) == (lado == 0);
          if (da) o.v[o.n++] = a;
          if (da != db && std::fabs(b.x - a.x) > 1e-9f) {
            const float f = (kEscalon - a.x) / (b.x - a.x);
            o.v[o.n++] = {ImVec2(a.p.x + (b.p.x - a.p.x) * f, a.p.y + (b.p.y - a.p.y) * f), kEscalon};
          }
        }
        if (o.n < 3) continue;
        ImU32 col[8];
        ImU32 maximo = 0;
        for (int i = 0; i < o.n; ++i) {
          const float u = 1.0f - o.v[i].x;
          const float a = g_luz_combate->brillo * (0.5f * u * u + (lado == 0 ? 1.0f : 0.0f));
          const ImU32 al = ImU32(std::clamp(a, 0.0f, 1.0f) * 255.0f + 0.5f);
          maximo = std::max(maximo, al);
          col[i] = IM_COL32(255, 255, 255, al);
        }
        if (maximo < 8) continue;   // por debajo de 8/255 no se ve y cada trozo cuesta un cambio de mezcla
        for (int k = 1; k + 1 < o.n; ++k) {
          const int ids[3] = {0, k, k + 1};
          for (int c = 0; c < 3; ++c) tp.p[c] = o.v[ids[c]].p, tp.cols[c] = col[ids[c]], tp.uv[c] = ImVec2(0.5f, 0.5f), tp.z[c] = -1.0f;
          tris_.push_back(tp);
        }
      }
    }
  }
  if (toon && toon->agrupar && tris_.size() > i0) {   // la pieza entera va junta en el orden de pintor (ver Toon::agrupar)
    float kc = 0;
    for (size_t i = i0; i < tris_.size(); ++i) kc += tris_[i].k;
    kc /= float(tris_.size() - i0);
    for (size_t i = i0; i < tris_.size(); ++i) tris_[i].k = kc + (tris_[i].k - kc) * 1e-3f;
  }
}
// Oclusion por el luchador: sus 22 esferas de cuerpo (las de los golpes del juego: centros X+1616 + 16 i, radios
// [[X+2996] + 24 + 4 i], gigantes.cpp). DS179: se guarda tambien la esfera en MUNDO y la prueba exige que el
// triangulo este dentro de ella en 3D, no solo dentro de su circulo en pantalla: con solo el circulo, un objeto
// pegado al borde (la aureola, a 4,19 del centro de la cabeza con radio 3,2) caia dentro del 30 % de mas y se
// borraba entero segun el cuadro. ponytail: sin el z-buffer del juego el escenario de B3 no tapa los modelos.
void Escena::Tapar(const Camara& cam, uint8_t* base, uint32_t x) {
  tapas_.clear();
  const uint32_t rt = REX_LOAD_U32(x + 2996);
  for (uint32_t i = 0; i < 22; ++i) {
    const uint32_t a = x + 1616 + 16 * i;
    const V3 c{LoadF(base, a), LoadF(base, a + 4), LoadF(base, a + 8)};
    const float r = rt ? LoadF(base, rt + 24 + 4 * i) : 0.0f;
    Tapa tp;
    if (r <= 0.0f || r > 20.0f || !cam.P(c, tp.c, tp.k)) continue;
    tp.r = r * 1.3f * tp.k;   // circulo en pantalla: un poco mas (el pelo y la ropa salen de las esferas)
    // DS179: la esfera en MUNDO va con su radio DE VERDAD: el 1,3 de arriba es solo el alcance en pantalla. Con el
    // 1,3 tambien en 3D, la esfera del cuello (3,5 -> 4,55) llegaba a la aureola (4,19 sobre la cabeza) y la borraba;
    // con el radio real, lo que se tapa esta dentro del cuerpo del luchador y no al lado.
    tp.c3 = c, tp.r3 = r;
    tapas_.push_back(tp);
  }
}
// R15: media precision (IEEE 754 binary16) para empaquetar las UV; sin subnormales (|x| < 6e-5 = 0) ni infinitos.
static uint16_t Media(float f) {
  uint32_t x;
  std::memcpy(&x, &f, 4);
  const uint32_t s = (x >> 16) & 0x8000u, m = x & 0x7FFFFFu;
  const int e = int((x >> 23) & 0xFF) - 127 + 15;
  if (e <= 0) return uint16_t(s);
  if (e >= 31) return uint16_t(s | 0x7BFFu);
  const uint32_t h = (uint32_t(e) << 10 | m >> 13) + ((m >> 12) & 1u);   // redondeo al mas cercano
  return uint16_t(s | std::min(h, 0x7BFFu));
}
// u = las dos mitades (u abajo, v arriba), v = la profundidad del juego (dbz3_ui_depth.vs del SDK)
ImVec2 Empaquetar(ImVec2 uv, float z) {   // IW-FX-LAVADO2: tambien la usa iw_ame.h (efectos con prueba de Z)
  const uint32_t p = uint32_t(Media(uv.x)) | (uint32_t(Media(uv.y)) << 16);
  float u;
  std::memcpy(&u, &p, 4);
  return ImVec2(u, z);
}
// Las dos opciones dan la misma lista de dibujo byte a byte (cotejado en Tactics y en el banco de RENDIMIENTO 26/12): para todos.
void Escena::Pintar(ImDrawList* dl) { Pintar(dl, true, true); }

void Escena::Pintar(ImDrawList* dl, bool radix_un_barrido, bool reservar_tramos) {
  // Indices de ImGui de 16 bits: una lista de dibujo pasada de 65535 vertices da la vuelta y une vertices que no son
  // (abanicos enormes por toda la pantalla: el Shenron de B2 con el borde toon, 11325 triangulos + bordes, medido).
  // Si no caben en la lista que se da, TODO el cuadro va en tandas consecutivas del orden de pintor (de lejos a cerca),
  // cada una en su propia ventana de ImGui sin entrada ni fondo (cada ventana tiene su lista y su buffer de vertices);
  // las ventanas se dibujan en el orden en que se crean (sin NoBringToFrontOnFocus: con esa bandera ImGui las mete al FONDO de
  // la pila y salen al reves). Sin tirar nada: antes se perdian los bordes y los lejanos.
  // vertices de cada triangulo: 3 por PrimReserve (con textura o con profundidad); AddTriangleFilled (sin textura: los bordes toon) con el
  // antialiasing de relleno de ImGui saca 6 (los 3 y su franja). Medido: con 3 por triangulo los bordes hacian dar la vuelta a los indices.
  const size_t sin_tex = (dl->Flags & ImDrawListFlags_AntiAliasedFill) ? 6 : 3;
  auto tiene_fog=[](const Tri& t) { return ((t.fog[0]|t.fog[1]|t.fog[2])>>24)!=0; };
  auto coste = [&](const Tri& t) { return (t.prof || t.tex ? size_t(3) : sin_tex)+(tiene_fog(t) ? 3 : 0); };
  const bool offsets = (dl->Flags & ImDrawListFlags_AllowVtxOffset) != 0;
  const size_t inicial = offsets ? size_t(dl->VtxBuffer.Size) : size_t(dl->_VtxCurrentIdx);
  size_t vert = inicial;
  // Una sola lectura secuencial de los Tri para presupuesto, claves e histogramas.
  // El radix estable mantiene los empates (incluido el brillo) sin mover geometría.
  const size_t n = tris_.size();
  size_t indices = 0;
  // PintarSinAA: detectar durante la lectura secuencial si todas las caras
  // admiten el mismo emisor. El clip no cambia dentro de pinta().
  bool simple = n > 1 && sin_tex == 3 && tapas_.empty();
  bool necesita_blanca = false;
  orden_.resize(n);
  if (n == 1) {
    orden_[0] = 0;
    vert += coste(tris_[0]);
    indices = coste(tris_[0]) + ((!tris_[0].prof && !tris_[0].tex && sin_tex == 6) ? 15 : 0);
  } else if (n) {
    claves_.resize(n);
    uint32_t cuenta[2048 + 2048 + 1024] = {};
    uint32_t varia = 0;
    bool ordenado = radix_un_barrido;
    for (size_t i = 0; i < n; ++i) {
      const Tri& t = tris_[i];
      const size_t v = coste(t);
      simple &= !t.prof && !t.suma && v == 3 && (t.tex || t.vcol);
      necesita_blanca |= !t.tex;
      vert += v;
      // AddTriangleFilled con AA: 3 interiores y tres quads de franja.
      indices += v + ((!t.prof && !t.tex && sin_tex == 6) ? 15 : 0);
      uint32_t u;
      std::memcpy(&u, &t.k, 4);
      const uint32_t k = u ^ ((u >> 31) ? 0xFFFFFFFFu : 0x80000000u);
      claves_[i] = k;
      varia |= k ^ claves_[0];
      if (ordenado && i && k < claves_[i - 1]) ordenado = false;
      ++cuenta[k & 2047u];
      ++cuenta[2048 + ((k >> 11) & 2047u)];
      ++cuenta[4096 + (k >> 22)];
    }
    // El primer origen de índices es implícito. No escribir claves tras el último dígito.
    if (!varia || ordenado) {
      for (size_t i = 0; i < n; ++i) orden_[i] = uint32_t(i);
    } else {
      orden_aux_.resize(n);
      claves_aux_.resize(n);
      bool primero = true;
      for (int sh = 0; sh <= 22; sh += 11) {
        if (!((varia >> sh) & 2047u)) continue;
        auto* pos = cuenta + (sh / 11) * 2048;
        uint32_t ini = 0;
        const int limite = sh == 22 ? 1024 : 2048;
        for (int b = 0; b < limite; ++b) {
          const uint32_t cantidad = pos[b];
          pos[b] = ini;
          ini += cantidad;
        }
        const bool ultimo = sh == 22 || !(varia >> (sh + 11));
        for (size_t i = 0; i < n; ++i) {
          const uint32_t k = claves_[i];
          const uint32_t destino = pos[(k >> sh) & 2047u]++;
          orden_aux_[destino] = primero ? uint32_t(i) : orden_[i];
          if (!ultimo) claves_aux_[destino] = k;
        }
        primero = false;
        orden_.swap(orden_aux_);
        if (!ultimo) claves_.swap(claves_aux_);
      }
    }
  }
  vertices_ = vert;
  tandas_ = 1;
  static Tex blanca;                            // 1x1 blanca para los triangulos sin textura con profundidad
  static Tex blanca_color;                      // 1x1 blanca para interpolar el color por vertice sin textura
  const bool alfa_vertice = REXCVAR_GET(dbz3_ps2_alfa_vertice);
  static bool dicho_alfa = false;
  if (alfa_vertice && !dicho_alfa) {
    dicho_alfa = true;
    REXLOG_INFO("dbz3 ps2: alfa por vertice activo (dbz3_ps2_alfa_vertice)");
  }
  if (simple && necesita_blanca) {
    if (alfa_vertice && !blanca_color) {
      P::Imagen im;
      im.w = im.h = 1;
      im.rgba = {255, 255, 255, 255};
      blanca_color = Crear(im, false);
    }
    simple = alfa_vertice && blanca_color;
  }
  bool pedir = false;
  auto pinta = [&](ImDrawList* dl, size_t i0, size_t i1) {
  // la textura se cambia solo cuando cambia (un Push/Pop por triangulo abria una orden de dibujo por triangulo)
  ImTextureID puesta{};
  bool hay = false;
  auto usa = [&](ImTextureID id) {
    if (hay && puesta == id) return;
    if (hay) dl->_SetTexture(id);   // cambiar el tope propio sin intercalar la textura de la fuente
    else dl->PushTextureID(id);
    puesta = id, hay = true;
  };
  auto suelta = [&] {
    if (hay) dl->PopTextureID();
    hay = false;
  };
  if (simple) {
    // Solo corridas contiguas. PrimReserve reinicia VtxOffset al comienzo de
    // la corrida si no cabe entera: no partir un comando por el limite de 16 bits.
    const ImTextureID blanco = necesita_blanca ? blanca_color.id() : ImTextureID{};
    constexpr size_t max_tris = sizeof(ImDrawIdx) == 2 ? 65535 / 3 : INT_MAX / 3;
    for (size_t it = i0; it < i1;) {
      const auto tex = tris_[orden_[it]].tex;
      size_t fin = it + 1;
      const size_t limite = it + std::min(max_tris, i1 - it);
      while (fin < limite && tris_[orden_[fin]].tex == tex) ++fin;
      usa(tex ? tex : blanco);
      const int nv = int(fin - it) * 3;
      dl->PrimReserve(nv, nv);
      auto* vtx = dl->_VtxWritePtr;
      auto* idx = dl->_IdxWritePtr;
      unsigned base = dl->_VtxCurrentIdx;
      for (; it < fin; ++it, vtx += 3, idx += 3, base += 3) {
        const Tri& t = tris_[orden_[it]];
        for (int c = 0; c < 3; ++c) {
          idx[c] = ImDrawIdx(base + c);
          vtx[c].pos = t.p[c];
          vtx[c].uv = tex ? t.uv[c] : ImVec2(0.5f, 0.5f);
          vtx[c].col = t.vcol ? t.cols[c] : t.col;
        }
      }
      dl->_VtxCurrentIdx = base;
      dl->_IdxWritePtr = idx;
      dl->_VtxWritePtr = vtx;
    }
    pintados_ += i1 - i0;
    suelta();
    return;
  }
  bool en_suma = false;   // G1572: ALPHA 0x48 del #AMO (Cs*As + Cd) por triangulo marcado
  for (size_t it = i0; it < i1; ++it) {
    const Tri& tp = tris_[orden_[it]];
    if (tp.suma != en_suma) {
      en_suma = tp.suma;
      dl->AddCallback(en_suma ? rex::ui::kImDrawBlendAdditive : rex::ui::kImDrawBlendAlpha, nullptr);
    }
    if (reservar_tramos && tapas_.empty() && tp.tex && (tp.prof || !tiene_fog(tp))) {   // con profundidad la niebla no se pinta
      // No reagrupar: solo reservar de una vez los triángulos consecutivos de
      // la misma orden de dibujo. En el límite de VtxOffset, dejar que la ruta
      // original abra el siguiente rango en exactamente el mismo triángulo.
      constexpr size_t kMaxTramo = 256;
      size_t max_tramo = std::min(kMaxTramo, i1 - it);
      if (sizeof(ImDrawIdx) == 2 && (dl->Flags & ImDrawListFlags_AllowVtxOffset))
        max_tramo = std::min(max_tramo, size_t(65535u - dl->_VtxCurrentIdx) / 3);
      size_t fin = it + 1;
      for (; fin < it + max_tramo; ++fin) {
        const Tri& q = tris_[orden_[fin]];
        if (q.tex != tp.tex || q.prof != tp.prof || q.suma != en_suma || (!q.prof && tiene_fog(q))) break;
      }
      if (fin > it + 1) {
        usa(tp.tex);
        const int n = int((fin - it) * 3);
        dl->PrimReserve(n, n);
        pintados_ += fin - it;
        for (; it < fin; ++it) {
          const Tri& q = tris_[orden_[it]];
          pedir |= q.prof && q.z[0] >= 0;
          for (int c = 0; c < 3; ++c)
            dl->PrimVtx(q.p[c], q.prof ? Empaquetar(q.uv[c], q.z[c]) : q.uv[c], q.vcol ? q.cols[c] : q.col);
        }
        --it;
        continue;
      }
    }
    const bool probado = tp.prof && tp.z[0] >= 0;
    pedir |= probado;
    const float cx = (tp.p[0].x + tp.p[1].x + tp.p[2].x) / 3.0f, cy = (tp.p[0].y + tp.p[1].y + tp.p[2].y) / 3.0f;
    bool tapado = false;
    // las esferas siguen (coordinador, 2026-10-16: respaldo hasta probar el z-buffer en todos los modos); con el z-buffer
    // solo sobran alrededor del luchador. DS179: ademas del circulo en pantalla, el triangulo tiene que estar DENTRO de
    // la esfera en 3D: un objeto pegado por fuera de la cabeza (la aureola) caia dentro del circulo y desaparecia.
    static const bool sin_esferas = std::getenv("DBZ3_ZBUF_SIN_ESFERAS") != nullptr;   // prueba: solo el z-buffer
    if (tp.tapable && !(sin_esferas && probado))
    for (const Tapa& t : tapas_)
      if (tp.k < t.k && (cx - t.c.x) * (cx - t.c.x) + (cy - t.c.y) * (cy - t.c.y) < t.r * t.r &&
          (tp.w.x - t.c3.x) * (tp.w.x - t.c3.x) + (tp.w.y - t.c3.y) * (tp.w.y - t.c3.y) +
                  (tp.w.z - t.c3.z) * (tp.w.z - t.c3.z) <
              t.r3 * t.r3)
        tapado = true;
    if (tapado) {
      ++ocultos_;
      continue;
    }
    ++pintados_;
    auto niebla_cine=[&] {
      if (!tiene_fog(tp)) return;
      if (!blanca_color) {
        P::Imagen im; im.w=im.h=1; im.rgba={255,255,255,255};
        blanca_color=Crear(im,false);
      }
      if (blanca_color) {
        usa(blanca_color.id());
        dl->PrimReserve(3,3);
        for (int c=0;c<3;++c) dl->PrimVtx(tp.p[c],{0.5f,0.5f},tp.fog[c]);
      }
    };
    if (tp.prof) {
      if (!tp.tex && !blanca) {
        P::Imagen im;
        im.w = im.h = 1;
        im.rgba = {255, 255, 255, 255};
        blanca = Crear(im, true);
      }
      const ImTextureID id = tp.tex ? tp.tex : blanca.id();
      if (id) {
        usa(id);
        dl->PrimReserve(3, 3);
        for (int c = 0; c < 3; ++c) {
          const ImU32 col = !tp.tex ? (tp.vcol ? (alfa_vertice ? tp.cols[c] : tp.cols[0]) : IM_COL32(200, 200, 200, 255))
                                    : tp.vcol ? tp.cols[c] : tp.col;
          dl->PrimVtx(tp.p[c], Empaquetar(tp.tex ? tp.uv[c] : ImVec2(0.5f, 0.5f), tp.z[c]), col);
        }
        continue;
      }
    }
    if (!tp.tex) {
      // F7: con el ajuste encendido, un triangulo sin textura y con color por vertice va por una textura blanca de
      // 1x1 para que el color (y su alfa) se interpole entre los tres vertices; sin el, color plano del primero.
      if (alfa_vertice && tp.vcol) {
        if (!blanca_color) {
          P::Imagen im;
          im.w = im.h = 1;
          im.rgba = {255, 255, 255, 255};
          blanca_color = Crear(im, false);
        }
        if (blanca_color) {
          usa(blanca_color.id());
          dl->PrimReserve(3, 3);
          for (int c = 0; c < 3; ++c)
            dl->PrimVtx(tp.p[c], ImVec2(0.5f, 0.5f), tp.cols[c]);
          niebla_cine();
          continue;
        }
      }
      suelta();
      dl->AddTriangleFilled(tp.p[0], tp.p[1], tp.p[2], tp.vcol ? tp.cols[0] : IM_COL32(200, 200, 200, 255));
      niebla_cine();
      continue;
    }
    usa(tp.tex);
    dl->PrimReserve(3, 3);
    for (int c = 0; c < 3; ++c) dl->PrimVtx(tp.p[c], tp.uv[c], tp.vcol ? tp.cols[c] : tp.col);
    niebla_cine();
  }
  if (en_suma) dl->AddCallback(rex::ui::kImDrawBlendAlpha, nullptr);
  suelta();
  };
  // PrimReserve abre otro rango al cruzar 64K: conserva el clip y orden de esta lista.
  if (offsets || vert <= 65535) {
    // reserve no cambia Size ni el rango de índices. Refrescar los punteros si
    // cambia Data, también cuando todas las caras acaben tapadas.
    auto reservar = [](auto& buf, auto& ptr, size_t extra) {
      const size_t total = size_t(buf.Size) + extra;
      if (total > size_t(buf.Capacity) && total <= size_t(INT_MAX)) {
        const size_t margen = size_t(buf.Capacity) + size_t(buf.Capacity) / 2;
        buf.reserve(int(std::max(total, std::min(margen, size_t(INT_MAX)))));
        ptr = buf.Data + buf.Size;
      }
    };
    reservar(dl->VtxBuffer, dl->_VtxWritePtr, vert - inicial);
    reservar(dl->IdxBuffer, dl->_IdxWritePtr, indices);
    pinta(dl, 0, tris_.size());
  } else {
    static int cuadro = -1, n_ventana = 0;   // nombre propio por tanda y cuadro: dos Pintar en un cuadro no comparten lista
    if (cuadro != ImGui::GetFrameCount()) cuadro = ImGui::GetFrameCount(), n_ventana = 0;
    tandas_ = 0;
    for (size_t i0 = 0, i1 = 0; i0 < tris_.size(); i0 = i1) {
      if (simple) {
        // Las ventanas de tanda tienen el mismo lienzo y clip. Solo adelantar
        // el corte si el resto sigue cabiendo en el mismo numero de ventanas.
        constexpr size_t capacidad = 65535 / 3;
        i1 = std::min(n, i0 + capacidad);
        if (i1 < n) {
          size_t corte = i1;
          const size_t margen = (capacidad - (n - i1) % capacidad) % capacidad;
          while (i1 - corte < margen && tris_[orden_[corte - 1]].tex == tris_[orden_[i1]].tex) --corte;
          if (tris_[orden_[corte - 1]].tex != tris_[orden_[i1]].tex) i1 = corte;
        }
      } else {
        for (size_t v = 0; i1 < n && v + coste(tris_[orden_[i1]]) <= 65535; ++i1) v += coste(tris_[orden_[i1]]);
      }
      char nombre[32];
      std::snprintf(nombre, sizeof nombre, "##dt_tanda%d", n_ventana++);
      ++tandas_;
      ImGui::SetNextWindowPos(ImVec2(0, 0));
      ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
      ImGui::Begin(nombre, nullptr,
                   ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground |
                       ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
      pinta(ImGui::GetWindowDrawList(), i0, i1);
      ImGui::End();
    }
    static int dicho = 0;
    if (dicho != tandas_) {
      dicho = tandas_;
      REXLOG_INFO("dbz3 ps2: {} triangulos, {} vertices no caben en una lista: {} tandas, descartados 0", tris_.size(), vert, tandas_);
    }
  }
  // El SDK copia el z-buffer de cada cuadro solo desde que alguien lo pide. ponytail: se queda pedido toda la sesion
  // (una copia de la profundidad por cuadro, barata); apagarlo al salir del minijuego si algun dia cuenta.
  // Sonda (DBZ3_ZBUF_TRAZA=1): cada 2 s, estado y profundidad de un vertice de un triangulo probado (frente R15).
  static const bool traza = std::getenv("DBZ3_ZBUF_TRAZA") != nullptr;
  static int vez = 0;
  if (traza && ++vez % 120 == 0) {
    size_t np = 0, nz = 0;
    for (const Tri& tp : tris_) np += tp.prof, nz += tp.prof && tp.z[0] >= 0;
    REXLOG_INFO("ps2: zbuf estado {} ('{}') triangulos {} con prof {} con z {}", EstadoProfundidad(),
                rex::cvar::GetFlagByName("dbz3_ui_depth_estado"), tris_.size(), np, nz);
    for (const Tapa& t : tapas_)   // esferas del luchador: centro en pantalla y px por unidad (d = f / k)
      REXLOG_INFO("ps2: zbuf luchador ({:.0f}, {:.0f}) k {:.3f}", t.c.x, t.c.y, t.k);
  }
  if (traza && vez % 120 == 0)
    for (const Tri& tp : tris_)
      if (tp.prof && tp.z[0] >= 0) {
        REXLOG_INFO("ps2: zbuf estado {} vertice ({:.0f}, {:.0f}) z {:.6f} k {:.2f}", EstadoProfundidad(), tp.p[0].x,
                    tp.p[0].y, tp.z[0], tp.k);
        break;
      }
  static const bool sonda_pantalla = std::getenv("DBZ3_ZBUF_DEBUG") != nullptr;   // con el SDK en modo sonda
  if (sonda_pantalla && !blanca) {
    P::Imagen im;
    im.w = im.h = 1;
    im.rgba = {255, 255, 255, 255};
    blanca = Crear(im, true);
  }
  if (sonda_pantalla && blanca) {   // toda la pantalla: el color es la profundidad de la escena (r + g / 255)
    const ImVec2 t = ImGui::GetIO().DisplaySize;
    const ImVec2 q[4] = {{0, 0}, {t.x, 0}, {t.x, t.y}, {0, t.y}};
    dl->PushTextureID(blanca.id());
    dl->PrimReserve(6, 6);
    for (int i : {0, 1, 2, 0, 2, 3}) dl->PrimVtx(q[i], Empaquetar(ImVec2(0.5f, 0.5f), 0.0f), IM_COL32_WHITE);
    dl->PopTextureID();
  }
  static bool pedido = false;
  if (pedir && !pedido) pedido = rex::cvar::SetFlagByName("dbz3_ui_depth", "true");
}

}  // namespace dbz3::ps2
