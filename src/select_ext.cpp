// dbz3 - Select wheel extension (US or EU/PAL image, guest_region.h): capacity 39 -> 64 cells and NEW cells
// declared by roster mods (roster_ext, `celda = true`).
//
// Wheel data (allocated by sub_8217E6D8, 1448 B; 2368 B here):
//   +0 sprite resource | +12 s8 cells | +16 u64 slot mask | +36 per-player block |
//   +40 current cell | +44 cells x 28 B (+2 s8 slot, +4 icon sprite, +8 frame
//   sprite, +12 ring position) | +1136 ring positions x 8 B (moved to +1840).
// The functions that touch the ring positions are regenerated with the new
// layout by tools/gen_select_wheel.py (select_wheel_gen.inc).
//
// A new cell is a real wheel cell whose slot byte is its HOST slot: the per-slot
// data kept in the save (last costume, 38 records of 4624 B) stays the host's, so
// the save format does not change. While the select logic runs for the player
// standing on a new cell, the slot tables answer with the new character (slot -> ID
// lists, portrait fids, name and icon images) and the host's "Custom" capsule list
// is swapped with the new character's own (roster_ext: mods/capsulas_custom.txt).

#include "whatif.h"
#include "ficha98.h"
#include "roster_ext.h"
#include "modos.h"
#include "rueda_catalogo.h"
#include <string>
namespace dbz3::roster { std::string HeroRosterName(int); }
// Insertar a nivel global tras rueda_catalogo.h. Solo ordena los IDs recibidos.
#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace dbz3::orden94 {
// Clasificacion de la rejilla UNION92 (rueda_sagas.h, OrdenFicha e incorporaciones
// de rueda_alt.inl). Saga * 10000 + familia * 100 + variante. El orden no depende
// de las plazas, la pagina montada ni de los IDs que asigne cada instalacion.
inline int Prioridad(std::string_view mod) {
  static const std::unordered_map<std::string_view, int> tabla = {
      // Clasico
      {"fab_blm_112", 101},
      {"fab_mai_172", 102},
      {"fab_arl_170", 103},
      {"fab_kls00_231", 104},
      {"fab_ymc40_228", 105},
      {"sdbh_muten_roshi", 200},
      {"fab_jkc_153", 201},
      {"COZ", 202},
      {"fab_tur_162", 203},
      {"TPI", 300},
      {"sdbh_v2_cyborg_tao", 301},
      {"sdbh_piccolo_daimaku", 302},
      {"fab_tmb00_221", 303},
      // Saiyan
      {"sdbh_vegeta_super", 10103},
      {"vis_iw_vegeta_saiyan", 10104},
      {"fab_vgk_189", 10105},
      {"fab_ner_190", 10204},
      {"sdbh_cui", 10400},
      {"sdbh_v2_dodoria", 10401},
      {"sdbh_v2_zarbon", 10402},
      {"GRD", 10502},
      {"JES", 10503},
      {"CLD", 10601},
      // Cell
      {"G19", 20203},
      {"sdbh_v2_cell_sdbh", 20301},
      // Bu
      {"sdbh_v2_gohan_adulto", 30101},
      {"sdbh_gran_saiyaman_2", 30103},
      {"fab_gs3_147", 30104},
      {"fab_gs4_148", 30105},
      {"sdbh_trunks_super_fab", 30202},
      {"sdbh_kibito", 30301},
      {"fab_bib_171", 30400},
      {"fab_bab_105", 30401},
      {"SPP", 30402},
      {"fab_pui_166", 30403},
      {"sdbh_evil_buu_gris", 30501},
      {"sdbh_super_buu", 30503},
      {"sdbh_evil_buu", 30505},
      {"fab_bus02_229", 30506},
      {"fab_bus03_230", 30507},
      {"bu_abs_goku", 30600},
      {"nova_bu_vegeta", 30601},
      {"bu_abs_trunks", 30602},
      {"bu_abs_krilin", 30603},
      {"nova_bu_tenyam", 30604},
      {"bu_abs_a18", 30605},
      {"bu_abs_bardock", 30606},
      {"bu_abs_dabra", 30607},
      {"nova_bu_cell", 30608},
      {"nova_bu_freeza", 30609},
      // Pelis
      {"sdbh_bardock_ssj", 40101},
      {"fab_bgn_127", 40102},
      {"sdbh_v2_chilled", 40103},
      {"GHF", 40200},
      {"port_gohan_futuro", 40201},
      {"GJR", 40300},
      {"fab_gas_126", 40301},
      {"TLS", 40302},
      {"fab_amd_226", 40303},
      {"fab_kko_293", 40304},
      {"fab_diz_260", 40305},
      {"fab_lzn_298", 40306},
      {"sdbh_slug", 40308},
      {"fab_agl_225", 40309},
      {"fab_mdm_299", 40310},
      {"fab_ddb_259", 40311},
      {"sdbh_v2_cooler_metal", 40401},
      {"G13", 40500},
      {"sdbh_super_android_13", 40501},
      {"G14", 40502},
      {"G15", 40503},
      {"BJK", 40601},
      {"sdbh_v2_zangya", 40602},
      {"fab_bdo_236", 40603},
      {"fab_bjn_240", 40604},
      {"fab_gka_268", 40605},
      {"sdbh_pikkon", 40700},
      {"sdbh_king_piccolo", 40701},
      {"sdbh_super_janemba", 40702},
      {"TAP", 40800},
      {"fab_hoi_152", 40801},
      {"sdbh_hatchiyack", 40802},
      {"fab_avo00_218", 40900},
      {"fab_cad00_219", 40901},
      {"fab_aca00_220", 40902},
      // Gt
      {"sdbh_goku_super", 50100},
      {"imp_iw_goku_gt", 50101},
      {"sdbh_pan_gt", 50102},
      {"imp_iw_vegeta_gt", 50103},
      {"sdbh_gohan_gt", 50104},
      {"sdbh_gohan_gt_baby", 50105},
      {"UBL", 50106},
      {"fab_gtg_207", 50107},
      {"fab_tgt_208", 50108},
      {"fab_moc_210", 50200},
      {"fab_muc_211", 50201},
      {"fab_dcm_209", 50202},
      {"fab_bys_203", 50203},
      {"fab_vby_201", 50204},
      {"fab_sby_202", 50205},
      {"sdbh_super_baby_2", 50206},
      {"fab_tby_204", 50207},
      {"fab_hby_205", 50208},
      {"fab_jby_206", 50209},
      {"fab_bon_212", 50210},
      {"fab_hf7_200", 50215},
      {"imp_iw_super17", 50216},
      {"sdbh_shenron_1", 50300},
      {"sdbh_shenron_2", 50301},
      {"SD3", 50302},
      {"SD4", 50303},
      {"sdbh_shenron_5", 50304},
      {"sdbh_shenron_6", 50305},
      {"sdbh_shenron_7", 50306},
      // Super
      {"sdbh_goku_super_gok", 60100},
      {"TRF_v3", 60101},
      {"sdbh_krillin_super", 60102},
      {"sdbh_tenshinhan_super", 60103},
      {"sdbh_a17_super", 60104},
      {"sdbh_android_18_super", 60105},
      {"sdbh_v2_jaco", 60106},
      {"sdbh_beerus", 60200},
      {"sdbh_whis", 60201},
      {"sdbh_champa", 60202},
      {"sdbh_vados", 60203},
      {"fab_rum_167", 60204},
      {"fab_mrk_160", 60205},
      {"sdbh_v2_golden_freezer", 60300},
      {"sdbh_frost", 60301},
      {"vis_sdbh_goku_black", 60400},
      {"sdbh_zamasu", 60401},
      {"sdbh_hit", 60500},
      {"sdbh_cabba", 60501},
      {"sdbh_caulifla", 60502},
      {"sdbh_kale", 60503},
      {"sdbh_bergamo", 60600},
      {"sdbh_jiren", 60601},
      {"sdbh_toppo_fix", 60602},
      {"sdbh_dyspo", 60603},
      {"sdbh_broly_super", 60700},
      {"fab_cli_115", 60701},
      // Xeno
      {"sdbh_goku_xeno_gko", 70100},
      {"sdbh_vgo_rescate", 70101},
      {"sdbh_gohan_xeno", 70102},
      {"sdbh_trunks_xeno", 70103},
      {"sdbh_goku_xeno", 70104},
      {"sdbh_bardock_xeno", 70105},
      {"sdbh_a17_heroes", 70200},
      {"sdbh_a21", 70201},
      {"sdbh_v2_cell_x", 70202},
      {"sdbh_clx_rescate", 70300},
      {"sdbh_v2_cooler_metal_xeno", 70301},
      {"sdbh_v2_dabura_xeno", 70302},
      {"sdbh_janemba_xeno", 70303},
      {"sdbh_towa", 70400},
      {"sdbh_mira", 70401},
      {"sdbh_demigra", 70402},
      {"sdbh_fuu_rescate", 70403},
      {"sdbh_sla_rescate", 70404},
      {"sdbh_cumber_rescate", 70405},
      {"sdbh_hearts_rescate", 70406},
      {"fab_nmz00_222", 70600},
      {"fab_nmm00_223", 70601},
      {"fab_nmj00_224", 70602},
      // Fusion
      {"kit1572_vegetto", 80100},
      {"sdbh_vegito_v3", 80101},
      {"sdbh_vegito_xeno", 80102},
      {"sdbh_bgt_rescate", 80200},
      {"sdbh_ggo_rescate", 80201},
      {"kit1572_gotenks", 80300},
      {"vis_b2_fat_gotenks", 80301},
      {"vis_b2_ghost_gotenks", 80302},
      {"sdbh_gogeta_xeno", 80303},
      {"sdbh_kefla", 80400},
      {"sdbh_zamasu_fusion", 80401},
      {"ex20_celluza", 80500},
      {"ex_barlot", 80501},
      {"karoly_ex", 80502},
      {"vegenks_ex", 80503},
      {"sdbh_vegeks_xeno", 80504},
      // Cac
      {"heroe_xv2_hum", 90100},
      {"heroe_xv2_nmc", 90101},
  };
  const auto it = tabla.find(mod);
  return it == tabla.end() ? 100000 : it->second;
}

inline std::string Normalizar(const std::string& nombre) {
  std::string s;
  for (size_t i = 0; i < nombre.size(); ++i) {
    unsigned c = uint8_t(nombre[i]);
    if (c == 0xc3 && i + 1 < nombre.size()) {
      const int acento = uint8_t(nombre[++i]) | 32;
      if (acento >= 160 && acento <= 165) c = 'A';
      else if (acento >= 168 && acento <= 171) c = 'E';
      else if (acento >= 172 && acento <= 175) c = 'I';
      else if (acento == 177) c = 'N';
      else if (acento >= 178 && acento <= 182) c = 'O';
      else if (acento >= 185 && acento <= 188) c = 'U';
    }
    if (c >= 'a' && c <= 'z') c -= 32;
    if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) s += char(c);
  }
  return s;
}

}  // namespace dbz3::orden94

inline std::vector<int> Orden94(const std::vector<int>& ids) {
  if (ids.size() < 2) return ids;
  const auto& extras = dbz3::roster::WheelExtras();
  std::unordered_map<int, const dbz3::roster::WheelEntry*> por_id;
  por_id.reserve(extras.size());
  for (const auto& e : extras)
    if (e.page >= 0) por_id.emplace(e.id, &e);

  // La fuente de pertenencia es HeroRosterIds. No incorporar ocultos del
  // catalogo ni descartar IDs sin ficha. El nombre sin traducir rompe empates.
  using Clave = std::tuple<int, bool, std::string, std::string_view, int>;
  std::vector<Clave> claves;
  claves.reserve(ids.size());
  for (int id : ids) {
    const auto it = por_id.find(id);
    const auto* ficha = it == por_id.end() ? nullptr : it->second;
    const auto mod = ficha ? std::string_view(ficha->mod) : std::string_view{};
    const auto& nombre = ficha && !ficha->name.empty() ? ficha->name : dbz3::roster::HeroRosterName(id);
    auto indice = dbz3::orden94::Normalizar(nombre);
    if (indice.empty()) indice = nombre;
    claves.emplace_back(dbz3::orden94::Prioridad(mod), nombre.empty(), std::move(indice), mod, id);
  }
  std::sort(claves.begin(), claves.end());
  std::vector<int> orden;
  orden.reserve(ids.size());
  for (const auto& clave : claves) orden.push_back(std::get<4>(clave));
  return orden;
}


#include "mods.h"
#include "net/netplay.h"

#include <rex/hook.h>
#include <rex/logging.h>

#include "generated/dbz3_init.h"
#include "eu_map.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <fstream>
#include <chrono>
#include <cstdio>
#include <string>
#include <cstring>
#include <cstdlib>
#include <map>
#include <mutex>
#include <random>
#include <unordered_map>
#include <vector>

namespace dbz3::hub { bool EditorLibre(); }
namespace dbz3::ingame {
bool OnSelectPicked(int player, int id);   // ingame/tagteam_panel.cpp
void AvisarEleccion(int player, int id);   // ingame/tagteam_panel.cpp (aviso a otros modos: Fighter's Road, R1)
void OnCapsuleChoice(int player, bool chosen, int option, const uint16_t* custom);
bool TagTeamMode();
}

// trazas de diagnostico (roster_trace.cpp, dbz1_diag_logging)
void dbz3_trace_sub_8217F3F0(PPCContext& ctx, uint8_t* base);
void dbz3_trace_sub_8217F520(PPCContext& ctx, uint8_t* base);
void dbz3_trace_sub_82180AA0(PPCContext& ctx, uint8_t* base);

namespace {

using dbz3::roster::GetVirtualCell;
using dbz3::roster::VirtualCellCount;

// Diagnostico (solo lectura): traza el cambio de ROTULO por alias. Se activa con la
// variable de entorno DBZ3_NAMES_DIAG=1 (mismo patron que DBZ3_TEST_VOCES). Nada de
// comportamiento cambia sin ella. Ver seguimiento_nombres/DIAGNOSTICO_NOMBRES2.md.
bool NamesDiag() {
  static const bool on = std::getenv("DBZ3_NAMES_DIAG") != nullptr;
  return on;
}

constexpr uint32_t kCells = 64;
constexpr uint32_t kCellBase = 44;
constexpr uint32_t kCellSize = 28;
constexpr uint32_t kPosBase = 1840;
constexpr uint32_t kRealSlots = 39;   // 38 personajes + aleatorio
constexpr uint32_t kRandomSlot = 38;
constexpr uint32_t kSlotToIdUs[3] = {0x82020618, 0x82021470, 0x82024760};
constexpr uint32_t kSlotToIdEu[3] = {0x82020620, 0x82021460, 0x82024778};
uint32_t SlotToId(int k) { return dbz3::GuestAddr(kSlotToIdUs[k], kSlotToIdEu[k]); }
constexpr dbz3::GA kPortraits = 0x82372818;

std::mutex g_mu;
// datos de rueda -> casilla nueva de cada celda (-1 = casilla original)
std::unordered_map<uint32_t, std::array<int8_t, kCells>> g_wheels;
// datos de rueda -> personaje (ID logico) de cada celda: al pasar pagina las casillas nuevas se renumeran
std::unordered_map<uint32_t, std::array<int, kCells>> g_wheel_ids;
// objetos rueda creados por sub_8217E6D8 (+48 = datos de la rueda)
std::unordered_map<uint32_t, uint32_t> g_wheel_objs;
std::unordered_map<uint32_t, uint64_t> g_wheel_base_masks, g_wheel_page_versions;
std::atomic<uint64_t> g_dynamic_page_version{0};
// objeto retrato -> casilla nueva que lo pidio (-1 = ninguna)
// La carga del retrato puede acabar despues de cambiar de pagina. La posicion
// virtual ya no identifica al mismo personaje (o ni existe en la ultima).
std::unordered_map<uint32_t, dbz3::roster::VirtualCell> g_portrait_obj;

// Casillas nuevas que aparecen en una rueda: en los modos libres (la rueda tiene la
// casilla aleatoria, o casi todos los personajes: Practica y "1P VS COM" no la tienen
// si la partida no lo ha desbloqueado todo), siempre disponibles (el slot anfitrion solo
// aporta los datos guardados por slot, aunque no este desbloqueado). Ahi el rival sale
// de una lista que vuelve a escribir los IDs por casilla: el inicio del combate pone el
// elegido (SetPickedCell / PickedCellFor). Las ruedas del modo historia llevan pocos.
bool EditorDeCapsulas(uint8_t* base) {
  return !dbz3::g_guest_eu && REX_LOAD_U8(dbz3::GA(0x824BA110)) == 22 && dbz3::hub::EditorLibre();
}

std::vector<int> NewCellsFor(uint8_t* base, uint64_t mask) {
  std::vector<int> out;
  // DU guarda por casilla, nunca por alias de la rueda libre.
  if (dbz3::whatif::Rueda()) return out;
  uint32_t n = 0;
  for (uint32_t s = 0; s < kRealSlots; ++s) n += (mask >> s) & 1;
  // ponytail: "libre" = aleatoria o >= 20 casillas; si un modo de rueda corta las
  // necesitara, marcarlo por su hook en vez de contar casillas
  if (!((mask >> kRandomSlot) & 1) && n < 20 && !EditorDeCapsulas(base)) return out;
  for (int i = 0; i < VirtualCellCount() && n < kCells; ++i, ++n) out.push_back(i);
  return out;
}

bool GuestPtr(uint32_t p) { return p >= 0x40000000u && p < 0xA0000000u && !(p & 3); }

int NewCellOfWheel(uint8_t* base, uint32_t d) {
  std::lock_guard<std::mutex> lk(g_mu);
  auto it = g_wheels.find(d);
  if (it == g_wheels.end()) return -1;
  const uint32_t cur = REX_LOAD_U32(d + 40);
  if (cur < d + kCellBase) return -1;
  const uint32_t k = (cur - d - kCellBase) / kCellSize;
  if (k >= kCells || it->second[k] < 0) return -1;
  // Un elegido pasa a ser la primera casilla de la pagina siguiente: se le sigue por personaje, no por numero.
  const int id = g_wheel_ids[d][k];
  for (int i = 0; i < VirtualCellCount(); ++i)
    if (dbz3::roster::OnlineWireId(int(GetVirtualCell(i).id)) == id) return i;
  return it->second[k] < VirtualCellCount() ? it->second[k] : -1;
}

// per-player select state (+40 wheel object, whose +48 is the wheel data)
int NewCellOfState(uint8_t* base, uint32_t st) {
  if (!GuestPtr(st)) return -1;
  const uint32_t wobj = REX_LOAD_U32(st + 40);
  {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_wheel_objs.count(wobj)) return -1;
  }
  return NewCellOfWheel(base, REX_LOAD_U32(wobj + 48));
}

// ---- imagenes propias (icono de la rueda / rotulo del nombre) ----
// Un descriptor de imagen del recurso de sprites del select (#ACA 2026) acaba en un
// bloque [textura del #AZT 2027, 3, 1.0f, 0, x0, y0, x1, y1] (rect logico) y lleva
// en +0x20 el quad centrado. Se clona una plantilla con otra textura/rect/quad:
// icono = imagen 61 (bloque en +0xB0), rotulo = imagen 105 (+0x60). El sprite del
// rotulo dibuja la textura ENTERA a su tamano logico, asi que cada rotulo nuevo es
// una textura propia anadida al #AZT 2027 por roster_build.py.
struct ImageTemplate {
  uint32_t img;
  uint32_t tex_block;
};
constexpr ImageTemplate kIconTpl{61, 0xB0};
constexpr ImageTemplate kNameTpl{105, 0x60};
constexpr uint32_t kIconImageBase = 61;
constexpr uint32_t kNameImageBase = 105;
constexpr uint32_t kImages = 145;
constexpr dbz3::GA kSelectGlobal = 0x8245F190;  // +16 = recurso de sprites del select
constexpr dbz3::GA kSpriteScale = 0x8201F60C;   // float que pasa sub_8217E090 (EU: 0x8201F604)

struct BuiltImage {
  uint32_t buf = 0;
  uint32_t cap = 0;
  uint32_t tpl = 0;
};
std::unordered_map<int, BuiltImage> g_images;  // clave: ID logico * 2 + (0 icono / 1 rotulo)

uint32_t SpriteTable(uint8_t* base, uint32_t res) {
  return GuestPtr(res) ? REX_LOAD_U32(res + 28) : 0;
}

uint32_t BuildRectImage(uint8_t* base, uint32_t tbl, const int32_t* r, bool name, int clave) {
  if (r[0] < 0 || !GuestPtr(tbl)) return 0;
  const ImageTemplate t = name ? kNameTpl : kIconTpl;
  const uint32_t src = REX_LOAD_U32(tbl + 4 * t.img);
  if (!GuestPtr(src) || REX_LOAD_U32(src + t.tex_block + 4) != 3 ||
      REX_LOAD_U32(src + t.tex_block + 8) != 0x3F800000u) {
    return 0;
  }
  uint32_t n = 0x200;  // hasta el siguiente descriptor
  for (uint32_t i = 0; i < kImages; ++i) {
    const uint32_t q = REX_LOAD_U32(tbl + 4 * i);
    if (q > src && q - src < n) n = q - src;
  }
  // Por personaje: al pasar pagina la casilla cambia de dueno y el lado ya confirmado sigue dibujando la suya.
  auto& b = g_images[clave];
  // SLOTS_PJ-02: sin atajo por plantilla: con paginas la misma casilla cambia de personaje y de imagen
  if (!b.buf || b.cap < n) {
    b.buf = dbz3::roster::GuestAlloc(0x200);
    b.cap = 0x200;
    if (!b.buf) return 0;
  }
  for (uint32_t o = 0; o + 4 <= n; o += 4) {
    uint32_t v = REX_LOAD_U32(src + o);
    if (v >= src && v < src + n) v = v - src + b.buf;  // punteros internos
    REX_STORE_U32(b.buf + o, v);
  }
  auto f = [](float x) {
    uint32_t u;
    std::memcpy(&u, &x, 4);
    return u;
  };
  REX_STORE_U32(b.buf + t.tex_block, uint32_t(r[0]));
  for (int k = 0; k < 4; ++k) REX_STORE_U32(b.buf + t.tex_block + 0x10 + 4 * k, f(float(r[1 + k])));
  const float w = float(r[3] - r[1]) / 2, h = float(r[4] - r[2]) / 2;
  REX_STORE_U32(b.buf + 0x20, f(-w));
  REX_STORE_U32(b.buf + 0x24, f(-h));
  REX_STORE_U32(b.buf + 0x28, f(w));
  REX_STORE_U32(b.buf + 0x2C, f(h));
  b.tpl = src;
  return b.buf;
}

uint32_t BuildImage(uint8_t* base, uint32_t tbl, int vc, bool name) {
  const auto& cell = GetVirtualCell(vc);
  return BuildRectImage(base, tbl, name ? cell.name : cell.icon, name,
                        dbz3::roster::OnlineWireId(int(cell.id)) * 2 + (name ? 1 : 0));
}

// ---- cambio de contexto: slot anfitrion -> personaje de la casilla nueva ----
thread_local int t_depth = 0;
thread_local int t_active = -1;
thread_local uint16_t t_saved_ids[3];
thread_local uint32_t t_name_slot = 0;   // entrada de la tabla de sprites cambiada
thread_local uint32_t t_name_saved = 0;
// lista "Custom" de capsulas (datos guardados por casilla: +68 + 14 * slot del bloque de
// la partida del jugador, estado +120): la del personaje nuevo en vez de la del anfitrion
thread_local uint32_t t_save_buf = 0;
thread_local uint32_t t_list_at = 0;
thread_local uint16_t t_host_list[7];
thread_local uint16_t t_own_list[7];
thread_local uint32_t t_z_at=0;
thread_local uint8_t t_z_host[12];
constexpr uint32_t kSaveCustom = 68;      // 38 x 7 x u16 por casilla
constexpr uint32_t kSaveInventory = 1094; // 2048 x u8 por capsula

void Restore(uint8_t* base) {
  if (t_active < 0) return;
  const auto& c = GetVirtualCell(t_active);
  if (t_z_at) {
    std::memcpy(base+t_z_at,t_z_host,12);
    t_z_at=0;
  }
  if (t_list_at) {           // guarda lo editado (Edit Skills) y devuelve la del anfitrion
    uint16_t now[7];
    for (int k = 0; k < 7; ++k) now[k] = REX_LOAD_U16(t_list_at + 2 * k);
    if (std::memcmp(now, t_own_list, sizeof(now)) != 0) dbz3::roster::SetCustomList(c.id, now);
    for (int k = 0; k < 7; ++k) REX_STORE_U16(t_list_at + 2 * k, t_host_list[k]);
    t_list_at = 0;
  }
  for (int k = 0; k < 3; ++k) REX_STORE_U16(SlotToId(k) + 2 * c.alias, t_saved_ids[k]);
  if (t_name_slot) REX_STORE_U32(t_name_slot, t_name_saved);
  if (t_name_slot && NamesDiag())
    REXLOG_INFO("dbz3 names: RESTAURA casilla {} (alias {} rotulo {}) entrada {} deja el nativo",
                t_active, c.alias, GetVirtualCell(t_active).name[0], kNameImageBase + c.alias);
  t_name_slot = 0;
  t_active = -1;
}

// Diagnostico (solo con DBZ3_NAMES_DIAG): resuelve la textura del rotulo y del icono en el banco
// global como lo hace sub_82096FF0 (k = tex - bank[+24]; off = bank[bank[+20] + 4k]; obj = bank + off + 20).
void DiagBank(uint8_t* base, int vc) {
  const uint32_t bank = REX_LOAD_U32(dbz3::GA(0x8238CE10));   // banco global (-12784 de sub_82092C58)
  if (!GuestPtr(bank)) {
    REXLOG_INFO("dbz3 names: BANCO global nulo (casilla {})", vc);
    return;
  }
  // el indice NO esta en el banco: sub_82096FF0 lo lee del global 0x8238CE14 (-12780)
  const uint32_t n = REX_LOAD_U32(bank + 16), idx = REX_LOAD_U32(dbz3::GA(0x8238CE14)), first = REX_LOAD_U32(bank + 24);
  const auto& c = GetVirtualCell(vc);
  for (int which = 0; which < 2; ++which) {
    const uint32_t tex = uint32_t(which == 0 ? c.name[0] : c.icon[0]);
    const uint32_t k = tex - first;
    const uint32_t off = GuestPtr(idx) && k < n ? REX_LOAD_U32(idx + 4 * k) : 0;
    const uint32_t obj = off ? REX_LOAD_U32(bank + off + 20) : 0;
    REXLOG_INFO("dbz3 names: BANCO casilla {} {} tex {} k {} n {} idx {:08X} off {:08X} obj {:08X} bank {:08X}",
                vc, which ? "icono" : "rotulo", tex, k, n, idx, off, obj, bank);
  }
}

void Apply(uint8_t* base, int vc, uint32_t lista_editor = 0, uint32_t inventario_editor = 0) {
  if (vc == t_active) return;
  Restore(base);
  if (vc < 0) return;
  const auto& c = GetVirtualCell(vc);
  for (int k = 0; k < 3; ++k) {
    t_saved_ids[k] = REX_LOAD_U16(SlotToId(k) + 2 * c.alias);
    REX_STORE_U16(SlotToId(k) + 2 * c.alias, uint16_t(c.id));
  }
  if (!lista_editor && dbz3::ficha98::Seleccion(base,t_save_buf,c.alias,int(c.id),t_z_host))
    t_z_at=t_save_buf+600+12*c.alias;
  if ((lista_editor || GuestPtr(t_save_buf)) && c.alias < kRandomSlot) {
    t_list_at = lista_editor ? lista_editor : t_save_buf + kSaveCustom + 14 * c.alias;
    dbz3::roster::GetCustomList(c.id, t_own_list);
    for (int k = 0; k < 7; ++k) {
      t_host_list[k] = REX_LOAD_U16(t_list_at + 2 * k);
      REX_STORE_U16(t_list_at + 2 * k, t_own_list[k]);
    }
    dbz3::roster::OwnNewCapsules(lista_editor ? inventario_editor : t_save_buf + kSaveInventory);   // sus capsulas, siempre tuyas
  }
  const uint32_t sel = REX_LOAD_U32(kSelectGlobal);
  const uint32_t tbl = GuestPtr(sel) ? SpriteTable(base, REX_LOAD_U32(sel + 16)) : 0;
  if (const uint32_t desc = BuildImage(base, tbl, vc, true)) {
    t_name_slot = tbl + 4 * (kNameImageBase + c.alias);
    t_name_saved = REX_LOAD_U32(t_name_slot);
    REX_STORE_U32(t_name_slot, desc);
  }
  if (NamesDiag())
    REXLOG_INFO("dbz3 names: APLICA casilla {} id {} alias {} rotulo {} -> entrada tbl[{}] {}",
                vc, c.id, c.alias, GetVirtualCell(vc).name[0], kNameImageBase + c.alias,
                t_name_slot ? "cambiada" : "SIN ROTULO (BuildImage=0)");
  if (NamesDiag() && t_name_slot && GuestPtr(t_name_saved))
    REXLOG_INFO("dbz3 names: NATIVO casilla {} alias {} tex nativa {} (bloque {:08X} {:08X})", vc, c.alias,
                REX_LOAD_U32(t_name_saved + kNameTpl.tex_block), REX_LOAD_U32(t_name_saved + kNameTpl.tex_block + 4),
                REX_LOAD_U32(t_name_saved + kNameTpl.tex_block + 8));
  if (NamesDiag()) DiagBank(base, vc);
  t_active = vc;
}

// r3 = task object; +48 = player state, or (nested: sub_82182210 / 82182930) a
// confirm-task state whose +16 is the player state.
// Ultima vez que corrio la logica de un jugador de la rueda (la seleccion de personajes comparte
// el byte de pantalla con el menu de Duelo, 14): lo usan las pantallas propias del port.
std::atomic<int64_t> g_select_seen_ms{0};

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch()).count();
}

void Enter(uint8_t* base, uint32_t obj, bool nested) {
  g_select_seen_ms = NowMs();
  if (t_depth++ == 0 && VirtualCellCount() > 0 && GuestPtr(obj)) {
    uint32_t st = REX_LOAD_U32(obj + 48);
    if (NamesDiag() && !nested && GuestPtr(st)) {
      static thread_local int last = -1;
      const int slot = int(int8_t(REX_LOAD_U8(st + 4)));
      if (slot != last) {
        last = slot;
        REXLOG_INFO("dbz3 names: menu slot(state+4)={} (activa {} alias {} rotulo {})", slot, t_active,
                    t_active >= 0 ? GetVirtualCell(t_active).alias : -1,
                    t_active >= 0 ? GetVirtualCell(t_active).name[0] : -1);
      }
    }
    if (nested && GuestPtr(st)) st = REX_LOAD_U32(st + 16);
    // La pantalla 22 lleva su propia copia de trabajo, separada del bloque de Duelo.
    t_save_buf = !EditorDeCapsulas(base) && GuestPtr(st) ? REX_LOAD_U32(st + 120) : 0;
    Apply(base, NewCellOfState(base, st));
  }
}

void Leave(uint8_t* base) {
  if (--t_depth == 0) Restore(base);
}

}  // namespace

// Editar habilidades US, pantalla 22. 82141C08 prepara dos bloques de 56416
// bytes. 82142040 lee siete u16 por casilla mediante 82141DB0 y actualiza la
// bandeja con 821B7420. 82142230 sólo los escribe cuando el editor confirma.
// Se presta la casilla únicamente durante esas dos tareas. Restore devuelve
// siempre la lista del anfitrión antes del guardado global de la pantalla.
static void EditorCapsulasUS(PPCContext& ctx, uint8_t* base, Dbz3GuestFn original) {
  if (t_depth || !EditorDeCapsulas(base)) return original(ctx, base);
  const uint32_t menu = REX_LOAD_U32(0x823EE740);
  if (!GuestPtr(menu)) return original(ctx, base);
  const uint32_t obj = REX_LOAD_U32(menu + 20), perfil = REX_LOAD_U32(menu + 32);
  if (!GuestPtr(obj) || perfil >= 2) return original(ctx, base);
  const uint32_t st = REX_LOAD_U32(obj + 48);
  if (!GuestPtr(st) || REX_LOAD_U8(st + 10) != 6) return original(ctx, base);
  const int vc = NewCellOfState(base, st);
  const uint32_t slot = REX_LOAD_U8(st + 4);
  if (vc < 0 || slot >= kRandomSlot || GetVirtualCell(vc).alias != slot) return original(ctx, base);
  const uint32_t datos = 0x8243AB30 + 56416 * perfil;
  ++t_depth;
  t_save_buf = 0;
  Apply(base, vc, datos + 2274 + 14 * slot, datos + 54365);
  original(ctx, base);
  Leave(base);
}

REX_HOOK_RAW(sub_82142040) { EditorCapsulasUS(ctx, base, __imp__sub_82142040); }
REX_HOOK_RAW(sub_82142230) { EditorCapsulasUS(ctx, base, __imp__sub_82142230); }

// Casilla nueva activa para el jugador cuyo estado del select se esta ejecutando en este
// hilo (-1 = casilla original). La usa el cambio de traje (roster_ext, sub_8217A5A0).
int dbz3_select_active_cell() { return t_active; }
bool dbz3_select_live() { return NowMs() - g_select_seen_ms.load() < 300; }

// Por jugador de la rueda: ultima vez que estaba eligiendo (estado sub_8217CC68 sin confirmar) y
// si ya confirmo. Con los dos confirmados lo siguiente es la eleccion de escenario, que comparte
// la pantalla 14 con el menu de Duelo.
namespace {
std::atomic<int64_t> g_browse_ms[2] = {0, 0};
std::atomic<uint8_t> g_confirmed{0};   // bit por jugador
}  // namespace
int64_t dbz3_select_browse_ms(int k) { return k == 0 || k == 1 ? g_browse_ms[k].load() : 0; }
// Menu de capsulas abierto (Normal / Custom / Edit Skills, sub_8217CB10): opcion resaltada del jugador
// k, o -1 si su menu no esta abierto ahora.
namespace {
std::atomic<int> g_cap_opt[2] = {-1, -1};
std::atomic<int64_t> g_cap_ms[2] = {0, 0};
}  // namespace
int dbz3_select_capsule_option(int k) {
  return (k == 0 || k == 1) && NowMs() - g_cap_ms[k].load() < 200 ? g_cap_opt[k].load() : -1;
}
int64_t dbz3_select_now_ms() { return NowMs(); }
bool dbz3_select_to_stage() { return g_confirmed.load() == 3; }
void dbz3_select_reset_flow() { g_confirmed = 0; }

#include "select_wheel_gen.inc"
#if defined(DBZ3_DUAL_REGION)
#include "select_wheel_gen_eu.inc"
#endif
#define DBZ3_WHEEL(a) DBZ3_CALL2(Wheel_##a, WheelEu_##a)

// Guest functions called directly below (US / EU/PAL twin).
DBZ3_EXTERN_EU(dbz3eu_sub_8217D8F8);
DBZ3_EXTERN_EU(dbz3eu_sub_8217D6C8);
DBZ3_EXTERN_EU(dbz3eu_sub_8217DFE8);
DBZ3_EXTERN_EU(dbz3eu_sub_8217E048);
DBZ3_EXTERN_EU(dbz3eu_sub_8217DE38);
DBZ3_EXTERN_EU(dbz3eu_sub_8217D828);
DBZ3_EXTERN_EU(dbz3eu_sub_820ACC80);
DBZ3_EXTERN_EU(dbz3eu_sub_820B0670);

DBZ3_HOOK(sub_8217D710, dbz3eu_sub_8217D6C8) { DBZ3_WHEEL(8217D710)(ctx, base); }
DBZ3_HOOK(sub_8217DB20, dbz3eu_sub_8217DAD8) { DBZ3_WHEEL(8217DB20)(ctx, base); }
DBZ3_HOOK(sub_8217DC38, dbz3eu_sub_8217DBF0) { DBZ3_WHEEL(8217DC38)(ctx, base); }
DBZ3_HOOK(sub_8217E410, dbz3eu_sub_8217E3C8) { DBZ3_WHEEL(8217E410)(ctx, base); }
// Creates a wheel object (returns it in r3; +48 = wheel data, 2368 B here).
DBZ3_HOOK(sub_8217E6D8, dbz3eu_sub_8217E690) {
  DBZ3_WHEEL(8217E6D8)(ctx, base);
  std::lock_guard<std::mutex> lk(g_mu);
  if (ctx.r3.u32) {
    const uint32_t d = REX_LOAD_U32(ctx.r3.u32 + 48);
    g_wheel_objs[ctx.r3.u32] = d;
    // SLOTS_PJ-02: la creacion ya paso por sub_8217E490 (lr 0x8217E788), que apunto la mascara base y la pagina.
    // Borrarlas aqui dejaba la rueda sin rehacer al cambiar de pagina (RefreshDynamicWheelForState salia sin mascara):
    // se quedaba con el mapa y el numero de casillas de la pagina anterior. Se rehacen con lo de esta rueda nueva.
    g_wheel_base_masks[ctx.r3.u32] = REX_LOAD_U64(d + 16) & ~dbz3::roster::ExtraUnlockMask();
    g_wheel_page_versions[ctx.r3.u32] = g_dynamic_page_version.load();
  }
}

// Puts the cursor on the FIRST cell of slot r4 (r3 = wheel data); the select
// does it when a player confirms. A cursor on a new cell of that host slot stays
// on it (the host's own cells are hidden from the search).
DBZ3_HOOK(sub_8217DE80, dbz3eu_sub_8217DE38) {
  const uint32_t d = ctx.r3.u32;
  const int vc = NewCellOfWheel(base, d);
  uint32_t hidden[kCells];
  uint32_t nh = 0;
  uint8_t alias = 0;
  if (vc >= 0 && int8_t(ctx.r4.s32) == int8_t(GetVirtualCell(vc).alias)) {
    alias = uint8_t(GetVirtualCell(vc).alias);
    const uint32_t cur = REX_LOAD_U32(d + 40);
    for (uint32_t at = d + kCellBase + 2; at < cur && nh < kCells; at += kCellSize) {
      if (REX_LOAD_U8(at) == alias) {
        REX_STORE_U8(at, 0x7F);
        hidden[nh++] = at;
      }
    }
  }
  DBZ3_WHEEL(8217DE80)(ctx, base);
  for (uint32_t k = 0; k < nh; ++k) REX_STORE_U8(hidden[k], alias);
}

// Rebuilds the wheel for a slot mask (r3 = wheel object, r4 = u64 mask).
DBZ3_HOOK(sub_8217E490, dbz3eu_sub_8217E448) {
  const uint32_t obj = ctx.r3.u32;
  const uint64_t mask = ctx.r4.u64;
  if (!obj) return;
  const uint32_t d = REX_LOAD_U32(obj + 48);
  {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_wheel_base_masks.count(obj))
      g_wheel_base_masks[obj] = mask & ~dbz3::roster::ExtraUnlockMask();
  }
  if (VirtualCellCount() > 0)   // ACTA_9: de donde viene cada mascara (creacion del juego o refresco de pagina)
    REXLOG_INFO("dbz3 rueda: sub_8217E490 rueda {:08X} mascara {:016X} pagina {}", obj, mask, dbz3::roster::DynamicRosterPage());
  int8_t cur_slot = 0;
  if (const uint32_t cur = REX_LOAD_U32(d + 40)) cur_slot = int8_t(REX_LOAD_U8(cur + 2));
  const int cur_vc = NewCellOfWheel(base, d);
  REX_STORE_U64(d + 16, mask);
  uint32_t n = 0;
  for (uint32_t s = 0; s < kRealSlots; ++s) n += (mask >> s) & 1;
  n += uint32_t(NewCellsFor(base, mask).size());
  REX_STORE_U8(d + 12, uint8_t(n));
  ctx.r3.u64 = d;
  DBZ3_CALL2(sub_8217D940, dbz3eu_sub_8217D8F8)(ctx, base);
  REX_STORE_U32(d + 40, 0);
  std::memset(base + d + kCellBase, 0, kCells * kCellSize);
  std::memset(base + d + kPosBase, 0, kCells * 8);
  ctx.r3.u64 = d;
  DBZ3_CALL2(sub_8217D710, dbz3eu_sub_8217D6C8)(ctx, base);
  ctx.r3.u64 = d;
  DBZ3_CALL2(sub_8217E030, dbz3eu_sub_8217DFE8)(ctx, base);
  ctx.r3.u64 = d;
  DBZ3_CALL2(sub_8217E090, dbz3eu_sub_8217E048)(ctx, base);
  if (cur_vc >= 0) {  // seguir en la casilla nueva tras reconstruir
    std::lock_guard<std::mutex> lk(g_mu);
    const auto& map = g_wheels[d];
    for (uint32_t k = 0; k < kCells; ++k) {
      if (map[k] == cur_vc) REX_STORE_U32(d + 40, d + kCellBase + kCellSize * k);
    }
  }
  ctx.r3.u64 = d;
  ctx.r4.s64 = cur_slot;
  DBZ3_CALL2(sub_8217DE80, dbz3eu_sub_8217DE38)(ctx, base);
  ctx.r3.u64 = d;
  DBZ3_CALL2(sub_8217D870, dbz3eu_sub_8217D828)(ctx, base);
  {
    std::lock_guard<std::mutex> lk(g_mu);
    g_wheel_page_versions[obj] = g_dynamic_page_version.load();
  }
}

#if __has_include("ingame/rueda_alt_guest.inl")
#include "ingame/rueda_alt_guest.inl"
#else
namespace dbz3::ingame::rueda_alt { static void GuestTick(PPCContext&, uint8_t*, bool) {} }
#endif

static thread_local bool refreshing_page = false;
void RefreshDynamicWheelForState(PPCContext& ctx, uint8_t* base, bool nested) {
  const uint32_t obj = ctx.r3.u32;
  if (!GuestPtr(obj)) return;
  uint32_t state = REX_LOAD_U32(obj + 48);
  if (!GuestPtr(state)) return;
  if (nested) state = REX_LOAD_U32(state + 16);
  if (!GuestPtr(state)) return;
  const uint32_t wheel = REX_LOAD_U32(state + 40);
  if (!GuestPtr(wheel)) return;
  uint64_t base_mask = 0;
  const uint64_t generation = g_dynamic_page_version.load();
  {
    std::lock_guard<std::mutex> lk(g_mu);
    const auto it = g_wheel_base_masks.find(wheel);
    if (!g_wheel_objs.count(wheel) || it == g_wheel_base_masks.end() ||
        g_wheel_page_versions[wheel] == generation) return;
    // +16 son CASILLAS, no IDs como +56 del estado del modo. Los seis IDs
    // prestables 22..26 y 31 son casillas nativas distintas en esta mascara.
    // Tomar la ultima mascara del juego, incluso si cambio despues de crear
    // la rueda. Las altas las anade NewCellsFor aparte, una sola vez.
    // ACTA_9 (F1): con roster paginado (aunque la rueda no sea ancha) la mascara es la del juego. `base | ExtraUnlockMask()`
    // mete en esta mascara de CASILLAS los bits de ID 22-26 y 31 y desbloquea seis nativos que la partida no tenia (medido: 8 -> 14).
    // Sin paginas (pocos paquetes) esos seis IDs si necesitan su casilla nativa: se conserva el OR de siempre.
    if (dbz3::roster::WideWheel() || dbz3::roster::DynamicRosterPageCount() > 1) {
      const uint32_t d = REX_LOAD_U32(wheel + 48);
      if (!GuestPtr(d) || d != g_wheel_objs.at(wheel)) return;
      base_mask = REX_LOAD_U64(d + 16);
    } else {
      base_mask = it->second | dbz3::roster::ExtraUnlockMask();
    }
  }
  const PPCContext saved = ctx;
  ctx.r3.u64 = wheel;
  ctx.r4.u64 = base_mask;
  refreshing_page = true;
  DBZ3_CALL2(sub_8217E490, dbz3eu_sub_8217E448)(ctx, base);
  refreshing_page = false;
  ctx = saved;
}

// Assigns a slot to every cell (r3 = wheel data): available slots in order, each
// new cell right after its `after` slot (else at the end), then the random cell.
DBZ3_HOOK(sub_8217E030, dbz3eu_sub_8217DFE8) {
  const uint32_t d = ctx.r3.u32;
  // El refresco de pagina no es una entrada en el select: P1 puede estar ya confirmado.
  if (!refreshing_page) dbz3::roster::ClearPickedCells();
  const uint64_t mask = REX_LOAD_U64(d + 16);
  std::array<int8_t, kCells> map;
  map.fill(-1);
  uint32_t n = 0;
  auto add = [&](uint32_t slot, int vc) {
    if (n >= kCells) return;
    REX_STORE_U8(d + kCellBase + kCellSize * n + 2, uint8_t(slot));
    map[n++] = int8_t(vc);
  };
  const std::vector<int> news = NewCellsFor(base, mask);
  std::vector<bool> placed(news.size(), false);
  for (uint32_t s = 0; s < kRandomSlot; ++s) {
    if (!((mask >> s) & 1)) continue;
    add(s, -1);
    for (size_t i = 0; i < news.size(); ++i) {  // casillas nuevas que van tras esta
      if (!placed[i] && GetVirtualCell(news[i]).after == s) {
        add(GetVirtualCell(news[i]).alias, news[i]);
        placed[i] = true;
      }
    }
  }
  for (size_t i = 0; i < news.size(); ++i) {
    if (!placed[i]) add(GetVirtualCell(news[i]).alias, news[i]);
  }
  if ((mask >> kRandomSlot) & 1) add(kRandomSlot, -1);
  {
    std::lock_guard<std::mutex> lk(g_mu);
    g_wheels[d] = map;
    auto& ids = g_wheel_ids[d];
    for (uint32_t k = 0; k < kCells; ++k) ids[k] = map[k] < 0 ? -1 : dbz3::roster::OnlineWireId(int(GetVirtualCell(map[k]).id));
  }
  if (VirtualCellCount() > 0) {   // ACTA_9: reparto de la rueda (mascara de casillas, celdas nuevas y huecos), una linea por rehecho
    std::string m;
    for (uint32_t k = 0; k < n; ++k) m += (map[k] < 0 ? "-" : std::to_string(map[k])) + (k + 1 < n ? "," : "");
    REXLOG_INFO("dbz3 rueda: rehecha mascara {:016X} extra {:016X} nativas {} nuevas {}/{} celdas {} mapa [{}]", mask,
                dbz3::roster::ExtraUnlockMask(), n - uint32_t(news.size()) - (((mask >> kRandomSlot) & 1) ? 1u : 0u),
                news.size(), VirtualCellCount(), n, m);
  }
  REX_STORE_U32(d + 40, d + kCellBase);
  DBZ3_CALL2(sub_8217D870, dbz3eu_sub_8217D828)(ctx, base);
}

namespace {
using dbz3::ingame::rueda_alt::Vista94;
using dbz3::ingame::rueda_alt::vistas94;
using dbz3::ingame::rueda_alt::radio94;

// El campo del sprite es s16. E1B0 encola el dibujo y 82092C80 puede
// pedir la textura más tarde. Conservar la clave por lado y posición fuera
// de la llamada, igual que WheelSpriteKey, sin ocupar plazas del roster.
constexpr uint32_t textura94 = dbz3::roster::kWheelSprite + dbz3::roster::kWheelSpriteCount;
static_assert(textura94 + 4 * radio94 <= 0x8000);
std::array<std::atomic<uint32_t>, 4 * radio94> claves94{};
uint32_t ResolverIcono94(uint32_t textura) {
  const uint32_t i = textura - textura94;
  if (i >= claves94.size()) return dbz3::roster::WheelSpriteKey(textura);
  const uint32_t clave = claves94[i].load();
  return clave ? clave - 1u : dbz3::roster::WheelSpriteKey(textura);
}

void SoltarIcono94(PPCContext& ctx, uint8_t* base, uint32_t sprite) {
  if (!sprite) return;
  PPCContext c = ctx;
  c.r3.u64 = sprite;
  c.r4.u64 = 1;
  DBZ3_CALL2(sub_820ACCF0, dbz3eu_sub_820ACC80)(c, base);
}

void LiberarVista94(PPCContext& ctx, uint8_t* base, uint32_t d) {
  auto it = vistas94.find(d);
  if (it == vistas94.end()) return;
  for (const auto& icono : it->second.externos) SoltarIcono94(ctx, base, icono.sprite);
  vistas94.erase(it);
}

uint32_t IconoExterno94(PPCContext& ctx, uint8_t* base, uint32_t d, Vista94& vista, int i, int id) {
  auto& icono = vista.externos[i];
  if (icono.sprite && icono.id == id) return icono.sprite;
  const auto& catalogo = dbz3::roster::WheelExtras();
  const auto it = std::find_if(catalogo.begin(), catalogo.end(), [id](const auto& e) { return e.id == id; });
  if (it == catalogo.end() || it->cell.icon[0] < 0) return 0;
  const auto* r = it->cell.icon;
  const std::array<int32_t, 4> rect{r[1], r[2], r[3], r[4]};
  const int indice = i + vista.lado * 2 * radio94;
  const auto textura = uint32_t(r[0]);
  const bool disco = r[0] >= dbz3::roster::kWheelDisk;
  const uint32_t clave = disco ? textura94 + indice : textura;
  if (disco) claves94[indice].store(textura + 1u);
  if (!icono.sprite || icono.rect != rect || icono.textura != clave) {
    SoltarIcono94(ctx, base, icono.sprite);
    icono = {};
    const int32_t recorte[5]{int32_t(clave), r[1], r[2], r[3], r[4]};
    const auto tabla = SpriteTable(base, REX_LOAD_U32(d));
    const auto desc = BuildRectImage(base, tabla, recorte, false, -1 - indice);
    if (!desc) return 0;
    PPCContext c = ctx;
    const uint32_t scale = REX_LOAD_U32(dbz3::GuestAddr(kSpriteScale, 0x8201F604));
    float fs;
    std::memcpy(&fs, &scale, 4);
    c.f1.f64 = double(fs);
    c.r3.u64 = desc;
    DBZ3_CALL2(sub_820B06E0, dbz3eu_sub_820B0670)(c, base);
    icono.sprite = c.r3.u32;
    icono.rect = rect;
  }
  icono.id = id;
  icono.textura = clave;
  return icono.sprite;
}
}  // namespace

// El dibujo del juego lee +4 de cada casilla visible. Leer todas las fuentes
// antes de sustituir evita encadenar dos permutas. El cursor, los anfitriones,
// los marcos y el orden físico siguen intactos incluso al confirmar o sortear.
DBZ3_HOOK(sub_8217E1B0, dbz3eu_sub_8217E168) {
  const uint32_t d = ctx.r3.u32;
  auto it = vistas94.find(d);
  if (it == vistas94.end() || it->second.orden.empty() || dbz3::ingame::Online() || dbz3::ingame::rueda_alt::Activa() ||
      dbz3::whatif::Rueda() || EditorDeCapsulas(base)) return orig(ctx, base);
  auto& vista = it->second;
  const auto& montadas = vista.montadas;
  const int n = int(montadas.size());
  const uint32_t cur = REX_LOAD_U32(d + 40);
  if (n != REX_LOAD_U8(d + 12) || n < 3 || REX_LOAD_U8(d + 10) == 2) return orig(ctx, base);
  const auto centro = std::find_if(montadas.begin(), montadas.end(), [cur](auto par) { return par.second == cur; });
  if (centro == montadas.end()) return orig(ctx, base);
  const auto& orden = vista.orden;
  const auto pos = std::find(orden.begin(), orden.end(), centro->first);
  if (pos == orden.end()) return orig(ctx, base);
  struct Cambio { uint32_t at, antes, despues; };
  std::array<Cambio, 2 * radio94> cambios{};
  int total = 0;
  const int radio = std::min(radio94, (n - 1) / 2);
  for (int paso = -radio; paso <= radio; ++paso) {
    if (!paso) continue;
    const auto& destino = montadas[(int(centro - montadas.begin()) + paso + n) % n];
    const int id = orden[(int(pos - orden.begin()) + paso + int(orden.size())) % int(orden.size())];
    if (destino.first == id) continue;
    const auto origen = std::find_if(montadas.begin(), montadas.end(), [id](auto par) { return par.first == id; });
    const int i = paso + radio94 - (paso > 0);
    const uint32_t icono = origen != montadas.end() ? REX_LOAD_U32(origen->second + 4)
                            : IconoExterno94(ctx, base, d, vista, i, id);
    const auto at = destino.second + 4;
    if (icono) cambios[total++] = {at, REX_LOAD_U32(at), icono};
  }
  for (int k = 0; k < total; ++k) REX_STORE_U32(cambios[k].at, cambios[k].despues);
  orig(ctx, base);
  for (int k = 0; k < total; ++k) REX_STORE_U32(cambios[k].at, cambios[k].antes);
}

// Frees the icon / frame sprites of every cell (r3 = wheel data).
DBZ3_HOOK(sub_8217D940, dbz3eu_sub_8217D8F8) {
  const uint32_t d = ctx.r3.u32;
  LiberarVista94(ctx, base, d);
  for (uint32_t k = 0; k < kCells; ++k) {
    for (uint32_t off : {4u, 8u}) {
      const uint32_t at = d + kCellBase + kCellSize * k + off;
      if (const uint32_t sprite = REX_LOAD_U32(at)) {
        ctx.r3.u64 = sprite;
        ctx.r4.u64 = 1;
        DBZ3_CALL2(sub_820ACCF0, dbz3eu_sub_820ACC80)(ctx, base);
        REX_STORE_U32(at, 0);
      }
    }
  }
}

// Cursor changed (r3 = wheel data): copies the cell's per-slot data to the player
// block. Inside a player's select logic, re-evaluate the new-cell context.
DBZ3_HOOK(sub_8217D870, dbz3eu_sub_8217D828) {
  const uint32_t d = ctx.r3.u32;
  orig(ctx, base);
  const int vc=NewCellOfWheel(base,d);
  if (t_depth>0) Apply(base,vc);
  if (vc>=0 && GuestPtr(d))
    dbz3::ficha98::Cursor(base,REX_LOAD_U32(d+36),int(GetVirtualCell(vc).id));
}

// Select data -> save (r3 = select data: +68 custom capsules per slot, +1094 inventory;
// called through a pointer): while a new character's own list is swapped in, the save
// must get the host slot's list.
DBZ3_HOOK(sub_82179880, dbz3eu_sub_82179838) {
  const bool z=t_z_at && ctx.r3.u32==t_save_buf;
  uint8_t propia[12];
  if (z) {
    std::memcpy(propia,base+t_z_at,12);
    std::memcpy(base+t_z_at,t_z_host,12);
  }
  const bool swapped = t_list_at && ctx.r3.u32 == t_save_buf;
  uint16_t own[7];
  if (swapped) {
    for (int k = 0; k < 7; ++k) {
      own[k] = REX_LOAD_U16(t_list_at + 2 * k);
      REX_STORE_U16(t_list_at + 2 * k, t_host_list[k]);
    }
  }
  orig(ctx, base);
  if (z) std::memcpy(base+t_z_at,propia,12);
  if (swapped) for (int k = 0; k < 7; ++k) REX_STORE_U16(t_list_at + 2 * k, own[k]);
}

// Pasar de pagina con el cursor en un personaje anadido: se ancla como a los ya elegidos, para que siga en su
// plaza. Si se marchaba, el cursor caia por posicion en otro y sub_8217DE80 no hallaba su casilla (rueda sin caras).
std::array<uint32_t, 2> g_browse_state{};   // ultimo estado de sub_8217CC68 por jugador (hilo del juego)
void ProcessPageKeepingCursor(uint8_t* base) {
  struct Prev { int id = -1, host = -1, wire = -1; bool set = false; } prev[2];
  if (!dbz3::net::Session::Get().active() && !dbz3::ingame::rueda_alt::Activa()) {
    for (int k = 0; k < 2; ++k) {
      if (!g_browse_state[k] || NowMs() - g_browse_ms[k] > 250) continue;   // ya eligio o no esta en la rueda
      const int vc = NewCellOfState(base, g_browse_state[k]);
      if (vc < 0) continue;
      for (int h = 0; h < 256 && prev[k].id < 0; ++h)
        if ((prev[k].id = dbz3::roster::PickedCellFor(k, h)) >= 0) prev[k].host = h;
      if (prev[k].id >= 0) prev[k].wire = dbz3::roster::OnlineWireId(prev[k].id);
      prev[k].set = true;
      dbz3::roster::SetPickedCell(k, int(GetVirtualCell(vc).id), -2);   // -2: ninguna plaza lo lee como eleccion
    }
  }
  uint64_t removed = 0, added = 0;
  if (dbz3::roster::ProcessDynamicRosterPage(removed, added)) ++g_dynamic_page_version;
  for (int k = 0; k < 2; ++k) {
    if (!prev[k].set) continue;
    const bool sigue = prev[k].id >= 0 && dbz3::roster::OnlineWireId(prev[k].id) == prev[k].wire;
    dbz3::roster::SetPickedCell(k, sigue ? prev[k].id : -1, sigue ? prev[k].host : -1);
  }
}

// Per-player select states (r3 = task object, +48 = player state).
void RefreshDynamicWheelForState(PPCContext& ctx, uint8_t* base, bool nested);
#define DBZ3_SELECT_PLAYER_HANDLER(fn, eu, nested) \
  DBZ3_HOOK(fn, eu) {                              \
    if (!(nested)) {                               \
      ProcessPageKeepingCursor(base);              \
    }                                              \
    RefreshDynamicWheelForState(ctx, base, nested); \
    dbz3::ingame::rueda_alt::GuestTick(ctx, base, nested); \
    Enter(base, ctx.r3.u32, nested);               \
    orig(ctx, base);                               \
    Leave(base);                                   \
  }
DBZ3_SELECT_PLAYER_HANDLER(sub_8217CFC8, dbz3eu_sub_8217CF80, false)
DBZ3_SELECT_PLAYER_HANDLER(sub_82180E90, dbz3eu_sub_82180E48, false)
DBZ3_SELECT_PLAYER_HANDLER(sub_82182210, dbz3eu_sub_821821C8, true)
DBZ3_SELECT_PLAYER_HANDLER(sub_82182930, dbz3eu_sub_821828E8, true)
#undef DBZ3_SELECT_PLAYER_HANDLER

// Tras confirmar el personaje: menu de capsulas del jugador (estado +48: +2 resultado, 1 elegido y -1
// atras; +7 jugador; +10 tipo de menu, 2-4 el de opciones; +12 opcion, 0 Normal, 1 Custom, 2 Edit Skills; +4
// casilla; +120 copia de la partida, listas Custom en +68 + 14*casilla; estudio 2026-10-12). En
// TAG TEAM cada miembro lleva lo que se elige aqui (tagteam_panel.cpp). Dentro de Enter: con una
// casilla nueva la lista de la copia ya es la del personaje nuevo.
DBZ3_HOOK(sub_8217CB10, dbz3eu_sub_8217CAC8) {
  Enter(base, ctx.r3.u32, false);
  const uint32_t tobj = ctx.r3.u32;
  const uint32_t tst = GuestPtr(tobj) ? REX_LOAD_U32(tobj + 48) : 0;
  const int8_t before = tst && GuestPtr(tst) ? int8_t(REX_LOAD_U8(tst + 2)) : 0;
  orig(ctx, base);
  if (tst && GuestPtr(tst) && dbz3::ingame::TagTeamMode()) {
    // opcion resaltada del menu de opciones (tipo 2-4: objeto en +52, su interior en +48, opcion en +0)
    const uint8_t pk = REX_LOAD_U8(tst + 7), pkind = REX_LOAD_U8(tst + 10);
    const uint32_t w = REX_LOAD_U32(tst + 52);
    const uint32_t inner = GuestPtr(w) ? REX_LOAD_U32(w + 48) : 0;
    if (pk < 2 && pkind >= 2 && pkind <= 4 && GuestPtr(inner)) {
      if (NowMs() - g_cap_ms[pk].load() > 1000)
        REXLOG_INFO("dbz3 tag: menu de capsulas del jugador {} abierto (estado {:08X}, menu {:08X}, interior {:08X})", pk + 1, tst,
                    w, inner);
      const int opt = REX_LOAD_U8(inner);   // medido 2026-10-12: 0 Normal, 1 Custom, 2 Edit Skills (igual en estado +12)
      if (opt != g_cap_opt[pk].load()) REXLOG_INFO("dbz3 tag: menu de capsulas del jugador {}: opcion {}", pk + 1, opt);
      g_cap_opt[pk] = opt;
      g_cap_ms[pk] = NowMs();
    }
    const int8_t after = int8_t(REX_LOAD_U8(tst + 2));
    // elegido: +2 pasa a 1; atras: la tarea vuelve a la rueda (sub_8217CC68). +2 = -1 no basta: puede
    // valer ya -1 de un atras anterior (2026-10-12, el atras no llegaba)
    const bool back = REX_LOAD_U32(tobj + 28) == dbz3::GA(0x8217CC68u) && after != 1;
    if ((after != before && after == 1) || back) {
      if (pk < 2) g_cap_ms[pk] = 0;
      const uint8_t kind = REX_LOAD_U8(tst + 10), option = REX_LOAD_U8(tst + 12);
      const int8_t cell = int8_t(REX_LOAD_U8(tst + 4));
      const uint32_t buf = REX_LOAD_U32(tst + 120);
      uint16_t custom[7];
      std::fill(custom, custom + 7, uint16_t(0xFFFF));
      if (GuestPtr(buf) && cell >= 0 && cell < 38) {
        for (uint32_t k = 0; k < 7; ++k) custom[k] = REX_LOAD_U16(buf + 68 + 14 * uint32_t(cell) + 2 * k);
      }
      REXLOG_INFO("dbz3 tag: menu de capsulas del jugador {}: {} (menu {}, opcion {}, casilla {})", REX_LOAD_U8(tst + 7) + 1,
                  back ? "atras" : "elegido", kind, option, cell);
      dbz3::ingame::OnCapsuleChoice(REX_LOAD_U8(tst + 7), !back, kind >= 2 && kind <= 4 ? option : 0, custom);
    }
  }
  Leave(base);
}

void dbz3_select_refresh_preview(PPCContext& ctx, uint8_t* base);   // roster_ext.cpp

// Confirmar personaje (sub_8217ADE8 escribe el ID del jugador en 0x824BA12F + jugador
// desde las tablas casilla -> ID, cambiadas mientras esta en una casilla nueva): se
// recuerda la eleccion para el inicio del combate (dbz3::roster::PickedCellFor).
DBZ3_HOOK(sub_8217CC68, dbz3eu_sub_8217CC20) {
  {   // L1/R1: este es el estado de elegir en la rueda; la peticion de pagina se atiende aqui (hilo del juego)
    const uint32_t st = GuestPtr(ctx.r3.u32) ? REX_LOAD_U32(ctx.r3.u32 + 48) : 0;
    if (GuestPtr(st) && REX_LOAD_U8(st + 7) < 2) {
      g_browse_state[REX_LOAD_U8(st + 7)] = st;
      g_browse_ms[REX_LOAD_U8(st + 7)] = NowMs();
    }
    ProcessPageKeepingCursor(base);
    RefreshDynamicWheelForState(ctx, base, false);
    dbz3::ingame::rueda_alt::GuestTick(ctx, base, false);
  }
  dbz3::ingame::rueda_alt::EntradaRueda entrada;
  const uint32_t azar_pad = dbz3::ingame::rueda_alt::AzarClasico(ctx, base, entrada);
  dbz3_select_refresh_preview(ctx, base);   // LT/RT: la vista previa en la forma elegida
  constexpr dbz3::GA kPicked = 0x824BA12F;   // EU 0x824BA11F (tools/eu_map.py)
  uint8_t before[2] = {REX_LOAD_U8(kPicked), REX_LOAD_U8(kPicked + 1)};
  Enter(base, ctx.r3.u32, false);
  const int vc = t_active;
  // confirmar = la tarea pasa de este estado (la rueda) al siguiente; jugador en st+7
  const uint32_t tobj = ctx.r3.u32, tst = GuestPtr(tobj) ? REX_LOAD_U32(tobj + 48) : 0;
  const uint32_t handler = GuestPtr(tobj) ? REX_LOAD_U32(tobj + 28) : 0;
  orig(ctx, base);
  entrada.Restaurar(base);
  if (azar_pad) REX_STORE_U16(azar_pad + 14, REX_LOAD_U16(azar_pad + 14) & ~0x4000);
  if (tst && GuestPtr(tst) && REX_LOAD_U8(tst + 7) < 2) {
    const uint8_t k = REX_LOAD_U8(tst + 7);
    if (REX_LOAD_U32(tobj + 28) == handler) {
      g_browse_ms[k] = NowMs();
      g_confirmed &= uint8_t(~(1u << k));
    } else {
      g_confirmed |= uint8_t(1u << k);
    }
  }
  if (tst && GuestPtr(tst) && REX_LOAD_U32(tobj + 28) != handler && REX_LOAD_U8(tst + 7) < 2) {   // aviso (R1)
    dbz3::ingame::AvisarEleccion(REX_LOAD_U8(tst + 7), REX_LOAD_U8(kPicked + REX_LOAD_U8(tst + 7)));
  }
  if (tst && GuestPtr(tst) && REX_LOAD_U32(tobj + 28) != handler && dbz3::ingame::TagTeamMode()) {
    const uint8_t k = REX_LOAD_U8(tst + 7);
    if (k < 2) {
      const uint8_t id = REX_LOAD_U8(kPicked + k);
      if (dbz3::ingame::OnSelectPicked(k, id)) {   // TAG TEAM: miembro elegido, sigue en la rueda
        Leave(base);
        return;
      }
    }
  }
  if (tst && GuestPtr(tst) && REX_LOAD_U32(tobj + 28) != handler && REX_LOAD_U8(tst + 7) < 2)
    g_browse_ms[REX_LOAD_U8(tst + 7)] = 0;
  for (int k = 0; k < 2; ++k) {
    const uint8_t now = REX_LOAD_U8(kPicked + k);
    // Elegir la misma plaza que en el combate anterior no cambia el byte, pero es una eleccion.
    const bool confirma = tst && GuestPtr(tst) && REX_LOAD_U32(tobj + 28) != handler && REX_LOAD_U8(tst + 7) == k;
    if (now == before[k] && !confirma) continue;
    if (vc >= 0 && now == GetVirtualCell(vc).id) {
      dbz3::roster::SetPickedCell(k, int(now), int(t_saved_ids[0]));
    } else {
      dbz3::roster::SetPickedCell(k, -1, -1);
    }
  }
  Leave(base);
}

DBZ3_HOOK(sub_82180AA0, dbz3eu_sub_82180A58) {
  dbz3_trace_sub_82180AA0(ctx, base);
  Enter(base, ctx.r3.u32, false);
  orig(ctx, base);
  Leave(base);
}

// Portrait request (r3 = portrait object, r4 = slot): remember which new cell
// asked for it; the portrait loads later in its own task (sub_8217F3F0).
DBZ3_HOOK(sub_8217F520, dbz3eu_sub_8217F4D8) {
  dbz3_trace_sub_8217F520(ctx, base);
  if (ctx.r3.u32) {
    std::lock_guard<std::mutex> lk(g_mu);
    if (t_active >= 0 && t_active < VirtualCellCount()) g_portrait_obj[ctx.r3.u32] = GetVirtualCell(t_active);
    else g_portrait_obj.erase(ctx.r3.u32);
  }
  orig(ctx, base);
}

namespace {
// 8217F478 (EU 8217F430) espera una casilla distinta de -1. El setter
// 8217F520 puede cambiarla mientras se espera, sin acumular otra peticion.
void WaitPortrait(uint8_t* base, uint32_t obj) {
  REX_STORE_U32(obj + 48, 0);
  REX_STORE_U32(obj + 28, dbz3::GuestAddr(0x8217F478, 0x8217F430));
}

int PortraitBankWhy(uint8_t* base, uint32_t z) {   // 0 = valido; si no, el primer requisito que falla (ACTA_9: diagnostico)
  using dbz3::roster::FormSelectionRange;
  if (!FormSelectionRange(z, 32)) return 1;
  if (REX_LOAD_U32(z) != 0x23415A54) return 2;
  if (!REX_LOAD_U32(z + 16) || REX_LOAD_U32(z + 24) != 0) return 3;
  // El consumidor busca la textura cero incluso si falla el registro del banco.
  const uint32_t idx = REX_LOAD_U32(z + 20);
  const uint64_t bytes = 4ull * REX_LOAD_U32(z + 16);
  if (idx < 32 || (idx & 3) || uint64_t(z) + idx + bytes > (1ull << 32)) return 4;
  if (!FormSelectionRange(z + idx, size_t(bytes))) return 5;
  const uint32_t off = REX_LOAD_U32(z + idx);
  if (off < 32 || (off & 3) || off > UINT32_MAX - z) return 6;
  if (!FormSelectionRange(z + off, 48)) return 7;
  if (REX_LOAD_U32(z + off) != 0) return 8;
  const uint32_t dds = REX_LOAD_U32(z + off + 20), length = REX_LOAD_U32(z + off + 24);
  if (dds > UINT32_MAX - z || length < 128) return 9;
  if (!FormSelectionRange(z + dds, length)) return 10;
  return REX_LOAD_U32(z + dds) == 0x44445320 ? 0 : 11;  // DDS de portrait_bin / portrait_ready
}
bool PortraitBank(uint8_t* base, uint32_t z) { return PortraitBankWhy(base, z) == 0; }
}  // namespace

// Portrait load: fid = table[slot][variant] (u32 [39][2]).
DBZ3_HOOK(sub_8217F3F0, dbz3eu_sub_8217F3A8) {
  dbz3_trace_sub_8217F3F0(ctx, base);
  const uint32_t obj = ctx.r3.u32;
  dbz3::roster::VirtualCell c;
  if (VirtualCellCount() > 0) {
    std::lock_guard<std::mutex> lk(g_mu);
    auto it = g_portrait_obj.find(ctx.r3.u32);
    if (it != g_portrait_obj.end()) c = it->second;
  }
  // OC5 19/12: la particion data_cmn solo reserva 8192 entradas sin dbz3_rueda_sin_topes (sub_82083618, roster_ext.cpp):
  // un retrato con fid >= 8192 se carga en un banco invalido y la guarda de abajo acababa cerrando el juego (medido en
  // opus2, fids 8365/8424, banco 44A5E460). Si no cabe, el hueco usa el retrato nativo del donante.
  const uint32_t lim = dbz3::roster::WideWheel() ? 65536u : 8192u;
  const bool cabe = (c.portrait[0] & 0xFFFFu) < lim && (c.portrait[1] & 0xFFFFu) < lim;
  const bool replace = c.portrait[0] != 0xFFFFFFFFu && cabe;
  if (c.portrait[0] != 0xFFFFFFFFu && !cabe) {
    static std::atomic<bool> avisado{false};
    if (!avisado.exchange(true))
      REXLOG_WARN("dbz3 rueda: retrato {}/{} no cabe en la particion ({} entradas; falta dbz3_rueda_sin_topes): retrato del donante",
                  c.portrait[0] & 0xFFFFu, c.portrait[1] & 0xFFFFu, lim);
  }
  const uint32_t at = kPortraits + 8 * c.alias;
  uint32_t old0 = 0, old1 = 0;
  if (replace) {
    old0 = REX_LOAD_U32(at);
    old1 = REX_LOAD_U32(at + 4);
    REX_STORE_U32(at, c.portrait[0]);
    REX_STORE_U32(at + 4, c.portrait[1]);
  }
  orig(ctx, base);
  if (replace) {
    REX_STORE_U32(at, old0);
    REX_STORE_U32(at + 4, old1);
  }
  // 82083968 devuelve -1 al agotar los 128 nodos globales. No dejarlo en
  // +48: tanto la cancelacion como la recogida lo tratarian como puntero.
  if (!dbz3::roster::WideWheel()) return;
  const uint32_t node = REX_LOAD_U32(obj + 48);
  if (!node || node == 0xFFFFFFFFu) {
    WaitPortrait(base, obj);
    static std::atomic<bool> warned{false};
    if (!warned.exchange(true)) REXLOG_WARN("dbz3 rueda: cola AFS llena, retrato diferido");
  }
}

// Comprobar ANTES de que el juego suelte el anterior y separe el nuevo de
// su nodo. Un aviso de 820800A8 no detiene la lectura del indice en 8217F2D8.
DBZ3_HOOK(sub_8217F250, dbz3eu_sub_8217F208) {
  // ACTA_9: la guarda tambien sin la rueda ancha: una plaza de pagina sin banco de retrato (ultima pagina incompleta) cerraba el juego.
  if (VirtualCellCount() > 0) {
    const uint32_t obj = ctx.r3.u32, node = REX_LOAD_U32(obj + 48);
    if (!node || node == 0xFFFFFFFFu) {
      WaitPortrait(base, obj);
      return;
    }
    if (REX_LOAD_U16(node + 4) == 3) {
      const uint32_t z = REX_LOAD_U32(node + 212), fid = REX_LOAD_U32(node + 196);
      if (!PortraitBank(base, z)) {
        bool retry;
        {
          std::lock_guard<std::mutex> lk(g_mu);
          retry = g_portrait_obj.erase(obj) != 0;
        }
        const auto rd = [&](uint32_t a) { return dbz3::roster::FormSelectionRange(a, 4) ? REX_LOAD_U32(a) : 0xDEADBEEFu; };
        REXLOG_WARN("dbz3 rueda: retrato invalido fid {} banco {:08X} motivo {} cabecera {:08X} {:08X} {:08X} {:08X}, reintento nativo {}", fid, z,
                    PortraitBankWhy(base, z), rd(z), rd(z + 4), rd(z + 16), rd(z + 20), retry);
        PPCContext c = ctx;
        c.r3.u64 = node;
        c.r4.u64 = 0;
        DBZ3_CALL_EU(sub_82083D08)(c, base);
        if (!retry) REX_STORE_U16(obj + 64, 0xFFFF);
        WaitPortrait(base, obj);
        return;
      }
      if (NamesDiag()) REXLOG_INFO("dbz3 rueda: retrato fid {} banco {:08X}", fid, z);
    }
  }
  orig(ctx, base);
}

// ---- Bloque H (studies 8): rotulos de las casillas nuevas ----
// sub_82092C80(r3 = etapa 0/1, r4 = textura) lo llama el dibujo de cada sprite (sub_82097290 / sub_820959B0) y
// resuelve la textura en el banco GLOBAL 0x8238CE10 con sub_82096FF0(*(0x82386260), etapa, textura).
// MEDIDO 2026-10-19 (DBZ3_NAMES_DIAG, gancho de aqui): al DIBUJAR el rotulo el banco es el #AZT del select (data_usi
// 2027 del mod _roster, 0x4770AEA0, n = 88) y la textura 65..87 SI esta (entrada valida, objeto con vtable
// 8201CAA0, pixeles correctos en memoria fisica). Lo que lo borraba es la guarda de sub_82096FF0 en campaigns.cpp
// (cierres del Tag Team / R1): descarta toda entrada con desplazamiento >= 16 MB ("efecto 73 que no esta en el banco
// 4770AEA0 ... sin efecto"), y roster_build.py anade los rotulos AL FINAL del #AZT de 17 MB (entradas en
// +0x01047980..). Aqui, solo para una entrada que es de verdad una textura del banco (indice propio == textura,
// recurso con la vtable de texturas y su metodo [1] en codigo), se llama a sub_82096FF0 ORIGINAL; el resto sigue por
// el camino de siempre (con la guarda).
DBZ3_EXTERN_EU(__imp__dbz3eu_sub_82096F88);
DBZ3_EXTERN_EU(dbz3eu_sub_82099C38);
namespace {
constexpr dbz3::GA kTexVtable = 0x8201CAA0;   // clase de las texturas del #AZT (EU 0x8201CA94: la direccion cambia, S5-I1)

// Los bancos 2027/2047/2064 se descomprimen completos antes de abrir la
// rueda. Con 1000 altas el destino del LZX ya no cabe (lr 82228F40). Solo
// los pixeles pedidos por los sprites salen del lateral del montador.
constexpr uint32_t kPixels = 65536;
struct WheelPixels {
  uint32_t w, h;
  bool icon, name;
  std::vector<uint8_t> bgra;

  bool read(int32_t tex) {
    if (tex < dbz3::roster::kWheelDisk) return false;
    std::ifstream in(dbz3::ModsRoot() / "_roster" / "rueda.bin", std::ios::binary);
    uint8_t header[8];
    const auto offset = std::streamoff(tex - dbz3::roster::kWheelDisk) * (sizeof(header) + kPixels);
    if (!in.seekg(offset).read(reinterpret_cast<char*>(header), sizeof(header)) ||
        std::memcmp(header, "RWD1", 4)) return false;
    w = 256u * header[6] + header[7];
    h = header[5];
    icon = header[4] == 'I';
    name = header[4] == 'N';
    if (!(icon && w == 84 && h == 84) && !(name && w && w <= 256 && h == 48) &&
        !(header[4] == 'E' && w == 252 && h == 60)) return false;
    bgra.resize(kPixels);
    return bool(in.read(reinterpret_cast<char*>(bgra.data()), kPixels));
  }
};

// #AZT de una sola entrada. Solo el bitmap procede del fichero; indices,
// tamanos y cabecera DDS A8R8G8B8 se construyen aqui como en azt_append.
void BuildWheelBank(uint8_t* base, uint32_t z, const WheelPixels& p) {
  std::memset(base + z, 0, 256);
  REX_STORE_U32(z, 0x23415A54);  // #AZT
  REX_STORE_U32(z + 16, 1);
  REX_STORE_U32(z + 20, 32);
  REX_STORE_U32(z + 32, 36);
  const uint32_t e = z + 36;
  const uint32_t w = (2 * p.w + 2) / 3, h = (2 * p.h + 2) / 3;
  REX_STORE_U32(e + 4, 0x21);
  REX_STORE_U32(e + 8, (p.w << 16) | p.h);
  REX_STORE_U32(e + 12, (std::bit_width(w - 1) << 16) | std::bit_width(h - 1));
  REX_STORE_U32(e + 16, (w << 16) | h);
  REX_STORE_U32(e + 20, 128);
  REX_STORE_U32(e + 24, 128 + kPixels);
  REX_STORE_U32(e + 28, 1);
  REX_STORE_U32(e + 40, 64);
  const uint32_t pitch = p.icon ? 512 : 1024;
  const uint32_t dds[32] = {0x20534444, 124, 0x1007, kPixels / pitch, pitch / 4, pitch,
                            0,0,0,0,0,0,0,0,0,0,0,0,0, 32,0x41,0,32,
                            0xff0000,0xff00,0xff,0xff000000,0x1000};
  std::memcpy(base + z + 128, dds, sizeof(dds));  // DDS little-endian
  std::memcpy(base + z + 256, p.bgra.data(), kPixels);
}

// Hilo guest del dibujo. Conservar mas de dos ruedas completas de iconos
// y rotulos visibles. Nunca entregar este bloque de SystemHeap a 82089C10:
// solo se necesita su primera llamada, que retira los recursos registrados.
uint32_t WheelBank(PPCContext& ctx, uint8_t* base, uint32_t tex) {
  struct Bank { uint32_t z = 0, key = 0; uint64_t use = 0; bool valid = false; };
  static std::array<Bank, 64> banks{};
  static uint64_t clock = 0;
  auto* dst = &banks[0];
  for (auto& b : banks) {
    if (b.key == tex) {
      b.use = ++clock;
      return b.valid ? b.z : 0;
    }
    if (b.use < dst->use) dst = &b;
  }
  WheelPixels pixels;
  if (!pixels.read(int32_t(tex))) return 0;
  if (!dst->z) dst->z = dbz3::roster::GuestAlloc(kPixels + 256);
  if (!dst->z) return 0;
  if (dst->key) {
    // Devolver al descargador el índice con que registró el recurso.
    REX_STORE_U32(dst->z + 24, 0);
    REX_STORE_U32(dst->z + 36, 0);
    PPCContext c = ctx;
    c.r3.u64 = REX_LOAD_U32(dbz3::GA(0x82386260));
    c.r4.u64 = dst->z;
    DBZ3_CALL2(sub_82099EB8, dbz3eu_sub_82099C38)(c, base);
    dst->key = 0;
  }
  BuildWheelBank(base, dst->z, pixels);
  PPCContext c = ctx;
  c.r3.u64 = dst->z;
  DBZ3_CALL_EU(sub_820800A8)(c, base);
  // El cargador registra una textura local 0. Al dibujar, conservar la
  // identidad del rótulo en el descriptor que el dispositivo guarda en +252.
  // 82096FF0 resta first (+24) antes de consultar la tabla de una entrada.
  if (pixels.name) {
    REX_STORE_U32(dst->z + 24, tex);
    REX_STORE_U32(dst->z + 36, tex);
  }
  const uint32_t res = REX_LOAD_U32(dst->z + 36 + 20);
  dst->key = tex;
  dst->use = ++clock;
  dst->valid = GuestPtr(res) && REX_LOAD_U32(res) == uint32_t(kTexVtable);
  if (NamesDiag()) REXLOG_INFO("dbz3 names: rueda.bin tex {} banco {:08X} recurso {:08X}", tex, dst->z, res);
  return dst->valid ? dst->z : 0;
}

// Entrada del banco global para la textura `tex` si es una textura real mas alla de lo que admite la guarda (0 si no).
uint32_t EntradaLejana(uint8_t* base, uint32_t tex) {
  const uint32_t bank = REX_LOAD_U32(dbz3::GA(0x8238CE10));
  if (!GuestPtr(bank) || tex == 0xFFFFFFFFu) return 0;
  const uint32_t n = REX_LOAD_U32(bank + 16), k = tex - REX_LOAD_U32(bank + 24);
  const uint32_t idx = REX_LOAD_U32(dbz3::GA(0x8238CE14));
  if (k >= n || !GuestPtr(idx)) return 0;
  // Para bancos grandes verificar las direcciones reales, sin fiarse del contador ni sumar en u32.
  if (n > 4096 && (!dbz3::roster::WideWheel() || uint64_t(idx) + 4ull * k > UINT32_MAX ||
                   !dbz3::roster::FormSelectionRange(idx + 4 * k, 4))) return 0;
  const uint32_t rel = REX_LOAD_U32(idx + 4 * k);
  if (rel < 0x01000000u || uint64_t(bank) + rel > UINT32_MAX) return 0;
  const uint32_t e = bank + rel;
  const bool large = n > 4096 || rel >= 0x08000000u;
  if (large && (!dbz3::roster::WideWheel() || !GuestPtr(e) || !dbz3::roster::FormSelectionRange(e, 24) ||
                !dbz3::roster::FormSelectionRange(REX_LOAD_U32(e + 20), 4))) return 0;
  if (NamesDiag() && tex >= 70 && tex < 100)   // S5-I1: por que una textura lejana no se resuelve (Torneo EU)
    REXLOG_INFO("dbz3 names: LEJANA tex {} rel {:08X} e {:08X} e[0] {} res {:08X} vt {:08X}", tex, rel, e,
                GuestPtr(e) ? REX_LOAD_U32(e) : 0, GuestPtr(e) ? REX_LOAD_U32(e + 20) : 0,
                GuestPtr(e) && GuestPtr(REX_LOAD_U32(e + 20)) ? REX_LOAD_U32(REX_LOAD_U32(e + 20)) : 0);
  if (!GuestPtr(e) || REX_LOAD_U32(e) != tex) return 0;    // la entrada lleva su propio indice
  const uint32_t res = REX_LOAD_U32(e + 20);
  if (!GuestPtr(res) || REX_LOAD_U32(res) != uint32_t(kTexVtable)) return 0;
  const uint32_t m1 = REX_LOAD_U32(REX_LOAD_U32(res) + 4);
  if (m1 < 0x82000000u || m1 >= 0x83000000u || (m1 & 3)) return 0;
  return e;
}
}  // namespace

std::vector<uint8_t> dbz3::roster::WheelIconRGBA(int32_t texture) {
  WheelPixels p;
  if (!p.read(texture) || !p.icon) return {};
  std::vector<uint8_t> rgba(84 * 84 * 4);
  for (size_t y = 0; y < 84; ++y)
    std::memcpy(rgba.data() + 84 * 4 * y, p.bgra.data() + 128 * 4 * y, 84 * 4);
  for (size_t i = 0; i < rgba.size(); i += 4) std::swap(rgba[i], rgba[i + 2]);
  return rgba;
}

// Rótulo del nombre (48 de alto); el ancho sale del tamaño devuelto.
std::vector<uint8_t> dbz3::roster::WheelNameRGBA(int32_t texture) {
  WheelPixels p;
  if (!p.read(texture) || !p.name) return {};
  std::vector<uint8_t> rgba(size_t(p.w) * 48 * 4);
  for (size_t y = 0; y < 48; ++y)
    std::memcpy(rgba.data() + size_t(p.w) * 4 * y, p.bgra.data() + 256 * 4 * y, size_t(p.w) * 4);
  for (size_t i = 0; i < rgba.size(); i += 4) std::swap(rgba[i], rgba[i + 2]);
  return rgba;
}

// Panel del luchador enfocado (sub_8217BD80). Tras avanzar la animación del rótulo, que reescribe N+24 en cada
// cuadro, lo mide en la tabla del banco nativo N+16: con un alias de rueda.bin (0x70xx) saltaba 115 KB más allá
// y cerraba el juego. Entre ambos pasos N+24 es la primera entrada del banco; al salir se repone el alias y se
// escalan los seis valores al tamaño real. El dibujo es diferido y ya resuelve el alias.
DBZ3_EXTERN_EU(dbz3eu_sub_8217BD38);
DBZ3_EXTERN_EU(dbz3eu_sub_820B0A98);
namespace {
thread_local uint32_t t_rotulo = 0, t_rotulo_alias = 0;
}
DBZ3_HOOK(sub_820B0B08, dbz3eu_sub_820B0A98) {
  const uint32_t objeto = ctx.r3.u32;
  orig(ctx, base);
  if (!objeto || objeto != t_rotulo) return;
  const uint32_t n = REX_LOAD_U32(objeto + 48);
  const uint32_t banco = GuestPtr(n) ? REX_LOAD_U32(n + 16) : 0;
  const uint32_t alias = GuestPtr(n) ? REX_LOAD_U16(n + 24) : 0;
  if (alias < dbz3::roster::kWheelSprite || alias >= 0x8000 || !GuestPtr(banco)) return;
  t_rotulo_alias = alias;
  REX_STORE_U16(n + 24, uint16_t(REX_LOAD_U32(banco + 24)));
}
DBZ3_HOOK(sub_8217BD80, dbz3eu_sub_8217BD38) {
  const uint32_t rotulo = REX_LOAD_U32(ctx.r3.u32 + 76);
  t_rotulo = GuestPtr(rotulo) ? rotulo : 0;
  t_rotulo_alias = 0;
  orig(ctx, base);
  t_rotulo = 0;
  if (!t_rotulo_alias) return;
  const uint32_t n = REX_LOAD_U32(rotulo + 48);
  REX_STORE_U16(n + 24, uint16_t(t_rotulo_alias));
  static std::map<uint32_t, std::pair<float, float>> tamanos;  // hilo del juego
  const uint32_t clave = ResolverIcono94(t_rotulo_alias);
  auto it = tamanos.find(clave);
  if (it == tamanos.end()) {
    WheelPixels p;
    std::pair<float, float> t{0.f, 0.f};
    if (p.read(int32_t(clave))) t = {float((2 * p.w + 2) / 3), float((2 * p.h + 2) / 3)};
    it = tamanos.emplace(clave, t).first;
  }
  const auto leer = [&](uint32_t d) { return std::bit_cast<float>(uint32_t(REX_LOAD_U32(n + d))); };
  const float w = leer(72), h = leer(76);
  if (it->second.first <= 0.f || !(w > 0.f) || !(h > 0.f)) return;
  const auto escalar = [&](uint32_t d, float k) { REX_STORE_U32(n + d, std::bit_cast<uint32_t>(leer(d) * k)); };
  for (uint32_t d : {48u, 56u, 72u}) escalar(d, it->second.first / w);
  for (uint32_t d : {52u, 60u, 76u}) escalar(d, it->second.second / h);
}

DBZ3_HOOK(sub_82092C80, dbz3eu_sub_82092BC8) {
  const uint32_t tex = ResolverIcono94(ctx.r4.u32);
  if (int32_t(tex) >= dbz3::roster::kWheelDisk && dbz3::roster::WideWheel()) {
    const uint32_t pos = dbz3::GA(0x8238CE10);
    const uint32_t bank = REX_LOAD_U32(pos), idx = REX_LOAD_U32(pos + 4);
    const uint32_t z = bank && REX_LOAD_U32(dbz3::GA(0x82386260)) ? WheelBank(ctx, base, tex) : 0;
    if (z) {
      // 82096FF0 resuelve a traves de estos dos globales y deja la entrada
      // en el dispositivo para las UV. No cambiar el banco del resto del menu.
      REX_STORE_U32(pos, z);
      REX_STORE_U32(pos + 4, z + 32);
    } else {
      static std::atomic<bool> warned{false};
      if (!warned.exchange(true)) REXLOG_WARN("dbz3 roster: no se pudo cargar textura {} de rueda.bin; reconstruir _roster", tex);
    }
    ctx.r5.u64 = z ? REX_LOAD_U32(z + 24) : 0xFFFFFFFFu;
    ctx.r4.u64 = ctx.r3.u64;
    ctx.r3.u64 = REX_LOAD_U32(dbz3::GA(0x82386260));
    if (ctx.r3.u32) DBZ3_IMP_EU(sub_82096FF0)(ctx, base);
    REX_STORE_U32(pos, bank);
    REX_STORE_U32(pos + 4, idx);
    ctx.r3.u64 = 0;
    return;
  }
  // También sustituir r4 en la ruta nativa: al volver a una página residente
  // quedaba el alias del sprite en r4 (28898 en la plaza 45), fuera del #AZT.
  if (tex != ctx.r4.u32) ctx.r4.u64 = tex;
  const uint32_t e = EntradaLejana(base, tex);
  if (NamesDiag()) {   // una linea por (banco, textura) dibujada: banco, n y si resuelve
    static std::mutex mu;
    static std::unordered_map<uint64_t, int> seen;
    const uint32_t bank = REX_LOAD_U32(dbz3::GA(0x8238CE10));
    bool log = false;
    {
      std::lock_guard<std::mutex> lk(mu);
      log = seen.size() < 600 && seen.emplace((uint64_t(bank) << 32) | tex, 1).second;
    }
    if (log) {
      const bool ok = GuestPtr(bank);
      const uint32_t n = ok ? REX_LOAD_U32(bank + 16) : 0, k = tex - (ok ? REX_LOAD_U32(bank + 24) : 0);
      const uint32_t idx = REX_LOAD_U32(dbz3::GA(0x8238CE14));
      const uint32_t off = ok && GuestPtr(idx) && k < n ? REX_LOAD_U32(idx + 4 * k) : 0;
      REXLOG_INFO("dbz3 names: DIBUJO tex {} etapa {} bank {:08X} n {} idx {:08X} off {:08X} obj {:08X} desde {:08X} {}", tex,
                  ctx.r3.u32, bank, n, idx, off, off ? REX_LOAD_U32(bank + off + 20) : 0, uint32_t(ctx.lr),
                  e ? "LEJANA (sin guarda)" : "normal");
    }
  }
  if (!e) {
    orig(ctx, base);
    return;
  }
  // cuerpo de sub_82092C80 con la llamada a sub_82096FF0 original
  ctx.r5.u64 = ctx.r4.u64;
  ctx.r4.u64 = ctx.r3.u64;
  ctx.r3.u64 = REX_LOAD_U32(dbz3::GA(0x82386260));
  DBZ3_IMP_EU(sub_82096FF0)(ctx, base);
  ctx.r3.u64 = 0;
}

// Creates the icon / frame sprites of every cell (r3 = wheel data); new cells
// get their own icon image.
DBZ3_HOOK(sub_8217E090, dbz3eu_sub_8217E048) {
  const uint32_t d = ctx.r3.u32;
  orig(ctx, base);
  if (VirtualCellCount() == 0) return;
  std::array<int8_t, kCells> map;
  {
    std::lock_guard<std::mutex> lk(g_mu);
    auto it = g_wheels.find(d);
    if (it == g_wheels.end()) return;
    map = it->second;
  }
  const uint32_t tbl = SpriteTable(base, REX_LOAD_U32(d));
  const uint32_t n = std::min<uint32_t>(REX_LOAD_U8(d + 12), kCells);
  for (uint32_t k = 0; k < n; ++k) {
    if (map[k] < 0 || map[k] >= VirtualCellCount()) continue;
    const uint32_t desc = BuildImage(base, tbl, map[k], false);
    if (!desc) continue;
    const uint32_t at = d + kCellBase + kCellSize * k + 4;
    if (const uint32_t old = REX_LOAD_U32(at)) {
      ctx.r3.u64 = old;
      ctx.r4.u64 = 1;
      DBZ3_CALL2(sub_820ACCF0, dbz3eu_sub_820ACC80)(ctx, base);
    }
    const uint32_t scale = REX_LOAD_U32(dbz3::GuestAddr(kSpriteScale, 0x8201F604));
    float fs;
    std::memcpy(&fs, &scale, 4);
    ctx.f1.f64 = double(fs);
    ctx.r3.u64 = desc;
    DBZ3_CALL2(sub_820B06E0, dbz3eu_sub_820B0670)(ctx, base);
    REX_STORE_U32(at, ctx.r3.u32);
  }
}
