// dbz3 - Fusion en combate (ronda 3, frente B; docs/14_frentes/RONDA3_ENJAMBRE.md).
//
// En B3 la fusion (Gogeta, Gotenks, Vegito) no es una forma: es una tecnica que cambia el personaje en pleno
// combate. Aqui igual, con el cambio de personaje del relevo del Tag Team (tagteam.cpp Fuse: cargas del juego,
// misma vida, pose de entrada = carga de ki): Yamcha (13) o Ten Shin Han (12), en un combate normal, con 3
// barras de ki o mas y sin forma a la que subir, MANTIENEN el boton de transformarse (P+K+G) 1 s y al soltar pasan a
// Yamhan (mod vis_b2_yamhan, nombre interno "YAMHAN"); gasta las 3 barras. Sin el mod, o online, no hace nada.
// Nova's Mods (nova_recetas.py): si el resultado trae capsula_fusion, hay que llevarla equipada; Yamhan puede salir mal
// (YAMHAN S, el delgado de B2: las dos filas de la misma capsula 237 en la tabla de formas del ELF de B2); Goku y Mr. Satan
// pasan a Gotan (Potara: B2 no tiene fila de fallo). ponytail: 1 de cada 4, sin medir la tasa de B2; se ajusta en kFallo.
// PRUEBA: DBZ3_TEST_FUSION=N[,1] -> el lado 1 se fusiona a los N s de pelea (con el ki que haga falta; ,1 = sale mal).
// Absorciones de Bu de B2: ver BuAlConectar. PRUEBA: DBZ3_TEST_BU_ABS=K -> 0-3 B2, 4-6 nativas, 7 en adelante fichas adicionales (9 reservado).
#include <fstream>
#include <vector>
#include <toml++/toml.hpp>
#include "mods.h"
#include <rex/cvar.h>
#include <rex/logging.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>

#include "generated/dbz3_init.h"
#include "eu_map.h"
#include "forma_cargada.h"
#include "fusion_b2.h"
#include "fusion_ki.h"
#include "ki_barras.h"
#include "prilin_baile.h"
#include "net/netplay.h"
#include "pasarela.h"
#include "roster_ext.h"
#include "survivors/modo_interno.h"

REXCVAR_DEFINE_BOOL(dbz3_fusion_nativa, true, "DBZ3/Combate", "Potara de Goku como la nativa: tecnica con el baile de Vegito, sin relevo");
REXCVAR_DEFINE_BOOL(dbz3_fusion_solo_ki, false, "DBZ3/Combate", "Fusiones sin límite de tiempo (solo ki)");
REXCVAR_DEFINE_INT32(dbz3_ki_barras, 0, "DBZ3/Combate", "Barras de ki máximas para todos (0 = las del juego). Solo sin conexión.")
    .range(0, 10);
REXCVAR_DEFINE_STRING(dbz3_ki_barras_personajes, "", "DBZ3/Combate",
                      "Barras de ki por personaje: clave=max[/base];... (clave = ID o nombre de mod). Solo sin conexión.");
REXCVAR_DEFINE_BOOL(dbz3_b2_absorcion, true,  // 12/11 encendido de serie (HOJA_DECISIONES_0800 A)
    "DBZ3/Combate",
                    "Absorciones de Súper Bu con el sorteo de Budokai 2 (FUN_001ef5b0: sus 6 resultados, más Piccolo de Budokai 3); apagado = el de siempre");

REX_EXTERN(dbz3eu_sub_82103A78);
REX_EXTERN(dbz3eu_sub_821150B8);
REX_EXTERN(dbz3eu_sub_82115370);
REX_EXTERN(dbz3eu_sub_821094C8);
REX_EXTERN(dbz3eu_sub_82119208);
REX_EXTERN(dbz3eu_sub_821154D0);

namespace dbz3::tag { bool Fuse(PPCContext& ctx, uint8_t* base, int side, int id); }

namespace dbz3::fusion {
namespace {

constexpr dbz3::GA kMgr = 0x823D6CF4, kPadRec = 0x8238B780;   // luchador k: mgr + 2096 + 8240k; mando: 184 B por hueco
constexpr uint32_t kAct = 3244, kForm = 2980, kId = 7420, kPadSlot = 5028, kKi = 6100;
constexpr float kCost = 3000.0f;       // 3 barras (1 barra = 1000)
constexpr uint32_t kHold = 60;         // ticks manteniendo P+K+G
constexpr uint32_t kFallo = 25;        // % de fusiones que salen mal (si la receta tiene fallo)
struct Receta { int a, b; const char* ok; const char* fallo; };
constexpr Receta kRecetas[] = {{12, 13, "YAMHAN", "YAMHAN S"}, {0, 14, "GOTAN", nullptr}};

float LoadF(uint8_t* base, uint32_t a) {
  const uint32_t v = REX_LOAD_U32(a);
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}
void StoreF(uint8_t* base, uint32_t a, float f) {
  uint32_t v;
  std::memcpy(&v, &f, 4);
  REX_STORE_U32(a, v);
}

// ID del resultado en el roster de mods (roster.toml, nombre interno); -1 si el mod no esta
int IdDe(const char* nombre) { return dbz3::roster::IdPorNombre(nombre); }
// IdPorNombre devuelve el PRIMERO que se llama asi, y el Yamhan publicado (vis_b2_yamhan, un personaje
// de la rueda) va antes que el de la receta "Con tu copia" (sin casilla). Ese no declara capsula_fusion:
// la via nativa se quedaba sin capsula que sustituir y la fusion no salia (con los dos mods instalados).
// Se prefiere el que declara capsula_fusion; si ninguno, el de siempre.
int IdDeFusion(const char* nombre) {
  const int primero = IdDe(nombre);
  auto vale = [](int k) { return k >= 0 && dbz3::roster::FusionCapsule(uint32_t(k)) > 0; };
  if (vale(primero)) return primero;
  std::string want(nombre);
  for (char& c : want) c = char(std::toupper(uint8_t(c)));
  for (int k = 0; k < 64; ++k) {
    if (!vale(k)) continue;
    std::string n = dbz3::roster::InternalName(uint32_t(k));
    for (char& c : n) c = char(std::toupper(uint8_t(c)));
    if (n == want) return k;
  }
  return primero;
}
const Receta* RecetaDe(uint32_t id) {
  for (const Receta& r : kRecetas)
    if (int(id) == r.a || int(id) == r.b) return &r;
  return nullptr;
}
// Con capsula_fusion, el luchador debe llevarla (lista del luchador X+7412: +52 cuantas, +54 IDs)
bool LlevaCapsula(uint8_t* base, uint32_t x, int to) {
  const int cap = dbz3::roster::FusionCapsule(uint32_t(to));
  if (cap <= 0) return true;
  const uint32_t lista = REX_LOAD_U32(x + 7412);
  if (!lista) return false;
  for (uint32_t k = 0, n = std::min<uint32_t>(REX_LOAD_U16(lista + 52), 7); k < n; ++k)
    if (REX_LOAD_U16(lista + 54 + 2 * k) == cap) return true;
  return false;
}

// P, K y G mantenidos en el mando del luchador (registro de 184 B: +12 pulsados, bit 0x100 << j; la configuracion
// del jugador da a cada j su boton: mgr + (hueco + 4382) * 8 + j = 1 P, 2 K, 4 G; como formas::PruebaMando)
bool PkgHeld(uint8_t* base, uint32_t mgr, uint32_t x, bool con_e = false) {
  const int16_t slot = int16_t(REX_LOAD_U16(x + kPadSlot));
  if (slot < 0 || slot > 3) return false;   // el COM no tiene mando
  const uint16_t held = REX_LOAD_U16(kPadRec + 184 * uint32_t(slot) + 12);
  static const bool probe = std::getenv("DBZ3_FUSION_SONDA") != nullptr;   // botones que ve el combate
  if (static uint16_t last = 0; probe && held != last) {
    last = held;
    REXLOG_INFO("dbz3 fusion sonda: hueco {} botones {:04X} (config {:02X} {:02X} {:02X} {:02X} {:02X} {:02X} {:02X} {:02X})", slot,
                held, REX_LOAD_U8(mgr + (uint32_t(slot) + 4382) * 8), REX_LOAD_U8(mgr + (uint32_t(slot) + 4382) * 8 + 1),
                REX_LOAD_U8(mgr + (uint32_t(slot) + 4382) * 8 + 2), REX_LOAD_U8(mgr + (uint32_t(slot) + 4382) * 8 + 3),
                REX_LOAD_U8(mgr + (uint32_t(slot) + 4382) * 8 + 4), REX_LOAD_U8(mgr + (uint32_t(slot) + 4382) * 8 + 5),
                REX_LOAD_U8(mgr + (uint32_t(slot) + 4382) * 8 + 6), REX_LOAD_U8(mgr + (uint32_t(slot) + 4382) * 8 + 7));
  }
  for (const uint8_t want : {1, 2, 4, 8}) {
    if (want == 8 && !con_e) break;
    bool ok = false;
    for (uint32_t j = 0; j < 8 && !ok; ++j)
      ok = REX_LOAD_U8(mgr + (uint32_t(slot) + 4382) * 8 + j) == want && (held & (0x100u << j));
    if (!ok) return false;
  }
  return true;
}

// la subida nativa (sub_82119108 solo calcula la forma a la que subiria P+K+G) no tiene adonde ir
bool NoFormLeft(PPCContext& ctx, uint8_t* base, uint32_t x) {
  PPCContext c = ctx;
  c.r3.u64 = x;
  c.r4.u64 = 0;
  DBZ3_CALL_EU(sub_82119108)(c, base);
  return c.r3.s32 <= int32_t(REX_LOAD_U32(x + kForm));
}

constexpr uint32_t kChar372 = 0x82329CF0;
constexpr int kPesoNativo = 30;
// caps: las capsulas del absorbido en B3 (las pide su #BCM, y Bu no las lleva): al absorber pasan a su lista de combate
struct Absorcion {
  std::string nombre;
  int peso = 0, victima = -1, victima2 = -1, modelo_victima = 0;
  std::vector<int> excl;
  dbz3::roster::Oculto oc;
  uint16_t caps[7]{};   // siete ranuras del luchador, no del sorteo
  int ki = 0, tablero = -1, prueba = -1;
};
// Las fichas viven tanto como los prestamos. Solo se admiten personajes ocultos
// montados por el gestor, con donante de B3 y las tres escenas de cambio de forma.
// Sus archivos salen de la ficha montada: absorber no ocupa plaza. `id` es la fija o el logico (el tablero de B2 lo lanza asi).
struct BuExtra { Absorcion ficha; int id; };
const std::vector<BuExtra>& BuAdicionales() {
  static const auto fichas = [] {
    std::vector<BuExtra> out;
    std::error_code ec;
    for (auto it = std::filesystem::directory_iterator(ModsRoot(), ec); !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
      const auto dir = it->path();
      const auto key = dir.filename().u8string();
      if ((!key.starts_with(u8"bu_abs_") && !key.starts_with(u8"nova_bu_")) || key.ends_with(u8".disabled") || std::filesystem::exists(dir / ".disabled", ec) || ec) continue;
      std::ifstream in(dir / "personaje.toml", std::ios::binary);
      if (!in) continue;
      try {
        const auto doc = toml::parse(in);
        const auto p = doc["personaje"];
        Absorcion a{};
        a.nombre = p["nombre"].value_or(std::string{});
        a.victima = p["donante"].value_or(-1);
        const auto ficha = doc["absorcion"];
        a.victima2 = ficha["segunda_victima"].value_or(a.victima);
        a.modelo_victima = ficha["modelo_victima"].value_or(0);
        a.tablero = ficha["tablero_b2"].value_or(-1);
        a.prueba = ficha["prueba"].value_or(-1);
        if (a.victima2 < 0 || a.victima2 > 43 || a.modelo_victima < 0 || a.modelo_victima > 7 ||
            (a.tablero != -1 && a.tablero < 49) || (a.prueba >= 4 && a.prueba <= 6) || a.prueba == 9) continue;
        a.ki = p["ki_base"][0].value_or(-1);
        a.peso = doc["absorcion"]["peso"].value_or(-1);
        const auto* oc = dbz3::roster::OcultoPorNombre(a.nombre);
        if (!oc) continue;
        a.oc = *oc;
        const int id = oc->id;
        if (!a.nombre.starts_with("BU ") || id < 0 || a.victima < 0 || a.victima > 43 || a.victima == 35 ||
            oc->donante != a.victima || p["celda"].value_or(true) || p["formas"].value_or(0) != 1 ||
            a.ki < 1 || a.ki > 7 || a.peso < 1 || a.peso > 100) continue;
        auto ficheros = [&](const char* campo, size_t n) {
          const auto* lista = p[campo].as_array();
          if (!lista || lista->size() != n) return false;
          for (const auto& item : *lista) {
            const auto ruta = std::filesystem::u8path(item.value_or(std::string{}));
            std::error_code err;
            if (ruta.empty() || ruta.has_root_path() || std::find(ruta.begin(), ruta.end(), "..") != ruta.end() ||
                std::filesystem::file_size(dir / ruta, err) < 32 || err) return false;
          }
          return true;
        };
        if (!ficheros("modelos", 1) || !ficheros("bocas", 1) || !ficheros("moveset", 4)) continue;
        const auto cam = p["camara"].value_or(std::string{});
        if (!cam.empty()) {
          std::error_code err;
          const auto ruta = std::filesystem::u8path(cam);
          if (ruta.has_root_path() || std::find(ruta.begin(), ruta.end(), "..") != ruta.end() ||
              std::filesystem::file_size(dir / ruta, err) < 32 || err) continue;
        }
        if (cam.empty()) a.oc.cam = 0;   // el guion de la victima
        const auto* caps = p["capsulas_nativas"].as_array();
        const auto* excl = doc["absorcion"]["excluir"].as_array();
        if (!caps || caps->empty() || caps->size() > std::size(a.caps) || !excl) continue;
        bool ok = true;
        for (const auto& v : *excl) {
          const int idr = v.value_or(-1);
          ok &= idr >= 0 && idr < 105;
          a.excl.push_back(idr);
        }
        for (size_t j = 0; j < caps->size(); ++j) {
          const int c = (*caps)[j].value_or(0);
          ok &= c > 0 && c < 187;
          a.caps[j] = uint16_t(c);
        }
        if (ok && std::none_of(out.begin(), out.end(), [&](const auto& e) { return e.id == id || (a.tablero >= 0 && e.ficha.tablero == a.tablero) ||
            (a.prueba >= 0 && e.ficha.prueba == a.prueba); })) out.push_back({a, id});
      } catch (const toml::parse_error&) {
        REXLOG_WARN("dbz3 fusion: ficha de absorcion ilegible");
      }
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { if (a.ficha.tablero != b.ficha.tablero) return a.ficha.tablero > 0 && (b.ficha.tablero < 0 || a.ficha.tablero < b.ficha.tablero);
      return a.ficha.nombre < b.ficha.nombre; });
    return out;
  }();
  return fichas;
}
std::array<const Absorcion*, 2> g_bu_hereda{};
// Voces del absorbido: el guion de su definitiva pide frases por indice en el banco del luchador (X+7924, el de sub_82109148); con el de Bu
// el indice se salia y el juego caia (medido: lr 0x82155A58, cola de sonido). Se pide al conectar; se pone al llegar a la forma.
// sub_8210FDE0: +7920 es la raiz procesada, NO una marca. +7924 es su
// propietario (nodo antes de procesar, datos despues). sub_821093C8 enlaza
// la raiz al banco 1 del reproductor de cada forma (instancia+44).
constexpr uint32_t kLangRoot = 7920, kLang = 7924;
std::array<uint32_t, 2> g_bu_lang{};        // nodo pedido, aun sin poner
std::array<uint32_t, 2> g_bu_lang_puesto{}; // datos procesados del absorbido, no el nodo ya consumido
std::array<uint32_t, 2> g_bu_lang_suyo{};   // el de Bu
std::array<uint32_t, 2> g_bu_lang_raiz{};   // raiz de Bu que corresponde a esos datos
std::array<uint32_t, 2> g_bu_mgr{};         // gestor que presto el banco (0 = sin prestamo)
std::array<uint32_t, 2> g_bu_epoca{};       // combate en que se presto
uint32_t g_bu_combate = 1;                  // sube al empezar cada combate
uint32_t g_teardown_mgr = 0;                // gestor del desmontaje en curso
uint32_t g_teardown_epoca = 0;              // epoca que valia dentro de ese desmontaje

void BuOlvidaPrestamo(size_t p) {
  g_bu_lang[p] = 0;
  g_bu_lang_puesto[p] = g_bu_lang_suyo[p] = g_bu_lang_raiz[p] = 0;
  g_bu_mgr[p] = g_bu_epoca[p] = 0;
}

void BuEnlazaVoces(PPCContext& ctx, uint8_t* base, uint32_t x) {
  PPCContext c = ctx;
  c.r3.u64 = x;
  c.r4.s64 = -1;   // todas las formas cargadas, como el reenlace nativo
  c.r5.u64 = 0;
  DBZ3_CALL2(sub_821093C8, dbz3eu_sub_821094C8)(c, base);
}

void BuRestauraVoces(PPCContext& ctx, uint8_t* base, uint32_t x, size_t p, uint32_t epoca = 0) {
  const uint32_t mgr = REX_LOAD_U32(kMgr);
  if (!epoca) epoca = g_bu_combate;
  // El prestamo vale solo para el gestor y el combate que lo hicieron. Si el
  // combate ya cambio (salida al menu, reinicio, otro gestor), sus datos son
  // del gestor anterior: no se escribe en x ni se libera nada aqui; solo se
  // olvida (el banco lo libera quien era su duenio).
  if (g_bu_mgr[p] && (mgr != g_bu_mgr[p] || epoca != g_bu_epoca[p])) {
    BuOlvidaPrestamo(p);
    return;
  }
  if (g_bu_lang[p]) {
    PPCContext c = ctx;
    c.r3.u64 = g_bu_lang[p];
    c.r4.u64 = 0;
    DBZ3_CALL_EU(sub_82083D08)(c, base);
    g_bu_lang[p] = 0;
  }
  if (!g_bu_lang_puesto[p]) {
    BuOlvidaPrestamo(p);
    return;
  }
  REX_STORE_U32(x + kLangRoot, g_bu_lang_raiz[p]);
  REX_STORE_U32(x + kLang, g_bu_lang_suyo[p]);
  // Primero retirar las referencias al prestamo; despues liberar su propietario.
  BuEnlazaVoces(ctx, base, x);
  PPCContext c = ctx;
  c.r3.u64 = g_bu_lang_puesto[p];
  DBZ3_CALL_EU(sub_82083A68)(c, base);
  g_bu_lang_puesto[p] = g_bu_lang_suyo[p] = g_bu_lang_raiz[p] = 0;
  g_bu_mgr[p] = g_bu_epoca[p] = 0;
}
struct Puesto { uint32_t dir = 0, fid = 0; };
std::array<Puesto, 64> g_puestos{};
std::array<uint32_t, 2> g_bu_forma{};
std::array<bool, 2> g_bu_sorteado{};
enum class VueltaBu { No, Activa, SinKi };
std::array<VueltaBu, 2> g_bu_vuelta{};
std::array<uint32_t, 2> g_bu_transp{};   // dbz3_b2_absorcion: forma nativa (1 Piccolo, 2 Gotenks, 3 Gohan) puesta sobre la que salio
std::array<std::array<uint16_t, 8>, 2> g_bu_caps_suyas{};   // #75: lista de combate de Bu (+52 cuantas, +54 IDs) antes de heredar
void BuDevuelveFilas(uint8_t* base) {   // en orden inverso: una fila puede estar puesta dos veces
  for (auto p = g_puestos.rbegin(); p != g_puestos.rend(); ++p) {
    if (p->dir) REX_STORE_U32(p->dir, p->fid);
    *p = {};
  }
}
void BuRestaura(uint8_t* base) {
  BuDevuelveFilas(base);
  g_bu_sorteado = {};
  g_bu_vuelta = {};
  g_bu_hereda = {};
  BuOlvidaPrestamo(0);   // #75: el prestamo de voces no pasa al combate siguiente
  BuOlvidaPrestamo(1);
  g_bu_forma = {};
  g_bu_transp = {};
  g_bu_caps_suyas = {};
  dbz3::roster::ClearFormFiles(35);
}
// Pone la boca del modelo nuevo en todas las entradas de bocas del ID: la boca va aparte del modelo (c96 +12, 8 B por entrada) y con
// la de otro personaje se deforma al hablar (cada modelo ordena sus huesos de boca a su manera).
void BuPonBoca(uint8_t* base, uint32_t id, uint32_t fid) {
  const uint32_t c96 = 0x8234ABB8u + 96 * id, lista = REX_LOAD_U32(c96 + 12);
  const uint32_t n = std::max<uint32_t>(1, REX_LOAD_U8(c96 + 4)) * std::max<uint32_t>(1, REX_LOAD_U8(c96 + 6));
  for (uint32_t k = 0; lista && fid && k < n; ++k)
    for (Puesto& p : g_puestos)
      if (!p.dir) {
        p = {lista + 8 * k, REX_LOAD_U32(lista + 8 * k)};
        REX_STORE_U32(lista + 8 * k, fid);
        break;
      }
}
uint32_t BocaDe(uint8_t* base, uint32_t id, uint32_t forma) {
  const uint32_t c96 = 0x8234ABB8u + 96 * id, lista = REX_LOAD_U32(c96 + 12);
  return lista ? REX_LOAD_U32(lista + 8 * uint32_t(REX_LOAD_U8(c96 + 16 + 8 * forma + 3))) : 0;
}
uint32_t FilaFid(uint8_t* base, uint32_t id, uint32_t forma, uint32_t traje) {
  const uint32_t c96 = 0x8234ABB8u + 96 * id, lista = REX_LOAD_U32(c96 + 8);
  return lista ? lista + 12 * (traje * std::max<uint32_t>(1, REX_LOAD_U8(c96 + 5)) + forma) : 0;
}
// Pone en la fila de la forma nativa `id` el modelo de otra fila, solo durante este combate
void BuPon(uint8_t* base, uint32_t id, uint32_t forma, uint32_t traje, uint32_t fid) {
  const uint32_t dir = FilaFid(base, id, forma, traje);
  if (!dir || !fid) return;
  for (Puesto& p : g_puestos)
    if (!p.dir) {
      p = {dir, REX_LOAD_U32(dir)};
      REX_STORE_U32(dir, fid);
      return;
    }
}

}  // namespace

// Fusion por el camino nativo. El juego convierte al preparar el combate (sub_821007E8, filas en codigo A,C,B,F): Goku + 187 -> ficha 72 (Vegito),
// Goku + 167 -> ficha 68 (Gogeta); su arbol lanza la tecnica en modo hiper con P+K+G+E (codigo 0x259, ranura SPX 0: minijuego, baile y cambio de forma).
// Aqui, quien lleva la capsula del mod entra por esa misma fila, con la ficha prestada durante el combate: forma 0 el que empieza (con sus golpes),
// 1 el companero del baile, 2 el fallo y 3 el fusionado. El baile esta en los ficheros de la ficha, asi que quien no es Goku pasa antes a la forma 4
// (el mismo modelo con esos ficheros). ponytail: tabla compartida; solo un personaje por combate, y un rival con esa capsula nativa ve lo mismo.
struct Nativa { int a, pareja; const char* ok; const char* mal; int ficha; uint16_t cap_nativa; };
constexpr Nativa kNativas[] = {{10, 11, "PRILIN", nullptr, 68, 167}, {11, 10, "PRILIN", nullptr, 68, 167},
                               {0, 14, "GOTAN", nullptr, 72, 187}, {14, 0, "GOTAN", nullptr, 72, 187},
                               {12, 13, "YAMHAN", "YAMHAN S", 68, 167}, {13, 12, "YAMHAN", "YAMHAN S", 68, 167}};
constexpr uint32_t kFormaBaile = 4, kCodigoFusion = 0x259;
struct FilaPuesta { uint32_t dir, antes; };
std::array<FilaPuesta, 32> g_nativa{};
int g_nativa_ficha = -1, g_nativa_a = -1;
std::array<int, 2> g_baile{};   // 0 nada, 1 cargando la forma del baile, 2 ya lanzado
void NativaPon(uint8_t* base, uint32_t dir, uint32_t v) {
  for (FilaPuesta& f : g_nativa)
    if (!f.dir) {
      f = {dir, REX_LOAD_U32(dir)};
      REX_STORE_U32(dir, v);
      return;
    }
}

// PRILIN20. Solo Duelo local aislado con la cápsula registrada.
constexpr uint32_t kPrilinCap = 934;
std::array<int, 2> g_prilin_espera{}, g_prilin_libre{};
std::array<bool, 2> g_prilin_soltar{};
OrigenPrilin g_prilin_origen{};
int g_prilin_indice = -1;
uint32_t g_prilin_mem = 0, g_prilin_sel = 0, g_prilin_mgr = 0;
std::array<uint16_t, 11> g_prilin_antes{};
constexpr int kPrilinCampos[] = {16,20,22,52,54,56,58,60,62,64,66};
bool PrilinDisponible(uint8_t* base, uint32_t sel, int lado) {
  const uint32_t m = REX_LOAD_U32(kMgr);
  const uint32_t modelo_prilin = dbz3::roster::ModeloPrilin();
  if (!m || (sel != m+1696 && sel != m+1776) || g_nativa_a >= 0 ||
      !modelo_prilin || dbz3::roster::FormFilesOf(68)) return false;
  const uint32_t r = kChar372+372*68;
  if (REX_LOAD_U32(r)!=213 || REX_LOAD_U32(r+0x20)!=211 ||
      REX_LOAD_U32(r+208)!=4 || REX_LOAD_U32(r+272)!=((167u<<16)|68u)) return false;
  const uint32_t rival = m + 1696 + (sel==m+1696 ? 80 : 0);
  const uint32_t otro = REX_LOAD_U16(rival+16);
  if (otro>=44 || dbz3::roster::FichaNativa(otro) || dbz3::roster::DonorOf(otro)>=0) return false;
  int propias=0;
  for (uint32_t registro : {sel,rival}) {
    const uint32_t n=REX_LOAD_U16(registro+52);
    if (n>7) return false;
    for (uint32_t j=0;j<n;++j) {
      const auto c=REX_LOAD_U16(registro+54+2*j);
      if (c==kPrilinCap && registro==sel) { ++propias; continue; }
      if (c==kPrilinCap || c==167 || c==171 || c==175 || c==181 || c==187 || c==192) return false;
      if (registro==rival && (otro==12 || otro==13 || otro==14 || otro==0) && c>=596) return false;
    }
  }
  if (propias!=1 || (lado!=10 && lado!=11)) return false;
  // Tabla de modelos temporal solo de 68. Nunca se cambia el banco de Krilin o Piccolo.
  g_prilin_mem=dbz3::roster::GuestAlloc(4*12+4*8);
  if (!g_prilin_mem) return false;
  g_prilin_sel=sel;
  for (int j=0;j<REX_LOAD_U16(sel+52);++j)
    if (REX_LOAD_U16(sel+54+2*j)==kPrilinCap) g_prilin_indice=j;
  for (uint32_t j=0;j<80;j+=4) REX_STORE_U32(g_prilin_mem+j,0);
  g_prilin_mgr=m;
  for (int j=0;j<11;++j) g_prilin_antes[j]=REX_LOAD_U16(sel+kPrilinCampos[j]);
  for (uint32_t j=0;j<4;++j) {
    REX_STORE_U32(g_prilin_mem+j*12,modelo_prilin);
    REX_STORE_U32(g_prilin_mem+48+j*8,331);
  }
  const uint32_t c=0x8234ABB8u+96*68;
  NativaPon(base,c+4,0x04010101u);
  NativaPon(base,c+8,g_prilin_mem);
  NativaPon(base,c+12,g_prilin_mem+48);
  NativaPon(base,c+20,0);
  NativaPon(base,r,modelo_prilin + (lado==10 ? 1 : 2));
  return true;
}
void PrilinDevuelve(uint8_t* base) {
  if (!g_prilin_mem) return;
  if (REX_LOAD_U32(kMgr)==g_prilin_mgr) {
    const auto id=REX_LOAD_U16(g_prilin_sel+16);
    const auto enlace=g_prilin_sel+54+2*g_prilin_indice;
    // Si la conversión se interrumpió, solo deshacer los dos campos prestados.
    if (id==0 && g_prilin_indice>=0 && REX_LOAD_U16(enlace)==167 &&
        REX_LOAD_U16(g_prilin_sel+52)==g_prilin_antes[3]) {
      REX_STORE_U16(enlace,kPrilinCap);
      REX_STORE_U16(g_prilin_sel+16,g_prilin_antes[0]);
    }
    if (id==68) {
      for (int j=0;j<11;++j) REX_STORE_U16(g_prilin_sel+kPrilinCampos[j],g_prilin_antes[j]);
    }
  }
  dbz3::roster::GuestFree(g_prilin_mem);
  g_prilin_indice=-1;
  g_prilin_origen={};
  g_prilin_espera={}; g_prilin_libre={}; g_prilin_soltar={};
  g_prilin_mem=g_prilin_mgr=g_prilin_sel=0;
}

void NativaDevuelve(uint8_t* base) {
  for (auto it = g_nativa.rbegin(); it != g_nativa.rend(); ++it)
    if (it->dir) {
      REX_STORE_U32(it->dir, it->antes);
      *it = {};
    }
  if (g_nativa_ficha >= 0) dbz3::roster::ClearFormFiles(g_nativa_ficha);
  PrilinDevuelve(base);
  g_nativa_ficha = g_nativa_a = -1;
  g_baile = {};
}
uint32_t TecnicaDe(uint8_t* base, uint32_t id) { return REX_LOAD_U32(0x82333208u + 4 * id); }
uint32_t GuionDe(uint8_t* base, const Absorcion& a) {
  return a.oc.cam ? a.oc.cam : REX_LOAD_U32(kChar372 + 372 * uint32_t(a.victima) + 0x20);
}
void BuTecnicas(uint8_t* base, const Absorcion& a, uint32_t forma) {
  const auto id = uint32_t(a.victima);
  dbz3::roster::SetFormFile(35, int(forma), int(TecnicaDe(base, id)), int(GuionDe(base, a)));
}
void NativaFila(uint8_t* base, uint32_t r, uint32_t f, int id) {
  const uint32_t fila = r + 212 + 20 * f, g = kChar372 + 372 * uint32_t(id);
  NativaPon(base, fila, (REX_LOAD_U32(fila) & 0xFFFF0000u) | uint32_t(id));
  NativaPon(base, fila + 4, REX_LOAD_U32(fila + 4) & 0xFFFFu);   // su forma 0 en la tabla de modelos
  NativaPon(base, fila + 16, REX_LOAD_U32(g + 212 + 16));
  NativaPon(base, r + 4 * f, REX_LOAD_U32(g));
  dbz3::roster::SetFormFile(int((r - kChar372) / 372), int(f), int(TecnicaDe(base, uint32_t(id))), int(REX_LOAD_U32(g + 0x20)));
}
void NativaAlPreparar(uint8_t* base, uint32_t sel) {
  if (!REXCVAR_GET(dbz3_fusion_nativa) || dbz3::net::Session::Get().link() != dbz3::net::Link::kIdle) return;
  const int id = REX_LOAD_U16(sel + 16);
  for (const Nativa& n : kNativas) {
    if (n.a != id) continue;
    // PRUEBA (DBZ3_TEST_FUSION_EXITO): sin nadie que acierte el minijuego sale el fallo (forma 2); ahi el fusionado bueno, para verlo
    const bool prilin = n.a == 10 || n.a == 11;
    const int ok = prilin ? 10 : IdDeFusion(n.ok);
    const int mal = prilin ? n.a : (n.mal && !std::getenv("DBZ3_TEST_FUSION_EXITO") ? IdDeFusion(n.mal) : ok);
    const int cap = prilin ? int(kPrilinCap) : (ok >= 0 ? dbz3::roster::FusionCapsule(uint32_t(ok)) : 0);
    if (cap <= 0 || mal < 0) return;
    for (uint32_t k = 0, c = std::min<uint32_t>(REX_LOAD_U16(sel + 52), 7); k < c; ++k) {
      if (REX_LOAD_U16(sel + 54 + 2 * k) != cap) continue;
      if (g_nativa_a >= 0 && g_nativa_a != n.a) return;   // la ficha ya la usa otro en este combate
      if (prilin && !PrilinDisponible(base, sel, id)) return;
      REX_STORE_U16(sel + 54 + 2 * k, n.cap_nativa);
      REX_STORE_U16(sel + 16, 0);   // la fila nativa de la tabla es la de Goku
      if (g_nativa_a >= 0) return;
      const uint32_t r = kChar372 + 372 * uint32_t(n.ficha);
      if (n.a != 0) {   // empieza en la forma 4, con sus golpes; la 0 es la de la ficha (el guion del baile la da por protagonista), con su modelo
        const uint32_t f4 = r + 212 + 20 * kFormaBaile, g = kChar372 + 372 * uint32_t(n.a);
        NativaPon(base, f4, uint32_t(n.a));
        for (uint32_t q = 4; q < 16; q += 4) NativaPon(base, f4 + q, REX_LOAD_U32(r + 212 + q));
        NativaPon(base, f4 + 16, REX_LOAD_U32(g + 212 + 16));
        NativaPon(base, r + 4 * kFormaBaile, REX_LOAD_U32(g));
        dbz3::roster::SetFormFile(n.ficha, int(kFormaBaile), int(TecnicaDe(base, uint32_t(n.a))), int(REX_LOAD_U32(g + 0x20)));
        NativaPon(base, r + 0xD0, std::max<uint32_t>(REX_LOAD_U32(r + 0xD0), kFormaBaile + 1));
        NativaPon(base, r + 212, uint32_t(n.a));
        NativaPon(base, r + 212 + 16, REX_LOAD_U32(g + 212 + 16));
      }
      NativaPon(base, r + 212 + 20, uint32_t(n.pareja));   // el companero del baile
      NativaFila(base, r, 2, mal);
      NativaFila(base, r, 3, ok);
      if (prilin) {
        NativaPon(base, r+272, (167u<<16)|68u);
        NativaPon(base, r+248, REX_LOAD_U32(kChar372+372*uint32_t(n.pareja)+228));
      }
      g_nativa_ficha = n.ficha;
      g_nativa_a = n.a;
      REXLOG_INFO("dbz3 fusion: id {} lleva la capsula {}: ficha {} con {} (id {})", id, cap, n.ficha, n.ok, ok);
      return;
    }
    return;
  }
}
// Quien no es Goku: P+K+G+E en modo hiper con la capsula -> forma del baile y codigo de la tecnica, como el nodo del arbol de la ficha.
void NativaBaile(PPCContext& ctx, uint8_t* base, uint32_t mgr) {
  if (g_nativa_a <= 0) return;
  for (uint32_t p = 0; p < 2; ++p) {
    const uint32_t x = mgr + 2096 + 8240 * p;
    if (int(REX_LOAD_U32(x + kId)) != g_nativa_ficha) continue;
    PPCContext c = ctx;
    c.r3.u64 = x;
    const auto carga = [&](uint32_t forma) {
      c.r4.u64 = forma;
      DBZ3_CALL_EU(sub_82100A10)(c, base);
      c = ctx;
      c.r3.u64 = x;
      c.r4.u64 = forma;
      DBZ3_CALL_EU(sub_82100B78)(c, base);
      c = ctx;
      c.r3.u64 = x;
    };
    const bool es_prilin = g_prilin_mem && mgr==g_prilin_mgr;
    if (es_prilin && g_prilin_sel != mgr+1696+80*p) continue;
    const uint32_t banco = x + 7672 + 28 * kFormaBaile;
    const auto origen = [&]() -> OrigenPrilin {
      return {REX_LOAD_U32(x + 7608 + 4 * kFormaBaile), REX_LOAD_U32(banco + 20), REX_LOAD_U32(banco)};
    };
    const auto lista = [&](uint32_t forma) {
      const uint32_t model = REX_LOAD_U32(x + 7608 + 4 * forma), nodo = REX_LOAD_U32(x + 7672 + 28 * forma + 20);
      const bool regreso = es_prilin && forma == kFormaBaile && g_baile[p] == 8 &&
                           g_prilin_origen.Montado(origen(), REX_LOAD_U32(banco + 24));
      if (!model || (!regreso && (REX_LOAD_U32(model + 36) || (forma && nodo && REX_LOAD_U8(nodo + 1)) ||
                                  !dbz3::FormaCargada(ctx, base, x, forma)))) return false;
      if (REX_LOAD_U16(x + kAct) > 2 && REX_LOAD_U16(x + kAct) != 15) return false;
      c.r4.u64 = forma;
      DBZ3_CALL2(sub_82115270, dbz3eu_sub_82115370)(c, base);   // el cambio de la nativa 0x91 (sub_82115330 no baja a la forma 0)
      return true;
    };
    if (es_prilin) {
      const auto acto=REX_LOAD_U16(x+kAct);
      const auto forma=REX_LOAD_U32(x+kForm);
      const bool libre=acto<=2 || acto==15;
      const int fase=g_baile[p];
      const bool boton=PkgHeld(base,mgr,x);
      if (!boton) g_prilin_soltar[p]=false;
      if (fase==0) {
        // La ficha empieza en 4 para usar los golpes del titular. El juego
        // precarga un reloj incluso en esta forma de espera.
        if (forma==kFormaBaile && LoadF(base,x+6720)>0) StoreF(base,x+6720,-1.0f);
        if (!boton || g_prilin_soltar[p]) continue;
        g_prilin_soltar[p]=true;
        if (forma!=kFormaBaile || !libre || LoadF(base,x+kKi)<kCost) continue;
        g_prilin_origen=origen();
        g_prilin_espera[p]=g_prilin_libre[p]=0;
        carga(0);
        g_baile[p]=1;
        continue;
      }
      // Ni lanzar la técnica durante un golpe ni sobreescribir la acción del rival.
      if (fase>=1 && fase<=6 &&
          (!libre || LoadF(base,x+kKi)<kCost || ++g_prilin_espera[p]>120)) {
        if (forma==kFormaBaile) g_baile[p]=0;
        else { carga(kFormaBaile); g_baile[p]=8; }
        continue;
      }
      if (fase==7 && forma==0) {
        // Conservar el mínimo 4 hasta terminar de cargar el baile. Una vez en
        // 0, permitir que el motor descuente la fusión y devuelva a esa forma.
        if (REX_LOAD_U16(g_prilin_sel+22)==kFormaBaile) REX_STORE_U16(g_prilin_sel+22,0);
        // El cambio entre la entrada y el baile intercala reposo con el reloj
        // detenido. Solo contar cuadros jugables si se interrumpe la técnica.
        const bool control = acto <= 2 && REX_LOAD_U8(mgr + 35565) == 0;
        g_prilin_libre[p]=control ? g_prilin_libre[p]+1 : 0;
        if (g_prilin_libre[p]>=12) { carga(kFormaBaile); g_baile[p]=8; }
        continue;
      }
    }
    if (g_baile[p] == 0) {
      // ponytail: en la forma 4 el juego no entra en modo hiper (sin averiguar por que); la tecnica sale directa con la misma pulsacion
      // y esa pulsacion puede haber lanzado ya otro golpe en este cuadro: sale al acabar, si es enseguida
      static std::array<int, 2> pulsada{};
      // #75: tambien con P+K+G a secas (la entrada de siempre de la fusion y la que usa el jugador); P+K+G+E la contiene
      if (PkgHeld(base, mgr, x)) pulsada[p] = 60;
      else if (pulsada[p] > 0) --pulsada[p];
      // (accion 15: la entrada al modo hiper que esa pulsacion acaba de lanzar; se corta)
      const uint16_t accion = REX_LOAD_U16(x + kAct);
      if (!pulsada[p] || REX_LOAD_U32(x + kForm) != kFormaBaile || (accion > 2 && accion != 15) || LoadF(base, x + kKi) < kCost) continue;
      pulsada[p] = 0;
      carga(0);
      g_baile[p] = 1;
      REXLOG_INFO("dbz3 fusion: lado {}: carga el baile", p + 1);
      continue;
    }
    if (g_baile[p] == 1) {
      if (lista(0)) g_baile[p] = 2;
      continue;
    }
    if (g_baile[p] == 7) {   // en el baile, aun en la forma 0
      if (REX_LOAD_U32(x + kForm) != 0) g_baile[p] = 10;
      continue;
    }
    if (g_baile[p] == 10) {   // se acabo la fusion: el juego vuelve a la forma 0; a sus golpes
      if (REX_LOAD_U32(x + kForm) == 0 && REX_LOAD_U16(x + kAct) <= 2) {
        carga(kFormaBaile);
        g_baile[p] = 8;
      }
      continue;
    }
    if (g_baile[p] == 8) {
      if (lista(kFormaBaile)) {
        if (es_prilin) REX_STORE_U16(g_prilin_sel+22, uint16_t(kFormaBaile));
        g_baile[p] = 0;
      }
      continue;
    }
    // los ficheros de la forma se ponen en cuadros siguientes al cambio (tecnicas_ext): el guion del baile tiene que estar ya
    if (++g_baile[p] <= 6) continue;
    const uint16_t antes = REX_LOAD_U16(x + kAct);
    if (const char* poke = std::getenv("DBZ3_TEST_FUSION_POKE"); poke) {   // PRUEBA: "desplazamiento:valor,..." escritos en la ficha del luchador justo antes del baile
      for (const char* q = poke; *q;) {
        const uint32_t off = uint32_t(std::atoi(q));
        while (*q && *q != ':') ++q;
        if (*q) ++q;
        REX_STORE_U32(x + off, uint32_t(std::atoi(q)));
        while (*q && *q != ',') ++q;
        if (*q) ++q;
      }
    }
    REX_STORE_U8(x + 8208, 1);     // modo hiper: de el depende el tiempo de la fusion (sub_82118DE0)
    REX_STORE_U16(x + kAct, 15);   // la accion de las definitivas
    REX_STORE_U16(x + 3246, antes);
    REX_STORE_U16(x + 3248, 0);
    c = ctx;
    c.r3.u64 = x;
    c.r4.u64 = 0;
    DBZ3_CALL2(sub_82103978, dbz3eu_sub_82103A78)(c, base);   // fin de la accion en curso, como cinematica.cpp
    REX_STORE_U32(x + 2928, kCodigoFusion);
    c = ctx;
    c.r3.u64 = x;
    DBZ3_CALL2(sub_82114FB8, dbz3eu_sub_821150B8)(c, base);
    REXLOG_INFO("dbz3 fusion: lado {}: empieza el baile", p + 1);
  }
}

// KIT-07b (issue #73): cuanto dura una fusion. RE (generated/): la tecnica de fusion arranca el reloj con sub_821153D0
// (X+6720 = 1800.0, la constante 0x8201D69C; ritmo X+6724 = 1.0; X+6728 = forma a la que vuelve; X+8207 = 0). Cada cuadro de
// pelea sin pausa, sub_82118DE0 (desde sub_8211AB30) resta ritmo * paso * ...; a 0 pone ki 0 y X+8207 = 1, y el juego deshace
// la fusion. sub_821024A8 dibuja la barra con X+6720 / 1800: por eso nunca se sube X+6720 por encima de lo que puso el juego.
// Ajuste (solo fuera de linea; "original" = no se toca nada): "todas=V" y/o "<ficha>=V" separados por comas, con V = original |
// sin (sin limite) | N% (del tiempo original: se cambia el ritmo) | Ns (segundos exactos: reloj propio). Fichas: 64/65 Gotenks,
// 68/69 Gogeta, 70/71 Gogeta SSJ4, 72/73 Vegito, 76 Kibito-shin (las de los mods que entran por la via nativa usan esas filas).
REXCVAR_DEFINE_STRING(dbz3_fusion_duracion, "original", "DBZ3/Combate",
                      "Duracion de las fusiones: original | todas=sin | todas=50% | 68=45s ... (no online)");
namespace ki {
namespace {
struct Fusion {
  uint32_t ficha = 0, retorno = 0, primera = 0;
  bool prestada = false, agotada = false, enviada = false, fallo = false;
};
thread_local std::array<Fusion, 2> fusiones{};
thread_local uint32_t pelea = 0, fase = 0;
thread_local bool habilitada = false, preferencia = false, vio_preparacion = false;
thread_local std::array<bool, 2> descontado{};
struct Muestra { uint32_t ficha = 0, vuelta = 0, n = 0; double pasos = 0; };
thread_local Muestra muestra;
// Both regional callbacks load the same global (lis -32195; lwz +27892).
constexpr uint32_t kCombate = 0x823D6CF4;
constexpr uint32_t kFase = 35128, kPaso = 35120, kReloj = 6720;

bool Traza() { static const bool v = std::getenv("DBZ3_TEST_FUSION_KI") != nullptr; return v; }
bool SinRed() {
  const auto& sesion = net::Session::Get();
  static const bool prueba_red = std::getenv("DBZ3_TEST_FUSION_KI_ONLINE") != nullptr;
  return !prueba_red && sesion.link() == net::Link::kIdle && !sesion.cut_fight() && !sesion.resimulating();
}

int Lado(uint32_t x) {
  if (x == pelea + 2096) return 0;
  if (x == pelea + 2096 + 8240) return 1;
  return -1;
}

float Tarifa(uint32_t ficha, uint32_t forma, bool prestada) {
  if (prestada) return 0.50f;
  switch (ficha) {
    case 64: case 65: return forma >= 5 ? 0.80f : forma == 4 ? 0.55f : 0.40f;
    case 68: case 69: return 0.60f;
    case 70: case 71: return 0.85f;
    case 72: case 73: return forma >= 3 ? 0.65f : 0.45f;
    case 76: return 0.45f;
  }
  return 0.0f;
}

bool BaileFallido(uint32_t ficha, uint32_t objetivo) {
  // En las fichas de baile la fila 2 es el fallo (también Yamhan sobre 68).
  // Potara usa esa misma fila para Vegito/Kibito correctos.
  return objetivo == 2 && (ficha == 64 || ficha == 65 || (ficha >= 68 && ficha <= 71));
}
}  // namespace

static void Round(uint8_t* base) {
  const uint32_t mgr = REX_LOAD_U32(kCombate);
  const uint32_t estado = mgr ? REX_LOAD_U32(mgr + kFase) : 0;
  if (mgr != pelea || estado == 0) {
    fusiones = {};
    muestra = {};
    habilitada = false;
    vio_preparacion = false;
    fase = 0;
    pelea = mgr;
  }
  if (estado >= 5) {
    fusiones = {};
    habilitada = false;
  }
  if (estado >= 1 && estado <= 3 && !(fase >= 1 && fase <= 3)) {
    const auto modo = REX_LOAD_U16(mgr + 2018);
    // Combate del HUB en modo 5 (Laboratorio) o los modos locales ya identificados.
    const bool local = (modo >= 1 && modo <= 3) || (modo == 5 && dbz3::hub::OwnBattle());
    if (!vio_preparacion) preferencia = REXCVAR_GET(dbz3_fusion_solo_ki);
    vio_preparacion = true;
    habilitada = preferencia && local && SinRed();
    fusiones = {};
    if (Traza()) REXLOG_INFO("dbz3 fusion ki: ronda modo {} efectiva {} preferencia {}", modo, habilitada, preferencia);
  }
  if (habilitada && !SinRed()) {
    habilitada = false;
    fusiones = {};
  }
  // One call from the simulation loop (via tag::Tick), before the native updates.
  descontado = {};
  if (Traza() && estado == 4 && muestra.ficha) {
    const uint32_t x = mgr + 2096;
    const float reloj = LoadF(base, x + kReloj);
    if (muestra.n && reloj <= 0 && REX_LOAD_U32(x + kId) == muestra.ficha &&
        REX_LOAD_U32(x + kForm) == muestra.vuelta && REX_LOAD_U32(x + 2984) == muestra.vuelta &&
        REX_LOAD_U16(x + kAct) <= 2 && REX_LOAD_U32(x + 2952)) {
      REXLOG_INFO("dbz3 fusion ki: fin ficha {} forma {} reloj {:.3f} pasos {:.3f}", muestra.ficha, muestra.vuelta, reloj, muestra.pasos);
      muestra = {};
    }
  }
  if (habilitada && estado == 4) {
    for (unsigned p = 0; p < fusiones.size(); ++p) {
      auto& f = fusiones[p];
      if (!f.ficha) continue;
      const uint32_t x = mgr + 2096 + 8240 * p;
      if (REX_LOAD_U32(x + kId) != f.ficha || (f.enviada && REX_LOAD_U32(x + kForm) == f.retorno)) {
        if (Traza()) REXLOG_INFO("dbz3 fusion ki: salida lado {} ficha {} forma {} vuelta {}", p + 1,
                                  REX_LOAD_U32(x + kId), REX_LOAD_U32(x + kForm), f.retorno);
        f = {};
      }
    }
  }
  fase = estado;
}

void Start(uint8_t* base, uint32_t x, uint32_t vuelta, uint32_t objetivo) {
  const uint32_t ficha = REX_LOAD_U32(x + kId);
  const bool fallo = BaileFallido(ficha, objetivo);
  if (Traza() && Lado(x) == 0 && REX_LOAD_U32(kCombate) == pelea) {
    muestra = {ficha, vuelta};
    REXLOG_INFO("dbz3 fusion ki: inicio nativo ficha {} objetivo {} retorno {} resultado {}", ficha, objetivo, vuelta,
                fallo ? "fallo" : "exito");
  }
  if (!habilitada || !SinRed() || REX_LOAD_U32(kCombate) != pelea || REX_LOAD_U32(pelea + kFase) != 4) return;
  const int p = Lado(x);
  if (p < 0) return;
  auto& f = fusiones[size_t(p)];
  f = {};
  const uint32_t sel = REX_LOAD_U32(x + 7412);
  const bool prestada = g_nativa_ficha == int(ficha) && g_nativa_a >= 0;
  // The minimum is the origin's legal form floor. A directly selected fusion is not an origin.
  if (!sel || vuelta >= objetivo || vuelta > 2 || objetivo > 5 ||
      vuelta < REX_LOAD_U16(sel + 22) || !Tarifa(ficha, objetivo, prestada)) return;
  if (fallo) {
    f = {ficha, vuelta, objetivo, prestada, false, false, true};
    if (Traza()) REXLOG_INFO("dbz3 fusion ki: fallo lado {} ficha {} forma {} conserva reloj nativo", p + 1, ficha, objetivo);
    return;
  }
  f = {ficha, vuelta, objetivo, prestada};
  if (Traza()) REXLOG_INFO("dbz3 fusion ki: alta lado {} ficha {} objetivo {} retorno {} ki {:.3f}",
                          p + 1, ficha, objetivo, vuelta, LoadF(base, x + kKi));
}

void PreparaPotara(uint8_t* base, uint32_t x, uint32_t objetivo) {
  if (!habilitada || !SinRed() || !pelea || REX_LOAD_U32(kCombate) != pelea ||
      REX_LOAD_U32(pelea + kFase) != 4 || Lado(x) < 0 || objetivo != 2) return;
  const auto ficha = REX_LOAD_U32(x + kId);
  if (ficha != 72 && ficha != 73 && ficha != 76) return;
  const auto sel = REX_LOAD_U32(x + 7412);
  if (!sel || LoadF(base, x + kReloj) > 0) return;
  const uint32_t origen = REX_LOAD_U16(sel + 22);
  if (origen >= objetivo || REX_LOAD_U32(x + kForm) != origen) return;
  Start(base, x, origen, objetivo);
  const auto& f = fusiones[size_t(Lado(x))];
  if (!f.ficha || f.fallo) return;
  // La orden SPX 0x92 equipa Potara sin reloj. Armar la misma salida que el baile,
  // sin cambiar su orden de transformación ni pasar el reloj al HUD.
  REX_STORE_U32(x + 6728, origen);
  StoreF(base, x + kReloj, 1800.0f);
  StoreF(base, x + 6724, 1.0f);
  REX_STORE_U8(x + 8207, 0);
}

static const Fusion* EnCurso(uint8_t* base, uint32_t x) {
  if (!habilitada || !SinRed() || REX_LOAD_U32(kCombate) != pelea || REX_LOAD_U32(pelea + kFase) != 4) return nullptr;
  const int p = Lado(x);
  if (p < 0) return nullptr;
  const auto& f = fusiones[size_t(p)];
  return f.ficha && REX_LOAD_U32(x + kId) == f.ficha && REX_LOAD_U32(x + 6728) == f.retorno &&
         LoadF(base, x + kReloj) > 0 && REX_LOAD_U8(x + 8207) == 0 ? &f : nullptr;
}

bool Active(uint8_t* base, uint32_t x) {
  const auto* f = EnCurso(base, x);
  return f && !f->fallo;
}

void Spent(uint8_t* base, uint32_t x) {
  if (Active(base, x) && LoadF(base, x + kKi) <= 0)
    fusiones[size_t(Lado(x))].agotada = true;
}

int Timer(uint8_t* base, uint32_t x) {
  if (Traza() && muestra.ficha && REX_LOAD_U32(kCombate) == pelea && Lado(x) == 0) {
    if (++muestra.n % 30 == 1) REXLOG_INFO("dbz3 fusion ki: muestra activa {} ficha {} forma {} ki {:.3f} reloj {:.3f} act {} pasos {:.3f} hiper {}",
        Active(base, x), REX_LOAD_U32(x + kId), REX_LOAD_U32(x + kForm), LoadF(base, x + kKi),
        LoadF(base, x + kReloj), REX_LOAD_U16(x + kAct), muestra.pasos, REX_LOAD_U8(x + 8208));
    muestra.pasos += LoadF(base, pelea + kPaso);
  }
  if (!Active(base, x)) return 0;
  const int p = Lado(x);
  auto& f = fusiones[size_t(p)];
  const float paso = LoadF(base, pelea + kPaso);
  const uint32_t forma = REX_LOAD_U32(x + kForm);
  if (REX_LOAD_U8(pelea + 35565) || !(paso > 0) || !std::isfinite(paso) ||
      descontado[p] || forma < f.primera || LoadF(base, x + 6080) <= 0) return 1;
  descontado[p] = true;
  if (!f.agotada) {
    const float ki = std::max(0.0f, LoadF(base, x + kKi) - (1000.0f / 60) * Tarifa(f.ficha, forma, f.prestada) * paso);
    StoreF(base, x + kKi, ki);
    f.agotada = ki <= 0;
  }
  const uint32_t rival = pelea + 2096 + 8240 * uint32_t(1 - p);
  // Wait out specials, cinematics, knockdowns and model changes. The native dispatcher owns 1 -> 2.
  if (f.agotada && !f.enviada && REX_LOAD_U16(x + kAct) <= 2 && REX_LOAD_U16(rival + kAct) <= 2 &&
      REX_LOAD_U32(x + kForm) == REX_LOAD_U32(x + 2984)) {
    f.enviada = true;
    if (Traza()) REXLOG_INFO("dbz3 fusion ki: agotada lado {} ficha {} forma {} retorno {} ki {:.3f}", p + 1, f.ficha, forma, f.retorno,
                              LoadF(base, x + kKi));
    return 2;
  }
  return 1;
}

// Fixture de Laboratorio: reusa DBZ3_TEST_FUSION=N[,1] en fichas nativas.
// El fallo y Potara recorren el guion 0x259. Para el baile exitoso, la fixture
// reproduce la preparacion (SPX 0x12/0x14) y aplica el resultado por 0x91.
static void PruebaNativa(PPCContext& ctx, uint8_t* base, uint32_t mgr, uint32_t fight, int segundos, bool fallo) {
  static const bool practica = std::getenv("DBZ3_TEST_LAB_FUSION") && Traza();
  if (!practica || segundos < 0 || !dbz3::hub::OwnBattle() || REX_LOAD_U16(mgr + 2018) != 5 ||
      REX_LOAD_U8(mgr + 35565)) return;
  static bool lanzada = false, solicitada = false;
  static uint32_t ascenso = 0, espera = 0, cargado = 0;
  if (fight == 1) { lanzada = solicitada = false; ascenso = espera = cargado = 0; }
  const uint32_t x = mgr + 2096, ficha = REX_LOAD_U32(x + kId), forma = REX_LOAD_U32(x + kForm);
  if (REX_LOAD_U16(x + kAct) > 2 || forma != REX_LOAD_U32(x + 2984)) return;
  unsigned cap = 0, objetivo = 0;
  switch (ficha) {
    case 64: cap = 150; objetivo = fallo ? 2 : 3; break;
    case 68: cap = 167; objetivo = fallo ? 2 : 3; break;
    case 72: if (!fallo) { cap = 187; objetivo = 2; } break;
  }
  if (!cap) return;
  const uint32_t sel = REX_LOAD_U32(x + 7412);
  if (!sel) return;
  bool equipada = false;
  for (unsigned k = 0, n = std::min<unsigned>(REX_LOAD_U16(sel + 52), 7); k < n; ++k)
    equipada |= REX_LOAD_U16(sel + 54 + 2 * k) == cap;
  if (!equipada) return;
  auto cargar = [&](uint32_t destino) {
    for (auto fn : {DBZ3_CALL_EU(sub_82100A10), DBZ3_CALL_EU(sub_82100B78)}) {
      PPCContext c = ctx;
      c.r3.u64 = x;
      c.r4.u64 = destino;
      fn(c, base);
    }
  };
  auto listo = [&](uint32_t destino) {
    const uint32_t modelo = REX_LOAD_U32(x + 7608 + 4 * destino);
    const uint32_t nodo = REX_LOAD_U32(x + 7672 + 28 * destino + 20);
    return modelo && !REX_LOAD_U32(modelo + 36) && REX_LOAD_U32(modelo + 4) && (!nodo || !REX_LOAD_U8(nodo + 1)) &&
           dbz3::FormaCargada(ctx, base, x, destino);
  };
  auto preparar = [&](uint32_t destino) {
    PPCContext c = ctx;
    c.r3.u64 = x;
    c.r4.u64 = destino;
    DBZ3_CALL_EU(sub_8210E690)(c, base);
    c = ctx;
    c.r3.u64 = x;
    c.r4.u64 = destino;
    c.r5.u64 = 0;
    DBZ3_CALL2(sub_821093C8, dbz3eu_sub_821094C8)(c, base);
  };
  if (lanzada) {
    static const bool subir = std::getenv("DBZ3_TEST_FUSION_KI_ASCENSO") != nullptr;
    if (!subir || ficha != 64 || fallo || forma < 3 || forma >= 5 || LoadF(base, x + kReloj) <= 0) return;
    if (ascenso != forma) { ascenso = forma; espera = 0; }
    if (++espera < 180 || cargado == forma + 2) return;
    if (cargado != forma + 1) {
      cargar(forma + 1);
      cargado = forma + 1;
      return;
    }
    if (espera < 210 || !listo(forma + 1)) return;
    PPCContext c = ctx;
    c.r3.u64 = x;
    DBZ3_CALL2(sub_82119108, dbz3eu_sub_82119208)(c, base);
    if (c.r3.u32 != forma + 1) {
      REXLOG_WARN("dbz3 fusion ki: prueba: ascenso no autorizado de {} a {}", forma, c.r3.u32);
      espera = 0;
      return;
    }
    preparar(forma + 1);
    c = ctx;
    c.r3.u64 = x;
    c.r4.u64 = forma + 1;
    DBZ3_CALL2(sub_82115270, dbz3eu_sub_82115370)(c, base);
    espera = 0;
    return;
  }
  if (fight < uint32_t(segundos) * 60 || forma >= objetivo || forma != REX_LOAD_U16(sel + 22)) return;
  if (!solicitada) {
    cargar(objetivo);
    solicitada = true;
    return;
  }
  if (++espera < 30 || !listo(objetivo)) return;
  lanzada = true;
  StoreF(base, x + kKi, std::min(7000.0f, LoadF(base, x + 6104)));
  REXLOG_INFO("dbz3 fusion ki: prueba: resolucion nativa ficha {} capsula {} forma {} -> {}", ficha, cap, forma, objetivo);
  if (!fallo && ficha != 72) {
    preparar(objetivo);
    PPCContext c = ctx;
    c.r3.u64 = x;
    c.r4.u64 = forma;
    c.r5.u64 = objetivo;
    DBZ3_CALL2(sub_821153D0, dbz3eu_sub_821154D0)(c, base);
    return;
  }
  const uint16_t antes = REX_LOAD_U16(x + kAct);
  REX_STORE_U8(x + 8208, 1);
  REX_STORE_U16(x + kAct, 15);
  REX_STORE_U16(x + 3246, antes);
  REX_STORE_U16(x + 3248, 0);
  PPCContext c = ctx;
  c.r3.u64 = x;
  c.r4.u64 = 0;
  DBZ3_CALL2(sub_82103978, dbz3eu_sub_82103A78)(c, base);
  REX_STORE_U32(x + 2928, kCodigoFusion);
  c = ctx;
  c.r3.u64 = x;
  DBZ3_CALL2(sub_82114FB8, dbz3eu_sub_821150B8)(c, base);
}
}  // namespace ki

namespace {
struct Duracion { bool sin = false; float pct = 0.0f; int seg = 0; };   // todo a 0 = original
Duracion DuracionDe(const std::string& s, uint32_t ficha) {
  Duracion todas, suya;
  bool hay_suya = false;
  for (size_t i = 0; i < s.size();) {
    size_t j = s.find_first_of(",;", i);
    if (j == std::string::npos) j = s.size();
    std::string t = s.substr(i, j - i), clave = "todas";
    i = j + 1;
    if (const size_t e = t.find('='); e != std::string::npos) clave = t.substr(0, e), t = t.substr(e + 1);
    Duracion d;
    if (t == "sin") d.sin = true;
    else if (!t.empty() && t.back() == 's') d.seg = std::clamp(std::atoi(t.c_str()), 1, 3600);
    else if (!t.empty() && t != "original") d.pct = float(std::clamp(std::atoi(t.c_str()), 1, 1000));
    if (clave == "todas") todas = d;
    else if (std::atoi(clave.c_str()) == int(ficha)) suya = d, hay_suya = true;
  }
  return hay_suya ? suya : todas;
}
struct Reloj { bool visto = false; int total = 0, quedan = 0; };
std::array<Reloj, 2> g_reloj{};
void DuracionCuadro(uint8_t* base, uint32_t mgr) {
  const std::string& s = REXCVAR_GET(dbz3_fusion_duracion);
  if (s.empty() || s == "original") return;
  for (int p = 0; p < 2; ++p) {
    const uint32_t x = mgr + 2096 + 8240 * uint32_t(p);
    Reloj& r = g_reloj[size_t(p)];
    if (ki::EnCurso(base, x)) { r = {}; continue; }
    const float t = LoadF(base, x + 6720);
    if (!(t > 0.0f) || REX_LOAD_U8(x + 8207) != 0) {   // sin fusion (al empezar el combate X+6720 = -1)
      r = {};
      continue;
    }
    if (!r.visto) {   // la fusion acaba de empezar: se aplica la regla de su ficha una vez
      r.visto = true;
      const Duracion d = DuracionDe(s, REX_LOAD_U32(x + kId));
      if (d.sin) StoreF(base, x + 6724, 0.0f);
      else if (d.pct > 0.0f) StoreF(base, x + 6724, LoadF(base, x + 6724) * 100.0f / d.pct);
      else if (d.seg > 0) StoreF(base, x + 6724, 0.0f), r.total = r.quedan = d.seg * 60;
      REXLOG_INFO("dbz3 fusion: lado {} ficha {}: duracion {} (ritmo {:.3f})", p + 1, REX_LOAD_U32(x + kId),
                  d.sin ? "sin limite" : d.pct > 0.0f ? std::to_string(int(d.pct)) + "%" : d.seg > 0 ? std::to_string(d.seg) + " s" : "original",
                  LoadF(base, x + 6724));
    }
    if (r.total <= 0 || REX_LOAD_U8(mgr + 35565) != 0) continue;   // pausa: el juego tampoco descuenta
    if (--r.quedan > 0) {
      StoreF(base, x + 6720, std::min(t, 1800.0f * float(r.quedan) / float(r.total)));   // la barra baja con el reloj propio
    } else {
      StoreF(base, x + 6720, 0.001f);   // el siguiente paso de sub_82118DE0 la deshace por su camino
      StoreF(base, x + 6724, 1.0e9f);
      r.total = 0;
    }
  }
}
}  // namespace

// Barras de ki por personaje (reglas en ki_barras.h). Sin ajustes no se toca nada. El tope (X+6104) se repone en cada
// cuadro: cubre el reinicio de ronda, los relevos y las fusiones en pleno combate (el juego solo lo escribe al reiniciar).
namespace barras {
namespace {
dbz3::ki_barras::Barras De(uint8_t* base, uint32_t x) {
  static thread_local std::string texto;
  static thread_local std::vector<dbz3::ki_barras::Ajuste> lista;
  if (const std::string& actual = REXCVAR_GET(dbz3_ki_barras_personajes); actual != texto) {
    texto = actual;
    lista = dbz3::ki_barras::Lee(texto);
  }
  const int general = REXCVAR_GET(dbz3_ki_barras);
  if (general <= 0 && lista.empty()) return {};
  const int id = int(REX_LOAD_U32(x + kId));
  const int64_t logico = dbz3::roster::LogicalForProxy(id);
  return dbz3::ki_barras::Resuelve(general, lista, logico >= 0 ? int(logico) : id, [&](const std::string& nombre) {
    return logico >= 0 ? dbz3::roster::HeroRosterName(int(logico)) == nombre : dbz3::roster::IdPorNombre(nombre) == id;
  });
}
bool Local(uint8_t* base, uint32_t mgr) {
  return dbz3::ki_barras::Local(REX_LOAD_U16(mgr + 2018), dbz3::hub::OwnBattle(), ki::SinRed());
}
}  // namespace

static void Tope(uint8_t* base) {
  static thread_local uint32_t pelea = 0;
  static thread_local std::array<int, 2> puesto{};   // barras que pusimos en cada lado (0 = las del juego)
  const uint32_t mgr = REX_LOAD_U32(kMgr);
  if (mgr != pelea) pelea = mgr, puesto = {};
  if (!mgr) return;
  const uint32_t fase = REX_LOAD_U32(mgr + 35128);
  if (fase < 1 || fase > 4 || !Local(base, mgr)) return;
  for (uint32_t p = 0; p < 2; ++p) {
    const uint32_t x = mgr + 2096 + 8240 * p;
    const uint32_t rec = REX_LOAD_U32(x + 7412);   // registro de combate: uno de los 4 de mgr+1696
    if (rec < mgr + 1696 || rec >= mgr + 1696 + 4 * 80 || (rec - mgr - 1696) % 80) continue;
    const auto b = De(base, x);
    if (!b.max) {
      // Quien lo tenia recortado se ha convertido en alguien sin ajuste (fusion, relevo): el tope del juego.
      if (puesto[p]) StoreF(base, x + 6104, float(int32_t(REX_LOAD_U32(rec + 48)))), puesto[p] = 0;
      continue;
    }
    if (puesto[p] != b.max)
      REXLOG_INFO("dbz3 ki: lado {}: tope {} barras, base {} (id {})", p + 1, b.max, b.base, REX_LOAD_U32(x + kId));
    const float tope = 1000.0f * float(b.max);
    StoreF(base, x + 6104, tope);
    if (LoadF(base, x + kKi) > tope) StoreF(base, x + kKi, tope);
    puesto[p] = b.max;
  }
}

// f1 = ki al que tiende la forma del luchador x (barras del registro * 1000), recien calculado por el juego.
static void Base(PPCContext& ctx, uint8_t* base, uint32_t x) {
  const uint32_t mgr = REX_LOAD_U32(kMgr);
  if (!mgr || (x != mgr + 2096 && x != mgr + 2096 + 8240) || !Local(base, mgr)) return;
  const auto b = De(base, x);
  if (!b.max && b.base < 0) return;
  const double nativa = 1000.0 * int8_t(REX_LOAD_U8(REX_LOAD_U32(x + 7416) + 221 + 20 * REX_LOAD_U32(x + kForm)));
  if (ctx.f1.f64 != nativa) return;   // rama especial del juego: no se toca
  double v = b.base >= 0 ? 1000.0 * b.base : nativa;
  if (b.max) v = std::min(v, 1000.0 * b.max);
  ctx.f1.f64 = v;
}
}  // namespace barras

void Tick(PPCContext& ctx, uint8_t* base) {
  ki::Round(base);
  barras::Tope(base);
  static std::array<uint32_t, 2> hold{}, armed{};
  static uint32_t fight = 0;
  static const int test_s = std::getenv("DBZ3_TEST_FUSION") ? std::atoi(std::getenv("DBZ3_TEST_FUSION")) : -1;
  static const bool test_fallo = std::getenv("DBZ3_TEST_FUSION") && std::strchr(std::getenv("DBZ3_TEST_FUSION"), ',');
  const uint32_t mgr = REX_LOAD_U32(kMgr);
  {   // #75: epoca de combate. Un prestamo de voces solo vale dentro del combate
      // que lo hizo; al volver al menu o reiniciar, la epoca sube y se olvida.
    static uint32_t ultimo_mgr = 0;
    if (mgr != ultimo_mgr) {
      ++g_bu_combate;
      g_teardown_mgr = 0;   // el proximo desmontaje es de este combate
      ultimo_mgr = mgr;
    }
  }
  if (g_prilin_mem && mgr!=g_prilin_mgr) NativaDevuelve(base);
  if (!mgr || REX_LOAD_U32(mgr + 35128) != 4 || dbz3::net::Session::Get().link() != dbz3::net::Link::kIdle) {
    hold = {};
    armed = {};
    g_reloj = {};
    if ((mgr && REX_LOAD_U32(mgr + 35128) >= 5) ||
        (g_prilin_mem && (mgr != g_prilin_mgr || fight || dbz3::net::Session::Get().link() != dbz3::net::Link::kIdle)))
      NativaDevuelve(base);
    // fin del combate: Bu recupera su banco antes de que el juego suelte el del luchador.
    // Solo quien es Bu (id 35) puede tener un prestamo; no se toca al rival.
    for (int p = 0; mgr && REX_LOAD_U32(mgr + 35128) >= 5 && p < 2; ++p) {
      const uint32_t x = mgr + 2096 + 8240 * uint32_t(p);
      if (REX_LOAD_U32(x + kId) == 35) BuRestauraVoces(ctx, base, x, size_t(p));
    }
    if (!mgr || REX_LOAD_U32(mgr + 35128) < 4) {
      if (fight) BuRestaura(base);
      fight = 0;
    }
    return;
  }
  ++fight;
  ki::PruebaNativa(ctx, base, mgr, fight, test_s, test_fallo);
  // las voces: en cuanto llegan y el cambio de forma ya ocurrio
  for (int p = 0; p < 2; ++p) {
    const uint32_t x = mgr + 2096 + 8240 * uint32_t(p), n = g_bu_lang[size_t(p)];
    if (!n || !g_bu_forma[size_t(p)] || REX_LOAD_U32(x + kForm) != g_bu_forma[size_t(p)] || REX_LOAD_U16(x + kAct) > 2 || REX_LOAD_U8(n + 1) || !REX_LOAD_U32(n + 192)) continue;
    const uint32_t data = REX_LOAD_U32(n + 192), root = REX_LOAD_U32(data + 208);
    PPCContext c = ctx;
    c.r3.u64 = root;
    DBZ3_CALL_EU(sub_820800A8)(c, base);
    // Misma transferencia de propiedad que sub_8210FDE0 (US 8210FE80..FEB4).
    REX_STORE_U32(n + 192, 0);
    c = ctx;
    c.r3.u64 = n;
    c.r4.u64 = 0;
    DBZ3_CALL_EU(sub_82083D08)(c, base);
    g_bu_lang_suyo[size_t(p)] = REX_LOAD_U32(x + kLang);
    g_bu_lang_raiz[size_t(p)] = REX_LOAD_U32(x + kLangRoot);
    g_bu_lang_puesto[size_t(p)] = data;
    g_bu_lang[size_t(p)] = 0;
    g_bu_mgr[size_t(p)] = mgr;
    g_bu_epoca[size_t(p)] = g_bu_combate;
    REX_STORE_U32(x + kLangRoot, root);
    REX_STORE_U32(x + kLang, data);
    BuEnlazaVoces(ctx, base, x);
    REXLOG_INFO("dbz3 fusion: lado {}: voces del absorbido", p + 1);
  }
  // Bu ya en la forma absorbida (el cambio nativo, con el modelo bueno desde el principio): sus capsulas pasan a la lista de combate
  // del luchador (X+7412: +52 cuantas, +54 IDs; no es la de la partida). Las filas prestadas vuelven: si el rival es uno de esos IDs y
  // se transforma luego, debe ver las suyas.
  for (int p = 0; p < 2; ++p) {
    const uint32_t x = mgr + 2096 + 8240 * uint32_t(p);
    const Absorcion* a = g_bu_hereda[size_t(p)];
    if (!a || REX_LOAD_U32(x + kForm) != g_bu_forma[size_t(p)] || REX_LOAD_U16(x + kAct) > 2) continue;
    // La escena de B3 sigue usando su camara y sus efectos despues de cambiar
    // el modelo. Prestar los de la ficha solo al recuperar el control.
    BuTecnicas(base, *a, g_bu_forma[size_t(p)]);
    if (a->tablero < 0) g_bu_vuelta[p] = VueltaBu::Activa;
    if (const uint32_t lista = REX_LOAD_U32(x + 7412)) {
      for (uint32_t k = 0; k < 8; ++k) g_bu_caps_suyas[size_t(p)][k] = REX_LOAD_U16(lista + 52 + 2 * k);   // #75: vuelven al salir
      uint32_t n = 0;
      for (const uint16_t c : a->caps)
        if (c) {
          REX_STORE_U16(lista + 54 + 2 * n, c);   // la macro evalua la direccion dos veces: sin ++ dentro
          ++n;
        }
      REX_STORE_U16(lista + 52, uint16_t(n));
      REXLOG_INFO("dbz3 fusion: lado {}: {} en la forma {}: hereda {} capsulas", p + 1, a->nombre, g_bu_forma[size_t(p)], n);
    }
    g_bu_hereda[size_t(p)] = nullptr;
    BuDevuelveFilas(base);
  }
  // #75: Bu deja la forma absorbida (log del jugador: 01:16:10 vuelve a la forma 0 y 35 s despues cierre) -> recupera sus
  // capsulas y sus voces, y los ficheros por forma del absorbido se quitan (tecnicas_ext vuelve a la forma 0 y suelta lo
  // guardado). Antes se quedaba con las 3 capsulas del absorbido en la forma 0 (tecnicas sin nombre, "efecto 33 que no esta en
  // el banco": las busca en su ranura A) y sin su definitiva.
  static std::array<bool, 2> dentro{};
  // Las fichas adicionales US pierden la absorcion al agotar el ki. Recordar
  // el cero mientras dura el cansancio: al retomar el control ya hay una barra.
  // El juego suelta la ranura B y cambia de forma. El bloque comun de abajo
  // devuelve las voces, las capsulas y los ficheros una vez cambiado el modelo.
  for (uint32_t p = 0; p < 2; ++p) {
    auto& vuelta = g_bu_vuelta[p];
    if (vuelta == VueltaBu::No || dbz3::g_guest_eu) continue;
    const uint32_t x = mgr + 2096 + 8240 * p;
    if (REX_LOAD_U32(x + kId) != 35 || REX_LOAD_U32(x + kForm) != g_bu_forma[p]) continue;
    if (LoadF(base, x + kKi) <= 0.0f) vuelta = VueltaBu::SinKi;
    if (vuelta != VueltaBu::SinKi || REX_LOAD_U16(x + kAct) > 2 || LoadF(base, x + 6080) <= 0.0f) continue;
    vuelta = VueltaBu::No;
    PPCContext c = ctx;
    c.r3.u64 = x;
    sub_821270C0(c, base);
    c = ctx;
    c.r3.u64 = x;
    c.r4.u64 = 0;
    sub_82115270(c, base);
    REXLOG_INFO("dbz3 fusion: lado {}: Bu agoto el ki, vuelve a la forma base", p + 1);
  }
  // PRUEBA: DBZ3_TEST_BU_VUELTA=2 -> a los 5 s en la forma absorbida, el lado 1 hace lo que la orden de guion de la vuelta
  // (sub_82128CD0: suelta la ranura B con sub_821270C0) y el cambio nativo a la forma 0 (sub_82115270, como la 0x91)
  if (static const bool vuelta2 = std::getenv("DBZ3_TEST_BU_VUELTA") && std::atoi(std::getenv("DBZ3_TEST_BU_VUELTA")) == 2; vuelta2) {
    static uint32_t cuadros = 0;
    const uint32_t x = mgr + 2096;
    if (!dbz3::g_guest_eu && g_bu_forma[0] && REX_LOAD_U32(x + kForm) == g_bu_forma[0]) {   // solo US (prueba)
      ++cuadros;   // contar la forma, no exigir cinco segundos seguidos de reposo
      if (cuadros >= 300 && REX_LOAD_U16(x + kAct) <= 2) {
        PPCContext c = ctx;
        c.r3.u64 = x;
        sub_821270C0(c, base);
        c = ctx;
        c.r3.u64 = x;
        c.r4.u64 = 0;
        DBZ3_CALL2(sub_82115270, dbz3eu_sub_82115370)(c, base);
        REXLOG_INFO("dbz3 fusion: prueba: Bu vuelve a la forma 0 (ranura B suelta por el juego)");
        cuadros = 0;
      }
    } else {
      cuadros = 0;
    }
  }
  static const bool sin_arreglo = std::getenv("DBZ3_TEST_SIN_GUARDAS") != nullptr;   // A/B de #75
  for (int p = 0; p < 2 && !sin_arreglo; ++p) {
    const uint32_t x = mgr + 2096 + 8240 * uint32_t(p), forma = REX_LOAD_U32(x + kForm);
    if (!g_bu_forma[size_t(p)]) {
      dentro[size_t(p)] = false;
      continue;
    }
    if (forma == g_bu_forma[size_t(p)]) {
      dentro[size_t(p)] = true;
      continue;
    }
    if (!dentro[size_t(p)] || REX_LOAD_U32(x + kId) != 35) continue;
    dentro[size_t(p)] = false;
    BuRestauraVoces(ctx, base, x, size_t(p));
    // sus capsulas: las heredadas dejaban a Bu sin su definitiva (no podia volver a absorber) y con tecnicas del absorbido
    // La raiz de voces tambien ha vuelto: la siguiente tecnica ya puede usar el banco 1 de Bu.
    if (const uint32_t lista = REX_LOAD_U32(x + 7412); lista && g_bu_caps_suyas[size_t(p)][0])
      for (uint32_t k = 0; k < 8; ++k) REX_STORE_U16(lista + 52 + 2 * k, g_bu_caps_suyas[size_t(p)][k]);
    g_bu_caps_suyas[size_t(p)] = {};
    // Se conserva la politica anterior: solo el primer sorteo del combate toma un mod;
    // las siguientes absorciones siguen el camino nativo.
    REXLOG_INFO("dbz3 fusion: lado {}: Bu sale de la forma absorbida {} (ahora {}): sus voces y capsulas; la proxima absorcion es la nativa",
                p + 1, g_bu_forma[size_t(p)], forma);
    BuDevuelveFilas(base);
    // la forma absorbida se vuelve a cargar con sus filas nativas (como NativaBaile al acabar una fusion): el juego guarda sus
    // ficheros y modelos por forma y la siguiente absorcion usaba los del mod ya sueltos (modelo de la victima sin banco 1:
    // lectura de 0x18, lr 0x8211011C, tambien con la absorcion nativa; D:\DBZ3HD\_pruebas\20261112-153422_smoke_f_i75_bu_tenyam_vuelta)
    // Ademas del modelo hay que restaurar su raiz de voces: sin ella el reenlace
    // nativo dejaba instancia+44 a cero (clip 000100A8, evidencia 14/11).
    for (const auto fn : {DBZ3_CALL_EU(sub_82100A10), DBZ3_CALL_EU(sub_82100B78)}) {
      PPCContext c = ctx;
      c.r3.u64 = x;
      c.r4.u64 = g_bu_forma[size_t(p)];
      fn(c, base);
    }
    g_bu_forma[size_t(p)] = g_bu_transp[size_t(p)] = 0;
    g_bu_vuelta[p] = VueltaBu::No;
    g_bu_hereda[size_t(p)] = nullptr;
    g_bu_lang[size_t(p)] = 0;
    dbz3::roster::ClearFormFiles(35);
  }
  NativaBaile(ctx, base, mgr);
  DuracionCuadro(base, mgr);   // KIT-07b
  for (int p = 0; p < 2; ++p) {
    const uint32_t x = mgr + 2096 + 8240 * uint32_t(p);
    const uint32_t id = REX_LOAD_U32(x + kId);
    const bool test = p == 0 && test_s >= 0 && fight >= uint32_t(test_s) * 60 && fight < uint32_t(test_s) * 60 + 600;
    hold[size_t(p)] = PkgHeld(base, mgr, x) ? hold[size_t(p)] + 1 : 0;
    const Receta* receta = RecetaDe(id);
    if (receta && hold[size_t(p)] == kHold)
      REXLOG_INFO("dbz3 fusion: lado {} mantiene P+K+G (id {}, ki {:.0f}, accion {})", p + 1, id, LoadF(base, x + kKi),
                  REX_LOAD_U16(x + kAct));
    // mientras se mantiene el juego lo tiene en otra accion (16): la fusion sale al soltar (hasta 1,5 s despues)
    if (hold[size_t(p)] >= kHold) armed[size_t(p)] = fight + 90;
    const bool want = test || (armed[size_t(p)] && fight <= armed[size_t(p)]);
    if (!receta || REX_LOAD_U16(x + kAct) > 2 || !want) continue;
    if (test && LoadF(base, x + kKi) < kCost) StoreF(base, x + kKi, kCost);
    const int ok = IdDeFusion(receta->ok);
    if (ok < 0 || !LlevaCapsula(base, x, ok) || LoadF(base, x + kKi) < kCost || !NoFormLeft(ctx, base, x)) {
      if (test && fight % 120 == 0)
        REXLOG_INFO("dbz3 fusion: prueba: no sale (id {}, capsula {}, ki {:.0f}, sin forma {})", ok, ok >= 0 && LlevaCapsula(base, x, ok), LoadF(base, x + kKi), NoFormLeft(ctx, base, x));
      continue;
    }
    int to = ok;
    if (const int mal = receta->fallo ? IdDeFusion(receta->fallo) : -1; mal >= 0) {
      static uint32_t azar = uint32_t(fight * 2654435761u);
      azar = azar * 1664525u + 1013904223u + fight;
      if (test ? test_fallo : (azar >> 16) % 100 < kFallo) to = mal;
    }
    if (!dbz3::tag::Fuse(ctx, base, p, to)) {
      if (test && fight % 120 == 0) REXLOG_INFO("dbz3 fusion: prueba: el relevo no acepta");
      continue;
    }
    StoreF(base, x + kKi, LoadF(base, x + kKi) - kCost);
    hold[size_t(p)] = armed[size_t(p)] = 0;
    REXLOG_INFO("dbz3 fusion: lado {}: id {} -> {} (id {}{}), ki que queda {:.0f}{}", p + 1, id, receta->ok, to, to == ok ? "" : ", sale mal",
                LoadF(base, x + kKi), test ? " (prueba)" : "");
  }
}

// Medido en B2 (PCSX2, FUN_001ef5b0, tablas ELF 0x393B38/0x393B40): al conectar la definitiva se sortea con pesos a quien absorbe y
// los del rival NO entran (contra Cell nunca Bu con Cell). Aqui el sorteo de B2 sobre lo que B3 no tiene; el resto de pesos (Gotenks 10,
// Gohan 10, y Piccolo, que B2 no tiene, otros 10) deja el sorteo nativo. ponytail: el peso de Piccolo no sale de ningun juego (kPesoNativo).
// La orden de guion 0x17 (sub_82100C10) solo se da con el golpe conectado.
void BuAlConectar(PPCContext& ctx, uint8_t* base, uint32_t x, uint32_t forma) {
  if (dbz3::net::Session::Get().link() != dbz3::net::Link::kIdle) return;   // el sorteo usa el reloj de cada PC: online, lo nativo
  const uint32_t mgr = REX_LOAD_U32(kMgr);
  if (!mgr || x < mgr + 2096 || REX_LOAD_U32(x + kId) != 35 || forma < 1 || forma > 3) return;
  const uint32_t p = (x - (mgr + 2096)) / 8240;
  if (p > 1) return;
  if (g_bu_sorteado[p]) {
    if (std::getenv("DBZ3_TEST_BU_DIAG"))
      REXLOG_INFO("dbz3 bu75: segunda absorcion nativa lado {} forma {}", p + 1, forma);
    return;
  }
  g_bu_sorteado[p] = true;
  const uint32_t rival = REX_LOAD_U32(mgr + 2096 + 8240 * (1 - p) + kId);
  const auto& extras = BuAdicionales();
  const bool modoB2 = REXCVAR_GET(dbz3_b2_absorcion);
  const uint32_t lr = REX_LOAD_U32(mgr + 2096 + 8240 * (1 - p) + 7412);
  bool potara = false;
  for (uint32_t k = 0, n = rival == 0 && lr ? std::min<uint32_t>(REX_LOAD_U16(lr + 52), 7) : 0; k < n; ++k)
    potara |= REX_LOAD_U16(lr + 54 + 2 * k) == 187;
  const auto apta = [&](const BuExtra& e) {
    if (dbz3::g_guest_eu && e.ficha.tablero < 0) return false;   // las nuevas fichas se montan en US
    const auto& a = e.ficha;
    if (int(rival) == a.victima || int(rival) == a.victima2 ||
        std::find(a.excl.begin(), a.excl.end(), int(rival)) != a.excl.end()) return false;
    if (modoB2 && ((potara && std::find(a.excl.begin(), a.excl.end(), 72) != a.excl.end()) ||
                   (a.victima2 != a.victima && int(rival) == IdDe("YAMHAN")))) return false;
    const auto cam = GuionDe(base, a);
    if (!cam || cam == 0xFFFFFFFFu) return false;
    return a.oc.modelo && a.oc.boca && a.oc.anm[forma] && REX_LOAD_U32(x + 7416);
  };
  static const int forzado = std::getenv("DBZ3_TEST_BU_ABS") ? std::atoi(std::getenv("DBZ3_TEST_BU_ABS")) : -1;
  static uint32_t semilla = uint32_t(mgr ^ REX_LOAD_U32(0x8245EFC0u));
  // B2 descuenta hasta <= 0. Mantener el orden de su ruleta antes de
  // ampliar el intervalo con las fichas que no pertenecen al tablero.
  struct Opcion { int peso, prueba, nativa; const BuExtra* mod; };
  std::vector<Opcion> opciones;
  const auto nativa = [&](int k, int tecla) {
    for (const int v : b2::kExcl[k]) if (v >= 0 && v == int(rival)) return;
    opciones.push_back({b2::kPesos[k], tecla, k, nullptr});
  };
  if (modoB2) { nativa(0, 4); nativa(1, 5); }
  for (const auto& x : extras)
    if (x.ficha.tablero >= 0 && apta(x)) opciones.push_back({x.ficha.peso, x.ficha.prueba, -1, &x});
  if (modoB2) nativa(6, 6);
  else opciones.push_back({kPesoNativo, -1, -1, nullptr});
  int anterior = 0, total = 0;
  for (const auto& o : opciones) anterior += o.peso;
  for (const auto& x : extras)
    if (x.ficha.tablero < 0 && apta(x)) opciones.push_back({x.ficha.peso, x.ficha.prueba, -1, &x});
  for (const auto& o : opciones) total += o.peso;
  if (!total) return;
  semilla = semilla * 1664525u + 1013904223u + uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
  int r = int((semilla >> 16) % uint32_t(total));
  const bool inclusivo = modoB2 && r < anterior;
  const Opcion* sale = nullptr;
  for (const auto& o : opciones) {
    if (forzado >= 0 ? o.prueba == forzado : (inclusivo ? r <= o.peso : r < o.peso)) { sale = &o; break; }
    r -= o.peso;
  }
  if (!sale) return;
  if (sale->nativa >= 0) {
    const int e = sale->nativa;
    const uint32_t d = e == 0 ? 2 : e == 1 ? 3 : 1;   // formas nativas de Bu: 2 = Gotenks (modelo 78), 3 = Gohan (79), 1 = Piccolo (84)
    if (d != forma) {   // la forma que salio toma la de B2: modelo, boca, victima, fichero de la forma (escena y golpes) y barras de ki
      constexpr uint32_t kFid[] = {0, 84, 78, 79}, kVic[] = {0, 11, 64, 4}, kVicM[] = {0, 0, 2, 2};
      auto pon = [&](uint32_t dir, uint32_t v) {
        for (Puesto& q : g_puestos)
          if (!q.dir) {
            q = {dir, REX_LOAD_U32(dir)};
            REX_STORE_U32(dir, v);
            return;
          }
      };
      const uint32_t traje = REX_LOAD_U16(0x8245EFC0u + 16 + 80 * p + 18);
      if (const uint32_t f = FilaFid(base, kFid[d], 0, traje)) BuPon(base, kFid[forma], 0, traje, REX_LOAD_U32(f));
      BuPonBoca(base, kFid[forma], BocaDe(base, kFid[d], 0));
      if (const uint32_t f = FilaFid(base, kVic[d], kVicM[d], 0)) {
        const uint32_t c96 = 0x8234ABB8u + 96 * kVic[forma], filas = uint32_t(REX_LOAD_U8(c96 + 4)) * std::max<uint32_t>(1, REX_LOAD_U8(c96 + 5));
        for (uint32_t k = 0; k < filas; ++k) BuPon(base, kVic[forma], k, 0, REX_LOAD_U32(f));
        BuPonBoca(base, kVic[forma], BocaDe(base, kVic[d], kVicM[d]));
      }
      if (const uint32_t rec = REX_LOAD_U32(x + 7416)) {
        pon(rec + 4 * forma, REX_LOAD_U32(rec + 4 * d));
        const uint32_t ki = rec + 212 + 20 * forma + 8;
        pon(ki, (REX_LOAD_U32(ki) & 0xFF00FFFFu) | (REX_LOAD_U32(rec + 212 + 20 * d + 8) & 0x00FF0000u));
      }
      g_bu_transp[p] = d;
      g_bu_forma[p] = forma;
    }
    REXLOG_INFO("dbz3 fusion: B2: Bu (lado {}) absorbe {} con la forma nativa {} (sobre la {})", p + 1, e == 0 ? "GOTENKS" : e == 1 ? "GOHAN" : "PICCOLO", d, forma);
    return;
  }
  if (!sale->mod) return;   // sin ficha o sorteo original de B3
  const Absorcion& a = sale->mod->ficha;
  const int idBu = sale->mod->id;
  const uint32_t traje = REX_LOAD_U16(0x8245EFC0u + 16 + 80 * p + 18);
  // Filas de Bu en la tabla de formas (evid_tabla_b3): 1-3 = 84, 78, 79; 4-6, la victima = 11 m0, 64 m2, 4 m2
  constexpr uint32_t kFormaId[] = {0, 84, 78, 79}, kVictima[] = {0, 11, 64, 4}, kVictimaM[] = {0, 0, 2, 2};
  BuPon(base, kFormaId[forma], 0, traje, a.oc.modelo);
  BuPonBoca(base, kFormaId[forma], a.oc.boca);
  // la victima de la cinematica: la forma final de Freezer y Cell; Ten y Yamcha los dos
  const uint32_t fv = uint32_t(a.modelo_victima);
  if (const uint32_t d = FilaFid(base, uint32_t(a.victima), fv, 0)) {
    // todas las filas del ID de la victima: la m2 de la tabla depende del traje que elija el juego para esa forma
    const uint32_t c96 = 0x8234ABB8u + 96 * kVictima[forma], filas = uint32_t(REX_LOAD_U8(c96 + 4)) * std::max<uint32_t>(1, REX_LOAD_U8(c96 + 5));
    for (uint32_t k = 0; k < filas; ++k) BuPon(base, kVictima[forma], k, 0, REX_LOAD_U32(d));
    BuPonBoca(base, kVictima[forma], BocaDe(base, uint32_t(a.victima), fv));
    REXLOG_INFO("dbz3 fusion: victima: {} filas del id {} -> modelo {}", filas, kVictima[forma], REX_LOAD_U32(d));
  }
  if (a.victima2 != a.victima)
    if (const uint32_t d = FilaFid(base, uint32_t(a.victima2), 0, 0)) BuPon(base, 90, 2, 0, REX_LOAD_U32(d));
  // su escena de absorcion (animaciones de B2): el mod guarda una por forma nativa en sus filas 1-3 (+4 * forma del registro de 372 B)
  const uint32_t rec = REX_LOAD_U32(x + 7416);
  if (const uint32_t anm = rec ? a.oc.anm[forma] : 0) {
    for (Puesto& q : g_puestos)
      if (!q.dir) {
        q = {rec + 4 * forma, REX_LOAD_U32(rec + 4 * forma)};
        REX_STORE_U32(rec + 4 * forma, anm);
        break;
      }
    REXLOG_INFO("dbz3 fusion: escena de absorcion: forma {} -> fichero {}", forma, anm);
  }
  // sus golpes van en ese mismo fichero (BSK de la forma); arbol de golpes, guion y efectos de tecnica, los nativos del absorbido
  // Conservar la camara nativa de Bu durante el grito, tambien en las fichas del tablero.
  // barras de ki a las que tiende la forma: +9 de su entrada (char372 +212 + 20 * forma; ver roster_ext)
  if (rec) {
    const uint32_t d = rec + 212 + 20 * forma + 8;
    for (Puesto& q : g_puestos)
      if (!q.dir) {
        q = {d, REX_LOAD_U32(d)};
        REX_STORE_U32(d, (q.fid & 0xFF00FFFFu) | (uint32_t(a.ki) << 16));
        if (std::getenv("DBZ3_TEST_BU_DIAG")) REXLOG_INFO("dbz3 fusion: {} ki {} donante {}", a.nombre, REX_LOAD_U8(d + 1), a.victima);
        break;
      }
  }
  g_bu_hereda[p] = &a;
  g_bu_forma[p] = forma;
  {
    PPCContext c = ctx;
    c.r3.u64 = REX_LOAD_U32(kChar372 + 372 * uint32_t(a.victima) + 40) | 0x30000u;   // como sub_82109148: AFS 3 = lang_*
    c.r4.u64 = 0;
    c.r5.u64 = 1;
    DBZ3_CALL_EU(sub_82083968)(c, base);
    g_bu_lang[p] = c.r3.u32 != 0xFFFFFFFFu ? c.r3.u32 : 0;
    if (g_bu_lang[p]) {
      g_bu_mgr[p] = mgr;
      g_bu_epoca[p] = g_bu_combate;
    }
  }
  REXLOG_INFO("dbz3 fusion: Bu (lado {}) conecta contra el id {}: absorbe {} (id {}, sobre la forma {})", p + 1, rival, a.nombre, idBu, forma);
}

// PRUEBA: DBZ3_TEST_ULT=1 -> el lado 1 pulsa P+K+G+E cada segundo si esta libre (entra en modo hiper y lanza la definitiva),
// como manejarlo a mano sin depender de que la IA se decida; antes pone al rival a 30. =2: lo aleja (definitiva fallada).
// Registro del mando: como formas::PruebaMando.
void PruebaMando(uint8_t* base, uint32_t user) {
  // PRUEBA: DBZ3_TEST_ESP=1..5 -> el lado 1 pulsa cada 2 s direccion + E (9 las recorre; 1 E sola, 2 derecha, 3 izquierda, 4 arriba, 5 abajo):
  // la entrada real de una tecnica especial (como el boton de cancelacion de combate.cpp); ki lleno, rival a 30. Solo via pruebas.py.
  if (static const int esp0 = std::getenv("DBZ3_TEST_ESP") ? std::atoi(std::getenv("DBZ3_TEST_ESP")) : 0; esp0 > 0 && user == 0) {
    static uint32_t t = 0;
    const int esp = esp0 == 9 ? int((t / 120) % 5) + 1 : esp0;   // 9: recorre las cinco
    const uint32_t m = REX_LOAD_U32(kMgr);
    if (m && REX_LOAD_U16(m + 2096 + kAct) <= 2 && ++t % 120 == 0) {
      StoreF(base, m + 2096 + kKi, 7000.0f);
      const uint32_t pad = REX_LOAD_U16(m + 2096 + kPadSlot), r = kPadRec;
      for (uint32_t j = 0; j < 8; ++j)
        if (REX_LOAD_U8(m + (pad + 4382) * 8 + j) == 8) {
          const uint16_t eb = uint16_t(0x100u << j), dir = uint16_t(esp == 2 ? 0x20 : esp == 3 ? 0x80 : esp == 4 ? 0x10 : esp == 5 ? 0x40 : 0);
          REX_STORE_U16(r + 12, uint16_t(REX_LOAD_U16(r + 12) | eb));
          REX_STORE_U16(r + 14, uint16_t(REX_LOAD_U16(r + 14) | eb));
          REX_STORE_U32(r + 72 + 4 * j, 1);
          REX_STORE_U16(r + 108, uint16_t(REX_LOAD_U16(r + 108) | dir));
          REX_STORE_U16(r + 110, uint16_t(REX_LOAD_U16(r + 110) | dir));
          REX_STORE_U8(r + 26, uint8_t(esp == 2 ? 0x7F : esp == 3 ? 0x81 : 0));
          REXLOG_INFO("dbz3 fusion: prueba especial: direccion {:02X} + E (cod {:X})", dir, REX_LOAD_U32(m + 2096 + 2928));
          break;
        }
    }
  }
  // PRUEBA: DBZ3_TEST_FUSION_PULSOS=N -> durante la definitiva (accion 15: el baile con su minijuego) el lado 1 pulsa los cuatro botones de cara
  // (bits 0x1000..0x8000 del registro del mando) cada 12 cuadros (N=1) o uno solo rotando cada 12 cuadros (N=2). Solo via pruebas.py.
  if (static const int pul = std::getenv("DBZ3_TEST_FUSION_PULSOS") ? std::atoi(std::getenv("DBZ3_TEST_FUSION_PULSOS")) : 0; pul > 0 && user == 0) {
    static uint32_t f = 0;
    const uint32_t m = REX_LOAD_U32(kMgr);
    if (m && REX_LOAD_U16(m + 2096 + kAct) == 15) {
      ++f;
      const uint32_t r = kPadRec;
      const uint32_t per = pul >= 3 ? 6 : 12, mant = pul >= 3 ? 3 : 4;   // =3: un boton cada 6 cuadros (mas intentos por etapa del baile)
      uint16_t bits = f % per >= mant ? 0 : pul == 1 ? uint16_t(0xF000) : uint16_t(0x1000u << (f / per % 4));
      if (pul == 4) {   // =4: un boton por etapa (X Y A Y B) en los 10 cuadros antes de cada salto medido (121/201/316/361/413, contados desde la etapa 490)
        static const uint32_t fin[5] = {121, 201, 316, 361, 413};
        static const uint16_t btn[5] = {0x4000, 0x8000, 0x1000, 0x8000, 0x2000};
        static uint32_t f490 = 0;
        if (REX_LOAD_U32(m + 2096 + 2928) == 0x490 && !f490) f490 = f;
        bits = 0;
        for (uint32_t k = 0; f490 && k < 5; ++k)
          if (f - f490 + 1 >= fin[k] - 10 && f - f490 + 1 < fin[k]) bits = btn[k];
      }
      if (pul == 5) {   // =5: el boton que el baile espera ahora (vigia del guion: orden 0xD0 -> tarea +52 modo, +56 mascara P1 K2 G4 E8), por el mando
        static uint32_t abierta = 0, tarea0 = 0;
        bits = 0;
        const uint32_t s = REX_LOAD_U32(m + 35188), t = s ? REX_LOAD_U32(s + 6856) : 0;
        const uint32_t esp = t && REX_LOAD_U16(s + 6864) == 1 && !REX_LOAD_U16(s + 6862) && !REX_LOAD_U32(t + 52) ? REX_LOAD_U32(t + 56) : 0;
        if (esp != 1 && esp != 2 && esp != 4 && esp != 8) {
          abierta = 0;
        } else {
          if (!abierta || t != tarea0) abierta = f, tarea0 = t;
          if (const uint32_t dt = f - abierta; dt >= 6 && (dt - 6) % 12 < 3) {
            const uint32_t pad = REX_LOAD_U16(m + 2096 + kPadSlot);
            for (uint32_t j = 0; j < 8 && pad < 4 && !bits; ++j)
              if (REX_LOAD_U8(m + (pad + 4382) * 8 + j) == esp) bits = uint16_t(0x100u << j);
            if ((dt - 6) % 12 == 0) REXLOG_INFO("dbz3 fusion: prueba: el baile espera {} -> boton {:04X} (cuadro {})", esp, bits, f);
          }
        }
        static uint16_t res = 0;
        if (const uint16_t v = REX_LOAD_U16(m + 35214); v != res) REXLOG_INFO("dbz3 fusion: prueba: resultado del baile {} (cuadro {})", res = v, f);
      }
      static uint32_t cod_ant = 0;
      if (const uint32_t cod = REX_LOAD_U32(m + 2096 + 2928); cod != cod_ant) {   // etapa del baile: que boton se pulsaba al avanzar
        REXLOG_INFO("dbz3 fusion: prueba: etapa {:X} -> {:X} (cuadro {}, boton {:04X})", cod_ant, cod, f, uint32_t(0x1000u << ((f > 0 ? f - 1 : 0) / per % 4)));
        cod_ant = cod;
      }
      if (bits) {
        REX_STORE_U16(r + 12, uint16_t(REX_LOAD_U16(r + 12) | bits));
        REX_STORE_U16(r + 14, uint16_t(REX_LOAD_U16(r + 14) | bits));
        for (uint32_t j = 4; j < 8; ++j)
          if (bits >> (8 + j) & 1) REX_STORE_U32(r + 72 + 4 * j, 1);
        if (f % 12 == 0 && pul < 3) REXLOG_INFO("dbz3 fusion: prueba: pulso {:04X} (cuadro {}, cod {:X})", bits, f, REX_LOAD_U32(m + 2096 + 2928));
      }
    } else {
      f = 0;
    }
  }
  // PRUEBA: DBZ3_TEST_FUSION_DIAG=1 -> cada 0,5 s estado del lado 1: forma, accion, codigo y por cada forma su modelo y nodo de tecnicas
  if (static const bool diag = std::getenv("DBZ3_TEST_FUSION_DIAG") != nullptr; diag && user == 0) {
    static uint32_t n = 0, c259 = 0;
    const uint32_t m = REX_LOAD_U32(kMgr), x = m + 2096;
    if (m && REX_LOAD_U16(x + kAct) == 15 && REX_LOAD_U32(x + 2928) == 0x259 && ++c259 == 30) {   // volcado de la ficha del luchador (8240 B) 30 cuadros tras empezar 0x259
      std::ofstream(std::string(std::getenv("DBZ3_TEST_FUSION_DIAG")) + ".bin", std::ios::binary).write(reinterpret_cast<const char*>(base + x), 8240);
    }
    if (m && ++n % 30 == 0) {
      std::string s;
      for (uint32_t f = 0; f < 5; ++f) {
        const uint32_t mo = REX_LOAD_U32(x + 7608 + 4 * f), nodo = REX_LOAD_U32(x + 7672 + 28 * f + 20);
        s += fmt::format(" f{}: modelo {:08X} +36 {:X} nodo {:08X} +1 {:X};", f, mo, mo ? REX_LOAD_U32(mo + 36) : 0, nodo, nodo ? REX_LOAD_U8(nodo + 1) : 0);
      }
      REXLOG_INFO("dbz3 fusion: diag: forma {} accion {} cod {:X} baile {} X+6720 {}{}", REX_LOAD_U32(x + kForm), REX_LOAD_U16(x + kAct), REX_LOAD_U32(x + 2928), g_baile[0], REX_LOAD_U32(x + 6720), s);
    }
  }
  static const int on = std::getenv("DBZ3_TEST_ULT") ? std::atoi(std::getenv("DBZ3_TEST_ULT")) : 0;
  static uint32_t tick = 0;
  const uint32_t mgr = on > 0 && user == 0 ? REX_LOAD_U32(kMgr) : 0;
  if (ki::Traza() && mgr) {
    if (REX_LOAD_U32(mgr + 35128) != 4) return;
    // For the fusion rule test, never refill or throw another ultimate during/after the fusion.
    static bool fusion_probada = false;
    static uint32_t siguiente = 0;
    const uint32_t x = mgr + 2096;
    const bool fusionada = LoadF(base, x + 6720) > 0;
    fusion_probada |= fusionada;
    if (fusion_probada) {
      if (fusionada && std::getenv("DBZ3_TEST_FUSION_KI_ASCENSO") && REX_LOAD_U16(x + kAct) <= 2 &&
          REX_LOAD_U32(x + kForm) >= 3 && REX_LOAD_U32(x + kForm) < 5 && ++siguiente % 150 == 0) {
        const uint32_t pad = REX_LOAD_U16(x + kPadSlot);
        if (pad < 4) {
          uint16_t bits = 0;
          for (uint32_t j = 0; j < 8; ++j) {
            const uint8_t button = REX_LOAD_U8(mgr + (pad + 4382) * 8 + j);
            if (button != 1 && button != 2 && button != 4) continue;
            bits |= uint16_t(0x100u << j);
            REX_STORE_U32(kPadRec + 72 + 4 * j, 1);
          }
          REX_STORE_U16(kPadRec + 12, uint16_t(REX_LOAD_U16(kPadRec + 12) | bits));
          REX_STORE_U16(kPadRec + 14, uint16_t(REX_LOAD_U16(kPadRec + 14) | bits));
        }
      }
      return;
    }
  }
  if (!mgr || REX_LOAD_U16(mgr + 2096 + kAct) > 2 || ++tick % 60) return;
  if (on == 4 && (tick % 180 || REX_LOAD_U32(mgr + 2096 + kForm) != 0)) return;   // =4: P+K+G de verdad para la fusion, cada 3 s, sin definitiva
  if (on == 3 && (g_bu_forma[0] || REX_LOAD_U32(mgr + 2096 + kForm) != 0)) {
    // Un clon de Bu tiene ID propio: no participa en el sorteo g_bu_forma.
    // Comprobar la forma y su modelo real evita lanzar otra definitiva mientras
    // se captura la primera absorcion; no cambia el mando fuera de la prueba.
    static uint32_t observada = 0;
    const uint32_t forma = REX_LOAD_U32(mgr + 2096 + kForm);
    const uint32_t modelo = forma < 8 ? REX_LOAD_U32(mgr + 2096 + 7608 + 4 * forma) : 0;
    if (forma && modelo && observada != forma) {
      REXLOG_INFO("dbz3 fusion: prueba absorcion: lado 1 forma {} modelo {:08X}", forma, modelo);
      observada = forma;
    }
    return;
  }
  // PRUEBA (#75): DBZ3_TEST_BU_VUELTA=1 -> Bu absorbido se queda sin ki (como el jugador tras dos definitivas) hasta que el juego
  // lo devuelve a su forma; luego sigue pulsando: segunda absorcion en el mismo combate
  static const bool vuelta = std::getenv("DBZ3_TEST_BU_VUELTA") && std::atoi(std::getenv("DBZ3_TEST_BU_VUELTA")) == 1;
  if (vuelta && g_bu_forma[0] && REX_LOAD_U32(mgr + 2096 + kForm) == g_bu_forma[0]) {
    StoreF(base, mgr + 2096 + kKi, 0.0f);
    REXLOG_INFO("dbz3 fusion: prueba: Bu absorbido sin ki (forma {})", g_bu_forma[0]);
    return;
  }
  StoreF(base, mgr + 2096 + kKi, 7000.0f);
  {  // X+64: posicion (x, y, z): solo en el suelo; el alto no se toca
    const uint32_t a = mgr + 2096 + 64, b = mgr + 2096 + 8240 + 64;
    const float dx = LoadF(base, b) - LoadF(base, a), dz = LoadF(base, b + 8) - LoadF(base, a + 8);
    const float d = std::max(0.01f, std::sqrt(dx * dx + dz * dz)), quiere = std::getenv("DBZ3_TEST_ULT_DIST") ? float(std::atof(std::getenv("DBZ3_TEST_ULT_DIST"))) : on == 2 ? 120.0f : 30.0f;   // 30: la del principio; mas cerca, P+K+G+E toma el agarre de algunos
    StoreF(base, b, LoadF(base, a) + dx / d * quiere);
    StoreF(base, b + 8, LoadF(base, a + 8) + dz / d * quiere);
    REXLOG_INFO("dbz3 fusion: prueba: distancia al rival {:.1f} -> {:.1f}", d, quiere);
  }
  const uint32_t pad = REX_LOAD_U16(mgr + 2096 + kPadSlot), r = kPadRec + 184 * user;
  uint16_t bits = 0;
  for (const uint8_t want : {1, 2, 4, 8})
    for (uint32_t j = 0; j < 8 && (on != 4 || want != 8); ++j)
      if (REX_LOAD_U8(mgr + (pad + 4382) * 8 + j) == want) {
        bits |= uint16_t(0x100u << j);
        REX_STORE_U32(r + 72 + 4 * j, 1);
        break;
      }
  REX_STORE_U16(r + 12, uint16_t(REX_LOAD_U16(r + 12) | bits));
  REX_STORE_U16(r + 14, uint16_t(REX_LOAD_U16(r + 14) | bits));
  REXLOG_INFO("dbz3 fusion: prueba: forma {} siguiente {} ki {:.0f} baile {} tiempo {} {} vuelta {} fin {}", REX_LOAD_U32(mgr + 2096 + kForm), REX_LOAD_U32(mgr + 2096 + 2984), LoadF(base, mgr + 2096 + kKi), g_baile[0], REX_LOAD_U32(mgr + 2096 + 6720), REX_LOAD_U32(mgr + 2096 + 6724), REX_LOAD_U32(mgr + 2096 + 6728), REX_LOAD_U8(mgr + 2096 + 8207));
  REXLOG_INFO("dbz3 fusion: prueba: P+K+G+E (botones {:04X}, id {}, modo hiper {}, accion {}, cod {:X})", bits, REX_LOAD_U32(mgr + 2096 + kId), REX_LOAD_U8(mgr + 2096 + 8208), REX_LOAD_U16(mgr + 2096 + kAct), REX_LOAD_U32(mgr + 2096 + 2928));
}

// Cada capsula dice en que formas vale (#SKC +14, mascara por X+2980: la definitiva de Ten, solo la 0; la de Freezer, de la 3 a la 5). Las
// heredadas por Bu valen en la forma en que este; sin esto el juego las daba por no disponibles segun en cual cayera el sorteo.
bool BuFormaDeCapsula(uint8_t* base, uint32_t x, uint32_t cap, uint32_t& forma) {
  const uint32_t mgr = REX_LOAD_U32(kMgr);
  if (!mgr || x < mgr + 2096 || REX_LOAD_U32(x + kId) != 35) return false;
  const uint32_t p = (x - mgr - 2096) / 8240, skc = REX_LOAD_U32(dbz3::GA(0x8237560C));
  forma = REX_LOAD_U32(x + kForm);
  if (p <= 1 && g_bu_transp[p] && g_bu_forma[p] && forma == g_bu_forma[p]) {   // B2-P19: las capsulas de la forma puesta (2 o 3), no las de la que salio
    REX_STORE_U32(x + kForm, g_bu_transp[p]);
    return true;
  }
  if (p > 1 || !skc || cap >= dbz3::roster::CatalogueLimit() || !g_bu_forma[p] || forma != g_bu_forma[p]) return false;   // catalogo ampliado
  const uint8_t mascara = REX_LOAD_U8(skc + 40 * cap + 14);
  if (!mascara || (mascara >> forma & 1)) return false;
  uint32_t vale = 0;
  while (!(mascara >> vale & 1)) ++vale;
  REX_STORE_U32(x + kForm, vale);
  return true;
}

void AlPrepararCombate(uint8_t* base, uint32_t sel) { NativaAlPreparar(base, sel); }
void TrasPrepararCombate(uint8_t* base, uint32_t sel) {   // quien no es Goku empieza con sus golpes (la tabla nativa acaba de poner la forma 0)
  if (g_nativa_a > 0 && REX_LOAD_U16(sel + 16) == uint32_t(g_nativa_ficha)) {
    REX_STORE_U16(sel + 20, uint16_t(kFormaBaile));
    REX_STORE_U16(sel + 22, uint16_t(kFormaBaile));
  }
}

int IdBuAbsorbido(int c) {
  if (c >= 49)
    for (const auto& x : BuAdicionales()) if (x.ficha.tablero == c) return x.id;
  return -1;
}

}  // namespace dbz3::fusion

DBZ3_HOOK(sub_82100760, dbz3eu_sub_82100860) {   // r3 = X: ki al que tiende su forma (barras propias: dbz3_ki_barras*)
  const uint32_t x = ctx.r3.u32;
  orig(ctx, base);
  dbz3::fusion::barras::Base(ctx, base, x);
}

DBZ3_HOOK(sub_82115980, dbz3eu_sub_82115A80) {   // r3 = X, r4 = capsula: se puede usar ahora
  const uint32_t x = ctx.r3.u32;
  uint32_t forma = 0;
  const bool prestada = dbz3::fusion::BuFormaDeCapsula(base, x, ctx.r4.u32, forma);
  orig(ctx, base);
  if (prestada) REX_STORE_U32(x + dbz3::fusion::kForm, forma);
}

DBZ3_HOOK(sub_82100C10, dbz3eu_sub_82100D10) {   // EU: misma funcion (llama a 82100B10 y 82100C78), +0x100 como sus vecinas
  dbz3::fusion::BuAlConectar(ctx, base, ctx.r3.u32, ctx.r4.u32);
  orig(ctx, base);
}

// Cara del marcador: el juego dibuja la textura numero = forma de la hoja de caras de Bu. Con otra absorcion puesta sobre esa
// forma salia la cara de otro (Bu Gotenks con la de Piccolo). Los cuerpos de los mods no traen cara propia: la de Super Bu normal.
DBZ3_HOOK_EU(sub_820E9B90) {   // r3 = lado; tabla 0x823CD9C0 + 208, 96 B por lado
  const uint32_t p = ctx.r3.u32, mgr = REX_LOAD_U32(dbz3::fusion::kMgr);
  const uint32_t dir = dbz3::GA(0x823CD9C0) + 208u + 96u * p;
  const uint32_t cara = p < 2 && mgr ? REX_LOAD_U32(dir) : 0;
  const bool otra = cara && cara == dbz3::fusion::g_bu_forma[p] && REX_LOAD_U32(mgr + 2096 + 8240 * p + dbz3::fusion::kId) == 35;
  if (otra) REX_STORE_U32(dir, dbz3::fusion::g_bu_transp[p]);
  orig(ctx, base);
  if (otra) REX_STORE_U32(dir, cara);
}

// Tope de ki propio (dbz3_ki_barras*): el marcador del juego pinta siempre 7 huecos, porque en el original todos tienen 7.
// Aqui solo los que ese luchador puede llenar. sub_820E9588 (unica que llama) recorre los huecos en r30, con el lado en r24.
// Con el tope del juego (7000) no cambia nada.
DBZ3_HOOK(sub_820E7758, dbz3eu_sub_820E7848) {
  if (const uint32_t mgr = REX_LOAD_U32(dbz3::fusion::kMgr)) {
    const float tope = dbz3::fusion::LoadF(base, mgr + 2096 + 8240 * (ctx.r24.u32 & 1) + 6104);
    if (tope >= 1000.0f && 1000.0f * float(ctx.r30.s32) >= tope) return;
  }
  orig(ctx, base);
}

// La limpieza nativa decide entre nodo y datos procesados por X+7920.
// Devolver el prestamo ANTES evita que libere las voces prestadas como si fueran las de Bu.
// #75: el desmontaje del combate pasa por aqui con el gestor aun vivo; se devuelve el
// prestamo de ESE combate (epoca del desmontaje) y la epoca sube para el siguiente.
DBZ3_HOOK_EU(sub_821092C8) {
  const uint32_t x = ctx.r3.u32, mgr = REX_LOAD_U32(dbz3::fusion::kMgr);
  if (mgr) {
    if (mgr != dbz3::fusion::g_teardown_mgr) {   // primer luchador de este desmontaje
      dbz3::fusion::g_teardown_epoca = dbz3::fusion::g_bu_combate;
      ++dbz3::fusion::g_bu_combate;
      dbz3::fusion::g_teardown_mgr = mgr;
    }
    for (size_t p = 0; p < 2; ++p)
      if (x == mgr + 2096 + 8240 * uint32_t(p))
        dbz3::fusion::BuRestauraVoces(ctx, base, x, p, dbz3::fusion::g_teardown_epoca);
  }
  orig(ctx, base);
}

// #75: el reproductor de animaciones de un luchador (X+1616 / X+3280, avanza el cuadro en sub_820F98B0) lee el banco (clip >> 16)
// de la instancia del modelo (+1344, banco en +40+4*b) y su tabla +24. Tras la absorcion de Bu y la vuelta a su forma el banco 0
// quedaba nulo. La raiz de voces y su reenlace se restauran arriba; esta guarda
// conserva la proteccion para mods incompletos. La prueba #75 puede usar ambos
// reproductores originales con DBZ3_TEST_BU_REPRODUCTOR_ORIGINAL=1.
DBZ3_HOOK(sub_820F98B0, dbz3eu_sub_820F98C8) {
  if (static const bool original = std::getenv("DBZ3_TEST_BU_REPRODUCTOR_ORIGINAL") != nullptr; original) {
    orig(ctx, base);
    return;
  }
  static bool visto = false;
  if (!visto) { visto = true; REXLOG_INFO("dbz3 fusion: gancho del reproductor activo (primera llamada, EU {})", dbz3::g_guest_eu ? 1 : 0); }
  const uint32_t p = ctx.r3.u32, inst = REX_LOAD_U32(p + 1344);
  const int32_t clip = int32_t(REX_LOAD_U32(p + 1600));
  if (inst && clip >= 0 && !REX_LOAD_U32(inst + 40 + 4 * (uint32_t(clip) >> 16))) {
    static uint32_t ultimo = 0xFFFFFFFFu;
    if (ultimo != uint32_t(clip)) {
      ultimo = uint32_t(clip);
      REXLOG_WARN("dbz3 fusion: reproductor {:08X}: el clip {:08X} pide un banco sin cargar (instancia {:08X}, forma {}): se salta el avance",
                  p, uint32_t(clip), inst, int32_t(REX_LOAD_U32(p + 1364)));
      if (std::getenv("DBZ3_TEST_BU_DIAG")) {
        const uint32_t x = REX_LOAD_U32(p + 1384);
        REXLOG_INFO("dbz3 bu75: fallo x {:08X} id {} modelo {:08X} voz {:08X}/{:08X} instancia {:08X} palabras {:08X} {:08X} {:08X} {:08X}",
                    x, x ? REX_LOAD_U32(x + 7420) : 0, x ? REX_LOAD_U32(x + 2952) : 0,
                    x ? REX_LOAD_U32(x + 7920) : 0, x ? REX_LOAD_U32(x + 7924) : 0,
                    inst, REX_LOAD_U32(inst + 32), REX_LOAD_U32(inst + 36), REX_LOAD_U32(inst + 40), REX_LOAD_U32(inst + 44));
      }
    }
    return;
  }
  orig(ctx, base);
}

// Guarda comun de la pose (1/11, subFusion): un clip cuyo descriptor no tiene tabla de pistas (+12 = 0) mientras el modelo
// tiene huesos con pista asignada hacia el sampler del juego (sub_8208D518), que lee la direccion 0 y cierra todo (access violation).
// Pasa con cualquier forma cuyo banco de animaciones no trae el clip que pide el guion (un mod sin moveset en la forma de fallo
// de una fusion). Aqui se salta esa pose (el modelo se queda como estaba) y se avisa; las demas poses no se tocan.
// r3 = modelo, r4 = estado del clip (+0 almacen<<16|clip, +8 cuadro). Mapa hueso->pista: modelo+688+almacen*512 (lha por hueso).
DBZ3_HOOK(sub_8208DC60, dbz3eu_sub_8208DC28) {
  if (static const bool original = std::getenv("DBZ3_TEST_BU_REPRODUCTOR_ORIGINAL") != nullptr; original) {
    orig(ctx, base);
    return;
  }
  const uint32_t model = ctx.r3.u32, st = ctx.r4.u32;
  const uint32_t w = REX_LOAD_U32(st), banco = w >> 16;
  const uint32_t acm = REX_LOAD_U32(model + 4 * (banco + 282));
  const uint32_t datos = acm ? REX_LOAD_U32(acm + 20) : 0;
  const uint32_t desc = datos + ((w << 4) & 0xFFFF0);
  bool mala = !datos;
  uint32_t nb = 0, mapeados = 0;
  if (datos && !REX_LOAD_U32(desc + 12)) {
    const uint32_t sk = REX_LOAD_U32(model + 4);
    nb = sk ? std::min<uint32_t>(REX_LOAD_U32(sk + 16), 256) : 0;
    const uint32_t mapa = model + 688 + banco * 512;
    for (uint32_t k = 0; k < nb; ++k)
      if (int16_t(REX_LOAD_U16(mapa + 2 * k)) >= 0) ++mapeados;
    mala = mapeados > 0;
  }
  if (mala) {
    static std::atomic<int> avisos{0};
    if (avisos.fetch_add(1) < 6)
      REXLOG_INFO("dbz3 pose: clip {:X}:{:03X} sin pistas (modelo {:08X}, banco {:08X}, datos {:08X}, descriptor {:08X} [{:08X} {:08X} {:08X} {:08X}], huesos {} con pista {}): pose saltada",
                  banco, w & 0xFFFF, model, acm, datos, desc, datos ? REX_LOAD_U32(desc) : 0, datos ? REX_LOAD_U32(desc + 4) : 0,
                  datos ? REX_LOAD_U32(desc + 8) : 0, datos ? REX_LOAD_U32(desc + 12) : 0, nb, mapeados);
    return;
  }
  orig(ctx, base);
}
