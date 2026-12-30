// SPDX-License-Identifier: MIT
#include "puente_b3.h"
#include "vuelo_b3.h"
#include "trunks20.h"
#include "proveedores.h"
#include "../mods.h"

#include "../escenarios.h"
#include "../ingame/hub_panel.h"
#include "../launcher/settings.h"
#include "../modos.h"
#include "../roster_ext.h"
#include "generated/dbz3_init.h"
#include "../eu_map.h"
#include <bit>

#include <algorithm>
#include <fstream>
#include <cstdlib>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <toml++/toml.hpp>
#include "entrada.h"
#include <atomic>
#include <cstring>
#include <mutex>
#include <set>
#include <string_view>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace dbz3::formas { void PulsarPKG(); }  // transformaciones.cpp (prueba)
namespace dbz3::hub {
bool RequestBattleAR(int, int, int, int, int, int, int, int, int, int, bool, bool, bool);
bool OwnBattle();
bool RequestEditSkills();
void CustomCapsulesNext(bool);
}  // namespace dbz3::hub

namespace dbz3::another_road::trunks20 {
static std::atomic<bool> fallo{false};
void FalloCarga() { fallo = true; }
int Traje() {
  const int t = roster::IndiceTrunksAR();
  if (t < 3 || fallo.load()) return kTrajeNativo;
  static const bool completo = [] {
    std::error_code ec;
    const auto dir = b3::RutaRecursos() / "trunks20";
    const auto mod = dbz3::ModsRoot() / "ar_trunks20";
    if (std::filesystem::exists(mod / ".disabled", ec) || ec ||
        !std::filesystem::is_regular_file(mod / "traje.toml", ec)) return false;
    // Edición local verificada antes de montar. También detecta bancos cruzados y truncados.
    for (int i : {0, 1}) {
      auto f = std::to_string(i);
      if (std::filesystem::file_size(dir / (f + ".sk"), ec) != (i ? 7523172u : 8803080u) ||
          std::filesystem::file_size(dir / (f + "_menu.tk"), ec) != 596620u ||
          std::filesystem::file_size(dir / (f + "_vuelo.tk"), ec) != 1083340u ||
          std::filesystem::file_size(mod / "charla" / ("sk_" + f + ".sk"), ec) != (i ? 7010308u : 8290216u) ||
          !std::filesystem::is_regular_file(mod / "charla" / ("tk_" + f + ".tk"), ec)) return false;
    }
    return true;
  }();
  return completo ? t : kTrajeNativo;
}
}  // namespace dbz3::another_road::trunks20

namespace dbz3::another_road::b3 {
namespace {
std::mutex g_mutex;
std::atomic<bool> g_en_curso{false};
ResultadoCombate g_resultado;

struct Seguimiento {
  BonosCombate ficha[2]{};
  uint64_t semilla = 0;
  bool resolver_dano = false;
  float anterior[2]{};
  int ultimo[2]{-100, -100};
  int combo = 0;
  EstadisticasDuelo datos{};
  ResolucionLuchador inicio[2]{};
  bool irreversible[2]{};
  int base_b3[2]{};  // forma B3 de la base de cada actor (3 en Gotenks, 2 en Vegetto...)
  int forma_observada[2]{-1, -1};
};
Seguimiento g_duelo;

// Claves del catálogo AR -> ficha y formas de char372, por índice de SB2.
// El panel 220 de SB2 distingue a Gohan joven (1) del adulto (2). En B3
// la fila 3/3 es un modelo auxiliar de Goku, no el potencial liberado de 4/3.
struct Ficha {
  std::string_view clave;
  int id;
  std::array<int, 6> formas{};
};
constexpr Ficha kFichas[] = {
    {"gok", 0, {0, 1, 2, 3, 4, 5}}, {"ghl", 3, {0, 1, 2}}, {"ghm", 4, {0, 1, 2, 3}},
    {"ghf", -1}, {"trf", 8, {0, 1}}, {"trx", 8, {0, 1}}, {"vgt", 7, {0, 1, 2, 4}},
    {"pic", 11, {0, 2}}, {"kll", 10, {0, 1}}, {"18g", 30},
    {"cel", 33, {2, 3}}, {"frz", 27, {3, 4}}, {"coo", 38, {0, 1, 2}}, {"brl", 40, {0, 1}},
    // Las absorciones Gotenks/Gohan de Super Buu requieren montaje en combate.
    // Arrancar 35/2 o 35/3 cuelga la carga (pasarela_b2.cpp, DS21).
    {"bum", 34}, {"bus", 35}, {"bul", 36}, {"dbr", 37}, {"bdk", 39},
    {"gtx", 64, {3, 4, 5}}, {"vto", 72, {2, 3}}, {"ggt", 68, {3}}, {"jnb", -1}, {"pkh", -1},
};

// SB2 088890FC: las filas de tipo 2 no se pierden por falta de ki.
bool Irreversible(std::string_view clave, int forma) {
  if (clave == "ghm" || clave == "ghf" || clave == "vgt") return forma == 3;
  return forma > 0 && (clave == "kll" || clave == "pic" || clave == "frz" || clave == "cel" ||
                       clave == "coo" || clave == "brl" || clave == "bus");
}

// 088612C0 y 088890D0: sólo se sube desde la base a la forma elegida.
// Se conserva el veto nativo por ki o cápsulas. La fijación del editor no
// interviene y perder una forma reversible permite recuperarla.
int FiltrarForma(int actual, int destino, int elegida, int base_b3, bool subida, bool irreversible, bool sin_ki) {
  if (subida) return actual == base_b3 && elegida > base_b3 && destino >= elegida ? elegida : 0;
  // B3 no baja por ki las formas de fusion o absorcion; SB2 solo mira el ki.
  if (destino >= actual) return sin_ki && !irreversible && actual > base_b3 ? base_b3 : destino;
  return irreversible && actual == elegida ? actual : base_b3;  // 088890FC: a la base, sin escalones
}

constexpr int Vida(int hp, int maxima) {
  if (hp <= 0) return 0;
  // hub.cpp escribe solo rec+36 si es negativo. rec+40 conserva el maximo de serie.
  if (hp < maxima) return -hp;
  return maxima > 0 ? maxima : hp;
}

std::string Normalizar(std::string_view s) {
  std::string clave;
  for (unsigned char c : s) {
    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    if (c >= 'a' && c <= 'z')
      clave += char(c);
    else if (c == 0xb1 || c == 0x91)
      clave += 'n';  // ñ, Ñ en UTF-8
    else if (c == 0xb3 || c == 0x93)
      clave += 'o';  // ó, Ó
    else if (c == 0xa1 || c == 0x81)
      clave += 'a';
    else if (c == 0xad || c == 0x8d)
      clave += 'i';
  }
  return clave;
}

std::vector<proveedores::Ficha> g_proveedores;

enum class Zona { Llanura, Ciudad, Canon, Islas, Namek, OtroMundo, Kaio, Otra };
constexpr Zona Bioma(std::string_view s) {
  auto contiene = [&](std::string_view parte) { return s.find(parte) != s.npos; };
  if (contiene("namek")) return Zona::Namek;
  if (contiene("kaio") || contiene("kingkai") || contiene("supremekai") || contiene("kais") || s == "kai" || contiene("kaiyo"))
    return Zona::Kaio;
  if (contiene("otromundo") || contiene("otherworld") || contiene("infierno") || s == "hell" || contiene("masalla") ||
      contiene("afterlife"))
    return Zona::OtroMundo;
  if (contiene("ciudad") || contiene("metropoli") || contiene("city") || contiene("urban")) return Zona::Ciudad;
  if (contiene("isla") || contiene("archip") || contiene("costa") || s == "mar" || s == "ocean") return Zona::Islas;
  if (contiene("canon") || contiene("canyon") || contiene("rocos") || contiene("rock") || contiene("montana") ||
      contiene("mountain") || contiene("desierto") || contiene("desert") || contiene("paramo") || contiene("wasteland"))
    return Zona::Canon;
  if (contiene("llanura") || contiene("pradera") || contiene("grass") || contiene("campo") || contiene("plain"))
    return Zona::Llanura;
  return Zona::Otra;
}

constexpr ResultadoCombate Interpretar(int raw, int winner, int reason, int hp, int rival_hp) {
  // FinCombate de modos: motivo 3 solo gana por si mismo en retos de aguante.
  const bool abandono = winner < 0 && raw == 2;
  const bool empate = !abandono && (winner < 0 || winner == 2);
  return {true, winner == 0 && hp > 0, empate, abandono, (std::max)(0, hp), (std::max)(0, rival_hp), reason};
}
}  // namespace

ResolucionLuchador ResolverLuchador(const char* clave_ar, int forma_deseada) {
  const std::string_view clave = clave_ar ? clave_ar : "";
  for (const auto& ficha : kFichas) {
    if (clave != ficha.clave) continue;
    if (ficha.id < 0) {
      const auto* f = proveedores::Buscar(g_proveedores, clave, forma_deseada);
      if (!f) {
        // Una vez por clave y forma: di que condicion falta, no solo que falta.
        static std::set<std::string> avisados;
        if (avisados.insert(std::string(clave) + char('0' + std::clamp(forma_deseada, 0, 9))).second)
          for (const auto& c : g_proveedores)
            if (c.clave == clave)
              REXLOG_WARN("dbz3 another_road: {} forma {} descartado: id={} formas={} logico={} nombre={}->{} abierto={} trajes={} ficha={} equipo={}",
                          clave, forma_deseada, c.id, c.formas, roster::LogicalForProxy(c.id), c.nombre, roster::IdPorNombre(c.nombre),
                          c.id < 64 ? int((roster::ExtraUnlockMask() >> c.id) & 1) : -1, roster::CostumeCountOf(c.id),
                          roster::FichaNativa(c.id), roster::TeamSize(c.id));
        return {};
      }
      const auto mod = std::find(std::begin(kClavesMod), std::end(kClavesMod), clave) - std::begin(kClavesMod);
      return {proveedores::Fisica(*f), 0, forma_deseada, true, f->id, kVueloMod + int(mod)};
    }
    const int forma = forma_deseada > 0 && forma_deseada <= 7 ? forma_deseada : 0;
    const int nativa = forma < int(ficha.formas.size()) ? ficha.formas[forma] : 0;
    return {ficha.id, clave == "trf" && forma_deseada == forma && forma <= 1 ? trunks20::Traje() : 0,
            nativa ? nativa : ficha.formas[0], false, -1, clave == "trx" ? kVueloChaqueta : ficha.id};
  }
  return {};
}

bool RequiereProveedor(std::string_view clave) {
  for (const auto& f : kFichas)
    if (clave == f.clave) return f.id < 0;
  return false;
}

void LeerProveedores() {
  // Instantánea al abrir AR. Ningún acceso al disco por fotograma.
  g_proveedores = proveedores::Leer(dbz3::ModsRoot());
  for (auto clave : {"ghf", "pkh", "jnb"}) {
    const auto f = ResolverLuchador(clave, 0);
    REXLOG_INFO("dbz3 another_road: {} proveedor={} plaza={}", clave, f.proveedor, f.id_b3);
  }
}

int ProveedorDialogo(std::string_view clave) {
  const auto* f = proveedores::Buscar(g_proveedores, clave, 0);
  return f ? f->id : -1;
}

int ModeloDialogo(std::string_view clave) {
  const auto* f = proveedores::Buscar(g_proveedores, clave, 0);
  return f ? f->modelos[0] : -1;
}

int ModeloProveedor(int vuelo, int forma) {
  const int mod = vuelo - kVueloMod;
  if (mod < 0 || mod >= int(std::size(kClavesMod))) return -1;
  const auto* f = proveedores::Buscar(g_proveedores, kClavesMod[mod], forma);
  return f ? f->modelos[size_t(forma)] : -1;
}

int RetratoProveedor(std::string_view clave, int forma, bool derecha) {
  // Sin plaza ni cambio de página. El par de selección no distingue transformaciones.
  if (forma != -1 && forma != 0) return -1;
  const auto* f = proveedores::Buscar(g_proveedores, clave, 0);
  return f ? f->retrato[derecha ? 1 : 0] : -1;
}

int HudProveedor(int proveedor, int forma) {
  for (const auto& f : g_proveedores)
    if (f.id == proveedor && forma >= 0 && forma < f.formas) return f.hud;
  return -1;
}

bool TieneFichaB3(std::string_view clave) {
  for (const auto& ficha : kFichas)
    if (ficha.clave == clave) return true;
  return false;
}

int ResolverEscenario(const char* bioma_o_zona) {
  const int total = escenarios::Total();
  if (total <= 0) return -1;
  const auto clave = Normalizar(bioma_o_zona ? bioma_o_zona : "");
  const Zona zona = Bioma(clave);
  // Conservar el primer registro de la zona y el último afín del puente
  // anterior. Otro Mundo carece de registro propio y se resuelve en 15.
  int nativo = -1, llanura = 0, afin = -1;
  for (int i = 0; i < (std::min)(total, escenarios::kSerie); ++i) {
    for (int idioma : {5, 1}) {
      const auto nombre = Normalizar(escenarios::Nombre(i, idioma));
      if (nombre.empty()) continue;
      if (nombre == clave) return i;
      const Zona tipo = Bioma(nombre);
      if (nativo < 0 && tipo == zona && zona != Zona::Otra) nativo = i;
      if (tipo == Zona::Llanura) llanura = i;
      if ((zona == Zona::OtroMundo && tipo == Zona::Kaio) || (zona == Zona::Kaio && tipo == Zona::OtroMundo)) afin = i;
    }
  }
  // Lista cerrada de campos de combate. Excluir las zonas B, las pistas de
  // minijuegos y los mapas de vuelo aunque su título contenga el topónimo.
  const int visibles = (std::min)(total, escenarios::kSerie + escenarios::Visibles());
  for (int i = escenarios::kSerie; i < visibles && (nativo >= 0 || afin >= 0); ++i) {
    const auto origen = escenarios::Origen(i);
    if (origen != "B1" && origen != "B2" && origen != "IW") continue;
    auto rotulo = escenarios::Nombre(i, 5);
    const auto marca = rotulo.find(origen);
    if (marca != rotulo.npos) rotulo.erase(marca, origen.size());
    const auto n = Normalizar(rotulo);
    if (n == "islas" || n == "archipielago" || n == "islasde" || n == "ciudad" || n == "ciudadde" ||
        n == "zonaurbana" || n == "llanura" || n == "llanuras" || n == "llanurade" || n == "namek" ||
        n == "planetanamek" || n == "canon" || n == "montanas" || n == "montanasrocosas" ||
        n == "mundodekaioshin" || n == "mundodekaiyoshin" || n == "planetakaioshin" ||
        n == "paramoalatardecer" || n == "infierno") {
      if (Bioma(n) == zona) return i;
    }
  }
  return nativo >= 0 ? nativo : afin >= 0 ? afin : llanura;
}

bool LanzarCombate(const PedidoCombate& p) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_en_curso || g_resultado.listo) return false;
  if (!p.jugador_clave || !p.rival_clave || !TieneFichaB3(p.jugador_clave) || !TieneFichaB3(p.rival_clave))
    return false;
  const auto j = ResolverLuchador(p.jugador_clave, p.forma_j);
  const auto r = ResolverLuchador(p.rival_clave, p.forma_r);
  if (!j.Disponible() || !r.Disponible()) return false;
  const int escenario = p.registro >= 0 && p.registro < escenarios::Total()
                            ? p.registro : ResolverEscenario(p.escenario);
  if (escenario < 0) return false;
  modos::Reglas reglas;
  reglas.forma1 = j.forma;
  if (!p.resolver_dano) {
    reglas.dano_hecho = p.jugador.dano_hecho_pct;
    reglas.dano_recibido = p.jugador.dano_recibido_pct;
    reglas.armadura = std::clamp(p.jugador.armadura_pct, 0, 100);
    reglas.ki_drena = p.jugador.ki_drena_pct;
  }
  reglas.ncaps = std::clamp(p.ncaps, -1, 7);
  for (int i = 0; i < reglas.ncaps; ++i) reglas.caps[i] = p.caps[i];

  const bool cadena = hub::OwnBattle();
  // Nunca cambiar páginas durante un combate. Sólo encadenar plazas ya montadas.
  if (cadena && (j.id_b3 < 0 || r.id_b3 < 0)) return false;
  const bool con_mod = j.es_mod || r.es_mod;
  const auto id = [cadena](const ResolucionLuchador& f) {
    return !cadena && f.es_mod ? f.proveedor : f.id_b3;
  };
  const bool custom = p.capsulas_custom && p.ncaps < 0 && !j.es_mod && j.id_b3 >= 0 && j.id_b3 < 44;
  if (custom) hub::CustomCapsulesNext(true);
  if (!hub::RequestBattleAR(id(j), id(r), escenario, p.tiempo_s, Vida(p.hp_j, p.hp_max_j), Vida(p.hp_r, p.hp_max_r),
                            j.forma, r.forma, j.traje, r.traje, con_mod, cadena, p.cielo_oscuro)) {
    if (custom) hub::CustomCapsulesNext(false);
    return false;
  }
  modos::SetReglas(reglas);
  g_duelo = {{p.jugador, p.rival}, p.semilla, p.resolver_dano};
  g_duelo.inicio[0] = j;
  g_duelo.inicio[1] = r;
  g_duelo.irreversible[0] = Irreversible(p.jugador_clave, p.forma_j);
  g_duelo.irreversible[1] = Irreversible(p.rival_clave, p.forma_r);
  const ResolucionLuchador bases[] = {ResolverLuchador(p.jugador_clave, 0), ResolverLuchador(p.rival_clave, 0)};
  for (int k = 0; k < 2; ++k) {
    const auto& i = g_duelo.inicio[k];
    const bool misma = bases[k].es_mod == i.es_mod && (i.es_mod ? bases[k].proveedor == i.proveedor : bases[k].id_b3 == i.id_b3);
    g_duelo.base_b3[k] = misma ? bases[k].forma : i.forma;
  }
  g_en_curso = true;
  return true;
}

int FormaMinima(int lado, int id, int forma) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!g_en_curso || lado < 0 || lado > 1 || g_duelo.irreversible[lado]) return forma;
  const auto& i = g_duelo.inicio[lado];
  return i.id_b3 == id && i.forma == forma ? g_duelo.base_b3[lado] : forma;
}

bool VincularDuelo(int& jugador, int& rival) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!g_en_curso) return false;
  auto& j = g_duelo.inicio[0];
  auto& r = g_duelo.inicio[1];
  auto ficha = [](const ResolucionLuchador& f) -> const proveedores::Ficha* {
    if (f.es_mod)
      for (const auto& p : g_proveedores)
        if (p.id == f.proveedor && f.forma < p.formas) return &p;
    return nullptr;
  };
  auto* a = ficha(j);
  auto* b = ficha(r);
  if ((!j.es_mod || a) && (!r.es_mod || b) && proveedores::Vincular(a, b, jugador, rival)) {
    j.id_b3 = jugador;
    r.id_b3 = rival;
    REXLOG_INFO("dbz3 another_road: asignados {}->{} y {}->{}", j.proveedor, jugador, r.proveedor, rival);
    return true;
  }
  REXLOG_WARN("dbz3 another_road: sin plazas compatibles para {} y {}", j.proveedor, r.proveedor);
  modos::SetReglas({});
  g_resultado = {};
  g_resultado.listo = g_resultado.sin_plaza = true;
  g_en_curso = false;
  return false;
}

bool CombateEnCurso() {
  return g_en_curso.load();
}

// Consultas de B3 a la forma destino. Acotar a los dos actores originales
// del duelo AR sin alterar las cápsulas, las fichas ni las técnicas de fusión.
static int LadoDuelo(uint8_t* base, uint32_t x, bool en_pelea = true) {
  if (!CombateEnCurso()) return -1;
  const uint32_t mgr = REX_LOAD_U32(dbz3::GA(0x823D6CF4));
  if (!mgr || (en_pelea && REX_LOAD_U32(mgr + 35128) != 4)) return -1;
  const int lado = x == mgr + 2096 ? 0 : x == mgr + 2096 + 8240 ? 1 : -1;
  return lado >= 0 && REX_LOAD_U32(x + 7420) == uint32_t(g_duelo.inicio[lado].id_b3) ? lado : -1;
}

// Misma pregunta de ki que hace B3 antes de cada forma (r5 = 2: consulta, no cobra).
static bool AlcanzaKi(PPCContext c, uint8_t* base, uint32_t x, float ki) {
  c.r3.u64 = x;
  c.r5.u64 = 2;
  c.f1.f64 = ki;
  DBZ3_CALL_EU(sub_82115518)(c, base);
  return c.r3.u32 != 0;
}

static void LimitarForma(PPCContext& ctx, uint8_t* base, uint32_t x, bool subida) {
  const int lado = LadoDuelo(base, x);
  if (lado < 0) return;
  const auto& inicio = g_duelo.inicio[lado];
  const int actual = int32_t(REX_LOAD_U32(x + 2980));
  // SB2 (0x088890D0) devuelve a la forma elegida sin cápsula ni escalones; B3 cobra el ki de esa forma.
  int destino = ctx.r3.s32;
  float ki = 1000.0f;
  if (subida) {
    const uint32_t capsula = REX_LOAD_U16(REX_LOAD_U32(x + 7416) + 212 + 20 * inicio.forma);
    ki = REX_LOAD_U8(REX_LOAD_U32(dbz3::GA(0x8237560C)) + 40 * capsula + 15) * 100.0f;
    destino = inicio.forma;
  }
  const bool alcanza = AlcanzaKi(ctx, base, x, ki);
  ctx.r3.s64 = subida && !alcanza ? 0
      : FiltrarForma(actual, destino, inicio.forma, g_duelo.base_b3[lado], subida, g_duelo.irreversible[lado], !alcanza);
}

// PRUEBA (DBZ3_TEST_AR_FORMAS=1): P+K+G reales del jugador con ki lleno, sin ki y otra vez lleno.
static void PruebaFormas(uint8_t* base, uint32_t x) {
  static int fase = 0, n = 0, pulsos = 0, golpes = 0;
  static float vida = 0;
  if (fase > 3) return;
  const float hp = std::bit_cast<float>(uint32_t(REX_LOAD_U32(x + 6080)));
  if (hp < vida - .5f) ++golpes;
  vida = hp;
  const int forma = int32_t(REX_LOAD_U32(x + 2980)), elegida = g_duelo.inicio[0].forma;
  REX_STORE_U16(x + 8240 + 5028, fase == 1 ? 0xFFFF : 0);  // X+5028: -1 = COM (pega); 0 = sin IA
  REX_STORE_U32(x + 6100, fase == 1 ? 0u : uint32_t(REX_LOAD_U32(x + 6104)));
  ++n;
  if (fase != 1 && n % 90 == 0 && REX_LOAD_U16(x + 3244) <= 2) {
    formas::PulsarPKG();
    ++pulsos;
  }
  constexpr const char* kFases[] = {"ki lleno", "sin ki", "recupera", "tope"};
  const bool fin = fase == 1 ? (golpes > 0 && forma == g_duelo.base_b3[0] && n > 240) || golpes > 3 || n > 3600
                 : fase == 2 ? (forma == elegida && n > 120) || pulsos > 9 : pulsos > 3 && n % 90 == 89;
  if (!fin) return;
  REXLOG_INFO("dbz3 another_road: regla de forma: {}: forma={} elegida={} base={} umbral={} reloj={} irreversible={} pulsos={} golpes={} capsulas={:016X}",
              kFases[fase], forma, elegida, g_duelo.base_b3[0], std::bit_cast<float>(uint32_t(REX_LOAD_U32(0x8201B3F0u))), std::bit_cast<float>(uint32_t(REX_LOAD_U32(x + 6720))), g_duelo.irreversible[0], pulsos, golpes, uint64_t(REX_LOAD_U64(x + 8156)));
  ++fase;
  n = pulsos = golpes = 0;
}

// Hilo del juego, una vez por paso de pelea, antes de decidir los KO de ambos lados.
// En B3 se agrupan impactos continuos igual que en pasarela.cpp (60/100/1500 ms).
void CuadroDuelo(uint8_t* base, uint32_t primero) {
  if (!CombateEnCurso()) return;
  const uint32_t mgr = REX_LOAD_U32(dbz3::GA(0x823D6CF4));
  if (!mgr || primero != mgr + 2096 || REX_LOAD_U32(mgr + 35128) != 4) return;
  auto& s = g_duelo;
  auto& datos = s.datos;
  ++datos.cuadros;
  static const bool prueba = std::getenv("DBZ3_TEST_AR_FORMAS") != nullptr;
  if (prueba) PruebaFormas(base, primero);
  datos.codigo_rival = REX_LOAD_U32(primero + 8240 + 2928) & 0xfff;
  // SB2 0x0888BE88: +0xCFD es un bool del luchador que recibe dano (jugador alcanzado al menos
  // una vez) y suma +1 en el tercer componente (0x08877B64). +0x432 (rival entra en estado 2
  // por 0x08890178) no tiene equivalente B3 demostrado: se mantiene 0.
  for (int v = 0; v < 2; ++v) {
    const uint32_t x = primero + v * 8240;
    const int forma = int32_t(REX_LOAD_U32(x + 2980));
    if (forma != s.forma_observada[v]) {
      s.forma_observada[v] = forma;
      REXLOG_INFO("dbz3 another_road: forma lado={} cuadro={} pedido={}/{} real={}/{}", v, datos.cuadros,
                  s.inicio[v].id_b3, s.inicio[v].forma, uint32_t(REX_LOAD_U32(x + 7420)), forma);
    }
    const bool libre = REX_LOAD_U16(x + 3244) <= 2;
    float hp = std::bit_cast<float>(uint32_t(REX_LOAD_U32(x + 6080)));
    const int intervalo = datos.cuadros - s.ultimo[v];
    if (v == 1 && ((libre && intervalo > 6) || intervalo > 90)) s.combo = 0;
    if (!libre && hp < s.anterior[v] - .5f) {
      if (v == 0) datos.indicador_jugador = true;  // SB2 +0xCFD en el jugador
      if (intervalo >= 4) {
        if (v == 1) datos.combo_max = std::max(datos.combo_max, ++s.combo);
        if (s.resolver_dano) {
          const int dano = DanoCombate(s.ficha[1 - v], s.ficha[v], s.semilla);
          hp = std::max(0.f, s.anterior[v] - dano);
        }
      } else if (s.resolver_dano) {
        hp = s.anterior[v];  // un haz continuo ya pagó su daño al primer impacto
      }
      if (s.resolver_dano) (void)REX_STORE_U32(x + 6080, std::bit_cast<uint32_t>(hp));
      s.ultimo[v] = datos.cuadros;
    }
    s.anterior[v] = hp;
  }
}

void NotificarFinCombate(int raw, int winner, int reason, int hp, int rival_hp) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!g_en_curso) return;
  g_resultado = Interpretar(raw, winner, reason, hp, rival_hp);
  g_resultado.estadisticas = g_duelo.datos;
  modos::SetReglas({});
  g_en_curso = false;
}

bool TomarResultado(ResultadoCombate* out) {
  if (!out) return false;
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!g_resultado.listo) return false;
  *out = g_resultado;
  g_resultado = {};
  return true;
}

namespace {
// El editor de la escena 22 exporta la bandeja antes de volver al HUB.
// La copia de perfil HD puede seguir vacía al cerrar. Conservar solo
// confirmaciones de AR, por ID de combate, sin alterar el inventario.
std::atomic<bool> editor_ar{false};
std::filesystem::path ArchivoBandejas() {
  const char* test = std::getenv("DBZ3_TEST_ANOTHER_ROAD");
  return settings::UserDataRoot() /
         (test && (std::string_view(test) == "smoke" || std::string_view(test) == "campana38")
              ? "another_road_smoke_custom.toml" : "another_road_custom.toml");
}
}  // namespace
bool EditarCapsulas() {
  if (editor_ar.exchange(true)) return false;
  if (hub::RequestEditSkills()) return true;
  editor_ar = false;
  return false;
}
void CerrarEditor() {
  editor_ar = false;
}
bool EditorActivo() {
  return editor_ar && Abierto();
}

void ConfirmarBandeja(unsigned id, const Bandeja& caps) {
  if (id >= 44) return;
  try {
    const auto ruta = ArchivoBandejas();
    auto tabla = std::filesystem::exists(ruta) ? toml::parse_file(ruta.string()) : toml::table{};
    toml::array lista;
    // El perfil HD marca huecos con 0xffff. Guardarlos como cápsulas
    // invalidaba la bandeja completa al reabrir el editor.
    for (auto c : caps) {
      if (!c || c == UINT16_MAX) continue;
      if (c >= roster::CapsuleCount()) return;
      lista.push_back(int(c));
    }
    tabla.insert_or_assign(std::to_string(id), std::move(lista));
    std::filesystem::create_directories(ruta.parent_path());
    auto tmp = ruta;
    tmp += ".tmp";
    std::ofstream out(tmp, std::ios::binary);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    out << tabla;
    out.close();
    std::filesystem::rename(tmp, ruta);
    REXLOG_INFO("dbz3 another_road: bandeja confirmada id={} primera={}", id, caps[0]);
  } catch (const std::exception& e) {
    REXLOG_ERROR("dbz3 another_road: error al guardar Custom: {}", e.what());
  }
}

bool LeerBandeja(unsigned id, Bandeja& caps) {
  if (id >= 44) return false;
  try {
    const auto ruta = ArchivoBandejas();
    if (!std::filesystem::exists(ruta)) return false;
    const auto tabla = toml::parse_file(ruta.string());
    const auto* lista = tabla[std::to_string(id)].as_array();
    if (!lista || lista->size() > caps.size()) return false;
    Bandeja validada{};
    size_t i = 0;
    for (const auto& valor : *lista) {
      auto c = valor.value<int>();
      if (!valor.is_integer() || !c) return false;
      if (*c == 0 || *c == UINT16_MAX) continue;
      if (*c < 0 || *c >= int(roster::CapsuleCount())) return false;
      validada[i++] = uint16_t(*c);
    }
    caps = validada;
    REXLOG_INFO("dbz3 another_road: Custom cargada id={} primera={}", id, caps[0]);
    return true;
  } catch (const std::exception& e) {
    REXLOG_ERROR("dbz3 another_road: error al cargar Custom: {}", e.what());
    return false;
  }
}
void SonidoMenu(int id) {
  hub::QueueSe(id);
}
void MostrarGuardando() {
  hub::ShowSaving();
}

std::filesystem::path RutaRecursos() {
  const std::filesystem::path relativa = "res/another_road";
#ifdef _WIN32
  std::wstring exe(32768, L'\0');
  const DWORD n = GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size()));
  if (n && n < exe.size()) {
    exe.resize(n);
    const auto ruta = std::filesystem::path(exe).parent_path() / relativa;
    std::error_code ec;
    if (std::filesystem::is_directory(ruta, ec)) return ruta;
  }
#else
  const std::filesystem::path carpeta = rex::filesystem::GetExecutableFolder();
  if (!carpeta.empty()) {
    const auto ruta = carpeta / relativa;
    std::error_code ec;
    if (std::filesystem::is_directory(ruta, ec)) return ruta;
  }
#endif
  return relativa;
}

std::filesystem::path RutaGuardado() {
  return settings::UserDataRoot() / "another_road.toml";
}
}  // namespace dbz3::another_road::b3

DBZ3_HOOK_EU(sub_82119108) {
  const uint32_t x = ctx.r3.u32;
  orig(ctx, base);
  dbz3::another_road::b3::LimitarForma(ctx, base, x, true);
}

// Reloj de fusion (X+6720 y forma de vuelta X+6728). Encendido, B3 da el ki por lleno y dibuja el reloj en su barra.
DBZ3_HOOK(sub_821153D0, dbz3eu_sub_821154D0) {
  const uint32_t x = ctx.r3.u32;
  orig(ctx, base);
  if (dbz3::another_road::b3::LadoDuelo(base, x, false) < 0) return;
  REX_STORE_U32(x + 6720, std::bit_cast<uint32_t>(-1.0f));
  REX_STORE_U32(x + 6728, uint32_t(-1));
}

// Misma consulta de bajada en ambos codegen, después de comprobar el ki.
DBZ3_HOOK(sub_82119258, dbz3eu_sub_82119358) {
  const uint32_t x = ctx.r3.u32;
  orig(ctx, base);
  dbz3::another_road::b3::LimitarForma(ctx, base, x, false);
}

// Par verificado en los dos codegen. Sólo la llamada del árbitro en sub_820FD678
// (EU sub_820FD778), nunca las consultas de otros sistemas a "sigue en pie".
DBZ3_HOOK(sub_8211C098, dbz3eu_sub_8211C198) {
  if (ctx.lr == dbz3::GuestAddr(0x820FD744, 0x820FD844))
    dbz3::another_road::b3::CuadroDuelo(base, ctx.r3.u32);
  orig(ctx, base);
}

bool dbz3::another_road::trunks20::ActorEnDuelo(int lado) {
  if (lado < 0 || lado > 1 || !roster::TrunksARActivo() || !b3::CombateEnCurso()) return false;
  const auto& actor = b3::g_duelo.inicio[lado];
  return actor.id_b3 == 8 && !actor.es_mod && actor.traje >= 3 && actor.traje == roster::IndiceTrunksAR();
}
