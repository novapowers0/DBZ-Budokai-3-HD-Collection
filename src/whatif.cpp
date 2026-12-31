// What-If de Universo Dragon: la quinta fila del menu, la rueda nativa que da paso al catalogo y el catalogo.
// Las historias son mods con [whatif] en su campana.toml; la sesion y la partida protegida estan en whatif_sesion.inl.
#include "whatif.h"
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



#include <array>
#include <imgui.h>
#include <imgui_internal.h>
#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>


#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string_view>

#include "eu_map.h"
#include "generated/dbz3_init.h"
#include "heroe_escena3d.h"
#include "ingame/game_style.h"
#include "launcher/i18n.h"
#include "launcher/launcher_state.h"
#include "launcher/novas_mods.h"
#include "launcher/ui_kit.h"
#include "mods.h"
#include "reloj_prueba.h"
#include "v1_marcas.h"
namespace dbz3::modos { void AsegurarPanel(); }   // modos.cpp
namespace dbz3::heroe_ui { dbz3::ingame::style::Pic Png(const std::filesystem::path& f, double ahora); }   // heroe_ui.cpp

DBZ3_EXTERN_EU(dbz3eu_sub_821CFF38);
DBZ3_EXTERN_EU(dbz3eu_sub_8215C6E8);
DBZ3_EXTERN_EU(dbz3eu_sub_821BAEE8);
DBZ3_EXTERN_EU(dbz3eu_sub_821C8818);
DBZ3_EXTERN_EU(dbz3eu_sub_8217CF18);
DBZ3_EXTERN_EU(dbz3eu_sub_8217AB48);
DBZ3_EXTERN_EU(dbz3eu_sub_8217AB68);
DBZ3_EXTERN_EU(dbz3eu_sub_821D1560);
DBZ3_EXTERN_EU(dbz3eu_sub_821BA718);

REXCVAR_DECLARE(bool, dbz3_heroe_eu);
REXCVAR_DECLARE(bool, dbz3_window_focused);
namespace dbz3 {
bool GameDimmed();
bool OverlayOpen();
inline bool HeroeRegionHabilitada() { return !g_guest_eu || REXCVAR_GET(dbz3_heroe_eu); }
}  // namespace dbz3
namespace dbz3::ingame::rueda_alt { bool EnfocarPlaza(PPCContext& ctx, uint8_t* base, int plaza); bool VestirCasilla(PPCContext& ctx, uint8_t* base, int id); }   // rueda_alt_guest.inl
namespace dbz3::ingame { std::string TeamFighterName(int id); }   // tagteam_panel.cpp

namespace dbz3::whatif {
bool EmpezarConEleccion(uint8_t*, const Historia&, bool, int&);

static bool NativoWhatIf(int id) {
  return (id >= 0 && id < 22) || (id >= 27 && id < 31) || (id >= 32 && id < 44);
}

static bool ExtraWhatIfDisponible(const dbz3::roster::WheelEntry& e, const std::vector<dbz3::ModInfo>& mods) {
  if (e.id < 0 || NativoWhatIf(e.id)) return false;
  if (e.id < 64 ? e.page >= 0 || dbz3::roster::OnlineWireId(e.id) != e.id
                : !dbz3::roster::IsLogicalRosterId(e.id)) return false;
  return std::any_of(mods.begin(), mods.end(), [&](const auto& mod) {
    return mod.enabled && mod.name == e.mod;
  });
}

bool PersonajeWhatIfDisponible(int id, const std::vector<dbz3::ModInfo>& mods) {
  if (id < 0) return false;
  if (NativoWhatIf(id)) return dbz3::roster::OnlineWireId(id) == id;
  const auto& extras = dbz3::roster::WheelExtras();
  return std::any_of(extras.begin(), extras.end(), [&](const auto& e) {
    return e.id == id && ExtraWhatIfDisponible(e, mods);
  });
}

namespace {
constexpr uint16_t kStart = 0x0008, kArriba = 0x0010, kAbajo = 0x0040, kL1 = 0x0400, kR1 = 0x0800, kTriangulo = 0x1000, kCirculo = 0x2000, kCruz = 0x4000, kCuadrado = 0x8000;
constexpr int kMover = 2, kAceptar = 3, kAtras = 5, kNoPuede = 6;
constexpr int kFilas = 4;   // las que caben a la vez
constexpr uint32_t kElegida = 0x8245F140;   // casilla confirmada en la rueda (US y EU)

// Panel de los recursos que faltan para una historia.
enum class Pide { No, Busca, Catalogo, Origen, Ofrece, Apagado, Nada, Baja, Fallo, Puesto, Cerrar };
enum class Fase { Cerrado, Entrando, Abierto, Saliendo, Jugando };
struct Vista_ {   // lo que dibuja el panel; con g_mu
  Fase fase = Fase::Cerrado;
  int64_t desde_ms = 0;           // cuando empezo a entrar o a salir
  int casilla = -1, sel = 0, primera = 0, pregunta = -1;   // pregunta: -1 no, 0 continuar, 1 de nuevo
  bool info = false;
  Pide pide = Pide::No;
  int boton = 0;                  // 0 hacerlo, 1 volver
  long long bytes = 0;            // lo que pesa la descarga
  std::vector<Historia> historias;
  std::string protagonista;       // de quien es el catalogo si es de un mod; vacio = el de la casilla
  bool hay_mods = false;          // alguna historia la protagoniza uno de mod: L1/R1 cambian de catalogo
  int libre = -1;                 // eleccion local, independiente de la casilla de guardado
  std::string nombre_libre;
  std::vector<int> extras_libres;  // fichas del elenco con su mod activo al abrir el catalogo
  bool todas = false;
  int viste = -1;                 // ID que tiene que ensenar la rueda en su casilla; -1 = el suyo
  int64_t aviso_ms = -100000;     // personaje sin historias
};
std::mutex g_mu;
Vista_ v;
using PorCasilla = std::map<uint32_t, std::vector<std::string>>;
PorCasilla g_escenas;   // sólo las primeras filas de cada protagonista, con g_mu
uint32_t g_cursor = 0;
int64_t g_cursor_ms = 0;
std::atomic<bool> g_modo{false};      // la rueda abierta es la de What-If
std::atomic<int64_t> g_menu_ms{-100000};
std::atomic<int> g_sin_menu{99};       // cuadros enteros pintados sin el menu nativo (en sus fundidos aun sale): con mas de uno, ya no esta
std::atomic<int64_t> g_acepta_ms{-1};      // nuestra fila aceptada: destella como las del juego antes del fundido; -1 = no
std::atomic<float> g_luz{1};               // fundido a negro del juego en ese cuadro
std::atomic<float> g_tapa{0};              // lo que «Extras» tapa ya el menu con su fondo: por debajo sigue pintandose
constexpr int64_t kDestello = 560;         // lo que tarda la animacion 15 de una fila nativa (34 cuadros)
std::atomic<bool> g_foco{false}, g_negro{false};
std::array<uint32_t, 3> g_fondo{};   // el fondo azul de la rueda y las dos franjas de su cuadricula, solo mientras se pinta
float g_fondo_dx = 0;
std::atomic<int64_t> g_negro_ms{0};
// Vuelta sola a la rueda al acabar una historia (hilo del juego)
int g_vuelta = -1;                    // casilla en cuyo catalogo se estaba; -1 = no
int64_t g_vuelta_ms = 0;
int g_cuadros = 0;
int g_vestido = -1;                   // ID que ensena la rueda en la casilla (hilo del juego)

int64_t Ms() { return dbz3::RelojMs(); }
constexpr int64_t kPaso = 450;    // ms que tarda el catalogo en entrar o salir
// 0 rueda normal … 1 catalogo entero. Sale del reloj, no de los cuadros: el juego y el panel no van al mismo compas.
float Avance(const Vista_& x) {
  if (x.fase == Fase::Cerrado) return 0;
  if (x.fase != Fase::Entrando && x.fase != Fase::Saliendo) return 1;
  float t = std::clamp(float(Ms() - x.desde_ms) / float(kPaso), 0.f, 1.f);
  if (x.fase == Fase::Saliendo) t = 1 - t;
  return t * t * (3 - 2 * t);
}
float F32(uint8_t* base, uint32_t a) { return std::bit_cast<float>(REX_LOAD_U32(a)); }
void PonF32(uint8_t* base, uint32_t a, float f) { REX_STORE_U32(a, std::bit_cast<uint32_t>(f)); }
void Negro(bool si) { if (g_negro.exchange(si) != si) g_negro_ms = Ms(); }

uint32_t Mando(uint8_t* base) { return dbz3::GA(0x8238B780) + REX_LOAD_U32(dbz3::GA(0x8238B670)) * 184; }
struct Botones { uint16_t pulsado = 0, repite = 0; };
Botones Leer(uint8_t* base) {
  if (!REXCVAR_GET(dbz3_window_focused) && rex::cvar::GetFlagByName("mnk_background_input") != "true") return {};
  const uint32_t p = Mando(base);
  return {uint16_t(REX_LOAD_U16(p + 14)), uint16_t(REX_LOAD_U16(p + 18) | REX_LOAD_U16(p + 114))};
}
void Callar(uint8_t* base) {
  const uint32_t p = Mando(base);
  for (int o : {14, 18, 114}) REX_STORE_U16(p + o, 0);
}

void Sonido(PPCContext& ctx, uint8_t* base, int id) {   // como lo hace el menu (hub_menu.cpp)
  const float volumen = F32(base, dbz3::GA(0x824BA110) + 0x2C0C0);
  PPCContext c = ctx;
  c.f1.f64 = volumen, c.r3.u64 = c.r4.u64 = 0;
  DBZ3_CALL_EU(sub_82092570)(c, base);
  if (volumen <= F32(base, dbz3::GA(0x8201F60C))) return;
  c = ctx;
  c.r3.u64 = c.r4.u64 = c.r6.u64 = 0, c.r5.u64 = uint64_t(id);
  DBZ3_CALL_EU(sub_820922A0)(c, base);
}
void Pantalla(PPCContext& ctx, uint8_t* base, int pantalla) {
  PPCContext c = ctx;
  c.r3.s64 = pantalla, c.r4.u64 = 0;
  DBZ3_CALL2(sub_821D2778, dbz3eu_sub_821D1560)(c, base);
  c = ctx;
  c.r3.s64 = -1, c.r4.u64 = 0;
  DBZ3_CALL_EU(sub_821D27B8)(c, base);
}
void SoltarRueda(PPCContext& ctx, uint8_t* base, uint32_t rueda) {
  PPCContext c = ctx;
  c.r3.u64 = rueda;
  DBZ3_CALL2(sub_8217CF60, dbz3eu_sub_8217CF18)(c, base);
}
// Animacion nativa de una fila del menu de DU (12 se enciende, 14 se apaga, 15 aceptada).
void AnimaFila(PPCContext& ctx, uint8_t* base, uint32_t menu, int fila, int anim) {
  PPCContext c = ctx;
  c.r1.u64 = ctx.r1.u32 - 0x100;
  const uint32_t t = c.r1.u32 + 0x80;
  REX_STORE_U32(c.r1.u32, ctx.r1.u32);
  REX_STORE_U8(t, uint8_t(fila + 5)), REX_STORE_U8(t + 1, 0), REX_STORE_U16(t + 2, uint16_t(fila + 3));
  REX_STORE_U16(t + 4, uint16_t(anim)), REX_STORE_U16(t + 6, 0xFFFF);
  REX_STORE_U8(t + 8, 0xFF), REX_STORE_U8(t + 9, 0), REX_STORE_U16(t + 10, 0), REX_STORE_U16(t + 12, 0), REX_STORE_U16(t + 14, 0xFFFF);
  c.r3.u64 = menu + 16, c.r4.u64 = menu + 100, c.r5.u64 = menu + 104, c.r6.u64 = menu + 108;
  c.r7.u64 = t, c.r8.u64 = 0x8000, c.r9.u64 = 1u << 16, c.r10.u64 = 32u << 16;
  DBZ3_CALL2(sub_821BC100, dbz3eu_sub_821BAEE8)(c, base);
}
void Brillo(PPCContext& ctx, uint8_t* base, uint32_t rueda) {   // la rueda se oscurece al confirmar: con el catalogo sigue encendida
  PPCContext c = ctx;
  c.r3.u64 = rueda, c.f1.f64 = 1, c.f2.f64 = F32(base, dbz3::GuestAddr(0x8201B37C, 0x8201FBAC));
  DBZ3_CALL2(sub_8217ABB0, dbz3eu_sub_8217AB68)(c, base);
}
void Ayuda(PPCContext& ctx, uint8_t* base, uint32_t menu, int fila) {
  PPCContext c = ctx;
  c.r3.u64 = REX_LOAD_U32(menu + 52), c.r4.u64 = 0, c.r5.u64 = REX_LOAD_U32(menu + 100), c.r6.u64 = uint32_t(fila + 15);
  DBZ3_CALL2(sub_821BB930, dbz3eu_sub_821BA718)(c, base);
}

// BEGIN libre
static int PasoLibre(const std::vector<int>& ids, int actual, int paso) {
  if (ids.empty()) return -1;
  const auto it = std::find(ids.begin(), ids.end(), actual);
  const int n = int(ids.size()), pos = it == ids.end() ? 0 : int(it - ids.begin());
  return ids[size_t((pos + paso % n + n) % n)];
}
static int NativoLibre(int slot) {
  return slot < 0 || slot >= 38 ? -1 : slot < 22 ? slot : slot < 26 ? slot + 5 : slot + 6;
}
// END libre
static void CargarExtrasLibres(Vista_& x) {
  const auto mods = dbz3::ListMods(false);
  std::vector<int> extras;
  for (const auto& e : dbz3::roster::WheelExtras())
    if (ExtraWhatIfDisponible(e, mods) && std::find(extras.begin(), extras.end(), e.id) == extras.end())
      extras.push_back(e.id);
  x.extras_libres = Orden94(extras);
  if (x.libre >= 0 && !NativoWhatIf(x.libre) &&
      std::find(x.extras_libres.begin(), x.extras_libres.end(), x.libre) == x.extras_libres.end()) {
    x.libre = -1;
    x.nombre_libre.clear();
  }
}

static void CambiarLibre(Vista_& x, int paso) {
  std::vector<int> ids{-1};  // guion original
  for (int slot = 0; slot < 38; ++slot) ids.push_back(NativoLibre(slot));
  ids.insert(ids.end(), x.extras_libres.begin(), x.extras_libres.end());
  x.libre = PasoLibre(ids, x.libre, paso);
  x.nombre_libre.clear();
  if (x.libre < 0) return;
  if (NativoWhatIf(x.libre)) {
    x.nombre_libre = dbz3::ingame::TeamFighterName(x.libre);
  } else {
    for (const auto& e : dbz3::roster::WheelExtras())
      if (e.id == x.libre) { x.nombre_libre = dbz3::roster::NombreLocalizado(e.name); break; }
  }
  if (x.nombre_libre.empty()) x.nombre_libre = "#" + std::to_string(x.libre);
}
// Pone en `x` el catalogo de su casilla o el de un protagonista de mod; `paso` lo cambia por el de al lado. Falso si no queda ninguna historia.
bool Catalogo(uint8_t* base, Vista_& x, int paso = 0) {
  v1::Marca marca("whatif Catalogo");
  auto h = Historias(base);
  std::vector<std::string> quienes;
  for (const auto& i : h) quienes.push_back(i.protagonista);
  std::sort(quienes.begin(), quienes.end());
  quienes.erase(std::unique(quienes.begin(), quienes.end()), quienes.end());
  if (quienes.empty() || !quienes[0].empty()) quienes.insert(quienes.begin(), std::string());   // el primero, el de la casilla
  const int n = int(quienes.size()), i = int(std::find(quienes.begin(), quienes.end(), x.protagonista) - quienes.begin());
  x.hay_mods = n > 1;
  x.protagonista = i < n ? quienes[size_t((i + paso + n) % n)] : std::string();
  // Una casilla sin campanas propias permite entrar en el catalogo general.
  x.todas = x.protagonista.empty() && std::none_of(h.begin(), h.end(), [&](const Historia& y) {
    return std::find(y.casillas.begin(), y.casillas.end(), uint32_t(x.casilla)) != y.casillas.end();
  });
  if (!x.todas) std::erase_if(h, [&](const Historia& y) {
    return x.protagonista.empty() ? std::find(y.casillas.begin(), y.casillas.end(), uint32_t(x.casilla)) == y.casillas.end() : y.protagonista != x.protagonista;
  });
  x.historias = std::move(h);
  if (x.historias.empty()) return false;
  CargarExtrasLibres(x);
  x.viste = x.historias[0].luchador;
  if (x.protagonista.empty() || x.libre >= 0) x.viste = -1;
  return true;
}
// Que se puede hacer con lo que le falta a la historia elegida.
void AbrirPide(Vista_& x, bool consultar = false) {
  std::vector<std::string> bajar;
  bool apagado = false;
  for (const Falta& f : x.historias[size_t(x.sel)].faltan) {
    if (!f.estado) bajar.push_back(f.mod);
    apagado |= f.estado == 1;
  }
  x.boton = 0, x.bytes = 0, x.info = false;
  if (bajar.empty()) { x.pide = apagado ? Pide::Apagado : Pide::Puesto; return; }
  if (!dbz3::launcher::kNovaDownloads) { x.pide = Pide::Origen; return; }
  const auto lista = dbz3::launcher::DescargasHistoria(bajar);
  for (const auto& p : lista) x.bytes += p.size;
  if (!lista.empty()) {
    x.pide = Pide::Ofrece;
    return;
  }
  if (consultar && dbz3::launcher::PaquetesLista()->paquetes.empty())
    dbz3::launcher::PaquetesLeerCatalogo(true);
  if (consultar) x.pide = Pide::Busca;
  else {
    const auto estado = dbz3::launcher::GetPaquetes().catalogo;
    x.pide = estado == dbz3::launcher::NovaState::kReady ? Pide::Nada :
             estado == dbz3::launcher::NovaState::kInvalidConfig ? Pide::Origen : Pide::Catalogo;
  }
}
// Hacer lo que ofrece el panel: enciende lo apagado y baja lo que no este.
void HacerPide(uint8_t* base, Vista_& x) {
  if (x.pide == Pide::Puesto) {
    dbz3::launcher::DeferUi([] {
      if (dbz3::ReiniciarEnHeroe(false)) return;
      std::lock_guard lk(g_mu);
      v.pide = Pide::Cerrar;
    });
    return;
  }
  std::vector<std::string> bajar;
  for (const Falta& f : x.historias[size_t(x.sel)].faltan) {
    if (!f.estado) bajar.push_back(f.mod);
    if (f.estado == 1) dbz3::SetModEnabled(f.mod, true);
  }
  if (!bajar.empty()) {
    dbz3::launcher::DescargasHistoriaInstalar(bajar);
    x.pide = Pide::Baja;
  } else if (Catalogo(base, x)) AbrirPide(x);
}
void CrearPanel();
void AsegurarPanel() {
  static bool pedido = false;
  if (!std::exchange(pedido, true)) dbz3::launcher::DeferUi(&CrearPanel), dbz3::modos::AsegurarPanel();   // las escenas 3D del narrador van en el panel de modos
}
}  // namespace

bool Rueda() { return g_modo; }

// Universo Dragon en su portada o su menu, cada cuadro.
bool Titulo(uint8_t* base) {
  if (REX_LOAD_U8(dbz3::GA(0x824BA110)) != 6 && !Vista()) return false;
  if (Vista()) {   // la historia ha acabado o se ha dejado: vuelve la partida y se vuelve a su catalogo
    Terminar(base);
    g_vuelta_ms = Ms(), g_cuadros = 0;
    std::lock_guard lk(g_mu);
    g_vuelta = v.casilla;
    v.fase = Fase::Cerrado;
    Negro(true);
  }
  if (g_vuelta < 0) return false;
  if (Ms() - g_vuelta_ms > 10000) { g_vuelta = -1; Negro(false); return false; }   // algo no va: manda quien juega
  Callar(base);
  if (++g_cuadros % 20 == 10) REX_STORE_U16(Mando(base) + 14, kStart);
  return true;
}

uint64_t Casillas(uint8_t* base) {
  if (!g_modo) return 0;
  constexpr uint64_t m = (1ull << 38) - 1;   // solo casillas DU, sin azar ni proxies
  PorCasilla escenas;
  for (const auto& h : Historias(base)) {
    for (uint32_t c : h.casillas) {
      if (c >= 38) continue;
      auto& fila = escenas[c];
      if (fila.size() < kFilas && !h.escena.empty()) fila.push_back(h.escena);
    }
  }
  std::lock_guard lk(g_mu);
  g_escenas = std::move(escenas);
  g_cursor = g_vuelta >= 0 ? uint32_t(g_vuelta) : 0, g_cursor_ms = 0;
  return m;
}

void Rueda(PPCContext& ctx, uint8_t* base, uint32_t obj) {
  if (Vista()) {   // sin pasar por el titulo
    Terminar(base);
    std::lock_guard lk(g_mu);
    v.fase = Fase::Cerrado;
    Negro(false);
  }
  if (!g_modo || !obj) return;
  const uint32_t rueda = REX_LOAD_U32(obj + 12);
  std::unique_lock lk(g_mu);
  if (v.fase == Fase::Cerrado && g_vuelta < 0) {
    // Mismo cursor que EnfocarPlaza, antes de confirmar. No lanzar hornos al pasar de largo.
    const auto valido = [](uint32_t p) { return p >= 0x40000000u && p < 0xA0000000u && !(p & 3); };
    const uint32_t st = valido(rueda) ? REX_LOAD_U32(rueda + 48) : 0;
    if (valido(st) && REX_LOAD_U8(st) == 4) {
      const uint32_t plaza = REX_LOAD_U8(st + 4);
      if (plaza != g_cursor) g_cursor = plaza, g_cursor_ms = Ms();
    }
  }
  if (g_vuelta >= 0) {
    PPCContext c = ctx;
    c.r3.u64 = rueda;
    DBZ3_CALL2(sub_8217AB90, dbz3eu_sub_8217AB48)(c, base);
    Callar(base);
    if (Ms() - g_vuelta_ms > 10000) g_vuelta = -1, Negro(false);
    else if (c.r3.s8 == 4) {   // la rueda nace en Goku: su cursor va a la casilla de la historia y se acepta
      lk.unlock();
      c = ctx, c.r3.u64 = rueda;
      if (!dbz3::ingame::rueda_alt::EnfocarPlaza(c, base, g_vuelta)) return;
      if (++g_cuadros % 20 == 10) REX_STORE_U16(Mando(base) + 14, kCruz);
    }
    return;
  }
  if (v.fase == Fase::Cerrado) return;
  const Botones b = Leer(base);
  Callar(base);
  const auto suena = [&](int id) { Sonido(ctx, base, id); };
  if ((v.fase == Fase::Entrando || v.fase == Fase::Abierto || v.fase == Fase::Saliendo) && g_vestido != v.viste) {
    PPCContext c = ctx;
    c.r3.u64 = rueda;
    g_vestido = v.viste;
    if (!dbz3::ingame::rueda_alt::VestirCasilla(c, base, v.viste)) REXLOG_WARN("dbz3 whatif: la rueda no puede ensenar al personaje {}", v.viste);
  }
  if (v.fase == Fase::Jugando)   // la rueda mira aqui si es partida nueva al confirmar
    REX_STORE_U8(obj + 85, !v.historias[size_t(v.sel)].a_medias || v.pregunta == 1);
  if (v.fase == Fase::Entrando) {
    if (Ms() - v.desde_ms >= kPaso) v.fase = Fase::Abierto;
  } else if (v.fase == Fase::Saliendo) {
    if (Ms() - v.desde_ms >= kPaso) {
      v.fase = Fase::Cerrado;
      lk.unlock();
      SoltarRueda(ctx, base, rueda);
    }
  } else if (v.fase == Fase::Abierto) {
    const int n = int(v.historias.size());
    const Historia& h = v.historias[size_t(v.sel)];
    if (v.pide == Pide::Baja) {
      const auto e = dbz3::launcher::GetPaquetes();
      if (e.trabajando) {
        if ((b.pulsado & (kTriangulo | kCirculo)) && !e.cancelando) suena(kAtras), dbz3::launcher::PaquetesCancelar();
      } else if (const std::string mod = h.mod; Catalogo(base, v)) {   // la carpeta ya no es la misma: se mira otra vez
        const auto it = std::find_if(v.historias.begin(), v.historias.end(), [&](const Historia& y) { return y.mod == mod; });
        v.sel = it == v.historias.end() ? 0 : int(it - v.historias.begin());
        AbrirPide(v);
        if (v.pide == Pide::Puesto) suena(kAceptar);
        else if (!e.codigo.empty()) suena(kNoPuede), v.pide = Pide::Fallo;
      }
    } else if (v.pide == Pide::Busca) {
      if (b.pulsado & (kTriangulo | kCirculo)) suena(kAtras), v.pide = Pide::No;
      else if (!dbz3::launcher::GetPaquetes().leyendo) AbrirPide(v);
    } else if (v.pide != Pide::No) {
      const bool uno = v.pide == Pide::Nada || v.pide == Pide::Origen || v.pide == Pide::Cerrar;
      if ((b.pulsado & (kTriangulo | kCirculo)) || ((b.pulsado & (kCruz | kStart)) && (uno || v.boton == 1))) suena(kAtras), v.pide = Pide::No;
      else if (b.pulsado & (kCruz | kStart)) {
        suena(kAceptar);
        if (v.pide == Pide::Catalogo) AbrirPide(v, true);
        else HacerPide(base, v);
      }
      else if ((b.repite & (kArriba | kAbajo)) && !uno) suena(kMover), v.boton ^= 1;
    } else if (b.pulsado & (kTriangulo | kCirculo)) {
      suena(kAtras);
      if (v.pregunta >= 0) v.pregunta = -1;
      else if (v.info) v.info = false;
      else v.fase = Fase::Saliendo, v.desde_ms = Ms(), v.viste = -1;
    } else if (b.pulsado & (kCruz | kStart)) {
      if (!h.faltan.empty()) suena(kAceptar), AbrirPide(v, true);
      else if (h.espera) suena(kNoPuede);
      else if (h.a_medias && v.pregunta < 0) suena(kAceptar), v.pregunta = 0, v.info = false;
      else suena(kAceptar), v.fase = Fase::Jugando, g_cuadros = 0, Negro(true);
    } else if ((b.pulsado & kCuadrado) && v.pregunta < 0) {
      suena(kAceptar), v.info = !v.info;
    } else if (v.pregunta < 0 && ((b.repite | b.pulsado) & 0x03a0)) {
      const auto tecla = (b.repite | b.pulsado) & 0x03a0;
      CambiarLibre(v, (tecla & 0x0200) ? 10 : (tecla & 0x0100) ? -10 : (tecla & 0x0020) ? 1 : -1);
      v.viste = v.libre < 0 && !v.protagonista.empty() ? v.historias.front().luchador : -1;
      suena(kMover);
    } else if ((b.pulsado & (kL1 | kR1)) && v.hay_mods && v.pregunta < 0) {
      suena(kMover);
      if (!Catalogo(base, v, (b.pulsado & kR1) ? 1 : -1)) v.protagonista.clear(), Catalogo(base, v);
      v.sel = v.primera = 0, v.info = false;
    } else if (b.repite & (kArriba | kAbajo)) {
      if (v.pregunta >= 0) suena(kMover), v.pregunta ^= 1;
      else if (n > 1) {
        suena(kMover);
        v.sel = (v.sel + ((b.repite & kAbajo) ? 1 : n - 1)) % n;
        v.primera = std::clamp(v.primera, std::max(0, v.sel - kFilas + 1), v.sel);
      }
    }
  }
}

bool Confirmada(PPCContext& ctx, uint8_t* base, uint32_t rueda, bool a) {
  if (!g_modo) return a;
  std::unique_lock lk(g_mu);
  if (v.fase == Fase::Jugando) {
    if (++g_cuadros < 16) return false;   // el fundido
    Historia h = v.historias[size_t(v.sel)];
    int elegido = v.libre;
    const bool nueva = !h.a_medias || v.pregunta == 1;
    v.pregunta = -1;
    lk.unlock();
    const bool empieza = EmpezarConEleccion(base, h, nueva, elegido);
    lk.lock();
    if (elegido != v.libre) {
      v.libre = elegido;
      v.nombre_libre.clear();
      CargarExtrasLibres(v);
      v.viste = v.protagonista.empty() ? -1 : v.historias.front().luchador;
    }
    if (!empieza) {
      v.fase = Fase::Abierto;
      lk.unlock();
      Sonido(ctx, base, kNoPuede), Negro(false);
      return false;
    }
    REX_STORE_U16(kElegida, uint16_t(h.casilla));
    return true;
  }
  if (!a || v.fase != Fase::Cerrado) return false;
  const int casilla = REX_LOAD_U16(kElegida);
  const int vuelta = std::exchange(g_vuelta, -1);
  if (vuelta >= 0) Negro(false);
  Vista_ x = v;
  x.casilla = casilla;
  if (casilla >= 38) { SoltarRueda(ctx, base, rueda); return false; }
  if (vuelta < 0) x.protagonista.clear(), x.libre = -1, x.nombre_libre.clear();
  if (!Catalogo(base, x) || (vuelta >= 0 && vuelta != casilla)) {
    if (vuelta < 0) v.aviso_ms = Ms(), v.casilla = casilla, lk.unlock(), Sonido(ctx, base, kNoPuede);
    SoltarRueda(ctx, base, rueda);
    return false;
  }
  if (vuelta < 0 && x.todas) {
    x.libre = NativoLibre(casilla);
    x.nombre_libre = dbz3::ingame::TeamFighterName(x.libre);
  }
  const int sel = v.casilla == casilla && v.protagonista == x.protagonista ? v.sel : 0;   // al volver, la misma historia
  v = std::move(x), v.sel = std::min(sel, int(v.historias.size()) - 1), g_vestido = -1;
  v.primera = std::max(0, v.sel - kFilas + 1), v.pregunta = -1, v.info = false, v.pide = Pide::No, v.aviso_ms = -100000;
  v.fase = Fase::Entrando, v.desde_ms = vuelta >= 0 ? 0 : Ms();
  Brillo(ctx, base, rueda);
  REXLOG_INFO("dbz3 whatif: catalogo de la casilla {}: {} historias", casilla, v.historias.size());
  return false;
}

// ------------------------------------------------------------------ panel (hilo de dibujo)
namespace {
namespace S = dbz3::ingame::style;
constexpr ImU32 kBlanco = IM_COL32(255, 255, 255, 255), kAmarillo = IM_COL32(255, 214, 40, 255), kTurquesa = IM_COL32(96, 232, 246, 255),
                kVerde = IM_COL32(96, 232, 104, 255), kGris = IM_COL32(172, 178, 192, 255), kNegro = IM_COL32(0, 0, 0, 255), kCrema = IM_COL32(238, 226, 176, 255), kNaranja = IM_COL32(255, 168, 32, 255);

enum Rotulo { rSelecciona, rCatalogo, rHistorias, rDisponible, rCompletada, rAMedias, rDificultad, rRecompensa, rProgreso, rJugar,
              rAtras, rInfo, rFalta, rNinguna, rContinuar, rDeNuevo, rPregunta, rAceptar, rPreparando, rReinicia, rFallo, rPuesta, rNoCabe, rGuardada, rJuegasCon,
              rDescargaAparte, rTamano, rDescargar, rVolver, rBajando, rVan, rInstalando, rCancelar, rNoHay, rPuesto, rReiniciar, rLuego, rApagado, rActivar,
              rRed, rDanado, rEspacio, rSinInstalar, rReintentar, rEnPreparacion, rAlReiniciar, rErrorPreparar, rConsultando, rSinAcceso, rWindows, rOrigenInvalido, rSinCatalogo, rTotal };
// es, en, fr, de, it, pt, ja
const char* const kTexto[rTotal][7] = {
    {"Selecciona una historia", "Select a story", "Choisis une histoire", "Wähle eine Geschichte", "Scegli una storia", "Escolhe uma história", "物語を選択"},
    {"Catálogo What-If de %s", "%s's What-If Catalog", "Catalogue What-If : %s", "What-If-Katalog: %s", "Catalogo What-If di %s", "Catálogo What-If de %s", "%sのIFストーリー"},
    {"Historias What-If", "What-If Stories", "Histoires What-If", "What-If-Geschichten", "Storie What-If", "Histórias What-If", "IFストーリー"},
    {"Disponible", "Available", "Disponible", "Verfügbar", "Disponibile", "Disponível", "プレイ可能"},
    {"Completada", "Completed", "Terminée", "Abgeschlossen", "Completata", "Concluída", "クリア済み"},
    {"A medias", "In progress", "En cours", "Begonnen", "In corso", "Em curso", "進行中"},
    {"Dificultad", "Difficulty", "Difficulté", "Schwierigkeit", "Difficoltà", "Dificuldade", "難易度"},
    {"Recompensa: %s", "Reward: %s", "Récompense : %s", "Belohnung: %s", "Ricompensa: %s", "Recompensa: %s", "報酬：%s"},
    {"Progreso", "Progress", "Progression", "Fortschritt", "Progressi", "Progresso", "進行度"},
    {"Jugar", "Play", "Jouer", "Spielen", "Gioca", "Jogar", "プレイ"},
    {"Atrás", "Back", "Retour", "Zurück", "Indietro", "Voltar", "戻る"},
    {"Información", "Information", "Informations", "Info", "Informazioni", "Informação", "情報"},
    {"Necesita a %s", "Requires %s", "Nécessite %s", "Benötigt %s", "Richiede %s", "Precisa de %s", "必要なキャラクター：%s"},
    {"%s todavía no tiene historias What-If", "%s has no What-If stories yet", "%s n'a pas encore d'histoire What-If", "%s hat noch keine What-If-Geschichten", "%s non ha ancora storie What-If", "%s ainda não tem histórias What-If", "%sのIFストーリーはまだありません"},
    {"Continuar", "Continue", "Continuer", "Fortsetzen", "Continua", "Continuar", "つづきから"},
    {"Empezar de nuevo", "Start over", "Recommencer", "Neu beginnen", "Ricomincia", "Começar de novo", "はじめから"},
    {"Esta historia está a medias", "This story is in progress", "Cette histoire est en cours", "Diese Geschichte ist begonnen", "Questa storia è in corso", "Esta história está em curso", "この物語は進行中です"},
    {"Aceptar", "OK", "Valider", "OK", "Conferma", "Aceitar", "決定"},
    {"Preparando historias. Puede tardar varios minutos.", "Preparing stories. This may take several minutes.", "Préparation en cours. Cela peut prendre plusieurs minutes.", "Vorbereitung kann einige Minuten dauern.", "Preparazione in corso. Può richiedere alcuni minuti.", "Preparando histórias. Pode levar alguns minutos.", "ストーリーの準備に数分かかる場合があります。"},
    {"Cierra el juego y vuelve a abrirlo para jugar esta historia.", "Close and reopen the game to play this story.", "Relance le jeu pour jouer à cette histoire.", "Starte das Spiel neu, um diese Geschichte zu spielen.", "Riavvia il gioco per giocare questa storia.", "Reinicie o jogo para jogar esta história.", "このストーリーを遊ぶには、ゲームを再起動してください。"},
    {"No se ha podido preparar la historia.", "Couldn't prepare this story.", "Impossible de préparer cette histoire.", "Die Geschichte konnte nicht vorbereitet werden.", "Impossibile preparare la storia.", "Não foi possível preparar a história.", "ストーリーを準備できませんでした。"},
    {"Cápsula nueva equipada. Puedes cambiarla en el menú de pausa.", "New capsule equipped. You can swap it in Edit Skills (pause menu).", "Nouvelle capsule équipée. Tu peux la changer dans le menu pause.", "Neue Kapsel ausgerüstet. Im Pausenmenü kannst du sie ändern.", "Nuova capsula equipaggiata. Puoi cambiarla nel menu di pausa.", "Nova cápsula equipada. Podes mudá-la no menu de pausa.", "新しいカプセルを装備した。ポーズメニューで変更できる。"},
    {"Cápsula nueva guardada: no cabe con las que llevas. Cámbialas en el menú de pausa.", "New capsule stored: it doesn't fit your current set. See Edit Skills (pause menu).", "Nouvelle capsule rangée : elle ne tient pas avec les tiennes. Change-les dans le menu pause.", "Neue Kapsel verstaut: Sie passt nicht zu deinen. Ändere sie im Pausenmenü.", "Nuova capsula conservata: non entra con le tue. Cambiale nel menu di pausa.", "Nova cápsula guardada: não cabe com as que levas. Muda-as no menu de pausa.", "新しいカプセルを保管した。今の装備には入らない。ポーズメニューで変更できる。"},
    {"Cápsula guardada. Puedes equiparla en el menú de pausa.", "Capsule stored. Equip it in Edit Skills from the pause menu.", "Capsule rangée. Tu peux l’équiper dans le menu pause.", "Kapsel verstaut. Du kannst sie im Pausenmenü ausrüsten.", "Capsula conservata. Puoi equipaggiarla nel menu di pausa.", "Cápsula guardada. Podes equipá-la no menu de pausa.", "カプセルを保管した。ポーズメニューで装備できる。"},
    {"Juegas con %s", "You play as %s", "Tu joues avec %s", "Du spielst %s", "Giochi con %s", "Jogas com %s", "使用キャラ：%s"},
    {"Personaje añadido. Descárgalo para jugar esta historia y usarlo en todos los modos.", "Add-on character. Download it to play this story and use it in every mode.", "Personnage additionnel. Télécharge-le pour jouer cette histoire et l'utiliser dans tous les modes.", "Zusatzfigur. Lade sie herunter, um diese Geschichte zu spielen und sie in allen Modi zu nutzen.", "Personaggio aggiuntivo. Scaricalo per giocare questa storia e usarlo in tutte le modalità.", "Personagem adicional. Descarrega-a para jogar esta história e usá-la em todos os modos.", "追加キャラクターです。ダウンロードすると、このストーリーと全モードで使えます。"},
    {"Tamaño: %s MB", "Size: %s MB", "Taille : %s Mo", "Größe: %s MB", "Dimensioni: %s MB", "Tamanho: %s MB", "サイズ：%s MB"},
    {"Descargar", "Download", "Télécharger", "Herunterladen", "Scarica", "Descarregar", "ダウンロード"},
    {"Volver", "Go back", "Retour", "Zurück", "Indietro", "Voltar", "戻る"},
    {"Descargando…", "Downloading…", "Téléchargement…", "Wird heruntergeladen …", "Download in corso…", "A descarregar…", "ダウンロード中…"},
    {"%s de %s MB", "%s of %s MB", "%s sur %s Mo", "%s von %s MB", "%s di %s MB", "%s de %s MB", "%s / %s MB"},
    {"Comprobando e instalando…", "Checking and installing…", "Vérification et installation…", "Wird geprüft und installiert …", "Verifica e installazione…", "A verificar e instalar…", "確認してインストール中…"},
    {"Cancelar", "Cancel", "Annuler", "Abbrechen", "Annulla", "Cancelar", "キャンセル"},
    {"Aún no disponible para descargar.", "Not available for download yet.", "Pas encore disponible au téléchargement.", "Noch nicht zum Herunterladen verfügbar.", "Non ancora disponibile per il download.", "Ainda não disponível para descarregar.", "まだダウンロードできません。"},
    {"Instalado. Reinicia el juego para abrir la historia.", "Installed. Restart the game to unlock the story.", "Installé. Redémarre le jeu pour débloquer l'histoire.", "Installiert. Starte das Spiel neu, um die Geschichte freizuschalten.", "Installato. Riavvia il gioco per sbloccare la storia.", "Instalado. Reinicia o jogo para abrir a história.", "インストール完了。ゲームを再起動するとストーリーが解放されます。"},
    {"Reiniciar ahora", "Restart now", "Redémarrer", "Jetzt neu starten", "Riavvia ora", "Reiniciar agora", "今すぐ再起動"},
    {"Más tarde", "Later", "Plus tard", "Später", "Più tardi", "Mais tarde", "あとで"},
    {"Está instalado, pero apagado. Actívalo para jugar esta historia.", "It's installed but turned off. Turn it on to play this story.", "Installé, mais désactivé. Active-le pour jouer cette histoire.", "Installiert, aber ausgeschaltet. Aktiviere die Figur, um diese Geschichte zu spielen.", "È installato ma disattivato. Attivalo per giocare questa storia.", "Está instalado, mas desativado. Ativa-o para jogar esta história.", "導入済みですが無効です。有効にするとこのストーリーを遊べます。"},
    {"Activar", "Turn on", "Activer", "Aktivieren", "Attiva", "Ativar", "有効にする"},
    {"No se ha podido completar la descarga. Revisa la conexión; al repetir seguirá por donde iba.", "The download didn't finish. Check your connection; it will resume where it stopped.", "Le téléchargement n'a pas abouti. Vérifie ta connexion ; il reprendra où il s'est arrêté.", "Der Download wurde nicht abgeschlossen. Prüfe die Verbindung; er wird fortgesetzt.", "Download non completato. Controlla la connessione: riprenderà da dove si è fermato.", "A transferência não terminou. Verifica a ligação; continuará de onde parou.", "ダウンロードを完了できませんでした。接続を確認してください。続きから再開します。"},
    {"El archivo ha llegado dañado y no se ha instalado nada.", "The file arrived damaged. Nothing was installed.", "Le fichier est endommagé. Rien n'a été installé.", "Die Datei ist beschädigt. Es wurde nichts installiert.", "Il file è danneggiato. Non è stato installato nulla.", "O ficheiro chegou danificado. Nada foi instalado.", "ファイルが破損しています。何もインストールされていません。"},
    {"No hay espacio en el disco: hacen falta %s MB libres. No se ha instalado nada.", "Not enough disk space: %s MB free needed. Nothing was installed.", "Espace disque insuffisant : il faut %s Mo libres. Rien n'a été installé.", "Zu wenig Speicherplatz: %s MB frei nötig. Es wurde nichts installiert.", "Spazio su disco insufficiente: servono %s MB liberi. Non è stato installato nulla.", "Sem espaço no disco: são precisos %s MB livres. Nada foi instalado.", "空き容量が足りません。%s MB必要です。何もインストールされていません。"},
    {"No se ha podido instalar. Todo sigue como estaba.", "It couldn't be installed. Nothing has changed.", "Installation impossible. Rien n'a changé.", "Installation fehlgeschlagen. Es wurde nichts geändert.", "Installazione non riuscita. Non è cambiato nulla.", "Não foi possível instalar. Nada mudou.", "インストールできませんでした。変更はありません。"},
    {"Reintentar", "Try again", "Réessayer", "Erneut versuchen", "Riprova", "Tentar de novo", "再試行"},
    {"Preparando", "Preparing", "Préparation", "In Vorbereitung", "Preparazione", "Preparando", "準備中"},
    {"Reinicia el juego", "Restart needed", "Relance le jeu", "Neustart nötig", "Riavvia il gioco", "Reinicie o jogo", "再起動が必要"},
    {"Error", "Error", "Erreur", "Fehler", "Errore", "Erro", "エラー"},
    {"Consultando el catálogo…", "Checking the catalog…", "Consultation du catalogue…", "Katalog wird geprüft…", "Verifica del catalogo…", "Consultando o catálogo…", "カタログを確認中…"},
    {"Falta el acceso a Nova's Mods. Coloca tu archivo novas_mods.key junto a dbz3.exe y reintenta.", "Nova's Mods needs access. Put your novas_mods.key next to dbz3.exe and try again.", "Accès à Nova's Mods requis. Place ton fichier novas_mods.key à côté de dbz3.exe et réessaie.", "Zugriff auf Nova's Mods fehlt. Lege deine novas_mods.key neben dbz3.exe und versuche es erneut.", "Serve l'accesso a Nova's Mods. Metti il tuo file novas_mods.key accanto a dbz3.exe e riprova.", "Falta o acesso ao Nova's Mods. Coloque seu arquivo novas_mods.key ao lado de dbz3.exe e tente de novo.", "Nova's Mods の利用にはアクセス権が必要です。novas_mods.key を dbz3.exe と同じ場所に置いて再試行してください。"},
    {"Las descargas de mods solo están disponibles en Windows.", "Mod downloads are only available on Windows.", "Le téléchargement de mods est réservé à Windows.", "Mod-Downloads sind nur unter Windows verfügbar.", "Il download delle mod è disponibile solo su Windows.", "O download de mods só está disponível no Windows.", "MOD のダウンロードは Windows でのみ利用できます。"},
    {"Revisa novas_mods_publico.toml y reinicia el juego.", "Check novas_mods_publico.toml and restart the game.", "Vérifie novas_mods_publico.toml et relance le jeu.", "Prüfe novas_mods_publico.toml und starte das Spiel neu.", "Controlla novas_mods_publico.toml e riavvia il gioco.", "Verifique novas_mods_publico.toml e reinicie o jogo.", "novas_mods_publico.toml を確認し、ゲームを再起動してください。"},
    {"No se pudo abrir el catálogo. Comprueba tu conexión y el acceso a Nova's Mods.", "Could not load the catalog. Check your connection and Nova's Mods access.", "Catalogue inaccessible. Vérifie ta connexion et ton accès à Nova's Mods.", "Katalog nicht geladen. Prüfe Verbindung und Zugriff auf Nova's Mods.", "Catalogo non disponibile. Controlla la connessione e l'accesso a Nova's Mods.", "Falha ao abrir o catálogo. Verifique a conexão e o acesso ao Nova's Mods.", "カタログを開けません。接続と Nova's Mods のアクセス権を確認してください。"},
};
int Idioma() {
  static constexpr const char* k[] = {"es", "en", "fr", "de", "it", "pt", "ja"};
  const char* c = dbz3::i18n::LangCode();
  for (int i = 0; i < 7; ++i) if (!std::strcmp(c, k[i])) return i;
  return 1;
}
const char* R(Rotulo r) { return kTexto[r][Idioma()]; }
std::string Con(Rotulo r, const std::string& x) {
  std::string s = R(r);
  if (const auto p = s.find("%s"); p != std::string::npos) s.replace(p, 2, x);
  return s;
}
const std::string& De(const std::map<std::string, std::string>& m) {
  static const std::string nada;
  for (const char* l : {dbz3::i18n::LangCode(), "en", "es"})
    if (const auto it = m.find(l); it != m.end() && !it->second.empty()) return it->second;
  return nada;
}
std::string NombreDeCasilla(int c) { return dbz3::ingame::TeamFighterName(c < 22 ? c : c < 26 ? c + 5 : c + 6); }
std::string Unir(const std::vector<Falta>& l) {
  std::string s;
  for (const auto& x : l) s += (s.empty() ? "" : ", ") + De(x.nombre);
  return s;
}

struct Lienzo {   // 1920x1080 sobre la imagen del juego, corrido `dx`
  ImDrawList* dl;
  ImVec2 o;
  float s, dx = 0;
  ImVec2 P(float x, float y) const { return {o.x + (x + dx) * s, o.y + y * s}; }
  // Letra de los menus del juego con contorno; ax 0 izquierda, .5 centro, 1 derecha. `y` = borde de arriba. Encoge hasta caber.
  float Letra(float x, float y, float alto, ImU32 color, std::string_view t, float ax = 0, float max_w = 0) const {
    if (t.empty()) return 0;
    ImFont* f = dbz3::launcher::ui::GetFonts().menu;
    if (!f) f = ImGui::GetFont();
    float h = alto * s;
    const auto ancho = [&] { return f->CalcTextSizeA(h, FLT_MAX, 0, t.data(), t.data() + t.size()).x; };
    float w = ancho();
    if (max_w > 0 && w > max_w * s) h *= max_w * s / w, w = ancho();
    const ImVec2 p = {P(x, 0).x - w * ax, P(0, y).y + (alto * s - h) * .5f};
    // Como "Current Lvl": contorno negro ancho.
    const auto anillo = [&](float b, ImU32 col, int n) {
      for (int i = 0; i < n; ++i) {
        const float a = float(i) * 6.2831853f / float(n);
        dl->AddText(f, h, {p.x + std::cos(a) * b, p.y + std::sin(a) * b}, col, t.data(), t.data() + t.size());
      }
    };
    anillo(std::max(1.f, h * .105f), kNegro, 12);
    dl->AddText(f, h, p, color, t.data(), t.data() + t.size());
    return w / s;
  }
  // Parrafo: el tamaño baja hasta que cabe en max_h.
  void Parrafo(float x, float y, float alto, ImU32 color, const std::string& t, float w, float max_h) const {
    ImFont* f = dbz3::launcher::ui::GetFonts().menu;
    if (!f) f = ImGui::GetFont();
    float h = alto * s;
    while (h > 12 && f->CalcTextSizeA(h, FLT_MAX, w * s, t.c_str()).y > max_h * s) h *= .95f;
    const ImVec2 p = P(x, y);
    for (int i = 0; i < 12; ++i)
      dl->AddText(f, h, {p.x + std::cos(float(i) * .5235988f) * h * .1f, p.y + std::sin(float(i) * .5235988f) * h * .1f}, kNegro, t.c_str(), nullptr, w * s);
    dl->AddText(f, h, p, color, t.c_str(), nullptr, w * s);
  }
  // Letra de los rotulos del juego: relleno en degradado, contorno negro y halo. `cy` = centro; ax como en Letra; y0, y1 = degradado respecto a cy.
  struct Relieve { float alto, ancho, halo, negro, grueso; ImU32 borde, arriba, abajo; float y0, y1; };
  void Rotular(float x, float cy, const char* t, const Relieve& r, float ax, float alfa = 1, float max_w = 0) const {
    ImFont* f = dbz3::launcher::ui::GetFonts().menu;
    if (!f) f = ImGui::GetFont();
    float ancho = r.ancho;
    const float h = r.alto * s;
    const ImVec2 w = f->CalcTextSizeA(h, FLT_MAX, 0, t), p = {P(x, 0).x - w.x * ax, P(0, cy).y - w.y * .5f};
    if (max_w > 0) ancho = std::min(ancho, max_w * s / w.x);   // si no cabe, se estrecha: el alto es siempre el del juego
    // cada zona son varias capas encimadas (`capas`): a cada una le toca menos para que juntas den `alfa`
    const auto a = [&](ImU32 c, float capas) { return (c & ~IM_COL32_A_MASK) | (ImU32(255 * (1 - std::pow(1 - alfa, 1 / capas)) + .5f) << IM_COL32_A_SHIFT); };
    const int n = dl->VtxBuffer.Size;
    const auto anillo = [&](float grosor, ImU32 color) {
      for (int i = 0; i < 16; ++i)
        dl->AddText(f, h, {p.x + std::cos(float(i) * .3926991f) * grosor * s / ancho, p.y + std::sin(float(i) * .3926991f) * grosor * s}, color, t);
    };
    anillo(r.halo, a(r.borde, 6));
    anillo(r.negro, a(kNegro, 6));
    const int m = dl->VtxBuffer.Size;
    anillo(r.grueso, IM_COL32_WHITE);
    dl->AddText(f, h, p, IM_COL32_WHITE, t);
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, m, dl->VtxBuffer.Size, {0, P(0, cy + r.y0).y}, {0, P(0, cy + r.y1).y}, r.arriba, r.abajo);
    for (int i = m; i < dl->VtxBuffer.Size; ++i) dl->VtxBuffer[i].col = a(dl->VtxBuffer[i].col, 17);
    const float cx = P(x, 0).x;
    for (int i = n; i < dl->VtxBuffer.Size; ++i) dl->VtxBuffer[i].pos.x = cx + (dl->VtxBuffer[i].pos.x - cx) * ancho;
  }
  // Fila del menu de Universo Dragon (medida en la captura nativa). `blanco` = destello de aceptada; `luz` = fundido del juego.
  void Fila(float x, float y, const char* t, bool elegida, float alfa, float blanco, float luz) const {
    const int n = dl->VtxBuffer.Size;
    Rotular(x, y, t, {62, 1.2f, 10.5f, 7, 1.3f, elegida ? IM_COL32(204, 208, 212, 255) : IM_COL32(98, 102, 106, 255),
                      elegida ? IM_COL32(0, 232, 250, 255) : IM_COL32(0, 122, 132, 255), elegida ? IM_COL32(0, 128, 205, 255) : IM_COL32(0, 62, 100, 255), -20, 22}, .5f, alfa);
    const auto tono = [&](ImU32 c, int d) { return ImU32(std::max(0.f, (float((c >> d) & 255) * (1 - blanco) + 255 * blanco * blanco) * luz - (elegida ? 3 : 9) * (1 - luz))) << d; };
    for (int i = n; i < dl->VtxBuffer.Size; ++i) {
      ImU32& c = dl->VtxBuffer[i].col;
      c = (c & IM_COL32_A_MASK) | tono(c, IM_COL32_R_SHIFT) | tono(c, IM_COL32_G_SHIFT) | tono(c, IM_COL32_B_SHIFT);
    }
  }
  // Titulo de la rueda ("Select Characters"): la misma capsula y la misma letra, medidas en la captura nativa.
  void Titulo(const char* t) const {
    Pieza("ud_marco", {3, 3, 487, 59}, 787, 24, 890, 100, 16);
    Rotular(1636, 71, t, {69, 1.04f, 6.6f, 4, .7f, IM_COL32(236, 238, 248, 255), IM_COL32(0, 251, 249, 255), IM_COL32(116, 138, 251, 255), -20, 22}, 1, 1, 815);
  }
  // Pieza del juego estirada por el centro: las esquinas (`e` px de la textura) guardan su forma, a 1,6 como las pinta la rueda.
  bool Pieza(const char* nombre, ImVec4 q, float x, float y, float w, float h, float e) const {
    const S::Pic pic = S::Img(nombre);
    if (!pic) return false;
    const float g = e * 1.6f, u[4] = {q.x, q.x + e, q.z - e, q.z}, z[4] = {q.y, q.y + e, q.w - e, q.w},
                a[4] = {x, x + g, x + w - g, x + w}, b[4] = {y, y + g, y + h - g, y + h};
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 3; ++j) S::DrawPic(dl, pic, P(a[i], b[j]), P(a[i + 1], b[j + 1]), {u[i], z[j], u[i + 1], z[j + 1]});
    return true;
  }
  void Caja(float x, float y, float w, float h, bool elegida = false) const {   // la capsula de "Current Lvl"
    const ImVec2 a = P(x, y), b = P(x + w, y + h);
    const float r = 13 * s;
    if (!Pieza("ud_capsula", {1, 7, 442, 67}, x, y, w, h, 14)) dl->AddRectFilled(a, b, IM_COL32(31, 94, 127, 255), r);
    if (!elegida) return;
    const int n = dl->VtxBuffer.Size;   // elegida: los tonos de la capsula del nombre
    dl->AddRectFilled(a, b, IM_COL32_WHITE, r);
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, n, dl->VtxBuffer.Size, a, {a.x, b.y}, IM_COL32(47, 182, 205, 255), IM_COL32(30, 118, 160, 255));
    dl->AddRect(a, b, IM_COL32(200, 242, 251, 255), r, 0, 4 * s);
  }
  void Estrella(float x, float y, float r, bool llena) const {
    ImVec2 q[10];
    for (int i = 0; i < 10; ++i) {
      const float a = -1.5707963f + float(i) * .62831853f, k = i % 2 ? r * .45f : r;
      q[i] = P(x + std::cos(a) * k, y + std::sin(a) * k);
    }
    dl->AddConcavePolyFilled(q, 10, llena ? kAmarillo : IM_COL32(40, 52, 88, 255));
    dl->AddPolyline(q, 10, kNegro, ImDrawFlags_Closed, 1.6f * s);
  }
  void Marca(float x, float y, float k) const {   // completada
    const ImVec2 q[3] = {P(x, y + k * .55f), P(x + k * .38f, y + k * .9f), P(x + k, y + k * .1f)};
    dl->AddPolyline(q, 3, kNegro, 0, k * .36f * s), dl->AddPolyline(q, 3, kVerde, 0, k * .2f * s);
  }
  void Candado(float x, float y, float k) const {
    dl->AddRect(P(x + k * .2f, y), P(x + k * .8f, y + k * .8f), kGris, k * .3f * s, 0, k * .12f * s);
    dl->AddRectFilled(P(x, y + k * .42f), P(x + k, y + k), kGris, k * .1f * s);
    dl->AddCircleFilled(P(x + k * .5f, y + k * .7f), k * .1f * s, kNegro);
  }
  float Boton(float x, float y, const char* boton, const char* texto) const {   // devuelve lo que ocupa
    const float g = S::Glyph(dl, boton, P(x, y + 22), 44 * s) / s;
    return g + 9 + Letra(x + g + 9, y + 6, 30, kBlanco, texto);
  }
};

void DibujarPide(const Lienzo& c, const Vista_& q, const Historia& h) {
  const auto mb = [](long long b) { return std::to_string((b + (1 << 20) - 1) >> 20); };
  const auto dos = [](std::string s, const std::string& x, const std::string& y) {
    s.replace(s.find("%s"), 2, x);
    return s.replace(s.find("%s"), 2, y);
  };
  c.dl->AddRectFilled(c.P(880, 246), c.P(1668, 826), IM_COL32(0, 6, 26, 170), 13 * c.s);
  c.Caja(904, 330, 740, 410);
  c.Letra(1274, 352, 38, kTurquesa, Unir(h.faltan), .5f, 690);
  const auto e = dbz3::launcher::GetPaquetes();
  if (q.pide == Pide::Baja) {
    const bool baja = e.hecho < e.total || !e.total;
    c.Letra(1274, 440, 34, kBlanco, R(baja ? rBajando : rInstalando), .5f, 660);
    c.dl->AddRectFilled(c.P(944, 520), c.P(1604, 548), IM_COL32(3, 40, 60, 255), 8 * c.s);
    if (e.hecho > 0 && e.total > 0) c.dl->AddRectFilled(c.P(944, 520), c.P(944 + 660 * std::min(1.f, float(double(e.hecho) / double(e.total))), 548), baja ? kNaranja : kVerde, 8 * c.s);
    c.dl->AddRect(c.P(944, 520), c.P(1604, 548), IM_COL32(200, 242, 251, 255), 8 * c.s, 0, 2.5f * c.s);
    if (e.total > 0) c.Letra(1274, 566, 30, kCrema, dos(R(rVan), std::to_string(e.hecho >> 20), mb(e.total)), .5f, 660);
    return;
  }
  std::string texto;
  Rotulo hacer = rDescargar, no = rVolver;
  switch (q.pide) {
    case Pide::Busca: texto = R(rConsultando); break;
    case Pide::Origen: texto = R(dbz3::launcher::kNovaDownloads ? rOrigenInvalido : rWindows); break;
    case Pide::Catalogo:
      texto = R(e.catalogo == dbz3::launcher::NovaState::kNoKey ? rSinAcceso : rSinCatalogo);
      hacer = rReintentar;
      break;
    case Pide::Ofrece: texto = R(rDescargaAparte); break;
    case Pide::Apagado: texto = R(rApagado), hacer = rActivar; break;
    case Pide::Puesto: texto = R(rPuesto), hacer = rReiniciar, no = rLuego; break;
    case Pide::Cerrar: texto = R(rReinicia); break;
    case Pide::Fallo:
      texto = e.codigo == "red" ? R(rRed) : e.codigo == "danado" ? R(rDanado) : e.codigo == "espacio" && e.pide ? Con(rEspacio, std::to_string(e.pide)) : R(rSinInstalar);
      hacer = rReintentar;
      break;
    default: texto = R(rNoHay);
  }
  const bool uno = q.pide == Pide::Nada || q.pide == Pide::Origen || q.pide == Pide::Cerrar;
  const bool problema = q.pide == Pide::Fallo || q.pide == Pide::Catalogo;
  c.Parrafo(934, 410, q.pide == Pide::Catalogo ? 28 : 32, uno || problema ? kAmarillo : kBlanco, texto, 680, q.pide == Pide::Ofrece ? 104 : 140);
  if (q.pide == Pide::Ofrece) c.Letra(934, 522, 29, kCrema, Con(rTamano, mb(q.bytes)), 0, 680);
  if (q.pide == Pide::Busca) return;
  for (int i = uno ? 1 : 0; i < 2; ++i) {
    const float y = 566 + 78.f * float(i);
    if (uno || i == q.boton) c.Caja(994, y, 560, 70, true);
    c.Letra(1274, y + 15, 38, uno || i == q.boton ? kBlanco : kGris, R(i ? no : hacer), .5f, 520);
  }
}

void DibujarCatalogo(const Lienzo& c, const Vista_& q) {
  const std::string quien = q.todas ? R(rHistorias) : q.protagonista.empty() ? NombreDeCasilla(q.casilla) : De(q.historias[0].nombre);
  const Historia& h = q.historias[size_t(q.sel)];
  const auto cerrada = [](const Historia& x) { return x.espera || !x.faltan.empty(); };
  // La lista se capturó al abrir el catálogo. Mostrar el avance del montaje sin
  // recargar sus archivos en esta sesión ni dar por jugable una historia nueva.
  const int lote = EstadoMontaje();
  const auto espera = [lote](const Historia& x) {
    if (x.espera == 1 && lote) return lote;
    if (x.espera == 2 && lote == 1) return 1;
    return x.espera;
  };
  const auto accion = [](const Historia& x) {
    if (x.faltan.empty()) return rJugar;
    for (const Falta& f : x.faltan) if (!f.estado) return rDescargar;
    for (const Falta& f : x.faltan) if (f.estado == 1) return rActivar;
    return rReiniciar;
  };
  const auto motivo = [&](const Historia& x) {
    const bool puesto = std::all_of(x.faltan.begin(), x.faltan.end(), [](const Falta& f) { return f.estado == 2; });
    if (!x.faltan.empty()) return puesto ? std::string(R(rPuesto)) : Con(rFalta, Unir(x.faltan));
    const int fase = espera(x);
    return std::string(R(fase == 1 ? rPreparando : fase == 2 ? rReinicia : rFallo));
  };
  const auto estado = [&](const Historia& x) {
    if (!x.faltan.empty()) return accion(x);
    const int fase = espera(x);
    if (fase) return fase == 1 ? rEnPreparacion : fase == 2 ? rAlReiniciar : rErrorPreparar;
    return x.a_medias ? rAMedias : x.completada ? rCompletada : rDisponible;
  };
  c.Titulo(R(rSelecciona));
  c.Caja(880, 135, 788, 62);
  c.Letra(1274, 147, 37, kBlanco, Con(rCatalogo, quien), .5f, q.hay_mods ? 590 : 750);
  if (q.hay_mods) {
    const float alto = 44 * c.s, w = S::Glyph(c.dl, "LB", c.P(892, 166), alto);
    S::Glyph(c.dl, "RB", {c.P(1656, 0).x - w, c.P(0, 166).y}, alto);
  }
  const std::string rol = q.libre < 0 ? dbz3::i18n::T("Guion", "Story") : q.nombre_libre;
  c.Letra(1274, 205, 29, kCrema, "<  " + rol + "  >     LT / RT  +/-10", .5f, 740);

  const int n = int(q.historias.size());
  if (q.info) {
    c.Caja(880, 246, 788, 580);
    c.Letra(1274, 268, 42, kNaranja, De(h.titulo), .5f, 740);
    c.Letra(1274, 324, 32, kBlanco, De(h.subtitulo), .5f, 740);
    // busto propio de la historia (busto_catalogo / busto_premio del .toml): el de premio, cuando ya se ha completado
    dbz3::ingame::style::Pic busto;
    if (!cerrada(h)) {
      const auto carpeta = dbz3::ModsRoot() / h.mod;
      if (h.completada) busto = dbz3::heroe_ui::Png(carpeta / "busto_premio.png", ImGui::GetTime());
      if (!busto) busto = dbz3::heroe_ui::Png(carpeta / "busto_catalogo.png", ImGui::GetTime());
    }
    c.Parrafo(906, 388, 34, kBlanco, De(h.descripcion), busto ? 340 : 736, busto ? 430 : 310);
    if (busto) {
      const float k = std::min(410 / busto.w, 440 / busto.h), x = 1458 - busto.w * k / 2;
      c.dl->AddImage(busto.tex, c.P(x, 822 - busto.h * k), c.P(x + busto.w * k, 822));
    }
    if (cerrada(h)) c.Parrafo(906, 712, 30, kAmarillo, motivo(h), 736, 100);
  } else {
    const float der = 1648;
    for (int i = q.primera; i < std::min(n, q.primera + kFilas); ++i) {
      const Historia& x = q.historias[size_t(i)];
      const float y = 246 + 146.f * float(i - q.primera);
      c.Caja(880, y, 788, 138, i == q.sel);
      const ImVec2 m0 = c.P(896, y + 17), m1 = c.P(1081, y + 121);
      c.dl->PushClipRect(m0, m1, true);
      const bool lista = dbz3::heroe_escena3d::Miniatura(c.dl, x.escena, m0, m1);
      if (!lista && !x.escena.empty()) {   // espera sin marco vacío ni ilustración sustitutiva
        const int foco = int(ImGui::GetTime() * 5) % 3;
        for (int k = 0; k < 3; ++k)
          c.dl->AddCircleFilled(c.P(964 + 24.f * k, y + 69), (k == foco ? 8 : 5) * c.s, k == foco ? kNaranja : kCrema);
      }
      c.dl->PopClipRect();
      if (cerrada(x)) c.dl->AddRectFilled(m0, m1, IM_COL32(0, 0, 0, 130));
      if (lista) c.dl->AddRect(m0, m1, IM_COL32(200, 242, 251, 255), 0, 0, 3 * c.s);
      char num[8];
      std::snprintf(num, sizeof num, "%02d", i + 1);
      const auto e = estado(x);
      const ImU32 ce = e == rCompletada ? kVerde : e == rErrorPreparar ? kGris : (cerrada(x) || e == rAMedias) ? kAmarillo : kTurquesa;
      const float we = c.Letra(der, y + 12, 31, ce, R(e), 1, 300);
      if (x.completada) c.Marca(der - we - 40, y + 12, 30);
      if (e == rErrorPreparar) c.Candado(der - we - 38, y + 13, 28);
      c.Letra(1096, y + 11, 33, kNaranja, num);
      c.Letra(1096, y + 49, 38, cerrada(x) ? kGris : kBlanco, De(x.titulo), 0, der - 1096);
      const float e0 = der - 13 - 4 * 30.f, wd = c.Letra(e0 - 24, y + 97, 28, kCrema, R(rDificultad), 1, 140);
      c.Letra(1096, y + 98, 27, kBlanco, De(x.subtitulo), 0, e0 - 24 - wd - 16 - 1096);
      for (int k = 0; k < 5; ++k) c.Estrella(e0 + 30.f * float(k), y + 112, 15, k < x.dificultad);
    }
    if (n > kFilas) {   // barra lateral
      const float x = 1676, y0 = 276, y1 = 796, alto = (y1 - y0) * kFilas / float(n), y = y0 + (y1 - y0) * float(q.primera) / float(n);
      c.dl->AddRectFilled(c.P(x - 5, y0), c.P(x + 5, y1), IM_COL32(3, 40, 60, 255), 5 * c.s);
      c.dl->AddRectFilled(c.P(x - 5, y), c.P(x + 5, y + alto), kBlanco, 5 * c.s);
    }
  }
  c.Caja(880, 834, 788, 180);
  // De quién es la historia: en el catálogo de un personaje salen también las de otros.
  const std::string mio = !h.protagonista.empty() ? De(h.nombre) : h.casilla < 38 ? NombreDeCasilla(int(h.casilla)) : std::string();
  if (!mio.empty()) c.Letra(902, 842, 29, kTurquesa, Con(rJuegasCon, mio), 0, 744);
  c.Parrafo(902, mio.empty() ? 846 : 876, 27, kBlanco, cerrada(h) ? motivo(h) : De(h.descripcion), 744, mio.empty() ? 76 : 58);
  if (!De(h.recompensa).empty()) {
    const float w = c.Letra(902, 936, 28, h.completada ? kVerde : kAmarillo, Con(rRecompensa, De(h.recompensa)), 0, 705);
    if (h.completada) c.Marca(914 + w, 936, 25);
  }
  const int hechos = h.completada && !h.a_medias ? h.total : h.hechos;
  const float p0 = 902 + c.Letra(902, 968, 30, kCrema, R(rProgreso), 0, 220) + 18, p1 = 1646 - c.Letra(1646, 968, 30, kBlanco, std::to_string(hechos) + " / " + std::to_string(h.total), 1) - 18;
  c.dl->AddRectFilled(c.P(p0, 975), c.P(p1, 997), IM_COL32(3, 40, 60, 255), 7 * c.s);
  if (hechos > 0 && h.total > 0) c.dl->AddRectFilled(c.P(p0, 975), c.P(p0 + (p1 - p0) * float(hechos) / float(h.total), 997), h.completada ? kVerde : kNaranja, 7 * c.s);
  c.dl->AddRect(c.P(p0, 975), c.P(p1, 997), IM_COL32(200, 242, 251, 255), 7 * c.s, 0, 2.5f * c.s);

  float x = 892;
  const bool uno = q.pide == Pide::Nada || q.pide == Pide::Origen || q.pide == Pide::Cerrar || q.pide == Pide::Baja || q.pide == Pide::Busca;
  if (!uno && (q.pide != Pide::No || !h.espera || !h.faltan.empty()))
    x += c.Boton(x, 1025, "A", R(q.pregunta >= 0 || q.pide != Pide::No ? rAceptar : accion(h))) + 34;
  x += c.Boton(x, 1025, "B", R(q.pide == Pide::Baja ? rCancelar : rAtras)) + 34;
  if (q.pregunta < 0 && q.pide == Pide::No) c.Boton(x, 1025, "X", R(rInfo));

  if (q.pide != Pide::No) DibujarPide(c, q, h);
  if (q.pregunta >= 0) {
    c.dl->AddRectFilled(c.P(880, 246), c.P(1668, 826), IM_COL32(0, 6, 26, 170), 13 * c.s);
    c.Caja(944, 396, 660, 280);
    c.Letra(1274, 420, 36, kTurquesa, R(rPregunta), .5f, 620);
    for (int i = 0; i < 2; ++i) {
      const float y = 486 + 86.f * float(i);
      if (i == q.pregunta) c.Caja(994, y, 560, 70, true);
      c.Letra(1274, y + 15, 40, i == q.pregunta ? kBlanco : kGris, R(i ? rDeNuevo : rContinuar), .5f, 520);
    }
  }
}

class Panel : public rex::ui::ImGuiDialog {
 public:
  explicit Panel(rex::ui::ImGuiDrawer* d) : ImGuiDialog(d) {}
  void OnDraw(ImGuiIO& io) override {
    const int64_t ahora = Ms();
    Vista_ q;
    {
      std::lock_guard lk(g_mu);
      q = v;
      escenas_.clear();
      if (g_modo && q.fase == Fase::Cerrado && ahora - g_cursor_ms >= 120) {
        if (const auto it = g_escenas.find(g_cursor); it != g_escenas.end()) escenas_ = it->second;
      }
    }
    const bool negro = g_negro, menu = g_sin_menu < 2;
    const float fundido = std::clamp(float(ahora - g_negro_ms) / 250.f, 0.f, 1.f), oscuro = negro ? fundido : 1 - fundido;
    menu_ = menu ? std::min(menu_ + io.DeltaTime / .15f, 1.f) : 0;
    const float t = Avance(q);
    const bool catalogo = t > 0 && !Vista();
    if (!g_modo || Vista()) dbz3::heroe_escena3d::SoltarMiniaturas();
    else if (q.fase == Fase::Cerrado) {
      for (const auto& e : escenas_) dbz3::heroe_escena3d::CargarMiniatura(e);
    } else if (q.fase != Fase::Jugando) {
      // La selección va primero, incluso al cambiar de catálogo con LB/RB.
      if (q.sel >= 0 && q.sel < int(q.historias.size())) dbz3::heroe_escena3d::CargarMiniatura(q.historias[size_t(q.sel)].escena);
    }
    if (dbz3::GameDimmed() || dbz3::OverlayOpen()) return;
    auto* dl = ImGui::GetForegroundDrawList();
    const S::Imagen g = S::GuestImage(io);
    const float s = g.Size().y / 1080;
    const Lienzo c{dl, {(g.p0.x + g.p1.x) * .5f - 960 * s, g.p0.y}, s};
    if (negro && Vista() && fundido >= 1) Negro(false);   // la historia ya tiene su primera escena
    dl->PushClipRect(g.p0, g.p1, true);
    if (menu && g_luz > 0 && g_tapa < 1) {
      const float t15 = g_acepta_ms < 0 ? 1e6f : float(ahora - g_acepta_ms);
      c.Fila(960, 969, "What-If", g_foco, menu_ * (1 - g_tapa), std::clamp(std::min(t15 / 67, 1 - (t15 - 133) / 417), 0.f, 1.f), g_luz);
    }
    if (catalogo) {
      Lienzo m = c;
      m.dx = 800 * std::pow(1 - t, 1.8f);   // asoma cuando los datos del juego dejan sitio y al mismo paso que ellos (1440 px): sin hueco
      const float centro = (g.p0.x + g.p1.x) * .5f;
      dl->PushClipRect({centro - 720 * s, g.p0.y}, {centro + 720 * s, g.p1.y}, true);   // entra por detras del marco, como los datos
      DibujarCatalogo(m, q);
      dl->PopClipRect();
    }
    if (ahora - q.aviso_ms < 2600) {
      c.Caja(560, 880, 800, 80);
      c.Letra(960, 902, 36, kBlanco, Con(rNinguna, NombreDeCasilla(q.casilla)), .5f, 760);
    }
    if (oscuro > 0) dl->AddRectFilled(g.p0, g.p1, IM_COL32(0, 0, 0, int(255 * oscuro)));
    dl->PopClipRect();
  }

 private:
  float menu_ = 0;
  std::vector<std::string> escenas_;
};
void CrearPanel() {
  static Panel* panel = nullptr;
  if (auto* rt = rex::Runtime::instance(); !panel && rt && rt->imgui_drawer()) panel = new Panel(rt->imgui_drawer());
}
}  // namespace
}  // namespace dbz3::whatif

#include "opciones_du.inl"

// Menu de Universo Dragon: las cuatro filas del juego y debajo la nuestra. Con el cursor en ella, el juego no lee el mando.
DBZ3_HOOK(sub_821D1150, dbz3eu_sub_821CFF38) {
  using namespace dbz3::whatif;
  const uint32_t tarea = ctx.r3.u32, menu = REX_LOAD_U32(dbz3::GuestAddr(0x8247A8D0, 0x8247A8C0));
  if (!dbz3::HeroeRegionHabilitada() || dbz3::VanillaSession() || !menu || REX_LOAD_U32(menu + 172) != 4) {
    orig(ctx, base);
    return;
  }
  AsegurarPanel();
  const int64_t ahora = Ms();
  if (ahora - g_menu_ms.exchange(ahora) > 500) {   // recien abierto: con el cursor donde estaba
    g_foco = g_modo.exchange(false), g_acepta_ms = -1;
    if (g_foco && g_vuelta < 0) AnimaFila(ctx, base, menu, REX_LOAD_U32(menu + 176), 14);
  }
  if (g_vuelta >= 0) {   // de vuelta de una historia: directa a su rueda
    g_modo = true, g_cuadros = 0;
    Pantalla(ctx, base, 7);
    REX_STORE_U32(tarea + 28, 0);
    return;
  }
  if (g_acepta_ms >= 0) {   // aceptada: primero el destello y luego el fundido, como una fila del juego
    Callar(base);
    if (ahora - g_acepta_ms >= kDestello) {
      g_modo = true, g_acepta_ms = -1;
      Pantalla(ctx, base, 7);
      REX_STORE_U32(tarea + 28, 0);
      return;
    }
    orig(ctx, base);
    return;
  }
  dbz3::opciones_du::Cuadro(ctx, base, false);
  const Botones b = Leer(base);
  const int fila = int(REX_LOAD_U32(menu + 176));
  const auto a_fila = [&](int f) {
    g_foco = false;
    Sonido(ctx, base, kMover);
    REX_STORE_U32(menu + 176, uint32_t(f));
    AnimaFila(ctx, base, menu, f, 12);
    Ayuda(ctx, base, menu, f);
  };
  if (!g_foco) {
    if (!(b.pulsado & (kCruz | kTriangulo)) && ((fila == 3 && (b.repite & kAbajo)) || (fila == 0 && (b.repite & kArriba)))) {
      g_foco = true;
      Sonido(ctx, base, kMover);
      AnimaFila(ctx, base, menu, fila, 14);
      Callar(base);
    }
  } else if (b.pulsado & kCruz) {
    Sonido(ctx, base, kAceptar);
    g_acepta_ms = ahora;
    Callar(base);
  } else if (!(b.pulsado & kTriangulo)) {   // atras lo hace el juego
    Callar(base);
    if (b.repite & (kArriba | kAbajo)) a_fila((b.repite & kArriba) ? 3 : 0);
  }
  orig(ctx, base);
}

namespace dbz3::whatif {
// El juego apunta las piezas en una lista y las pinta juntas al final (820AFE60): lo que se cambie antes lo pisa su animacion.
Retoque::Retoque(uint8_t* base) : base_(base) {
  const auto pon = [&](uint32_t d, float dx, float dy, float alto) {
    if (!d) return;
    const std::pair<int, float> c[] = {{32, dx}, {36, dy}, {52, -alto}, {60, alto}};
    for (const auto& [o, suma] : c)
      if (suma) antes_.push_back({d + o, REX_LOAD_U32(d + o)}), PonF32(base, d + o, F32(base, d + o) + suma);
  };
  const uint32_t menu = REX_LOAD_U32(dbz3::GuestAddr(0x8247A8D0, 0x8247A8C0));
  static uint32_t abierto = 0;   // menu que ya ha leido el mando: antes esta entrando
  if (menu && Ms() - g_menu_ms <= 200) abierto = menu;
  if (abierto != menu) abierto = 0;
  // Sigue pintandose en los fundidos, cuando ya no lee el mando: vive mientras su marco este en la lista de pintado del juego (igual en US y EU).
  const auto pintado = [&] {
    const uint32_t lista = REX_LOAD_U32(dbz3::GuestAddr(0x823959B4, 0x823959B4)), n = REX_LOAD_U32(dbz3::GuestAddr(0x823959B8, 0x823959B8));
    const uint32_t marco = REX_LOAD_U32(menu + 116), d = marco ? REX_LOAD_U32(marco + 48) : 0;
    if (!lista || !d || n > 4096 || !(REX_LOAD_U32(d + 4) & 1)) return false;
    for (uint32_t i = 0; i < n; ++i)
      if (REX_LOAD_U32(lista + 8 * i) == d) return true;
    return false;
  };
  g_luz = 1 - std::clamp(F32(base, dbz3::GA(0x8243A278)), 0.f, 1.f);
  if (static int64_t ultimo = 0; Ms() - ultimo >= 10) ultimo = Ms(), ++g_sin_menu, ++dbz3::opciones_du::g_faltan;   // varias listas por cuadro cuentan una vez
  const bool viva = abierto && REX_LOAD_U32(menu + 172) == 4 && pintado();
  if (viva) {
    g_sin_menu = 0;
    float ve = 1;   // «Extras» (pieza 8) entra y sale encima con la opacidad de sus sprites (+92)
    uint32_t capa = REX_LOAD_U32(menu + 140);
    for (int i = 0; capa && i < 4; ++i, capa = REX_LOAD_U32(capa + 44))
      if (const uint32_t d = REX_LOAD_U32(capa + 48)) ve *= 1 - std::clamp(F32(base, d + 92), 0.f, 1.f);
    g_tapa = 1 - ve;
    // Cada pieza del menu son dos nodos hermanos (+44). El marco crece una fila hacia abajo; la barra clara va detras del cursor.
    const auto pieza = [&](int k, float dy, float alto) {
      uint32_t n = REX_LOAD_U32(menu + 108 + 4 * k);
      for (int i = 0; n && i < 4; ++i, n = REX_LOAD_U32(n + 44)) pon(REX_LOAD_U32(n + 48), 0, dy, alto);
    };
    pieza(2, 18.5f, 18.5f);
    if (g_foco) pieza(7, 37.f * float(4 - int(REX_LOAD_U32(menu + 176))), 0);
  }
  for (const uint32_t d : g_fondo) pon(d, -g_fondo_dx, 0, 0);   // no se van con los datos
}
Retoque::~Retoque() {
  uint8_t* base = base_;
  for (const auto& [d, x] : antes_) REX_STORE_U32(d, x);
}

// Al acabar una historia el juego va a Shenron (1) o a los creditos (2) y luego pide sobrescribir la partida. Un What-If vuelve al titulo de Universo Dragon (3).
DBZ3_HOOK(sub_821C1B30, dbz3eu_sub_821C0918) {
  if (dbz3::whatif::Activa() && (ctx.r3.u32 == 1 || ctx.r3.u32 == 2)) {
    REXLOG_INFO("dbz3 whatif: final de la historia, vuelta al catalogo");
    ctx.r3.u64 = 3;
  }
  orig(ctx, base);
}
const char* TextoCapsula(bool puesta) {
  if (puesta) return R(rPuesta);
  return R(REXCVAR_GET(dbz3_du_auto_equip) ? rNoCabe : rGuardada);
}
}  // namespace dbz3::whatif

// Panel de datos de la rueda (radar, tecnicas): se va por detras de la rueda y deja sitio al catalogo.
DBZ3_HOOK(sub_821C9A30, dbz3eu_sub_821C8818) {
  using namespace dbz3::whatif;
  float t = 0;
  if (g_modo) {
    std::lock_guard lk(g_mu);
    t = Avance(v);
  }
  if (t <= 0) { orig(ctx, base); return; }
  const uint32_t m = REX_LOAD_U32(0x823959A8), r = ctx.r3.u32 + 72;
  if (!m) { orig(ctx, base); return; }
  const uint32_t x0 = REX_LOAD_U32(m), r0 = REX_LOAD_U32(r);
  const float d = -960 * t;   // px del juego: por detras de la rueda
  // Las tres primeras capas son el fondo azul y su cuadricula: esas se quedan donde estan.
  uint32_t n = REX_LOAD_U32(ctx.r3.u32 + 20);
  for (auto& f : g_fondo) f = n ? REX_LOAD_U32(n + 48) : 0, n = n ? REX_LOAD_U32(n + 44) : 0;
  g_fondo_dx = d;
  PonF32(base, m, std::bit_cast<float>(x0) + d), PonF32(base, r, std::bit_cast<float>(r0) + d);
  orig(ctx, base);
  REX_STORE_U32(m, x0), REX_STORE_U32(r, r0);
  g_fondo = {};
}

// Bloque nuevo de una historia: el juego elige el planeta segun la casilla (Broly va al suyo); aqui lo dice la historia.
DBZ3_HOOK(sub_8215C728, dbz3eu_sub_8215C6E8) {
  const uint32_t bloque = ctx.r4.u32;
  orig(ctx, base);
  if (const int p = dbz3::whatif::Planeta(); p >= 0) REX_STORE_U8(bloque + 4576, uint8_t(p));
}
