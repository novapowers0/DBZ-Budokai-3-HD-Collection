// dbz3 - Rayos del aura en azul, como en el anime (24/12/2026, opcional).
// Fichero de aura = #AMB{AMB0, AMB1}; AMB1: hijo 0 = #AZT (la textura numero 0 es el rayo amarillo), 9 = particula de
// los rayos de Super Saiyan 2/3 y Majin, 15 = la de Super Saiyan 4, 10 = su malla comun. El amarillo no tiene azul que
// multiplicar: la textura pasa a casi blanca y el color lo pone cada particula (el 4 conserva su amarillo y naranja).
#include "eu_map.h"
#include "generated/dbz3_init.h"
#include "guest_region.h"

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include <algorithm>
#include <bit>
#include <cstdlib>
#include <cstring>

REXCVAR_DEFINE_BOOL(dbz3_rayos_azules, false, "DBZ3/Combate",
                    "Rayos azules, como en el anime, en Super Saiyan 2, Super Saiyan 3 y Majin (de serie: amarillos)");

namespace {
constexpr dbz3::GA kAuras = 0x82322AEC;   // puntero a los bloques de 420 B por jugador (sub_820B8820)

struct Pieza { uint32_t dir = 0, tam = 0; };

// Los enlaces son relativos al fichero hasta que el juego lo prepara; despues, direcciones.
uint32_t Dir(uint32_t fichero, uint32_t v) { return !v ? 0 : v < 0x02000000u ? fichero + v : v; }
bool Es(uint8_t* base, uint32_t p, const char* tipo) {   // '#AMB' sin preparar, '!AMB' ya preparado
  return p && std::memcmp(base + p + 1 + REX_PHYS_HOST_OFFSET(p), tipo, 3) == 0;
}
Pieza Hijo(uint8_t* base, uint32_t amb, uint32_t k) {
  if (!Es(base, amb, "AMB") || k >= REX_LOAD_U32(amb + 16)) return {};
  const uint32_t e = Dir(amb, REX_LOAD_U32(amb + 20)) + 16 * k;
  return {Dir(amb, REX_LOAD_U32(e)), REX_LOAD_U32(e + 4)};
}

// Amarillo -> blanco apenas azulado, con el mismo brillo. false = el color no es amarillo (gris u otro tono).
bool Aclara(int& r, int& g, int& b) {
  const int mx = std::max({r, g, b}), mn = std::min({r, g, b});
  if (mx < 16 || (mx - mn) * 8 < mx || b != mn || std::abs(r - g) * 4 > mx) return false;
  const float s = float(mx - mn) / mx, v = float(mx);
  r = int(v * (1 - 0.20f * s)); g = int(v * (1 - 0.10f * s)); b = int(v);
  return true;
}

int TineTextura(uint8_t* base, Pieza z) {
  if (!Es(base, z.dir, "AZT")) return 0;
  const uint32_t n = REX_LOAD_U32(z.dir + 16), idx = Dir(z.dir, REX_LOAD_U32(z.dir + 20));
  for (uint32_t k = 0; k < n && k < 256; ++k) {
    const uint32_t e = Dir(z.dir, REX_LOAD_U32(idx + 4 * k));
    if (!e || REX_LOAD_U32(e) != 0) continue;
    const uint32_t dds = Dir(z.dir, REX_LOAD_U32(e + 0x14)), largo = REX_LOAD_U32(e + 0x18);
    if (!dds || largo <= 128 || largo > 0x100000 || std::memcmp(base + dds + REX_PHYS_HOST_OFFSET(dds), "DDS ", 4)) return 0;
    uint8_t* p = base + dds + REX_PHYS_HOST_OFFSET(dds);
    int cambios = 0;
    if (!std::memcmp(p + 84, "DXT3", 4)) {
      for (uint32_t o = 128; o + 16 <= largo; o += 16)
        for (int c = 8; c <= 10; c += 2) {            // los dos colores de cada bloque (565)
          const int v = p[o + c] | p[o + c + 1] << 8;
          int r = (v >> 11) * 255 / 31, g = (v >> 5 & 63) * 255 / 63, b = (v & 31) * 255 / 31;
          if (!Aclara(r, g, b)) continue;
          const int w = (r * 31 + 127) / 255 << 11 | (g * 63 + 127) / 255 << 5 | (b * 31 + 127) / 255;
          p[o + c] = uint8_t(w); p[o + c + 1] = uint8_t(w >> 8);
          ++cambios;
        }
    } else if (!(p[84] | p[85] | p[86] | p[87]) && p[88] == 32) {
      for (uint32_t o = 128; o + 4 <= largo; o += 4) {   // B, G, R, A
        int b = p[o], g = p[o + 1], r = p[o + 2];
        if (!Aclara(r, g, b)) continue;
        p[o] = uint8_t(b); p[o + 1] = uint8_t(g); p[o + 2] = uint8_t(r);
        ++cambios;
      }
    }
    return cambios;
  }
  return 0;
}

void Colorea(uint8_t* base, Pieza a, const float (&ini)[3], const float (&fin)[3]) {
  if (!Es(base, a.dir, "ACE")) return;
  const uint32_t nodo = Dir(a.dir, REX_LOAD_U32(a.dir + 12));
  if (!nodo || REX_LOAD_U16(nodo + 4) != 2 || REX_LOAD_U16(nodo + 6) != 4) return;   // particula con malla: los rayos
  for (int i = 0; i < 3; ++i) {
    REX_STORE_U32(nodo + 0x80 + 4 * i, std::bit_cast<uint32_t>(ini[i]));
    REX_STORE_U32(nodo + 0x90 + 4 * i, std::bit_cast<uint32_t>(fin[i]));
  }
}
}  // namespace

// Prepara el aura de un jugador: sus texturas aun estan como en el disco. Si el rayo no es amarillo (aura tenida por el
// personaje, o este mismo fichero ya cambiado) no se toca nada.
DBZ3_HOOK_EU(sub_820B8820) {
  if (REXCVAR_GET(dbz3_rayos_azules)) {
    const uint32_t g = REX_LOAD_U32(kAuras);
    const uint32_t nodo = g ? REX_LOAD_U32(g + 420 * ctx.r3.u32) : 0;
    const uint32_t obj = nodo ? REX_LOAD_U32(nodo + 192) : 0;
    const uint32_t amb1 = obj ? Hijo(base, REX_LOAD_U32(obj + 208), 1).dir : 0;
    const int n = amb1 ? TineTextura(base, Hijo(base, amb1, 0)) : 0;
    if (n) {
      Colorea(base, Hijo(base, amb1, 9), {0.25f, 0.70f, 1.8f}, {0.12f, 0.45f, 1.6f});
      Colorea(base, Hijo(base, amb1, 15), {1.0f, 1.0f, 0.0f}, {1.0f, 0.39f, 0.0f});
      static bool dicho = false;
      if (!dicho) REXLOG_INFO("dbz3 rayos: azules en el aura del jugador {} ({} colores)", ctx.r3.u32, n);
      dicho = true;
    }
  }
  orig(ctx, base);
}
