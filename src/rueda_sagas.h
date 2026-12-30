// Saga de cada luchador para la rejilla (dbz3_rueda_sagas). Tabla host: no toca memoria guest.
// Generada a partir de la clasificacion del reparto; un mod que no figure cae en "Otros mods".
#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace dbz3::ingame::rueda_alt::reparto {
enum Saga : int { kClasico, kSaiyan, kCell, kBu, kPelis, kGt, kSuper, kXeno, kFusion, kCac, kOtros, kNumSagas };
struct Rotulo { const char* es; const char* en; };
inline constexpr std::array<Rotulo, kNumSagas> kRotulos{{
    {"Dragon Ball", "Dragon Ball"},
    {"Saiyan y Freezer", "Saiyan & Frieza"},
    {"Cell", "Cell"},
    {"Majin Buu", "Majin Buu"},
    {"Películas y OVAs", "Movies & OVAs"},
    {"GT", "GT"},
    {"Super", "Super"},
    {"Heroes y Xeno", "Heroes & Xeno"},
    {"Fusiones y EX", "Fusions & EX"},
    {"Héroe", "Created"},
    {"Otros mods", "Other mods"},
}};

// Por ID de los 44 huecos nativos (22-26 y 31 no son luchadores).
inline constexpr std::array<Saga, 44> kNativas{{
    kSaiyan, kClasico, kSaiyan, kCell, kBu, kBu, kBu, kSaiyan,
    kCell, kBu, kSaiyan, kSaiyan, kSaiyan, kSaiyan, kBu, kBu,
    kBu, kBu, kSaiyan, kSaiyan, kSaiyan, kSaiyan, kOtros, kOtros,
    kOtros, kOtros, kOtros, kSaiyan, kCell, kCell, kCell, kOtros,
    kCell, kCell, kBu, kBu, kBu, kBu, kPelis, kPelis,
    kPelis, kGt, kSaiyan, kCell,
}};

struct Mod { std::string_view carpeta; Saga saga; };
inline constexpr Mod kMods[] = {
    {"fab_arl_170", kClasico},
    {"fab_hoi_152", kPelis},
    {"fab_ner_190", kSaiyan},
    {"sdbh_jiren", kSuper},
    {"fab_bib_171", kBu},
    {"fab_mai_172", kClasico},
    {"fab_vgk_189", kSaiyan},
    {"BJK", kPelis},
    {"CLD", kSaiyan},
    {"COZ", kClasico},
    {"G13", kPelis},
    {"G14", kPelis},
    {"G15", kPelis},
    {"G19", kCell},
    {"GHF", kPelis},
    {"GJR", kPelis},
    {"GRD", kSaiyan},
    {"JES", kSaiyan},
    {"SD3", kGt},
    {"SD4", kGt},
    {"SPP", kBu},
    {"TAP", kPelis},
    {"TLS", kPelis},
    {"TPI", kClasico},
    {"TRF_v3", kSuper},
    {"UBL", kGt},
    {"ex20_celluza", kFusion},
    {"ex_barlot", kFusion},
    {"fab_bab_105", kBu},
    {"fab_bgn_127", kPelis},
    {"fab_blm_112", kClasico},
    {"fab_cli_115", kSuper},
    {"fab_gas_126", kPelis},
    {"fab_gs3_147", kBu},
    {"fab_gs4_148", kBu},
    {"fab_jkc_153", kClasico},
    {"fab_mrk_160", kSuper},
    {"fab_pui_166", kBu},
    {"fab_rum_167", kSuper},
    {"fab_tur_162", kClasico},
    {"heroe_xv2_hum", kCac},
    {"heroe_xv2_nmc", kCac},
    {"imp_iw_goku_gt", kGt},
    {"imp_iw_super17", kGt},
    {"imp_iw_vegeta_gt", kGt},
    {"karoly_ex", kFusion},
    {"kit1572_gotenks", kFusion},
    {"kit1572_vegetto", kFusion},
    {"port_gohan_futuro", kPelis},
    {"sdbh_a17_heroes", kXeno},
    {"sdbh_a17_super", kSuper},
    {"sdbh_a21", kXeno},
    {"sdbh_android_18_super", kSuper},
    {"sdbh_bardock_ssj", kPelis},
    {"sdbh_bardock_xeno", kXeno},
    {"sdbh_beerus", kSuper},
    {"sdbh_bergamo", kSuper},
    {"sdbh_bgt_rescate", kFusion},
    {"sdbh_broly_super", kSuper},
    {"sdbh_cabba", kSuper},
    {"sdbh_caulifla", kSuper},
    {"sdbh_champa", kSuper},
    {"sdbh_clx_rescate", kXeno},
    {"sdbh_cui", kSaiyan},
    {"sdbh_cumber_rescate", kXeno},
    {"sdbh_demigra", kXeno},
    {"sdbh_dyspo", kSuper},
    {"sdbh_evil_buu", kBu},
    {"sdbh_evil_buu_gris", kBu},
    {"sdbh_frost", kSuper},
    {"sdbh_fuu_rescate", kXeno},
    {"sdbh_ggo_rescate", kFusion},
    {"sdbh_gogeta_xeno", kFusion},
    {"sdbh_gohan_gt", kGt},
    {"sdbh_gohan_gt_baby", kGt},
    {"sdbh_gohan_xeno", kXeno},
    {"sdbh_goku_super", kGt},
    {"sdbh_goku_super_gok", kSuper},
    {"sdbh_goku_xeno", kXeno},
    {"sdbh_goku_xeno_gko", kXeno},
    {"sdbh_gran_saiyaman_2", kBu},
    {"sdbh_hatchiyack", kPelis},
    {"sdbh_hearts_rescate", kXeno},
    {"sdbh_hit", kSuper},
    {"sdbh_janemba_xeno", kXeno},
    {"sdbh_kale", kSuper},
    {"sdbh_kefla", kFusion},
    {"sdbh_kibito", kBu},
    {"sdbh_king_piccolo", kPelis},
    {"sdbh_krillin_super", kSuper},
    {"sdbh_mira", kXeno},
    {"sdbh_muten_roshi", kClasico},
    {"sdbh_pan_gt", kGt},
    {"sdbh_piccolo_daimaku", kClasico},
    {"sdbh_pikkon", kPelis},
    {"sdbh_shenron_1", kGt},
    {"sdbh_shenron_2", kGt},
    {"sdbh_shenron_5", kGt},
    {"sdbh_shenron_6", kGt},
    {"sdbh_shenron_7", kGt},
    {"sdbh_sla_rescate", kXeno},
    {"sdbh_slug", kPelis},
    {"sdbh_super_android_13", kPelis},
    {"sdbh_super_baby_2", kGt},
    {"sdbh_super_buu", kBu},
    {"sdbh_super_janemba", kPelis},
    {"sdbh_tenshinhan_super", kSuper},
    {"sdbh_toppo_fix", kSuper},
    {"sdbh_towa", kXeno},
    {"sdbh_trunks_super_fab", kBu},
    {"sdbh_trunks_xeno", kXeno},
    {"sdbh_v2_cell_sdbh", kCell},
    {"sdbh_v2_cell_x", kXeno},
    {"sdbh_v2_chilled", kPelis},
    {"sdbh_v2_cooler_metal", kPelis},
    {"sdbh_v2_cooler_metal_xeno", kXeno},
    {"sdbh_v2_cyborg_tao", kClasico},
    {"sdbh_v2_dabura_xeno", kXeno},
    {"sdbh_v2_dodoria", kSaiyan},
    {"sdbh_v2_gohan_adulto", kBu},
    {"sdbh_v2_golden_freezer", kSuper},
    {"sdbh_v2_jaco", kSuper},
    {"sdbh_v2_zangya", kPelis},
    {"sdbh_v2_zarbon", kSaiyan},
    {"sdbh_vados", kSuper},
    {"sdbh_vegeks_xeno", kFusion},
    {"sdbh_vegeta_super", kSaiyan},
    {"sdbh_vegito_v3", kFusion},
    {"sdbh_vegito_xeno", kFusion},
    {"sdbh_vgo_rescate", kXeno},
    {"sdbh_whis", kSuper},
    {"sdbh_zamasu", kSuper},
    {"sdbh_zamasu_fusion", kFusion},
    {"vegenks_ex", kFusion},
    {"vis_b2_fat_gotenks", kFusion},
    {"vis_b2_ghost_gotenks", kFusion},
    {"vis_iw_vegeta_saiyan", kSaiyan},
    {"vis_sdbh_goku_black", kSuper},
};

constexpr Saga DeNativo(int id) { return id >= 0 && id < 44 ? kNativas[size_t(id)] : kOtros; }
constexpr Saga DeMod(std::string_view carpeta) {
  for (const auto& m : kMods)
    if (m.carpeta == carpeta) return m.saga;
  return kOtros;
}

// Pestanas: 0 = Todos, 1 = Favoritos, 2.. = sagas. Devuelve la siguiente en `delta` que tenga
// luchadores (bit k de `llenas`); si ninguna, Todos.
constexpr int Pestana(int actual, int delta, int total, uint32_t llenas) {
  for (int k = 0, p = actual; k < total; ++k) {
    p = (p + delta % total + total) % total;
    if (p == 0 || ((llenas >> p) & 1u)) return p;
  }
  return 0;
}

// Salto de grupo en una lista ya ordenada: primera posicion del grupo siguiente o anterior.
// `clave(i)` agrupa (saga en Todos, inicial dentro de una saga). La posicion 0 es Aleatorio.
template <typename Clave>
constexpr int Salto(int pos, int delta, int n, Clave clave) {
  if (n <= 2) return pos;
  auto inicio = [&](int i) {
    while (i > 1 && clave(i - 1) == clave(i)) --i;
    return i;
  };
  if (pos < 1) return delta > 0 ? 1 : inicio(n - 1);
  if (delta > 0) {
    int i = pos + 1;
    while (i < n && clave(i) == clave(pos)) ++i;
    return i < n ? i : 1;
  }
  const int i = inicio(pos);
  if (i != pos) return i;
  return inicio(i > 1 ? i - 1 : n - 1);
}
}  // namespace dbz3::ingame::rueda_alt::reparto
