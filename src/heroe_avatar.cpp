// R16 HEROE-AVATAR: el mismo personaje montado para combate, en mapa y nivel.
// US y EU (parejas verificadas); en EU solo se activa con dbz3_heroe_eu (apagado de serie).
// No se cambia la casilla de historia ni se guardan modelos/trajes en la partida.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <utility>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "generated/dbz3_init.h"
#include "eu_map.h"
#include "guest_region.h"
#include "heroe_api.h"
#include "ficha98.h"
#include "roster_ext.h"
#include "whatif.h"

REXCVAR_DEFINE_BOOL(dbz3_cac100_pulido, false, "DBZ3/Mods",
                    "CaC: ajustar las piezas seleccionadas y mostrar la guardia de combate");
REXCVAR_DEFINE_INT32(dbz3_mapa_transformacion, 0, "DBZ3/Mods",
                     "Universo Dragon: transformacion con la que se vuela en el mapa (0 = normal, 1-3 = la primera a la "
                     "tercera, 4 = la mas alta)").range(0, 4);
REXCVAR_DECLARE(bool, dbz3_heroe_eu);

namespace dbz3 {
inline bool HeroeRegionHabilitada() { return !g_guest_eu || REXCVAR_GET(dbz3_heroe_eu); }
}

namespace dbz3::rpg { int EsferasDeCasilla(int casilla); }

namespace {
constexpr dbz3::GA kMap = 0x82479A60;     // EU 0x82479A50
constexpr dbz3::GA kAnims = 0x823745C0;   // misma direccion en EU
thread_local int level_hero = -1;

// La casilla, la ficha activa y el roster tienen que coincidir. Un CaC ajeno o
// una exportacion pendiente de reiniciar no sustituyen al personaje nativo.
int Hero(uint8_t* base, uint32_t slot) {
  if (!dbz3::HeroeRegionHabilitada() || slot < 35 || slot > 37 || REX_LOAD_U8(dbz3::GA(0x824A58A0)) != slot ||
      dbz3::rpg::EsferasDeCasilla(int(slot)) < 0 || !dbz3::heroe::HistoriaMontada()) return -1;
  const int id = dbz3::heroe::IdPropio();
  static const bool diagnostic = std::getenv("DBZ3_TEST_AVATAR_DIAG") != nullptr;
  if (diagnostic) REXLOG_INFO("dbz3 heroe avatar: ficha esperada ID {}: {}", id, dbz3::heroe::ArgsPropio());
  return id >= 0 && id < 64 && dbz3::roster::DonorOf(uint32_t(id)) >= 0 ? id : -1;
}

// Aviso #95: modelo de la N-esima transformacion con capsula del luchador (la ultima si tiene menos), 0 si no tiene.
// Ficha de 372 B: nº de formas en +0xD0; forma f en +212 + 20f = capsula, luchador, indice (u16) y tipo (+6).
uint32_t ModeloTransformado(uint8_t* base, uint32_t id, int n) {
  if (id >= 64) return 0;
  const uint32_t ficha = dbz3::GA(0x82329CF0) + 372 * id;
  const uint32_t formas = std::min<uint32_t>(REX_LOAD_U32(ficha + 0xD0), 8);
  uint32_t modelo = 0;
  for (uint32_t f = 1; f < formas && n > 0; ++f) {
    const uint32_t forma = ficha + 212 + 20 * f;
    const uint8_t tipo = REX_LOAD_U8(forma + 6);
    if (!REX_LOAD_U16(forma) || REX_LOAD_U16(forma + 2) != id || (tipo != 1 && tipo != 5 && tipo != 6)) continue;
    const uint32_t m = REX_LOAD_U8(dbz3::GA(0x8234ABB8) + 96 * id + 16 + 8 * REX_LOAD_U16(forma + 4) + 2);
    if (!m || m == modelo) continue;
    modelo = m;
    --n;
  }
  return modelo;
}

struct MapAnimation {
  uint32_t address = 0, original = 0;
  void Restore(uint8_t* base) {
    if (address) REX_STORE_U32(address, original);
    address = 0;
  }
  void Apply(uint8_t* base, uint32_t slot, int id) {
    Restore(base);
    const int donor = dbz3::roster::DonorOf(uint32_t(id));
    uint32_t animation = donor >= 0 && donor < 44 ? REX_LOAD_U16(dbz3::GA(0x82020668) + uint32_t(donor) * 2) : 0;
    // La casilla 22 es Freezer sentado en su nave. Goku es el vuelo de respaldo.
    if (animation >= 35 || animation == 22 || !REX_LOAD_U32(kAnims + animation * 4)) animation = 0;
    address = kAnims + slot * 4;
    original = REX_LOAD_U32(address);
    REX_STORE_U32(address, REX_LOAD_U32(kAnims + animation * 4));
  }
};
thread_local MapAnimation map_animation;
}  // namespace

// Constructor comun. Los dos LR del mapa se verifican en recomp.27/.33;
// GuestAddr(0x82135B34, 0x82135C3C) es el cargador de figura, SOLO bajo el alcance de la pantalla nivel.
DBZ3_HOOK(sub_82133B88, dbz3eu_sub_82133C90) {
  const bool hab = dbz3::HeroeRegionHabilitada();
  const uint32_t caller = uint32_t(ctx.lr);
  // What-If: mapa, tecnicas, subida de nivel y final (r7 = 1; el combate llama con 0) crean la figura con el traje de la partida.
  if (const int t = ctx.r7.u32 == 1 ? dbz3::whatif::TrajeDe(int(ctx.r3.u32)) : -1; t >= 0) ctx.r5.u64 = uint32_t(t);
  int id = -1;
  const bool map = caller == dbz3::GuestAddr(0x821C2530u, 0x821C1318u) ||
                   caller == dbz3::GuestAddr(0x821C6DD0u, 0x821C5BB8u);
  if (hab && map) {
    const uint32_t rec = REX_LOAD_U32(kMap + 180);
    if (rec) {
      const uint32_t slot = REX_LOAD_U8(rec + 4577);
      id = Hero(base, slot);
      if (id >= 0) map_animation.Apply(base, slot, id);
    }
  } else if (hab && caller == dbz3::GuestAddr(0x82135B34u, 0x82135C3Cu)) {
    id = level_hero;
  }
  if (id >= 0) {
    REXLOG_INFO("dbz3 heroe avatar: {} ID {} modelo 0 traje 0 (antes {} / {} / {})", map ? "mapa" : "nivel",
                id, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32);
    ctx.r3.u64 = uint32_t(id);
    ctx.r4.u64 = 0;
    ctx.r5.u64 = 0;
  } else if (const int n = REXCVAR_GET(dbz3_mapa_transformacion); map && n > 0 && !ctx.r4.u32) {
    // Solo el modelo del mapa: un modelo puesto por la historia (Mecha Freezer, la nave) se respeta.
    if (const uint32_t m = ModeloTransformado(base, ctx.r3.u32, n)) {
      REXLOG_INFO("dbz3 mapa transformado: ID {} modelo {}", ctx.r3.u32, m);
      ctx.r4.u64 = m;
    }
  }
  orig(ctx, base);
}

// Los dos creadores cargan kAnims[casilla] en map+24 ANTES de esta llamada.
// La tabla se devuelve inmediatamente a su valor previo (incluido WithLook).
DBZ3_HOOK(sub_821C0BE0, dbz3eu_sub_821BF9C8) {
  const uint32_t caller = uint32_t(ctx.lr);
  if (dbz3::HeroeRegionHabilitada() &&
      (caller == dbz3::GuestAddr(0x821C2574u, 0x821C135Cu) ||
       caller == dbz3::GuestAddr(0x821C6E18u, 0x821C5C00u))) map_animation.Restore(base);
  orig(ctx, base);
}

// Nivel (pantalla 10): r3 apunta a la ficha temporal; +1 es casilla DU.
// Se conservan el reparto, la camara y la animacion originales; solo se elige
// modelo 0/traje 0 del ID propio, igual que en combate.
DBZ3_HOOK(sub_821CD098, dbz3eu_sub_821CBE80) {
  dbz3::ficha98::Panel(base,ctx.r3.u32);
  const uint32_t record = ctx.r3.u32;
  const int id = dbz3::HeroeRegionHabilitada() && record ? Hero(base, REX_LOAD_U8(record + 1)) : -1;
  struct Scope {
    int previous;
    ~Scope() { level_hero = previous; }
  } scope{std::exchange(level_hero, id)};
  orig(ctx, base);
}
