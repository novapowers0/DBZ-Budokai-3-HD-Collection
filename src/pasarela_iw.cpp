// dbz3 - Misiones del Dragon de Infinite World (ronda 3, frentes F y P1): la tabla de misiones del ELF de la copia del
// jugador (rival, escenario, tiempo y condicion de cada mision) y la pantalla de Dragon Mission con los graficos del
// juego (mapa del mundo, insignias, ficha y resultado), leidos en marcha; nada del juego va en la version. Docs:
// docs/16_pasarela_modos/03_infinite_world.md §2.
#include "iw_gs_traductor.h"
#include "iw_iop.h"
#include "pasarela_iw.h"
#include "tableros_hd.h"
#include "generated/dbz3_init.h"
#include "anim_iw.h"
#include "guest_region.h"
#include "ingame/tutorial.h"
#include "iw_minijuegos.h"
#include "iw_mips.h"
#include "iw_mini_vuelo.h"
#include "iw_spx_capsulas.h"
#include "ps2_modelo.h"
#include "video_sfd.h"

#include <optional>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ui/immediate_drawer.h>
#include <rex/ui/imgui_drawer.h>

// S3 (IW-D01): la sexta dificultad (Z) de la ficha solo con el ajuste del resultado original. La define
// pasarela_misiones.cpp (misma unidad: dbz3.exe).
REXCVAR_DECLARE(bool, dbz3_iw_resultado_original);
REXCVAR_DECLARE(bool, dbz3_tablero_hd);
REXCVAR_DEFINE_BOOL(dbz3_iw_mapa_infinito, false, "DBZ3/IW",
                    "IW: cruzar los cuatro bordes en el mapa libre (mejora; requiere tablero HD y mapa original)");
REXCVAR_DEFINE_BOOL(dbz3_iw_reloj_vuelta_original, true, "DBZ3/IW",
                    "IW: reloj de vuelta en dos fases tras un combate ganado de Dragon Mission");
REXCVAR_DEFINE_BOOL(dbz3_iw_reloj_vuelta_suma_ee, true, "DBZ3/IW",
                    "IW: sumar como el EE en el reloj de vuelta en dos fases de Dragon Mission (experimental)");
REXCVAR_DEFINE_BOOL(dbz3_iw_mapa_globo_original, true, "DBZ3/IW",
                    "IW mapa: el globo de Bulma solo sale con Goku sobre una casilla y 60 cuadros despues, como el original (EU 0x2FE270, M+0x334); SELECT no lo quita");
REXCVAR_DEFINE_BOOL(dbz3_iw_mapa_frase_original, true, "DBZ3/IW",
                    "IW mapa: usar la fila de texto del globo que guarda el ELF (M+0x338) hasta que se cierre");
REXCVAR_DEFINE_BOOL(dbz3_iw_mapa_new_original, true, "DBZ3/IW",
                    "IW mapa: casillas de mision con su objeto #AMA 334/4 (el reposo trae el New! con su destello de 81 cuadros), "
                    "New! oculto en las superadas (EU 0x31B5A0) y sin estrella (el original no la pinta). Apagado: New!/estrella del port");
REXCVAR_DEFINE_BOOL(dbz3_iw_mapa_inicio_original, true, "DBZ3/IW",
                    "IW mapa: en partida nueva Goku empieza en la posicion por defecto del area, como el original (requiere dbz3_iw_mapa_original)");
REXCVAR_DEFINE_BOOL(dbz3_iw_mapa_intro_limite_original, true, "DBZ3/IW",
                    "IW mapa: la entrada espera al llegar justo a 1,0; false restaura el paso inmediato al scroll");
REXCVAR_DEFINE_BOOL(dbz3_iw_mapa_lienzo, true, "DBZ3/IW",
                    "IW mapa: conservar la camara y el HUD 4:3 al ampliar el fondo");
REXCVAR_DEFINE_BOOL(dbz3_iw_mapa_menu_verificado, false, "DBZ3/IW",
                    "IW mapa: rotulos del menu en el idioma elegido y guardado del registro en un bloque verificado");
REXCVAR_DEFINE_BOOL(dbz3_iw_mapa_bolas_posicion, true, "DBZ3/IW", "IW mapa: conservar el hueco de cada Bola ausente");
REXCVAR_DEFINE_BOOL(dbz3_iw_mapa_guia_ama, true, "DBZ3/IW", "IW mapa: globo y vehiculo en sus posiciones de reposo");
REXCVAR_DEFINE_BOOL(dbz3_iw_mapa_bandera_ama, true, "DBZ3/IW", "IW mapa: cinta y titulo de saga del atlas del mapa");
REXCVAR_DEFINE_BOOL(dbz3_iw_mapa_flechas_ama, true, "DBZ3/IW", "IW mapa: tamano y recorte originales de las flechas");
REXCVAR_DEFINE_BOOL(dbz3_iw_ficha_paneles, true, "DBZ3/IW", "IW combate: marco de opciones izquierdo y detalles a la derecha");
REXCVAR_DEFINE_BOOL(dbz3_iw_ficha_texto_unico, true, "DBZ3/IW", "IW combate: titulo solo en cabecera, regla solo si falta el objetivo");
REXCVAR_DEFINE_BOOL(dbz3_iw_ficha_paginas, true, "DBZ3/IW", "IW: paginas originales de DETAILS en entrenamiento, izquierda y derecha");
REXCVAR_DEFINE_BOOL(dbz3_iw_mapa_movimiento, true, "DBZ3/IW", "IW: pistas de entrada de cinta, guia, barra y Bolas del mapa");

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <fstream>
#include <map>
#include <mutex>
#include <stdexcept>
#include <random>
#include <sstream>
#include <unordered_map>
#include <toml++/toml.hpp>

#include "launcher/i18n.h"
#include "launcher/launcher_state.h"
#include "launcher/settings.h"

#include "iw_mini_reglas.h"
#include <rex/input/input_system.h>
#include <rex/runtime.h>
#include <atomic>
#define IWM_SOLO_DECL
#include "iw_mips_mapa.inl"   // tanda4 iw-mapa: el mapa con la logica original (solo declaraciones)
#undef IWM_SOLO_DECL

namespace dbz3::pasarela::misiones { bool Busy(); }
namespace dbz3::rpg { void Premio(int zeni); }

namespace dbz3::pasarela {
namespace ama = dbz3::anim::ama;
namespace {

constexpr int kMisiones = 96;    // Misiones del Dragon (despues, 105 de Fighter's Road)
constexpr int kRegistros = 201;
constexpr int kRegistro = 0x60;
// DS62: #AMA 334/2 (mapa, nubes y globo) y 334/4 (insignias de la historia) del DATA_USA del jugador. Se copian
// al cargar el mapa y los consume el motor ama::Pool; no se guardan en DragonMissionIW para no tocar el header.
std::vector<uint8_t> g_ama_mapa_datos;
std::vector<uint8_t> g_ama_historia_datos;

// ---- tanda4 iw-mapa: el mapa con la logica original del ELF (src/iw_mips_mapa.inl, ajuste dbz3_iw_mapa_original) ----
// Los datos crudos (#DMD de DATA_CMN 1093 y 1092, #SCD de capsulas 1127) los llena LeerDragonMission; el espejo del
// interprete es uno solo (el mapa activo). Nada de esto se toca con el ajuste apagado.
std::vector<uint8_t> g_dmd_raw, g_dmd_road_raw, g_scd_raw;
namespace MI = dbz3::iwmips::mapa;
struct MapaOrig {
  const void* dueno = nullptr;        // PantallaDM que tiene el espejo
  bool vivo = false;                  // el espejo esta construido para (dueno, road, saga)
  bool reiniciar = true;              // rehacer el espejo en el siguiente cuadro
  bool de_golpe = false;              // con el reinicio: todas las casillas a la vez (vuelta, cambio de saga, esfera)
  bool conservar = false;             // con el reinicio: Goku se queda donde esta
  bool apagado = false;               // el interprete fallo: el port hasta la proxima entrada al mapa
  bool road = false;
  int saga = -1;
  MI::Salida out;
  std::vector<int> fila_j;            // fila del #DMD -> indice en Cas()
  float acc = 0;                      // cuadros de 60 Hz pendientes
  bool libre_cuadro = false;          // Mapa() lo pone antes de DibujarFondo: este dibujo corre los mandos
  bool libre_ult = false;             // el ultimo paso fue de mapa libre
  bool sobre = false;                 // Goku esta sobre una casilla elegible
  bool conf = false;                  // A sobre una casilla en este dibujo
  int conf_fila = -1;
  uint16_t pulsa_pend = 0;            // botones recien pulsados (PS2) aun sin consumir
  uint16_t mant = 0;                  // botones mantenidos (PS2)
  int lx = 0, ly = 0;
  bool cambio = false;                // L1/R1: el original empujo el cambio de saga
  bool cambio_iniciado = false;       // Mapa() ya arranco ese cambio (hasta FinCambioSaga)
  int cambio_dir = 0, cambio_area = -1, cambio_boton = 0;
  int regreso_manual = -1;             // origen de L1, solo para el primer paso libre tras el fundido
  float pos_defecto[2]{};
  float cara[2]{0, 1};                // hacia donde mira Goku (su ultimo paso)
  float fijo[2]{};                    // Goku fijado al cambiar de saga
  bool fijar = false;
} g_mo;
std::atomic<uint16_t> g_mo_mant{0};
std::atomic<int> g_mo_lx{0}, g_mo_ly{0};

uint16_t U16(const std::vector<uint8_t>& b, size_t o) { return uint16_t(b[o] | (b[o + 1] << 8)); }
uint32_t U32(const std::vector<uint8_t>& b, size_t o) { return U16(b, o) | (uint32_t(U16(b, o + 2)) << 16); }

// EU 0x00120478 DragonMissionMinigameFlightVisibleItems: el decompilado le puso un nombre ajeno; su cuerpo es el
// formateador de texto del juego (buffer, limite, formato en .rodata y hasta 8 valores; llama a
// ProbablyRelatedToStagesInfinity EU 0x122A90, un printf sobre las VU, y escribe el 0 final). Devuelve la longitud
// como el original. En el port hace lo mismo con vsnprintf; lo usan los mismos textos que el original escribe por
// esta via (contador del mapa y TIME del resultado).
int FormatearTextoIW(char* dst, size_t n, const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  const int largo = std::vsnprintf(dst, n, fmt, ap);
  va_end(ap);
  return largo;
}

// EU 0x2ACA10 GeneralCapsuleProperties: Capsules_SCDindexes, la tabla de 0x319 fichas de 16 B del bloque de datos del
// ELF (no esta en el AFS). Sin direccion fija: las 127 primeras filas llevan en +0x02 el ID de activacion 1..127 (USA
// SLUS_218.42 0x373BC0; PAL SLES_553.47 0x3743C0). DS135: +0x00 = ID de CAPSULA (rango del catalogo, 1..1141) y
// +0x02 = ID de ACTIVACION / indice SCD; la prueba es DragonMissionCapsulesCapsuleActivation/SkillMenuCapsuleSelection
// (EU 0x2AC9C0), que busca `param_1 == +0x02` y devuelve `+0x00`: con el campo 512 del registro de la mision devuelve
// 1 = Kamehameha (Goku), que es lo que equipa la mision 11. El byte +0x05 = nivel (1..3) que lee StoryModeLockedCapsules
// (EU 0x2ABEC0). Se usa para comprobar que las capsulas de las 96 misiones existen en el catalogo.
struct CapsulaSCD {
  int activacion = 0;   // +0x02: indice SCD/activacion (el que guarda el registro de mision)
  int id = 0;           // +0x00: ID de capsula del catalogo de IW
  int nivel = 0;        // byte +0x05
};
std::vector<CapsulaSCD> g_caps_iw;

// Catálogo distinto de Capsules_SCDindexes: DATA_CMN 1127, #SCD. Lo carga
// READ_GameFolders (EU 0x2ADE30) y Capsule_LoadAndInitData (EU 0x2AB8E0).
struct PropiedadCapsulaIW {
  int id = 0, tipo = 0, excluida = 0, propietario = -1, sustituta = -1;
  std::array<int, 3> requisitos{};
  uint8_t inicial = 0;
  int precio = 0;
};
std::vector<PropiedadCapsulaIW> g_catalogo_iw;
std::vector<int> g_deseos_iw;   // CMN967: 127 u32, imagen correspondiente en DATA_USA/ENG62
std::map<int, int> g_estado_iw;
// Conservación del formato provisional antiguo. El DM original NO recupera
// perfiles por misión: estos registros se preservan, pero no se aplican.
std::map<int, std::array<int, 8>> g_equipos_iw;
std::array<int, 8> g_tipos_ranura_iw = {2, 3, 3, 1, 0, 0, 0, 0};
std::array<std::array<int, 57>, 2> g_verdes_iw{};
ama::Obra g_skill_obra;
std::map<int, std::vector<ama::Entrada>> g_skill_reposo;
ama::Obra g_ficha_obra;
std::map<int, std::vector<ama::Entrada>> g_ficha_reposo;
std::array<int, 9> g_skill_filas = {149, 179, 207, 236, 267, 295, 323, 352, 383};
std::array<float, 4> g_skill_rect_nombre = {-137, -14, 137, 14};
// EU 0x1B3D50: bits 08/10/20 heredan la muestra del nodo AUN SIN claves FX.
// El lector compartido solo marca tiene_fx si hay claves; se normaliza la obra
// de esta pantalla sin modificar anim_iw.* (propiedad de otro frente).
void ActivarFxHeredadosIW(ama::Obra& obra) {
  for (auto& s : obra.Segs())
    if (s.efectos_crudo && (s.fx.flags & 0x38)) s.tiene_fx = true;
}
bool g_habilidades_validas = true;
std::string g_error_habilidades;
struct EquipoCombateIW {
  bool armado = false;
  int cantidad = 0;
  std::array<uint16_t, 7> capsulas{};
};
std::mutex g_equipo_combate_mu;
EquipoCombateIW g_equipo_combate;
// IW-F14: premio del equipo REALMENTE lanzado (la capsula de Zeni no pasa a B3; sobrevive al lector del combate, que
// vacia g_equipo_combate, hasta el siguiente lanzamiento). zeni = +5 de la capsula de Zeni equipada (0 = ninguna).
struct PremioEquipoIW { int mision = 0, zeni = 0; };
PremioEquipoIW g_premio_equipo;
int ActivacionFijaIW(int activacion, size_t posicion);
int ZeniCapsulaIW(int id);   // +5 de una capsula de la familia de Zeni (SCD 0x58: IDs 767..771); 0 si no lo es

void CancelarEquipoIW() {
  std::lock_guard<std::mutex> lock(g_equipo_combate_mu);
  g_equipo_combate = {};
}

// Mismas equivalencias de efecto documentadas en pasarela_misiones.cpp
// (CapsulaIWAB3). Una cápsula sin port NO se reemplaza por una aproximación.
int EquivalenteCapsulaIW(int id) {
  static constexpr std::pair<int, int> tabla[] = {
    {1,6},{13,6},{34,20},{43,26},{61,33},{106,54},{133,66},{232,117},{415,28},{418,28},
    {7,12},{25,17},{64,34},{67,38},{70,40},{85,42},{100,51},{103,52},{112,55},{115,59},
    {121,60},{136,67},{145,74},{148,75},{202,103},{208,105},{211,106},{220,109},{244,118},
    {247,120},{250,121},{292,137},{295,138},{376,10},{397,10},{430,43},{445,43},{451,49},
    {466,62},{469,61},{475,68},{481,76},{508,104},{511,107},{526,122},{550,400},{885,254},
    {384,175},{387,187},{426,150},{529,123},{559,146},{857,407},
    // CIERRE34 lote E: capsulas de IW que faltaban (APOYO34/B equivalencias.tsv); 808 y 811 (Vegeta y Vegeta GT) van a
    // la unica "Super Saiyan (Vegeta)" de B3.
    {16,64},{28,17},{124,63},{151,74},{154,75},{205,103},{394,28},{793,1},{794,2},{795,3},{796,4},{800,5},{801,16},
    {802,18},{803,19},{805,24},{806,25},{808,35},{809,36},{811,35},{813,45},{817,57},{818,58},{825,115},{97,49},
    {130,64}};
  for (const auto& [iw, b3] : tabla) if (iw == id) return b3;
  return 0;
}

struct CargaEquipoIW {
  EquipoCombateIW equipo;
  PremioEquipoIW premio;
  std::array<int, 8> omitidas{};
};

CargaEquipoIW ResolverEquipoIW(const MisionTablaIW& m, const std::array<int, 8>& equipo) {
  CargaEquipoIW carga;
  auto& q = carga.equipo;
  auto& premio = carga.premio;
  premio.mision = m.numero;
  for (size_t k = 0; k < equipo.size(); ++k) {
    int id = equipo[k];
    if (m.habilidades[k] >= 0) {
      id = 0;
      const int activacion = ActivacionFijaIW(m.habilidades[k], k);
      if (activacion > 0) {
        for (const auto& c : g_caps_iw) {
          if (c.activacion != activacion) continue;
          id = c.id;
          break;
        }
        if (!id) {
          // Un valor negativo identifica una activación fija sin cápsula en el catálogo.
          carga.omitidas[k] = -activacion;
          continue;
        }
      }
    }
    if (!id) continue;
    // Las cápsulas de Zeni actúan solo sobre el premio y no ocupan hueco de combate.
    if (const int z = ZeniCapsulaIW(id)) {
      if (!premio.zeni) premio.zeni = z;
      continue;
    }
    const int b3 = EquivalenteCapsulaIW(id);
    if (!b3 || q.cantidad == std::size(q.capsulas)) {
      carga.omitidas[k] = id;
      continue;
    }
    q.capsulas[size_t(q.cantidad++)] = uint16_t(b3);
  }
  return carga;
}

void PrepararEquipoIW(const MisionTablaIW& m, const std::array<int, 8>* equipo) {
  CargaEquipoIW carga;
  if (g_habilidades_validas && equipo) {
    carga = ResolverEquipoIW(m, *equipo);
    carga.equipo.armado = true;
    for (size_t k = 0; k < carga.omitidas.size(); ++k)
      if (carga.omitidas[k])
        REXLOG_WARN("dbz3 iw capsulas: mision {}, hueco {} sin efecto (id {}; negativo: activacion fija)",
                    m.numero, k + 1, carga.omitidas[k]);
    if (carga.premio.zeni)
      REXLOG_INFO("dbz3 iw capsulas: mision {}: capsula de Zeni nivel {} en el equipo lanzado", m.numero, carga.premio.zeni);
  }
  std::lock_guard<std::mutex> lock(g_equipo_combate_mu);
  g_equipo_combate = carga.equipo;
  g_premio_equipo = carga.premio;
}

std::filesystem::path RutaHabilidadesIW() {
  return dbz3::settings::UserDataRoot() / "pasarela" / "iw_habilidades.toml";
}

static std::string ClaveCompraIW(int id) { return "iw_compra_" + std::to_string(id); }

void CargarHabilidadesIW(const std::vector<uint8_t>& scd) {
  g_catalogo_iw.clear();
  g_estado_iw.clear();
  g_equipos_iw.clear();
  g_habilidades_validas = true;
  g_error_habilidades.clear();
  if (scd.size() < 0x20 || std::memcmp(scd.data(), "#SCD", 4)) return;
  const size_t n = U32(scd, 4), registros = U32(scd, 0x18);
  if (n > 0x580 || 0x20 + n * 2 > scd.size() || registros > scd.size() || n * 16 > scd.size() - registros) return;
  for (size_t i = 0; i < n; ++i) {
    const size_t p = registros + i * 16;
    PropiedadCapsulaIW c;
    c.id = U16(scd, 0x20 + i * 2);
    c.tipo = scd[p]; c.excluida = scd[p + 1]; c.inicial = scd[p + 3];
    c.propietario = int16_t(U16(scd, p + 4));
    for (int k = 0; k < 3; ++k) c.requisitos[size_t(k)] = int16_t(U16(scd, p + 6 + size_t(k) * 2));
    c.sustituta = int16_t(U16(scd, p + 12));
    c.precio = U16(scd, p + 14) * 100;
    g_catalogo_iw.push_back(c);
    g_estado_iw[c.id] = c.inicial;
  }
  const auto ruta = RutaHabilidadesIW();
  std::error_code ec;
  if (std::filesystem::exists(ruta, ec)) {
    try {
      const auto tabla = toml::parse_file(ruta.string());
      if (tabla["version"].value<int>() != 1) throw std::runtime_error("version de habilidades desconocida");
      if (const auto* estados = tabla["estado"].as_table())
        for (const auto& [clave, nodo] : *estados) {
          const int id = std::stoi(std::string(clave.str()));
          const auto valor = nodo.value<int>();
          if (!g_estado_iw.count(id) || !valor || *valor < 0 || *valor > 255) throw std::runtime_error("estado de capsula invalido");
          g_estado_iw[id] = *valor;
        }
      if (const auto* equipos = tabla["equipo"].as_table())
        for (const auto& [clave, nodo] : *equipos) {
          const int mision = std::stoi(std::string(clave.str()));
          const auto* valores = nodo.as_array();
          if (mision < 1 || mision > kRegistros || !valores || valores->size() != 8) throw std::runtime_error("equipo invalido");
          std::array<int, 8> equipo{};
          for (size_t k = 0; k < 8; ++k) {
            const auto valor = (*valores)[k].value<int>();
            if (!valor || *valor < 0 || (*valor && !g_estado_iw.count(*valor))) throw std::runtime_error("capsula de equipo invalida");
            equipo[k] = *valor;
          }
          g_equipos_iw[mision] = equipo;
        }
    } catch (const std::exception& e) {
      g_habilidades_validas = false;
      g_error_habilidades = e.what();
      g_equipos_iw.clear();
      for (const auto& c : g_catalogo_iw) g_estado_iw[c.id] = c.inicial;
      REXLOG_WARN("dbz3 iw habilidades: no se modifica {}: {}", ruta.string(), e.what());
    }
  }
  // La compra guarda la posesión y el débito juntos en progreso.toml. Se superpone al
  // inventario anterior sin cambiar su esquema ni exigir dos escrituras coordinadas.
  try {
    const auto progreso = toml::parse_file((ruta.parent_path() / "progreso.toml").string());
    for (const auto& c : g_catalogo_iw)
      if (c.id > 0 && c.id < 2000 && c.precio && progreso[ClaveCompraIW(c.id)].value_or(0) == 1)
        g_estado_iw[c.id] |= 0xE0;
  } catch (const toml::parse_error&) {
    // Perfil nuevo o progreso ilegible. La ruta de guardado común conserva el fichero ilegible.
  }
  REXLOG_INFO("dbz3 iw habilidades: #SCD {} fichas, {} poseidas; {} perfiles antiguos conservados; lectura {}",
              g_catalogo_iw.size(), std::count_if(g_estado_iw.begin(), g_estado_iw.end(),
              [](const auto& c) { return (c.second & 0xE0) == 0xE0; }), g_equipos_iw.size(), g_habilidades_validas);
}

int EstadoCapsulaIW(int id) {
  const auto it = g_estado_iw.find(id);
  return it == g_estado_iw.end() ? 0 : it->second;
}

// EU 0x2ABEC0 + 0x2AC810/0x2AC8D0: la cápsula fija conserva su nivel
// exigido o usa la variante superior POSEÍDA de la misma familia. La cuarta
// posición evita expresamente esta sustitución en DragonMissionSkillEditScreen.
int ActivacionFijaIW(int activacion, size_t posicion) {
  if (activacion <= 0 || posicion == 3) return activacion;
  size_t p = 0;
  while (p < g_caps_iw.size() && g_caps_iw[p].activacion != activacion) ++p;
  if (p == g_caps_iw.size()) return activacion;
  size_t primero = p, ultimo = p;
  if (g_caps_iw[p].nivel > 1)
    while (primero > 0 && g_caps_iw[primero].nivel != 1) --primero;
  while (ultimo + 1 < g_caps_iw.size() && g_caps_iw[ultimo + 1].nivel != 1) ++ultimo;
  for (int nivel = g_caps_iw[ultimo].nivel; nivel > g_caps_iw[primero].nivel; --nivel) {
    const int candidato = g_caps_iw[primero].activacion + nivel - 1;
    if (candidato == activacion) return activacion;
    for (const auto& c : g_caps_iw)
      if (c.activacion == candidato && (EstadoCapsulaIW(c.id) & 0xE0) == 0xE0) return candidato;
  }
  return activacion;
}

void ActualizarInventarioIW() {
  // Solo los resultados acreditan haber completado una misión. iw_hecho puede
  // ser el máximo abierto y los iw_cap_* antiguos eran EQUIPO, no posesión.
  for (int n = 1; n <= kMisiones; ++n)
    if (LeerProgreso("iw_rango_" + std::to_string(n), 0) > 0 && g_estado_iw.count(0x7E1 + n))
      g_estado_iw[0x7E1 + n] |= 0xE0;
  // rango_iw_mini_* (sin el prefijo iw_rango) solo mejora al SUPERAR el
  // minijuego. iw_rango_mini_* también existe tras una derrota: no sirve aquí.
  for (int clave = 0x7D0; clave <= 0x7E1; ++clave)
    if (LeerProgreso("rango_iw_mini_" + std::to_string(clave), 0) > 0 && g_estado_iw.count(clave))
      g_estado_iw[clave] |= 0xE0;
  // EU 0x2AB590: tipo 6 = cualquiera; el resto todos, y al menos uno válido.
  for (const auto& c : g_catalogo_iw) {
    if (EstadoCapsulaIW(c.id)) continue;
    int total = 0, hechos = 0;
    for (const int id : c.requisitos) if (id >= 0) {
      ++total;
      if ((EstadoCapsulaIW(id) & 0xF0) == 0xE0) ++hechos;
    }
    if (c.tipo == 6 ? hechos != 0 : total != 0 && hechos == total) g_estado_iw[c.id] = 0x80;
  }
}

constexpr int kCapsulaRoadIW = 0x4EA;
constexpr int kCapsulaMuyDificilIW = 0x4EB;
constexpr int kCapsulaZIW = 0x4EC;

bool PoseeMarcaIW(int id) {
  return g_habilidades_validas && (EstadoCapsulaIW(id) & 0xE0) == 0xE0;
}

bool GuardarHabilidadesIW() {
  if (!g_habilidades_validas || g_catalogo_iw.empty()) return false;
  toml::table estados, equipos;
  for (const auto& [id, estado] : g_estado_iw) estados.insert(std::to_string(id), estado);
  for (const auto& [mision, equipo] : g_equipos_iw) {
    toml::array a;
    for (const int id : equipo) a.push_back(id);
    equipos.insert(std::to_string(mision), std::move(a));
  }
  toml::table tabla;
  tabla.insert("version", 1);
  tabla.insert("estado", std::move(estados));
  tabla.insert("equipo", std::move(equipos));
  const auto ruta = RutaHabilidadesIW();
  const auto sello = std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
  const auto temporal = ruta.string() + ".nuevo." + sello;
  std::error_code ec;
  std::filesystem::create_directories(ruta.parent_path(), ec);
  if (ec) return false;
  {
    std::ofstream f(temporal, std::ios::binary);
    f << tabla;
    f.flush();
    if (!f) return false;
  }
  try { (void)toml::parse_file(temporal); }
  catch (const toml::parse_error&) { return false; }
  // No se borra ni se sobrescribe la revisión anterior; tampoco progreso.toml.
  const bool anterior = std::filesystem::exists(ruta, ec);
  const auto respaldo = ruta.string() + ".anterior." + sello;
  if (anterior) {
    std::filesystem::rename(ruta, respaldo, ec);
    if (ec) return false;
  }
  std::filesystem::rename(temporal, ruta, ec);
  if (ec) {
    if (anterior) { std::error_code restaurar; std::filesystem::rename(respaldo, ruta, restaurar); }
    return false;
  }
  REXLOG_INFO("dbz3 iw habilidades: inventario guardado {} ({} perfiles antiguos conservados; anterior conservado {})", ruta.string(),
              g_equipos_iw.size(), anterior);
  return true;
}

std::vector<CapsulaSCD> LeerTablaCapsulasIW(const std::vector<uint8_t>& elf) {
  for (size_t p = 0; p + 16 * 127 <= elf.size(); p += 2) {
    if (U16(elf, p + 2) != 1 || U16(elf, p + 18) != 2 || U16(elf, p + 16 * 126 + 2) != 127) continue;
    bool ok = true;
    for (int i = 0; i < 127 && ok; ++i) ok = U16(elf, p + 16 * size_t(i) + 2) == uint16_t(i + 1);
    if (!ok) continue;
    std::vector<CapsulaSCD> out;
    out.reserve(0x319);
    for (int i = 0; i < 0x319 && p + 16 * size_t(i) + 8 <= elf.size(); ++i) {
      CapsulaSCD c;
      c.id = int(U16(elf, p + 16 * size_t(i)));
      c.activacion = int(U16(elf, p + 16 * size_t(i) + 2));
      c.nivel = int(elf[p + 16 * size_t(i) + 5]);
      out.push_back(c);
    }
    return out;
  }
  return {};
}

bool CapsulaEnTablaIW(int id) {
  if (id <= 0) return false;
  for (const CapsulaSCD& c : g_caps_iw)
    if (c.id == id) return true;
  return false;
}
// Textura (u16 de la primera clave) del objeto `objeto` de un #AMA: nodo +0x10 -> animacion, +8 -> pista 1 (la que
// usa w_Appear_FadeFlag_), +0x14 -> claves de 0x20 B, u16 +0 = textura. Es la misma lectura que ama2.py de R7. -1 si no.
int TexturaObjetoAma(const std::vector<uint8_t>& ama, int objeto) {
  if (ama.size() < 0x20 || std::memcmp(ama.data(), "#AMA", 4) != 0 || objeto < 0) return -1;
  const uint32_t n = U32(ama, 0x10), t = U32(ama, 0x14);
  if (uint32_t(objeto) >= n || size_t(t) + 4 * size_t(objeto) + 4 > ama.size()) return -1;
  const uint32_t nodo = U32(ama, t + 4 * size_t(objeto));
  if (size_t(nodo) + 0x14 > ama.size()) return -1;
  const uint32_t anim = U32(ama, nodo + 0x10);
  if (size_t(anim) + 0x10 > ama.size()) return -1;
  const uint32_t pista = U32(ama, anim + 8);
  if (size_t(pista) + 0x18 > ama.size()) return -1;
  const uint32_t claves = U32(ama, pista + 0x14);
  if (!U16(ama, pista + 4) || size_t(claves) + 2 > ama.size()) return -1;
  return U16(ama, claves);
}

// Texturas directas de 32 bits del #AMT (psm=0, sin CLUT; en 334/5 son t71 y t94, arte de las casillas de evento
// tipo 4 0x8DA/0x8DC). El lector comun de #AMT solo acepta PSMT4/PSMT8 y las dejaba vacias; mismo layout RGBA de
// PSMCT32 y alfa 0..0x80 como en el resto del formato.
Imagen Textura32Amt(const std::vector<uint8_t>& amt, int j) {
  Imagen img;
  if (amt.size() < 0x18 || std::memcmp(amt.data(), "#AMT", 4) != 0) return img;
  const uint32_t n = U32(amt, 0x10), idx = U32(amt, 0x14);
  if (j < 0 || uint32_t(j) >= n || size_t(idx) + 4 * uint32_t(j) + 4 > amt.size()) return img;
  const uint32_t e = U32(amt, idx + 4 * uint32_t(j));
  if (!e || size_t(e) + 0x2C > amt.size()) return img;
  const uint32_t psm = U32(amt, e + 0x08), w = U16(amt, e + 0x10), h = U16(amt, e + 0x12);
  const uint32_t data = U32(amt, e + 0x14) + 0x20, dsize = U32(amt, e + 0x18);
  if (psm != 0 || !w || !h || w > 2048 || h > 2048 || dsize < w * h * 4 || size_t(data) + size_t(w) * h * 4 > amt.size())
    return img;
  img.w = int(w);
  img.h = int(h);
  img.rgba.resize(size_t(w) * h * 4);
  for (size_t i = 0; i < size_t(w) * h; ++i) {
    const uint8_t* c = &amt[data + 4 * i];
    img.rgba[4 * i + 0] = c[0];
    img.rgba[4 * i + 1] = c[1];
    img.rgba[4 * i + 2] = c[2];
    img.rgba[4 * i + 3] = uint8_t(std::min<int>(255, int(c[3]) * 2));
  }
  return img;
}

std::vector<uint8_t> Leer(std::ifstream& f, uint64_t off, uint32_t n) {
  std::vector<uint8_t> b(n);
  f.clear();
  f.seekg(std::streamoff(off));
  f.read(reinterpret_cast<char*>(b.data()), std::streamsize(n));
  b.resize(size_t(std::max<std::streamsize>(0, f.gcount())));
  return b;
}

}  // namespace

Imagen TexturaAtlasIW(const std::vector<uint8_t>& amt, int j) {
  Imagen img = TexturaAmt(amt, j);
  if (img) return img;
  return Textura32Amt(amt, j);
}

// ELF del juego (SLUS_*/SLES_* en la raiz): de la carpeta extraida o de la ISO (ISO 9660, directorio raiz).
std::vector<uint8_t> LeerElf(const std::filesystem::path& iw) {
  auto es_elf = [](std::string n) {
    for (auto& c : n) c = char(std::toupper(static_cast<unsigned char>(c)));
    return n.size() >= 11 && (n.rfind("SLUS_", 0) == 0 || n.rfind("SLES_", 0) == 0) && n[8] == '.';
  };
  std::error_code ec;
  if (std::filesystem::is_directory(iw, ec)) {
    for (const auto& e : std::filesystem::directory_iterator(iw, ec)) {
      if (!es_elf(e.path().filename().string())) continue;
      std::ifstream f(e.path(), std::ios::binary);
      return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
    }
    return {};
  }
  std::ifstream f(iw, std::ios::binary);
  const std::vector<uint8_t> pvd = Leer(f, 16 * 2048, 2048);
  if (pvd.size() < 2048 || std::memcmp(pvd.data() + 1, "CD001", 5) != 0) return {};
  const std::vector<uint8_t> raiz = Leer(f, uint64_t(U32(pvd, 156 + 2)) * 2048, std::min<uint32_t>(U32(pvd, 156 + 10), 1 << 20));
  for (size_t o = 0; o + 33 < raiz.size();) {
    const uint8_t len = raiz[o];
    if (len == 0) {   // el resto del sector va vacio
      o = (o / 2048 + 1) * 2048;
      continue;
    }
    const uint8_t nl = raiz[o + 32];
    if (o + 33 + nl <= raiz.size() && es_elf(std::string(reinterpret_cast<const char*>(&raiz[o + 33]), nl)))
      return Leer(f, uint64_t(U32(raiz, o + 2)) * 2048, std::min<uint32_t>(U32(raiz, o + 10), 64 << 20));
    o += len;
  }
  return {};
}

namespace {
// Indice SCD -> capsula (EU 0x2AC9C0 DragonMissionCapsulesCapsuleActivation/SkillMenuCapsuleSelection, tabla
// Capsules_SCDindexes en EU 0x474340 / USA 0x473B40: 0x319 registros de 16 B, +0 = ID de capsula, +2 = indice SCD).
// Los 8 huecos de tecnica de cada luchador del registro de mision (+0x1E/+0x20/+0x22 y +0x2C..+0x34, y en el rival
// +0x44/+0x46/+0x48 y +0x52..+0x5A) guardan INDICES SCD, no IDs de capsula: la funcion del menu de Skills los pasa
// por esta tabla para obtener la capsula equipada (DragonMissionSkillEditScreen, EU 0x2FAD10). La firma (700, 1) con
// +4 = 256 y +6 = 1 es unica en los dos ELF (EU fichero 0x3743C0, USA 0x373BC0).
// +5 de cada registro = nivel de la familia (1..5). En la familia de la capsula de Zeni (SCD 0x58 = 88; EU
// GeneralCapsuleProperties 0x2ACA10) es el multiplicador de Zenie: 1..5 -> x1,1/x1,2/x1,3/x1,5/x2 (EU 0x2ABB80
// case 1..5). Se guarda por ID de capsula y el rango [lo,hi] de la familia (el primer equipo que caiga dentro).
std::unordered_map<int, int> g_prop_caps_iw;
int g_zeni_lo = -1, g_zeni_hi = -1;
int ZeniCapsulaIW(int id) {
  if (g_zeni_lo < 0 || id < g_zeni_lo || id > g_zeni_hi) return 0;
  const auto p = g_prop_caps_iw.find(id);
  return p != g_prop_caps_iw.end() && p->second >= 1 && p->second <= 5 ? p->second : 0;
}

std::unordered_map<int, int> TablaSCDCapsula(const std::vector<uint8_t>& elf) {
  std::unordered_map<int, int> m;
  size_t base = 0;
  for (size_t p = 0; !base && p + 0x319 * 16 <= elf.size(); p += 2) {
    if (U16(elf, p) == 700 && U16(elf, p + 2) == 1 && U16(elf, p + 4) == 256 && U16(elf, p + 6) == 1 &&
        U16(elf, p + 16) == 701 && U16(elf, p + 18) == 2 && U16(elf, p + 20) == 512 && U16(elf, p + 22) == 1)
      base = p;
  }
  g_prop_caps_iw.clear();
  g_zeni_lo = g_zeni_hi = -1;
  for (size_t i = 0; base && i < 0x319; ++i) {
    const int scd = U16(elf, base + i * 16 + 2), caps = U16(elf, base + i * 16);
    g_prop_caps_iw[caps] = int(elf[base + i * 16 + 5]);
    if (!m.count(scd)) m.emplace(scd, caps);
  }
  // Familia de Zenie: desde el registro con SCD 0x58 avanzando mientras el nivel sube de 1 en 1 (1..5).
  for (size_t i = 0; base && i < 0x319 && g_zeni_lo < 0; ++i) {
    if (U16(elf, base + i * 16 + 2) != 0x58) continue;
    g_zeni_lo = U16(elf, base + i * 16);
    int nivel = int(elf[base + i * 16 + 5]);
    g_zeni_hi = g_zeni_lo;
    for (size_t j = i + 1; j < 0x319; ++j) {
      const int nv = int(elf[base + j * 16 + 5]);
      if (nv != nivel + 1) break;
      g_zeni_hi = U16(elf, base + j * 16);
      nivel = nv;
    }
  }
  return m;
}
// Los 8 huecos por luchador (en orden de registro) de la mision; los rellena TablaMisionesIW. Con g_tec_mu.
std::mutex g_tec_mu;
std::vector<std::array<int, 8>> g_tecnicas_iw;
// La tabla: registros de 0x60 B numerados 1, 2, 3... (USA: fichero 0x376D50).
std::vector<MisionTablaIW> TablaMisionesIW(const std::vector<uint8_t>& elf, std::string& error) {
  std::vector<MisionTablaIW> out;
  size_t base = 0;
  for (size_t p = 0; !base && p + size_t(kRegistro) * kMisiones <= elf.size(); p += 2) {
    int n = 1;
    while (n <= kMisiones && U16(elf, p + size_t(kRegistro) * (n - 1)) == n) ++n;
    if (n > kMisiones) base = p;
  }
  if (!base) {
    error = "tabla de misiones no encontrada en el ELF";
    return out;
  }
  const std::unordered_map<int, int> scd2cap = TablaSCDCapsula(elf);
  std::vector<std::array<int, 8>> tecnicas;
  for (int n = 1; n <= kRegistros && base + size_t(kRegistro) * size_t(n) <= elf.size() &&
                  U16(elf, base + size_t(kRegistro) * (n - 1)) == n; ++n) {   // 1-96 y Fighter's Road 97-201
    const size_t r = base + size_t(kRegistro) * (n - 1);
    MisionTablaIW m;
    m.numero = n;
    m.condicion = int16_t(U16(elf, r + 0x02));
    m.escenario = U16(elf, r + 0x08);
    const int t = U16(elf, r + 0x0C);
    // Tiempo de la mision: +0x0C es un indice de la tabla de tiempos, NO minutos. RE/medido 2026-10-25: el texto de
    // DETAILS de la mision 21 (tabla 0x4774D0, +0x0C = 5) dice "The time limit is 120 seconds!" en la copia original.
    // Reparto de los 201 registros del ELF USA (0x376D50, paso 0x60): 1 -> 3 (las 3 Endure de 60 s de Dragon Mission),
    // 3 -> 10 (los 10 entrenamientos de 180 s), 5 -> 15 (los 15 combates "Fight" de 120 s), 4 -> 173 (67 K.O. y
    // "dejar ganar" de Dragon Mission SIN limite + los 105 de Fighter's Road); el indice 2 no aparece.
    m.tiempo = t == 1 ? 60 : t == 3 ? 180 : t == 5 ? 120 : -1;
    m.premio = U16(elf, r + 0x0E);
    m.jugador = U16(elf, r + 0x14);
    m.forma1 = U16(elf, r + 0x16);
    m.rival = U16(elf, r + 0x3A);
    m.forma2 = U16(elf, r + 0x3C);
    m.nivel = U16(elf, r + 0x04);
    m.notas = U16(elf, r + 0x06);
    // Tecnicas equipadas del JUGADOR (DS135): 8 indices SCD en +0x1E/+0x20/+0x22 y +0x2C/+0x2E/+0x30/+0x32/+0x34.
    // Se convierten a ID de capsula con la tabla de EU 0x474340. NO son recompensas (Battle_ApplyResultRewards,
    // EU 0x28A020, no lee estos campos): son la lista que carga el Skill Edit de la mision (EU 0x2FAD10) y con la
    // que pelea el jugador. Los tres primeros van tambien a `caps` (compatibilidad con el recuento de DS134).
    std::array<int, 8> tech{};
    static const int kSlot[8] = {0x1E, 0x20, 0x22, 0x2C, 0x2E, 0x30, 0x32, 0x34};
    int primera = 0;
    for (int k = 0; k < 8; ++k) {
      const int scd = U16(elf, r + size_t(kSlot[k]));
      m.habilidades[size_t(k)] = int16_t(scd);
      if (scd == 0 || scd == 0xFFFF) continue;
      const auto it = scd2cap.find(scd);
      if (it == scd2cap.end()) continue;   // SCD sin ficha: no se inventa la capsula
      tech[size_t(k)] = it->second;
      if (primera < 3) m.caps[primera++] = tech[size_t(k)];
    }
    tecnicas.push_back(tech);
    out.push_back(m);
  }
  {
    std::lock_guard<std::mutex> lk(g_tec_mu);
    g_tecnicas_iw = std::move(tecnicas);
  }
  return out;
}
}  // namespace

std::vector<MisionTablaIW> LeerTablaIW(const std::filesystem::path& iw, std::string& error) {
  const std::vector<uint8_t> elf = LeerElf(iw);
  if (elf.empty()) {
    error = "sin ELF de Infinite World en " + iw.string();
    return {};
  }
  return TablaMisionesIW(elf, error);
}

// IDs de IW = los de B3 hasta el 43 (Goku 0 ... Saibaman 42); del 44 en adelante son de IW (GT, peliculas, fusiones).
// Del 44 en adelante: el port instalado con el Mod Kit (importar.py iw; clave = "c:" + nombre del modelo de IW en
// minusculas, mod center hd/iw_modelos.json). Las fusiones de IW (64 Gotenks, 70 Gogeta SS4, 74 Vegito, 79 Bu con
// Gohan) son en B3 personajes internos con el mismo numero (Gotenks 64, Vegito 74: los que pone la fusion en combate;
// probados: misiones 67 y 69) o formas de Super Bu (35; tabla de transformaciones de B3, docs/07_ports/GOHAN_FUTURO_
// EXPLORACION_2026-10-06/04_transformaciones/evid_tabla_b3.md: forma 1 = modelo 84 Piccolo, 2 = 78 Gotenks, 3 = 79
// Gohan). El Bu con Gohan de IW no se pide como forma 3: en B3 la forma 3 solo se monta con la transformacion en pleno
// combate y arrancar ya en ella cuelga al cargar (medido 2026-10-16, D:/DBZ3HD/_pruebas/20261016-031905_modos_test_
// iw_mapa: sale el Super Bu de serie), asi que se queda en el Super Bu base (forma 0) y no se pide la 3. Gogeta SS4 (70)
// sigue en gris.
int IWaB3(int id_iw) {
  if (id_iw >= 0 && id_iw <= 43 && id_iw != 1) return id_iw;
  // Fusiones nativas (s7 frente 06): Gotenks 64 y Gogeta SS4 70 son registros de B3 con su forma de fusion; Vegito de
  // Goku (IW 74) es el registro 72 de B3 (el 74 esta vacio en el char372: nf = 0). Sin el flag, comportamiento antiguo.
  if (id_iw == 64) return 64;
  if (id_iw == 74) return kFusionesNativas ? 72 : 74;
  if (id_iw == 70 && kFusionesNativas) return 70;
  // Gogeta SS4 (IW 70), R7: el registro 70 de B3 se llama "GOGITA SS4 (GOKOU)", pero pedido con forma 0 sale Goku
  // normal (D:/DBZ3HD/_pruebas/20261017-171216_iw_fix_gogeta77): la fusion de B3 se hace en pleno combate (fusion.cpp,
  // tag::Fuse). Ronda studies 5: se porta como personaje propio (receta imp_iw_gogeta_ss4, modelo y moveset de IW) y se
  // mapea aqui; sin el port instalado la mision 77 sigue en gris con el aviso de FaltaIW.
  if (id_iw == 78 || id_iw == 79 || id_iw == 84) return 35;
  static const std::pair<int, const char*> kPorts[] = {{44, "c:goku (gt)"}, {45, "c:super baby vegeta 2"},
                                                       {46, "c:super 17"},   {47, "c:janemba"},
                                                       {48, "c:pikkon"},     {54, "c:vegeta (gt)"},
                                                       {55, "c:great saiyaman 2"}, {56, "c:pan"},
                                                       {70, "c:gogeta ss4"}};   // clave de la receta imp_iw_gogeta_ss4
  for (const auto& [iw, clave] : kPorts) {
    if (iw == id_iw) return IdPort("iw", clave);
  }
  return -1;
}

// Tabla de escenarios del ELF de IW (0x34A430, 0x5C B: BUDO, MIND & TIME, ISLAND, TOWN, ROCK, PLANE, GOKU, NAMEC,
// CELL, KAIOU, BUU BODY, ISLAND B, TOWN B, (13: infierno de las peliculas), NAMEC B, KAIOU B, R&R BASE) -> mapa de B3.
int MapaIW(int escenario) {
  constexpr int k[] = {46, 58, 56, 68, 64, 62, 52, 60, 50, 54, 48, 56, 66, 54, 60, 54, 44};
  return escenario >= 0 && escenario < int(std::size(k)) ? k[escenario] : 62;
}

// Forma con la que empieza la fusion de IW (0 = normal). Para la 67 (Gotenks), la 69 (Vegito) y la 77 (Gogeta SS4).
int FormaFusionIW(int id_iw) {
  if (!kFusionesNativas) return 0;
  switch (id_iw) {
    case 64: return 3;   // Gotenks: char372 de B3 id 64 forma 3, capsula 150 "Fusion <Gotenks> (Goten)"
    case 70: return 4;   // Gogeta SS4: id 70 forma 4, capsula 175 "Fusion <SS4 Gogeta> (Goku)"
    case 74: return 2;   // Vegito: id 72 forma 2, capsula 187 "Potara <Vegito> (Goku)"
    default: return 0;
  }
}

// Tecnicas equipadas del jugador en una mision (1..201): IDs de capsula IW ya convertidos desde el indice SCD.
// Devuelve cuantas hay (hasta `max`); 0 si la mision no esta leida. DS135.
int TecnicasMisionIW(int mision, int* salida, int max) {
  if (!salida || max <= 0) return 0;
  std::lock_guard<std::mutex> lk(g_tec_mu);
  if (mision < 1 || size_t(mision) > g_tecnicas_iw.size()) return 0;
  int n = 0;
  for (const int v : g_tecnicas_iw[size_t(mision - 1)])
    if (v > 0 && n < max) salida[n++] = v;
  return n;
}

// Multiplicador de Zenie de la capsula equipada en la mision (0 = sin capsula): LoadWaitBattleMainExitEnd (EU 0x208EA0)
// busca en la lista equipada el primer registro dentro de la familia de SCD 0x58 y Char_ComputeScaledStat (EU 0x2ABB80)
// usa su +5 como param_3 (1..5 -> x1,1/x1,2/x1,3/x1,5/x2). En el port la lista que pelea es la del registro de mision
// (TecnicasMisionIW); g_equipos_iw es el perfil antiguo, que no se aplica al combate.
// IW-F14: si la mision se lanzo con un equipo editado, manda ese (PrepararEquipoIW); si no, el fijo del registro.
int SaldoPrevistoIW(int ganado) {
  const int saldo = std::clamp(LeerProgreso("iw_zeni", 0), 0, 999900);
  return saldo + dbz3::iw::Abono(saldo, ganado);
}

int AbonarPremioIW(int ganado) {
  const int antes = LeerProgreso("iw_zeni", 0);
  if (antes < 0 || antes > 999900) {
    REXLOG_WARN("dbz3 iw premio: saldo fuera de rango {}", antes);
    return -1;
  }
  const int abono = dbz3::iw::Abono(antes, ganado);
  const int saldo = antes + abono;
  if (abono) {
    GuardarProgreso("iw_zeni", saldo);
    if (LeerProgreso("iw_zeni", -1) != saldo) {
      REXLOG_WARN("dbz3 iw premio: saldo no confirmado, sin abono al monedero comun");
      return -1;
    }
    dbz3::rpg::Premio(abono);
  }
  REXLOG_INFO("dbz3 iw premio: saldo {} ganado {} abono {} confirmado {}", antes, ganado, abono, saldo);
  return saldo;
}

int PropiedadZeniCapsulaIW(int mision) {
  {
    std::lock_guard<std::mutex> lock(g_equipo_combate_mu);
    if (g_premio_equipo.mision == mision && mision > 0) return g_premio_equipo.zeni;
  }
  int tec[8] = {};
  const int n = TecnicasMisionIW(mision, tec, 8);
  for (int k = 0; k < n; ++k)
    if (const int z = ZeniCapsulaIW(tec[k])) return z;
  return 0;
}

// Variante de modelo del registro de mision (+0x16 jugador, +0x3C rival) -> FORMA inicial de B3.
// EU 0x2281D0 DragonMissionBattleCharacterProperties guarda ese campo en el luchador como FORMA (+0x2580) y el ID en
// +0x257C. NO es la forma de char372 de B3: IW tiene por personaje una tabla de variantes de modelo de 0x54 B
// (0x3d0000; 14 huecos de 6 B en +0x10) que mezcla transformaciones y trajes. Los trajes son los otros campos
// (+0x18/+0x1A jugador, +0x3E/+0x40 rival): DragonMissionBattleCharacterDataBlocks (EU 0x229F20) los usa como indice
// de la tabla de 8 trajes (+0x78, {id, forma, color}). Prueba de que +0x16/+0x3C es la variante de modelo: la mision
// 30 («Goku con scouter») trae rival 0 Goku forma 3 y traje 0, y el modelo 4 de Goku en All_Character_Slots es
// "Goku Scouter (4)". Las 21 misiones con rival forma != 0 son 1,2,3,4,23,24,26,27,28,30,31,32,50,51,55,64,88,89,
// 90,93,96 (45 misiones contando las del jugador). Copiar el valor a `forma` de B3 es imposible: alli 0..nf son solo
// transformaciones de char372 y el numero no significa lo mismo (Piccolo 2 = Fusion con Kami, Goku 4 = SSJ3, A18 1 =
// modelo de A17...). La tabla de IW se monta en RAM (0x3d0000) y no se ha localizado en el ELF ni en DATA_CMN, asi
// que el nombre de cada variante es [H]: el equivalente seguro es la forma de serie (0).
int VarianteB3IW(int id_iw, int variante) {
  (void)id_iw;
  (void)variante;
  return 0;
}

// ---- Dragon Mission (frente P1, 2026-10-16) ----
namespace {

namespace T = dbz3::i18n;
namespace S = dbz3::ingame::style;

// El tablero se compone entero en el host. GuestImage describe la salida de B3
// (puede ser 16:9 aun en una ventana 4:3), no el lienzo de Dragon Mission.
S::Area AreaMapa(const ImGuiIO& io) {
  if (!REXCVAR_GET(dbz3_iw_mapa_lienzo)) return S::GameArea(io);
  const float s = std::min(io.DisplaySize.x / 1200.0f, io.DisplaySize.y / 900.0f);
  const ImVec2 c(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
  return {{c.x - 600 * s, c.y - 450 * s}, {c.x + 600 * s, c.y + 450 * s}, s};
}

// I03 (studies 4): el vuelo 0x7D6/0x7E0 ya esta validado con el xex europeo y la ISO europea (0x7D6 y 0x7E0
// PASS en EU). Ya no hay motivo especial para EU; solo queda el aviso generico de los modulos sin portar.
const char* MotivoMinijuegoIW(int clave) {
  (void)clave;
  return T::T("Minijuego de Infinite World: aun no disponible.", "Infinite World minigame: not available yet.");
}

constexpr uint16_t kUp = 0x0001, kDown = 0x0002, kLeft = 0x0004, kRight = 0x0008, kStart = 0x0010, kSelect = 0x0020,
                   kLB = 0x0100, kRB = 0x0200, kA = 0x1000, kB = 0x2000;
// Texturas por indice (hojas de E:/DBZ3HD_trabajo/estudio_ports/iw_assets/png): 334/5 iconos, 334/1 interfaz, 333/0.
constexpr int kNew = 16, kAro = 89, kGokuMapa = 90;
constexpr int kPanel = 0, kSelloRegistro = 1, kMarco = 3, kFlecha = 8, kDifCar = 13, kMissionStart = 14, kBestScore = 15, kDificultades = 16,
              kEtiquetas = 17, kCifrasG = 19, kCifrasB = 22, kRangos = 24, kEstrella = 31;
constexpr int kZeniTxt = 7, kGlobo = 18, kEarned = 19, kTotal = 20;   // 333/0: EARNED!, ZENI y TOTAL
constexpr int kInterrogante = 0, kEsfera = 6;   // 334/5: "?" en su peana (minijuego), esfera de cristal
// 334/3 (ademas de los mapas): HUD del mapa. Medido en E:/DBZ3HD_trabajo/P1/h334_3.png y medir.py.
constexpr int kRobot = 0, kGloboMapa = 1, kFlechas = 17, kCifrasRosa = 18, kBarraBolas = 19, kBolas = 20, kClear = 69;
constexpr int kNombreSaga[6] = {2, 26, 36, 40, 42, 43};   // "Saiyan Saga" ... "Another Story" (letras rojas)
// DATA_USA 65 (#AMT de 32 texturas, 600x450): la sala de guerreros / Skill Edit del original. Indices medidos con
// amt_ps2.py sobre la copia del jugador (USR/DATA_USA.AFS) y cotejados con las capturas del menu de IW.
constexpr int kSalaFondo = 0, kSalaDragon = 1, kSalaTitulo = 2, kSalaDialogo = 3, kSalaGuerrero = 4,
              kSalaCapsulaAmarilla = 5, kSalaMarco = 6, kSalaPanelOscuro = 7, kSalaCapsulaRoja = 8, kSalaEtiquetas = 9,
              kSalaMando = 10, kSalaP1P2 = 11, kSalaPatron = 12, kSalaTienda = 13, kSalaDialogo2 = 14, kSalaVentana = 15,
              kSalaCategorias = 16, kSalaBarra = 17, kSalaFrascos = 18, kSalaCifras = 19, kSalaNuevo = 20,
              kSalaFlecha = 21, kSalaMarco2 = 22, kSalaPanel2 = 23, kSalaSiNo = 24, kSalaPergamino = 25,
              kSalaZeni = 26, kSalaCifras2 = 27, kSalaShenron = 28, kSalaAros = 29, kSalaShenronGrande = 30,
              kSalaSkillEdit = 31;
// DATA_ENG 370/t21: vista previa de la pantalla de brillo, leída de la ISO al ejecutar.
constexpr int kOptVistaBrillo = 21;
// Bulma de la guia en cada saga: textos 13/30/38/39/41/44 de 334/3 (el atlas del mapa). RE 2026-10-25:
// BulmaSprite_SagaTitleNames (EU 0x2FF7C0) pinta DOS objetos de 334/2 por saga, el primero con la animacion de Bulma y el
// segundo con el titulo: 0xC/0x38, 0x44/0x48, 0x50/0x54, 0x58/0x5C, 0x60/0x64 y 0x68/0x6C. El segundo de cada par da en
// 334/3 justo kNombreSaga (2, 26, 36, 40, 42, 43) y el primero, por tanto, la Bulma (13, 30, 38, 39, 41, 44; la clave 0
// de la pista de cuadros +8 del objeto en el #AMA 334/2). Las de antes eran indices de objeto, no de textura.
constexpr int kBulma[6] = {13, 30, 38, 39, 41, 44};
// Scale2x (EPX): dobla un sprite de pixel art sin emborronarlo.
Imagen Escala2x(const Imagen& s) {
  Imagen d;
  if (!s) return d;
  d.w = s.w * 2;
  d.h = s.h * 2;
  d.rgba.resize(size_t(d.w) * size_t(d.h) * 4);
  auto px = [&](int x, int y) {
    uint32_t v;
    std::memcpy(&v, &s.rgba[(size_t(std::clamp(y, 0, s.h - 1)) * size_t(s.w) + size_t(std::clamp(x, 0, s.w - 1))) * 4], 4);
    return v;
  };
  auto put = [&](int x, int y, uint32_t v) { std::memcpy(&d.rgba[(size_t(y) * size_t(d.w) + size_t(x)) * 4], &v, 4); };
  for (int y = 0; y < s.h; ++y) {
    for (int x = 0; x < s.w; ++x) {
      const uint32_t p = px(x, y), a = px(x, y - 1), b = px(x + 1, y), c = px(x - 1, y), e = px(x, y + 1);
      put(2 * x, 2 * y, c == a && c != e && a != b ? a : p);
      put(2 * x + 1, 2 * y, a == b && a != c && b != e ? b : p);
      put(2 * x, 2 * y + 1, e == c && e != b && c != a ? c : p);
      put(2 * x + 1, 2 * y + 1, b == e && b != a && e != c ? e : p);
    }
  }
  return d;
}
bool (*g_minijuego)(int clave, int fila) = nullptr;   // frente P4
int g_mini_clave = 0;   // R7: el ultimo minijuego empezado desde el mapa (su musica)
// Esferas de cristal del mapa (#DMD tipo 2, claves 0x850-0x865, +0x1C = indice de escena 0..21). En IW, al recoger
// una, GeneralMapScripts (EU 0x2FE270) marca 0xC0 en su DragonMissionStoryModeBattlePointCapsules_Moderation, ejecuta
// memset (el «ExecuteScript_MMI2» de Ghidra) del registro local, copia el registro (CopyRecordToEngineBuffer) y transiciona a 0x11 con el +0x1C. DS104: 0x11/0x12
// SI son la escena de cine (Scene_GotoCutscenes -> DragonMissionSelectionLinkFunc -> Movie_OpenContext, EU 0x3393B0),
// que usa ese indice directo sobre los 22 nombres de 0x481960 + i*0x100; el SFD se reproduce y la esfera se marca al
// acabar. El port guarda la mascara de 22 bits en `iw_esferas`; no hay guion MMI2 (es memset). Cache de 0,25 s:
// leer el progreso abre el fichero.
int g_esferas_mask = -1;
float g_esferas_t = -1.0e9f;
int MascaraEsferasIW(float t) {
  if (g_esferas_mask < 0 || t - g_esferas_t > 0.25f) {
    g_esferas_t = t;
    g_esferas_mask = LeerProgreso("iw_esferas", 0);
  }
  return g_esferas_mask;
}
bool EsferaRecogidaIW(int indice, float t) {
  return indice >= 0 && indice < 22 && ((MascaraEsferasIW(t) >> indice) & 1) != 0;
}
void MarcarEsferaIW(int indice, float t) {
  if (indice < 0 || indice >= 22) return;
  const int mascara = MascaraEsferasIW(t) | (1 << indice);
  GuardarProgreso("iw_esferas", mascara);
  g_esferas_mask = mascara;
  g_esferas_t = t;
  g_mo.reiniciar = true, g_mo.de_golpe = true, g_mo.conservar = true;   // iw-mapa: la esfera recogida ya no sale en el espejo
}
bool g_pose_resultado = false;   // vuelta de combate: Goku con la animacion 8 hasta la recarga (101 cuadros)
bool g_salida_saga = false;      // cambio de saga (EU 0x2FDF80): Goku con la animacion 10 (tabla 0x498A70)
// Insignia "VS" (textura de 334/5) de cada valor +0x10 del #DMD (30..87). R7 quinta tanda: leida del #AMA 334/4 (sus
// texturas son las de 334/5): el objeto 40 + 2 (v - 30) lleva en la clave 0 de su pista de cuadros (registro +8: +4
// cuantas claves, +0x14 claves de 0x20 B, u16 +0 = textura; SprAnim_SampleFrameTrack_ EU L150910) la insignia; los
// pares 40-155 dan justo 58 (los 30-37 coinciden con lo medido a ojo antes). E:\DBZ3HD_trabajo\R7\iw\s5/ama2.py.
// Cierre 2026-10-25 (datos, no la llamada): el #AMA 334/4 tiene 190 objetos y los 40,42,...,154 son 58 insignias
// seguidas; el #DMD de DATA_CMN 1093 usa 53 valores distintos dentro de 30..87 en sus 96 misiones (faltan 44, 67, 78,
// 79 y 81, que son de otras casillas), asi que el bloque de 58 cubre el rango entero y el orden es el del propio
// recurso: al cargar se leen del #AMA (TexturaObjetoAma) y se comprueba que coinciden 58/58 con esta tabla, que queda
// solo de respaldo.
constexpr int kInsignia[58] = {
    4,  9,  10, 11, 12, 83, 84, 81, 74, 24, 25, 26, 27, 28, 29, 31, 32, 33, 34, 35,    // 30..49
    36, 37, 38, 39, 40, 49, 50, 51, 52, 53, 54, 55, 56, 57, 62, 61, 63, 64, 65, 66,    // 50..69
    67, 68, 69, 75, 82, 87, 85, 86, 95, 96, 97, 98, 99, 100, 101, 102, 103, 104};      // 70..87
struct TextoSaga {
  const char *es, *en;
};
constexpr TextoSaga kSagas[6] = {{"Saga de los Saiyans", "Saiyan Saga"}, {"Saga de Freezer", "Frieza Saga"},
                                 {"Saga de Cell", "Cell Saga"},          {"Saga de Buu", "Buu Saga"},
                                 {"Saga de GT", "GT Saga"},              {"Otra historia", "Another Story"}};

const Imagen& De(const std::vector<Imagen>& v, int k) {
  static const Imagen nada;
  return k >= 0 && k < int(v.size()) ? v[size_t(k)] : nada;
}

// ---- DS62: conexion del motor de sprites #AMA de IW con el mapa (ama::Pool) ----
// El #AMA 334/2 es el juego de sprites del mapa (objeto 0 = nubes, 1/61/113/76 = las cuatro losetas del mapa,
// 16 = globo de la guia) y el 334/4 el de las insignias de la historia (objetos 40+2*(cara-30)). Se cargan una vez
// y se dejan en un Pool; los objetos los pinta el mismo codigo que el original (Fondo/Pases).
struct AmaMapaEstado {
  ama::Obra obra;
  ama::Pool pool;
  std::map<int, std::vector<ama::Entrada>> reposo;
  struct Pista {
    ama::Arbol arbol;
    uint32_t duracion = 0;
    float tiempo = -1;
    std::vector<ama::Entrada> entradas;
  };
  std::map<int, Pista> pistas;
  bool obra_ok = false;
  bool creado = false;
  int saga = -1;
  int mapa = -1, nubes = -1, globo = -1;
};
struct AmaHistEstado {
  ama::Obra obra;
  ama::Pool pool;
  bool obra_ok = false;
  int saga = -1;
  std::vector<int> sprite;   // indice en el Pool por casilla; -1 = aun no creada
  std::vector<int> evento;   // indice en el Pool por casilla de evento tipo 3/4; -1 = aun no creada
};
AmaMapaEstado g_ama_mapa;
AmaHistEstado g_ama_hist;
bool g_ama_cargada = false;

bool CargarAma() {
  dbz3::iwtrad::Precalentar();   // TRAD/5d: con dbz3_iw_traducido, el IW original arranca ya (en segundo plano) para 0x7D5
  if (g_ama_cargada) return g_ama_mapa.obra_ok;
  g_ama_cargada = true;
  if (!g_ama_mapa_datos.empty()) g_ama_mapa.obra_ok = g_ama_mapa.obra.Cargar(g_ama_mapa_datos);
  if (!g_ama_historia_datos.empty()) g_ama_hist.obra_ok = g_ama_hist.obra.Cargar(g_ama_historia_datos);
  g_ama_mapa.reposo.clear();
  g_ama_mapa.pistas.clear();
  REXLOG_INFO("dbz3 iw mapa: #AMA 334/2 {} ({} objetos, {} nodos) / #AMA 334/4 {} ({} objetos, {} nodos) para ama::Pool",
              g_ama_mapa.obra_ok ? "OK" : "no", g_ama_mapa.obra.NumObjetos(), g_ama_mapa.obra.NumNodos(),
              g_ama_hist.obra_ok ? "OK" : "no", g_ama_hist.obra.NumObjetos(), g_ama_hist.obra.NumNodos());
  return g_ama_mapa.obra_ok;
}

// Primer cuadro de la salida = pose tras la entrada, sin adelantar el reloj del Pool.
// La geometria se resuelve una vez por obra y grupo, nunca en pixeles de la ventana.
const std::vector<ama::Entrada>& ReposoMapa(int grupo) {
  auto [it, nuevo] = g_ama_mapa.reposo.try_emplace(grupo);
  const auto& obra = g_ama_mapa.obra;
  if (nuevo && g_ama_mapa.obra_ok && uint32_t(grupo) < obra.NumObjetos()) {
    auto arbol = ama::CrearArbol(obra, obra.Objeto(uint32_t(grupo)));
    ama::MarcarArbol(arbol, 0);
    ama::Contexto ctx;
    if (arbol.raiz >= 0) ama::ActualizarNodo(arbol, arbol.raiz, ctx, it->second);
  }
  return it->second;
}

// 334/2. Un arbol por pista; el HUD puede repetir un campo PAL. No avanzar
// dos veces ni crear un arbol por imagen. Entradas y reposos usan el mismo atlas.
const std::vector<ama::Entrada>& PistaMapa(int grupo, float tiempo, int reposo, bool bucle = false) {
  const auto& obra = g_ama_mapa.obra;
  if (!g_ama_mapa.obra_ok || uint32_t(grupo) >= obra.NumObjetos()) return ReposoMapa(reposo);
  auto [it, nuevo] = g_ama_mapa.pistas.try_emplace(grupo);
  auto& pista = it->second;
  if (nuevo) {
    pista.arbol = ama::CrearArbol(obra, obra.Objeto(uint32_t(grupo)));
    pista.duracion = ama::MaxCuadros(pista.arbol);
  }
  if (!pista.duracion || pista.arbol.raiz < 0) return ReposoMapa(reposo);
  if (tiempo >= float(pista.duracion)) {
    if (!bucle) return ReposoMapa(reposo);
    tiempo = std::fmod(tiempo, float(pista.duracion));
  }
  if (pista.tiempo != tiempo) {
    pista.entradas.clear();
    ama::MarcarArbol(pista.arbol, tiempo);
    ama::Contexto ctx;
    ama::ActualizarNodo(pista.arbol, pista.arbol.raiz, ctx, pista.entradas);
    pista.tiempo = tiempo;
  }
  return pista.entradas;
}

// Crea una raiz del Pool para el objeto `objeto` del #AMA. t0 = cuadro inicial (para que una insignia que ya deberia
// estar a medias de su aparicion entre por donde toca).
int CrearSpriteAma(ama::Obra& obra, ama::Pool& pool, int objeto, uint32_t mascara, float t0 = 0.0f) {
  const int nd = obra.Objeto(uint32_t(objeto));
  if (nd < 0) return -1;
  const ama::Arbol a = ama::CrearArbol(obra, nd, t0);
  if (a.raiz < 0) return -1;
  return pool.Crear(a, objeto, -1, -1, mascara, 1);
}

// Sprites del mapa y de sus nubes (los dos viven en el mismo Pool y se pintan por mascaras, como en 0x2F95A0:
// mascara 1 las losetas del mapa, mascara 2 las nubes; el globo va en la mascara 4 del HUD).
bool AsegurarAmaMapa(int m) {
  if (!CargarAma() || !g_ama_mapa.obra_ok) return false;
  m = std::clamp(m, 0, 3);
  if (g_ama_mapa.creado && g_ama_mapa.saga == m) return true;
  static constexpr int kMapa[4] = {1, 61, 113, 76};     // Tierra, Namek, Tierra sepia, espacio
  static constexpr int kNubes[4] = {0, 60, 112, 120};   // el mismo juego de 6 nubes en cada mapa
  g_ama_mapa.pool = ama::Pool{};
  g_ama_mapa.saga = m;
  g_ama_mapa.creado = true;
  g_ama_mapa.mapa = CrearSpriteAma(g_ama_mapa.obra, g_ama_mapa.pool, kMapa[m], 1);
  g_ama_mapa.nubes = CrearSpriteAma(g_ama_mapa.obra, g_ama_mapa.pool, kNubes[m], 2);
  g_ama_mapa.globo = CrearSpriteAma(g_ama_mapa.obra, g_ama_mapa.pool, 16, 4);
  return true;
}

// Insignias de la historia: un Pool por mapa abierto (se rehace al cambiar de saga). `n` = casillas del #DMD.
bool AsegurarAmaHistoria(int saga, size_t n) {
  if (!CargarAma() || !g_ama_hist.obra_ok) return false;
  if (g_ama_hist.saga == saga && g_ama_hist.sprite.size() == n) return true;
  g_ama_hist.pool = ama::Pool{};
  g_ama_hist.sprite.assign(n, -1);
  g_ama_hist.evento.clear();
  g_ama_hist.saga = saga;
  return true;
}

// Casillas de evento tipo 3/4: mismo banco de sprites que las insignias (#AMA 334/4). El #DMD +0x10 es la fila de la
// tabla del ELF que Story_SpawnSpriteNode (EU 0x31B770) pasa a MiscDisplay(1, A, B, -1, 0): tipo 3 = 0x480750 en el
// decomp EU (copia USA: fichero 0x380020) y tipo 4 = 0x480780 EU (USA 0x380050). Las 5 filas 100..104 dan el par
// (aparicion, reposo) 172..181 y las 8 filas 110..117 dan 156..171 del mismo #AMA; no hay que inventar iconos.
int ObjetoEventoIW(const CasillaDM& e) {
  if (e.tipo == 3 && e.cara >= 100 && e.cara <= 104) return 172 + 2 * (e.cara - 100);
  if (e.tipo == 4 && e.cara >= 110 && e.cara <= 117) return 156 + 2 * (e.cara - 110);
  return -1;
}

void AsegurarAmaEventos(size_t n) {
  if (g_ama_hist.evento.size() != n) g_ama_hist.evento.assign(n, -1);
}

void ReiniciarAmaMapa() {
  g_ama_mapa.pool = ama::Pool{};
  g_ama_mapa.creado = false;
  g_ama_mapa.saga = -1;
  g_ama_mapa.mapa = g_ama_mapa.nubes = g_ama_mapa.globo = -1;
  g_ama_hist.pool = ama::Pool{};
  g_ama_hist.sprite.clear();
  g_ama_hist.evento.clear();
  g_ama_hist.saga = -1;
}
// Encaja w x h en una caja de cw x ch (sin pasar de `max` veces su tamano) centrada en (x, y) px de 1200x900.
// Caja de los pixeles visibles (alfa > 0) de una imagen, en px (x0, y0, x1, y1): los titulos de IW llevan mucho margen.
ImVec4 Recorte(const Imagen& im) {
  int x0 = im.w, y0 = im.h, x1 = 0, y1 = 0;
  for (int y = 0; y < im.h; ++y)
    for (int x = 0; x < im.w; ++x)
      if (im.rgba[(size_t(y) * size_t(im.w) + size_t(x)) * 4 + 3]) {
        x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x + 1), y1 = std::max(y1, y + 1);
      }
  return x1 > x0 ? ImVec4(float(x0), float(y0), float(x1), float(y1)) : ImVec4(0, 0, float(im.w), float(im.h));
}
void Encajar(float w, float h, float x, float y, float cw, float ch, float max, ImVec2& p0, ImVec2& p1) {
  const float k = std::min({cw / std::max(w, 1.0f), ch / std::max(h, 1.0f), max});
  p0 = ImVec2(x - w * k * 0.5f, y - h * k * 0.5f);
  p1 = ImVec2(x + w * k * 0.5f, y + h * k * 0.5f);
}

}  // namespace

// Musica del minijuego (R7): LoadWaitPlayerFlyingMinigame toca Audio_GetFilteredTableEntry(0x6b, 3) = fila 0x12 de la
// tabla EU 0x4803B0 (USA 0x47FB50: 63..71, 49..52, 72) -> ADX_CMN 66; las demas no tienen indice leido (-1: silencio).
int PistaMinijuegoIW() { return g_mini_clave == 0x7D6 || g_mini_clave == 0x7E0 ? 66 : -1; }

// EU 0x298380 MinigameAudioTriggerFilter: tabla de claves de disparo del audio de los minijuegos. El original la
// aplica al arrancar el minijuego para elegir su entrada de audio; el port la deja expuesta al frente P4.
int FiltroSonidoMinijuego(int clave) {
  switch (clave) {
    case 0x6C: return 0x13;
    case 0x6B: return 0x12;
    case 0x4D: return 0x11;
    case 0x39: return 0x10;
    case 99:   // 0x63
    case 0x21: return 0xF;
    case 0x5F:
    case 0x5E:
    case 0x1B: return 0xE;
    case 0x0F: return 0xD;
    case 0x0E: return 0xC;
    case 0x0D: return 0xB;
    case 0x0C: return 10;
    case 0x0B: return 9;
    case 10:   return 8;
    case 9:    return 7;
    case 8:    return 6;
    case 7:    return 5;
    case 6:    return 4;
    case 4:    return 3;
    case 3:    return 2;
    case 2:    return 1;
    default:   return 0;   // 5, 0 y 1 no tienen disparador
  }
}
int MapaDeSaga(int saga) {
  constexpr int k[6] = {0, 1, 0, 2, 0, 3};   // Tierra, Namek, Tierra, Buu sepia, Tierra (GT), espacio
  return saga >= 0 && saga < 6 ? k[saga] : 0;
}

void RegistrarMinijuegoIW(bool (*empezar)(int clave, int fila)) { g_minijuego = empezar; }

namespace {
constexpr int kVideos = 22;          // FD01A, FD01B, FD02..FD07, FD08A, FD08B, FD09..FD20
constexpr int kSubtitulos = 77;      // DATA_USA 77 + video (tabla del ELF USA 0x4827B0: 77..98)
// Las dos tablas de escenas del ELF (antes y, 0x60 B despues, despues; ver EscenaIW): se buscan por su forma (16
// registros {tipo 0/1, indice, video} de 16 bits acabados en -1, y entre las dos, cada video 0..21 una vez), asi vale
// cualquier version del ELF.
std::vector<EscenaIW> LeerEscenas(const std::vector<uint8_t>& elf) {
  auto tabla = [&](size_t p, bool despues, std::vector<EscenaIW>& v, uint32_t& vistos) {
    for (int i = 0; i < 16; ++i) {
      const size_t r = p + 6 * size_t(i);
      const int tipo = int16_t(U16(elf, r)), indice = int16_t(U16(elf, r + 2)), video = int16_t(U16(elf, r + 4));
      if (tipo == -1) return i > 0;
      if (tipo < 0 || tipo > 1 || indice < 0 || indice > 200 || video < 0 || video >= kVideos || ((vistos >> video) & 1))
        return false;
      vistos |= 1u << video;
      v.push_back({tipo, indice, video, despues});
    }
    return false;
  };
  for (size_t p = 0; p + 0xC0 <= elf.size(); p += 2) {
    std::vector<EscenaIW> v;
    uint32_t vistos = 0;
    if (tabla(p, false, v, vistos) && tabla(p + 0x60, true, v, vistos) && vistos == (1u << kVideos) - 1) return v;
  }
  return {};
}
}  // namespace

namespace {
std::filesystem::path ResolverRutaSinCase(const std::filesystem::path& raiz, const std::filesystem::path& rel) {
  std::error_code ec;
  std::filesystem::path actual = raiz;
  for (const auto& componente : rel) {
    if (componente == "." || componente.empty()) continue;
    const auto directa = actual / componente;
    if (std::filesystem::exists(directa, ec)) {
      actual = directa;
      continue;
    }
    if (!std::filesystem::is_directory(actual, ec)) return {};
    const std::string buscada = componente.string();
    bool encontrada = false;
    for (const auto& entrada : std::filesystem::directory_iterator(actual, ec)) {
      std::string nombre = entrada.path().filename().string();
      if (nombre.size() != buscada.size()) continue;
      const bool igual = std::equal(nombre.begin(), nombre.end(), buscada.begin(), [](unsigned char a, unsigned char b) {
        return std::tolower(a) == std::tolower(b);
      });
      if (igual) {
        actual = entrada.path();
        encontrada = true;
        break;
      }
    }
    if (!encontrada || ec) return {};
  }
  return actual;
}

// Busca `rel` dentro de una carpeta extraida: tal cual (raiz/USR/FDxx) y un nivel o dos mas abajo (raiz/<juego>/USR/
// FDxx, como queda al extraer una ISO en su propia carpeta). Sin recorrer ficheros: solo directorios, para no tardar.
std::filesystem::path EnCarpetaIW(const std::filesystem::path& raiz, const std::filesystem::path& rel) {
  std::error_code ec;
  const auto directo = ResolverRutaSinCase(raiz, rel);
  if (!directo.empty() && std::filesystem::is_regular_file(directo, ec)) return directo;
  if (!std::filesystem::is_directory(raiz, ec)) return {};
  for (const auto& a : std::filesystem::directory_iterator(raiz, ec)) {
    if (!a.is_directory(ec)) continue;
    const auto un_nivel = ResolverRutaSinCase(a.path(), rel);
    if (!un_nivel.empty() && std::filesystem::is_regular_file(un_nivel, ec)) return un_nivel;
    for (const auto& b : std::filesystem::directory_iterator(a.path(), ec)) {
      if (b.is_directory(ec)) {
        const auto dos_niveles = ResolverRutaSinCase(b.path(), rel);
        if (!dos_niveles.empty() && std::filesystem::is_regular_file(dos_niveles, ec)) return dos_niveles;
      }
    }
  }
  return {};
}
// ISO 9660 de solo lectura para extraer un SFD. `partes` = componentes de la ruta (p. ej. {"USR","FD01A.SFD"}),
// sin distinguir mayusculas ni el ";1". Devuelve el LBA y el tamano del fichero.
bool BuscarEnIso(std::ifstream& f, const std::vector<std::string>& partes, uint32_t& lba, uint32_t& tam) {
  auto sector = [&](uint64_t off, uint32_t n) {
    std::vector<uint8_t> b(n);
    f.clear();
    f.seekg(std::streamoff(off));
    f.read(reinterpret_cast<char*>(b.data()), std::streamsize(n));
    b.resize(size_t(std::max<std::streamsize>(0, f.gcount())));
    return b;
  };
  const std::vector<uint8_t> pvd = sector(16ull * 2048, 2048);
  if (pvd.size() < 190 || std::memcmp(pvd.data() + 1, "CD001", 5) != 0) return false;
  lba = U32(pvd, 156 + 2);
  tam = U32(pvd, 156 + 10);
  for (const std::string& parte : partes) {
    const std::vector<uint8_t> dir = sector(uint64_t(lba) * 2048, ((tam + 2047) / 2048) * 2048);
    std::string quiero = parte;
    for (char& c : quiero) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (const size_t p = quiero.find(';'); p != std::string::npos) quiero.resize(p);
    bool hallado = false;
    for (size_t o = 0; o < dir.size();) {
      const uint8_t len = dir[o];
      if (len == 0) {
        o = (o / 2048 + 1) * 2048;
        continue;
      }
      if (o + 33 > dir.size()) break;
      const uint32_t l = U32(dir, o + 2), s = U32(dir, o + 10);
      const uint8_t nl = dir[o + 32];
      std::string n(reinterpret_cast<const char*>(&dir[o + 33]), std::min<size_t>(nl, dir.size() - o - 33));
      o += len;
      if (const size_t p = n.find(';'); p != std::string::npos) n.resize(p);
      for (char& c : n) c = char(std::tolower(static_cast<unsigned char>(c)));
      if (n != quiero) continue;
      lba = l;
      tam = s;
      hallado = true;
      break;
    }
    if (!hallado) return false;
  }
  return true;
}
// El reproductor de SFD (video_sfd.h) necesita un fichero: con una ISO se extrae el SFD a la cache de datos del
// usuario (una vez; si ya esta con su tamano, se reutiliza). No toca la ISO ni borra nada.
std::filesystem::path ExtraerSfdDeIso(const std::filesystem::path& iso, const std::filesystem::path& rel) {
  std::ifstream f(iso, std::ios::binary);
  if (!f) return {};
  uint32_t lba = 0, tam = 0;
  const std::string nombre = rel.filename().string();
  if (!BuscarEnIso(f, {"usr", nombre}, lba, tam) || !tam || tam > (512u << 20)) return {};
  std::error_code ec;
  const auto dir = dbz3::settings::UserDataRoot() / "iw_video_cache";
  std::filesystem::create_directories(dir, ec);
  const auto dst = dir / (iso.filename().string() + "_" + nombre);
  if (std::filesystem::is_regular_file(dst, ec) && std::filesystem::file_size(dst, ec) == tam) return dst;
  auto parcial = dst;
  parcial += ".parcial";
  std::ofstream out(parcial, std::ios::binary | std::ios::trunc);
  if (!out) return {};
  for (uint64_t off = 0; off < tam;) {
    const uint32_t n = uint32_t(std::min<uint64_t>(4u << 20, uint64_t(tam) - off));
    const std::vector<uint8_t> b = [&] {
      std::vector<uint8_t> v(n);
      f.clear();
      f.seekg(std::streamoff(uint64_t(lba) * 2048 + off));
      f.read(reinterpret_cast<char*>(v.data()), std::streamsize(n));
      v.resize(size_t(std::max<std::streamsize>(0, f.gcount())));
      return v;
    }();
    if (b.empty() || !out.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()))) return {};
    off += b.size();
  }
  out.close();
  if (std::filesystem::exists(dst, ec)) std::filesystem::remove(dst, ec);   // cache incompleta de otra version
  std::filesystem::rename(parcial, dst, ec);
  if (ec) return {};
  REXLOG_INFO("dbz3 misiones: iw: video {} extraido de la ISO a {}", nombre, dst.string());
  return dst;
}
}  // namespace

std::filesystem::path RutaVideoIW(const DragonMissionIW& dm, int video) {
  if (video < 0 || video >= int(dm.videos.size()) || dm.raiz.empty()) return {};
  std::error_code ec;
  const auto rel = std::filesystem::path(dm.videos[size_t(video)]).relative_path();
  // 1) carpeta extraida (la habitual): la ruta tal cual o con uno/dos niveles de mas.
  if (std::filesystem::is_directory(dm.raiz, ec)) {
    if (const auto p = EnCarpetaIW(dm.raiz, rel); !p.empty()) return p;
  } else {
    // 2) ISO: el SFD no es un fichero del sistema de ficheros. Se acepta una carpeta extraida al lado con el mismo
    // nombre que la ISO (convencion de extraccion), la carpeta USR hermana y DBZ3_IW_VIDEO_DIR (pruebas).
    const auto padre = dm.raiz.parent_path();
    for (const auto& cand : {padre / dm.raiz.stem(), padre / "USR", padre / dm.raiz.stem() / "USR"}) {
      if (const auto p = EnCarpetaIW(cand, rel); !p.empty()) return p;
    }
    if (const char* dir = std::getenv("DBZ3_IW_VIDEO_DIR")) {
      if (const auto p = EnCarpetaIW(std::filesystem::u8path(dir), rel); !p.empty()) return p;
    }
    // 3) ISO sin carpeta al lado: se extrae el SFD a la cache de datos del usuario (el reproductor necesita fichero).
    if (const auto p = ExtraerSfdDeIso(dm.raiz, rel); !p.empty()) return p;
    REXLOG_INFO("dbz3 misiones: iw: la ISO {} no trae el video {} como fichero: se usan los subtitulos",
                dm.raiz.filename().string(), rel.filename().string());
  }
  return {};
}

const std::vector<CasillaDM>& Cas(const InfoDM& in) { return in.road ? in.dm->casillas_road : in.dm->casillas; }

namespace {
// DS104: la tabla de videos de minijuego que leen EU 0x289C20 y EU 0x20D800, medida en el ELF EU (SLES_553.47,
// fichero 0x3730B0 / 0x373110; USA SLUS_218.42, 0x3728B0 / 0x372910; VA = fichero + 0xFFF80):
//   antes  (EU 0x473030): (0,0,0) y 10 misiones; tabla de 16 registros {tipo,indice,video} de 16 bits acabada en -1.
//   despues(EU 0x473090): (0,10,9) y las otras 10 misiones.
// Solo hay dos filas de tipo 0 (minijuego): indice 0 -> video 0 (FD01A, antes) e indice 10 -> video 9 (FD08B,
// despues). Los otros 16 indices (1..9, 11..18) no tienen fila: el original no reproduce SFD en ellos. Las 22
// escenas estan asignadas exactamente una vez entre las dos tablas y las 10 misiones con pareja previa/final; no
// queda ninguna libre para los otros 16 minijuegos. Sus previews de ~8-16 s son escenas del motor, no SFD.
constexpr int kMiniPre[19] = {0,  -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
constexpr int kMiniPost[19] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 9,  -1, -1, -1, -1, -1, -1, -1, -1};

// DS104: las mismas dos tablas tienen las 10 misiones con pareja previa/final (indice = mision - 1; EU 0x473030
// antes y EU 0x473090 despues). Se usan si el escaneo por forma de LeerEscenas no encuentra las tablas (copia rara),
// para que la ficha de las 96 siga pidiendo el SFD que el original pide (misiones 11, 23, 37, 38, 49, 54, 63, 65,
// 70 y 77).
constexpr int kMisionPre[96] = {
                                -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,  1, -1, -1, -1, -1, -1,
                                -1, -1, -1, -1, -1, -1,  3, -1, -1, -1, -1, -1, -1, -1, -1, -1,
                                -1, -1, -1, -1,  5,  7, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
                                10, -1, -1, -1, -1, 12, -1, -1, -1, -1, -1, -1, -1, -1, 14, -1,
                                16, -1, -1, -1, -1, 18, -1, -1, -1, -1, -1, -1, 20, -1, -1, -1,
                                -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1
};
constexpr int kMisionPost[96] = {
                                -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,  2, -1, -1, -1, -1, -1,
                                -1, -1, -1, -1, -1, -1,  4, -1, -1, -1, -1, -1, -1, -1, -1, -1,
                                -1, -1, -1, -1,  6,  8, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
                                11, -1, -1, -1, -1, 13, -1, -1, -1, -1, -1, -1, -1, -1, 15, -1,
                                17, -1, -1, -1, -1, 19, -1, -1, -1, -1, -1, -1, 21, -1, -1, -1,
                                -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1
};

int VideoDeMiniFijo(int indice, bool despues) {
  if (indice < 0 || indice > 18) return -1;
  return despues ? kMiniPost[indice] : kMiniPre[indice];
}

int VideoDeMisionFijo(int indice, bool despues) {
  if (indice < 0 || indice >= int(std::size(kMisionPre))) return -1;
  return despues ? kMisionPost[indice] : kMisionPre[indice];
}
}  // namespace

int IndiceMinijuegoIW(int clave) {
  if (clave < 0x7D0 || clave > 0x7E1) return -1;
  const int i = clave - 0x7D0;
  return i >= 4 ? i + 1 : i;   // 0x7D4 es el indice 5: el indice 4 no tiene casilla en el #DMD
}

int VideoEscenaIW(const DragonMissionIW& dm, int indice) {
  // Movie_OpenContext (EU 0x3393B0) usa uRam0049cbec (el parametro de Transition_SetupWithParams(0x11/0x12,...)) como
  // indice de la tabla de nombres 0x481960 + indice*0x100. Las 22 marcas tipo 2 del #DMD 1093 llevan ese indice en
  // +0x1C (0..21), sin tabla intermedia: el SFD es videos[+0x1C].
  return indice >= 0 && indice < int(dm.videos.size()) ? indice : -1;
}

int VideoIW(const DragonMissionIW& dm, int tipo, int indice, bool despues) {
  // El video no depende de los subtitulos: el original lo reproduce siempre que la tabla lo defina y el SFD exista.
  // Antes se exigia un juego de subtitulos no vacio y, si faltaba DATA_USA 77 en la copia, no salia ningun video.
  for (const EscenaIW& e : dm.escenas) {
    if (e.tipo == tipo && e.indice == indice && e.despues == despues && e.video >= 0 &&
        e.video < int(dm.videos.size()))
      return e.video;
  }
  // DS104: si el escaneo de las tablas del ELF fallo (copia rara), las filas medidas de minijuego (0x7D0 previo y
  // 0x7D9 final) y las 10 parejas de mision siguen valiendo.
  if (tipo == 0) return VideoDeMiniFijo(indice, despues);
  if (tipo == 1) return VideoDeMisionFijo(indice, despues);
  return -1;
}

// EU 0x289C20 LoadWaitDragonMissionMinigame_Battle: recorre las dos tablas de escenas buscando (tipo, indice). El
// tipo 0 es minijuego y el indice es el +0x1C de su casilla del #DMD; para los minijuegos solo hay dos entradas en el
// ELF: antes (EU 0x473030) minijuego indice 0 -> video 0 (FD01A) y despues (EU 0x473090) minijuego indice 10 ->
// video 9 (FD08B). DS104: las 18 claves se resuelven por la clave (0x7D0..0x7E1) aunque la casilla no este cargada,
// con el indice del #DMD (0x7D4 = indice 5). -1 = el original no reproduce SFD en ese minijuego.
VideosMinijuegoIW VideosDeMinijuegoIW(const DragonMissionIW& dm, int clave) {
  int indice = -1;
  for (const CasillaDM& c : dm.casillas)
    if (c.tipo == 0 && c.clave == clave) indice = c.indice;
  if (indice < 0) indice = IndiceMinijuegoIW(clave);
  if (indice < 0) return {};
  VideosMinijuegoIW v;
  v.previo = VideoIW(dm, 0, indice, false);
  v.final = VideoIW(dm, 0, indice, true);
  return v;
}

int VideoMinijuegoIW(const DragonMissionIW& dm, int clave, bool despues) {
  const VideosMinijuegoIW v = VideosDeMinijuegoIW(dm, clave);
  return despues ? v.final : v.previo;
}

// EU 0x001FC660 Audio_PickRandomVoiceVariant: el indice se acota a 0..0x10; cada fila son 2 bytes y hay dos bloques
// de 0x22 (masculino y femenino) en la tabla del ELF (EU VA 0x4948A0; USA 0x4940A0, mismos bytes). Cuenta hasta 4
// variantes validas (byte >= 0) y devuelve una al azar; con 0 devuelve -1 y con 1, esa. El original usa Memory()
// (aqui std::rand). La tabla se localiza por su firma REAL (la de 0x4948A0; la firma vieja caia 0x80 B antes, en la
// tabla de capsulas de 0x494820, y devolvia valores de otra tabla: por eso la variante elegida no sonaba).
int ElegirVarianteVozIW(int id, bool femenina) {
  id = std::clamp(id, 0, 0x10);
  static std::vector<uint8_t> tabla;
  static bool cargada = false;
  if (!cargada) {
    cargada = true;
    const std::vector<uint8_t> elf = LeerElf(BuscarIW());
    static const uint8_t kFirma[22] = {0x13, 0xFF, 0x15, 0xFF, 0x02, 0xFF, 0x09, 0xFF, 0x01, 0xFF, 0x00,
                                       0xFF, 0x05, 0xFF, 0x04, 0xFF, 0x03, 0xFF, 0x0F, 0xFF, 0x08, 0xFF};
    if (elf.size() > 0x100) {
      const auto it = std::search(elf.begin(), elf.end(), std::begin(kFirma), std::end(kFirma));
      if (it != elf.end() && size_t(std::distance(elf.begin(), it)) + 0x44 <= elf.size())
        tabla.assign(it, it + 0x44);
    }
    REXLOG_INFO("dbz3 iw: tabla de variantes de voz (EU 0x4948A0): {}", tabla.empty() ? "no encontrada" : "2x17 filas");
  }
  if (tabla.size() < 0x44) return -1;
  const int8_t* p = reinterpret_cast<const int8_t*>(tabla.data()) + id * 2 + (femenina ? 0x22 : 0);
  int n = 0;
  while (n < 4 && p[n] >= 0) ++n;
  if (n < 1) return -1;
  if (n == 1) return p[0];
  return p[std::rand() % n];
}

// EU 0x001FCE00 AudioFadeMainFunc / EU 0x001FCAE0 s_ADX_FADE: +0x7c6 (la "variante" de Audio_PickRandomVoiceVariant)
// NO es una voz: indexa la tabla de temas de batalla del ELF (puntero en EU 0x44E3EC -> array EU 0x44E120, USA
// 0x44D920; 40 entradas de 32 bits, 0xFFFFFFFF = sin tema). s_ADX_FADE recibe ese numero como pista de ADX_CMN.
int PistaTemaBatallaIW(int variante) {
  static std::vector<uint32_t> pistas;
  static bool cargada = false;
  if (!cargada) {
    cargada = true;
    const std::vector<uint8_t> elf = LeerElf(BuscarIW());
    static const uint8_t kFirma[84] = {
        34, 0, 0, 0, 35, 0, 0, 0, 36, 0, 0, 0, 37, 0, 0, 0, 38, 0, 0, 0, 39, 0, 0, 0, 40, 0, 0, 0, 41, 0, 0, 0,
        42, 0, 0, 0, 43, 0, 0, 0, 79, 0, 0, 0, 28, 0, 0, 0, 29, 0, 0, 0, 30, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF,
        31, 0, 0, 0, 32, 0, 0, 0, 33, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 49, 0, 0, 0, 50, 0, 0, 0};
    if (elf.size() > 0x100) {
      const auto it = std::search(elf.begin(), elf.end(), std::begin(kFirma), std::end(kFirma));
      if (it != elf.end() && size_t(std::distance(elf.begin(), it)) + 160 <= elf.size()) {
        pistas.resize(40);
        std::memcpy(pistas.data(), &*it, 160);
      }
    }
    REXLOG_INFO("dbz3 iw: tabla de temas de batalla (EU 0x44E120): {}", pistas.empty() ? "no encontrada" : "40 pistas");
  }
  if (variante < 0 || variante >= int(pistas.size())) return -1;
  const uint32_t p = pistas[size_t(variante)];
  return p == 0xFFFFFFFFu ? -1 : int(p);
}

// El alta del combate de mision (EU 0x20E860 -> 0x20E630) sortea la variante (EU 0x1FC660) y guarda en +0x7c6 el
// indice de la lista de temas de batalla; AudioFadeMainFunc (EU 0x1FCE00) lo convierte en la pista de ADX_CMN.
// El port guarda la pista elegida para que Lanzar() la reproduzca durante el combate (B3 no trae musica de pelea).
static int g_tema_batalla_iw = -1;
int ElegirTemaBatallaIW(int id, bool femenina) {
  const int variante = ElegirVarianteVozIW(id, femenina);
  const int pista = PistaTemaBatallaIW(variante);
  g_tema_batalla_iw = pista;
  REXLOG_INFO("dbz3 iw ficha: variante {} del jugador {} (EU 0x1FC660) -> tema de batalla ADX_CMN {} (EU 0x1FCE00)",
              variante, id, pista);
  return pista;
}
int TemaBatallaIW() { return g_tema_batalla_iw; }

// EU 0x0018B138 s_E1122604_mwPlyPause_handle_is_in: pausa/reanuda el reproductor Sofdec. El original exige que este
// abierto (FUN_0018cd28 == 1), comprueba el byte de estado +0x82, es idempotente y al cambiar actualiza los dos
// canales (+0x518/+0x53c) y el byte. Aqui el estado es el de la escena de la historia y se aplica al reproductor real
// (video_sfd.cpp: congela imagen, audio y subtitulos), que es lo que hace FUN_001a1e30 en el original.
bool PausaPeliculaIW(bool pausar) {
  static bool pausado = false;
  if (pausado == pausar) return false;
  pausado = pausar;
  const bool real = dbz3::video::Pausar(pausar);
  REXLOG_INFO("dbz3 iw historia: mwPlyPause {} (EU 0x18B138; byte +0x82 = {}, reproductor {})", pausar ? "pausa" : "reanuda",
              pausar ? 1 : 0, real ? "pausado" : "sin SFD");
  return true;
}

// Cobertura de la historia (DS76): recorre las 6 sagas y sus 96 misiones del #DMD + las 105 de Fighter's Road y
// comprueba, con los datos del ELF/AFS, que cada una tiene ficha, combate (personajes mapeados o motivo), escena si
// la tabla la define, premio de capsula presente en Capsules_SCDindexes y, por saga, esferas y eventos de desbloqueo
// con su sprite del #AMA. Solo registra el recuento; no cambia el estado.
void RegistrarCoberturaIW(const DragonMissionIW& dm, const std::vector<MisionTablaIW>& tabla) {
  if (tabla.empty()) {
    REXLOG_WARN("dbz3 iw cobertura: sin tabla de misiones del ELF; no se puede comprobar la historia");
    return;
  }
  std::map<int, const CasillaDM*> por_mision;
  int minis = 0, minis_sin_titulo = 0, esferas = 0, esferas_ok = 0, eventos = 0, eventos_ok = 0;
  for (const CasillaDM& c : dm.casillas) {
    if (c.mision > 0) por_mision[c.mision] = &c;
    if (c.tipo == 0) {
      ++minis;
      const int im = c.clave - 0x7D0;
      if (im < 0 || im >= int(dm.titulos_mini.size()) || !dm.titulos_mini[size_t(im)]) ++minis_sin_titulo;
    }
    if (c.tipo == 2) {
      ++esferas;
      if (c.indice >= 0 && c.indice < 22) ++esferas_ok;
    }
  }
  for (const CasillaDM& e : dm.eventos) {
    ++eventos;
    if (ObjetoEventoIW(e) >= 0) ++eventos_ok;
  }
  int sin_ficha = 0, sin_casilla = 0, sin_caps = 0, caps = 0, caps_fuera = 0, sin_pj = 0, con_escena = 0;
  std::string faltan_casilla, faltan_caps;
  for (int n = 1; n <= kMisiones; ++n) {
    if (n > int(tabla.size())) {
      ++sin_ficha;
      continue;
    }
    const MisionTablaIW& m = tabla[size_t(n - 1)];
    if (!por_mision.count(n)) {
      ++sin_casilla;
      faltan_casilla += (faltan_casilla.empty() ? "" : ",") + std::to_string(n);
    }
    bool tiene_caps = false;
    for (int k = 0; k < 3; ++k) {
      if (m.caps[k] <= 0) continue;
      tiene_caps = true;
      ++caps;
      if (!CapsulaEnTablaIW(m.caps[k])) {
        ++caps_fuera;
        faltan_caps += (faltan_caps.empty() ? "" : ",") + std::to_string(m.caps[k]);
      }
    }
    if (!tiene_caps) ++sin_caps;
    if (IWaB3(m.jugador) < 0 || IWaB3(m.rival) < 0) ++sin_pj;
    if (VideoIW(dm, 1, n - 1, false) >= 0 || VideoIW(dm, 1, n - 1, true) >= 0) ++con_escena;
  }
  int road = 0, road_eventos = 0, road_eventos_ok = 0, road_sin_pj = 0;
  for (const CasillaDM& c : dm.casillas_road)
    if (c.mision > 0) ++road;
  for (const CasillaDM& e : dm.eventos_road) {
    ++road_eventos;
    if (ObjetoEventoIW(e) >= 0) ++road_eventos_ok;
  }
  for (const MisionTablaIW& m : tabla)
    if (m.numero > kMisiones && IWaB3(m.rival) < 0) ++road_sin_pj;
  int por_saga[6] = {};
  for (const CasillaDM& c : dm.casillas)
    if (c.mision > 0 && c.saga >= 0 && c.saga < 6) ++por_saga[c.saga];
  const int caps_filas = int(g_caps_iw.size());
  REXLOG_INFO("dbz3 iw cobertura por saga (Saiyan/Freezer/Cell/Bu/GT/Otra): {}/{}/{}/{}/{}/{} misiones", por_saga[0],
              por_saga[1], por_saga[2], por_saga[3], por_saga[4], por_saga[5]);
  REXLOG_INFO("dbz3 iw cobertura: {} registros de mision ({} DM + {} Road); DM: {} casillas con ficha, {} sin casilla ({}), "
              "{} con escena SFD, premios {} capsulas ({} fuera de Capsules_SCDindexes [{}], {} sin capsula por diseno), "
              "{} misiones con personaje sin mapear; {} minijuegos ({} sin titulo), {} esferas ({} indices validos; se "
              "marcan en iw_esferas), {} eventos tipo 3/4 ({} con sprite #AMA); Road: {} casillas, {} eventos ({} con "
              "sprite), {} rivales sin mapear; Capsules_SCDindexes: {} filas",
              int(tabla.size()), kMisiones, int(tabla.size()) - kMisiones, int(por_mision.size()), sin_casilla,
              faltan_casilla, con_escena, caps, caps_fuera, faltan_caps, sin_caps, sin_pj, minis, minis_sin_titulo, esferas,
              esferas_ok, eventos, eventos_ok, road, road_eventos, road_eventos_ok, road_sin_pj, caps_filas);
  if (sin_ficha || sin_casilla || caps_fuera)
    REXLOG_WARN("dbz3 iw cobertura: faltan fichas ({}) o casillas ({}) o capsulas del premio ({})", sin_ficha, sin_casilla,
                caps_fuera);
}

bool LeerDragonMission(const std::filesystem::path& iw, DragonMissionIW& out, std::string& error) {
  // EU 0x300CC0 SkillEdit_InitScreen: el alta del mapa de Dragon Mission (reserva el contexto, abre las carpetas CMN,
  // copia la posicion del Goku y fija el modo). Aqui: el paquete del mapa de DATA_CMN 1093, sus graficos y sus videos.
  out = DragonMissionIW{};
  const std::vector<uint8_t> elf = LeerElf(iw);
  out.pal50 = elf.size() == 3786800;  // SLES_553.47, misma revision reconocida por iw_trad_bucle
  g_caps_iw = LeerTablaCapsulasIW(elf);
  REXLOG_INFO("dbz3 misiones: iw: Capsules_SCDindexes {} filas (GeneralCapsuleProperties EU 0x2ACA10)", g_caps_iw.size());
  AfsPs2 usa, cmn;
  if (!usa.Abrir(iw, "DATA_USA.AFS") || !cmn.Abrir(iw, "DATA_CMN.AFS")) {
    error = "sin DATA_USA.AFS o DATA_CMN.AFS en " + iw.string();
    return false;
  }
  CargarHabilidadesIW(cmn.Entrada(1127));
  g_deseos_iw.clear();
  const auto deseos = cmn.Entrada(967);
  if (deseos.size() == 127 * 4 && !U32(deseos, 0))
    for (size_t i = 0; i < 127; ++i) g_deseos_iw.push_back(int(U32(deseos, i * 4)));
  REXLOG_INFO("dbz3 iw habilidades: lista de deseos CMN967: {} IDs", g_deseos_iw.size());
  // Tabla del ejecutable del jugador, reconocida por los primeros siete IDs.
  // No se reparte una copia ni se confunde el índice del menú con el ID.
  for (size_t p = 0; p + 29 * 4 <= elf.size(); p += 4) {
    if (U32(elf, p) || U32(elf, p + 4) != 44 || U32(elf, p + 8) != 2 ||
        U32(elf, p + 12) != 3 || U32(elf, p + 16) != 4 || U32(elf, p + 20) != 6 || U32(elf, p + 24) != 7) continue;
    bool valida = true;
    for (size_t i = 0; i < 29; ++i) valida = valida && U32(elf, p + i * 4) <= 100;
    if (!valida) continue;
    for (size_t i = 0; i < 29; ++i) out.ids_mini[i] = int(U32(elf, p + i * 4));
    if (p >= 0x3A0) for (size_t i = 0; i < 8; ++i) g_tipos_ranura_iw[i] = int(U32(elf, p - 0x3A0 + i * 4));
    if (p >= 0x440 && U16(elf, p - 0x440 + 22) == 1513)
      for (size_t i = 0; i < 57; ++i) out.skill_bancos[i] = U16(elf, p - 0x440 + i * 2);
    if (p >= 0x2F0 && U32(elf, p - 0x2F0) == 149)
      for (size_t i = 0; i < 9; ++i) g_skill_filas[i] = int(U32(elf, p - 0x2F0 + i * 4));
    const size_t verdes = p == 0x37DC80 ? 0x37C160 : p == 0x37D4D0 ? 0x37B960 : 0;
    if (verdes && verdes + 0x80 + 57 * 2 <= elf.size() && U16(elf, verdes) == 1174 && U16(elf, verdes + 0x80) == 1216)
      for (size_t k = 0; k < 2; ++k) for (size_t i = 0; i < 57; ++i)
        g_verdes_iw[k][i] = U16(elf, verdes + k * 0x80 + i * 2);
    REXLOG_INFO("dbz3 iw seleccion: 29 IDs de personaje del ELF en {:#x}", p);
    break;
  }
  auto todas = [](const std::vector<uint8_t>& amt) {
    std::vector<Imagen> v;
    for (int j = 0, n = CuantasAmt(amt); j < n; ++j) v.push_back(TexturaAmt(amt, j));
    return v;
  };
  const std::vector<uint8_t> b334 = usa.Entrada(334), b333 = usa.Entrada(333);
  const std::vector<uint8_t> mapas = HijoAmb(b334, 3);
  // Insignias de las misiones: #DMD +0x10 (30..87) -> objeto 40 + 2*(v-30) del #AMA 334/4 -> textura de su pista 1.
  // La tabla kInsignia queda como respaldo; se comprueba al cargar (58/58) y se registra.
  const std::vector<uint8_t> ama4 = HijoAmb(b334, 4);
  // DS62: datos del motor de sprites (334/2 mapa/nubes/globo y 334/4 insignias). Se copian al cargar; el estado de
  // los Pool se rehace en la primera pintura (CargarAma) y al entrar al mapa (ReiniciarAmaMapa).
  g_ama_mapa_datos = HijoAmb(b334, 2);
  g_ama_historia_datos = ama4;
  g_ama_cargada = false;
  g_ama_mapa = AmaMapaEstado{};
  g_ama_hist = AmaHistEstado{};
  std::vector<int> insignia;
  insignia.reserve(58);
  int insignia_ok = 0;
  for (int k = 0; k < 58; ++k) {
    insignia.push_back(TexturaObjetoAma(ama4, 40 + 2 * k));
    if (insignia[size_t(k)] == kInsignia[k]) ++insignia_ok;
  }
  REXLOG_INFO("dbz3 misiones: iw: insignias del #DMD: {}/58 coinciden con el #AMA 334/4 (objeto 40+2*(v-30))", insignia_ok);
  auto icono_de = [&](uint32_t cara) {
    if (cara < 30 || cara >= 88) return -1;
    const int k = int(cara) - 30;
    return insignia[size_t(k)] >= 0 ? insignia[size_t(k)] : kInsignia[k];
  };
  constexpr int kPiezas[4][4] = {{9, 10, 11, 12}, {22, 23, 24, 25}, {48, 49, 50, 51}, {32, 33, 34, 35}};
  for (int m = 0; m < 4; ++m)
    for (int i = 0; i < 4; ++i) out.piezas[m][i] = TexturaAmt(mapas, kPiezas[m][i]);
  out.hud.resize(size_t(std::max(CuantasAmt(mapas), 0)));
  // Nubes del mapa (t03..t08 de 334/3): las anima el #AMA 334/2 (objetos 0/60/112/120) via ama::Pool en DibujarFondo.
  for (int k = 3; k <= 8; ++k)
    if (k < int(out.hud.size())) out.hud[size_t(k)] = TexturaAmt(mapas, k);
  std::vector<int> hud = {kRobot, kGloboMapa, kFlechas, kCifrasRosa, kBarraBolas, kBolas, kClear};
  hud.insert(hud.end(), std::begin(kNombreSaga), std::end(kNombreSaga));
  hud.insert(hud.end(), std::begin(kBulma), std::end(kBulma));
  for (int k : hud) {
    if (k < int(out.hud.size()) && !out.hud[size_t(k)]) out.hud[size_t(k)] = TexturaAmt(mapas, k);
  }
  const std::vector<uint8_t> amt_iconos = HijoAmb(b334, 5);
  out.iconos = todas(amt_iconos);
  // 334/5 t71 y t94 son PSMCT32 (psm=0): sin esto, el arte de los eventos 0x8DA/0x8DC saldria vacio.
  for (int k = 0; k < int(out.iconos.size()); ++k)
    if (!out.iconos[size_t(k)]) out.iconos[size_t(k)] = Textura32Amt(amt_iconos, k);
  out.goku = Escala2x(Escala2x(De(out.iconos, kGokuMapa)));
  out.frases = todas(HijoAmb(b334, 6));
  out.ui = todas(HijoAmb(b334, 1));
  for (auto& paginas : out.detalles_extra) paginas.clear();
  if (REXCVAR_GET(dbz3_iw_ficha_paginas)) {
    // Mismo AFS localizado que la ficha. Descarta la serie incompleta antes
    // que desplazar indices mostrando la pagina de otra instruccion.
    int total = 0;
    for (size_t i = 0; i < out.detalles_extra.size(); ++i) {
      auto& paginas = out.detalles_extra[i];
      const auto desc = HijoAmb(usa.Entrada(132 + i), 0);
      const int hojas = CuantasAmt(desc);
      if (hojas < 2 || hojas > 16) continue;
      for (int j = 1; j < hojas; ++j) {
        auto pagina = TexturaAmt(desc, j);
        if (!pagina) { paginas.clear(); break; }
        paginas.push_back(std::move(pagina));
      }
      total += int(paginas.size());
    }
    REXLOG_INFO("dbz3 iw ficha: {} paginas adicionales de entrenamiento", total);
  }
  out.previo_raditz = TexturaAmt(HijoAmb(cmn.Entrada(1094), 0), 0);
  g_ficha_reposo.clear();
  if (g_ficha_obra.Cargar(HijoAmb(b334, 0))) {
    ActivarFxHeredadosIW(g_ficha_obra);
    for (const int grupo : {3, 7, 9, 10, 11, 19, 21, 24, 27, 30, 33, 36, 39, 42, 45, 50, 54, 57, 60, 63, 69, 71, 73, 81, 84, 87, 111, 117}) {
      if (grupo >= 54 && grupo <= 63 && !REXCVAR_GET(dbz3_iw_ficha_paginas)) continue;
      const bool combate = grupo < 19 || grupo == 69 || grupo == 71 || grupo == 73 || grupo == 111;
      if (combate && !REXCVAR_GET(dbz3_iw_ficha_paneles)) continue;
      if (uint32_t(grupo) >= g_ficha_obra.NumObjetos()) continue;
      auto arbol = ama::CrearArbol(g_ficha_obra, g_ficha_obra.Objeto(uint32_t(grupo)));
      // 3 y 7 ya son los paneles en reposo; 10 (caja de la marca) entra desde la izquierda.
      ama::MarcarArbol(arbol, grupo == 10 ? float(std::max(1u, ama::MaxCuadros(arbol)) - 1) : 0.f);
      ama::Contexto ctx;
      if (arbol.raiz >= 0) ama::ActualizarNodo(arbol, arbol.raiz, ctx, g_ficha_reposo[grupo]);
    }
  }
  out.road = todas(HijoAmb(b333, 0));
  // DS55: arte de las pantallas que faltaban, del AFS del jugador y con los mismos lectores (#AMT directo).
  // 65 = Warrior's Room / Skill Edit (fondo 600x450, marcos, frascos de capsula y el Shenron de los deseos);
  // 370 = opciones (rotulo de brillo y deslizador); 62 = frases del deseo de Shenron (una textura por indice).
  out.sala = todas(usa.Entrada(65));
  out.tienda_dialogos = todas(usa.Entrada(107));
  out.tienda_nombres = usa.Entrada(1483);
  out.skill_ui = todas(usa.Entrada(372));
  g_skill_reposo.clear();
  if (g_skill_obra.Cargar(usa.Entrada(371))) {
    ActivarFxHeredadosIW(g_skill_obra);
    for (const int grupo : {2, 8, 17, 23, 32, 35, 38, 41}) {
      if (uint32_t(grupo) >= g_skill_obra.NumObjetos()) continue;
      auto arbol = ama::CrearArbol(g_skill_obra, g_skill_obra.Objeto(uint32_t(grupo)));
      ama::MarcarArbol(arbol, 0);
      ama::Contexto ctx;
      ama::ActualizarNodo(arbol, arbol.raiz, ctx, g_skill_reposo[grupo]);
      if (grupo == 41) for (const auto& n : arbol.nodos) {
        if (n.seg < 0 || !g_skill_obra.Seg(n.seg).TieneRect()) continue;
        std::copy_n(g_skill_obra.Seg(n.seg).rect, 4, g_skill_rect_nombre.begin());
        break;
      }
    }
    REXLOG_INFO("dbz3 iw capsulas: bandeja nativa AMA371/AMT372, {} grupos; banco Piccolo {}",
                g_skill_reposo.size(), out.skill_bancos[11]);
  }
  out.opciones = todas(usa.Entrada(370));
  out.deseos = todas(usa.Entrada(62));
  REXLOG_INFO("dbz3 misiones: iw: pantallas DS55: sala {} texturas (DATA_USA 65), opciones {} (370), deseos {} (62)",
              out.sala.size(), out.opciones.size(), out.deseos.size());
  for (int i = 0; i < 18; ++i)   // s1 F04.3: titulos de los 18 minijuegos (0x7D0..0x7E1)
    out.titulos_mini.push_back(TexturaAmt(HijoAmb(usa.Entrada(size_t(kTituloMini0 + i)), 1), 0));
  // #DMD del mapa de Dragon Mission: el hijo con esa marca de DATA_CMN 1093 (el 11 en USA)
  const std::vector<uint8_t> e = cmn.Entrada(1093);
  std::vector<uint8_t> d;
  for (uint32_t c = 0; c < 32 && d.empty(); ++c) {
    std::vector<uint8_t> h = HijoAmb(e, c);
    if (h.size() >= 0x14 && std::memcmp(h.data(), "#DMD", 4) == 0) d = std::move(h);
  }
  const uint32_t n = d.size() >= 0x14 ? std::min<uint32_t>(U32(d, 8), 1024) : 0;
  g_dmd_raw = d;                         // iw-mapa: crudo para el espejo del interprete
  g_scd_raw = cmn.Entrada(1127);         // #SCD de capsulas (prerrequisitos de desbloqueo)
  // Recuento por tipo del #DMD (RE 2026-10-25): la copia USA trae 149 registros = 18 minijuegos (0), 96 misiones (1),
  // 22 marcas de Bola/esfera (2, +0x1C = 0..21), 5 eventos tipo 3 (claves 0x8D0-0x8D4, una por saga 1..5) y 8 tipo 4
  // (0x8D5-0x8DC). Los tipos 3-4 son los desbloqueos de guion: no los elige el cursor (Story_SpawnSpriteNode 0x31B770
  // solo da el bit 0x2 a los tipos 0-2 y Story_PickObjectAtCursor 0x2F8200 lo exige) y su puesta en escena al entrar al
  // mapa es _StartUnlock___Func (EU 0x2F8830: pan, sonido y 420 cuadros solo el tipo 3). El efecto de cada clave lo
  // da Capsule_UpdateUnlockFlags con la marca 0x01 (no hay guion: «MMI2» es memset); el port apunta la clave.
  int n_mini = 0, n_bolas = 0, n_eventos = 0;
  std::string claves_evento;
  for (uint32_t i = 0; i < n && 0x10 + 4 * size_t(i + 1) <= d.size(); ++i) {
    const uint32_t o = U32(d, 0x10 + 4 * size_t(i));
    if (size_t(o) + 0x28 > d.size()) continue;
    const uint32_t cara = U32(d, o + 0x10), tipo = U32(d, o + 0x18), clave = U32(d, o + 0x20);
    CasillaDM c;
    c.fila = int(i);
    c.tipo = int(tipo);
    c.clave = int(clave);
    c.saga = int(U32(d, o + 0x04));
    c.x = float(U32(d, o + 0x08));
    c.y = float(U32(d, o + 0x0C));
    c.indice = int(U32(d, o + 0x1C));
    c.cara = int(cara & 0xFFFF);
    c.extra = int(U32(d, o + 0x14));
    if (tipo == 1 && clave > 0x7E1 && clave <= 0x7E1 + kMisiones) {
      c.mision = int(clave - 0x7E1);
      c.icono = icono_de(cara);
    } else if (tipo == 0) {
      c.icono = kInterrogante;   // minijuego (frente P4)
      if (size_t(o) + 0x49 <= d.size()) std::copy_n(d.begin() + o + 0x2C, 29, c.personajes.begin());
      ++n_mini;
    } else if (tipo == 2) {
      c.icono = kEsfera;
      ++n_bolas;
    } else {
      // Tipos 3/4: desbloqueos de guion. Van a su lista (fuera del cursor y de Cas()) y al entrar al mapa se hace su
      // puesta en escena (_StartUnlock___Func). RE 2026-10-25: Story_SpawnSpriteNode (EU 0x31B770) solo da el bit 0x2
      // a los tipos 0-2 y Story_PickObjectAtCursor (EU 0x2F8200) lo exige, asi que no son elegibles con el cursor.
      ++n_eventos;
      claves_evento += (claves_evento.empty() ? "" : ",") + std::to_string(clave);
      if (c.saga >= 0 && c.saga < 6) out.eventos.push_back(c);
      continue;
    }
    if (c.saga >= 0 && c.saga < 6 && c.x <= 1280 && c.y <= 960) out.casillas.push_back(c);
  }
  if (n) {
    REXLOG_INFO("dbz3 misiones: iw: #DMD 1093 {} registros: {} misiones, {} minijuegos, {} marcas de Bola, {} eventos "
                "tipo 3/4 (claves {}) con escena de desbloqueo", n, n - n_mini - n_bolas - n_eventos, n_mini, n_bolas,
                n_eventos, claves_evento);
  }
  // Fighter's Road: #DMD de DATA_CMN 1092 (mismo formato; claves 0x867.. = combates 97..201) y sus frases (333/2)
  {
    const std::vector<uint8_t> e2 = cmn.Entrada(1092);
    std::vector<uint8_t> d2;
    for (uint32_t c = 0; c < 32 && d2.empty(); ++c) {
      std::vector<uint8_t> h = HijoAmb(e2, c);
      if (h.size() >= 0x14 && std::memcmp(h.data(), "#DMD", 4) == 0) d2 = std::move(h);
    }
    const uint32_t n2 = d2.size() >= 0x14 ? std::min<uint32_t>(U32(d2, 8), 1024) : 0;
    g_dmd_road_raw = d2;   // iw-mapa
    for (uint32_t i = 0; i < n2 && 0x10 + 4 * size_t(i + 1) <= d2.size(); ++i) {
      const uint32_t o = U32(d2, 0x10 + 4 * size_t(i));
      if (size_t(o) + 0x28 > d2.size()) continue;
      const uint32_t cara = U32(d2, o + 0x10), tipo2 = U32(d2, o + 0x18), clave = U32(d2, o + 0x20);
      if (tipo2 == 3 || tipo2 == 4) {   // el unico evento de Fighter's Road (fila 105, clave 0x8CF)
        CasillaDM e;
        e.fila = int(i);
        e.tipo = int(tipo2);
        e.clave = int(clave);
        e.saga = int(U32(d2, o + 0x04));
        e.x = float(U32(d2, o + 0x08));
        e.y = float(U32(d2, o + 0x0C));
        e.cara = int(cara & 0xFFFF);
        e.extra = int(U32(d2, o + 0x14));   // 0x75 (117): menu de Story_MapDrawMenu tras el destello del Road
        out.eventos_road.push_back(e);
        continue;
      }
      if (tipo2 != 1 || clave < 0x867 || clave > 0x866 + uint32_t(kRegistros - kMisiones)) continue;
      CasillaDM c;
      c.fila = int(i);
      c.clave = int(clave);
      c.mision = kMisiones + int(clave - 0x866);
      c.saga = int(U32(d2, o + 0x04));
      c.x = float(U32(d2, o + 0x08));
      c.y = float(U32(d2, o + 0x0C));
      c.icono = icono_de(cara);
      if (c.saga >= 0 && c.saga < 4 && c.x <= 1280 && c.y <= 960) out.casillas_road.push_back(c);
    }
    out.frases_road = todas(HijoAmb(b333, 2));
  }
  int misiones = 0;
  for (const auto& c : out.casillas) misiones += c.mision > 0;
  if (misiones == 0 || !out.piezas[0][0] || out.iconos.size() <= size_t(kGokuMapa)) {
    error = "Dragon Mission: sin #DMD 1093, mapa o iconos (" + std::to_string(misiones) + " misiones en el mapa)";
    return false;
  }
  // escenas de la historia: tablas del ELF y subtitulos de cada video (si faltan, el mapa sigue sin ellas)
  out.escenas = LeerEscenas(elf);
  out.raiz = iw;
  constexpr char kPrimero[] = "/USR/FD01A.sfd";   // nombres de los videos: tabla del ELF de 0x100 B por video
  const auto it = std::search(elf.begin(), elf.end(), kPrimero, kPrimero + sizeof(kPrimero) - 1);
  for (size_t o = size_t(it - elf.begin()), v = 0; it != elf.end() && v < size_t(kVideos) && o + 0x100 <= elf.size();
       ++v, o += 0x100)
    out.videos.emplace_back(reinterpret_cast<const char*>(&elf[o]), strnlen(reinterpret_cast<const char*>(&elf[o]), 0x100));
  if (!out.escenas.empty()) {
    for (int v = 0; v < kVideos; ++v) out.subtitulos.push_back(todas(usa.Entrada(size_t(kSubtitulos + v))));
  }
  // DS104: tabla derivada de videos de minijuego, con las 18 claves del #DMD 1093. Las tablas del ELF solo definen
  // tipo 0 para los indices 0 (FD01A, antes) y 10 (FD08B, despues); los otros 16 no reproducen SFD en el original.
  {
    std::string con_sfd, sin_sfd;
    int con = 0;
    for (int clave = 0x7D0; clave <= 0x7E1; ++clave) {
      const VideosMinijuegoIW v = VideosDeMinijuegoIW(out, clave);
      const int indice = IndiceMinijuegoIW(clave);
      std::string fila = std::to_string(clave) + " idx " + std::to_string(indice);
      if (v.previo >= 0) fila += " prev " + std::to_string(v.previo);
      if (v.final >= 0) fila += " final " + std::to_string(v.final);
      if (v.previo >= 0 || v.final >= 0) {
        ++con;
        if (!con_sfd.empty()) con_sfd += " | ";
        con_sfd += fila;
      } else {
        if (!sin_sfd.empty()) sin_sfd += " ";
        sin_sfd += std::to_string(clave);
      }
    }
    REXLOG_INFO("dbz3 misiones: iw: videos de minijuego (EU 0x289C20/0x20D800; tablas 0x473030/0x473090): {} de 18 "
                "claves con SFD [{}]; sin escena en el original [{}]", con, con_sfd, sin_sfd);
  }
  // DS134: revision mision a mision. Vuelca las 10 misiones de la tabla de escenas con su pareja previa/final (o el
  // respaldo medido si el escaneo fallo) para que la cobertura de los 96 registros quede en el log.
  {
    std::string parejas;
    int con = 0;
    for (int n = 1; n <= kMisiones; ++n) {
      const int pre = VideoIW(out, 1, n - 1, false), post = VideoIW(out, 1, n - 1, true);
      if (pre < 0 && post < 0) continue;
      ++con;
      parejas += (parejas.empty() ? "" : " | ") + std::to_string(n) + ":";
      parejas += pre >= 0 ? std::to_string(pre) : "-";
      parejas += "/";
      parejas += post >= 0 ? std::to_string(post) : "-";
    }
    REXLOG_INFO("dbz3 misiones: iw: misiones con SFD (tablas EU 0x473030/0x473090): {} de 96 [{}]", con, parejas);
  }
  // DS104: cruce indice de escena -> SFD de las 22 marcas tipo 2 del #DMD (+0x1C 0..21). El cargador de peliculas
  // (Movie_OpenContext, EU 0x3393B0) usa el indice directo sobre los nombres de 0x481960 + i*0x100.
  {
    std::string cruce;
    for (const CasillaDM& c : out.casillas) {
      if (c.tipo != 2) continue;
      const int v = VideoEscenaIW(out, c.indice);
      if (v < 0) continue;
      const std::filesystem::path rel = v < int(out.videos.size()) ? std::filesystem::path(out.videos[size_t(v)])
                                                                   : std::filesystem::path();
      cruce += (cruce.empty() ? "" : ", ") + std::to_string(c.indice) + "=" + rel.filename().string();
    }
    REXLOG_INFO("dbz3 misiones: iw: 22 marcas tipo 2 (#DMD +0x1C) -> SFD por indice directo: {}", cruce);
  }
  // DS76: cobertura de las 6 sagas y de las 105 de Fighter's Road con la tabla ya leida del mismo ELF.
  std::string error_tabla;
  const std::vector<MisionTablaIW> tabla = TablaMisionesIW(elf, error_tabla);
  RegistrarCoberturaIW(out, tabla);
  return true;
}

// ---- Pantalla ----
struct PantallaDM::Cache {
  struct Tx {
    std::unique_ptr<rex::ui::ImmediateTexture> tex;
    float w = 0, h = 0;
  };
  std::map<int, Tx> m;
  std::unique_ptr<rex::ui::ImmediateTexture> terreno[4];
  bool intento[4]{};
};

ImTextureID PantallaDM::Tex(int clave, const Imagen& img, ImVec2* tam) {
  if (!tex_) tex_ = std::make_shared<Cache>();
  auto it = tex_->m.find(clave);
  if (it == tex_->m.end()) {
    Cache::Tx x;
    x.w = float(img.w);
    x.h = float(img.h);
    if (img) {
      auto* drawer = dbz3::launcher::PreviewDrawer();
      if (!drawer) return ImTextureID{};
      x.tex = drawer->CreateTexture(uint32_t(img.w), uint32_t(img.h), rex::ui::ImmediateTextureFilter::kLinear, false,
                                    img.rgba.data());
    }
    it = tex_->m.emplace(clave, std::move(x)).first;
  }
  if (tam) *tam = ImVec2(it->second.w, it->second.h);
  return it->second.tex ? reinterpret_cast<ImTextureID>(it->second.tex.get()) : ImTextureID{};
}

void PantallaDM::Imagen2(ImDrawList* dl, int clave, const Imagen& img, ImVec2 p0, ImVec2 p1, ImVec4 src, ImU32 tint) {
  ImVec2 tam;
  const ImTextureID id = Tex(clave, img, &tam);
  if (!id || tam.x <= 0 || tam.y <= 0) return;
  ImVec2 uv0(0, 0), uv1(1, 1);
  if (src.x != 0 || src.y != 0 || src.z != 0 || src.w != 0) {
    uv0 = ImVec2(src.x / tam.x, src.y / tam.y);
    uv1 = ImVec2(src.z / tam.x, src.w / tam.y);
  }
  dl->AddImage(id, p0, p1, uv0, uv1, tint);
}

// Cifras del juego alineadas a la derecha de `dcha` (centro vertical): grandes = amarillas de 334/1 t19 (24 x 44, con
// ' y " para el tiempo); si no, blancas de t22 (24 x 24, con /), o las rosadas del mapa (334/3 t18, igual). Devuelve el
// borde izquierdo.
float PantallaDM::Cifras(ImDrawList* dl, bool grandes, const std::string& s, ImVec2 dcha, float alto, const InfoDM& in,
                         bool rosa) {
  const int k = grandes ? kCifrasG : rosa ? kCifrasRosa : kCifrasB;
  const Imagen& tex = rosa && !grandes ? De(in.dm->hud, k) : De(in.dm->ui, k);
  const int base = rosa && !grandes ? 7000 : 3000;
  const float cw = 24, ch = grandes ? 44.0f : 24.0f, w = alto * cw / ch;
  float x = dcha.x;
  for (int i = int(s.size()) - 1; i >= 0; --i) {
    const char c = s[size_t(i)];
    int col = 0, fila = 0;
    float y0 = 0, hh = ch;
    if (c >= '0' && c <= '4') {
      col = c - '0';
    } else if (c >= '5' && c <= '9') {
      col = c - '5';
      fila = 1;
    } else if (grandes && (c == '\'' || c == '"')) {
      col = 5;
      y0 = c == '"' ? 22.0f : 0.0f;
      hh = 22;
    } else if (!grandes && c == '/') {
      col = 1;
      fila = 2;
    } else {
      x -= w * 0.5f;
      continue;
    }
    const ImVec2 p0(x - w, dcha.y - alto * 0.5f), p1(x, dcha.y - alto * 0.5f + alto * hh / ch);
    const float sx = fila == 2 ? 36.0f : float(col) * cw;   // la "/" va tras el infinito ancho (x 40-56)
    Imagen2(dl, base + k, tex, p0, p1, ImVec4(sx, fila * ch + y0, sx + cw, fila * ch + y0 + hh));
    x -= w * 0.9f;
  }
  return x;
}

// ---- Pantallas DS55: capsulas (Skill Edit), deseos de Shenron y brillo ----
// Los premios de capsula de cada mision salen del registro de 0x60 B del ELF (+0x1E/+0x20/+0x22; LeerTablaIW) y el
// estado de cada una de `iw_cap_<mision>_<ranura>` (lo escribe GanarIW, Battle_ApplyResultRewards EU 0x28A020). No se
// inventa ninguna: si un ID no aparece en la tabla, no esta en la lista.
std::vector<PantallaDM::CapsulaIW> PantallaDM::CapsulasDeMisiones(const InfoDM& in) const {
  std::vector<CapsulaIW> v;
  if (!in.tabla) return v;
  // EU 0x2ACA10 GeneralCapsuleProperties: ID de capsula -> su ficha (registro) del juego. El original busca el ID
  // en Capsules_SCDindexes (0x319 filas de 8 u16, 16 B, del bloque de datos de arranque); el port indexa por el
  // premio de cada mision, que es la ficha de la que sale la capsula. [H] la fila de 16 B de arranque no esta en el AFS.
  std::map<int, size_t> indice;   // ID -> fila
  for (const MisionTablaIW& m : *in.tabla) {
    if (m.numero < 1 || m.numero > kMisiones) continue;   // Dragon Mission; el Road no reparte deseos
    for (int k = 0; k < 3; ++k) {
      const int id = m.caps[k];
      if (id <= 0) continue;
      const auto it = indice.find(id);
      if (it == indice.end()) {
        indice.emplace(id, v.size());
        v.push_back({id, m.numero, k, false});
      }
    }
  }
  // Estado: solo las misiones ya superadas pueden haber entregado su capsula (GanarIW); una lectura por ranura.
  for (const MisionTablaIW& m : *in.tabla) {
    if (m.numero < 1 || m.numero > std::min(in.hecho, kMisiones)) continue;
    for (int k = 0; k < 3; ++k) {
      const int id = m.caps[k];
      if (id <= 0) continue;
      if (LeerProgreso("iw_cap_" + std::to_string(m.numero) + "_" + std::to_string(k), 0) > 0) {
        const auto it = indice.find(id);
        if (it != indice.end()) v[it->second].tiene = true;
      }
    }
  }
  // Las que entrega el deseo de Shenron (mision aun no jugada): clave propia por ID.
  for (const auto& [id, fila] : indice)
    if (!v[fila].tiene) v[fila].tiene = LeerProgreso("iw_cap_id_" + std::to_string(id), 0) > 0;
  return v;
}

namespace {
int IdActivacionIW(int activacion) {
  if (activacion <= 0) return 0;
  for (const auto& c : g_caps_iw) if (c.activacion == activacion) return c.id;
  return 0;
}
// EU 0x2ABAE0: el editor usa el propietario base, también para fusiones y
// absorciones; el registro de COMBATE conserva el ID original de la misión.
int PersonaCapsulasIW(int id) {
  switch (id) {
    case 84: case 79: case 78: return 36;
    case 75: case 71: case 69: return 7;
    case 74: case 70: case 68: return 0;
    case 73: return 54;
    case 65: return 9;
    case 64: return 6;
    default: return id;
  }
}
int FamiliaCapsulaIW(int id) {
  for (const auto& c : g_caps_iw) if (c.id == id) return c.activacion - std::max(c.nivel - 1, 0);
  return -id;
}
bool EntreIW(int v, int a, int b) { return v >= a && v <= b; }
// EU 0x2E1030 + 0x2E29C0: categoría, propietario, posesión, sustitución y
// exclusiones de fusión. Son IDs de cápsula, no índices SCD ni slots B3.
bool AdmiteCapsulaIW(const PropiedadCapsulaIW& c, int personaje, int ranura, const std::array<int, 8>& equipo) {
  const int categoria = g_tipos_ranura_iw[size_t(ranura)];
  if (c.tipo != categoria || c.excluida == 4 || (c.propietario != personaje && c.propietario != 255) ||
      (EstadoCapsulaIW(c.id) & 0xF0) != 0xE0 ||
      (c.sustituta >= 0 && (EstadoCapsulaIW(c.sustituta) & 0xF0) == 0xE0)) return false;
  if (categoria <= 1 ? !EntreIW(c.id, 700, 1099) : !EntreIW(c.id, 0, 699)) return false;
  if (categoria == 0) for (size_t i = 4; i < 8; ++i)
    if (equipo[i] > 0 && FamiliaCapsulaIW(equipo[i]) == FamiliaCapsulaIW(c.id)) return false;
  auto verdes = [&](int a, int b) { return std::any_of(equipo.begin() + 4, equipo.end(),
      [&](int id) { return EntreIW(id, a, b); }); };
  auto rojas = [&](int a, int b) { return EntreIW(equipo[1], a, b) || EntreIW(equipo[2], a, b); };
  if (personaje == 0) {
    if (EntreIW(equipo[0], 379, 387) && ((categoria == 0 && EntreIW(c.id, 793, 797)) ||
        (categoria == 3 && !EntreIW(c.id, 1, 3)))) return false;
    if ((verdes(793, 797) || rojas(7, 9)) && EntreIW(c.id, 379, 387)) return false;
  } else if (personaje == 7) {
    if (EntreIW(equipo[0], 433, 441) && ((categoria == 0 && (EntreIW(c.id, 808, 810) || EntreIW(c.id, 853, 857))) ||
        (categoria == 3 && !EntreIW(c.id, 67, 69)))) return false;
    if ((verdes(808, 810) || verdes(853, 857) || rojas(70, 72)) && EntreIW(c.id, 433, 441)) return false;
  } else if (personaje == 54) {
    if (EntreIW(equipo[0], 448, 450) && ((categoria == 0 && EntreIW(c.id, 811, 812)) ||
        (categoria == 3 && !EntreIW(c.id, 85, 87)))) return false;
    if ((verdes(811, 812) || rojas(82, 84)) && EntreIW(c.id, 448, 450)) return false;
  } else if (personaje == 6) {
    if ((EntreIW(equipo[0], 424, 426) && categoria == 0 && c.id == 807) ||
        (verdes(807, 807) && EntreIW(c.id, 424, 426))) return false;
  } else if (personaje == 9) {
    if ((EntreIW(equipo[0], 457, 459) && categoria == 0 && c.id == 815) ||
        (verdes(815, 815) && EntreIW(c.id, 457, 459))) return false;
  }
  return true;
}
}  // namespace

void PantallaDM::AbrirCapsulas(const InfoDM& in) {
  const int n = Mision(in);
  if (!in.tabla || n < 1 || n > int(in.tabla->size()) || g_catalogo_iw.empty()) return;
  if (!in.road && n <= 10) return;   // EU 0x2FAD10: los entrenamientos no abren el editor
  ActualizarInventarioIW();
  const auto& m = (*in.tabla)[size_t(n - 1)];
  if (edit_mision_ != n) {
    edit_equipo_.fill(0);
    edit_preparado_ = false;
  }
  edit_mision_ = n; edit_personaje_ = PersonaCapsulasIW(m.jugador);
  edit_nombres_.clear();
  AfsPs2 nombres;
  if (nombres.Abrir(in.dm->raiz, "DATA_USA.AFS")) {
    edit_banco_comun_ = nombres.Entrada(1490);
    edit_banco_personaje_ = edit_personaje_ >= 0 && edit_personaje_ < 57 && in.dm->skill_bancos[size_t(edit_personaje_)] > 0
        ? nombres.Entrada(size_t(in.dm->skill_bancos[size_t(edit_personaje_)])) : std::vector<uint8_t>{};
  }
  std::string mascara, ids;
  for (size_t k = 0; k < 8; ++k) {
    edit_fija_[k] = m.habilidades[k] >= 0;
    edit_habilitada_[k] = k < 6 || (edit_personaje_ >= 0 && edit_personaje_ < 57 &&
        (EstadoCapsulaIW(g_verdes_iw[k - 6][size_t(edit_personaje_)]) & 0xE0) == 0xE0);
    if (edit_fija_[k]) edit_equipo_[k] = IdActivacionIW(ActivacionFijaIW(m.habilidades[k], k));
    else if (!edit_habilitada_[k]) edit_equipo_[k] = 0;
    mascara += edit_fija_[k] ? '1' : '0';
    ids += (k ? "," : "") + std::to_string(edit_equipo_[k]);
  }
  edit_sel_ = 0;
  while (edit_sel_ < 8 && (edit_fija_[size_t(edit_sel_)] || !edit_habilitada_[size_t(edit_sel_)])) ++edit_sel_;
  edit_tab_ = 0;
  edit_cambiado_ = false;
  edit_aviso_ = g_habilidades_validas ? std::string() :
      std::string(T::T("no se pudo guardar ", "could not save ")) + "iw_habilidades.toml";
  edit_abierto_ = true;
  REXLOG_INFO("dbz3 iw capsulas: Skill Edit mision {}, personaje {}, fijas {}, equipo {} (EU 0x2FAD10)",
              n, m.jugador, mascara, ids);
}

const Imagen& PantallaDM::NombreCapsula(int id) {
  auto [it, nuevo] = edit_nombres_.try_emplace(id);
  if (nuevo && id > 0) {
    const auto& banco = id >= 700 ? edit_banco_comun_ : edit_banco_personaje_;
    if (banco.size() >= 0x20) {
      const int primero = int(U32(banco, 0x18));
      if (id >= primero && id - primero < CuantasAmt(banco)) it->second = TexturaAmt(banco, id - primero);
    }
  }
  return it->second;
}

// EU 0x2B1220 CapsulePick_Start_LoadCmnFiles
void PantallaDM::AbrirShenron(const InfoDM& in) {
  (void)in;
  if (g_deseos_iw.size() != 127 || g_catalogo_iw.empty() || !g_habilidades_validas) {
    shenron_fase_ = -1;
    REXLOG_WARN("dbz3 iw shenron: sin lista CMN967 o inventario valido; no se inventa un premio");
    return;
  }
  ActualizarInventarioIW();
  // EU 0x280990: índices 1..126 de CMN967, no las técnicas de las misiones
  // ni todas las fichas del #SCD. Los huecos a cero son 100000 zení.
  std::vector<CapsulaIW> libres;
  for (size_t i = 1; i < g_deseos_iw.size(); ++i) {
    const int id = g_deseos_iw[i];
    if (g_estado_iw.count(id) && (EstadoCapsulaIW(id) & 0xE0) != 0xE0)
      libres.push_back({id, 0, int(i), false});
  }
  shenron_3_.clear();   // el original limpia los tres destinos (+0x14/+0x18/+0x1c = 0)
  std::mt19937 rng{std::random_device{}()};
  // EU 0x280990 CapsuleSelect_PickRandomThree_
  while (!libres.empty() && shenron_3_.size() < 3) {
    const size_t i = rng() % libres.size();
    shenron_3_.push_back(libres[i]);
    libres.erase(libres.begin() + std::ptrdiff_t(i));
  }
  const size_t elegidas = shenron_3_.size();
  while (shenron_3_.size() < 3) shenron_3_.push_back({0, 0, 0, false});
  shenron_sel_ = 0;
  shenron_t_ = 0;
  // El original configura y muestra la pantalla aunque queden menos de tres capsulas (AMA_MenuScreenShowUp_ y
  // +0x10 = 3): tambien con cero. Antes el port dejaba la fase cerrada si no habia ninguna.
  shenron_fase_ = 0;
  std::string ids;
  for (const CapsulaIW& c : shenron_3_) ids += (ids.empty() ? "" : ",") + std::to_string(c.id);
  REXLOG_INFO("dbz3 iw shenron: CapsulePick_Start_LoadCmnFiles (EU 0x2B1220): {} capsulas {} de {} libres",
              elegidas, ids, libres.size() + elegidas);
}

// Skill Edit: ocho posiciones con máscara fija del registro de misión y selección
// del inventario #SCD real. El guardado añadido no reinterpreta iw_cap_* como posesión.
PantallaDM::Accion PantallaDM::PantallaCapsulas(ImDrawList* dl, const ImGuiIO& io, float t, uint16_t pulsado,
                                                const InfoDM& in) {
  const auto a = AreaMapa(io);
  // La bandeja de misión NO es Warrior's Room65: usa AMA371 y AMT372
  // sobre la ficha. El motor AMA compartido resuelve posición, escala y giro.
  FichaMinijuego(dl, io, t, 0, in);
  if (edit_tab_ == 0) {
    if (pulsado & (kUp | kDown)) {
      const int antes = edit_sel_, dir = pulsado & kUp ? -1 : 1;
      do { edit_sel_ = (edit_sel_ + dir + 9) % 9; }
      while (edit_sel_ != 8 && (edit_fija_[size_t(edit_sel_)] || !edit_habilitada_[size_t(edit_sel_)]));
      REXLOG_INFO("dbz3 iw capsulas: cursor de bandeja {} -> {}", antes, edit_sel_);
    }
    if ((pulsado & kA) && edit_sel_ < 8) {
      if (edit_fija_[size_t(edit_sel_)] || !edit_habilitada_[size_t(edit_sel_)] || !g_habilidades_validas) {
        REXLOG_INFO("dbz3 iw capsulas: posicion {} protegida (fija {}, habilitada {})", edit_sel_,
                    edit_fija_[size_t(edit_sel_)], edit_habilitada_[size_t(edit_sel_)]);
      } else {
        edit_opciones_ = {0};
        for (const auto& c : g_catalogo_iw)
          if (AdmiteCapsulaIW(c, edit_personaje_, edit_sel_, edit_equipo_)) edit_opciones_.push_back(c.id);
        edit_candidato_ = 0;
        edit_tab_ = 1;
        REXLOG_INFO("dbz3 iw capsulas: posicion {}: {} opciones poseidas (EU 0x2E29C0)", edit_sel_, edit_opciones_.size() - 1);
      }
    }
    if ((pulsado & kB) || ((pulsado & kA) && edit_sel_ == 8)) {
      bool guardado = true;
      if (edit_cambiado_) {
        guardado = GuardarHabilidadesIW();
        if (!guardado) {
          edit_aviso_ = std::string(T::T("no se pudo guardar ", "could not save ")) + "iw_habilidades.toml";
        } else edit_preparado_ = true;
      }
      if (guardado) {
        edit_abierto_ = false;
        REXLOG_INFO("dbz3 iw capsulas: Skill Edit cerrado, mision {}, cambios {} (EU 0x2FA0B0)", edit_mision_, edit_cambiado_);
      }
    }
  } else {
    const int n = int(edit_opciones_.size());
    if (pulsado & kUp) edit_candidato_ = (edit_candidato_ + n - 1) % n;
    if (pulsado & kDown) edit_candidato_ = (edit_candidato_ + 1) % n;
    if (pulsado & kB) edit_tab_ = 0;
    if (pulsado & kA) {
      const int id = edit_opciones_[size_t(edit_candidato_)];
      edit_equipo_[size_t(edit_sel_)] = id;
      edit_cambiado_ = true;
      edit_tab_ = 0;
      REXLOG_INFO("dbz3 iw capsulas: mision {} posicion {} equipada {}", edit_mision_, edit_sel_, id);
    }
  }
  auto pintar = [&](const ama::Entrada& e, const Imagen& im, int clave) {
    if (!im) return;
    ama::Quad q;
    ama::DibujarEntrada(e, q);
    ImVec2 p[4], uv[4];
    for (int k = 0; k < 4; ++k) {
      p[k] = a.At(q.xy[k][0] * 2, q.xy[k][1] * 2);
      uv[k] = ImVec2(q.uv[k][0] / float(im.w), q.uv[k][1] / float(im.h));
    }
    const auto tex = Tex(clave, im);
    const ImU32 color = IM_COL32(int(std::clamp(e.tinte[0], 0.f, 1.f) * 255),
        int(std::clamp(e.tinte[1], 0.f, 1.f) * 255), int(std::clamp(e.tinte[2], 0.f, 1.f) * 255),
        std::clamp(int(std::clamp(e.tinte[3], 0.f, 1.f) * 255 + e.rgba[3]), 0, 255));
    if (tex) dl->AddImageQuad(tex, p[0], p[1], p[2], p[3], uv[0], uv[1], uv[2], uv[3], color);
  };
  auto grupo = [&](int g) {
    const auto it = g_skill_reposo.find(g);
    if (it != g_skill_reposo.end()) for (const auto& e : it->second)
      if (!e.SinTextura()) pintar(e, De(in.dm->skill_ui, e.textura), 35000 + e.textura);
  };
  auto nombre = [&](int grupo, int id, int fila) {
    const auto& im = NombreCapsula(id);
    if (!im || !g_skill_reposo.count(grupo)) return;
    for (auto e : g_skill_reposo.at(grupo)) {
      if (e.SinTextura()) continue;
      const float rx = g_skill_rect_nombre[2] - g_skill_rect_nombre[0];
      const float ry = g_skill_rect_nombre[3] - g_skill_rect_nombre[1];
      if (rx == 0 || ry == 0) continue;
      const float sx = (e.rect[2] - e.rect[0]) / rx, sy = (e.rect[3] - e.rect[1]) / ry;
      e.rect[2] = e.rect[0] + float(im.w) * sx; e.rect[3] = e.rect[1] + float(im.h) * sy;
      e.pos[1] += float(g_skill_filas[size_t(fila)] - g_skill_filas[0]);
      e.uv[0] = e.uv[1] = 0; e.uv[2] = float(im.w); e.uv[3] = float(im.h);
      pintar(e, im, 37000 + id);
    }
  };
  grupo(17);
  for (size_t i = 0; i < 8; ++i) {
    nombre(41, edit_equipo_[i], int(i));
    if (!edit_habilitada_[i] || edit_equipo_[i]) {
      const int icono = !edit_habilitada_[i] ? 4 : g_tipos_ranura_iw[i] >= 2 ? 0 : g_tipos_ranura_iw[i] == 1 ? 2 : 1;
      for (auto e : g_skill_reposo[23]) {
        if (e.SinTextura()) continue;
        e.pos[1] += 29.0f * float(i);
        e.uv[0] = float(icono * 40); e.uv[1] = 0; e.uv[2] = float((icono + 1) * 40); e.uv[3] = 64;
        pintar(e, De(in.dm->skill_ui, 2), 35002);
      }
    }
  }
  auto selector = [&](int g, int fila) {
    for (auto e : g_skill_reposo[g]) {
      if (e.SinTextura()) continue;
      e.pos[1] += float(g_skill_filas[size_t(fila)] - g_skill_filas[0]);
      if (g == 35 && fila == 8) { e.rect[0] *= 1.10f / 1.15f; e.rect[2] *= 1.10f / 1.15f; }
      pintar(e, De(in.dm->skill_ui, e.textura), 35000 + e.textura);
    }
  };
  selector(35, edit_sel_);
  if (edit_tab_) {
    grupo(2);
    const int n = int(edit_opciones_.size()), primero = std::clamp(edit_candidato_ - 4, 0, std::max(0, n - 9));
    for (int i = primero; i < std::min(n, primero + 9); ++i) nombre(38, edit_opciones_[size_t(i)], i - primero);
    selector(32, edit_candidato_ - primero);
  }
  if (!edit_aviso_.empty()) S::MenuText(dl, a.At(750, 730), S::mode::kSmall * a.s, edit_aviso_.c_str(), false, true, 760 * a.s);
  // OK y SELECT/Guide proceden de las texturas nativas; no se superpone otra barra de botones.
  return kNada;
}

// EU 0x381A30 LoadWaitShenronWishMainMenuFunc
// Deseos de Shenron (EU 0x2B1220 / 0x2B1210 / 0x381A30). Arte: DATA_USA 65 (ventana, Shenron, dialogos, aros y
// capsulas) y los nombres del banco 62, indexados por la lista CMN967. La concesión
// de EU 0x280D00 conserva los bits bajos del estado, recalcula desbloqueos y dispersa las Bolas.
PantallaDM::Accion PantallaDM::PantallaShenron(ImDrawList* dl, const ImGuiIO& io, float t, uint16_t pulsado,
                                               const InfoDM& in) {
  (void)t;
  const auto a = AreaMapa(io);
  const auto& sala = in.dm->sala;
  shenron_t_ += std::clamp(io.DeltaTime, 0.0f, 0.1f);
  dl->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, 255));
  Imagen2(dl, 12000 + kSalaVentana, De(sala, kSalaVentana), a.At(0, 0), a.At(1200, 900));
  Imagen2(dl, 12000 + kSalaShenronGrande, De(sala, kSalaShenronGrande), a.At(30, 40), a.At(570, 520));
  Imagen2(dl, 12000 + kSalaDialogo, De(sala, kSalaDialogo), a.At(500, 700), a.At(1020, 876));
  Imagen2(dl, 12000 + kSalaAros, De(sala, kSalaAros), a.At(760, 570), a.At(1150, 700));
  if (shenron_fase_ == 0) {
    // EU 0x2B10F0/0x381A30 LoadWaitShenronWishMainMenuFunc y s_Shenron_Msg: el dragon habla y espera confirmacion
    // (0x305D5/0x305D7/0x305D8 del dialogo original; el texto exacto de esas lineas no esta en el AFS: [H]).
    S::MenuText(dl, a.At(770, 770), S::mode::kHead * a.s,
                T::T("Has reunido las 7 Bolas. Pide un deseo.", "You have gathered the 7 Dragon Balls. Make a wish."),
                true, false, 640 * a.s);
    S::mode::Help(dl, a, {{"A", T::T("Hablar", "Talk")}, {"B", T::T("Luego", "Later")}});
    if (pulsado & kA) shenron_fase_ = 1;
    if (pulsado & kB) {
      deseo_postpuesto_ = true;
      shenron_fase_ = -1;
    }
    return kNada;
  }
  if (shenron_fase_ == 2) {
    Imagen2(dl, 12000 + kSalaEtiquetas, De(sala, kSalaEtiquetas), a.At(840, 760), a.At(1080, 808),
            ImVec4(0, 64, 192, 96));
    const CapsulaIW& c = shenron_3_[size_t(std::clamp(shenron_sel_, 0, int(shenron_3_.size()) - 1))];
    const auto& nombre = De(in.dm->deseos, c.ranura);
    if (c.id && nombre) {
      ImVec2 p0, p1;
      const auto r = Recorte(nombre);
      Encajar(r.z - r.x, r.w - r.y, 600, 784, 460, 90, 2, p0, p1);
      Imagen2(dl, 27000 + c.ranura, nombre, a.At(p0.x, p0.y), a.At(p1.x, p1.y), r);
    } else {
      char linea[128];
      if (c.id) std::snprintf(linea, sizeof(linea), T::T("Cápsula %d conseguida", "Capsule %d obtained"), c.id);
      else std::snprintf(linea, sizeof(linea), "100000 ZENI");
      S::MenuText(dl, a.At(760, 800), S::mode::kRow * a.s, linea, true, false, 700 * a.s);
    }
    if (shenron_t_ > 1.4f || (pulsado & (kA | kB))) shenron_fase_ = -1;
    return kNada;
  }
  // fase 1: tres capsulas (CapsulePick_SelectLoop 0x281400: arriba/abajo y 0x4000 confirma). Si no queda ninguna
  // el original muestra igualmente la pantalla (CapsuleSelect_PickRandomThree_ EU 0x280990): aqui se avisa y se cierra.
  if (shenron_3_.empty()) {
    S::MenuText(dl, a.At(760, 800), S::mode::kRow * a.s,
                REXCVAR_GET(dbz3_iw_mapa_menu_verificado) ? T::T("No quedan cápsulas que desear.", "No capsules left to wish for.")
                  : T::T("No quedan cápsulas que desear.", "No capsules left to wish for."), true, false, 700 * a.s);
    S::mode::Help(dl, a, {{"A", T::T("Cerrar", "Close")}, {"B", T::T("Luego", "Later")}});
    if (pulsado & (kA | kB)) {
      deseo_postpuesto_ = true;
      shenron_fase_ = -1;
    }
    return kNada;
  }
  if (shenron_fase_ == 3 && ((pulsado & kStart) || shenron_t_ >= 960.0f / 60.0f)) {
    const auto& c = shenron_3_[size_t(shenron_sel_)];
    const auto anteriores = g_estado_iw;
    if (c.id) g_estado_iw[c.id] |= 0xE0;
    ActualizarInventarioIW();
    if (!GuardarHabilidadesIW()) {
      g_estado_iw = anteriores;
      aviso_ = std::string(T::T("no se pudo guardar ", "could not save ")) + "iw_habilidades.toml";
      return kNada;
    }
    // Publicar el consumo y el saldo en el mismo fichero antes de pagar
    // al monedero comun. Si falla la escritura, el reintento no duplica zeni.
    const int saldo = std::clamp(LeerProgreso("iw_zeni", 0), 0, 999900);
    const int premio = c.id ? 0 : dbz3::iw::Abono(saldo, 100000);
    const int deseo = std::clamp(LeerProgreso("iw_deseo", 0), 0, 0x7FFFFFFE) + 1;
    std::vector<std::pair<std::string, int>> cambios{{"iw_bolas", 0}, {"iw_deseo", deseo}};
    if (premio) cambios.emplace_back("iw_zeni", saldo + premio);
    GuardarProgresoBatch(cambios);
    for (const auto& [clave, valor] : cambios) {
      if (LeerProgreso(clave, -1) != valor) {
        aviso_ = T::T("No se pudo guardar el deseo", "Could not save wish");
        REXLOG_WARN("dbz3 iw shenron: guardado sin confirmar {}", clave);
        return kNada;
      }
    }
    if (premio) dbz3::rpg::Premio(premio);
    deseo_postpuesto_ = false;
    deseo_bolas_ = 0;
    t_deseo_ = -1;
    shenron_fase_ = 2;
    shenron_t_ = 0;
    REXLOG_INFO("dbz3 iw shenron: deseo {}: capsula {}, estado {:#x}, Bolas 0; concesion EU 0x280D00",
                LeerProgreso("iw_deseo", 0), c.id, EstadoCapsulaIW(c.id));
    return kNada;
  }
  if (shenron_fase_ == 1 && (pulsado & kUp)) shenron_sel_ = (shenron_sel_ + int(shenron_3_.size()) - 1) % int(shenron_3_.size());
  if (shenron_fase_ == 1 && (pulsado & kDown)) shenron_sel_ = (shenron_sel_ + 1) % int(shenron_3_.size());
  for (size_t i = 0; i < shenron_3_.size(); ++i) {
    const CapsulaIW& c = shenron_3_[i];
    const float y = 320.0f + 120.0f * float(i);
    const bool sel = int(i) == shenron_sel_;
    if (sel) Imagen2(dl, 12000 + kSalaBarra, De(sala, kSalaBarra), a.At(420, y - 36), a.At(1120, y + 36));
    Imagen2(dl, 12000 + kSalaCapsulaAmarilla, De(sala, kSalaCapsulaAmarilla), a.At(450, y - 30), a.At(560, y + 30));
    const auto& nombre = De(in.dm->deseos, c.ranura);
    if (nombre) {
      ImVec2 p0, p1;
      const auto r = Recorte(nombre);
      Encajar(r.z - r.x, r.w - r.y, 820, y, 600, 100, 2, p0, p1);
      Imagen2(dl, 27000 + c.ranura, nombre, a.At(p0.x, p0.y), a.At(p1.x, p1.y), r);
    }
  }
  S::mode::Help(dl, a, {{shenron_fase_ == 3 ? "START" : "A", T::T("Elegir", "Select")}, {"B", T::T("Luego", "Later")}});
  if (!aviso_.empty()) S::MenuText(dl, a.At(750, 730), S::mode::kSmall * a.s, aviso_.c_str(), false, true, 760 * a.s);
  if (shenron_fase_ == 1 && (pulsado & kA)) {
    shenron_fase_ = 3;   // información: aún no concede (0x281400 -> 0x280D00)
    shenron_t_ = 0;
    REXLOG_INFO("dbz3 iw shenron: opcion {} (capsula {}): informacion, aun sin conceder; START o 960 cuadros",
                shenron_sel_, shenron_3_[size_t(shenron_sel_)].id);
  }
  if (pulsado & kB) {
    deseo_postpuesto_ = true;
    shenron_fase_ = -1;
  }
  return kNada;
}

// Brillo (EU 0x143920): 0..128, valor de fábrica 26. La vista previa recibe el ajuste en esta pantalla.
PantallaDM::Accion PantallaDM::PantallaBrillo(ImDrawList* dl, const ImGuiIO& io, float, uint16_t pulsado,
                                              const InfoDM& in) {
  constexpr int defecto = 26, maximo = 128;
  constexpr uint16_t kY = 0x8000;
  if (pulsado & (kLeft | kDown)) brillo_ = std::max(0, brillo_ - (pulsado & kLB ? 10 : 1));
  if (pulsado & (kRight | kUp)) brillo_ = std::min(maximo, brillo_ + (pulsado & kRB ? 10 : 1));
  if (pulsado & (kY | kStart)) brillo_ = defecto;

  const ImVec2 pantalla = io.DisplaySize;
  const auto a = AreaMapa(io);
  const auto& vista = De(in.dm->opciones, kOptVistaBrillo);
  // Control del original, leido de la ISO del usuario (DATA_<idioma> 370): t34 panel, cuña y bola; t44 rotulo;
  // t45 marco; t54 START. Si falta una pieza o no mide lo del disco PAL, se dibuja el control propio.
  const auto pieza = [&](int k, int w, int h) {
    const Imagen& t = De(in.dm->opciones, k);
    return t && t.w == w && t.h == h ? &t : nullptr;
  };
  const Imagen *panel = pieza(34, 240, 312), *rotulo = pieza(44, 128, 56), *marco = pieza(45, 280, 64),
               *start = pieza(54, 56, 32);
  const bool original = panel && rotulo && marco && start;
  dl->AddRectFilled(ImVec2(0, 0), pantalla, IM_COL32_BLACK);
  if (vista && pantalla.x > 0 && pantalla.y > 0) {
    const float escala = std::max(pantalla.x / vista.w, pantalla.y / vista.h);
    const float w = pantalla.x / escala, h = pantalla.y / escala;
    // en 16:9 se recorta mas por arriba: los pies de los luchadores quedan libres del marco
    const float x = (vista.w - w) * 0.5f, y = (vista.h - h) * (original ? 0.8f : 0.5f);
    Imagen2(dl, 13000 + kOptVistaBrillo, vista, ImVec2(0, 0), pantalla, ImVec4(x, y, x + w, y + h));
    const int delta = brillo_ - defecto;
    if (delta < 0) dl->AddRectFilled(ImVec2(0, 0), pantalla, IM_COL32(0, 0, 0, -delta * 184 / defecto));
    if (delta > 0) dl->AddRectFilled(ImVec2(0, 0), pantalla, IM_COL32(255, 255, 255, delta * 145 / (maximo - defecto)));
  }

  const std::vector<std::pair<const char*, const char*>> ayuda = {{"PAD", T::T("Ajustar", "Adjust")},
                                                                   {"B", T::T("Guardar", "Save")}};
  if (original) {
    // Medidas del PAL en 600x450 (el area es 1200x900). El panel va pegado al borde izquierdo; en 16:9 con menos
    // margen para no tocar a Goku.
    const float dx = a.At(0, 0).x > 1.f ? -19.f : 0.f;
    const auto izq = [&](float x, float y) { return ImVec2((x + dx) * 2.f * a.s, a.At(0, y * 2.f).y); };
    const auto en = [&](float x, float y) { return a.At(x * 2.f, y * 2.f); };
    const float bola = 381.f - 230.f * float(brillo_) / maximo;   // mismo sentido que el control propio
    Imagen2(dl, 13034, *panel, izq(27, 114), izq(136, 417), ImVec4(7, 3, 116, 306));
    Imagen2(dl, 13034, *panel, izq(57, bola - 21), izq(117, bola + 21), ImVec4(123, 2, 183, 44));
    Imagen2(dl, 13045, *marco, en(316, 383), en(596, 447));
    Imagen2(dl, 13044, *rotulo, en(455, 397), en(583, 453));
    if (S::JuegoIconos() == "playstation") {
      Imagen2(dl, 13054, *start, en(369, 396), en(425, 428));
    } else {
      const float alto = 44.f * a.s;
      const ImVec2 c = en(397, 415);
      S::Glyph(dl, "START", ImVec2(c.x - S::Glyph(nullptr, "START", ImVec2(), alto) * 0.5f, c.y), alto);
    }
    S::HelpLine(dl, ImVec2(300.f * a.s, a.At(0, 872).y), 38.f * a.s, ayuda);   // abajo a la izquierda, como "Guide"
  } else {
    const auto barra = [&](float x, float y) { return ImVec2(x * a.s, a.At(0, y).y); };
    constexpr float arriba = 195.f, abajo = 638.f, centro = 83.f;
    const float nivel = abajo - (abajo - arriba) * float(brillo_) / maximo;
    dl->AddRectFilled(barra(24, 146), barra(142, 686), IM_COL32(19, 77, 67, 159), 25.f * a.s);
    for (int marca = 0; marca <= 8; ++marca) {
      const float y = arriba + (abajo - arriba) * marca / 8.f;
      dl->AddLine(barra(45, y), barra(121, y), IM_COL32(219, 245, 227, 83), a.s);
    }
    dl->AddRectFilled(barra(76, arriba), barra(90, abajo), IM_COL32(237, 247, 241, 220), 7.f * a.s);
    dl->AddRectFilled(barra(76, nivel), barra(90, abajo), IM_COL32(250, 169, 79, 255), 7.f * a.s);
    dl->AddQuadFilled(barra(centro, nivel - 13), barra(centro + 13, nivel), barra(centro, nivel + 13),
                      barra(centro - 13, nivel), IM_COL32(254, 184, 96, 255));
    dl->AddQuad(barra(centro, nivel - 13), barra(centro + 13, nivel), barra(centro, nivel + 13),
                barra(centro - 13, nivel), IM_COL32(76, 44, 21, 255), 2.f * a.s);
    dl->AddRectFilled(a.At(862, 790), a.At(1140, 854), IM_COL32(24, 76, 125, 232), 18.f * a.s);
    S::HelpLine(dl, a.At(1001, 822), 38.f * a.s, {{"START", T::T("Restaurar", "Default")}});
    S::mode::Help(dl, a, ayuda);
  }
  if (pulsado & (kA | kB)) {
    GuardarProgreso("iw_brillo", brillo_);
    brillo_abierto_ = false;
    REXLOG_INFO("dbz3 iw brillo: {} (GameBrightnessFunc EU 0x143920; Options_BrightnessInput_ EU 0x2CEF20)", brillo_);
  }
  return kNada;
}

int PantallaDM::Mision(const InfoDM& in) const {
  return in.dm && sel_ >= 0 && sel_ < int(Cas(in).size()) ? Cas(in)[size_t(sel_)].mision : 0;
}

namespace {
// ---- Nubes del mapa de Dragon Mission (DS62: ama::Pool, no muestreador a mano) ----
// El objeto 0 del #AMA 334/2 (y 60/112/120 en los otros mapas) es el arbol de 6 nubes. Sus pistas (escala 2D
// 0x1B65D0, posicion spline 0x1B5F40, cuadro/textura 0x1B5440) y el recorrido de SprAnim_UpdateAndDrawNode los
// ejecuta ahora el motor ama::Pool de anim_iw.cpp. Lo unico que queda aqui es elegir el objeto segun el mapa
// (AsegurarAmaMapa) y pintar las Entradas que devuelve Pool::Pases. El objeto 0 sigue siendo el unico sin
// StoryMg_PositionAdjust: sus posiciones son pantalla (600x450), no mapa (DS36 §5).
}  // namespace

// ---- tanda4 iw-mapa: pegamento con el espejo del interprete (src/iw_mips_mapa.inl) ----
namespace {
// Botones de XInput (los que ve el port) -> botones de PS2 que lee el ELF: cruz 0x4000 confirma, triangulo 0x1000 sale, cuadrado
// 0x8000 corre, L1/R1 0x400/0x800, SELECT 0x1, START 0x8, cruceta 0x10 arriba / 0x20 derecha / 0x40 abajo / 0x80 izquierda.
constexpr uint16_t Ps2DeXinput(uint16_t x) {
  uint16_t b = 0;
  if (x & 0x0001) b |= 0x10;
  if (x & 0x0008) b |= 0x20;
  if (x & 0x0002) b |= 0x40;
  if (x & 0x0004) b |= 0x80;
  if (x & 0x0100) b |= 0x400;
  if (x & 0x0200) b |= 0x800;
  if (x & 0x1000) b |= 0x4000;
  if (x & 0x2000) b |= 0x1000;
  if (x & 0x4000) b |= 0x8000;
  if (x & 0x0020) b |= 0x1;
  if (x & 0x0010) b |= 0x8;
  return b;
}

// Al retroceder desde una partida ya avanzada puede faltar la marca de la
// primera visita. El ELF la consume y pide volver al origen sin pulsar R1.
// Conservar la marca, pero no deshacer el viaje que acaba de pedir el jugador.
constexpr bool ReboteDeSaga(int origen, int destino, uint16_t pulsa, uint32_t nuevos) {
  return origen >= 0 && destino == origen && !(pulsa & 0xC00) && nuevos != 0;
}

constexpr bool EntrenoDeConsulta(const InfoDM& in, int n) {
  return !in.road && n >= 1 && n <= 10 && n < int(in.motivo.size()) && !in.motivo[size_t(n)].empty();
}

constexpr int PaginaDetalle(int actual, int ultima, uint16_t pulsado) {
  return dbz3::iw::Pagina(actual, ultima, pulsado & kLeft, pulsado & kRight);
}
// Mando 1 (mantenidos y palanca izquierda). Se lee AQUI, en el hilo de la interfaz (Mapa se dibuja en el), sin pasar por
// DeferUi: con el diferido, si el hilo de la interfaz se retrasa (varias ventanas de prueba a la vez) el ultimo valor de
// la palanca seguia valiendo muchos cuadros despues de soltar la tecla y Goku derivaba (medido: 150 px de mas). El
// getter del InputSystem esta protegido por su mutex, asi que la lectura directa es segura.
void RefrescarMandoMapa() {
  uint16_t b = 0;
  int lx = 0, ly = 0;
  auto* rt = rex::Runtime::instance();
  if (auto* in = rt ? static_cast<rex::input::InputSystem*>(rt->input_system()) : nullptr) {
    rex::input::X_INPUT_STATE st = {};
    if (in->GetStateForUI(0, &st) == 0) {   // X_ERROR_SUCCESS
      b = Ps2DeXinput(static_cast<uint16_t>(st.gamepad.buttons));
      lx = std::clamp(int(std::lround(double(int16_t(st.gamepad.thumb_lx)) / 32767.0 * 127.0)), -128, 127);
      ly = std::clamp(int(std::lround(-double(int16_t(st.gamepad.thumb_ly)) / 32767.0 * 127.0)), -128, 127);   // PS2: abajo es +
    }
  }
  g_mo_mant = b;
  g_mo_lx = lx;
  g_mo_ly = ly;
}
// El progreso del port como bytes de estado de capsula (la partida del original los guarda tal cual): mision hecha |= 0xE0,
// esfera recogida |= 0xC0, minijuego con rango |= 0xE0, evento de guion visto |= 0x01. Capsule_UpdateUnlockFlagsAt0xC4 abre
// despues lo que los prerrequisitos del #SCD permiten.
std::vector<MI::Marca> MarcasMapa(const InfoDM& in, float t) {
  std::vector<MI::Marca> m;
  for (const CasillaDM& q : Cas(in)) {
    if (q.tipo == 1 && q.mision > 0 && q.mision <= in.hecho) m.push_back({uint32_t(q.clave), 0xE0});
    else if (q.tipo == 2 && EsferaRecogidaIW(q.indice, t)) m.push_back({uint32_t(q.clave), 0xC0});
    else if (q.tipo == 0 && LeerProgreso("iw_rango_mini_" + std::to_string(q.clave), 0) > 0) m.push_back({uint32_t(q.clave), 0xE0});
  }
  const int vistos = LeerProgreso("iw_eventos", 0);
  for (const CasillaDM& e : (in.road ? in.dm->eventos_road : in.dm->eventos)) {
    const int bit = e.clave - 0x8CF;
    if (bit >= 0 && bit < 30 && ((vistos >> bit) & 1)) m.push_back({uint32_t(e.clave), 0x01});
  }
  // Cerrojos de area ya gastados por un avance automatico de saga (0x842-0x84D, EU 0x2FE270 |= 0xE1)
  if (!in.road)
    for (int k = 0, c = LeerProgreso("iw_cerrojos", 0); k < 12; ++k)
      if ((c >> k) & 1) m.push_back({uint32_t(0x842 + k), 0xE1});
  // PAQ_MUNDO/4.A: recuento de marcas del mapa (0x80 abierta, 0xE0 hecha, 0xC0 esfera, 0x01 evento, 0xE1 cerrojo)
  REXLOG_INFO("dbz3 iw mapa: marcas de desbloqueo {} para esta pantalla", m.size());
  return m;
}
// (Re)hace el espejo del mapa para esta pantalla. false = el port (ajuste apagado, ELF distinto o fallo del interprete).
bool IniciarMapaOrig(const void* dueno, const InfoDM& in, int saga, float gx, float gy, float t, bool defecto = false) {
  if (!MI::g_paso || !MI::g_activa || !MI::g_activa()) return false;
  const std::vector<uint8_t>& dmd = in.road ? g_dmd_road_raw : g_dmd_raw;
  if (dmd.empty() || g_scd_raw.empty()) return false;
  const std::vector<MI::Marca> marcas = MarcasMapa(in, t);
  if (std::getenv("DBZ3_TEST_IWMINI")) {   // solo pruebas: casillas del port en esta saga (fila:tipo:mision:clave@x,y)
    std::string s;
    for (const CasillaDM& q : Cas(in))
      if (q.saga == saga) s += fmt::format("{}:{}:{}:{:X}@{},{} ", q.fila, q.tipo, q.mision, q.clave, int(q.x), int(q.y));
    REXLOG_INFO("dbz3 iw mapa: casillas del port saga {} (hechas {}, abiertas {}): {}", saga, in.hecho, in.abiertas, s);
  }
  MI::Entrada e;
  e.inicio = true;
  e.de_golpe = g_mo.de_golpe;
  e.road = in.road;
  e.saga = saga;
  e.dmd = dmd.data(), e.dmd_n = uint32_t(dmd.size());
  e.scd = g_scd_raw.data(), e.scd_n = uint32_t(g_scd_raw.size());
  e.marcas = marcas.data(), e.n_marcas = uint32_t(marcas.size());
  e.fijar_goku = true, e.goku[0] = gx, e.goku[1] = gy;
  e.goku_defecto = defecto;
  e.paso = in.dm->pal50 ? 1.2f : 1.0f;
  e.t = uint64_t(t * (in.dm->pal50 ? 50.0f : 60.0f));
  g_mo.vivo = g_mo.reiniciar = g_mo.de_golpe = g_mo.conservar = false;
  g_mo.dueno = dueno, g_mo.road = in.road, g_mo.saga = saga;
  if (!MI::g_paso(e, g_mo.out)) {
    g_mo.apagado = true;
    return false;
  }
  g_mo.vivo = true;
  g_mo.fila_j.assign(MI::kFilas, -1);
  const auto& cas = Cas(in);
  for (size_t j = 0; j < cas.size(); ++j)
    if (cas[j].fila >= 0 && cas[j].fila < MI::kFilas) g_mo.fila_j[size_t(cas[j].fila)] = int(j);
  g_mo.acc = 0, g_mo.libre_ult = g_mo.sobre = g_mo.conf = g_mo.cambio = false;
  REXLOG_INFO("dbz3 iw mapa original: espejo listo (saga {}, {} marcas de progreso, aparicion en {:.0f} cuadros, dmd {} B, scd {} B), reloj {} Hz paso {}",
              saga, marcas.size(), g_mo.out.duracion, e.dmd_n, e.scd_n, in.dm->pal50 ? 50 : 60, e.paso);
  return true;
}
}  // namespace

static bool g_casilla_de_prueba = false;   // solo pruebas: la casilla la eligio el entorno

bool PantallaDM::EnIntroMapa() const {
  return REXCVAR_GET(dbz3_iw_mapa_intro_limite_original) ? t_intro_ <= 1.0f : t_intro_ < 1.0f;
}

void PantallaDM::ReiniciarMapa() {
  hud_saga_ = -1;
  g_mo.regreso_manual = -1;
  g_mo.cambio_boton = 0;
  g_mo.cambio = g_mo.cambio_iniciado = false;
  g_mo.pulsa_pend = 0;
  detalle_mision_ = detalle_pagina_ = 0;
  g_mo.reiniciar = true, g_mo.de_golpe = false, g_mo.conservar = false, g_mo.apagado = false;   // iw-mapa: entrada nueva
  ReiniciarAmaMapa();   // sprites del mapa recreados; el Pool vuelve al cuadro 0 (Sprite_DisplayHudSetByMode)
  bloqueo_scroll_ = false;
  volviendo_ = false;   // una entrada nueva cancela cualquier vuelta de combate pendiente
  t_intro_ = 0;
  ap_t_ = 0;
  tcam_ = 0;
  menu_mapa_ = 0;       // una entrada nueva cierra el menu START
  ev_ = -1; ev_fase_ = 0; ev_t_ = 0; ev_espera_ = 0; ev_saga_ = -1;   // cola de _StartUnlock___Func desde el principio
  ev_temblor_ = false, ev_off_x_ = ev_off_y_ = 0;
  ordenes_.clear();     // la cola del mapa (0x5D9220) empieza vacia: la llena PrepararEntradaMapa
  estado_ = 7;
  t_orden_ = 0;
  cambio_fase_ = 0;
  cambio_t_ = 0;
  cambio_saga_ = cambio_mision_ = -1;
  edit_abierto_ = false;          // una entrada nueva cierra las pantallas DS55
  edit_mision_ = 0;
  edit_equipo_.fill(0);
  edit_preparado_ = false;
  edit_recuperar_ultima_ = true;
  mini_ficha_ = mini_ajustes_ = false;
  brillo_abierto_ = false;
  esfera_video_ = -1;             // DS104: no arrastrar una marca tipo 2 de una entrada anterior
  mini_final_ = -1;               // DS104: ni un video final de minijuego pendiente
  mini_final_t0_ = -1;
  shenron_fase_ = -1;
  deseo_postpuesto_ = false;      // y permite volver a ofrecer el deseo si toca
  REXLOG_INFO("dbz3 iw mapa: intro Story_MapIntroDelayTick 101 cuadros (> 1,0); mandos bloqueados");
}

// ---- Casillas de evento del mapa (tipos 3 y 4 del #DMD) ----
// RE 2026-10-25 (EU): LoadWaitGeneralDragonMissionIcons_PlayerCommands (0x2FD0F0) crea al cargar el mapa los sprites de
// tipo 3 visibles (Story_MapObjectVisibility 0x2FD3A0) y Story_MapObjectsAppearTick (0x2FCCB0) el resto; al crear el
// primero con el byte de campana (0x2AB8A0) en 0x80 y sin 0x01, Story_SpawnMapObjectSprite (0x2FD580) llama a
// Story_CollectBattlePointObjects (0x2F7F40), que llena la cola de desbloqueos (lista 0x3A0, cuenta 0x4A0) y pone 0x01:
// la cola se llena UNA vez por partida. Story_MapIntroDelayTick (0x2F8790) acumula 0,01 por cuadro y, al pasar de 1,0,
// si la cola no esta vacia entra en _StartUnlock___Func en vez de en Story_MapScrollToTargetTick.
// EU 0x2F7F40 Story_CollectBattlePointObjects (elige el siguiente evento de la saga sin hacer: la cola 0x3A0 se
// llena al crear los sprites de tipo 3 y aqui se recorre en el mismo orden)
bool PantallaDM::EmpezarEventos(const InfoDM& in) {
  if (!in.dm || sel_ < 0) return false;
  const auto& cas = Cas(in);
  if (sel_ >= int(cas.size())) return false;
  const int saga = cas[size_t(sel_)].saga;
  const auto& evs = in.road ? in.dm->eventos_road : in.dm->eventos;
  const int vistos = LeerProgreso("iw_eventos", 0);   // bit = clave - 0x8CF (0x8CF Fighter's Road; 0x8D0..0x8DC DM)
  for (size_t i = 0; i < evs.size(); ++i) {
    const CasillaDM& e = evs[i];
    if (e.saga != saga) continue;
    const int bit = e.clave - 0x8CF;
    if (bit >= 0 && bit < 30 && ((vistos >> bit) & 1)) continue;   // ya hizo su escena
    ev_ = int(i);
    ev_fase_ = 0;
    ev_t_ = 0;
    ev_espera_ = 0;
    REXLOG_INFO("dbz3 iw mapa: evento {:#x} (tipo {}, saga {}, en {},{}): paneo de _StartUnlock___Func (EU 0x2F8830, "
                "x 300..980 y 225..735)", e.clave, e.tipo, e.saga, int(e.x), int(e.y));
    return true;
  }
  return false;
}

void PantallaDM::TerminarEvento(const InfoDM& in) {
  if (ev_ >= 0 && in.dm) {
    const auto& evs = in.road ? in.dm->eventos_road : in.dm->eventos;
    if (ev_ < int(evs.size())) {
      const CasillaDM& e = evs[size_t(ev_)];
      // R23 IW-4: «ExecuteScript_MMI2» (EU 0x11DEF8) es el memset de la libreria (nombre de Ghidra equivocado, 1083
      // llamadas). En _StartUnlock___Func2 (EU 0x2F86B0) es memset(M+0x2B0, 0, 0x30): borra el paneo y el temblor del
      // mapa, que el port reinicia aparte (ev_t_, tcam_). No hay guion que portar. Se apunta la clave como hecha (el
      // original pone el bit 0x01 de su marca, que va en la partida) para no repetir la escena en cada entrada.
      if (const int bit = e.clave - 0x8CF; bit >= 0 && bit < 30)
        GuardarProgreso("iw_eventos", LeerProgreso("iw_eventos", 0) | (1 << bit));
      REXLOG_INFO("dbz3 iw mapa: evento {:#x} (tipo {}) terminado ({})", e.clave, e.tipo,
                  e.tipo == 3 ? "420 cuadros de _StartUnlock___Func2" : "Story_RefreshSpriteNode");
      REXLOG_INFO("dbz3 iw mapa: evento {:#x}: iw_eventos={:X}", e.clave, LeerProgreso("iw_eventos", 0));   // PAQ_MUNDO/4.B
    }
  }
  ev_ = -1;
  ev_fase_ = 0;
  ev_t_ = 0;
  ev_espera_ = 0;
  estado_ = 7;   // _StartUnlock___Func2 vuelve al scroll (o al siguiente desbloqueo de la cola)
  if (!EmpezarEventos(in)) tcam_ = 0;   // cola agotada: Story_MapScrollToTargetTick hacia Goku
}

void PantallaDM::SonidoEvento(const CasillaDM& e) {
  // EU 0x2F8830: MenuPopUpSound(slot 2, 0, secuencia, 0). El cargador 0x300F54 lee DATA_CMN[1112].
  if (e.tipo == 3) {
    const int extra = e.cara == 0x68 ? 0x1C : e.cara == 0x66 ? 0x1B : e.cara == 0x65 ? 0x1A : 0;
    SonarEventoMapaIW(BuscarIW(), e.clave, 0x19, extra);
  } else if (e.tipo == 4) SonarEventoMapaIW(BuscarIW(), e.clave, 0x16, 0);
}

void PantallaDM::VolverDelCombate(bool resultado_combate) {
  // EU 0x300F80 ScreenTransition_PushCommands(saga, 1, 0): al volver de un combate o minijuego el original no cambia
  // de estado a mano: empuja a la cola 5 (entrar en la saga), 0xE (camara al objetivo con la posicion guardada, arg 1),
  // 10 (iconos), 4 (DragonMissionFightScenarioExitLoadWaitEnd), 1 (desbloqueos), 8 (Bulma y Bolas) y 0xD (Bolas
  // nuevas). `DragonMissionMiscPlayerFuncs` (EU 0x2F98D0) los ejecuta de uno en uno. Los 60 + 100 cuadros de H03 los
  // lleva el comando 4 (Story_MapResultDelayTick / Story_MapReloadAfterDelayTick).
  volviendo_ = false;
  t_vuelta_ = 0;
  reloj_vuelta_original_ = resultado_combate && REXCVAR_GET(dbz3_iw_reloj_vuelta_original);
  g_mo.reiniciar = true, g_mo.de_golpe = true, g_mo.conservar = true, g_mo.apagado = false;   // iw-mapa: comando 10 con arg 1
  ReiniciarAmaMapa();   // el original recrea los sprites del mapa (Sprite_DisplayHudSetByMode)
  res_delay_hecho_ = recarga_hecha_ = false;
  g_pose_resultado = false;
  t_intro_ = 1.001f;    // sin espera de entrada (Story_MapIntroDelayTick no se repite)
  ap_t_ = 1.0e6f;       // casillas ya visibles: al volver no se repite la aparicion escalonada (comando 10 con arg 1)
  tcam_ = 1.0f;
  menu_mapa_ = 0;       // la vuelta cierra el menu START
  deseo_postpuesto_ = false;   // con las 7 Bolas, el deseo se vuelve a ofrecer tras el combate
  t_deseo_ = -1;
  ev_ = -1; ev_fase_ = 0; ev_t_ = 0; ev_espera_ = 0;   // la vuelta no repite _StartUnlock___Func
  ordenes_.clear();
  EmpujarComandosDeVuelta(saga_actual_, true, 0);
  estado_ = 7;
  bloqueo_scroll_ = false;
  REXLOG_INFO("dbz3 iw mapa: vuelta de combate: ScreenTransition_PushCommands 5/0xE/10/4/1/8/0xD ({} ordenes)",
              ordenes_.size());
}

// ---- Cola de ordenes del mapa ----
// En IW el mapa no encadena estados: empuja comandos en 0x5D9220/0x5D9260 (cuenta 0x5D92A0) y
// `DragonMissionMiscPlayerFuncs` (EU 0x2F98D0) ejecuta el primero; cada uno deja el estado puesto en ctx[0x1C].
void PantallaDM::EmpujarOrden(int cmd, int arg) {
  // EU 0x2F9FE0 Story_PushMapState: comando y argumento en la cola, cuenta +1.
  ordenes_.push_back({cmd, arg});
}

void PantallaDM::SacarOrdenYRecargar() {
  // EU 0x2FA030 Story_PopMapStateAndReload: LoadWaitPlayerCommands (recarga los mandos: aqui bloqueo hasta que el
  // scroll vuelva a pasar de 1), los dos acumuladores del scroll a 0, iconos y comandos recargados y cuenta -1.
  // EU 0x140930 LoadWaitPlayerCommands
  // EU 0x11DDF0 LoadWaitMapIcons
  if (!ordenes_.empty()) ordenes_.erase(ordenes_.begin());
  estado_ = 7;
  t_orden_ = 0;
  tcam_ = 0;
  bloqueo_scroll_ = true;
}

void PantallaDM::EmpujarComandosDeVuelta(int saga, bool de_combate, int arg) {
  // EU 0x300F80 ScreenTransition_PushCommands
  EmpujarOrden(5, saga);
  if (de_combate) {
    EmpujarOrden(0xE, 1);
    EmpujarOrden(10, 1);
    EmpujarOrden(4, 0);
    EmpujarOrden(1, 0);
    EmpujarOrden(8, 0);
    EmpujarOrden(0xD, 0);
  } else {
    EmpujarOrden(0xE, arg);   // sin combate: la camara va a la posicion por defecto del area (arg 1) o a la guardada
    EmpujarOrden(10, 0);
    EmpujarOrden(1, 0);
    EmpujarOrden(8, 0);
  }
}

void PantallaDM::PrepararEntradaMapa(const InfoDM& in) {
  const auto& cas = Cas(in);
  const int saga = sel_ >= 0 && sel_ < int(cas.size()) ? cas[size_t(sel_)].saga : 0;
  ordenes_.clear();
  EmpujarOrden(5, saga);    // entrar en la saga (musica, dialogo de entrada, cuenta de misiones y HUD)
  EmpujarOrden(0xE, 0);     // camara al objetivo
  EmpujarOrden(10, 0);      // iconos de la saga (con su aparicion escalonada)
  EmpujarOrden(1, 0);       // desbloqueos pendientes
  estado_ = 7;
}

void PantallaDM::EsperarYPop(float cuadros) {
  // EU 0x2FF3E0 Story_MapWaitThenPop: acumula fRam0049c7dc (1,0 por cuadro) en +0x34 y, cuando pasa el argumento
  // de la orden, saca la orden de la cola.
  // EU 0x2F9FD0 Get_uRam005d9260 (el argumento que se compara es el de la orden de delante)
  t_orden_ += 1.0f;
  if (t_orden_ > cuadros) SacarOrdenYRecargar();
}

void PantallaDM::SalirDelCombate() {
  // EU 0x2F9200 DragonMissionFightScenarioExitLoadWaitEnd: SkillEditIconClear(4,1,0) y (8,1,0) (en el port los
  // iconos se redibujan cada cuadro desde el #DMD: no hay sprites que borrar), la camara toma la posicion guardada
  // (+0x74/+0x75 pasan a +0xA7/+0xA8), el angulo del Goku (+0x8B) a 0 y el estado pasa a Story_MapResultDelayTick.
  t_vuelta_ = 0;
  res_delay_hecho_ = recarga_hecha_ = false;
  volviendo_ = true;
  tcam_ = 0;
}

void PantallaDM::DespacharOrden(const InfoDM& in) {
  // EU 0x2F98D0 DragonMissionMiscPlayerFuncs
  if (ordenes_.empty()) {
    estado_ = 7;
    return;
  }
  const OrdenMapa o = ordenes_.front();
  switch (o.cmd) {
    case 1: {   // desbloqueos pendientes: _StartUnlock___Func si la cola 0x3A0 tiene algo; si no, se saca
      ordenes_.erase(ordenes_.begin());
      if (!EmpezarEventos(in)) {
        estado_ = 7;
        tcam_ = 0;
      } else {
        estado_ = 1;
        bloqueo_scroll_ = true;
      }
      return;
    }
    case 2:   // cambio de saga con L1/R1
      CambiarSaga(o.arg, in);
      return;
    case 3:   // fin del cambio de saga
      FinCambioSaga(in);
      return;
    case 4:   // vuelta de combate
      SalirDelCombate();
      estado_ = 4;   // la orden se saca al acabar Story_MapReloadAfterDelayTick (100 cuadros)
      return;
    case 5:   // entrar en una saga: +0xE5 = saga, area en DAT_0049C348/50, musica y cuenta de misiones. El
              // CharacterDialoguesStart_(0, 0x47DC80[area] | 0x20000) de l.385748 es la MUSICA (canal 0, banco 2), no
              // una voz: la pone PantallaDM::Pista cada cuadro (MusicaIW).
      saga_actual_ = o.arg;
      ev_saga_ = o.arg;
      REXLOG_INFO("dbz3 iw mapa: comando 5: saga {} (musica de la tabla 0x47DC80 via Pista)", o.arg);
      SacarOrdenYRecargar();
      return;
    case 8:   // Bulma y las Bolas: el port las pinta siempre con la guia, no hay sprites que crear
    case 0xD:   // Bolas nuevas (CloudSprites_SavedDragonballs(1)): la mascara iw_bolas ya se lee en el dibujo
      SacarOrdenYRecargar();
      return;
    case 9:   // menu de mision: en el port es la ficha (PantallaDM::Ficha la abre el mapa con kElegir)
    case 0xB:   // pantalla del menu de START (Story_MapSetupScreen)
    case 0xC:   // dibujo del menu de START (Story_MapDrawMenu)
    case 7:   // titulo de la saga: el HUD lo pinta siempre
      REXLOG_INFO("dbz3 iw mapa: comando {:#x} ({})", o.cmd, o.cmd == 9 ? "menu de mision = ficha del port" : "no portado");
      SacarOrdenYRecargar();
      return;
    case 0xE:   // camara al objetivo (posicion guardada o la del area)
      tcam_ = 0;
      mx_ = mx_ >= 0 ? mx_ : 0;
      SacarOrdenYRecargar();
      return;
    case 10:   // iconos de la saga: aparecen uno cada 20 cuadros desde el final de la lista
      // EU 0x2FD0F0 LoadWaitGeneralDragonMissionIcons_PlayerCommands (crea los sprites de la saga; la aparicion
      // escalonada la hace Story_MapObjectsAppearTick, EU 0x2FCCB0)
      if (o.arg == 0) ap_t_ = 0;
      SacarOrdenYRecargar();
      return;
    case 0xF:   // esperar y sacar (Story_MapWaitThenPop)
      estado_ = 0xF;
      t_orden_ = 0;
      return;
    case 0x10:   // fin
      ordenes_.clear();
      estado_ = 7;
      return;
    default:   // 0, 6 y el resto: vuelta al control del cursor (GeneralMapScripts)
      ordenes_.clear();
      estado_ = 7;
      return;
  }
}

void PantallaDM::CambiarSaga(int dir, const InfoDM&) {
  // EU 0x2FDF80 DragonMissionScenarioChange_L1/R1: quita la instancia de la entrada de saga (ctx+0x90), pone a Goku
  // la animacion 10 de la tabla 0x498A70 (salida). Segun el trayecto: arg 1, 180 cuadros y sonido 0x0F;
  // (arg 2) 240 y sonido 0x11; sin lado (arg 0) 20 y sonido 0x13. Al acabar, s_Start_Stage_Out
  // (0x002FDD30 / 0x002FDE00 / 0x002FDED0) hace Transition_SetSpeed(0,02) y Transition_StartWithCallback(
  // 10, Story_MapExitWithFade 0x2FDC80), que es el fundido y la recarga de iconos (comando 3 -> FinCambioSaga).
  cambio_fase_ = 1;
  cambio_dir_ = dir;
  cambio_t_ = 0;
  cambio_campos_ = cambio_negro_ = 0;
  bloqueo_scroll_ = true;
  // [H] sonidos 0x0F/0x11/0x13 de la salida (CambiarSaga): son del banco del IOP, que no esta en el AFS de la copia.
  REXLOG_INFO("dbz3 iw mapa: comando 2: cambio de saga {} ({} cuadros de salida, sonido {} [H] banco IOP) hacia la saga {}",
              g_mo.cambio_boton == 1 ? "L1" : g_mo.cambio_boton == 2 ? "R1" : "automatico",
              dir == 1 ? 180 : dir == 2 ? 240 : 20,
              dir == 1 ? "0x0F" : dir == 2 ? "0x11" : "0x13", cambio_saga_);
}

void PantallaDM::FinCambioSaga(const InfoDM& in) {
  // EU 0x2FDC30 DragonMissionScenarioChangeLoadWaitEnd: Transition_SetSpeed(fRam0049c7dc * 0,02),
  // MenuScripts(10, 0x2FDC10, 0) y estado 0 (vuelta al despachador).
  // PasoCambioSaga ya aplico el destino en negro. Al aclarar el espejo
  // nuevo ha limpiado g_mo.cambio: repetir mx_=-1 saltaba a otra casilla.
  if (cambio_saga_ >= 0 && cambio_mision_ >= 0 && cambio_mision_ < int(Cas(in).size()))
    saga_actual_ = ev_saga_ = cambio_saga_;
  g_mo.cambio = g_mo.cambio_iniciado = false;
  REXLOG_INFO("dbz3 iw mapa: llegada {} saga {} animacion {} reloj {} Hz",
              g_mo.cambio_boton == 1 ? "L1" : g_mo.cambio_boton == 2 ? "R1" : "automatico",
              saga_actual_, cambio_dir_, in.dm->pal50 ? 50 : 60);
  g_mo.cambio_boton = 0;
  ap_t_ = 0;    // iconos de la saga nueva (LoadWaitMapIcons)
  tcam_ = 0;
  cambio_fase_ = 0;
  cambio_saga_ = cambio_mision_ = -1;
  SacarOrdenYRecargar();
  REXLOG_INFO("dbz3 iw mapa: cambio de saga terminado: saca el comando y recarga los iconos");
}

void PantallaDM::PasoCambioSaga(float dt, const InfoDM& in) {
  // Salida de Goku (180/240/20 cuadros), fundido a negro a 0,02 por cuadro (Transition_SetSpeed, 50 cuadros) y
  // vuelta del fundido. `g_salida_saga` hace que el Goku del mapa use la animacion 10 durante la fase 1.
  if (cambio_fase_ == 0) return;
  const bool lienzo = REXCVAR_GET(dbz3_iw_mapa_lienzo);
  // 2FDD30/2FDE00/2FDED0 comparan >= tras sumar el delta. 2FDC30 repone
  // la misma velocidad a la vuelta. 27D700/27D610 acumulan y saturan el alfa.
  const bool pal = lienzo && in.dm->pal50;
  const float paso = lienzo ? (pal ? 1.2f : 1.f) : dt * 60.f;
  cambio_campos_ = lienzo ? cambio_campos_ + dt * (pal ? 50.f : 60.f) : 1.f;
  while (cambio_campos_ >= 1.f && cambio_fase_ != 0) {
    cambio_campos_ -= 1.f;
    cambio_t_ += paso;
    if (cambio_fase_ == 1) {
      g_salida_saga = true;
      const float dur = cambio_dir_ == 1 ? 180.0f : cambio_dir_ == 2 ? 240.0f : 20.0f;
      if (lienzo ? cambio_t_ >= dur : cambio_t_ > dur) {
        cambio_fase_ = 2;
        cambio_t_ = 0;
        if (lienzo) REXLOG_INFO("dbz3 iw mapa: lienzo salida dir={} paso={:.1f}", cambio_dir_, paso);
      }
    } else if (cambio_fase_ == 2) {
      if (lienzo) cambio_negro_ = std::min(1.f, cambio_negro_ + paso * .02f);
      if (lienzo ? cambio_negro_ < 1.f : cambio_t_ <= 50.f) continue;
      cambio_fase_ = 3;
      cambio_t_ = 0;
      g_salida_saga = false;
      const auto& cas = Cas(in);
      if (cambio_mision_ >= 0 && cambio_mision_ < int(cas.size())) {
        sel_ = cambio_mision_;
        mx_ = -1;
        if (g_mo.vivo && g_mo.cambio) {   // iw-mapa: posicion por defecto del area y casillas de golpe
          mx_ = cx_ = g_mo.pos_defecto[0], my_ = cy_ = g_mo.pos_defecto[1];
          g_mo.reiniciar = true, g_mo.de_golpe = true, g_mo.conservar = true;
        }
      }
      if (cambio_saga_ >= 0) ev_saga_ = cambio_saga_;
      if (lienzo) {
        REXLOG_INFO("dbz3 iw mapa: lienzo negro saga={}", cambio_saga_);
        break;   // presentar el negro completo; conservar los campos pendientes
      }
    } else if (cambio_fase_ == 3) {
      if (lienzo) cambio_negro_ = std::max(0.f, cambio_negro_ - paso * .02f);
      if (lienzo ? cambio_negro_ > 0.f : cambio_t_ <= 50.f) continue;
      cambio_fase_ = 0;
      cambio_t_ = 0;
      FinCambioSaga(in);
    }
  }
}

// ---- Desbloqueo de capsulas ----
namespace {
// Una entrada de la tabla de prerrequisitos (registro de 0x10 B en RAM 0x5C6030, cargada al arrancar por
// Capsule_LoadAndInitData EU 0x2AB8E0): +0x00 tipo (0x06 = basta con UNA de sus capsulas, el resto = todas) y
// +0x06/+0x08/+0x0A los IDs de capsula (0xFFFF = hueco).
struct PrerrequisitoCapsula {
  int tipo = 0;
  int caps[3] = {-1, -1, -1};
};
// EU 0x2AB590 Capsule_UpdateUnlockFlagsAt0xC4: recorre las capsulas cuyo byte de estado esta a 0 y, si tiene sus
// prerrequisitos hechos (byte con la mascara 0xF0 en 0xE0; tipo 6, con uno basta), la marca 0x80 (desbloqueada).
// `indice` es CapsuleModerator (EU 0x2AB730): ID de capsula -> posicion en el registro.
void DesbloquearCapsulasAt0xC4(const std::vector<PrerrequisitoCapsula>& tabla, const std::vector<int>& indice,
                               std::vector<uint8_t>& estado) {
  for (size_t n = 1; n < tabla.size() && n < estado.size(); ++n) {
    if (estado[n] != 0) continue;
    int hechos = 0, total = 0;
    for (int k = 0; k < 3; ++k) {
      const int id = tabla[n].caps[k];
      // EU 0x2AB730 CapsuleModerator (ID de capsula -> posicion en el registro; -1 si no esta)
      if (id < 0 || id >= int(indice.size()) || indice[size_t(id)] < 0) continue;
      ++total;
      const size_t pos = size_t(indice[size_t(id)]);
      if (pos < estado.size() && (estado[pos] & 0xF0) == 0xE0) ++hechos;
    }
    if (tabla[n].tipo == 6 ? hechos != 0 : (hechos != 0 && hechos == total)) estado[n] = 0x80;
  }
}
}  // namespace

bool PantallaDM::ActualizarRegistro(const InfoDM& in, bool forzar, bool guardar_menu) {
  // EU 0x2B81D0 Save_UpdateRecordIfChanged: compara el registro guardado con los contadores y, si CUALQUIERA cambio,
  // reescribe el bloque entero (no campo a campo); si no, no toca nada. Los contadores del original son los globals
  // 0x5C1510..0x5C1530 y el bloque 0x5C1AD4 (0x2A2 B) con la posesion de capsulas 0x5C1554 (0x580 B); en el port el
  // equivalente son las claves de progreso de la historia, y el bloque de capsulas son los `iw_cap_<mision>_<k>` que
  // entrega GanarIW (pasarela_misiones.cpp) [H] el significado exacto de cada global del original.
  const int hechas = in.hecho, road = LeerProgreso("iw_road_hecho", 0), zeni = LeerProgreso("iw_zeni", 0),
            bolas = LeerProgreso("iw_bolas", 0), eventos = LeerProgreso("iw_eventos", 0),
            esferas = LeerProgreso("iw_esferas", 0);
  int caps = 0;
  if (in.tabla) {
    for (const MisionTablaIW& m : *in.tabla)
      for (int k = 0; k < 3; ++k)
        if (m.caps[k] > 0 && LeerProgreso("iw_cap_" + std::to_string(m.numero) + "_" + std::to_string(k), 0) > 0) ++caps;
  }
  char nuevo[160];
  std::snprintf(nuevo, sizeof(nuevo), "1,%d,%d,%d,%d,%d,%d,%d", hechas, road, zeni, bolas, eventos, caps, esferas);
  const int campos[8] = {1, hechas, road, zeni, bolas, eventos, caps, esferas};
  static const char* const kClaves[8] = {"iw_reg_0", "iw_reg_hechas", "iw_reg_road", "iw_reg_zeni",
                                         "iw_reg_bolas", "iw_reg_eventos", "iw_reg_caps", "iw_reg_esferas"};
  bool igual = true;
  bool existe = false;
  for (int i = 0; i < 8; ++i) {
    const int v = LeerProgreso(kClaves[i], i == 0 ? 0 : -1);
    existe = existe || (i == 0 ? v != 0 : v >= 0);
    if (v != campos[i]) igual = false;
  }
  if (!forzar && REXCVAR_GET(dbz3_iw_mapa_menu_verificado) && LeerProgreso("iw_guardado", 0) == 1) {
    // Antes del refresco automatico: que el mismo proceso pueda reescribir los contadores
    // no demuestra que al reabrir el mapa se hayan recuperado los del guardado anterior.
    REXLOG_INFO("dbz3 iw mapa: registro previo igual={} actual={} turno={}", int(igual), nuevo,
                LeerProgreso("iw_reg_turno", -1));
  }
  if (igual && existe && !forzar) return true;   // ningun campo cambio: no se escribe (salvo guardado explicito)
  const bool primera = !existe;
  if (REXCVAR_GET(dbz3_iw_mapa_menu_verificado)) {
    // Un unico rename para el bloque y la marca del menu. PublicarProgreso
    // no devuelve resultado: alternar un testigo permite detectar un fallo
    // incluso al guardar dos veces sin cambiar de casilla ni de puntuacion.
    std::vector<std::pair<std::string, int>> bloque;
    for (int i = 0; i < 8; ++i) bloque.emplace_back(kClaves[i], campos[i]);
    if (guardar_menu) {
      bloque.emplace_back("iw_guardado", 1);
      bloque.emplace_back("iw_reg_turno", LeerProgreso("iw_reg_turno", 0) == 0 ? 1 : 0);
    }
    GuardarProgresoBatch(bloque);
    for (const auto& [clave, valor] : bloque) {
      if (LeerProgreso(clave, valor == 0 ? 1 : 0) != valor) {
        REXLOG_WARN("dbz3 iw mapa: registro no confirmado al releer {}", clave);
        return false;
      }
    }
    if (guardar_menu) REXLOG_INFO("dbz3 iw mapa: guardado verificado: {} turno {}", nuevo, bloque.back().second);
  } else {
    for (int i = 0; i < 8; ++i) GuardarProgreso(kClaves[i], campos[i]);
    if (guardar_menu) GuardarProgreso("iw_guardado", 1);
  }
  if (primera) {
    // EU 0x2ADA10 DragonMissionCapsules_: al no haber partida guardada, el original copia el estado de las capsulas de
    // las misiones (0x7D0..0x866 y 0x8D0..0x8DC) a +0xC4 del registro, recalcula los desbloqueos
    // (Capsule_UpdateUnlockFlagsAt0xC4 0x2AB590) y pone a 0xFF los rangos de las 128 fichas de luchador (+0x95C..).
    // En el port la partida nueva es "sin claves" (los rangos salen 0 = "-" en la ficha) y las capsulas ya las
    // entrega GanarIW, asi que el paso crea el registro y pasa el desbloqueo con la tabla de prerrequisitos vacia
    // (esa tabla viene de los datos de arranque, RAM 0x5C6030: no esta en el AFS, [H]).
    std::vector<PrerrequisitoCapsula> tabla;
    std::vector<int> indice;
    std::vector<uint8_t> estado;
    DesbloquearCapsulasAt0xC4(tabla, indice, estado);
    REXLOG_INFO("dbz3 iw mapa: registro de la historia nuevo (DragonMissionCapsules_ EU 0x2ADA10): {} capsulas de "
                "mision, {} misiones hechas", caps, hechas);
  } else {
    REXLOG_INFO("dbz3 iw mapa: Save_UpdateRecordIfChanged (EU 0x2B81D0): registro reescrito: {}", nuevo);
  }
  return true;
}

// EU 0x2AB070 ExtraCostumes_CapsulesModeration: si el personaje `id` (0..0x38) tiene el traje extra `traje` (2..9).
// El original devuelve 0 si el ID no tiene tabla; 1 para los trajes 0 y 1; y para 2..9 lee el ID de capsula de
// ExtraCostume_Capsules (ELF) y exige que su byte de estado tenga 0xE0 (CapsuleModerator sobre RAM 0x5C1554).
// [H] ni la tabla del ELF ni el registro de capsulas de la partida estan en el AFS: 0 y 1 salen siempre; 2..9, 0.
int TrajeExtraDisponible(int id, int traje) {
  if (id < 0 || id >= 0x39) return 0;
  if (traje < 2) return 1;
  return 0;
}

// EU 0x2AE4D0 DragonMission_RandomizeMatchSetup: sorteo de personajes, trajes y escenario para el combate aleatorio
// (lo llama GoBackToNewGame/LoadGame/Continue/TitleFunc, EU 0x002B0B00, con el codigo 3). El original marca los 42
// personajes de Model_CharacterIDs que tienen su capsula (CapsuleCharactersModeration), saca uno con Memory() % n,
// arma la lista de trajes del elegido (0 y 1 siempre; 2..9 segun ExtraCostumes_CapsulesModeration) y saca el
// escenario de los 1..16 de CapsuleStagesModeration saltando el 0xB (el infierno de las peliculas).
SetupAleatorioIW SeleccionAleatoriaIW() {
  static std::mt19937 rng{std::random_device{}()};
  std::vector<int> personajes;
  // EU 0x2AB310 CapsuleCharactersModeration (el original pregunta por la capsula de cada uno de los 42 personajes;
  // el port pregunta si el personaje tiene ficha en B3 con IWaB3)
  for (int id = 0; id <= 41; ++id)   // 42 fichas de Model_CharacterIDs
    if (IWaB3(id) >= 0) personajes.push_back(id);
  std::vector<int> escenarios;
  // EU 0x2AB270 CapsuleStagesModeration (1..16, y el bucle del original corta antes del 0xB)
  for (int e = 1; e < 0x11; ++e)
    if (e != 0xB) escenarios.push_back(e);
  SetupAleatorioIW s;
  if (personajes.empty() || escenarios.empty()) return s;
  s.jugador = personajes[rng() % personajes.size()];
  s.escenario = escenarios[rng() % escenarios.size()];
  // Trajes: la lista del original arranca con los dos de serie (0 y 1, local_b0 = {0,1}) y suma 2..9 con
  // ExtraCostumes_CapsulesModeration si el jugador tiene esa capsula (EU 0x2AB070, ver TrajeExtraDisponible).
  std::vector<int> trajes;
  for (int t = 0; t <= 9; ++t)
    if (TrajeExtraDisponible(s.jugador, t)) trajes.push_back(t);
  s.traje = trajes[rng() % trajes.size()];
  REXLOG_INFO("dbz3 iw: combate aleatorio (DragonMission_RandomizeMatchSetup EU 0x2AE4D0): personaje {} (B3 {}), "
              "traje {}, escenario {} (B3 {})", s.jugador, IWaB3(s.jugador), s.traje, s.escenario, MapaIW(s.escenario));
  REXLOG_INFO("dbz3 iw: sorteo ELF (0x2AE4D0): trajes disponibles {} (elegido {})", trajes.size(), s.traje);   // PAQ_MUNDO/2.A
  return s;
}


void PantallaDM::Elegir(const InfoDM& in, int mision) {
  // EU 0x2AFD00 DragonMissionSelectionSystem
  if (!in.dm) return;
  const auto& cas = Cas(in);
  for (size_t j = 0; j < cas.size(); ++j) {
    if ((mision >= 0x7D0 && mision <= 0x7E1) ? cas[j].tipo == 0 && cas[j].clave == mision : cas[j].mision == mision) {
      if (sel_ < 0 || cas[size_t(std::max(sel_, 0))].saga != cas[j].saga) mx_ = -1;   // otro mapa: sin paseo
      sel_ = int(j);
      ReiniciarMapa();   // entrar al mapa: Story_MapIntroDelayTick + aparicion de casillas
      PrepararEntradaMapa(in);   // y la cola de ordenes (5, 0xE, 10 y 1)
      return;
    }
  }
  if (sel_ < 0) {
    for (size_t j = 0; j < cas.size(); ++j) {
      if (cas[j].mision > 0) {
        sel_ = int(j);
        break;
      }
    }
    mx_ = -1;
    ReiniciarMapa();
    PrepararEntradaMapa(in);
  }
}

int PantallaDM::NivelCom() const {
  constexpr int k[6] = {0, 0, 1, 2, 2, 2};   // Very Easy, Easy -> Novato; Normal -> Experto; Hard, Very Hard, Z -> Avanzado
  return k[std::clamp(dificultad_, 0, 5)];
}

int PantallaDM::Rango(int puntos) {   // 0 C .. 4 Z. RE 2026-10-25: 3600/3000/2500/2000 son los puntos de los rangos
  // Z/S/A/B del bloque de dificultad 0 del #MSS de DATA_CMN 890/4 (medidos en la copia USA; el bloque 1 sube a
  // 6300/5300/4400/3400, etc.). Se usan los de la dificultad Normal, que es el fallback de las misiones sin rango.
  // EU 0x2AC0D0 Char_ComputeStatGrade (sus tres grados sumados dan el rango 0..4) [H] el port lo saca de los puntos:
  // los tres grados salen de las estadisticas del luchador, que no estan en el AFS de la mision.
  return puntos >= 3600 ? 4 : puntos >= 3000 ? 3 : puntos >= 2500 ? 2 : puntos >= 2000 ? 1 : 0;
}

// Goku del mapa en 3D, como en IW: DATA_CMN 1093 (el paquete del mapa, con el #DMD) trae a Goku en miniatura (huesos
// GKS_, como el del tablero de B2 pero otro archivo): hijos 0 #AMT, 1 #AMM (sus animaciones) y 2 #AMO (F1, 2026-10-16;
// los grupos 3-5 y 6-8 son otras figuras). Espera y andar: DBZ3_TEST_GOKU_IW_ANIM="espera,andar" (indices del 1093/1).
// RE 2026-10-25 (GeneralMapScripts EU 0x2FE270): espera 0 y a los 600 cuadros la 1; andar 2 (la 3 es con B).
namespace {
struct GokuMapa3D {
  ps2::Modelo m;
  std::vector<ps2::Tex> tx;
  std::vector<ps2::Anim> clips;   // #AMM 1093/1, por indice de clip
  float alto = 0, giro = 0, ymin = 1e9f, quieto = 0, t_ant = 0, t0 = 0;
  int entrada = -1;                // entrada de la tabla 0x498930 que suena (Story_GetSpriteField48, M+0x220)
  bool cargado = false;
};
GokuMapa3D g_gm;
void CargarGokuMapa() {
  // EU 0x300150 LoadWaitDragonMissionFunc1: carga los sprites del mapa (Char_InitAnimInstance con la animacion
  // 0x498930 del Goku, Sprite_DisplayHudSetByMode(0) y la matriz de camara). Aqui: el Goku 3D de DATA_CMN 1093 y sus
  // animaciones del #AMM hijo 1.
  if (g_gm.cargado) return;
  g_gm.cargado = true;
  AfsPs2 cmn;
  if (!cmn.Abrir(BuscarIW(), "DATA_CMN.AFS")) return;
  const std::vector<uint8_t> e = cmn.Entrada(1093);
  // DBZ3_TEST_GOKU_IW_TEX="hijo,relativa" (pruebas): #AMT del 1093 (el 0: blancas con detalles, el color lo pone el
  // material de cada parte) y claves sobre el reposo (como B2) o no
  int itx = 0, rel = 0;
  if (const char* v = std::getenv("DBZ3_TEST_GOKU_IW_TEX")) std::sscanf(v, "%d,%d", &itx, &rel);
  g_gm.m = ps2::CargarSuelto(HijoAmb(e, 2), HijoAmb(e, uint32_t(itx)), true, true, true);
  if (!g_gm.m.esq) return;
  const std::vector<uint8_t> amm = HijoAmb(e, 1);
  std::string largos;
  for (uint32_t i = 0; i < 32; ++i) {
    ps2::Anim a = ps2::LeerAnim(amm, i, g_gm.m.esq->padre.size());
    if (!a) break;
    a.relativa = rel != 0;
    largos += std::to_string(a.cuadros) + " ";
    g_gm.clips.push_back(std::move(a));
  }
  for (const auto& tr : g_gm.m.malla.tris)
    for (const auto& v : tr.p) g_gm.alto = std::max(g_gm.alto, v.y);
  g_gm.tx = ps2::Texturas(g_gm.m);
  REXLOG_INFO("dbz3 iw dm: Goku del mapa 3D (CMN 1093/2): {} triangulos, alto {:.1f}, clips (cuadros) {}",
              g_gm.m.malla.tris.size(), g_gm.alto, largos);
}
// EU 0x00136A60 CharacterWheelPoses2: mezcla dos poses del mismo esqueleto. El original hace dos etapas sobre los
// bloques de 3x4 de cada hueso: `u` elige A (0), B (1) o interpola (param_1) y `v` mezcla el resultado con la pose
// que ya habia (param_2; 1 = copia). Aqui las poses son mallas ya posadas por ps2::Posar (misma topologia): se
// interpolan posiciones y normales por vertice, igual que los VU del original.
void MezclarPosesIW(const ps2::Malla& a, const ps2::Malla& b, float u, float v, ps2::Malla& actual) {
  if (a.tris.size() != b.tris.size()) return;
  u = std::clamp(u, 0.0f, 1.0f);
  v = std::clamp(v, 0.0f, 1.0f);
  const bool hay_actual = actual.tris.size() == a.tris.size();
  ps2::Malla out = a;
  for (size_t i = 0; i < a.tris.size(); ++i) {
    const ps2::Malla::Tri& ta = a.tris[i];
    const ps2::Malla::Tri& tb = b.tris[i];
    const ps2::Malla::Tri& tc = hay_actual ? actual.tris[i] : ta;
    ps2::Malla::Tri& to = out.tris[i];
    for (int c = 0; c < 3; ++c) {
      ps2::V3 p{ta.p[c].x + (tb.p[c].x - ta.p[c].x) * u, ta.p[c].y + (tb.p[c].y - ta.p[c].y) * u,
                ta.p[c].z + (tb.p[c].z - ta.p[c].z) * u};
      ps2::V3 n{ta.n[c].x + (tb.n[c].x - ta.n[c].x) * u, ta.n[c].y + (tb.n[c].y - ta.n[c].y) * u,
                ta.n[c].z + (tb.n[c].z - ta.n[c].z) * u};
      if (hay_actual) {
        p = {tc.p[c].x + (p.x - tc.p[c].x) * v, tc.p[c].y + (p.y - tc.p[c].y) * v,
             tc.p[c].z + (p.z - tc.p[c].z) * v};
        n = {tc.n[c].x + (n.x - tc.n[c].x) * v, tc.n[c].y + (n.y - tc.n[c].y) * v,
             tc.n[c].z + (n.z - tc.n[c].z) * v};
      }
      const float largo = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
      if (largo > 1e-6f) n = {n.x / largo, n.y / largo, n.z / largo};
      to.p[c] = p;
      to.n[c] = n;
    }
  }
  actual = std::move(out);
}

// R23 IW-7 (tablero): tabla de MiniGokuAnimations (EU 0x498930, 0x20 por entrada, leida del SLES_553.47): clips del
// #AMM 1093/1 en orden y el cierre que mira Char_AdvanceAnimFrame (EU 0x31BC80) al acabar el ultimo: -1 se queda en su
// ultimo cuadro, -2 repite el ultimo clip, -3 vuelve al primero. 0 quieto, 1 aburrido (clip 1 una vez y el 2 en bucle),
// 2 anda, 3 corre (cuadrado), 4/6/0xC al elegir casilla, 8 resultado, 10 salida de saga.
constexpr int kTablaGoku[14][3] = {{0, -3, 0},  {1, 2, -2},   {3, -3, 0},   {4, -3, 0},  {5, 6, -2},  {7, -1, 0},
                                   {9, 10, -2}, {11, -1, 0},  {13, 23, -2}, {14, 0, -2}, {15, -1, 0}, {16, -1, 0},
                                   {20, 21, -2}, {22, -1, 0}};
// Clip y cuadro de la entrada `e` a los `f` cuadros (60/s) de empezarla.
const ps2::Anim* ClipGoku(int e, float f, float& cuadro) {
  const int* l = kTablaGoku[std::clamp(e, 0, 13)];
  int n = 0;
  while (n < 3 && l[n] >= 0) ++n;
  auto clip = [&](int i) -> const ps2::Anim* { return l[i] < int(g_gm.clips.size()) && g_gm.clips[size_t(l[i])] ? &g_gm.clips[size_t(l[i])] : nullptr; };
  for (int vuelta = 0; vuelta < 1000; ++vuelta)
    for (int i = 0; i < n; ++i) {
      const ps2::Anim* a = clip(i);
      if (!a) return nullptr;
      const float d = float(a->cuadros);
      if (f < d) { cuadro = f; return a; }
      if (i + 1 < n) { f -= d; continue; }
      if (l[n] == -1) { cuadro = d - 1; return a; }
      if (l[n] == -2) { cuadro = std::fmod(f - d, d); return a; }
      f -= d;   // -3: la lista otra vez
    }
  cuadro = 0;
  return clip(0);
}

// Goku del mapa de pie en `pie` (pantalla), `alto_px` de alto, mirando hacia (dx, dy) del mapa si anda; camara casi de
// frente y 20 grados desde arriba (la de R2 para el tablero de B2), con el cel shading de P4. `entrada`: la de la tabla
// que decide el original (mapa traducido); -1 = la decide el port (quieto/aburrido/anda).
bool DibGokuMapa(ImDrawList* dl, ImVec2 pie, float alto_px, float t, bool anda, float dx, float dy, int entrada, bool pal50) {
  CargarGokuMapa();
  if (!g_gm.m.malla || g_gm.alto <= 0) return false;
  if (anda && (dx != 0 || dy != 0)) g_gm.giro = std::atan2(dx, dy);
  // GeneralMapScripts (EU 0x2FE270): con la palanca (> 60) la 2 (la 3 con cuadrado); suelta, M+0x238 cuenta cuadros y
  // pasa a la 1 cuando supera 600 x fRam0049c7dc (10 s a 60 cuadros); cualquier movimiento lo pone a 0.
  if (anda)
    g_gm.quieto = 0;
  else
    g_gm.quieto += std::clamp(t - g_gm.t_ant, 0.0f, 0.1f) * (pal50 ? 50.0f : 60.0f);
  g_gm.t_ant = t;
  int e = entrada;
  if (g_salida_saga) e = 10;                 // EU 0x2FDF80: MiniGokuAnimations(ctx+0x76, 10, 0x498A70)
  else if (e < 0) e = anda ? 2 : g_pose_resultado ? 8 : int(g_gm.quieto) > (pal50 ? 720 : 600) ? 1 : 0;
  if (e != g_gm.entrada) {   // MiniGokuAnimations: la lista empieza de cero
    REXLOG_INFO("dbz3 iw dm: Goku del mapa, entrada {} -> {} (clips {} {}, quieto {:.0f} cuadros)", g_gm.entrada, e,
                kTablaGoku[std::clamp(e, 0, 13)][0], kTablaGoku[std::clamp(e, 0, 13)][1], g_gm.quieto);
    g_gm.entrada = e, g_gm.t0 = t;
  }
  float cuadro = 0;
  const ps2::Anim* elegida = ClipGoku(e, (t - g_gm.t0) * 60.0f, cuadro);
  static const ps2::Anim vacia;
  const ps2::Anim& an = elegida ? *elegida : vacia;
  static ps2::Malla pose;
  const bool anima = bool(an);
  if (anima) ps2::Posar(*g_gm.m.esq, an, cuadro / 60.0f, pose);
  // EU 0x00136A60 CharacterWheelPoses2 (lo llama Char_AdvanceAnimFrame EU 0x31BC80 cada cuadro): la pose nueva se
  // mezcla con la del cuadro anterior 8 cuadros al cambiar de animacion; despues, copia (param_2 = 1 como el original).
  static ps2::Malla anterior;
  static const ps2::Anim* anterior_anim = nullptr;
  static int mezcla = 0;
  const ps2::Anim* anim_actual = anima ? &an : nullptr;
  if (anim_actual != anterior_anim) {
    anterior_anim = anim_actual;
    mezcla = 8;
  }
  const ps2::Malla& objetivo = anima ? pose : g_gm.m.malla;
  if (anterior.tris.size() != objetivo.tris.size()) anterior = objetivo;
  MezclarPosesIW(objetivo, objetivo, 1.0f, mezcla > 0 ? 1.0f / float(mezcla + 1) : 1.0f, anterior);
  if (mezcla > 0) --mezcla;
  if (g_gm.ymin > 1e8f)
    for (const auto& tr : anterior.tris)
      for (const auto& v : tr.p) g_gm.ymin = std::min(g_gm.ymin, v.y);
  ps2::Camara cam;
  // EU 0x278800 Effect_SetViewMatrixFromMtx (la camara del mapa: matriz de vista construida aqui a mano)
  cam.fov = 0.785f;
  cam.c = pie;
  cam.h = ImVec2(450, 450);
  const float f = 450.0f / std::tan(cam.fov * 0.5f), d = g_gm.alto * f / std::max(alto_px, 1.0f);
  const float th = 0.35f, cth = std::cos(th), sth = std::sin(th);
  cam.m[0] = 1;
  cam.m[5] = cth, cam.m[9] = -sth;
  cam.m[6] = sth, cam.m[10] = cth;
  cam.m[15] = 1;
  cam.m[14] = -d;
  cam.ok = true;
  ps2::Escena esc;
  esc.Empezar();
  ps2::Escena::Toon toon;
  toon.borde = g_gm.alto * 0.009f;
  esc.Poner(cam, anterior, g_gm.tx, {0, -g_gm.ymin, 0}, g_gm.giro, 1.0f, toon);
  esc.Pintar(dl);
  return true;
}
}  // namespace

// Musica del mapa (R7): DragonMissionMiscPlayerFuncs (EU, iw_sles55347.c l. 385748) toca la pista de banco 2 (ADX_CMN)
// de la tabla EU 0x47DC80 (Dragon Mission) o 0x47DCA0 (Fighter's Road, mgr+0x4AC = 1) por el indice mgr[0xE6], que es
// la posicion del area del mapa en DAT_0049C348 (4 mapas: Tierra, Namek, GT, espacio) o DAT_0049C350 (4 tramos del
// Road). Valores leidos del ELF USA (0x47D680 = 35..41, 0x47D6A0 = 49..55; areas 0x49BD88 / 0x49BD90).
int PantallaDM::Pista(const InfoDM& in) const {
  const auto& cas = Cas(in);
  if (sel_ < 0 || sel_ >= int(cas.size())) return -1;
  const int saga = cas[size_t(sel_)].saga;
  return in.road ? 49 + std::clamp(saga, 0, 3) : 35 + MapaDeSaga(saga);
}

// Mapa de la saga de la casilla elegida (640 x 480 px del mapa en la pantalla, como en la PS2) con la camara siguiendo
// al Goku del mapa, que anda hasta la casilla; insignias de las misiones abiertas y dibujos de los minijuegos.
// EU 0x2F95A0 Story_MapRender
void PantallaDM::DibujarFondo(ImDrawList* dl, const ImGuiIO& io, float t, const InfoDM& in, bool vuelta_pendiente) {
  const auto& cas = Cas(in);
  if (sel_ < 0 || sel_ >= int(cas.size())) Elegir(in, std::clamp(in.hecho + 1, 1, kRegistros));
  if (sel_ < 0) return;
  const float dt = std::clamp(t - t_ultimo_, 0.0f, 0.1f);
  // Entrada al mapa (no hay aviso del coordinador): un hueco grande entre dos dibujos = mapa reabierto (vuelta de un
  // combate/minijuego). Tras un combate (VolverDelCombate) no se repite la intro: IW recarga las casillas con sus dos
  // esperas. ReiniciarMapa() tambien lo hace Elegir, que es el aviso exacto que existe hoy.
  // Con una ficha o pantalla encima, un tiron (carga de texturas del retrato elegido) no es una reentrada: antes
  // cerraba la ficha del minijuego (0x7E0, personaje 9) y MISSION START no llegaba.
  const bool encima = mini_ficha_ || edit_abierto_ || brillo_abierto_ || shenron_fase_ >= 0;
  // POST2: el hueco tiene que ser de cuadros SIN pintar el mapa, no solo de tiempo: con el PC cargado (y turbo x4) un
  // tiron de 150 ms dentro del mapa lo reiniciaba, Goku volvia a Kame House y la campana no abria la ficha.
  static int s_cuadro_ultimo = -100;
  const int cuadro = ImGui::GetFrameCount();
  const bool sin_pintar = cuadro - s_cuadro_ultimo > 2;
  s_cuadro_ultimo = cuadro;
  // Si el panel retiene la vuelta, el hueco del combate no es una entrada nueva al mapa.
  if (t_intro_ < 0 || (t - t_ultimo_ > 0.5f && sin_pintar && ordenes_.empty() && !encima && !vuelta_pendiente)) {
    if (volviendo_) {
      t_intro_ = REXCVAR_GET(dbz3_iw_mapa_intro_limite_original) ? 1.001f : 1.0f;
      ap_t_ = 1.0e6f;
      tcam_ = 1.0f;
    } else {
      ReiniciarMapa();
      PrepararEntradaMapa(in);
    }
  }
  t_ultimo_ = t;
  // EU 0x2F9100 Story_MapResultDelayTick
  // EU 0x2F9060 Story_MapReloadAfterDelayTick
  // H03: espera de resultado y recarga de iconos.
  if (volviendo_) {
    const float paso_vuelta = dt * 60.0f;
    if (reloj_vuelta_original_ && REXCVAR_GET(dbz3_iw_reloj_vuelta_suma_ee))
      t_vuelta_ = dbz3::iwmips::SumarRelojEE(t_vuelta_, paso_vuelta);
    else t_vuelta_ += paso_vuelta;
    if (!res_delay_hecho_ && t_vuelta_ >= 60.0f) {
      res_delay_hecho_ = true;
      // 0x2F9100 pone +0x34 a cero: 0x2F9060 empieza a contar en el siguiente tick.
      if (reloj_vuelta_original_) t_vuelta_ = 0.0f;
      g_pose_resultado = true;   // MiniGokuAnimations(...,8,...): la pose de resultado (EU 0x2F9100)
      REXLOG_INFO("dbz3 iw mapa: Story_MapResultDelayTick 60 cuadros: Goku vuelve a su sitio (pose 8)");
    }
    if (!recarga_hecha_ && t_vuelta_ > 100.0f) {
      recarga_hecha_ = true;
      volviendo_ = false;
      g_pose_resultado = false;
      REXLOG_INFO("dbz3 iw mapa: Story_MapReloadAfterDelayTick 100 superado: casillas recargadas (reloj={})",
                  reloj_vuelta_original_ ? "dos fases" : "compartido");
      if (estado_ == 4) SacarOrdenYRecargar();   // el comando 4 acaba aqui y devuelve el turno al despachador
    }
  }
  // EU 0x2F8790 Story_MapIntroDelayTick
  // Story_MapIntroDelayTick: +0,01 por cuadro (fRam0049c7dc = 1,0 a 60 Hz; 1,2 en el modo de 50) y al
  // pasar de 1,0 se pasa al scroll (101 cuadros a paso 1 desde cero).
  if (EnIntroMapa()) {
    t_intro_ += 0.01f * dt * 60.0f;
    if (!EnIntroMapa()) {
      t_intro_ = 1.001f;
      ap_t_ = 0;      // Story_MapObjectsAppearTick empieza a contar
      tcam_ = 0;      // Story_MapScrollToTargetTick arranca con su acumulador a 0
      bloqueo_scroll_ = true;   // B3: el original recarga los mandos al pasar el scroll de 1,0 (cuadro 101)
      REXLOG_INFO("dbz3 iw mapa: intro acabada (cuadro 101: > 1,0); aparecen {} casillas", cas.size());
      // Desde aqui manda el despachador: la cola (5 entrar en la saga, 0xE camara, 10 iconos, 1 desbloqueos) la
      // preparo PrepararEntradaMapa. EmpezarEventos solo se llamaba aqui antes de tener la cola.
    }
  } else {
    ap_t_ += dt * 60.0f;
  }
  const bool listo = !EnIntroMapa();
  // EU 0x2F98D0 DragonMissionMiscPlayerFuncs: con el mapa listo y sin estado en curso, ejecuta la primera orden de la
  // cola. Los mandos estan descargados (bloqueo_scroll_) hasta que el scroll pasa de 1,0, como LoadWaitPlayerCommands.
  if (listo && estado_ == 7 && !bloqueo_scroll_ && !volviendo_ && cambio_fase_ == 0 && ev_ < 0 && !ordenes_.empty())
    DespacharOrden(in);
  // EU 0x2FF3E0 Story_MapWaitThenPop (comando 0xF)
  if (listo && estado_ == 0xF) EsperarYPop(float(ordenes_.empty() ? 0 : ordenes_.front().arg));
  if (cambio_fase_ != 0) PasoCambioSaga(dt, in);
  // EU 0x2B81D0 Save_UpdateRecordIfChanged: al abrir el mapa y cuando cambia la mision superada (cache 0,5 s: leer el
  // progreso abre el fichero).
  if (t - t_registro_ > 0.5f && hecho_registro_ != in.hecho) {
    t_registro_ = t;
    hecho_registro_ = in.hecho;
    ActualizarRegistro(in);
  }
  const CasillaDM& c = cas[size_t(sel_)];
  // HUECOS-09: en partida nueva (ninguna mision hecha) el original deja a Goku en la posicion por defecto del area.
  // POST2: con una casilla puesta por la prueba (DBZ3_IW_MISION / DBZ3_TEST_IW_CASILLA) Goku va a esa casilla, no a
  // la posicion de partida nueva (Kame House): si no, la mision 1 nunca abria su ficha en iw_campana.
  const bool ini_def = mx_ < 0 && REXCVAR_GET(dbz3_iw_mapa_inicio_original) && in.hecho == 0 && !in.road && !g_casilla_de_prueba;
  if (mx_ < 0) {
    mx_ = cx_ = c.x;
    my_ = cy_ = c.y;
  }
  // tanda4 iw-mapa: con el ajuste dbz3_iw_mapa_original el mapa corre las funciones del ELF (aparicion, palanca, seleccion).
  // Los mandos del cuadro los pone Mapa() (g_mo.libre_cuadro/pulsa_pend); los dibujos de fondo de otras pantallas no mueven nada.
  bool orig = false;
  if (!g_mo.apagado && MI::g_activa && MI::g_activa()) {
    if (g_mo.dueno != this || !g_mo.vivo || g_mo.reiniciar || g_mo.road != in.road || g_mo.saga != c.saga) {
      if (g_mo.dueno != this || g_mo.road != in.road) g_mo.de_golpe = false;
      orig = IniciarMapaOrig(this, in, c.saga, mx_, my_, t, ini_def);
      if (orig && ini_def && g_mo.out.pos_defecto[0] > 0) {
        mx_ = cx_ = g_mo.out.pos_defecto[0], my_ = cy_ = g_mo.out.pos_defecto[1];
        REXLOG_INFO("dbz3 iw mapa inicio original: goku={:.0f},{:.0f}", mx_, my_);
      }
    } else {
      orig = true;
    }
  }
  const int m = MapaDeSaga(c.saga);
  ImTextureID atlas{};
  if (REXCVAR_GET(dbz3_tablero_hd) && m >= 0 && m < 4) {
    if (!tex_) tex_ = std::make_shared<Cache>();
    if (!tex_->intento[m]) {
      if (auto* dr = dbz3::launcher::PreviewDrawer()) {
        const auto img = tableros::TerrenoIW(in.dm->piezas[m], m);
        if (img) tex_->terreno[m] = dr->CreateTexture(img.w, img.h, rex::ui::ImmediateTextureFilter::kLinear,
                                                      true, img.rgba.data());
        tex_->intento[m] = true;
        if (!tex_->terreno[m]) REXLOG_WARN("dbz3 iw mapa: falta atlas HD {}, se usa la vista anterior", m);
      }
    }
    atlas = reinterpret_cast<ImTextureID>(tex_->terreno[m].get());
  }
  const bool infinito = atlas && orig && REXCVAR_GET(dbz3_iw_mapa_infinito);
  const bool libre_cuadro = orig && g_mo.libre_cuadro && listo && estado_ == 7 && !bloqueo_scroll_ && !volviendo_ &&
                            cambio_fase_ == 0 && ev_ < 0 && ordenes_.empty() && !g_mo.cambio;
  g_mo.libre_cuadro = false;
  if (orig && libre_cuadro) {
    RefrescarMandoMapa();
    const float hz = in.dm->pal50 ? 50.0f : 60.0f;
    g_mo.acc += dt * hz;
    int pasos = std::min(int(g_mo.acc), 4);
    g_mo.acc -= float(int(g_mo.acc));
    for (; pasos > 0; --pasos) {
      MI::Entrada e;
      e.libre = true;
      e.infinito = infinito;
      e.road = in.road;
      e.saga = c.saga;
      e.paso = in.dm->pal50 ? 1.2f : 1.0f;
      e.mant = g_mo_mant.load();
      e.pulsa = g_mo.pulsa_pend;
      if ((e.pulsa & 0xC00) == 0xC00) e.pulsa &= ~0xC00;
      e.lx = g_mo_lx.load(), e.ly = g_mo_ly.load();
      e.t = uint64_t(t * hz);
      g_mo.pulsa_pend = 0;
      if (!MI::g_paso(e, g_mo.out)) {
        g_mo.apagado = true, g_mo.vivo = false, orig = false;
        break;
      }
      if (!g_mo.libre_ult && std::getenv("DBZ3_TEST_IW_DIAG"))
        REXLOG_INFO("dbz3 iw mapa: mandos libres saga {} reloj {} Hz", c.saga, int(hz));
      g_mo.libre_ult = true;
      float dx = g_mo.out.goku[0] - mx_, dy = g_mo.out.goku[1] - my_;
      if (infinito) {
        dx = tableros_iw::Delta(dx, 1280);
        dy = tableros_iw::Delta(dy, 960);
      }
      if (std::hypot(dx, dy) > 1.0e-3f) g_mo.cara[0] = dx, g_mo.cara[1] = dy;
      mx_ = g_mo.out.goku[0], my_ = g_mo.out.goku[1];
      const int f = g_mo.out.sel;
      g_mo.sobre = f >= 0 && f < MI::kFilas && g_mo.fila_j[size_t(f)] >= 0;
      if (g_mo.sobre) sel_ = g_mo.fila_j[size_t(f)];
      {   // diagnostico (EQ1): donde esta Goku y la casilla del cursor cuando cambia "sobre"/fila
        static const bool diag_iw = std::getenv("DBZ3_TEST_IW_DIAG") != nullptr;   // solo pruebas: no ensucia el log de serie
        static int ult_f = -2; static bool ult_s = false;
        static float ult_x = 0, ult_y = 0;
        if (diag_iw && (f != ult_f || g_mo.sobre != ult_s || std::hypot(mx_ - ult_x, my_ - ult_y) > 8.0f)) {
          ult_f = f, ult_s = g_mo.sobre, ult_x = mx_, ult_y = my_;
          REXLOG_INFO("dbz3 iw mapa original: goku en {:.0f},{:.0f}, fila {} sobre {}, cursor casilla {} en {:.0f},{:.0f} (mision {})", mx_, my_, f, g_mo.sobre, sel_,
                      cas[size_t(sel_)].x, cas[size_t(sel_)].y, cas[size_t(sel_)].mision);
        }
      }
      const int regreso = g_mo.regreso_manual;
      g_mo.regreso_manual = -1;
      for (int i = 0; i < g_mo.out.n_ord; ++i) {
        const MI::Orden& o = g_mo.out.ord[i];
        if (o.cmd == 2) {   // L1/R1: cambio de saga (el original encadena 2, 5, 0xE, 10, 3, 1, 8; el port lleva el 2)
          g_mo.cambio = true, g_mo.cambio_dir = o.arg, g_mo.cambio_area = g_mo.out.area_destino;
          g_mo.cambio_boton = dbz3::iw::BotonSaga(c.saga, g_mo.cambio_area, e.pulsa);
          if (!in.road && g_mo.cambio_boton == 1)
            g_mo.regreso_manual = c.saga;
          g_mo.pos_defecto[0] = g_mo.out.pos_defecto[0], g_mo.pos_defecto[1] = g_mo.out.pos_defecto[1];
        }
        if (o.cmd == 9 || (g_mo.out.transicion && o.cmd == 0x10)) {
          // La fila confirmada por el ELF tiene precedencia sobre el cursor
          // del ultimo paso de movimiento, tambien al salir del fundido.
          g_mo.conf_fila = g_mo.out.conf_fila;
          if (g_mo.conf_fila >= 0 && g_mo.conf_fila < MI::kFilas) {
            const int j = g_mo.fila_j[size_t(g_mo.conf_fila)];
            if (j >= 0 && cas[size_t(j)].saga == c.saga) sel_ = j;
          }
          g_mo.conf = true;
        }
      }
      if (g_mo.out.cerrojos && !in.road) {   // avance automatico de saga: el cerrojo del area queda gastado (0xE1)
        const int antes = LeerProgreso("iw_cerrojos", 0), ahora = antes | int(g_mo.out.cerrojos);
        if (ahora != antes) {
          GuardarProgreso("iw_cerrojos", ahora);
          REXLOG_INFO("dbz3 iw mapa: cerrojos de area {:#x} gastados (EU 0x2FE270 |= 0xE1)", ahora);
          if (g_mo.cambio && ReboteDeSaga(regreso, g_mo.cambio_area, e.pulsa, ahora & ~antes)) {
            g_mo.cambio = false;
            g_mo.reiniciar = g_mo.de_golpe = g_mo.conservar = true;
            REXLOG_INFO("dbz3 iw mapa: L1 conserva saga {} tras consumir el avance pendiente a {}", c.saga, regreso);
            break;
          }
        }
      }
      // Un cuadro lento puede abarcar hasta cuatro pasos. No ejecutar mas
      // mandos del area saliente ni sobrescribir la orden de confirmacion.
      if (g_mo.cambio || g_mo.conf) break;
    }
  } else if (orig) {
    g_mo.libre_ult = false;
    g_mo.acc = 0;
    g_mo.pulsa_pend = 0;
  }
  constexpr float kX0 = 300, kX1 = 980, kY0 = 225, kY1 = 735;
  if (listo && !orig) {   // durante la espera de entrada, Goku y la camara se quedan quietos (el original no carga mandos)
    const float k1 = 1.0f - std::exp(-dt * 6.0f);
    mx_ += (c.x - mx_) * k1;
    my_ += (c.y - my_) * k1;
  }
  // EU 0x2F8830 _StartUnlock___Func
  if (ev_ >= 0) {
    // _StartUnlock___Func (EU 0x2F8830): panea la camara hasta la casilla de evento con el mismo esquema que
    // Story_MapScrollToTargetTick (0,01 por cuadro, salto a menos de 2 px) y con el clamp x 300..980, y 225..735.
    const auto& evs = in.road ? in.dm->eventos_road : in.dm->eventos;
    if (ev_ < int(evs.size())) {
      const CasillaDM& e = evs[size_t(ev_)];
      const float ox = std::clamp(e.x, kX0, kX1), oy = std::clamp(e.y, kY0, kY1);
      if (ev_fase_ == 0) {
        if (std::hypot(ox - cx_, oy - cy_) < 2.0f) {
          cx_ = ox, cy_ = oy, ev_t_ = 1.0f;
        } else {
          cx_ += (ox - cx_) * ev_t_;
          cy_ += (oy - cy_) * ev_t_;
        }
        if ((ev_t_ += 0.01f * dt * 60.0f) > 1.0f) {
          cx_ = ox, cy_ = oy;
          SonidoEvento(e);
          if (e.tipo == 3) {   // _StartUnlock___Func2: 420 cuadros (1,0 por cuadro) y memset(M+0x2B0, 0, 0x30)
            ev_fase_ = 1;
            ev_espera_ = 0;
            ev_temblor_ = true, ev_off_x_ = 25.0f, ev_off_y_ = ev_vel_x_ = ev_vel_y_ = ev_acc_ = 0;   // +0xAB..+0xB5
          } else {             // tipo 4: Story_RefreshSpriteNode(1,1) + sonido 0x16 y a seguir, sin espera
            TerminarEvento(in);
          }
        }
      } else {
        // EU 0x2F86B0 "StartUnlock!!"Func2: 420 cuadros (+0x34 > 420, fRam0049c7dc = 1,0) y luego memset(M+0x2B0, 0, 0x30): paneo y temblor a cero
        ev_espera_ += dt * 60.0f;
        if (ev_espera_ > 420.0f) {
          ev_temblor_ = false, ev_off_x_ = ev_off_y_ = 0;   // +0xAB = 0, +0xB8/+0xB9 = 0
          TerminarEvento(in);
        }
      }
      cx_ = std::clamp(cx_, kX0, kX1), cy_ = std::clamp(cy_, kY0, kY1);
    } else {
      ev_ = -1, bloqueo_scroll_ = false, tcam_ = 0;   // no deberia pasar: no dejar los mandos bloqueados
    }
  } else if (listo) {
    // EU 0x2F9280 Story_MapCameraUpdate
    // EU 0x2F8390 Story_MapScrollToTargetTick
    // aplicar_estudios (entrega 16 P4): objetivo = Goku del
    // mapa (+0x1D0) limitado a x [300, 980] e y [225, 735]; camara += (objetivo - camara) * t, t += 0,01 por cuadro y
    // vuelve a 0 al pasar de 1; a menos de 2 px, la camara salta al objetivo con t = 1; despues se limita igual.
    const float ox = std::clamp(mx_, kX0, kX1), oy = std::clamp(my_, kY0, kY1);
    if (orig && g_mo.libre_ult) {   // iw-mapa: Story_MapCameraUpdate pone la camara en Goku (topes x 300..980, y 225..735)
      cx_ = g_mo.out.cam[0], cy_ = g_mo.out.cam[1], tcam_ = 1.0f;
    } else if (std::hypot(ox - cx_, oy - cy_) < 2.0f) {
      cx_ = ox, cy_ = oy, tcam_ = 1.0f;
    } else {
      cx_ += (ox - cx_) * tcam_;
      cy_ += (oy - cy_) * tcam_;
    }
    if ((tcam_ += 0.01f * dt * 60.0f) > 1.0f) {
      tcam_ = 0;
      if (bloqueo_scroll_) {
        bloqueo_scroll_ = false;
        REXLOG_INFO("dbz3 iw mapa: Story_MapScrollToTargetTick 1,0 superado: mandos recargados");
      }
    }
    cx_ = std::clamp(cx_, kX0, kX1), cy_ = std::clamp(cy_, kY0, kY1);
  } else {
    cx_ = std::clamp(cx_, kX0, kX1), cy_ = std::clamp(cy_, kY0, kY1);
  }
  // EU 0x2F9280 Story_MapCameraUpdate: el muelle del temblor, un paso por cuadro de 60 Hz
  if (ev_temblor_) {
    for (ev_acc_ += dt * 60.0f; ev_temblor_ && ev_acc_ >= 1.0f; ev_acc_ -= 1.0f) {
      ev_vel_x_ = (ev_vel_x_ - ev_off_x_ * 0.8f) * 0.98f;
      ev_vel_y_ = (ev_vel_y_ - ev_off_y_ * 0.8f) * 0.98f;
      ev_off_x_ += ev_vel_x_, ev_off_y_ += ev_vel_y_;
      if (ev_vel_x_ * ev_vel_x_ + ev_vel_y_ * ev_vel_y_ <= 0.010000001f &&
          ev_off_x_ * ev_off_x_ + ev_off_y_ * ev_off_y_ <= 0.010000001f)
        ev_temblor_ = false, ev_off_x_ = ev_off_y_ = 0;   // = el memset(M+0x2B0, 0, 0x30) del original
    }
  }
  const bool lienzo = REXCVAR_GET(dbz3_iw_mapa_lienzo);
  const auto area = AreaMapa(io);
  const S::Imagen gi = atlas ? S::Imagen{{0, 0}, io.DisplaySize} :
                       lienzo ? S::Imagen{area.p0, area.p1} : S::GuestImage(io);
  const ImVec2 D = gi.Size();
  if (D.x <= 0 || D.y <= 0) return;
  // I03 (studies 4): 1:1 con la pantalla de 640x480 del original (640 px de mapa a lo alto).
  // Antes kZoom = 1,7: se veian 282 px de mapa de alto (1,7x mas cerca) y los iconos salian
  // un 70 % mas grandes que en el original. Con 1,0 el alto visible es 480 y el ancho 853
  // (16:9 muestra mas mapa a los lados; el alto coincide con el original).
  constexpr float kZoom = 1.0f;
  // El atlas mide 1280x960, pero no se presenta una loseta entera. El EE
  // guarda 600x450 en 0x49C84C/50 (kImPantallaM); WorldToScreen suma
  // 300/225 y el scroll satura en 980/735. 640x480 es la via anterior.
  const float vh = (atlas || lienzo ? 450.0f : 480.0f) / kZoom;
  // Ancho visible real: 600 en 4:3 (original); en pantallas anchas el tope evita la franja negra tras el borde.
  const float s = D.y / vh, vw = lienzo ? std::max(600.0f, io.DisplaySize.x / s) : D.x / s;
  // Pantallas muy anchas: ademas, sin salirse del mapa de 1280 x 960.
  const float vx = lienzo ? cx_ : cx_ + 20, vy = lienzo ? cy_ : cy_ + 15;
  // La camara de los eventos sigue siendo la del guion. En libre y al abrir
  // la ficha conservar el centro periodico aunque no se lea el mando ese campo.
  const bool vuelta = infinito && orig && ev_ < 0 && !bloqueo_scroll_ && listo;
  const float camx = vuelta ? mx_ : atlas ? cx_ : vw >= 1280 ? 640.0f : std::clamp(vx, vw * 0.5f, 1280 - vw * 0.5f);
  const float camy = vuelta ? my_ : atlas ? cy_ : vh >= 960 ? 480.0f : std::clamp(vy, vh * 0.5f, 960 - vh * 0.5f);
  flechas_[0] = listo && cy_ > 225.0f + 1;
  flechas_[1] = listo && cy_ < 735.0f - 1;
  flechas_[2] = listo && cx_ > 300.0f + 1;
  flechas_[3] = listo && cx_ < 980.0f - 1;
  if (vuelta) flechas_[0] = flechas_[1] = flechas_[2] = flechas_[3] = true;
  // EU 0x2F8370 Story_WorldToScreenX
  // EU 0x2F8350 Story_WorldToScreenY
  // EU 0x31B5A0 Story_SpriteApplyWorldScreenPos (mundo -> pantalla: se resta la camara y se suma la mitad del lienzo)
  // P0 = Goku 3D (matriz de vista, sin temblor); P = sprites del mapa, con el temblor +0xB8/+0xB9
  auto P0 = [&](float x, float y) { return ImVec2(gi.p0.x + D.x * 0.5f + (x - camx) * s, gi.p0.y + D.y * 0.5f + (y - camy) * s); };
  auto P = [&](float x, float y) { return P0(x + ev_off_x_, y + ev_off_y_); };
  // EU 0x2F8350/70: el ancho de la ventana no interviene en WorldToScreen.
  // Solo el recorte de las losetas puede crecer; en los extremos no hay
  // terreno mas alla de [0,1280]: el tope de camx usa el ancho visible.
  // Cada borde depende de su propia loseta, incluido el desplazamiento del temblor.
  const ImVec2 fondo0(lienzo && !atlas ? std::max(0.f, P(0, 0).x) : gi.p0.x, gi.p0.y);
  const ImVec2 fondo1(lienzo && !atlas ? std::min(io.DisplaySize.x, P(1280, 0).x) : gi.p1.x, gi.p1.y);
  // Una misma traslacion para todo el sprite, nunca aplicar modulo por vertice.
  auto proyectar = [&](const CasillaDM& nodo) {
    const float dx = vuelta ? tableros_iw::Delta(nodo.x - camx, 1280) - (nodo.x - camx) : 0;
    const float dy = vuelta ? tableros_iw::Delta(nodo.y - camy, 960) - (nodo.y - camy) : 0;
    return [&, dx, dy](float x, float y) { return P(x + dx, y + dy); };
  };
  if (lienzo) {
    dl->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, 255));
    dl->PushClipRect(fondo0, fondo1, true);
  } else {
    dl->AddRectFilled(gi.p0, gi.p1, IM_COL32(0, 0, 0, 255));
  }
  // Pinta las Entradas que devuelve ama::Pool: se respeta la ventana de textura en texeles (e.uv), el tinte y el
  // alfa que salen de las pistas del #AMA (el tinte[3] de la pista de color es el alfa de la entrada original).
  auto PintarAma = [&](const std::vector<ama::Entrada>& es, auto T, auto IMG, auto CLAVE, int alfa = 255,
                       bool gris = false, bool suma = false, int sin_tex = -1) {
    for (const ama::Entrada& e : es) {
      if (e.SinTextura()) continue;
      const Imagen& im = IMG(int(e.textura));
      if (!im) continue;
      const ImVec2 p0 = T(e.pos[0] + e.rect[0], e.pos[1] + e.rect[1]);
      const ImVec2 p1 = T(e.pos[0] + e.rect[2], e.pos[1] + e.rect[3]);
      int a = int(std::clamp(e.tinte[3], 0.0f, 1.0f) * 255.0f + e.rgba[3] + 0.5f);
      a = a * alfa / 255;
      const int r = gris ? 110 : int(std::clamp(e.tinte[0], 0.0f, 1.0f) * 255.0f + 0.5f);
      const int g = gris ? 110 : int(std::clamp(e.tinte[1], 0.0f, 1.0f) * 255.0f + 0.5f);
      const int b = gris ? 110 : int(std::clamp(e.tinte[2], 0.0f, 1.0f) * 255.0f + 0.5f);
      if (int(e.textura) == sin_tex) continue;   // EU 0x31B5A0: el New! de una casilla superada no se pinta
      Imagen2(dl, CLAVE(int(e.textura)), im, p0, p1, ImVec4(e.uv[0], e.uv[1], e.uv[2], e.uv[3]),
              IM_COL32(r, g, b, std::clamp(a, 0, 255)));
      // E1572: la suma de color de la pista (destello blanco del New!, 81 cuadros). En PS2 el color del vertice es
      // 128*tinte + suma (tope 255) y la textura se modula por c/128: lo que pasa de 128*tinte se anade en un pase aditivo.
      if (suma && !gris && (e.rgba[0] | e.rgba[1] | e.rgba[2])) {
        auto extra = [&](int k) {
          const float t0 = std::clamp(e.tinte[k], 0.0f, 1.0f);
          return int(std::clamp(std::min(255.0f, 128.0f * t0 + float(e.rgba[k])) / 128.0f - t0, 0.0f, 1.0f) * 255.0f + 0.5f);
        };
        dl->AddCallback(rex::ui::kImDrawBlendAdditive, nullptr);
        Imagen2(dl, CLAVE(int(e.textura)), im, p0, p1, ImVec4(e.uv[0], e.uv[1], e.uv[2], e.uv[3]),
                IM_COL32(extra(0), extra(1), extra(2), std::clamp(a, 0, 255)));
        dl->AddCallback(rex::ui::kImDrawBlendAlpha, nullptr);
      }
    }
  };
  const bool ama_ok = AsegurarAmaMapa(m);
  if (atlas) {
    // Cuatro piezas planas, una sola textura con muestreo periodico en ambos ejes.
    const auto origen = P(0, 0);
    auto uv = [&](ImVec2 p) { return ImVec2((p.x - origen.x) / (1280 * s), (p.y - origen.y) / (960 * s)); };
    dl->AddImage(atlas, fondo0, fondo1, uv(fondo0), uv(fondo1));
  } else if (ama_ok) {
    // EU 0x2F95A0 Story_MapRender: pasada de mascara 1 (las cuatro losetas del mapa). Los objetos 1/61/113/76 del
    // #AMA 334/2 son exactamente las cuatro piezas de 640x480 en (0,0), (640,0), (0,480), (640,480).
    static constexpr int kPiezasTex[4][4] = {{9, 10, 11, 12}, {22, 23, 24, 25}, {48, 49, 50, 51}, {32, 33, 34, 35}};
    auto ImagenMapa = [&](int tex) -> const Imagen& {
      for (int i = 0; i < 4; ++i)
        if (kPiezasTex[m][i] == tex) return in.dm->piezas[m][i];
      return De(in.dm->hud, tex);
    };
    std::vector<ama::Entrada> es;
    ama::Contexto ctx;
    g_ama_mapa.pool.Pases(0, 1, dt * 60.0f, ctx, es);
    PintarAma(es, P, ImagenMapa, [&](int tex) {
      for (int i = 0; i < 4; ++i)
        if (kPiezasTex[m][i] == tex) return 100 + m * 4 + i;   // misma clave de cache que las piezas de siempre
      return 4000 + tex;
    });
  } else {
    for (int i = 0; i < 4; ++i) {   // respaldo si el #AMA no se pudo leer: las piezas del atlas tal cual
      const float x = float(i % 2) * 640, y = float(i / 2) * 480;
      Imagen2(dl, 100 + m * 4 + i, in.dm->piezas[m][i], P(x, y), P(x + 640, y + 480));
    }
  }
  // Nubes del mapa: mascara 2 de Story_MapRender (EU 0x2F95A0, jal 0x1B1A00 con a1=2 en 0x2F97E0). El objeto 0 del
  // #AMA 334/2 (60/112/120 en los otros mapas) lo anima ama::Pool; la posicion es de PANTALLA (600x450), no mapa.
  if (ama_ok) {
    // Son adornos de los bordes de la pantalla: repartir a lo ancho o quedan cortados en el limite 4:3.
    const float nuy = D.y / 450.0f, nx0 = lienzo ? 0 : gi.p0.x, nux = (lienzo ? io.DisplaySize.x : D.x) / 600.0f;
    auto SP = [&](float x, float y) { return ImVec2(nx0 + x * nux, gi.p0.y + y * nuy); };
    dl->PushClipRect(fondo0, fondo1, true);   // la escala de las nubes sigue siendo la de 600x450
    std::vector<ama::Entrada> es;
    ama::Contexto ctx;
    g_ama_mapa.pool.Pases(0, 2, dt * 60.0f, ctx, es);
    PintarAma(es, SP, [&](int tex) -> const Imagen& { return De(in.dm->hud, tex); }, [](int tex) { return 9000 + tex; });
    dl->PopClipRect();
  }
  // EU 0x2FCCB0 Story_MapObjectsAppearTick
  // Story_MapObjectsAppearTick: tras la intro, cada 20 cuadros (param+0x34 > 20) aparece UNA casilla,
  // desde la ultima de la lista hacia la primera; el sprite entra con su fundido (w_Appear_FadeFlag_ -> animacion 1 de
  // su banco). RE 2026-10-25: en el #AMA 334/4 (insignias, texturas de 334/5) la pista de la animacion 1 de los 58
  // objetos 40..155 ocupa los cuadros 4..90 en todos, asi que el fundido dura 90 cuadros (antes 20, a ojo).
  constexpr float kFundido = 90.0f;
  int n_saga = 0;
  for (const CasillaDM& q : cas)
    if (q.saga == c.saga && q.icono >= 0 && !(q.tipo == 1 && q.mision > in.abiertas) &&
        !(q.tipo == 2 && EsferaRecogidaIW(q.indice, t)))
      ++n_saga;
  int pos_saga = 0;
  const bool hist_ok = AsegurarAmaHistoria(c.saga, cas.size());
  // Casillas de evento (tipos 3/4): son sprites del mismo banco #AMA 334/4 que las insignias. Story_SpawnSpriteNode
  // (EU 0x31B770) toma el #DMD +0x10 como fila de la tabla 0x480750 EU / 0x380020 USA (tipo 3: 100..104) o
  // 0x480780 EU / 0x380050 USA (tipo 4: 110..117), y MiscDisplay(1,A,B,-1,0) recibe el par (aparicion, reposo)
  // 172..181 / 156..171. Se pintan ANTES de las insignias y de Goku: ninguna figura ni el luchador pueden quedar
  // tapados por el arte del evento.
  const auto& evs = in.road ? in.dm->eventos_road : in.dm->eventos;
  if (hist_ok && !evs.empty()) {
    AsegurarAmaEventos(evs.size());
    int n_ev = 0;
    for (const CasillaDM& e : evs)
      if (e.saga == c.saga) ++n_ev;
    int pos_ev = 0;
    for (size_t j = 0; j < evs.size(); ++j) {
      const CasillaDM& e = evs[j];
      if (e.saga != c.saga) continue;
      // Story_MapObjectsAppearTick: una casilla cada 20 cuadros, de la ultima a la primera; los tipo 3 ya entran en
      // LoadWaitGeneralDragonMissionIcons_PlayerCommands (EU 0x2FD0F0) al acabar la intro, sin espera escalonada.
      const int rank = n_ev - 1 - pos_ev++;
      const float t_ap = e.tipo == 3 ? 0.0f : 20.0f * float(rank + 1);
      if (!listo || ap_t_ < t_ap) continue;
      const int objeto = ObjetoEventoIW(e);
      if (objeto < 0) continue;
      int& idx = g_ama_hist.evento[j];
      if (idx < 0) {
        idx = CrearSpriteAma(g_ama_hist.obra, g_ama_hist.pool, objeto, 16, ap_t_ - t_ap);
        REXLOG_INFO("dbz3 iw mapa: evento {:#x} tipo {}: #AMA 334/4 objeto {} (reposo {}) en #DMD ({}, {})", e.clave, e.tipo,
                    objeto, objeto + 1, int(e.x), int(e.y));
      }
      if (idx < 0) continue;
      ama::SpriteEstado& se = g_ama_hist.pool.s[idx];
      // Reposo = objeto impar del par (el B de MiscDisplay). Se cambia al acabar la aparicion, como las insignias.
      if (se.max > 0.0f && ap_t_ - t_ap > se.max && se.id != objeto + 1) {
        const int nd = g_ama_hist.obra.Objeto(uint32_t(objeto + 1));
        if (nd >= 0) {
          se.arbol = ama::CrearArbol(g_ama_hist.obra, nd, 0.0f);
          se.max = float(ama::MaxCuadros(se.arbol));
          se.cuadro = 0.0f;
          se.id = objeto + 1;
        }
      }
      ama::Contexto bc;
      bc.pos[0] = e.x;
      bc.pos[1] = e.y;
      std::vector<ama::Entrada> es;
      ama::Fondo(se.arbol, 1.0f, dt * 60.0f, bc, es);
      PintarAma(es, proyectar(e), [&](int tex) -> const Imagen& { return De(in.dm->iconos, tex); },
                [](int tex) { return 1000 + tex; });
    }
  }
  // EU 0x2FD3A0 Story_MapObjectVisibility
  for (size_t j = 0; j < cas.size(); ++j) {
    const CasillaDM& q = cas[j];
    if (q.saga != c.saga || q.icono < 0) continue;
    if (orig && g_mo.vivo) {   // iw-mapa: sale la casilla que tiene nodo en el espejo (Story_MapObjectVisibility + AppearTick)
      if (q.fila < 0 || q.fila >= MI::kFilas || g_mo.out.sale_a[q.fila] < 0) continue;
    } else if (q.tipo == 1 && q.mision > in.abiertas) {
      continue;   // las de mas adelante aun no salen
    }
    if (q.tipo == 2 && EsferaRecogidaIW(q.indice, t)) continue;   // esfera ya recogida: su byte queda 0xE0
    // EU 0x2FD580 Story_SpawnMapObjectSprite
    const int rank = n_saga - 1 - pos_saga++;              // la ultima primero (indice count-1 hacia abajo)
    const float t_ap = orig && g_mo.vivo ? g_mo.out.sale_a[q.fila] : 20.0f * float(rank + 1);   // una cada 20 cuadros
    const float alfa = listo ? std::clamp((ap_t_ - t_ap) / kFundido, 0.0f, 1.0f) : 0.0f;
    if (alfa <= 0.0f) continue;                            // aun no ha aparecido
    const int al = int(255.0f * alfa + 0.5f);
    const Imagen& im = De(in.dm->iconos, q.icono);
    const auto Q = proyectar(q);
    float w = float(im.w), h = float(im.h);
    if (int(j) == sel_ && (!orig || g_mo.sobre)) {   // aro verde (t89) bajo la elegida, que late
      const float r = 40.0f + 5.0f * std::sin(t * 5.0f);
      Imagen2(dl, 1000 + kAro, De(in.dm->iconos, kAro), Q(q.x - r, q.y - r), Q(q.x + r, q.y + r), {},
              IM_COL32(255, 255, 255, al));
      w *= 1.15f;
      h *= 1.15f;
    }
    // HUECOS-09: nodo con el bit 4 (capsula sin 0x80) = estado «?»: Story_SpawnSpriteNode (EU 0x31B770) pinta el sprite
    // del #DMD +0x14 (1 = «?» en su peana, 0 = nada) en vez del +0x10, sin «New!» ni estrella y sin poder elegirse.
    const bool oculta = orig && g_mo.vivo && q.fila >= 0 && q.fila < MI::kFilas && (g_mo.out.flags[q.fila] & 4u);
    const bool no_b3 = !oculta && q.mision > 0 && q.mision < int(in.motivo.size()) && !in.motivo[size_t(q.mision)].empty();
    // DS62: el sprite de cada casilla es el par (aparicion, reposo) de la tabla que Story_InitSpriteCtx (EU) copia a
    // ctx+0x180c: ids 0..20 desde 0x4804D0 (0 -> 188 vacio, k -> 2k-2: 1 «?», 5 Kame House...) e ids 30.. desde
    // 0x480580 (insignias, 40+2*(id-30)) del #AMA 334/4. Su animacion de aparicion (90 cuadros) la ejecuta ama::Pool.
    // Con el espejo vivo el objeto lo da el interprete (nodo +0xC/+0xE y la tabla ctx+0x180c del ELF); sin el, la misma
    // tabla escrita a mano.
    const int id_spr = oculta ? (q.extra & 0xFFFF) : q.cara;
    const int objeto_mips = orig && g_mo.vivo && q.fila >= 0 && q.fila < MI::kFilas ? g_mo.out.objeto[q.fila] : -1;
    const int objeto = objeto_mips >= 0 ? objeto_mips : id_spr == 0 ? 188 : id_spr > 0 && id_spr <= 20 ? 2 * id_spr - 2
                     : id_spr >= 30 && id_spr < 88 ? 40 + 2 * (id_spr - 30) : -1;
    // R23 IW-7 (pruebas): DBZ3_TEST_IW_MISION_AMA=1 pinta tambien las misiones con su objeto #AMA (para ver si el «New!»
    // es parte del objeto, Story_SpriteApplyWorldScreenPos EU 0x31B5A0) y sin el «New!»/estrella del port.
    static const bool mision_ama_env = std::getenv("DBZ3_TEST_IW_MISION_AMA") != nullptr;
    const bool mision_ama = mision_ama_env || REXCVAR_GET(dbz3_iw_mapa_new_original);
    const bool superada = q.mision > 0 && q.mision <= in.hecho;
    const bool insignia = hist_ok && objeto >= 0 && (mision_ama || q.tipo != 1 || oculta || (q.cara >= 30 && q.cara < 88)) &&
                          j < g_ama_hist.sprite.size();
    if (insignia) {
      int& idx = g_ama_hist.sprite[j];
      if (idx >= 0 && g_ama_hist.pool.s[idx].id != objeto && g_ama_hist.pool.s[idx].id != objeto + 1) {
        g_ama_hist.pool.s[idx] = ama::SpriteEstado{};   // la casilla cambio de «?» a su icono: sprite nuevo
        idx = -1;
      }
      if (objeto == 188) continue;   // sin sprite (esfera aun oculta)
      if (idx < 0)   // primera vez que se ve: entra por el cuadro que le toca (aparicion escalonada)
        idx = CrearSpriteAma(g_ama_hist.obra, g_ama_hist.pool, objeto, 8, std::min(ap_t_ - t_ap, 89.0f));
      if (idx >= 0) {
        ama::SpriteEstado& se = g_ama_hist.pool.s[idx];
        if (ap_t_ - t_ap > 90.0f && se.id != objeto + 1) {   // aparicion acabada: objeto de reposo
          const int nd = g_ama_hist.obra.Objeto(uint32_t(objeto + 1));
          if (nd >= 0) {
            se.arbol = ama::CrearArbol(g_ama_hist.obra, nd, 0.0f);
            se.max = float(ama::MaxCuadros(se.arbol));
            se.cuadro = 0.0f;
            se.id = objeto + 1;
          }
        }
        ama::Contexto bc;
        bc.pos[0] = q.x;
        bc.pos[1] = q.y;
        std::vector<ama::Entrada> es;
        ama::Fondo(se.arbol, 1.0f, dt * 60.0f, bc, es);
        PintarAma(es, Q, [&](int tex) -> const Imagen& { return De(in.dm->iconos, tex); }, [](int tex) { return 1000 + tex; },
                  255, no_b3, REXCVAR_GET(dbz3_iw_mapa_new_original), REXCVAR_GET(dbz3_iw_mapa_new_original) && superada ? kNew : -1);
      }
    } else {
      const ImU32 tint = no_b3 ? IM_COL32(110, 110, 110, al) : IM_COL32(255, 255, 255, al);
      Imagen2(dl, 1000 + q.icono, im, Q(q.x - w * 0.5f, q.y - h * 0.5f), Q(q.x + w * 0.5f, q.y + h * 0.5f), {}, tint);
    }
    if (oculta || mision_ama || insignia) {   // el #AMA de reposo ya trae su «New!» (t16): no duplicarlo
    } else if (superada && !no_b3) {   // superada: estrella de 334/1 t31 (solo el rotulo del port; ver dbz3_iw_mapa_new_original)
      Imagen2(dl, 3000 + kEstrella, De(in.dm->ui, kEstrella), Q(q.x + w * 0.5f - 22, q.y - h * 0.5f - 6),
              Q(q.x + w * 0.5f + 2, q.y - h * 0.5f + 18), {}, IM_COL32(255, 255, 255, al));
    } else if (q.mision > 0 && !no_b3) {   // abierta y sin hacer: "New!" (t16)
      // FLECOS_IW_B2_DS §1: el original no lo balancea (destello blanco de 81 cuadros, no un seno).
      // ponytail: sin destello; Imagen2 solo multiplica color, falta un pase aditivo para el blanco.
      const float b = 0.0f;
      Imagen2(dl, 1000 + kNew, De(in.dm->iconos, kNew), Q(q.x - 26, q.y - h * 0.5f - 34 + b), Q(q.x + 26, q.y - h * 0.5f + 4 + b),
              {}, IM_COL32(255, 255, 255, al));
    }
  }
  // Goku del mapa, de pie junto a la casilla: ~21 % del alto de la pantalla, como el original. En 3D (su modelo de
  // DATA_CMN 1093, andando mientras va a la casilla); sin el, el dibujo t90 a 4x con Scale2x
  const float gh = 0.21f * vh, gw = gh * 0.8f, gx = mx_ - 48, gy = my_ + 34;
  const bool anda_port = std::hypot(c.x - mx_, c.y - my_) > 2.0f;
  const bool anda = orig && g_mo.libre_ult ? (g_mo.out.anim == 2 || g_mo.out.anim == 3) : anda_port;
  // R23 IW-7: con el mapa original manda su entrada (M+0x220); fuera del mapa libre (entrada, eventos) el original no
  // cuenta la espera (GeneralMapScripts no corre) y Goku sigue en la 0: el contador del port no debe adelantarse.
  const int entrada_goku = !orig ? -1 : g_mo.libre_ult ? g_mo.out.anim : g_pose_resultado ? 8 : 0;   // iw-mapa: animaciones 2 y 3 = andar y correr
  const float cara_x = orig && g_mo.libre_ult ? g_mo.cara[0] : c.x - mx_, cara_y = orig && g_mo.libre_ult ? g_mo.cara[1] : c.y - my_;
  dl->AddEllipseFilled(P0(gx, gy), ImVec2(gw * 0.4f * s, gw * 0.12f * s), IM_COL32(0, 0, 0, 90));
  // el Goku 3D de IW (1093): con la piel, las texturas opacas y los pesos bien leidos (auditoria10/B y E) sale como el
  // original; DBZ3_IW_SIN_GOKU3D=1 vuelve al dibujo 2D
  static const bool goku3d = std::getenv("DBZ3_IW_SIN_GOKU3D") == nullptr;
  if (!goku3d || !DibGokuMapa(dl, P0(gx, gy), gh * s, t, anda, cara_x, cara_y, entrada_goku, in.dm->pal50)) {
    const float bob = std::fabs(std::sin(t * 7.0f)) * 2.0f;
    Imagen2(dl, 8000, in.dm->goku, P0(gx - gw * 0.5f, gy - gh - bob), P0(gx + gw * 0.5f, gy - bob));
  }
  // Fundido del cambio de saga (EU 0x2FDF80 -> s_Start_Stage_Out -> Transition_StartWithCallback(10,
  // Story_MapExitWithFade 0x2FDC80), a Transition_SetSpeed(fRam0049c7dc * 0,02) = 0,02 por cuadro (50 cuadros).
  if (!lienzo && cambio_fase_ >= 2) {
    // EU 0x27DAB0 Transition_SetSpeed (0,02 por cuadro)
    const float f = cambio_fase_ == 2 ? std::min(cambio_t_ / 50.0f, 1.0f) : std::max(1.0f - cambio_t_ / 50.0f, 0.0f);
    dl->AddRectFilled(fondo0, fondo1, IM_COL32(0, 0, 0, int(255.0f * f)));
  }
  if (lienzo) dl->PopClipRect();
}

// EU 0x2FE270 GeneralMapScripts_MissionDots_Locations_Icons_BulmaTextScripts
// EU 0x3655C0 Story_MapSetupScreen: prepara la pantalla del menu START (fundido, sprites de la interfaz y estado).
// EU 0x365110 Story_MapDrawMenu: dibuja la interfaz del menu y deja el tick en Story_MapHandleStartButton.
// EU 0x365BC0 MemCard_StorySaveMenuTick: dos opciones (GUARDAR / SALIR), arriba/abajo mueven el cursor, A confirma
// (0x4000) y B cancela (0x1000; en el original Transition_SetupWithParams(5,...) y vuelve al mapa). El guardado lo
// hace MemCardDlg_Start (EU 0x2D75F0), que en el port es el registro de la historia escrito en progreso.toml.
// PAL 0x36E310: oferta ordenada por ID, sin las marcas de historia (>= 2000).
static std::vector<const PropiedadCapsulaIW*> OfertaTiendaIW(int tab) {
  std::vector<const PropiedadCapsulaIW*> lista;
  for (const auto& c : g_catalogo_iw) {
    const int marca = EstadoCapsulaIW(c.id) & 0xF0;
    if (c.id <= 0 || c.id >= 2000 || !c.precio || marca == 0 || marca == 0xE0) continue;
    if (tab == 0 || (tab == 1 && c.id < 700) || (tab == 4 && c.id >= 1100) ||
        ((tab == 2 || tab == 3) && c.id >= 700 && c.id < 1100 && c.tipo == tab - 2)) lista.push_back(&c);
  }
  std::sort(lista.begin(), lista.end(), [](const auto* a, const auto* b) { return a->id < b->id; });
  return lista;
}

void PantallaDM::Tienda(ImDrawList* dl, const ImGuiIO& io, uint16_t pulsado, const InfoDM& in) {
  const auto a = AreaMapa(io);
  const auto& sala = in.dm->sala;
  int saldo = LeerProgreso("iw_zeni", 0);
  const bool compra_bloqueada = !g_habilidades_validas || g_catalogo_iw.empty();
  if ((pulsado & kB) && !tienda_confirmar_) {
    tienda_abierta_ = false;
    return;
  }
  if (!tienda_confirmar_) {
    const int tab = std::clamp(tienda_tab_ + ((pulsado & kRight) ? 1 : (pulsado & kLeft) ? -1 : 0), 0, 4);
    if (tab != tienda_tab_) {
      tienda_tab_ = tab;
      tienda_sel_ = tienda_inicio_ = 0;
      tienda_dialogo_ = 0;
    }
  }
  auto oferta = OfertaTiendaIW(tienda_tab_);
  if (tienda_confirmar_) {
    if (pulsado & (kUp | kDown)) tienda_no_ = !tienda_no_;
    if (pulsado & (kA | kB)) {
      const int id = tienda_confirmar_;
      tienda_confirmar_ = 0;
      if ((pulsado & kA) && !tienda_no_ && !(pulsado & kB)) {
        const auto fila = std::find_if(oferta.begin(), oferta.end(), [id](const auto* c) { return c->id == id; });
        if (fila != oferta.end() && saldo >= (*fila)->precio && !compra_bloqueada) {
          const int coste = (*fila)->precio;
          GuardarProgresoBatch({{"iw_zeni", saldo - coste}, {ClaveCompraIW(id), 1}});
          if (LeerProgreso(ClaveCompraIW(id), 0) == 1 && LeerProgreso("iw_zeni", -1) == saldo - coste) {
            g_estado_iw[id] |= 0xE0;
            ActualizarInventarioIW();
            REXLOG_INFO("dbz3 iw tienda: compra id {:#x} precio {} saldo {} -> {} estado {:#x}; 0x4ec={:#x}",
                        id, coste, saldo, saldo - coste, EstadoCapsulaIW(id), EstadoCapsulaIW(kCapsulaZIW));
            saldo -= coste;
            tienda_dialogo_ = 11;   // DATA_USA 107: agradecimiento de la compra
            oferta = OfertaTiendaIW(tienda_tab_);
          } else {
            aviso_ = T::T("No se pudo guardar la compra.", "Could not save the purchase.");
          }
        }
      } else tienda_dialogo_ = 0;
    }
  } else if (!oferta.empty()) {
    const int previo = tienda_sel_;
    tienda_sel_ = std::clamp(tienda_sel_ + ((pulsado & kDown) ? 1 : (pulsado & kUp) ? -1 : 0), 0, int(oferta.size()) - 1);
    const auto* c = oferta[size_t(tienda_sel_)];
    if (previo != tienda_sel_ || (pulsado & (kLeft | kRight)))
      REXLOG_INFO("dbz3 iw tienda: pestaña {}, id {:#x}, precio {}", tienda_tab_, c->id, c->precio);
    if ((pulsado & kA) && !compra_bloqueada) {
      if (saldo < c->precio) {
        tienda_dialogo_ = 2;
        REXLOG_INFO("dbz3 iw tienda: saldo insuficiente id {:#x}, precio {}, saldo {}", c->id, c->precio, saldo);
      } else {
        tienda_confirmar_ = c->id;
        tienda_no_ = false;
        tienda_dialogo_ = 8;
      }
    }
  }
  tienda_sel_ = std::clamp(tienda_sel_, 0, std::max(0, int(oferta.size()) - 1));
  tienda_inicio_ = std::clamp(tienda_inicio_, std::max(0, tienda_sel_ - 3), tienda_sel_);
  auto sprite = [&](int k, float x, float y, float w, float h, ImU32 tint = IM_COL32_WHITE) {
    Imagen2(dl, 12000 + k, De(sala, k), a.At(x,y), a.At(x+w,y+h), ImVec4(0,0,0,0), tint);
  };
  auto encajar = [&](const Imagen& im, int clave, float x, float y, float w, float h) {
    if (!im) return;
    const auto r = Recorte(im);
    ImVec2 p0, p1;
    Encajar(r.z-r.x, r.w-r.y, x, y, w, h, 2.f, p0, p1);
    Imagen2(dl, clave, im, a.At(p0.x,p0.y), a.At(p1.x,p1.y), r);
  };
  dl->AddRectFilled(ImVec2(), io.DisplaySize, IM_COL32_BLACK);
  sprite(kSalaFondo, 0, 0, 1200, 900);
  sprite(kSalaTienda, 450, 25, 300, 92);
  sprite(kSalaMarco, 48, 136, 744, 591);
  sprite(kSalaPanelOscuro, 84, 169, 672, 518);
  const auto& tabs = De(sala, kSalaCategorias);
  // DATA_ENG 65/t16: cinco filas de 32 píxeles. Move e Item rebasan el antiguo recorte de 80 por 24.
  if (tabs) for (int i = 0; i < 5; ++i) {
    constexpr float alto = 32.f;
    const float x = 98.f + i * 127.f, y = alto * i;
    Imagen2(dl, 12000 + kSalaCategorias, tabs, a.At(x,201), a.At(x+116,242),
            ImVec4(0, y, float(tabs.w), y + alto),
            tienda_tab_ == i ? IM_COL32_WHITE : IM_COL32(255,255,255,135));
  }
  sprite(kSalaZeni, 1035, 132, 120, 50);
  Cifras(dl, true, std::to_string(saldo), a.At(1030,156), 42 * a.s, in);
  for (int f = 0; f < 4 && tienda_inicio_ + f < int(oferta.size()); ++f) {
    const auto* c = oferta[size_t(tienda_inicio_ + f)];
    const float y = 300.f + f * 94.f;
    if (tienda_inicio_ + f == tienda_sel_) dl->AddRectFilled(a.At(99,y-39), a.At(740,y+39), IM_COL32(20,96,144,255));
    auto [it, nuevo] = tienda_nombres_.try_emplace(c->id);
    if (nuevo) it->second = TexturaAmt(in.dm->tienda_nombres, c->id);
    encajar(it->second, 60000 + c->id, 353, y, 484, 56);
    Cifras(dl, true, std::to_string(c->precio), a.At(723,y), 36 * a.s, in);
  }
  const int frase = oferta.empty() && !tienda_confirmar_ && tienda_dialogo_ == 0 ? 66 : tienda_dialogo_;
  sprite(kSalaDialogo2, 798, 258, 360, 250);
  encajar(De(in.dm->tienda_dialogos, frase), 63000 + frase, 973, 362, 299, 156);
  if (tienda_confirmar_) {
    const auto& si_no = De(sala, kSalaSiNo);
    sprite(kSalaVentana, 821, 501, 300, 188);
    for (int i = 0; i < 2; ++i) {
      const float y = 534.f + i * 57.f;
      Imagen2(dl, 12000 + kSalaSiNo, si_no, a.At(925,y), a.At(1031,y+52), ImVec4(0,40.f*i,72,40.f*(i+1)),
              tienda_no_ == (i != 0) ? IM_COL32_WHITE : IM_COL32(255,255,255,128));
    }
  }
  if (compra_bloqueada) {
    const std::string_view idioma = T::LangCode();
    const char* motivo = idioma == "es" ? "Compras bloqueadas: datos de habilidades inválidos o ausentes."
        : idioma == "fr" ? "Achats bloqués : données de compétences absentes ou invalides."
        : idioma == "de" ? "Käufe gesperrt: Trickdaten fehlen oder sind ungültig."
        : idioma == "it" ? "Acquisti bloccati: dati abilità mancanti o non validi."
        : idioma == "pt" ? "Compras bloqueadas: dados de habilidades ausentes ou inválidos."
        : idioma == "ja" ? "スキルデータがないか無効なため、購入できません。"
        : "Purchases blocked: skill data is missing or invalid.";
    S::MenuText(dl, a.At(600,756), S::mode::kSmall * a.s, motivo, false, true, 860 * a.s);
    S::mode::Help(dl, a, {{"B", T::T("Volver", "Back")}});
  } else {
    if (!aviso_.empty()) S::MenuText(dl, a.At(600,756), S::mode::kSmall * a.s, aviso_.c_str(), false, true, 860 * a.s);
    S::mode::Help(dl, a, {{"A", tienda_confirmar_ ? T::T("Confirmar", "Confirm") : T::T("Comprar", "Buy")},
                          {"B", T::T("Volver", "Back")}});
  }
}

PantallaDM::Accion PantallaDM::MenuMapa(ImDrawList* dl, const ImGuiIO& io, float t, uint16_t pulsado,
                                        const InfoDM& in) {
  if (tienda_abierta_) { Tienda(dl, io, pulsado, in); return kNada; }
  DibujarFondo(dl, io, t, in);
  const bool menu_verificado = REXCVAR_GET(dbz3_iw_mapa_menu_verificado);
  auto guardar = [&] {
    if (!g_catalogo_iw.empty()) {
      ActualizarInventarioIW();
      if (!GuardarHabilidadesIW()) {
        aviso_ = std::string(T::T("no se pudo guardar ", "could not save ")) + "iw_habilidades.toml";
        REXLOG_WARN("dbz3 iw habilidades: guardado del menu rechazado; fichero anterior conservado");
        return false;
      }
    }
    if (!ActualizarRegistro(in, true, true)) {
      aviso_ = T::T("No se pudo guardar la partida.", "Could not save the game.");
      return false;
    }
    if (menu_verificado) aviso_.clear();
    REXLOG_INFO("dbz3 iw mapa: cRam005c1d88 = 1 (menu START con 2 opciones a partir de ahora)");
    REXLOG_INFO("dbz3 iw mapa: menu START: partida guardada (MemCardDlg_Start EU 0x2D75F0)");
    menu_mapa_ = 2;
    t_menu_t0_ = t;
    return true;
  };
  if (menu_mapa_ == 4 || menu_mapa_ == 5) {
    // EU 365900: el contador supera 30 ANTES de bifurcar en volver (4) o guardar (5).
    // Consumir la confirmacion una vez y no reintentar una escritura fallida cada cuadro.
    if (t - t_menu_t0_ <= 30.f / 60.f) return kNada;
    if (menu_mapa_ == 4) {
      menu_mapa_ = 0;
      if (menu_verificado) REXLOG_INFO("dbz3 iw mapa: menu START: vuelta completada");
    } else if (!guardar()) {
      menu_mapa_ = 1;
    }
    return kNada;
  }
  dl->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, 176));
  const auto a = AreaMapa(io);
  const auto& ui = in.dm->ui;
  dl->AddRectFilled(a.At(320, 120), a.At(880, 760), IM_COL32(6, 22, 40, 255), 14 * a.s);
  Imagen2(dl, 3000 + kPanel, De(ui, kPanel), a.At(320, 120), a.At(880, 760));
  S::MenuText(dl, a.At(600, 190), S::mode::kHead * a.s, T::T("PAUSA", "PAUSE"), true, false, 500 * a.s);
  constexpr uint16_t kY = 0x8000;   // Acceso directo al brillo desde la pausa.
  if (menu_mapa_ == 1) {
    // EU 0x365BC0 MemCard_StorySaveMenuTick: el NUMERO de opciones depende de cRam005c1d88 (1 si aun no se ha
    // guardado, 2 despues). El orden del C: opcion 0 -> guardar (rows 0xB/0xE), opcion 1 -> volver al mapa
    // (rows 0xC/0xD; MemCard_StorySaveTick, EU 0x365900, hace Transition_SetupWithParams(0xF,...)). Antes el port
    // ofrecia tres opciones con BRILLO en medio; el brillo pasa a Y para no perderlo (pantalla de Opciones no portada).
    const bool ya_guardado = LeerProgreso("iw_guardado", 0) > 0;
    const int n_ant = ya_guardado ? 2 : 1;
    const bool con_tienda = !in.road &&
                           bool(De(in.dm->sala, kSalaTienda)) && !in.dm->tienda_nombres.empty() &&
                           bool(De(in.dm->tienda_dialogos, 0));
    const int opcion_brillo = n_ant + (con_tienda ? 1 : 0);
    const int n_op = opcion_brillo + 1;
    // 365BC0 comprueba arriba y abajo por separado: juntos se anulan.
    if ((pulsado & (kUp | kDown)) && (!menu_verificado || (pulsado & (kUp | kDown)) != (kUp | kDown)))
      sel_mapa_ = (sel_mapa_ + ((pulsado & kUp) ? n_op - 1 : 1)) % n_op;
    sel_mapa_ = std::clamp(sel_mapa_, 0, n_op - 1);
    for (int i = 0; i < n_op; ++i) {
      const float y = 360.0f + 96.0f * float(i);
      if (sel_mapa_ == i)
        Imagen2(dl, 3000 + kFlecha, De(ui, kFlecha), a.At(426, y - 14), a.At(454, y + 14), ImVec4(24, 0, 0, 24));
      const char* texto = T::T("GUARDAR", "SAVE");
      if (i == opcion_brillo) texto = T::T("BRILLO", "BRIGHTNESS");
      else if (i >= n_ant) texto = T::T("TIENDA", "SHOP");
      else if (i == 1) texto = T::T("VOLVER AL MAPA", "BACK TO MAP");
      S::MenuText(dl, a.At(600, y), S::mode::kHead * a.s, texto, true, false, 280 * a.s);
    }
    S::mode::Help(dl, a, {{"A", T::T("Elegir", "Select")}, {"B", T::T("Menú principal", "Main menu")},
                          {"START", T::T("Volver al mapa", "Back to map")}});
    // EU 0x365090 Story_MapHandleStartButton: con el menu abierto cierra el estado (Story_PopMapStateAndReload) y,
    // si el scroll sigue pendiente (ctx+0x4A0 < 1), asigna el tick de scroll. El fundido de texto (0x400) es cosmetico.
    if (pulsado & kStart) {
      menu_mapa_ = 0;
      if (tcam_ < 1.0f || bloqueo_scroll_) {
        tcam_ = 0;
        bloqueo_scroll_ = true;
      }
      REXLOG_INFO("dbz3 iw mapa: START en el menu: Story_PopMapStateAndReload (EU 0x365090)");
      return kNada;
    }
    if ((pulsado & kY) || ((pulsado & kA) && sel_mapa_ == opcion_brillo)) {
      brillo_ = LeerProgreso("iw_brillo", 26);
      brillo_abierto_ = true;
      REXLOG_INFO("dbz3 iw brillo: abrir (valor {})", brillo_);
      return kNada;
    }
    if (pulsado & kA) {
      if (con_tienda && sel_mapa_ == n_ant) {
        ActualizarInventarioIW();
        tienda_abierta_ = true;
        tienda_tab_ = tienda_sel_ = tienda_inicio_ = tienda_dialogo_ = tienda_confirmar_ = 0;
        tienda_nombres_.clear();
        aviso_.clear();
        REXLOG_INFO("dbz3 iw tienda: abierta, {} ofertas #SCD, saldo {}", OfertaTiendaIW(0).size(), LeerProgreso("iw_zeni", 0));
        if (!g_habilidades_validas || g_catalogo_iw.empty())
          REXLOG_WARN("dbz3 iw tienda: compras bloqueadas por datos de habilidades");
        return kNada;
      }
      if (sel_mapa_ == 0) {
        // EU 0x2D75F0 MemCardDlg_Start: el original abre el dialogo de tarjeta en modo guardado; el port escribe el
        // bloque del registro en su fichero de progreso (GuardarProgreso) y muestra el aviso.
        guardado_antes_ = ya_guardado;
        if (menu_verificado) {
          menu_mapa_ = 5;
          t_menu_t0_ = t;
          REXLOG_INFO("dbz3 iw mapa: menu START: espera de guardado modo={}", ya_guardado ? 8 : 5);
          return kNada;
        }
        if (!guardar()) return kNada;
      } else {
        // EU 0x365900 MemCard_StorySaveTick (opcion 1): ScreenTransition_PushCommands + Transition a la escena 0xF
        // (el mapa) tras esperar 30 cuadros; el port vuelve al mapa tras esa espera.
        menu_mapa_ = 4;
        t_menu_t0_ = t;
        REXLOG_INFO("dbz3 iw mapa: menu START: volver al mapa (Transition_SetupWithParams(0xF), EU 0x365900)");
        if (menu_verificado) return kNada;  // 365BC0: B solo se consulta si no se ha pulsado A
      }
    }
    if (pulsado & kB) {   // 0x1000: Transition_SetupWithParams(5,0,10,0) = menu principal
      REXLOG_INFO("dbz3 iw mapa: menu START: B = Transition_SetupWithParams(5) (menu principal)");
      return kSalir;
    }
  } else if (menu_mapa_ == 2) {
    S::MenuText(dl, a.At(600, 430), S::mode::kHead * a.s, T::T("GUARDANDO...", "SAVING..."), true, false, 400 * a.s);
    if (t - t_menu_t0_ > 0.35f) {
      menu_mapa_ = 3;
      t_menu_t0_ = t;
    }
  } else {
    S::MenuText(dl, a.At(600, 430), S::mode::kHead * a.s, T::T("PARTIDA GUARDADA", "GAME SAVED"), true, false, 400 * a.s);
    if (t - t_menu_t0_ > 0.9f) {
      // MemCard_StorySaveWaitResult (1.a vez) vuelve al mapa (transicion 0xF); MemCard_StorySaveHandleResult
      // (siguientes) vuelve a este menu.
      menu_mapa_ = guardado_antes_ ? 1 : 0;
      sel_mapa_ = 0;
      if (menu_verificado) REXLOG_INFO("dbz3 iw mapa: menu START: tras guardar destino={}", guardado_antes_ ? "menu" : "mapa");
    }
  }
  if (!aviso_.empty()) S::MenuText(dl, a.At(600, 690), S::mode::kSmall * a.s, aviso_.c_str(), false, true, 500 * a.s);
  return kNada;
}

PantallaDM::Accion PantallaDM::EmpezarMinijuego(const InfoDM& in, const CasillaDM& q, float t) {
  const int personaje = in.dm->ids_mini[size_t(std::clamp(mini_personaje_, 0, 28))];
  const int permiso = q.personajes[size_t(std::clamp(mini_personaje_, 0, 28))];
  if (!permiso || (permiso != 1 && !(EstadoCapsulaIW(2126) & 0x80))) return kNada;
  if (!dbz3::iwmini::PersonajeDelMapa(q.clave, personaje)) {
    aviso_ = NombreDe(IWaB3(personaje)) + ": " + dbz3::iwmini::MotivoPersonaje(q.clave, personaje);
    return kNada;
  }
  mini_dificultad_lanzada_ = dificultad_;
  if (q.clave == 0x7D4 && std::getenv("DBZ3_TEST_MISIONES") && std::getenv("DBZ3_TEST_IWPROG_REG")) {
    // Como DBZ3_TEST_IW_RESMINI, pero entra por el selector y ejercita el escritor de registros real.
    mini_ficha_ = false;
    mini_prueba_registro_ = q.clave;
    return kMinijuego;
  }
  dbz3::iwmini::Dificultad(mini_dificultad_lanzada_);
  dbz3::iwtrad::PonerSeleccion(uint32_t(q.clave), dificultad_, personaje);
  dbz3::iwtrad::Precalentar();
  REXLOG_INFO("dbz3 iw seleccion: empezar {:#x}, indice {}, personaje {}, dificultad {} (EU 0x2FA200)",
              q.clave, mini_personaje_, personaje, dificultad_);
  const VideosMinijuegoIW vv = VideosDeMinijuegoIW(*in.dm, q.clave);
  if (vv.previo >= 0 && g_minijuego) {
    const int v = vv.previo;
    const std::filesystem::path ruta = v < int(in.dm->videos.size()) ? in.dm->videos[size_t(v)] : std::string();
    REXLOG_INFO("dbz3 misiones: iw: minijuego {:#x} (indice {}): video previo {} ({}) antes de READY "
                "(EU 0x289C20; tabla antes EU 0x473030)", q.clave, q.indice, v, ruta.filename().string());
    esfera_video_ = -1;
    mini_final_ = vv.final;
    mini_final_t0_ = t;
    Contar(v);
    mini_clave_ = q.clave;
    mini_fila_ = q.fila;
    mini_ficha_ = false;
    return kNada;
  }
  if (g_minijuego && g_minijuego(q.clave, q.fila)) {
    esfera_video_ = -1;
    mini_final_ = vv.final;
    mini_final_t0_ = t;
    mini_ficha_ = false;
    return g_mini_clave = q.clave, kMinijuego;
  }
  aviso_ = MotivoMinijuegoIW(q.clave);
  return kNada;
}

std::string ClaveRegistroIW(const char* base, int id, int dificultad) {
  return std::string(base) + std::to_string(id) + "_d" + std::to_string(dificultad);
}

bool MarcaCronometradaIW(int clave) {
  // 0x2FC970: índices 6,7,17 dibujan TIME (0x32A980); comparadores 0x295530/0x28AB30.
  return clave == 0x7D5 || clave == 0x7D6 || clave == 0x7E0;
}

MarcaMiniIW LeerMarcaMiniIW(int clave, int dificultad) {
  std::string base = ClaveRegistroIW("iw_reg_mini_", clave, dificultad);
  const int score = LeerProgreso(base + "_score", -1);
  if (score < 0 && clave == 0x7D0 && dificultad < 5) {
    // El formato anterior de 7D0 es el único que sí conocía el nivel.
    base = "iw_ficha_raditz_" + std::to_string(dificultad);
    return {LeerProgreso(base + "_score", 0), std::clamp(LeerProgreso(base + "_rank", 0), 0, 5)};
  }
  return {std::max(0, score), std::clamp(LeerProgreso(base + "_rank", 0), 0, 5)};
}

bool GuardarMarcaMiniIW(int clave, int dificultad, int score, int rango) {
  if (clave < 0x7D0 || clave > 0x7E1 || dificultad < 0 || dificultad > 5 || rango < 0) return false;
  const auto antes = LeerMarcaMiniIW(clave, dificultad);
  const bool mejor = MarcaCronometradaIW(clave) ? score > 0 && (antes.score == 0 || score < antes.score)
                                              : score > antes.score;
  const int valor = mejor ? score : antes.score;
  // 0x28A5E0 eleva la letra; 0x28A020, si mejora el marcador, copia también la letra de esa ronda.
  const int letra = mejor ? rango + 1 : std::max(antes.rango, rango + 1);
  if (mejor || letra != antes.rango) {
    const auto base = ClaveRegistroIW("iw_reg_mini_", clave, dificultad);
    GuardarProgresoBatch({{base + "_score", valor}, {base + "_rank", letra}});
  }
  REXLOG_INFO("dbz3 iw registro: mini {:#x} dificultad {} score {} -> {}, rango {} -> {}", clave, dificultad,
              antes.score, valor, antes.rango, letra);
  return mejor;
}

void PantallaDM::SeleccionarDificultad(int id, uint16_t pulsado) {
  // 0x2FA308: la segunda marca tiene prioridad aunque falte la primera.
  const int niveles = PoseeMarcaIW(kCapsulaZIW) ? 6 : PoseeMarcaIW(kCapsulaMuyDificilIW) ? 5 : 4;
  dificultad_ = std::clamp(dificultad_, 0, niveles - 1);
  if (pulsado & (kLeft | kRight)) {
    const int antes = dificultad_;
    dificultad_ = (antes + niveles + ((pulsado & kLeft) ? -1 : 1)) % niveles;
    REXLOG_INFO("dbz3 iw selector: clave {:#x}, {} niveles, {} -> {}", id, niveles, antes, dificultad_);
  }
}

static bool g_mini_guia = false;   // SELECT en la ficha: la frase de Bulma de este minijuego

PantallaDM::Accion PantallaDM::FichaMinijuego(ImDrawList* dl, const ImGuiIO& io, float t, uint16_t pulsado,
                                            const InfoDM& in) {
  if (sel_ < 0 || sel_ >= int(Cas(in).size())) { mini_ficha_ = false; return kNada; }
  const auto& q = Cas(in)[size_t(sel_)];
  if (const auto accion = AccionarFichaMinijuego(in, q, t, pulsado)) return *accion;
  DibujarFichaMinijuego(dl, io, t, in, q);
  return kNada;
}

std::optional<PantallaDM::Accion> PantallaDM::AccionarFichaMinijuego(
    const InfoDM& in, const CasillaDM& q, float t, uint16_t pulsado) {
  constexpr uint16_t kBack = 0x0020;
  if (pulsado & kBack) g_mini_guia = !g_mini_guia;
  else if (g_mini_guia && (pulsado & kB)) g_mini_guia = false, pulsado &= ~kB;
  if (pulsado & kB) {
    if (!mini_ajustes_) {
      mini_ajustes_ = true;
      mini_opcion_ = 0;
      return kNada;
    }
    mini_ficha_ = false;
    return kNada;
  }
  constexpr uint16_t kY = 0x8000;
  if (pulsado & kY) {
    mini_ajustes_ = !mini_ajustes_;
    mini_opcion_ = 0;
    pulsado &= ~kY;
  }
  if (!mini_ajustes_) {
    const int anterior = mini_opcion_;
    if (pulsado & kUp) mini_opcion_ = (mini_opcion_ + 2) % 3;
    if (pulsado & kDown) mini_opcion_ = (mini_opcion_ + 1) % 3;
    if (mini_opcion_ != anterior)
      REXLOG_INFO("dbz3 iw ficha minijuego: clave {:#x} fila {}", q.clave, mini_opcion_);
    if ((pulsado & kA) && mini_opcion_ == 0) mini_ajustes_ = true, pulsado &= ~kA;
  }
  if (mini_ajustes_) {
    if (pulsado & kUp) mini_campo_ = (mini_campo_ + 2) % 3;
    if (pulsado & kDown) mini_campo_ = (mini_campo_ + 1) % 3;
    SeleccionarDificultad(q.clave, mini_campo_ == 0 ? pulsado : 0);
    if (q.tipo == 0 && mini_campo_ == 0 && (pulsado & (kLeft | kRight))) {
      const auto [score, rango] = LeerMarcaMiniIW(q.clave, dificultad_);
      REXLOG_INFO("dbz3 iw ficha: mini {:#x}, dificultad {}, score {}, rango {}", q.clave, dificultad_, score, rango);
    }
    if (pulsado & (kLeft | kRight)) {
      const int dir = pulsado & kLeft ? -1 : 1;
      if (mini_campo_ == 1) {
        const bool desbloqueado = g_habilidades_validas && (EstadoCapsulaIW(2126) & 0x80);
        const int anterior = mini_personaje_;
        int candidato = anterior;
        for (int k = 0; k < 30; ++k) {
          candidato = (candidato + dir + 29) % 29;
          const int permiso = q.personajes[size_t(candidato)];
          if (desbloqueado ? permiso != 0 : permiso == 1) { mini_personaje_ = candidato; break; }
        }
        REXLOG_INFO("dbz3 iw seleccion: {:#x} {} -> {} (personaje {}, capsula 2126={:#x})", q.clave, anterior,
                    mini_personaje_, in.dm->ids_mini[size_t(mini_personaje_)], EstadoCapsulaIW(2126));
      }
    }
    if ((pulsado & kA) && mini_campo_ == 2) return EmpezarMinijuego(in, q, t);
  }
  return std::nullopt;
}

void PantallaDM::DibujarFichaMinijuego(ImDrawList* dl, const ImGuiIO& io, float t,
                                      const InfoDM& in, const CasillaDM& q) {
  DibujarFondo(dl, io, t, in);
  const auto a = AreaMapa(io);
  const auto& ui = in.dm->ui;
  const bool ver_lectura = !mini_ajustes_ && mini_opcion_ != 0;
  dl->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, 215));
  // Lienzo original 600x450 -> GameArea 1200x900. Medido en la captura
  // PCSX2 original_ficha.png: monitor a la izquierda; ajustes a la derecha.
  auto at = [&](float x, float y) { return a.At(x * 2, y * 2); };
  const Imagen* titulo = q.clave >= 0x7D0 && q.clave <= 0x7E1 ? &De(in.dm->titulos_mini, q.clave - 0x7D0) :
      in.textos && q.mision > 0 && q.mision <= int(in.textos->misiones.size())
      ? &in.textos->misiones[size_t(q.mision - 1)].titulo : nullptr;
  if (titulo && *titulo) {
    const auto& ti = *titulo;
    const auto r = Recorte(ti);
    ImVec2 p0, p1;
    Encajar(r.z - r.x, r.w - r.y, 600, 55, 1000, 80, 1.5f, p0, p1);
    Imagen2(dl, q.tipo == 0 ? 40000 + q.clave : 41000 + q.mision, ti, a.At(p0.x, p0.y), a.At(p1.x, p1.y), r);
  }
  Imagen2(dl, 3000 + kMarco, De(ui, kMarco), at(0, 48), at(296, 304));
  // Geometría REAL de 334/0. Los callbacks originales solo cambian UV,
  // desplazamiento de flechas y luz; no se vuelve a maquetar la ficha.
  auto pintar = [&](const ama::Entrada& e) {
    if (e.SinTextura()) return;
    const auto& im = De(ui, e.textura);
    if (!im) return;
    ama::Quad q;
    ama::DibujarEntrada(e, q);
    ImVec2 p[4], uv[4];
    for (int k = 0; k < 4; ++k) {
      p[k] = at(q.xy[k][0], q.xy[k][1]);
      uv[k] = ImVec2(q.uv[k][0] / float(im.w), q.uv[k][1] / float(im.h));
    }
    const auto tex = Tex(3000 + e.textura, im);
    const auto color = IM_COL32(int(std::clamp(e.tinte[0], 0.f, 1.f) * 255),
        int(std::clamp(e.tinte[1], 0.f, 1.f) * 255), int(std::clamp(e.tinte[2], 0.f, 1.f) * 255),
        std::clamp(int(std::clamp(e.tinte[3], 0.f, 1.f) * 255 + e.rgba[3]), 0, 255));
    if (tex) dl->AddImageQuad(tex, p[0], p[1], p[2], p[3], uv[0], uv[1], uv[2], uv[3], color);
  };
  if (!ver_lectura) {
    for (const int g : {19, 21, 27}) for (const auto& e : g_ficha_reposo[g]) pintar(e);
    const int azules[] = {24, 30, 33};
    for (const auto& e : g_ficha_reposo[azules[std::clamp(mini_campo_, 0, 2)]]) pintar(e);
    for (auto e : g_ficha_reposo[81]) {
      e.pos[0] = 444; e.pos[1] = mini_campo_ == 0 ? 113.0f : mini_campo_ == 1 ? 187.0f : 242.0f;
      pintar(e);
    }
    for (const int g : {50, 117}) for (const auto& e : g_ficha_reposo[g]) pintar(e);
    for (auto e : g_ficha_reposo[84]) {
      e.textura = 20; e.uv[0] = 0; e.uv[1] = float(dificultad_ * 40); e.uv[2] = 152; e.uv[3] = float((dificultad_ + 1) * 40);
      pintar(e);
    }
    int idx = std::clamp(mini_personaje_, 0, 28);
    if (q.mision > 0 && in.tabla && q.mision <= int(in.tabla->size())) {
      const int id = (*in.tabla)[size_t(q.mision - 1)].jugador;
      for (size_t i = 0; i < 29; ++i) if (in.dm->ids_mini[i] == id) { idx = int(i); break; }
    }
    for (auto e : g_ficha_reposo[87]) {
      e.textura = uint16_t(idx < 8 ? 26 : idx < 16 ? 28 : idx < 24 ? 29 : 30);
      e.uv[0] = 0; e.uv[1] = float((idx % 8) * 40); e.uv[2] = 232; e.uv[3] = float((idx % 8 + 1) * 40);
      pintar(e);
    }
    const bool libre = g_habilidades_validas && (EstadoCapsulaIW(2126) & 0x80);
    for (int campo = 0; campo < 2; ++campo) {
      if (campo && (q.tipo != 0 || std::count_if(q.personajes.begin(), q.personajes.end(),
          [&](uint8_t p) { return libre ? p != 0 : p == 1; }) <= 1)) continue;
      const bool activa = mini_campo_ == campo;
      for (int lado = 0; lado < 2; ++lado) for (auto e : g_ficha_reposo[lado ? activa ? 45 : 42 : activa ? 39 : 36]) {
        e.pos[0] += lado ? 558.0f : 305.0f;
        e.pos[1] += campo ? 175.0f : 101.0f;
        pintar(e);
      }
    }
  }
  const int seleccion_menu = mini_ajustes_ ? 0 : mini_opcion_;
  for (int i = 0; i < 3; ++i) {
    const float y = 100 + 50.0f * i;
    if (i == seleccion_menu)
    {
      dl->PushClipRect(at(34, y + 2), at(240, y + 38), true);
      S::Highlight(dl, at(34, y + 2), at(240, y + 38), float(ImGui::GetTime()));
      dl->PopClipRect();
    }
    Imagen2(dl, 3011, De(ui, 11), at(30, y), at(238, y + 40), ImVec4(0, 40.0f * i, 208, 40.0f * (i + 1)),
            i == seleccion_menu ? IM_COL32_WHITE : IM_COL32(255, 255, 255, 220));
  }
  if (q.tipo == 0) {
    // EU 0x2FC330 / 0x2FC970: BEST SCORE por dificultad y dos guiones si no hay marca.
    // Posiciones de la ficha original EU .04, normalizadas al lienzo de 600x450.
    const int dif = dificultad_;
    const auto [score, rango] = LeerMarcaMiniIW(q.clave, dif);
    const int rank = rango - 1;
    dl->AddRectFilled(at(0, 302), at(279, 414), IM_COL32(9, 17, 7, 210), 18 * a.s);   // deja libre «Tab : AYUDA» (420)
    dl->AddRect(at(0, 302), at(279, 414), IM_COL32(4, 112, 156, 230), 18 * a.s, 0, 3 * a.s);
    Imagen2(dl, 3000 + kBestScore, De(ui, kBestScore), at(116, 291), at(232, 320));
    Imagen2(dl, 3000 + kDificultades, De(ui, kDificultades), at(24, 291), at(95, 319),
            ImVec4(0, 40.0f * dif, 192, 40.0f * (dif + 1)));
    const auto renglon = [&](int fila, float y) {
      Imagen2(dl, 3000 + kEtiquetas, De(ui, kEtiquetas), at(12, y), at(121, y + 30),
              ImVec4(0, 32.0f * fila, 152, 32.0f * (fila + 1)));
      dl->AddLine(at(11, y + 32), at(250, y + 32), IM_COL32(4, 112, 156, 230), 4 * a.s);
    };
    const auto glifo = [&](int indice, float y) {
      const int col = indice < 0 ? 2 : indice < 3 ? indice : indice - 3;
      const int fila = indice < 0 || indice >= 3 ? 1 : 0;
      Imagen2(dl, 3000 + kRangos, De(ui, kRangos), at(161, y), at(191, y + 34),
              ImVec4(32.0f * col, 40.0f * fila, 32.0f * (col + 1), 40.0f * (fila + 1)));
    };
    const bool tiempo = MarcaCronometradaIW(q.clave);
    renglon(tiempo ? 0 : 3, 322);
    if (score > 0 && tiempo) {
      char txt[24];
      std::snprintf(txt, sizeof(txt), "%d'%02d\"%02d", score / 6000, score / 100 % 60, score % 100);
      Cifras(dl, true, txt, at(225, 337), 46 * a.s, in);
    } else if (score > 0) Cifras(dl, true, std::to_string(score % 10000), at(191, 337), 52 * a.s, in);
    else glifo(-1, 320);
    renglon(1, 366);
    glifo(score > 0 ? rank : -1, 363);
    // Miniatura de la copia del jugador, no una captura ni el grafico generico del atlas 334/1.
    if (!ver_lectura && q.clave == 0x7D0 && in.dm->previo_raditz)
      Imagen2(dl, 5900, in.dm->previo_raditz, at(350, 279), at(542, 423));
  }
  const std::string_view idioma = T::LangCode();
  auto l = [idioma](const char* es, const char* en, const char* fr, const char* de,
                    const char* it, const char* pt, const char* ja) {
    return idioma == "es" ? es : idioma == "fr" ? fr : idioma == "de" ? de :
           idioma == "it" ? it : idioma == "pt" ? pt : idioma == "ja" ? ja : en;
  };
  if (ver_lectura) {
    const ImVec2 p0_panel = at(309, 134), p1_panel = at(588, 347);
    if (mini_opcion_ == 2) {
      const auto& detalle = De(in.dm->frases, q.fila);
      // Las frases del disco llevan tinta oscura sobre alfa. Usar la misma
      // superficie clara que en Controles también cuando hay que mostrar la textura.
      dl->AddRectFilled(p0_panel, p1_panel, IM_COL32(250,248,232,255), 9 * a.s);
      dl->AddRect(p0_panel, p1_panel, IM_COL32(80,144,167,255), 9 * a.s, 0, 2 * a.s);
      if (detalle.w > 16) {
        ImVec2 p0, p1;
        Encajar(float(detalle.w), float(detalle.h), 448.5f, 240.5f, 243, 181, 1, p0, p1);
        Imagen2(dl, 2000 + q.fila, detalle, at(p0.x,p0.y), at(p1.x,p1.y));
      } else {
        const char* sin_detalle = l("Detalles ausentes", "Details unavailable", "Détails indisponibles",
            "Details fehlen", "Dettagli assenti", "Detalhes indisponíveis", "詳細情報がありません");
        S::Speech(dl, p0_panel, p1_panel, a.s, sin_detalle, -1);
      }
    } else {
      std::string texto;
      // El prefijo de acción pasa por el mismo traductor de teclas que el pie.
      const std::string accion = T::T("B: ", "B: ");
      switch (q.clave) {
        case 0x7D3: case 0x7D7: case 0x7D8: case 0x7DE:
          texto = l("Apunta con la palanca derecha.", "Aim with the right stick.", "Visez avec le stick droit.",
                    "Mit dem rechten Stick zielen.", "Mira con la levetta destra.", "Mire com o analógico direito.",
                    "右スティックで狙います。") + std::string("\n") + accion +
                  l("Disparar", "Shoot", "Tirer", "Schießen", "Spara", "Atirar", "撃つ");
          break;
        case 0x7D6: case 0x7E0:
          texto = l("Mueve la palanca arriba o abajo para cambiar la velocidad.",
                    "Move the stick up or down to change speed.",
                    "Montez ou baissez le stick pour régler la vitesse.",
                    "Stick nach oben oder unten bewegt das Tempo.",
                    "Sposta la levetta su o giù per cambiare velocità.",
                    "Mova o analógico para cima ou baixo para mudar a velocidade.",
                    "スティックの上下で速度を変えます。");
          break;
        case 0x7D4: case 0x7D5: case 0x7DA: case 0x7DB: case 0x7DC: case 0x7E1:
          texto = l("Pulsa el botón indicado cuando el icono llegue a la línea.",
                    "Press the indicated button when its icon reaches the line.",
                    "Appuyez sur la touche indiquée quand l’icône atteint la ligne.",
                    "Drücke die angezeigte Taste, sobald das Symbol die Linie erreicht.",
                    "Premi il tasto indicato quando l’icona raggiunge la linea.",
                    "Pressione o botão indicado quando o ícone chegar à linha.",
                    "アイコンがラインに届いたら、表示されたボタンを押します。");
          break;
        default:
          texto = l("Muévete con la palanca izquierda.", "Move with the left stick.", "Déplacez-vous avec le stick gauche.",
                    "Mit dem linken Stick bewegen.", "Muoviti con la levetta sinistra.", "Mova-se com o analógico esquerdo.",
                    "左スティックで移動。") + std::string("\n") + accion +
                  l("Mantén para correr mientras quede barra amarilla.", "Hold to sprint while the yellow bar lasts.",
                    "Maintenez pour courir tant que la jauge jaune le permet.",
                    "Zum Sprinten halten, solange die gelbe Leiste reicht.",
                    "Tieni premuto per correre finché dura la barra gialla.",
                    "Segure para correr enquanto houver barra amarela.", "黄色いゲージがある間、長押しで走ります。");
          break;
      }
      S::Speech(dl, p0_panel, p1_panel, a.s, texto.c_str(), -1);
      S::Frame(dl, p0_panel, p1_panel, a.s, false);
    }
  }
  if (g_mini_guia) {   // Bulma, su globo y la frase de la casilla, donde los pone el mapa (lienzo 600x450)
    const int k = kBulma[std::clamp(q.saga, 0, 5)];
    const Imagen& bu = De(in.dm->hud, k);
    const float bh = 180.f, bw = float(bu.w) * bh / float(std::max(bu.h, 1));
    Imagen2(dl, 7000 + k, bu, at(596 - bw, 450 - bh * 0.94f), at(596, 450 + bh * 0.06f));
    Imagen2(dl, 7000 + kGloboMapa, De(in.dm->hud, kGloboMapa), at(1, 290), at(425, 410), ImVec4(0, 0, 0, 0),
            IM_COL32(255, 255, 255, 230));
    const Imagen& fr = De(in.dm->frases, q.fila);
    if (fr.w > 16) {
      ImVec2 p0, p1;
      Encajar(float(fr.w), float(fr.h), 193, 350, 386, 120, 1, p0, p1);
      Imagen2(dl, 2000 + q.fila, fr, at(p0.x, p0.y), at(p1.x, p1.y));
    }
  }
  S::mode::Help(dl, a, {{"BACK", T::T("Ayuda", "Help")},
                        {"Y", mini_ajustes_ ? l("Opciones", "Options", "Options", "Optionen", "Opzioni", "Opções", "オプション")
                                            : l("Ajustes", "Settings", "Réglages", "Einstellungen", "Impostazioni", "Ajustes", "設定")},
                        {"B", l("Volver", "Back", "Retour", "Zurück", "Indietro", "Voltar", "戻る")}});
  if (!aviso_.empty()) S::MenuText(dl, a.At(890, 580), S::mode::kSmall * a.s, aviso_.c_str(), false, true, 570 * a.s);
}

// solIWV: ruta aislada de CapsulePick. Solo DBZ3_IW_SPX_PRUEBA=993 o994,
// desde la UI; no usa SkillEdit ni escribe progreso/premios. Ningun arranque
// normal entra aqui. El SDK/3D se consume en el hilo UI, nunca en la prueba CLI.
} // namespace dbz3::pasarela (los includes conservan sus namespaces globales)
#include "iw_ame.h"
#include "iw_iop.h"
#include "iw_midi.h"
#include "iw_adx.h"
#include "iw_azar.h"
#include "iw_capsulas_render.h"
namespace dbz3::pasarela {
namespace {
namespace SPXC = dbz3::iw::spx::capsulas;
struct AmeCapsulasSpx final : SPXC::ObjetoAme {
  dbz3::iwame::ame::Efecto definicion;
  dbz3::iwame::ame::Instancia estado;
  std::string limite;
  int nodos = 0;
  uint32_t* azar = nullptr;
  std::function<bool(const dbz3::iwame::ame::Instancia&)> capturar;
  std::function<void(const std::string&)> informar;
  AmeCapsulasSpx(const SPXC::Bytes& b,uint32_t& sem) : limite(SPXC::LimiteMotorAme(b)),azar(&sem) {
    definicion=dbz3::iwame::ame::Leer(b,true);
    // La vida negativa original es FLT_MAX (274200), nunca los60 del modo
    // reducido. Solo se modifica nuestra copia de las definiciones.
    std::function<void(dbz3::iwame::ame::Efecto&)> vidas=[&](auto& e) {
      for(auto& n:e.raices) if(n.f[0]<0) n.f[0]=std::numeric_limits<float>::max();
      for(auto& g:e.grupos) {
        for(auto& n:g.parts) if(n.f[0]<0) n.f[0]=std::numeric_limits<float>::max();
        for(auto& h:g.hijos) vidas(*h);
      }
    };
    vidas(definicion);estado.ef=&definicion;estado.mezcla_gs=true;
    nodos=int(definicion.grupos.size()+definicion.raices.size());
  }
  bool Admitido() const { if(!limite.empty()) {if(informar)informar(limite);return false;}return true; }
  bool Dibujar() override {return nodos<=0 || (Admitido()&&capturar&&capturar(estado));}
  bool Regular() override {
    if(nodos>0) {
      if(!Admitido()||!azar)return false;
      dbz3::iwame::ame::Cuadro(estado,*azar);
      if(!estado.vivo)nodos=-1;
    }
    return true;
  }
  bool Retirar() override {nodos=-1;estado.ps.clear();estado.hijas.clear();estado.vivo=false;return true;}
  int Nodos() const override {return nodos;}
};
struct PruebaCapsulasSpx {
  SPXC::Escena motor;
  AfsPs2 cmn, local;
  struct ModeloSpx {
    ps2::Modelo modelo;
    ps2::Malla pose;
    std::vector<ps2::Tex> texturas;
    std::map<uint32_t,ps2::Anim> clips;
    bool cargado = false;
  };
  std::array<ModeloSpx,4> modelos;
  std::array<SPXC::Luz,2> luces;
  SPXC::CicloAme efectos;
  uint32_t azar = 0; bool azar_valido = false;
  std::vector<ps2::Tex> atlas_ame;
  // Memoria durable de los bancos transferidos por71/72. El secuenciador IOP
  // no se sustituye por un VAG al azar; solo se acepta la preparacion de bancos.
  std::array<SPXC::Bytes,3> bancos_iop;
  dbz3::iwmidi::Sesion midi;
  SPXC::Fundido10 fundido;
  // RPC1D/AMSOUND2A7C escribe MVOL L/R de AMBOS cores (980/A80/981/A81).
  // No es volumen MIDI por handle ni el MasterVolume de preferencias host.
  std::function<bool(uint16_t)> volumen_spu2;
  // ToDefine(-1), EU126880, detiene los ADX heredados, NO mata tasks SPX.
  // Ese registro global pertenece al coordinador; no silenciar todo B3 ni
  // todas las voces del mezclador para imitarlo.
  std::function<bool()> detener_adx_anteriores;
  ps2::Escena dibujo;
  ImDrawList* dl = nullptr;
  ps2::Camara cam;
  float ultimo_t = -1, acumulado = 0;
  uint16_t entrada_pendiente = 0;
  int frame = -1;
  bool carga = false, figuras_medidas = false, pase_informado = false;
  size_t triangulos_ultimo = 0;

  bool RpcCapsulas(uint32_t op,uint32_t slot) {
    const bool ok=op==0x13?midi.Rpc13(slot):op==0x14?midi.Rpc14(slot):false;
    if(!ok)motor.Bloquear(midi.Error().empty()?"RPC CapsulePick no soportado":midi.Error());
    return ok;
  }
  bool PasoCapsulas(uint16_t pulsado) {
    const bool avanzar_fundido=fundido.iniciado;
    const bool ok=motor.Tick(pulsado);
    if(midi.Handle() && dbz3::iwsonido::Salida().ErrorSalida())
      motor.Bloquear("MIDI CapsulePick: fallo real de salida PCM="+std::to_string(dbz3::iwsonido::Salida().ErrorSalida()));
    if(ok && !motor.vm.Bloqueada() && avanzar_fundido) {
      const auto p=fundido.Actualizar();
      if(p.enviar_volumen) {
        const uint16_t registro=uint16_t(uint32_t(p.volumen*16383.f)&0x7fff);
        if(!volumen_spu2 || !volumen_spu2(registro))motor.Bloquear("transicion10: falta consumidor RPC1D/MVOL de ambos cores");
      }
      if(p.liberar_anterior && (!detener_adx_anteriores || !detener_adx_anteriores()))
        motor.Bloquear("transicion10: falta consumidor ToDefine(-1)/registro ADX anterior");
    }
    if(motor.vm.Bloqueada())midi.Abortar(); // cancela solo nuestra voz al aparcar una escena incompleta.
    else if(ok && azar_valido)(void)dbz3::iwazar::Global().Memory(32); // kernel14993C, DESPUES de tasks/D5; no en D6.
    return ok && !motor.vm.Bloqueada();
  }

  ps2::Camara CamaraSpx(const SPXC::Camara& c) const {
    auto out=cam;out.ok=false;if(!c.valida)return out;
    ps2::V3 f{c.objetivo[0]-c.ojo[0],c.objetivo[1]-c.ojo[1],c.objetivo[2]-c.ojo[2]};
    const float fl=std::sqrt(f.x*f.x+f.y*f.y+f.z*f.z);if(fl==0)return out;
    f={f.x/fl,f.y/fl,f.z/fl};ps2::V3 r{-f.z,0,f.x};const float rl=std::sqrt(r.x*r.x+r.z*r.z);if(rl==0)return out;
    r={r.x/rl,0,r.z/rl};ps2::V3 u{r.y*f.z-r.z*f.y,r.z*f.x-r.x*f.z,r.x*f.y-r.y*f.x};
    const float co=std::cos(c.giro),si=std::sin(c.giro);const ps2::V3 rr{r.x*co+u.x*si,r.y*co+u.y*si,r.z*co+u.z*si};
    u={u.x*co-r.x*si,u.y*co-r.y*si,u.z*co-r.z*si};r=rr;
    auto dot=[&](ps2::V3 v){return v.x*c.ojo[0]+v.y*c.ojo[1]+v.z*c.ojo[2];};
    const float m[16]={r.x,u.x,-f.x,0,r.y,u.y,-f.y,0,r.z,u.z,-f.z,0,-dot(r),-dot(u),dot(f),1};
    std::memcpy(out.m,m,sizeof(m));out.fov=c.fov;out.ok=true;return out;
  }

  bool Modelo(int s) {
    auto& cache=modelos.at(size_t(s));
    if(cache.cargado) return bool(cache.modelo.malla) && bool(cache.modelo.esq) && !cache.texturas.empty();
    cache.cargado=true;
    const auto& a=motor.actores.at(size_t(s));
    cache.modelo=ps2::CargarSuelto(motor.Banco(a.modelo),motor.Banco(a.texturas),true,true,true);
    if(!cache.modelo.malla || !cache.modelo.esq) return false;
    cache.texturas=ps2::Texturas(cache.modelo);
    return !cache.texturas.empty();
  }
  bool CapturarAme(const std::weak_ptr<AmeCapsulasSpx>& propietario,const dbz3::iwame::ame::Instancia& in) {
    const auto vivo=propietario.lock();if(!vivo||!azar_valido)return false;
    if(atlas_ame.empty()) {
      //974 es el objeto de enlace de modelos, sin malla visible. El atlas973
      // se carga por si mismo; CargarSuelto(974,973) descartaria sus texturas.
      const auto& amt=motor.Banco(motor.efectos.texturas);
      for(int j=0,n=CuantasAmt(amt);j<n;++j)atlas_ame.push_back(ps2::Crear(TexturaAmt(amt,j),false));
    }
    if(atlas_ame.empty())return false;
    const auto copia=std::make_shared<dbz3::iwame::ame::Instancia>(in);const auto vista=CamaraSpx(motor.camara);
    motor.EncolarPase([this,copia,vista,vivo] {
      // vivo conserva las definiciones referenciadas por Particula::n aunque
      // D4 retire el slot antes de presentar esta captura (sin ciclo fuerte).
      if(!vivo||!dl||!vista.ok)return false;
      for(const auto& lista:copia->ps)for(const auto& p:lista) {
        if(p.n->estado>=2)return false; // resta/inversa: requieren renderer propio.
        if(p.edad>0 && (p.n->tex<0 || size_t(p.n->tex)>=atlas_ame.size() || !atlas_ame[size_t(p.n->tex)]))return false;
      }
      dbz3::iwame::ame::Pintar(*copia,vista,atlas_ame,atlas_ame,dl,std::numeric_limits<float>::max(),true);return true;
    });return true;
  }
  bool CapturarAmeNativo(const dbz3::iw::capsrender::Ame& in) {
    // Copia autocontenida: D4 puede retirar el objeto antes de presentar D6.
    // La simulacion no se sustituye por el motor reducido del dibujante viejo.
    const auto copia=std::make_shared<dbz3::iw::capsrender::Ame>(in);
    motor.EncolarPase([this,copia] {
      for(const auto& n:copia->nodos)if(!n.retirado)for(const auto& p:n.particulas)if(!(p.flags&1)) {
        motor.Bloquear("AME972: simulacion nativa disponible; falta dibujo GS de particulas/atlas contrastado");
        return false;
      }
      return true; // ningun vertice en el dibujo original de este instante.
    });return true;
  }
  explicit PruebaCapsulasSpx(const std::filesystem::path& raiz,int id) {
    motor.capturar_pases=true;
    volumen_spu2=[](uint16_t valor) {
      auto& mezcla=dbz3::iwsonido::Salida().Mezcla();
      const bool core0=mezcla.VolumenSpu2(0,valor,valor);
      const bool core1=mezcla.VolumenSpu2(1,valor,valor);
      return core0&&core1;
    };
    detener_adx_anteriores=[] {return dbz3::iwadx::PararTodos();};
    motor.host.log=[](const std::string& s) { REXLOG_INFO("dbz3 iw spx capsulas: {}",s); };
    motor.host.preparar_iop=[this](const SPXC::Escena& e,bool ab) {
      const auto& a=e.audio;
      // RPC13EFA0 carga la secuencia;13ED70 cuerpo/indice. La copia se
      // completa sincronicamente; no hay retraso supuesto de X cuadros.
      if(ab) {
        if(!SPXC::Magic(e.Banco(a.indice),"IECS")) return false;
        bancos_iop[0]=e.Banco(a.cuerpo); bancos_iop[1]=e.Banco(a.indice);
      } else {
        if(!SPXC::Magic(e.Banco(a.secuencia),"IECS")) return false;
        bancos_iop[2]=e.Banco(a.secuencia);
      }
      if(!bancos_iop[0].empty() && !bancos_iop[1].empty() && !bancos_iop[2].empty() && !midi.Preparada()) {
        if(!midi.Preparar(bancos_iop[0],bancos_iop[1],bancos_iop[2])){motor.Bloquear(midi.Error());return false;}
      }
      return true;
    };
    motor.host.iop_ocupado=[] { return false; }; // todas las copias anteriores son sincronicas.
    // RPC13 ahora tiene parser/HSYN/PCM reales. RPC14 se expone por el mismo
    // puente (sin inventar un builtin SPX): necesita cursor del AUDIO.
    motor.host.parar_iop=[this](uint32_t secuencia) {
      dbz3::iwiop::ConfigurarSalidaLauncher();return RpcCapsulas(0x13,secuencia);
    };
    motor.host.transicion=[this](int tipo) {
      if(tipo!=10)return false;
      if(!volumen_spu2){motor.Bloquear("transicion10: falta API de MVOL SPU2, RPC1D de ambos cores");return false;}
      if(!detener_adx_anteriores){motor.Bloquear("transicion10: falta puente ToDefine(-1) de los ADX anteriores");return false;}
      fundido.velocidad=.01f; //27DA90, paso logico60Hz=1; conserva fundido.valor heredado.
      return fundido.Iniciar();
    };
    motor.host.pose=[this](const SPXC::Escena& e,int s,uint32_t entrada,float f,bool material) {
      if(!Modelo(s)) return false;
      auto& cache=modelos.at(size_t(s));
      const auto& actor=e.actores.at(size_t(s));
      if(material) {
        ps2::Malla visible;
        return actor.amp.Aplicar(cache.pose?cache.pose:cache.modelo.malla,visible);
      }
      const size_t banco=size_t((entrada>>16)-1);
      if(banco>=actor.movimiento.size()) return false;
      auto it=cache.clips.find(entrada);
      if(it==cache.clips.end()) {
        auto an=ps2::LeerAnim(e.Banco(actor.movimiento[banco]),entrada&65535,cache.modelo.esq->padre.size());
        if(!an) return false;
        it=cache.clips.emplace(entrada,std::move(an)).first;
      }
      ps2::Posar(*cache.modelo.esq,it->second,f/60.f,cache.pose);
      return bool(cache.pose);
    };
    motor.host.luz=[this](const SPXC::Escena&,int s,const SPXC::Luz& l) {
      if(!l.valida)return false;
      luces.at(size_t(s))=l;return true; // matriz normalizada, no vector crudo.
    };
    motor.host.capturar_actor=[this](const SPXC::Escena& e,int s,const SPXC::Actor& a,const SPXC::Trabajo& w) -> SPXC::Consumidores::Pase {
      if(!Modelo(s))throw std::runtime_error("AMO CapsulePick no cargado");
      auto& c=modelos.at(size_t(s));
      ps2::Malla seleccion,visible;const auto& base=c.pose?c.pose:c.modelo.malla;
      if(a.amp.canales.empty())seleccion=base;
      else if(!a.amp.Aplicar(base,seleccion))throw std::runtime_error("variante AMO AMP fuera del consumidor");
      SPXC::AplicarUV(seleccion,visible,w.u,w.v);
      const auto muestra=std::make_shared<ps2::Malla>(std::move(visible));
      const auto vista=CamaraSpx(e.camara);const auto ambiente=e.ambiente;const auto aml=e.luces;
      // Captura a.niebla (=habilita matrices de luz, EU2835D0), no inferir
      // que cualquier AML muestreada implica iluminar todos los actores.
      const auto matrices=a.niebla!=0?SPXC::PrepararLuces(aml,ambiente):SPXC::MatricesLuz{};
      const auto niebla=SPXC::PasesNieblaGS({});
      return [this,s,a,w,muestra,vista,matrices,niebla]() {
        if(!vista.ok||!dl)return false;
        // Escena::Poner no consume matrices VU ni doble contexto GS. No dar
        // por consumidos esos estados pintando un AMO plano ni dos copias.
        if(a.niebla!=0 || !w.sin_niebla || a.param_c8 || a.param_cc) {
          if(!pase_informado) {
            pase_informado=true;
            REXLOG_WARN("dbz3 iw spx capsulas: GS slot {} exige VU luz={} ambiente {:.3f}/{:.3f}/{:.3f}, doble contexto={} alpha {:#x}/{:#x} expansion {:.3f}; renderer pendiente",
                s,a.niebla,matrices.colores[3][0],matrices.colores[3][1],matrices.colores[3][2],!w.sin_niebla,
                niebla[0].alpha[0],niebla[0].alpha[1],niebla[1].expansion);
          }
          motor.Bloquear(a.niebla!=0?"GS CapsulePick: falta shader VU de luz/AML":
                         !w.sin_niebla?"GS CapsulePick: falta renderer de doble contexto44/42 y expansion0.025":
                         "GS CapsulePick: falta consumidor de enlace AMT c8/cc");
          return false;
        }
        auto& cache=modelos.at(size_t(s));const auto centro=cache.modelo.esq?cache.modelo.esq->centro:ps2::V3{};
        dibujo.Empezar();dibujo.Poner(vista,*muestra,cache.texturas,centro,0,1);dibujo.Pintar(dl);
        triangulos_ultimo+=dibujo.Pintados();return true;
      };
    };
    motor.host.rectangulo=[this](const SPXC::Escena&,int,const SPXC::Rectangulo& r) {
      if(!dl || r.alpha!=0x44 || r.test) return false;
      const float sx=cam.h.x/320.f,sy=cam.h.y/224.f;
      auto p=[&](float x,float y) { return ImVec2(cam.c.x-cam.h.x+x*sx,cam.c.y-cam.h.y+y*sy); };
      const ImVec4 rgba(std::clamp(r.color[0],0.f,1.f),std::clamp(r.color[1],0.f,1.f),
                        std::clamp(r.color[2],0.f,1.f),std::clamp(r.color[3],0.f,1.f));
      dl->AddRectFilled(p(r.rect[0],r.rect[1]),p(r.rect[2],r.rect[3]),ImGui::ColorConvertFloat4ToU32(rgba));
      return true;
    };
    motor.host.capturar_rectangulo=[this](const SPXC::Escena&,int s,const SPXC::Rectangulo& r) -> SPXC::Consumidores::Pase {
      return [this,s,r] {return motor.host.rectangulo(motor,s,r);};
    };
    motor.host.particulas=[this](const SPXC::Escena&,uint32_t op,int slot) {
      return efectos.Consumir(op,slot,motor.vm.Estado()==3);
    };
    if(!cmn.Abrir(raiz,"DATA_CMN.AFS") || !local.Abrir(raiz,"DATA_USA.AFS")) {
      motor.Bloquear("AFS CapsulePick no disponibles"); return;
    }
    const auto elf=LeerElf(raiz);azar_valido=dbz3::iwazar::Global().Iniciar(elf);
    if(azar_valido)azar=dbz3::iwazar::Global().Estado(); // solo compatibilidad del arnes anterior.
    carga=motor.Cargar(elf,[this](uint32_t clave) {
      return (clave>>16)?local.Entrada(clave&65535):cmn.Entrada(clave&65535);
    },id);
    if(carga&&motor.efectos.arranque_solicitado) {
      if(!azar_valido){motor.Bloquear("AME972: no se pudo iniciar el Contexto RNG compartido");carga=false;return;}
      std::shared_ptr<dbz3::iw::capsrender::ObjetoAme> efecto;
      try{efecto=std::make_shared<dbz3::iw::capsrender::ObjetoAme>(motor.Banco(motor.efectos.definicion));}
      catch(const std::exception& error){motor.Bloquear(std::string("AME972: ")+error.what());carga=false;return;}
      efecto->informar=[this](const std::string& razon){motor.Bloquear(razon);};
      efecto->avanzar=[](dbz3::iw::capsrender::Ame& in){dbz3::iwazar::Global().ConEstado([&](uint32_t& sem){in.Cuadro(sem);});};
      efecto->capturar=[this](const dbz3::iw::capsrender::Ame& in){return CapturarAmeNativo(in);};
      if(!efectos.Instalar(0,efecto)){motor.Bloquear("no se pudo instalar AME CapsulePick");carga=false;}
    }
  }
  void Cuadro(ImDrawList* lista,const ImGuiIO& io,float t,uint16_t pulsado) {
    dl=lista;
    const auto a=S::GameArea(io);
    cam.c=a.At(600,450); cam.h=ImVec2(600*a.s,450*a.s);
    dl->AddRectFilled(a.p0,a.p1,IM_COL32_BLACK);
    entrada_pendiente|=uint16_t((pulsado&kStart?8:0)|(pulsado&kSelect?1:0));
    if(frame!=ImGui::GetFrameCount()) {
      frame=ImGui::GetFrameCount();
      acumulado+=ultimo_t<0?1.f:std::clamp(t-ultimo_t,0.f,0.25f)*60.f; ultimo_t=t;
      while(acumulado>=1.f && carga && !motor.vm.Bloqueada()) {
        PasoCapsulas(entrada_pendiente); entrada_pendiente=0; acumulado-=1.f;
      }
      if(motor.vm.Bloqueada()) acumulado=0;
    }
    const auto& c=motor.camara;
    if(c.valida) {
      ps2::V3 f{c.objetivo[0]-c.ojo[0],c.objetivo[1]-c.ojo[1],c.objetivo[2]-c.ojo[2]};
      const float len=std::sqrt(f.x*f.x+f.y*f.y+f.z*f.z);
      if(len>1.e-6f) {
        f={f.x/len,f.y/len,f.z/len};
        ps2::V3 r{-f.z,0,f.x}; const float rl=std::sqrt(r.x*r.x+r.z*r.z);
        if(rl>1.e-6f) {
          r={r.x/rl,0,r.z/rl}; ps2::V3 u{r.y*f.z-r.z*f.y,r.z*f.x-r.x*f.z,r.x*f.y-r.y*f.x};
          const float co=std::cos(c.giro),si=std::sin(c.giro);
          const ps2::V3 rr{r.x*co+u.x*si,r.y*co+u.y*si,r.z*co+u.z*si};
          u={u.x*co-r.x*si,u.y*co-r.y*si,u.z*co-r.z*si}; r=rr;
          auto dot=[&](ps2::V3 v) { return v.x*c.ojo[0]+v.y*c.ojo[1]+v.z*c.ojo[2]; };
          const float m[16]={r.x,u.x,-f.x,0,r.y,u.y,-f.y,0,r.z,u.z,-f.z,0,-dot(r),-dot(u),dot(f),1};
          std::memcpy(cam.m,m,sizeof(m)); cam.fov=c.fov; cam.ok=true;
        }
      }
    }
    dibujo.Empezar();triangulos_ultimo=0;
    if(carga) motor.Dibujar();
    if(motor.vm.Bloqueada())midi.Abortar();
    if(fundido.iniciado) {
      const ImVec4 negro(0,0,0,std::clamp(fundido.valor,0.f,1.f));
      dl->AddRectFilled(a.p0,a.p1,ImGui::ColorConvertFloat4ToU32(negro)); //27B5C0, ALPHA44.
    }
    if(triangulos_ultimo && !figuras_medidas) {
      REXLOG_INFO("dbz3 iw spx capsulas: geometria real {} triangulos, cuadro {}",triangulos_ultimo,motor.vm.Cuadro());
      figuras_medidas=true;
    }
    std::string estado="CapsulePick SPX"+std::to_string(motor.guion)+" / cuadro "+std::to_string(motor.vm.Cuadro())+
      " / B: salir de la prueba";
    if(motor.vm.Bloqueada()) estado+="\nBLOQUEADO: "+motor.vm.Error();
    dl->AddText(a.At(16,20),IM_COL32_WHITE,estado.c_str());
  }
};
bool PruebaCapsulasSpxActiva(ImDrawList* dl,const ImGuiIO& io,float t,uint16_t pulsado,const DragonMissionIW& datos) {
  // El mezclador vive mas que el holder de la escena: su destructor cancela
  // handles propios, tambien durante la salida ordenada del proceso.
  (void)dbz3::iwsonido::Salida();
  static std::unique_ptr<PruebaCapsulasSpx> prueba;
  static bool cerrada=false;
  const char* valor=std::getenv("DBZ3_IW_SPX_PRUEBA");
  if(!valor) return false;
  const int id=!std::strcmp(valor,"993")?993:!std::strcmp(valor,"994")?994:0;
  if(!id || cerrada) return false;
  if(pulsado&kB) { if(prueba) prueba->motor.vm.Parar(); prueba.reset(); cerrada=true; return true; }
  if(!prueba) prueba=std::make_unique<PruebaCapsulasSpx>(datos.raiz,id);
  prueba->Cuadro(dl,io,t,pulsado);
  return true;
}
}  // namespace (solo arnes SPX CapsulePick)

PantallaDM::Accion PantallaDM::Mapa(ImDrawList* dl, const ImGuiIO& io, float t, uint16_t pulsado, const InfoDM& in) {
  // EU 0x2B13B0 DragonMissionCutscenesFuncLink: la transicion a Historia usa el reproductor del port.
  if (!in.dm) return kNada;
  if (PruebaCapsulasSpxActiva(dl,io,t,pulsado,*in.dm)) return kNada;
  CancelarEquipoIW();   // vuelta o cancelación: nunca heredar equipo en un combate ajeno
  // Arnés N1: una instancia recorre toda la tabla sin reiniciar el juego.
  // La petición solo se acepta ya en el mapa y acabados sus vídeos; nunca
  // altera una batalla ni los datos de la copia real del jugador.
  if (!in.road && video_ < 0 && !dbz3::video::Activo() && std::getenv("DBZ3_TEST_IW_CADENA")) {
    std::ifstream f(dbz3::settings::UserSettingsPath().parent_path() / "dbz3_iw_mision.req");
    int n = 0;
    if ((f >> n) && n >= 1 && n <= kMisiones && n != test_solicitud_mision_) {
      test_solicitud_mision_ = n;
      GuardarProgreso("iw_bolas", 0);   // misma preparación aislada que TEST_MISIONES=reset
      deseo_bolas_ = 0; t_deseo_ = -1;
      Elegir(in, n);
      REXLOG_INFO("dbz3 iw cadena: solicitud mision {} aceptada en el mapa", n);
    }
  }
  // Pantallas DS55: tapan el mapa por completo y llevan su propio mando (se dibujan antes de todo lo demas).
  if (edit_abierto_) return PantallaCapsulas(dl, io, t, pulsado, in);
  if (mini_ficha_) return FichaMinijuego(dl, io, t, pulsado, in);
  if (brillo_abierto_) return PantallaBrillo(dl, io, t, pulsado, in);
  if (shenron_fase_ >= 0) return PantallaShenron(dl, io, t, pulsado, in);
  // Deseo de Shenron: el original lo abre al volver de un combate con las 7 Bolas (LoadWaitDragonMissionMinigame_Battle
  // 0x289C20: bRam005c1d78 & 0x7F == 0x7F y salida 0xF -> 0xD; ShenronSystemFunc 0x2AF360 -> CapsulePick). En el port
  // la mascara es `iw_bolas` y el deseo se apunta en `iw_deseo` (un deseo por partida).
  if (!in.road && video_ < 0 && menu_mapa_ == 0 && !deseo_postpuesto_) {
    if (t - t_deseo_ > 0.5f) {
      t_deseo_ = t;
      deseo_bolas_ = LeerProgreso("iw_bolas", 0) & 0x7F;
      deseo_hecho_ = in.hecho;
    }
    if (deseo_bolas_ == 0x7F && deseo_hecho_ > 0) {
      AbrirShenron(in);
      if (shenron_fase_ >= 0) return PantallaShenron(dl, io, t, pulsado, in);
      deseo_postpuesto_ = true;   // no quedan capsulas que desear: no repetir la comprobacion en cada cuadro
    }
  }
  if (!env_mision_aplicada_) {
    env_mision_aplicada_ = true;
    if (!in.road) {
      if (std::getenv("DBZ3_TEST_MISIONES") && std::getenv("DBZ3_TEST_IWPROG_REG") && g_estado_iw.count(kCapsulaRoadIW))
        g_estado_iw[kCapsulaRoadIW] |= 0xE0;   // perfil de prueba de récords; la compra se comprueba en otro guion
      if (const char* valor = std::getenv("DBZ3_TEST_IW_CASILLA")) {
        char* fin = nullptr;
        const long clave = std::strtol(valor, &fin, 0);
        if (fin != valor && !*fin && clave >= 0x7D0 && clave <= 0x7E1) {
          Elegir(in, int(clave));
          g_casilla_de_prueba = true;
          REXLOG_INFO("dbz3 iw seleccion: prueba casilla {:#x}", clave);
        }
      }
      if (const char* valor = std::getenv("DBZ3_IW_MISION")) {
        char* fin = nullptr;
        const long mision = std::strtol(valor, &fin, 10);
        if (fin != valor && *fin == '\0' && mision >= 1 && mision <= kMisiones) {
          Elegir(in, static_cast<int>(mision));
          g_casilla_de_prueba = true;
          REXLOG_INFO("dbz3 iw: prueba: DBZ3_IW_MISION={} seleccionado desde entorno", mision);
        } else {
          REXLOG_WARN("dbz3 iw: DBZ3_IW_MISION invalido (usa 1..{}): {}", kMisiones, valor);
        }
      }
    }
  }
  // DS104: video final del minijuego al volver al mapa, como la salida normal del original (EU 0x20D800 consulta la
  // tabla de despues sin mirar el resultado). Se salta si pasarela_misiones ya lo pidio (mismo indice en video_).
  if (mini_final_ >= 0 && video_ == mini_final_) mini_final_ = -1;
  if (mini_final_ >= 0 && video_ < 0 && !dbz3::iwmini::Activo() && mini_final_t0_ >= 0 &&
      t - mini_final_t0_ > 2.0f) {
    const int v = mini_final_;
    mini_final_ = -1;
    const std::filesystem::path ruta = RutaVideoIW(*in.dm, v);
    REXLOG_INFO("dbz3 misiones: iw: video final {} ({}) al volver del minijuego (EU 0x20D800; tabla despues "
                "EU 0x473090)", v, ruta.filename().string());
    Contar(v);
  }
  if (video_ >= 0) return Historia(dl, io, t, pulsado, in);
  if (menu_mapa_ != 0) return MenuMapa(dl, io, t, pulsado, in);   // el menu pinta el mapa de fondo
  const float dt = std::clamp(t - t_ultimo_, 0.0f, 0.1f);   // para el globo (ama::Pool); DibujarFondo actualiza t_ultimo_
  g_mo.libre_cuadro = true;   // iw-mapa: este dibujo es el del mapa libre (los mandos del original corren dentro de DibujarFondo)
  const uint16_t botones = Ps2DeXinput(pulsado);
  // En dos renderizados sin paso PAL conservar el ultimo sentido. No mezclar
  // L1 y R1 ni convertir una pulsacion durante el fundido en otro viaje.
  if (botones & 0xC00) g_mo.pulsa_pend &= ~0xC00;
  if (!cambio_fase_) g_mo.pulsa_pend |= botones;
  DibujarFondo(dl, io, t, in);
  // La transicion 10 cubre tambien la interfaz y las franjas de mapa ampliadas.
  auto fundir = [&] {
    if (REXCVAR_GET(dbz3_iw_mapa_lienzo) && cambio_fase_ >= 2)
      dl->AddRectFilled(ImVec2(), io.DisplaySize, IM_COL32(0, 0, 0, int(255.f * cambio_negro_)));
  };
  const bool orig = g_mo.vivo && !g_mo.apagado && g_mo.dueno == this && MI::g_activa && MI::g_activa();
  if (sel_ < 0) return pulsado & kB ? kSalir : kNada;
  // Story_MapIntroDelayTick: el original no carga los mandos del mapa hasta acabar la espera (101 cuadros, > 1,0) y el
  // scroll. RE 2026-10-25 (EU 0x2F8390): el scroll suma 0,01 por cuadro y, si la camara esta a menos de 2 px del
  // objetivo (lo normal al entrar: Goku esta en su casilla), pone t = 1,0 y en ese mismo cuadro pasa de 1,0 y llama a
  // LoadWaitPlayerCommands: el bloqueo del scroll es de 1-2 cuadros, no del tramo recorrido.
  // EU 0x365090 Story_MapHandleStartButton: con START y el scroll pendiente (ctx+0x4A0 < 1) pasa a
  // Story_MapScrollToTargetTick; en el port eso es dar la entrada por terminada y recargar los mandos. Con el mapa
  // libre, START abre el menu (Story_MapSetupScreen/Story_MapDrawMenu, comandos 0xB/0xC de la cola).
  if (EnIntroMapa() || bloqueo_scroll_) {
    fundir();
    if (REXCVAR_GET(dbz3_iw_mapa_lienzo) && cambio_fase_ != 0) return kNada;
    if (pulsado & kStart) {
      t_intro_ = REXCVAR_GET(dbz3_iw_mapa_intro_limite_original) ? 1.001f : 1.0f;
      bloqueo_scroll_ = false;
      REXLOG_INFO("dbz3 iw mapa: START durante la entrada: scroll al objetivo (EU 0x365090)");
    }
    return pulsado & kB ? kSalir : kNada;
  }
  if (cambio_fase_ != 0) pulsado = 0;   // cambio de saga: mandos descargados (el HUD se sigue dibujando)
  const auto& cas = Cas(in);
  const CasillaDM c = cas[size_t(sel_)];
  auto abierta = [&](const CasillaDM& q) {
    if (q.tipo == 2) return !EsferaRecogidaIW(q.indice, t);   // las esferas de cristal tambien se eligen
    return q.tipo == 0 || (q.mision > 0 && q.mision <= in.abiertas);
  };
  const int antes = sel_;
  if (!orig && (pulsado & (kUp | kDown | kLeft | kRight))) {   // la abierta mas cerca en esa direccion
    // EU 0x2F8200 Story_PickObjectAtCursor (el original elige el nodo bajo el cursor proyectado; aqui, la casilla
    // abierta mas cercana en la direccion de la cruceta: mismos criterios de "abierta" y de tipo elegible)
    float ux = (pulsado & kLeft) ? -1.0f : (pulsado & kRight) ? 1.0f : 0.0f;
    float uy = (pulsado & kUp) ? -1.0f : (pulsado & kDown) ? 1.0f : 0.0f;
    const float l = std::hypot(ux, uy);
    ux /= l;
    uy /= l;
    int mejor = -1;
    float md = 1e9f;
    for (size_t j = 0; j < cas.size(); ++j) {
      const CasillaDM& q = cas[j];
      if (int(j) == sel_ || q.saga != c.saga || !abierta(q)) continue;
      const float dx = q.x - c.x, dy = q.y - c.y, along = dx * ux + dy * uy, perp = std::fabs(dx * uy - dy * ux);
      if (along <= 1.0f) continue;
      if (along + 2.0f * perp < md) {
        md = along + 2.0f * perp;
        mejor = int(j);
      }
    }
    if (mejor >= 0) sel_ = mejor;
  }
  if (orig && g_mo.cambio && !g_mo.cambio_iniciado && cambio_fase_ == 0) {
    // iw-mapa: L1/R1 del original (2FE270 empuja 2, 5, 0xE, 10, 3, 1, 8): el area destino la decide LockScript_ y la posicion de
    // Goku sale de la tabla 0x47DB60; la casilla del cursor es la mas cercana a esa posicion en el area nueva.
    int mejor = -1;
    float md = 1.0e9f;
    for (size_t j = 0; j < cas.size(); ++j) {
      if (g_mo.cambio_area < 0 || g_mo.cambio_area >= (in.road ? 4 : 6) ||
          g_mo.cambio_area == c.saga || cas[j].saga != g_mo.cambio_area) continue;
      const float d = std::hypot(cas[j].x - g_mo.pos_defecto[0], cas[j].y - g_mo.pos_defecto[1]);
      if (d < md) md = d, mejor = int(j);
    }
    if (mejor >= 0) {
      cambio_saga_ = g_mo.cambio_area;
      cambio_mision_ = mejor;
      g_mo.cambio_iniciado = true;
      EmpujarOrden(2, g_mo.cambio_dir);
      DespacharOrden(in);
      aviso_.clear();
    } else {
      g_mo.cambio = false;
    }
    pulsado = 0;
  }
  if (!orig && (bool(pulsado & kLB) != bool(pulsado & kRB))) {   // otra saga: su mision abierta mas alta
    // Sin ELF no conocemos la tabla de animaciones. Se conserva la salida de respaldo,
    // respetando los extremos sin vuelta de 2FE270. El destino es la mision abierta mas alta
    // de la saga siguiente (el original mueve el area con DAT_0049C348/50, 6 areas en Dragon Mission).
    const int dir = (pulsado & kRB) ? 2 : 1;
    const int areas = in.road ? 4 : 6;
    for (int paso = 1; paso < areas; ++paso) {
      const int saga = c.saga + (dir == 2 ? paso : -paso);
      if (saga < 0 || saga >= areas) break;
      int mejor = -1;
      for (size_t j = 0; j < cas.size(); ++j) {
        if (cas[j].saga == saga && cas[j].tipo == 1 && abierta(cas[j]) &&
            (mejor < 0 || cas[j].mision > cas[size_t(mejor)].mision))
          mejor = int(j);
      }
      if (mejor >= 0) {
        cambio_saga_ = saga;
        g_mo.cambio_boton = dir;
        cambio_mision_ = mejor;
        EmpujarOrden(2, dir);
        DespacharOrden(in);   // arranca ya el estado del cambio (como el despachador del original)
        aviso_.clear();
        break;
      }
    }
    pulsado = 0;   // el cambio de saga se lleva el mando de este cuadro
  }
  if (sel_ != antes) aviso_.clear();
  // Si se acaba de recoger la esfera del cursor, pasa a la casilla abierta mas cercana de la saga (la recogida deja
  // de existir en Story_MapObjectVisibility).
  if (!orig && sel_ >= 0 && cas[size_t(sel_)].tipo == 2 && EsferaRecogidaIW(cas[size_t(sel_)].indice, t)) {
    int mejor = -1;
    float md = 1.0e9f;
    for (size_t j = 0; j < cas.size(); ++j) {
      const CasillaDM& x = cas[j];
      if (int(j) == sel_ || x.saga != c.saga || !abierta(x)) continue;
      const float d = std::hypot(x.x - c.x, x.y - c.y);
      if (d < md) md = d, mejor = int(j);
    }
    if (mejor >= 0) sel_ = mejor;
  }
  constexpr uint16_t kBack = 0x0020;   // SELECT: la guia
  // IWFIN/HUECOS-09: EU 0x2FE270: con nodo bajo Goku (M+0x330) el reloj M+0x334 = 60 y nace el globo (M+0x33C); al salir
  // baja delta por cuadro y, por debajo de 0, el globo se cierra. Bulma (0x2FF480) esta siempre; SELECT abre la ayuda.
  const bool globo_orig = orig && !in.road && REXCVAR_GET(dbz3_iw_mapa_globo_original);   // Road: Bulma solo con SELECT
  if (!globo_orig && (pulsado & kBack)) guia_ = !guia_;
  const bool frase_orig = globo_orig && REXCVAR_GET(dbz3_iw_mapa_frase_original);
  // CIERRE34 lote E: en el Road Bulma no sale de serie. ponytail: guia_ es un solo interruptor, invertido en el Road.
  const bool con_guia = guia_ != in.road;
  const bool ver_bulma = globo_orig || con_guia;
  const bool ver_globo = globo_orig
      ? g_mo.out.globo_t >= 0.0f && (!frase_orig || g_mo.out.globo_fila >= 0)
      : con_guia;
  if (globo_orig && ver_globo != globo_visto_) {
    globo_visto_ = ver_globo;
    REXLOG_INFO("dbz3 iw mapa: globo de Bulma {} (reloj {:.1f}, casilla {})", ver_globo ? "abierto" : "cerrado", g_mo.out.globo_t, g_mo.out.sel);
  }
  const CasillaDM& q = cas[size_t(sel_)];
  // HUD del mapa con las piezas de 334/3, en px de la ventana (u = 1 px de la pantalla de 448 de la PS2)
  const bool lienzo = REXCVAR_GET(dbz3_iw_mapa_lienzo);
  const auto area = AreaMapa(io);
  const bool hd = (lienzo || REXCVAR_GET(dbz3_tablero_hd)) && io.DisplaySize.x > io.DisplaySize.y * (4.f / 3.f);
  const S::Imagen gi = hd ? S::Imagen{{0, 0}, io.DisplaySize} :
                       lienzo ? S::Imagen{area.p0, area.p1} : S::GuestImage(io);
  if (lienzo) dl->PushClipRect(gi.p0, gi.p1, true);
  const ImVec2 D = gi.Size();
  const float u = D.y / 448.0f;
  auto H = [&](int k) -> const Imagen& { return De(in.dm->hud, k); };
  auto pon = [&](int k, ImVec2 p0, ImVec2 p1, ImVec4 src = ImVec4(0, 0, 0, 0)) { Imagen2(dl, 7000 + k, H(k), ImVec2(gi.p0.x + p0.x, gi.p0.y + p0.y), ImVec2(gi.p0.x + p1.x, gi.p0.y + p1.y), src); };
  // El atlas define posiciones en 600x450. Medir a partir del alto de 448 y
  // anclar cada lado al borde del monitor separaba las piezas del mismo grupo.
  const float sy = D.y / 450.f, sx = hd ? sy : D.x / 600.f;
  const float extra = hd ? D.x - 600 * sx : 0;
  const int saga = std::clamp(q.saga, 0, 5);
  const bool guia_ama = !in.road && REXCVAR_GET(dbz3_iw_mapa_guia_ama);
  const bool bandera = !in.road && REXCVAR_GET(dbz3_iw_mapa_bandera_ama);
  const bool flechas_ama = REXCVAR_GET(dbz3_iw_mapa_flechas_ama);
  const bool fijas = !in.road && REXCVAR_GET(dbz3_iw_mapa_bolas_posicion);
  const bool movimiento = !in.road && REXCVAR_GET(dbz3_iw_mapa_movimiento);
  if (movimiento) {
    if (hud_saga_ != saga) hud_campos_ = 0;
    else hud_campos_ += dt * (in.dm->pal50 ? 50.f : 60.f);
    hud_saga_ = saga;
  }
  const float cuadro_hud = std::floor(hud_campos_) * (in.dm->pal50 ? 1.2f : 1.f);
  if ((guia_ama || bandera || flechas_ama || fijas) && !g_ama_cargada) CargarAma();
  auto dibujar_hud = [&](const ama::Entrada& e, float despl = 0.f) {
    ama::Quad quad;
    ama::DibujarEntrada(e, quad);
    // Grupos rectangulares, incluidos los reflejos de 21 y 23.
    const int alfa = movimiento ? int(255 * std::clamp(e.tinte[3], 0.f, 1.f)) : 255;
    Imagen2(dl, 7000 + e.textura, H(e.textura), ImVec2(gi.p0.x + despl + quad.xy[0][0]*sx, gi.p0.y + quad.xy[0][1]*sy),
            ImVec2(gi.p0.x + despl + quad.xy[2][0]*sx, gi.p0.y + quad.xy[2][1]*sy),
            ImVec4(quad.uv[0][0], quad.uv[0][1], quad.uv[2][0], quad.uv[2][1]), IM_COL32(255,255,255,alfa));
  };
  auto pieza = [&](int grupo, int textura) {
    // 2FF480/2FF7C0: primeras pistas 8, 12, 56... y pose de salida +2.
    // 2FFAB0(0) pide 49+i, no 35+i (reservado a una Bola recien ganada).
    const bool flecha = grupo >= 20 && grupo <= 23;
    const int pista = flecha ? grupo : grupo >= 42 && grupo <= 48 ? grupo + 7 : grupo - 2;
    const auto& piezas = movimiento && grupo != 24 ? PistaMapa(pista, cuadro_hud, grupo, flecha) : ReposoMapa(grupo);
    for (const auto& e : piezas) {
      if (e.textura != textura || !H(textura)) continue;
      // Vehiculo y flecha derecha al borde, flechas verticales al centro.
      dibujar_hud(e, grupo == 20 || grupo == 21 ? extra / 2 :
                     grupo == 22 || textura == kBulma[saga] ? extra : 0);
      return true;
    }
    return false;
  };
  // flechas azules en los bordes hacia donde se puede desplazar (t17: arriba x 4-60 y 28-59; derecha x 69-101 y 7-63)
  const float lat = 3.0f * u * (0.5f + 0.5f * std::sin(t * 5.0f)), al = 46 * u, an = 26 * u;
  auto directa = [&](int lado, int grupo) { return flechas_[lado] && !(flechas_ama && pieza(grupo, kFlechas)); };
  if (directa(0, 20)) pon(kFlechas, ImVec2(D.x * 0.5f - al * 0.5f, 6 * u - lat), ImVec2(D.x * 0.5f + al * 0.5f, 6 * u + an - lat), ImVec4(4, 28, 61, 60));
  if (directa(1, 21)) pon(kFlechas, ImVec2(D.x * 0.5f - al * 0.5f, D.y - 6 * u - an + lat), ImVec2(D.x * 0.5f + al * 0.5f, D.y - 6 * u + lat), ImVec4(4, 60, 61, 28));
  if (directa(2, 23)) pon(kFlechas, ImVec2(6 * u - lat, D.y * 0.5f - al * 0.5f), ImVec2(6 * u + an - lat, D.y * 0.5f + al * 0.5f), ImVec4(102, 7, 69, 64));
  if (directa(3, 22)) pon(kFlechas, ImVec2(D.x - 6 * u - an + lat, D.y * 0.5f - al * 0.5f), ImVec2(D.x - 6 * u + lat, D.y * 0.5f + al * 0.5f), ImVec4(69, 7, 102, 64));
  // EU 0x2FFD30 Sprite_DisplayHudSetByMode
  // arriba a la izquierda: el robot con la cinta (t00) y el nombre de la saga en letras rojas
  const ImVec2 r0(8 * u, 8 * u);
  // EU 0x2FF480 y 0x2FF7C0: primera pose de salida, antes de desplazar la cinta y el coche.
  constexpr int nombres[] = {58, 74, 86, 94, 102, 110};
  constexpr int vehiculos[] = {14, 70, 82, 90, 98, 106};
  if (!(bandera && pieza(10, kRobot))) pon(kRobot, r0, ImVec2(r0.x + 304 * u, r0.y + 88 * u));
  if (!(bandera && pieza(nombres[saga], kNombreSaga[saga]))) {
    const int k = kNombreSaga[std::clamp(q.saga, 0, 5)];
    const Imagen& nombre = in.road ? De(in.dm->road, 0) : H(k);   // Fighter's Road: su logo (333/0 t00)
    const float w = float(nombre.w) * 0.85f * u, h = float(nombre.h) * 0.85f * u, x = r0.x + 196 * u, y = r0.y + 42 * u;
    if (in.road) {
      const ImVec2 origen = lienzo ? gi.p0 : ImVec2(0, 0);
      Imagen2(dl, 4000, nombre, ImVec2(origen.x + x - w * 0.5f, origen.y + y - h * 0.5f),
              ImVec2(origen.x + x + w * 0.5f, origen.y + y + h * 0.5f));
    }
    else pon(k, ImVec2(x - w * 0.5f, y - h * 0.5f), ImVec2(x + w * 0.5f, y + h * 0.5f));
  }
  // (Gemini/OPUS iw_mision_1: el mapa de IW no muestra el indicador "L2 R2 Saga"; el cambio de saga sigue en LB/RB
  // pero sin el cartel encima del mapa. El resto del HUD es el del original: mapa 334/3, robot/globo, Bulma y Bolas.)
  // EU 0x2FF7C0 BulmaSprite_SagaTitleNames
  // abajo a la derecha: Bulma (la guia) asomada en su vehiculo
  float bw = 0;
  // EU 0x2FF480 DragonMissionBulmaSpriteVisible
  if (ver_bulma) {
    const Imagen& bu = H(kBulma[std::clamp(q.saga, 0, 5)]);
    const float bh = 0.40f * D.y;
    bw = float(bu.w) * bh / float(std::max(bu.h, 1));
    // El vehiculo sale deliberadamente del lienzo. Nunca debe invadir la franja lateral.
    if (guia_ama && !lienzo) dl->PushClipRect(gi.p0, gi.p1, true);
    if (!(guia_ama && pieza(vehiculos[saga], kBulma[saga])))
      pon(kBulma[saga], ImVec2(D.x - bw - 4 * u, D.y - bh * 0.94f), ImVec2(D.x - 4 * u, D.y + bh * 0.06f));
    if (guia_ama && !lienzo) dl->PopClipRect();
  }
  // abajo a la izquierda: barra con las 7 Bolas (t19, huecos cada 40 px desde x 32), CLEAR (t69) y hechas/total
  int total = 0, hechas = 0;
  for (const CasillaDM& x : cas) {
    if (x.saga != q.saga || x.tipo > 1) continue;
    ++total;
    const bool no = x.mision > 0 && x.mision < int(in.motivo.size()) && !in.motivo[size_t(x.mision)].empty();
    hechas += x.mision > 0 && x.mision <= in.hecho && !no;
  }
  // EU 0x2FFAB0 CloudSprites_SavedDragonballs_WaitDrawSpawnFunc
  // Bolas del mapa: la barra del original son los 7 bits de las Bolas guardadas (CloudSprites_SavedDragonballs, EU
  // 0x2FFAB0: bRam005c1d78, un sprite por bit). El bit lo enciende el resultado de cada combate con un OR aleatorio
  // (Minigame_StartButton_PauseMenu 0x289880 -> +0x16c |= tabla[RNG % 7]; Battle_ApplyResultRewards 0x28A020 copia
  // el byte a bRam005c1d78) y al cerrar la historia FUN_00133cd0(7) la deja en 0x7F. GanarIW() guarda esa mascara en
  // `iw_bolas` (una Bola nueva por mision ganada, las 7 al acabar la 96). La lectura va cacheada 0,25 s: leer el
  // progreso abre el fichero y esto se dibuja cada cuadro.
  static int bolas_mask = 0;
  static float t_bolas = -1.0e9f;
  if (t - t_bolas > 0.25f || (fijas && t < t_bolas)) {
    t_bolas = t;
    bolas_mask = in.road ? 0 : LeerProgreso("iw_bolas", 0) & 0x7F;
  }
  const float k = 0.9f * u;
  const ImVec2 b0(8 * u, D.y - 8 * u - 56 * k);
  const bool barra_ama = !in.road && fijas && pieza(27, kBarraBolas);
  if (!in.road) {   // Fighter's Road: sin barra de Bolas ni CLEAR
  if (!barra_ama) pon(kBarraBolas, b0, ImVec2(b0.x + 304 * k, b0.y + 56 * k));
  // Un sprite por bit encendido y con SU fotograma (el bit i = la Bola i+1 del atlas, 40 px cada una): si solo se
  // tienen la 1 y la 3, el original pinta esas dos, no las dos primeras.
  int bolas = 0;
  for (int i = 0; i < 7; ++i) {
    if (!((bolas_mask >> i) & 1)) continue;
    // EU 0x2FFAB0: los tres punteros avanzan aun con el bit apagado. 49+i entra,
    // 42+i empieza en reposo. Si falta la obra, mantener el hueco tambien en t20.
    if (barra_ama && pieza(42 + i, kBolas)) continue;
    const float cx = barra_ama ? (27 + 28*i)*sx : b0.x + (32 + 40 * float(fijas ? i : bolas)) * k;
    const float cy = barra_ama ? 422*sy : b0.y + 28 * k;
    if (barra_ama) {
      pon(kBolas, ImVec2(cx - 14*sx, cy - 14*sy), ImVec2(cx + 14*sx, cy + 14*sy), ImVec4(40.f*i, 0, 40.f*(i+1), 40));
      continue;
    }
    pon(kBolas, ImVec2(cx - 22 * k, cy - 20 * k), ImVec2(cx + 18 * k, cy + 20 * k),
        ImVec4(40.0f * float(i), 0, 40.0f * float(i) + 40, 40));
    ++bolas;
  }
  const float cx0 = b0.x + 304 * k + 6 * u, cy = b0.y + 28 * k;
  if (!(barra_ama && pieza(24, kClear))) pon(kClear, ImVec2(cx0, cy - 20 * k), ImVec2(cx0 + 88 * k, cy + 20 * k));
  char cuenta[16];
  FormatearTextoIW(cuenta, sizeof(cuenta), "%02d/%02d", hechas, total);
  const auto* contador = barra_ama ? &ReposoMapa(24) : nullptr;
  if (contador && contador->size() == 6 && (*contador)[0].textura == kClear && cuenta[2] == '/') {
    // Callback 0x328D60: cuatro digitos y el separador en sus propios rectangulos.
    for (int i = 0; i < 5; ++i) {
      auto e = (*contador)[i + 1];
      if (i != 2) {
        const int d = cuenta[i] - '0';
        e.uv[0] = 24.f * (d % 5); e.uv[1] = 24.f * (d / 5);
        e.uv[2] = e.uv[0] + 24; e.uv[3] = e.uv[1] + 24;
      }
      dibujar_hud(e);
    }
  } else Cifras(dl, false, cuenta, ImVec2(gi.p0.x + cx0 + 88 * k + 6 * u + 5 * 0.9f * 24 * k, gi.p0.y + cy), 24 * k, in, true);
  }
  // globo de la guia (334/3 t01) a lo ancho, encima de la barra, con la frase original de la casilla (334/6)
  const bool no_b3 = q.mision > 0 && q.mision < int(in.motivo.size()) && !in.motivo[size_t(q.mision)].empty();
  // 334/2 grupos 16..19: el mismo globo (1,290)-(425,410) durante toda la entrada.
  const float gx0 = guia_ama ? sx : 8 * u;
  const float gx1 = guia_ama ? 425*sx + extra : std::max(D.x * 0.5f, D.x - std::max(bw * 0.7f, 60 * u));
  const float gy1 = guia_ama ? 410*sy : b0.y - 4*u, gy0 = guia_ama ? 290*sy : gy1 - 104*u;
  // EU 0x2FF600 Story_SetupSagaTitleAndPop
  if (ver_globo) {
    // t01: el interior es uniforme. Ampliar solo el centro; el pico y las
    // esquinas conservan su tamano incluso si falla la lectura del #AMA.
    auto globo = [&](int id, const Imagen& im, ImVec4 uv) {
      auto tramo = [&](float x0, float x1, ImVec4 src) {
        Imagen2(dl, 7000 + id, im, ImVec2(gi.p0.x + x0, gi.p0.y + gy0),
                ImVec2(gi.p0.x + x1, gi.p0.y + gy1), src, IM_COL32(255, 255, 255, 160));
      };
      if (hd && guia_ama && id == kGloboMapa && im.w == 424 && im.h == 120) {
        tramo(gx0, gx0 + 32*sx, {0, 0, 32, 120});
        tramo(gx0 + 32*sx, gx1 - 64*sx, {32, 0, 360, 120});
        tramo(gx1 - 64*sx, gx1, {360, 0, 424, 120});
      } else tramo(gx0, gx1, uv);
    };
    // DS62: el globo es el objeto 16 del #AMA 334/2 (rect -424..0 x 0..120, textura 1). Lo muestrea ama::Pool
    // (mascara 4) y se pinta en la caja del HUD del port; si el #AMA no esta, queda la textura directa de 334/3.
    // 25/10 (medido en el video original, Aq0WlA3UZiU 46 s: dentro del globo RGB 200/209/206 sobre un mapa de
    // 108/140/130 justo encima = textura blanca con alfa ~0,6): el juego pinta t01 TRANSLUCIDO (se ve el mapa detras);
    // la textura es opaca, asi que el alfa va en el color del sprite (0x50/0x80 = 0,625).
    bool pintado = false;
    if (CargarAma() && g_ama_mapa.obra_ok) {
      if (g_ama_mapa.globo < 0 && g_ama_mapa.creado)
        g_ama_mapa.globo = CrearSpriteAma(g_ama_mapa.obra, g_ama_mapa.pool, 16, 4);
      std::vector<ama::Entrada> es;
      ama::Contexto ctx;
      g_ama_mapa.pool.Pases(0, 4, dt * 60.0f, ctx, es);
      for (const ama::Entrada& e : es) {
        if (e.SinTextura()) continue;
        const Imagen& im = De(in.dm->hud, e.textura);
        if (!im) continue;
        globo(int(e.textura), im, {e.uv[0], e.uv[1], e.uv[2], e.uv[3]});
        pintado = true;
      }
    }
    if (!pintado) globo(kGloboMapa, H(kGloboMapa), {});
    // EU 0x328F40 toma el texto de M+0x338, no de la casilla seleccionada por el port.
    const int fila_frase = frase_orig ? g_mo.out.globo_fila : q.fila;
    const Imagen& fr = De(in.road ? in.dm->frases_road : in.dm->frases, fila_frase);
    if (fr.w > 16) {
      ImVec2 p0, p1;
      if (guia_ama) {
        // 0x328F40 centra la textura entera. Excluir el pico y el coche a partir de x=386.
        Encajar(float(fr.w), float(fr.h), 193, 350, 386, 120, 1, p0, p1);
        p0 = ImVec2(gi.p0.x + extra/2 + p0.x*sx, gi.p0.y + p0.y*sy);
        p1 = ImVec2(gi.p0.x + extra/2 + p1.x*sx, gi.p0.y + p1.y*sy);
      } else Encajar(float(fr.w), float(fr.h), gi.p0.x + (gx0 + gx1) * 0.5f - 14 * u, gi.p0.y + (gy0 + gy1) * 0.5f, gx1 - gx0 - 90 * u, 80 * u,
                     1.4f * u, p0, p1);
      Imagen2(dl, 2000 + fila_frase, fr, p0, p1);
    }
  }
  // Los motivos de entrenamiento incluyen diagnosticos del adaptador.
  // Conservar los avisos localizados de personajes que faltan.
  std::string nota = aviso_;
  if (nota.empty() && no_b3 && (!orig || g_mo.sobre))
    nota = EntrenoDeConsulta(in, q.mision) ? T::T("Ver instrucciones", "View instructions")
                                          : in.motivo[size_t(q.mision)];
  if (!nota.empty()) S::MenuText(dl, ImVec2(gi.p0.x + (gx0 + gx1) * 0.5f, gi.p0.y + gy0 - 14 * u), 22 * u, nota.c_str(), false, true, gx1 - gx0);
  if (lienzo) dl->PopClipRect();
  constexpr uint16_t kY = 0x8000;   // Y: Fighter's Road (o de vuelta a Dragon Mission)
  if (pulsado & kY) {
    if (in.road) return kSalir;
    ActualizarInventarioIW();
    if (PoseeMarcaIW(kCapsulaRoadIW)) return kRoad;
    aviso_ = T::T("Fighter's Road bloqueado. Consigue su cápsula en la tienda de Babidi.",
                  "Fighter's Road locked. Get its capsule in Babidi's Shop.");
    REXLOG_INFO("dbz3 iw mapa: Fighter's Road bloqueado (0x4EA={:#x})", EstadoCapsulaIW(kCapsulaRoadIW));
    return kNada;
  }
  // Gemini/OPUS iw_mision_1: en el mapa de IW no hay acceso ni cartel de "Fighter's Road" (es un modo del menu
  // principal); la linea de ayuda del original solo lleva guia/elegir/salir. La tecla Y sigue disponible para no
  // cerrar el acceso al modo en el port, pero ya no se anuncia.
  const char* guia = REXCVAR_GET(dbz3_iw_mapa_menu_verificado) ? T::T("Guía", "Guide") : T::T("Guía", "Guide");
  if (barra_ama) {
    // El contador llega hasta x=388, no centrar la ayuda encima de CLEAR.
    // Como en la referencia de mapa libre, solo SELECT/Guia sobre el coche.
    auto ayuda = area;
    ayuda.p0.x += (388.f / 2) * sx;
    S::mode::Help(dl, ayuda, {{"BACK", guia}});
  } else {
    S::mode::Help(dl, area, {{"BACK", guia}, {"A", T::T("Elegir", "Select")},
                            {"B", in.road ? T::T("Volver", "Back") : T::T("Salir", "Quit")}});
  }
  fundir();
  if (pulsado & kB) return kSalir;
  // START del mapa libre: abre el menu de pausa/guardado (EU 0x365090 -> comandos 0xB/0xC de la cola).
  if (pulsado & kStart) {
    if (cambio_fase_ == 0) {
      // EU 0x3655C0 Story_MapSetupScreen: fundido y MenuPopUpSound(0,0,0x17,0) al abrir. El sonido es del banco
      // del IOP (AMSOUND.IRX), que no esta en el AFS de la copia: solo se registra (como los de _StartUnlock___Func).
      menu_mapa_ = 1;
      sel_mapa_ = 0;
      REXLOG_INFO("dbz3 iw mapa: menu START: Story_MapSetupScreen (EU 0x3655C0), sonido 0x17 del banco IOP [H]");
      if (REXCVAR_GET(dbz3_iw_mapa_menu_verificado))
        REXLOG_INFO("dbz3 iw mapa: menu START: guardado previo {} turno {}", LeerProgreso("iw_guardado", 0), LeerProgreso("iw_reg_turno", 0));
    }
    return kNada;
  }
  if (orig ? g_mo.conf : (pulsado & kA)) {
    g_mo.conf = false;
    if (q.tipo == 2) {   // esfera: GeneralMapScripts (EU 0x2FE270)
      // Original: marca 0xC0 en DragonMissionStoryModeBattlePointCapsules_Moderation (la esfera deja de salir),
      // memset del registro local («ExecuteScript_MMI2» en Ghidra; no es un guion), CopyRecordToEngineBuffer y
      // Transition_SetupWithParams(0x11, +0x1C, 9, 0). DS104: el destino 0x11/0x12 SI es la escena de cine
      // (LoadWaitEndDragonMissionSystemFunc -> Scene_GotoCutscenes -> DragonMissionSelectionLinkFunc ->
      // Movie_OpenContext(uRam0049cbec)), y el parametro es el +0x1C, que Movie_OpenContext usa directo como indice
      // de los 22 nombres (0x481960 + i*0x100): la marca reproduce el SFD de su indice. El port guarda la mascara de
      // 22 bits en `iw_esferas`, pero primero reproduce ese SFD (Historia) y marca la esfera al acabar.
      if (q.indice < 0 || q.indice >= 22) {
        aviso_ = T::T("Esfera sin índice de escena.", "Crystal ball without a scene index.");
      } else if (EsferaRecogidaIW(q.indice, t)) {
        aviso_ = T::T("Esfera ya recogida.", "Crystal ball already collected.");
      } else if (const int v = VideoEscenaIW(*in.dm, q.indice); v >= 0) {
        const std::filesystem::path ruta = v < int(in.dm->videos.size()) ? in.dm->videos[size_t(v)] : std::string();
        REXLOG_INFO("dbz3 iw mapa: esfera {:#x} (indice de escena {}): SFD {} ({}) antes de marcarla "
                    "(EU 0x2FE270 -> 0x11; Movie_OpenContext 0x3393B0; tabla de nombres 0x481960)",
                    q.clave, q.indice, v, ruta.filename().string());
        esfera_video_ = q.indice;
        Contar(v);
        return kNada;
      } else {
        MarcarEsferaIW(q.indice, t);
        ActualizarRegistro(in);
        aviso_ = T::T("Esfera de cristal recogida.", "Crystal ball collected.");
        REXLOG_INFO("dbz3 iw mapa: esfera {:#x} (indice {}) recogida: batalla 0xC0 en su capsula, registro guardado; "
                    "(EU 0x2FE270)", q.clave, q.indice);
      }
    } else if (q.tipo == 0) {   // minijuego: lo hace el frente P4 (RegistrarMinijuegoIW)
      if (dbz3::ingame::tutorial::MostrarMinijuego(q.clave)) return kNada;   // F3: la primera vez, sus controles
      ActualizarInventarioIW();
      mini_personaje_ = 0;
      for (size_t i = 0; i < 29; ++i) if (q.personajes[i] == 1) { mini_personaje_ = int(i); break; }
      // Adelantar la carga con los valores visibles; al confirmar se comprueban otra vez.
      dbz3::iwtrad::PonerSeleccion(uint32_t(q.clave), dificultad_, in.dm->ids_mini[size_t(mini_personaje_)]);
      dbz3::iwtrad::Precalentar();
      mini_opcion_ = 0; mini_campo_ = 0;
      g_mini_guia = false;
      mini_ficha_ = true; mini_ajustes_ = true;
      aviso_.clear();
      REXLOG_INFO("dbz3 iw seleccion: ficha minijuego {:#x}, personaje {} (EU 0x2FC330)",
                  q.clave, in.dm->ids_mini[size_t(mini_personaje_)]);
    } else if (q.mision > 0 && (orig || q.mision <= in.abiertas) && (!no_b3 || EntrenoDeConsulta(in, q.mision))) {
      // La visibilidad la decide Story_MapObjectVisibility. Un entrenamiento
      // sin equivalente en combate conserva su ficha e instrucciones.
      aviso_.clear();
      const bool inicio_entreno = (q.mision == 3 || q.mision == 7 || q.mision == 10) && !EntrenoDeConsulta(in, q.mision);
      menu_ = inicio_entreno ? 4 : 0;
      detalle_pagina_ = 0;
      return kElegir;
    } else if (q.mision > 0 && no_b3) {
      REXLOG_INFO("dbz3 misiones: iw: mision {} no jugable en B3: {}", q.mision, in.motivo[size_t(q.mision)]);
    }
  }
  return kNada;
}

// Escena de la historia: el mapa de fondo con bandas de cine y, abajo, la linea del subtitulo del video (imagen del
// juego, texto blanco con borde, como sale sobre el video). A pasa de linea; B la salta entera.
// Primero el video original con sus subtitulos (video_sfd.h, frente R7; los tiempos van en el SFD); si no se puede
// (ISO, falta el archivo), de respaldo los subtitulos sobre el mapa.
PantallaDM::Accion PantallaDM::Historia(ImDrawList* dl, const ImGuiIO& io, float t, uint16_t pulsado, const InfoDM& in) {
  // EU 0x2AFF40 DragonMissionTitleSystemFunc
  const std::vector<Imagen>* lineas =
      video_ < int(in.dm->subtitulos.size()) ? &in.dm->subtitulos[size_t(video_)] : nullptr;
  if (!probado_) {
    probado_ = true;
    const auto ruta = RutaVideoIW(*in.dm, video_);
    en_video_ = dbz3::video::ReproducirEscenaIW(video_, ruta, in.dm->raiz);
    REXLOG_INFO("dbz3 misiones: iw: video de la historia {} ({}): {}", video_, ruta.filename().string(),
                en_video_ ? "reproduciendo" : "sin video, subtitulos sobre el mapa");
    REXLOG_INFO("dbz3 misiones: iw: video {} subtitulos {} (tabla {})", video_,
                lineas ? int(lineas->size()) : 0, VideoIW(*in.dm, 1, video_, false));   // PAQ_MUNDO/3.A
  }
  // EU 0x338C10 Movie_DrawFrameAndSubtitle
  if (en_video_) {
    DibujarFondo(dl, io, t, in);
    if (dbz3::video::Activo()) {
      pausado_ = dbz3::video::Pausado();   // SELECT lo lleva el panel del SFD (video_sfd.cpp); la escena lo refleja
      return kNada;                        // el video va encima y lee A/START/SELECT
    }
    linea_ = lineas ? int(lineas->size()) : 0;  // acabado o saltado
    pulsado = 0;
    pausado_ = false;
  }
  // EU 0x18B138 s_E1122604_mwPlyPause: SELECT pausa/reanuda la escena (el original lo hace desde el reproductor;
  // el port no tiene tecla de pausa en el video, asi que se ata a SELECT, libre en esta pantalla).
  if (pulsado & kSelect) {
    pausado_ = !pausado_;
    PausaPeliculaIW(pausado_);
    REXLOG_INFO("dbz3 misiones: iw: mwPlyPause (EU 0x18B138): escena {} -> {}", video_, pausado_ ? "pausada" : "reanudada");   // PAQ_MUNDO/3.B
  }
  if (!pausado_ && (pulsado & (kA | kStart))) ++linea_;
  if (!lineas || (!pausado_ && ((pulsado & kB) || linea_ >= int(lineas->size())))) {
    REXLOG_INFO("dbz3 misiones: iw: escena de la historia (video {}) acabada en la linea {}", video_, linea_);
    const int visto = video_;
    video_ = -1;
    if (esfera_video_ >= 0) {   // DS104: la escena era la de una marca tipo 2: ahora se marca la esfera
      const int indice = esfera_video_;
      esfera_video_ = -1;
      if (indice >= 0 && indice < 22 && !EsferaRecogidaIW(indice, t)) {
        MarcarEsferaIW(indice, t);
        ActualizarRegistro(in);
        aviso_ = T::T("Esfera de cristal recogida.", "Crystal ball collected.");
        REXLOG_INFO("dbz3 iw mapa: esfera de indice {} marcada al acabar su SFD {} (batalla 0xC0; registro guardado)",
                    indice, visto);
      }
      return kNada;
    }
    if (mini_clave_ >= 0) {   // la escena era la de antes de un minijuego: ahora, el minijuego
      const int clave = mini_clave_;
      mini_clave_ = -1;
      REXLOG_INFO("dbz3 misiones: iw: video previo {} acabado: empieza el minijuego {:#x} (antes de READY)", visto, clave);
      dbz3::iwmini::Dificultad(mini_dificultad_lanzada_);
      if (!dbz3::iwmini::PersonajeDelMapa(clave, in.dm->ids_mini[size_t(std::clamp(mini_personaje_, 0, 28))])) {
        mini_final_ = -1;
        return kNada;
      }
      if (g_minijuego && g_minijuego(clave, mini_fila_)) return g_mini_clave = clave, kMinijuego;
      mini_final_ = -1;   // no empezo: no hay salida de la que pedir el video de despues
      aviso_ = MotivoMinijuegoIW(clave);
    }
    return kNada;
  }
  DibujarFondo(dl, io, t, in);
  const auto area = AreaMapa(io);
  const S::Imagen gi = REXCVAR_GET(dbz3_tablero_hd) || REXCVAR_GET(dbz3_iw_mapa_lienzo)
                           ? S::Imagen{{0, 0}, io.DisplaySize} : S::GuestImage(io);
  const ImVec2 D = gi.Size();
  const float banda = D.y * 0.13f;
  dl->AddRectFilled(gi.p0, gi.p1, IM_COL32(0, 0, 0, 110));
  dl->AddRectFilled(gi.p0, ImVec2(gi.p0.x + D.x, gi.p0.y + banda), IM_COL32(0, 0, 0, 255));
  dl->AddRectFilled(ImVec2(gi.p0.x, gi.p1.y - banda * 1.7f), gi.p1, IM_COL32(0, 0, 0, 255));
  const Imagen& l = (*lineas)[size_t(linea_)];
  ImVec2 p0, p1;   // a la escala de la PS2 (448 lineas), centrada en la banda de abajo
  Encajar(float(l.w), float(l.h), gi.p0.x + D.x * 0.5f, gi.p0.y + D.y - banda * 0.95f, D.x * 0.9f, banda * 1.3f, D.y / 448.0f, p0, p1);
  Imagen2(dl, 20000 + video_ * 256 + linea_, l, p0, p1);
  S::mode::Help(dl, area, {{"A", T::T("Siguiente", "Next")}, {"B", T::T("Saltar", "Skip")},
                                     {"SELECT", pausado_ ? T::T("Reanudar", "Resume") : T::T("Pausa", "Pause")}});
  return kNada;
}

PantallaDM::Accion PantallaDM::Ficha(ImDrawList* dl, const ImGuiIO& io, float t, uint16_t pulsado, const InfoDM& in) {
  // EU 0x2FCBC0 LoadWaitDragonMainMissionMenus: el menu de mision (Minigame_RAMMainMenu abre sus sprites; el estado
  // pasa a DragonMissionMainMenu_TitleScripts, que pinta la ficha). Aqui es esta pantalla: las cuatro entradas y
  // MISSION START.
  if (!in.dm) return kVolver;
  if (edit_abierto_) return PantallaCapsulas(dl, io, t, pulsado, in);   // Skill Edit (DS55)
  DibujarFondo(dl, io, t, in);
  dl->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, 215));
  const int n = Mision(in);
  if (n <= 0) return kVolver;
  const bool consulta = EntrenoDeConsulta(in, n);
  // EU 0x2FE888/0x2FE89C: cambiar de misión limpia las posiciones libres;
  // cerrar/reabrir el editor de la misma conserva el contexto, no un archivo.
  if (edit_mision_ != n) {
    edit_mision_ = n;
    const bool recuperar = edit_recuperar_ultima_ && edit_ultima_mision_ == n;
    edit_equipo_ = recuperar ? edit_ultimo_equipo_ : std::array<int, 8>{};
    edit_preparado_ = recuperar;
    edit_recuperar_ultima_ = false;
  }
  const CasillaDM& q = Cas(in)[size_t(sel_)];
  const auto lienzo = AreaMapa(io);
  const auto& ui = in.dm->ui;
  ImVec2 p0, p1;
  const MisionTablaIW* mt = in.tabla && n - 1 < int(in.tabla->size()) ? &(*in.tabla)[size_t(n - 1)] : nullptr;
  // Solo pruebas (tools/pruebas.py / iw_campana.py): DBZ3_TEST_IW_EQUIPO = "id,id,..." (8 huecos) hace de equipo
  // editado, como si saliera del Skill Edit (IW-F14: capsula de Zeni 767..771 en el equipo lanzado).
  if (const char* e = std::getenv("DBZ3_TEST_IW_EQUIPO"); e && *e && !edit_preparado_) {
    std::array<int, 8> q{};
    size_t k = 0;
    for (const char* s = e; *s && k < 8; ++k) {
      q[k] = std::atoi(s);
      s = std::strchr(s, ',');
      if (!s) break;
      ++s;
    }
    edit_equipo_ = q;
    edit_preparado_ = true;
    REXLOG_INFO("dbz3 iw capsulas: prueba: equipo {}", e);
  }
  // EU 0x2FC330: 334/0 grupos 3 y 7, y el 111 (entrenamientos) o 9
  // (combates). Sin la obra completa se conserva integra la ficha anterior.
  const int opciones = n <= 10 ? 111 : 9;
  const bool paneles = !in.road && REXCVAR_GET(dbz3_iw_ficha_paneles) &&
      !g_ficha_reposo[3].empty() && !g_ficha_reposo[7].empty() && !g_ficha_reposo[opciones].empty() &&
      De(ui, kMarco) && De(ui, kPanel) && De(ui, 2) && De(ui, 11);
  // Deja el borde inferior de los paneles por encima del pie estándar de 38 px.
  constexpr float escala_ficha = 0.94f;
  constexpr float margen_ficha = 600 * (1 - escala_ficha);
  const S::Area a = paneles
      ? S::Area{lienzo.At(margen_ficha, 0), lienzo.At(1200 - margen_ficha, 900 * escala_ficha),
                lienzo.s * escala_ficha}
      : lienzo;
  auto en = [&](ImVec2 x) { return a.At(x.x, x.y); };
  const bool unico = REXCVAR_GET(dbz3_iw_ficha_texto_unico);
  auto at = [&](float x, float y) { return a.At(2*x, 2*y); };
  // Titulo de la mision en la banda superior, como la ficha original ("Go after Raditz!"): es la primera textura de
  // DATA_USA 132 + n - 1 (la misma que ya usa DETAILS), centrada sobre el mapa. El original lo pinta siempre.
  if (in.textos && n - 1 < int(in.textos->misiones.size())) {
    const Imagen& ti = in.textos->misiones[size_t(n - 1)].titulo;
    if (ti) {
      const ImVec4 rt = Recorte(ti);
      if (paneles) {
        // 0x329310, centro en 0x47DE00: el callback centra la imagen completa, no sus pixeles opacos.
        Encajar(float(ti.w), float(ti.h), 600, 58, 1200, 100, 2.f, p0, p1);
        Imagen2(dl, 5000 + n, ti, en(p0), en(p1));
      } else {
        Encajar(rt.z - rt.x, rt.w - rt.y, 600, 38, 1000, 64, 3.0f, p0, p1);
        Imagen2(dl, 5000 + n, ti, en(p0), en(p1), rt);
      }
    }
  }
  // Menu de la mision de IW (334/1 t11, filas de 40 px: MISSION SETTINGS, CONTROLS, DETAILS, SKILL EDIT; luego
  // MISSION START t14). Arriba/abajo mueve el cursor; el panel de la izquierda ensena la entrada del cursor
  // (DETAILS tambien con el cursor en MISSION START).
  // EU 0x2FA200 LoadWaitDragonMissionExitMenuOptionEnd: el cursor (ctx+0x370) da la vuelta: arriba en la primera
  // entrada pasa a la ultima y abajo en la ultima a la primera, y cada movimiento suena (MenuPopUpSound(0,0,2,0)).
  // MISSION START es la fila ctx[0x35C] == iVar9, que vale 4 con las cuatro entradas de serie, 5 y 6 si la mision ya
  // esta hecha (los rotulos de esas dos filas extra no estan en el C: [H], no se dibujan).
  if (consulta) {
    menu_ = 2;  // DETAILS: ni ajustes de combate ni MISSION START
  } else if (paneles) {
    // Respetar el orden visual de t11, conservando los dos accesos del port
    // (CONTROLS y START) y el acceso al editor en los entrenamientos.
    constexpr int orden[] = {0, 3, 2, 1, 4};
    int fila = 0;
    while (fila < 4 && orden[fila] != menu_) ++fila;
    if (pulsado & kUp) fila = (fila + 4) % 5;
    if (pulsado & kDown) fila = (fila + 1) % 5;
    menu_ = orden[fila];
    if (pulsado & (kUp | kDown)) REXLOG_INFO("dbz3 iw ficha: paneles M{} cursor {}", n, menu_);
  } else {
    if (pulsado & kUp) menu_ = menu_ == 0 ? 4 : menu_ - 1;
    if (pulsado & kDown) menu_ = menu_ == 4 ? 0 : menu_ + 1;
  }
  SeleccionarDificultad(n, menu_ == 0 ? pulsado : 0);
  const int vista = menu_ == 4 ? 2 : menu_;
  if (detalle_mision_ != n || vista != 2) detalle_pagina_ = 0;
  detalle_mision_ = n;
  auto dificultad = [&](float x, float y) {   // DIFFICULTY (t13 fila 0) < Very Easy .. Very Hard (t16) >
    Imagen2(dl, 3000 + kDifCar, De(ui, kDifCar), a.At(x, y - 26), a.At(x + 208, y + 26), ImVec4(0, 0, 160, 40));
    Imagen2(dl, 3000 + kFlecha, De(ui, kFlecha), a.At(x + 218, y - 14), a.At(x + 246, y + 14));
    Imagen2(dl, 3000 + kDificultades, De(ui, kDificultades), a.At(x + 250, y - 21), a.At(x + 450, y + 21),
            ImVec4(0, 40.0f * float(dificultad_), 192, 40.0f * float(dificultad_ + 1)));
    Imagen2(dl, 3000 + kFlecha, De(ui, kFlecha), a.At(x + 455, y - 14), a.At(x + 483, y + 14), ImVec4(24, 0, 0, 24));
  };
  auto pintar = [&](const ama::Entrada& e, ImU32 color = IM_COL32_WHITE) {
    if (e.SinTextura()) return;
    ama::Quad quad;
    ama::DibujarEntrada(e, quad);
    Imagen2(dl, 3000 + e.textura, De(ui, e.textura), at(quad.xy[0][0], quad.xy[0][1]),
            at(quad.xy[2][0], quad.xy[2][1]), ImVec4(e.uv[0], e.uv[1], e.uv[2], e.uv[3]), color);
  };
  if (paneles) {
    // Los fondos rebasan la ficha; el recorte lateral corresponde al borde visible.
    const S::Imagen visible = REXCVAR_GET(dbz3_iw_mapa_lienzo)
                                 ? S::Imagen{{0, 0}, io.DisplaySize} : S::GuestImage(io);
    dl->PushClipRect({visible.p0.x, a.p0.y}, {visible.p1.x, a.p1.y}, true);
    for (int grupo : {3, 7, 10, 11}) {
      for (const auto& e : g_ficha_reposo[grupo]) {
        const int alfa = grupo == 11 ? 255 : int(255 * std::clamp(e.tinte[3], 0.f, 1.f));
        const ImU32 color = IM_COL32(255, 255, 255, alfa);
        if (grupo == 10 && e.textura == kSelloRegistro) {
          const Imagen& sello = De(ui, kSelloRegistro);
          if (sello) {
            // El AMA del registro recorta este sello ya en su rectangulo de textura.
            Encajar(float(sello.w), float(sello.h), 59, 374, 108, 108, 1.f, p0, p1);
            Imagen2(dl, 3000 + kSelloRegistro, sello, at(p0.x, p0.y), at(p1.x, p1.y), {}, color);
          }
        } else {
          pintar(e, color);
        }
      }
    }
    for (const auto& e : g_ficha_reposo[opciones]) {
      if (e.textura != 11) continue;
      if (int(e.uv[1] / 40) == menu_ && !g_ficha_reposo[69].empty()) {
        auto cursor = g_ficha_reposo[69].front();
        cursor.pos[1] += e.pos[1] - g_ficha_reposo[opciones].front().pos[1];
        pintar(cursor);
      }
      pintar(e);
    }
    for (auto e : g_ficha_reposo[71]) {
      e.uv[1] = 40.f*dificultad_; e.uv[3] = e.uv[1] + 40;
      pintar(e);
    }
    const int rango = std::clamp(LeerProgreso(ClaveRegistroIW("iw_rango_", n, dificultad_), 0), 0, 5) - 1;
    for (auto e : g_ficha_reposo[73]) {
      if (e.textura == kRangos) {
        e.uv[0] = 32.f * (rango < 0 ? 2 : rango % 3); e.uv[2] = e.uv[0] + 32;
        e.uv[1] = rango < 0 || rango >= 3 ? 40.f : 0.f; e.uv[3] = e.uv[1] + 40;
      }
      pintar(e);
    }
    if (menu_ == 0 && (pulsado & (kLeft | kRight)))
      REXLOG_INFO("dbz3 iw ficha: mision {}, dificultad {}, rango {}", n, dificultad_, rango + 1);
    const int sc = n < int(in.puntaje.size()) ? in.puntaje[size_t(n)] : 0;
    if (sc > 0) {
      Imagen2(dl, 3000 + kEtiquetas, De(ui, kEtiquetas), at(12, 327), at(164, 359), ImVec4(0, 96, 152, 128));
      Cifras(dl, true, std::to_string(sc), at(260, 343), 38 * a.s, in);
    }
    // Las entradas adicionales del port no deben tapar el objetivo de DETAILS.
    if (menu_ == 4) for (const auto& e : g_ficha_reposo[50]) if (e.textura == kMissionStart) {
      auto inicio = e;
      inicio.pos[1] += 400 - 242;  // bajo el texto, alineado con el separador del registro
      pintar(inicio);
    }
    if (menu_ == 1 || (menu_ == 3 && n <= 10)) {
      const float v = menu_*40.f;
      Imagen2(dl, 3011, De(ui, 11), at(340, 59), at(548, 99), ImVec4(0, v, 208, v + 40));
    }
  } else {
    dl->AddRectFilled(a.At(70, 100), a.At(570, 668), IM_COL32(6, 22, 40, 255));
    Imagen2(dl, 3000 + kPanel, De(ui, kPanel), a.At(70, 100), a.At(570, 668));
  }
  const float lin = S::mode::kHead * a.s;
  const float centro = paneles ? 888.f : 320.f;   // eje de 334/0 objeto 50
  // parrafo centrado en el panel (x 320): parte en lineas de `cols` letras por palabras
  auto parrafo = [&](const char* txt, float y, float tam, size_t cols) {
    std::string linea, palabra;
    auto sacar = [&] {
      if (linea.empty()) return;
      S::MenuText(dl, a.At(centro, y), tam, linea.c_str(), false, false, 440 * a.s);
      y += tam / a.s * 1.3f;
      linea.clear();
    };
    for (const char* c = txt;; ++c) {
      if (*c && *c != ' ') {
        palabra += *c;
        continue;
      }
      if (!linea.empty() && linea.size() + 1 + palabra.size() > cols) sacar();
      if (!palabra.empty()) linea += (linea.empty() ? "" : " ") + palabra;
      palabra.clear();
      if (!*c) break;
    }
    sacar();
  };
  if (vista == 2) {   // DETAILS: titulo y texto de la mision (DATA_USA 131 + n) y la condicion
    bool objetivo = false;
    if (in.textos && n - 1 < int(in.textos->misiones.size())) {
      const MisionIW& mi = in.textos->misiones[size_t(n - 1)];
      if (!unico && mi.titulo) {
        const ImVec4 rt = Recorte(mi.titulo);
        Encajar(rt.z - rt.x, rt.w - rt.y, centro, 160, 460, 64, 3.0f, p0, p1);
        Imagen2(dl, 5000 + n, mi.titulo, en(p0), en(p1), rt);
      }
      if (mi.texto && mi.texto.w > 1 && mi.texto.h > 1) {
        const auto* extra = REXCVAR_GET(dbz3_iw_ficha_paginas) && n <= 10 && mi.numero == n - 1
            ? &in.dm->detalles_extra[size_t(n - 1)] : nullptr;
        const int ultima = extra ? int(extra->size()) : 0;
        detalle_pagina_ = PaginaDetalle(detalle_pagina_, ultima, pulsado);
        const Imagen& hoja = detalle_pagina_ ? (*extra)[size_t(detalle_pagina_ - 1)] : mi.texto;
        const int clave = detalle_pagina_ ? 50000 + 16 * n + detalle_pagina_ : 6000 + n;
        Encajar(float(hoja.w), float(hoja.h), centro, 380, paneles ? 496.f : 440.f, 340, 2.0f, p0, p1);
        Imagen2(dl, clave, hoja, en(p0), en(p1));
        if (ultima) {
          // 2FBC10: ambos extremos tienen estado propio; no hay vuelta circular.
          if (paneles) {
            for (int grupo : {detalle_pagina_ ? 60 : 54, detalle_pagina_ < ultima ? 63 : 57})
              for (const auto& e : g_ficha_reposo[grupo]) pintar(e, IM_COL32(255,255,255,int(255*std::clamp(e.tinte[3],0.f,1.f))));
          }
          const auto cuenta = std::to_string(detalle_pagina_ + 1) + "/" + std::to_string(ultima + 1);
          S::MenuText(dl, a.At(centro, paneles ? 608.f : 640.f), lin * .75f, cuenta.c_str(), false, false, 150 * a.s);
          if (pulsado & (kLeft | kRight)) REXLOG_INFO("dbz3 iw ficha: M{} pagina {}", n, cuenta);
        }
        objetivo = true;
      }
    }
    // PasoIW asigna la regla de M1 por defecto a entrenamientos sin combate.
    if (consulta) {
      if (!objetivo) parrafo(T::T("Instrucciones no disponibles", "Instructions unavailable"), 380, lin * .75f, 34);
    } else if ((!unico || !objetivo) && !in.regla.empty()) parrafo(in.regla.c_str(), unico ? 380 : 572, lin * 0.75f, 34);
  } else if (vista == 0) {   // MISSION SETTINGS: DIFFICULTY y CHARACTER (t13 filas 0 y 1)
    const float x = centro - 234;
    dificultad(x, 220);
    Imagen2(dl, 3000 + kDifCar, De(ui, kDifCar), a.At(x, 314), a.At(x + 208, 366), ImVec4(0, 40, 160, 80));
    const int jug = mt ? IWaB3(mt->jugador) : -1;
    const float nombre_x = paneles ? x + 350.f : centro;
    if (jug >= 0) S::MenuText(dl, a.At(nombre_x, 420), lin, NombreDe(jug).c_str(), true, false, 440 * a.s);
    // RE 2026-10-25: la mision fija el personaje en +0x14; la lista de 0x1D IDs de DragonMissionMenusCharacterNames...
    // (TitleScripts EU 0x2FC330) es para los minijuegos, no se recorre para la ficha.
  } else if (vista == 1) {   // CONTROLS: los del modo (combate de B3) y lo que pide la mision
    const char* l[] = {T::T("Combate con los controles de Budokai 3.", "Battle with the Budokai 3 controls."),
                       T::T("START: pausa.", "START: pause."), in.regla.c_str()};
    float y = paneles ? 260 : 180;
    for (const char* s : l) {
      if (*s) parrafo(s, y, lin, 24);
      y += 130;
    }
  } else {   // SKILL EDIT: pantalla de capsulas (EU 0x2E3F40 SkillEditFunc1; DS55)
    parrafo(T::T("Pulsa A para abrir SKILL EDIT", "Press A to open SKILL EDIT"),
            280, lin, 24);
    if (!paneles) S::MenuText(dl, a.At(320, 520), S::mode::kHead * a.s, T::T("Pulsa A para abrir SKILL EDIT", "Press A to open SKILL EDIT"),
                true, false, 440 * a.s);
  }
  if (paneles) dl->PopClipRect();
  auto ficha_clasica = [&] {
  // DIFFICULTY en las vistas que no son MISSION SETTINGS: un poco mas arriba (700 en vez de 712) para dejar libre el
  // panel BEST SCORE de abajo a la izquierda, que en el original va justo debajo (su cabecera es la misma fila).
  if (vista != 0) dificultad(70, 700);
  // derecha: marco (t03) con la insignia del rival y su nombre
  dl->AddRectFilled(a.At(640, 108), a.At(1110, 412), IM_COL32(6, 22, 40, 235), 12 * a.s);
  Imagen2(dl, 3000 + kMarco, De(ui, kMarco), a.At(620, 90), a.At(1130, 430));
  const Imagen& ins = De(in.dm->iconos, q.icono);
  Encajar(float(ins.w), float(ins.h), 875, 240, 190, 190, 4.0f, p0, p1);
  Imagen2(dl, 1000 + q.icono, ins, en(p0), en(p1));
  if (mt) {
    const int rival = IWaB3(mt->rival);
    if (rival >= 0) S::MenuText(dl, a.At(875, 375), lin, NombreDe(rival).c_str(), true, false, 420 * a.s);
  }
  // Panel «Normal — BEST SCORE» de la ficha original (captura original_ficha_mision1.png de DS19): cabecera BEST SCORE
  // (334/1 t15) y debajo las filas SCORE (t17 fila 3) y RANK (t17 fila 1), con el guion de "sin marca" (t24 fila 1,
  // columna 2). RE 2026-10-25: DragonMissionMainMenu_TitleScripts (EU 0x2FC330) pinta la cabecera con los elementos 5/7
  // y 6 de la hoja 0xF (MiscellaneousGameProperties_Display_(1,5,7,0xF,0x20080) y (1,6,-1,0xF,0x40080)); las filas son
  // el mismo t17 del resultado. La historia de IW no guarda puntos: Battle_ComputeRankAndRecord (EU 0x28A5E0) escribe
  // solo el rango en el registro (+0x60) y el marcador +0x00 se queda a 0 (Story_DrawMapResultIcon 0x2FC970 pinta el
  // cartel vacio si vale 0), asi que SCORE sale siempre con el guion; RANK, con el mejor rango guardado (iw_rango_N).
  // [VERIFICAR] en pantalla: la caja va abajo a la izquierda, como en el original, no donde estaba la fila RANK suelta.
  dl->AddRectFilled(a.At(86, 726), a.At(556, 850), IM_COL32(6, 22, 40, 225), 12 * a.s);
  {
    const Imagen& bs = De(ui, kBestScore);
    if (bs) Imagen2(dl, 3000 + kBestScore, bs, a.At(110, 730), a.At(310, 770));
    else S::MenuText(dl, a.At(210, 750), lin * 0.8f, "BEST SCORE", true, false, 200 * a.s);
    // fila SCORE (t17 fila 3): BEST SCORE de la mision. Los digitos salen del registro por mision (bloque 0x5c1d8c);
    // 0 = guion de "sin marca" (t24, fila 1 columna 2), como la captura de DS19. El port guarda ese marcador en
    // `iw_mejor_N` (DS108).
    // EU 0x32A980 StoryMg_ScoreDigitSelect
    Imagen2(dl, 3000 + kEtiquetas, De(ui, kEtiquetas), a.At(110, 774), a.At(280, 806), ImVec4(0, 96, 152, 128));
    const int sc = n < int(in.puntaje.size()) ? in.puntaje[size_t(n)] : 0;
    if (sc > 0) Cifras(dl, true, std::to_string(sc), a.At(460, 790), 38 * a.s, in);
    else Imagen2(dl, 3000 + kRangos, De(ui, kRangos), a.At(470, 774), a.At(496, 806), ImVec4(64, 40, 96, 80));
    // fila RANK (t17 fila 1) con el mejor rango de la mision (t24; "-" sin superar)
    const int rg = std::clamp(LeerProgreso(ClaveRegistroIW("iw_rango_", n, dificultad_), 0), 0, 5) - 1;
    if (menu_ == 0 && (pulsado & (kLeft | kRight)))
      REXLOG_INFO("dbz3 iw ficha: mision {}, dificultad {}, rango {}", n, dificultad_, rg + 1);
    const int col = rg < 0 ? 2 : rg >= 3 ? rg - 3 : rg, fila = rg < 0 || rg >= 3 ? 1 : 0;
    Imagen2(dl, 3000 + kEtiquetas, De(ui, kEtiquetas), a.At(110, 810), a.At(280, 842), ImVec4(0, 32, 152, 64));
    Imagen2(dl, 3000 + kRangos, De(ui, kRangos), a.At(470, 810), a.At(496, 842),
            ImVec4(32.0f * float(col), 40.0f * float(fila), 32.0f * float(col + 1), 40.0f * float(fila + 1)));
  }
  for (int i = 0; i < 4; ++i) {   // t11: la elegida entera y con la flecha (t08); las otras, apagadas
    const float y = 530.0f + 48.0f * float(i);
    Imagen2(dl, 3000 + 11, De(ui, 11), a.At(680, y - 24), a.At(930, y + 24),
            ImVec4(0, 40.0f * float(i), 208, 40.0f * float(i + 1)), menu_ == i ? IM_COL32_WHITE : IM_COL32(255, 255, 255, 120));
    if (menu_ == i) Imagen2(dl, 3000 + kFlecha, De(ui, kFlecha), a.At(646, y - 14), a.At(674, y + 14), ImVec4(24, 0, 0, 24));
  }
  if (consulta) return;
  // MISSION START (t14), latiendo si es la elegida
  const float pulso = menu_ == 4 ? 0.8f + 0.2f * std::sin(t * 6.0f) : 0.8f;
  Imagen2(dl, 3000 + kMissionStart, De(ui, kMissionStart), a.At(875 - 185 * pulso, 760 - 44 * pulso),
          a.At(875 + 185 * pulso, 760 + 44 * pulso), ImVec4(0, 0, 0, 0),
          menu_ == 4 ? IM_COL32_WHITE : IM_COL32(255, 255, 255, 120));
  };
  if (!paneles) ficha_clasica();
  if (consulta) S::mode::Help(dl, lienzo, {{"B", T::T("Volver", "Back")}});
  else S::mode::Help(dl, lienzo, {{"A", menu_ == 4 ? T::T("Empezar", "Start") : T::T("Elegir", "Select")},
                                   {"B", T::T("Volver", "Back")}});
  std::string aviso = aviso_;
  if (aviso.empty() && mt && edit_preparado_ && g_habilidades_validas && !consulta) {
    const auto carga = ResolverEquipoIW(*mt, edit_equipo_);
    std::string huecos;
    for (size_t k = 0; k < carga.omitidas.size(); ++k) {
      if (!carga.omitidas[k]) continue;
      if (!huecos.empty()) huecos += ", ";
      huecos += std::to_string(k + 1);
    }
    if (!huecos.empty())
      aviso = T::T("Cápsulas sin efecto en los huecos ", "Capsules without effect in slots ") + huecos;
  }
  if (!aviso.empty()) S::MenuText(dl, lienzo.At(600, paneles ? 835 : 845),
                                 S::mode::kSmall * lienzo.s, aviso.c_str(), false, true, 1050 * lienzo.s);
  if (pulsado & kB) {
    detalle_pagina_ = 0;
    menu_ = 4;
    return kVolver;
  }
  if (consulta) return kNada;  // A y START tampoco pueden lanzar la regla de otro entrenamiento
  if ((pulsado & kStart) || ((pulsado & kA) && menu_ == 4)) {
    if (mt) {
      // M10 necesita también la Senzu de la cuarta ranura fija aunque se pulse START directamente.
      const std::array<int, 8> vacio{};
      PrepararEquipoIW(*mt, edit_preparado_ ? &edit_equipo_ : n == 10 ? &vacio : nullptr);
      edit_ultima_mision_ = n;
      edit_ultimo_equipo_ = edit_equipo_;
      for (size_t k = 0; k < 8; ++k)
        if (mt->habilidades[k] >= 0) edit_ultimo_equipo_[k] = IdActivacionIW(ActivacionFijaIW(mt->habilidades[k], k));
    }
    detalle_pagina_ = 0;
    menu_ = 4;
    // EU 0x20E860 LoadWaitEndDragonMissionSelectionBattleFunc -> EU 0x20E630 LoadWaitVsStageBattleFunc:
    // Audio_PickRandomVoiceVariant (EU 0x1FC660) elige la variante de voz al montar el combate de la mision; en
    // realidad esa variante indexa la lista de temas de batalla (EU 0x1FCE00) y la pista suena en ADX_CMN.
    if (mt) ElegirTemaBatallaIW(mt->jugador);
    return kEmpezar;
  }
  if ((pulsado & kA) && menu_ == 3) {   // SKILL EDIT: abre la pantalla de capsulas (EU 0x2B13B0/0x300CC0)
    AbrirCapsulas(in);
    return kNada;
  }
  if (pulsado & kA) menu_ = 4;   // A en una entrada: ya esta en el panel; vuelve a MISSION START
  return kNada;
}

void PantallaDM::SonidoResultado(const InfoDM& in, int evento) {
  constexpr std::array<int, 3> secuencias = {0x15, 0x0E, 0x0F};
  static std::filesystem::path ultima;
  static std::array<dbz3::iwiop::Voz, 3> sonidos;
  static std::array<bool, 3> del_disco{};
  static bool preparados = false;
  const auto ruta = in.dm ? in.dm->raiz : std::filesystem::path{};
  if (!preparados || ruta != ultima) {
    ultima = ruta;
    preparados = true;
    sonidos = {};
    AfsPs2 afs;
    if (!ruta.empty() && afs.Abrir(ruta, "DATA_CMN.AFS") && afs.Cuantas() > 1131) {
      const auto cuerpo = afs.Entrada(1129), indice = afs.Entrada(1130), sec = afs.Entrada(1131);
      for (size_t i = 0; i < sonidos.size(); ++i)
        sonidos[i] = dbz3::iwiop::LeerBanco(cuerpo, indice, sec, secuencias[i]);
    }
    for (size_t i = 0; i < sonidos.size(); ++i) {
      del_disco[i] = !sonidos[i].pcm.empty();
      if (del_disco[i]) continue;
      auto& voz = sonidos[i];
      voz.rutas = 3;
      constexpr int cuadros = 4320;
      constexpr std::array<float, 3> frecuencias = {520.0f, 740.0f, 440.0f};
      voz.pcm.reserve(cuadros * 2);
      for (int j = 0; j < cuadros; ++j) {
        const float k = float(j) / cuadros;
        const float nivel = std::min(k * 35.0f, 1.0f) * (1.0f-k) * (1.0f-k);
        const auto pulso = int16_t(4600.0f * nivel * std::sin(6.2831853f * frecuencias[i] * float(j) / 48000.0f));
        voz.pcm.push_back(pulso);
        voz.pcm.push_back(pulso);
      }
    }
  }
  if (res_sonido_) dbz3::iwsonido::Salida().Mezcla().Parar(res_sonido_);
  const auto& voz = sonidos[size_t(evento)];
  res_sonido_ = dbz3::iwiop::Oir(voz);
  REXLOG_INFO("dbz3 iw resultado combate: sonido {:#x} {} (muestra {}) voz {}",
              secuencias[size_t(evento)], del_disco[size_t(evento)] ? "disco" : "propio", voz.muestra, res_sonido_);
}

bool PantallaDM::Resultado(ImDrawList* dl, const ImGuiIO& io, float t, uint16_t pulsado, const InfoDM& in,
                          const ResultadoDM& r, bool vuelta_pendiente) {
  if (r.mision <= 0) {
    if (!in.dm) return true;   // DS153: resultado de un minijuego (0x7D0-0x7E1)
    // Si su modulo ya pinto su propia pantalla (iw_mini_disparo.cpp / iw_mini_botones.cpp), el original ensena UN solo
    // panel: el mapa no repite otro; solo consume el resultado y sigue (escena/video de despues, como siempre).
    if (iwmini::ClaveConPanelPropioIW(r.clave_mini)) {
      res_t0_ = -1;
      res_saltar_ = false;
      return true;
    }
    // Sin panel propio (MSNMW, NB007, NB012, vuelo): la pantalla de resultado de IW con las filas EXACTAS de su clave
    // (FilasResultadoIW). Es el mismo dibujo que usan los modulos (titulo F04.3, filas de 334/1, GREAT/GOOD/NORMAL de
    // 4/0, EARNED/TOTAL de 333/0), asi que no hay dos estilos ni filas de mas.
    DibujarFondo(dl, io, t, in);
    const auto a = S::GameArea(io);
    const ImVec2 p0 = a.At(280, 226), p1 = a.At(920, 674);   // lienzo 640x448 del original, centrado
    iwmini::Resultado x;
    x.clave = r.clave_mini;
    x.centesimas = r.centesimas >= 0 ? r.centesimas : r.segundos * 100;
    x.puntos = r.puntos;
    x.score = r.score;
    x.zeni = r.zeni;
    x.saldo = r.saldo;
    x.rango = r.rango;
    x.objetos = r.objetos;
    x.objetos_total = r.objetos_total;
    x.great = r.great, x.good = r.good, x.normal = r.normal;
    x.offence = r.offence, x.defence = r.defence;
    x.con_tiempo = r.con_tiempo;
    if (res_t0_ < 0) res_t0_ = t, res_saltar_ = false;
    const bool completo = iwmini::DibujarResultadoIW(dl, p0.x, p0.y, p1.x - p0.x, p1.y - p0.y, x, t - res_t0_,
                                                     res_saltar_);
    if (pulsado & (kA | kStart | kB)) {
      if (completo || res_saltar_) {   // A con el conteo acabado (o ya saltado) cierra; antes, salta el conteo
        res_t0_ = -1;
        res_saltar_ = false;
        CallarAdxPs2();
        return true;
      }
      res_saltar_ = true;
    }
    S::mode::Help(dl, a, {{"A", completo ? T::T("Al mapa", "To the map") : T::T("Saltar", "Skip")}});
    return false;
  }
  if (in.dm) DibujarFondo(dl, io, t, in, vuelta_pendiente);
  if (res_t0_ < 0) {
    res_t0_ = t;
    res_sonadas_ = 0;
    SonidoResultado(in, 0);
  }
  const int filas = int(std::count_if(r.notas.begin(), r.notas.end(), [](int nota) { return nota >= 0; }));
  constexpr float kEntrada = 0.30f, kSeparacion = 0.46f, kCuenta = 0.85f;
  const float inicio_premio = kEntrada + filas * kSeparacion;
  const float fin_premio = inicio_premio + kCuenta;
  float transcurrido = t - res_t0_;
  if (pulsado & (kA | kStart | kB)) {
    if (transcurrido >= fin_premio) {
      res_t0_ = -1;
      if (res_sonido_) dbz3::iwsonido::Salida().Mezcla().Parar(res_sonido_);
      res_sonido_ = 0;
      return true;
    }
    res_t0_ = t - fin_premio - 0.01f;
    transcurrido = fin_premio + 0.01f;
  }
  const int fase = transcurrido >= fin_premio ? 2 : transcurrido >= inicio_premio ? 1 : 0;
  if (fase != res_sonadas_) {
    res_sonadas_ = fase;
    SonidoResultado(in, fase);
  }
  DibujarResultadoCombate(dl, io, in, r, transcurrido, inicio_premio, kCuenta, fase == 2);
  return false;
}

void PantallaDM::DibujarResultadoCombate(ImDrawList* dl, const ImGuiIO& io, const InfoDM& in,
                                         const ResultadoDM& r, float transcurrido, float inicio_premio,
                                         float duracion_premio, bool completo) {
  const auto a = AreaMapa(io);
  constexpr float kEntrada = 0.30f, kSeparacion = 0.46f;
  const std::string_view idioma = T::LangCode();
  auto l = [idioma](const char* es, const char* en, const char* fr, const char* de,
                    const char* it, const char* pt, const char* ja) {
    return idioma == "es" ? es : idioma == "fr" ? fr : idioma == "de" ? de :
           idioma == "it" ? it : idioma == "pt" ? pt : idioma == "ja" ? ja : en;
  };
  auto texto = [&](float x, float y, float tam, const char* valor, bool dorado, float ancho) {
    S::MenuText(dl, a.At(x, y), tam * a.s, valor, dorado, false, ancho * a.s);
  };
  dl->AddRectFilled(ImVec2(), io.DisplaySize, IM_COL32(0, 0, 0, 192));
  S::Frame(dl, a.At(200, 125), a.At(1000, 758), a.s);
  texto(495, 179, 47, l("Misión superada", "Mission cleared", "Mission réussie", "Mission geschafft",
                        "Missione completata", "Missão concluída", "ミッションクリア"), true, 490);
  texto(869, 156, 23, l("Rango", "Rank", "Rang", "Rang", "Grado", "Classe", "ランク"), false, 135);
  constexpr const char* rangos[] = {"C", "B", "A", "S", "Z"};
  const int rango = r.rango >= 0 ? std::min(r.rango, 4) : Rango(r.score >= 0 ? r.score : r.puntos);
  texto(869, 208, 72, rangos[rango], true, 120);
  if (r.nuevo_record)
    texto(869, 251, 20, l("Nuevo récord", "New record", "Nouveau record", "Neuer Rekord",
                          "Nuovo record", "Novo recorde", "新記録"), true, 181);
  if (in.textos && r.mision > 0 && r.mision - 1 < int(in.textos->misiones.size())) {
    const Imagen& titulo = in.textos->misiones[size_t(r.mision - 1)].titulo;
    if (titulo) {
      const ImVec4 recorte = Recorte(titulo);
      ImVec2 p0, p1;
      Encajar(recorte.z - recorte.x, recorte.w - recorte.y, 495, 241, 485, 44, 3.0f, p0, p1);
      Imagen2(dl, 5000 + r.mision, titulo, a.At(p0.x,p0.y), a.At(p1.x,p1.y), recorte);
    }
  }
  const char* tiempo = l("Tiempo", "Time", "Temps", "Zeit", "Tempo", "Tempo", "タイム");
  char tiempo_fila[64];
  const int segundos = std::max(0, r.segundos);
  if (r.con_tiempo)
    FormatearTextoIW(tiempo_fila, sizeof(tiempo_fila), "%s  %d:%02d", tiempo, segundos / 60, segundos % 60);
  else
    FormatearTextoIW(tiempo_fila, sizeof(tiempo_fila), "%s", tiempo);
  const char* etiquetas[] = {
    l("Vida", "Health", "Vie", "Leben", "Salute", "Vida", "体力"),
    r.tipo_notas == 2 ? l("Daño infligido", "Damage dealt", "Dégâts infligés", "Verursachter Schaden",
                           "Danni inflitti", "Dano causado", "与えたダメージ")
        : r.tipo_notas == 3 ? l("Vida del rival", "Opponent's health", "Vie de l’adversaire", "Leben des Gegners",
                                 "Salute dell’avversario", "Vida do adversário", "相手の体力")
        : tiempo_fila,
    l("Técnica", "Technique", "Technique", "Technik", "Tecnica", "Técnica", "テクニック"),
  };
  auto estrella = [&](float x, float y, float radio, ImU32 color) {
    const ImVec2 centro = a.At(x,y);
    std::array<ImVec2, 10> puntas;
    for (int i = 0; i < int(puntas.size()); ++i) {
      const float angulo = -1.5707963f + i * 0.6283185f;
      const float r = radio * (i % 2 ? 0.44f : 1.0f) * a.s;
      puntas[size_t(i)] = ImVec2(centro.x + r * std::cos(angulo), centro.y + r * std::sin(angulo));
    }
    for (size_t i = 0; i < puntas.size(); ++i)
      dl->AddTriangleFilled(centro, puntas[i], puntas[(i+1) % puntas.size()], color);
  };
  int fila = 0;
  for (size_t i = 0; i < r.notas.size(); ++i) {
    if (r.notas[i] < 0) continue;
    const float y = 316.0f + 70.0f * fila;
    const float edad = transcurrido - kEntrada - kSeparacion * fila++;
    dl->AddRectFilled(a.At(236, y-28), a.At(962, y+28), IM_COL32(41, 79, 104, 140), 9 * a.s);
    texto(435, y, 28, etiquetas[i], false, 363);
    const int visibles = std::clamp(int(1.0f + edad * 19.0f), 0, std::min(7, r.notas[i]));
    for (int j = 0; j < 7; ++j)
      estrella(675.0f + 40.0f*j, y, 15, j < visibles ? IM_COL32(255,215,95,255) : IM_COL32(75,111,135,255));
  }
  const float fraccion = std::clamp((transcurrido - inicio_premio) / duracion_premio, 0.0f, 1.0f);
  dl->AddLine(a.At(235, 594), a.At(965, 594), IM_COL32(109, 176, 200, 195), a.s);
  const auto zeni = [idioma](int cantidad) {
    std::string cifra = std::to_string(cantidad);
    if (cifra.size() > 3) {
      const std::string_view separador = idioma == "en" || idioma == "ja" ? "," :
                                         idioma == "fr" ? " " : ".";
      for (size_t i = cifra.size(); i > 3; ) {
        i -= 3;
        cifra.insert(i, separador);
      }
    }
    return cifra + (idioma == "ja" ? " ゼニー" : " ZENI");
  };
  const int contado = int(std::max(0, r.zeni) * fraccion);
  const bool tiene_saldo = r.saldo >= 0;
  const float x_premio = tiene_saldo ? 421.0f : 600.0f;
  texto(x_premio, 628, 25, l("Premio de la misión", "Mission reward", "Récompense de mission",
                            "Missionsbelohnung", "Premio missione", "Prêmio da missão",
                            "ミッション報酬"), false, 310);
  const std::string premio = (contado > 0 ? "+" : "") + zeni(contado);
  texto(x_premio, 677, 45, premio.c_str(), true, 310);
  if (tiene_saldo) {
    dl->AddLine(a.At(600, 615), a.At(600, 721), IM_COL32(109, 176, 200, 125), a.s);
    texto(779, 628, 25, l("Saldo total", "Total balance", "Solde total", "Gesamtguthaben",
                          "Saldo totale", "Saldo total", "合計残高"), false, 310);
    const int anterior = std::max(0, r.saldo - r.zeni);
    const std::string total = zeni(anterior + int((r.saldo - anterior) * fraccion));
    texto(779, 677, 45, total.c_str(), false, 310);
    if (anterior > 0) {
      const char* rotulo = l("Saldo anterior", "Previous balance", "Solde précédent", "Vorheriges Guthaben",
                             "Saldo precedente", "Saldo anterior", "前の残高");
      const std::string previo = std::string(rotulo) + "  " + zeni(anterior);
      texto(779, 722, 19, previo.c_str(), false, 310);
    }
  }
  S::mode::Help(dl, a, {{"A", completo ? l("Continuar", "Continue", "Continuer", "Weiter",
                                            "Continua", "Continuar", "続ける")
                                       : l("Saltar", "Skip", "Passer", "Überspringen",
                                            "Salta", "Pular", "スキップ")}});
}

std::optional<std::vector<int>> TomarEquipoIW() {
  std::lock_guard<std::mutex> lock(g_equipo_combate_mu);
  if (!g_equipo_combate.armado) return std::nullopt;
  std::vector<int> caps(g_equipo_combate.capsulas.begin(),
                        g_equipo_combate.capsulas.begin() + g_equipo_combate.cantidad);
  g_equipo_combate = {};
  return caps;
}

}  // namespace dbz3::pasarela
