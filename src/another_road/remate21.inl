// Incluido por roster_ext.cpp en dbz3::roster. Sólo en el hilo del juego.
// El 8 no es una plaza prestada. No registrar su banco en la rueda ni en g_new_caps.
std::string HuellaSesion(const std::filesystem::path& ruta) {
  struct Dato { std::uintmax_t tam = 0; std::filesystem::file_time_type fecha{}; std::string sha; };
  static std::mutex mutex;
  static std::map<std::filesystem::path, Dato> vistas;
  std::error_code ec;
  Dato d;
  d.tam = std::filesystem::file_size(ruta, ec);
  if (ec) return {};
  d.fecha = std::filesystem::last_write_time(ruta, ec);
  if (ec) return {};
  std::lock_guard lock(mutex);
  auto& v = vistas[ruta];
  if (v.sha.empty() || v.tam != d.tam || v.fecha != d.fecha) {
    d.sha = launcher::Sha256File(ruta);
    v = std::move(d);
  }
  return v.sha;
}

namespace {
struct FichaRemate {
  uint32_t fid[4]{};  // dos modelos, ANM base compartida y CAM/CCM/SPX
  std::string huella[4];
  uint32_t cap = 0;
};
FichaRemate remate;
constexpr uint32_t filaRemate = kChar372 + 8 * 372;
constexpr uint32_t reservaRemate = 0x1000 + kSkcRec * 4096;
uint32_t sombra = 0;  // un único bloque privado reutilizable, propiedad de esta imagen
struct BandejaRemate {
  uint32_t rec = 0;
  uint16_t n = 0, pos = 0, antes = 0;
};
struct DueloRemate {
  uint32_t cab = 0, tabla = 0, anm = 0, cam = 0;
  BandejaRemate lados[2];
};
DueloRemate dueloAR;

bool FicheroRemate(const FichaRemate& f, int k) {
  const auto p = ModsRoot() / "_roster/us/data_cmn.afs" / std::to_string(f.fid[k]) / "geom.bin";
  std::error_code ec;
  const auto tam = std::filesystem::file_size(p, ec);
  return !ec && tam && tam <= (4u << 20) && f.huella[k].size() == 64 &&
         HuellaSesion(p) == f.huella[k];
}

bool LeerFichaRemate(const toml::table& t) {
  remate = {};
  if (!t.contains("sha_ar0") && !t.contains("capsula_ar")) return true;  // montaje privado anterior
  const auto modelos = Ints(t["modelos_ar"]);
  if (modelos.size() != 3 || !REXCVAR_QUERY(bool, dbz3_afs_append)) return false;
  FichaRemate f;
  const int64_t ids[] = {modelos[0], modelos[1], Int(t["anm_ar"], -1), Int(t["cam_ar"], -1)};
  const int64_t cap = Int(t["capsula_ar"], -1);
  for (int k = 0; k < (cap < 0 ? 2 : 4); ++k) {
    if (ids[k] < 3990 || ids[k] >= 65535 || !FidFits(ids[k], WideWheel()) ||
        std::find(ids, ids+k, ids[k]) != ids+k) return k >= 2;
    f.fid[k] = uint32_t(ids[k]);
    f.huella[k] = t["sha_ar" + std::to_string(k)].value_or(std::string{});
    if (!FicheroRemate(f, k)) return k >= 2;
  }
  if (cap >= 596 && cap < 1984 && cap != 934) {
    // Detectar una cápsula de otro montaje aunque los cuatro ficheros sigan intactos.
    std::string firma = "AR21|" + std::to_string(cap);
    for (int k = 0; k < 4; ++k)
      firma += "|" + std::to_string(f.fid[k]) + "@" + f.huella[k];
    const auto sello = t["sello_ar"].value_or(std::string{});
    if (sello.size() != 64 || launcher::Sha256String(firma) != sello) return true;
    f.cap = uint32_t(cap);
    remate = std::move(f);
  }
  return true;
}

bool MontajeRemate() {
  std::error_code ec;
  const auto mods = ModsRoot();
  for (const auto* mod : {"ar_trunks20", "_roster"}) {
    if (std::filesystem::exists(mods / mod / ".disabled", ec) || ec) return false;
  }
  if (!std::filesystem::is_regular_file(mods / "ar_trunks20/traje.toml", ec) || ec) return false;
  for (int k = 0; k < 4; ++k)
    if (!FicheroRemate(remate, k)) return false;
  return true;
}

// Validar ambos lados antes de escribir. Las tablas ANM/CAM son por actor,
// por lo que un espejo mixto (8 privado contra 8 normal) se queda de serie.
unsigned PlanRemate(Guest& g, uint32_t cfg, DueloRemate& plan) {
  unsigned lados = 0;
  for (int i = 0; i < 2; ++i) {
    const uint32_t r = cfg + 16 + 80 * i;
    const bool pedido = another_road::trunks20::ActorEnDuelo(i);
    if (g.U16(r + 16) != 8) {
      if (pedido) return 0;
      continue;
    }
    if (!pedido || g.U16(r + 18) != IndiceTrunksAR() || g.U16(r + 20) > 1) return 0;
    const auto n = g.U16(r + 52);
    if (!n || n > 7) return 0;
    uint16_t pos = n;
    for (uint16_t k = 0; k < n; ++k) {
      const auto c = g.U16(r + 54 + 2*k);
      if (c == remate.cap || !c || c == 0xffff) return 0;
      if (c == 49) {
        if (pos != n) return 0;
        pos = k;
      }
    }
    if (pos == 7) return 0;  // no expulsar una cápsula de la bandeja del usuario
    plan.lados[i] = {r, n, pos, g.U16(r + 54 + 2*pos)};
    lados |= 1u << i;
  }
  return lados;
}

// Las fichas de 45 y 47, el inventario, las listas guardadas y el catálogo
// visible quedan intactos. Conservar clase y coste de la 49 sólo en esta copia.
bool PrepararCatalogoAR(Guest& g, DueloRemate& plan) {
  EnsureCapsules();
  plan.cab = g.U32(kSkcHdrPtr);
  plan.tabla = g.U32(kSkcRecPtr);
  if (!g_caps_done.load() || !plan.cab || plan.cab == sombra ||
      std::memcmp(g.P(plan.cab), "#SKC", 4) || g_new_caps.count(remate.cap) ||
      g_cap_owner_add.count(remate.cap)) return false;
  const uint32_t n = g.U32(plan.cab + 16), off = g.U32(plan.cab + 20);
  if (off < 24 || off > 0x1000 || n < 596 || n > 4096 || n > CatalogueLimit() ||
      plan.cab + off != plan.tabla || plan.tabla < plan.cab) return false;
  const uint32_t fuente = plan.tabla + 49 * kSkcRec;
  if (!(g.U32(fuente + 4) & (1u << 8)) || g.U8(fuente + 15) != 50) return false;
  if (remate.cap < n) {
    auto* a = g.P(plan.tabla + remate.cap * kSkcRec);
    if (std::any_of(a, a + kSkcRec, [](uint8_t b) { return b != 0; })) return false;
  }
  if (!sombra) sombra = g.Alloc(reservaRemate);
  if (!sombra) return false;
  const uint32_t total = std::max(n, remate.cap + 1);
  std::memcpy(g.P(sombra), g.P(plan.cab), off + kSkcRec * n);
  if (total > n) std::memset(g.P(sombra + off + kSkcRec*n), 0, kSkcRec*(total-n));
  g.W32(sombra + 16, total);
  const uint32_t registro = sombra + off + kSkcRec * remate.cap;
  std::memcpy(g.P(registro), g.P(fuente), kSkcRec);
  g.W32(registro, 0);
  g.W32(registro + 4, 1u << 8);
  g.W8(registro + 14, 3);  // base y SSJ
  g.W32(registro + 16, 0);
  g.W32(registro + 28, 0);
  g.W32(registro + 32, 0);
  return true;
}
}  // namespace

void ConfigurarRemateAR(uint32_t cfg) {
  if (!g_memory || !TrunksARActivo() || !remate.cap || dueloAR.cab || !cfg ||
      !sdbh::PermitirRemateAR() || another_road::trunks20::Traje() != IndiceTrunksAR()) return;
  const auto inicio = std::chrono::steady_clock::now();
  Guest g(g_memory);
  DueloRemate plan{};
  const auto lados = PlanRemate(g, cfg, plan);
  plan.anm = g.U32(filaRemate);
  plan.cam = g.U32(filaRemate + 0x20);
  if (!lados || plan.anm != 399 || plan.cam != 396 || g.U32(filaRemate+4) != 0xffffffffu ||
      g.U32(filaRemate+8) != 398 || !MontajeRemate() || !PrepararCatalogoAR(g, plan) ||
      !sdbh::RegistrarRemateAR(lados)) {
    REXLOG_WARN("dbz3 AR21: remate omitido por ficha, bandeja o banco incompatible");
    return;
  }
  dueloAR = plan;
  g.W32(kSkcHdrPtr, sombra);
  g.W32(kSkcRecPtr, sombra + g.U32(sombra + 20));
  g.W32(filaRemate, remate.fid[2]);
  g.W32(filaRemate + 0x20, remate.fid[3]);
  for (auto& b : plan.lados) {
    if (!b.rec) continue;
    g.W16(b.rec + 54 + 2*b.pos, uint16_t(remate.cap));
    if (b.pos == b.n) g.W16(b.rec + 52, uint16_t(b.n + 1));
  }
  REXLOG_INFO("dbz3 AR21: Burning Attack lados={} traje={} ANM={} CAM={} capsula={} ms={:.1f}",
              lados, IndiceTrunksAR(), remate.fid[2], remate.fid[3], remate.cap,
              std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - inicio).count());
}

void CerrarRemateAR() {
  if (!dueloAR.cab) return;
  sdbh::RetirarRemateAR();
  Guest g(g_memory);
  // Un relevo puede haber preparado ya la siguiente CFG. No pisar escrituras ajenas.
  for (const auto& b : dueloAR.lados) {
    if (!b.rec || g.U16(b.rec + 16) != 8 || g.U16(b.rec + 18) != IndiceTrunksAR() ||
        g.U16(b.rec + 54 + 2*b.pos) != remate.cap) continue;
    g.W16(b.rec + 54 + 2*b.pos, b.antes);
    if (b.pos == b.n && g.U16(b.rec + 52) == b.n + 1) g.W16(b.rec + 52, b.n);
  }
  if (g.U32(filaRemate) == remate.fid[2]) g.W32(filaRemate, dueloAR.anm);
  if (g.U32(filaRemate + 0x20) == remate.fid[3]) g.W32(filaRemate + 0x20, dueloAR.cam);
  if (g.U32(kSkcHdrPtr) == sombra) g.W32(kSkcHdrPtr, dueloAR.cab);
  if (g.U32(kSkcRecPtr) == sombra + g.U32(sombra + 20)) g.W32(kSkcRecPtr, dueloAR.tabla);
  dueloAR = {};
  REXLOG_INFO("dbz3 AR21: restaurados ficha, camara, bandejas y catalogo");
}
