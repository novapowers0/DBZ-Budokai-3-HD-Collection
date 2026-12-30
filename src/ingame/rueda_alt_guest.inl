// Incluido desde select_ext.cpp tras reconstruir las celdas de la página.
#include "rueda_alt.h"
#include "hub_panel.h"
#include "menu_pilot.h"
#include <rex/cvar.h>

REXCVAR_DEFINE_BOOL(dbz3_rueda_alt, false, "DBZ3/Mods", "Rejilla de personajes local | Local fighter grid");

DBZ3_EXTERN_EU(dbz3eu_sub_8217ADA0);

// ADE8 renueva traje, nombre, retrato y modelo únicamente por la rama de
// movimiento. En su llamada a E5E8 sustituimos el paso relativo por la celda
// exacta. La rama común E67C aplica D870 y la transición de la propia rueda.
namespace {
struct SaltoRejilla { uint32_t objeto, datos, celda; };
thread_local SaltoRejilla salto_rejilla{};
}
DBZ3_HOOK(sub_8217E5E8, dbz3eu_sub_8217E5A0) {
  if (salto_rejilla.objeto && ctx.r3.u32 == salto_rejilla.objeto &&
      ctx.lr == dbz3::GuestAddr(0x8217B6D4, 0x8217B68C) &&
      REX_LOAD_U32(ctx.r3.u32 + 48) == salto_rejilla.datos) {
    REX_STORE_U32(salto_rejilla.datos + 40, salto_rejilla.celda);
    // Cambiar sólo +40 dejaba los aros girados hacia la casilla anterior. DE80
    // los coloca, pero busca por plaza y un añadido puede compartirla: marca única.
    const uint8_t plaza = REX_LOAD_U8(salto_rejilla.celda + 2);
    REX_STORE_U8(salto_rejilla.celda + 2, 0x7E);
    PPCContext c = ctx;
    c.r3.u64 = salto_rejilla.datos;
    c.r4.u64 = 0x7E;
    DBZ3_CALL2(sub_8217DE80, dbz3eu_sub_8217DE38)(c, base);
    REX_STORE_U8(salto_rejilla.celda + 2, plaza);
    ctx.r4.u64 = 0;
    salto_rejilla = {};
  }
  orig(ctx, base);
}

namespace dbz3::ingame { bool Online(); }
namespace dbz3::ingame::rueda_alt {
bool Activa() { return REXCVAR_GET(dbz3_rueda_alt); }

static bool Enfocar(PPCContext& ctx, uint8_t* base, uint32_t st, int mando, SaltoRejilla salto) {
  // Sólo durante esta llamada, con la captura local y un pad neutro. No se
  // inyecta A: la confirmación necesita comprobar la selección en otro tick.
  const uint32_t idx = REX_LOAD_U32(dbz3::GA(0x8238B670) + 4 * mando);
  if (idx >= 4) return false;
  const uint32_t pad = dbz3::GA(0x8238B780) + 184 * idx;
  if (REX_LOAD_U16(pad+14) || REX_LOAD_U16(pad+18) || REX_LOAD_U16(pad+114)) return false;
  const uint8_t permisos = REX_LOAD_U8(st + 6);
  PPCContext c = ctx;
  c.r3.u64 = st;
  Enter(base, ctx.r3.u32, false);
  salto_rejilla = salto;
  REX_STORE_U8(st + 6, (permisos & ~6u) | (2u << mando));
  REX_STORE_U16(pad + 18, 0x40);
  DBZ3_CALL2(sub_8217ADE8, dbz3eu_sub_8217ADA0)(c, base);
  REX_STORE_U16(pad + 18, 0);
  REX_STORE_U8(st + 6, permisos);
  const bool aplicado = !salto_rejilla.objeto;
  salto_rejilla = {};
  Leave(base);
  return aplicado;
}

// What-If (whatif.cpp): la rueda de Universo Dragon nace en Goku; la lleva a la casilla original `plaza` con aro, nombre y
// figura. r3 = tarea de la rueda. Verdadero cuando ya esta en ella.
bool EnfocarPlaza(PPCContext& ctx, uint8_t* base, int plaza) {
  const uint32_t st = REX_LOAD_U32(ctx.r3.u32 + 48), obj = GuestPtr(st) ? REX_LOAD_U32(st + 40) : 0, d = GuestPtr(obj) ? REX_LOAD_U32(obj + 48) : 0;
  if (!GuestPtr(d)) return false;
  if (REX_LOAD_U8(REX_LOAD_U32(d + 40) + 2) == plaza && REX_LOAD_U8(st + 4) == plaza) return true;
  for (uint32_t i = 0, c = d + kCellBase; i < REX_LOAD_U8(d + 12); ++i, c += kCellSize)
    if (REX_LOAD_U8(c + 2) == plaza) { Enfocar(ctx, base, st, 0, {obj, d, c}); break; }
  return false;
}

// What-If: la casilla en la que esta el cursor pasa a ser la de un personaje de mod (cara, nombre y figura); con `id` -1 vuelve
// a ser la suya. r3 = tarea de la rueda. Falso si no se puede (el mod no esta): queda como estaba.
bool VestirCasilla(PPCContext& ctx, uint8_t* base, int id) {
  static uint32_t de = 0, celda = 0;   // la vestida y su plaza de verdad
  static uint8_t plaza = 0;
  const uint32_t st = REX_LOAD_U32(ctx.r3.u32 + 48), obj = GuestPtr(st) ? REX_LOAD_U32(st + 40) : 0, d = GuestPtr(obj) ? REX_LOAD_U32(obj + 48) : 0;
  if (!GuestPtr(d)) return false;
  int vc = -1;
  if (id >= 0) {
    if (dbz3::roster::IsLogicalRosterId(id)) id = dbz3::roster::BindLogicalForLaunch(id);
    for (int i = 0; id >= 0 && i < VirtualCellCount(); ++i) if (int(GetVirtualCell(i).id) == id) vc = i;
    if (vc < 0) return false;
  }
  const uint32_t cur = REX_LOAD_U32(d + 40), k = (cur - d - kCellBase) / kCellSize;
  if (cur < d + kCellBase || k >= kCells) return false;
  if (de != d || celda != cur) {
    if (vc < 0) return true;
    de = d, celda = cur, plaza = REX_LOAD_U8(cur + 2);
  }
  REX_STORE_U8(cur + 2, vc < 0 ? plaza : uint8_t(GetVirtualCell(vc).alias));
  {
    std::lock_guard<std::mutex> lk(g_mu);
    g_wheels[d][k] = int8_t(vc), g_wheel_ids[d][k] = vc < 0 ? -1 : dbz3::roster::OnlineWireId(int(GetVirtualCell(vc).id));
  }
  if (vc < 0) de = celda = 0;
  PPCContext c = ctx;
  c.r3.u64 = d;
  DBZ3_CALL2(sub_8217D940, dbz3eu_sub_8217D8F8)(c, base);   // caras nuevas
  c = ctx, c.r3.u64 = d;
  DBZ3_CALL2(sub_8217E090, dbz3eu_sub_8217E048)(c, base);
  return Enfocar(ctx, base, st, 0, {obj, d, cur});
}

// LIMITES: la casilla «?» de la rueda clasica solo sorteaba entre las casillas originales. Aqui el sorteo cuenta a todos:
// si toca un original lo hace el juego; si toca un anadido, se le quita la A, la rueda gira hasta su casilla (pagina
// incluida) y se confirma alli. Devuelve el mando al que se le ha puesto la A (hay que quitarsela tras orig) o 0.
struct Azar { int id = -1, mando = 0; int64_t hasta = 0; bool pedida = false; };
static Azar azar[2];
// Recorrido local: las claves negativas son plazas originales, nunca indices guest.
// BEGIN recorrido
static int PasoContinuo(const std::vector<int>& orden, int actual, int paso) {
  const auto i = std::find(orden.begin(), orden.end(), actual);
  if (i == orden.end() || !paso) return actual;
  const auto n = int(orden.size());
  return orden[size_t((int(i - orden.begin()) + paso % n + n) % n)];
}
// END recorrido

// D710 dispone hasta ocho posiciones a cada lado. Los iconos de otras
// páginas tienen su propio sprite, nunca una plaza jugable ni un alias de P2.
constexpr int radio94 = 8;
struct Icono94 {
  uint32_t sprite = 0, textura = 0;
  int id = -1;
  std::array<int32_t, 4> rect{};
};
struct Vista94 {
  std::vector<int> orden;
  std::vector<std::pair<int, uint32_t>> montadas;
  std::array<Icono94, 2 * radio94> externos{};
  int lado = 0;
};
static std::unordered_map<uint32_t, Vista94> vistas94;

static bool PrepararVista94(uint8_t* base, Vista94& vista, const std::array<int8_t, kCells>& mapa,
                            uint32_t first, uint32_t n) {
  auto& orden = vista.orden;
  auto& montadas = vista.montadas;
  bool aleatorio = false, dinamica = false;
  for (uint32_t i = 0; i < n; ++i) {
    const auto at = first + i * kCellSize;
    const int slot = REX_LOAD_U8(at + 2);
    if (slot > int(kRandomSlot)) return false;
    int id = -2 - slot;
    if (mapa[i] >= 0) {
      if (mapa[i] >= VirtualCellCount()) return false;
      const auto& celda = GetVirtualCell(mapa[i]);
      if (celda.id >= 64 || celda.alias >= kRandomSlot || celda.alias != uint32_t(slot)) return false;
      id = roster::OnlineWireId(int(celda.id));
      if (id >= 64 && roster::ActiveGuestForLogical(id) != int(celda.id)) return false;
    }
    montadas.emplace_back(id, at);
    if (id >= 64) dinamica = true;
    else if (id == -2 - int(kRandomSlot)) aleatorio = true;
    else orden.push_back(id);
  }
  // Una rueda corta puede carecer de altas. El sorteo sigue su ruta normal.
  if (!dinamica) { orden.clear(); return true; }
  const auto ids = Orden94(roster::HeroRosterIds());
  orden.insert(orden.end(), ids.begin(), ids.end());
  if (aleatorio) orden.push_back(-2 - int(kRandomSlot));
  return true;
}

struct Movimiento {
  uint32_t datos = 0;
  int id = -1, mando = 0;
  int64_t hasta = 0;
};
static Movimiento movimiento[2];
struct EntradaRueda {
  uint32_t pad = 0;
  uint16_t pulsado = 0, repite = 0, stick = 0;
  void Restaurar(uint8_t* base) {
    if (!pad) return;
    REX_STORE_U16(pad + 14, pulsado);
    REX_STORE_U16(pad + 18, repite);
    REX_STORE_U16(pad + 114, stick);
    pad = 0;
  }
};
static uint32_t AzarClasico(PPCContext& ctx, uint8_t* base, EntradaRueda& entrada) {
  if (Activa() || t_depth || Online()) return 0;
  const uint32_t task = ctx.r3.u32;
  if (!GuestPtr(task) || REX_LOAD_U32(task + 28) != dbz3::GuestAddr(0x8217CC68, 0x8217CC20)) return 0;
  const uint32_t st = REX_LOAD_U32(task + 48);
  if (!GuestPtr(st) || REX_LOAD_U8(st + 7) > 1) return 0;
  Azar& a = azar[REX_LOAD_U8(st + 7)];
  const int64_t now = NowMs();
  if (a.id >= 0 && now > a.hasta) {
    REXLOG_WARN("dbz3 rueda: azar: el id {} no ha llegado a la rueda: se puede elegir otra vez", a.id);
    a = {};
  }
  const uint32_t obj = REX_LOAD_U32(st + 40);
  if (REX_LOAD_U8(st) != 4 || (REX_LOAD_U8(st + 6) & 8) || !GuestPtr(obj)) return 0;
  const uint32_t d = REX_LOAD_U32(obj + 48);
  std::array<int8_t, kCells> mapa;
  {
    std::lock_guard lock(g_mu);
    const auto rueda = g_wheel_objs.find(obj);
    const auto it = g_wheels.find(d);
    if (rueda == g_wheel_objs.end() || rueda->second != d || !GuestPtr(d) || it == g_wheels.end()) return 0;
    mapa = it->second;
  }
  const uint32_t n = REX_LOAD_U8(d + 12), first = d + kCellBase, cur = REX_LOAD_U32(d + 40);
  if (REX_LOAD_U8(d + 10) == 2 || n > kCells || cur < first || (cur - first) / kCellSize >= n) return 0;   // girando
  auto casilla = [&](int logico) -> uint32_t {
    for (uint32_t i = 0; i < n; ++i)
      if (mapa[i] >= 0 && mapa[i] < VirtualCellCount() && roster::LogicalForProxy(int(GetVirtualCell(mapa[i]).id)) == logico)
        return first + i * kCellSize;
    return 0;
  };
  auto pad = [&](int mando) -> uint32_t {
    const uint32_t idx = REX_LOAD_U32(dbz3::GA(0x8238B670) + 4 * mando);
    return idx < 4 ? uint32_t(dbz3::GA(0x8238B780)) + 184 * idx : 0u;
  };
  // El mismo estado y las mismas guardas del sorteo. En red y DU sigue el recorrido de cada modo.
  if (a.id < 0 && !whatif::Rueda() && !EditorDeCapsulas(base) && !pilot::Busy() &&
      roster::DynamicRosterPageCount() > 1 && (cur - first) % kCellSize == 0) {
    auto& pendiente = movimiento[REX_LOAD_U8(st + 7)];
    if (pendiente.datos != d || now > pendiente.hasta ||
        !(REX_LOAD_U8(st + 6) & (2u << pendiente.mando))) pendiente = {};
    // La misma lista gobierna el mando y las caras. D940 la invalida al rehacer la rueda.
    auto& vista = vistas94[d];
    if (vista.montadas.empty()) {
      if (!PrepararVista94(base, vista, mapa, first, n)) { vistas94.erase(d); return 0; }
      vista.lado = REX_LOAD_U8(st + 7);
    }
    const auto& orden = vista.orden;
    const auto& montadas = vista.montadas;
    if (montadas.size() != n) return 0;
    const int actual = montadas[(cur - first) / kCellSize].first;
    for (int m = 0; !orden.empty() && m < 2; ++m) {
      if (!(REX_LOAD_U8(st + 6) & (2u << m)) || (pendiente.datos && pendiente.mando != m)) continue;
      const uint32_t p = pad(m);
      if (!p) continue;
      const auto pul = uint16_t(REX_LOAD_U16(p + 14)), rep = uint16_t(REX_LOAD_U16(p + 18)), stick = uint16_t(REX_LOAD_U16(p + 114));
      const int dir = (pul | rep | stick) & 0x50;
      if (pul & 0x3000) { pendiente = {}; break; }
      if (!pendiente.datos && ((dir != 0x10 && dir != 0x40) || (pul & 0xf000))) continue;
      const int id = pendiente.datos ? pendiente.id : PasoContinuo(orden, actual, dir == 0x40 ? 1 : -1);
      const auto it = std::find_if(montadas.begin(), montadas.end(), [id](auto x) { return x.first == id; });
      if (it == montadas.end() && (id < 64 || !roster::IsLogicalRosterId(id))) break;
      entrada = {p, pul, rep, stick};
      for (int off : {14, 18, 114}) REX_STORE_U16(p + off, 0);
      if (it != montadas.end()) {
        if (Enfocar(ctx, base, st, m, {obj, d, it->second})) pendiente = {};
        else if (!pendiente.datos) pendiente = {d, id, m, now + 1500};
      } else if (!pendiente.datos) {
        pendiente = {d, id, m, now + 1500};
        roster::RequestDynamicRosterId(id);
      }
      return 0;
    }
  }
  if (!dbz3::modos::Anadidos()) return 0;
  if (a.id < 0) {
    if (REX_LOAD_U8(cur + 2) != kRandomSlot) return 0;
    for (int m = 0; m < 2; ++m) {
      const uint32_t p = (REX_LOAD_U8(st + 6) >> 1) & (1 << m) ? pad(m) : 0;
      if (!p || !(REX_LOAD_U16(p + 14) & 0x4000)) continue;
      std::vector<int> ids = roster::HeroRosterIds();
      // Los que tienen plaza pero no casilla (elegidos en otra pagina) no se pueden enfocar.
      std::erase_if(ids, [&](int id) { return roster::ActiveGuestForLogical(id) >= 0 && !casilla(id); });
      const size_t originales = size_t(std::popcount(REX_LOAD_U64(d + 16) & ((1ull << kRandomSlot) - 1)));
      static std::mt19937 rng{std::random_device{}()};
      const char* fijo = std::getenv("DBZ3_TEST_AZAR");   // prueba: este ID
      const size_t k = fijo ? originales : rng() % (originales + ids.size());
      if (k < originales) return 0;
      a = {fijo ? std::atoi(fijo) : ids[k - originales], m, now + 8000};
      REX_STORE_U16(p + 14, REX_LOAD_U16(p + 14) & ~0x4000);
      REXLOG_INFO("dbz3 rueda: azar: lado {} id {} ({} originales y {} anadidos)", REX_LOAD_U8(st + 7) + 1, a.id, originales, ids.size());
      break;
    }
    return 0;
  }
  const uint32_t destino = casilla(a.id);
  if (!destino) {
    if (!a.pedida) roster::RequestDynamicRosterId(a.id);
    a.pedida = true;
    return 0;
  }
  if (cur != destino || REX_LOAD_U8(st + 4) != REX_LOAD_U8(destino + 2)) {
    Enfocar(ctx, base, st, a.mando, {obj, d, destino});
    return 0;
  }
  const uint32_t p = pad(a.mando);
  a = {};
  if (p) REX_STORE_U16(p + 14, REX_LOAD_U16(p + 14) | 0x4000);
  return p;
}

static void GuestTick(PPCContext& ctx, uint8_t* base, bool nested) {
  const bool editor = EditorDeCapsulas(base);
  if (nested || (!editor && !Activa()) || t_depth || Online()) return;
  const uint32_t task = ctx.r3.u32;
  // El mismo enganche se usa en cápsulas, entrada, etc. Sólo sirve la tarea de explorar.
  if (!GuestPtr(task) || REX_LOAD_U32(task + 28) != dbz3::GuestAddr(0x8217CC68, 0x8217CC20)) return;
  const uint32_t st = REX_LOAD_U32(task + 48);
  if (!GuestPtr(st) || REX_LOAD_U8(st) != 4 || (REX_LOAD_U8(st + 6) & 8)) return;
  const int lado = REX_LOAD_U8(st + 7);
  const int mandos = (REX_LOAD_U8(st + 6) >> 1) & 3;
  if (lado > 1 || !mandos) return;
  const uint32_t obj = REX_LOAD_U32(st + 40);
  if (!GuestPtr(obj)) return;
  uint32_t d;
  std::array<int8_t, kCells> mapa;
  {
    std::lock_guard lock(g_mu);
    auto rueda = g_wheel_objs.find(obj);
    if (rueda == g_wheel_objs.end()) return;
    d = REX_LOAD_U32(obj + 48);
    if (rueda->second != d) return;
    const auto it = g_wheels.find(d);
    if (!GuestPtr(d) || it == g_wheels.end()) return;
    mapa = it->second;
  }
  const uint64_t mask = REX_LOAD_U64(d + 16);
  uint32_t n = 0;
  for (uint32_t s = 0; s < kRealSlots; ++s) n += (mask >> s) & 1;
  // El orquestador del Duelo identifica la pantalla, no el número de desbloqueos.
  const bool admite_extras = editor || n>=20 || (mask & (1ull << kRandomSlot)); // NewCellsFor
  for (int8_t vc : mapa) if (vc >= 0) ++n;
  const uint32_t cur = REX_LOAD_U32(d + 40), first = d + kCellBase;
  if (n > kCells || REX_LOAD_U8(d + 12) != n || !GuestPtr(REX_LOAD_U32(d + 36)) ||
      cur < first || (cur - first) % kCellSize || (cur - first) / kCellSize >= n) return;

  const int64_t now = NowMs();
  if (capturar_hasta >= now && dbz3::hub::SePending()) {
    PPCContext sonido = ctx;
    dbz3::hub::PlayQueuedSe(sonido, base);
  }
  Rueda r{now, d, 0, -1, -1, mandos, admite_extras};
  Orden peticion;
  {
    std::lock_guard lock(buzon);
    if (!editor && (!escena.vista || now-escena.vista > 180 || !escena.elige[lado] || escena.capsulas)) return;
    if (orden.lado == lado && orden.objeto == d && orden.hasta >= now && capturar_hasta >= now)
      peticion = orden;
  }
  uint32_t destino = 0;
  int plaza = -1;
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t at = first + i * kCellSize;
    const int vc = mapa[i];
    int id, guest;
    if (vc >= 0) {
      if (vc >= VirtualCellCount()) return;
      const auto& celda = GetVirtualCell(vc);
      if (celda.alias >= kRandomSlot || REX_LOAD_U8(at + 2) != celda.alias || celda.id >= 64) continue;
      guest = int(celda.id);
      const auto logical = roster::LogicalForProxy(guest);
      id = logical >= 0 ? int(logical) : guest;
      if (logical >= 0 && roster::ActiveGuestForLogical(id) != guest) continue;
    } else {
      const auto slot = REX_LOAD_U8(at + 2);
      if (slot >= kRandomSlot || !((mask >> slot) & 1)) continue;
      guest = id = REX_LOAD_U16(SlotToId(0) + slot * 2);
      if (id >= 64) continue;
      r.nativos |= 1ull << id;
    }
    if (at == cur) { r.id = id; r.plaza = guest; }
    if (id == peticion.id) { destino = at; plaza = guest; }
  }
  {
    std::lock_guard lock(buzon);
    if (editor) rueda_editor = r;
    else ruedas[lado] = r;
    if (peticion.id < 0 || orden.id != peticion.id || orden.lado != lado || orden.objeto != d ||
        orden.hasta != peticion.hasta || orden.boton != peticion.boton ||
        !(mandos & (1 << orden.mando)) || capturar_hasta < now || pilot::Busy()) return;
    // sub_8217E008: ADE8 descarta toda entrada mientras gira la rueda.
    if (REX_LOAD_U8(d + 10) == 2) return;
    if (!destino) {
      // Petición absoluta sólo una vez y desde una rueda que todavía existe.
      if (orden.pagina >= 0 && orden.pagina < roster::DynamicRosterPageCount()) {
        roster::RequestDynamicRosterId(orden.id);
        orden.pagina = -1;
        orden.refrescar = true;
      }
      return;
    }
    // 80168 publica el ID y traje al pedir la vista previa. El mismo alias
    // puede reaparecer al repaginar el otro lado sin volver a cargar el modelo.
    const uint32_t modelo=REX_LOAD_U32(st+48);
    const uint32_t datos=GuestPtr(modelo)?REX_LOAD_U32(modelo+48):0;
    const bool coincide=!GuestPtr(datos) || (REX_LOAD_U16(datos+180)==plaza &&
        REX_LOAD_U16(datos+182)==REX_LOAD_U8(st+5));
    if (destino == cur && coincide && !orden.refrescar && REX_LOAD_U8(st + 4) == REX_LOAD_U8(cur + 2)) {
      if (orden.boton && r.plaza == plaza) {
        pulsando = true;
        pilot::Run({pilot::Press(orden.boton, orden.mando)});
        REXLOG_INFO("rueda_alt: lado={} id={} plaza={} boton={}", lado, r.id, plaza, orden.boton);
      }
      hecha = {orden.id, orden.boton, now};
      orden = {};
      return;
    }
  }
  if (!Enfocar(ctx, base, st, peticion.mando, {obj, d, destino})) return;
  if (REX_LOAD_U32(d + 40) == destino && REX_LOAD_U8(st + 4) == REX_LOAD_U8(destino + 2)) {
    std::lock_guard lock(buzon);
    if (orden.objeto == d && orden.id == peticion.id && orden.hasta == peticion.hasta)
      orden.refrescar = false;
  }
}
}  // namespace dbz3::ingame::rueda_alt

#include "rueda_alt_escena.inl"
