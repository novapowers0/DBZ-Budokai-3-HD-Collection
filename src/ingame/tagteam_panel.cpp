// dbz3 - Pantalla TAG TEAM dentro del juego (X en el menu principal). Se parece al menu de
// Duelo: cinta con el titulo, marco con filas, anfitriones y bocadillo que explica la fila.
//   - 1P VS COM / 1P VS 2P / COM VS COM (+ formato 2 VS 1, 2 VS 2, 3 VS 3): abre la rueda del
//     juego en esa opcion del Duelo (US: via nativa, tagteam.cpp NativeEnter; EU: piloto de menus);
//     los miembros se eligen en la rueda nativa.
// El combate lo lleva src/tagteam.cpp. El dibujo con aspecto del juego, game_style.cpp.
#include "../reloj_prueba.h"
#include "tagteam_panel.h"
#include "../form_selection_state.h"

#include <algorithm>
#include <cmath>
#include <array>
#include <cctype>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include <rex/input/input_system.h>
#include <rex/ui/image_decode.h>
#include <rex/ui/immediate_drawer.h>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/runtime.h>

#include "../another_road/entrada.h"
#include "../combate.h"
#include "../guest_region.h"
#include "../launcher/i18n.h"
#include "../launcher/launcher_state.h"
#include "../mods.h"
#include "../launcher/ui_kit.h"
#include "../roster_ext.h"
#include "../tagteam.h"
#include "../whatif.h"
#include "../net/netplay.h"
#include "game_style.h"
#include "rueda_alt.h"
#include "escenario_alt.h"
#include "color_panel.h"
#include "hub_panel.h"
#include "menu_pilot.h"
#include "online_panel.h"


bool dbz3_select_live();   // select_ext.cpp
bool dbz3_select_to_stage();
int dbz3_select_preview_max_form(int side);   // roster_ext.cpp
int64_t dbz3_select_browse_ms(int k);
int64_t dbz3_select_now_ms();
int dbz3_select_capsule_option(int k);
namespace dbz3::roster { void DynamicRosterRange(int& first, int& last, int& total); std::string NombreLocalizado(std::string_view nombre); std::string NombreCapsula(uint32_t id); std::vector<uint8_t> WheelNameRGBA(int32_t texture); }   // roster_ext.h; el compilador de capas no la ve por la ruta con ../

namespace dbz3 {
bool GameDimmed();
bool OverlayOpen();
}

REXCVAR_DEFINE_BOOL(dbz3_form_select_enabled, true, "DBZ3/Mods", "LT/RT starting-form selector at character select (beta)");
REXCVAR_DEFINE_BOOL(dbz3_tag_coop, false, "DBZ3/Mods",
                    "Tag Team cooperativo: dos mandos en el mismo equipo (cada uno lleva a su luchador) | Tag Team co-op: two controllers on the same team");

namespace dbz3::ingame::style {   // game_style.cpp; aqui y no en game_style.h, que recompila 41 archivos
void TeamColumn(ImDrawList* dl, ImVec2 p0, float s, bool mirror, int slots, const std::vector<std::string>& names,
                const std::vector<ImTextureID>& faces, bool active, bool done, float t);
}
namespace dbz3::ingame {
bool Online();
bool FormSelectOn();
namespace {

namespace T = dbz3::i18n;
namespace S = dbz3::ingame::style;

constexpr int kMainScreen = 5, kStoryScreen = 7, kDuelScreen = 14, kDuelRow = 1;
constexpr uint16_t kUp = 0x0001, kDown = 0x0002, kA = 0x1000, kB = 0x2000, kX = 0x4000, kY = 0x8000;
constexpr uint16_t kRosterPrevPage = 0x0100, kRosterNextPage = 0x0200;  // L1 / R1

std::atomic<bool> g_wanted{false};
std::atomic<uint16_t> g_pad{0};
std::atomic<bool> g_pad_pending{false};

// Modo Tag Team en la rueda del juego (desde la pantalla TAG TEAM hasta volver al menu principal).
// Cada lado elige 2-5 miembros en la rueda nativa: A anade (el juego confirma y el piloto vuelve
// a la rueda con Y), Y quita el ultimo, START cierra el equipo (el piloto confirma la casilla y el
// juego sigue; al empezar, tagteam_slots.cpp cambia ese personaje por el equipo).
std::atomic<bool> g_team_mode{false};
std::atomic<int> g_mode{0};          // 0 1P VS COM, 1 1P VS 2P, 2 COM VS COM, 3 2P cooperativo
std::atomic<int> g_format{2};        // 0 2 VS 1, 1 1 VS 2, 2 2 VS 2, 3 3 VS 3
std::atomic<bool> g_after_battle{false};
std::mutex g_mu;
std::array<std::vector<int>, 2> g_picks;
std::array<bool, 2> g_done{};
std::array<bool, 2> g_await{};        // miembro confirmado esperando su menu de capsulas
std::array<bool, 2> g_converted{};    // su A se convirtio en Y (el "atras" que llega es la eleccion)
std::array<bool, 2> g_eat_a{};        // A comida hasta soltarla (ya convertida)
std::array<int, 2> g_choice{};        // opcion de capsulas del ultimo miembro: 0 Normal, 1 Custom
std::array<bool, 2> g_skip_caps{};    // via nativa: repetido, sus capsulas no se apuntan
std::array<uint16_t, 2> g_prev{};
std::array<std::atomic<int>, 2> g_start_form{};     // forma inicial elegida con LT/RT por lado
std::array<std::atomic<bool>, 2> g_form_dirty{};    // la vista previa de la rueda se rehace
std::atomic<bool> g_form_used{false};              // ya empezo un combate con la forma elegida
std::array<std::array<bool, 2>, 2> g_trig_prev{};  // LT/RT pulsados el tick anterior por mando
constexpr const char* kFormats[] = {"2 VS 1", "1 VS 2", "2 VS 2", "3 VS 3", "5 VS 5"};
// Duelo por puntos (la idea de los DP de Tenkaichi 3, con valores propios): cada luchador cuesta 1-5 segun su fuerza
// y el equipo no puede pasar del presupuesto (LB/RB en la pantalla TAG TEAM; 0 = libre). Los de mods cuestan 3.
constexpr int kPresupuestos[] = {0, 6, 9, 12};
constexpr int kNumPresupuestos = 4;
// indice de kPresupuestos (PRUEBA: DBZ3_TAG_PUNTOS=N empieza con ese)
std::atomic<int> g_presupuesto{std::getenv("DBZ3_TAG_PUNTOS") ? std::atoi(std::getenv("DBZ3_TAG_PUNTOS")) % 4 : 0};
int Coste(int id) {
  switch (id) {
    case 40: case 41: return 5;                                           // Broly, Omega Shenron
    case 0: case 4: case 7: case 27: case 33: case 35: case 36: case 38: return 4;
    case 3: case 8: case 11: case 17: case 28: case 29: case 30: case 34: case 37: case 39: return 3;
    case 13: case 14: case 15: case 42: case 43: return 1;               // Yamcha, Hercule, Videl, Saibaman, Cell Jr.
    default: return id < 44 ? 2 : 3;
  }
}
int Puntos(const std::vector<int>& ids) {
  int n = 0;
  for (const int id : ids) n += Coste(id);
  return n;
}
// Ultimo aviso de la eleccion (lado, que paso y cuando), para el letrero sobre la tira.
enum class Event { kNone, kAdded, kRemoved, kRepeated, kPoints };
struct Notice {
  int side = 0;
  Event what = Event::kNone;
  double at = -10;
};
Notice g_notice;

void ResetPicks() {
  std::lock_guard<std::mutex> lock(g_mu);
  for (auto& p : g_picks) p.clear();
  g_done = {};
  g_await = {};
  g_converted = {};
  g_eat_a = {};
  g_choice = {};
  g_skip_caps = {};
  g_notice = {};
  dbz3::tag::ClearDynamicTeams();
}

int FormatoTag(int formato, int fila, int paso, int total) {
  // En cooperativo el lado de los dos mandos necesita al menos dos miembros.
  if (formato >= total) formato = 2;
  formato = (formato + paso + total) % total;
  if (fila == 3 && formato == 1) return paso < 0 ? 0 : 2;
  return formato;
}
double Now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Miembros que elige el lado (1 = un personaje normal, sin tira).
int Need(int side) {
  // PRUEBAS: DBZ3_TAG_TEST_PICKS=N deja N elecciones por lado en la rueda (el equipo real lo pone
  // DBZ3_TAG_TEST/DBZ3_TAG_TEST2 al empezar). Evita guiones ciegos largos en los escenarios finales.
  if (const char* e = std::getenv("DBZ3_TAG_TEST_PICKS")) return std::max(1, std::atoi(e));
  switch (g_format.load()) {
    case 0: return side == 0 ? 2 : 1;
    case 1: return side == 0 ? 1 : 2;
    case 2: return 2;
    case 4: return 5;
    default: return 3;
  }
}

// 25/10 (usuario: "demasiado intrusivo, se mete en todo el medio del personaje"): lo nuestro en el panel de cada lado
// de la rueda va en una sola linea pequena junto a la tira del equipo (a su derecha si cabe, si no justo debajo) o, sin
// tira, bajo el nombre; nunca sobre el cuerpo del luchador. Ancho de la tira en unidades del area 1200x900
// 27/12: con la imagen 16:9 la tira va en columna sobre el marco dorado, fuera del luchador (tapaba la cabeza de
// Rumsshi, Towa y Vados). Sin marco (imagen estirada a 4:3) sigue en fila bajo el nombre.
bool EnMarco(const S::Area& a) { return a.p0.x >= 172 * a.s; }
float StripW(int need) { return need * 84.0f + (need - 1) * 8.0f; }
// Centro y ancho de esa linea para el lado (unidades del area); la tira empieza en (30 | 1170, 285) y sus casillas van
// de y 307 a 391 (TeamStrip: pestana 22 + casilla 84)
void ChipPos(int side, bool team, float& cx, float& cy, float& w) {
  const int need = team ? Need(side) : 1;
  const float x0 = 30.0f + StripW(need) + 10.0f, x1 = 346.0f;   // de la tira al anillo de la rueda
  if (need >= 2 && x1 - x0 >= 120.0f) {
    w = x1 - x0, cy = 349.0f, cx = (x0 + x1) * 0.5f;
  } else if (need >= 2) {
    w = std::max(StripW(need), 200.0f), cy = 412.0f, cx = 30.0f + StripW(need) * 0.5f;
  } else {
    // sin tira: chip compacto bajo la franja del nombre (DS142: antes 300 u; con 2 lineas la caja acaba en
    // y 335, justo por encima de la cabeza del retrato, que empieza en ~338).
    w = 220.0f, cy = 300.0f, cx = 140.0f;
  }
  if (side == 1) cx = 1200.0f - cx;
}
// fondo oscuro translucido de esa linea (el arte se sigue viendo detras)
void Chip(ImDrawList* dl, ImVec2 p0, ImVec2 p1, float s) {
  if (S::PlacaCerrada(dl, p0, p1, IM_COL32(210, 225, 255, 235))) return;
  dl->AddRectFilled(p0, p1, IM_COL32(8, 16, 44, 170), 10 * s);
}
// DS138: parte `texto` en dos lineas equilibradas que quepan en `max_px` con la letra del menu a `size_px`.
// Primero por espacios (sin partir palabras) y, si el idioma no tiene (japones), por caracter UTF-8. Si ya
// cabe entero, `b` queda vacio. `umbral` > 1 deja pasar textos que solo se encogerian un poco.
// Evita que MenuText encoja un aviso largo hasta hacerlo ilegible. Lo usa el aviso de la rueda (DS138); el
// chip de forma ya no lo necesita (DS142: textos cortos en una linea).
void PartirEnDos(const char* texto, float size_px, float max_px, std::string& a, std::string& b, float umbral = 1.0f) {
  a = texto ? texto : "";
  b.clear();
  if (a.empty() || max_px <= 0) return;
  ImFont* f = dbz3::launcher::ui::GetFonts().menu ? dbz3::launcher::ui::GetFonts().menu : ImGui::GetFont();
  auto ancho = [&](const std::string& s) { return f->CalcTextSizeA(size_px, FLT_MAX, 0, s.c_str()).x; };
  if (ancho(a) <= max_px * umbral) return;
  const char* t = a.c_str();
  const size_t len = a.size();
  auto siguiente = [&](size_t i) {   // siguiente caracter UTF-8
    const unsigned char c = static_cast<unsigned char>(t[i]);
    const size_t n = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xe ? 3 : (c >> 3) == 0x1e ? 4 : 1;
    return std::min(len, i + n);
  };
  size_t pre = 0, suf = 0;
  float mejor = FLT_MAX;
  auto probar = [&](size_t p, size_t s) {
    const float wl = ancho(std::string(t, p)), wr = ancho(std::string(t + s));
    const float sobre = std::max(0.0f, std::max(wl, wr) - max_px);
    const float d = sobre * 1000.0f + std::fabs(wl - wr);
    if (d < mejor) mejor = d, pre = p, suf = s;
  };
  for (size_t i = siguiente(0); i < len; i = siguiente(i))
    if (t[i - 1] == ' ') probar(i - 1, i);
  if (!pre)
    for (size_t i = siguiente(0); i < len; i = siguiente(i)) probar(i, i);
  if (!pre) return;
  const std::string todo = a;
  a.assign(todo, 0, pre);
  b.assign(todo, suf, std::string::npos);
}

// Nombres de los personajes del juego tal como los rotula su propia rueda en cada idioma (texturas 26-64 del #AZT de
// la entrada 2027 de data_usi / data_eng / spn / fra / ger / ita, leidas el 2026-10-15; las de EU en ingles son las
// mismas que las de US). Antes eran nombres nuestros ("Krilin", "Freezer", "Goku (nino)"...) y en frances, aleman o
// italiano salian en ingles.
struct Fighter {
  int id;
  const char* en;
  const char* es;
  const char* fr;
  const char* de;
  const char* it;
};
constexpr Fighter kFighters[] = {
    {0, "Goku", "Goku", "Goku", "Goku", "Goku"},
    {1, "Kid Goku", "Chico Goku", "Goku petit", "Kid Goku", "Goku bambino"},
    {2, "Kid Gohan", "Chico Gohan", "Gohan petit", "Kid Gohan", "Gohan bambino"},
    {3, "Teen Gohan", "Joven Gohan", "Gohan ado", "Teen Gohan", "Gohan ragazzo"},
    {4, "Gohan", "Gohan", "Gohan", "Gohan", "Gohan"},
    {5, "Great Saiyaman", "Gt. Saiyaman", "Gt.Saiyaman", "Gt.Saiyaman", "Gt.Saiyaman"},
    {6, "Goten", "Goten", "Goten", "Goten", "Goten"},
    {7, "Vegeta", "Vegeta", "Vegeta", "Vegeta", "Vegeta"},
    {8, "Trunks", "Trunks", "Trunks", "Trunks", "Trunks"},
    {9, "Kid Trunks", "Chico Trunks", "Trunks petit", "Kid Trunks", "Trunks bambino"},
    {10, "Krillin", "Krillin", "Krillin", "Krillin", "Krillin"},
    {11, "Piccolo", "Piccolo", "Piccolo", "Piccolo", "Piccolo"},
    {12, "Tien", "Tenshinhan", "Tenshinhan", "Tenshinhan", "Tenshinhan"},
    {13, "Yamcha", "Yamcha", "Yamcha", "Yamcha", "Yamcha"},
    {14, "Hercule", "Mr. Satan", "Mr. Satan", "Mr. Satan", "Mr. Satan"},
    {15, "Videl", "Videl", "Videl", "Videl", "Videl"},
    {16, "Supreme Kai", "Kaiyoshin", "Kaïo Shin", "Kaioshin", "Kaiohshin"},
    {17, "Uub", "Ub", "Uubu", "Uubu", "Ub"},
    {18, "Raditz", "Raditz", "Radditz", "Radditz", "Radditz"},
    {19, "Nappa", "Nappa", "Nappa", "Nappa", "Nappa"},
    {20, "Captain Ginyu", "Ginyu", "Ginyu", "Ginyu", "Ginyu"},
    {21, "Recoome", "Recoome", "Recoome", "Recoome", "Recoome"},
    {27, "Frieza", "Frieza", "Frieza", "Frieza", "Frieza"},
    {28, "Android #16", "Androide n°16", "C-16", "Cyborg Nr.16", "Androide N°16"},
    {29, "Android #17", "Androide n°17", "C-17", "Cyborg Nr.17", "Androide N°17"},
    {30, "Android #18", "Androide n°18", "C-18", "Cyborg Nr.18", "Androide N°18"},
    {32, "Dr. Gero", "Dr. Gero", "Dr. Gero", "Gero", "Gero"},
    {33, "Cell", "Cell", "Cell", "Cell", "Cell"},
    {34, "Majin Buu", "Monstruo Bu", "Buu", "Majin Buu", "Majin Bu"},
    {35, "Super Buu", "Súper Bu", "Super Buu", "Super Buu", "Super Bu"},
    {36, "Kid Buu", "Pequeño Bu", "Buu petit", "Kid Buu", "Kid Bu"},
    {37, "Dabura", "Dabra", "Dabura", "Dabura", "Darbula"},
    {38, "Cooler", "Cooler", "Cooler", "Cooler", "Cooler"},
    {39, "Bardock", "Bardock", "Bardock", "Bardock", "Bardak"},
    {40, "Broly", "Broly", "Broly", "Broly", "Broly"},
    {41, "Omega Shenron", "Súper Yi-Shin-Long", "LiShenron", "Ii Shenlong", "Super Ishinlon"},
    {42, "Saibamen", "Saibaiman", "Saibaiman", "Saibaiman", "Saibaiman"},
    {43, "Cell Jr.", "Cell Jr.", "Cell Jr.", "Cell Jr.", "Cell Jr."}};

// Personajes anadidos por mods (roster_build.py genera mods/_roster/roster.toml): cada [[personaje]] va tras
// un comentario "# <Nombre> (mod <carpeta>)" y su "id = N" (el logico, o la plaza si es fija). De ahi el nombre tal
// cual lo escribio su autor. No lee memoria del juego: vale igual en US y EU. Hilo de dibujo; se relee si cambia.
const std::map<int, std::string>& PortRoster() {
  static std::map<int, std::string> roster;
  static std::filesystem::file_time_type stamp{};
  static double checked = -10;
  if (Now() - checked < 2.0) return roster;
  checked = Now();
  std::error_code ec;
  const auto file = dbz3::ModsRoot() / "_roster" / "roster.toml";
  const auto t = std::filesystem::last_write_time(file, ec);
  if (ec) {
    static bool avisado = false;
    if (!avisado) {
      avisado = true;
      REXLOG_WARN("dbz3 tag: no se puede consultar {}: los luchadores anadidos pueden salir con nombre generico", file.string());
    }
    roster.clear();
    return roster;
  }
  if (t == stamp) return roster;
  stamp = t;
  roster.clear();
  std::ifstream in(file);
  std::string pending;
  for (std::string line; std::getline(in, line);) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.rfind("# ", 0) == 0) {
      const size_t at = line.rfind(" (mod ");
      if (at != std::string::npos && line.size() > at + 7 && line.back() == ')') {
        pending = line.substr(2, at - 2);
      }
    } else if (line.rfind("id = ", 0) == 0 && !pending.empty()) {
      roster[std::atoi(line.c_str() + 5)] = pending;
      pending.clear();
    }
  }
  return roster;
}

std::string Name(int id) {
  for (const auto& f : kFighters) {
    if (f.id != id) continue;
    const std::string lang = T::LangCode();   // el idioma de los textos del juego (dbz3_language)
    return lang == "es" ? f.es : lang == "fr" ? f.fr : lang == "de" ? f.de : lang == "it" ? f.it : f.en;
  }
  // en la rueda y en combate llega la plaza; el roster esta por ID logico
  const int64_t logico = dbz3::roster::LogicalForProxy(id);
  if (const auto& ports = PortRoster(); ports.count(logico >= 0 ? int(logico) : id)) return dbz3::roster::NombreLocalizado(ports.at(logico >= 0 ? int(logico) : id));
  std::string n = dbz3::roster::InternalName(uint32_t(std::max(id, 0)));
  for (size_t i = 1; i < n.size(); ++i) n[i] = char(std::tolower(uint8_t(n[i])));
  if (!n.empty()) return n;
  char buf[16];
  std::snprintf(buf, sizeof(buf), "#%d", id);
  return buf;
}

// Cara del marcador del personaje: la del juego (native_ui) o la montada del anadido (S::Img resuelve la plaza).
// Hilo de dibujo.
ImTextureID FaceOf(int id) { return S::Img(("caras/" + std::to_string(id)).c_str()).tex; }

rex::input::InputSystem* Input() {
  auto* rt = rex::Runtime::instance();
  return rt ? static_cast<rex::input::InputSystem*>(rt->input_system()) : nullptr;
}

bool PilotReady() { return true; }   // el piloto espera por el byte de pantalla (US y EU, GuestAddr)

// Del menu principal a la fila `row` del Duelo y a su seleccion de personajes. Las filas se
// cuentan (online_panel.cpp sigue el cursor del menu principal; el de Duelo nace en la fila 0 y
// 1P VS 2P y COM VS 2P cuentan aunque salgan en gris sin mando 2).
void PilotToDuel(int row) {
  using namespace dbz3::ingame::pilot;
  std::vector<Step> steps;
  // sin dar la vuelta: el menu tiene menos filas en una partida sin todo desbloqueado (7 era la de
  // la partida al 100%; un jugador acababa en el Torneo o la Tienda, 2026-10-12). Duelo es la fila 1:
  // desde la fila real del cursor se sube (o se baja una desde la primera)
  // con el objeto del menu a mano (US y EU) el cursor se pone en Duelo sin recorrer filas
  if (const uint32_t obj = MainMenuObj()) {
    steps.push_back(Poke(obj + 150, kDuelRow));
  } else {
    const int from = MainMenuRow();
    for (int n = from - kDuelRow; n > 0; --n) steps.push_back(Press(kUp));
    for (int n = kDuelRow - from; n > 0; --n) steps.push_back(Press(kDown));
  }
  steps.push_back(Press(kA));
  steps.push_back(WaitScreen(kDuelScreen));
  // desde la fila que recuerda el juego, por el camino corto (el menu da la vuelta; las grises cuentan)
  const int down = (row - DuelMenuRow() + 4) % 4;
  for (int n = down <= 2 ? down : 0; n > 0; --n) steps.push_back(Press(kDown));
  for (int n = down > 2 ? 4 - down : 0; n > 0; --n) steps.push_back(Press(kUp));
  steps.push_back(PressToLeave(kA, kDuelScreen));
  SetMainMenuRow(kDuelRow);
  SetDuelMenuRow(row);
  Run(std::move(steps));
}

// Lado que esta eligiendo con el mando `user`: en 1P VS 2P cada uno el suyo; si no, el
// jugador 1 elige los dos equipos (primero el suyo), como en Tenkaichi 3.
int SideOf(int user) {
  if (g_mode.load() == 1) return user;
  return g_done[0] ? 1 : 0;
}

int PilotUser(int side) { return g_mode.load() == 1 ? side : 0; }

// Pasarela (2026-10-12, "directo y nativo"): mientras el piloto recorre los menus del juego la
// pantalla queda en negro, como los fundidos del juego. TAG TEAM -> negro -> rueda; y al salir de
// la rueda (Y sin miembros) -> negro -> TAG TEAM. El menu principal y el de Duelo no se ven.
enum class Gate { kNone, kToWheel, kToPanel };
std::atomic<Gate> g_gate{Gate::kNone};
double g_gate_at = 0, g_gate_out = 0;   // hilo de dibujo
double g_live_at = -10, g_duel_at = 0;  // ultima rueda viva; desde cuando se ve el Duelo en Tag Team

void StartGate(Gate g) {
  g_gate_at = Now();
  g_gate_out = 0;
  g_gate = g;
}

// Entrada nativa (US, tagteam.cpp NativeEnter): el menu principal sale con su sonido y su fundido; la
// pantalla TAG TEAM se queda encima y funde a negro a la vez que el juego, hasta que deja la pantalla 5.
std::atomic<bool> g_entering{false};
std::atomic<bool> g_native_path{false};   // esta eleccion entro por la via nativa (sin piloto)
double g_entering_at = 0;
constexpr double kGameFade = 10.0 / 60.0;  // sub_821D27B8(10): 10 fotogramas

bool AnotherRoadOpen() {
#ifdef DBZ3_EU_VARIANT
  return false;   // La variante EU independiente no enlaza another_road/entrada.cpp.
#else
  return another_road::Abierto();
#endif
}

}  // namespace

// Para otros modos (frente R1, Fighter's Road de IW, 2026-10-16): el mismo piloto al Duelo y su rueda, y el aviso del
// personaje confirmado en la rueda (tambien fuera del Tag Team).
void PilotarAlDuelo(int fila) { PilotToDuel(fila); }
std::atomic<void (*)(int, int)> g_aviso_eleccion{nullptr};
void RegistrarEleccion(void (*aviso)(int jugador, int id)) { g_aviso_eleccion = aviso; }
void AvisarEleccion(int jugador, int id) {
  if (auto* f = g_aviso_eleccion.load()) f(jugador, id);
}

bool TagTeamGate() { return g_gate.load() != Gate::kNone || g_entering.load(); }

std::atomic<double> g_opened_at{0};
// el A que abre la pantalla (desde el menu principal) seguia pulsado y elegia 1P VS COM solo
void TagTeamOpen() {
  if (AnotherRoadOpen()) return;   // La campaña conserva el menú también entre duelos.
  if (dbz3::OverlayOpen()) return;   // X con el launcher o el menu rapido encima: no se abre detras
  g_opened_at = Now();
  g_wanted = true;
}
bool TagTeamWanted() { return g_wanted.load(); }
bool TagTeamMode() { return g_team_mode.load(); }
std::vector<int> TeamPickedIds() {   // L: pin
  std::lock_guard<std::mutex> lock(g_mu);
  std::vector<int> out;
  for (const auto& p : g_picks) out.insert(out.end(), p.begin(), p.end());
  return out;
}
bool FormSelectorEnabled() { return FormSelectOn(); }

// Personaje confirmado en la rueda por el lado `player`: mientras al equipo le falten miembros
// se anade a su tira y el piloto vuelve a la rueda (Y); el ultimo es la confirmacion del juego.
bool OnSelectPicked(int player, int id) {
  if (!g_team_mode.load() || player < 0 || player > 1) return false;
  std::lock_guard<std::mutex> lock(g_mu);
  if (g_done[size_t(player)]) return false;
  auto& picks = g_picks[size_t(player)];
  if (std::find(picks.begin(), picks.end(), id) != picks.end()) {   // como Tenkaichi 3: sin repetir
    g_notice = {player, Event::kRepeated, Now()};
    REXLOG_INFO("dbz3 tag: lado {} ya tiene el id {} (no se repite)", player + 1, id);
    if (g_native_path.load()) {   // su menu de capsulas sigue y al elegir vuelve a la rueda sin sumar (TeamWantsMore)
      g_skip_caps[size_t(player)] = true;
    } else {
      dbz3::ingame::pilot::Run({dbz3::ingame::pilot::PressUntilBrowse(kY, player, PilotUser(player))});
    }
    return true;
  }
  if (const int tope = kPresupuestos[g_presupuesto.load()];
      tope > 0 && Puntos(picks) + Coste(id) + (Need(player) - int(picks.size()) - 1) > tope) {
    g_notice = {player, Event::kPoints, Now()};
    REXLOG_INFO("dbz3 tag: lado {}: el id {} cuesta {} y el equipo lleva {} de {} puntos (no cabe)", player + 1, id,
                Coste(id), Puntos(picks), tope);
    if (g_native_path.load()) {
      g_skip_caps[size_t(player)] = true;
    } else {
      dbz3::ingame::pilot::Run({dbz3::ingame::pilot::PressUntilBrowse(kY, player, PilotUser(player))});
    }
    return true;
  }
  forms::Confirm(player, id, Online());
  picks.push_back(id);
  g_notice = {player, Event::kAdded, Now()};
  g_choice[size_t(player)] = 0;
  g_converted[size_t(player)] = false;
  g_await[size_t(player)] = false;   // el ultimo miembro no se espera: su menu sigue como el del juego
  REXLOG_INFO("dbz3 tag: lado {} miembro {}/{} = id {}", player + 1, picks.size(), Need(player), id);
  if (int(picks.size()) >= Need(player)) {
    g_done[size_t(player)] = true;
    dbz3::tag::SetDynamicTeam(player, picks, false);   // falta confirmar sus capsulas
    return false;
  }
  // como un personaje normal: el juego abre su menu de capsulas (Normal / Custom); A en una de las dos
  // se apunta y vuelve a la rueda (TeamPickFilter), a por el siguiente miembro
  g_await[size_t(player)] = true;
  return true;
}

bool TeamWantsMore(int side) {
  if (!g_team_mode.load() || !g_native_path.load() || side < 0 || side > 1) return false;
  std::lock_guard<std::mutex> lock(g_mu);
  return !g_done[size_t(side)] && !g_picks[size_t(side)].empty();
}

// Menu de capsulas del juego tras confirmar (select_ext.cpp, sub_8217CB10): elegido o atras, con la
// lista Custom de la casilla. La opcion es la que tenia resaltada al pulsar A (g_choice).
void OnCapsuleChoice(int player, bool chosen, int option, const uint16_t* custom) {
  auto confirm_form = [&](int choice) {
    if (player < 0 || player > 1 || Online()) return;
    auto s = forms::Copy(player).snapshot;
    if (choice == 1 && custom) {
      s.capsules.clear();
      for (int c = 0; c < 7; ++c) if (custom[c] != 0xFFFF) s.capsules.push_back(custom[c]);
    } else { s = dbz3::roster::ReadForms(s.id, s.suit); }
    forms::Publish(player, s);
    forms::Confirm(player, s.id);
    g_form_dirty[size_t(player)] = true;
  };
  if (!g_team_mode.load() && chosen) confirm_form(option);
  if (!g_team_mode.load() || player < 0 || player > 1) return;
  std::lock_guard<std::mutex> lock(g_mu);
  auto& picks = g_picks[size_t(player)];
  const bool await = g_await[size_t(player)], converted = g_converted[size_t(player)];
  g_await[size_t(player)] = false;
  g_converted[size_t(player)] = false;
  if (std::exchange(g_skip_caps[size_t(player)], false)) return;   // repetido: no entra
  if (!chosen && !converted) {   // atras de verdad en el menu de capsulas: ese miembro no entra
    // (el ultimo tambien: el juego vuelve a la rueda y el equipo deja de estar completo)
    if ((await || g_done[size_t(player)]) && !picks.empty()) {
      dbz3::tag::SetDynamicTeam(player, {}, false);
      dbz3::tag::SetMemberCapsules(player, picks.back(), nullptr);
      forms::ForgetMember(player, picks.back());
      picks.pop_back();
      g_done[size_t(player)] = false;
      g_notice = {player, Event::kRemoved, Now()};
    }
    return;
  }
  if (picks.empty()) return;
  if (!g_native_path.load()) option = g_choice[size_t(player)];   // nativo: la opcion que eligio el juego
  if (!custom && option == 1) option = 0;
  confirm_form(option);
  if (option == 1) {   // Custom: las de la casilla, sin huecos (n + 7, como char96 +80)
    uint16_t caps[8] = {};
    for (int k = 0; k < 7; ++k) {
      if (custom[k] != 0xFFFF) caps[1 + caps[0]++] = custom[k];
    }
    dbz3::tag::SetMemberCapsules(player, picks.back(), caps);
  } else {
    dbz3::tag::SetMemberCapsules(player, picks.back(), nullptr);
  }
  if (g_done[size_t(player)]) dbz3::tag::SetDynamicTeam(player, picks);
  REXLOG_INFO("dbz3 tag: lado {} id {}: capsulas {}", player + 1, picks.back(), option == 1 ? "Custom" : "Normal");
}

// Mando en la rueda con el modo Tag Team: Y quita el ultimo miembro elegido (sin miembros, Y es
// el "atras" del juego). En el menu de capsulas: A en Normal (0) o Custom (1) apunta la opcion y, si
// el miembro no es el ultimo, se convierte en Y: el juego vuelve a la rueda en vez de dar el lado por
// elegido y pasar al rival (2026-10-12: asi saltaba a elegir al COM).
uint16_t TeamPickFilter(uint16_t real, int user) {
  if (user < 0 || user > 1) return real;
  const uint16_t pressed = real & ~g_prev[size_t(user)];
  g_prev[size_t(user)] = real;
  if (!g_team_mode.load() || !dbz3_select_live() || dbz3::ingame::pilot::Busy()) return real;
  std::lock_guard<std::mutex> lock(g_mu);
  int menu = -1;   // lado cuyo menu de capsulas esta abierto (el de este mando en 1P VS 2P)
  for (int k = 0; k < 2; ++k) {
    if (dbz3_select_capsule_option(k) >= 0 && (g_mode.load() != 1 || k == user)) menu = k;
  }
  // A ya convertida: mientras siga pulsada, Y si el menu sigue abierto y nada si ya volvio a la rueda
  // (sin confirmar otra vez el mismo personaje)
  for (int k = 0; k < 2; ++k) {
    if ((g_mode.load() == 1 && k != user) || !g_eat_a[size_t(k)]) continue;
    if (!(real & kA)) {
      g_eat_a[size_t(k)] = false;
      continue;
    }
    return uint16_t((real & ~kA) | (menu == k ? kY : 0));
  }
  if (menu >= 0 && (pressed & kA) && !g_native_path.load()) {   // via nativa: lo hace tagteam.cpp (sub_8217CF60)
    const int opt = dbz3_select_capsule_option(menu);
    if (opt == 0 || opt == 1) {
      g_choice[size_t(menu)] = opt;
      if (g_await[size_t(menu)]) {
        g_converted[size_t(menu)] = true;
        g_eat_a[size_t(menu)] = true;
        return uint16_t((real & ~kA) | kY);
      }
    }
  }
  const int side = SideOf(user);
  auto& picks = g_picks[size_t(side)];
  if (g_done[size_t(side)] || picks.empty()) return real;
  // solo con la rueda eligiendo: en el menu de capsulas Y es su "atras" (OnCapsuleChoice)
  if (dbz3_select_now_ms() - dbz3_select_browse_ms(side) > 250) return real;
  if (pressed & kY) {
    dbz3::tag::SetMemberCapsules(side, picks.back(), nullptr);
    forms::ForgetMember(side, picks.back());
    picks.pop_back();
    g_notice = {side, Event::kRemoved, Now()};
  }
  return uint16_t(real & ~kY);
}

bool Online() { return dbz3::net::Session::Get().link() != dbz3::net::Link::kIdle; }

// Interruptor del launcher. Online se ignora: los dos PCs tienen que contar igual el mando.
// En Universo Dragon (pantalla 7) no: se juega con el personaje y la forma que pone la historia (28/12, usuario).
bool FormSelectOn() { return REXCVAR_GET(dbz3_form_select_enabled) && !Online() && GameScreen() != kStoryScreen; }

// Lado que maneja este mando en la rueda. Online: el suyo siempre (los dos PCs leen el mismo mando
// en el mismo tick: misma cuenta sin depender del reloj). Local: el que esta eligiendo (los dos a la
// vez = 1P VS 2P: el suyo).
int FormSide(int user) {
  if (Online()) return user;
  const int64_t now = dbz3_select_now_ms();
  const bool b0 = now - dbz3_select_browse_ms(0) < 250, b1 = now - dbz3_select_browse_ms(1) < 250;
  return b0 && b1 ? user : b0 ? 0 : b1 ? 1 : -1;
}

// Forma inicial con LT/RT en la rueda (tambien en Tag Team, para el primer miembro, y online).
// Sustituye FormPickPad; no lee ni escribe memoria del guest.
void FormPickPad(int user, uint8_t lt, uint8_t rt) {
  if (user < 0 || user > 1) return;
  auto& prev = g_trig_prev[size_t(user)];
  const bool l = lt > 64, r = rt > 64;
  const int delta = int(r && !prev[1]) - int(l && !prev[0]);
  prev = {l, r};
  if (!dbz3_select_live() || dbz3::ingame::pilot::Busy() || !FormSelectOn()) return;
  const int side = FormSide(user);
  if (side >= 0 && forms::Move(side, delta, Online())) g_form_dirty[size_t(side)] = true;
}

int ChosenForm(int side) {
  if (side < 0 || side > 1 || !FormSelectOn()) return 0;
  if (const char* env = std::getenv("DBZ3_START_FORM")) {
    const char* comma = std::strchr(env, ',');
    return std::atoi(side == 0 || !comma ? env : comma + 1);
  }
  return forms::Copy(side).requested;
}

bool TakeFormDirty(int side) { return side >= 0 && side < 2 && g_form_dirty[size_t(side)].exchange(false); }

int StartForm(int side) {
  if (side < 0 || side > 1) return 0;
  if (const char* env = std::getenv("DBZ3_START_FORM")) {   // pruebas: "2,1" = forma de cada lado
    const char* comma = std::strchr(env, ',');
    return std::atoi(side == 0 || !comma ? env : comma + 1);
  }
  if (!FormSelectOn()) return 0;
  g_form_used = true;   // se gasta en este combate (y en sus revanchas); la rueda siguiente empieza de 0
  return forms::Copy(side).requested;
}

void DrawFormPick(ImGuiIO& io, bool team) {
  if (Online()) return; // Private F2 selections never enter online presentation.
  const S::Area a = S::GameArea(io);
  auto* dl = ImGui::GetForegroundDrawList();
  for (int side = 0; side < 2; ++side) {
    if (dbz3_select_now_ms() - dbz3_select_browse_ms(side) > 300) continue;
    const auto state = forms::Copy(side); // copia coherente; UI nunca toca tablas
    if (!forms::CountValid(state.snapshot) || state.snapshot.count == 1) continue;
    const auto result = forms::Resolve(state.snapshot, state.requested);
    // DS142: textos CORTOS. Los largos de DS138 ("Modelo o traje no disponible: forma base", 46 caracteres
    // en fr/de/it) ya no caben en un chip de una linea: se abrevian aqui y en res/ingame_ui/i18n_modos.toml
    // (clave = texto ingles) para fr/de/it/pt/ja; es/en van en estas cadenas.
    char text[160];
    const auto nombre = [&](int f) -> std::string {   // como la rueda nueva: la capsula de esa forma; sin nombre, el numero
      if (f <= 0) return T::T("Normal", "Normal");
      std::string n = f < int(state.snapshot.count) ? roster::NombreCapsula(state.snapshot.forms[size_t(f)].capsule) : std::string();
      return n.empty() ? std::string(T::T("Forma", "Form")) + " " + std::to_string(f) : n;
    };
    if (state.requested == 0 && result.applied == 0) {
      std::snprintf(text, sizeof(text), "%s", T::T("Normal", "Normal"));
    } else if (state.requested == result.applied || result.reason == forms::Reason::kCapsule) {
      // canal 11/11 ("missing capsule" al pasar por personajes): en la rueda aun no se ha elegido el juego de
      // capsulas (Normal/Custom va despues) y la lista leida es la de la ficha, que en las plazas de pagina es la
      // de otro personaje. El combate decide con el juego elegido (tagteam_slots.cpp, rec+52): no anunciar "> 0".
      std::snprintf(text, sizeof(text), "%s", nombre(state.requested).c_str());
    } else {
      std::snprintf(text, sizeof(text), "%s > %s", nombre(state.requested).c_str(), nombre(result.applied).c_str());
    }
    // Segunda linea (una sola): el motivo si la forma pedida no se puede poner o, si se puede, el ki. Son
    // excluyentes: forms::Availability devuelve kOk justo cuando no hay motivo.
    char info[96] = "";
    if (result.reason == forms::Reason::kCapsule) {
      std::snprintf(info, sizeof(info), "%s", T::T("Equipa su cápsula", "Equip its capsule"));
    } else if (result.reason == forms::Reason::kSpecial) {
      std::snprintf(info, sizeof(info), "%s", T::T("No al inicio", "Not at start"));
    } else if (result.reason == forms::Reason::kCapsuleData) {
      std::snprintf(info, sizeof(info), "%s", T::T("Sin tabla", "No table"));
    } else if (result.reason != forms::Reason::kOk) {
      std::snprintf(info, sizeof(info), "%s", T::T("Sin modelo", "No model"));
    } else if (state.requested > 0 && state.requested < state.snapshot.count &&
               forms::Availability(state.snapshot, state.requested, false) == forms::Reason::kOk) {
      const int ki = state.snapshot.forms[size_t(state.requested)].required_ki_tenths;
      if (ki >= 0) std::snprintf(info, sizeof(info), "%s %.1f", T::T("Ki", "Ki"), double(ki) / 10.0);
    }
    if (dbz3::whatif::Rueda()) continue;   // What-If elige historia, no forma: el catalogo ocupa ese sitio
    if (!team) {
      // 28/12 (usuario: el rotulo en medio de la pantalla queda rarisimo): sin placa, bajo el nombre del personaje y solo
      // si hay algo elegido; los botones estan en la linea de ayuda de abajo (AyudaRueda).
      if (state.requested == 0 && result.applied == 0) continue;
      const float cx = side ? 1045.0f : 155.0f;
      S::MenuTextB3(dl, a.At(cx, 294.0f), 32 * a.s, text, result.valid, false, 290 * a.s);
      if (info[0]) S::MenuText(dl, a.At(cx, 324.0f), 23 * a.s, info, false, false, 290 * a.s);
      continue;
    }
    // Con tira de equipo: chip junto a la tira o bajo la franja del nombre,
    // como mucho 2 lineas (la caja no baja de la cabeza del retrato) y las mismas letras cortas.
    float cx = 0, cy = 0, w = 0;
    if (team && EnMarco(a)) {
      cx = side == 0 ? -126.0f : 1326.0f;
      cy = 136.0f;
      w = 144.0f;
    } else {
      ChipPos(side, team, cx, cy, w);
    }
    const bool dos = w < 180.0f;
    const float h = dos ? 64.0f : 30.0f, fila = 20.0f;   // sin tira: la caja acaba en y 335 (la cabeza, en ~338)
    const int extra = info[0] ? 1 : 0;
    Chip(dl, a.At(cx - w * 0.5f, cy - h * 0.5f), a.At(cx + w * 0.5f, cy + h * 0.5f + extra * fila), a.s);
    const float gh = 24 * a.s, pad = 6 * a.s;
    const float gw = S::Glyph(nullptr, "LT", ImVec2(), gh);
    if (dos) {
      S::MenuText(dl, a.At(cx, cy - 14), 21 * a.s, text, result.valid, false, (w - 12) * a.s);
      const ImVec2 c2 = a.At(cx, cy + 15);
      S::Glyph(dl, "LT", ImVec2(c2.x - gw - 3 * pad, c2.y), gh);
      S::Glyph(dl, "RT", ImVec2(c2.x + 3 * pad, c2.y), gh);
    } else {
      const ImVec2 c = a.At(cx, cy), l = a.At(cx - w * 0.5f, cy), r = a.At(cx + w * 0.5f, cy);
      S::Glyph(dl, "LT", ImVec2(l.x + pad, c.y), gh);
      S::Glyph(dl, "RT", ImVec2(r.x - pad - gw, c.y), gh);
      S::MenuText(dl, c, 22 * a.s, text, result.valid, false, (r.x - l.x) - 2 * (gw + 2 * pad));
    }
    if (info[0]) S::MenuText(dl, a.At(cx, cy + h * 0.5f + fila * 0.5f - 2), 19 * a.s, info, false, false, (w - 12) * a.s);
  }
}

TagTeamPanel::TagTeamPanel(rex::ui::ImGuiDrawer* drawer)
    : ImGuiDialog(drawer) {}

TagTeamPanel::~TagTeamPanel() {
  forms::FlushPreferences();
  if (blocked_) {
    if (auto* in = Input()) in->RemoveUIInputBlocker();
  }
}

uint16_t TagTeamPanel::Pad() {
  if (!g_pad_pending.exchange(true)) {
    dbz3::launcher::DeferUi([]() {
      uint16_t b = 0;
      if (auto* in = Input()) {
        rex::input::X_INPUT_STATE st = {};
        if (in->GetStateForUI(0, &st) == 0) {
          b = static_cast<uint16_t>(st.gamepad.buttons);
          const int ly = int16_t(st.gamepad.thumb_ly);   // la palanca tambien mueve el cursor
          if (ly > 16000) b |= kUp;
          if (ly < -16000) b |= kDown;
          const int lx = int16_t(st.gamepad.thumb_lx);   // idem a los lados (editor de colores del select)
          if (lx > 16000) b |= 0x0008;
          if (lx < -16000) b |= 0x0004;
        }
      }
      g_pad = b;
      g_pad_pending = false;
    });
  }
  const uint16_t b = g_pad.load();
  const uint16_t pressed = b & ~last_buttons_;
  last_buttons_ = b;
  return pressed;
}

void TagTeamPanel::DrawMenu(ImGuiIO& io, uint16_t pressed) {
  // el A que abre la pantalla (y cualquier boton aun pulsado) no cuenta hasta soltarlo todo: con solo
  // un plazo, la primera vez elegia 1P VS COM solo (el mando llega tarde)
  if (wait_release_) {
    if (g_pad.load() == 0 && Now() - g_opened_at.load() > 0.3) wait_release_ = false;
    pressed = 0;
  }
  const bool coop_on = REXCVAR_GET(dbz3_tag_coop);
  const char* rows[] = {"1P VS COM", "1P VS 2P", "COM VS COM", T::T("2P COOPERATIVO", "2P COOP")};
  const char* help[] = {
      T::T("Tu equipo contra el del ordenador. Eliges los dos equipos en la rueda de personajes.",
           "Your team against the computer's. You pick both teams on the character wheel."),
      T::T("Dos jugadores, cada uno elige su equipo en la rueda.", "Two players, each picks a team on the wheel."),
      T::T("Mira un combate entre dos equipos que eliges tu.", "Watch two teams of your choice fight."),
      g_format.load() >= 3   // CoopPad: los miembros se alternan entre los dos mandos
          ? T::T("Dos mandos en el mismo equipo contra el ordenador: el mando 1 lleva a los luchadores impares y el 2 a los pares.",
                 "Two controllers on the same team against the computer: controller 1 has the odd fighters, controller 2 the even ones.")
          : T::T("Dos mandos en el mismo equipo contra el ordenador: cada uno lleva a su luchador y SELECT releva.",
                 "Two controllers on the same team against the computer: each one controls their fighter and SELECT switches.")};
  const int kRows = coop_on ? 4 : 3;
  constexpr uint16_t kLeft = 0x0004, kRight = 0x0008, kLb = 0x0100, kRb = 0x0200;
  if (row_ >= kRows) row_ = 0;   // el ajuste del coop se puede apagar entre visitas
  if (pressed & kLb) g_presupuesto = (g_presupuesto.load() + kNumPresupuestos - 1) % kNumPresupuestos;
  if (pressed & kRb) g_presupuesto = (g_presupuesto.load() + 1) % kNumPresupuestos;
  if (pressed & kUp) row_ = (row_ + kRows - 1) % kRows;
  if (pressed & kDown) row_ = (row_ + 1) % kRows;
  // La rejilla se puede alternar en caliente desde la propia selección Tag Team:
  // el límite de formatos se recalcula cada cuadro y g_format nunca queda fuera
  // de rango (en plena partida 3 VS 3 / 5 VS 5 se conserva Need() y no se
  // huérfanan los miembros ya elegidos en g_picks).
  const int kNumFormats = rueda_alt::Activa() ? 5 : 4;
  const int paso = int(bool(pressed & kRight)) - int(bool(pressed & kLeft));
  g_format = FormatoTag(g_format.load(), row_, paso, kNumFormats);
  if (pressed & (kB | kY)) g_wanted = false;
  // 1P VS 2P (y el cooperativo) salen en gris en el Duelo sin mando 2: el piloto pulsaria A sin fin
  const bool no_pad2 = (row_ == 1 || row_ == 3) && !Pad2Connected();
  if (no_pad2) pressed &= uint16_t(~kA);
  if ((pressed & kA) && !AnotherRoadOpen()) {
    g_wanted = false;
    ResetPicks();
    g_mode = row_;
    dbz3::tag::SetComSide(0, row_ == 2);   // 1P VS COM: el lado 2; COM VS COM: los dos
    dbz3::tag::SetComSide(1, row_ != 1 && row_ != 3);
    dbz3::tag::SetCoop(row_ == 3);         // TAG05: los dos mandos llevan el equipo del lado 1
    g_team_mode = true;
    g_after_battle = false;
    // Duelo: 1P VS COM, 1P VS 2P, COM VS 2P, COM VS COM. El cooperativo usa 1P VS COM (rival con IA).
    const int duel_row = row_ == 0 ? 0 : row_ == 1 ? 1 : row_ == 2 ? 3 : 0;
    g_native_path = dbz3::tag::NativeEnter(duel_row);
    if (g_native_path.load()) {
      g_entering_at = Now();
      g_entering = true;
    } else {   // EU: el piloto recorre los menus por debajo del negro
      StartGate(Gate::kToWheel);
      if (PilotReady()) PilotToDuel(duel_row);
    }
  }

  // Como el Duelo: fondo del juego, cinta con el titulo, marco con las filas del juego y los
  // anfitriones (dos Kaio del menu de Duelo, sacados del juego) que hablan por turnos en el bocadillo.
  const S::Area a = S::GameArea(io);
  auto* dl = ImGui::GetForegroundDrawList();
  const float t = float(dbz3::RelojT(ImGui::GetTime()));
  // el anfitrion de la izquierda habla en las filas 1 y 3, la de la derecha en la 2 (el pico va hacia quien habla)
  const bool right = row_ == 1;
  // HUECOS (11/11): fondo propio del modo si un pack lo trae (pack_hub: ui_ingame/hub/fondo_tagteam); sin el, el del Duelo
  S::Backdrop(dl, a, S::Img("hub/fondo_tagteam") ? "hub/fondo_tagteam" : "fondo_duelo");
  S::Host(dl, a, "anfitrion_tagteam_a", -68, 262, false);   // donde esta en el Duelo (medido)
  S::Host(dl, a, "anfitrion_tagteam_b", 800, 540, true);
  S::Sides(dl, a);
  if (S::Img("beta")) S::BannerBeta(dl, a, "Tag Team", "titulo_tagteam");
  else S::Banner(dl, a, T::T("Por equipos (beta)", "Tag Team (beta)"));
  const float fila = kRows > 3 ? 70.0f : 82.0f;
  const ImVec2 f0 = a.At(330, 170), f1 = a.At(870, 170 + fila * kRows + 20);
  S::Frame(dl, f0, f1, a.s);
  // las filas son las del Duelo (data_usi 2055, "filas_vs"): 1P VS COM, 1P VS 2P y COM VS COM
  const S::Pic native_rows = S::Img("filas_vs");
  constexpr ImVec4 kRowSrc[] = {ImVec4(52, 9, 338, 54), ImVec4(53, 69, 297, 114), ImVec4(3, 189, 339, 234)};
  for (int i = 0; i < kRows; ++i) {
    const ImVec2 r0(f0.x, f0.y + (10 + fila * i) * a.s), r1(f1.x, r0.y + (fila - 2) * a.s);
    const ImVec2 c((r0.x + r1.x) * 0.5f, (r0.y + r1.y) * 0.5f);
    const bool disabled = (i == 1 || i == 3) && !Pad2Connected();
    if (i == row_ && !disabled) S::Highlight(dl, r0, r1, t);
    if (native_rows && i < 3) {
      const ImVec4 src = kRowSrc[i];
      const float h = 54 * a.s, w = (src.z - src.x) * h / (src.w - src.y);
      S::DrawPic(dl, native_rows, ImVec2(c.x - w * 0.5f, c.y - h * 0.5f), ImVec2(c.x + w * 0.5f, c.y + h * 0.5f), src,
                 disabled ? IM_COL32(70, 82, 120, 200) : i == row_ ? IM_COL32_WHITE : IM_COL32(105, 135, 150, 255));
    } else {
      S::MenuText(dl, c, 56 * a.s, rows[i], i == row_ && !disabled, disabled);
    }
  }
  // formato: izquierda/derecha, con las flechas del juego
  const ImVec2 g0 = a.At(430, 480), g1 = a.At(770, 548);
  S::Frame(dl, g0, g1, a.s);
  S::MenuText(dl, ImVec2((g0.x + g1.x) * 0.5f, (g0.y + g1.y) * 0.5f), 50 * a.s, kFormats[g_format.load()], true, false);
  S::Arrows(dl, ImVec2(g0.x - 18 * a.s, g0.y), ImVec2(g1.x + 18 * a.s, g1.y), 46 * a.s, t);
  {   // duelo por puntos (LB/RB), bajo el formato
    const int tope = kPresupuestos[g_presupuesto.load()];
    char pts[96];
    if (tope > 0) std::snprintf(pts, sizeof(pts), T::T("Puntos por equipo: %d", "Points per team: %d"), tope);
    else std::snprintf(pts, sizeof(pts), "%s", T::T("Puntos: libre", "Points: free"));
    S::HelpLine(dl, a.At(600, 580), 40 * a.s, {{"LB", ""}, {"RB", pts}});   // el boton o la tecla del aparato en uso
  }
  std::string text = no_pad2 ? T::T("Conecta un segundo mando para jugar en este modo.",
                                     "Connect a second controller to play this mode.")
                             : help[row_];
  text += '\n';
  text += g_format.load() >= 3
              ? T::T("SELECT cambia al siguiente luchador y SELECT + L al que va después.",
                     "SELECT switches to the next fighter, SELECT + L to the one after.")
              : T::T("SELECT cambia al compañero. Izquierda/derecha: formato.",
                     "SELECT switches to your partner. Left/right: format.");
  if (kPresupuestos[g_presupuesto.load()] > 0) {
    text += '\n';
    text += T::T("Duelo por puntos: cada luchador cuesta de 1 a 5 según su fuerza.",
                 "Points duel: each fighter costs 1 to 5 by strength.");
  }
  S::Speech(dl, a.At(200, 615), a.At(840, 845), a.s, text.c_str(), right ? 0.92f : 0.12f);
  S::HelpLine(dl, a.At(600, 868), 40 * a.s, {{"A", T::T("Aceptar", "OK")}, {"B", T::T("Atras", "Back")}});
}

// Sobre la rueda del juego: la tira de cada lado (casillas numeradas, como Tenkaichi 3).
void TagTeamPanel::DrawPicking(ImGuiIO& io) {
  std::array<std::vector<int>, 2> picks;
  std::array<bool, 2> done;
  Notice notice;
  {
    std::lock_guard<std::mutex> lock(g_mu);
    picks = g_picks;
    done = g_done;
    notice = g_notice;
  }
  const S::Area a = S::GameArea(io);
  auto* dl = ImGui::GetForegroundDrawList();
  const float t = float(dbz3::RelojT(ImGui::GetTime()));
  const int mode = g_mode.load();
  const int cur = mode == 1 ? -1 : (done[0] ? 1 : 0);
  const float since = float(Now() - notice.at);
  // la bandeja "Custom Tray" de Edit Skills (abierta de verdad, no solo resaltada: WheelTray) y las pantallas 5-7
  // tapan esa mitad: ni tira ni ayuda encima de ellas (US y EU: WheelTray ya va en las dos, tagteam.cpp).
  auto skills_open = [](int k) { return dbz3::tag::WheelMenu(k) >= 5 || dbz3::tag::WheelTray(k); };
  const bool skills = skills_open(0) || skills_open(1);
  for (int side = 0; side < 2; ++side) {
    const int need = Need(side);
    if (need < 2 || skills_open(side)) continue;
    std::vector<std::string> names;
    std::vector<ImTextureID> faces;
    for (int id : picks[size_t(side)]) {
      names.push_back(Name(id));
      faces.push_back(FaceOf(id));
    }
    const bool active = !done[size_t(side)] && (cur < 0 || cur == side);
    const bool marco = EnMarco(a);
    if (marco)
      S::TeamColumn(dl, side == 0 ? a.At(-168, 215) : a.At(1368, 215), a.s, side == 1, need, names, faces, active,
                    done[size_t(side)], t);
    else
      S::TeamStrip(dl, side == 0 ? a.At(30, 285) : a.At(1170, 285), a.s, side == 1, need, names, faces, active,
                   done[size_t(side)], t);
    // (25/10, usuario: lo de encima del luchador era demasiado intrusivo) sin rotulo "1P 0/2": las casillas ya dicen
    // cuantos lleva y el "1P"/"COM" lo pone el juego encima del nombre. Con tope de puntos, los puntos en letra pequena
    // tras las pestanas de la tira; el aviso de lo ultimo que paso, 3,5 s sobre la propia tira
    const float sw = StripW(need);
    const float lcx = marco ? -126.0f : 30.0f + sw * 0.5f, scx = side == 0 ? lcx : 1200.0f - lcx;
    // rotulo y aviso solo con la rueda de ese lado eligiendo: debajo sale el menu de capsulas del juego
    const bool browsing = dbz3_select_now_ms() - dbz3_select_browse_ms(side) < 300;
    if (const int tope = kPresupuestos[g_presupuesto.load()]; tope > 0 && !done[size_t(side)] && browsing) {
      char pts[64];
      std::snprintf(pts, sizeof(pts), T::T("%d/%d puntos", "%d/%d points"), Puntos(picks[size_t(side)]), tope);
      const float x0 = marco ? -196.0f : 30.0f + sw + 8.0f, x1 = marco ? -56.0f : 346.0f;
      const float pcx = side == 0 ? (x0 + x1) * 0.5f : 1200.0f - (x0 + x1) * 0.5f;
      S::MenuText(dl, a.At(pcx, marco ? 200 : 296), 18 * a.s, pts, active, !active, (x1 - x0) * a.s);
    }
    if (browsing && notice.side == side && notice.what != Event::kNone && since < 3.5f) {
      const char* msg = notice.what == Event::kPoints ? T::T("No quedan puntos para ese", "Not enough points for that one")
                        : notice.what == Event::kRepeated ? T::T("Ya esta en el equipo", "Already in the team")
                        : notice.what == Event::kRemoved ? T::T("Quitado", "Removed")
                                                         : T::T("Anadido", "Added");
      const float mw = marco ? 144.0f : std::max(sw, 200.0f);
      // DS138: "No quedan puntos para ese" mide hasta 35 caracteres (pt); en el chip de 200 u se encogia a
      // ~10 u. Si no cabe, dos lineas (chip mas alto) a 20 u en vez de una linea ilegible.
      std::string n1, n2;
      PartirEnDos(msg, 22 * a.s, (mw - 12) * a.s, n1, n2);
      const float nh = n2.empty() ? 34.0f : 54.0f;
      Chip(dl, a.At(scx - mw * 0.5f, 349 - nh * 0.5f), a.At(scx + mw * 0.5f, 349 + nh * 0.5f), a.s);
      const bool on = notice.what != Event::kRepeated && notice.what != Event::kPoints;
      if (n2.empty()) {
        S::MenuText(dl, a.At(scx, 349), 22 * a.s, n1.c_str(), on, false, (mw - 12) * a.s);
      } else {
        S::MenuText(dl, a.At(scx, 338), 20 * a.s, n1.c_str(), on, false, (mw - 12) * a.s);
        S::MenuText(dl, a.At(scx, 362), 20 * a.s, n2.c_str(), on, false, (mw - 12) * a.s);
      }
    }
  }
  // ayuda segun el momento: de quien es el turno y que hace cada boton
  std::string who;
  if (cur >= 0 && !done[size_t(cur)]) {
    who = cur == 0 ? T::T("Elige tu equipo", "Pick your team") : T::T("Elige el equipo rival", "Pick the rival team");
  } else if (cur < 0) {
    who = T::T("Cada jugador elige su equipo", "Each player picks a team");
  }
  if (skills) return;
  if (!who.empty()) S::MenuText(dl, a.At(600, 563), 26 * a.s, who.c_str(), true, false, 260 * a.s);
  S::HelpLine(dl, a.At(600, 875), 40 * a.s,
              {{"A", T::T("Añadir", "Add")}, {"Y", T::T("Quitar el último", "Remove last")}});
}

// Botones de la rueda clasica en una sola linea al pie, como la ayuda del juego: pagina, forma y rejilla. Nada flotando
// sobre los retratos (28/12, usuario). Dos ruedas: hueco central bajo el VS; una rueda: bajo el panel de la derecha.
void AyudaRueda(ImGuiIO& io, bool paginas) {
  char intervalo[48] = "";
  std::vector<std::pair<const char*, const char*>> ayuda;
  if (paginas) {
    int desde, hasta, total;
    dbz3::roster::DynamicRosterRange(desde, hasta, total);
    std::snprintf(intervalo, sizeof(intervalo), "%d–%d / %d", desde, hasta, total);
    ayuda.push_back({"LB", ""});
    ayuda.push_back({"RB", intervalo});
  }
  const int side = dbz3_select_browse_ms(1) > dbz3_select_browse_ms(0) ? 1 : 0;
  const auto formas = forms::Copy(side).snapshot;
  if (FormSelectOn() && forms::CountValid(formas) && formas.count > 1) {
    ayuda.push_back({"LT", ""});
    ayuda.push_back({"RT", T::T("Forma", "Form")});
  }
  if (rueda_alt::g_ofrece_rejilla) ayuda.push_back({"R3", rueda_alt::EtiquetaRejilla()});
  if (ayuda.empty()) return;
  const S::Area area = S::GameArea(io);
  const bool dos = GameScreen() == kDuelScreen || g_team_mode.load();
  // con equipo, la fila de abajo es la de Añadir / Quitar
  const ImVec2 pos = dos ? area.At(600.0f, g_team_mode.load() ? 838.0f : 868.0f) : area.At(896.0f, 878.0f);
  S::HelpLine(ImGui::GetForegroundDrawList(), pos, 32 * area.s, ayuda);
}

// Ficha de un compañero con el marco propio (assets_propios/png/tagteam -> res/ingame_ui/tt_*.png; 864x132 =
// 3x de 288x44, el origen p0 de la ficha cae en (14,2) del marco). Por debajo la cara del marcador del juego
// (ventana 0..64 x 1..39) y por encima el nombre, la vida (surco 70..248 x 25..34), el boton y el aviso de
// relevo. Sin los PNG, false (se dibuja la ficha de game_style).
bool NativeCard(ImDrawList* dl, ImVec2 p0, float s, bool mirror, int id, ImTextureID face, float hp, bool down, const char* button,
                int swap, float t) {
  const S::Pic frame = S::Img(down ? "tt_ficha_ko" : "tt_ficha");
  if (!frame) return false;
  auto X = [&](float dx) { return mirror ? p0.x - dx * s : p0.x + dx * s; };
  auto Box = [&](float x0, float y0, float x1, float y1, ImVec2* a, ImVec2* b) {
    *a = ImVec2(std::min(X(x0), X(x1)), p0.y + y0 * s);
    *b = ImVec2(std::max(X(x0), X(x1)), p0.y + y1 * s);
  };
  ImVec2 a, b;
  Box(0, 1, 64, 39, &a, &b);
  // el hueco de la cara es transparente en el PNG: mismo azul (o gris) que el resto del marco
  const ImU32 f0 = down ? IM_COL32(83, 83, 92, 255) : IM_COL32(58, 98, 183, 255);
  const ImU32 f1 = down ? IM_COL32(40, 40, 48, 255) : IM_COL32(19, 44, 118, 255);
  dl->AddRectFilledMultiColor(a, b, f0, f0, f1, f1);
  S::DibujarCara(dl, face, a, b, mirror, down ? IM_COL32(110, 110, 120, 255) : IM_COL32_WHITE);
  Box(-14, -2, 274, 42, &a, &b);
  S::DrawPic(dl, frame, a, b, ImVec4(0, 0, 0, 0), IM_COL32_WHITE, mirror);
  Box(70, 25, 248, 34, &a, &b);
  dl->AddRectFilled(a, b, IM_COL32(10, 15, 30, 255));
  if (down) {
    S::MenuText(dl, ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f), 16 * s, "KO", false, true);
  } else {
    const float len = (b.x - a.x) * std::clamp(hp, 0.0f, 1.0f);
    const ImVec2 f0 = mirror ? ImVec2(b.x - len, a.y) : a, f1 = mirror ? b : ImVec2(a.x + len, b.y);
    const ImU32 col = hp > 0.5f ? IM_COL32(70, 230, 60, 255) : hp > 0.25f ? IM_COL32(240, 210, 40, 255)
                                                                         : IM_COL32(240, 70, 40, 255);
    dl->AddRectFilledMultiColor(f0, f1, col, col, IM_COL32(20, 110, 20, 255), IM_COL32(20, 110, 20, 255));
  }
  Box(70, 2, 248, 23, &a, &b);
  // nombre: como mucho el hueco de la ficha (70..248) aunque el idioma o un mod lo alargue
  S::MenuText(dl, ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f), 19 * s, Name(id).c_str(), !down, down,
              (b.x - a.x) * 0.94f);
  float x = 280;   // fuera de la ficha: aviso de relevo y boton
  if (swap) {
    const S::Pic icon = S::Img(swap > 0 ? "tt_swap_listo" : "tt_swap_espera");
    if (icon) {
      const float alpha = swap > 0 ? 0.6f + 0.4f * std::sin(t * 6.0f) : 0.8f;
      Box(x, 0, x + 40, 40, &a, &b);
      S::DrawPic(dl, icon, a, b, ImVec4(0, 0, 0, 0), IM_COL32(255, 255, 255, int(alpha * 255)));
      x += 44;
    }
  }
  if (button && !down) {
    const float gh = 34 * s, gw = S::Glyph(nullptr, button, ImVec2(), gh);
    S::Glyph(dl, button, ImVec2(mirror ? X(x) - gw : X(x), p0.y + 20 * s), gh);
  }
  return true;
}

// En combate: fichas de los compañeros bajo el marcador de cada jugador (P1 izquierda, P2
// derecha). El marcador del juego ocupa x 15..540 / 660..1185, y 50..160 del area 4:3. Solo con el
// marcador a la vista (no en la presentacion ni el READY). DS138: 174 (no 168) para dejar 10 u de
// margen seguro bajo la curva del marcador nativo (medido hasta ~164).
void DrawTeamHud(ImGuiIO& io) {
  const S::Area a = S::GameArea(io);
  auto* dl = ImGui::GetForegroundDrawList();
  const float t = float(dbz3::RelojT(ImGui::GetTime()));
  for (int p = 0; p < 2; ++p) {
    const dbz3::tag::HudSide h = dbz3::tag::Hud(p);
    if (h.n < 2) continue;
    // la hoja que pone el marcador del juego (traje) y la forma de cada uno. Se piden ya en la presentacion: leerlas
    // en el primer cuadro del combate daria un tiron
    std::array<ImTextureID, 5> caras{};
    for (int k = 0; k < h.n && k < 5; ++k) caras[size_t(k)] = S::CaraHoja(h.cara[k], h.forma[k]).tex;
    if (!h.shown || !dbz3::combate::HudNativoVisible()) continue;   // Dragon Rush, definitivas...: el juego quita su marcador
    float y = 174;
    int alive_seen = 0;
    for (int s = 1; s < h.n; ++s) {   // en el orden del relevo
      const int k = (h.active + s) % h.n;
      const int orden = h.down[k] ? -1 : alive_seen++;
      const char* button = !h.manual || h.switching ? nullptr :
          orden == 0 ? "BACK" : orden == 1 ? "BACK+LB" : nullptr;
      const ImVec2 p0 = p == 0 ? a.At(40, y) : a.At(1160, y);
      const int swap = h.switching ? (k == h.target ? -1 : 0) :
          h.manual && orden == 0 ? (h.refused || !h.ready ? -1 : 1) : 0;
      if (!NativeCard(dl, p0, a.s, p == 1, h.ids[k], caras[size_t(k)], h.hp[k], h.down[k], button, swap, t)) {
        const bool grey = h.down[k] || (h.refused && std::fmod(t * 8.0f, 2.0f) < 1.0f);
        S::PartnerCard(dl, p0, a.s, p == 1, Name(h.ids[k]).c_str(), caras[size_t(k)], h.hp[k], grey, button,
                       h.switching && k == h.target, t);
      }
      y += 48;
    }
  }
}

void TagTeamPanel::OnDraw(ImGuiIO& io) {
  const bool another_road_open = AnotherRoadOpen();
  if (another_road_open) g_wanted = false;   // Descarta peticiones anteriores al cambio de pantalla.
  if (dbz3::GameDimmed() || dbz3::OverlayOpen()) {
    rueda_alt::Tick(io, false);
    escenario_alt::Tick(io, false);
    return;
  }
  const bool battle = dbz3::tag::InBattle();
  const bool rejilla = rueda_alt::Tick(io, !battle && !Online() &&
      !g_wanted.load() && !ColorPanelActive());
  if (escenario_alt::Tick(io, !battle && !Online() && !pilot::Busy() && !g_wanted.load())) return;
  if (battle || !dbz3_select_live()) forms::FlushPreferences();
  const auto preference_error = forms::PreferenceError();
  if (!preference_error.empty() && !battle && dbz3_select_live()) {
    S::MenuText(ImGui::GetForegroundDrawList(), S::GameArea(io).At(600, 810), 22 * S::GameArea(io).s,
                T::T("Preferencias de formas no guardadas", "Form preferences not saved"), false, false,
                900 * S::GameArea(io).s);
  }
  if (battle) DrawTeamHud(io);
  if (g_team_mode.load()) {
    if (battle) {
      g_after_battle = true;
    } else if (GameScreen() == kMainScreen && !dbz3::ingame::pilot::Busy() && !g_entering.load()) {
      g_team_mode = false;                 // fuera del modo Tag Team: el Duelo vuelve a ser normal
      dbz3::tag::NativeEnd();
      ResetPicks();
      dbz3::tag::SetComSide(0, false);
      dbz3::tag::SetComSide(1, false);
      dbz3::tag::SetCoop(false);
    } else if (g_after_battle.load() && dbz3_select_live()) {
      g_after_battle = false;              // otra eleccion tras el combate: equipos nuevos
      ResetPicks();
    }
    if (!rejilla && !battle && dbz3_select_live()) DrawPicking(io);
  }
  if (!rejilla && !battle && dbz3_select_live() && !dbz3_select_to_stage() && !dbz3::ingame::pilot::Busy() && FormSelectOn()) DrawFormPick(io, g_team_mode.load());
  if (GameScreen() == kMainScreen && !Online()) {   // fuera de los combates (historias incluidas); online lo hace FormPickPad
    g_start_form[0] = 0;
    g_start_form[1] = 0;
  }
  // la pantalla HUB abierta: TAG TEAM no se pinta encima; una peticion que llega con ella abierta (X en el menu
  // principal) se descarta. La del propio HUB cierra antes su pantalla (hub_menu.cpp, Launch), de ahi el margen.
  const auto hub = dbz3::hub::Snapshot();
  const bool hub_screen = hub.menu && hub.open;   // (X no la cierra: sigue abierta detras, 'other')
  if (hub_screen && g_wanted.load() && Now() - g_opened_at.load() > 0.15) g_wanted = false;
  const bool show = g_wanted.load() && !another_road_open && !battle && !dbz3::ingame::pilot::Busy() && !hub_screen;
  auto* in = Input();
  if (show != blocked_ && in) {
    if (show) in->AddUIInputBlocker(); else in->RemoveUIInputBlocker();
    blocked_ = show;
  }
  if (show && !shown_) wait_release_ = true;
  shown_ = show;
  if (show) {
    DrawMenu(io, Pad());
  } else {   // editor de colores del traje (LB en la rueda): E1, color_panel.cpp
    const bool sel = !rejilla && !battle && dbz3_select_live() && !Online() && !dbz3::whatif::Rueda() && !dbz3::ingame::pilot::Busy();
    // online: L1/R1 van por el mando comun y cambian la pagina en los dos PC a la vez (netplay_hooks.cpp); aqui solo el rotulo
    if (!battle && dbz3_select_live() && !dbz3_select_to_stage() && Online() && !dbz3::ingame::pilot::Busy() && dbz3::roster::DynamicRosterPageCount() > 1) {
      AyudaRueda(io, true);
    }
    uint16_t pressed = 0;
    if (sel || ColorPanelActive()) {
      pressed = Pad();
      const int side = dbz3_select_browse_ms(1) > dbz3_select_browse_ms(0) ? 1 : 0;
      // Local: el cursor recorre el elenco completo. R3/Tab conserva el acceso directo.
      if (sel && !dbz3_select_to_stage()) AyudaRueda(io, false);
      ColorPanelTick(io, pressed, sel, forms::Copy(side).snapshot.id);
    }
  }
  if (g_entering.load()) {   // via nativa: TAG TEAM funde a negro con el juego mientras su menu sale
    const double age = Now() - g_entering_at;
    if (GameScreen() != kMainScreen || age > 5.0) {
      g_entering = false;
    } else if (!show) {
      DrawMenu(io, 0);
      const float alpha = std::clamp(float(age / kGameFade), 0.0f, 1.0f);
      ImGui::GetForegroundDrawList()->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, int(alpha * 255)));
    }
  }

  // de la rueda al menu de Duelo en modo Tag Team (Y sin miembros): de vuelta a TAG TEAM por debajo
  const double now = Now();
  if (dbz3_select_live()) g_live_at = now;
  const bool duel_menu = g_team_mode.load() && !g_native_path.load() && !battle && GameScreen() == kDuelScreen && !dbz3_select_live() &&
                         !dbz3_select_to_stage() && !dbz3::ingame::pilot::Busy() && g_gate.load() == Gate::kNone;
  if (!duel_menu) {
    g_duel_at = 0;
  } else if (g_duel_at == 0) {
    g_duel_at = now;
  } else if (now - g_live_at < 4.0 && now - g_duel_at > 0.3) {
    StartGate(Gate::kToPanel);
    using namespace dbz3::ingame::pilot;
    Run({PressToLeave(kY, kDuelScreen), WaitScreen(kMainScreen)});
  }
  const Gate gate = g_gate.load();
  if (gate == Gate::kNone) return;
  const double age = now - g_gate_at;
  if (!dbz3::ingame::pilot::Busy() && g_gate_out == 0) {
    if (gate == Gate::kToWheel ? dbz3_select_live() : GameScreen() == kMainScreen) {
      if (gate == Gate::kToPanel) TagTeamOpen();
      g_gate_out = now;
    } else if (age > 1.0) {   // el piloto no llego (o el jugador pulso atras): se ve donde este
      g_gate_out = now;
    }
  }
  float alpha = std::clamp(float(age / 0.25), 0.0f, 1.0f);
  if (g_gate_out > 0) alpha = std::min(alpha, 1.0f - std::clamp(float((now - g_gate_out) / 0.4), 0.0f, 1.0f));
  if (gate == Gate::kToWheel && age < 0.25) DrawMenu(io, 0);   // la pantalla TAG TEAM funde a negro
  ImGui::GetForegroundDrawList()->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, int(alpha * 255)));
  if (g_gate_out > 0 && now - g_gate_out >= 0.4) g_gate = Gate::kNone;
}

const std::vector<int>& TeamFighterIds() {
  static const std::vector<int> ids = [] {
    std::vector<int> v;
    for (const auto& f : kFighters) v.push_back(f.id);
    return v;
  }();
  return ids;
}
std::string TeamFighterName(int id) { return Name(id); }
ImTextureID TeamFighterFace(int id) { return FaceOf(id); }

}  // namespace dbz3::ingame

#include "rueda_alt.inl"
#include "escenario_alt.inl"
