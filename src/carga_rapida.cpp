// Aviso #46: START en la portada carga la partida del disco y entra en el menu principal, sin la
// pantalla de carga de Pan. Apagado de serie. La partida SOLO se lee; si algo no cuadra (sin partida,
// varias, tamano o suma mal, en linea) sale la pantalla original.
//
// Es lo que hace la pantalla nativa al acertar (sub_82183E60 caso 4 y sub_82183970): leer el archivo,
// descifrarlo (sub_821D34A8, 0 = suma correcta), volcarlo (sub_821D2F80) y pedir el menu principal (5).
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

#include <fmt/format.h>
#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>

#include "generated/dbz3_init.h"
#include "eu_map.h"
#include "guest_region.h"
#include "native_mods.h"
#include "net/netplay.h"

REXCVAR_DEFINE_BOOL(dbz3_carga_directa, false, "DBZ3/Mods",
                    "START en la portada carga la partida y entra en el menu principal, sin la pantalla de carga");

namespace {
constexpr size_t kTamano = 56416;   // data.bin de la partida (US y EU)

std::vector<char> LeerPartida() {
  const auto* perfil = REX_KERNEL_STATE()->user_profile();
  if (!perfil) return {};
  const auto xuid = fmt::format("{:016X}", perfil->xuid());
  std::filesystem::path elegida;
  for (const auto& p : dbz3::FindNativeSaveFiles()) {
    if (p.generic_string().find(xuid) == std::string::npos) continue;
    if (!elegida.empty()) return {};   // dos partidas: que elija la pantalla del juego
    elegida = p;
  }
  std::error_code ec;
  if (elegida.empty() || !dbz3::IsSupportedNativeSave(elegida) ||
      std::filesystem::file_size(elegida, ec) != kTamano || ec) return {};
  std::vector<char> datos(kTamano);
  std::ifstream f(elegida, std::ios::binary);
  if (!f.read(datos.data(), std::streamsize(datos.size()))) return {};
  return datos;
}

bool Cargar(PPCContext& ctx, uint8_t* base) {
  const auto datos = LeerPartida();
  if (datos.empty()) return false;
  ctx.r3.u64 = kTamano;
  ctx.r4.u64 = 0;
  ctx.r5.u64 = uint32_t(dbz3::GA(0x8202072C));
  ctx.r6.u64 = 1;
  DBZ3_CALL_EU(sub_82089F58)(ctx, base);
  const uint32_t mem = ctx.r3.u32;
  if (!mem) return false;
  std::memcpy(base + mem, datos.data(), datos.size());
  ctx.r3.u64 = mem;
  ctx.r4.u64 = kTamano;
  DBZ3_CALL_EU(sub_821D34A8)(ctx, base);
  const bool buena = ctx.r3.s32 == 0;
  if (buena) {
    ctx.r3.u64 = uint32_t(dbz3::GA(0x824BA110));
    ctx.r4.u64 = mem;
    DBZ3_CALL_EU(sub_821D2F80)(ctx, base);
    DBZ3_CALL_EU(sub_821D3E58)(ctx, base);
  }
  ctx.r3.u64 = mem;
  DBZ3_CALL_EU(sub_82089C10)(ctx, base);
  return buena;
}
}  // namespace

DBZ3_HOOK_EU(sub_82184138) {   // r3 = 0: START en la portada; 1: vuelta a la portada
  const PPCContext antes = ctx;
  if (!REXCVAR_GET(dbz3_carga_directa) || ctx.r3.u32 != 0 || dbz3::net::Session::Get().active())
    return orig(ctx, base);
  if (!Cargar(ctx, base)) {
    REXLOG_INFO("dbz3 carga directa: sin partida valida, sale la pantalla del juego");
    ctx = antes;
    return orig(ctx, base);
  }
  // Lo mismo que deja la carga normal: es lo que usa Guardar (sub_8208B810 -> XamContentCreate y XamContentGetCreator).
  REX_STORE_U32(dbz3::GA(0x82373328), REX_LOAD_U32(dbz3::GA(0x8238AFDC)));   // jugador anterior (-1): lo repone al volver a la portada
  REX_STORE_U32(dbz3::GA(0x8238AFD8), 1);   // dispositivo: disco duro
  REX_STORE_U32(dbz3::GA(0x8238AFDC), 0);   // jugador: el del perfil (con otro, el juego cree que no hay sesion y no guarda)
  REX_STORE_U32(dbz3::GA(0x8238AFE0), 1);   // la partida la creo este perfil
  ctx.r3.u64 = uint32_t(dbz3::GA(0x82182C98));
  DBZ3_CALL_EU(sub_8218F8B8)(ctx, base);   // volumen, vibracion y opciones de la partida
  DBZ3_CALL_EU(sub_82182C98)(ctx, base);
  DBZ3_CALL_EU(sub_821D2820)(ctx, base);
  ctx.r3.u64 = 5;                          // menu principal
  DBZ3_CALL_EU(sub_821D2808)(ctx, base);
  REXLOG_INFO("dbz3 carga directa: partida cargada, al menu principal");
}

// Voz de Pan del menu: sin su pantalla de carga no hay voz que parar.
DBZ3_HOOK_EU(sub_821DB0F8) {
  if (ctx.r3.u32) orig(ctx, base);
}
