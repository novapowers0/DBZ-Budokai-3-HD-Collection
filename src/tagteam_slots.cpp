// dbz3 - Tag Team: miembros elegidos en la rueda del juego por cada lado (modo TAG TEAM,
// ingame/tagteam_panel.cpp). Son los personajes del juego tal cual: al empezar el combate el
// lado entra con su primer miembro (su ID en la seleccion) y el relevo (tagteam.cpp) cambia el
// luchador por el siguiente miembro de verdad.
#include <rex/logging.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <map>
#include <mutex>
#include <cstring>
#include <cstdlib>
#include <vector>

#include "generated/dbz3_init.h"
#include "eu_map.h"
#include "modos.h"
#include "roster_ext.h"
#include "form_selection_state.h"
#include <cstring>
#include "tagteam.h"
#include "tagteam_du.h"
#include "whatif.h"
#include "heroe_api.h"
#include "ingame/tagteam_panel.h"
#include "net/netplay.h"

namespace dbz3::campaigns {
int PlayerStartForm();
int RivalSuit();
void VestirHistoria(uint8_t* base, uint32_t sel);
int CompaneroHistoria(uint8_t* base, bool combate, int cual = 0, int* traje = nullptr);
}

namespace dbz3::tag {
namespace {
std::mutex g_mu;
std::array<std::vector<int>, 2> g_dyn;   // miembros por lado (vacio = sin equipo)
std::vector<int> g_mine_stable;
std::vector<int> g_mine;                 // ultimo equipo de 1P (el que se lleva al online)
std::array<std::map<int, std::array<uint16_t, 8>>, 2> g_caps;   // por lado: ID -> capsulas Custom
}  // namespace

void SetMemberCapsules(int side, int id, const uint16_t* caps) {
  if (side < 0 || side > 1) return;
  std::lock_guard<std::mutex> lock(g_mu);
  if (!caps) {
    g_caps[size_t(side)].erase(id);
    return;
  }
  auto& c = g_caps[size_t(side)][id];
  std::copy(caps, caps + 8, c.begin());
}

// TAG_F3_RECIPE_V1
// Copia coherente del mismo proveedor de PutCapsules; ninguna escritura guest.
bool ReadMemberCapsules(uint8_t* base, int side, int id, std::array<uint16_t, 8>& c) {
  if (id < 0 || id >= dbz3::forms::kIds || side < 0 || side > 1) return false;
  bool custom = false;
  if (dbz3::net::Session::Get().link() == dbz3::net::Link::kIdle) {
    std::lock_guard<std::mutex> lock(g_mu);
    const auto it = g_caps[size_t(side)].find(id);
    if (it != g_caps[size_t(side)].end()) { c = it->second; custom = true; }
  } else {   // online: la lista Custom que cada lado acordo al conectar (igual en los dos PC)
    custom = dbz3::net::Session::Get().AgreedCaps(side, id, c);
    REXLOG_INFO("dbz3 online: capsulas (relevo) lado {} id {}: {} {} {} {} {}", side + 1, id, custom ? "Custom" : "Normal", c[0], c[1], c[2], c[3]);
  }
  if (!custom) {
    const uint32_t address = dbz3::GA(0x8234ABB8u) + 96u * uint32_t(id) + 80u;
    if (!dbz3::roster::FormSelectionRange(address, 16, false)) return false;
    for (uint32_t i = 0; i < 8; ++i) c[i] = REX_LOAD_U16(address + 2*i);
  }
  if (c[0] > 7) return false;
  const uint32_t count = dbz3::roster::CapsuleCount();
  if (!count || count > dbz3::roster::CatalogueLimit()) return false;
  for (uint32_t i = 1; i <= c[0]; ++i) if (c[i] >= count) return false;
  return true;
}

std::array<uint16_t, 8> OwnCustomCapsules(int id);
void PutCapsules(uint8_t* base, uint32_t rec, int side, int id) {
  std::array<uint16_t, 8> c{};
  bool custom = false;
  if (dbz3::net::Session::Get().link() == dbz3::net::Link::kIdle && side >= 0 && side < 2) {
    std::lock_guard<std::mutex> lock(g_mu);
    const auto it = g_caps[size_t(side)].find(id);
    if (it != g_caps[size_t(side)].end()) {
      c = it->second;
      custom = true;
    } else if (side == 0 && std::getenv("DBZ3_TEST_CAPS_ONLINE")) {   // PRUEBA: las de un miembro sin pasar por la rueda
      c = OwnCustomCapsules(id);
      custom = c[0] > 0;
    }
  } else if (side >= 0 && side < 2) {   // online: la lista Custom acordada de ese lado y miembro
    custom = dbz3::net::Session::Get().AgreedCaps(side, id, c);
    REXLOG_INFO("dbz3 online: capsulas (inicio) lado {} id {}: {} lista [{} {} {} {}]", side + 1, id, custom ? "Custom" : "Normal", c[0], c[1], c[2], c[3]);
  }
  if (custom && dbz3::net::Session::Get().link() == dbz3::net::Link::kIdle &&
      !du::CapsValidas(c, dbz3::roster::CapsuleCount())) custom = false;
  if (!custom) {   // las suyas por defecto (char96 +80: n y 7 IDs)
    const uint32_t c96 = dbz3::GA(0x8234ABB8) + 96 * uint32_t(id);
    for (uint32_t k = 0; k < 8; ++k) c[k] = REX_LOAD_U16(c96 + 80 + 2 * k);
  }
  for (uint32_t k = 0; k < 8; ++k) REX_STORE_U16(rec + 52 + 2 * k, c[k]);
}

static void RememberTeam(const std::vector<int>& members) {  // g_mu
  g_mine = members.size() >= 2 ? members : std::vector<int>{};
  g_mine_stable = g_mine;
  for (auto& id : g_mine_stable) id = dbz3::roster::OnlineWireId(id);
}
void SetDynamicTeam(int side, const std::vector<int>& members, bool remember) {
  if (side < 0 || side > 1) return;
  std::lock_guard<std::mutex> lock(g_mu);
  g_dyn[size_t(side)] = members;
  if (remember && side == 0 && members.size() >= 2) RememberTeam(members);
}

std::vector<int> MyLastTeam(bool stable) {
  std::lock_guard<std::mutex> lock(g_mu);
  // pruebas del online (DBZ3_NET_TEAM="0,11"): el equipo que este PC lleva a la partida online si no
  // eligio uno; solo lo lee el arranque online, no la demo ni los combates normales
  if (g_mine.empty()) {
    if (const char* env = std::getenv("DBZ3_NET_TEAM")) {
      std::vector<int> team;
      for (const char* p = env; *p;) {
        team.push_back(std::atoi(p));
        while (*p && *p != ',') ++p;
        if (*p) ++p;
      }
      return team;
    }
  }
  return stable ? g_mine_stable : g_mine;
}

std::array<uint16_t, 8> OwnCustomCapsules(int id) {
  std::array<uint16_t, 8> out{};
  if (id < 0) return out;
  uint16_t ids[7];
  std::fill(ids, ids + 7, uint16_t(0xFFFF));
  if (id < 38) {   // lista Custom guardada en la partida (casilla del select = ID), como hub.cpp
    if (!dbz3::roster::SaveCustomList(uint32_t(id), ids)) return out;
  } else {   // celda nueva: mods/capsulas_custom.txt (sin lista propia devuelve la Normal)
    dbz3::roster::GetCustomList(uint32_t(id), ids);
  }
  if (const char* te = std::getenv("DBZ3_TEST_CAPS_ONLINE")) {   // PRUEBAS (solo pruebas.py): "id:c1,c2;id:c1,c2" en vez de la partida
    for (const char* q = te; *q;) {
      const int tid = std::atoi(q);
      const char* col = std::strchr(q, ':');
      const char* semi = std::strchr(q, ';');
      if (col && (!semi || col < semi) && tid == id) {
        std::fill(ids, ids + 7, uint16_t(0xFFFF));
        int k = 0;
        for (const char* d = col + 1; *d && *d != ';' && k < 7;) {
          ids[k++] = uint16_t(std::atoi(d));
          while (*d && *d != ',' && *d != ';') ++d;
          if (*d == ',') ++d;
        }
        break;
      }
      if (!semi) break;
      q = semi + 1;
    }
  }
  const uint32_t count = dbz3::roster::CapsuleCount();
  uint16_t n = 0;
  for (uint32_t i = 0; i < 7; ++i) {
    if (ids[i] == 0xFFFF || ids[i] == 0) continue;
    if (ids[i] >= count) return {};   // valor invalido: la Normal
    out[1 + n++] = ids[i];
  }
  out[0] = n;
  return out;
}

void SetMyOnlineTeam(const std::vector<int>& members) {
  std::lock_guard<std::mutex> lock(g_mu);
  RememberTeam(members);
}

void ClearDynamicTeams() {
  dbz3::forms::ClearMembers();
  std::lock_guard<std::mutex> lock(g_mu);
  for (auto& d : g_dyn) d.clear();
  for (auto& c : g_caps) c.clear();
}

std::vector<int> DynamicTeam(int side) {
  std::lock_guard<std::mutex> lock(g_mu);
  return side == 0 || side == 1 ? g_dyn[size_t(side)] : std::vector<int>{};
}

// DU conserva los registros de la historia: el del CaC ya lleva sus capsulas.
// El aliado usa su lista Normal de char96, incluso si hay Custom de VS para ese ID.
// `heroe`: el aliado de su ruta; si no, el companero de una historia oficial o de mod.
static du::Plan EquipoDu(uint8_t* base, uint32_t sel, std::array<int, 2> ids, bool heroe,
                         std::array<int, 2> trajes = {}) {
  du::Plan p;
  p.personal = true;
  p.heroe = REX_LOAD_U16(sel + 32);
  p.rival = REX_LOAD_U16(sel + 112);
  if (ids[0] < 0) return p;
  auto solo = [&](const char* motivo, int id) {
    REXLOG_WARN("dbz3 tag DU: aliado {} descartado por {}", id, motivo);
    return p;
  };
  if (heroe && p.heroe != dbz3::heroe::IdPropio()) return solo("identidad", ids[0]);
  // sub_8215B760 deja aqui la condicion del combate (media vida, sin ki, aguantar...); 0 = normal
  if (!heroe && REX_LOAD_U16(sel + 360)) return solo("condicion del combate", ids[0]);
  p.traje = REX_LOAD_U16(sel + 34);
  const auto titular = dbz3::roster::ReadForms(p.heroe, p.traje);
  if (!du::Compatible(titular) ||
      REX_LOAD_U16(sel + 36) >= 6 || REX_LOAD_U16(sel + 38) >= 6) return solo("formas o modelo", ids[0]);
  // El relevo nativo cambia la ranura de tecnicas A, nunca la B; la B (sub_821280A8, tabla 0x823333A4) va por numero de
  // variante y no por personaje: no hay nada que comparar entre titular y aliado.
  for (uint32_t i = 0; i < 8; ++i) p.caps[0][i] = REX_LOAD_U16(sel + 68 + 2*i);
  const auto n = dbz3::roster::CapsuleCount();
  if (n > dbz3::roster::CatalogueLimit() || !du::CapsValidas(p.caps[0], n)) return solo("capsulas", ids[0]);
  for (size_t j = 0; j < ids.size(); ++j) {   // cada uno por su cuenta: si uno no vale, el otro sigue
    const int id = ids[j];
    if (id < 0) continue;
    if (!p.ParValido(id)) { solo("identidad", id); continue; }
    int traje = trajes[j];
    if (traje && !dbz3::roster::ReadForms(id, traje).forms[0].model_valid) {
      REXLOG_WARN("dbz3 tag DU: el aliado {} no tiene el traje {}: va con el normal", id, traje);
      traje = 0;
    }
    const auto reserva = dbz3::roster::ReadForms(id, traje);
    if (!du::Compatible(reserva)) { solo("formas o modelo", id); continue; }
    if (reserva.capsules.size() > 7) { solo("lista Normal", id); continue; }
    du::Caps caps{};
    caps[0] = uint16_t(reserva.capsules.size());
    std::copy(reserva.capsules.begin(), reserva.capsules.end(), caps.begin() + 1);
    if (!du::CapsValidas(caps, n)) { solo("capsulas", id); continue; }
    if (!p.Anadir(id, caps, traje)) solo("repetido", id);
  }
  return p;
}

std::atomic<bool> g_suits{false};
bool SuitsPerMember() { return g_suits.load(); }

// Inicio del combate (sub_820FE668, r3 = seleccion; ID del jugador k en +32 + 80k): cada lado
// con equipo empieza con su primer miembro.
void BeforeBattleSetup(uint8_t* base, uint32_t sel, int casilla_heroe, bool historia) {
  g_suits = false;
  if (!sel || uint64_t(sel) + 176 > 0x100000000ull ||
      !dbz3::roster::FormSelectionRange(sel, 176, true)) {
    du::Preparar({.personal = casilla_heroe >= 0});
    return;
  }
  if (historia && casilla_heroe < 0) dbz3::campaigns::VestirHistoria(base, sel);
  // historias de mod: tu personaje empieza transformado (forma minima y maxima de la seleccion,
  // rec+20/+22: el juego solo carga esa forma y empieza en ella)
  const int forma = historia ? dbz3::campaigns::PlayerStartForm() : -1;
  if (const int f = forma; f > 0) {
    REX_STORE_U16(sel + 16 + 20, uint16_t(f));
    REX_STORE_U16(sel + 16 + 22, uint16_t(f));
    REXLOG_INFO("dbz3 campanas: tu personaje empieza en la forma {}", f);
  }
  const auto pide = historia ? dbz3::whatif::EnCombate() : dbz3::whatif::Combate{};
  if (pide.tope >= 0) {
    REXLOG_INFO("dbz3 whatif: formas {} a {}, con tope {}", REX_LOAD_U16(sel + 36), REX_LOAD_U16(sel + 38), pide.tope);
    REX_STORE_U16(sel + 36, uint16_t(std::min<int>(REX_LOAD_U16(sel + 36), pide.tope)));
    REX_STORE_U16(sel + 38, uint16_t(pide.tope));
  }
  if (const int suit = historia ? dbz3::campaigns::RivalSuit() : -1; suit >= 0) {   // rec+18 = traje (0 el normal)
    REX_STORE_U16(sel + 16 + 80 + 18, uint16_t(suit));
    REXLOG_INFO("dbz3 campanas: el rival lleva el traje {}", suit);
  }
  if (casilla_heroe >= 0) {
    const auto plan = EquipoDu(base, sel, {dbz3::heroe::AcompananteDu(casilla_heroe),
                                           dbz3::heroe::AcompananteDu(casilla_heroe, 1)}, true);
    du::Preparar(plan);
    REXLOG_INFO("dbz3 tag DU: casilla {} titular {} aliado {} rival {}", casilla_heroe,
                plan.heroe, plan.aliado, plan.rival);
    if (plan.aliado2 >= 0) REXLOG_INFO("dbz3 tag DU: segundo aliado {}", plan.aliado2);
    return;  // ni recordar ni borrar VS, tampoco importar formas, trajes o equipos de prueba
  }
  // Companero de la historia: solo prepara al aliado; formas, trajes y capsulas del titular siguen como sin el.
  du::Plan plan;
  if (const int id = historia && (forma <= 0 || pide.tag) ? dbz3::campaigns::CompaneroHistoria(base, true) : -1; id >= 0) {
    std::array<int, 2> trajes{};
    dbz3::campaigns::CompaneroHistoria(base, true, 0, &trajes[0]);
    const int id2 = dbz3::campaigns::CompaneroHistoria(base, true, 1, &trajes[1]);
    plan = EquipoDu(base, sel, {id, id2}, false, trajes);
    REXLOG_INFO("dbz3 historia companero: titular {} aliado {} traje {} rival {}", plan.heroe, plan.aliado, plan.trajes[0], plan.rival);
    if (plan.aliado2 >= 0) REXLOG_INFO("dbz3 historia companero: segundo aliado {} traje {}", plan.aliado2, plan.trajes[1]);
    if (plan.aliado < 0) plan = {};
  }
  du::Preparar(plan);
  // equipos solo en el modo Tag Team o en una partida online: si quedo alguno de antes (online
  // cerrado a medias, salida por otro camino) no se cuela en Practica ni en un combate normal
  // (la Mision 100 de rpg.cpp pone los suyos para sus misiones de equipo: EquiposMision)
  if (!dbz3::ingame::TagTeamMode() && dbz3::net::Session::Get().link() == dbz3::net::Link::kIdle &&
      !dbz3::rpg::EquiposMision()) {
    ClearDynamicTeams();
    // combate normal (Duelo, HUB, retos, demo): el ultimo equipo de TAG TEAM deja de ser "el mio" para el online
    // (antes no se olvidaba nunca: bugs.md P5). De TAG TEAM directo al online se sigue llevando.
    std::lock_guard<std::mutex> lock(g_mu);
    if (!g_mine.empty()) REXLOG_INFO("dbz3 tag: combate sin TAG TEAM: se olvida el ultimo equipo ({} miembros)", g_mine.size());
    g_mine.clear();
    g_mine_stable.clear();
  }
  // Pareja rival de un What-If: un equipo del ordenador como los de las misiones de equipo. Si no puede salir, uno contra uno.
  if (const int uno = REX_LOAD_U16(sel + 112); pide.rival2 >= 0) {
    if (pide.rival2 != uno && !REX_LOAD_U16(sel + 360) && dbz3::roster::ReadForms(pide.rival2, pide.traje2).forms[0].model_valid) {
      SetDynamicTeam(1, {uno, pide.rival2}, false);
      dbz3::forms::ClearMembers();
      dbz3::forms::SetMemberSuit(1, uno, REX_LOAD_U16(sel + 114));
      dbz3::forms::SetMemberSuit(1, pide.rival2, pide.traje2);
      g_suits = true;
    } else {
      REXLOG_WARN("dbz3 whatif: la pareja rival {} no puede salir: uno contra uno", pide.rival2);
    }
  }
  for (int k = 0; k < 2; ++k) {
    std::vector<int> team = DynamicTeam(k);
    // pruebas: DBZ3_TAG_TEST="0,11" = equipo del jugador 1 en cualquier combate (tambien en el modo Tag
    // Team, por encima de lo elegido en la rueda: la rueda recuerda la ultima casilla y las pruebas
    // automaticas acababan con otros equipos); DBZ3_TAG_TEST2 el del jugador 2
    const char* env = std::getenv(k ? "DBZ3_TAG_TEST2" : "DBZ3_TAG_TEST");
    if (env && *env) {
      team.clear();
      for (const char* p = env; *p;) {
        team.push_back(std::atoi(p));
        while (*p && *p != ',') ++p;
        if (*p) ++p;
      }
    }
    if (dbz3::net::Session::Get().link() == dbz3::net::Link::kIdle &&
        (team.size() > 5 || std::any_of(team.begin(), team.end(),
             [](int id) { return id < 0 || id >= dbz3::forms::kIds; }))) {
      SetDynamicTeam(k, {}, false);
      continue;
    }
    if (env && *env) SetDynamicTeam(k, team);
    if (team.size() < 2) {
      // Online 1 contra 1: la lista de la rueda sale de la partida guardada de CADA PC (kUiSnap solo copia 0x100 B; las listas estan
      // en +0x1340). Se escribe la lista Custom del dueño de cada lado (la mandaron al conectar, kTeam) o la Normal: igual en los dos PC.
      if (dbz3::net::Session::Get().link() != dbz3::net::Link::kIdle) {
        const uint32_t rec1 = sel + 16 + 80 * uint32_t(k);
        const uint32_t id1 = REX_LOAD_U16(rec1 + 16);
        if (const char* tc = std::getenv("DBZ3_TEST_REC_CAPS"); tc && k == 0) {   // PRUEBA: simula una lista Custom distinta en cada PC
          int c[7] = {0, 0, 0, 0, 0, 0, 0}, n = 0;
          for (const char* q = tc; *q && n < 7; ++n) { c[n] = std::atoi(q); while (*q && *q != ',') ++q; if (*q) ++q; }
          REX_STORE_U16(rec1 + 52, uint16_t(n));
          for (int i = 0; i < n; ++i) REX_STORE_U16(rec1 + 54 + 2 * i, uint16_t(c[i]));
        }
        if (id1 < 105 && !std::getenv("DBZ3_TEST_SIN_NORMAL")) {
          PutCapsules(base, rec1, int(k), int(id1));
          REXLOG_INFO("dbz3 online: 1 contra 1, lado {} id {}: capsulas acordadas [{} {} {} {}]", k + 1, id1, REX_LOAD_U16(rec1 + 52),
                      REX_LOAD_U16(rec1 + 54), REX_LOAD_U16(rec1 + 56), REX_LOAD_U16(rec1 + 58));
        } else {
          REXLOG_INFO("dbz3 online: 1 contra 1, lado {} id {}: capsulas SIN forzar [{} {} {} {}]", k + 1, id1, REX_LOAD_U16(rec1 + 52),
                      REX_LOAD_U16(rec1 + 54), REX_LOAD_U16(rec1 + 56), REX_LOAD_U16(rec1 + 58));
        }
      }
      continue;
    }
    // su ID y sus capsulas, las elegidas para el (Normal / Custom) en el menu del juego (la seleccion
    // trae las del ultimo confirmado en la rueda: sin esto el primero peleaba con las de otro)
    const uint32_t rec = sel + 16 + 80 * uint32_t(k);
    REX_STORE_U16(rec + 16, uint16_t(team[0]));
    PutCapsules(base, rec, k, team[0]);
    // la casilla nueva recordada es la del ultimo miembro elegido (roster_ext la devolvia a la
    // seleccion y el lado empezaba con el ultimo en vez de con el primero, 2026-10-12)
    dbz3::roster::SetPickedCell(int(k), -1, -1);
    REXLOG_INFO("dbz3 tag: lado {} empieza con el id {} ({} miembros)", k + 1, team[0], team.size());
  }
  // Mismo luchador y mismo traje en los dos lados: el 2 usa el otro traje todo el combate. El juego (sub_82101158) solo
  // lo hace al cargar con los que salen primero, y al volver de un relevo quedaban iguales. Online, como estaba.
  const std::vector<int> uno = DynamicTeam(0), dos = DynamicTeam(1);
  if (dbz3::net::Session::Get().link() == dbz3::net::Link::kIdle && uno.size() > 1 && dos.size() > 1) {
    if (!dbz3::ingame::TagTeamMode()) {   // Mision 100: nadie eligio traje por miembro; todos el de la seleccion de su lado
      dbz3::forms::ClearMembers();
      for (int k = 0; k < 2; ++k)
        for (const int id : k ? dos : uno) {
          const int t = int(REX_LOAD_U16(sel + 16 + 80 * uint32_t(k) + 18));
          dbz3::forms::SetMemberSuit(k, id, dbz3::roster::ReadForms(id, t).forms[0].model_valid ? t : 0);
        }
      g_suits = true;
    }
    for (const int id : dos) {
      if (std::find(uno.begin(), uno.end(), id) == uno.end()) continue;
      const int a = dbz3::forms::MemberSuit(0, id, int(REX_LOAD_U16(sel + 16 + 18)));
      const int b = dbz3::forms::MemberSuit(1, id, int(REX_LOAD_U16(sel + 16 + 80 + 18))), otro = b < 2 ? 1 - b : 0;
      if (a != b || !dbz3::roster::ReadForms(id, otro).forms[0].model_valid) continue;   // no tiene otro
      dbz3::forms::SetMemberSuit(1, id, otro);
      REXLOG_INFO("dbz3 tag: id {} en los dos lados con el traje {}: el lado 2 usa el {}", id, b + 1, otro + 1);
    }
  }
  // Resolver común: forma lógica de char372; modelo independiente en char96.
  // Online y forma impuesta por campaña conservan el flujo original.
  for (uint32_t k = 0; k < 2; ++k) {
    const uint32_t rec = sel + 16 + 80*k;
    if (!dbz3::roster::FormSelectionRange(rec, 80, true)) continue;
    const int id = int(REX_LOAD_U16(rec + 16));
    const int suit = dbz3::ingame::TagTeamMode() || g_suits
        ? dbz3::forms::MemberSuit(int(k), id, int(REX_LOAD_U16(rec + 18)))
        : int(REX_LOAD_U16(rec + 18));
    auto snapshot = dbz3::roster::ReadForms(id, suit);
    const uint32_t n = REX_LOAD_U16(rec + 52);
    if (n > 7) continue;
    snapshot.capsules.clear();
    for (uint32_t c = 0; c < n; ++c) snapshot.capsules.push_back(REX_LOAD_U16(rec + 54 + 2*c));
    const bool online = dbz3::net::Session::Get().link() != dbz3::net::Link::kIdle;
    int want = dbz3::forms::MemberRequest(int(k), id);
    if (const char* env = std::getenv("DBZ3_START_FORM")) {
      const char* comma = std::strchr(env, ',');
      want = std::atoi(k == 0 || !comma ? env : comma + 1);
    }
    const auto result = dbz3::forms::Resolve(snapshot, want,
        dbz3::ingame::FormSelectorEnabled() && !historia,   // en una historia manda la que pone la historia
        dbz3::forms::ImposedStart(int(REX_LOAD_U16(rec + 20)),
            k == 0 ? forma : -1), online);
    dbz3::forms::Notice(int(k), snapshot, result);
    if (!result.valid || result.reason == dbz3::forms::Reason::kDisabled) continue;
    REX_STORE_U16(rec + 18, uint16_t(suit));
    REX_STORE_U16(rec + 20, uint16_t(result.applied));
    const uint16_t maximum = uint16_t(snapshot.count - 1);
    REX_STORE_U16(rec + 22, uint16_t(std::clamp<int>(REX_LOAD_U16(rec + 22), result.applied, maximum)));
    if (result.reason != dbz3::forms::Reason::kOk)
      REXLOG_WARN("dbz3 forma: lado {} id {} pedida {} aplicada {} motivo {} capsula {}",
          k + 1, id, want, result.applied, int(result.reason), result.capsule);
  }
}

}  // namespace dbz3::tag
