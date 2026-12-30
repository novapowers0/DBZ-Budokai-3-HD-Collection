// dbz3 - Roster extension: new characters / costumes declared by mods (US image).
//
// Guest tables (US default.xex, RE 2026-10-03, see the Claude handback):
//   0x8234ABB8  char96[44]   96 B per character ID:
//                 +0 name rec ptr | +4 u8 costumes | +5 u8 models per costume |
//                 +6 u8 ? | +7 u8 forms | +8 model list ptr (12 B: fid, physics
//                 chains ptr, cache) | +12 LIPS list ptr (8 B: fid, cache) |
//                 +16 forms[8] (8 B: u16 id, u8 model in costume (0xFF none), u8 lips,
//                 u16 aura (3 form aura, 4 + SSJ2 sparks; sub_82136C58)) | +80 u16 n + list
//   0x82329CF0  char372[44]  battle record: +0..+0x1C ANM fid per form, +0x20 CAM,
//                 +0x24/+0x28 lang_usa fids, then stats / per-form tables
//   0x82322950  aura fid per ID       0x82333208  technique BSP fid per ID
//   0x82373D68  HUD face (u8 pair)    0x82372950  select preview pos (56 B/ID)
//   0x823280B0  battle voices: ptr per ID to s32[n] ADX indices (adx_usa/jpn.afs),
//               0x82328298 n per ID (50). IDs 44-63 have n = 0 and the cut IDs a
//               block of -1: new characters were silent.
//   0x82020618  slot -> ID (u16)      0x82020668  ID -> slot (u16)
// IDs 22-26 (Guldo, Jeice, Burter, Zarbon, Dodoria) and 31 (Android 19) exist in
// char96 (names, costume counts) but have no models and an empty char372: they
// were cut from the retail game. A roster mod fills them.
// IDs 44-63 ("plazas extra", RE 2026-10-04): char96/char372/aura/BSP/HUD have 105
// entries (64-104 = fusions and battle-only forms) and 44-63 are empty in all of
// them; the select's unlock mask is a u64. Only the select preview position table
// (45 entries; entry 44 = "no character") and ID->slot (44) are short: positions of
// IDs >= 44 live here (sub_8217FF20 hook) and ID->slot answers the host slot.
//
// Capsules (skills): catalogue #SKC (data_usi 4, 596 x 40 B) resident in the image
// and used through the pointer pair 0x82375608 (header) / 0x8237560C (records).
// New capsules (IDs >= 596) get a bigger copy of the catalogue with the pointers
// moved to it. char96 +80 = default list (u16 n + 7 u16), char372 +212 + 20*form
// (u16) = capsule each form needs, 0x82373D68 (u16 per ID) = data_usi entry with the
// names of the character's capsules (shown in battle).
//
// mods/<mod>/roster.toml:
//   [[personaje]]
//   id = 22                 # 0..63 (22-26 y 31 = recortados de fabrica, 44-63 extra); >= 64: de pagina (L1/R1)
//   donante = 21            # ID del que se copia lo que no se declare (combate, aura,
//                           # tecnicas, HUD, encuadre del select, moveset, formas)
//   modelos = [3990, 3991]  # fid data_cmn por traje (x modelos_por_traje)
//   bocas = [3992, 3992]    # LIPS por modelo (por defecto, los del donante)
//   modelos_por_traje = 1   # opcional
//   anm = [3993]            # moveset por forma        cam = 3994
//   idioma = [37, 84]       # lang_usa (+0x24, +0x28)   tecnicas = 3995   aura = 33
//   tecnicas_forma = [-1, 4009]  cam_forma = [-1, 4008]   # BSP y guion propios de una forma (tecnicas_ext.inl)
//   aura_formas = [0, 3, 4, 0]  # opcional: tipo de aura de cada forma (char96 formas[f] +4, 0..5);
//                           # sin la clave, la del donante. Lo lee el juego en combate (sub_82136588)
//   hud = [10, 113]         # select = [14 valores: x, y, z, escala, rx, ry, rz (P1) y P2]
//   casilla = 10            # (pruebas) reasigna esta casilla EXISTENTE al ID
//   nombre = "JANEMBA"      # nombre interno (IDs sin registro de nombre, 44-63)
//   formas = 1              # numero de formas (por defecto, las del donante)
//   formas_donante = [0, 2, 4, 5]  # o que formas de combate del donante, en que orden
//   modelo_forma = [0, 1, 2, 3]  # modelo dentro del traje de cada forma (char96 formas +2)
//   ki_base = [3, 4, 4, 5]  # barras de ki a las que tiende cada forma (char372 +212+20f +9)
//   fisica = 4              # cadenas de fisica (pelo/cinturon) de los modelos de ese ID
//   capsulas = [596, 597]   # lista de capsulas por defecto ("Original", max 7)
//   capsulas_forma = [0, 599]  # capsula que exige cada forma (0 = ninguna)
//   hereda = [140, 141]     # capsulas (del donante) que tambien puede llevar
//   habilidades_indice = 34  # ficha de habilidades del juego (la del donante)
//   habilidades = 2710      # o una propia: data_usi SCM + capsulas de ataque/transformacion
//   habilidades_ataques = [596, 597]   habilidades_transformaciones = []
//   hud_cara = 482          # data_cmn con la cara de la barra de vida (por defecto ninguna)
//   voces = [642, -1, ...]  # voces de combate: indice ADX por situacion (max 64; -1 = sin voz)
//   voces_de = 4            # o las de otro ID (por defecto, las del donante)
//   [[capsula]]             # capsula nueva del catalogo (ID >= 596)
//   id = 596
//   registro = "<40 bytes en hex>"
//   descripcion = 2709      # data_usi con el panel de descripcion (#AZT, 5 lineas)
//   [[parche]]              # parche crudo de memoria del guest (RE / expertos)
//   dir = 0x8234AF7C
//   u32 = [1, 2]            # o u16 = [...] / u8 = [...]

#include "ficha98.h"
#include "roster_ext.h"
#include "prilin_baile.h"
#include "rueda_catalogo.h"
#include "roster_fid_limit.h"
#include "heroe_rutas.h"
#include "lim3_limits.h"
#include "net/netplay.h"
#include "net/f10_guards.h"
#include "eu_map.h"
#include "ids_registry.h"
#include "form_selection_state.h"
#include "launcher/settings.h"
#include "tagteam.h"
#include "tagteam_du.h"
#include "heroe_api.h"
#include "ingame/tagteam_panel.h"
#include "ingame/rueda_alt.h"
#include "modos.h"

#include "mods.h"
#include "sdbh.h"
#include "sdbh_util.h"
#include "another_road/trunks20.h"
#include "launcher/update_check.h"
#include "launcher/i18n.h"

#include <cstdlib>
#include <rex/cvar.h>
#include <rex/filesystem/afs.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/xmemory.h>
#include <toml++/toml.hpp>

#include "generated/dbz3_init.h"
#include "guest_region.h"
#include "modelo_sin_limites.h"
#include "region.h"
#include "whatif.h"

REXCVAR_DECLARE(std::string, dbz3_iso_path);
REXCVAR_DECLARE(bool, dbz3_sdbh_escenas);
REXCVAR_DEFINE_BOOL(dbz3_rueda_sin_topes, false, "DBZ3/Mods",
                    "Paginas completas incluso con equipos elegidos y carrusel de escenarios ampliado (reiniciar y remontar)");
REXCVAR_DEFINE_BOOL(dbz3_lim3_arranque, false, "DBZ3/Mods",
                    "LIM3: preparar el indice AFS sin marcadores temporales cuando solo hay fuentes puras");
REXCVAR_DEFINE_BOOL(dbz3_dynamic_roster, false, "DBZ3/Mods",
                    "Experimental host registry for logical character IDs beyond the retail 64 (gameplay mapping in progress)");
REXCVAR_DEFINE_INT32(dbz3_dynamic_roster_page, -1, "DBZ3/Mods",
                     "Experimental roster page to load at boot (-1 = last page; requires dbz3_dynamic_roster)");
REXCVAR_DEFINE_BOOL(dbz3_capsulas_sin_tope, false, "DBZ3/Mods",
                    "SLOTS_PJ-06: catalogo de capsulas sin el tope de 2048 del inventario (las nuevas, IDs >= 596, "
                    "cuentan como tuyas sin leer fuera de la partida)");
REXCVAR_DEFINE_BOOL(dbz3_capsula_unica_paginas, false, "DBZ3/Mods",
                    "SLOTS_PJ-07: capsula de transformacion unica tambien para los personajes de pagina "
                    "(la 1984+plaza del proxy que tienen asignado; sin nombres propios todavia)");
REXCVAR_DEFINE_BOOL(dbz3_edit_skills_ventana, true, "DBZ3/Mods",
                    "SLOTS_PJ-08: Edit Skills dibuja tambien las capsulas nuevas de la ventana visible de la "
                    "bandeja (9), no solo las equipadas");
REXCVAR_DEFINE_BOOL(dbz3_roster_sin_fugas, true,  // 12/11 encendido de serie (HOJA_DECISIONES_0800 A)
    "DBZ3/Mods",   // SPRINT (coordinador): apagado de serie hasta probarlo; encender es decision del usuario
                    "SLOTS_PJ-12a: al reaplicar un personaje de pagina se liberan las listas del apply anterior "
                    "(sin esto, ~171 MB por 1000 cambios de pagina). false = comportamiento anterior");

#include <algorithm>
#include <array>
#include <bit>
#include <bitset>
#include <cctype>
#include <atomic>
#include <cstring>
#include <map>
#include <mutex>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace dbz3::formas {
// transformaciones.cpp: genera mods/_forma_unica (nombres y panel de la capsula unica) si falta o cambio
bool PrepareNamesMod(const std::vector<std::pair<int, uint32_t>>& banks, const std::string& roster_stamp);
}

namespace dbz3::roster {
namespace {

dbz3::ids::Registry g_logical_ids;
struct PendingDynamicCharacter {
  uint32_t logical_id = 0;
  std::string mod;
  toml::table config;
};
std::vector<PendingDynamicCharacter> g_pending_dynamic_characters;
std::unordered_map<uint32_t, size_t> g_pending_index;
size_t g_pending_visibles = 0;   // los de la rueda van primero; detras, los ocultos: ni pagina ni plaza hasta que alguien los pide
std::map<std::string, Oculto> g_ocultos;
std::vector<WheelEntry> g_wheel_extras;
std::atomic<int> g_hero_roster_request{-1};
// Una sola publicacion: 32 bits de identidad y 8 de plaza; cero invalida ambas.
std::atomic<uint64_t> g_hero_roster_binding{0};
std::map<uint32_t, std::vector<toml::table>> g_pending_dynamic_costumes;   // ID de pagina -> sus trajes extra

constexpr uint32_t kChar96 = 0x8234ABB8;
constexpr uint32_t kChar372 = 0x82329CF0;
constexpr uint32_t kAura = 0x82322950;
constexpr uint32_t kBsp = 0x82333208;
// Tabla de la orden de guion 0x19C (sub_821262E0, efecto de la definitiva): 3 filas de 4 B por ID (u8 textura, efecto,
// modelo, extra). Sin fila, un port pedia el efecto 0 con el banco global: textura que no esta y destello perdido.
constexpr uint32_t kFxTabla = 0x82333558;
constexpr uint32_t kHudFace = 0x82373D68;
constexpr uint32_t kVoicePtr = 0x823280B0;   // u32 por ID -> s32[n] indices ADX
constexpr uint32_t kVoiceCount = 0x82328298; // s32 n por ID
constexpr uint32_t kSelectPos = 0x82372950;
// .rdata: en la imagen EU/PAL estas cuatro se mueven (SelectImage, guest_region.h)
uint32_t kSlotToId = 0x82020618;
uint32_t kSlotToIdB = 0x82021470;  // copias usadas por otros modos/confirmacion
uint32_t kSlotToIdC = 0x82024760;
uint32_t kIdToSlot = 0x82020668;
constexpr uint32_t kPortraits = 0x82372818;  // u32 [39][2] retrato del select por slot
constexpr uint32_t kSignature = 0x82020700;  // "_charasel.cpp"
constexpr uint32_t kSignatureEu = 0x82020708;
constexpr int kIds = 64;
constexpr int kSelectPosIds = 44;           // la entrada 44 es "sin personaje"
constexpr uint32_t kSkcHdrPtr = 0x82375608;  // -> cabecera del #SKC
constexpr uint32_t kSkcRecPtr = 0x8237560C;  // -> registros (cabecera + 0x20)
constexpr uint32_t kSkcRec = 40;
constexpr uint64_t kSkcEveryone = 0xFFFFFFFFFFFull;  // objetos comunes: IDs 0..43
constexpr int64_t kDataCmnEntries = 3990;    // entradas de data_cmn.afs (US)

std::atomic<uint64_t> g_unlock{0};
std::vector<VirtualCell> g_cells;
rex::memory::Memory* g_memory = nullptr;
// SLOTS_PJ-12a: bloques del heap del guest que dimos al aplicar un ID (listas de modelos, bocas, voces,
// nombres, fichas...). Al volver a aplicar el mismo ID (cada cambio de pagina) se liberan los anteriores.
std::mutex g_apply_mu;
std::map<uint32_t, std::vector<uint32_t>> g_apply_allocs;
thread_local std::vector<uint32_t>* t_apply_allocs = nullptr;
// donante de cada ID de la plantilla extendida (-1 = ninguno)
std::atomic<int> g_donor[kIds];
// franja de ojos propia de la bandeja Ability (roster.toml `ojos = [tex, x0, y0, x1, y1]`; tex < 0 = ninguna)
std::atomic<int32_t> g_ojos[kIds][5];
std::atomic<int> g_team_size[kIds];   // Tag Team: miembros (equipo = [...])
std::atomic<int> g_team_member[kIds][5];
// trajes anadidos por mods a personajes del juego (traje.toml)
std::atomic<int> g_extra_costumes[kIds];
std::atomic<int> g_fusion_cap[kIds];   // roster.toml capsula_fusion
std::atomic<int> g_ficha_nativa[kIds], g_forma_nativa[kIds];   // roster.toml ficha_nativa / forma_inicial (0 = ninguna)
std::atomic<bool> g_obj_cel[kIds];   // acabado OBJ opcional; brillo HD fuera de sus combates intacto
std::mutex g_trajes_mu;
using RectOjos = std::array<int32_t, 5>;
std::map<std::pair<int, int>, RectOjos> g_ojos_variantes[kIds];

RectOjos RectanguloOjos(const std::vector<int64_t>& v, size_t desde = 0) {
  if (v.size() != desde + 5 || v[desde] < 0 || v[desde] > INT32_MAX ||
      v[desde + 1] < 0 || v[desde + 2] < 0 ||
      v[desde + 3] <= v[desde + 1] || v[desde + 4] <= v[desde + 2] ||
      v[desde + 3] > 2048 || v[desde + 4] > 2048) return {-1, 0, 0, 0, 0};
  RectOjos rect{};
  std::copy_n(v.begin() + desde, rect.size(), rect.begin());
  return rect;
}

std::map<int, std::string> g_trajes_nombre[kIds];   // [id][indice de traje] = nombre de su traje.toml
std::map<int, std::string> g_trajes_premio[kIds];   // [id][indice de traje] = historia What-If que lo da (traje.toml `premio_de`)
// Cara de la barra de vida propia de un traje extra (roster.toml `traje_cara` = fid data_cmn de su hoja _HUD.amt):
// fila nueva de la tabla de caras 0x82324468 para el bit de ESE traje; SkillTable la pone mientras el juego la lee.
struct CaraTraje {
  uint32_t id = 0, mask = 0, fid = 0, index = 0;
};
std::vector<CaraTraje> g_caras_traje;   // bajo g_trajes_mu
std::string g_identidad_z[kIds];
std::string g_roster_nombre[kIds];     // roster.toml nombre (los IDs reutilizados conservan el nombre interno del juego)
// trajes reales de cada personaje anadido por roster.toml (0 = no anadido)
std::atomic<int> g_costume_count[kIds];
// encuadre del select de los IDs >= 44 (14 valores en el formato de la tabla)
std::map<uint32_t, std::array<uint32_t, 14>> g_selpos;
// casilla anfitriona de cada ID nuevo (para ID -> slot)
std::map<uint32_t, uint32_t> g_host_slot;
// capsulas: registros nuevos y bits de dueno anadidos a las existentes
std::map<uint32_t, std::array<uint8_t, 40>> g_new_caps;
std::atomic<int> g_prilin_registro{0};
std::atomic<uint32_t> g_prilin_base{0};
// panel de descripcion de las capsulas nuevas: ID -> entrada de data_usi (#AZT de 5 lineas)
std::map<uint32_t, uint32_t> g_cap_desc;
std::map<uint32_t, std::string> g_cap_nombre;   // transformaciones nuevas: lo lee la rejilla
std::mutex g_cap_nombre_mu;
std::map<int, FormFiles> g_form_files;     // tecnicas_forma / cam_forma por ID (tecnicas_ext.inl)
std::mutex g_form_files_mu;
std::atomic<bool> g_any_form_files{false};
// nombres de capsulas de los IDs >= 44 (la tabla 0x82373D68 tiene 44 entradas: justo
// detras van las posiciones de la bandeja de "Edit Skills", 0x82373DC4..0x82373DE8)
std::map<uint32_t, int32_t> g_hud_fid;
std::map<uint32_t, uint64_t> g_cap_owner_add;
std::atomic<bool> g_caps_done{false};
// Capsula de transformacion unica (ficha 14; mod generado por forma_unica.py con [forma_unica] en su
// roster.toml): registros 1984 + ID, panel de descripcion y bancos de nombres ampliados (data_usi:
// carga del banco original -> su copia con el nombre de la capsula unica).
std::atomic<bool> g_unified_on{false};
bool g_unified_all = false;              // todas = true: tambien las formas sin desbloquear
uint32_t g_unified_desc = 0;
std::vector<uint16_t> g_unified_ids;     // capsulas unicas creadas
std::map<uint32_t, uint32_t> g_bank_redirect;   // 0x10000 | fid -> 0x10000 | fid
// fichas de habilidades (lista de la pausa y rotulos de capsula en combate)
constexpr uint32_t kCostumeCounts = 0x8245F150;   // select: trajes elegibles por casilla
constexpr uint32_t kSkillTable = 0x82324468;   // 16 B: ID, trajes, HUD (data_cmn), indice
constexpr uint32_t kSkillRecs = 0x82373A00;    // punteros a registros: [indice + 1]
constexpr int kVirtualSkill = 1000;            // indices propios: 1000 + n
struct SkillEntry {
  uint32_t id;
  int32_t hud;
  int32_t index;
};
std::vector<SkillEntry> g_skill_entries;
uint32_t g_bu_rotulos = 0;
std::vector<uint32_t> g_skill_recs;            // registros propios (guest)
// listas "Custom" propias de los personajes nuevos (la partida guarda una por casilla)
constexpr uint32_t kInventorySize = 2048;
std::mutex g_custom_mu;
std::map<uint32_t, std::array<uint16_t, 7>> g_custom;

std::filesystem::path CustomFile() { return ModsRoot() / "capsulas_custom.txt"; }

void LoadCustomLists() {
  std::lock_guard<std::mutex> lk(g_custom_mu);
  g_custom.clear();
  std::ifstream in(CustomFile());
  std::string ln;
  while (std::getline(in, ln)) {      // "44: 596 597 598 65535 65535 65535 65535"
    const auto colon = ln.find(':');
    if (ln.empty() || ln[0] == '#' || colon == std::string::npos) continue;
    std::array<uint16_t, 7> a;
    a.fill(0xFFFF);
    std::istringstream ss(ln.substr(colon + 1));
    for (auto& v : a) {
      long x = 0;
      if (!(ss >> x)) break;
      v = uint16_t(x);
    }
    try {
      g_custom[uint32_t(std::stoul(ln.substr(0, colon)))] = a;
    } catch (...) {
    }
  }
}

void SaveCustomLists() {
  std::ofstream out(CustomFile(), std::ios::trunc);
  out << "# Listas \"Custom\" de capsulas de los personajes nuevos (ID: 7 capsulas, 65535 = vacia).\n"
         "# Las escribe el juego al usar Edit Skills con un personaje nuevo; borrar una linea = volver\n"
         "# a su lista Normal.\n";
  for (const auto& [id, a] : g_custom) {
    out << id << ':';
    for (auto v : a) out << ' ' << v;
    out << '\n';
  }
}

class Guest {
 public:
  explicit Guest(rex::memory::Memory* m) : m_(m) {}
  uint8_t* P(uint32_t a) const { return m_->TranslateVirtual<uint8_t*>(a); }
  uint32_t U32(uint32_t a) const {
    const uint8_t* p = P(a);
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
  }
  uint8_t U8(uint32_t a) const { return *P(a); }
  uint16_t U16(uint32_t a) const { return uint16_t((U8(a) << 8) | U8(a + 1)); }
  // Writes through the page protection (the per-character tables live in the
  // read-only data of the image).
  void Write(uint32_t a, const void* src, uint32_t n) {
    auto* heap = m_->LookupHeap(a);
    const uint32_t page = 0x1000;
    const uint32_t lo = a & ~(page - 1);
    const uint32_t hi = (a + n + page - 1) & ~(page - 1);
    uint32_t old = 0;
    bool changed = false;
    if (heap) {
      changed = heap->Protect(lo, hi - lo,
                              rex::memory::kMemoryProtectRead | rex::memory::kMemoryProtectWrite,
                              &old);
    }
    std::memcpy(P(a), src, n);
    if (heap && changed && old) {
      heap->Protect(lo, hi - lo, old);
    }
  }
  void W32(uint32_t a, uint32_t v) {
    const uint8_t b[4] = {uint8_t(v >> 24), uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v)};
    Write(a, b, 4);
  }
  void W16(uint32_t a, uint16_t v) {
    const uint8_t b[2] = {uint8_t(v >> 8), uint8_t(v)};
    Write(a, b, 2);
  }
  void W8(uint32_t a, uint8_t v) { Write(a, &v, 1); }
  void MakeWritable(uint32_t a, uint32_t n) {
    if (auto* heap = m_->LookupHeap(a)) {
      const uint32_t lo = a & ~0xFFFu, hi = (a + n + 0xFFF) & ~0xFFFu;
      heap->Protect(lo, hi - lo, rex::memory::kMemoryProtectRead | rex::memory::kMemoryProtectWrite);
    }
  }
  void Copy(uint32_t dst, uint32_t src, uint32_t n) {
    std::vector<uint8_t> tmp(P(src), P(src) + n);
    Write(dst, tmp.data(), n);
  }
  uint32_t Alloc(uint32_t n) {
    const uint32_t a = m_->SystemHeapAlloc(n, 0x20);
    if (a) {
      std::memset(P(a), 0, n);
      if (t_apply_allocs) t_apply_allocs->push_back(a);   // SLOTS_PJ-12a: se libera al reinstalar el ID
    }
    return a;
  }

 private:
  rex::memory::Memory* m_;
};

struct GuestProxyBase {
  uint8_t id = 0;
  std::array<uint8_t, 96> char96{};
  std::array<uint8_t, 372> char372{};
  std::array<uint8_t, 4> aura{}, bsp{}, voice_ptr{}, voice_count{};
  std::array<uint8_t, 12> fx{};
  std::array<uint8_t, 2> hud_face{};
  std::array<uint8_t, 56> select_pos{};
  std::array<uint8_t, 40> aura_types{};
  int donor = -1, team_size = 0, extra_costumes = 0, costume_count = 0;
  bool obj_cel = false;
  std::array<int, 5> team_members{};
  std::map<int, std::string> trajes_nombre;
};

struct DynamicRosterBase {
  bool ready = false;
  uint64_t unlock = 0, extra_slots = 0;
  std::vector<GuestProxyBase> proxies;
  std::vector<VirtualCell> cells;
  std::map<uint32_t, std::array<uint32_t, 14>> select_pos;
  std::map<uint32_t, uint32_t> host_slot;
  std::map<uint32_t, int32_t> hud_fid;
  std::map<uint32_t, uint64_t> capsule_owners;
  std::vector<SkillEntry> skill_entries;
  std::vector<uint32_t> skill_records;
  std::vector<CaraTraje> trajes_cara;   // caras propias de trajes extra (se restauran al cambiar de pagina)
  std::vector<uint8_t> skc_blob;
  uint32_t skc_start = 0, skc_count = 0;
};

DynamicRosterBase g_dynamic_base;
std::atomic<int> g_dynamic_page_current{0};
std::atomic<int> g_dynamic_page_delta{0};
std::atomic<int> g_window_first{0}, g_window_last{0};   // los anadidos que se ven: [primero, ultimo) de la lista
std::atomic<int> g_dynamic_want_id{-1};              // personaje concreto pedido por la rejilla
std::atomic<int> g_dynamic_page_abs{-1};            // online: pagina pedida a los dos PC en el mismo tick
std::vector<dbz3::ids::ProxyBinding> g_online_pins;   // online: miembros de equipos de otra pagina
std::mutex g_online_pins_mu;                          // ClearOnlinePins llega desde el hilo de red
std::atomic<bool> g_dynamic_test_page_sent{false};
size_t g_dynamic_page_size = 0;
size_t g_dynamic_capacity = 0;  // page plus other pages' pinned team members

std::vector<int64_t> Ints(const toml::node_view<const toml::node>& v) {
  std::vector<int64_t> out;
  if (auto* arr = v.as_array()) {
    for (const auto& e : *arr) {
      if (auto i = e.value<int64_t>()) out.push_back(*i);
    }
  }
  return out;
}

void CargarVariantesOjos(uint32_t id, const toml::table& t, int traje_extra = -1) {
  std::lock_guard<std::mutex> lk(g_trajes_mu);
  auto& mapa = g_ojos_variantes[id];
  if (traje_extra >= 0) mapa[{traje_extra, 0}] = RectanguloOjos(Ints(t["ojos"]));
  if (const auto* variantes = t["ojos_variantes"].as_array()) {
    for (size_t i = 0; i < variantes->size(); ++i) {
      const auto v = Ints(t["ojos_variantes"][i]);
      if (v.size() != 7 || v[0] < 0 || v[0] > 99 || v[1] < 0 || v[1] >= 8 ||
          (traje_extra >= 0 && v[0] != 0)) continue;
      mapa[{traje_extra < 0 ? int(v[0]) : traje_extra, int(v[1])}] = RectanguloOjos(v, 2);
    }
  }
}

std::vector<double> Floats(const toml::node_view<const toml::node>& v) {
  std::vector<double> out;
  if (auto* arr = v.as_array()) {
    for (const auto& e : *arr) {
      if (auto d = e.value<double>()) out.push_back(*d);
      else if (auto i = e.value<int64_t>()) out.push_back(double(*i));
    }
  }
  return out;
}

int64_t Int(const toml::node_view<const toml::node>& v, int64_t def) {
  if (auto i = v.value<int64_t>()) return *i;
  if (auto s = v.value<std::string>()) {
    try {
      return std::stoll(*s, nullptr, 0);
    } catch (...) {
    }
  }
  return def;
}

uint32_t FloatBits(double d) {
  float f = float(d);
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}

bool ValidId(int64_t id) { return id >= 0 && id < kIds; }


// fisica_modelo = FID, o [FID, FID...] para juntar cadenas (traje.toml): la fisica nativa de ese modelo (pelo, colgantes y la TELA de una capa) para el traje
// extra. El juego la guarda en el ejecutable por modelo, no en el AWO; sin ella una capa ni se dibuja: su malla la crea
// sub_821371B0. Los huesos se buscan por nombre: el modelo del traje tiene que llevarlos (MANT, LMANT, RMANT, MANT1-7).
//   fisica_talla = 0.65        largos y esferas de choque a la talla del que la lleva
//   capa_textura / capa_sombra = N   lamina de la tela y lamina de su rampa de sombras, por indice en el AWO del traje
//   capa_largos = [6]          tramo de cada fila, de arriba abajo; capa_ajuste = [4] (muelle y rozamientos)
//   capa_choques = [x,y,z,r, ...]      en el orden de los choques del modelo de origen
uint32_t FisicaNativa(Guest& g, int64_t fid) {
  for (uint32_t i = 0; i < 105 && fid >= 0; ++i) {
    const uint32_t c = kChar96 + i * 96, l = g.U32(c + 8), n = uint32_t(g.U8(c + 4)) * g.U8(c + 5);
    for (uint32_t k = 0; l && k < n; ++k) {
      if (g.U32(l + 12 * k) == uint32_t(fid) && g.U32(l + 12 * k + 4)) return g.U32(l + 12 * k + 4);
    }
  }
  return 0;
}

//   fisica_formas = [FID por forma]   cambia el primero de fisica_modelo en cada forma (Goku: el pelo de cada
//                              transformacion); si es el propio modelo de la forma, va con su fisica nativa tal cual
uint32_t FisicaDeTraje(Guest& g, const toml::table& t, const std::string& mod, int64_t primero = -1) {
  const toml::array* varios = t["fisica_modelo"].as_array();
  const int64_t fid = primero >= 0 ? primero
                      : varios   ? Int(t["fisica_modelo"][0], -1)
                                 : Int(t["fisica_modelo"], -1);
  if (fid < 0) return 0;
  const uint32_t src = FisicaNativa(g, fid);
  if (!src) {
    REXLOG_WARN("dbz3 roster [{}]: fisica_modelo {} no tiene fisica en el juego", mod, fid);
    return 0;
  }
  const double talla = std::clamp(t["fisica_talla"].value_or(1.0), 0.1, 10.0);
  const auto escala = [&](uint32_t a) {
    const uint32_t u = g.U32(a);
    float f;
    std::memcpy(&f, &u, 4);
    g.W32(a, FloatBits(f * talla));
  };
  constexpr uint32_t kCab = 48, kCadena = 384, kTela = 192, kChoque = 32;
  const uint32_t d = g.Alloc(kCab);
  if (!d) return 0;
  g.Copy(d, src, kCab);
  // Las cadenas del primero y, de los demas, las de huesos que falten (Goku con armadura: su pelo y las placas de Raditz).
  std::vector<uint32_t> cadenas;
  const auto suma = [&](uint32_t f, bool solo_placas = false) {
    for (uint32_t i = 0; f && i < std::min<uint32_t>(g.U8(f), 8) && cadenas.size() < 8; ++i) {
      const uint32_t q = g.U32(f + 4 + 4 * i);
      if (!q) continue;
      const auto igual = [&](uint32_t o) {   // el nombre del hueso ocupa los 16 primeros bytes
        for (uint32_t b = 0; b < 16; ++b) {
          if (g.U8(o + b) != g.U8(q + b)) return false;
          if (!g.U8(q + b)) break;
        }
        return true;
      };
      if (solo_placas) {   // con fisica_formas el pelo es el de la forma: del donante, solo las placas de la cintura (?WPAT)
        std::string hueso;
        for (uint32_t b = 0; b < 16 && g.U8(q + b); ++b) hueso += char(g.U8(q + b));
        if (hueso.find("WPAT") == std::string::npos) continue;
      }
      if (std::none_of(cadenas.begin(), cadenas.end(), igual)) cadenas.push_back(q);
    }
  };
  suma(src);
  for (size_t k = 1; varios && k < varios->size(); ++k) suma(FisicaNativa(g, Int(t["fisica_modelo"][k], -1)), primero >= 0);
  g.W8(d, uint8_t(cadenas.size()));
  for (uint32_t i = 0; i < cadenas.size(); ++i) {
    const uint32_t c = g.Alloc(kCadena);
    if (!c) return 0;
    g.Copy(c, cadenas[i], kCadena);
    const uint32_t nc = std::min<uint32_t>(g.U32(c + 28), 8);
    for (uint32_t k = 0; k < nc; ++k) {
      for (uint32_t b = 0; b < 16; b += 4) escala(c + 128 + 32 * k + b);
    }
    g.W32(d + 4 + 4 * i, c);
  }
  if (g.U8(src + 2)) {
    const uint32_t o = g.U32(src + 44), nc = std::min<uint32_t>((g.U8(o + 4) << 8) | g.U8(o + 5), 8);
    const uint32_t c = g.Alloc(kTela + kChoque * nc);
    if (!c) return 0;
    g.Copy(c, o, kTela + kChoque * nc);
    const auto w16 = [&](uint32_t a, int64_t v) { g.W8(a, uint8_t(v >> 8)); g.W8(a + 1, uint8_t(v)); };
    if (const int64_t v = Int(t["capa_textura"], -1); v >= 0) w16(c, v);
    if (const int64_t v = Int(t["capa_sombra"], -1); v >= 0) w16(c + 2, v);
    const auto largos = Floats(t["capa_largos"]), ajuste = Floats(t["capa_ajuste"]), choques = Floats(t["capa_choques"]);
    for (uint32_t k = 0; k < 4 && ajuste.size() == 4; ++k) g.W32(c + 16 + 4 * k, FloatBits(ajuste[k]));
    for (uint32_t k = 0; k < 6; ++k) {
      if (largos.size() == 6) g.W32(c + 32 + 4 * k, FloatBits(largos[k]));
      else escala(c + 32 + 4 * k);
    }
    for (uint32_t k = 0; k < 4 * nc; ++k) {
      const uint32_t a = c + kTela + 32 * (k / 4) + 16 + 4 * (k % 4);
      if (choques.size() == 4 * nc) g.W32(a, FloatBits(choques[k]));
      else escala(a);
    }
    g.W32(d + 44, c);
  }
  REXLOG_INFO("dbz3 roster [{}]: fisica del modelo {} (talla {:.2f}): {} cadenas, {} telas", mod, fid, talla,
              cadenas.size(), g.U8(src + 2));
  return d;
}

// cola_cinturon = true (héroe con una faja del vestuario): su física de siempre más la cadena LOBI1 del Goku del traje 2
// (modelo 270). El modelo lleva los huesos LOBI1-4 (vestuario.py, con_cola). Si ya tiene esa cadena, no se repite.
uint32_t ColaDeCinturon(Guest& g, uint32_t fisica) {
  const uint32_t trajes = g.U32(kChar96 + 8), formas = g.U8(kChar96 + 5);
  if (!trajes || !formas || g.U8(kChar96 + 4) < 2) return fisica;
  const uint32_t segundo = trajes + 12 * formas;
  if (g.U32(segundo) != 270) return fisica;
  const uint32_t goku = g.U32(segundo + 4);
  if (!goku) return fisica;
  const auto lobi = [&](uint32_t f) -> uint32_t {
    for (uint32_t i = 0; f && i < std::min<uint32_t>(g.U8(f), 8); ++i) {
      const uint32_t c = g.U32(f + 4 + 4 * i);
      if (c && g.U32(c) == 0x4C4F4249u && g.U8(c + 4) == '1') return c;   // "LOBI1"
    }
    return 0;
  };
  const uint32_t cadena = lobi(goku), n = fisica ? g.U8(fisica) : 0;
  if (!cadena || n >= 8 || lobi(fisica)) return fisica;
  const uint32_t d = g.Alloc(48);
  if (!d) return fisica;
  if (fisica) g.Copy(d, fisica, 48);
  g.W32(d + 4 + 4 * n, cadena);
  g.W8(d, uint8_t(n + 1));
  return d;
}

// Traje extra de un personaje del juego (traje.toml): un modelo por forma, en el orden
// de las formas del registro de combate (char372 +212 + 20*f: +2 u16 ID cuyo modelo se
// usa, +4 u16 modelo dentro del traje). Las formas de otro ID (p.ej. Goku SSJ4 = ID 91)
// reciben el modelo en ESE ID, en el mismo numero de traje (rellenando con su traje 1).
void AppendCostume(Guest& g, uint32_t id, uint32_t costume, uint32_t model_idx, uint32_t fid,
                   uint32_t fisica = 0) {
  const uint32_t c96 = kChar96 + id * 96;
  const uint32_t ncos = g.U8(c96 + 4), per = std::max<uint32_t>(1, g.U8(c96 + 5));
  const uint32_t lpc = std::max<uint32_t>(1, g.U8(c96 + 6));
  const uint32_t old_list = g.U32(c96 + 8), old_lips = g.U32(c96 + 12);
  if (!ncos || !old_list) return;
  const uint32_t want = std::max(ncos, costume + 1);
  // R7 slots: la lista nueva conserva el relleno de ApplyCharacter (kPadCostumes = 8 trajes, repitiendo el 1.o):
  // una casilla nueva lee el traje guardado de su anfitrion, que puede pasar de los reales (fallo de la 1.4.1).
  const uint32_t cap = std::max<uint32_t>(want, 8);
  uint32_t list = old_list, lips = old_lips;
  if (want > ncos) {
    list = g.Alloc(cap * per * 12);
    lips = g.Alloc(cap * lpc * 8);
    if (!list || !lips) return;
    g.Copy(list, old_list, ncos * per * 12);
    if (old_lips) g.Copy(lips, old_lips, ncos * lpc * 8);
    for (uint32_t c = ncos; c < cap; ++c) {
      for (uint32_t k = 0; k < per; ++k) {   // traje 1 del personaje, sin cache
        g.Copy(list + 12 * (c * per + k), old_list + 12 * k, 8);
      }
      for (uint32_t k = 0; k < lpc && old_lips; ++k) g.W32(lips + 8 * (c * lpc + k), g.U32(old_lips + 8 * k));
    }
    g.W32(c96 + 8, list);
    g.W32(c96 + 12, lips);
    g.W8(c96 + 4, uint8_t(want));
  }
  const uint32_t e = list + 12 * (costume * per + std::min(model_idx, per - 1));
  g.W32(e, fid);
  g.W32(e + 4, fisica);   // la del modelo original no vale para otro: 0, o la de fisica_modelo
  g.W32(e + 8, 0);
}

void ApplyExtraCostume(Guest& g, const toml::table& t, const std::string& mod, uint32_t id) {
  const auto fids = Ints(t["traje_formas"]);
  const uint32_t c96 = kChar96 + id * 96;
  const uint32_t c372 = kChar372 + id * 372;
  const uint32_t costume = g.U8(c96 + 4);
  if (fids.empty() || !costume) return;
  uint32_t nforms = g.U32(c372 + 0xD0);
  if (nforms == 0 || nforms > 8) nforms = std::max<uint32_t>(1, g.U8(c96 + 7));
  std::vector<uint32_t> done;   // (id << 8 | modelo) ya escritos en este traje
  const uint32_t comun = FisicaDeTraje(g, t, mod);
  const auto por_forma = Ints(t["fisica_formas"]);
  for (uint32_t f = 0; f < nforms; ++f) {
    const uint32_t e = c372 + 212 + 20 * f;
    uint32_t fid_id = (g.U8(e + 2) << 8) | g.U8(e + 3);
    // +4 es el indice en char96.formas[] (no el modelo): el modelo dentro del traje es el
    // byte +2 de esa entrada (Gohan adulto: formas [0,1,2,3] -> modelos [0,1,1,2]; el SSJ2
    // usa el modelo del SSJ y solo cambia el aura).
    const uint32_t fi = std::min<uint32_t>((g.U8(e + 4) << 8) | g.U8(e + 5), 7);
    if (fid_id >= 105 || !g.U32(kChar96 + fid_id * 96 + 8)) fid_id = id;
    const uint32_t mi = g.U8(kChar96 + fid_id * 96 + 16 + 8 * fi + 2);
    const uint32_t fid = uint32_t(fids[std::min<size_t>(f, fids.size() - 1)]);
    // Forma con el modelo de OTRO personaje (Super Bu: 4-7 son Piccolo, Gotenks, Gohan y Bu fantasma): si ese ya
    // tiene un traje con este numero, es suyo y no se pisa (antes se sobrescribia con el modelo de este traje y
    // dependia del orden de las carpetas); si no lo tiene, se le anade como siempre.
    if (fid_id != id && costume < g.U8(kChar96 + fid_id * 96 + 4)) {
      REXLOG_INFO("dbz3 roster [{}]: traje {} de id {}: forma {} usa el modelo de id {}, que ya tiene su traje {} "
                  "(no se toca)", mod, costume + 1, id, f, fid_id, costume + 1);
      continue;
    }
    if (mi == 0xFF || std::find(done.begin(), done.end(), (fid_id << 8) | mi) != done.end()) {
      REXLOG_INFO("dbz3 roster [{}]: traje {} de id {}: forma {} comparte el modelo {} (se ignora {})",
                  mod, costume + 1, id, f, mi, fid);
      continue;
    }
    done.push_back((fid_id << 8) | mi);
    const uint32_t fisica = f >= por_forma.size() || por_forma[f] < 0 ? comun
                            : uint32_t(por_forma[f]) == fid           ? FisicaNativa(g, fid)
                                                                      : FisicaDeTraje(g, t, mod, por_forma[f]);
    AppendCostume(g, fid_id, costume, mi, fid, fisica);
    REXLOG_INFO("dbz3 roster [{}]: traje {} de id {}: forma {} -> id {} modelo {} = {}", mod,
                costume + 1, id, f, fid_id, mi, fid);
  }
  CargarVariantesOjos(id, t, int(costume));
  g_extra_costumes[id].fetch_add(1);
  // Cara propia del traje extra (opcional; roster.toml `traje_cara` = fid de su hoja _HUD.amt, de hud.png / hud_N.png en
  // la carpeta del traje). Fila de la tabla de caras para el bit de ESTE traje con el indice de ficha/retrato de la fila
  // nativa del ID. Si una fila nativa ya cubre ese bit (su mascara suele ser 0xFF...), se le quita SOLO ese bit: es un
  // numero de traje nuevo que ningun traje nativo usa, y asi la fila nativa no gana a la nuestra (se busca la 1.a).
  uint32_t cara_fid = 0, cara_index = 0;
  bool cara_ok = false;
  if (const int64_t cara = Int(t["traje_cara"], -1); cara >= 0 && cara <= 0xFFFF && costume < 32) {
    const uint32_t bit = 1u << (costume & 31);
    for (uint32_t row = kSkillTable; row < kSkillTable + 16 * 256; row += 16) {
      const uint32_t rid = g.U32(row);
      if (rid == 0xFFFFFFFFu) break;
      if (rid != id) continue;
      if (!cara_ok) {
        cara_ok = true;
        cara_index = g.U32(row + 12);
      }
      const uint32_t mascara = g.U32(row + 4);
      if (mascara & bit) g.W32(row + 4, mascara & ~bit);
    }
    if (!cara_ok) {   // personaje anadido por roster.toml: su fila vive en g_skill_entries, no en la tabla nativa
      for (const auto& e : g_skill_entries)
        if (e.id == id) {
          cara_ok = true;
          cara_index = uint32_t(e.index);
          break;
        }
    }
    if (cara_ok) cara_fid = uint32_t(cara);
  }
  {
    std::lock_guard<std::mutex> lk(g_trajes_mu);
    g_trajes_nombre[id][int(costume)] = t["traje_nombre"].value_or(std::string());
    if (const auto p = t["traje_premio"].value<std::string>()) g_trajes_premio[id][int(costume)] = *p;
    if (cara_ok) {
      const uint32_t bit = 1u << (costume & 31);
      g_caras_traje.erase(std::remove_if(g_caras_traje.begin(), g_caras_traje.end(),
                                         [&](const CaraTraje& c) { return c.id == id && c.mask == bit; }),
                          g_caras_traje.end());
      g_caras_traje.push_back({id, bit, cara_fid, cara_index});
      REXLOG_INFO("dbz3 roster [{}]: traje {} de id {}: cara propia {} para el bit {} (ficha/retrato {})", mod,
                  costume + 1, id, cara_fid, costume, cara_index);
    }
  }
  // aplicar_estudios (entrega 15): AddExtraCostumes solo cuenta id < 44 (tabla nativa por casilla); la rueda de una
  // casilla nueva (44-63) usa CostumeCountOf, que fijaba ApplyCharacter sin este traje: se le suma aqui.
  if (id >= 44 && id < 64 && g_costume_count[id].load() > 0) {
    g_costume_count[id].store(int(g.U8(c96 + 4)));
    REXLOG_INFO("dbz3 roster [{}]: casilla nueva id {}: la rueda cuenta {} trajes", mod, id, g.U8(c96 + 4));
  }
}

// SLOTS_PJ-12a: cada ApplyCharacter de un ID de guest reserva listas y registros nuevos; los del apply
// anterior de ese mismo ID ya no los mira nadie (RestoreDynamicBase devuelve los punteros base antes de
// volver a aplicarlo), asi que se liberan aqui en vez de dejarlos en el heap (fuga de ~171 MB/1000 cambios
// de pagina medidos el 12/11). Apagado con dbz3_roster_sin_fugas=false: igual que antes.
namespace {
struct ApplyAllocScope {
  ApplyAllocScope(int64_t id, bool on) : id_(id), on_(on) {
    if (t_apply_allocs) {   // anidado (el traje de un personaje de pagina): sigue el apply de fuera
      nested_ = true;
      return;
    }
    // solo las plazas prestadas a paginas: los IDs nativos se aplican una vez al arrancar y no se reaplican
    if (!on_ || id_ < 0 || id_ >= kIds || !g_logical_ids.LogicalForGuest(uint32_t(id_))) return;
    t_apply_allocs = &new_;
  }
  ~ApplyAllocScope() {
    if (nested_ || t_apply_allocs != &new_) return;
    t_apply_allocs = nullptr;
    if (!on_ || new_.empty()) return;
    // NO se libera aqui: un mismo ID se aplica varias veces seguidas (personaje y sus trajes) y el
    // segundo apply lee de los punteros del primero. Se libera todo al empezar la pagina siguiente,
    // cuando RestoreDynamicBase ya devolvio los punteros base (SLOTS_PJ-12a).
    std::lock_guard<std::mutex> lk(g_apply_mu);
    auto& v = g_apply_allocs[uint32_t(id_)];
    v.insert(v.end(), new_.begin(), new_.end());
  }
  int64_t id_;
  bool on_;
  bool nested_ = false;
  std::vector<uint32_t> new_;
};
}  // namespace

VirtualCell ReadCell(Guest& g, const toml::table& t, uint32_t id, int64_t donor) {
  VirtualCell vc;
  vc.id = id;
  int64_t alias = Int(t["anfitrion"], -1);
  if (alias < 0 && donor >= 0 && donor < 44) alias = g.U16(kIdToSlot + uint32_t(donor) * 2);
  vc.alias = (alias >= 0 && alias < 38) ? uint32_t(alias) : 0;
  const int64_t after = Int(t["tras_casilla"], -1);
  vc.after = (after >= 0 && after < 38) ? uint32_t(after) : vc.alias;
  auto rect = [&](const char* key, int32_t (&out)[5]) {
    const auto v = Ints(t[key]);
    if (v.size() == 5) for (int k = 0; k < 5; ++k) out[k] = int32_t(v[k]);
  };
  rect("icono", vc.icon);
  rect("rotulo", vc.name);
  rect("torneo_icono", vc.tor_icon);
  rect("torneo_rotulo", vc.tor_name);
  const auto por = Ints(t["retrato"]);
  if (!por.empty()) {
    vc.portrait[0] = uint32_t(por[0]);
    vc.portrait[1] = uint32_t(por.size() > 1 ? por[1] : por[0]);
  }
  return vc;
}

void CatalogCell(const toml::table& t, const std::string& mod, const VirtualCell& cell, int page) {
  const auto per = std::max<int64_t>(1, Int(t["modelos_por_traje"], 1));
  const auto n = t["modelos"].as_array();
  const int suits = n ? std::max(1, int(n->size() / size_t(per))) : 1;
  g_wheel_extras.push_back({int(cell.id), int(Int(t["donante"], -1)), page, suits,
                            t["nombre_rueda"].value_or(t["nombre"].value_or(std::to_string(cell.id))),
                            t["origen"].value_or(std::string{}), t["mod_rueda"].value_or(std::string(mod)), cell});
}

// El sprite guarda la textura en +24 como s16 (lha en 820ADBC8 / EU 820ADB58).
// Prestar un numero por plaza fisica y uso; el indice largo solo vive en host.
// Cero = plaza libre. Codificar también las texturas residentes (incluida la 0):
// el sprite anterior puede seguir dibujándose durante la transición disco -> banco.
std::array<std::atomic<uint32_t>, kWheelSpriteCount> g_sprite_keys{};
void ClearWheelSprites(uint32_t id) {
  if (id < 64)
    for (uint32_t k = 0; k < 5; ++k) g_sprite_keys[id * 5 + k].store(0);
}
int32_t BindWheelSprite(uint32_t id, uint32_t kind, int32_t key) {
  if (id >= 64 || kind >= 5 || !WideWheel()) return key;
  const uint32_t i = id * 5 + kind;
  g_sprite_keys[i].store(key < 0 ? 0u : uint32_t(key) + 1u);
  return key >= kWheelDisk ? int32_t(kWheelSprite + i) : key;
}

// Primer campo con un fid fuera de las 8192 entradas de la rueda estrecha (nullptr = todo cabe).
const char* CampoQueNoCabe(const toml::table& t) {
  for (const char* key : {"modelos", "bocas", "retrato", "anm", "hud_cara", "traje_formas", "traje_cara", "cam"}) {
    auto vals = Ints(t[key]);
    if (auto one = t[key].value<int64_t>()) vals.push_back(*one);
    for (auto v : vals)
      if (!FidFits(v, false, std::string_view(key) == "retrato")) return key;
  }
  return nullptr;
}

std::map<uint16_t, uint16_t> g_capsulas_gemelas;   // capsulas_gemelas = [otra, la que pide el arbol de golpes, ...]

void AnotarOculto(const toml::table& t, int64_t id, int64_t donante) {
  const auto modelos = Ints(t["modelos"]), bocas = Ints(t["bocas"]), anm = Ints(t["anm"]);
  const std::string nombre = t["nombre"].value_or(std::string());
  if (t["celda"].value_or(false) || nombre.empty() || modelos.empty() || bocas.empty()) return;
  Oculto o{int(id), int(donante), uint32_t(modelos[0]), uint32_t(bocas[0]), uint32_t(std::max<int64_t>(0, Int(t["cam"], 0))), {}};
  for (size_t f = 0; f < anm.size() && f < o.anm.size(); ++f) o.anm[f] = uint32_t(std::max<int64_t>(0, anm[f]));
  g_ocultos.try_emplace(nombre, o);   // al prestarle plaza se repite con la prestada: vale el primero
}

bool HasFixedCell(int64_t id) {
  return std::any_of(g_cells.begin(), g_cells.end(), [id](const auto& cell) { return cell.id == uint32_t(id); });
}

void ApplyCharacter(Guest& g, const toml::table& t, const std::string& mod) {
  const int64_t id = Int(t["id"], -1);
  const int64_t donor = Int(t["donante"], -1);
  // OC5 19/12: sin dbz3_rueda_sin_topes cada particion reserva solo 8192 entradas (sub_82083618): un recurso con fid
  // mayor se carga en un banco invalido y cierra el juego al llegar a la casilla. Se omite el personaje entero, con aviso.
  // Desde el 25/12 el arranque la enciende solo si algun recurso no cabe; esto queda como red de seguridad.
  if (!WideWheel()) {
    if (const char* key = CampoQueNoCabe(t)) {
      REXLOG_WARN("dbz3 roster [{}]: id {}: '{}' fuera de las {} entradas por particion sin dbz3_rueda_sin_topes: "
                  "personaje omitido", mod, id, key, kNarrowEntries);
      return;
    }
  }
  // Validar tambien antes del registro logico: una plaza rechazada no debe aparecer en el catalogo.
  // Entradas de data_cmn ANADIDAS (indice >= 3990): solo las sirve el runtime con el
  // parche AfsVirtualSize (publica la cvar dbz3_afs_append). Con otro runtime el
  // guest pediria entradas inexistentes: mejor no aplicar el personaje.
  if (!rex::cvar::Query<bool>("dbz3_afs_append")) {
    for (const char* key : {"modelos", "bocas", "retrato", "anm", "hud_cara", "traje_formas", "traje_cara", "cam"}) {
      auto vals = Ints(t[key]);
      if (auto one = t[key].value<int64_t>()) vals.push_back(*one);
      for (auto v : vals) {
        if (v >= kDataCmnEntries) {
          REXLOG_WARN("dbz3 roster [{}]: id {} usa entradas nuevas de data_cmn ({}) y este "
                      "rexruntime no las admite (falta dbz3_afs_append): personaje omitido",
                      mod, id, v);
          return;
        }
      }
    }
  }
  static const bool sin_fugas = rex::cvar::Query<bool>("dbz3_roster_sin_fugas");
  ApplyAllocScope allocs(id, sin_fugas);
  if (id >= dbz3::ids::kFirstLogicalId) {
    if (id > INT32_MAX) {
      REXLOG_WARN("dbz3 roster [{}]: id logico {} fuera de la API de seleccion", mod, id);
      return;
    }
    if (t["traje_formas"].as_array()) {   // traje extra de un personaje de pagina: se aplica con el, en su plaza
      g_pending_dynamic_costumes[uint32_t(id)].push_back(t);
      return;
    }
    if (!REXCVAR_GET(dbz3_dynamic_roster)) {
      REXLOG_WARN("dbz3 roster [{}]: id logico {} rechazado: activa dbz3_dynamic_roster para registrarlo", mod, id);
      return;
    }
    if (donor >= 0 && (!ValidId(donor) || g.U32(kChar372 + uint32_t(donor) * 372) == 0)) {
      REXLOG_WARN("dbz3 roster [{}]: donante {} no valido para id logico {}", mod, donor, id);
      return;
    }
    if (donor < 0 && Floats(t["select"]).size() != 14 && !t["traje_formas"].as_array()) {
      REXLOG_WARN("dbz3 roster [{}]: id logico {} sin donante ni encuadre: omitido", mod, id);
      return;
    }
    const std::string name = t["nombre"].value_or(std::string("id_") + std::to_string(id));
    const std::string key = mod + ":" + name + "#" + std::to_string(id);
    const int64_t forms = Int(t["formas"], std::max<int64_t>(1, int64_t(Ints(t["anm"]).size())));
    if (forms < 1 || forms > dbz3::ids::kMaxLogicalForms ||
        !g_logical_ids.Register(uint32_t(id), key, mod, uint32_t(forms))) {
      REXLOG_WARN("dbz3 roster [{}]: id logico {} duplicado o registro invalido", mod, id);
      return;
    }
    // La fila del donante debe sobrevivir a todas las recargas, incluso si es una plaza prestable.
    const auto& candidates = dbz3::ids::kProxyCandidates;
    if (std::find(candidates.begin(), candidates.end(), donor) != candidates.end())
      g_logical_ids.ReserveGuestId(uint32_t(donor));
    g_pending_index.emplace(uint32_t(id), g_pending_dynamic_characters.size());
    g_pending_dynamic_characters.push_back({uint32_t(id), mod, t});
    AnotarOculto(t, id, donor);
    REXLOG_INFO("dbz3 roster [{}]: id logico {} ({}) registrado para proxy guest", mod, id, key);
    return;
  }
  if (!ValidId(id)) {
    REXLOG_WARN("dbz3 roster [{}]: id invalido ({})", mod, id);
    return;
  }
  if (donor >= 0 && (!ValidId(donor) || donor == id || g.U32(kChar372 + uint32_t(donor) * 372) == 0)) {
    REXLOG_WARN("dbz3 roster [{}]: donante {} no valido para id {}", mod, donor, id);
    return;
  }
  if (id >= kSelectPosIds && donor < 0 && Floats(t["select"]).size() != 14 &&
      !t["traje_formas"].as_array()) {
    REXLOG_WARN("dbz3 roster [{}]: id {} sin donante ni encuadre: omitido", mod, id);
    return;
  }
  if (t["traje_formas"].as_array()) {
    ApplyExtraCostume(g, t, mod, uint32_t(id));
    return;
  }
  const uint32_t c96 = kChar96 + uint32_t(id) * 96;
  const uint32_t c372 = kChar372 + uint32_t(id) * 372;
  // Una segunda alta visible no puede sobrescribir la ficha de la primera.
  // Los trajes y parches sin celda conservan su tratamiento anterior.
  if (t["celda"].value_or(false) && !g_logical_ids.LogicalForGuest(uint32_t(id)) && HasFixedCell(id)) {
    REXLOG_WARN("dbz3 roster [{}]: casilla fija {} duplicada, se conserva la primera", mod, id);
    return;
  }
  g_fusion_cap[id] = Int(t["capsula_fusion"], 0);
  g_ficha_nativa[id] = int(Int(t["ficha_nativa"], 0));
  g_forma_nativa[id] = int(Int(t["forma_inicial"], 0));
  g_obj_cel[id] = t["obj_cel"].value_or(false);
  g_roster_nombre[id] = t["nombre"].value_or(std::string());
  // El mismo camino para plazas fijas y altas temporales. Los trajes regresan
  // antes de este punto. Nunca usar logical_id ni el nombre traducido en disco.
  const auto paquete_z=t["mod_rueda"].value_or(std::string(mod));
  const auto actor_z=t["ficha_z"].value_or(g_roster_nombre[id]);
  g_identidad_z[id]=paquete_z.empty() || actor_z.empty() ? std::string{} :
      "mod/"+std::to_string(paquete_z.size())+"/"+paquete_z+"/"+actor_z;
  AnotarOculto(t, id, donor);
  const auto models = Ints(t["modelos"]);
  auto lips = Ints(t["bocas"]);
  const auto anm = Ints(t["anm"]);
  const auto lang = Ints(t["idioma"]);

  // 1) registro de combate: copia del donante + moveset/camara/idioma propios
  if (donor >= 0) {
    g.Copy(c372, kChar372 + uint32_t(donor) * 372, 372);
    g.Copy(kFxTabla + uint32_t(id) * 12, kFxTabla + uint32_t(donor) * 12, 12);
    // +212 + 20*forma: entradas por forma; +214 = ID cuyo modelo se carga en combate
    for (uint32_t f = 0; f < 8; ++f) {
      const uint32_t e = c372 + 214 + 20 * f;
      if (((g.U8(e) << 8) | g.U8(e + 1)) == uint32_t(donor)) g.W16(e, uint16_t(id));
    }
  }
  if (!anm.empty()) {
    for (uint32_t f = 0; f < 8; ++f) {
      g.W32(c372 + 4 * f, f < anm.size() ? uint32_t(anm[f]) : 0xFFFFFFFFu);
    }
  }
  if (auto cam = Int(t["cam"], -1); cam >= 0) g.W32(c372 + 0x20, uint32_t(cam));
  if (lang.size() >= 1) g.W32(c372 + 0x24, uint32_t(lang[0]));
  if (lang.size() >= 2) g.W32(c372 + 0x28, uint32_t(lang[1]));

  // 2) tablas por ID (donante salvo que se declare)
  // Un -1 del donante significa "sin recurso" (IDs recortados: Guldo, Zarbon...), no un fid:
  // no se copia (antes se copiaba 0xFFFFFFFF y podia pisar el valor de otro mod del mismo ID).
  auto per_id32 = [&](uint32_t table, const char* key) {
    int64_t v = Int(t[key], -1);
    if (v < 0 && donor >= 0) {
      const uint32_t dv = g.U32(table + uint32_t(donor) * 4);
      if (dv == 0xFFFFFFFFu) {
        REXLOG_WARN("dbz3 roster [{}]: id {}: {} del donante ({}) vacio: sin recurso", mod, id, key, donor);
      } else {
        v = int64_t(dv);
      }
    }
    if (v >= 0) g.W32(table + uint32_t(id) * 4, uint32_t(v));
  };
  per_id32(kAura, "aura");
  dbz3::sdbh::Registrar(uint32_t(id), t["escenas_heroes"].value_or(std::string{}));
  dbz3::tag::TeleTecnicaDe(uint32_t(id), t["tele_tecnica"].value_or(false));
  per_id32(kBsp, "tecnicas");
  // Tecnicas y guion propios de una forma (tecnicas_ext.inl); un proxy reutilizado pierde los del anterior
  {
    const auto tf = Ints(t["tecnicas_forma"]), cf = Ints(t["cam_forma"]);
    std::lock_guard<std::mutex> lk(g_form_files_mu);
    g_form_files.erase(int(id));
    if (!tf.empty() || !cf.empty()) {
      FormFiles& ff = g_form_files[int(id)];
      ff.tech.fill(-1);
      ff.cam.fill(-1);
      for (size_t f = 1; f < 8; ++f) {
        if (f < tf.size()) ff.tech[f] = int32_t(tf[f]);
        if (f < cf.size()) ff.cam[f] = int32_t(cf[f]);
      }
      REXLOG_INFO("dbz3 roster [{}]: id {}: tecnicas y guion por forma ({} y {} entradas)", mod, id, tf.size(), cf.size());
    }
    g_any_form_files.store(!g_form_files.empty());
  }
  // Tipo de aura por (ID, forma): 8 filas de 5 B en 0x82321A38 + 40*ID (medido 2026-10-18: Goku 02/03/04/05/06/07,
  // Gohan adulto 02/04/05/06; el juego solo dibuja aura con tipo 2..7, pista del mod Goku UI, studies 4/01). Los IDs
  // nuevos (44-63, 31) la tienen a cero: sin aura aunque el fid sea bueno. Se copia la del donante si la del ID esta vacia.
  // `aura_tipos = ID` (roster_build, de `aura_de = ID`): los tipos de ese personaje en vez de los del donante.
  if (const int64_t de = Int(t["aura_tipos"], donor); de >= 0 && de < 64) {
    constexpr uint32_t kAuraTipo = 0x82321A38;
    const uint32_t dst = kAuraTipo + 40 * uint32_t(id), src = kAuraTipo + 40 * uint32_t(de);
    bool vacia = true;
    for (uint32_t k = 0; k < 40 && vacia; ++k) vacia = g.U8(dst + k) == 0 || (k % 5 == 4 && g.U8(dst + k) == 0xFF);
    if (vacia && (g.U8(src) >= 2 || g.U8(src + 4) == 0xFF)) {   // HE6: el donante sin aura (androides) tambien: su FF = sin chispas
      for (uint32_t k = 0; k < 40; ++k) g.W8(dst + k, g.U8(src + k));
      REXLOG_INFO("dbz3 roster [{}]: id {}: tipos de aura por forma del ID {} ({:02X} {:02X} {:02X} {:02X})", mod, id,
                  de, g.U8(src), g.U8(src + 5), g.U8(src + 10), g.U8(src + 15));
    }
  }
  // aura de cada transformacion elegida en el Kit (aura_tipos_forma): fila de la forma k de Goku, -1 = sin aura,
  // -3 = nombre desconocido (no se toca). Va despues de la copia del donante: manda sobre ella.
  {
    constexpr uint32_t kAuraTipo = 0x82321A38;
    const auto tf = Ints(t["aura_tipos_forma"]);
    for (uint32_t f = 0; f < tf.size() && f < 8; ++f) {
      const uint32_t dst = kAuraTipo + 40 * uint32_t(id) + 5 * f;
      if (tf[f] == -1) {
        for (uint32_t k = 0; k < 5; ++k) g.W8(dst + k, k == 4 ? 0xFF : 0);   // HE6: byte 4 a 0 dibujaba chispas
      } else if (tf[f] >= 0 && (tf[f] & 15) < 6 && tf[f] < 32) {   // +16 = el mismo tipo sin rayos (byte 4 a FF)
        for (uint32_t k = 0; k < 5; ++k)
          g.W8(dst + k, k == 4 && tf[f] >= 16 ? 0xFF : g.U8(kAuraTipo + 5 * uint32_t(tf[f] & 15) + k));
      }
    }
    if (!tf.empty()) REXLOG_INFO("dbz3 roster [{}]: id {}: aura de cada forma elegida ({} formas)", mod, id, tf.size());
  }
  // Diagnostico (v1.5.x): fid de aura y de tecnicas con el que queda el ID (RUNBOOK 11/12).
  REXLOG_INFO("dbz3 roster [{}]: id {}: aura fid {} tecnicas fid {}", mod, id,
              g.U32(kAura + uint32_t(id) * 4), g.U32(kBsp + uint32_t(id) * 4));
  // voces de combate: propias, las de otro ID o las del donante (sin esto, mudo)
  {
    const auto own = Ints(t["voces"]);
    const int64_t from = Int(t["voces_de"], own.empty() ? donor : -1);
    if (!own.empty()) {
      const uint32_t n = uint32_t(std::min<size_t>(own.size(), 64));
      if (const uint32_t blk = g.Alloc(4 * n)) {
        for (uint32_t k = 0; k < n; ++k) g.W32(blk + 4 * k, uint32_t(int32_t(own[k])));
        g.W32(kVoicePtr + uint32_t(id) * 4, blk);
        g.W32(kVoiceCount + uint32_t(id) * 4, n);
      }
    } else if (from >= 0 && from < 105 && g.U32(kVoicePtr + uint32_t(from) * 4)) {
      g.W32(kVoicePtr + uint32_t(id) * 4, g.U32(kVoicePtr + uint32_t(from) * 4));
      g.W32(kVoiceCount + uint32_t(id) * 4, g.U32(kVoiceCount + uint32_t(from) * 4));
    }
  }
  const auto hud = Ints(t["hud"]);
  if (id >= 44) {
    if (hud.size() == 2) {
      g_hud_fid[uint32_t(id)] = int32_t((hud[0] & 0xFF) << 8 | (hud[1] & 0xFF));
    } else if (donor >= 0 && donor < 44) {
      g_hud_fid[uint32_t(id)] = int16_t((g.U8(kHudFace + uint32_t(donor) * 2) << 8) | g.U8(kHudFace + uint32_t(donor) * 2 + 1));
    }
  } else if (hud.size() == 2) {
    g.W8(kHudFace + uint32_t(id) * 2, uint8_t(hud[0]));
    g.W8(kHudFace + uint32_t(id) * 2 + 1, uint8_t(hud[1]));
  } else if (donor >= 0) {
    g.Copy(kHudFace + uint32_t(id) * 2, kHudFace + uint32_t(donor) * 2, 2);
  }
  const auto sel = Floats(t["select"]);
  std::array<uint32_t, 14> pos{};
  bool have_pos = false;
  if (sel.size() == 14) {
    for (uint32_t k = 0; k < 14; ++k) {
      const bool rot = (k % 7) >= 4;
      pos[k] = rot ? uint32_t(int64_t(sel[k])) : FloatBits(sel[k]);
    }
    have_pos = true;
  } else if (donor >= 0) {
    for (uint32_t k = 0; k < 14; ++k) pos[k] = g.U32(kSelectPos + uint32_t(donor) * 56 + 4 * k);
    have_pos = true;
  }
  if (have_pos) {
    if (id < kSelectPosIds) {
      for (uint32_t k = 0; k < 14; ++k) g.W32(kSelectPos + uint32_t(id) * 56 + 4 * k, pos[k]);
    } else {
      g_selpos[uint32_t(id)] = pos;   // fuera de la tabla: lo pone el hook de sub_8217FF20
    }
  }
  // nombre interno: los IDs 44-63 no tienen registro (char96 +0 = 0)
  const bool logical_proxy = g_logical_ids.LogicalForGuest(uint32_t(id)).has_value();
  if (!g.U32(c96) || logical_proxy) {
    if (const uint32_t rec = g.Alloc(32)) {
      std::string nm = t["nombre"].value_or(std::string("NEW ") + std::to_string(id));
      const uint32_t drec = donor >= 0 ? g.U32(kChar96 + uint32_t(donor) * 96) : 0;
      if (drec) g.Copy(rec, drec, 32);
      std::memset(g.P(rec), 0, 29);
      std::memcpy(g.P(rec), nm.data(), std::min<size_t>(nm.size(), 28));
      g.W8(rec + 29, uint8_t(id));
      g.W32(c96, rec);
    }
  }

  // 3) modelos / bocas / formas (registro de 96 B)
  if (!models.empty()) {
    const uint32_t per = uint32_t(std::max<int64_t>(1, Int(t["modelos_por_traje"],
                                                            g.U8(c96 + 5) ? g.U8(c96 + 5) : 1)));
    const uint32_t n = uint32_t(models.size());
    if (lips.empty() && donor >= 0) {
      const uint32_t dl = g.U32(kChar96 + uint32_t(donor) * 96 + 12);
      lips.assign(std::max<uint32_t>(1, n / per), int64_t(g.U32(dl)));
    }
    // Listas nuevas siempre (las de la imagen estan pegadas unas a otras: la de
    // bocas tiene trajes x bocas-por-traje entradas, no una por modelo, y escribir
    // en sitio pisaba la lista del ID siguiente).
    const uint32_t nl = std::max<uint32_t>(1, uint32_t(lips.size()));
    // v1.4.1: las listas se rellenan hasta kPadCostumes trajes repitiendo el primero. Una
    // casilla nueva usa los datos guardados de su anfitrion (ultimo traje elegido) y el
    // numero de trajes del anfitrion al cambiar de traje: Janemba (1 traje, anfitrion
    // Krillin) pedia el traje 2/3 y el juego leia fuera de la lista -> puntero nulo y
    // cierre en el select (sub_8208DDF0 desde 0x82134A98, log de un usuario 2026-10-05).
    constexpr uint32_t kPadCostumes = 8;
    const uint32_t costumes = std::max<uint32_t>(1, n / per);
    const uint32_t padded_models = std::max(n, kPadCostumes * per);
    const uint32_t padded_lips = std::max(nl, kPadCostumes);
    const uint32_t list = g.Alloc(padded_models * 12);
    const uint32_t lips_list = g.Alloc(padded_lips * 8);
    if (!list || !lips_list) {
      REXLOG_ERROR("dbz3 roster [{}]: sin memoria para {} modelos", mod, n);
      return;
    }
    // fisica = ID: cadenas de fisica (pelo, colas del cinturon) de los modelos de ese
    // personaje, mismo traje/modelo (o el ultimo que tenga). Se buscan por nombre de hueso
    // raiz (sufijo: "LOBI1" vale para GHF_LOBI1) y el juego salta las que no encuentra.
    const int64_t phys_id = Int(t["fisica"], -1);
    const uint32_t p96 = kChar96 + uint32_t(std::max<int64_t>(0, phys_id)) * 96;
    const uint32_t plist = (phys_id >= 0 && phys_id < 105 && phys_id != id) ? g.U32(p96 + 8) : 0;
    const uint32_t pcos = plist ? g.U8(p96 + 4) : 0, pper = std::max<uint32_t>(1, g.U8(p96 + 5));
    const uint32_t fisica_de = uint32_t(std::clamp<int64_t>(Int(t["fisica_traje"], 0), 0, 7));
    const bool cola = t["cola_cinturon"].value_or(false);
    // fisica_modelo (con fisica_talla, capa_largos, capa_choques): como en los trajes, copia ajustada a este cuerpo.
    // Con `fisica` a secas la capa trae los largos y los choques del dueño: a un niño le sobra tela y le sale en horizontal.
    uint32_t fisica_propia = FisicaDeTraje(g, t, mod);
    if (!fisica_propia && t["mod_rueda"].value_or(std::string{}) == "imp_iw_super17") {
      const auto datos = Floats(t["iw_cadenas_17"]);
      if (datos.size() == 8 * 20) {
        constexpr const char* hueso[] = {"BHAIR1","BHAIR3","BSCARF2","FSCARF2","THAIRL2","THAIRR2","UHAIRL2","UHAIRR2"};
        constexpr uint32_t tipo[] = {0,16,16,16,24,24,0,0};
        const uint32_t cab = g.Alloc(48 + 8 * 384);
        if (cab) {
          for (uint32_t j = 0; j < 48 + 8 * 384; j += 4) g.W32(cab + j, 0);
          for (uint32_t i = 0; i < 8; ++i) {
            const uint32_t c = cab + 48 + i * 384;
            g.W32(cab + 4 + 4 * i, c);
            for (size_t j = 0; hueso[i][j]; ++j) g.W8(c + uint32_t(j), uint8_t(hueso[i][j]));
            g.W32(c + 24, tipo[i]);
            if (i < 2 || i >= 6) {
              g.W32(c + 28, 1);
              g.W32(c + 112, 0x43484553);
              g.W8(c + 116, 'T');
            }
            for (uint32_t j : {88u,92u,376u,380u}) g.W32(c + j, FloatBits(1.0f));
            for (uint32_t j = 0; j < 20; ++j) {
              const uint32_t off = j < 12 ? 32 : j < 16 ? 48 : 64;
              g.W32(c + off + 4 * j, FloatBits(float(datos[20 * i + j])));
            }
          }
          g.W8(cab, 8);
          fisica_propia = cab;
          REXLOG_INFO("dbz3 roster: Super 17 IW, 8 cadenas de pelo y tela");
        }
      }
    }
    // El relleno de los trajes suele apuntar a la misma cabecera. Basta una copia por física.
    std::map<uint32_t, uint32_t> cinturon;
    g.W32(c96 + 8, list);
    g.W32(c96 + 12, lips_list);
    for (uint32_t k = 0; k < padded_models; ++k) {
      // trajes inexistentes = el traje 0 (misma forma)
      const uint32_t src = k < n ? k : (k % per) % n;
      g.W32(list + 12 * k, uint32_t(models[src]));  // +4 cadenas de fisica, +8 cache: 0
      if (pcos) {
        // fisica_traje = N: el modelo propio sale del traje N de ese personaje (Héroe con el traje 3 de Goku: colas del cinturón).
        const uint32_t pc = std::min((k < n ? k / per : 0u) + fisica_de, pcos - 1);   // relleno = traje 0
        const uint32_t pm = std::min(k % per, pper - 1);
        g.W32(list + 12 * k + 4, g.U32(plist + 12 * (pc * pper + pm) + 4));
      }
      if (fisica_propia) g.W32(list + 12 * k + 4, fisica_propia);
      if (cola) {
        const uint32_t fisica = g.U32(list + 12 * k + 4);
        const auto [it, nueva] = cinturon.try_emplace(fisica, fisica);
        if (nueva) {
          it->second = ColaDeCinturon(g, fisica);
          if (it->second != fisica)
            REXLOG_INFO("dbz3 roster: cadena de cintura LOBI1 aplicada");
        }
        g.W32(list + 12 * k + 4, it->second);
      }
    }
    for (uint32_t k = 0; k < padded_lips; ++k) {
      const uint32_t src = k < nl ? k : 0;
      g.W32(lips_list + 8 * k, src < lips.size() ? uint32_t(lips[src]) : 0xFFFFFFFFu);
    }
    g_costume_count[uint32_t(id) & 63].store(int(costumes));
    g.W8(c96 + 4, uint8_t(std::max<uint32_t>(1, n / per)));
    g.W8(c96 + 5, uint8_t(per));
    if (donor >= 0) {
      // formas y lista +80 del donante (el moveset es suyo). El u16 +0 de cada
      // forma es su identidad de movimientos (X+2972), NO el ID del modelo:
      // sub_820F7588 la compara con CCM+20 para permitir especiales. Cambiarla
      // por el clon rompe E+direccion (tambien en base con formas_donante).
      // El modelo propio ya se resuelve por char372.formas +2/+4.
      const uint32_t d96 = kChar96 + uint32_t(donor) * 96;
      g.W8(c96 + 6, g.U8(d96 + 6));
      g.W8(c96 + 7, g.U8(d96 + 7));
      g.Copy(c96 + 16, d96 + 16, 80);
      // formas_donante = [0, 2, 4, 5]: formas de combate del donante que se quedan, en ese
      // orden (Goku GT de Infinite World: normal, SSJ, SSJ3, SSJ4; sin Kaioken ni SSJ2).
      // Cada una pasa a ser del ID propio (la del SSJ4 de Goku era del ID 91: cargaba su
      // modelo) con su entrada de char96.formas (aura...) en el mismo indice.
      // formas_de = [ID, forma, ID, forma...]: cada forma del registro de combate de OTRO
      // personaje (Tag Team: forma k = miembro k en su forma normal). Igual que formas_donante.
      std::vector<int64_t> fsrc;
      const auto fde = Ints(t["formas_de"]);
      const auto fdon = Ints(t["formas_donante"]);
      if (fde.size() >= 4) {
        fsrc = fde;
      } else {
        for (auto f : fdon) { fsrc.push_back(donor); fsrc.push_back(f); }
      }
      if (!fsrc.empty()) {
        const uint32_t nf = uint32_t(std::min<size_t>(fsrc.size() / 2, 8));
        std::array<std::array<uint8_t, 20>, 8> recs{};
        std::array<std::array<uint8_t, 8>, 8> fms{};
        for (uint32_t f = 0; f < nf; ++f) {
          const int64_t src_id = fsrc[2 * f] >= 0 && fsrc[2 * f] < 105 ? fsrc[2 * f] : donor;
          const uint32_t d372 = kChar372 + uint32_t(src_id) * 372;
          const uint32_t dn = std::clamp<uint32_t>(g.U32(d372 + 0xD0), 1, 8);
          const uint32_t s = uint32_t(std::clamp<int64_t>(fsrc[2 * f + 1], 0, dn - 1));
          for (uint32_t b = 0; b < 20; ++b) recs[f][b] = g.U8(d372 + 212 + 20 * s + b);
          uint32_t sid = (recs[f][2] << 8) | recs[f][3];
          const uint32_t si = std::min<uint32_t>((recs[f][4] << 8) | recs[f][5], 7);
          if (sid >= 105 || !g.U32(kChar96 + sid * 96 + 8)) sid = uint32_t(src_id);
          for (uint32_t b = 0; b < 8; ++b) fms[f][b] = g.U8(kChar96 + sid * 96 + 16 + 8 * si + b);
          // +6 = tipo: 6 (ultima) o 7 (especial) con otra forma detras cierran la subida nativa (sub_82119108). Pasa al
          // repetir la fila 0 de un donante sin transformaciones (Bardock 39, Broly 19...): ahi es una forma normal (1).
          if (fde.size() < 4 && f + 1 < nf && (recs[f][6] == 6 || recs[f][6] == 7)) recs[f][6] = 1;
        }
        for (uint32_t f = 0; f < nf; ++f) {
          recs[f][2] = uint8_t(id >> 8), recs[f][3] = uint8_t(id);
          recs[f][4] = 0, recs[f][5] = uint8_t(f);
          for (uint32_t b = 0; b < 20; ++b) g.W8(c372 + 212 + 20 * f + b, recs[f][b]);
          for (uint32_t b = 0; b < 8; ++b) g.W8(c96 + 16 + 8 * f + b, fms[f][b]);
        }
        g.W32(c372 + 0xD0, nf);
        g.W8(c96 + 7, uint8_t(nf));
        REXLOG_INFO("dbz3 roster [{}]: id {}: {} formas ({})", mod, id, nf,
                    fde.size() >= 4 ? "de varios personajes: equipo" : "del donante");
      }
    }
    // modelo de cada forma dentro del traje (char96 formas[f] +2; el aura va en +4/+5 y
    // sigue siendo la del donante: el SSJ2 conserva los rayos con su propio modelo).
    // modelo_forma = [0, 1, 2, 3]; sin la clave, el reparto del donante limitado a los
    // modelos del traje (con menos modelos que el donante leia los del traje siguiente).
    const auto mf = Ints(t["modelo_forma"]);
    for (uint32_t f = 0; f < 8; ++f) {
      const uint32_t e = c96 + 16 + 8 * f + 2;
      const uint32_t m = f < mf.size() ? uint32_t(std::max<int64_t>(0, mf[f])) : g.U8(e);
      if (m != 0xFF) g.W8(e, uint8_t(std::min(m, per - 1)));
    }
    // aura de cada forma: char96 formas[f] +4/+5 (s16 que lee sub_82136588 en combate y
    // sub_82136C58 en la vista previa: 0 = sin aura de forma, 3 = aura de transformacion,
    // 4 = la de SSJ2 con rayos). Sin la clave queda la del donante (copiada arriba).
    // Encargo 11: [H] pendiente de medir en el juego (RUNBOOK, tests 11-1/11-2).
    const auto af = Ints(t["aura_formas"]);
    for (uint32_t f = 0; f < af.size() && f < 8; ++f) {
      const int64_t v = std::clamp<int64_t>(af[f], 0, 5);
      g.W16(c96 + 16 + 8 * f + 4, uint16_t(v));
      REXLOG_INFO("dbz3 roster [{}]: id {}: forma {} aura tipo {}", mod, id, f, v);
    }
  }

  // 3a) formas: menos que el donante (p.ej. un port sin transformaciones)
  if (auto nf = Int(t["formas"], -1); nf >= 1 && nf <= 8) {
    g.W8(c96 + 7, uint8_t(nf));
    if (g.U32(c372 + 0xD0) > uint32_t(nf)) g.W32(c372 + 0xD0, uint32_t(nf));
  }
  // sub_82119108 recorre hasta ocho filas, SIN consultar +0xD0. Al reducir las
  // formas quedaban filas del donante detras: el clon de cuatro formas llegaba
  // a la 4 (fuera de su lista). El terminador es la siguiente fila vacia.
  // Super Bu declara una forma ordinaria, pero sus siete filas tipo 7 son
  // absorciones/victimas usadas por la definitiva, no formas sobrantes.
  const bool absorciones_nativas = donor == 35 && g.U8(c96 + 5) >= 8 && t["absorciones_nativas"].value_or(false);
  if (const uint32_t nf = g.U32(c372 + 0xD0); nf >= 1 && nf < 8 && !absorciones_nativas) {
    for (uint32_t f = nf; f < 8; ++f)
      for (uint32_t b = 0; b < 20; b += 4) g.W32(c372 + 212 + 20 * f + b, 0);
  }
  // ayudantes = [ID, forma, ID, forma...]: filas de tipo 8 detras de las formas, los que salen en la definitiva (Gohan en
  // la de Videl). ID -1 = modelo `forma` de su propio traje (Giru en la de Pan). Sin su fila el guion cargaba el ID 0, Goku.
  const auto ay = Ints(t["ayudantes"]);
  for (size_t k = 0; k + 1 < ay.size() && k < 14; k += 2) {
    const uint32_t f = std::max<uint32_t>(1, g.U32(c372 + 0xD0));
    if (f >= 8 || ay[k] >= 105) break;
    const bool propio = ay[k] < 0;
    const uint32_t fila = c372 + 212 + 20 * f, forma = propio ? f : uint32_t(std::clamp<int64_t>(ay[k + 1], 0, 7));
    g.Copy(fila, c372 + 212, 20);
    g.W16(fila, 0);
    g.W16(fila + 2, uint16_t(propio ? id : ay[k]));
    g.W16(fila + 4, uint16_t(forma));
    g.W8(fila + 6, 8);
    g.W8(fila + 7, 0);
    if (propio) {
      const uint32_t e = c96 + 16 + 8 * f;
      g.Copy(e, c96 + 16, 8);
      g.W8(e + 2, uint8_t(std::clamp<int64_t>(ay[k + 1], 0, std::max<int64_t>(1, g.U8(c96 + 5)) - 1)));
      g.W32(e + 4, 0);
    }
    g.W32(c372 + 0xD0, f + 1);
    REXLOG_INFO("dbz3 roster [{}]: id {}: ayudante de la definitiva en la fila {} (id {}, forma {})", mod, id, f,
                propio ? int64_t(id) : ay[k], forma);
  }
  // 3b) capsulas: lista por defecto, la de cada forma y las heredadas del donante
  if (auto* arr = t["capsulas"].as_array()) {
    const auto caps = Ints(t["capsulas"]);
    const uint32_t n = uint32_t(std::min<size_t>(caps.size(), 7));
    g.W16(c96 + 80, uint16_t(n));
    for (uint32_t k = 0; k < 7; ++k) g.W16(c96 + 82 + 2 * k, k < n ? uint16_t(caps[k]) : 0);
    (void)arr;
  }
  {
    const auto fc = Ints(t["capsulas_forma"]);
    for (uint32_t f = 0; f < fc.size() && f < 8; ++f) g.W16(c372 + 212 + 20 * f, uint16_t(fc[f]));
    const auto fx = Ints(t["fx_tabla"]);   // fila propia (ports de IW); sin ella, la del donante
    if (fx.size() == 12) {
      for (uint32_t k = 0; k < 12; ++k) g.W8(kFxTabla + uint32_t(id) * 12 + k, uint8_t(fx[k]));
    }
    // nivel de ki (barras) al que tiende cada forma: +9 de su entrada (sub_82100760)
    const auto kb = Ints(t["ki_base"]);
    for (uint32_t f = 0; f < kb.size() && f < 8; ++f) {
      g.W8(c372 + 212 + 20 * f + 9, uint8_t(std::clamp<int64_t>(kb[f], 0, 7)));
    }
  }
  const auto gemelas = Ints(t["capsulas_gemelas"]);
  for (size_t k = 0; k + 1 < gemelas.size(); k += 2) g_capsulas_gemelas[uint16_t(gemelas[k])] = uint16_t(gemelas[k + 1]);
  for (auto cap : Ints(t["hereda"])) {
    if (cap > 0 && cap < 0x10000) g_cap_owner_add[uint32_t(cap)] |= uint64_t(1) << id;
  }
  // ficha de habilidades: la del donante (indice) o una propia (data_usi + capsulas)
  {
    SkillEntry se{uint32_t(id), int32_t(Int(t["hud_cara"], -1)), -1};
    if (auto fid = Int(t["habilidades"], -1); fid >= 0) {
      const auto at = Ints(t["habilidades_ataques"]);
      const auto tr = Ints(t["habilidades_transformaciones"]);
      const uint32_t rec = g.Alloc(16 + 2 * uint32_t(at.size() + tr.size()) + 4);
      if (rec) {
        const uint32_t pa = rec + 16, pt = pa + 2 * uint32_t(at.size());
        for (size_t k = 0; k < at.size(); ++k) g.W16(pa + 2 * uint32_t(k), uint16_t(at[k]));
        for (size_t k = 0; k < tr.size(); ++k) g.W16(pt + 2 * uint32_t(k), uint16_t(tr[k]));
        g.W32(rec, uint32_t(fid));
        g.W32(rec + 4, at.empty() ? 0 : pa);
        g.W32(rec + 8, tr.empty() ? 0 : pt);
        g.W8(rec + 12, uint8_t(at.size()));
        g.W8(rec + 13, uint8_t(tr.size()));
        se.index = kVirtualSkill + int32_t(g_skill_recs.size());
        g_skill_recs.push_back(rec);
      }
    } else {
      se.index = int32_t(Int(t["habilidades_indice"], -1));
    }
    if (se.index >= 0) g_skill_entries.push_back(se);
  }

  // 4) pruebas: reasignar una casilla existente
  if (auto slot = Int(t["casilla"], -1); slot >= 0 && slot < 38) {
    const uint32_t old_id = (g.U8(kSlotToId + uint32_t(slot) * 2) << 8) |
                            g.U8(kSlotToId + uint32_t(slot) * 2 + 1);
    for (uint32_t list : {kSlotToId, kSlotToIdB, kSlotToIdC}) {
      g.W16(list + uint32_t(slot) * 2, uint16_t(id));
    }
    // ValidId admite 64 IDs host; la tabla retail solo tiene 44.
    if (old_id < 44) g.W16(kIdToSlot + old_id * 2, 0xFFFF);
    if (id < 44) {
      g.W16(kIdToSlot + uint32_t(id) * 2, uint16_t(slot));
    } else {
      g_host_slot[uint32_t(id)] = uint32_t(slot);
    }
  }
  // 5b) sin celda (el Heroe, exclusivo de su modo): solo el anfitrion, para ID -> casilla (sub_82159A88) y los datos por casilla
  if (auto a = Int(t["anfitrion"], -1); a >= 0 && a < 38 && !(t["celda"].value<bool>().value_or(false))) g_host_slot[uint32_t(id)] = uint32_t(a);
  // 5) casilla NUEVA en la rueda del select (no sustituye a nadie)
  if (auto c = t["celda"].value<bool>(); c && *c) {
    if (int(g_cells.size()) >= kMaxVirtualCells) {
      REXLOG_WARN("dbz3 roster [{}]: maximo de {} casillas nuevas", mod, kMaxVirtualCells);
    } else {
      auto vc = ReadCell(g, t, uint32_t(id), donor);
      g_host_slot[uint32_t(id)] = vc.alias;
      if (!logical_proxy) CatalogCell(t, mod, vc, -1);
      vc.icon[0] = BindWheelSprite(vc.id, 0, vc.icon[0]);
      vc.name[0] = BindWheelSprite(vc.id, 1, vc.name[0]);
      vc.tor_icon[0] = BindWheelSprite(vc.id, 2, vc.tor_icon[0]);
      vc.tor_name[0] = BindWheelSprite(vc.id, 3, vc.tor_name[0]);
      g_cells.push_back(vc);
    }
  }
  g_unlock.fetch_or(uint64_t(1) << id);
  g_donor[id].store(int(donor));
  {
    const auto rect = RectanguloOjos(Ints(t["ojos"]));
    for (int k = 0; k < 5; ++k) g_ojos[id][k].store(rect[size_t(k)]);
  }
  CargarVariantesOjos(uint32_t(id), t);
  const auto team = Ints(t["equipo"]);
  g_team_size[id].store(int(team.size()));
  for (size_t k = 0; k < 5; ++k) {
    int member = k < team.size() ? int(team[k]) : -1;
    if (member >= int(dbz3::ids::kFirstLogicalId)) {
      const auto proxy = g_logical_ids.GuestForLogical(uint32_t(member));
      member = proxy ? int(*proxy) : -1;
    }
    g_team_member[id][k].store(member);
  }
  REXLOG_INFO("dbz3 roster [{}]: personaje id={} donante={} modelos={} anm={}", mod, id, donor,
              models.size(), anm.size());
}

void ReadCapsule(const toml::table& t, const std::string& mod) {
  const int64_t id = Int(t["id"], -1);
  const std::string hex = t["registro"].value_or(std::string());
  // H6 24/10: un "registro" con letras no hex hacia saltar std::stoul (excepcion sin capturar = cierre al cargar)
  if (id < 596 || id >= (WideWheel() ? CatalogueLimit() : 4096u) || hex.size() != 80 ||
      !std::all_of(hex.begin(), hex.end(), [](unsigned char c) { return std::isxdigit(c) != 0; })) {
    REXLOG_WARN("dbz3 roster [{}]: capsula invalida (id {})", mod, id);
    return;
  }
  std::array<uint8_t, 40> rec{};
  for (size_t k = 0; k < 40; ++k) rec[k] = uint8_t(std::stoul(hex.substr(2 * k, 2), nullptr, 16));
  if (t["prilin20"].value_or(false) && (dbz3::g_guest_eu || id != 934)) return;
  if (id == 934) {
    const bool propia = t["prilin20"].value_or(false) && hex == "0000000000000c00170000ffff09ff1e000000000100000000000000000000000000000000000000";
    if (g_prilin_registro.load()!=0 && (propia || g_prilin_registro.load()==1)) {
      g_prilin_registro.store(-1);
      REXLOG_WARN("dbz3 Prilin: ID de capsula duplicado");
      if (propia) return;
    } else if (propia) {
      const auto base = dbz3::fusion::BasePrilin(t.contains("prilin_base"), Int(t["prilin_base"], -1));
      if (!base) {
        REXLOG_WARN("dbz3 Prilin: registro de modelo fuera del rango de la rueda");
        return;
      }
      g_prilin_base.store(base);
      g_prilin_registro.store(1);
      REXLOG_INFO("dbz3 Prilin: modelo {} y bailes {} y {}", base, base+1, base+2);
    } else g_prilin_registro.store(-1);
  }
  g_new_caps[uint32_t(id)] = rec;
  if (const std::string n = t["nombre"].value_or(std::string()); !n.empty()) {
    std::lock_guard<std::mutex> lk(g_cap_nombre_mu);
    g_cap_nombre[uint32_t(id)] = n;
  }
  if (const int64_t d = Int(t["descripcion"], -1); d > 0 && d < 0x10000) g_cap_desc[uint32_t(id)] = uint32_t(d);
}

// Formas 1..k seguidas que agrupa la capsula unica de `id` (owned: solo hasta la primera sin desbloquear;
// las capsulas de mods, IDs >= 596, son siempre tuyas). Mismo corte que la subida nativa (sub_82119108).
int GroupableChain(Guest& g, uint32_t recs, uint32_t count, int id, bool owned) {
  // PRUEBA (DBZ3_TEST_INV="1,2"): esas capsulas cuentan como desbloqueadas (sin tocar la partida)
  static const std::string test_inv = [] { const char* e = std::getenv("DBZ3_TEST_INV"); return e ? "," + std::string(e) + "," : ""; }();
  if (id < 0 || id >= kIds || !recs) return 0;
  const uint32_t c372 = kChar372 + 372u * uint32_t(id);
  const uint32_t n = std::min<uint32_t>(g.U32(c372 + 0xD0), forms::kForms);
  const uint32_t inv = dbz3::GuestAddr(0x824BA110, 0x824BA100) + 0x2AFE9;   // inventario de la partida
  int k = 0;
  for (uint32_t f = 1; f < n; ++f) {
    const uint32_t cap = g.U16(c372 + 212 + 20 * f);
    if (cap == 0 || cap >= count) break;
    if (!forms::Groupable(g.U8(c372 + 218 + 20 * f), int(cap), g.U8(recs + kSkcRec * cap + 8))) break;
    if (owned && !g_unified_all && cap < 596 && g.U8(inv + cap) == 0 &&
        test_inv.find("," + std::to_string(cap) + ",") == std::string::npos) break;
    ++k;
  }
  return k;
}

std::string RosterStamp() {
  std::string stamp;
  std::ifstream file(ModsRoot() / "_roster" / "build.hash", std::ios::binary);
  for (char c; stamp.size() < 256 && file.get(c);) {
    if (c != '\r' && c != '\n') stamp += c;
  }
  return stamp;
}

// [forma_unica] descripcion = fid, bancos = [de, a, ...] (nativos), bancos_roster = [de, a, ...] y
// roster_hash: los bancos del _roster (y 2663/2684) solo valen con el mismo _roster con que se hicieron.
// avisar = false en la primera lectura de _forma_unica: aun se puede rehacer mas abajo (PrepareNamesMod).
void ReadUnified(const toml::table& t, const std::string& mod, bool avisar = true) {
  g_unified_on.store(true);
  g_unified_all = t["todas"].value_or(false);
  g_unified_desc = uint32_t(std::clamp<int64_t>(Int(t["descripcion"], 0), 0, 0xFFFF));
  auto pairs = [](const std::vector<int64_t>& v) {
    for (size_t k = 0; k + 1 < v.size(); k += 2) {
      if (v[k] > 0 && v[k] < 0x10000 && v[k + 1] > 0 && v[k + 1] < 0x10000)
        g_bank_redirect[0x10000u | uint32_t(v[k])] = 0x10000u | uint32_t(v[k + 1]);
    }
  };
  pairs(Ints(t["bancos"]));
  const std::string want = t["roster_hash"].value_or(std::string());
  if (want == RosterStamp()) {
    pairs(Ints(t["bancos_roster"]));
  } else if (avisar) {
    REXLOG_WARN("dbz3 roster [{}]: capsula unica: el _roster cambio desde que se hizo (vuelve a ejecutar "
                "forma_unica.py): sin nombres en los menus de los personajes nuevos", mod);
  }
  REXLOG_INFO("dbz3 roster [{}]: capsula unica activa ({} bancos de nombres, descripcion {})", mod,
              g_bank_redirect.size(), g_unified_desc);
}

void ApplyPatch(Guest& g, const toml::table& t, const std::string& mod) {
  const int64_t addr = Int(t["dir"], -1);
  if (addr < 0x82000000LL || addr >= 0x82700000LL) {
    REXLOG_WARN("dbz3 roster [{}]: parche fuera de la imagen ({:#x})", mod, addr);
    return;
  }
  uint32_t a = uint32_t(addr);
  for (auto v : Ints(t["u32"])) { g.W32(a, uint32_t(v)); a += 4; }
  for (auto v : Ints(t["u16"])) { g.W16(a, uint16_t(v)); a += 2; }
  for (auto v : Ints(t["u8"])) { g.W8(a, uint8_t(v)); a += 1; }
  REXLOG_INFO("dbz3 roster [{}]: parche {:#x} ({} B)", mod, uint32_t(addr), a - uint32_t(addr));
}

}  // namespace

const std::vector<WheelEntry>& WheelExtras() { return g_wheel_extras; }
uint32_t WheelSpriteKey(uint32_t texture) {
  const uint32_t i = texture - kWheelSprite;
  if (i >= g_sprite_keys.size()) return texture;
  if (!WideWheel()) return texture;
  // El guest entiende -1 como textura ausente. Nunca pasarle el alias 0x70xx.
  const uint32_t value = g_sprite_keys[i].load();
  return value ? value - 1u : UINT32_MAX;
}
// Encendida sola por falta de sitio. Aparte del ajuste: si se guardara, el montador cambiaria los ID de casi todos.
bool g_rueda_sin_topes_sola = false;
bool WideWheel() {
  static const bool on = REXCVAR_GET(dbz3_rueda_sin_topes) || g_rueda_sin_topes_sola;
  return on;
}

// SLOTS_PJ-06: tope del catalogo. Apagado (de serie) = 2048, como el inventario de la partida; con
// dbz3_capsulas_sin_tope el catalogo puede pasar de 2048 y las capsulas >= 596 cuentan como tuyas sin
// leer el inventario (que solo tiene 2048 B y una lectura fuera de el seria otro campo de la partida).
bool CapsulesSinTope() {
  static const bool on = rex::cvar::Query<bool>("dbz3_capsulas_sin_tope");
  return on || WideWheel();
}

uint32_t CatalogueLimit() { return CapsulesSinTope() ? 65535u : kInventorySize; }

uint64_t ExtraUnlockMask() { return g_unlock.load(); }

std::atomic<uint64_t> g_extra_slots{0};

int CostumeCountOf(uint32_t id) { return id < 64 ? g_costume_count[id].load() : 0; }
int TrajesTotales(uint32_t id, int* extra) {
  if (extra) *extra = id < uint32_t(kIds) ? g_extra_costumes[id].load() : 0;
  return g_memory && id < uint32_t(kIds) ? Guest(g_memory).U8(kChar96 + id * 96 + 4) : 0;
}
std::string NombreLocalizado(std::string_view nombre) {
  // Personajes y trajes con nombre español. "King Vegeta" y "King Cold" van en inglés en todos los idiomas, y
  // Krillin y Frieza se escriben así también en español, como en su placa nativa.
  const std::string_view idioma = dbz3::i18n::LangCode();
  const int col = idioma == "es" ? 0 : idioma == "fr" ? 2 : idioma == "de" ? 3 : idioma == "it" ? 4
                : idioma == "pt" ? 5 : idioma == "ja" ? 6 : 1;
  struct Nombre { const char *es, *en, *fr, *de, *it, *pt, *ja; };
  static constexpr Nombre nombres[] = {
      {"Máximo poder", "Full Power", "Pleine puissance", "Volle Kraft", "Massima potenza", "Poder total", "フルパワー"},
      {"Poder aumentado", "Powered Up", "Puissance accrue", "Verstärkt", "Potenziato", "Poder aumentado", "パワーアップ"},
      {"Gohan del Futuro", "Future Gohan", "Gohan du futur", "Gohan der Zukunft", "Gohan del futuro", "Gohan do futuro", "未来のゴハン"},
      {"Tao Mercenario", "Mercenary Tao", "Tao Mercenaire", "Söldner Tao", "Tao Mercenario", "Tao Mercenário", "殺し屋タオ"},
      {"Tao Cíborg", "Cyborg Tao", "Tao Cyborg", "Cyborg Tao", "Tao Cyborg", "Tao Ciborgue", "サイボーグタオ"},
      {"Gohan (adulto, Heroes)", "Gohan (Adult, Heroes)", "Gohan (adulte, Heroes)", "Gohan (Erwachsener, Heroes)", "Gohan (adulto, Heroes)", "Gohan (adulto, Heroes)", "ゴハン（大人・Heroes）"},
      {"Trunks (niño)", "Trunks (Kid)", "Trunks (enfant)", "Trunks (Kind)", "Trunks (bambino)", "Trunks (criança)", "トランクス（子供）"},
      {"Trunks (adulto)", "Trunks (Adult)", "Trunks (adulte)", "Trunks (Erwachsener)", "Trunks (adulto)", "Trunks (adulto)", "トランクス（大人）"},
      {"Vegeta (niño)", "Vegeta (Kid)", "Vegeta (enfant)", "Vegeta (Kind)", "Vegeta (bambino)", "Vegeta (criança)", "ベジータ（子供）"},
      {"Androide 13", "Android 13", "Androïde 13", "Android 13", "Androide 13", "Androide 13", "人造人間13号"},
      {"Androide 14", "Android 14", "Androïde 14", "Android 14", "Androide 14", "Androide 14", "人造人間14号"},
      {"Androide 15", "Android 15", "Androïde 15", "Android 15", "Androide 15", "Androide 15", "人造人間15号"},
      {"Androide 17 (Heroes)", "Android 17 (Heroes)", "C-17 (Heroes)", "Android 17 (Heroes)", "Androide 17 (Heroes)", "Androide 17 (Heroes)", "人造人間17号（Heroes）"},
      {"Androide 17 (Super)", "Android 17 (Super)", "C-17 (Super)", "Android 17 (Super)", "Androide 17 (Super)", "Androide 17 (Super)", "人造人間17号（超）"},
      {"Androide 18 (Super)", "Android 18 (Super)", "C-18 (Super)", "Android 18 (Super)", "Androide 18 (Super)", "Androide 18 (Super)", "人造人間18号（超）"},
      {"Androide 19", "Android 19", "Androïde 19", "Android 19", "Androide 19", "Androide 19", "人造人間19号"},
      {"Androide 21", "Android 21", "Androïde 21", "Android 21", "Androide 21", "Androide 21", "人造人間21号"},
      {"Super Androide 13", "Super Android 13", "Super Androïde 13", "Super-Android 13", "Super Androide 13", "Super Androide 13", "超人造人間13号"},
      {"Gran Saiyaman 2", "Great Saiyaman 2", "Great Saiyaman 2", "Great Saiyaman 2", "Great Saiyaman 2", "Great Saiyaman 2", "グレートサイヤマン2号"},
      {"Gran Saiyaman 3", "Great Saiyaman 3", "Great Saiyaman 3", "Great Saiyaman 3", "Great Saiyaman 3", "Great Saiyaman 3", "グレートサイヤマン3号"},
      {"Gran Saiyaman 4", "Great Saiyaman 4", "Great Saiyaman 4", "Great Saiyaman 4", "Great Saiyaman 4", "Great Saiyaman 4", "グレートサイヤマン4号"},
      {"Krillin - Torneo 25", "Krillin - Tournament 25", "Krilin - Tournoi 25", "Krillin - Turnier 25", "Crilin - Torneo 25", "Kuririn - Torneio 25", "クリリン - 第25回天下一武道会"},
      {"Frieza (placas azul oscuro)", "Frieza (Dark Blue Armor Plates)", "Freezer (plaques bleu foncé)", "Freezer (dunkelblaue Rüstungsplatten)", "Freezer (placche blu scuro)", "Freezer (placas azul-escuras)", "フリーザ（濃紺の装甲板）"},
      {"Piccolo (gi gris)", "Piccolo (Gray Gi)", "Piccolo (gi gris)", "Piccolo (grauer Gi)", "Piccolo (gi grigio)", "Piccolo (gi cinza)", "ピッコロ（灰色の道着）"},
      {"Trunks (adulto, color alternativo)", "Trunks (Adult, Alternate Color)", "Trunks (adulte, couleur alternative)", "Trunks (Erwachsener, alternative Farbe)", "Trunks (adulto, colore alternativo)", "Trunks (adulto, cor alternativa)", "トランクス（大人・別カラー）"},
      {"Android 17 (infernal)", "Android 17 (Infernal)", "Android 17 (infernal)", "Android 17 (infernal)", "Android 17 (infernale)", "Android 17 (infernal)", "人造人間17号（地獄）"},
  };
  for (const auto& n : nombres) {
    if (nombre == n.es || nombre == n.en) {
      const char* v[7] = {n.es, n.en, n.fr, n.de, n.it, n.pt, n.ja};
      return std::string(v[col]);
    }
  }
  return std::string(nombre);
}

// Nombre nativo de las cápsulas de transformación, como en sus bancos (2684 de data_usi/spn/fra/ger/ita) y sin el
// paréntesis del personaje.
struct NombreForma { std::initializer_list<uint16_t> ids; const char *en, *es, *fr, *de, *it, *pt, *ja; };
std::string NombreFormaNativa(uint32_t id, std::string_view idioma) {
  static const NombreForma tabla[] = {
      {{1}, "Kaioken", "Puño de Kaio", "Kaïoken", "Kaio-Faust", "Kaiohken", "Kaiohken", "界王拳"},
      {{2, 18, 23, 32, 35, 45, 50}, "Super Saiyan", "Super Saiyan", "Super Saiyan", "Super-Saiyan", "Super Saiyan", "Super Saiyajin", "超サイヤ人"},
      {{3, 19, 24, 36, 46}, "Super Saiyan 2", "Super Saiyan 2", "Super Saiyan 2", "Super-Saiyan 2", "Super Saiyan 2", "Super Saiyajin 2", "超サイヤ人2"},
      {{4}, "Super Saiyan 3", "Super Saiyan 3", "Super Saiyan 3", "Super-Saiyan 3", "Super Saiyan 3", "Super Saiyajin 3", "超サイヤ人3"},
      {{5, 37, 176, 182}, "Super Saiyan 4", "Super Saiyan 4", "Super Saiyan 4", "Super-Saiyan 4", "Super Saiyan 4", "Super Saiyajin 4", "超サイヤ人4"},
      {{16, 53}, "Unlock Potential", "Potencial Desbloqueado", "Libération du Potentiel", "Potenzial verfügbar", "Sblocca potenziale", "Potencial Desbloqueado", "潜在能力解放"},
      {{25}, "Elder Kai Unlock Ability", "Pot. desb. anc. Kaiyoshin", "Lib. Pot. Rokai Kaïo Shin", "A.-Kaioshin kann freisch.", "Sbloccare Vecchio Kaioh", "Pot. desb. anc. Kaioshin", "老界王神の潜在能力解放"},
      {{57}, "Sync With Nail", "Sincronizado Con Nail", "Sync avec Nail", "Synchronisation mit Nail", "Unione con Nail", "Sincronizado com Nail", "ネイルと同化"},
      {{58}, "Fuse With Kami", "Fundido Con Kami-sama", "Fusion avec Dieu", "Fusion mit Gott", "Fusione con Dio", "Fundido com Kami-sama", "神様と融合"},
      {{69}, "High Tension", "Alta Tensión", "Haute Tension", "Hochspannung", "Alta tensione", "Alta Tensão", "ハイテンション"},
      {{96}, "Second Form", "Segunda Forma", "Deuxième forme", "Zweite Form", "Seconda trasformazione", "Segunda Forma", "第二形態"},
      {{97}, "Third Form", "Tercera Forma", "Troisième forme", "Dritte Form", "Terza trasformazione", "Terceira Forma", "第三形態"},
      {{98, 133}, "Final Form", "Forma Final", "Forme finale", "Endgültige Form", "Trasformazione finale", "Forma Final", "最終形態"},
      {{99}, "100% Full Power", "100% Máximo Poder", "100% Pleine puissance", "100% Volle Kraft", "Massima potenza 100%", "100% Poder Total", "100%フルパワー"},
      {{114}, "#17 Absorption", "Absorción N°17", "Absorption de C-17", "Absorption Cyborg Nr. 17", "Assorbimento N° 17", "Absorção N.º 17", "17号吸収"},
      {{115}, "Perfect Form", "Forma Perfecta", "Forme parfaite", "Perfekte Form", "Forma perfetta", "Forma Perfeita", "完全体"},
      {{116}, "Super Perfect Form", "Superforma Perfecta", "Forme super parfaite", "Super-Perfekte Form", "Forma super perfetta", "Superforma Perfeita", "超完全体"},
      {{123}, "Absorption", "Absorción", "Absorption", "Absorption", "Assorbimento", "Absorção", "吸収"},
      {{129}, "Demonic Will", "Voluntad Demoníaca", "Volonté démoniaque", "Dämonischer Wille", "Desiderio demoniaco", "Vontade Demoníaca", "魔の意思"},
      {{140}, "Legendary Super Saiyan", "Super Saiyan Legendario", "Super Saiyan Légendaire", "Legendärer Super-Saiyan", "Super Saiyan Leggendario", "Super Saiyajin Lendário", "伝説の超サイヤ人"},
      {{405}, "Frieza's Space Ship", "Nave Espacial de Frieza", "Vaisseau de Frieza", "Friezas Raumschiff", "Nav. spaziale di Frieza", "Nave Espacial de Frieza", "フリーザの宇宙船"},
      {{406}, "Cooler's Space Ship", "Nave Espacial de Cooler", "Vaisseau de Cooler", "Coolers Raumschiff", "Nav. spaziale di Cooler", "Nave Espacial de Cooler", "クウラの宇宙船"},
      {{407}, "Babidi's Mind Control", "Control Mental de Babidi", "Contrôle mental de Babidi", "Babidis Gedankensteuerung", "Controllo mentale di Babidy", "Controle Mental de Babidi", "バビディの洗脳"},
  };
  for (const auto& f : tabla)
    if (std::find(f.ids.begin(), f.ids.end(), id) != f.ids.end())
      return idioma == "es" ? f.es : idioma == "fr" ? f.fr : idioma == "de" ? f.de : idioma == "it" ? f.it
           : idioma == "pt" ? f.pt : idioma == "ja" ? f.ja : f.en;
  return {};
}
std::string NombreCapsula(uint32_t id) {
  if (id < 596) return NombreFormaNativa(id, dbz3::i18n::LangCode());
  std::lock_guard<std::mutex> lk(g_cap_nombre_mu);
  const auto it = g_cap_nombre.find(id);
  if (it == g_cap_nombre.end()) return {};
  const std::string& nombre = it->second;
  if (nombre == "Full Power" || nombre == "Powered Up") return NombreLocalizado(nombre);
  return nombre;
}

std::string NombreTraje(uint32_t id, int traje) {
  if (id >= uint32_t(kIds)) return {};
  std::lock_guard<std::mutex> lk(g_trajes_mu);
  const auto it = g_trajes_nombre[id].find(traje);
  return it == g_trajes_nombre[id].end() ? std::string() : NombreLocalizado(it->second);
}

int TrajePremio(uint32_t id, const std::string& historia) {
  if (id >= uint32_t(kIds)) return -1;
  std::lock_guard<std::mutex> lk(g_trajes_mu);
  for (const auto& [traje, de] : g_trajes_premio[id]) if (de == historia || de.substr(0, de.rfind(':')) == historia) return traje;   // «mod» o «mod:4»
  return -1;
}
int TrajeDeModelo(int id, int fid) {
  if (!g_memory || id < 0 || id >= 105) return -1;
  Guest g(g_memory);
  const uint32_t c = kChar96 + uint32_t(id) * 96, l = g.U32(c + 8), por = g.U8(c + 5);
  for (int k = l ? int(g.U8(c + 4) * por) - 1 : -1; k >= 0; --k)
    if (g.U32(l + 12 * k) == uint32_t(fid)) return k / int(por);
  return -1;
}
bool TrajeBloqueado(uint32_t id, int traje) {
  std::string de;
  if (id < uint32_t(kIds)) {
    std::lock_guard<std::mutex> lk(g_trajes_mu);
    if (const auto it = g_trajes_premio[id].find(traje); it != g_trajes_premio[id].end()) de = it->second;
  }
  return !de.empty() && !dbz3::whatif::Ganada(de);
}

std::atomic<int> g_slot_extra[64], g_slot_nat[64];

void AddExtraCostumes(uint8_t* base) {
  uint64_t slots = 0;
  for (uint32_t id = 0; id < 44; ++id) {
    const int extra = g_extra_costumes[id].load();
    if (extra <= 0) continue;
    const uint32_t slot = REX_LOAD_U16(kIdToSlot + id * 2);
    if (slot >= 38) continue;
    const uint32_t at = kCostumeCounts + slot;
    REX_STORE_U8(at, uint8_t(std::min(255, REX_LOAD_U8(at) + extra)));
    g_slot_extra[slot] = extra;   // el select cuenta solo los nativos DESBLOQUEADOS: el traje anadido va tras ellos, no en el indice n-1
    g_slot_nat[slot] = std::max(0, int(REX_LOAD_U8(kChar96 + id * 96 + 4)) - extra);
    slots |= uint64_t(1) << slot;
  }
  g_extra_slots.store(slots);
}

bool SlotHasExtraCostumes(uint32_t slot) { return slot < 64 && ((g_extra_slots.load() >> slot) & 1); }

bool EyeStrip(uint32_t id, int32_t out[5]) {
  if (id >= uint32_t(kIds) || g_ojos[id][0].load() < 0) return false;
  for (int k = 0; k < 5; ++k) out[k] = g_ojos[id][k].load();
  return out[3] > out[1] && out[4] > out[2];   // sin ojos = {0,0,0,0,0} (antes del primer reset)
}
int DonorOf(uint32_t id) { return id < uint32_t(kIds) ? g_donor[id].load() : -1; }
bool AnyFormFiles() { return g_any_form_files.load(std::memory_order_relaxed); }
void SetFormFile(int id, int form, int tech, int cam) {
  std::lock_guard<std::mutex> lk(g_form_files_mu);
  auto [it, nuevo] = g_form_files.try_emplace(id);
  if (nuevo) {
    it->second.tech.fill(-1);
    it->second.cam.fill(-1);
  }
  it->second.tech[size_t(form)] = tech;
  it->second.cam[size_t(form)] = cam;
  g_any_form_files.store(true);   // sigue en true: el final del combate suelta lo guardado aunque ya se haya quitado la entrada
}
void ClearFormFiles(int id) {
  std::lock_guard<std::mutex> lk(g_form_files_mu);
  g_form_files.erase(id);
}
const FormFiles* FormFilesOf(int id) {
  std::lock_guard<std::mutex> lk(g_form_files_mu);
  const auto it = g_form_files.find(id);
  return it == g_form_files.end() ? nullptr : &it->second;
}
int TeamSize(uint32_t id) { return id < uint32_t(kIds) ? g_team_size[id].load() : 0; }
int TeamMember(uint32_t id, int k) {
  return id < uint32_t(kIds) && k >= 0 && k < 5 ? g_team_member[id][k].load() : -1;
}

uint32_t ModeloPrilin() {
  // Con relevos no: Prilin guarda y repone la fila de seleccion del titular, y el relevo escribe en ella al companero.
  // Los equipos ya estan resueltos aqui (BeforeBattleSetup corre antes de preparar y los vacia fuera de TAG TEAM).
  for (int lado = 0; lado < 2; ++lado)
    if (dbz3::tag::DynamicTeam(lado).size() >= 2) {
      REXLOG_INFO("dbz3 fusion: Prilin vetado: combate por equipos (lado {})", lado + 1);
      return 0;
    }
  return !dbz3::g_guest_eu && g_prilin_registro.load() == 1 ? g_prilin_base.load() : 0;
}
int FusionCapsule(uint32_t id) { return id < kIds ? g_fusion_cap[id].load() : 0; }
int FichaNativa(uint32_t id) { return id < kIds ? g_ficha_nativa[id].load() : 0; }
int FormaNativa(uint32_t id) { return id < kIds ? g_forma_nativa[id].load() : 0; }
bool ObjCel(uint32_t id) { return id < kIds && g_obj_cel[id].load(); }
int IdPorNombre(const std::string& nombre) {
  // Sin distinguir mayúsculas: las historias guardadas con versiones anteriores llevan "KING COLD".
  const auto igual = [](char a, char b) { return std::tolower(uint8_t(a)) == std::tolower(uint8_t(b)); };
  const std::string_view n = nombre == "REY VEGETA" ? "King Vegeta" : std::string_view(nombre);  // su nombre hasta el 27/12
  for (int k = 0; k < kIds; ++k)
    if (std::equal(n.begin(), n.end(), g_roster_nombre[k].begin(), g_roster_nombre[k].end(), igual)) return k;
  return -1;
}

std::string InternalName(uint32_t id) {
  if (!g_memory || id >= 105) return {};
  Guest g(g_memory);
  const uint32_t rec = g.U32(kChar96 + id * 96);
  if (!rec) return {};
  std::string out;
  for (uint32_t k = 0; k < 28 && g.U8(rec + k); ++k) out += char(g.U8(rec + k));
  return out;
}


namespace {
std::atomic<int> g_pick_id[2] = {-1, -1}, g_pick_host[2] = {-1, -1};
}  // namespace
void SetPickedCell(int player, int id, int host) {
  if (player < 0 || player > 1) return;
  g_pick_id[player].store(id);
  g_pick_host[player].store(host);
}
int PickedCellFor(int player, int host) {
  if (player < 0 || player > 1 || g_pick_id[player].load() < 0) return -1;
  return g_pick_host[player].load() == host ? g_pick_id[player].load() : -1;
}
namespace {
struct TorneoPick { std::atomic<int> id{-1}, host{-1}; };
std::array<TorneoPick, 8> g_torneo_pick;   // un perfil de 4448 B por humano en 0x82456480
}  // namespace
int TorneoPickFor(int humano, int host) {
  if (humano < 0 || humano >= int(g_torneo_pick.size())) return -1;
  const auto& p = g_torneo_pick[size_t(humano)];
  return p.host.load() == host ? p.id.load() : -1;
}
void ClearPickedCells() {
  for (int k = 0; k < 2; ++k) SetPickedCell(k, -1, -1);
  // La rueda se crea de nuevo para cada humano del Torneo (pantalla 16): alli se conserva lo que eligieron los demas.
  if (g_memory && Guest(g_memory).U8(dbz3::GA(0x824BA110)) == 16) return;
  for (auto& p : g_torneo_pick) p.id = -1, p.host = -1;
}

int VirtualCellCount() { return int(g_cells.size()); }

const VirtualCell& GetVirtualCell(int i) { return g_cells[size_t(i)]; }

uint32_t GuestAlloc(uint32_t size) {
  if (!g_memory) return 0;
  const uint32_t a = g_memory->SystemHeapAlloc(size, 0x20);
  if (a) std::memset(g_memory->TranslateVirtual<uint8_t*>(a), 0, size);
  return a;
}
void GuestFree(uint32_t address) {
  if (g_memory && address) g_memory->SystemHeapFree(address);
}

// Arranque con muchos personajes (31/10): al montar cada AFS el runtime mira, por cada entrada (11 000) y cada carpeta de
// mods, si hay un fichero suyo: 62 s medidos con 120 personajes. Las fuentes (personaje.toml o traje.toml, sin us/ ni eu/) no
// sirven nada al juego: ya estan en _roster. ScanModDirs solo salta las carpetas con ".disabled" y guarda la lista hasta el
// siguiente reinicio de su cache, asi que se marcan los milisegundos del escaneo. Marca propia ("escaneo"): si el juego se
// cerrara justo ahi, CurarMarcasEscaneo la quita en el siguiente arranque; el launcher y roster_build nunca la ven.
// ponytail: con el parche de una linea en ScanModDirs (studies 5/ESTUDIO_SLOTS/INFORME.md) esto sobra.
namespace {
constexpr const char* kMarcaEscaneo = "escaneo\n";
bool EsMarcaEscaneo(const std::filesystem::path& f) {
  std::error_code ec;
  if (std::filesystem::file_size(f, ec) != std::strlen(kMarcaEscaneo) || ec) return false;
  std::ifstream in(f, std::ios::binary);
  std::string s((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  return s == kMarcaEscaneo;
}
void EscaneoSinFuentes() {
  if (REXCVAR_GET(dbz3_lim3_arranque)) {
    // No cambiar una opcion del SDK solicitada por el usuario ni asumir que
    // un runtime antiguo la conoce. Con mods mixtos usar el indice normal.
    constexpr auto filtro = "dbz3_afs_saltar_fuentes";
    if (rex::cvar::GetFlagByName(filtro) != "false" || !lim3::CanFilterSources(ModsRoot())) return;
    if (!rex::cvar::SetFlagByName(filtro, "true")) return;
    struct RestaurarFiltro {
      ~RestaurarFiltro() { rex::cvar::SetFlagByName("dbz3_afs_saltar_fuentes", "false"); }
    } restaurar;
    rex::filesystem::AfsResetModCache();
    rex::filesystem::AfsModsPresent();  // materializa solo la lista de carpetas
    return;
  }
  constexpr size_t kMinimo = 8;   // con pocas no merece la pena tocar nada
  // SLOTS_PJ-10: con el filtro del SDK encendido (dbz3_afs_saltar_fuentes, parche de SDK-01) el escaneo ya salta las
  // fuentes: no se marca nada (sin marcas no hay carpetas que curar tras un cierre). Sin ese cvar, Query da false.
  if (rex::cvar::Query<bool>("dbz3_afs_saltar_fuentes")) return;
  const auto t0 = std::chrono::steady_clock::now();
  std::error_code ec;
  std::vector<std::filesystem::path> fuentes;
  for (auto it = std::filesystem::directory_iterator(ModsRoot(), ec); !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
    std::error_code e2;
    const auto& d = it->path();
    if (!it->is_directory(e2)) continue;
    const auto nombre = rex::path_to_utf8(d.filename());
    if (nombre.empty() || nombre[0] == '.' || nombre.ends_with(".disabled")) continue;
    if (std::filesystem::exists(d / ".disabled", e2) && !EsMarcaEscaneo(d / ".disabled")) continue;
    if (!std::filesystem::exists(d / "personaje.toml", e2) && !std::filesystem::exists(d / "traje.toml", e2)) continue;
    if (std::filesystem::exists(d / "us", e2) || std::filesystem::exists(d / "eu", e2)) continue;
    fuentes.push_back(d);
  }
  if (fuentes.size() < kMinimo) return;
  for (const auto& d : fuentes) std::ofstream(d / ".disabled", std::ios::binary) << kMarcaEscaneo;
  rex::filesystem::AfsResetModCache();
  rex::filesystem::AfsModsPresent();   // hace el escaneo y lo guarda
  for (const auto& d : fuentes) std::filesystem::remove(d / ".disabled", ec);
  REXLOG_INFO("dbz3 roster: {} carpetas de fuentes fuera de la busqueda de ficheros ({} ms)", fuentes.size(),
              std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
}
}  // namespace

void CurarMarcasEscaneo() {
  std::error_code ec;
  for (auto it = std::filesystem::directory_iterator(ModsRoot(), ec); !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
    std::error_code e2;
    const auto f = it->path() / ".disabled";
    if (std::filesystem::exists(f, e2) && EsMarcaEscaneo(f)) std::filesystem::remove(f, e2);
  }
}

void GuardGeneratedMod() {
  struct AlSalir { ~AlSalir() { EscaneoSinFuentes(); } } al_salir;
  std::error_code ec;
  const auto dir = ModsRoot() / "_roster";
  if (!std::filesystem::is_directory(dir, ec)) return;
  const auto off = dir / ".disabled";
  const auto ours = dir / ".disabled_por_runtime";
  if (rex::cvar::Query<bool>("dbz3_afs_append")) {
    if (std::filesystem::exists(ours, ec)) {
      std::filesystem::remove(off, ec);
      std::filesystem::remove(ours, ec);
      rex::filesystem::AfsResetModCache();  // el runtime ya pudo escanear los mods
      REXLOG_INFO("dbz3 roster: runtime con entradas AFS anadidas: _roster reactivado");
    }
    return;
  }
  if (!std::filesystem::exists(off, ec)) {
    std::ofstream(off).put('\n');
    std::ofstream(ours) << "Desactivado: este rexruntime.dll no admite entradas AFS anadidas "
                           "(dbz3_afs_append).\n";
    rex::filesystem::AfsResetModCache();
    REXLOG_WARN("dbz3 roster: este rexruntime no admite entradas AFS anadidas: "
                "personajes nuevos (_roster) desactivados");
  }
}

// Catalogo de capsulas ampliado: copia del #SKC con las capsulas nuevas, los bits de
// dueno de las heredadas y de los objetos comunes para los IDs 44-63; los punteros
// 0x82375608/0x8237560C pasan a la copia. El #SKC ya esta en memoria al arrancar
// (si no, se reintenta desde los hooks del select y del combate).
void EnsureCapsules() {
  if (g_caps_done.load() || !g_memory) return;
  if (g_new_caps.empty() && g_cap_owner_add.empty() && (g_unlock.load() >> 44) == 0 && !g_unified_on.load()) {
    g_caps_done.store(true);
    return;
  }
  Guest g(g_memory);
  const uint32_t hdr = g.U32(kSkcHdrPtr);
  // ya ampliado una vez (cambio de pagina) el catalogo vive en el heap del sistema, por debajo de la imagen
  static uint32_t bufs[2] = {0, 0};
  if (!hdr || (hdr < 0x82000000u && hdr != bufs[0] && hdr != bufs[1]) || std::memcmp(g.P(hdr), "#SKC", 4) != 0) return;   // aun no cargado
  const uint32_t n = g.U32(hdr + 0x10);
  const uint32_t start = g.U32(hdr + 0x14);
  if (n == 0 || n > 4096 || start < 24 || start > 0x100000u - kSkcRec * n || g.U32(kSkcRecPtr) != hdr + start) return;
  if (g_dynamic_base.ready && g_dynamic_base.skc_blob.empty()) {
    const uint64_t bytes = uint64_t(start) + uint64_t(kSkcRec) * n;
    if (bytes <= 0x100000u) {
      g_dynamic_base.skc_blob.assign(g.P(hdr), g.P(hdr) + size_t(bytes));
      g_dynamic_base.skc_start = start;
      g_dynamic_base.skc_count = n;
    }
  }
  uint32_t total = n;
  if (!g_new_caps.empty()) total = std::max(total, g_new_caps.rbegin()->first + 1);
  if (g_unified_on.load()) total = std::max(total, forms::kUnifiedBase + 64);
  // dos copias que se turnan: cada cambio de pagina rehace el catalogo sin gastar memoria nueva (82 KB por cambio)
  uint32_t& hueco = bufs[hdr == bufs[0] ? 1 : 0];
  if (!hueco) hueco = g.Alloc(start + kSkcRec * std::max<uint32_t>(total, 4096));
  const uint32_t buf = hueco;
  if (!buf) {
    REXLOG_ERROR("dbz3 roster: sin memoria para el catalogo de capsulas ampliado");
    g_caps_done.store(true);
    return;
  }
  std::memcpy(g.P(buf), g.P(hdr), start + kSkcRec * n);
  if (WideWheel() && total > n) std::memset(g.P(buf + start + kSkcRec * n), 0, kSkcRec * (total - n));
  for (const auto& [cid, rec] : g_new_caps) std::memcpy(g.P(buf + start + kSkcRec * cid), rec.data(), 40);
  const uint64_t extra_ids = g_unlock.load() & ~kSkcEveryone;   // IDs 44-63 de personajes nuevos
  auto or_owner = [&](uint32_t cid, uint64_t bits) {
    const uint32_t a = buf + start + kSkcRec * cid;
    uint64_t m = (uint64_t(g.U32(a)) << 32) | g.U32(a + 4);
    m |= bits;
    g.W32(a, uint32_t(m >> 32));
    g.W32(a + 4, uint32_t(m));
  };
  for (uint32_t cid = 0; cid < n; ++cid) {
    const uint32_t a = buf + start + kSkcRec * cid;
    const uint64_t m = (uint64_t(g.U32(a)) << 32) | g.U32(a + 4);
    if (extra_ids && (m & kSkcEveryone) == kSkcEveryone) or_owner(cid, extra_ids);
  }
  for (const auto& [cid, bits] : g_cap_owner_add) {
    if (cid < total) or_owner(cid, bits);
  }
  // capsula unica de cada personaje con 2+ transformaciones agrupables: registro de su primera
  // transformacion, solo suya, sin requisito ni efecto, con la mitad de huecos (forms::UnifiedCost)
  const bool paginas = rex::cvar::Query<bool>("dbz3_capsula_unica_paginas");   // SLOTS_PJ-07 (apagado)
  for (int id = 0; g_unified_on.load() && id < kIds; ++id) {
    // plaza prestada a paginas: sin capsula unica (salvo con dbz3_capsula_unica_paginas: el personaje de la
    // pagina en curso toma la 1984+plaza mientras dura su plaza, y desaparece al cambiar de pagina)
    if (!paginas && g_logical_ids.LogicalForGuest(uint32_t(id))) continue;
    const int chain = GroupableChain(g, buf + start, total, id, false);
    if (chain < 2) continue;
    const uint16_t uid = forms::UnifiedId(id);
    const uint32_t first = g.U16(kChar372 + 372u * uint32_t(id) + 232);   // capsula de la forma 1
    std::array<uint8_t, 40> rec{};
    std::memcpy(rec.data(), g.P(buf + start + kSkcRec * first), 40);
    const uint64_t own = uint64_t(1) << id;
    for (int b = 0; b < 8; ++b) rec[size_t(b)] = uint8_t(own >> (56 - 8 * b));
    rec[8] = uint8_t((rec[8] & ~7) | forms::UnifiedCost(chain));
    rec[14] = 0x01;                                   // se equipa en la forma normal
    std::fill(rec.begin() + 16, rec.begin() + 36, 0);  // sin requisito, efecto ni "se convierte en"
    g.Write(buf + start + kSkcRec * uid, rec.data(), 40);
    if (g_unified_desc) g_cap_desc[uid] = g_unified_desc;
    g_unified_ids.push_back(uid);
    if (const auto logical = g_logical_ids.LogicalForGuest(uint32_t(id)))   // SLOTS_PJ-07: plaza de pagina
      REXLOG_INFO("dbz3 roster: capsula unica del id logico {} (plaza {}) -> {}", *logical, id, uid);
  }
  if (!g_unified_ids.empty())
    REXLOG_INFO("dbz3 roster: {} capsulas unicas de transformacion ({}..{})", g_unified_ids.size(),
                g_unified_ids.front(), g_unified_ids.back());
  g.W32(buf + 0x10, total);
  g.W32(kSkcHdrPtr, buf);
  g.W32(kSkcRecPtr, buf + start);
  g_caps_done.store(true);
  REXLOG_INFO("dbz3 roster: catalogo de capsulas ampliado {} -> {} ({} nuevas, {} heredadas)", n, total,
              g_new_caps.size(), g_cap_owner_add.size());
}

void CaptureDynamicBase(Guest& g) {
  if (g_dynamic_base.ready) return;
  g_dynamic_base.unlock = g_unlock.load();
  g_dynamic_base.extra_slots = g_extra_slots.load();
  g_dynamic_base.cells = g_cells;
  g_dynamic_base.select_pos = g_selpos;
  g_dynamic_base.host_slot = g_host_slot;
  g_dynamic_base.hud_fid = g_hud_fid;
  g_dynamic_base.capsule_owners = g_cap_owner_add;
  g_dynamic_base.skill_entries = g_skill_entries;
  g_dynamic_base.skill_records = g_skill_recs;
  {
    std::lock_guard<std::mutex> lk(g_trajes_mu);
    g_dynamic_base.trajes_cara = g_caras_traje;
  }
  constexpr uint32_t kAuraTypes = 0x82321A38;
  for (uint8_t id : dbz3::ids::kProxyCandidates) {
    // Las plazas fijas no se prestan. Restaurarlas tambien borraba sus ojos, formas y fusiones.
    if (g_logical_ids.IsReserved(id)) continue;
    GuestProxyBase p;
    p.id = id;
    std::memcpy(p.char96.data(), g.P(kChar96 + uint32_t(id) * 96), p.char96.size());
    std::memcpy(p.char372.data(), g.P(kChar372 + uint32_t(id) * 372), p.char372.size());
    std::memcpy(p.aura.data(), g.P(kAura + uint32_t(id) * 4), p.aura.size());
    std::memcpy(p.bsp.data(), g.P(kBsp + uint32_t(id) * 4), p.bsp.size());
    std::memcpy(p.voice_ptr.data(), g.P(kVoicePtr + uint32_t(id) * 4), p.voice_ptr.size());
    std::memcpy(p.voice_count.data(), g.P(kVoiceCount + uint32_t(id) * 4), p.voice_count.size());
    if (WideWheel()) std::memcpy(p.fx.data(), g.P(kFxTabla + uint32_t(id) * 12), p.fx.size());
    if (id < 44) std::memcpy(p.hud_face.data(), g.P(kHudFace + uint32_t(id) * 2), p.hud_face.size());
    std::memcpy(p.aura_types.data(), g.P(kAuraTypes + uint32_t(id) * 40), p.aura_types.size());
    if (id < kSelectPosIds)
      std::memcpy(p.select_pos.data(), g.P(kSelectPos + uint32_t(id) * 56), p.select_pos.size());
    p.donor = g_donor[id].load();
    p.team_size = g_team_size[id].load();
    p.extra_costumes = g_extra_costumes[id].load();
    p.costume_count = g_costume_count[id].load();
    p.trajes_nombre = g_trajes_nombre[id];
    p.obj_cel = g_obj_cel[id].load();
    for (size_t k = 0; k < p.team_members.size(); ++k) p.team_members[k] = g_team_member[id][k].load();
    g_dynamic_base.proxies.push_back(std::move(p));
  }
  g_dynamic_base.ready = true;
}

void RestoreDynamicBase(Guest& g) {
  g_hero_roster_binding.store(0);
  if (!g_dynamic_base.ready) return;
  constexpr uint32_t kAuraTypes = 0x82321A38;
  for (const GuestProxyBase& p : g_dynamic_base.proxies) {
    const uint32_t id = p.id;
    if (WideWheel()) ClearWheelSprites(id);
    g.Write(kChar96 + id * 96, p.char96.data(), uint32_t(p.char96.size()));
    g.Write(kChar372 + id * 372, p.char372.data(), uint32_t(p.char372.size()));
    g.Write(kAura + id * 4, p.aura.data(), uint32_t(p.aura.size()));
    g.Write(kBsp + id * 4, p.bsp.data(), uint32_t(p.bsp.size()));
    g.Write(kVoicePtr + id * 4, p.voice_ptr.data(), uint32_t(p.voice_ptr.size()));
    g.Write(kVoiceCount + id * 4, p.voice_count.data(), uint32_t(p.voice_count.size()));
    if (WideWheel()) {
      g.Write(kFxTabla + id * 12, p.fx.data(), uint32_t(p.fx.size()));
      dbz3::sdbh::Registrar(id, {});
    }
    if (id < 44) g.Write(kHudFace + id * 2, p.hud_face.data(), uint32_t(p.hud_face.size()));
    g.Write(kAuraTypes + id * 40, p.aura_types.data(), uint32_t(p.aura_types.size()));
    if (id < kSelectPosIds) g.Write(kSelectPos + id * 56, p.select_pos.data(), uint32_t(p.select_pos.size()));
    g_donor[id].store(p.donor);
    g_team_size[id].store(p.team_size);
    g_extra_costumes[id].store(p.extra_costumes);
    g_costume_count[id].store(p.costume_count);
    {
      std::lock_guard<std::mutex> lk(g_trajes_mu);
      g_trajes_nombre[id] = p.trajes_nombre;
      g_ojos_variantes[id].clear();
    }
    g_obj_cel[id].store(p.obj_cel);
    for (size_t k = 0; k < p.team_members.size(); ++k) g_team_member[id][k].store(p.team_members[k]);
    // lo que el base no guarda: en una ultima pagina incompleta la plaza libre no debe seguir con el nombre de la anterior
    g_roster_nombre[id].clear();
    g_identidad_z[id].clear();
    g_fusion_cap[id].store(0);
    g_ficha_nativa[id].store(0);
    g_forma_nativa[id].store(0);
    g_ojos[id][0].store(-1);
    ClearFormFiles(int(id));
  }
  g_unlock.store(g_dynamic_base.unlock);
  g_extra_slots.store(g_dynamic_base.extra_slots);
  g_cells = g_dynamic_base.cells;
  g_selpos = g_dynamic_base.select_pos;
  g_host_slot = g_dynamic_base.host_slot;
  g_hud_fid = g_dynamic_base.hud_fid;
  g_cap_owner_add = g_dynamic_base.capsule_owners;
  g_skill_entries = g_dynamic_base.skill_entries;
  g_skill_recs = g_dynamic_base.skill_records;
  {
    std::lock_guard<std::mutex> lk(g_trajes_mu);
    g_caras_traje = g_dynamic_base.trajes_cara;
  }
  g_unified_ids.clear();
  if (!g_dynamic_base.skc_blob.empty()) {
    const uint32_t hdr = g.U32(kSkcHdrPtr);
    if (hdr && g.U32(kSkcRecPtr) == hdr + g_dynamic_base.skc_start && !std::memcmp(g.P(hdr), "#SKC", 4)) {
      g.Write(hdr, g_dynamic_base.skc_blob.data(), uint32_t(g_dynamic_base.skc_blob.size()));
    }
  }
  if (rex::cvar::Query<bool>("dbz3_roster_sin_fugas")) {   // SLOTS_PJ-12a: ya nadie mira los bloques de la pagina anterior
    std::vector<uint32_t> blocks;
    {
      std::lock_guard<std::mutex> lk(g_apply_mu);
      for (auto& [id, v] : g_apply_allocs) blocks.insert(blocks.end(), v.begin(), v.end());
      g_apply_allocs.clear();
    }
    for (uint32_t a : blocks) {
      if (a && g_memory) g_memory->SystemHeapFree(a);
    }
  }
  g_caps_done.store(false);
  ClearPickedCells();
}

// Una sola puerta para prestar plazas: rueda, rejilla, duelos lanzados, Another Road, heroe y online. `pins` conservan la
// suya; `w` trae los que piden una de las que quedan.
bool LoadDynamicWindow(Guest& g, const dbz3::ids::Window& w, const std::vector<dbz3::ids::ProxyBinding>& pins, bool reload) {
  if (w.last <= w.first && w.nuevos.empty()) return false;
  const size_t page_index = w.first / g_dynamic_page_size;
  std::vector<dbz3::ids::LogicalId> ids;
  ids.reserve(w.nuevos.size());
  for (size_t k : w.nuevos) ids.push_back(g_pending_dynamic_characters[k].logical_id);
  const auto bindings = g_logical_ids.BindPage(ids, pins);
  if (!bindings) return false;
  // BindPage is transactional. Only now is it safe to release the old page and its picks.
  const uint64_t heroe = g_hero_roster_binding.load();
  std::array<std::pair<int, int>, 8> torneo;   // humanos del Torneo {plaza, anfitrion}: la recarga borra las elecciones
  for (size_t h = 0; h < torneo.size(); ++h) torneo[h] = {g_torneo_pick[h].id.load(), g_torneo_pick[h].host.load()};
  if (reload) RestoreDynamicBase(g);
  for (const auto& p : pins)   // quien conserva la plaza conserva la eleccion
    for (size_t h = 0; h < torneo.size(); ++h)
      if (torneo[h].first == int(p.guest)) g_torneo_pick[h].id = torneo[h].first, g_torneo_pick[h].host = torneo[h].second;
  for (const auto& p : pins)   // el moveset prestado al heroe sigue en su plaza
    if ((heroe >> 8) == p.logical && (heroe & 255) == p.guest) g_hero_roster_binding.store(heroe);
  for (size_t k = 0; k < bindings->size(); ++k) {
    const auto& binding = (*bindings)[k];
    const auto& source = g_pending_dynamic_characters[g_pending_index.at(binding.logical)];
    toml::table guest_config = source.config;
    guest_config.insert_or_assign("id", int64_t(binding.guest));
    ApplyCharacter(g, guest_config, source.mod);
    if (const auto tr = g_pending_dynamic_costumes.find(binding.logical); tr != g_pending_dynamic_costumes.end()) {
      for (toml::table traje : tr->second) {
        traje.insert_or_assign("id", int64_t(binding.guest));
        ApplyCharacter(g, traje, source.mod);
      }
    }
    REXLOG_INFO("dbz3 roster: id logico {} -> proxy guest {} (pagina {})", binding.logical, binding.guest, page_index);
  }
  g_window_first.store(int(w.first));
  g_window_last.store(int(w.last));
  g_dynamic_page_current.store(int(page_index));
  REXCVAR_SET(dbz3_dynamic_roster_page, int32_t(page_index));
  forms::RememberRosterPage(int(page_index));
  g_caps_done.store(false);
  EnsureCapsules();
  return true;
}

auto PinnedIn(const std::vector<dbz3::ids::ProxyBinding>& pins) {
  return [&pins](size_t i) {
    return std::any_of(pins.begin(), pins.end(),
                       [&](const auto& p) { return p.logical == g_pending_dynamic_characters[i].logical_id; });
  };
}
size_t RoomFor(const std::vector<dbz3::ids::ProxyBinding>& pins) {
  return g_dynamic_capacity > pins.size() ? g_dynamic_capacity - pins.size() : 0;
}

// El personaje `index` de la lista, con sus vecinos de pagina si caben.
bool LoadDynamicCharacter(Guest& g, size_t index, const std::vector<dbz3::ids::ProxyBinding>& pins) {
  const size_t total = g_pending_visibles, sitio = RoomFor(pins);
  if (!sitio || index >= g_pending_dynamic_characters.size()) return false;
  if (index >= total) {   // oculto: una plaza para el y el resto de la pagina que se ve
    auto w = dbz3::ids::WindowFrom(total, std::min(total, size_t(g_window_first.load())), sitio - 1, PinnedIn(pins));
    w.nuevos.push_back(index);
    return LoadDynamicWindow(g, w, pins, true);
  }
  auto w = dbz3::ids::WindowFrom(total, index / g_dynamic_page_size * g_dynamic_page_size, sitio, PinnedIn(pins));
  if (index >= w.last) w = dbz3::ids::WindowFrom(total, index, sitio, PinnedIn(pins));
  return LoadDynamicWindow(g, w, pins, true);
}

// Con otra version del juego al otro lado, las paginas de siempre: los dos PC tienen que repartir igual.
bool LoadLegacyPage(Guest& g, int page, int delta, const std::vector<dbz3::ids::ProxyBinding>& pins) {
  const size_t total = g_pending_visibles;
  const size_t size = WideWheel() && total > g_dynamic_capacity ? std::max<size_t>(g_dynamic_capacity, 11) - 10 : g_dynamic_capacity;
  const int pages = int((total + size - 1) / size);
  if (page < 0) page = int((g_window_first.load() / int64_t(size) + delta + pages) % pages);
  const auto range = dbz3::ids::PageRangeFor(total, uint32_t(page), size);
  if (!range) return false;
  const auto anclado = PinnedIn(pins);
  size_t extra = pins.size(), last = range->first + range->count;
  for (size_t i = range->first; i < last; ++i) extra -= anclado(i);
  while (last > range->first && last - range->first + extra > g_dynamic_capacity) --last;
  dbz3::ids::Window w{range->first, last, {}};
  for (size_t i = w.first; i < last; ++i) if (!anclado(i)) w.nuevos.push_back(i);
  return LoadDynamicWindow(g, w, pins, true);
}

// La plaza del moveset del heroe, si la tiene.
void PinHero(std::vector<dbz3::ids::ProxyBinding>& pins) {
  const uint64_t b = g_hero_roster_binding.load();
  if ((b & 255) >= 64 || g_logical_ids.GuestForLogical(uint32_t(b >> 8)) != std::optional<uint8_t>(uint8_t(b & 255))) return;
  for (const auto& p : pins) if (p.logical == uint32_t(b >> 8)) return;
  pins.push_back({uint32_t(b >> 8), uint8_t(b & 255)});
}

// El montaje privado no se registra como personaje, extra ni opción de la rueda.
// Sólo Launch y el fin del duelo intercambian las tablas en el hilo del juego.
namespace {
struct TablasAR {
  uint32_t modelos = 0, bocas = 0;
  int numero = 0;
};
TablasAR normalAR, privadaAR;
uint32_t caraArmaduraAR = 0;
std::atomic<bool> activaAR{false};
std::atomic<int> indiceAR{0};
constexpr uint32_t filaAR = kChar96 + 8 * 96;
TablasAR LeerTablasAR(Guest& g) {
  return {g.U32(filaAR + 8), g.U32(filaAR + 12), g.U8(filaAR + 4)};
}
void PonerTablasAR(Guest& g, TablasAR t) {
  g.W32(filaAR + 8, t.modelos);
  g.W32(filaAR + 12, t.bocas);
  g.W8(filaAR + 4, uint8_t(t.numero));
}
void PrepararTrunksAR(Guest& g, const toml::table& t) {
  const auto f = Ints(t["modelos_ar"]);
  if (f.size() != 3 || f[0] == f[1] || f[1] != f[2] ||
      f[0] <= 0 || f[0] >= 65535 || f[1] <= 0 || f[1] >= 65535 ||
      !FidFits(f[0], WideWheel()) || !FidFits(f[1], WideWheel())) return;
  normalAR = LeerTablasAR(g);
  const int n = normalAR.numero;
  if (n < 3 || n >= 255 || !normalAR.modelos || !normalAR.bocas || g.U8(filaAR + 5) != 2) return;
  AppendCostume(g, 8, n, 0, uint32_t(f[0]));
  if (g.U8(filaAR + 4) != n + 1) return;
  AppendCostume(g, 8, n, 1, uint32_t(f[1]));
  privadaAR = LeerTablasAR(g);
  PonerTablasAR(g, normalAR);
  indiceAR = n;
  const auto cara = Int(t["cara_ar"], -1);
  if (cara >= 3990 && cara < 65535 && n < 32 && FidFits(cara, WideWheel())) {
    std::error_code ec;
    const auto ruta = ModsRoot() / "_roster/us/data_cmn.afs" / std::to_string(cara) / "geom.bin";
    if (std::filesystem::file_size(ruta, ec) > 0 && !ec) caraArmaduraAR = uint32_t(cara);
  }
  REXLOG_INFO("dbz3 AR: traje de Trunks privado indice {}", n);
}
}
int IndiceTrunksAR() { return indiceAR.load(); }
bool TrunksARActivo() { return activaAR.load(); }
bool ActivarTrunksAR(int traje) {
  if (!g_memory || activaAR || traje < 3 || traje != indiceAR || std::getenv("DBZ3_TEST_TRAJES") ||
      dbz3::net::Session::Get().link() != dbz3::net::Link::kIdle) return false;
  Guest g(g_memory);
  const auto actual = LeerTablasAR(g);
  if (actual.numero != traje || actual.modelos != normalAR.modelos || actual.bocas != normalAR.bocas) return false;
  PonerTablasAR(g, privadaAR);
  activaAR = true;
  return true;
}
#include "another_road/remate21.inl"

void RestaurarTrunksAR() {
  CerrarRemateAR();
  if (!activaAR.exchange(false)) return;
  Guest g(g_memory);
  PonerTablasAR(g, normalAR);
}

// Un reparto montado puede seguir conteniendo una fuente desactivada.
// Una clave ausente es valida en paquetes autocontenidos y mods propios.
static void FilterDisabledSources(toml::table& doc, const std::unordered_set<std::string>& disabled) {
  auto* rows = doc["personaje"].as_array();
  if (!rows || disabled.empty()) return;
  for (size_t i = rows->size(); i > 0; --i) {
    const auto* t = (*rows)[i - 1].as_table();
    if (!t) continue;
    const auto key = (*t)["mod_rueda"].value<std::string>();
    if (key && disabled.contains(*key)) rows->erase(rows->begin() + (i - 1));
  }
}

// Si este documento vuelve a definir una ficha de otro mod, sus trajes
// tampoco pertenecen al ganador. Un mod solo de trajes sigue siendo valido.
static void ApplyRosterCharacters(Guest& g, const toml::array& rows, const std::string& mod) {
  std::unordered_set<int64_t> conflicts;
  for (const auto& e : rows) {
    const auto* t = e.as_table();
    if (!t || (*t)["traje_formas"].as_array()) continue;
    const auto id = Int((*t)["id"], -1);
    if (id < 0 || id > INT32_MAX) continue;
    const bool taken = id >= dbz3::ids::kFirstLogicalId
                           ? g_logical_ids.Find(uint32_t(id)) != nullptr
                           : (*t)["celda"].value_or(false) && HasFixedCell(id);
    if (taken && conflicts.insert(id).second)
      REXLOG_WARN("dbz3 roster [{}]: id {} ya asignado, se omite la ficha repetida con sus trajes", mod, id);
  }
  for (const auto& e : rows) {
    const auto* t = e.as_table();
    if (t && !conflicts.contains(Int((*t)["id"], -1))) ApplyCharacter(g, *t, mod);
  }
}

void ApplyAtLaunch(rex::memory::Memory* memory) {
  // La imagen previa puede haber dejado de existir. No desreferenciar sus tablas.
  if (dueloAR.cab) sdbh::RetirarRemateAR();
  dueloAR = {};
  remate = {};
  sombra = 0;
  indiceAR = 0;
  caraArmaduraAR = 0;
  activaAR = false;
  g_logical_ids.Reset();
  g_pending_dynamic_characters.clear();
  g_pending_index.clear();
  g_pending_visibles = 0;
  g_ocultos.clear();
  g_wheel_extras.clear();
  g_hero_roster_request = -1;
  g_hero_roster_binding = 0;
  for (auto& nombre : g_roster_nombre) nombre.clear();
  for (auto& z : g_identidad_z) z.clear();
  ClearOnlinePins();
  g_dynamic_page_abs = -1;
  g_dynamic_want_id = -1;
  g_window_first = g_window_last = 0;
  g_dynamic_capacity = 0;
  g_pending_dynamic_costumes.clear();
  g_dynamic_base = {};
  g_dynamic_page_current = 0;
  g_dynamic_page_delta = 0;
  g_dynamic_test_page_sent = false;
  g_dynamic_page_size = 0;
  ResetForms();
  for (auto& d : g_donor) d.store(-1);
  for (auto& o : g_ojos) o[0].store(-1);
  for (auto& c : g_extra_costumes) c.store(0);
  {
    std::lock_guard<std::mutex> lk(g_trajes_mu);
    for (auto& m : g_trajes_nombre) m.clear();
    for (auto& m : g_ojos_variantes) m.clear();
  }
  for (auto& c : g_costume_count) c.store(0);
  for (auto& c : g_obj_cel) c.store(false);
  g_cells.clear();
  g_selpos.clear();
  g_host_slot.clear();
  g_new_caps.clear();
  g_prilin_registro.store(0);
  g_prilin_base.store(0);
  g_cap_desc.clear();
  {
    std::lock_guard<std::mutex> lk(g_cap_nombre_mu);
    g_cap_nombre.clear();
  }
  g_hud_fid.clear();
  g_cap_owner_add.clear();
  g_caps_done.store(false);
  g_unified_on.store(false);
  g_unified_all = false;
  g_unified_desc = 0;
  g_unified_ids.clear();
  g_bank_redirect.clear();
  g_unlock.store(0);
  g_skill_entries.clear();
  g_skill_recs.clear();
  g_bu_rotulos = 0;
  {
    std::lock_guard<std::mutex> lk(g_apply_mu);   // SLOTS_PJ-12a: punteros de un arranque anterior
    g_apply_allocs.clear();
  }
  LoadCustomLists();
  if (!memory) return;
  Guest g(memory);
  g_memory = memory;
  // Imagen US/NA o EU/PAL (nucleo dual): mismas tablas de .data; las de .rdata movidas.
  const bool eu = std::memcmp(g.P(kSignatureEu), "_charasel.cpp", 13) == 0;
  if ((!eu && std::memcmp(g.P(kSignature), "_charasel.cpp", 13) != 0) ||
      std::memcmp(g.P(g.U32(kChar96 + 22 * 96)), "GULDO", 5) != 0) {
    REXLOG_INFO("dbz3 roster: imagen desconocida: sin extension de plantilla");
    return;
  }
  dbz3::g_guest_eu = eu;
  kSlotToId = dbz3::GuestAddr(0x82020618, 0x82020620);
  kSlotToIdB = dbz3::GuestAddr(0x82021470, 0x82021460);
  kSlotToIdC = dbz3::GuestAddr(0x82024760, 0x82024778);
  kIdToSlot = dbz3::GuestAddr(0x82020668, 0x82020670);
  REXLOG_INFO("dbz3 roster: imagen {}", eu ? "EU/PAL" : "US/NA");
  InitializeForms();
  std::error_code ec;
  // ISO sin la copia iso_datos (fallo de copia / poco espacio): los overrides de data_usi/data_cmn no se sirven, y
  // las casillas nuevas saldrian en blanco y el juego caeria al pisarlas. El launcher ya avisa de "sin mods".
  const std::string iso = REXCVAR_GET(dbz3_iso_path);
  const bool sin_overrides = !iso.empty() && std::filesystem::is_regular_file(iso, ec) && !dbz3::settings::IsoDataCacheValid();
  if (sin_overrides) REXLOG_WARN("dbz3 roster: ISO sin copia de datos para mods: no se anaden casillas nuevas");
  struct LoadedRoster {
    std::string mod;
    toml::table doc;
  };
  std::vector<LoadedRoster> rosters;
  const auto mods = ListMods(false);
  std::unordered_set<std::string> disabled;
  for (const auto& info : mods) if (!info.enabled) disabled.insert(info.name);
  for (const auto& info : mods) {
    if (sin_overrides) break;
    if (!info.enabled) continue;
    // ListMods devuelve UTF-8 tambien en Windows (tildes y nombres no latinos).
    const auto file = ModsRoot() / std::u8string(info.name.begin(), info.name.end()) / "roster.toml";
    if (!std::filesystem::is_regular_file(file, ec)) continue;
    std::ifstream in(file, std::ios::binary);
    if (!in) {
      REXLOG_WARN("dbz3 roster [{}]: no se pudo abrir roster.toml", info.name);
      continue;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    toml::table doc;
    try {
      doc = toml::parse(ss.str());
    } catch (const toml::parse_error& e) {
      REXLOG_ERROR("dbz3 roster [{}]: roster.toml invalido: {}", info.name, e.description());
      continue;
    }
    if (info.name == "_roster") FilterDisabledSources(doc, disabled);
    // La etiqueta en combate se busca en la ficha de habilidades (#SCM 13).
    // Solo el elenco montado conoce el orden de las parejas de imagenes añadidas.
    if (info.name == "_roster" && g_memory) {
      const auto extra = Ints(static_cast<const toml::table&>(doc)["bu_rotulos"]);
      if (!extra.empty() && extra.size() <= 117 &&
          std::all_of(extra.begin(), extra.end(), [](auto c) { return c > 0 && c < 187; })) {
        Guest mem(g_memory);
        const uint32_t src = mem.U32(kSkillRecs + 4 * 30);  // Super Bu, indice 29 + 1
        if (src && mem.U32(src) == 13 && mem.U32(src + 4) && mem.U8(src + 12) == 10 && !mem.U8(src + 13)) {
          const uint32_t n = 10 + uint32_t(extra.size());
          if (const uint32_t rec = mem.Alloc(16 + 2 * n + 4)) {
            std::memcpy(mem.P(rec), mem.P(src), 16);
            std::memcpy(mem.P(rec + 16), mem.P(mem.U32(src + 4)), 20);
            mem.W32(rec + 4, rec + 16);
            mem.W8(rec + 12, uint8_t(n));
            for (size_t j = 0; j < extra.size(); ++j) mem.W16(rec + 36 + 2 * uint32_t(j), uint16_t(extra[j]));
            g_bu_rotulos = rec;
            REXLOG_INFO("dbz3 roster: Super Bu: {} rotulos de absorcion", extra.size());
          }
        }
      }
    }
    dbz3::limites::ActivarTrajes(doc);
    rosters.push_back({info.name, std::move(doc)});
  }
  // roster_build.py solo emite IDs de pagina (>= 64) con mas personajes que casillas: ese caso enciende las paginas solo.
  for (const auto& roster : rosters) {
    if (auto* arr = roster.doc["personaje"].as_array()) {
      for (auto& e : *arr) {
        auto* t = e.as_table();
        if (!t) continue;
        if (Int((*t)["id"], -1) >= dbz3::ids::kFirstLogicalId) REXCVAR_SET(dbz3_dynamic_roster, true);
        // Muchos trajes o personajes pasan de 8192 recursos: antes se perdian sin aviso en pantalla.
        if (!REXCVAR_GET(dbz3_rueda_sin_topes) && !g_rueda_sin_topes_sola && CampoQueNoCabe(*t)) {
          g_rueda_sin_topes_sola = true;
          REXLOG_INFO("dbz3 roster [{}]: mas de {} recursos: rueda sin topes encendida sola", roster.mod, kNarrowEntries);
        }
      }
    }
  }
  // Reserve every legacy guest index before assigning any logical ID, so the
  // result does not depend on whether its mod sorts before/after a legacy mod.
  size_t personajes = 0, con_escena = 0;
  for (const auto& roster : rosters) {
    if (auto* arr = roster.doc["personaje"].as_array()) {
      for (auto& e : *arr) {
        if (auto* t = e.as_table()) {
          const int64_t id = Int((*t)["id"], -1);
          if (id >= 0 && id < kIds) g_logical_ids.ReserveGuestId(uint32_t(id));
          ++personajes;
          if (!(*t)["escenas_heroes"].value_or(std::string{}).empty()) ++con_escena;
        }
      }
    }
  }
  // El montador solo escribe escenas_heroes con la opcion encendida: activarla despues no basta.
  if (REXCVAR_GET(dbz3_sdbh_escenas) && personajes && !con_escena &&
      dbz3::sdbh::EsperaEscenas(ModsRoot(), mods))
    REXLOG_WARN("dbz3 Heroes: reparto sin escenas ({} personajes, 0 escenas_heroes): reconstruir el reparto con dbz3_sdbh_escenas encendida", personajes);
  for (auto& roster : rosters) {
    const std::string& mod = roster.mod;
    toml::table& doc = roster.doc;
    if (auto* arr = doc["personaje"].as_array()) ApplyRosterCharacters(g, *arr, mod);
    if (auto* arr = doc["capsula"].as_array()) {
      for (auto& e : *arr) {
        if (auto* t = e.as_table()) ReadCapsule(*t, mod);
      }
    }
    if (auto* arr = doc["parche"].as_array()) {
      for (auto& e : *arr) {
        if (auto* t = e.as_table()) ApplyPatch(g, *t, mod);
      }
    }
    if (auto* t = doc["forma_unica"].as_table()) ReadUnified(*t, mod, mod != "_forma_unica");
  }
  // Step 1 proxy page: load at most the available cut guest rows. Logical IDs
  // remain in the host registry; copied TOML records are rewritten only in the
  // temporary guest view. L1/R1 can request a different page on the guest thread.
  if (REXCVAR_GET(dbz3_dynamic_roster) && !g_pending_dynamic_characters.empty()) {
    const auto ocultos = std::stable_partition(g_pending_dynamic_characters.begin(), g_pending_dynamic_characters.end(),
                                               [](const auto& c) { return c.config["celda"].value_or(false); });
    g_pending_visibles = size_t(ocultos - g_pending_dynamic_characters.begin());
    for (size_t i = 0; i < g_pending_dynamic_characters.size(); ++i) g_pending_index[g_pending_dynamic_characters[i].logical_id] = i;
    const size_t cell_room = g_cells.size() < size_t(kMaxVirtualCells) ? size_t(kMaxVirtualCells) - g_cells.size() : 0;
    if (WideWheel()) {
      // Conservar el reparto historico de proxies en red y local, incluso con escenas apagadas.
      for (const auto& c : g_pending_dynamic_characters) {
        if (!c.config["escenas_heroes"].is_string()) continue;
        for (auto id : dbz3::ids::kProxyCandidates) if (id < 44) g_logical_ids.ReserveGuestId(id);
        break;
      }
    }
    g_dynamic_capacity = std::min(cell_room, g_logical_ids.ProxyCapacity());
    // Los ya elegidos (hasta 2 equipos de 5) descuentan sitio al pasar pagina (WindowFrom), no de antemano.
    const size_t page_size = g_dynamic_capacity;
    g_dynamic_page_size = page_size;
    if (page_size) {
      g_wheel_extras.reserve(g_wheel_extras.size() + g_pending_visibles);
      for (size_t i = 0; i < g_pending_visibles; ++i) {
        const auto& c = g_pending_dynamic_characters[i];
        CatalogCell(c.config, c.mod, ReadCell(g, c.config, c.logical_id, Int(c.config["donante"], -1)), int(i / page_size));
      }
    }
    REXLOG_INFO("dbz3 roster: {} de pagina y {} ocultos sin plaza; {} plazas para prestar", g_pending_visibles,
                g_pending_dynamic_characters.size() - g_pending_visibles, page_size);
    CaptureDynamicBase(g);
    const int pages = DynamicRosterPageCount();
    int page_index = REXCVAR_GET(dbz3_dynamic_roster_page);
    if (page_index < 0) page_index = forms::RosterPagePreference();
    page_index = std::max(0, page_index);
    if (pages && page_index >= pages) page_index = 0;
    if (!pages && page_size) {
      REXLOG_INFO("dbz3 roster: solo ocultos, carga bajo demanda");
    } else if (page_size && LoadDynamicWindow(g, dbz3::ids::WindowFrom(g_pending_visibles, size_t(page_index) * page_size,
                                                                page_size, [](size_t) { return false; }), {}, false)) {
      REXLOG_INFO("dbz3 roster: pagina logica {}/{} activa", page_index + 1, std::max(1, pages));
    } else if (!page_size) {
      REXLOG_WARN("dbz3 roster: no hay proxies o casillas libres para la pagina logica {}", page_index);
    } else {
      REXLOG_WARN("dbz3 roster: pagina logica {} fuera del rango de {} entradas", page_index,
                  g_pending_dynamic_characters.size());
    }
  }
  for (const auto& roster : rosters)
    if (roster.mod == "_roster")
      if (const auto* t = roster.doc["ar_trunks20"].as_table()) {
        const auto fids = Ints((*t)["modelos_ar"]);
        const auto cmn = ModsRoot() / "_roster/us/data_cmn.afs";
        if (fids.size() == 3 && std::all_of(fids.begin(), fids.end(), [&](int64_t fid) {
              std::error_code error;
              const auto bytes = std::filesystem::file_size(cmn / std::to_string(fid) / "geom.bin", error);
              return !error && bytes > 0;
            }) && LeerFichaRemate(*t)) PrepararTrunksAR(g, *t);
      }
  // capsula unica: su nombre y su panel los hace el juego desde tus AFS (mods/_forma_unica, transformaciones.cpp)
  // para cada personaje con 2+ formas con capsula, con el banco de nombres que usa (los IDs >= 44, el de g_hud_fid)
  {
    std::vector<std::pair<int, uint32_t>> banks;
    for (int id = 0; id < kIds; ++id) {
      const uint32_t c372 = kChar372 + 372u * uint32_t(id);
      const uint32_t n = std::min<uint32_t>(g.U32(c372 + 0xD0), forms::kForms);
      int caps = 0;
      for (uint32_t f = 1; f < n; ++f) caps += g.U16(c372 + 212 + 20 * f) != 0;
      uint32_t fid = 0xFFFF;
      if (id < 44) {
        fid = g.U16(kHudFace + 2u * uint32_t(id));
      } else if (const auto it = g_hud_fid.find(uint32_t(id)); it != g_hud_fid.end()) {
        fid = uint32_t(it->second) & 0xFFFF;
      }
      // una plaza prestada a paginas cambia de personaje: la capsula unica (nombres fijados al arrancar) no le vale
      if (g_logical_ids.LogicalForGuest(uint32_t(id))) continue;
      if (caps >= 2 && fid && fid != 0xFFFF) banks.emplace_back(id, fid);
    }
    if (dbz3::formas::PrepareNamesMod(banks, RosterStamp())) {
      rex::filesystem::AfsResetModCache();   // el guest aun no ha leido nada
      EscaneoSinFuentes();
      g_bank_redirect.clear();
      std::ifstream in(ModsRoot() / "_forma_unica" / "roster.toml", std::ios::binary);
      std::stringstream ss;
      ss << in.rdbuf();
      try {
        const toml::table doc = toml::parse(ss.str());
        if (auto* t = doc["forma_unica"].as_table()) ReadUnified(*t, "_forma_unica");
      } catch (const toml::parse_error& e) {
        REXLOG_ERROR("dbz3 roster [_forma_unica]: roster.toml invalido: {}", e.description());
      }
    }
  }
  if (!g_cells.empty()) {
    // las casillas nuevas cambian temporalmente slot->ID y los retratos del slot
    // anfitrion mientras se procesa al jugador que esta en ellas (select_ext.cpp)
    for (uint32_t a : {kSlotToId, kSlotToIdB, kSlotToIdC, kPortraits}) g.MakeWritable(a, 0x200);
    REXLOG_INFO("dbz3 roster: {} casillas nuevas en la rueda del select", g_cells.size());
  }
  EnsureCapsules();
  if (g_logical_ids.size()) {
    REXLOG_INFO("dbz3 roster: {} IDs logicos registrados; {} enlazados a proxies guest en la pagina inicial",
                g_logical_ids.size(), g_logical_ids.active_bindings().size());
  }
}

bool DynamicRosterEnabled() { return REXCVAR_GET(dbz3_dynamic_roster); }
int DynamicRosterPage() { return g_dynamic_page_current.load(); }
int DynamicRosterPageCount() {
  if (!DynamicRosterEnabled() || !g_dynamic_page_size || !g_pending_visibles) return 0;
  return int((g_pending_visibles + g_dynamic_page_size - 1) / g_dynamic_page_size);
}
void RequestDynamicRosterPage(int delta) {
  if (!delta || DynamicRosterPageCount() <= 1) return;
  g_dynamic_page_delta.store(delta > 0 ? 1 : -1);
}
void RequestDynamicRosterPageAbs(int page) { g_dynamic_page_abs.store(page); }
void RequestDynamicRosterId(int logical) { g_dynamic_want_id.store(logical); }
void DynamicRosterRange(int& first, int& last, int& total) {
  first = g_window_first.load() + 1;
  last = g_window_last.load();
  total = int(g_pending_visibles);
}
bool IsLogicalRosterId(int id) { return id >= int(dbz3::ids::kFirstLogicalId) && g_logical_ids.Find(uint32_t(id)); }
int ActiveGuestForLogical(int logical) {
  const auto slot = logical >= 64 ? g_logical_ids.GuestForLogical(uint32_t(logical)) : std::nullopt;
  return slot ? int(*slot) : -1;
}
int OnlineWireId(int guest) {
  const auto l = guest >= 0 ? g_logical_ids.LogicalForGuest(uint32_t(guest)) : std::nullopt;
  return l ? int(*l) : guest;
}
// Plaza de un ID del protocolo. Mismo orden de llamadas en los dos PC (lado 1 y lado 2) = misma plaza en los dos.
int OnlineGuestId(int wire) {
  if (wire < int(dbz3::ids::kFirstLogicalId)) return wire;
  if (WideWheel() && !IsLogicalRosterId(wire)) return -1;
  std::lock_guard<std::mutex> lock(g_online_pins_mu);
  for (const auto& p : g_online_pins)
    if (int(p.logical) == wire) return p.guest;
  for (auto it = dbz3::ids::kProxyCandidates.rbegin(); it != dbz3::ids::kProxyCandidates.rend(); ++it) {
    const uint8_t guest = *it;
    if (g_logical_ids.IsReserved(guest)) continue;
    if (std::any_of(g_online_pins.begin(), g_online_pins.end(), [&](const auto& p) { return p.guest == guest; })) continue;
    g_online_pins.push_back({uint32_t(wire), guest});
    REXLOG_INFO("dbz3 roster: online: id {} -> plaza {}", wire, int(guest));
    return guest;
  }
  return -1;
}
void ClearOnlinePins() {
  std::lock_guard<std::mutex> lock(g_online_pins_mu);
  if (!g_online_pins.empty()) REXLOG_INFO("dbz3 roster: online: {} plaza(s) anclada(s) liberada(s)", g_online_pins.size());
  g_online_pins.clear();
}
int64_t LogicalForProxy(int guest) {   // L: -1 si no es un proxy del roster dinamico
  const auto l = guest >= 0 ? g_logical_ids.LogicalForGuest(uint32_t(guest)) : std::nullopt;
  return l ? int64_t(*l) : -1;
}
int HudFace(int id) {
  if (const int64_t l = IsLogicalRosterId(id) ? int64_t(id) : LogicalForProxy(id); l >= 0) {
    const auto it = g_pending_index.find(uint32_t(l));
    return it == g_pending_index.end() ? -1 : int(g_pending_dynamic_characters[it->second].config["hud_cara"].value_or(int64_t(-1)));
  }
  // las fijas; con paginas, g_skill_entries se rehace al cambiar y esta copia no
  for (const auto& e : g_dynamic_base.ready ? g_dynamic_base.skill_entries : g_skill_entries)
    if (int(e.id) == id) return e.hud;
  return -1;
}
int PoseSelectOf(int guest) {   // codigo de pose del select (#CSK 3882) del personaje que ocupa este proxy, o -1
  const int64_t l = LogicalForProxy(guest);
  if (l < 0) return -1;
  const auto it = g_pending_index.find(uint32_t(l));
  if (it == g_pending_index.end()) return -1;
  const toml::table& t = g_pending_dynamic_characters[it->second].config;
  return int(Int(t["pose_select"], -1));
}
std::vector<int> HeroRosterIds() {
  std::vector<int> ids;
  if (!DynamicRosterPageCount()) return ids;
  ids.reserve(g_pending_visibles);
  for (const auto& entry : WheelExtras())
    if (entry.page >= 0) ids.push_back(entry.id);
  return ids;
}
const Oculto* OcultoPorNombre(const std::string& nombre) {
  const auto it = g_ocultos.find(nombre);
  return it == g_ocultos.end() ? nullptr : &it->second;
}
int LogicoPorNombre(const std::string& nombre) {
  for (const auto& c : g_pending_dynamic_characters)
    if (c.config["nombre"].value_or(std::string()) == nombre) return int(c.logical_id);
  return -1;
}
int IdPorClave(const std::string& clave) {
  if (clave.empty()) return -1;
  if (const int id = IdPorNombre(clave); id >= 0) return id;
  if (const int id = LogicoPorNombre(clave); id >= 0) return id;
  for (const auto& c : g_pending_dynamic_characters)
    if (c.config["mod_rueda"].value_or(std::string()) == clave) return int(c.logical_id);
  for (const auto& e : g_wheel_extras)
    if (e.mod == clave) return e.id;
  return -1;
}
std::string HeroRosterName(int logical) {
  if (const auto it = g_pending_index.find(uint32_t(logical)); it != g_pending_index.end())
    return NombreLocalizado(g_pending_dynamic_characters[it->second].config["nombre"].value_or(std::string("#") + std::to_string(logical)));
  return {};
}
void RequestHeroRosterId(int logical) { g_hero_roster_request.store(logical); }
int HeroRosterGuest(int logical) {
  const auto binding = g_hero_roster_binding.load();
  return logical >= 64 && (binding >> 8) == uint32_t(logical) && (binding & 255) < 64 ? int(binding & 255) : -1;
}
bool HeroRosterAnswered(int logical) {
  return logical >= 64 && (g_hero_roster_binding.load() >> 8) == uint32_t(logical);
}
void ProcessHeroRosterRequest() {
  const int id = g_hero_roster_request.exchange(-1);
  if (id < 64 || HeroRosterAnswered(id) || !DynamicRosterEnabled() || !g_dynamic_page_size || !g_dynamic_base.ready || !g_memory) return;
  const auto it = g_pending_index.find(uint32_t(id));
  if (it == g_pending_index.end()) return;
  if (!g_logical_ids.GuestForLogical(uint32_t(id))) {
    Guest g(g_memory);
    if (!LoadDynamicCharacter(g, it->second, {})) return;
    forms::ClearMembers();
  }
  uint8_t result = 255;
  if (const auto slot = g_logical_ids.GuestForLogical(uint32_t(id))) {
    Guest g(g_memory);
    const auto fid = g.U32(kChar372 + uint32_t(*slot) * 372);
    if (fid && fid != 0xFFFFFFFFu) result = *slot;
  }
  g_hero_roster_binding.store((uint64_t(uint32_t(id)) << 8) | result);
}

// Una campana puede necesitar mas de dos IDs simultaneos.
int BindForStory(int logical, const std::vector<int>& conservar) {
  if (logical < 64 || !DynamicRosterEnabled() || !g_dynamic_base.ready || !g_memory || !g_dynamic_page_size) return -1;
  const auto it = g_pending_index.find(uint32_t(logical));
  if (it == g_pending_index.end()) return -1;
  if (!g_logical_ids.GuestForLogical(uint32_t(logical))) {
    std::vector<dbz3::ids::ProxyBinding> pins;   // el otro luchador conserva su plaza al cambiar de pagina
    auto anclar = [&](int id) {
      if (id < 64 || id == logical) return;
      if (const auto slot = g_logical_ids.GuestForLogical(uint32_t(id)); slot &&
          std::none_of(pins.begin(), pins.end(), [&](const auto& p) { return p.guest == *slot; }))
        pins.push_back({uint32_t(id), *slot});
    };
    for (int id : conservar) anclar(id);
    for (const auto& p : g_torneo_pick) {
      const int guest = p.id.load();
      if (guest >= 0 && guest < 64) anclar(OnlineWireId(guest));
    }
    Guest g(g_memory);
    PinHero(pins);
    if (!LoadDynamicCharacter(g, it->second, pins)) return -1;
    forms::ClearMembers();
  }
  const auto slot = g_logical_ids.GuestForLogical(uint32_t(logical));
  if (!slot) return -1;
  Guest g(g_memory);
  const auto fid = g.U32(kChar372 + uint32_t(*slot) * 372);
  if (!fid || fid == 0xFFFFFFFFu) return -1;
  REXLOG_INFO("dbz3 roster: hub: id logico {} -> plaza {}", logical, int(*slot));
  return int(*slot);
}

int BindLogicalForLaunch(int logical, int conservar) {
  return BindForStory(logical, {conservar});
}

bool ProcessDynamicRosterPage(uint64_t& removed_proxy_mask, uint64_t& added_proxy_mask) {
  removed_proxy_mask = added_proxy_mask = 0;
  const int pages = DynamicRosterPageCount();
  if (!pages || !g_dynamic_base.ready || !g_memory) return false;
  // Con una sola pagina un oculto o un anclaje puede haber desplazado al solicitado.
  // En red sigue vigente el protocolo de paginas, sin peticiones locales por ID.
  if (pages == 1 && g_dynamic_want_id.load() < 0) return false;
  // L: DBZ3_TEST_DYNAMIC_ROSTER_PAGE_TRAS_ELEGIR=1 espera a que P1 tenga un port elegido (prueba del pin)
  const bool wait_pick = std::getenv("DBZ3_TEST_DYNAMIC_ROSTER_PAGE_TRAS_ELEGIR") && g_pick_id[0].load() < 0;
  if (const char* test_page = std::getenv("DBZ3_TEST_DYNAMIC_ROSTER_PAGE");
      test_page && !wait_pick && !g_dynamic_test_page_sent.load()) {
    if (!g_dynamic_test_page_sent.exchange(true)) {
      const int wanted = std::clamp(std::atoi(test_page), 0, pages - 1);
      const int current = g_dynamic_page_current.load();
      if (wanted != current) g_dynamic_page_delta.store(wanted > current ? 1 : -1);
    }
  }
  const int abs_page = g_dynamic_page_abs.exchange(-1);
  const int delta = g_dynamic_page_delta.exchange(0);
  const int want = g_dynamic_want_id.exchange(-1);
  const auto wanted_at = g_pending_index.find(uint32_t(want));
  const bool by_id = want >= 0 && wanted_at != g_pending_index.end() && !g_logical_ids.GuestForLogical(uint32_t(want));
  if (!delta && abs_page < 0 && !by_id) return false;
  const bool online = dbz3::net::Session::Get().active();
  if (pages == 1 && (online || !by_id)) return false;
  if (online && !delta && abs_page < 0) return false;

  const uint64_t old_mask = g_logical_ids.ActiveProxyMask();
  Guest g(g_memory);
  // L: pin - los personajes ya elegidos (P1/P2 y miembros de Tag Team) conservan su proxy
  std::vector<dbz3::ids::ProxyBinding> pins;
  int saved_pick[2], saved_host[2];
  for (int k = 0; k < 2; ++k) {
    saved_pick[k] = g_pick_id[k].load();
    saved_host[k] = g_pick_host[k].load();
  }
  auto add_pin = [&](int guest) {
    const auto logical = guest >= 0 ? g_logical_ids.LogicalForGuest(uint32_t(guest)) : std::nullopt;
    if (!logical) return;
    for (const auto& p : pins) if (p.guest == guest) return;
    pins.push_back({*logical, uint8_t(guest)});
  };
  if (std::getenv("DBZ3_TEST_PIN_FORCE") && saved_pick[0] < 0 && !g_logical_ids.active_bindings().empty()) {   // L: prueba sin navegar
    saved_pick[0] = g_logical_ids.active_bindings().front().guest;
    saved_host[0] = 0;
    REXLOG_INFO("dbz3 roster: [prueba] eleccion forzada del lado 1 = proxy {}", saved_pick[0]);
  }
  if (online) {
    // online los anclados son los mismos en los dos PC: el resto de lo elegido sale del mando comun, no de cada PC
    {
      std::lock_guard<std::mutex> lock(g_online_pins_mu);
      for (const auto& p : g_online_pins) pins.push_back(p);
    }
    if (abs_page < 0) for (int k = 0; k < 2; ++k) add_pin(saved_pick[k]);
    if (abs_page >= 0) for (int k = 0; k < 2; ++k) saved_pick[k] = -1;
  } else {
    for (int k = 0; k < 2; ++k) add_pin(saved_pick[k]);
    for (int id : dbz3::ingame::TeamPickedIds()) add_pin(id);
    for (const auto& p : g_torneo_pick) add_pin(p.id.load());
    PinHero(pins);
  }
  if (std::getenv("DBZ3_NO_PIN")) pins.clear();   // L: solo para la prueba antes/despues del arreglo
  const size_t total = g_pending_visibles, sitio = RoomFor(pins);
  const size_t old_first = size_t(g_window_first.load()), old_last = size_t(g_window_last.load());
  bool ok;
  if (online && dbz3::net::Session::Get().cross_build()) {
    ok = LoadLegacyPage(g, abs_page >= 0 ? std::clamp(abs_page, 0, pages - 1) : -1, delta, pins);
  } else if (by_id && !online) {
    ok = LoadDynamicCharacter(g, wanted_at->second, pins);
  } else if (!sitio) {
    ok = false;
  } else {
    const auto anclado = PinnedIn(pins);
    const auto w = abs_page >= 0 ? dbz3::ids::WindowFrom(total, size_t(std::clamp(abs_page, 0, pages - 1)) * g_dynamic_page_size, sitio, anclado)
                   : delta > 0   ? dbz3::ids::WindowFrom(total, old_last < total ? old_last : 0, sitio, anclado)
                                 : dbz3::ids::WindowBefore(old_first ? old_first : total, sitio, anclado);
    ok = LoadDynamicWindow(g, w, pins, true);
  }
  if (!ok) {
    REXLOG_WARN("dbz3 roster: no se pudo cambiar de pagina ({} elegidos, {} plazas): se conserva {}-{}", pins.size(),
                g_dynamic_capacity, old_first + 1, old_last);
    return false;
  }
  for (int k = 0; k < 2; ++k) {   // RestoreDynamicBase borra los picks: se devuelven los que siguen anclados
    const bool pinned = std::any_of(pins.begin(), pins.end(), [&](const auto& p) { return p.guest == saved_pick[k]; });
    if (pinned || (WideWheel() && saved_pick[k] >= 0 && g_logical_ids.IsReserved(uint8_t(saved_pick[k]))))
      SetPickedCell(k, saved_pick[k], saved_host[k]);
  }
  for (const auto& p : pins) {   // L: verificacion: el anclado conserva su fila y su id logico
    const auto now = g_logical_ids.GuestForLogical(p.logical);
    REXLOG_INFO("dbz3 roster: anclado id logico {} proxy {} -> {}", p.logical, p.guest, now ? int(*now) : -1);
  }
  if (!pins.empty()) REXLOG_INFO("dbz3 roster: {} personaje(s) elegido(s) anclado(s) al cambiar de pagina", pins.size());
  const uint64_t new_mask = g_logical_ids.ActiveProxyMask();
  removed_proxy_mask = old_mask & ~new_mask;
  added_proxy_mask = new_mask & ~old_mask;
  // las plazas que se reutilizan olvidan su traje y su forma; los ya elegidos (anclados) y los nativos los conservan
  if (online) forms::ClearMembers();
  else for (int id = 0; id < 64; ++id)
    if ((old_mask >> id & 1) && std::none_of(pins.begin(), pins.end(), [&](const auto& p) { return p.guest == id; }))
      for (int k = 0; k < 2; ++k) forms::ForgetMember(k, id);
  REXLOG_INFO("dbz3 roster: anadidos {}-{} -> {}-{} de {} ({} anclados)", old_first + 1, old_last, g_window_first.load() + 1,
              g_window_last.load(), total, pins.size());
  return true;
}

// La tabla ID -> ficha (0x82324468) acaba en ID -1 y la lee sub_820E6D70 al empezar el
// combate: durante esa llamada se anaden tras ella las caras propias de trajes extra (g_caras_traje,
// antes para que ganen a la fila de un personaje nuevo) y las entradas de los personajes nuevos.
void SkillTable(bool push) {
  static std::vector<std::pair<uint32_t, uint32_t>> mascarasAR;
  static std::vector<uint8_t> saved;
  static uint32_t at = 0;
  static int depth = 0;
  if (!g_memory) return;
  Guest g(g_memory);
  if (push) {
    if (depth > 0) {   // ya puesta
      ++depth;
      return;
    }
    std::vector<std::array<uint32_t, 4>> filas;
    {
      std::lock_guard<std::mutex> lk(g_trajes_mu);
      filas.reserve(g_caras_traje.size() + g_skill_entries.size());
      for (const auto& c : g_caras_traje) filas.push_back({c.id, c.mask, c.fid, c.index});
    }
    for (const auto& e : g_skill_entries) filas.push_back({e.id, 0xFFu, uint32_t(e.hud), uint32_t(e.index)});
    const bool armadura = TrunksARActivo() && caraArmaduraAR;
    if (filas.empty() && !armadura) return;
    uint32_t t = 0;
    while (t < 256 && g.U32(kSkillTable + 16 * t) != 0xFFFFFFFFu) ++t;
    // Sólo durante esta consulta. Reservar un bit privado sin tocar los trajes normales,
    // incluso si la máscara nativa de Trunks incluía todos los bits.
    if (armadura && t + filas.size() + 1 < 256) {
      const auto bit = 1u << (IndiceTrunksAR() & 31);
      bool puesta = false;
      for (uint32_t i = 0; i < t; ++i) {
        const auto row = kSkillTable + 16 * i;
        if (g.U32(row) != 8) continue;
        if (!puesta) {
          filas.push_back({8u, bit, caraArmaduraAR, g.U32(row + 12)});
          REXLOG_INFO("dbz3 AR: cara de armadura {} traje {}", caraArmaduraAR, IndiceTrunksAR());
          puesta = true;
        }
        const auto mask = g.U32(row + 4);
        if (mask & bit) mascarasAR.emplace_back(row + 4, mask);
      }
    }
    if (filas.empty()) return;
    if (t >= 256 || t + filas.size() >= 256) return;   // no cabe: la tabla se queda como hoy
    at = kSkillTable + 16 * t;
    const uint32_t n = uint32_t(filas.size()) + 1;
    saved.assign(g.P(at), g.P(at) + 16 * n);
    std::vector<uint8_t> blk(16 * n);
    auto put = [&](size_t o, uint32_t v) {
      blk[o] = uint8_t(v >> 24); blk[o + 1] = uint8_t(v >> 16); blk[o + 2] = uint8_t(v >> 8); blk[o + 3] = uint8_t(v);
    };
    for (size_t k = 0; k < filas.size(); ++k) {
      put(16 * k, filas[k][0]);
      put(16 * k + 4, filas[k][1]);
      put(16 * k + 8, filas[k][2]);
      put(16 * k + 12, filas[k][3]);
    }
    std::memcpy(blk.data() + 16 * (n - 1), saved.data(), 16);   // el terminador original
    for (auto [p, mask] : mascarasAR) g.W32(p, mask & ~(1u << (IndiceTrunksAR() & 31)));
    g.Write(at, blk.data(), uint32_t(blk.size()));
    depth = 1;
  } else {
    if (depth <= 0 || --depth > 0) return;
    for (auto [p, mask] : mascarasAR) g.W32(p, mask);
    mascarasAR.clear();
    if (at && !saved.empty()) {
      g.Write(at, saved.data(), uint32_t(saved.size()));
      saved.clear();
      at = 0;
    }
  }
}

// Cara propia de un traje extra (g_caras_traje): fid de su hoja _HUD.amt y indice de ficha/retrato, o false si ese
// (id, traje) no tiene. El indice del traje es el mismo que usa sub_820E6D70: bit 0..31 del u32 de la mascara.
bool CaraTraje(uint32_t id, uint32_t traje, uint32_t* fid, uint32_t* index) {
  if (traje > 31) return false;
  const uint32_t bit = 1u << (traje & 31);
  std::lock_guard<std::mutex> lk(g_trajes_mu);
  for (const auto& c : g_caras_traje)
    if (c.id == id && (c.mask & bit)) {
      if (fid) *fid = c.fid;
      if (index) *index = c.index;
      return true;
    }
  return false;
}

// Registro de ficha k (= indice + 1): los propios (>= 1001) se sirven por el hueco 1.
uint32_t SkillRecordFor(uint32_t k) {
  if (k == 30 && g_bu_rotulos) return g_bu_rotulos;
  if (k < uint32_t(kVirtualSkill) + 1) return 0;
  const uint32_t i = k - uint32_t(kVirtualSkill) - 1;
  return i < g_skill_recs.size() ? g_skill_recs[i] : 0;
}

void SetSkillSlot1(uint32_t rec) {
  if (!g_memory) return;
  Guest g(g_memory);
  g.W32(kSkillRecs + 4, rec);
}

uint32_t SkillSlot1() {
  if (!g_memory) return 0;
  Guest g(g_memory);
  return g.U32(kSkillRecs + 4);
}

uint16_t CapsulaGemela(uint16_t cap) {
  const auto it = g_capsulas_gemelas.find(cap);
  return it == g_capsulas_gemelas.end() ? cap : it->second;
}

uint32_t CapsuleCount() {
  if (!g_memory) return 596;
  Guest g(g_memory);
  const uint32_t hdr = g.U32(kSkcHdrPtr);     // la copia ampliada vive en el heap del sistema
  if (hdr < 0x10000u || std::memcmp(g.P(hdr), "#SKC", 4) != 0) return 596;
  return std::min<uint32_t>(g.U32(hdr + 0x10), CatalogueLimit());
}

void OwnNewCapsules(uint32_t inventory) {
  if (!g_memory || !inventory || g_new_caps.empty()) return;
  Guest g(g_memory);
  for (const auto& [cid, rec] : g_new_caps) {
    if (cid < kInventorySize && g.U8(inventory + cid) == 0) g.W8(inventory + cid, 1);
  }
}

uint8_t UnifiedForms(int id) {
  if (!g_unified_on.load() || !g_memory || id < 0 || id >= kIds) return 0;
  EnsureCapsules();   // combate lanzado sin pasar por el select (HUB): la forma inicial se decide antes
  Guest g(g_memory);
  const uint32_t count = CapsuleCount();
  const uint32_t uid = forms::UnifiedId(id);
  const uint32_t recs = g.U32(kSkcRecPtr);
  if (uid >= count || recs < 0x10000u || !((g.U32(recs + kSkcRec * uid + (id < 32 ? 4 : 0)) >> (id & 31)) & 1))
    return 0;
  const int k = GroupableChain(g, recs, count, id, true);
  return uint8_t(((1u << (k + 1)) - 1) & ~1u);   // bits 1..k
}

uint32_t UnifiedListed(int id) {
  return std::bitset<8>(UnifiedForms(id)).count() >= 2 ? forms::UnifiedId(id) : 0;
}

namespace {
namespace estado = dbz3::net::f10;
static_assert(kInventorySize == estado::kInventoryLimit);
constexpr uint32_t kInventoryOffset = 0x2AFE9;
constexpr uint32_t CustomOffset(uint32_t id) { return 4928u + 4624u * id; }
static_assert(CustomOffset(37) + 14 <= kInventoryOffset);

// Copia local de los campos sustituidos, nunca se envia. La partida puede
// autoguardarse durante la sesion, antes de RestoreOnlineEstado.
struct LocalEstado {
  uint8_t* ui = nullptr;
  uint64_t teams = 0;
  size_t n = 0;
  std::array<uint8_t, kInventorySize> inventory{};
  std::array<std::array<uint8_t, 14>, estado::kCustomSlots> custom{};

  void RestoreRange(uint8_t* dst, uint32_t offset, uint32_t len) const {
    // Solo sustituir los campos contenidos en esta copia del serializador.
    auto restore = [&](uint32_t pos, const uint8_t* src, size_t size) {
      if (pos >= offset && uint64_t(pos) + size <= uint64_t(offset) + len)
        std::memcpy(dst + (pos - offset), src, size);
    };
    restore(kInventoryOffset, inventory.data(), n);
    for (unsigned id = 0; id < custom.size(); ++id)
      if (!(teams & (1ull << id))) restore(CustomOffset(id), custom[id].data(), 14);
  }
};
LocalEstado g_local_estado;
std::mutex g_estado_mu;
}  // namespace

bool SaveCustomList(uint32_t id, uint16_t out[7]) {   // lista Custom de la partida guardada (casilla = ID < 38)
  if (!g_memory || id >= 38) return false;
  Guest g(g_memory);
  const uint32_t lst = dbz3::GA(0x824BA110) + CustomOffset(id);
  for (uint32_t i = 0; i < 7; ++i) out[i] = uint16_t((g.U8(lst + 2 * i) << 8) | g.U8(lst + 1 + 2 * i));
  return true;
}

bool CaptureOnlineEstado(std::vector<uint8_t>& out, uint64_t teams) {
  if (!g_memory) return false;
  const auto count = CapsuleCount(), n = std::min(count, kInventorySize);
  if (!n) return false;
  Guest g(g_memory);
  const uint8_t* inv = g.P(dbz3::GA(0x824BA110) + kInventoryOffset);
  std::vector<uint8_t> data{1, uint8_t(n), uint8_t(n >> 8)};
  data.insert(data.end(), inv, inv + n);
  data.push_back(0);
  for (unsigned id = 0; id < estado::kCustomSlots; ++id) {
    if (teams & (1ull << id)) continue;
    uint16_t skills[7];
    if (!SaveCustomList(id, skills)) return false;
    const auto at = data.size();
    data.push_back(uint8_t(id));
    data.push_back(0);
    for (uint16_t skill : skills) {
      if (skill == 0 || skill == 0xFFFF) continue;
      if (skill >= count) return false;
      ++data[at + 1];
      data.push_back(uint8_t(skill));
      data.push_back(uint8_t(skill >> 8));
    }
    if (!data[at + 1]) data.resize(at);
    else ++data[3 + n];
  }
  if (!estado::SaveEstadoOk(data, count, teams)) return false;
  out.swap(data);
  return true;
}

bool ApplyOnlineEstado(const std::vector<uint8_t>& data, uint64_t teams) {
  if (!g_memory) return false;
  const auto count = CapsuleCount();
  estado::SaveEstado parsed;
  if (!estado::SaveEstadoOk(data, count, teams, &parsed) ||
      parsed.inventory.size() != std::min(count, kInventorySize)) return false;

  std::lock_guard<std::mutex> lock(g_estado_mu);
  auto& saved = g_local_estado;
  if (saved.ui) return false;
  Guest g(g_memory);
  auto* ui = g.P(dbz3::GA(0x824BA110));
  saved.ui = ui;
  saved.teams = teams;
  saved.n = parsed.inventory.size();
  std::memcpy(saved.inventory.data(), ui + kInventoryOffset, saved.n);
  for (unsigned id = 0; id < estado::kCustomSlots; ++id)
    std::memcpy(saved.custom[id].data(), ui + CustomOffset(id), 14);
  // A partir de aqui no se valida, no se asigna ni se llama al juego.
  std::memcpy(ui + kInventoryOffset, parsed.inventory.data(), saved.n);
  for (unsigned id = 0; id < estado::kCustomSlots; ++id) {
    if (teams & (1ull << id)) continue;
    uint8_t* list = ui + CustomOffset(id);
    for (uint16_t skill : parsed.custom[id]) {
      *list++ = uint8_t(skill >> 8);
      *list++ = uint8_t(skill);
    }
  }
  return true;
}

void RestoreOnlineEstado() {
  std::lock_guard<std::mutex> lock(g_estado_mu);
  auto& saved = g_local_estado;
  if (!saved.ui) return;
  saved.RestoreRange(saved.ui, 0, kInventoryOffset + kInventorySize);
  saved = {};
}

void GetCustomList(uint32_t id, uint16_t out[7]) {
  const uint32_t stored_id = g_logical_ids.LogicalForGuest(id).value_or(id);
  {
    std::lock_guard<std::mutex> lk(g_custom_mu);
    auto it = g_custom.find(stored_id);
    if (it != g_custom.end()) {
      std::copy(it->second.begin(), it->second.end(), out);
      return;
    }
  }
  std::fill(out, out + 7, uint16_t(0xFFFF));
  if (!g_memory || id >= uint32_t(kIds)) return;
  Guest g(g_memory);                  // su lista Normal (char96 +80)
  const uint32_t c96 = kChar96 + id * 96;
  const uint32_t n = std::min<uint32_t>((g.U8(c96 + 80) << 8) | g.U8(c96 + 81), 7);
  for (uint32_t k = 0; k < n; ++k) out[k] = uint16_t((g.U8(c96 + 82 + 2 * k) << 8) | g.U8(c96 + 83 + 2 * k));
}

void SetCustomList(uint32_t id, const uint16_t in[7]) {
  const uint32_t stored_id = g_logical_ids.LogicalForGuest(id).value_or(id);
  std::array<uint16_t, 7> a;
  std::copy(in, in + 7, a.begin());
  std::lock_guard<std::mutex> lk(g_custom_mu);
  auto it = g_custom.find(stored_id);
  if (it != g_custom.end() && it->second == a) return;
  g_custom[stored_id] = a;
  SaveCustomLists();
  REXLOG_INFO("dbz3 roster: lista Custom de capsulas del id logico {} (guest {}) guardada", stored_id, id);
}

bool SelectPos(uint32_t id, uint32_t player, uint32_t out[7]) {
  auto it = g_selpos.find(id);
  if (it == g_selpos.end() || player > 1) return false;
  for (uint32_t k = 0; k < 7; ++k) out[k] = it->second[7 * player + k];
  return true;
}

int HostSlotOf(uint32_t id) {
  auto it = g_host_slot.find(id);
  return it == g_host_slot.end() ? -1 : int(it->second);
}

dbz3::ficha98::Personaje PersonajeZ(int id) {
  if (id<0 || id>=kIds || g_identidad_z[id].empty()) return {};
  return {g_identidad_z[id],NombreLocalizado(g_roster_nombre[id]),id};
}
}  // namespace dbz3::roster

dbz3::ficha98::Personaje dbz3::ficha98::DelRoster(int id) {
  return dbz3::roster::PersonajeZ(id);
}
// #80. El serializador nativo copia por separado 38 listas de 14 B,
// registros de 4624 B y el inventario de 2048 B. Corregir solo su salida,
// sin intercambiar la partida viva ni interferir con el aislamiento del RNG.
DBZ3_HOOK_EU(sub_822F56C0) {
  if (ctx.lr < dbz3::GA(0x821D2BD8) || ctx.lr >= dbz3::GA(0x821D2F80)) {
    orig(ctx, base);
    return;
  }
  const uint32_t src = ctx.r4.u32, dst = ctx.r3.u32, len = ctx.r5.u32;
  orig(ctx, base);
  const uint32_t ui = dbz3::GA(0x824BA110);
  if (src < ui || (len != 14 && len != 4624 && len != 2048)) return;
  std::lock_guard<std::mutex> lock(dbz3::roster::g_estado_mu);
  const auto& saved = dbz3::roster::g_local_estado;
  if (saved.ui == base + ui) saved.RestoreRange(base + dst, src - ui, len);
}

// ---------------------------------------------------------------------------
// Hooks (US codegen + its EU/PAL twin, guest_region.h)
// ---------------------------------------------------------------------------

// Load-system init: r10 -> u32[r9] maximum file count per AFS partition
// (data_cmn 4000, data_usi 2720, adx 4560, lang 112, yah). The ADXF partition
// info buffer is sized from these; entries appended by mods (virtual AFS) need
// more room.
DBZ3_HOOK(sub_82083618, dbz3eu_sub_82083618) {
  const uint32_t n = ctx.r9.u32;
  const uint32_t arr = ctx.r10.u32;
  if (n > 0 && n < 16 && arr) {
    // 8216575C (EU 8216571C): 820837C8 reserva (n+142)*2 alineado
    // a 4; 821DCA14 suma un u16 por fichero desde +282. Reservar para
    // todos los fid de 16 bits en cmn e idioma; la cola no cambia.
    const bool wide = dbz3::roster::WideWheel();
    for (uint32_t i = 0; i < n; ++i) {
      const uint32_t v = REX_LOAD_U32(arr + 4 * i);
      const uint32_t entries = wide && i < 2 ? 65536 : 8192;
      if (v > 0 && v < entries) REX_STORE_U32(arr + 4 * i, entries);
    }
  }
  orig(ctx, base);
}

namespace dbz3::heroe {
uint64_t LuchadoresPremiados();   // heroe_recompensas.inl (R23 HER-06)
bool ColeccionVueltasOn();        // NHER4 (OFF de serie)
bool Rutas();
int VueltaRuta();
int VidaExtraDu();
}
// Select: builds the per-mode availability state (r3); +56 = u64 mask of
// unlocked character IDs. Roster characters are always available.
DBZ3_HOOK(sub_8217A1C0, dbz3eu_sub_8217A178) {
  dbz3::roster::EnsureCapsules();
  const uint32_t st = ctx.r3.u32;
  orig(ctx, base);
  const uint64_t extra = dbz3::roster::ExtraUnlockMask();
  if (extra && st) {
    REX_STORE_U64(st + 56, REX_LOAD_U64(st + 56) | extra);
  }
  // R23 HER-06: luchadores ganados como premio del Modo Heroe (solo suma bits; con dbz3_heroe_recompensas apagado, 0)
  if (const uint64_t prem = dbz3::heroe::LuchadoresPremiados(); prem && st) {
    const uint64_t antes = REX_LOAD_U64(st + 56);
    REX_STORE_U64(st + 56, antes | prem);
    REXLOG_INFO("dbz3 heroe: premio luchador: mascara del selector {:016X} -> {:016X}", antes, antes | prem);
  }
}

// Battle setup: r3 = selection (players at +16, 80 B each, u16 char ID at +16)
// copied into the battle config (*0x823D6CF4 + 1680). A hardcoded list of IDs
// (22-26, 31 = the cut characters, 66/67/74/75, 80-104) is replaced there by
// Goku (ID 0) with Goku's char96 +80/+82 data, before the per-player init
// (sub_821007E8). Roster characters keep their ID.
namespace {
constexpr uint32_t kBattleCfgPtr = 0x823D6CF4;
thread_local int t_sel_ids[4] = {-1, -1, -1, -1};
thread_local bool t_in_setup = false;
}  // namespace

namespace dbz3::campaigns {
int DuFighter(uint8_t* base);   // campaigns.cpp: el luchador de una campana (el Heroe en DU), -1 = el del juego
}
// Torneo Mundial, eleccion de participantes: al confirmar en la rueda guarda la casilla del humano obj+182 en su perfil
// y pasa al siguiente. Se guarda a la vez que personaje nuevo era (la casilla solo dice el anfitrion).
DBZ3_HOOK(sub_821AB150, dbz3eu_sub_821A9F38) {
  using namespace dbz3::roster;
  const uint32_t menu = REX_LOAD_U32(ctx.r3.u32 + 48), h = REX_LOAD_U8(menu + 182);
  orig(ctx, base);
  if (h >= g_torneo_pick.size() || REX_LOAD_U8(menu + 182) != h + 1) return;
  const uint32_t casilla = REX_LOAD_U16(menu + 2 * (h + 92));
  if (casilla >= 38) return;
  const int host = REX_LOAD_U16(kSlotToId + 2 * casilla);
  int id = PickedCellFor(0, host);
  if (id < 0) id = PickedCellFor(1, host);
  g_torneo_pick[h].id = id, g_torneo_pick[h].host = host;
  REXLOG_INFO("dbz3 roster: torneo: humano {} casilla {} (id {}) -> personaje nuevo {}", h + 1, casilla, host, id);
}

DBZ3_HOOK(sub_820FE668, dbz3eu_sub_820FE768) {
  const uint32_t sel = ctx.r3.u32;
  const bool du = dbz3::tag::du::Entrada(sel, uint32_t(ctx.lr), dbz3::g_guest_eu);
  // El ultimo combate de historia puede seguir anotado al cambiar de modo.
  const bool historia = du && dbz3::net::Session::Get().link() == dbz3::net::Link::kIdle &&
      !dbz3::ingame::TagTeamMode() && !dbz3::rpg::EquiposMision();
  const int du_f = historia ? dbz3::campaigns::DuFighter(base) : -1;
  const int slot = du_f >= 0 ? int(REX_LOAD_U8(dbz3::GA(0x824A58A0))) : -1;
  // Incluso en solitario se conserva la seleccion de la historia. EquipoDu decide el aliado.
  const bool personal = slot >= 0 && slot == dbz3::heroe::CasillaDu();
  if (du_f >= 0 && int(REX_LOAD_U16(sel + 32)) != du_f) {   // C3: el Heroe en DU
    REXLOG_INFO("dbz3 roster: combate de historia de una campana: jugador 1 = id {} (la seleccion decia {})", du_f, REX_LOAD_U16(sel + 32));
    REX_STORE_U16(sel + 32, uint16_t(du_f));
  }
  if (du_f >= 0 && dbz3::heroe::ColeccionVueltasOn() && dbz3::heroe::Rutas()) {
    if (const int extra = dbz3::heroe::VidaExtraDu(); extra > 0) {   // NHER4: +500 HP rival por vuelta extra en DU (sel+96 +36/+40)
      const uint32_t p2 = sel + 96;
      uint32_t hp_init = REX_LOAD_U32(p2 + 36);
      uint32_t hp_max = REX_LOAD_U32(p2 + 40);
      const uint32_t hp_cap = REX_LOAD_U32(p2 + 48);
      if (dbz3::heroe::rutas::AplicarVidaExtraDu(hp_init, hp_max, hp_cap, extra)) {
        REX_STORE_U32(p2 + 36, hp_init);
        REX_STORE_U32(p2 + 40, hp_max);
        REXLOG_INFO("dbz3 heroe: NHER4 vuelta {}: vida rival DU +{} -> {}/{}", dbz3::heroe::VueltaRuta(), extra, hp_init, hp_max);
      }
    }
  }
  // Fase 2: BeforeBattleSetup se ejecuta tras recuperar PickedCell.
  const bool torneo = REX_LOAD_U8(dbz3::GA(0x824BA110)) == 18;
  // Saliendo del cuadro (pantalla 17) los dos lados ya vienen puestos (sub_821A5A30, modos.cpp): la ultima eleccion de la
  // rueda es de un humano, no de un lado, y cambiaba a un COM original por el personaje nuevo del jugador.
  const bool del_cuadro = REX_LOAD_U8(dbz3::GA(0x824BA110)) == 17;
  for (uint32_t k = 0; sel && !personal && !del_cuadro && k < 2; ++k) {   // DU personal no viene de la rueda de VS
    const int now = int(REX_LOAD_U16(sel + 32 + 80 * k));
    int id = -1;
    if (torneo) {   // el lado lo da el cuadro (guardado 640 B antes de la pareja actual), no el orden de eleccion
      const dbz3::GA pareja = 0x824681C0;
      const int idx = int8_t(REX_LOAD_U8(pareja + k));
      if (idx >= 0 && idx < 32) id = dbz3::roster::TorneoPickFor(int16_t(REX_LOAD_U16(pareja - 640 + 20 * idx + 10)), now);
    } else {
      id = dbz3::roster::PickedCellFor(int(k), now);
    }
    if (id >= 0 && id != now) {
      REX_STORE_U16(sel + 32 + 80 * k, uint16_t(id));
      REXLOG_INFO("dbz3 roster: jugador {}: casilla nueva -> id {} (la seleccion decia {})", k + 1, id, now);
    }
  }
  for (uint32_t k = 0; sel && k < 4; ++k) {   // L: pin - traza de que personaje lleva cada lado
    const int id = int(REX_LOAD_U16(sel + 32 + 80 * k));
    if (const int64_t logical = dbz3::roster::LogicalForProxy(id); logical >= 0)
      REXLOG_INFO("dbz3 roster: combate: lado {} = proxy {} (id logico {})", k + 1, id, logical);
  }
  if (historia) {
    const auto pide = dbz3::whatif::EnCombate();
    if (const int t = pide.traje >= 0 ? pide.traje : du_f < 0 ? dbz3::whatif::Traje() : -1; t >= 0) REX_STORE_U16(sel + 34, uint16_t(t));
    if (pide.rival >= 0) REX_STORE_U16(sel + 112, uint16_t(pide.rival));
  }
  if (dbz3::net::Session::Get().link()==dbz3::net::Link::kIdle && !dbz3::ingame::TagTeamMode())
    dbz3::ficha98::Combate(base,sel,historia);
  dbz3::roster::EnsureCapsules();   // antes de repartir listas: sin el catalogo ampliado se descartan las capsulas nuevas
  // En DU la escena construye la selección sin pasar por las reglas de Héroe.
  // Hacer visible el equipo tanto al relevo como a la copia nativa del titular.
  dbz3::tag::du::Caps du_antes{}, du_con_equipo{};
  if (personal && du_f >= 44 && du_f < 64 && du_f == dbz3::heroe::IdPropio() &&
      dbz3::roster::FormSelectionRange(sel, 176, true)) {
    for (uint32_t k = 0; k < 8; ++k) du_antes[k] = REX_LOAD_U16(sel + 68 + 2*k);
    du_con_equipo = dbz3::tag::du::ConEquipo(du_antes, dbz3::heroe::EquipoDu(), dbz3::roster::CapsuleCount());
    if (du_antes != du_con_equipo) {
      for (uint32_t k = 0; k < 8; ++k) REX_STORE_U16(sel + 68 + 2*k, du_con_equipo[k]);
      REXLOG_INFO("dbz3 heroe DU: id {} capsulas de la escena {} -> {}", du_f, du_antes[0], du_con_equipo[0]);
    }
  }
  dbz3::tag::BeforeBattleSetup(base, sel, personal ? slot : -1, historia);   // despues de restaurar la casilla, antes de copiar a combate
  // La copia nativa tira las capsulas sin dueno: el numero antiguo de una capsula (partidas guardadas) llegaba al combate
  // vacio y la definitiva acababa en modo hiper. Se cambia aqui por la vigente, antes de copiar.
  for (uint32_t k = 0; sel && k < 4; ++k) {
    const uint32_t caps = sel + 68 + 80 * k;   // u16 cuantas + 7 u16
    const int n = std::clamp<int>(int16_t(REX_LOAD_U16(caps)), 0, 7);
    for (int j = 0; j < n; ++j) {
      const uint16_t cap = REX_LOAD_U16(caps + 2 + 2 * uint32_t(j)), g = dbz3::roster::CapsulaGemela(cap);
      bool esta = g == cap;
      for (int i = 0; i < n; ++i) esta |= REX_LOAD_U16(caps + 2 + 2 * uint32_t(i)) == g;
      if (esta) continue;
      REX_STORE_U16(caps + 2 + 2 * uint32_t(j), g);
      REXLOG_INFO("dbz3 roster: lado {}: capsula antigua {} -> {}", k + 1, cap, g);
    }
  }
  for (uint32_t k = 0; k < 4; ++k) {
    const int id = sel ? int(REX_LOAD_U16(sel + 32 + 80 * k)) : -1;
    t_sel_ids[k] = (id >= 0 && id < 64 && dbz3::roster::DonorOf(uint32_t(id)) >= 0) ? id : -1;
  }
  // Tras las reglas del HUB, PickedCell y BeforeBattleSetup. La CFG ya es la definitiva.
  if (sel == uint32_t(dbz3::GA(0x8245EFC0)) && dbz3::roster::TrunksARActivo() && !dbz3::ingame::TagTeamMode())
    dbz3::roster::ConfigurarRemateAR(sel);
  if (static const bool fix = std::getenv("DBZ3_FIX_A928") != nullptr; fix && sel) {   // C7: experimento (flags del struct de DU 0x8247A8E0)
    REXLOG_INFO("dbz3 carga-diag: A928 {:08X} A974 {:08X} -> 1 / 0", REX_LOAD_U32(0x8247A928u), REX_LOAD_U32(0x8247A974u));
    REX_STORE_U32(0x8247A928u, 1);
    REX_STORE_U32(0x8247A974u, 0);
  }
  t_in_setup = true;
  orig(ctx, base);
  t_in_setup = false;
  // La selección pertenece al mapa. No arrastrar técnicas a otro combate.
  if (du_antes != du_con_equipo) {
    for (uint32_t k = 0; k < 8; ++k) REX_STORE_U16(sel + 68 + 2*k, du_antes[k]);
  }
  if (static const bool diag = std::getenv("DBZ3_CARGA_DIAG") != nullptr; diag && sel) {   // C7: parametros de carga de un combate
    const uint32_t cfg = REX_LOAD_U32(kBattleCfgPtr);
    std::string w;
    for (uint32_t o = 0; o < 0x120; o += 4) w += fmt::format("{:08X} ", REX_LOAD_U32(sel + o));
    REXLOG_INFO("dbz3 carga-diag: tras orig: r3 {:08X} mgr {:08X} estado(+35128) {:08X} modo(+2018) {:08X}", ctx.r3.u32, REX_LOAD_U32(kBattleCfgPtr),
                REX_LOAD_U32(kBattleCfgPtr) ? REX_LOAD_U32(REX_LOAD_U32(kBattleCfgPtr) + 35128) : 0u,
                REX_LOAD_U32(kBattleCfgPtr) ? REX_LOAD_U32(REX_LOAD_U32(kBattleCfgPtr) + 2018) : 0u);
    REXLOG_INFO("dbz3 carga-diag: sel {:08X}: {}", sel, w);
    std::string c;
    if (cfg) for (uint32_t o = 320; o < 380; o += 4) c += fmt::format("{:08X} ", REX_LOAD_U32(cfg + o));
    REXLOG_INFO("dbz3 carga-diag: cfg {:08X} +320..: {}", cfg, c);
    std::string d;   // bloque de DU de la casilla del Heroe (36): estado de la historia en este instante
    for (uint32_t o = 0; o < 4624; o += 4) d += fmt::format("{:08X} ", REX_LOAD_U32(0x8247A9B0u + 128 + 4624 * 36 + o));
    REXLOG_INFO("dbz3 carga-diag: bloqueDU36: {}", d);
    auto vol = [&](const char* nom, uint32_t ini, uint32_t n) {   // volcado de una region de memoria del guest
      std::string t;
      for (uint32_t o = 0; o < n; o += 4) t += fmt::format("{:08X} ", REX_LOAD_U32(ini + o));
      REXLOG_INFO("dbz3 carga-diag: vol {} {:08X}: {}", nom, ini, t);
    };
    vol("mapa", 0x82479A60u, 0x4000);
    vol("du_est", 0x8234DC00u, 0x400);
    vol("du_glob", 0x8247A8E0u, 0x120);
    if (cfg) vol("mgr", cfg, 0x800);
    if (const uint32_t mgr2 = REX_LOAD_U32(kBattleCfgPtr)) vol("cfgptr", mgr2, 0x800);
  }
}

namespace dbz3::fusion { void AlPrepararCombate(uint8_t* base, uint32_t sel); void TrasPrepararCombate(uint8_t* base, uint32_t sel); }

DBZ3_HOOK(sub_821007E8, dbz3eu_sub_821008E8) {
  const uint32_t rec = ctx.r3.u32;
  const uint32_t cfg = REX_LOAD_U32(kBattleCfgPtr);
  if (t_in_setup && cfg && rec >= cfg + 1696 && (rec - cfg - 1696) % 80 == 0) {
    const uint32_t k = (rec - cfg - 1696) / 80;
    if (k < 4 && t_sel_ids[k] >= 0 && REX_LOAD_U16(rec + 16) != uint32_t(t_sel_ids[k])) {
      const uint32_t id = uint32_t(t_sel_ids[k]);
      const uint32_t c96 = 0x8234ABB8 + id * 96;
      REX_STORE_U16(rec + 16, uint16_t(id));
      REX_STORE_U16(rec + 52, REX_LOAD_U16(c96 + 80));
      for (uint32_t b = 0; b < 14; ++b) REX_STORE_U8(rec + 54 + b, REX_LOAD_U8(c96 + 82 + b));
    }
    // ficha_nativa (roster_build, issue #73): la casilla pelea como la ficha del juego, igual que una fila nativa de
    // esta funcion (A,C,B,F: +16 = B, +20 = +22 = F, capsulas = [C]) pero con F = la forma fusionada. Una ficha que
    // empieza fusionada no gasta tiempo de fusion (sub_82118DE0). Solo la copia de combate: la seleccion no cambia.
    if (const int fi = k < 4 && t_sel_ids[k] >= 0 ? dbz3::roster::FichaNativa(uint32_t(t_sel_ids[k])) : 0; fi >= 64 && fi < 105) {
      const uint32_t f = uint32_t(dbz3::roster::FormaNativa(uint32_t(t_sel_ids[k])));
      const uint32_t c372 = 0x82329CF0 + 372 * uint32_t(fi);
      if (f < 8 && f < REX_LOAD_U32(c372 + 0xD0)) {
        const uint16_t cap = REX_LOAD_U16(c372 + 212 + 20 * f);
        REX_STORE_U16(rec + 16, uint16_t(fi));
        REX_STORE_U16(rec + 20, uint16_t(f));
        REX_STORE_U16(rec + 22, uint16_t(f));
        REX_STORE_U16(rec + 52, uint16_t(cap ? 1 : 0));
        for (uint32_t b = 0; b < 7; ++b) REX_STORE_U16(rec + 54 + 2 * b, uint16_t(b ? 0 : cap));
        REXLOG_INFO("dbz3 roster: casilla {} arranca como ficha {} forma {} (lado {}, capsula {})", t_sel_ids[k], fi, f, k + 1, cap);
      } else {
        REXLOG_WARN("dbz3 roster: casilla {}: ficha_nativa {} sin forma {}: pelea como su donante", t_sel_ids[k], fi, f);
      }
    }
  }
  // POST3/ROGUE (carta Fusion: Vegito sin Potara): una ficha de fusion (64-104) que llega ya en una forma con capsula y con la
  // lista vacia recibe esa capsula, como deja esta misma funcion a B en sus filas nativas (A,C,B,F: capsulas = [C]). El copiado
  // anterior del registro la tira porque la capsula es del luchador A (medido: CFG 187 -> preparacion 0 capsulas).
  if (const uint32_t id = REX_LOAD_U16(rec + 16), f = REX_LOAD_U16(rec + 20); id >= 64 && id < 105 && f > 0 && f < 8 && !REX_LOAD_U16(rec + 52)) {
    const uint32_t c372 = 0x82329CF0 + 372 * id;
    if (const uint16_t cap = f < REX_LOAD_U32(c372 + 0xD0) ? REX_LOAD_U16(c372 + 212 + 20 * f) : 0) {
      REX_STORE_U16(rec + 52, 1);
      REX_STORE_U16(rec + 54, cap);
      REXLOG_INFO("dbz3 roster: ficha de fusion {} en la forma {} sin capsulas: se le pone la suya ({})", id, f, cap);
    }
  }
  dbz3::fusion::AlPrepararCombate(base, rec);
  orig(ctx, base);
  dbz3::fusion::TrasPrepararCombate(base, rec);
}

// Plaza (44-63) del modelo que ensena el VS del Torneo, o 0 si es un original.
static uint32_t TorneoVsPlaza(uint8_t* base, uint32_t inst) {
  const uint32_t ficha = inst ? REX_LOAD_U32(inst) : 0;
  const uint32_t id = ficha ? REX_LOAD_U32(ficha + 12) : 0;
  return id >= 44 && id < 64 ? id : 0;
}

// Torneo, dibujo del VS (sub_821A3CB0): coloca cada figura con la tabla de la rueda (0x82372950, 28 B por ID y lado), que
// acaba en el ID 44; una plaza leia lo que hay detras y salia gigante. La fila ya esta calculada en r27 al empezar cada
// figura (r24 = lado): se cambia por la del anadido. No se escribe tras la tabla: ahi hay datos vivos (0x823734B0...).
// Lo llama el gancho de sub_8208A230 (modelo_grande.cpp), que ya existia.
void dbz3_torneo_vs_fila(PPCContext& ctx, uint8_t* base) {
  if (uint32_t(ctx.lr) == dbz3::GuestAddr(0x821A40AC, 0x821A2E8C) && ctx.r24.u32 < 2) {
    static uint32_t fila = 0;   // un bloque para toda la sesion
    const uint32_t obj = REX_LOAD_U32(dbz3::GuestAddr(0x824681D0, 0x824681C0));
    const uint32_t id = obj ? TorneoVsPlaza(base, REX_LOAD_U32(obj + 116 + 4 * ctx.r24.u32)) : 0;
    uint32_t v[7];
    if (id && dbz3::roster::SelectPos(id, ctx.r24.u32, v) && (fila || (fila = dbz3::roster::GuestAlloc(28)))) {
      for (uint32_t k = 0; k < 7; ++k) REX_STORE_U32(fila + 4 * k, k < 4 ? v[k] : v[k] & 0xFFFF);
      ctx.r27.u64 = fila;
    }
  }
}

// Animation player: r3 = model instance, r4 = motion index. In the select screen
// the index is the CHARACTER ID inside the common select pose banks (data_cmn
// 3881-3883), which have no pose for the cut IDs: use the donor's pose.
DBZ3_HOOK(sub_82136328, dbz3eu_sub_82136430) {
  const uint32_t inst = ctx.r3.u32;
  // Sonda (DBZ3_ANIM_PROBE=1): que movimiento pone el juego a cada modelo (para la caida del relevo)
  static const bool probe = std::getenv("DBZ3_ANIM_PROBE") != nullptr;
  if (probe) REXLOG_INFO("dbz3 animprobe: inst={:08X} motion={} lr={:08X}", inst, ctx.r4.u32, uint32_t(ctx.lr));
  // VS del Torneo (sub_821A5868): el juego pide la pose del ID de la casilla, que en un anadido es la de su anfitrion.
  if (inst && uint32_t(ctx.lr) == dbz3::GuestAddr(0x821A5918, 0x821A46F8)) {
    if (const uint32_t id = TorneoVsPlaza(base, inst)) ctx.r4.u64 = id;
  }
  if (inst && ctx.r4.u32 < 64) {
    const uint32_t mt = REX_LOAD_U32(inst + 656);
    if (mt) {
      const uint32_t tbl = REX_LOAD_U32(mt + 20);
      // Personaje de la rueda paginada: su pose propia vive en un codigo fijo (pose_select de roster.toml), no en el del proxy.
      if (tbl) {
        if (const int own = dbz3::roster::PoseSelectOf(int(ctx.r4.u32)); own >= 0 && REX_LOAD_U32(tbl + 4 * uint32_t(own))) {
          // Solo cambia el PUNTERO de pose: el resto de tablas por id (escala/posicion de la vista) se sigue leyendo con el
          // id del donante, como antes. Pasar el codigo propio (>=64) como indice dejaba a Vegito flotando (19/12).
          const int donor = dbz3::roster::DonorOf(ctx.r4.u32);
          const uint32_t idx = (donor >= 0 && donor < 64 && REX_LOAD_U32(tbl + 4 * uint32_t(donor))) ? uint32_t(donor) : ctx.r4.u32;
          const uint32_t saved = REX_LOAD_U32(tbl + 4 * idx);
          REXLOG_INFO("dbz3 roster: pose del select: proxy {} -> codigo propio {} (indice {})", ctx.r4.u32, own, idx);
          REX_STORE_U32(tbl + 4 * idx, REX_LOAD_U32(tbl + 4 * uint32_t(own)));
          ctx.r4.u64 = uint64_t(idx);
          orig(ctx, base);
          REX_STORE_U32(tbl + 4 * idx, saved);
          return;
        }
      }
      if (tbl && !REX_LOAD_U32(tbl + 4 * ctx.r4.u32)) {
        const int donor = dbz3::roster::DonorOf(ctx.r4.u32);
        if (donor >= 0 && REX_LOAD_U32(tbl + 4 * uint32_t(donor))) {
          ctx.r4.u64 = uint64_t(donor);
        } else {
          return;  // sin pose: no animar (antes: lectura de 0 -> crash)
        }
      }
    }
  }
  orig(ctx, base);
}

// Insertado por fases12_recipes en roster_ext.cpp; solo lo llama el hilo guest.
namespace dbz3::roster {
namespace {
std::atomic<bool> g_forms_verified{false};
std::string g_forms_scope;
}
bool FormSelectionRange(uint32_t address, size_t size, bool write) {
  if (!g_forms_verified.load() || !g_memory || !forms::GuestRange(address, size)) return false;
  uint64_t cursor = address, end = cursor + size;
  while (cursor < end) {
    auto* heap = g_memory->LookupHeap(uint32_t(cursor));
    rex::memory::HeapAllocationInfo info{};
    if (!heap || !heap->QueryRegionInfo(uint32_t(cursor), &info) ||
        !(info.state & rex::memory::kMemoryAllocationCommit) ||
        !(info.protect & rex::memory::kMemoryProtectRead) ||
        (write && !(info.protect & rex::memory::kMemoryProtectWrite))) return false;
    const uint64_t next = uint64_t(info.base_address) + info.region_size;
    if (info.base_address > cursor || next <= cursor) return false;
    cursor = std::min(next, end);
  }
  return true;
}
bool ReadFormBytes(uint32_t address, void* out, size_t size) {
  if (!out || !FormSelectionRange(address, size, false)) return false;
  std::memcpy(out, g_memory->TranslateVirtual<uint8_t*>(address), size);
  return true;
}
forms::Snapshot ReadForms(int id, int suit) {
  // POST/FORMAS-8 (12/11): el catalogo ampliado antes de leer las capsulas de las formas. Si no, el lado 1 se
  // resolvia con el de 596 (lo ampliaba UnifiedForms al final) y rechazaba las formas con capsulas nuevas (motivo 8).
  EnsureCapsules();
  auto snapshot = forms::Decode(ReadFormBytes, id, suit, g_forms_scope);
  if (!forms::CountValid(snapshot)) return snapshot;
  if (id >= 0) {
    if (const auto logical = g_logical_ids.LogicalForGuest(uint32_t(id))) {
      const auto* entry = g_logical_ids.Find(*logical);
      snapshot.identity = g_forms_scope + ":logical:" + std::to_string(*logical) + ":" +
                          (entry ? entry->key : std::string()) + ":suit:" + std::to_string(suit) +
                          ":forms:" + std::to_string(entry ? entry->forms : snapshot.count);
    }
  }
  std::array<uint8_t, 4> pointer{};
  const uint32_t count = CapsuleCount();
  const bool catalogue = count >= 1 && count <= dbz3::roster::CatalogueLimit() &&
      ReadFormBytes(0x8237560Cu, pointer.data(), pointer.size());
  const uint32_t records = catalogue ? forms::Be32(pointer.data()) : 0;
  for (int f = 1; f < snapshot.count; ++f) {
    auto& form = snapshot.forms[size_t(f)];
    if (!form.capsule) continue;
    form.capsule_record_valid = false;
    const uint64_t address = uint64_t(records) + 40ull * uint32_t(form.capsule);
    std::array<uint8_t, 40> record{};
    if (!records || id < 0 || id >= 64 || uint32_t(form.capsule) >= count ||
        address + record.size() > 0x100000000ull ||
        !ReadFormBytes(uint32_t(address), record.data(), record.size())) continue;
    const uint64_t owners = (uint64_t(forms::Be32(record.data())) << 32) | forms::Be32(record.data() + 4);
    if (!(owners & (uint64_t(1) << id)) || record[8] != 0x11 || record[15] > 70) continue;
    form.prerequisites = {int(forms::Be16(record.data() + 16)), int(forms::Be16(record.data() + 18))};
    if (uint32_t(form.prerequisites[0]) >= count || uint32_t(form.prerequisites[1]) >= count) continue;
    form.required_ki_tenths = record[15];
    form.capsule_record_valid = true;
  }
  if (const uint8_t grouped = UnifiedForms(id)) {
    snapshot.unified = forms::UnifiedId(id);
    for (int f = 1; f < snapshot.count; ++f) snapshot.forms[size_t(f)].grouped = (grouped >> f) & 1;
  }
  return snapshot;
}
void ResetForms() { g_forms_verified.store(false); }
void InitializeForms() {
  g_forms_scope = std::string(dbz3::g_guest_eu ? "eu:" : "us:") +
      dbz3::settings::ModProfile() + ":" + RosterStamp();
  forms::Initialize(dbz3::settings::UserDataRoot() / "forma_inicial.txt");
  g_forms_verified.store(true);
}
} // namespace dbz3::roster

// Select preview model (r3 = task, +48 = model object: +178 player, +180 character
// ID, +196..+220 position/scale/rotation read from 0x82372950[ID][player]). That
// table ends at ID 44: IDs >= 44 get their framing from roster.toml.
// Forma inicial elegida con LT/RT en la rueda: sub_8217FF20 rehace el modelo de la vista previa con
// sub_82135B00(ID, forma 0, traje, jugador + 1, poses 3881-3883); se le pasa la forma elegida (la
// valida mas alta hasta ella: del mismo ID y con modelo en el traje). Solo cambia el modelo 3D.
namespace {
thread_local dbz3::forms::Result t_preview_result;
thread_local int t_preview_id = -1;
std::atomic<uint32_t> g_preview_task[2] = {0, 0};

// Fase 2: PreviewForm se sustituye por forms::Resolve/ReadForms.
}  // namespace

// Forma mas alta que puede enseñar la vista previa del lado (0 = el personaje no se transforma; -1 =
// aun no hay vista previa): LT/RT no pasa de ahi y sin formas no se ofrece.
int dbz3_select_preview_max_form(int side) {
  const auto s = dbz3::forms::Copy(side).snapshot;
  return dbz3::forms::CountValid(s) ? s.count - 1 : -1;
}

namespace dbz3::modos { bool TorneoPorPelear(); }

// Para las pruebas (tagteam.cpp, DBZ3_TEST_RINGOUT): lado del humano segun el ultimo VS del Torneo. En la pelea el cuadro ya no esta.
int dbz3_torneo_lado_humano = -1;

// En Duelo local US, 84210 termina una lectura y espera al siguiente
// cuadro para arrancar otra. Guardar solo la identidad de las solicitudes
// que acaba de añadir 135B00. Ningún modelo, textura o nodo queda retenido.
namespace dbz3::ingame { bool Online(); }
namespace {
namespace previa_rueda {
constexpr uint32_t cabeza = 0x823863C0u, cola = 0x823863C4u;
struct Lote {
  struct Nodo { uint32_t dir, archivo; };
  Nodo nodos[16];  // de la cola a la cabeza
  int n, inicial, pasos, avances;
  int64_t desde;
};
thread_local Lote lote{};
bool Local(uint8_t* base, int64_t ahora) {
  using namespace dbz3::ingame;
  return !dbz3::g_guest_eu && REX_LOAD_U8(0x824BA110u) == 14 &&
         rueda_alt::capturar_hasta.load() >= ahora && ahora - rueda_alt::presentando.load() < 180 &&
         rueda_alt::Activa() && !Online() && !TagTeamMode();
}

void Marcar(uint8_t* base, uint32_t anterior) {
  auto& l = lote;
  l.n = l.pasos = l.avances = 0;
  auto p = REX_LOAD_U32(cola);
  while (p != anterior) {
    if (p < 0x40000000u || p >= 0xA0000000u || (p & 3) || l.n == 16 ||
        REX_LOAD_U8(p) != 0 || REX_LOAD_U16(p + 4) != 0) {
      l.n = 0;
      return;
    }
    l.nodos[l.n++] = {p, REX_LOAD_U32(p + 196)};
    p = REX_LOAD_U32(p + 220);
  }
  l.inicial = l.n;
  l.desde = dbz3_select_now_ms();
}
}  // namespace previa_rueda
}  // namespace

REX_HOOK_RAW(sub_82084820) {
  using namespace previa_rueda;
  auto& l = lote;
  // Solo el bucle principal US. La otra llamada vacía recursos al salir.
  if (!l.n || ctx.lr != 0x82165C44) return __imp__sub_82084820(ctx, base);
  const auto inicio = dbz3_select_now_ms();
  if (inicio - l.desde > 500 || !Local(base, inicio) || REX_LOAD_U32(cola) != l.nodos[0].dir) {
    l.n = 0;
    return __imp__sub_82084820(ctx, base);
  }
  const auto antes = REX_LOAD_U32(cabeza);
  int i = l.n - 1;
  while (i >= 0 && l.nodos[i].dir != antes) --i;
  // Solo se lee la cabeza viva. Las direcciones guardadas se usan para comparar.
  const bool propia = i >= 0 && REX_LOAD_U32(antes + 196) == l.nodos[i].archivo &&
                      REX_LOAD_U8(antes) == 0 && REX_LOAD_U16(antes + 4) != 0;
  __imp__sub_82084820(ctx, base);
  ++l.pasos;
  const auto ahora = REX_LOAD_U32(cabeza);
  if (antes == ahora) return;
  static const bool control = std::getenv("DBZ3_TEST_REJILLA_BASE") != nullptr;
  static const bool traza = std::getenv("DBZ3_TEST_REJILLA_TIEMPOS") != nullptr;
  // Una sola apertura, nunca un sondeo ni un segundo ciclo de descompresión.
  // El cargador nativo comprueba su caché, inicia la lectura y vuelve. No
  // adelantar nada al cambiar de lote, con error o en un cuadro ya costoso.
  if (propia && i > 0 && ahora == l.nodos[i-1].dir && !control &&
      REX_LOAD_U32(ahora + 196) == l.nodos[i-1].archivo && REX_LOAD_U8(ahora) == 0 &&
      REX_LOAD_U16(ahora + 4) == 0 && !REX_LOAD_U32(0x82386348u) &&
      dbz3_select_now_ms() - inicio < 4) {
    PPCContext copia = ctx;
    sub_82083ED8(copia, base);
    ++l.avances;
  }
  if (i > 0) l.n = i;
  if (!REX_LOAD_U32(cabeza) || REX_LOAD_U32(cola) != l.nodos[0].dir) {
    if (traza) REXLOG_INFO("rueda_alt: carga n={} pasos={} avances={} ms={} control={}",
                           l.inicial, l.pasos, l.avances, dbz3_select_now_ms()-l.desde, control);
    l.n = 0;
  }
}


DBZ3_HOOK(sub_82135B00, dbz3eu_sub_82135C08) {
  // S5-I1 (issue #33): el VS del Torneo mundial (sub_821A6270, lr 0x821A6594) carga el modelo del ID que da la tabla
  // casilla -> ID, es decir el del anfitrion de la celda nueva (Vegeta para Baby). El combate ya recupera el ID elegido
  // (PickedCellFor en sub_820FE668); aqui igual, solo para el lado humano de la pareja (G+36688+lado = indice del
  // participante; objeto del cuadro en *0x824681D0, entradas de 20 B en +748, +10 = mando del humano).
  // Del segundo combate en adelante la misma figura la crea sub_821A7398 (lr 0x821A75F8).
  if ((uint32_t(ctx.lr) == dbz3::GuestAddr(0x821A6594, 0x821A5374) || uint32_t(ctx.lr) == dbz3::GuestAddr(0x821A75F8, 0x821A63D8)) &&
      ctx.r6.u32 >= 1 && ctx.r6.u32 <= 2) {
    const uint32_t obj = REX_LOAD_U32(dbz3::GuestAddr(0x824681D0, 0x824681C0));
    const int idx = int8_t(REX_LOAD_U8(dbz3::GuestAddr(0x824681C0, 0x824681B0) + (ctx.r6.u32 - 1)));
    REXLOG_INFO("dbz3 roster: VS del torneo, lado {}: id {} del cuadro (participante {}, mando {})", ctx.r6.u32, ctx.r3.u32, idx,
                (obj && idx >= 0 && idx < 32) ? int16_t(REX_LOAD_U16(obj + 748 + 20 * idx + 10)) : -9);
    if (ctx.r6.u32 == 1) dbz3_torneo_lado_humano = -1;
    if (dbz3_torneo_lado_humano < 0 && obj && idx >= 0 && idx < 32 && int16_t(REX_LOAD_U16(obj + 748 + 20 * idx + 10)) >= 0)
      dbz3_torneo_lado_humano = int(ctx.r6.u32) - 1;
    // DS193 (issue #55): con el Torneo ya terminado (obj+104 = 1, sub_821A3260) el cuadro se apaga y la celebracion
    // vuelve a pedir un modelo con este mismo camino: no se cambia por un ID de mod. Antes, una celda elegida en un
    // Duelo anterior (PickedCellFor sigue puesta hasta la rueda siguiente) podia mandar a cargar el modelo de un
    // personaje que ya no esta en el cuadro y dejar el juego esperando.
    const bool torneo_vivo = dbz3::modos::TorneoPorPelear();
    if (torneo_vivo && idx >= 0 && idx < 32 && int16_t(REX_LOAD_U16(obj + 748 + 20 * idx + 10)) < 0) {   // COM de mod (torneo.toml)
      if (const int id = dbz3::modos::TorneoPlaza(idx); id >= 0) ctx.r3.u64 = uint64_t(id);
    } else if (torneo_vivo && idx >= 0 && idx < 32) {
      if (const int id = dbz3::roster::TorneoPickFor(int16_t(REX_LOAD_U16(obj + 748 + 20 * idx + 10)), int(ctx.r3.u32)); id >= 0) {
        REXLOG_INFO("dbz3 roster: VS del torneo, lado {}: modelo del id {} (la tabla decia {})", ctx.r6.u32, id, ctx.r3.u32);
        ctx.r3.u64 = uint64_t(id);
      }
    }
  }
  if (t_preview_result.valid && t_preview_result.applied > 0 && ctx.r4.u32 == 0 && ctx.r3.u32 == uint32_t(t_preview_id)) {
    ctx.r3.u64 = uint64_t(t_preview_result.model_id);
    ctx.r4.u64 = uint64_t(t_preview_result.model_index);
  }
  const bool marcar = ctx.lr == 0x8217FFB4 && previa_rueda::Local(base, dbz3_select_now_ms());
  const uint32_t anterior = marcar ? REX_LOAD_U32(previa_rueda::cola) : 0;
  orig(ctx, base);
  if (marcar) previa_rueda::Marcar(base, anterior);
}

DBZ3_HOOK(sub_8217FF20, dbz3eu_sub_8217FED8) {
  const uint32_t obj = ctx.r3.u32 ? REX_LOAD_U32(ctx.r3.u32 + 48) : 0;
  const int side = obj ? int(REX_LOAD_U16(obj + 178)) : -1;
  if (side == 0 || side == 1) {
    g_preview_task[size_t(side)] = ctx.r3.u32;
    if (dbz3::roster::FormSelectionRange(obj + 178, 6)) {
      const int id = int16_t(REX_LOAD_U16(obj + 180));
      const int suit = int16_t(REX_LOAD_U16(obj + 182));
      auto snapshot = dbz3::roster::ReadForms(id, suit);
      const auto previous = dbz3::forms::Copy(side);
      if (previous.snapshot.identity == snapshot.identity) snapshot.capsules = previous.snapshot.capsules;
      dbz3::forms::Publish(side, snapshot, !dbz3::ingame::FormSelectorEnabled());
      t_preview_id = id;
      auto& r = t_preview_result = dbz3::forms::Resolve(snapshot, dbz3::ingame::ChosenForm(side), dbz3::ingame::FormSelectorEnabled());
      // Falta su capsula (el juego Normal/Custom se elige despues): se ensena la forma igual; el combate decide.
      if (r.reason == dbz3::forms::Reason::kCapsule && dbz3::forms::Availability(snapshot, r.requested, false) == dbz3::forms::Reason::kOk) {
        const auto& f = snapshot.forms[size_t(r.requested)];
        r.applied = r.requested, r.model_id = f.model_id, r.model_index = f.model_index;
      }
    }
    else {  // sin lectura valida: no dejar las formas del personaje anterior en la vista previa
      dbz3::forms::Publish(side, dbz3::forms::Snapshot{}, !dbz3::ingame::FormSelectorEnabled());
    }
  }
  orig(ctx, base);
  t_preview_result = {};
  t_preview_id = -1;
  if (!obj) return;
  const int16_t id = int16_t(REX_LOAD_U16(obj + 180));
  uint32_t v[7];
  if (id >= 44 && dbz3::roster::SelectPos(uint32_t(id), REX_LOAD_U16(obj + 178), v)) {
    for (uint32_t k = 0; k < 4; ++k) REX_STORE_U32(obj + 196 + 4 * k, v[k]);
    for (uint32_t k = 0; k < 3; ++k) REX_STORE_U32(obj + 212 + 4 * k, v[4 + k] & 0xFFFF);
  }
}

// LT/RT cambio la forma de un lado: su vista previa se rehace (desde la tarea de la rueda, cada tick).
void dbz3_select_refresh_preview(PPCContext& ctx, uint8_t* base) {
  for (int side = 0; side < 2; ++side) {
    if (!dbz3::ingame::TakeFormDirty(side)) continue;
    const uint32_t task = g_preview_task[side].load();
    const uint32_t obj = task ? REX_LOAD_U32(task + 48) : 0;
    if (!obj || REX_LOAD_U16(obj + 178) != uint32_t(side)) continue;
    PPCContext c = ctx;
    c.r3.u64 = task;
    DBZ3_CALL2(sub_8217FF20, dbz3eu_sub_8217FED8)(c, base);
  }
}


// ID -> slot (r3 = ID; the table at 0x82020668 has 44 entries but IDs < 64 are read
// from it): roster IDs >= 44 answer their host slot.
DBZ3_HOOK(sub_82159A88, dbz3eu_sub_82159A48) {
  const uint32_t id = ctx.r3.u32;
  if (id >= 44 && id < 64) {
    const int slot = dbz3::roster::HostSlotOf(id);
    if (slot >= 0) {
      ctx.r3.u64 = uint64_t(slot);
      return;
    }
  }
  orig(ctx, base);
}

// Fichas de habilidades del combate (r3 = ?, recorre los jugadores): entradas de la
// tabla ID -> ficha para los personajes nuevos (ver SkillTable).
DBZ3_HOOK(sub_820E6D70, dbz3eu_sub_820E6E60) {
  dbz3::roster::SkillTable(true);
  orig(ctx, base);
  dbz3::roster::SkillTable(false);
}

// Carga la ficha k (r3): las propias de los personajes nuevos (k >= 1001) se cargan por
// el hueco 1 de la lista de registros, cambiado solo durante la llamada.
DBZ3_HOOK(sub_821B5FC0, dbz3eu_sub_821B4DA8) {
  const uint32_t rec = dbz3::roster::SkillRecordFor(ctx.r3.u32);
  if (!rec) {
    orig(ctx, base);
    return;
  }
  const uint32_t old = dbz3::roster::SkillSlot1();
  dbz3::roster::SetSkillSlot1(rec);
  ctx.r3.u64 = 1;
  orig(ctx, base);
  dbz3::roster::SetSkillSlot1(old);
}

// ---------------------------------------------------------------------------
// "Edit Skills" (seleccion de personaje): el juego recorre las capsulas 1..594 con
// una constante; con el catalogo ampliado (IDs >= 596) se recorre entero.
// Estado del editor por jugador: +28 ID del personaje, +36 pestana, +44 inventario
// (u8 por capsula), +76 + 28*pestana: bloque (+0 desplazamiento, +4 cursor, +8 9 x u16
// visibles, +26 total), +188 lista equipada (u32 n + 7 u32), +32 casillas usadas.
// ---------------------------------------------------------------------------
namespace {
constexpr uint32_t kSkcRecs = 0x8237560C;

bool ListedCapsule(uint8_t* base, uint32_t rec, uint64_t owner_bit, uint32_t tab, uint32_t inv_count) {
  return (REX_LOAD_U64(rec) & owner_bit) != 0 && (REX_LOAD_U8(rec + 10) & 3) == tab &&
         (REX_LOAD_U8(rec + 8) & 7) != 0 && inv_count != 0;
}

// SLOTS_PJ-06: las capsulas nuevas (>= 596) son siempre tuyas. Con dbz3_capsulas_sin_tope no se
// consulta el inventario para ellas: un ID >= 2048 cae fuera de sus 2048 B (otro campo de la partida).
inline uint32_t OwnedCount(uint8_t* base, uint32_t id, uint32_t inv) {
  if (id >= 596 && dbz3::roster::CapsulesSinTope()) return 1;
  return REX_LOAD_U8(inv + id);
}
}  // namespace

// Lista visible de la pestana (9 capsulas desde el desplazamiento). Misma logica que el
// original (sub_821B6ED8) con el catalogo entero.
// s9 (reportes de cierres al editar habilidades): punteros del editor sin comprobar -> se deja al juego (orig)
inline bool PtrEditor(uint32_t p) { return p >= 0x40000000u && p < 0xA0000000u; }
// el catalogo #SKC ampliado vive en el heap del sistema, que puede caer por debajo de 0x40000000 (1/11: con 0x30126020 el editor caia al original y
// no listaba las capsulas >= 595); el rango de PtrEditor solo vale para el estado del editor
inline bool PtrSkc(uint32_t p) { return p >= 0x10000u && p < 0xA0000000u; }
DBZ3_HOOK(sub_821B6ED8, dbz3eu_sub_821B5CC0) {
  const uint32_t st = ctx.r3.u32;
  if (!PtrEditor(st) || !PtrEditor(REX_LOAD_U32(st + 44)) || !PtrSkc(REX_LOAD_U32(kSkcRecs))) {
    orig(ctx, base);
    return;
  }
  const uint32_t tab = REX_LOAD_U32(st + 36);
  const uint64_t bit = uint64_t(1) << (int32_t(REX_LOAD_U32(st + 28)) & 63);
  const uint32_t inv = REX_LOAD_U32(st + 44);
  const uint32_t uid = dbz3::roster::UnifiedListed(int32_t(REX_LOAD_U32(st + 28)));   // tuya sin tocar el inventario
  // PRUEBA (DBZ3_TEST_OWN="1,2"): esas capsulas aparecen como tuyas en el editor (copia de pruebas)
  if (static const char* own = std::getenv("DBZ3_TEST_OWN"); own && inv) {
    for (const char* p = own; *p;) {
      const uint32_t c = uint32_t(std::atoi(p));
      if (c > 0 && c < 2048 && !REX_LOAD_U8(inv + c)) REX_STORE_U8(inv + c, 1);
      while (*p && *p != ',') ++p;
      if (*p) ++p;
    }
  }
  const uint32_t recs = REX_LOAD_U32(kSkcRecs);
  const uint32_t blk = st + 76 + 28 * tab;
  const uint32_t out = blk + 8;
  const uint32_t skip = REX_LOAD_U32(blk);
  const uint32_t n = dbz3::roster::CapsuleCount();
  uint32_t skipped = 0, shown = 0;
  for (uint32_t id = 1; id < n; ++id) {
    if (!ListedCapsule(base, recs + 40 * id, bit, tab, id == uid ? 1u : OwnedCount(base, id, inv))) continue;
    if (int32_t(skipped) < int32_t(skip)) {
      ++skipped;
      continue;
    }
    if (shown < 9) REX_STORE_U16(out + 2 * shown, uint16_t(id));
    ++shown;
  }
  REX_STORE_U16(blk + 26, uint16_t(skip + shown));
  for (uint32_t k = shown; k < 9; ++k) REX_STORE_U16(out + 2 * k, 0xFFFF);
  ctx.r3.u64 = skipped;
}

// Total de la pestana y cursor sobre la capsula r4 (sub_821B6FE8, catalogo entero).
DBZ3_HOOK(sub_821B6FE8, dbz3eu_sub_821B5DD0) {
  const uint32_t st = ctx.r3.u32;
  const int32_t want = ctx.r4.s32;
  const uint32_t recs = REX_LOAD_U32(kSkcRecs);
  if (!PtrEditor(st) || !PtrSkc(recs) || !PtrEditor(REX_LOAD_U32(st + 44)) ||
      want >= int32_t(dbz3::roster::CapsuleCount())) {
    orig(ctx, base);   // s9: cursor fuera del catalogo o editor sin montar
    return;
  }
  if (want > 0) REX_STORE_U32(st + 36, REX_LOAD_U8(recs + 40 * uint32_t(want) + 10) & 3);
  const uint32_t tab = REX_LOAD_U32(st + 36);
  const uint64_t bit = uint64_t(1) << (int32_t(REX_LOAD_U32(st + 28)) & 63);
  const uint32_t inv = REX_LOAD_U32(st + 44);
  const uint32_t uid = dbz3::roster::UnifiedListed(int32_t(REX_LOAD_U32(st + 28)));
  const uint32_t blk = st + 28 * tab;
  const uint32_t n = dbz3::roster::CapsuleCount();
  int32_t pos = 0, count = 0;
  for (uint32_t id = 1; id < n; ++id) {
    if (int32_t(id) == want) pos = count;
    if (ListedCapsule(base, recs + 40 * id, bit, tab, id == uid ? 1u : OwnedCount(base, id, inv))) ++count;
  }
  REX_STORE_U16(blk + 102, uint16_t(count));
  if (count < 9) {
    REX_STORE_U32(blk + 76, 0);
    REX_STORE_U32(blk + 80, uint32_t(pos));
  } else {
    const int32_t rel = pos - int32_t(REX_LOAD_U32(blk + 76));
    if (rel < 9) {
      REX_STORE_U32(blk + 80, uint32_t(rel));
    } else if (pos + 9 < count) {
      REX_STORE_U32(blk + 76, uint32_t(pos));
      REX_STORE_U32(blk + 80, 0);
    } else {
      REX_STORE_U32(blk + 76, uint32_t(count - 9));
      REX_STORE_U32(blk + 80, uint32_t((count - 9) - pos));   // como el original
    }
  }
  ctx.r3.u64 = 0;
}

// Carga de una lista en el editor (r3 = jugador*2, r4 = u32 n + 7 u32): el original
// descarta las capsulas >= 595; se rehace la lista equipada con el catalogo entero.
DBZ3_HOOK(sub_821B7290, dbz3eu_sub_821B6078) {
  const uint32_t player = ctx.r3.u32;
  const uint32_t src = ctx.r4.u32;
  uint32_t list[8] = {};
  bool extra = false;
  const uint32_t n = dbz3::roster::CapsuleCount();
  if (src && n > 595) {
    for (uint32_t k = 0; k < 8; ++k) list[k] = REX_LOAD_U32(src + 4 * k);
    for (uint32_t k = 1; k < 8 && int32_t(k) <= int32_t(list[0]); ++k) {
      const uint32_t v = (list[k] & 0xFFFFF000u) ? (list[k] & 0xFFF) : list[k];
      if (v >= 595 && v < n) extra = true;
    }
  }
  orig(ctx, base);
  if (!extra || !PtrEditor(REX_LOAD_U32(dbz3::GuestAddr(0x8247971C, 0x8247970C)))) return;   // s9: sin estado del editor
  const uint32_t st = REX_LOAD_U32(dbz3::GuestAddr(0x8247971C, 0x8247970C)) + 460 * (player >> 1) + 68;
  const uint32_t recs = REX_LOAD_U32(kSkcRecs);
  uint32_t vals[7], kept = 0, slots = 0;
  for (uint32_t k = 0; k < 7; ++k) {
    const uint32_t v = (list[k + 1] & 0xFFFFF000u) ? (list[k + 1] & 0xFFF) : list[k + 1];
    if (int32_t(v) > 0 && v < n) vals[kept++] = v;
  }
  REX_STORE_U32(st + 188, kept);
  for (uint32_t k = 0; k < 7; ++k) REX_STORE_U32(st + 192 + 4 * k, k < kept ? vals[k] : 0xFFFFFFFFu);
  for (uint32_t k = 0; k < kept; ++k) slots += REX_LOAD_U8(recs + 40 * vals[k] + 8) & 7;
  REX_STORE_U32(st + 32, slots < 7 ? slots + 1 : slots);
}

namespace {
thread_local bool t_ojos_neutros = false;
}

// El fondo Ability ya lo dibujó el juego. Omitir sólo la llamada de la franja.
bool dbz3_ojos_neutros(uint32_t lr) {
  return t_ojos_neutros && lr == dbz3::GuestAddr(0x821B92DC, 0x821B80C4);
}

// El editor nativo lee la franja por ID. Para la rueda, toma además la forma y el
// traje del lado que abri? el editor. Nunca se conserva la imagen de la plaza anterior.
DBZ3_HOOK(sub_821B8FC8, dbz3eu_sub_821B7DB0) {
  const uint32_t st = ctx.r3.u32;
  const uint32_t id = st ? REX_LOAD_U32(st + 28) : 0xFFFFFFFFu;
  if (id >= 64) {
    orig(ctx, base);
    return;
  }
  const int donor = dbz3::roster::DonorOf(id);
  const uint32_t g = REX_LOAD_U32(dbz3::GuestAddr(0x8247971C, 0x8247970C));
  int traje = 0, forma = 0;
  const int lado = st == g + 68 ? 0 : st == g + 528 ? 1 : -1;
  if (g && lado >= 0) {
    const auto estado = dbz3::forms::Copy(lado);
    if (estado.snapshot.id == int(id)) {
      traje = estado.snapshot.suit;
      forma = estado.result.applied;
    }
  }

  dbz3::roster::RectOjos rect{-1, 0, 0, 0, 0};
  bool propio = donor >= 0;
  {
    std::lock_guard<std::mutex> lk(dbz3::roster::g_trajes_mu);
    const auto& mapa = dbz3::roster::g_ojos_variantes[id];
    auto it = mapa.find({traje, forma});
    if (it == mapa.end()) it = mapa.find({traje, 0});
    if (it != mapa.end()) {
      rect = it->second;
      propio = true;
    } else if (propio && traje == 0) {
      dbz3::roster::EyeStrip(id, rect.data());
    }
  }
  if (!propio) {
    orig(ctx, base);
    return;
  }

  const uint32_t idx = id < 44 ? REX_LOAD_U8(0x82373D38 + id) : 0xFF;
  const bool swap = idx == 0xFF && donor >= 0 && donor < 44;
  const uint32_t dibujo = swap ? REX_LOAD_U8(0x82373D38 + uint32_t(donor)) : idx;
  // El ?ndice nativo fuera de rango no es seguro ni aunque se omita el dibujo.
  // Cualquier descriptor nativo válido sirve sólo como geometría.
  const uint32_t tabla = 0x82373D38;
  const uint32_t cid = dibujo != 0xFF ? (swap ? uint32_t(donor) : id) : 0u;
  const uint32_t sprite = REX_LOAD_U8(tabla + cid);
  if (cid != id) REX_STORE_U32(st + 28, cid);
  const uint32_t res = g ? REX_LOAD_U32(g + 16) : 0;
  const uint32_t lista = res ? REX_LOAD_U32(res + 28) : 0;
  const uint32_t slot = lista && sprite != 0xFF ? lista + 4 * sprite : 0;
  const uint32_t src = slot ? REX_LOAD_U32(slot) : 0;
  const uint32_t bank = REX_LOAD_U32(0x8238CE10);
  const bool disco = rect[0] >= dbz3::roster::kWheelDisk;
  bool sustituido = false;
  static uint32_t buf[2]{};
  uint32_t& dst = buf[lado == 1];
  if (rect[0] >= 0 && src && bank &&
      (disco ? dbz3::roster::WideWheel() : uint32_t(rect[0]) < REX_LOAD_U32(bank + 16)) &&
      REX_LOAD_U32(src + 0xB4) == 3) {
    if (!dst) dst = dbz3::roster::GuestAlloc(0x100);
    if (dst) {
      for (uint32_t off = 0; off < 0xD0; off += 4) {
        uint32_t v = REX_LOAD_U32(src + off);
        if (v >= src && v < src + 0xD0) v = v - src + dst;
        REX_STORE_U32(dst + off, v);
      }
      REX_STORE_U32(dst + 0xB0, uint32_t(dbz3::roster::BindWheelSprite(id, 4, rect[0])));
      for (int k = 0; k < 4; ++k)
        REX_STORE_U32(dst + 0xC0 + 4 * k, std::bit_cast<uint32_t>(float(rect[1 + k])));
      REX_STORE_U32(slot, dst);
      sustituido = true;
    }
  }

  static const bool diag = std::getenv("DBZ3_OJOS_DIAG") != nullptr;
  static std::array<std::tuple<uint32_t, int, int, int>, 3> anterior{};
  if (diag) {
    const auto actual = std::make_tuple(id, traje, forma, sustituido ? rect[0] : -1);
    auto& previo = anterior[lado + 1];
    if (actual != previo) {
      REXLOG_INFO("dbz3 ojos: lado {} id {} traje {} forma {} textura {}", lado + 1, id, traje, forma,
                  sustituido ? rect[0] : -1);
      previo = actual;
    }
  }
  const bool previo = t_ojos_neutros;
  t_ojos_neutros = !sustituido;
  orig(ctx, base);
  t_ojos_neutros = previo;
  if (sustituido) REX_STORE_U32(slot, src);
  if (cid != id) REX_STORE_U32(st + 28, id);
}

// Bandeja de "Edit Skills" (r3 = estado del editor, +188 lista equipada): sub_821B7C50 no
// dibuja las capsulas >= 595. Durante la llamada cada capsula nueva de la lista se presenta
// con un ID "prestado" < 595 (su registro intercambiado con el del prestado) y el nombre
// se pide con el ID real (sub_82146430: r3 = sprite, +24 textura; r5 = ID en el banco).
namespace {
constexpr int kMaxProxies = 48;   // SLOTS_PJ-08: ventana visible (9) + equipadas (7) x 2 jugadores; antes 16 cortaba en silencio
thread_local int t_proxy_n = 0;
thread_local uint32_t t_proxy_from[kMaxProxies];   // ID prestado (< 595)
thread_local uint32_t t_proxy_to[kMaxProxies];     // ID real (>= 595)

void SwapRecords(uint8_t* base, uint32_t a, uint32_t b) {
  const uint32_t recs = REX_LOAD_U32(kSkcRecs);
  for (uint32_t i = 0; i < 40; ++i) {
    const uint8_t t = REX_LOAD_U8(recs + 40 * a + i);
    REX_STORE_U8(recs + 40 * a + i, REX_LOAD_U8(recs + 40 * b + i));
    REX_STORE_U8(recs + 40 * b + i, t);
  }
}

// Presta un ID < 595 (que no este en `used`) a cada capsula nueva de `ids`, con los
// registros del catalogo intercambiados hasta ProxyEnd. Devuelve el ID a usar.
uint32_t ProxyFor(uint8_t* base, uint32_t real, const std::vector<uint32_t>& used) {
  for (int i = 0; i < t_proxy_n; ++i) {
    if (t_proxy_to[i] == real) return t_proxy_from[i];
  }
  if (t_proxy_n >= kMaxProxies) return real;
  uint32_t cand = 594;
  for (;;) {
    bool busy = std::find(used.begin(), used.end(), cand) != used.end();
    for (int i = 0; i < t_proxy_n && !busy; ++i) busy = t_proxy_from[i] == cand;
    if (!busy) break;
    if (--cand == 0) return real;
  }
  t_proxy_from[t_proxy_n] = cand;
  t_proxy_to[t_proxy_n] = real;
  ++t_proxy_n;
  SwapRecords(base, cand, real);
  return cand;
}

uint32_t RealOf(uint32_t v) {
  for (int i = 0; i < t_proxy_n; ++i) {
    if (t_proxy_from[i] == v) return t_proxy_to[i];
  }
  return v;
}

void ProxyEnd(uint8_t* base) {
  for (int i = t_proxy_n - 1; i >= 0; --i) SwapRecords(base, t_proxy_from[i], t_proxy_to[i]);
  t_proxy_n = 0;
}
}  // namespace

DBZ3_HOOK(sub_821B7C50, dbz3eu_sub_821B6A38) {
  const uint32_t st = ctx.r3.u32;
  const uint32_t n = dbz3::roster::CapsuleCount();
  static const bool ventana = rex::cvar::Query<bool>("dbz3_edit_skills_ventana");   // SLOTS_PJ-08 (apagado)
  if (!st || n <= 595 || t_proxy_n != 0) {
    orig(ctx, base);
    return;
  }
  const uint32_t cnt = std::min<uint32_t>(REX_LOAD_U32(st + 188), 7);
  std::vector<uint32_t> list(cnt);
  for (uint32_t k = 0; k < cnt; ++k) list[k] = REX_LOAD_U32(st + 192 + 4 * k);
  // SLOTS_PJ-08: la bandeja dibuja su ventana de 9 capsulas (bloque de la pestana +8) y el original
  // se salta las >= 595. Con el ajuste, esas 9 se presentan con un ID prestado igual que las equipadas.
  uint32_t vis = 0;
  constexpr uint32_t kVis = 9;
  std::vector<uint32_t> used = list;   // un prestado no puede ser ni una equipada ni una visible: al deshacer la pisaria
  if (ventana) {
    vis = st + 76 + 28 * (REX_LOAD_U32(st + 36) & 3) + 8;
    for (uint32_t k = 0; k < kVis; ++k) used.push_back(REX_LOAD_U16(vis + 2 * k));
  }
  for (uint32_t k = 0; k < cnt; ++k) {
    if (list[k] >= 595 && list[k] < n) REX_STORE_U32(st + 192 + 4 * k, ProxyFor(base, list[k], used));
  }
  if (vis) {
    for (uint32_t k = 0; k < kVis; ++k) {
      const uint32_t v = used[cnt + k];
      if (v >= 595 && v < n) REX_STORE_U16(vis + 2 * k, uint16_t(ProxyFor(base, v, used)));
    }
  }
  if (t_proxy_n == 0) {
    orig(ctx, base);
    return;
  }
  orig(ctx, base);
  for (uint32_t k = 0; k < cnt; ++k) REX_STORE_U32(st + 192 + 4 * k, RealOf(REX_LOAD_U32(st + 192 + 4 * k)));
  if (vis) {
    for (uint32_t k = 0; k < kVis; ++k) REX_STORE_U16(vis + 2 * k, uint16_t(RealOf(REX_LOAD_U16(vis + 2 * k))));
  }
  ProxyEnd(base);
}

// Antes del combate en el modo 5 (cfg +2018) sub_820FE3D8 limpia las listas de
// capsulas de la seleccion (r3: jugadores de 80 B, +68 n, +70 7 x s16) y borra las >= 595:
// mismas capsulas prestadas durante la llamada.
DBZ3_HOOK(sub_820FE3D8, dbz3eu_sub_820FE4D8) {
  const uint32_t sel = ctx.r3.u32;
  const uint32_t n = dbz3::roster::CapsuleCount();
  int players = sel ? int16_t(REX_LOAD_U16(sel + 336)) : 0;
  if (players <= 0) players = 2;
  players = std::min(players, 4);
  if (!sel || n <= 595 || t_proxy_n != 0) {
    orig(ctx, base);
    return;
  }
  std::vector<uint32_t> used;
  for (int p = 0; p < players; ++p) {
    for (uint32_t k = 0; k < 7; ++k) used.push_back(REX_LOAD_U16(sel + 70 + 80 * p + 2 * k));
  }
  for (int p = 0; p < players; ++p) {
    for (uint32_t k = 0; k < 7; ++k) {
      const uint32_t a = sel + 70 + 80 * p + 2 * k;
      const uint32_t v = REX_LOAD_U16(a);
      if (v >= 595 && v < n) REX_STORE_U16(a, uint16_t(ProxyFor(base, v, used)));
    }
  }
  // El requisito del registro (+16 y +18: otra capsula de la lista) lleva el ID real: sin pasarlo tambien al
  // prestado, el filtro no lo encontraba y quitaba toda transformacion nueva a partir de la segunda.
  std::vector<std::pair<uint32_t, uint16_t>> requisitos;   // direccion y valor original
  const uint32_t recs = REX_LOAD_U32(kSkcRecs);
  for (int i = 0; i < t_proxy_n; ++i) {
    for (uint32_t c = 16; c <= 18; c += 2) {
      const uint32_t a = recs + 40 * t_proxy_from[i] + c;
      const uint16_t req = REX_LOAD_U16(a);
      for (int j = 0; j < t_proxy_n; ++j) {
        if (t_proxy_to[j] != req) continue;
        requisitos.emplace_back(a, req);
        REX_STORE_U16(a, uint16_t(t_proxy_from[j]));
        break;
      }
    }
  }
  orig(ctx, base);
  if (t_proxy_n == 0) return;
  for (const auto& [a, req] : requisitos) REX_STORE_U16(a, req);
  for (int p = 0; p < players; ++p) {
    for (uint32_t k = 0; k < 7; ++k) {
      const uint32_t a = sel + 70 + 80 * p + 2 * k;
      REX_STORE_U16(a, uint16_t(RealOf(REX_LOAD_U16(a))));
    }
  }
  ProxyEnd(base);
}

DBZ3_HOOK(sub_82146430, dbz3eu_sub_821A1F00) {
  for (int i = 0; i < t_proxy_n; ++i) {
    if (ctx.r5.u32 == t_proxy_from[i]) {
      ctx.r5.u64 = t_proxy_to[i];
      REX_STORE_U16(ctx.r3.u32 + 24, uint16_t(t_proxy_to[i]));
      break;
    }
  }
  // ID sin entrada en el banco (#AZT: +0x10 n, +0x14 indice, +0x18 primer ID): el juego leeria fuera del
  // indice. Pasa con una capsula nueva cuyo nombre no esta en ese banco (capsula unica sin forma_unica.py).
  if (const uint32_t bank = ctx.r4.u32) {
    const uint32_t k = ctx.r5.u32 - REX_LOAD_U32(bank + 24);
    if (k >= REX_LOAD_U32(bank + 16) || !REX_LOAD_U32(bank + REX_LOAD_U32(bank + 20) + 4 * k)) {
      static int logged = 0;
      if (logged++ < 10) REXLOG_WARN("dbz3 roster: capsula {} sin nombre en el banco {:08X} (n {}, indice {:X}, primer ID {})", ctx.r5.u32, bank, REX_LOAD_U32(bank + 16), REX_LOAD_U32(bank + 20), REX_LOAD_U32(bank + 24));
      return;
    }
  }
  orig(ctx, base);
}

// Panel de descripcion de "Edit Skills" (sub_821BB680: r4 = capsula; carga data_usi
// 2079 + ID con sub_82083968). La lista de capacidades lo pide solo para ID < 595
// (sub_821B95D0, tras sub_821B7218 = capsula bajo el cursor): para una capsula nueva esa
// llamada devuelve 594 y el panel recibe el ID real, con su descripcion propia
// (roster.toml `descripcion`; sin ella el panel no sale, como antes).
namespace {
constexpr uint32_t kDescStand = 594;
thread_local uint32_t t_desc_real = 0;
thread_local uint32_t t_desc_fid = 0;
thread_local uint32_t t_desc_from = 0;
}  // namespace

DBZ3_HOOK(sub_821B7218, dbz3eu_sub_821B6000) {
  const uint32_t ret = uint32_t(ctx.lr);
  orig(ctx, base);
  t_desc_real = 0;
  if (ret == dbz3::GuestAddr(0x821B98E8, 0x821B86D0) && ctx.r3.s32 >= 595 && dbz3::roster::g_cap_desc.count(ctx.r3.u32)) {
    t_desc_real = ctx.r3.u32;
    ctx.r3.u64 = kDescStand;
  }
}

DBZ3_HOOK(sub_821BB680, dbz3eu_sub_821BA468) {
  uint32_t fid = 0;
  if (t_desc_real && ctx.r4.u32 == kDescStand) {
    ctx.r4.u64 = t_desc_real;
    fid = dbz3::roster::g_cap_desc[t_desc_real];
  } else if (auto it = dbz3::roster::g_cap_desc.find(ctx.r4.u32); it != dbz3::roster::g_cap_desc.end()) {
    fid = it->second;      // otras pantallas que ya pasan el ID real
  }
  t_desc_real = 0;
  t_desc_from = fid ? 0x10000u | (2079u + ctx.r4.u32) : 0;
  t_desc_fid = fid ? 0x10000u | fid : 0;
  orig(ctx, base);
  t_desc_from = t_desc_fid = 0;
}

// Nombres de las capsulas del personaje (data_usi 0x82373D68[ID], u16 x 44): para los
// IDs >= 44 el juego lee fuera de la tabla; durante la llamada, el fichero que pediria se
// cambia por el suyo (g_hud_fid). sub_821B6B98: r3 = ID (combate); sub_821B9F90: r5 =
// casilla del select (ID con la tabla casilla -> ID).
namespace {
thread_local uint32_t t_hud_from = 0;
thread_local uint32_t t_hud_to = 0;

bool HudRemap(uint8_t* base, int32_t id) {
  auto it = id >= 44 ? dbz3::roster::g_hud_fid.find(uint32_t(id)) : dbz3::roster::g_hud_fid.end();
  if (it == dbz3::roster::g_hud_fid.end()) return false;
  // mismo valor que calcula el juego: lhax + oris 1
  t_hud_from = uint32_t(int32_t(int16_t(REX_LOAD_U16(dbz3::roster::kHudFace + 2 * uint32_t(id))))) | 0x10000u;
  t_hud_to = 0x10000u | (uint32_t(it->second) & 0xFFFF);
  return true;
}
}  // namespace

DBZ3_HOOK(sub_821B6B98, dbz3eu_sub_821B5980) {
  const bool remap = HudRemap(base, ctx.r3.s32);
  orig(ctx, base);
  if (remap) t_hud_from = t_hud_to = 0;
}

DBZ3_HOOK(sub_821B9F90, dbz3eu_sub_821B8D78) {
  const uint32_t slot = ctx.r5.u32;
  const bool remap = slot < 64 && HudRemap(base, int16_t(REX_LOAD_U16(dbz3::roster::kSlotToId + 2 * slot)));
  orig(ctx, base);
  if (remap) t_hud_from = t_hud_to = 0;
}

// Carga de un fichero (r3 = 0x10000 | indice de data_usi): durante el panel de una
// capsula nueva, 2079 + ID se cambia por su descripcion.
DBZ3_HOOK(sub_82083968, dbz3eu_sub_82083968) {
  if (static const bool cdiag = std::getenv("DBZ3_CARGA_DIAG") != nullptr; cdiag)
    REXLOG_INFO("dbz3 carga-diag: fichero {} desde {:08X}", ctx.r3.u32, uint32_t(ctx.lr));
  if (t_desc_from && ctx.r3.u32 == t_desc_from) ctx.r3.u64 = t_desc_fid;
  if (t_hud_from && ctx.r3.u32 == t_hud_from) ctx.r3.u64 = t_hud_to;
  // banco de nombres -> su copia con la capsula unica (forma_unica.py)
  if (const auto it = dbz3::roster::g_bank_redirect.find(ctx.r3.u32); it != dbz3::roster::g_bank_redirect.end())
    ctx.r3.u64 = it->second;
  orig(ctx, base);
}

// Puntos de anclaje del luchador (sub_82112AB0: golpes/efectos pegados a un hueso). El juego
// traduce cada "hueso estandar" (31: cintura, estomago, cuello, cabeza, manos, nodos NW/NH,
// pelo, boca...) a un hueso del modelo con la tabla s16 de player +2956, buscando por nombre.
// Un modelo portado (Shin Budokai, IW...) no tiene todos esos huesos y la tabla queda a -1:
// el juego multiplicaba -1 x 64 y escribia fuera de la matriz (cierre en combate, RE
// 2026-10-04 con Gohan del Futuro). Los huecos se rellenan con la cabeza (pelo, boca, cara,
// NH) o la raiz.
namespace {
void FixAnchorTable(uint8_t* base, uint32_t pl) {
  const uint32_t tbl = REX_LOAD_U32(pl + 2956);
  if (tbl < 0x40000000u || tbl >= 0xA0000000u) return;
  const int16_t marker = int16_t(REX_LOAD_U16(tbl + 2 * 12));
  static uint32_t dumped[8] = {};
  static uint32_t ndumped = 0;
  if (ndumped < 8 && std::find(dumped, dumped + ndumped, tbl) == dumped + ndumped) {
    dumped[ndumped++] = tbl;
    std::string t;
    for (uint32_t i = 0; i < 31; ++i) t += std::to_string(int16_t(REX_LOAD_U16(tbl + 2 * i))) + " ";
    REXLOG_INFO("dbz3: anchor tabla {:08X}: {}", tbl, t);
  }
  for (uint32_t i = 0; i < 31; ++i) {
    if (int16_t(REX_LOAD_U16(tbl + 2 * i)) >= 0) continue;
    // Missing face/hair/jaw bones (PSP models): point them at the left-foot marker
    // (slot 12), an unskinned leaf, so lip-sync/hair rotations move nothing
    // visible. Pointing them at the head bent the head into the chest.
    REX_STORE_U16(tbl + 2 * i, uint16_t(marker >= 0 ? marker : 0));
  }
  // Effects attached to a standard slot (desc +10): a slot outside the 31-entry
  // table reads past it and yields a wild bone index (SB ports crashed here).
  static int logged = 0;
  for (uint32_t n = REX_LOAD_U32(pl + 2752), guard = 0; n >= 0x40000000u && n < 0xA0000000u && guard < 256;
       n = REX_LOAD_U32(n + 44), ++guard) {
    const uint32_t d = REX_LOAD_U32(n + 32);
    if (d < 0x40000000u || d >= 0xA0000000u) continue;
    const uint16_t slot = REX_LOAD_U16(d + 10);
    const int16_t bone = slot < 31 ? int16_t(REX_LOAD_U16(tbl + 2 * slot)) : -1;
    if (slot < 31 && bone >= 0 && bone < 256) continue;
    if (logged++ < 20) REXLOG_INFO("dbz3: anchor fix: efecto {:08X} slot {} hueso {} -> 0", d, slot, bone);
    REX_STORE_U16(d + 10, 0);
  }
}
}  // namespace

DBZ3_HOOK(sub_82112AB0, dbz3eu_sub_82112BB0) {
  FixAnchorTable(base, ctx.r3.u32);
  orig(ctx, base);
}

// Select: siguiente traje (r3 = casilla, r4 = trajes, r5 = actual, r6 = paso). El juego
// no da la vuelta en la casilla de Goku (su traje 3 es de evento: salta 2 -> 4 y el 4 es
// el ultimo). Con trajes anadidos: recorrido circular de todos, sin el 3 en Goku.
int dbz3_select_active_cell();  // select_ext.cpp

static void PasoTraje(PPCContext& ctx, uint8_t* base, Dbz3GuestFn orig) {
  const int slot = int16_t(ctx.r3.u32 & 0xFFFF);
  // v1.4.1: en una casilla nueva se recorren SOLO los trajes del personaje nuevo (antes los
  // del anfitrion: Janemba sobre Krillin ofrecia trajes que no tiene).
  if (const int vc = dbz3_select_active_cell(); vc >= 0 && vc < dbz3::roster::VirtualCellCount()) {
    const int n = dbz3::roster::CostumeCountOf(dbz3::roster::GetVirtualCell(vc).id);
    if (n > 0) {
      const int cur = int16_t(ctx.r5.u32 & 0xFFFF);
      const int step = int16_t(ctx.r6.u32 & 0xFFFF);
      ctx.r3.u64 = uint64_t(int64_t(((cur + step) % n + n) % n));
      return;
    }
  }
  if (slot < 0 || !dbz3::roster::SlotHasExtraCostumes(uint32_t(slot))) {
    orig(ctx, base);
    return;
  }
  const int count = int16_t(ctx.r4.u32 & 0xFFFF);
  const int cur = int16_t(ctx.r5.u32 & 0xFFFF);
  const int step = int16_t(ctx.r6.u32 & 0xFFFF);
  // Goku: la tabla cuenta los trajes elegibles (0, 1, 2, 4 y los anadidos 5, 6...)
  const bool skip3 = slot == 0;
  const int n = count;
  if (skip3 && dbz3::roster::g_slot_extra[0] > 0) {   // cualquier traje anadido de Goku, no solo los ampliados (SK1 25/12)
    const int next = dbz3::limites::Siguiente(n, dbz3::roster::g_slot_nat[0], dbz3::roster::g_slot_extra[0], cur, step);
    if (next >= 0) {
      ctx.r3.u64 = uint32_t(next);
      return;
    }
  }
  if (!skip3 && slot < 64) {
    // Piccolo (piccolorr 31/10): con un nativo bloqueado en la partida (3 de 4 elegibles) el traje anadido es el indice 4, no el 3
    // (el 3 es el nativo bloqueado, que salia al pulsar el cambio de traje y el anadido nunca). Se recorren los e elegibles y luego
    // los anadidos: posicion >= e -> indice nat + (pos - e).
    const int extra = dbz3::roster::g_slot_extra[slot].load(), nat = dbz3::roster::g_slot_nat[slot].load(), e = n - extra;
    if (extra > 0 && e > 0 && e < nat) {
      int pos = cur >= nat ? e + (cur - nat) : std::min(cur, e - 1);
      pos = ((pos + step) % n + n) % n;
      ctx.r3.u64 = uint64_t(int64_t(pos < e ? pos : nat + (pos - e)));
      return;
    }
  }
  int pos = (skip3 && cur > 3) ? cur - 1 : cur;
  pos = n > 0 ? ((pos + step) % n + n) % n : 0;
  ctx.r3.u64 = uint64_t(int64_t((skip3 && pos >= 3) ? pos + 1 : pos));
}
// Los trajes que se ganan en un What-If se saltan hasta ganarlos.
DBZ3_HOOK(sub_8217A5A0, dbz3eu_sub_8217A558) {
  const uint64_t slot = ctx.r3.u64, trajes = ctx.r4.u64, paso = ctx.r6.u64;
  const int vc = dbz3_select_active_cell();
  uint32_t id = 0;
  while (id < 44 && REX_LOAD_U16(dbz3::GA(0x82020668) + id * 2) != (slot & 0xFFFF)) ++id;
  if (vc >= 0 && vc < dbz3::roster::VirtualCellCount()) id = 44;   // casilla nueva: sus trajes no son premio
  for (int i = 0; i < 32; ++i) {
    PasoTraje(ctx, base, orig);
    if (id >= 44 || !dbz3::roster::TrajeBloqueado(id, int16_t(ctx.r3.u32 & 0xFFFF))) return;
    ctx.r5.u64 = ctx.r3.u64, ctx.r3.u64 = slot, ctx.r4.u64 = trajes;
    ctx.r6.u64 = int16_t(paso & 0xFFFF) ? paso : 1;
  }
}

// Fichero de datos localizado de la imagen US/NA (sub_821D3EB8: ruta de la ranura 1 de AFS segun el idioma Xbox que da
// sub_8221CD48). El ejecutable NA solo trae las rutas de ingles (data_usi), frances (data_fra) y espanol (data_spn) en su tabla
// 0x82375620: aleman (3) e italiano (6) caen en data_usi y TODO el juego sale en ingles (medido 1/11 con REX_DBZ3_LANGUAGE=3 y
// 6: ranura 1 = data_usi; con 4 y 5 = fra y spn; la imagen EU con 3 = data_ger y sale en aleman). El juego original NA hace lo
// mismo. Los us/data_ger.afs y us/data_ita.afs del jugador (mismo formato que los de EU, roster_build los reconstruye) se usan si
// existen; si no, queda data_usi como en el original.
namespace {
bool HayDatosLocalizadosUS(const char* fichero) {
  const std::filesystem::path root = dbz3::HostDataRoot();
  std::error_code ec;
  return !root.empty() && std::filesystem::is_regular_file(root / "us" / fichero, ec);
}
}  // namespace

REX_HOOK_RAW(sub_821D3EB8) {
  __imp__sub_821D3EB8(ctx, base);
  if (dbz3::g_guest_eu) return;
  constexpr uint32_t kRutaUsi = 0x820245F8;   // "/usr/data_usi.afs" (devuelta cuando el idioma no tiene ruta propia)
  const uint32_t ruta = ctx.r3.u32;
  if (ruta != kRutaUsi) return;
  auto texto = [&](uint32_t& dir, const char* s) {
    if (!dir) {
      dir = dbz3::roster::GuestAlloc(32);
      if (dir) std::memcpy(base + dir, s, std::strlen(s) + 1);
    }
    return dir;
  };
  // XEX US sobre datos EU: XGetLanguage=EN da data_usi, que no existe en PAL.
  // Conserva /usr (el juego lo traduce a D:\us), para que el montaje de carpeta
  // o ISO abra el data_eng de EU. El XEX EU ya trae la ruta inglesa correcta.
  if (dbz3::settings::JapaneseUiOnly()) {
    static uint32_t s_eng = 0;
    const uint32_t eng = texto(s_eng, "/usr/data_eng.afs");
    if (eng) ctx.r3.u64 = eng;
    return;
  }
  sub_8221CD48(ctx, base);
  const uint32_t idioma = ctx.r3.u32;
  static uint32_t s_ger = 0, s_ita = 0;
  static const bool s_hay_ger = HayDatosLocalizadosUS("data_ger.afs"), s_hay_ita = HayDatosLocalizadosUS("data_ita.afs");
  // portugues (idioma 9 solo de interfaz: el juego va en ingles) y japones (2): copias de data_usi con las escenas propias traducidas
  static const bool s_hay_por = HayDatosLocalizadosUS("data_por.afs"), s_hay_jpn = HayDatosLocalizadosUS("data_jpn.afs");
  static uint32_t s_por = 0, s_jpn = 0;
  uint32_t nueva = 0;
  if (idioma == 3 && s_hay_ger) nueva = texto(s_ger, "/usr/data_ger.afs");
  if (idioma == 6 && s_hay_ita) nueva = texto(s_ita, "/usr/data_ita.afs");
  if (idioma == 2 && s_hay_jpn) nueva = texto(s_jpn, "/usr/data_jpn.afs");
  if (idioma == 1 && dbz3::settings::UiLanguage() == 9 && s_hay_por) nueva = texto(s_por, "/usr/data_por.afs");
  ctx.r3.u64 = nueva ? nueva : ruta;
}
