// dbz3 - Retos de rol del HUB (fichas 23-28 de studies/11_vision_futura y lo que faltaba de la 03):
//   Simulacion (3 dias de entrenar/explorar/descansar y un jefe), Supervivencia con tienda (vida que se arrastra,
//   Zenie de la partida y tienda entre combates), Modo Heroe (3 variantes de Goku, 2 tecnicas a elegir y una mision),
//   Torres del Tiempo (torre de la semana y 2 fijas: 3 encuentros con tiempo y un modificador), Abyss (3 pisos y 3
//   cartas de mejora tras cada uno), Kumite de jefes (armadura con hueco castigable, golpes duros, aguantar) y Torneo
//   de 4 (cuadro propio con 3 bots).
// Selector: las entradas Torre / Supervivencia / Kumite del HUB abren una lista con el reto clasico y los nuevos.
// Combates: modos.cpp (StartPropio, Continue, SetVida, SetReglas, SetSiguiente) sobre el conector de hub.cpp. Las
// pantallas las dibuja el panel de modos.cpp (Dibujar) con las piezas del juego (native_ui). Mientras tanto el juego no
// recibe el mando.
// Guardado: user_data/dbz3/rpg.toml (version 1; .tmp + rename, la anterior en .bak; roto: se aparta a .roto y se
// empieza de cero; version mas nueva: no se toca). Monedero de Zenie del HUB (premios de los retos) y la partida a
// medias de cada reto (se reanuda tal cual: semilla, eventos y vida). La partida del juego no se toca.
// US y EU (como modos.cpp). Docs: docs/14_frentes/rpg.md.
#include <imgui.h>

#include <rex/logging.h>
#include "heroe_puntos.h"

#include <toml++/toml.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "guest_region.h"
#include "ingame/game_style.h"
#include "launcher/i18n.h"
#include "launcher/settings.h"
#include "cinematica.h"
#include "escenarios.h"
#include "heroe_api.h"
#include "heroe_creador_3d.h"
#include "modos.h"
#include "roster_ext.h"
#include "mods.h"
#include "pasarela.h"
#include "rogue.h"   // ROG-02: cartas de Dragon Rogue
#include "tagteam.h"
#include "cac/cac.h"
#include "heroe_ui.h"   // studies 8 H3/H4: Create / Edit y Select Master al estilo UT
#include "heroe_ui_v2.h"   // HEROE-V04: kit del aspecto nuevo (HUD y resultado del Heroe, solo con dbz3_heroe_ui_nueva)

namespace dbz3::rpg {
namespace {
namespace M = dbz3::modos;
namespace S = dbz3::ingame::style;
using M::L;

constexpr uint16_t kUp = 0x0001, kDown = 0x0002, kLeft = 0x0004, kRight = 0x0008, kLb = 0x0100, kRb = 0x0200,
                   kStart = 0x0010, kA = 0x1000, kB = 0x2000, kX = 0x4000, kY = 0x8000;   // X/Y: moveset; Start: fichas (K)

uint32_t Hash(uint32_t a, uint32_t b) {   // mezcla entera (semilla, paso): lo mismo da lo mismo
  uint32_t h = a * 0x9E3779B1u ^ (b * 0x85EBCA6Bu + 0x7F4A7C15u);
  h ^= h >> 15;
  h *= 0x2C1B3C6Du;
  h ^= h >> 12;
  h *= 0x297A2D39u;
  h ^= h >> 15;
  return h;
}
std::string Num(int n) { return std::to_string(n); }

// ---- Catalogos ----
// Simulacion (23): jefe del dia 4 segun la semilla
constexpr int kSimJefes[] = {33, 40, 36};
constexpr int kSimDias = 3;
// Tienda (24): 5 rivales con mas vida cada vez; la vida del jugador se arrastra
constexpr int kTiendaRivales[] = {42, 18, 19, 21, 20};
constexpr int kZeniVictoria = 100, kZeniPerfecto = 50;
struct Articulo {
  int precio;
  const char* es;
  const char* en;
  const char* fr;
  const char* de;
  const char* it;
};
const Articulo kArticulos[] = {
    {60, "Cura: +1000 de vida", "Heal: +1000 health", "Soin : +1000 vie", "Heilung: +1000 Leben", "Cura: +1000 vita"},
    {80, "Fuerza: +25% de daño (próximo combate)", "Strength: +25% damage (next fight)",
     "Force : +25% de dégâts (prochain combat)", "Kraft: +25% Schaden (nächster Kampf)",
     "Forza: +25% di danni (prossimo incontro)"},
    {80, "Defensa: -25% de daño recibido (próximo combate)", "Defense: -25% damage taken (next fight)",
     "Défense : -25% de dégâts subis (prochain combat)", "Abwehr: -25% erlittener Schaden (nächster Kampf)",
     "Difesa: -25% di danni subiti (prossimo incontro)"},
};
// Heroe (25): la creacion (raza, cuerpo, traje, maestro) y sus reglas estan en heroe.cpp
}  // namespace
}  // namespace dbz3::rpg
namespace dbz3::pasarela {
int RangoMejora(const std::string& clave, int valor, int pe_por_paso, int pe_primera);   // pasarela.h (Escalafon)
}
namespace dbz3::heroe {   // heroe.cpp (creacion del heroe, estilo, sagas; con g_mu puesto)
void Leer(const toml::table& t);
void Escribir(std::ostream& o);
int Cuerpo();
int Traje();
int EstiloId();
int MovesetId();   // frente 10: donante del moveset (-1: el del estilo)
int Saga();
int Nivel();
int NivelAntes();   // antes de la ultima saga
int Vida(int estilo);
int CuerpoDe(int extra, int jugador);
int PH();                   // puntos de habilidad sin gastar
bool GastarPH(int rama);    // 0 vida (+100), 1 dano (+2%)
int MaestroDeSaga(int saga);
bool EsCombateMaestro(int saga, int k);
int MaestroEnCombate(int saga, int k);   // ID del maestro que entra de relevo, -1 si no
int Combates(int saga);                 // combates de la saga (res/heroe/sagas.toml)
std::string DetalleMaestros();          // pantalla de maestros: % y modificadores de cada uno
void Mover(int fila, int dir);
std::string Fila(int fila);
std::string Detalle();
std::string DetalleEstilo(int id);   // bonus y tecnicas del estilo (2 lineas)
std::string LineaNivel(int pendientes);   // "Nivel 2  XP 1/3" (+ los combates ganados de la saga en curso)
const char* NombreSaga(int saga, bool tramo);
const char* NombreSagaEnCurso();
std::string AvisoSiguienteSaga();
int EstiloVecino(int d);   // luchador del estilo elegido +- d (carrusel)
bool EsMaestro(int id);
void ElegirEstilo(int id);   // el estilo de la partida es el elegido
dbz3::modos::Reglas Reglas(int estilo, int extra, int traje);
void Mision(int saga, int k, int estilo, int cuerpo, int* rival, int* vida, int* escenario);
std::string MisionTexto(int saga, int k, int rival);
std::vector<std::string> SagaTextos(int saga, bool intro);
void EmpezarRun();
void FinRun(int ganados, bool victoria, int pendientes, int rival = -1, int forma = -1, int nivel_antes = 0);
void VictoriaRun(int rival, int forma);
void DuVictoria(int saga, int k);   // C3: combate de saga ganado en el mapa de Dragon Universe
bool ShenronAparece();
bool EsferasDevueltas();
bool ConsumirEsferas();
bool ConcederDeseo();
bool Rutas();
bool ColeccionVueltasOn();
bool RutaCompletada();
bool NuevaVueltaRuta();
bool EsferaMapaRuta(int evento);
bool ConfirmarDeseoHistoria(bool revivir);
void GuardarRutaActual();
int ResolverRuta();
int ElegirCamino(int t);
int Tramo();
bool DuDisponible();                 // C3: el Heroe puede entrar en Dragon Universe
void Sync(bool activo);
void Exportar(dbz3::cac::Heroe& h);   // heroe.cpp: el heroe actual pasa a su ficha (cac.toml)
void Importar(int slot);              // heroe.cpp: la ficha del slot pasa a ser el heroe actual
void ImportarProgreso(const dbz3::cac::Heroe& h);
// studies 8 H6: guion de cada combate (forma del rival, nota jefe/gigante/pierde/maestro) y epilogo
int TotalSagas();
bool EsUltimaSaga(int saga);
int FormaRival(int saga, int k, int rival);
std::string NotaCombate(int saga, int k);
std::string TextoJefe(int saga, int k);
std::vector<std::string> Epilogo();
void PruebaPerder(bool en_combate);   // DBZ3_TEST_HEROE_PERDER
void MigrarProgreso(int slot);        // studies 8 H1: progreso global -> ficha (una vez, progreso = 2)
void CargarProgreso(int slot);        // studies 8 H1: progreso de la ficha -> partida
}  // namespace dbz3::heroe
namespace dbz3::hub { bool RequestDu(int slot); void QueueSe(int id); }   // hub.cpp: abre Dragon Universe del Heroe sin su rueda de personajes
namespace dbz3::heroe_ui { bool Montando(); bool Ocupado(float* frac); }
namespace dbz3::heroe { bool SinConfirmar(); }   // heroe_ui.cpp
namespace dbz3::campaigns { bool DuCover(); bool WhatIfCargando(); }   // campaigns.cpp: tapa negra mientras se entra solo en DU
namespace dbz3::rpg {
void PedirReinicio();
namespace {
namespace M = dbz3::modos;
namespace S = dbz3::ingame::style;
namespace H = dbz3::heroe;
namespace T = dbz3::i18n;   // textos nuevos: T::T(es, en)
using M::L;
// Texto con solo es/en en el codigo (titulos de mision, nombres de torre): es y en tal cual; fr/de/it por
// i18n::T (clave = texto ingles en res/ingame_ui/i18n_modos.toml, o kTable por el espanol).
const char* Tr(const char* es, const char* en) {
  return !std::strcmp(dbz3::i18n::LangCode(), "es") ? es : dbz3::i18n::T(es, en);
}
const char* L7(const char* es, const char* en, const char* fr, const char* de, const char* it, const char* pt,
               const char* ja) {
  const char* c = dbz3::i18n::LangCode();
  if (!c) return en;
  if (c[0] == 'e' && c[1] == 's') return es;
  if (c[0] == 'f') return fr;
  if (c[0] == 'd') return de;
  if (c[0] == 'i') return it;
  if (c[0] == 'p') return pt;
  if (c[0] == 'j') return ja;
  return en;
}
// Heroe: sagas de 3 combates en heroe.cpp (Mision, MisionTexto)
// Torres del Tiempo (26): catalogo (version 1). La de la semana rota cada lunes (semana UTC); 0 y 1, siempre.
struct Torre {
  const char* es;
  const char* en;
  int rivales[3];
  int tiempo;
  M::Reglas reglas;
  int regen;
  const char* mod_es;
  const char* mod_en;
  const char* mod_fr;
  const char* mod_de;
  const char* mod_it;
};
M::Reglas R(int hecho, int recibido, int armadura, int ki) {
  M::Reglas r;
  r.dano_hecho = hecho;
  r.dano_recibido = recibido;
  r.armadura = armadura;
  r.ki_drena = ki;
  return r;
}
const Torre kTorres[] = {
    {"Torre Saiyan", "Saiyan Tower", {18, 19, 7}, 60, R(100, 100, 0, 4), 0, "Suelo que drena el ki",
     "Floor that drains ki", "Sol qui draine le ki", "Boden, der Ki entzieht", "Suolo che prosciuga il ki"},
    {"Torre Androide", "Android Tower", {29, 30, 33}, 90, R(100, 100, 0, 0), 20, "El rival se regenera",
     "The rival regenerates", "L'adversaire se régénère", "Der Gegner regeneriert sich", "L'avversario si rigenera"},
    {"Torre Ginyu", "Ginyu Tower", {21, 20, 27}, 75, R(100, 150, 0, 0), 0, "Golpes duros: +50% de daño recibido",
     "Hard hits: +50% damage taken", "Coups durs : +50% de dégâts subis", "Harte Treffer: +50% erlittener Schaden",
     "Colpi duri: +50% di danni subiti"},
    {"Torre Majin", "Majin Tower", {34, 35, 36}, 99, R(100, 100, 30, 0), 0, "Rivales blindados: reciben -30 % de daño",
     "Armored rivals: take -30% damage", "Adversaires blindés : subissent -30 % de dégâts", "Gepanzerte Gegner: erleiden -30 % Schaden",
     "Avversari corazzati: subiscono -30% di danni"},
};
constexpr int kNumTorres = int(std::size(kTorres));
int SemanaUtc() {   // PRUEBA: DBZ3_TEST_SEMANA=N simula otra semana (otra fecha)
  static const char* e = std::getenv("DBZ3_TEST_SEMANA");
  return e ? std::atoi(e) : int(std::time(nullptr) / (7 * 86400));
}
// Cambia cada semana (con el hash salian muchas semanas seguidas la misma: medido 2963-2968).
int TorreDeLaSemana(int semana) { return 2 + int(uint32_t(semana) % uint32_t(kNumTorres - 2)); }
// Abyss (27): 3 pisos (rival de cada piso por la semilla) y cartas de mejora
constexpr int kAbyssPisos[3][3] = {{42, 18, 21}, {19, 20, 28}, {33, 27, 36}};
struct Carta {
  int max;
  const char* es;
  const char* en;
  const char* fr;
  const char* de;
  const char* it;
};
const Carta kCartas[] = {
    {2, "Fuerza: +25% de daño", "Strength: +25% damage", "Force : +25% de dégâts", "Kraft: +25% Schaden",
     "Forza: +25% di danni"},
    {2, "Piel de acero: -25% de daño recibido", "Steel skin: -25% damage taken", "Peau d'acier : -25% de dégâts subis",
     "Stahlhaut: -25% erlittener Schaden", "Pelle d'acciaio: -25% di danni subiti"},
    {2, "Vitalidad: +1000 de vida máxima", "Vitality: +1000 max health", "Vitalité : +1000 vie max",
     "Vitalität: +1000 max. Leben", "Vitalità: +1000 vita massima"},
    {1, "Ki eterno: el ki se recarga solo", "Eternal ki: ki recharges by itself", "Ki éternel : le ki se recharge seul",
     "Ewiges Ki: Ki lädt sich selbst auf", "Ki eterno: il ki si ricarica da solo"},
    {1, "Cápsula Rage!!!: +28% de ataque", "Rage!!! capsule: +28% attack", "Capsule Rage!!! : +28% d'attaque",
     "Kapsel Rage!!!: +28% Angriff", "Capsula Rage!!!: +28% attacco"},
};
constexpr int kNumCartas = int(std::size(kCartas));
// Kumite de jefes (28): tres jefes de tamano normal, vida finita, armadura con un hueco de 3 s y golpes duros
struct Jefe {
  int id, vida, armadura, ventana, recibido, objetivo;
  float gigante;   // escala (escenarios.md R1: gigantes.cpp); el 2 es el jefe gigante, con tormenta (clima.cpp)
};
const Jefe kJefes[] = {{33, 5000, 50, 10, 150, 0, 0}, {40, 6000, 60, 8, 175, 0, 1.8f}, {36, 7000, 70, 12, 150, 45, 0}};

// Mision 100 (la idea de Tenkaichi 3, sin sus datos): 20 paginas de 5 misiones por sagas (11 sagas). Todas siguen el
// mismo patron con la dificultad de su pagina: 0 combate, 1 contrarreloj, 2 aguantar, 3 regla especial (rota cada
// pagina) y 4 Tag Team (tu y un aliado contra un equipo; SELECT releva) o, cada 5 paginas, supervivencia (3 seguidos
// con la misma vida). Rango S/A/B/C por la vida que queda; la pagina siguiente se abre con 3 misiones superadas.
struct PaginaM100 {
  int a, b, jefe, aliado;   // rivales (distintos: forman el equipo rival) y el aliado de la mision de equipo
};
const PaginaM100 kPaginas[] = {
    {42, 10, 18, 11}, {42, 19, 7, 10},  {42, 21, 20, 7},  {20, 7, 27, 11}, {21, 20, 27, 0},    // Saiyans, Namek
    {27, 42, 38, 0},  {32, 29, 30, 8},  {29, 30, 28, 11}, {43, 28, 33, 3}, {43, 30, 33, 3},     // Cooler, Androides, Cell
    {7, 0, 40, 8},    {14, 15, 4, 9},   {7, 42, 37, 16},  {37, 7, 34, 4},  {37, 34, 35, 6},     // Broly, Torneo, Majin
    {34, 4, 35, 6},   {35, 34, 36, 7},  {36, 14, 17, 0},  {40, 38, 41, 0}, {40, 36, 41, 7}};   // Buu, Uub, Omega
constexpr int kNumPaginas = int(std::size(kPaginas)), kNumMisiones = kNumPaginas * 5;
struct MisionM100 {
  std::vector<int> rivales;   // un combate por rival (supervivencia) o, con equipo, el equipo rival en uno
  bool equipo = false;
  int aliado = -1;            // companero del jugador (Tag Team)
  int vida = 0, tiempo = 0, regen = 0, objetivo = 0;
  float gigante = 0;
  M::Reglas reglas;
};
MisionM100 MisionDe(int n, int jugador) {
  n = std::clamp(n, 0, kNumMisiones - 1);
  const int pg = n / 5, m = n % 5;
  const PaginaM100& p = kPaginas[pg];
  MisionM100 x;
  x.vida = 1800 + 120 * pg;
  switch (m) {
    case 0: x.rivales = {p.a}; break;
    case 1:
      x.rivales = {p.b};
      x.tiempo = std::max(45, 99 - 3 * pg);
      break;
    case 2:
      x.rivales = {p.jefe};
      x.vida = 4000 + 100 * pg;
      x.objetivo = 40 + pg;
      x.reglas.dano_recibido = std::min(200, 125 + 5 * pg);
      break;
    case 3:
      x.rivales = {p.jefe};
      x.vida = 2600 + 120 * pg;
      if (pg % 4 == 0) x.reglas.ki_drena = 4;
      if (pg % 4 == 1) x.regen = 15 + pg;
      if (pg % 4 == 2) x.reglas.armadura = 30 + 2 * pg, x.reglas.ventana = 10;
      if (pg % 4 == 3) x.gigante = 1.6f;
      break;
    default:
      if (pg % 5 == 4) {   // supervivencia: los tres seguidos, la vida se arrastra
        x.rivales = {p.a, p.b, p.jefe};
        break;
      }
      x.equipo = true;
      x.rivales = pg >= 10 ? std::vector<int>{p.a, p.b, p.jefe} : std::vector<int>{p.a, p.jefe};
      x.aliado = p.aliado != jugador ? p.aliado : jugador != 0 ? 0 : 7;
      x.vida = 0;   // cada miembro con su vida normal
      break;
  }
  return x;
}
// Titulo propio de cada mision (es, en; fr/de/it en ingles, como las torres)
const char* const kTitulos[100][2] = {
    {"Semilla saiyan", "Saiyan seed"}, {"Calentamiento en Kame House", "Kame House warm-up"},
    {"El hermano perdido", "The lost brother"}, {"Cola de mono", "Monkey tail"},
    {"Alianza inesperada", "Unlikely alliance"}, {"Cosecha de Saibaman", "Saibaman harvest"},
    {"Nappa no espera", "Nappa won't wait"}, {"Más de 8000", "Over 8000"},
    {"Orgullo del príncipe", "Prince's pride"}, {"Defensa de la Tierra", "Earth's defense"},
    {"Exploradores de Namek", "Namek scouts"}, {"La pose de Recoome", "Recoome's pose"},
    {"Cambio de cuerpo", "Body change"}, {"Armadura de élite", "Elite armor"},
    {"Tregua en Namek", "Namek truce"}, {"Capitán sin fuerzas", "Captain down"},
    {"Príncipe traicionado", "Betrayed prince"}, {"El emperador del universo", "Emperor of the universe"},
    {"Transformación final", "Final transformation"}, {"Fusión namekiana", "Namekian fusion"},
    {"Fuerzas especiales", "Special forces"}, {"Cuenta atrás de Namek", "Namek countdown"},
    {"Cinco minutos", "Five minutes"}, {"Planeta en llamas", "Planet ablaze"},
    {"Leyenda dorada", "Golden legend"}, {"Venganza de familia", "Family revenge"},
    {"Escuadrón de Cooler", "Cooler's squadron"}, {"El hermano mayor", "The older brother"},
    {"Metal que se repara", "Self-repairing metal"}, {"Dinastía helada", "Frozen dynasty"},
    {"Laboratorio secreto", "Secret laboratory"}, {"Ruta de los androides", "Androids' road"},
    {"Gemelos sin piedad", "Ruthless twins"}, {"Blindaje de Gero", "Gero's plating"},
    {"Viajero del futuro", "Time traveler"}, {"El 17 al volante", "17 at the wheel"},
    {"Duelo en la isla", "Island duel"}, {"El gigante pacífico", "The gentle giant"},
    {"Androide colosal", "Colossal android"}, {"Rival a la altura", "A worthy rival"},
    {"Hijos de Cell", "Cell's children"}, {"Último aliento del 16", "16's last stand"},
    {"Los Juegos de Cell", "The Cell Games"}, {"Energía absorbida", "Absorbed energy"},
    {"Padre e hijo", "Father and son"}, {"Ring del torneo", "Tournament ring"},
    {"La que escapó", "The one who got away"}, {"Forma perfecta", "Perfect form"},
    {"Regeneración celular", "Cellular regeneration"}, {"El fin de los juegos", "End of the games"},
    {"Príncipe en guardia", "Prince on guard"}, {"Saiyan de clase baja", "Low-class Saiyan"},
    {"El saiyan legendario", "The legendary Saiyan"}, {"Furia sin límites", "Limitless fury"},
    {"Nuevo planeta Vegeta", "New Planet Vegeta"}, {"Campeón del mundo", "World champion"},
    {"La hija del campeón", "The champion's daughter"}, {"Héroe enmascarado", "Masked hero"},
    {"Estrella del torneo", "Tournament star"}, {"Final de exhibición", "Exhibition final"},
    {"Marca de Majin", "Majin mark"}, {"Guerreros de Babidi", "Babidi's warriors"},
    {"Rey de los demonios", "King of demons"}, {"Escupitajo de piedra", "Stone spit"},
    {"Guardianes del cosmos", "Guardians of the cosmos"}, {"Nave de Babidi", "Babidi's ship"},
    {"Sacrificio del príncipe", "Prince's sacrifice"}, {"El despertar de Buu", "Buu awakens"},
    {"Cuerpo de goma", "Rubber body"}, {"Poder místico", "Mystic power"},
    {"Ejército de Babidi", "Babidi's army"}, {"Golosinas para Buu", "Candy for Buu"},
    {"Mal en estado puro", "Pure evil"}, {"Piel de chicle", "Chewing-gum skin"},
    {"Noche sin fin", "Endless night"}, {"Buu bueno", "Good Buu"},
    {"Gohan absorbido", "Gohan absorbed"}, {"Habitación del Tiempo", "Time Chamber"},
    {"Monstruo colosal", "Colossal monster"}, {"Fusión fallida", "Failed fusion"},
    {"Por dentro de Buu", "Inside Buu"}, {"La mitad buena", "The good half"},
    {"Forma original", "Original form"}, {"Genkidama", "Spirit Bomb"},
    {"Últimos saiyans", "Last Saiyans"}, {"Reencarnación", "Reincarnation"},
    {"El salvador del mundo", "Savior of the world"}, {"Nuevo discípulo", "New disciple"},
    {"Talento oculto", "Hidden talent"}, {"Relevo generacional", "Next generation"},
    {"Furia de Broly", "Broly's rage"}, {"El regreso de Cooler", "Cooler returns"},
    {"Dragón de una estrella", "One-Star Dragon"}, {"Bolas de Dragón corruptas", "Corrupted Dragon Balls"},
    {"Energía negativa", "Negative energy"}, {"Último asalto", "Final assault"},
    {"Caos primigenio", "Primal chaos"}, {"El dragón definitivo", "The ultimate dragon"},
    {"Gigante de las sombras", "Shadow giant"}, {"Misión cumplida", "Mission complete"},
};
const char* TituloMision(int n) {
  const auto& t = kTitulos[std::clamp(n, 0, kNumMisiones - 1)];
  return Tr(t[0], t[1]);
}
const char* NombreMision(int n) {
  const int pg = n / 5, m = n % 5;
  switch (m) {
    case 0: return L("Combate", "Battle", "Combat", "Kampf", "Scontro");
    case 1: return L("Contrarreloj", "Time attack", "Contre la montre", "Zeitangriff", "Contro il tempo");
    case 2: return L("Aguanta", "Survive", "Tiens bon", "Durchhalten", "Resisti");
    case 3:
      switch (pg % 4) {
        case 0: return L("Ki que se agota", "Draining ki", "Ki qui s'épuise", "Schwindendes Ki", "Ki che si esaurisce");
        case 1: return L("Rival que se regenera", "Regenerating rival", "Adversaire qui se régénère",
                         "Gegner mit Regeneration", "Avversario che si rigenera");
        case 2: return L("Rival blindado", "Armored rival", "Adversaire blindé", "Gepanzerter Gegner", "Avversario corazzato");
        default: return L("Rival gigante", "Giant rival", "Adversaire géant", "Riesiger Gegner", "Avversario gigante");
      }
    default:
      return pg % 5 == 4 ? L("Supervivencia", "Survival", "Survie", "Überleben", "Sopravvivenza") : "Tag Team";
  }
}
std::string g_m100(kNumMisiones, '-');   // mejor rango de cada mision: - (sin superar), C, B, A, S
std::atomic<bool> g_equipos{false};      // la mision en curso lleva equipos (tagteam_slots.cpp no los borra)
std::atomic<bool> g_equipos_heroe{false};   // el combate del heroe lleva al maestro de relevo (Tag Team puntual)
bool PaginaAbierta(int pg) {   // con 3 misiones superadas se abre la siguiente (DBZ3_M100_TODO=1: todas abiertas)
  static const bool todo = std::getenv("DBZ3_M100_TODO") != nullptr;
  if (pg <= 0 || todo) return true;
  int n = 0;
  for (int k = 0; k < 5; ++k) n += g_m100[size_t((pg - 1) * 5 + k)] != '-';
  return n >= 3;
}
char RangoDe(int vida, int vida_max, int recibido) {   // por la vida que queda al acabar; Z = S sin recibir dano
  const int pc = vida * 100 / std::max(vida_max, 1);
  return pc >= 75 ? (recibido == 0 ? 'Z' : 'S') : pc >= 50 ? 'A' : pc >= 25 ? 'B' : 'C';
}

// ---- Partida a medias de cada reto y monedero (user_data/dbz3/rpg.toml) ----
struct Run {
  int modo = -1;   // M::Tipo (3-9); -1 = ninguna
  int jugador = 0, traje = 0;
  uint32_t semilla = 0;
  int ganados = 0;
  int vida = 3000, vida_max = 3000;
  int zeni = 0;           // Tienda: Zenie de la partida
  std::string eventos;    // Simulacion: E/X/D por dia; Abyss: cartas elegidas (0-4); Tienda: compras del combate
  int extra = 0;          // Heroe: variante; Torres: torre; Torneo: semifinal 2 ya jugada (1) y su ganador
  int tecnicas = 0;       // Heroe: mascara de kTecnicas
  int heroe_pendientes = 0;   // victorias de la version anterior, que aun no dieron XP, PH ni entreno
  int heroe_nivel_antes = 0;   // nivel del heroe al empezar la saga (para mostrar la subida aunque ocurra antes del ultimo combate)
  int bots[3] = {-1, -1, -1};   // Torneo de 4
  int finalista = -1;            // Torneo de 4: ganador de la semifinal 2
};
std::mutex g_mu;
std::map<int, Run> g_runs;   // por modo
int g_zeni = 0;              // monedero del HUB (premios)
bool g_rpg_principal_leido = false;
bool g_rpg_marcado = false;    // este saldo proviene de un escritor que conserva los recibos
bool g_saldo_leido = false;
bool g_aviso_saldo_legado = false;
int64_t g_recibo_anterior = 0; // testigo del respaldo inmediato al abrir un principal escrito por R1
struct PuntoMonedero {
  std::string ficha;
  int punto = 0, antes = 0, despues = 0, zeni = 0;
};
std::optional<PuntoMonedero> g_punto_monedero;
int64_t g_rogue_cobro = 0;    // ultimo movimiento Rogue conciliado con este monedero
int g_tienda_record = 0;     // mas Zenie sin gastar al acabar una partida de la Tienda
int g_heroe_variante = 0, g_heroe_tecnicas = 3;   // receta del heroe (la ultima elegida)
bool g_leido = false, g_solo_lectura = false;
bool g_cac_ok = false;   // cac.toml leido o creado (no de una version mas nueva): se puede guardar
std::atomic<int> g_premio{0};   // Premio() desde modos.cpp (con su candado): se suma aqui despues
int g_premio_m100 = 0;          // MODOS-04: premio pagado en la última Misión 100 (para enseñarlo en el resultado)
bool g_sim_guardada = false;    // MODOS-07: aviso de "Partida guardada" al salir de la Simulación con B

std::filesystem::path Ruta() { return dbz3::settings::UserDataRoot() / "rpg.toml"; }
std::filesystem::path CacRuta() { return dbz3::settings::UserDataRoot() / "cac.toml"; }

bool Leer(const std::filesystem::path& p, bool* protegida) {
  std::error_code ec;
  const auto tam = std::filesystem::file_size(p, ec);
  if (ec == std::errc::no_such_file_or_directory) return false;
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  if (!ec && f && tam) ss << f.rdbuf();
  if (ec || !f || ss.view().size() != tam) {
    *protegida = true;
    return false;
  }
  try {
    const toml::table t = toml::parse(ss.str());
    const int64_t v = t["version"].value_or(int64_t(0));
    if (v > 1) {   // de una version mas nueva del port: no se reinterpreta ni se pisa
      *protegida = true;
      return false;
    }
    if (v != 1) return false;
    const auto cobro = t["rogue_cobro"].value_exact<int64_t>();
    if (t.contains("rogue_cobro") && (!cobro || *cobro <= 0)) {
      REXLOG_WARN("dbz3 rpg: {}: formato incorrecto del recibo de Dragon Rogue", p.filename().string());
      return false;
    }
    const auto* sello = t["rogue_recibos"].as_array();
    const auto saldo = t["zeni"].value_exact<int64_t>();
    if (t.contains("rogue_recibos") &&
        (!sello || sello->size() != 3 || !saldo || *saldo < 0 || *saldo > 9999999 ||
         (*sello)[0].value_exact<int64_t>() != cobro.value_or(0) ||
         (*sello)[1].value_exact<int64_t>() != saldo ||
         (*sello)[2].value_exact<bool>() != t.contains("punto_monedero"))) {
      REXLOG_WARN("dbz3 rpg: {}: el monedero no coincide con los recibos guardados", p.filename().string());
      return false;
    }
    std::optional<PuntoMonedero> punto;
    if (t.contains("punto_monedero")) {
      const auto* x = t["punto_monedero"].as_table();
      if (!x || !sello) return false;
      const auto ficha = (*x)["ficha"].value_exact<std::string>();
      const auto n = (*x)["punto"].value_exact<int64_t>();
      const auto antes = (*x)["antes"].value_exact<int64_t>();
      const auto despues = (*x)["despues"].value_exact<int64_t>();
      const auto zeni_punto = (*x)["zeni"].value_exact<int64_t>();
      if (!ficha || ficha->empty() || !n || *n < 1 || *n > H::puntos::kMax ||
          !antes || *antes < 0 || !despues || *despues > 15 || *despues <= *antes ||
          !zeni_punto || *zeni_punto < -9999999 || *zeni_punto > 9999999 || !*zeni_punto ||
          !t["zeni"].is_integer()) return false;
      punto = PuntoMonedero{*ficha, int(*n), int(*antes), int(*despues), int(*zeni_punto)};
    }
    g_punto_monedero = std::move(punto);
    g_rogue_cobro = cobro.value_or(0);
    g_rpg_marcado = sello != nullptr;
    g_saldo_leido = saldo && *saldo >= 0 && *saldo <= 9999999;
    g_zeni = int(std::clamp(t["zeni"].value_or(int64_t(0)), int64_t(0), int64_t(9999999)));
    g_tienda_record = int(t["tienda_record"].value_or(int64_t(0)));
    g_heroe_variante = std::clamp(int(t["heroe_variante"].value_or(int64_t(0))), 0, 2);
    g_heroe_tecnicas = int(t["heroe_tecnicas"].value_or(int64_t(3))) & 7;
    H::Leer(t);
    g_m100 = t["mision100"].value_or(std::string());
    g_m100.resize(size_t(kNumMisiones), '-');
    for (char& c : g_m100)   // MODOS 11/11: una letra que no es rango dejaba la mision sin poder mejorar (find = npos)
      if (std::string_view("-CBASZ").find(c) == std::string_view::npos) c = '-';
    g_runs.clear();
    if (const toml::array* a = t["partida"].as_array()) {
      for (const toml::node& n : *a) {
        const toml::table* x = n.as_table();
        if (!x) continue;
        Run r;
        auto i = [&](const char* k, int d) { return int((*x)[k].value_or(int64_t(d))); };
        r.modo = i("modo", -1);
        r.jugador = i("jugador", 0);
        r.traje = i("traje", 0);
        r.semilla = uint32_t((*x)["semilla"].value_or(int64_t(0)));
        r.ganados = i("ganados", 0);
        if (r.modo == M::kHeroe) {
          r.heroe_pendientes = std::clamp(i("heroe_pendientes", r.ganados), 0, std::max(0, r.ganados));
          r.heroe_nivel_antes = std::max(i("heroe_nivel_antes", 0), 0);
        }
        r.vida_max = std::clamp(i("vida_max", 3000), 1, 7000);
        r.vida = std::clamp(i("vida", r.vida_max), 1, r.vida_max);
        r.zeni = std::max(i("zeni", 0), 0);
        r.eventos = (*x)["eventos"].value_or(std::string());
        r.extra = i("extra", 0);
        r.tecnicas = i("tecnicas", 0);
        r.finalista = i("finalista", -1);
        if (const toml::array* b = (*x)["bots"].as_array()) {
          for (size_t k = 0; k < 3 && k < b->size(); ++k) r.bots[k] = int((*b)[k].value_or(int64_t(-1)));
        }
        if (r.modo == M::kMision) r.extra = std::clamp(r.extra, 0, kNumMisiones - 1);
        if (r.modo == M::kTorres) r.extra = std::clamp(r.extra, 0, kNumTorres - 1);
        if (r.modo > M::kKumite && r.modo < M::kTipos && r.ganados >= 0 && M::EsJugable(r.jugador)) g_runs[r.modo] = r;
      }
    }
    return true;
  } catch (const toml::parse_error& e) {
    REXLOG_WARN("dbz3 rpg: {}: TOML inválido en línea {}, columna {}",
                p.filename().string(), e.source().begin.line, e.source().begin.column);
    return false;
  }
}

void CargarRpg() {   // con g_mu (lo llama Cargar)
  const auto p = Ruta();
  bool protegida = false;
  if (Leer(p, &protegida)) {
    g_rpg_principal_leido = true;
    if (!g_rpg_marcado && !g_rogue_cobro) {
      auto bak = p;
      bak += ".bak";
      std::error_code ec;
      const auto tam = std::filesystem::file_size(bak, ec);
      if (!ec && tam <= 4 * 1024 * 1024) {
        try {
          const auto copia = toml::parse_file(bak.string());
          if (copia["version"].value_exact<int64_t>() == 1 && copia["zeni"].is_integer())
            g_recibo_anterior = copia["rogue_cobro"].value_exact<int64_t>().value_or(0);
        } catch (const toml::parse_error&) {
          // Un respaldo ilegible no demuestra que se aplicara el movimiento.
        }
      }
    }
    return;
  }
  if (protegida) {
    g_solo_lectura = true;
    REXLOG_WARN("dbz3 rpg: {} no se pudo leer completo o pertenece a una version posterior", p.string());
    return;
  }
  std::error_code ec;
  if (std::filesystem::exists(p, ec)) {
    auto roto = p;
    roto += ".roto";
    for (int i = 1; std::filesystem::exists(roto, ec); ++i) {
      roto = p;
      roto += ".roto." + std::to_string(i);
    }
    if (!ec) std::filesystem::rename(p, roto, ec);
    if (!ec) REXLOG_WARN("dbz3 rpg: guardado dañado apartado en {}", roto.filename().string());
  }
  if (ec) {
    g_solo_lectura = true;
    return;
  }
  if (Leer(p.string() + ".bak", &protegida)) REXLOG_WARN("dbz3 rpg: se usa la copia de seguridad {}.bak", p.string());
  if (protegida) g_solo_lectura = true;
}

// Fichas de heroe (cac.toml): van despues de rpg.toml y hub_heroe.toml; el heroe de la partida es el de la ficha
// activa. Primera vez (sin cac.toml): el heroe que ya hay pasa a ser la ficha 1, las partidas antiguas no cambian.
void CargarCac() {   // con g_mu
  // Catalogo real de piezas CaC (cuerpo/cara/pelo/ropa/color/voz/aura). Antes no se llamaba nunca y el
  // juego usaba el respaldo de 20 entradas: cara/ropa quedaban en 0..1 y el TOML de piezas no llegaba.
  for (const std::filesystem::path& cat : {dbz3::settings::UserDataRoot() / "heroe" / "piezas_cac.toml",
                                           dbz3::ModsRoot().parent_path() / "res" / "heroe" / "piezas_cac.toml",
                                           dbz3::ModsRoot().parent_path() / "mod center hd" / "cac" / "piezas_cac.toml"}) {
    std::error_code ec;
    if (std::filesystem::exists(cat, ec)) {
      dbz3::cac::CargarCatalogo(cat.string());
      break;
    }
  }
  const auto p = CacRuta();
  const std::string ruta = p.string();
  std::error_code ec;
  if (dbz3::cac::Leer(ruta)) {
    g_cac_ok = true;
    // studies 8 H1: el progreso (nivel, exp, saga, PH, maestros, entrenamiento) vive en cada ficha. Una sola vez
    // (ficha 1 sin `progreso = 2`): el progreso global de rpg.toml + hub_heroe.toml pasa a la ficha 1; las demas
    // fichas sin marca empiezan de cero. Despues manda la ficha activa.
    bool migrado = false;
    // el progreso global era el de la ficha activa: va a ella, no siempre a la 1 (si no, la activa saldria a cero)
    const int activa = dbz3::cac::SlotActivo();
    for (int i = 0; i < dbz3::cac::NumSlots(); ++i) {
      dbz3::cac::Heroe& f = dbz3::cac::SlotEditable(i);
      if (f.progreso == dbz3::cac::kProgresoFicha) continue;
      if (i == activa) {
        H::MigrarProgreso(i);
      } else {
        f.progreso = dbz3::cac::kProgresoFicha;   // sin progreso propio: de cero
      }
      migrado = true;
    }
    if (migrado) dbz3::cac::Guardar(ruta);
    H::Importar(dbz3::cac::SlotActivo());   // G06a: restaurar también cuerpo/apariencia de la ficha, no solo XP
    H::CargarProgreso(dbz3::cac::SlotActivo());
    return;
  }
  if (std::filesystem::exists(p, ec)) {   // de una version mas nueva: no se usa ni se pisa
    REXLOG_WARN("dbz3 rpg: {} es de una version mas nueva: no se toca", ruta);
    return;
  }
  H::Exportar(dbz3::cac::SlotEditable(0));   // sin cac.toml: el heroe y su progreso pasan a la ficha 1
  // La ausencia de cac.toml por sí sola puede ser una migración. Ante una
  // partida, un respaldo o un error de acceso conservar el aspecto anterior.
  bool primera = !g_solo_lectura && !ec;
  for (const auto& partida : {p, Ruta(), p.parent_path() / "hub_heroe.toml"}) {
    for (const auto* suf : {"", ".bak", ".roto", ".v1.bak"}) {
      auto ruta_previa = partida;
      ruta_previa += suf;
      if (std::filesystem::exists(ruta_previa, ec) || ec) primera = false;
    }
  }
  if (primera) H::PrimeraFichaPropia();
  REXLOG_INFO("dbz3 heroe: sin cac.toml: el heroe actual y su progreso pasan a la ficha 1 (progreso = 2)");
  H::CargarProgreso(0);   // las pruebas fijan su progreso tambien sin cac.toml; sin ellas no cambia nada
  g_cac_ok = dbz3::cac::Guardar(ruta);
}

void Cargar() {   // con g_mu, una vez
  if (g_leido) return;
  g_leido = true;
  CargarRpg();
  g_runs.erase(M::kRogue);   // ROG-01: la partida de Dragon Rogue vive en rogue.toml (rogue.cpp), no en rpg.toml
  dbz3::rogue::ConfirmarCobro(g_rogue_cobro);
  if (dbz3::rogue::Partida p; dbz3::rogue::LeerPartida(&p)) {
    Run r;
    r.modo = M::kRogue;
    r.jugador = p.jugador;
    r.traje = p.traje;
    r.semilla = p.semilla;
    r.ganados = p.ganados;
    r.vida = p.vida;
    r.vida_max = p.vida_max;
    g_runs[M::kRogue] = r;
  }
  CargarCac();
}

// El recibo del punto se decide consultando el progreso guardado en la ficha.
std::optional<int> ImportePuntoGuardado(const PuntoMonedero& p) {
  if (!g_cac_ok) return std::nullopt;
  const dbz3::cac::Heroe* ficha = nullptr;
  for (int i = 0; i < dbz3::cac::NumSlots(); ++i) {
    const auto& h = dbz3::cac::Slot(i);
    if (h.id == p.ficha) ficha = &h;
  }
  for (const auto& h : dbz3::cac::Archivados())
    if (h.id == p.ficha) ficha = &h;
  if (!ficha) return std::nullopt;

  char prefijo[16];
  std::snprintf(prefijo, sizeof prefijo, "pts_%02d_", (p.punto - 1) / 32);
  const std::string_view pre(prefijo);
  int estado = 0;
  for (const auto& s : ficha->desbloqueos) {
    if (!s.starts_with(pre) || s.size() != pre.size() + 32) continue;
    const char c = s[pre.size() + size_t((p.punto - 1) % 32)];
    if (c >= '0' && c <= '9') estado = c - '0';
    else if (c >= 'a' && c <= 'f') estado = c - 'a' + 10;
    else return std::nullopt;
  }
  if (estado == p.antes) return 0;
  if (estado == p.despues) return p.zeni;
  return std::nullopt;
}

dbz3::rogue::Conciliacion CobrosMonedero() {
  const auto cobros = dbz3::rogue::ConciliarMonedero(g_rogue_cobro, g_rpg_marcado, g_recibo_anterior,
                                                    g_rpg_principal_leido, g_saldo_leido);
  if (cobros.legado_apartado) g_aviso_saldo_legado = true;
  return cobros;
}

bool GuardarRpg(bool resolver_punto = true, int premio = 0) {
  if (g_solo_lectura) return false;
  const auto cobros = CobrosMonedero();
  if (cobros.dudosa) return false;
  int zeni = g_zeni;
  auto aplicado = g_rogue_cobro;
  if (resolver_punto && g_punto_monedero) {
    const auto importe = ImportePuntoGuardado(*g_punto_monedero);
    if (!importe || zeni + *importe < 0) return false;
    zeni = std::min(zeni + *importe, 9999999);
  }
  for (const auto& cobro : cobros.movimientos) {
    if (zeni + cobro.zeni < 0) return false;
    zeni = std::min(zeni + cobro.zeni, 9999999);
    aplicado = cobro.numero;
  }
  if (cobros.por_apartar.numero) {
    if (!dbz3::rogue::ApartarCobroLegado(cobros.por_apartar)) return false;
    g_aviso_saldo_legado = true;
  }
  zeni += std::min(premio, 9999999 - zeni);
  std::ostringstream o;
  o << "# Retos de rol del HUB (src/rpg.cpp): monedero de Zenie y partidas a medias. No editar con el juego abierto.\n"
       "version = 1\nzeni = "
    << zeni << "\ntienda_record = " << g_tienda_record << "\nheroe_variante = " << g_heroe_variante
    << "\nheroe_tecnicas = " << g_heroe_tecnicas << "\n";
  if (aplicado) o << "rogue_cobro = " << aplicado << "\n";
  const bool hay_punto = !resolver_punto && g_punto_monedero.has_value();
  if (hay_punto) {
    const auto& p = *g_punto_monedero;
    o << "punto_monedero = { ficha = " << toml::value<std::string>(p.ficha) << ", punto = " << p.punto
      << ", antes = " << p.antes << ", despues = " << p.despues << ", zeni = " << p.zeni << " }\n";
  }
  o << "rogue_recibos = [" << aplicado << ", " << zeni << ", " << (hay_punto ? "true" : "false") << "]\n";
  H::Escribir(o);
  o << "mision100 = " << toml::value<std::string>(g_m100) << "\n";
  for (const auto& [modo, r] : g_runs) {
    if (modo == M::kRogue) continue;   // ROG-01: en rogue.toml
    o << "\n[[partida]]\nmodo = " << r.modo << "\njugador = " << r.jugador << "\ntraje = " << r.traje
      << "\nsemilla = " << r.semilla << "\nganados = " << r.ganados << "\nvida = " << r.vida << "\nvida_max = "
      << r.vida_max << "\nzeni = " << r.zeni << "\neventos = " << toml::value<std::string>(r.eventos)
      << "\nextra = " << r.extra << "\ntecnicas = " << r.tecnicas << "\nbots = [" << r.bots[0] << ", " << r.bots[1]
      << ", " << r.bots[2] << "]\nfinalista = " << r.finalista << "\n";
    if (modo == M::kHeroe)
      o << "heroe_pendientes = " << r.heroe_pendientes << "\nheroe_nivel_antes = " << r.heroe_nivel_antes << "\n";
  }
  std::error_code ec;
  const auto p = Ruta();
  std::filesystem::create_directories(p.parent_path(), ec);
  const std::filesystem::path tmp = p.string() + ".tmp", bak = p.string() + ".bak";
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    f << o.str();
    f.close();
    if (!f) {
      REXLOG_WARN("dbz3 rpg: no se puede escribir {}", tmp.string());
      return false;
    }
  }
  if (std::filesystem::exists(p, ec) && g_recibo_anterior <= g_rogue_cobro) {
    auto copia_tmp = bak;
    copia_tmp += ".tmp";
    std::filesystem::copy_file(p, copia_tmp, std::filesystem::copy_options::overwrite_existing, ec);
    if (!ec) std::filesystem::rename(copia_tmp, bak, ec);
  }
  if (!ec) std::filesystem::rename(tmp, p, ec);
  if (ec) {
    REXLOG_WARN("dbz3 rpg: no se puede guardar {} ({})", p.string(), ec.message());
    return false;
  }
  g_zeni = zeni;
  g_saldo_leido = true;
  g_rogue_cobro = aplicado;
  g_rpg_principal_leido = true;
  g_rpg_marcado = true;
  g_recibo_anterior = 0;
  if (resolver_punto) g_punto_monedero.reset();
  if (!cobros.movimientos.empty()) dbz3::rogue::ConfirmarCobro(aplicado);
  return true;
}

bool PrepararMonedero() {
  if (g_solo_lectura) return false;
  const auto cobros = CobrosMonedero();
  if (cobros.dudosa) return false;
  return (g_rpg_marcado && cobros.movimientos.empty() && !g_punto_monedero) || GuardarRpg();
}

bool GuardarFicha() {
  if (g_cac_ok) {   // la ficha activa de cac.toml = el heroe de la partida
    H::Exportar(dbz3::cac::SlotEditable(dbz3::cac::SlotActivo()));
    const auto& ficha = dbz3::cac::Slot(dbz3::cac::SlotActivo());
    if (ficha.desbloqueos.size() > 256 || std::any_of(ficha.desbloqueos.begin(), ficha.desbloqueos.end(),
        [](const std::string& id) { return id.size() >= 48; })) {
      REXLOG_WARN("dbz3 heroe: ficha sin espacio para confirmar el evento; se conserva el guardado anterior");
      return false;
    }
    if (!dbz3::cac::Guardar(CacRuta().string())) {
      REXLOG_WARN("dbz3 heroe: no se puede guardar la ficha; evento no confirmado: {}", CacRuta().string());
      return false;
    }
  }
  return g_cac_ok;
}

bool Guardar() {   // el resultado confirma la ficha; el monedero tiene su propio resultado
  if (const auto it = g_runs.find(M::kRogue); it != g_runs.end()) {
    const Run& x = it->second;
    const dbz3::rogue::Partida p{x.jugador, x.traje, x.semilla, x.ganados, x.vida, x.vida_max};
    dbz3::rogue::GuardarPartida(&p);
  }
  if (g_cac_ok && !GuardarFicha()) return false;
  GuardarRpg();
  return g_cac_ok;
}

// ---- Simulacion (23): el estado sale de la semilla y los eventos (lo mismo da lo mismo) ----
struct Sim {
  int dia = 1;              // 1-3; 4 = toca el jefe
  int vida = 3000, vida_max = 3000;
  int fuerza = 0, fatiga = 0;
  std::vector<int> caps;    // capsulas encontradas (equipo de la partida, no de la del juego)
  std::string ultimo_es, ultimo_en, ultimo_fr, ultimo_de, ultimo_it;   // lo que paso el ultimo dia
};
Sim SimDe(const Run& r) {
  Sim s;
  for (const char e : r.eventos) {
    const uint32_t roll = Hash(r.semilla, uint32_t(s.dia)) % 4;
    if (e == 'E') {   // entrenar: +15% de dano, una de fatiga y -300 de vida
      s.fuerza += 15;
      s.fatiga += 1;
      s.vida = std::max(1, s.vida - 300);
      s.ultimo_es = "Entrenamiento duro: +15% de daño, +1 de fatiga.";
      s.ultimo_en = "Hard training: +15% damage, +1 fatigue.";
      s.ultimo_fr = "Entraînement intense : +15% de dégâts, +1 de fatigue.";
      s.ultimo_de = "Hartes Training: +15% Schaden, +1 Erschöpfung.";
      s.ultimo_it = "Allenamento duro: +15% di danni, +1 di fatica.";
    } else if (e == 'X') {   // explorar: tirada con la semilla de la partida
      if (roll == 0) {
        s.caps.push_back(366);
        s.ultimo_es = "Has encontrado la cápsula Potential (+24% de ataque en el combate).";
        s.ultimo_en = "You found the Potential capsule (+24% attack in the fight).";
        s.ultimo_fr = "Tu as trouvé la capsule Potential (+24% d'attaque au combat).";
        s.ultimo_de = "Du hast die Kapsel Potential gefunden (+24% Angriff im Kampf).";
        s.ultimo_it = "Hai trovato la capsula Potential (+24% di attacco nell'incontro).";
      } else if (roll == 1) {
        s.vida_max = std::min(7000, s.vida_max + 500);
        s.vida = std::min(s.vida_max, s.vida + 500);
        s.ultimo_es = "Has encontrado una alubia mágica: +500 de vida máxima.";
        s.ultimo_en = "You found a magic bean: +500 max health.";
        s.ultimo_fr = "Tu as trouvé un haricot magique : +500 vie max.";
        s.ultimo_de = "Du hast eine magische Bohne gefunden: +500 max. Leben.";
        s.ultimo_it = "Hai trovato un fagiolo magico: +500 vita massima.";
      } else if (roll == 2) {
        s.vida = std::max(1, s.vida - 500);
        s.ultimo_es = "¡Una emboscada! Pierdes 500 de vida.";
        s.ultimo_en = "An ambush! You lose 500 health.";
        s.ultimo_fr = "Une embuscade ! Tu perds 500 de vie.";
        s.ultimo_de = "Ein Hinterhalt! Du verlierst 500 Leben.";
        s.ultimo_it = "Un'imboscata! Perdi 500 di vita.";
      } else {
        s.caps.push_back(382);
        s.ultimo_es = "Has encontrado la cápsula Spirit!! (+20% de defensa un rato).";
        s.ultimo_en = "You found the Spirit!! capsule (+20% defense for a while).";
        s.ultimo_fr = "Tu as trouvé la capsule Spirit!! (+20% de défense un moment).";
        s.ultimo_de = "Du hast die Kapsel Spirit!! gefunden (+20% Abwehr für eine Weile).";
        s.ultimo_it = "Hai trovato la capsula Spirit!! (+20% di difesa per un po').";
      }
    } else {   // descansar: +1500 de vida (sin pasar del maximo) y sin fatiga
      s.vida = std::min(s.vida_max, s.vida + 1500);
      s.fatiga = 0;
      s.ultimo_es = "Has descansado: +1500 de vida y sin fatiga.";
      s.ultimo_en = "You rested: +1500 health and no fatigue.";
      s.ultimo_fr = "Tu t'es reposé : +1500 vie et plus de fatigue.";
      s.ultimo_de = "Du hast dich ausgeruht: +1500 Leben und keine Erschöpfung.";
      s.ultimo_it = "Ti sei riposato: +1500 vita e niente fatica.";
    }
    ++s.dia;
  }
  return s;
}

// ---- Abyss (27): cartas elegidas (eventos) y oferta de cada piso (de la semilla: no cambia al reabrir) ----
struct Abyss {
  int stacks[kNumCartas] = {};
};
Abyss AbyssDe(const Run& r) {
  Abyss a;
  for (const char c : r.eventos) {
    if (c >= '0' && c < '0' + kNumCartas) ++a.stacks[c - '0'];
  }
  return a;
}
std::vector<int> Oferta(const Run& r, int piso) {   // hasta 3 cartas que aun no estan al maximo
  const Abyss a = AbyssDe(r);
  std::vector<int> v;
  for (int k = 0; k < kNumCartas; ++k) {
    if (a.stacks[k] < kCartas[k].max) v.push_back(k);
  }
  for (int i = int(v.size()) - 1; i > 0; --i) {
    std::swap(v[size_t(i)], v[Hash(r.semilla + uint32_t(piso), uint32_t(i)) % uint32_t(i + 1)]);
  }
  if (v.size() > 3) v.resize(3);
  return v;
}

// Reglas del combate siguiente de una partida (con g_mu).
M::Reglas ReglasDe(const Run& r) {
  M::Reglas g;
  if (r.modo == M::kSimulacion) {
    const Sim s = SimDe(r);
    g.dano_hecho = 100 + s.fuerza;
    g.dano_recibido = 100 + 10 * s.fatiga;   // la fatiga se paga en el combate
    g.ncaps = int(std::min<size_t>(s.caps.size(), 7));
    for (int i = 0; i < g.ncaps; ++i) g.caps[i] = s.caps[size_t(i)];
  } else if (r.modo == M::kTienda) {
    if (r.eventos.find('1') != std::string::npos) g.dano_hecho = 125;
    if (r.eventos.find('2') != std::string::npos) g.dano_recibido = 75;
  } else if (r.modo == M::kHeroe) {   // heroe.cpp: bonus y tecnicas del maestro (extra) para ese cuerpo
    g = H::Reglas(r.jugador, r.extra, r.traje);
  } else if (r.modo == M::kTorres) {
    g = kTorres[std::clamp(r.extra, 0, kNumTorres - 1)].reglas;
  } else if (r.modo == M::kAbyss) {
    const Abyss a = AbyssDe(r);
    g.dano_hecho = 100 + 25 * a.stacks[0];
    g.dano_recibido = 100 - 25 * a.stacks[1];
    if (a.stacks[3] > 0) g.ki_drena = -5;   // el ki sube un 5% del tope por segundo
    if (a.stacks[4] > 0) {
      g.ncaps = 1;
      g.caps[0] = 380;
    }
  } else if (r.modo == M::kRogue) {   // ROG-02: la suma de las cartas elegidas (rogue.cpp)
    g = dbz3::rogue::ReglasPartida(r.semilla, r.jugador, r.ganados);   // ROG-03: + jefe y tramo
  } else if (r.modo == M::kMision) {
    g = MisionDe(r.extra, r.jugador).reglas;
  } else if (r.modo == M::kJefes) {
    const Jefe& j = kJefes[std::clamp(r.ganados, 0, 2)];
    g.armadura = j.armadura;
    g.ventana = j.ventana;
    g.dano_recibido = j.recibido;
  }
  return g;
}

// studies 8 H6: lo que el guion de la saga (res/heroe/sagas.toml) pone en el combate k del heroe: la forma del rival
// (fusiones nativas de B3) y, con la nota "gigante", el rival a escala con el cielo oscuro. La escala 1.8 es la del
// jefe gigante del Kumite de jefes (kJefes, Omega; gigantes.cpp) [H]: no hay medida del Oozaru de B3 (no existe en B3).
constexpr float kEscalaGigante = 1.8f;
void GuionHeroe(int saga, int k, M::Pelea& p) {
  p.forma = H::FormaRival(saga, k, p.rival);
  if (H::NotaCombate(saga, k) == "gigante") {
    p.gigante = kEscalaGigante;
    p.clima = true;
  }
}

// Combates de una partida (para StartPropio; con g_mu).
std::vector<M::Pelea> PeleasDe(const Run& r) {
  std::vector<M::Pelea> v;
  auto add = [&v](int id, int vida, int esc, int tiempo = 0, int regen = 0, int objetivo = 0) {
    M::Pelea p;
    p.rival = id;
    p.vida = vida;
    p.escenario = esc;
    p.tiempo = tiempo;
    p.regen = regen;
    p.objetivo = objetivo;
    v.push_back(p);
  };
  switch (r.modo) {
    case M::kSimulacion: add(kSimJefes[r.semilla % 3], 4000, 6, 99); break;
    case M::kTienda:
      for (int k = 0; k < 5; ++k) add(kTiendaRivales[k], 1500 + 400 * k, k + 1);
      break;
    case M::kHeroe:
      for (int k = 0; k < H::Combates(r.tecnicas); ++k) {   // r.jugador = estilo, r.tecnicas = saga (heroe.cpp)
        int id = 0, vida = 0, esc = 0;
        H::Mision(r.tecnicas, k, r.jugador, H::CuerpoDe(r.extra, r.jugador), &id, &vida, &esc);
        add(id, vida, esc);
        GuionHeroe(r.tecnicas, k, v.back());
      }
      break;
    case M::kTorres: {
      const Torre& t = kTorres[std::clamp(r.extra, 0, kNumTorres - 1)];
      for (int k = 0; k < 3; ++k) add(t.rivales[k], 2000 + 500 * k, (r.extra * 3 + k) % 8, t.tiempo, t.regen);
      break;
    }
    case M::kAbyss:
      for (int k = 0; k < 3; ++k) add(kAbyssPisos[k][Hash(r.semilla, 100 + uint32_t(k)) % 3], 2000 + 1000 * k, 7 - k);
      break;
    case M::kRogue: return dbz3::rogue::Peleas(r.semilla, r.jugador);   // ROG-01: El Abismo sin fin
    case M::kJefes:
      for (int k = 0; k < 3; ++k) {
        add(kJefes[k].id, kJefes[k].vida, 3 + k, kJefes[k].objetivo ? 0 : 120, 0, kJefes[k].objetivo);
        v.back().gigante = kJefes[k].gigante;
        v.back().clima = kJefes[k].gigante > 0;
      }
      break;
    case M::kMision: {
      const MisionM100 x = MisionDe(r.extra, r.jugador);
      const size_t n = x.equipo ? 1 : x.rivales.size();
      for (size_t k = 0; k < n; ++k) {
        add(x.rivales[k], x.vida, (r.extra + int(k)) % 8, x.tiempo, x.regen, x.objetivo);
        v.back().gigante = x.gigante;
        v.back().clima = x.gigante > 0;
      }
      break;
    }
    case M::kTorneo4:   // semifinal contra el bot 1; la final contra quien gane la otra (SetSiguiente)
      add(r.bots[0], 3000, 0);
      add(r.finalista >= 0 ? r.finalista : r.bots[1], 3000, 0);
      break;
    default: break;
  }
  return v;
}

const char* Palabra(int modo) {
  switch (modo) {
    case M::kTienda: return L("Ronda", "Round", "Manche", "Runde", "Round");
    case M::kHeroe: return L("Misión", "Mission", "Mission", "Mission", "Missione");
    case M::kTorres:
    case M::kRogue:
    case M::kAbyss: return L("Piso", "Floor", "Étage", "Etage", "Piano");
    case M::kTorneo4: return L("Ronda", "Round", "Tour", "Runde", "Turno");
    case M::kMision: return L("Combate", "Fight", "Combat", "Kampf", "Incontro");
    default: return L("Jefe", "Boss", "Boss", "Boss", "Boss");
  }
}
int PremioDe(int modo, int extra = 0) {
  switch (modo) {
    case M::kMision: return 100 + 25 * (std::clamp(extra, 0, kNumMisiones - 1) / 5);
    case M::kSimulacion: return 500;
    case M::kHeroe: return 700;
    case M::kTorres: return 600;
    case M::kAbyss: return 800;
    case M::kJefes: return 1500;
    case M::kTorneo4: return 600;
    default: return 0;   // Tienda: su Zenie de la partida
  }
}

// ---- Pantallas ----
enum Vista { kCerrada, kSelector, kSimDia, kHeroeP, kTorresP, kCuadro, kMisionP, kHeroeCrear, kHeroeMaestro, kHeroeMoveset, kHeroeMapa, kHeroeLista, kHeroeHabitacion, kHeroeEvolucion, kHeroeColeccion, kHeroeIntro };
Vista g_vista = kCerrada;
std::atomic<long long> g_a_mapa_ms{0};   // hora en que se pidio el mapa de DU (0 = no se espera)
long long Ms() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
std::atomic<bool> g_hab_mapa{false};   // la Habitacion se abrio desde el mapa de DU: B la cierra y devuelve el mapa
bool g_hab = false;   // Habitacion (dbz3_heroe_habitacion): la pantalla en curso se abrio desde ella; al acabar vuelve a ella en vez de a la ficha
int g_entrada = 0, g_sel = 0, g_cursor = 0, g_cursor2 = 0;   // selector, pantallas, torre
int g_jugador = 0, g_traje = 0;
std::string g_aviso;          // lo que dice el bocadillo tras una accion
constexpr const char* kAvisoMontajeEs = "No se pudo preparar la historia. Pulsa A de nuevo para jugar solo las misiones.";
constexpr const char* kAvisoMontajeEn = "Could not prepare the story. Press A again to play missions only.";
std::string g_rango;          // rango del jugador (ficha 01), al abrir el selector
int g_reto_visto = -1;        // Estado::ganados ya contado (resultados)
bool g_fin = false;           // pantalla final de un reto propio
using RelojRogue = std::chrono::steady_clock;
struct EsperaGuardadoRogue {
  RelojRogue::time_point desde{}, reintento{};
  bool Activa() const { return desde != RelojRogue::time_point{}; }
  void Fallo(RelojRogue::time_point ahora) {
    if (!Activa()) desde = ahora;
    reintento = ahora + std::chrono::seconds(1);
  }
};
EsperaGuardadoRogue g_rogue_fin, g_rogue_entre;
bool g_fin_hecho = false;     // ... ya vista (hasta el siguiente StartPropio)
M::Estado g_fin_st;           // ... su estado
Run g_fin_run;
std::string g_fin_texto;
// studies 8 H6: pantalla final del heroe tras completar una saga: primero su cierre (y el epilogo tras la ultima)
std::vector<std::string> g_fin_cierre;
bool g_fin_avisado = false;   // SONIDO48: aviso de nivel/recompensa ya pedido en este resultado
int g_fin_pagina = 1, g_fin_saga = 0;
bool g_fin_epilogo = false, g_fin_pierde = false, g_fin_cierre_dicho = false;
int g_pagina = 0, g_m100_sel = 0;   // Mision 100: pagina a la vista y mision elegida
char g_m100_ultimo = '-';           // rango de la ultima mision superada (pantalla final)

// Retos de cada entrada del HUB: el clasico (0-2) y los nuevos.
const std::vector<int>& Retos(int entrada) {
  static const std::vector<int> rogue = {M::kRogue};   // ROG-01: entrada propia del HUB (5)
  if (entrada == 5) return rogue;
  static const std::vector<int> clasicos = {M::kTorre,  M::kTorres,     M::kAbyss,  M::kSupervivencia, M::kTienda,
                                            M::kSimulacion, M::kKumite, M::kJefes, M::kTorneo4};   // ROG-05: Retos clasicos
  if (entrada == 6) return clasicos;
  static const std::vector<int> k[3] = {{M::kTorre, M::kTorres, M::kAbyss},
                                        {M::kSupervivencia, M::kTienda, M::kSimulacion},
                                        {M::kKumite, M::kJefes, M::kTorneo4, M::kHeroe}};
  return k[std::clamp(entrada, 0, 2)];
}

// MODOS-01 (dbz3_modos_reglas_vista, apagado): el bocadillo de los tres retos clasicos cuenta lo que se va a jugar.
std::string DescripcionReglas(int modo) {
  int combates = 0, recupera = 0, premio = 0;
  bool arrastra = false;
  if (!M::ResumenReto(modo, &combates, &arrastra, &recupera, &premio)) return {};
  std::string s = std::string(L("Combates: ", "Fights: ", "Combats : ", "Kämpfe: ", "Combattimenti: ")) +
                  Num(combates) + ". ";
  s += arrastra ? L("La vida se arrastra. ", "Health carries over. ", "La vie se reporte. ", "Das Leben wird "
                 "mitgenommen. ", "La vita si trascina. ")
                : L("La vida no se arrastra. ", "Health does not carry over. ", "La vie ne se reporte pas. ",
                       "Das Leben wird nicht mitgenommen. ", "La vita non si trascina. ");
  if (arrastra && recupera > 0) {
    s += std::string(L("Recuperas ", "You recover ", "Tu récupères ", "Du erholst ", "Recuperi ")) + Num(recupera) +
         L(" de vida entre combates. ", " health between fights. ", " de vie entre les combats. ",
             " Leben zwischen den Kämpfen. ", " di vita tra un combattimento e l'altro. ");
  }
  if (premio > 0) {
    s += std::string(L("Premio: ", "Prize: ", "Prix : ", "Preis: ", "Premio: ")) + Num(premio) + " Zenie.";
  }
  return s;
}

std::string Descripcion(int modo) {
  if (M::ReglasVista() && modo >= M::kTorre && modo <= M::kKumite) {   // MODOS-01
    if (std::string r = DescripcionReglas(modo); !r.empty()) return r;
  }
  switch (modo) {
    case M::kRogue:   // ROG-01 (pantalla provisional: las de las maquetas llegan en ROG-02)
      return std::string(L("El Abismo: baja piso a piso con la vida que te quede. Rivales al azar, cada vez más fuertes. "
                           "Ganas 50 Zenie por piso. Récord: piso ",
                           "The Abyss: go down floor by floor with the health you have left. Random rivals, stronger "
                           "each time. You earn 50 Zenie per floor. Record: floor ",
                           "L'Abysse : descends étage par étage avec la vie qu'il te reste. Rivaux aléatoires, de plus "
                           "en plus forts. 50 Zenie par étage. Record : étage ",
                           "Der Abgrund: Steige Etage um Etage hinab, mit dem Leben, das dir bleibt. Zufallsgegner, "
                           "immer stärker. 50 Zenie pro Etage. Rekord: Etage ",
                           "L'Abisso: scendi piano dopo piano con la vita che ti resta. Rivali casuali, sempre più "
                           "forti. 50 Zenie per piano. Record: piano ")) +
             std::to_string(dbz3::rogue::Record(g_jugador));
    case M::kTorre:
    case M::kSupervivencia:
    case M::kKumite:
      return L("El reto de siempre (o el que hayas puesto con el Kit). Si lo dejaste a medias, sigues ahí.",
               "The usual challenge (or the one set with the Kit). If you left it halfway, you continue there.",
               "Le défi habituel (ou celui choisi avec le Kit). Si tu l'as laissé en cours, tu reprends là.",
               "Die übliche Herausforderung (oder die im Kit gewählte). Wenn du mittendrin aufgehört hast, geht es dort weiter.",
               "La solita sfida (o quella scelta con il Kit). Se l'hai lasciata a metà, riprendi da lì.");
    case M::kSimulacion:
      return L("Tres días antes de un gran combate: entrena, explora o descansa. Cada elección gasta un día. "
               "El cuarto día llega el jefe.",
               "Three days before a great battle: train, explore or rest. Each choice uses a day. "
               "On the fourth day the boss arrives.",
               "Trois jours avant un grand combat : entraîne-toi, explore ou repose-toi. Chaque choix coûte un jour. "
               "Le quatrième jour, le boss arrive.",
               "Drei Tage vor einem großen Kampf: trainiere, erkunde oder ruh dich aus. Jede Wahl kostet einen Tag. "
               "Am vierten Tag kommt der Boss.",
               "Tre giorni prima di un grande scontro: allenati, esplora o riposa. Ogni scelta costa un giorno. "
               "Il quarto giorno arriva il boss.");
    case M::kTienda:
      return L("Cinco combates seguidos con la misma vida. Cada victoria da Zenie (más si no te tocan) para la "
               "tienda: curas y mejoras para el combate siguiente.",
               "Five fights in a row with the same health. Each win gives Zenie (more without taking damage) for "
               "the shop: heals and boosts for the next fight.",
               "Cinq combats d'affilée avec la même vie. Chaque victoire rapporte des Zenie (plus sans être touché) "
               "pour la boutique : soins et bonus pour le combat suivant.",
               "Fünf Kämpfe am Stück mit demselben Leben. Jeder Sieg bringt Zenie (mehr ohne Treffer) für den "
               "Laden: Heilung und Boosts für den nächsten Kampf.",
               "Cinque incontri di fila con la stessa vita. Ogni vittoria dà Zenie (di più senza subire danni) "
               "per il negozio: cure e potenziamenti per l'incontro successivo.");
    case M::kHeroe:
      return T::T("(Beta) Tu héroe = un cuerpo (su aspecto) + un estilo (los golpes de otro luchador; los maestros dan "
                  "bonus). Gana combates para subir de nivel.",
                  "(Beta) Your hero = a body (his look) + a style (another fighter's moves; masters give a bonus). "
                  "Win fights to level up.");
    case M::kTorres:
      return L("Torres de tres combates con tiempo límite y una regla especial. La de la semana cambia cada lunes.",
               "Three-fight towers with a time limit and a special rule. The weekly one changes every Monday.",
               "Tours de trois combats avec limite de temps et une règle spéciale. Celle de la semaine change chaque lundi.",
               "Türme mit drei Kämpfen, Zeitlimit und einer Sonderregel. Der Wochenturm wechselt jeden Montag.",
               "Torri di tre incontri con limite di tempo e una regola speciale. Quella della settimana cambia ogni lunedì.");
    case M::kAbyss:
      return L("Baja tres pisos. Tras cada victoria eliges una de tres cartas de mejora, solo para esta partida. "
               "Si caes, se acabó.",
               "Go down three floors. After each win you pick one of three upgrade cards, for this run only. "
               "If you fall, it's over.",
               "Descends trois étages. Après chaque victoire, choisis une carte d'amélioration parmi trois, pour "
               "cette partie seulement. Si tu tombes, c'est fini.",
               "Steige drei Etagen hinab. Nach jedem Sieg wählst du eine von drei Verbesserungskarten, nur für "
               "diesen Lauf. Wenn du fällst, ist es vorbei.",
               "Scendi tre piani. Dopo ogni vittoria scegli una di tre carte potenziamento, solo per questa "
               "partita. Se cadi, è finita.");
    case M::kJefes:
      return L("Tres jefes con armadura y golpes duros. Su armadura cae 3 segundos de vez en cuando: ¡aprovéchalo! "
               "Contra el último, aguanta.",
               "Three armored bosses that hit hard. Their armor drops for 3 seconds now and then: use it! "
               "Against the last one, survive.",
               "Trois boss blindés qui frappent fort. Leur armure tombe 3 secondes de temps en temps : profites-en ! "
               "Contre le dernier, tiens bon.",
               "Drei gepanzerte Bosse, die hart zuschlagen. Ihre Panzerung fällt ab und zu für 3 Sekunden: nutze es! "
               "Gegen den letzten musst du durchhalten.",
               "Tre boss corazzati che colpiscono duro. La loro armatura cade per 3 secondi ogni tanto: sfruttalo! "
               "Contro l'ultimo, resisti.");
    case M::kMision:
      return L("Cien misiones en 20 páginas, una por saga: combate, contrarreloj, aguantar, una regla especial y Tag Team "
               "o supervivencia. Rango S/A/B/C según la vida que te quede. Con 3 misiones superadas se abre la página siguiente.",
               "A hundred missions on 20 pages, one per saga: battle, time attack, survive, a special rule and Tag Team or "
               "survival. S/A/B/C rank by the health you have left. Clear 3 missions to open the next page.",
               "Cent missions sur 20 pages, une par saga : combat, contre la montre, tenir, une règle spéciale et Tag Team "
               "ou survie. Rang S/A/B/C selon la vie restante. Réussis 3 missions pour ouvrir la page suivante.",
               "Hundert Missionen auf 20 Seiten, eine pro Saga: Kampf, Zeitangriff, Durchhalten, eine Sonderregel und Tag "
               "Team oder Überleben. Rang S/A/B/C nach dem verbleibenden Leben. 3 geschaffte Missionen öffnen die nächste Seite.",
               "Cento missioni in 20 pagine, una per saga: scontro, contro il tempo, resistere, una regola speciale e Tag "
               "Team o sopravvivenza. Grado S/A/B/C in base alla vita rimasta. Supera 3 missioni per aprire la pagina dopo.");
    case M::kTorneo4:
      return L("Un torneo de cuatro con tres rivales de la máquina: semifinal y final. El otro combate se decide "
               "por la fuerza de cada luchador.",
               "A four-fighter tournament against three CPU rivals: semifinal and final. The other match is "
               "decided by each fighter's strength.",
               "Un tournoi à quatre contre trois adversaires de la console : demi-finale et finale. L'autre combat "
               "se décide selon la force de chaque combattant.",
               "Ein Turnier zu viert gegen drei CPU-Gegner: Halbfinale und Finale. Der andere Kampf wird nach der "
               "Stärke der Kämpfer entschieden.",
               "Un torneo a quattro contro tre avversari della CPU: semifinale e finale. L'altro incontro si decide "
               "in base alla forza di ogni lottatore.");
    default: return {};
  }
}

std::string Lang(const char* es, const char* en, const char* fr, const char* de, const char* it) {
  return L(es, en, fr, de, it);
}

// Lo que pide la mision n (bocadillo de la Mision 100).
std::string TextoMision(int n, int jugador) {
  const MisionM100 x = MisionDe(n, jugador);
  const int m = n % 5;
  std::string rivales;
  for (size_t k = 0; k < x.rivales.size(); ++k) {
    rivales += (k == 0 ? "" : k + 1 == x.rivales.size() ? Lang(" y ", " and ", " et ", " und ", " e ") : std::string(", ")) +
               M::Nombre(x.rivales[k]);
  }
  const std::string a = M::Nombre(x.rivales[0]);
  switch (m) {
    case 0: return Lang("Derrota a ", "Defeat ", "Bats ", "Besiege ", "Sconfiggi ") + a + ".";
    case 1:
      return Lang("Derrota a ", "Defeat ", "Bats ", "Besiege ", "Sconfiggi ") + a +
             Lang(" en menos de ", " in under ", " en moins de ", " in unter ", " in meno di ") + Num(x.tiempo) + " s.";
    case 2:
      return Lang("Aguanta ", "Survive ", "Tiens ", "Überlebe ", "Resisti ") + Num(x.objetivo) +
             Lang(" s contra ", " s against ", " s contre ", " s gegen ", " s contro ") + a +
             Lang(". Recibes un ", ". You take ", ". Tu subis ", ". Du erleidest ", ". Subisci il ") +
             Num(x.reglas.dano_recibido - 100) + Lang("% más de daño.", "% more damage.", "% de dégâts en plus.",
                                                       "% mehr Schaden.", "% di danni in più.");
    case 3: {
      std::string s = Lang("Derrota a ", "Defeat ", "Bats ", "Besiege ", "Sconfiggi ") + a + ": ";
      if (x.reglas.ki_drena > 0) return s + Lang("tu ki se agota poco a poco.", "your ki drains bit by bit.",
                                                  "ton ki s'épuise peu à peu.", "dein Ki schwindet nach und nach.",
                                                  "il tuo ki si esaurisce poco a poco.");
      if (x.regen > 0) return s + Lang("recupera ", "recovers ", "récupère ", "erholt ", "recupera ") + Num(x.regen) +
                              Lang(" de vida por segundo.", " health per second.", " de vie par seconde.",
                                   " Leben pro Sekunde.", " di vita al secondo.");
      if (x.reglas.armadura > 0) return s + Lang("su armadura quita un ", "his armor blocks ", "son armure bloque ",
                                                 "seine Panzerung blockt ", "la sua armatura blocca il ") +
                                        Num(x.reglas.armadura) + Lang("% de tu daño y cae cada 10 s.", "% of your damage "
                                        "and drops every 10 s.", "% de tes dégâts et tombe toutes les 10 s.",
                                        "% deines Schadens und fällt alle 10 s.", "% dei tuoi danni e cade ogni 10 s.");
      return s + Lang("es gigante y llega con tormenta.", "he is giant and brings a storm.", "il est géant et amène l'orage.",
                      "er ist riesig und bringt einen Sturm.", "è gigante e porta la tempesta.");
    }
    default:
      if (!x.equipo) return Lang("Derrota a ", "Defeat ", "Bats ", "Besiege ", "Sconfiggi ") + rivales +
                            Lang(" seguidos con la misma vida.", " in a row with the same health.",
                                 " d'affilée avec la même vie.", " nacheinander mit demselben Leben.",
                                 " di fila con la stessa vita.");
      return Lang("Tú y ", "You and ", "Toi et ", "Du und ", "Tu e ") + M::Nombre(x.aliado) +
             Lang(" contra el equipo de ", " against the team of ", " contre l'équipe de ", " gegen das Team von ",
                  " contro la squadra di ") + rivales + [] {
               const std::string s = Lang(". SELECT: relevo.", ". SELECT: tag.", ". SELECT : relais.", ". SELECT: Wechsel.", ". SELECT: cambio.");
               return std::string(T::T(s.c_str(), s.c_str()));   // con teclado, el nombre de la tecla
             }();
  }
}

// Mision de equipo: los equipos del combate (tagteam_slots.cpp los deja mientras dura: EquiposMision).
// Modo Heroe: en el combate 3 de cada saga el maestro entra como companero de relevo (Tag Team nativo, puntos los
// del panel); en los demas combates no hay equipo.
void Equipos(const Run& r) {
  if (r.modo == M::kHeroe) {
    const int maestro = H::MaestroEnCombate(r.tecnicas, r.ganados);
    g_equipos_heroe = maestro >= 0 && maestro != r.jugador;
    if (!g_equipos_heroe) return;
    dbz3::tag::SetDynamicTeam(0, {H::Luchador(r.jugador), maestro}, false);   // studies 9: el heroe con ID propio
    dbz3::tag::SetComSide(0, false);
    REXLOG_INFO("dbz3 rpg: heroe: combate de maestro, relevo {}+{} (saga {}, combate {})", H::Luchador(r.jugador), maestro,
                r.tecnicas, r.ganados + 1);
    return;
  }
  const MisionM100 x = MisionDe(r.extra, r.jugador);
  g_equipos = x.equipo;
  if (!x.equipo) return;
  dbz3::tag::SetDynamicTeam(0, {r.jugador, x.aliado}, false);
  dbz3::tag::SetDynamicTeam(1, x.rivales, false);
  dbz3::tag::SetComSide(1, true);
  REXLOG_INFO("dbz3 rpg: mision 100 n {}: equipos {}+{} contra {} miembros", r.extra + 1, r.jugador, x.aliado,
              x.rivales.size());
}

// Heroe: el rival del combate siguiente segun el estilo y el cuerpo de ahora (heroe.cpp Mision da otro si el rival es el
// luchador del estilo, porque el registro de combate es por ID y saldria con el cuerpo del heroe, o si es el del
// cuerpo, que seria un espejo).
void RivalHeroe(const Run& r, int k) {
  int id = 0, vida = 0, esc = 0;
  H::Mision(r.tecnicas, k, r.jugador, H::CuerpoDe(r.extra, r.jugador), &id, &vida, &esc);
  M::Pelea f;
  f.rival = id;
  f.vida = vida;
  f.escenario = esc;
  GuionHeroe(r.tecnicas, k, f);   // studies 8 H6: forma / gigante del guion
  M::SetSiguiente(f);
}

// Escena de entrada del jefe de saga (cinematica.cpp: poses, planos y subtitulo; A pasa y START salta). Sin voces
// de B1: el texto es propio y va en los 5 idiomas del juego.
// studies 8 H6: es de jefe el combate con nota "jefe", "gigante" o "pierde" en sagas.toml, o el ultimo de la saga.
bool CombateDeJefe(const Run& r) {
  const std::string n = H::NotaCombate(r.tecnicas, r.ganados);
  return n == "jefe" || n == "gigante" || n == "pierde" || r.ganados == H::Combates(r.tecnicas) - 1;
}
// studies 9b: el retrato de las escenas es el del propio heroe (ID propio, su icono renderizado de su modelo); sin el, el del cuerpo
// R23 CAC: el cuerpo UT/XV2 (100+) no tiene cara nativa: sin ID propio, la del estilo (como la ficha del creador)
int CaraHeroe() {
  const int id = H::IdPropio();
  return id >= 0 ? id : H::CuerpoPropio(H::Cuerpo()) ? H::EstiloId() : H::Cuerpo();
}
void EscenaJefe(const Run& r, dbz3::cinematica::Escena& e) {
  namespace C = dbz3::cinematica;
  int id = 0, vida = 0, esc = 0;
  H::Mision(r.tecnicas, r.ganados, r.jugador, H::CuerpoDe(r.extra, r.jugador), &id, &vida, &esc);
  const std::string nota = H::NotaCombate(r.tecnicas, r.ganados), propia = H::TextoJefe(r.tecnicas, r.ganados);
  const int forma = H::FormaRival(r.tecnicas, r.ganados, id);
  C::Paso p;
  p.segundos = 2.5f;
  p.plano = C::kGeneral;
  e.pasos.push_back(p);
  p = C::Paso{};
  p.segundos = 4.5f;
  p.plano = C::kLado2;
  p.anim[1] = C::kPoseEntrada2;
  p.cara = id < 64 ? id : -1;   // registros de fusion (64+): sin retrato propio en la tabla de caras
  p.linea = !propia.empty() ? propia
            : nota == "gigante"
                ? std::string(T::T("¡Grrraaah! ¡El cielo tiembla!", "Grrraaah! The sky shakes!"))
                : std::string(L("Así que tú eres el que busca las Bolas de Dragón. ¡No te dejaré cambiar este mundo!",
                                "So you are the one hunting the Dragon Balls. I will not let you change this world!",
                                "Alors c'est toi qui cherches les Boules de Cristal. Je ne te laisserai pas changer ce monde !",
                                "Du bist also derjenige, der die Dragon Balls sucht. Ich lasse dich diese Welt nicht verändern!",
                                "Quindi sei tu quello che cerca le Sfere del Drago. Non ti lascerò cambiare questo mondo!"));
  e.pasos.push_back(p);
  p = C::Paso{};
  p.segundos = 4.5f;
  p.plano = C::kLado1;
  p.anim[0] = C::kPoseEntrada1;
  p.cara = CaraHeroe();
  p.cara_alt = H::Cuerpo();
  p.linea = L("¡Voy a devolver la paz a la Tierra, cueste lo que cueste!",
              "I will bring peace back to Earth, whatever it takes!",
              "Je ramènerai la paix sur Terre, quoi qu'il en coûte !",
              "Ich bringe den Frieden zurück auf die Erde, koste es, was es wolle!",
              "Riporterò la pace sulla Terra, costi quel che costi!");
  e.pasos.push_back(p);
  REXLOG_INFO("dbz3 rpg: heroe: escena de jefe (saga {}, combate {}, rival {}, forma {}, nota '{}')", r.tecnicas,
              r.ganados + 1, id, forma, nota);
}

// Entrada del jefe. La intro de la saga va antes, en su pagina (kHeroeIntro); al reintentar tras caer no se repite nada.
void EscenasHeroe(const Run& r) {
  if (const M::Estado st = M::Get(); st.fase == M::kEntre && st.resultado == M::kDerrota) return;
  dbz3::cinematica::Escena e;
  if (CombateDeJefe(r)) EscenaJefe(r, e);
  if (!e.pasos.empty()) dbz3::cinematica::Empezar(e);
}

// ---- Arranque de los combates ----
bool FaltaLince(int modo) {
  if (modo != M::kHeroe || !H::LinceSinMontar()) return false;
  g_aviso = T::T("Revisa el proveedor de Lince, confirma en Apariencia y reinicia.",
                 "Check Lince's provider, confirm in Look and restart.");
  return true;
}
// Solo al entrar: entre combates se puede cambiar de estilo sin volver a montar el modelo.
bool FaltaModelo(int modo) {
  if (FaltaLince(modo)) return true;
  const char* aviso = modo == M::kHeroe ? H::AvisoModelo() : nullptr;
  if (aviso) g_aviso = aviso;
  if (modo == M::kHeroe) {   // hecho (o haciendose) pero sin cargar: solo entra al abrir el juego
    static std::string dicho;   // sin modelo por piezas se puede jugar con lo de antes: se ofrece una vez por ficha
    int st = 0;
    H::TrajeCombate(&st);
    // Sin confirmar: se prepara solo, como en el mapa. Los demas avisos (region, estilo roto) siguen mandando.
    if (st == 3 && aviso && H::SinConfirmar() && !dbz3::heroe_ui::Montando()) dbz3::heroe_ui::PedirCombate(true);
    if (st == 2 || (st == 3 && dbz3::heroe_ui::Montando())) {
      if (st == 3) g_aviso.clear();
      const std::string ficha = H::ArgsPropio();
      if (aviso || ficha != dicho) {
        dicho = ficha;
        PedirReinicio();
        return true;
      }
    }
  }
  return aviso != nullptr;
}
// Lanza el combate `r.ganados` de la partida (con g_mu). Primera vez: StartPropio; despues, Continue.
// La saga con un combate "pierde" (Omega) sigue adelante al caer: esa no ofrece reintentar.
bool DerrotaDelGuion(const Run& r) {
  const int n = int(PeleasDe(r).size());
  for (int k = 0; k < n; ++k)
    if (H::NotaCombate(r.tecnicas, k) == "pierde") return true;
  return false;
}
bool Lanzar(Run& r, bool primero, bool pausado = false) {
  if (!primero && FaltaLince(r.modo)) return false;
  if (r.modo == M::kHeroe && !pausado && H::MovesetEsperandoPagina()) {
    H::PedirPaginaMoveset();
    g_aviso = T::T("Preparando los golpes. Pulsa A de nuevo.", "Preparing the moveset. Press A again.");
    return false;
  }
  const M::Reglas g = ReglasDe(r);
  if (r.modo == M::kMision || r.modo == M::kHeroe) Equipos(r);
  bool ok;
  if (primero) {
    if (r.modo == M::kHeroe && !pausado) EscenasHeroe(r);   // entrada del jefe
    // studies 9: el heroe pelea como su personaje con ID propio (heroe.cpp IdPropio); si no esta montado, como el estilo
    const int luchador = r.modo == M::kHeroe ? H::Luchador(r.jugador) : r.jugador;
    const int traje_luch = luchador != r.jugador ? 0 : r.traje;
    // MODOS-04: con el ajuste, Misión 100 paga en rpg.cpp según el rango (modos.cpp no da premio por combate).
    const int premio_combate = (M::PremioUnico() && r.modo == M::kMision) ? 0 : PremioDe(r.modo, r.extra);
    ok = M::StartPropio(r.modo, M::NombreModo(r.modo), Palabra(r.modo), luchador, traje_luch, r.vida, r.vida_max,
                        PeleasDe(r), r.ganados,
                        r.modo == M::kTorres || r.modo == M::kJefes || r.modo == M::kMision || (r.modo == M::kHeroe && !DerrotaDelGuion(r)),
                        premio_combate,
                        pausado, g);
    if (ok) g_fin_hecho = false;
  } else {
    M::SetVida(r.vida, r.vida_max);
    M::SetReglas(g);
    if (r.modo == M::kHeroe) EscenasHeroe(r);   // studies 8 H6: la entrada del jefe tambien en los combates 2+
    ok = M::Continue();
  }
  if (!ok && r.modo == M::kMision && g_equipos.exchange(false)) {   // no hubo combate: fuera los equipos
    dbz3::tag::ClearDynamicTeams();
    dbz3::tag::SetComSide(1, false);
  }
  REXLOG_INFO("dbz3 rpg: {} combate {}: {} (vida {}/{}, dano {}%, recibido {}%, armadura {}%, ki {}/s, {} capsulas)",
              M::NombreModo(r.modo), r.ganados + 1, !ok ? "no se pudo pedir" : pausado ? "reanudada (aun sin pedir)" : "pedido", r.vida, r.vida_max,
              g.dano_hecho, g.dano_recibido, g.armadura, g.ki_drena, g.ncaps);
  if (r.modo == M::kHeroe) {   // el estilo con el que sale de verdad el combate (el que dejo el carrusel)
    REXLOG_INFO("dbz3 rpg: heroe: estilo {} ({}) para el combate {}, cuerpo {} ({}), vida {}/{}: {}", r.jugador,
                M::Nombre(r.jugador), r.ganados + 1, H::CuerpoDe(r.extra, r.jugador),
                M::Nombre(H::CuerpoDe(r.extra, r.jugador)), r.vida, r.vida_max, ok ? "pedido" : "no se pudo pedir");
  }
  return ok;
}

uint32_t Semilla() {
  return uint32_t(std::chrono::steady_clock::now().time_since_epoch().count()) ^ uint32_t(std::time(nullptr));
}

bool PrepararRogue(Run& r, bool sigue) {
  dbz3::rogue::Partida p{r.jugador, r.traje, r.semilla, r.ganados, r.vida, r.vida_max};
  // Deja el saldo de partida con su recibo antes de pedir el combate.
  // Si el disco falla después del último golpe, el diario aún puede
  // confirmar la victoria y conservar su premio pendiente para reabrir.
  if ((sigue && !M::EsJugable(r.jugador)) || !PrepararMonedero() ||
      !dbz3::rogue::PrepararPartida(&p, sigue)) {
    g_aviso = L("No se pudo abrir la partida de Dragon Rogue. Se conservan los guardados.",
                "Could not open the Dragon Rogue run. Save files were kept.",
                "Impossible d’ouvrir la partie Dragon Rogue. Les sauvegardes sont conservées.",
                "Dragon Rogue konnte nicht geöffnet werden. Die Spielstände bleiben erhalten.",
                "Impossibile aprire la partita di Dragon Rogue. I salvataggi sono conservati.");
    return false;
  }
  r.jugador = p.jugador;
  r.traje = p.traje;
  r.semilla = p.semilla;
  r.ganados = p.ganados;
  r.vida = p.vida;
  r.vida_max = p.vida_max;
  return true;
}

// Empieza (o sigue) un reto del selector (con g_mu).
// Intro de la saga: una vez por ficha y saga en cada sesion.
std::set<std::pair<int, int>> g_intros;
bool IntroVista(const Run& r) { return g_intros.count({dbz3::cac::SlotActivo(), r.tecnicas}) != 0; }

void Empezar(int modo) {
  g_aviso.clear();
  // Antes de modificar o reanudar la partida. Un fallo de lanzamiento puede descartar el progreso.
  const auto previa = g_runs.find(modo);
  if ((g_vista == kHeroeP || (previa != g_runs.end() && previa->second.ganados > 0)) && FaltaModelo(modo)) return;
  // G06a: nunca sustituir silenciosamente el cuerpo CaC por el luchador del estilo.
  if (modo == M::kHeroe && g_vista == kHeroeP && H::CuerpoPropio(H::Cuerpo()) && H::IdPropio() < 0) {
    g_aviso = T::T("Confirma el cuerpo UT en Apariencia antes de jugar. Si acaba de montarse, reinicia el juego.",
                   "Confirm the UT body in Look before playing. If it was just installed, restart the game.");
    return;
  }
  if (modo <= M::kKumite) {
    if (M::Start(modo, g_jugador, g_traje)) g_vista = kCerrada;
    else g_aviso = L("No se pudo empezar el reto.", "The challenge could not start.", "Le défi n'a pas pu commencer.",
                     "Die Herausforderung konnte nicht starten.", "Impossibile avviare la sfida.");
    return;
  }
  auto it = g_runs.find(modo);
  if (modo == M::kMision && it != g_runs.end() && (it->second.extra != g_m100_sel || it->second.ganados == 0)) {
    g_runs.erase(it);   // otra mision (o la misma sin combates ganados): se empieza de cero
    it = g_runs.end();
  }
  if (modo == M::kHeroe && it != g_runs.end() && it->second.ganados == 0) {   // sin combates ganados: se vuelve a crear
    g_runs.erase(it);
    it = g_runs.end();
  }
  const bool sigue = it != g_runs.end();
  if (!sigue) {   // partida nueva
    Run r;
    r.modo = modo;
    r.jugador = g_jugador;
    r.traje = g_traje;
    r.semilla = Semilla();
    if (modo == M::kRogue && !PrepararRogue(r, false)) return;
    if (modo == M::kHeroe) {   // la receta de la pantalla de creacion (heroe.cpp)
      if (g_vista != kHeroeP) {   // desde el selector: primero se crea el heroe
        g_vista = kHeroeP;
        g_cursor = 0;
        return;
      }
      r.jugador = H::EstiloId();      // el combate es del luchador del estilo (su moveset)...
      {   // studies 8 fase 2 (H2): el traje extra de la ficha (colores cocidos) si esta montado; si no, el elegido
        int st = 0;
        r.traje = H::TrajeCombate(&st);
        static const char* const kSt[] = {"ficha nativa", "traje de la ficha en el combate", "hecho, se monta al reiniciar",
                                          "sin hacer o desactualizado"};
        REXLOG_INFO("dbz3 heroe: traje de combate {} ({}; elegido {})", r.traje + 1, kSt[std::clamp(st, 0, 3)],
                    H::Traje() + 1);
      }
      r.extra = 1000 + H::Cuerpo();   // ... con el modelo del cuerpo (heroe.cpp, Vestir)
      r.tecnicas = H::Saga();
      r.heroe_nivel_antes = H::Nivel();
      r.vida = r.vida_max = H::Vida(r.jugador);
    } else if (modo == M::kMision) {
      r.extra = g_m100_sel;
    } else if (modo == M::kTorres) {
      r.extra = g_cursor2 == 0 ? TorreDeLaSemana(SemanaUtc()) : g_cursor2 - 1;
      r.semilla = uint32_t(SemanaUtc());   // la torre queda fija hasta acabar, aunque cambie la semana
    } else if (modo == M::kTorneo4) {
      std::vector<int> pool;
      for (int id = 0; id < 44; ++id) {
        if (id != r.jugador && M::EsJugable(id) && id != 42 && id != 43) pool.push_back(id);
      }
      if (M::Anadidos())
        for (int id : dbz3::roster::HeroRosterIds()) if (id != r.jugador) pool.push_back(id);
      for (int k = 0; k < 3 && !pool.empty(); ++k) {
        const size_t i = Hash(r.semilla, uint32_t(k)) % pool.size();
        r.bots[k] = pool[i];
        pool.erase(pool.begin() + std::ptrdiff_t(i));
      }
    }
    it = g_runs.emplace(modo, r).first;
    Guardar();
    REXLOG_INFO("dbz3 rpg: {}: partida nueva (id {}, semilla {})", M::NombreModo(modo), r.jugador, r.semilla);
  }
  Run& r = it->second;
  if (modo == M::kRogue && sigue && !PrepararRogue(r, true)) return;
  if (modo == M::kHeroe) H::EmpezarRun();
  if ((sigue && r.ganados > 0 && modo != M::kSimulacion) ||
      (modo == M::kRogue && dbz3::rogue::nuevo::Activo())) {   // Rogue nuevo: siempre desde el mapa; reanudar: primero su pantalla entre combates
    g_cursor = 0;
    if (Lanzar(r, true, true)) {
      g_vista = kCerrada;
    } else if (modo == M::kRogue) {
      g_aviso = L("No se pudo reanudar Dragon Rogue. La partida sigue guardada.",
                  "Could not resume Dragon Rogue. The run is still saved.",
                  "Impossible de reprendre Dragon Rogue. La partie reste sauvegardée.",
                  "Dragon Rogue konnte nicht fortgesetzt werden. Der Spielstand bleibt erhalten.",
                  "Impossibile riprendere Dragon Rogue. La partita resta salvata.");
    } else if (const int f = M::Get().fase; f != M::kCombate && f != M::kEntre) {
      // MODOS 11/11: partida que ya no se puede seguir (rival de un mod quitado, guardado tocado): antes A no hacia
      // nada y el reto quedaba cerrado para siempre. Se avisa y se suelta (rpg.toml.bak conserva la anterior).
      REXLOG_WARN("dbz3 rpg: {}: la partida guardada no se puede seguir (combate {}): se descarta", M::NombreModo(modo),
                  r.ganados + 1);
      g_runs.erase(it);
      Guardar();
      g_aviso = L("La partida guardada no se puede seguir. Pulsa A para empezar una nueva.",
                  "The saved run cannot be resumed. Press A to start a new one.",
                  "La partie sauvegardée ne peut pas être reprise. Appuie sur A pour en commencer une nouvelle.",
                  "Der gespeicherte Lauf kann nicht fortgesetzt werden. Drücke A für einen neuen.",
                  "La partita salvata non può essere ripresa. Premi A per iniziarne una nuova.");
    }
    return;
  }
  switch (modo) {
    case M::kSimulacion:
      g_vista = kSimDia;
      g_cursor = 0;
      break;
    case M::kTorneo4:
      g_vista = kCuadro;
      break;
    default:
      if (modo == M::kHeroe && r.ganados == 0 && !IntroVista(r) && !H::SagaTextos(r.tecnicas, true).empty()) {
        g_vista = kHeroeIntro;   // A en esa pagina vuelve aqui y lanza el combate
        break;
      }
      if (Lanzar(r, true)) g_vista = kCerrada;
      else g_aviso = L("No se pudo empezar el reto.", "The challenge could not start.", "Le défi n'a pas pu commencer.",
                       "Die Herausforderung konnte nicht starten.", "Impossibile avviare la sfida.");   // sin callejon mudo
      break;
  }
}

bool ConfirmarRogue(const Run& r) {
  return dbz3::rogue::ConfirmarPartida({r.jugador, r.traje, r.semilla, r.ganados, r.vida, r.vida_max});
}

const char* AvisoGuardadoRogue() {
  return L("Dragon Rogue espera a que se pueda guardar.", "Dragon Rogue is waiting for the save to become writable.",
           "Dragon Rogue attend de pouvoir sauvegarder.", "Dragon Rogue wartet, bis der Spielstand gespeichert werden kann.",
           "Dragon Rogue è in attesa di poter salvare.");
}

// ---- Resultados: lo que pasa en modos.cpp se apunta aqui (con g_mu, al volver al menu) ----
void Sincronizar() {
  Cargar();
  const auto ahora = std::chrono::steady_clock::now();
  static auto reintento_cobro = ahora;
  if (ahora >= reintento_cobro) {
    const auto cobros = CobrosMonedero();
    if (g_punto_monedero || !cobros.movimientos.empty() || g_premio.load() > 0) {
      const int premio = g_premio.exchange(0);
      if ((premio && g_cac_ok && !GuardarFicha()) || !GuardarRpg(true, premio)) g_premio += premio;
      else if (premio) REXLOG_INFO("dbz3 rpg: premio de {} Zenie (monedero {})", premio, g_zeni);
    }
    reintento_cobro = ahora + std::chrono::seconds(1);
  }
  const M::Estado st = M::Get();
  H::Sync(st.propio && st.tipo == M::kHeroe && (st.fase == M::kCombate || st.fase == M::kEntre));
  if (!(st.propio && st.tipo == M::kHeroe && st.fase == M::kCombate)) H::PruebaPerder(false);
  if (!st.propio) return;
  auto it = g_runs.find(st.tipo);
  if (it == g_runs.end()) return;
  Run& r = it->second;
  if (st.fase == M::kEntre && st.ganados > r.ganados) {   // victoria con mas combates por delante
    r.ganados = st.ganados;
    r.vida = st.vida;
    r.vida_max = st.vida_max;
    if (r.modo == M::kTienda) {
      const int z = kZeniVictoria + (st.recibido == 0 ? kZeniPerfecto : 0);
      r.zeni += z;
      r.eventos.clear();   // las mejoras compradas eran para ese combate
      g_aviso = Lang("¡Victoria! +", "Victory! +", "Victoire ! +", "Sieg! +", "Vittoria! +") + Num(z) + " Zenie" +
                (st.recibido == 0 ? Lang(" (perfecto)", " (perfect)", " (parfait)", " (perfekt)", " (perfetto)") : "");
    } else if (r.modo == M::kHeroe) {
      H::VictoriaRun(st.rival_ganado, st.forma_ganada);
      RivalHeroe(r, r.ganados);   // si se cambio de estilo, que el rival no sea el luchador del estilo
    } else if (r.modo == M::kJefes) {
      r.vida = r.vida_max;   // cada jefe con la vida llena
    } else if (r.modo == M::kAbyss || r.modo == M::kRogue) {
      r.vida = std::min(r.vida_max, r.vida + 300);
      if (r.modo == M::kRogue) r.vida = std::min(r.vida_max, r.vida + dbz3::rogue::VidaAlGanar(r.semilla, r.ganados));   // ROG-02
    } else if (r.modo == M::kTorneo4) {   // la otra semifinal: por la fuerza (Elo) y la semilla
      std::vector<M::Puesto> top(64);
      const int n = M::Ranking(top.data(), 64);
      auto elo = [&](int id) {
        for (int i = 0; i < n; ++i) {
          if (top[size_t(i)].id == id) return double(top[size_t(i)].elo);
        }
        return 1000.0;
      };
      const double p2 = 1.0 / (1.0 + std::pow(10.0, (elo(r.bots[2]) - elo(r.bots[1])) / 400.0));
      r.finalista = (Hash(r.semilla, 77) % 1000) < uint32_t(p2 * 1000) ? r.bots[1] : r.bots[2];
      M::Pelea f;
      f.rival = r.finalista;
      f.vida = 3000;
      M::SetSiguiente(f);
    }
    Guardar();
    REXLOG_INFO("dbz3 rpg: {}: combate {} ganado (vida {}/{}, dano recibido {}, zeni {})", M::NombreModo(r.modo),
                r.ganados, r.vida, r.vida_max, st.recibido, r.zeni);
  } else if (st.fase == M::kFin && !g_fin && !g_fin_hecho) {   // fin del reto: su pantalla, y la partida se cierra (o se guarda)
    int premio_rogue = 0;
    if (r.modo == M::kRogue) {
      if (ahora < g_rogue_fin.reintento) return;
      Run guardado = r;
      guardado.ganados = st.ganados;
      if (st.ganados > r.ganados) {
        guardado.vida = st.vida;
        guardado.vida_max = st.vida_max;
      }
      const bool queda_activa = st.resultado == M::kGuardado || st.resultado == M::kAbandono;
      const bool confirmado = queda_activa ? ConfirmarRogue(guardado)
                                           : (g_rpg_marcado || PrepararMonedero()) &&
                                                 dbz3::rogue::TerminarPartida(r.jugador, st.ganados, &premio_rogue);
      if (!confirmado) {
        g_rogue_fin.Fallo(ahora);
        return;
      }
      g_rogue_fin = {};
    }
    g_fin = true;
    g_fin_st = st;
    // MODOS 11/11: la ultima victoria de la Tienda no sumaba su Zenie (solo se sumaba entre combates) y el record salia corto
    if (r.modo == M::kTienda && st.resultado == M::kVictoria) r.zeni += kZeniVictoria + (st.recibido == 0 ? kZeniPerfecto : 0);
    g_fin_run = r;
    g_cursor = 0;
    g_fin_pagina = 1;   // studies 8 H6: la pagina del cierre solo para el heroe con saga completada
    g_fin_cierre.clear();
    g_fin_cierre_dicho = false;
    g_fin_avisado = false;
    if (r.modo == M::kMision) {   // los equipos eran de esta mision; el rango, el mejor de cada una
      g_equipos = false;
      dbz3::tag::ClearDynamicTeams();
      dbz3::tag::SetComSide(1, false);
      g_m100_ultimo = '-';
      g_premio_m100 = 0;
      if (st.resultado == M::kVictoria) {
        static const std::string kOrden = "-CBASZ";
        g_m100_ultimo = RangoDe(st.vida, st.vida_max, st.recibido);
        const char mejor_antes = g_m100[size_t(std::clamp(r.extra, 0, kNumMisiones - 1))];
        char& mejor = g_m100[size_t(std::clamp(r.extra, 0, kNumMisiones - 1))];
        if (kOrden.find(g_m100_ultimo) > kOrden.find(mejor)) mejor = g_m100_ultimo;
        if (M::PremioUnico()) {   // MODOS-04: entero la primera vez o al mejorar; 10 % al repetir
          const bool mejora = kOrden.find(g_m100_ultimo) > kOrden.find(mejor_antes);
          g_premio_m100 = mejora ? PremioDe(M::kMision, r.extra) : PremioDe(M::kMision, r.extra) / 10;
          g_premio += g_premio_m100;
        }
        dbz3::pasarela::RangoMejora("rango_m100_" + Num(r.extra + 1), int(kOrden.find(mejor)), 10, 10);
        REXLOG_INFO("dbz3 rpg: mision 100 n {}: rango {} (vida {}/{}), mejor {}", r.extra + 1, g_m100_ultimo, st.vida,
                    st.vida_max, mejor);
      }
    }
    if (st.resultado == M::kGuardado || st.resultado == M::kAbandono) {   // se sigue la proxima vez
      if (st.ganados > r.ganados) {
        r.vida = st.vida;
        r.vida_max = st.vida_max;
        if (r.modo == M::kHeroe)
          H::VictoriaRun(st.rival_ganado, st.forma_ganada);   // salir justo despues de una victoria real
      }
      r.ganados = st.ganados;
    } else {
      if (r.modo == M::kTienda) g_tienda_record = std::max(g_tienda_record, r.zeni);
      if (r.modo == M::kRogue) g_fin_run.zeni = premio_rogue;
      if (r.modo == M::kHeroe) {   // nivel y saga siguiente
        bool victoria = st.resultado == M::kVictoria;
        g_fin_cierre.clear();
        g_fin_pierde = false;
        // studies 8 H6: nota "pierde" (Omega, studies 6 heroe_sagas.json): la pelea "parece imposible" y la derrota es
        // del guion: cuenta como saga completada
        if (!victoria && st.resultado == M::kDerrota && H::NotaCombate(r.tecnicas, st.ganados) == "pierde") {
          victoria = g_fin_pierde = true;
          g_fin_st.resultado = M::kVictoria;
          REXLOG_INFO("dbz3 rpg: heroe: combate 'pierde' (saga {}, combate {}): la derrota es del guion, saga completada",
                      r.tecnicas, st.ganados + 1);
          H::FinRun(st.ganados, true, r.heroe_pendientes, -1, -1, r.heroe_nivel_antes);   // cierra la saga, pero la derrota no finge un combate ganado
        } else {
          const bool victoria_nueva = victoria && st.ganados > r.ganados;
          H::FinRun(st.ganados, victoria, r.heroe_pendientes + int(victoria_nueva), victoria_nueva ? st.rival_ganado : -1,
                    victoria_nueva ? st.forma_ganada : -1, r.heroe_nivel_antes);
        }
        if (victoria) {   // cierre de la saga (y el epilogo tras la ultima) en la pantalla final
          g_fin_cierre = H::SagaTextos(r.tecnicas, false);
          g_fin_epilogo = H::EsUltimaSaga(r.tecnicas);
          if (g_fin_epilogo)
            for (const std::string& l : H::Epilogo()) g_fin_cierre.push_back(l);
          g_fin_pagina = g_fin_cierre.empty() ? 1 : 0;
          g_fin_saga = r.tecnicas;
        }
      }
      if (r.modo == M::kTorneo4) {   // campeon (extra): el jugador, o el resto del cuadro por la fuerza
        if (r.finalista < 0) r.finalista = (Hash(r.semilla, 77) & 1) ? r.bots[1] : r.bots[2];
        r.extra = st.resultado == M::kVictoria ? r.jugador
                  : st.ganados == 0           ? ((Hash(r.semilla, 78) & 1) ? r.bots[0] : r.finalista)
                                              : r.finalista;
        g_fin_run = r;
      }
      g_runs.erase(it);
    }
    Guardar();
    REXLOG_INFO("dbz3 rpg: fin de {} ({}; {} de {})", M::NombreModo(st.tipo), st.resultado, st.ganados, st.total);
    if (st.tipo == M::kHeroe && st.resultado == M::kAbandono) {   // B entre combates: directo a su ficha, sin resultados vacios
      g_fin = false;
      g_fin_hecho = true;
      M::CerrarFin();
      g_vista = kHeroeP;
    }
  }
}

// ---- Dibujo ----
// Todas las pantallas siguen el esquema comun (game_style.h, S::mode): columna a la derecha del anfitrion, marcos
// separados kGap, letra kRow. Lista y Lineas devuelven el borde de abajo de su marco (para apilar el siguiente).
namespace D = S::mode;
float Lista(ImDrawList* dl, const S::Area& a, float y0, const std::vector<std::string>& filas, int cursor, float t,
            const std::vector<bool>& apagadas = {}, float letra = D::kRow, float x0 = D::kX0, float x1 = D::kX1,
            float paso = 52) {
  // filas desde kPad (la franja no pisa la linea del marco, como el Duelo)
  const float y1 = y0 + 2 * D::kPad + paso * float(filas.size());
  S::Frame(dl, a.At(x0, y0), a.At(x1, y1), a.s);
  for (size_t i = 0; i < filas.size(); ++i) {
    const float y = y0 + D::kPad + paso * (float(i) + 0.5f);
    const bool sel = int(i) == cursor, off = i < apagadas.size() && apagadas[i];
    if (sel) D::Stripe(dl, a, x0, y - paso * 0.5f + 2, x1, y + paso * 0.5f - 2, t);
    S::MenuText(dl, a.At((x0 + x1) * 0.5f, y), letra * a.s, filas[i].c_str(), sel, off, (x1 - x0 - 2 * D::kText) * a.s);
  }
  return y1;
}
// "Fuerza: +25% de dano" -> "Fuerza": el nombre corto para la lista; el texto entero va al bocadillo.
std::string Corto(const std::string& s) {
  std::string c = s.substr(0, s.find(':'));
  while (!c.empty() && c.back() == ' ') c.pop_back();
  return c;
}
// Lista de tienda como la Skill Shop del juego: botella de capsula (roja, verde, amarilla), nombre y precio; las filas
// sin precio (seguir) sin botella.
float ListaTienda(ImDrawList* dl, const S::Area& a, float y0, const std::vector<std::string>& nombres,
                  const std::vector<int>& precios, int cursor, float t, const std::vector<bool>& apagadas) {
  const float x0 = D::kX0, x1 = D::kX1, paso = 58, y1 = y0 + 2 * D::kPad + paso * float(nombres.size());
  S::Frame(dl, a.At(x0, y0), a.At(x1, y1), a.s);
  const S::Pic cap = S::Img("capsulas");
  for (size_t i = 0; i < nombres.size(); ++i) {
    const float y = y0 + D::kPad + paso * (float(i) + 0.5f);
    const bool sel = int(i) == cursor, off = i < apagadas.size() && apagadas[i];
    const bool precio = i < precios.size() && precios[i] > 0;
    if (sel) D::Stripe(dl, a, x0, y - paso * 0.5f + 2, x1, y + paso * 0.5f - 2, t);
    if (cap && precio) {   // botella al alto de la fila (en la Skill Shop ocupa casi toda la fila)
      const float bx = 3 + 36 * float(i % 3), h = 52 * a.s, w = h * 31 / 83;
      const ImVec2 c = a.At(x0 + 70, y);
      S::DrawPic(dl, cap, ImVec2(c.x - w * 0.5f, c.y - h * 0.5f), ImVec2(c.x + w * 0.5f, c.y + h * 0.5f),
                 ImVec4(bx, 7, bx + 31, 90), off ? IM_COL32(255, 255, 255, 110) : IM_COL32_WHITE);
    }
    if (precio) {
      S::MenuText(dl, a.At((x0 + 110 + x1 - 170) * 0.5f, y), D::kRow * a.s, nombres[i].c_str(), sel, off,
                  (x1 - 170 - x0 - 110) * a.s);
      S::MenuText(dl, a.At(x1 - 90, y), D::kRow * a.s, (Num(precios[i]) + " Z").c_str(), sel, off);
    } else {
      S::MenuText(dl, a.At((x0 + x1) * 0.5f, y), D::kRow * a.s, nombres[i].c_str(), sel, off, (x1 - x0 - 40) * a.s);
    }
  }
  return y1;
}
// cifras de data_usi 2053 (0-9 en una fila, de y 10 a 127): x0, x1 de cada una (CajaZenie y heroe_v2_resultado.inl)
constexpr float kCifrasZenie[10][2] = {{4, 90},    {107, 166}, {196, 282}, {293, 372}, {387, 470},
                                       {489, 568}, {580, 660}, {682, 765}, {772, 863}, {870, 959}};
// Caja del dinero de la Skill Shop arriba a la derecha (con las cifras naranjas del juego) y el rotulo ZENIE a su
// izquierda, sin pisarla.
void CajaZenie(ImDrawList* dl, const S::Area& a, int zeni) {
  const float k = 0.8f, bw = 322 * k, bh = 102 * k;
  const ImVec2 p0 = a.At(D::kX1 - bw, D::kCornerY0), p1 = a.At(D::kX1, D::kCornerY0 + bh);
  if (const S::Pic box = S::Img("caja_zenie")) S::DrawPic(dl, box, p0, p1, ImVec4(1, 3, 323, 105));
  else S::Frame(dl, p0, p1, a.s);
  if (const S::Pic z = S::Img("letras_zenie")) {
    const float zw = 150 * k * a.s, zh = 49 * k * a.s, cy = (p0.y + p1.y) * 0.5f;
    S::DrawPic(dl, z, ImVec2(p0.x - zw - 8 * a.s, cy - zh * 0.5f), ImVec2(p0.x - 8 * a.s, cy + zh * 0.5f),
               ImVec4(2, 6, 152, 55));
  }
  // cifras alineadas a la derecha de la caja
  const auto& kX = kCifrasZenie;
  const std::string n = Num(std::max(zeni, 0));
  const S::Pic d = S::Img("cifras_zenie");
  if (!d) {
    S::MenuText(dl, ImVec2(p0.x + (p1.x - p0.x) * 0.63f, (p0.y + p1.y) * 0.5f), 40 * a.s, n.c_str(), true, false);
    return;
  }
  const float h = (p1.y - p0.y) * 0.5f, kk = h / 112.0f, cy = (p0.y + p1.y) * 0.5f;
  float w = 0;
  for (const char c : n) w += (kX[c - '0'][1] - kX[c - '0'][0]) * kk - 4 * kk;
  float x = p1.x - (p1.x - p0.x) * 0.1f - w;
  for (const char c : n) {
    const float* g = kX[c - '0'];
    const float gw = (g[1] - g[0]) * kk;
    S::DrawPic(dl, d, ImVec2(x, cy - h * 0.5f), ImVec2(x + gw, cy + h * 0.5f), ImVec4(g[0], 10, g[1], 122));
    x += gw - 4 * kk;
  }
}
float Lineas(ImDrawList* dl, const S::Area& a, float y0, const std::vector<std::string>& l) {
  // sin franja: el texto empieza en el filo de la linea (kPad - 4)
  const float pad = D::kPad - 4, paso = 44, y1 = y0 + 2 * pad + paso * float(l.size());
  S::Frame(dl, a.At(D::kX0, y0), a.At(D::kX1, y1), a.s);
  for (size_t i = 0; i < l.size(); ++i) {
    S::MenuTextB3(dl, a.At(D::kCx, y0 + pad + paso * (float(i) + 0.5f)), D::kRow * a.s, l[i].c_str(), i == 0, false,
                (D::kX1 - D::kX0 - 2 * D::kText) * a.s);
  }
  return y1;
}
void Bocadillo(ImDrawList* dl, const S::Area& a, const std::string& s) { D::Bubble(dl, a, s.c_str()); }
void Cara(ImDrawList* dl, const S::Area& a, int id, float x, float y, float h, int alfa = 255) {
  if (const S::Pic p = S::Img(("caras_cab/" + Num(id)).c_str())) {
    const float w = h * p.w / std::max(p.h, 1.0f);
    S::DrawPic(dl, p, a.At(x - w * 0.5f, y - h * 0.5f), a.At(x + w * 0.5f, y + h * 0.5f), ImVec4(0, 0, 0, 0),
               IM_COL32(255, 255, 255, alfa));
  }
}
// Estrella de maestro (la letra del juego no la tiene): pentagono de dentro y cinco puntas, dorada con perfil oscuro.
void Estrella(ImDrawList* dl, ImVec2 c, float r) {
  for (const auto& [rad, col] : {std::pair<float, ImU32>{r + 2.0f, IM_COL32(90, 40, 5, 255)},
                                 std::pair<float, ImU32>{r, IM_COL32(255, 205, 40, 255)}}) {
    ImVec2 in[5], out[5];
    for (int i = 0; i < 5; ++i) {
      const float ang = -1.5708f + 1.2566f * float(i), ang2 = ang + 0.6283f;   // punta y valle (36 grados mas)
      out[i] = ImVec2(c.x + std::cos(ang) * rad, c.y + std::sin(ang) * rad);
      in[i] = ImVec2(c.x + std::cos(ang2) * rad * 0.42f, c.y + std::sin(ang2) * rad * 0.42f);
    }
    ImVec2 pent[5];
    for (int i = 0; i < 5; ++i) pent[i] = in[(i + 4) % 5];   // valles en orden de giro
    dl->AddConvexPolyFilled(pent, 5, col);
    for (int i = 0; i < 5; ++i) dl->AddTriangleFilled(in[(i + 4) % 5], out[i], in[i], col);
  }
}
// Carrusel de estilos del Modo Heroe (heroe.cpp): cinco caras con su nombre, la de en medio es el estilo elegido (franja
// azul, cara grande, nombre brillante). Los maestros llevan estrella. `activo`: salen las flechas del juego. LB/RB
// mueven el carrusel (en la creacion tambien izquierda/derecha sobre la fila Estilo); y1 - y0 >= 120.
void CarruselEstilos(ImDrawList* dl, const S::Area& a, float y0, float y1, float t, bool activo) {
  S::Frame(dl, a.At(D::kX0, y0), a.At(D::kX1, y1), a.s);
  const float paso = 120, hc = std::min(64.0f, (y1 - y0) - 66.0f), hl = hc * 0.72f;
  const float yf = y0 + D::kLine + 4 + hc * 0.5f, yn = y0 + D::kLine + 8 + hc + 11;   // caras y nombres
  S::Highlight(dl, a.At(D::kCx - paso * 0.5f + 4, y0 + D::kLine + 1), a.At(D::kCx + paso * 0.5f - 4, y1 - D::kLine - 1), t);
  for (int i = -2; i <= 2; ++i) {
    const int id = H::EstiloVecino(i);
    const float x = D::kCx + paso * float(i), h = i == 0 ? hc : hl;
    Cara(dl, a, id, x, yf, h, i == 0 ? 255 : (i == -1 || i == 1 ? 170 : 110));
    if (H::EsMaestro(id)) {
      const S::Pic p = S::Img(("caras_cab/" + Num(id)).c_str());
      const float w = p ? h * p.w / std::max(p.h, 1.0f) : h;
      Estrella(dl, a.At(x + w * 0.5f - 3, yf - h * 0.5f + 5), (i == 0 ? 9.0f : 7.0f) * a.s);
    }
    S::MenuText(dl, a.At(x, yn), (i == 0 ? 24.0f : 18.0f) * a.s, M::Nombre(id).c_str(), i == 0, i != 0, (paso - 8) * a.s);
  }
  if (activo) S::Arrows(dl, a.At(D::kX0 - 10, y0), a.At(D::kX1 + 10, y1), 36 * a.s, t);
}
const char* Aceptar() { return L("Aceptar", "OK", "Valider", "OK", "Conferma"); }
const char* Atras() { return L("Atrás", "Back", "Retour", "Zurück", "Indietro"); }
std::string Vida(int v, int m) { return Lang("Vida ", "Health ", "Vie ", "Leben ", "Vita ") + Num(v) + " / " + Num(m); }

// Siguiente luchador jugable (dir +1/-1) para el selector.
int Siguiente(int id, int dir) { return M::SiguienteJugable(id, dir); }

// Rogue nuevo: guardar y salir o acabar una partida devuelve a la pantalla de caminos, con el mismo luchador.
void VolverACaminos(int jugador, int traje) {
  if (!dbz3::rogue::nuevo::Activo()) return;   // el clasico vuelve al menu principal, como siempre
  g_entrada = 5;
  g_sel = 0;
  g_jugador = jugador;
  g_traje = traje;
  g_vista = kSelector;
  REXLOG_INFO("dbz3 rpg: Dragon Rogue: de vuelta a los caminos ({})", g_runs.count(M::kRogue) ? "partida a medias" : "sin partida");
}

const char* AvisoSaldoLegado() {
  return L("Hay un movimiento antiguo de Zenie sin verificar.", "An old Zenie transaction could not be verified.",
           "Une ancienne transaction de Zenie n'a pas pu être vérifiée.",
           "Eine alte Zenie-Buchung konnte nicht geprüft werden.",
           "Impossibile verificare un vecchio movimento in Zenie.");
}

void DibujarSelector(ImDrawList* dl, const S::Area& a, float t, uint16_t p) {
  if (g_entrada == 5) {   // ROG-05: pantalla 01 de Dragon Rogue (rogue_caminos.cpp): camino, luchador y Retos clasicos
    const auto rog = g_runs.find(M::kRogue);
    const bool a_medias = rog != g_runs.end() || dbz3::rogue::RecuperacionPendiente();
    if (!a_medias && (p & kLeft)) g_jugador = Siguiente(g_jugador, -1), g_traje = 0;
    if (!a_medias && (p & kRight)) g_jugador = Siguiente(g_jugador, +1), g_traje = 0;
    const char* aviso = g_aviso.empty() && g_aviso_saldo_legado ? AvisoSaldoLegado() : g_aviso.c_str();
    switch (dbz3::rogue::PantallaCaminos(dl, a, t, p, rog != g_runs.end() ? rog->second.jugador : g_jugador,
                                        a_medias, g_zeni, aviso)) {
      case 1: Empezar(M::kRogue); break;
      case 2: Guardar(); g_vista = kCerrada; break;
      case 3: g_entrada = 6; g_sel = 0; g_aviso.clear(); break;   // Retos clasicos: el selector de siempre (B vuelve)
      case 4: dbz3::rogue::AbrirDiario(); break;   // ROG-07 (rogue_resultado.cpp)
      case 5: dbz3::rogue::AbrirKami(); break;     // ROG-06
      case 6:   // Rogue nuevo: X dos veces abandona la partida a medias
        REXLOG_INFO("dbz3 rpg: Dragon Rogue: partida abandonada con confirmacion");
        g_runs.erase(M::kRogue);
        Guardar();
        break;
      default: break;
    }
    return;
  }
  const std::vector<int>& lista = Retos(g_entrada);
  const int n = int(lista.size());
  g_sel = std::clamp(g_sel, 0, n - 1);
  if (p & (kUp | kDown)) g_aviso.clear();   // el aviso de un reto que no arranco no se queda pegado a los demas
  if (p & kUp) g_sel = (g_sel + n - 1) % n;
  if (p & kDown) g_sel = (g_sel + 1) % n;
  const int modo = lista[size_t(g_sel)];
  const bool torres = modo == M::kTorres;
  if (torres && g_runs.find(modo) == g_runs.end()) {   // LB/RB: torre de la semana o una fija
    if (p & kLb) g_cursor2 = (g_cursor2 + 2) % 3;
    if (p & kRb) g_cursor2 = (g_cursor2 + 1) % 3;
  }
  if (modo != M::kHeroe) {   // izquierda/derecha: el luchador (el heroe es el suyo)
    if (p & kLeft) g_jugador = Siguiente(g_jugador, -1), g_traje = 0;
    if (p & kRight) g_jugador = Siguiente(g_jugador, +1), g_traje = 0;
  }   // heroe: se crea en su pantalla (kHeroeP) al pulsar A
  if (p & kB) {
    Guardar();
    if (g_entrada == 6) g_entrada = 5, g_sel = 0;   // ROG-05: de Retos clasicos a la pantalla 01
    else g_vista = kCerrada;
    return;
  }
  if (p & kA) {
    Guardar();   // la receta del heroe
    Empezar(modo);
    if (g_vista != kSelector) return;
  }
  const char* titulos[3] = {M::NombreModo(M::kTorre), M::NombreModo(M::kSupervivencia), M::NombreModo(M::kKumite)};
  if (g_entrada == 5) S::BannerBeta(dl, a, M::NombreModo(M::kRogue));   // ROG-01
  else if (g_entrada == 6) S::BannerBeta(dl, a, L("Retos clásicos", "Classic challenges", "Défis classiques", "Klassische Herausforderungen", "Sfide classiche"));   // ROG-05
  else S::Banner(dl, a, titulos[std::clamp(g_entrada, 0, 2)]);
  // arriba: el luchador (o la variante del heroe), con las flechas del juego
  // (alto 84: la cara del marcador, 50 px, cabe dentro de la linea del marco)
  constexpr float kSelH = 84;
  const ImVec2 g0 = a.At(D::kX0 + 60, D::kTop), g1 = a.At(D::kX1 - 60, D::kTop + kSelH);
  S::Frame(dl, g0, g1, a.s);
  std::string quien;
  const int heroe = g_runs.count(M::kHeroe) ? H::CuerpoDe(g_runs[M::kHeroe].extra, g_runs[M::kHeroe].jugador)
                                            : H::Cuerpo();   // el de la partida o el creado
  if (modo == M::kHeroe) {
    quien = Lang("Héroe: ", "Hero: ", "Héros : ", "Held: ", "Eroe: ") + M::Nombre(heroe) + "  -  " + H::LineaNivel(0);
  } else {
    quien = M::Nombre(g_jugador);
  }
  Cara(dl, a, modo == M::kHeroe ? heroe : g_jugador, D::kX0 + 60 + D::kLine + 40, D::kTop + kSelH * 0.5f, 50);
  S::MenuText(dl, ImVec2((g0.x + g1.x) * 0.5f + 30 * a.s, (g0.y + g1.y) * 0.5f), D::kHead * a.s, quien.c_str(), true,
              false, g1.x - g0.x - 160 * a.s);
  S::Arrows(dl, ImVec2(g0.x - 18 * a.s, g0.y), ImVec2(g1.x + 18 * a.s, g1.y), 40 * a.s, t);
  // la lista de retos
  std::vector<std::string> filas;
  // Entre el selector y el bocadillo caben cinco filas. En Retos clásicos hay nueve.
  constexpr int visibles = 5;
  const int inicio = std::clamp(g_sel - visibles / 2, 0, std::max(0, n - visibles));
  for (int i = inicio; i < std::min(n, inicio + visibles); ++i) {
    const int m = lista[size_t(i)];
    std::string f = M::NombreModo(m);
    if (n > visibles && i == g_sel) f += " (" + Num(i + 1) + "/" + Num(n) + ")";
    if (m == M::kHeroe) f += " (beta)";   // el Heroe se anuncia como beta tambien en la lista del Kumite
    int gid = 0, gg = 0;
    if (g_runs.count(m) || (m <= M::kKumite && M::Guardado(m, &gid, &gg))) f += Lang("  (a medias)", "  (in progress)", "  (en cours)", "  (läuft)", "  (in corso)");
    filas.push_back(f);
  }
  Lista(dl, a, D::kTop + kSelH + D::kGap, filas, g_sel - inicio, t);
  // bocadillo: que es, record y Zenie (y la torre / las tecnicas)
  std::string s = Descripcion(modo);
  if (torres) {
    const int sem = SemanaUtc(), tw = TorreDeLaSemana(sem);
    const int elegida = g_runs.count(modo) ? g_runs[modo].extra : g_cursor2 == 0 ? tw : g_cursor2 - 1;
    const Torre& tr = kTorres[elegida];
    const std::string idx_torre = g_runs.count(modo) ? std::string()
                                                     : " (" + Num(g_cursor2 + 1) + "/3)";
    s += "\n" + std::string(T::T("LB/RB", "LB/RB")) + idx_torre + ": " +
         (g_cursor2 == 0 && !g_runs.count(modo) ? Lang("de la semana: ", "weekly: ", "de la semaine : ", "Wochenturm: ",
                                                        "della settimana: ")
                                                : std::string()) +
         Tr(tr.es, tr.en) + " - " + Num(tr.tiempo) + " s (" +
         L(tr.mod_es, tr.mod_en, tr.mod_fr, tr.mod_de, tr.mod_it) + ")";
  } else if (modo == M::kHeroe && g_runs.count(modo) && g_runs[modo].ganados > 0) {   // a medias: su estilo y su saga
    const Run& hr = g_runs[modo];   // en lugar de la descripcion (que ya se leyo): cabe todo con letra grande
    s = Lang("Estilo: ", "Style: ", "Style : ", "Stil: ", "Stile: ") + M::Nombre(hr.jugador) + "  -  " +
        H::NombreSaga(hr.tecnicas) + " " + Num(hr.ganados + 1) + "/" + Num(H::Combates(hr.tecnicas)) + "\n" +
        H::LineaNivel(hr.heroe_pendientes);
  }
  int id = 0, mejor = 0, total = 0, comp = 0;
  if (M::Record(modo, &id, &mejor, &total, &comp)) {
    s += "\n" + Lang("Récord: ", "Record: ", "Record : ", "Rekord: ", "Record: ") + Num(mejor) + "/" + Num(total) + " (" +
         M::Nombre(id) + ")" + (comp > 0 ? "  x" + Num(comp) : "");
  }
  if (modo == M::kTienda && g_tienda_record > 0) {
    s += Lang("  Zenie: ", "  Zenie: ", "  Zenie : ", "  Zenie: ", "  Zenie: ") + Num(g_tienda_record);
  }
  s += "\n" + Lang("Monedero: ", "Wallet: ", "Porte-monnaie : ", "Geldbörse: ", "Portafoglio: ") + Num(g_zeni) + " Zenie";
  if (!g_rango.empty()) s += "   " + g_rango;
  if (g_solo_lectura) {
    s += "\n" + Lang("(rpg.toml es de una versión más nueva: no se guarda)", "(rpg.toml is from a newer version: not saved)",
                     "(rpg.toml vient d'une version plus récente : non enregistré)",
                     "(rpg.toml stammt aus einer neueren Version: wird nicht gespeichert)",
                     "(rpg.toml è di una versione più recente: non viene salvato)");
  }
  if (!g_aviso.empty()) s = g_aviso;
  else if (g_aviso_saldo_legado) {
    s += "\n";
    s += AvisoSaldoLegado();
  }
  Bocadillo(dl, a, s);
  std::vector<std::pair<const char*, const char*>> ayuda = {
      {"A", modo == M::kHeroe ? (g_runs.count(modo) && g_runs[modo].ganados > 0 ? T::T("Continuar", "Continue") : T::T("Crear héroe", "Create hero"))
                                : L("Empezar", "Start", "Commencer", "Starten", "Inizia")}};
  if (torres && !g_runs.count(modo)) {
    ayuda.push_back({"LB", ""});
    ayuda.push_back({"RB", L7("Torre", "Tower", "Tour", "Turm", "Torre", "Torre", "塔")});
  }
  ayuda.push_back({"B", Atras()});
  D::Help(dl, a, ayuda);
}

// Mision 100: LB/RB la pagina, arriba/abajo la mision, izquierda/derecha el luchador, A empieza, B sale.
void DibujarM100(ImDrawList* dl, const S::Area& a, float t, uint16_t p) {
  const int antes = g_pagina * 5 + g_cursor;
  if (p & kLb) g_pagina = (g_pagina + kNumPaginas - 1) % kNumPaginas;
  if (p & kRb) g_pagina = (g_pagina + 1) % kNumPaginas;
  if (p & kUp) g_cursor = (g_cursor + 4) % 5;
  if (p & kDown) g_cursor = (g_cursor + 1) % 5;
  g_cursor = std::clamp(g_cursor, 0, 4);
  if (p & kLeft) g_jugador = Siguiente(g_jugador, -1), g_traje = 0;
  if (p & kRight) g_jugador = Siguiente(g_jugador, +1), g_traje = 0;
  const int n = g_pagina * 5 + g_cursor;
  if (n != antes) g_aviso.clear();
  if (p & kB) {
    Guardar();
    g_vista = kCerrada;
    return;
  }
  const bool abierta = PaginaAbierta(g_pagina);
  if (p & kA) {
    if (!abierta) {
      g_aviso = Lang("Supera 3 misiones de la página anterior para abrir esta.",
                     "Clear 3 missions of the previous page to open this one.",
                     "Réussis 3 missions de la page précédente pour ouvrir celle-ci.",
                     "Schaffe 3 Missionen der vorigen Seite, um diese zu öffnen.",
                     "Supera 3 missioni della pagina precedente per aprire questa.");
    } else {
      g_m100_sel = n;
      Empezar(M::kMision);
      if (g_vista != kMisionP) return;
    }
  }
  S::Banner(dl, a, M::NombreModo(M::kMision));
  // arriba a la derecha: la pagina (LB/RB) con las flechas del juego
  constexpr float c0 = D::kCornerY0, c1 = D::kTop - 24;
  const ImVec2 q0 = a.At(D::kCornerX0, c0), q1 = a.At(D::kX1, c1);
  S::Frame(dl, q0, q1, a.s);
  const std::string pag = Lang("Página ", "Page ", "Page ", "Seite ", "Pagina ") + Num(g_pagina + 1) + "/" +
                          Num(kNumPaginas) + "  " + M::Nombre(kPaginas[g_pagina].jefe);
  S::MenuText(dl, ImVec2((q0.x + q1.x) * 0.5f, (q0.y + q1.y) * 0.5f), D::kRow * a.s, pag.c_str(), true, !abierta,
              q1.x - q0.x - 80 * a.s);
  S::Arrows(dl, ImVec2(q0.x - 18 * a.s, q0.y), ImVec2(q1.x + 18 * a.s, q1.y), 36 * a.s, t);
  // el luchador (como el selector de retos)
  constexpr float kSelH = 84;
  const ImVec2 g0 = a.At(D::kX0 + 60, D::kTop), g1 = a.At(D::kX1 - 60, D::kTop + kSelH);
  S::Frame(dl, g0, g1, a.s);
  Cara(dl, a, g_jugador, D::kX0 + 60 + D::kLine + 40, D::kTop + kSelH * 0.5f, 50);
  float izq = 0, der = 0;   // caras de la mision: aliado junto al jugador; rivales a la derecha (la ficha de T3)
  if (abierta) {
    const MisionM100 x = MisionDe(n, g_jugador);
    if (x.aliado >= 0) Cara(dl, a, x.aliado, D::kX0 + 60 + D::kLine + 96, D::kTop + kSelH * 0.5f, 50), izq = 56;
    for (size_t k = 0; k < x.rivales.size(); ++k)
      Cara(dl, a, x.rivales[x.rivales.size() - 1 - k], D::kX1 - 60 - D::kLine - 52 - 56 * float(k), D::kTop + kSelH * 0.5f, 50);
    der = 56 * float(x.rivales.size()) + 30;
    S::MenuText(dl, a.At(D::kX1 - 60 - D::kLine - 52 - der + 26, D::kTop + kSelH * 0.5f), D::kSmall * a.s, "VS", false, true);
  }
  S::MenuText(dl, ImVec2((g0.x + g1.x) * 0.5f + (30 + izq - der) * 0.5f * a.s, (g0.y + g1.y) * 0.5f), D::kHead * a.s,
              M::Nombre(g_jugador).c_str(), true, false, g1.x - g0.x - (160 + izq + der) * a.s);
  S::Arrows(dl, ImVec2(g0.x - 18 * a.s, g0.y), ImVec2(g1.x + 18 * a.s, g1.y), 40 * a.s, t);
  // las 5 misiones de la pagina con su mejor rango
  std::vector<std::string> filas;
  std::vector<bool> off;
  for (int k = 0; k < 5; ++k) {
    const int m = g_pagina * 5 + k;
    const char rg = g_m100[size_t(m)];
    filas.push_back(abierta ? Num(m + 1) + ". " + TituloMision(m) + (rg != '-' ? std::string("   [") + rg + "]" : "")
                            : Num(m + 1) + ". ???");
    off.push_back(!abierta);
  }
  Lista(dl, a, D::kTop + kSelH + 30, filas, g_cursor, t, off);
  int hechas = 0, eses = 0, zetas = 0;
  for (const char c : g_m100) hechas += c != '-', eses += c == 'S' || c == 'Z', zetas += c == 'Z';
  if (M::PremioUnico()) {   // MODOS-04: Z deja de contarse también como S
    eses = 0;
    zetas = 0;
    for (const char c : g_m100) {
      eses += c == 'S';
      zetas += c == 'Z';
    }
  }
  std::string b = abierta ? std::string(NombreMision(n)) + ": " + TextoMision(n, g_jugador) + "\n" +
                                Lang("Premio: ", "Prize: ", "Prix : ", "Preis: ", "Premio: ") +
                                Num(PremioDe(M::kMision, n)) + " Zenie"
                          : Lang("Página cerrada: supera 3 misiones de la anterior.",
                                 "Page locked: clear 3 missions of the previous one.",
                                 "Page fermée : réussis 3 missions de la précédente.",
                                 "Seite gesperrt: schaffe 3 Missionen der vorigen.",
                                 "Pagina chiusa: supera 3 missioni della precedente.");
  b += "\n" + Lang("Superadas ", "Cleared ", "Réussies ", "Geschafft ", "Superate ") + Num(hechas) + "/" + Num(kNumMisiones) +
       Lang("   Rango S ", "   S rank ", "   Rang S ", "   Rang S ", "   Grado S ") + Num(eses) + "   Z " + Num(zetas) +
       "   " + std::string(T::T("LB/RB:", "LB/RB:")) + " " + Lang("página", "page", "page", "Seite", "pagina");
  if (!g_aviso.empty()) b = g_aviso;
  Bocadillo(dl, a, b);
  D::Help(dl, a, {{"A", L("Empezar", "Start", "Commencer", "Starten", "Inizia")}, {"B", Atras()}});
}

// Modo Heroe (beta): creacion del heroe (heroe.cpp). Arriba/abajo la fila, izquierda/derecha la cambia, LB/RB cambian
// el estilo (carrusel de abajo) desde cualquier fila, A en "Empezar" lanza la mision con ese cuerpo, traje y estilo
// (bonus y tecnicas si es maestro); B vuelve al selector. Frente 10: la fila Moveset elige el donante de los golpes.
// Fichas de heroe: Y pasa a la siguiente; X crea una nueva (heroe base). Cada cambio guarda antes el heroe de la
// pantalla en su ficha (Guardar la exporta) y despues carga la del destino.
// studies 8 H1: con un combate de la saga a medias (partida del heroe con combates ganados) no se cambia de ficha:
// la partida es de la ficha activa y su progreso se apunta en ella al acabar.
bool FichaBloqueada() {
  const auto it = g_runs.find(M::kHeroe);
  if (it == g_runs.end() || it->second.ganados <= 0) return false;
  g_aviso = T::T("Tienes una saga a medias con este héroe: termínala antes de cambiar de ficha.",
                 "You have a saga in progress with this hero: finish it before switching slots.");
  REXLOG_INFO("dbz3 heroe: cambio de ficha bloqueado (saga a medias, combate {})", it->second.ganados + 1);
  return true;
}
void CambiarFicha(int d) {
  const int n = dbz3::cac::NumSlots();
  if (FichaBloqueada()) return;
  Guardar();
  dbz3::cac::ElegirSlot((dbz3::cac::SlotActivo() + d + n) % n);
  H::Importar(dbz3::cac::SlotActivo());
  Guardar();
}
void NuevaFicha() {
  if (dbz3::cac::NumSlots() >= dbz3::cac::kMaxSlots) {
    g_aviso = T::T("Ya tienes 3 héroes: archiva uno en la lista de héroes.", "You already have 3 heroes: archive one in the hero list.");
    return;
  }
  if (FichaBloqueada()) return;
  Guardar();
  H::Importar(H::NuevaFichaPropia());
  Guardar();
}

void DibujarHeroe(ImDrawList* dl, const S::Area& a, float t, uint16_t p) {
  constexpr int kFilas = 9;   // raza, cuerpo, apariencia, estilo, moveset, aura, puntos (PH), maestros, empezar
  {   // PRUEBA (solo pruebas.py): DBZ3_TEST_HEROE_ABRIR=1 entra en Select Master, =2 en el creador, sin teclear el camino
    static const char* ab = std::getenv("DBZ3_TEST_HEROE_ABRIR");
    static bool hecho = false;
    if (ab && !hecho) {
      hecho = true;
      if (*ab == '1') {
        dbz3::heroe_ui::AbrirMaestros();
        g_vista = kHeroeMaestro;
      } else {
        dbz3::heroe_ui::AbrirCrear(false);
        g_vista = kHeroeCrear;
      }
      return;
    }
  }
  g_cursor = std::clamp(g_cursor, 0, kFilas + 1);   // C4: 0..8, la 9 (color del ki, en Combate) y la 10 (piezas B3/XV2, en Apariencia)
  if (p & (kUp | kDown | kLeft | kRight | kLb | kRb)) g_aviso.clear();
  static int g_tab_h = 0;   // C4: pestana (0 Apariencia, 1 Combate, 2 Progreso); "Empezar" (fila 8) es fijo en las tres
  auto filas_tab = [&]() {
    std::vector<int> v;
    for (int f = g_tab_h * 3; f < std::min(g_tab_h * 3 + 3, kFilas - 1); ++f) v.push_back(f);
    if (g_tab_h == 0) v.push_back(kFilas + 1);   // fila 10: piezas Budokai 3 / Xenoverse 2
    if (g_tab_h == 1) v.push_back(kFilas);   // fila 9: color del ki
    v.push_back(kFilas - 1);
    return v;
  };
  {
    std::vector<int> v = filas_tab();
    if (std::find(v.begin(), v.end(), g_cursor) == v.end()) {
      g_tab_h = g_cursor == kFilas + 1 ? 0 : std::clamp(g_cursor / 3, 0, 2);
      v = filas_tab();
    }
    int i = int(std::find(v.begin(), v.end(), g_cursor) - v.begin());
    const int nv = int(v.size());
    if (p & kUp) i = (i + nv - 1) % nv;
    if (p & kDown) i = (i + 1) % nv;
    g_cursor = v[size_t(i)];
  }
  if ((p & kRight) && g_cursor == kFilas - 1) {   // studies 8 fase 2 (H5): Derecha en "Empezar" abre el mapa
    dbz3::heroe_ui::AbrirMapa();
    g_vista = kHeroeMapa;
    return;
  }
  static bool colores_cambiados = false;   // C4: aura / ki de color: el heroe propio se remonta al salir de la pantalla
  if (p & (kLeft | kRight)) colores_cambiados = colores_cambiados || g_cursor == 5 || g_cursor == 9 || g_cursor == kFilas + 1;
  if (p & kLeft) H::Mover(g_cursor, -1);
  if (p & kRight) H::Mover(g_cursor, +1);
  if (p & (kLb | kRb)) {   // C4: LB/RB cambian de pestana (Apariencia / Combate / Progreso)
    g_tab_h = (g_tab_h + ((p & kRb) ? 1 : 2)) % 3;
    g_cursor = g_tab_h * 3;
  }
  if (const int ssj = H::SsjAvisoPendiente())   // 25/10: desbloqueo Super Saiyan (victoria clave en Dragon Universe)
    g_aviso = H::RazaHeroe() == 10 ? T::T("¡Has despertado la forma dorada! Equipada en tus combates: P+K+G con el ki lleno.",
                                         "You awakened the Golden form! Equipped in your fights: P+K+G with full ki.")
              : H::RazaHeroe() == 11 || H::RazaHeroe() == 12
                    ? T::T("¡Has despertado la Purificación! Equipada en tus combates: P+K+G con el ki lleno.",
                           "You awakened Purification! Equipped in your fights: P+K+G with full ki.")
              : ssj == 1 ? T::T("¡Has despertado el Super Saiyan! Equipado en tus combates: P+K+G con el ki lleno.",
                              "You awakened Super Saiyan! Equipped in your fights: P+K+G with full ki.")
                       : ssj == 2 ? T::T("¡Has alcanzado el Super Saiyan 2!", "You reached Super Saiyan 2!")
                                  : T::T("¡Has alcanzado el Super Saiyan 3!", "You reached Super Saiyan 3!");
  if (p & kY) CambiarFicha(+1);   // ficha de heroe (cac.toml): Y la siguiente, X una nueva
  const bool ui_nueva = dbz3::heroe_ui::v2::Activa();   // HEROE-V05-B: con el aspecto nuevo X = "Ranuras" (la lista)
  if ((p & kX) && !ui_nueva) NuevaFicha();
  if (p & (ui_nueva ? uint16_t(kStart | kX) : kStart)) {   // K: lista de fichas (elegir / duplicar / archivar) sin salir del modo
    if (!FichaBloqueada()) {
      Guardar();
      dbz3::heroe_ui::AbrirSlots();
      g_vista = kHeroeLista;
      return;
    }
  }
  if ((p & kB) && colores_cambiados) {
    colores_cambiados = false;
    dbz3::heroe_ui::PedirCombate();
  }
  if ((p & kB) && g_hab) {   // la ficha se abrio desde la Habitacion: vuelve a ella
    Guardar();
    dbz3::heroe_ui::AbrirHabitacion(true);
    g_vista = kHeroeHabitacion;
    return;
  }
  if ((p & 0x0020) && dbz3::heroe_ui::HabitacionActiva()) {   // BACK (Select): la Habitacion, la casa del heroe (beta, apagada de serie)
    g_hab = true;
    dbz3::heroe_ui::AbrirHabitacion();
    g_vista = kHeroeHabitacion;
    return;
  }
  if (p & kB) {
    Guardar();
    g_vista = g_entrada == 4 ? kCerrada : kSelector;   // entrada propia del HUB: B vuelve al HUB
    return;
  }
  if (p & kA) {
    if (g_cursor == 2) {   // studies 8 H3: Apariencia -> pantalla Create (UT); Y dentro pasa a Edit (pelo)
      dbz3::heroe_ui::AbrirCrear(false);
      g_vista = kHeroeCrear;
      return;
    }
    if (g_cursor == 3) {   // DS144: Estilo -> lista de estilos desbloqueados (se aplica al combate siguiente)
      dbz3::heroe_ui::AbrirMovesets(true);
      g_vista = kHeroeMoveset;
      return;
    }
    if (g_cursor == 4) {   // studies 8 fase 2: Moveset -> pantalla con la lista de movesets
      dbz3::heroe_ui::AbrirMovesets();
      g_vista = kHeroeMoveset;
      return;
    }
    if (g_cursor == 7) {   // studies 8 H4: Maestros -> Select Master (UT)
      dbz3::heroe_ui::AbrirMaestros();
      g_vista = kHeroeMaestro;
      return;
    }
    if (g_cursor == 6 && H::DeshacerPH()) {
      // fila Puntos: A recupera el ultimo punto gastado; sin nada que recuperar baja de fila, como siempre
    } else if (g_cursor != kFilas - 1) {
      const std::vector<int> v = filas_tab();
      const auto it = std::find(v.begin(), v.end(), g_cursor);
      if (it != v.end() && it + 1 != v.end()) g_cursor = *(it + 1);
    } else {
      // fichas montadas antes de existir el rotulo del nombre (mods/heroe_nombres): se monta (se ve en la sesion siguiente)
      if (colores_cambiados || dbz3::heroe_ui::FaltaRotuloNombre()) dbz3::heroe_ui::PedirCombate();
      colores_cambiados = false;
      Guardar();   // la receta
      static bool avisado = false;   // montaje fallido: el primer A avisa, el segundo sigue con las misiones
      if (dbz3::heroe_ui::MontajeFallido() && !avisado) {
        avisado = true;   // se queda en esta pantalla con el aviso en rojo; otro A sigue con las misiones
        g_aviso = T::T(kAvisoMontajeEs, kAvisoMontajeEn);
      } else {
        avisado = false;
        Empezar(M::kHeroe);
        if (g_vista != kHeroeP) return;
      }
    }
  }
  const std::string ficha = std::string(T::T("Ficha ", "Slot ")) + std::to_string(dbz3::cac::SlotActivo() + 1) +
                            "/" + std::to_string(dbz3::cac::NumSlots());
  std::vector<std::string> filas;   // C4: la pantalla la dibuja heroe_ui::Principal (antes: lista centrada + Kaio + carrusel)
  for (int f = 0; f <= kFilas + 1; ++f) filas.push_back(H::Fila(f));
  // La ficha nueva ya muestra las estadísticas. Deja el pie para la acción de la fila.
  std::string b = g_aviso;
  if (b.empty()) {
    if (g_cursor == 7) b = H::DetalleMaestros();
    else if (g_cursor == 6) b = H::DetallePH();
    else if (!ui_nueva && g_cursor != kFilas + 1) b = H::Detalle();
    else if (g_cursor == kFilas - 1) b = H::NombreSagaEnCurso();
  }
  if (g_aviso.empty()) {   // F3: que es cada fila (ayudas_tutoriales.md, seccion 5)
    static const char* const kAyuda[kFilas][5] = {
        {"Raza: decide qué cuerpos y trajes puedes elegir.", "Race: decides which bodies and costumes you can pick.",
         "Race : décide quels corps et costumes tu peux choisir.", "Rasse: bestimmt, welche Körper und Kostüme du wählen kannst.",
         "Razza: decide quali corpi e costumi puoi scegliere."},
        {"Cuerpo: el modelo que usa tu héroe en combate.", "Body: the model your hero uses in battle.",
         "Corps : le modèle que ton héros utilise en combat.", "Körper: das Modell, das dein Held im Kampf nutzt.",
         "Corpo: il modello che il tuo eroe usa in combattimento."},
        {"Apariencia: el traje de ese cuerpo. A: pantalla Crear / Editar (colores, logo, scouter, pelo).",
         "Look: the costume of that body. A: Create / Edit screen (colors, logo, scouter, hair).",
         "Apparence : le costume de ce corps. A : écran Créer / Éditer.",
         "Aussehen: das Kostüm dieses Körpers. A: Erstellen / Bearbeiten.",
         "Aspetto: il costume di quel corpo. A: schermata Crea / Modifica."},
        {},   // estilo: su texto va aparte (T::T)
        {},   // moveset: su texto va aparte (T::T)
        {"Aura: la que sale al cargar ki en combate.", "Aura: the one shown when charging ki in battle.",
         "Aura : celle qui sort en chargeant le ki.", "Aura: die beim Ki-Aufladen im Kampf.",
         "Aura: quella che esce caricando il ki."},
        {"Puntos: izquierda los gasta en vida (+100), derecha en daño (+2%). Se ganan al vencer.",
         "Points: left spends them on health (+100), right on damage (+2%). Earned by winning.",
         "Points : gauche = vie (+100), droite = dégâts (+2 %). On les gagne en gagnant.",
         "Punkte: links für Leben (+100), rechts für Schaden (+2 %). Gibt es für Siege.",
         "Punti: sinistra per la vita (+100), destra per i danni (+2%). Si ottengono vincendo."},
        {"Maestros: A abre la elección de maestro. Al 60% de entrenamiento abres su técnica clave; entrenado, da su cápsula en cada combate.",
         "Masters: A opens Select Master. At 60% training you unlock their key technique; trained, they give their capsule in every fight.",
         "Maîtres : chaque saga terminée en entraîne un. À 60 % d'entraînement tu débloques sa technique clé ; entraîné, il donne sa technique (une capsule) à chaque combat.",
         "Meister: jede abgeschlossene Saga trainiert einen. Ab 60 % Training erhältst du seine Schlüsseltechnik; trainiert, gibt er seine Technik (eine Kapsel) in jedem Kampf.",
         "Maestri: ogni saga completata ne allena uno. Al 60% di allenamento sblocchi la sua tecnica chiave; allenato, dà la sua tecnica (una capsula) in ogni combattimento."},
        {"Empieza la misión. Cada victoria da experiencia y sube el nivel.",
         "Start the mission. Each win gives experience and raises the level.",
         "Commence la mission. Chaque victoire donne de l'expérience et fait monter le niveau.",
         "Starte die Mission. Jeder Sieg gibt Erfahrung und erhöht das Level.",
         "Inizia la missione. Ogni vittoria dà esperienza e fa salire il livello."}};
    const auto& h = kAyuda[std::clamp(g_cursor, 0, kFilas - 1)];
    const bool fila_ki = g_cursor == kFilas;
    if (!b.empty()) b += '\n';
    b += (g_cursor == kFilas + 1
              ? (H::Xv2Instalado()
                     ? T::T("Piezas: Budokai 3 usa las de tus personajes nativos. Xenoverse 2 usa las de tu juego (EXPERIMENTAL).",
                            "Parts: Budokai 3 uses your native characters' parts. Xenoverse 2 uses your game's (EXPERIMENTAL).")
                     : dbz3::settings::Xv2Instalado()
                     ? T::T("Falta el lector de XV2. Descarga «Herramientas y datos de conversión» en Nova's Mods.",
                            "The XV2 reader is missing. Download \"Conversion tools and data\" in Nova's Mods.")
                     : T::T("Piezas: Xenoverse 2 requiere tenerlo instalado. Usas las piezas de Budokai 3.",
                            "Parts: Xenoverse 2 requires it to be installed. You are using Budokai 3 parts."))
          : fila_ki ? T::T("Ki: el color de los efectos de tus técnicas. Se abren con los maestros (p. ej. ki dorado con Goku).",
                          "Ki: the color of your techniques' effects. Unlocked with the masters (e.g. golden ki with Goku).")
          : g_cursor == 3 ? T::T("Estilo: cómo peleas (los golpes de otro luchador). La estrella marca a "
                               "un maestro, que da bonus.",
                               "Style: how you fight (another fighter's moves). The star marks a "
                               "master, who gives a bonus.")
          : g_cursor == 4 ? T::T("Golpes: de quién son (animaciones, combos y cámara). A: lista. "
                                 "El estilo pone la vida, el daño y las transformaciones.",
                                 "Moveset: whose moves you use (animations, combos and camera). A: moveset list. The style "
                                 "keeps health, damage and transformations.")
          : g_cursor == kFilas - 1 ? T::T("A: empieza la saga siguiente. Derecha: el mapa del mundo (las sagas, "
                                          "tu héroe y el radar de las Bolas de Dragón).",
                                          "A: start the next saga. Right: the world map (sagas, your hero and the "
                                          "Dragon Ball radar).")
                                   : L(h[0], h[1], h[2], h[3], h[4]));
  }
  // el montaje corre aparte y puede fallar tras salir a las misiones: al volver a esta pantalla el aviso sigue ahi
  const std::string aviso_montaje = g_aviso.empty() && dbz3::heroe_ui::MontajeFallido() ? std::string(T::T(kAvisoMontajeEs, kAvisoMontajeEn)) : g_aviso;
  dbz3::heroe_ui::Principal(dl, a, t, g_cursor, g_tab_h, filas, b, aviso_montaje, ficha);
  if (dbz3::heroe_ui::v2::Activa()) {   // HEROE-V05-B (maqueta 03): pastilla corta A / X Ranuras / B. LB/RB van en las
    // pestanas; X abre la lista de fichas (elegir, crear, duplicar, archivar: lo de "Ficha nueva", Y y Start); Y y Start
    // siguen igual. "Ficha 1/1" de arriba pasa aqui (solo con mas de una ficha).
    const int nf = dbz3::cac::NumSlots();
    const std::string ranuras = std::string(T::T("Ranuras", "Slots")) +
                                (nf > 1 ? " " + std::to_string(dbz3::cac::SlotActivo() + 1) + "/" + std::to_string(nf) : std::string());
    std::vector<std::pair<const char*, const char*>> ayuda = {{"A", g_cursor == kFilas - 1 ? L("Empezar", "Start", "Commencer", "Starten", "Inizia")
                                          : g_cursor == 6 && H::PuedeDeshacerPH() ? L("Deshacer", "Undo", "Annuler", "Zurück", "Annulla")
                                                                 : T::T("Elegir", "Select")},
                                    {"X", ranuras.c_str()},
                                    {"B", Atras()}};
    if (dbz3::heroe_ui::HabitacionActiva()) ayuda.insert(ayuda.end() - 1, {"BACK", T::T("Habitación", "Room")});
    dbz3::heroe_ui::v2::BarraAyuda(dl, dbz3::heroe_ui::v2::Lienzo(a), ayuda);
    return;
  }
  S::HelpLine(dl, a.At(600, 868), 38 * a.s,
              {{"A", g_cursor == kFilas - 1 ? L("Empezar", "Start", "Commencer", "Starten", "Inizia") : Aceptar()},
               {"B", Atras()},
               {"LB", T::T("Pestaña -", "Tab -")},
               {"RB", T::T("Pestaña +", "Tab +")},
               {"X", T::T("Ficha nueva", "New slot")},
               {"Y", T::T("Ficha", "Slot")},
               {"Start", T::T("Fichas", "Slots")}});
}

// Simulacion: un dia (entrenar / explorar / descansar) o, gastados los tres, el jefe.
void DibujarSim(ImDrawList* dl, const S::Area& a, float t, uint16_t p) {
  auto it = g_runs.find(M::kSimulacion);
  if (it == g_runs.end()) {
    g_vista = kSelector;
    return;
  }
  Run& r = it->second;
  if (g_sim_guardada) {   // MODOS-07: salir con B deja el aviso de partida guardada, como los demas retos
    S::Banner(dl, a, M::NombreModo(M::kSimulacion));
    Lineas(dl, a, D::kTop, {Lang("Partida guardada", "Run saved", "Partie sauvegardée", "Lauf gespeichert",
                                 "Partita salvata")});
    Bocadillo(dl, a, Lang("Tu avance queda guardado: la próxima vez sigues en este día.",
                          "Your progress is saved: next time you continue on this day.",
                          "Ton avance est sauvegardé : la prochaine fois, tu reprends ce jour-là.",
                          "Dein Fortschritt ist gespeichert: nächstes Mal machst du an diesem Tag weiter.",
                          "I tuoi progressi sono salvati: la prossima volta riprendi da questo giorno."));
    D::Help(dl, a, {{"A", Aceptar()}, {"B", Atras()}});
    if (p & (kA | kB)) {
      g_sim_guardada = false;
      g_vista = kSelector;
    }
    return;
  }
  const Sim s = SimDe(r);
  const bool jefe = s.dia > kSimDias;
  std::vector<std::string> ops;
  if (jefe) {
    ops = {Lang("¡Al combate contra ", "To battle against ", "Au combat contre ", "In den Kampf gegen ",
                "Allo scontro con ") + M::Nombre(kSimJefes[r.semilla % 3]) + "!"};
  } else {
    ops = {L("Entrenar", "Train", "S'entraîner", "Trainieren", "Allenarsi"),
           L("Explorar", "Explore", "Explorer", "Erkunden", "Esplorare"),
           L("Descansar", "Rest", "Se reposer", "Ausruhen", "Riposare")};
  }
  const int n = int(ops.size());
  g_cursor = std::clamp(g_cursor, 0, n - 1);
  if (p & kUp) g_cursor = (g_cursor + n - 1) % n;
  if (p & kDown) g_cursor = (g_cursor + 1) % n;
  if (p & kB) {   // la partida queda guardada en ese dia
    if (M::ModoPulido()) {   // MODOS-07: primero el aviso; A/B vuelven al selector
      g_sim_guardada = true;
      g_aviso.clear();
      return;
    }
    g_vista = kSelector;
    return;
  }
  static float ultima = -10.0f;
  if ((p & kA) && t - ultima < 0.5f) {
    REXLOG_INFO("dbz3 rpg: simulacion: pulsacion repetida ignorada");
    p &= ~kA;
  }
  if (p & kA) {
    ultima = t;
    if (jefe) {
      r.vida = s.vida;
      r.vida_max = s.vida_max;
      if (Lanzar(r, true)) g_vista = kCerrada;
      return;
    }
    r.eventos += "EXD"[g_cursor];   // un dia por eleccion (una pulsacion = un evento)
    Guardar();
    const Sim d = SimDe(r);
    g_aviso = L(d.ultimo_es.c_str(), d.ultimo_en.c_str(), d.ultimo_fr.c_str(), d.ultimo_de.c_str(), d.ultimo_it.c_str());
    REXLOG_INFO("dbz3 rpg: simulacion: dia {} -> {} (vida {}/{}, fuerza +{}%, fatiga {}, {} capsulas)", s.dia,
                "EXD"[g_cursor], d.vida, d.vida_max, d.fuerza, d.fatiga, d.caps.size());
    g_cursor = 0;
    return;
  }
  S::Banner(dl, a, M::NombreModo(M::kSimulacion));
  const std::string dia = jefe ? Lang("¡Ha llegado el día!", "The day has come!", "Le jour est venu !",
                                      "Der Tag ist gekommen!", "È arrivato il giorno!")
                               : Lang("Día ", "Day ", "Jour ", "Tag ", "Giorno ") + Num(s.dia) + " / " + Num(kSimDias);
  const float sim_y = Lineas(dl, a, D::kTop, {dia, Vida(s.vida, s.vida_max) + "   " + Lang("Fuerza +", "Strength +", "Force +", "Kraft +", "Forza +") +
                               Num(s.fuerza) + "%   " + Lang("Fatiga ", "Fatigue ", "Fatigue ", "Erschöpfung ", "Fatica ") +
                               Num(s.fatiga)});
  Lista(dl, a, sim_y + D::kGap, ops, g_cursor, t);
  std::string b;
  if (!g_aviso.empty()) b = g_aviso + "\n";
  if (jefe) {
    b += Lang("La fatiga hace que recibas más daño (+10% cada punto). ", "Fatigue makes you take more damage (+10% each). ",
              "La fatigue te fait subir plus de dégâts (+10% par point). ",
              "Erschöpfung lässt dich mehr Schaden nehmen (+10% pro Punkt). ",
              "La fatica ti fa subire più danni (+10% per punto). ");
  } else if (g_cursor == 0) {
    b += Lang("Entrenar: +15% de daño, +1 de fatiga y -300 de vida.", "Train: +15% damage, +1 fatigue and -300 health.",
              "S'entraîner : +15% de dégâts, +1 de fatigue et -300 de vie.",
              "Trainieren: +15% Schaden, +1 Erschöpfung und -300 Leben.",
              "Allenarsi: +15% di danni, +1 di fatica e -300 di vita.");
  } else if (g_cursor == 1) {
    b += Lang("Explorar: puedes encontrar cápsulas o vida... o una emboscada.",
              "Explore: you may find capsules or health... or an ambush.",
              "Explorer : tu peux trouver des capsules ou de la vie... ou une embuscade.",
              "Erkunden: Du kannst Kapseln oder Leben finden... oder einen Hinterhalt.",
              "Esplorare: puoi trovare capsule o vita... o un'imboscata.");
  } else {
    b += Lang("Descansar: +1500 de vida y quita la fatiga.", "Rest: +1500 health and removes fatigue.",
              "Se reposer : +1500 de vie et enlève la fatigue.", "Ausruhen: +1500 Leben und keine Erschöpfung mehr.",
              "Riposare: +1500 di vita e toglie la fatica.");
  }
  if (!s.caps.empty()) {
    b += Lang("  Cápsulas: ", "  Capsules: ", "  Capsules : ", "  Kapseln: ", "  Capsule: ") + Num(int(s.caps.size()));
  }
  Bocadillo(dl, a, b);
  D::Help(dl, a, {{"A", Aceptar()}, {"B", L("Guardar y salir", "Save and exit",
                                                                         "Sauver et quitter", "Speichern und raus",
                                                                         "Salva ed esci")}});
}

// Torneo de 4: el cuadro (semifinales y final) con las caras del juego.
float DibujarCuadro(ImDrawList* dl, const S::Area& a, float t, uint16_t p, const Run& r, bool fin, bool campeon) {
  S::Banner(dl, a, M::NombreModo(M::kTorneo4));
  const int sf1 = r.ganados >= 1 || campeon ? r.jugador : (fin ? r.bots[0] : -1);   // ganador de la semifinal 1
  const int champ = fin ? r.extra : -1;
  struct Caja {
    int id;
    float x, y;
    bool gana;
  };
  // en la columna del esquema comun (a la derecha del anfitrion): semifinales arriba y abajo; la final en medio
  constexpr float y1 = D::kTop + 50, y2 = D::kTop + 170, ym = (y1 + y2) * 0.5f;
  constexpr float cl = D::kCx - 230, cr = D::kCx + 230, hw = 115, xl = D::kCx - 85, xr = D::kCx + 85;
  const Caja cajas[] = {{r.jugador, cl, y1, sf1 == r.jugador}, {r.bots[0], cl, y2, sf1 == r.bots[0]},
                        {r.bots[1], cr, y1, r.finalista == r.bots[1]}, {r.bots[2], cr, y2, r.finalista == r.bots[2]}};
  const ImU32 oro = IM_COL32(255, 210, 90, 255), gris = IM_COL32(200, 200, 200, 160);
  // F4 (MODOS-07 resto): los cuatro nombres al mismo tamano (el mas ajustado manda); antes "Great Saiyaman" se encogia solo.
  float tam_nombre = D::kSmall * a.s;
  if (M::ModoPulido())
    for (const Caja& c : cajas) tam_nombre = std::min(tam_nombre, S::MenuTextFitSize(D::kSmall * a.s, M::Nombre(c.id).c_str(), (hw * 2 - 110) * a.s));
  for (const Caja& c : cajas) {
    const bool izq = c.x < D::kCx;
    const ImVec2 p0 = a.At(c.x - hw, c.y - 40), p1 = a.At(c.x + hw, c.y + 40);
    S::Frame(dl, p0, p1, a.s);
    // la cara dentro de la linea del marco (alto 46 de los 80 del marco)
    const float cx = hw - D::kLine - 34;   // (-28 rozaba la linea: 20261016-032857_hub_test_r6_pantallas\b_torneo)
    Cara(dl, a, c.id, izq ? c.x - cx : c.x + cx, c.y, 46);
    S::MenuText(dl, a.At(c.x + (izq ? 30 : -30), c.y), tam_nombre, M::Nombre(c.id).c_str(), c.gana, false,
                (hw * 2 - 110) * a.s);
    const float xe = izq ? c.x + hw : c.x - hw, xm = izq ? xl : xr;
    dl->AddLine(a.At(xe, c.y), a.At(xm, c.y), c.gana ? oro : gris, 4 * a.s);
  }
  dl->AddLine(a.At(xl, y1), a.At(xl, y2), sf1 >= 0 ? oro : gris, 4 * a.s);
  dl->AddLine(a.At(xr, y1), a.At(xr, y2), r.finalista >= 0 ? oro : gris, 4 * a.s);
  dl->AddLine(a.At(xl, ym), a.At(D::kCx - 45, ym), sf1 >= 0 ? oro : gris, 4 * a.s);
  dl->AddLine(a.At(D::kCx + 45, ym), a.At(xr, ym), r.finalista >= 0 ? oro : gris, 4 * a.s);
  S::Frame(dl, a.At(D::kCx - 45, ym - 40), a.At(D::kCx + 45, ym + 40), a.s);
  if (champ >= 0) Cara(dl, a, champ, D::kCx, ym, 44);
  else if (const S::Pic vs = S::Img("vs_torneo"))   // el "VS" del Torneo Mundial del juego (data_usi 2047)
    S::DrawPic(dl, vs, a.At(D::kCx - 27, ym - 11), a.At(D::kCx + 27, ym + 12), ImVec4(0, 4, 236, 103));
  else S::MenuText(dl, a.At(D::kCx, ym), D::kHead * a.s, "VS", true, false);
  (void)t;
  (void)p;
  return y2 + 40;   // borde de abajo del cuadro
}

void DibujarTorneo(ImDrawList* dl, const S::Area& a, float t, uint16_t p) {
  auto it = g_runs.find(M::kTorneo4);
  if (it == g_runs.end()) {
    g_vista = kSelector;
    return;
  }
  Run& r = it->second;
  if (p & kB) {
    g_vista = kSelector;
    return;
  }
  if (p & kA) {
    if (Lanzar(r, true)) g_vista = kCerrada;
    return;
  }
  Lineas(dl, a, DibujarCuadro(dl, a, t, p, r, false, false) + D::kGap, {Lang("Semifinal: ", "Semifinal: ", "Demi-finale : ", "Halbfinale: ", "Semifinale: ") +
                          M::Nombre(r.jugador) + " - " + M::Nombre(r.bots[0])});
  Bocadillo(dl, a, Descripcion(M::kTorneo4));
  D::Help(dl, a, {{"A", L("¡A luchar!", "Fight!", "Au combat !", "Kämpfen!", "Combatti!")},
                                             {"B", Atras()}});
}

// Entre combates de un reto propio: tienda, cartas, cuadro o el aviso del siguiente; A = siguiente combate.
void DibujarGuardadoRogue(ImDrawList* dl, const S::Area& a, uint16_t p, const EsperaGuardadoRogue& espera) {
  S::Banner(dl, a, M::NombreModo(M::kRogue));
  const bool puede_salir = RelojRogue::now() - espera.desde >= std::chrono::seconds(3);
  Lineas(dl, a, D::kTop,
         {L7("Guardado pendiente", "Save pending", "Sauvegarde en attente", "Speichern ausstehend",
             "Salvataggio in sospeso", "Salvamento pendente", "保存待ち"),
          puede_salir ? L7("Puedes reintentar o volver al HUB sin perder tu último punto guardado.",
                           "You can wait to retry or return to the HUB without losing your last saved point.",
                           "Tu peux attendre ou revenir au HUB sans perdre ton dernier point sauvegardé.",
                           "Du kannst warten oder zum HUB zurückkehren, ohne den letzten Stand zu verlieren.",
                           "Puoi attendere o tornare all'HUB senza perdere l'ultimo punto salvato.",
                           "Você pode aguardar ou voltar ao HUB sem perder o último ponto salvo.",
                           "待って再試行するか、前回の保存地点を保ったままHUBへ戻れます。")
                      : L7("Reintentando en unos segundos...", "Retrying in a few seconds...",
                           "Nouvelle tentative dans quelques secondes...", "Neuer Versuch in einigen Sekunden...",
                           "Nuovo tentativo tra qualche secondo...", "Tentando novamente em alguns segundos...",
                           "数秒後に再試行します…")});
  Bocadillo(dl, a, AvisoGuardadoRogue());
  if (!puede_salir) return;
  D::Help(dl, a, {{"B", L("Volver al HUB", "Return to the HUB", "Revenir au HUB",
                          "Zum HUB", "Torna all'HUB")}});
  if (!(p & kB)) return;

  // Reanudar desde el último punto confirmado, sin cerrar la partida en el diario.
  const bool fin = g_rogue_fin.Activa();
  auto it = g_runs.find(M::kRogue);
  dbz3::rogue::Partida guardada;
  if (dbz3::rogue::RecuperarGuardado(&guardada) && it != g_runs.end()) {
    Run& r = it->second;
    r.ganados = guardada.ganados;
    r.vida = guardada.vida;
    r.vida_max = guardada.vida_max;
  }
  g_rogue_fin = {};
  g_rogue_entre = {};
  g_vista = kCerrada;
  g_fin = false;
  g_fin_hecho = true;
  g_aviso.clear();
  M::SalirRogueSinGuardar();
  REXLOG_INFO("dbz3 rpg: Dragon Rogue: salida con guardado pendiente ({})", fin ? "fin" : "entre combates");
}

void DibujarEntre(ImDrawList* dl, const S::Area& a, float t, uint16_t p, const M::Estado& st, Run& r) {
  if (r.modo == M::kRogue && st.fase != M::kCombate) {   // ROG-02: antes de "Siguiente", elegir 1 de 3 (rogue.cpp)
    const auto ahora = RelojRogue::now();
    if (ahora < g_rogue_entre.reintento) return DibujarGuardadoRogue(dl, a, p, g_rogue_entre);
    const bool reintento = g_rogue_entre.Activa();
    const int e = dbz3::rogue::Eleccion(dl, a, reintento ? 0 : p, r.semilla, r.ganados, &r.vida, &r.vida_max);
    if (e == dbz3::rogue::kGuardarPendiente ||
        ((reintento || e == 2 || (p & kB) || (e == 0 && (p & kA))) && !ConfirmarRogue(r))) {
      g_rogue_entre.Fallo(ahora);
      return DibujarGuardadoRogue(dl, a, p, g_rogue_entre);
    }
    g_rogue_entre = {};
    if (reintento) return;
    if (e != 0) {
      if (e == 1 && (p & kB)) M::Abort();
      return;
    }
    if (dbz3::rogue::nuevo::Activo()) {   // su aviso ya se vio
      Lanzar(r, false);
      return;
    }
    if (dbz3::rogue::AvisoJefe(dl, a, r.semilla, r.jugador, r.ganados)) {   // ROG-03: el siguiente es un jefe
      if (p & kA) Lanzar(r, false);
      else if (p & kB) M::Abort();
      else if (p & kY) dbz3::rogue::AbrirMejoras(r.semilla, r.jugador, r.ganados);   // ROG-06: "Y: ver mis mejoras"
      return;
    }
    if (st.fase != M::kCombate && (p & kY)) {   // ROG-06: tambien en la pantalla entre combates
      dbz3::rogue::AbrirMejoras(r.semilla, r.jugador, r.ganados);
      return;
    }
  }
  S::Banner(dl, a, M::NombreModo(r.modo));
  const bool cargando = st.fase == M::kCombate;   // ya pedido: el juego esta entrando en el combate
  if (cargando) p = 0;
  const std::string siguiente = Lang("Siguiente: ", "Next: ", "Suivant : ", "Nächster: ", "Prossimo: ") +
                                M::Nombre(st.rival) + "  (" + dbz3::escenarios::Nombre(st.escenario) + ")";
  const std::string paso = std::string(Palabra(r.modo)) + " " + Num(std::min(r.ganados + 1, st.total)) + " / " + Num(st.total);
  std::string b = g_aviso;
  auto mas = [&b](const std::string& s) { b += (b.empty() ? "" : "\n") + s; };
  if (r.modo == M::kTienda) {
    // tienda: arriba/abajo, A compra; la ultima fila sigue
    std::vector<std::string> filas;
    std::vector<int> precios;
    std::vector<bool> off;
    for (int k = 0; k < 3; ++k) {
      const Articulo& ar = kArticulos[k];
      filas.push_back(Corto(L(ar.es, ar.en, ar.fr, ar.de, ar.it)));
      precios.push_back(ar.precio);
      const bool comprado = k > 0 && r.eventos.find(char('0' + k)) != std::string::npos;
      off.push_back(r.zeni < ar.precio || comprado || (k == 0 && r.vida >= r.vida_max));
    }
    filas.push_back(L("Siguiente combate", "Next fight", "Combat suivant", "Nächster Kampf", "Prossimo incontro"));
    off.push_back(false);
    const int n = int(filas.size());
    g_cursor = std::clamp(g_cursor, 0, n - 1);
    if (p & kUp) g_cursor = (g_cursor + n - 1) % n;
    if (p & kDown) g_cursor = (g_cursor + 1) % n;
    if ((p & kA) && g_cursor < 3) {
      const Articulo& ar = kArticulos[g_cursor];
      if (off[size_t(g_cursor)]) {
        g_aviso = Lang("No puedes comprarlo ahora.", "You can't buy that now.", "Tu ne peux pas l'acheter maintenant.",
                       "Das kannst du jetzt nicht kaufen.", "Non puoi comprarlo ora.");
      } else {   // una compra, un recibo: precio fuera, efecto dentro y se guarda ya
        r.zeni -= ar.precio;
        if (g_cursor == 0) r.vida = std::min(r.vida_max, r.vida + 1000);
        else r.eventos += char('0' + g_cursor);
        Guardar();
        g_aviso = Lang("Comprado: ", "Bought: ", "Acheté : ", "Gekauft: ", "Comprato: ") + L(ar.es, ar.en, ar.fr, ar.de, ar.it);
        REXLOG_INFO("dbz3 rpg: tienda: compra {} por {} (quedan {} Zenie, vida {}/{})", g_cursor, ar.precio, r.zeni,
                    r.vida, r.vida_max);
      }
      p = 0;
    }
    ListaTienda(dl, a, Lineas(dl, a, D::kTop, {paso + "   " + Vida(r.vida, r.vida_max)}) + D::kGap, filas, precios,
                g_cursor, t, off);
    CajaZenie(dl, a, r.zeni);
    if (g_cursor < 3 && g_aviso.empty()) {
      const Articulo& ar = kArticulos[g_cursor];
      mas(std::string(L(ar.es, ar.en, ar.fr, ar.de, ar.it)) + "  (" + Num(ar.precio) + " Zenie)");
    }
    mas(siguiente);
    if (g_cursor == 3 && (p & kA)) p = kA;   // sigue
    else p &= ~kA;
  } else if (r.modo == M::kAbyss) {
    const std::vector<int> oferta = Oferta(r, r.ganados);
    const bool elegida = int(r.eventos.size()) >= r.ganados || oferta.empty();
    if (!elegida) {   // elegir una carta (una vez por piso; queda guardada)
      const int n = int(oferta.size());
      g_cursor = std::clamp(g_cursor, 0, n - 1);
      if (p & kUp) g_cursor = (g_cursor + n - 1) % n;
      if (p & kDown) g_cursor = (g_cursor + 1) % n;
      if (p & kA) {
        const int c = oferta[size_t(g_cursor)];
        r.eventos += char('0' + c);
        if (c == 2) {
          r.vida_max = std::min(7000, r.vida_max + 1000);
          r.vida = std::min(r.vida_max, r.vida + 1000);
        }
        Guardar();
        g_aviso = Lang("Carta: ", "Card: ", "Carte : ", "Karte: ", "Carta: ") +
                  L(kCartas[c].es, kCartas[c].en, kCartas[c].fr, kCartas[c].de, kCartas[c].it);
        REXLOG_INFO("dbz3 rpg: abyss: piso {}: carta {} (cartas {})", r.ganados, c, r.eventos);
        g_cursor = 0;
        p = 0;
      } else {
        p &= ~kA;
      }
      std::vector<std::string> filas;
      for (const int c : oferta) filas.push_back(Corto(L(kCartas[c].es, kCartas[c].en, kCartas[c].fr, kCartas[c].de, kCartas[c].it)));
      Lista(dl, a, Lineas(dl, a, D::kTop, {paso + "   " + Vida(r.vida, r.vida_max)}) + D::kGap, filas, g_cursor, t);
      if (!oferta.empty()) {
        const Carta& ca = kCartas[oferta[size_t(g_cursor)]];
        mas(L(ca.es, ca.en, ca.fr, ca.de, ca.it));
      }
      mas(Lang("Elige una carta: dura hasta el final de esta partida.", "Pick a card: it lasts until the end of this run.",
               "Choisis une carte : elle dure jusqu'à la fin de cette partie.",
               "Wähle eine Karte: Sie gilt bis zum Ende dieses Laufs.",
               "Scegli una carta: dura fino alla fine di questa partita."));
    } else {
      const Abyss ab = AbyssDe(r);
      std::vector<std::string> l = {paso, Vida(r.vida, r.vida_max), siguiente};
      std::string cartas;
      for (int k = 0; k < kNumCartas; ++k) {
        if (ab.stacks[k]) {
          cartas += std::string(cartas.empty() ? "" : ", ") + L(kCartas[k].es, kCartas[k].en, kCartas[k].fr, kCartas[k].de,
                                                                kCartas[k].it) + (ab.stacks[k] > 1 ? " x2" : "");
        }
      }
      Lineas(dl, a, D::kTop, l);
      if (!cartas.empty()) mas(cartas);
    }
  } else if (r.modo == M::kTorneo4) {
    Lineas(dl, a, DibujarCuadro(dl, a, t, p, r, false, false) + D::kGap, {Lang("Final: ", "Final: ", "Finale : ", "Finale: ", "Finale: ") + M::Nombre(r.jugador) + " - " +
                        M::Nombre(r.finalista)});
    mas(M::Nombre(r.finalista) + Lang(" ha ganado la otra semifinal.", " won the other semifinal.",
                                      " a gagné l'autre demi-finale.", " hat das andere Halbfinale gewonnen.",
                                      " ha vinto l'altra semifinale."));
  } else {   // Heroe, Torres, Jefes, Simulacion: el siguiente combate
    std::vector<std::string> l = {paso, siguiente, Vida(r.vida, r.vida_max)};
    if (r.modo == M::kTorres) {
      const Torre& tr = kTorres[std::clamp(r.extra, 0, kNumTorres - 1)];
      l[0] = std::string(Tr(tr.es, tr.en)) + "  -  " + paso;
      std::string mod = L(tr.mod_es, tr.mod_en, tr.mod_fr, tr.mod_de, tr.mod_it);
      if (tr.tiempo > 0)
        mod += std::string("  -  ") + L7("Tiempo límite: ", "Time limit: ", "Temps limite : ", "Zeitlimit: ",
                                          "Tempo limite: ", "Tempo limite: ", "制限時間：") + Num(tr.tiempo) + " s";
      l.push_back(mod);
    } else if (r.modo == M::kJefes) {
      const Jefe& j = kJefes[std::clamp(r.ganados, 0, 2)];
      l.push_back(j.objetivo ? Lang("Objetivo: aguanta ", "Goal: survive ", "Objectif : tiens ", "Ziel: überlebe ",
                                    "Obiettivo: resisti ") + Num(j.objetivo) + " s"
                             : Lang("Armadura ", "Armor ", "Armure ", "Panzerung ", "Armatura ") + Num(j.armadura) + "%" +
                                   (j.gigante > 0
                                        ? (M::ModoPulido()   // MODOS-07: decir que "Gigante" = el rival se hace enorme
                                               ? Lang("  -  ¡Gigante! (el rival se hace enorme)", "  -  Giant! (the rival turns huge)",
                                                      "  -  Géant ! (le rival devient énorme)", "  -  Riesig! (der Gegner wird riesig)",
                                                      "  -  Gigante! (il rivale diventa enorme)")
                                               : Lang("  -  ¡Gigante!", "  -  Giant!", "  -  Géant !", "  -  Riesig!",
                                                      "  -  Gigante!"))
                                        : std::string()));
    }
    if (r.modo == M::kHeroe) {
      H::ElegirEstilo(r.jugador);   // el carrusel parte del estilo de la partida
      if (!cargando && (p & (kLb | kRb))) {   // otro estilo (moveset) para el combate siguiente
        const int vida_max_antes = r.vida_max;
        H::Mover(3, (p & kRb) ? +1 : -1);
        r.jugador = H::EstiloId();
        r.vida_max = H::Vida(r.jugador);
        // la vida de la partida pasa de un combate al otro: se conserva la misma fraccion (con el maximo del estilo
        // nuevo; antes un heroe sano quedaba a 3000/3500 al cambiar a un maestro con vida extra)
        r.vida = std::clamp(int(int64_t(r.vida) * r.vida_max / std::max(vida_max_antes, 1)), 1, r.vida_max);
        M::SetJugador(H::Luchador(r.jugador));
        RivalHeroe(r, r.ganados);
        Guardar();
        REXLOG_INFO("dbz3 rpg: heroe: estilo {} para el combate {}", r.jugador, r.ganados + 1);
        p &= uint16_t(~(kLb | kRb));
      }
      if (!cargando && (p & (kX | kY))) {   // frente 10: otro moveset donante (X/Y) para el combate siguiente
        H::Mover(4, (p & kY) ? +1 : -1);
        Guardar();
        REXLOG_INFO("dbz3 rpg: heroe: moveset {} para el combate {}", H::MovesetId(), r.ganados + 1);
        p &= uint16_t(~(kX | kY));
      }
      l.push_back(H::LineaNivel(r.heroe_pendientes) + "  -  " + H::Fila(4));
    }
    const float y_lineas = Lineas(dl, a, D::kTop, l);
    if (r.modo == M::kHeroe) {
      CarruselEstilos(dl, a, y_lineas + D::kGap, y_lineas + D::kGap + 140, t, !cargando);
      int rival = 0, vida_rival = 0, esc = 0;
      H::Mision(r.tecnicas, r.ganados, r.jugador, H::CuerpoDe(r.extra, r.jugador), &rival, &vida_rival, &esc);
      mas(H::DetalleEstilo(r.jugador));
      mas(H::MisionTexto(r.tecnicas, r.ganados, rival));
    }
  }
  if (cargando) {
    mas(Lang("¡Prepárate!", "Get ready!", "Prépare-toi !", "Mach dich bereit!", "Preparati!"));
  } else {
    if (b.empty()) {
      mas(Lang("¡Prepárate para el siguiente combate! Si sales ahora, la próxima vez sigues aquí.",
               "Get ready for the next fight! If you leave now, next time you continue here.",
               "Prépare-toi pour le prochain combat ! Si tu pars maintenant, tu reprendras ici.",
               "Mach dich bereit für den nächsten Kampf! Wenn du jetzt gehst, machst du nächstes Mal hier weiter.",
               "Preparati per il prossimo incontro! Se esci ora, la prossima volta riprendi da qui."));
    }
    if (p & kA) {
      g_aviso.clear();
      g_cursor = 0;
      Lanzar(r, false);
    } else if (p & kB) {   // deja el reto (la partida queda guardada: se sigue la proxima vez)
      g_aviso.clear();
      M::Abort();
    }
  }
  // MODOS-03: pantalla de derrota de los retos con revancha (Torres, Jefes y Misión 100). A reintenta el mismo
  // combate (ya pedido arriba con Lanzar) y B lo deja guardado, como en la pantalla de entre combates.
  // El Heroe la tiene siempre: al caer se repite el mismo combate y B vuelve a su ficha.
  if (!cargando && st.resultado == M::kDerrota &&
      (r.modo == M::kHeroe || (M::RevanchaPropios() && (r.modo == M::kTorres || r.modo == M::kJefes || r.modo == M::kMision)))) {
    Bocadillo(dl, a, L("Has caído. Pulsa A para reintentar este combate o B para dejarlo.",
                          "You have fallen. Press A to retry this fight or B to leave it.",
                          "Tu es tombé. Appuie sur A pour réessayer ce combat ou sur B pour l'abandonner.",
                          "Du bist gefallen. A wiederholt diesen Kampf, B lässt ihn bleiben.",
                          "Sei caduto. Premi A per riprovare questo combattimento o B per lasciarlo."));
    D::Help(dl, a, {{"A", L("Reintentar", "Retry", "Réessayer", "Wiederholen", "Riprova")},
                    {"B", L("Dejarlo", "Leave it", "L'abandonner", "Lassen", "Lasciarlo")}});
    return;
  }
  Bocadillo(dl, a, b);
  if (!cargando) {
    std::vector<std::pair<const char*, const char*>> ayuda = {
        {"A", r.modo == M::kTienda && g_cursor < 3 ? L("Comprar", "Buy", "Acheter", "Kaufen", "Compra")
              : r.modo == M::kHeroe                ? L("¡A luchar!", "Fight!", "Au combat !", "Kämpfen!", "Combatti!")
                                                   : L("Siguiente", "Next", "Suivant", "Weiter", "Avanti")},
        {"B", L("Guardar y salir", "Save and exit", "Sauver et quitter", "Speichern und raus", "Salva ed esci")}};
    if (r.modo == M::kRogue) ayuda.push_back({"Y", L("Ver mis mejoras", "See my upgrades", "Voir mes améliorations", "Meine Verbesserungen", "Vedi potenziamenti")});   // ROG-06
    if (r.modo == M::kHeroe) {   // LB/RB cambian el estilo del carrusel; X/Y, el moveset donante (frente 10)
      ayuda.push_back({"LB", T::T("Estilo -", "Style -")});
      ayuda.push_back({"RB", T::T("Estilo +", "Style +")});
      ayuda.push_back({"X", T::T("Golpes -", "Moveset -")});
      ayuda.push_back({"Y", T::T("Golpes +", "Moveset +")});
    }
    D::Help(dl, a, ayuda);
  }
}

// HEROE-V04: aspecto nuevo del HUD y del resultado del Heroe (solo con el ajuste dbz3_heroe_ui_nueva)
namespace v2 = dbz3::heroe_ui::v2;
#include "heroe_v2_hud.inl"
#include "heroe_v2_resultado.inl"

void PartirLineas(const std::vector<std::string>& textos, std::vector<std::string>& l) {   // por palabras: el marco reduce la letra si no caben
  for (const std::string& x : textos) {
    std::string fila;
    size_t i = 0;
    while (i < x.size()) {
      size_t j = x.find(' ', i);
      if (j == std::string::npos) j = x.size();
      const std::string w = x.substr(i, j - i);
      if (!fila.empty() && fila.size() + 1 + w.size() > 52) {
        l.push_back(fila);
        fila.clear();
      }
      fila += (fila.empty() ? "" : " ") + w;
      i = j + 1;
    }
    if (!fila.empty()) l.push_back(fila);
  }
}
void DibujarFin(ImDrawList* dl, const S::Area& a, float t, uint16_t p) {
  const M::Estado& st = g_fin_st;
  const Run& r = g_fin_run;
  // studies 8 H6: cierre de la saga completada (y el epilogo tras la ultima) antes de los resultados
  if (st.tipo == M::kHeroe && g_fin_pagina == 0 && !g_fin_cierre.empty()) {
    if (!g_fin_cierre_dicho) {
      g_fin_cierre_dicho = true;
      REXLOG_INFO("dbz3 rpg: heroe: cierre de la saga {} en pantalla ({} lineas{}{})", g_fin_saga, g_fin_cierre.size(),
                  g_fin_epilogo ? ", con el epilogo de la ultima saga" : "", g_fin_pierde ? ", derrota del guion" : "");
    }
    if (p & (kA | kB)) {
      g_fin_pagina = 1;
      return;
    }
    if (!v2::Activa()) S::BannerBeta(dl, a, H::NombreSaga(g_fin_saga));
    std::vector<std::string> l = {g_fin_epilogo ? T::T("Fin de la historia", "The end of the story")
                                                : T::T("Fin de la saga", "End of the saga")};
    if (g_fin_pierde)
      l.push_back(T::T("Omega era demasiado fuerte... pero la historia sigue.", "Omega was too strong... but the story goes on."));
    PartirLineas(g_fin_cierre, l);
    const std::string pie = H::AvisoSiguienteSaga();
    if (v2::Activa()) return CierreV2(dl, a, H::NombreSaga(g_fin_saga), l, pie);   // POST 12/11: diseño del Resultado
    Lineas(dl, a, D::kTop, l);
    S::Frame(dl, a.At(D::kCornerX0 + 120, D::kCornerY0), a.At(D::kX1, D::kTop - 24), a.s);   // el heroe, en su marco
    Cara(dl, a, r.extra >= 1000 ? CaraHeroe() : H::CuerpoDe(r.extra, r.jugador), D::kCornerX0 + 200, (D::kCornerY0 + D::kTop - 24) * 0.5f, 62);
    S::MenuText(dl, a.At((D::kCornerX0 + 280 + D::kX1) * 0.5f, (D::kCornerY0 + D::kTop - 24) * 0.5f), D::kRow * a.s,
                (std::string(T::T("Nivel ", "Level ")) + Num(H::Nivel())).c_str(), true, false);
    Bocadillo(dl, a, H::AvisoSiguienteSaga());
    D::Help(dl, a, {{"A", Aceptar()}});
    return;
  }
  if (st.tipo == M::kRogue && st.resultado != M::kGuardado && st.resultado != M::kAbandono) {   // ROG-06: pantalla 05
    namespace RG = dbz3::rogue;
    const RG::Accion e = RG::Resultado(dl, a, t, p);
    if (e == RG::Accion::kDibujada) return;
    if (e != RG::Accion::kNada) {   // A/B cierra; X otra partida con el mismo luchador; Y Entrenamiento de Kami
      g_fin = false;
      g_fin_hecho = true;
      g_aviso.clear();
      M::CerrarFin();
      if (e == RG::Accion::kOtraVez || e == RG::Accion::kKami) {
        g_entrada = 5;
        g_sel = 0;
        g_jugador = r.jugador;
        g_traje = r.traje;
        g_vista = kSelector;
        if (e == RG::Accion::kKami) RG::AbrirKami();
        else Empezar(M::kRogue);
      } else {
        VolverACaminos(r.jugador, r.traje);
      }
      return;
    }
  }
  if (p & (kA | kB)) {
    g_fin = false;
    g_fin_hecho = true;
    g_aviso.clear();
    M::CerrarFin();   // el HUB vuelve
    if (st.tipo == M::kHeroe) g_vista = kHeroeP;   // a su ficha, no a la lista de modos
    if (st.tipo == M::kRogue) VolverACaminos(r.jugador, r.traje);
    if (st.tipo == M::kMision) {   // Mision 100: de vuelta a su pagina, en la siguiente mision si la supero
      const int sig = std::min(r.extra + (st.resultado == M::kVictoria ? 1 : 0), kNumMisiones - 1);
      g_pagina = sig / 5;
      g_cursor = sig % 5;
      if (!PaginaAbierta(g_pagina)) g_pagina = r.extra / 5, g_cursor = r.extra % 5;
      g_vista = kMisionP;
    }
    return;
  }
  const bool nueva = st.tipo == M::kHeroe && v2::Activa();   // HEROE-V04: panel nuevo (ResultadoV2, al final)
  if (!nueva) S::Banner(dl, a, M::NombreModo(st.tipo));
  std::string titulo;
  if (st.resultado == M::kVictoria) {
    titulo = st.tipo == M::kTorneo4 ? Lang("¡Campeón del torneo!", "Tournament champion!", "Champion du tournoi !",
                                          "Turniersieger!", "Campione del torneo!")
                                    : Lang("¡Reto superado!", "Challenge cleared!", "Défi réussi !",
                                           "Herausforderung geschafft!", "Sfida superata!");
  } else if (st.resultado == M::kGuardado || st.resultado == M::kAbandono) {
    titulo = Lang("Partida guardada", "Run saved", "Partie sauvegardée", "Lauf gespeichert", "Partita salvata");
  } else {
    titulo = Lang("Derrota", "Defeat", "Défaite", "Niederlage", "Sconfitta");
  }
  std::vector<std::string> l = {titulo, M::Nombre(r.jugador) + ": " + Num(st.ganados) + " / " + Num(st.total)};
  if (st.tipo == M::kTorres) {
    const Torre& tr = kTorres[std::clamp(r.extra, 0, kNumTorres - 1)];
    if (st.resultado == M::kVictoria)
      l[0] = std::string(Tr(tr.es, tr.en)) + ": " +
             L7("¡superada!", "cleared!", "réussie !", "geschafft!", "superata!", "concluída!", "制覇！");
    l[1] = std::string(Tr(tr.es, tr.en)) + "  -  " + Palabra(st.tipo) + " " + Num(st.ganados) + " / " +
           Num(st.total) + "  (" + M::Nombre(r.jugador) + ")";
  }
  if (st.tipo == M::kRogue && st.resultado != M::kGuardado && st.resultado != M::kAbandono) {   // ROG-01
    titulo = Lang("Fin del camino", "End of the path", "Fin du chemin", "Ende des Weges", "Fine del cammino");
    l = {titulo, M::Nombre(r.jugador) + ": " + Lang("pisos superados ", "floors cleared ", "étages franchis ",
                                                    "geschaffte Etagen ", "piani superati ") + Num(st.ganados),
         Lang("Récord: ", "Record: ", "Record : ", "Rekord: ", "Record: ") + Num(dbz3::rogue::Record(r.jugador)),
         Lang("Premio: ", "Prize: ", "Prix : ", "Preis: ", "Premio: ") + Num(r.zeni) + " Zenie"};
  }
  if (st.tipo == M::kTienda) {
    l.push_back(Lang("Zenie sin gastar: ", "Unspent Zenie: ", "Zenie non dépensés : ", "Nicht ausgegebene Zenie: ",
                     "Zenie non spesi: ") + Num(r.zeni));
  }
  if (st.tipo == M::kHeroe) {   // el heroe: su cuerpo y su nivel (heroe.cpp, FinRun)
    l[1] = Lang("Héroe ", "Hero ", "Héros ", "Held ", "Eroe ") + H::NombreCuerpo() + ": " +   // R23 CAC: el cuerpo de la ficha (UT/XV2 con su nombre)
           Num(st.ganados) + " / " + Num(st.total);
    const int sube = st.resultado == M::kVictoria || st.resultado == M::kDerrota ? H::Nivel() - H::NivelAntes() : 0;
    if (st.resultado == M::kVictoria || st.resultado == M::kDerrota) l.push_back(H::LineaNivel(0));   // nivel y XP
    if (sube > 0) {   // lo que da cada nivel (heroe.cpp: Vida, Reglas)
      l.push_back(Lang("¡Sube de nivel! ", "Level up! ", "Niveau supérieur ! ", "Stufenaufstieg! ", "Livello su! ") +
                  Num(H::NivelAntes()) + " > " + Num(H::Nivel()) + "  (+" + Num(100 * sube) +
                  Lang(" vida, +", " health, +", " vie, +", " Leben, +", " vita, +") + Num(2 * sube) +
                  Lang("% daño)", "% damage)", "% dégâts)", "% Schaden)", "% danni)"));
    }
  }
  if (st.tipo == M::kMision) {
    l[1] = Lang("Misión ", "Mission ", "Mission ", "Mission ", "Missione ") + Num(r.extra + 1) + ": " + TituloMision(r.extra);
    if (st.resultado == M::kVictoria) {
      l.push_back(Lang("Rango ", "Rank ", "Rang ", "Rang ", "Grado ") + std::string(1, g_m100_ultimo) + "   " +
                  Lang("Mejor ", "Best ", "Meilleur ", "Bester ", "Migliore ") +
                  std::string(1, g_m100[size_t(std::clamp(r.extra, 0, kNumMisiones - 1))]));
    }
  }
  // studies 8 H6: la derrota "del guion" (nota pierde) completa la saga, pero modos.cpp no paga premio por ella
  const bool sin_premio = st.tipo == M::kHeroe && g_fin_pierde;
  if (st.resultado == M::kVictoria && PremioDe(st.tipo, r.extra) > 0 && !sin_premio) {
    l.push_back(Lang("Premio: ", "Prize: ", "Prix : ", "Preis: ", "Premio: ") + Num(PremioDe(st.tipo, r.extra)) + " Zenie");
  }
  if (M::PremioUnico() && st.tipo == M::kMision && st.resultado == M::kVictoria && !l.empty()) {   // MODOS-04
    l.back() = Lang("Premio: ", "Prize: ", "Prix : ", "Preis: ", "Premio: ") + Num(g_premio_m100) + " Zenie";
  }
  if (nueva) {
  } else if (st.tipo == M::kTorneo4) {
    Lineas(dl, a, DibujarCuadro(dl, a, t, p, r, true, st.resultado == M::kVictoria) + D::kGap, l);
  } else {
    Lineas(dl, a, D::kTop, l);
  }
  std::string b;
  if (sin_premio) {
    b = T::T("La derrota estaba escrita: la historia sigue.", "The defeat was written: the story goes on.");
  } else if (st.resultado == M::kVictoria && PremioDe(st.tipo, r.extra) == 0 && st.tipo != M::kRogue) {
    b = Lang("¡Increíble! Los Zenie que no gastaste quedan como tu récord.",
             "Amazing! The Zenie you didn't spend stay as your record.",
             "Incroyable ! Les Zenie non dépensés restent comme ton record.",
             "Unglaublich! Die nicht ausgegebenen Zenie bleiben als dein Rekord.",
             "Incredibile! Gli Zenie non spesi restano come tuo record.");
  } else if (st.resultado == M::kVictoria) {
    b = Lang("¡Increíble! El premio va a tu monedero del HUB.", "Amazing! The prize goes to your HUB wallet.",
             "Incroyable ! Le prix va dans ton porte-monnaie du HUB.", "Unglaublich! Der Preis kommt in deine HUB-Geldbörse.",
             "Incredibile! Il premio va nel tuo portafoglio del HUB.");
  } else if (st.resultado == M::kGuardado || st.resultado == M::kAbandono) {
    b = Lang("La próxima vez seguirás desde aquí.", "Next time you will continue from here.",
             "La prochaine fois, tu reprendras d'ici.", "Nächstes Mal machst du hier weiter.",
             "La prossima volta riprenderai da qui.");
  } else {
    b = Lang("Esta partida ha terminado. ¡Vuelve a intentarlo!", "This run is over. Try again!",
             "Cette partie est terminée. Réessaie !", "Dieser Lauf ist vorbei. Versuch es noch einmal!",
             "Questa partita è finita. Riprova!");
  }
  if (st.tipo == M::kHeroe && st.resultado == M::kVictoria) {   // la saga siguiente (heroe.cpp FinRun ya la avanzo)
    b += "\n" + H::AvisoSiguienteSaga();
  }
  b += "\n" + Lang("Monedero: ", "Wallet: ", "Porte-monnaie : ", "Geldbörse: ", "Portafoglio: ") + Num(g_zeni) + " Zenie";
  if (nueva) return ResultadoV2(dl, a, st, r, titulo, l, b);
  Bocadillo(dl, a, b);
  D::Help(dl, a, {{"A", Aceptar()}});
}

}  // namespace

// tagteam_slots.cpp: la Mision 100 (o el combate de maestro del Modo Heroe) lleva equipos: no se borran al empezar
// su combate ni al reintentarlo. En los demas combates del heroe no hay equipo.
bool EquiposMision() {
  const M::Estado st = M::Get();
  if (g_equipos_heroe.load()) return st.propio && st.tipo == M::kHeroe && st.fase == M::kCombate;
  if (!g_equipos.load()) return false;
  return st.propio && st.tipo == M::kMision && st.fase == M::kCombate;
}

// Premio de un reto (modos.cpp, con su candado puesto): se suma en el siguiente Sincronizar.
void Premio(int zeni) { g_premio += std::max(zeni, 0); }

bool Activa() {
  std::lock_guard<std::mutex> lk(g_mu);
  Sincronizar();
  if (g_vista != kCerrada || g_fin || g_rogue_fin.Activa()) return true;
  const M::Estado st = M::Get();
  return st.propio && (st.fase == M::kEntre || st.fase == M::kCombate) && g_runs.count(st.tipo);
}

// De la lamina de la saga al mapa de DU: el juego pasa solo por su titulo, su menu y su rueda (~9 s). Negro con aviso de
// carga desde el primer fotograma; campaigns.cpp quita su tapa (DuCover) en la primera escena.
bool EsperandoMapa() { return g_a_mapa_ms.load() != 0; }
static void Cargando(ImDrawList* dl, const ImGuiIO& io, float ve = 1) {
  const int n = dl->VtxBuffer.Size;
  const S::Area q = v2::Lienzo(S::GameArea(io));
  const float y = 800 - 8 * std::fabs(std::sin(float(ImGui::GetTime()) * 4));
  if (const S::Pic bola = S::Img(v2::kPiezaEstrella)) S::DrawPic(dl, bola, q.At(1300, y - 26), q.At(1352, y + 26));
  v2::Texto(dl, q, 1370, 800, v2::kLetraFila, Lang("Cargando...", "Loading...", "Chargement...", "Laden...", "Caricamento..."), 0, 0);
  if (ve < 1)
    for (int i = n; i < dl->VtxBuffer.Size; ++i) {
      ImU32& c = dl->VtxBuffer[i].col;
      c = (c & ~IM_COL32_A_MASK) | (ImU32(float(c >> IM_COL32_A_SHIFT) * ve) << IM_COL32_A_SHIFT);
    }
}
// What-If: el mismo aviso mientras el juego carga en negro. Lo que dura menos de 0,3 s no llega a sacarlo.
static void EsperaWhatIf(ImDrawList* dl, const ImGuiIO& io) {
  static float ve = 0, lleva = 0;
  const bool si = dbz3::campaigns::WhatIfCargando();
  lleva = si ? lleva + io.DeltaTime : 0;
  ve = std::clamp(ve + (si ? (lleva > .3f ? io.DeltaTime / .25f : 0) : -io.DeltaTime / .12f), 0.f, 1.f);
  if (ve > 0) Cargando(dl, io, ve);
}
void EsperaMapa(ImDrawList* dl, const ImGuiIO& io) {
  static bool tapado = false;
  const long long t0 = g_a_mapa_ms.load();
  if (!t0) return EsperaWhatIf(dl, io);
  const bool tapa = dbz3::campaigns::DuCover();
  tapado |= tapa;
  if ((tapado && !tapa) || Ms() - t0 > (tapado ? 40000 : 8000)) {   // topes: nunca un negro sin salida
    REXLOG_INFO("dbz3 rpg: heroe: entrada al mapa en {} ms", Ms() - t0);
    g_a_mapa_ms = 0;
    tapado = false;
    return;
  }
  dl->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32_BLACK);
  Cargando(dl, io);
}

bool EnHabitacionMapa() {
  std::lock_guard<std::mutex> lk(g_mu);
  return g_hab_mapa && g_vista != kCerrada;
}
bool HabitacionSobreMapa() { return g_hab_mapa; }
void AbrirHabitacionMapa(bool tecnicas) {   // SELECT en el mapa de DU del Heroe (campaigns.cpp, dbz3_heroe_habitacion)
  std::lock_guard<std::mutex> lk(g_mu);
  if (g_vista != kCerrada || g_fin) return;
  g_hab_mapa = g_hab = true;
  dbz3::heroe_ui::AbrirHabitacion();
  if (tecnicas) dbz3::heroe_ui::AbrirTecnicas();   // B vuelve a la Habitacion y de ahi al mapa
  g_vista = tecnicas ? kHeroeMoveset : kHeroeHabitacion;
  REXLOG_INFO("dbz3 rpg: Habitacion abierta desde el mapa de Dragon Universe");
}

bool Busy() {
  std::lock_guard<std::mutex> lk(g_mu);
  return g_vista != kCerrada || g_fin;
}

// Fondo de las pantallas del Modo Heroe (selector en su fila, su pantalla o su reto en curso).
bool Mision100() {
  std::lock_guard<std::mutex> lk(g_mu);
  return g_vista == kMisionP;
}

bool FiguraEnFin() { return g_fin && g_fin_figura; }   // CAC_XP_POSES: el resultado del Heroe ya pinta al heroe creado (sin anfitrion de arte fijo)

bool Heroe() {
  std::lock_guard<std::mutex> lk(g_mu);
  const std::vector<int>& r = Retos(g_entrada);
  if (g_vista == kHeroeP || g_vista == kHeroeCrear || g_vista == kHeroeMaestro || g_vista == kHeroeMoveset || g_vista == kHeroeMapa || g_vista == kHeroeLista || g_vista == kHeroeHabitacion || g_vista == kHeroeEvolucion || g_vista == kHeroeColeccion || g_vista == kHeroeIntro || (g_vista == kSelector && g_sel >= 0 && g_sel < int(r.size()) && r[size_t(g_sel)] == M::kHeroe))
    return true;
  const M::Estado st = M::Get();
  return st.propio && st.tipo == M::kHeroe && (st.fase == M::kEntre || st.fase == M::kCombate || g_fin);
}

// PRUEBAS (DBZ3_TEST_MODO=mision100,jugador,n, modos.cpp): empieza la mision n (1-100) sin pasar por sus paginas.
bool ProbarReto(int modo, int jugador) {
  std::lock_guard<std::mutex> lk(g_mu);
  Cargar();
  g_jugador = jugador;
  g_traje = 0;
  g_cursor2 = 0;
  g_vista = kSelector;
  Empezar(modo);
  return g_vista == kCerrada;
}

bool ProbarMision(int n, int jugador) {
  std::lock_guard<std::mutex> lk(g_mu);
  Cargar();
  g_fin = false;   // MODOS-08: encadenadas, la pantalla final de la anterior se da por cerrada (como pulsar A)
  g_fin_hecho = true;
  g_jugador = jugador;
  g_traje = 0;
  g_m100_sel = std::clamp(n - 1, 0, kNumMisiones - 1);
  g_vista = kMisionP;
  Empezar(M::kMision);
  return g_vista == kCerrada;
}

void AbrirSelector(int entrada) {
  std::lock_guard<std::mutex> lk(g_mu);
  Cargar();
  g_entrada = entrada;
  g_sel = g_cursor = g_cursor2 = 0;
  g_aviso.clear();
  M::UltimoDuelo(&g_jugador, &g_traje);
  int elo = 0, tramo = 0;
  const char* nombre = nullptr;
  g_rango = M::PerfilJugador(&elo, &tramo, &nombre)
                ? Lang("Rango: ", "Rank: ", "Rang : ", "Rang: ", "Grado: ") + nombre + " (" + Num(elo) + ")"
                : std::string();
  g_vista = kSelector;
  if (entrada == 3) {   // Mision 100: sus paginas, en la primera mision sin superar de una pagina abierta
    const size_t n = std::min(g_m100.find('-'), size_t(kNumMisiones - 1));
    g_pagina = int(n) / 5;
    g_cursor = int(n) % 5;
    while (g_pagina > 0 && !PaginaAbierta(g_pagina)) --g_pagina, g_cursor = 0;
    g_vista = kMisionP;
  }
  REXLOG_INFO("dbz3 rpg: selector de {} (luchador {})", entrada == 3 ? "mision 100" : M::NombreModo(entrada), g_jugador);
}

// Modo Heroe como entrada propia del HUB (RegisterEntry "heroe" en modos.cpp): abre su pantalla de creacion sin pasar
// por el selector del Kumite. B vuelve al HUB (g_entrada = 4); la partida y su receta son las mismas de siempre.
void AbrirHeroe() {
  std::lock_guard<std::mutex> lk(g_mu);
  Cargar();
  g_entrada = 4;
  g_cursor = 0;
  g_aviso.clear();
  M::UltimoDuelo(&g_jugador, &g_traje);
  g_vista = kHeroeP;
  REXLOG_INFO("dbz3 rpg: Modo Heroe, entrada propia del HUB (cuerpo {}, estilo {}, nivel {})", H::Cuerpo(),
              H::EstiloId(), H::Nivel());
  // PRUEBAS (studies 8): DBZ3_TEST_HEROE_PANTALLA=crear|editar|maestros abre esa pantalla sin navegar la lista (el
  // arnes pierde a veces la primera pulsacion y el cursor cae en otra fila).
  if (const char* e = std::getenv("DBZ3_TEST_HEROE_PANTALLA")) {
    const std::string v = e;
    if (v == "crear" || v == "editar") {
      dbz3::heroe_ui::AbrirCrear(v == "editar");
      g_vista = kHeroeCrear;
    } else if (v == "pruebatelo" || v == "foto") {   // CAC-12
      dbz3::heroe_ui::AbrirCrear(false);
      if (v == "foto") dbz3::heroe_ui::AbrirModoFoto();
      else dbz3::heroe_ui::AbrirPruebatelo();
      g_vista = kHeroeCrear;
    } else if (v == "maestros") {
      dbz3::heroe_ui::AbrirMaestros();
      g_vista = kHeroeMaestro;
    } else if (v == "mapa") {
      dbz3::heroe_ui::AbrirMapa();
      g_vista = kHeroeMapa;
    } else if (v == "movesets") {
      dbz3::heroe_ui::AbrirMovesets();
      g_vista = kHeroeMoveset;
    } else if (v == "fichas") {
      dbz3::heroe_ui::AbrirSlots();
      g_vista = kHeroeLista;
    } else if (v == "habitacion") {
      g_hab = true;
      dbz3::heroe_ui::AbrirHabitacion();
      g_vista = kHeroeHabitacion;
    } else if (v == "coleccion") {   // HEROE-REC (prueba)
      g_hab = true;
      dbz3::heroe_ui::AbrirColeccion();
      g_vista = kHeroeColeccion;
    } else if (v == "evolucion") {
      g_hab = true;
      dbz3::heroe_ui::AbrirEvolucion();
      g_vista = kHeroeEvolucion;
    }
  }
}

void PrepararFondoSala() {
  std::lock_guard<std::mutex> lk(g_mu);
  dbz3::heroe_ui::PrepararFondoSala(!g_hab_mapa && !g_fin && g_vista == kHeroeHabitacion,
                                   !g_hab_mapa && !g_fin && g_vista == kHeroeMoveset);
}

// "Reiniciar ahora" / "Mas tarde" (con g_mu, solo el hilo de dibujo). Se abre encima de la pantalla que avisa.
enum class Reinicio { kNo, kPregunta, kEspera, kAbrir };
static Reinicio g_reinicio = Reinicio::kNo;
static const char* g_reinicio_error = nullptr;
void PedirReinicio() {
  g_reinicio = Reinicio::kPregunta;
  g_reinicio_error = nullptr;
  REXLOG_INFO("dbz3 heroe: reinicio: se pregunta al jugador");
}
static float g_reinicio_t0 = 0;
static void DibujarReinicio(ImDrawList* dl, const S::Area& a, float t, uint16_t p) {
  namespace v2 = dbz3::heroe_ui::v2;
  float frac = -1;
  const bool ocupado = dbz3::heroe_ui::Ocupado(&frac);
  if (p & kB) {   // Mas tarde (o dejar de esperar): todo sigue como estaba
    REXLOG_INFO("dbz3 heroe: reinicio: mas tarde");
    g_reinicio = Reinicio::kNo;
    return;
  }
  const auto falla = [](const char* por_que) { g_reinicio = Reinicio::kPregunta, g_reinicio_error = por_que; };
  if (g_reinicio == Reinicio::kAbrir) {   // el fotograma anterior ya decia que se cierra
    if (!Guardar())
      falla(T::T("No se pudo guardar tu héroe. El juego sigue abierto.", "Your hero could not be saved. The game stays open."));
    else if (!dbz3::ReiniciarEnHeroe())
      falla(T::T("No se pudo volver a abrir el juego. Tu héroe está guardado: ciérralo y ábrelo tú.",
                 "The game could not be reopened. Your hero is saved: close it and open it yourself."));
  } else if (g_reinicio == Reinicio::kPregunta && (p & kA)) {
    g_reinicio = Reinicio::kEspera, g_reinicio_error = nullptr, g_reinicio_t0 = t;
  }
  if (g_reinicio == Reinicio::kEspera && !ocupado) {
    int st = 0;
    H::TrajeCombate(&st);
    if (st == 3 && dbz3::heroe_ui::MontajeFallido()) falla(T::T("No se pudo preparar tu héroe. Vuelve a confirmarlo en Apariencia.", "Your hero could not be prepared. Confirm it again in Appearance."));
    else g_reinicio = Reinicio::kAbrir;
  }
  const S::Area q = v2::Lienzo(a);
  const S::Imagen g = S::GuestImage(ImGui::GetIO());
  dl->AddRectFilled(g.p0, g.p1, IM_COL32(0, 6, 20, 170));
  v2::Panel(dl, q, 360, 290, 1240, 600);
  v2::Texto(dl, q, 800, 345, v2::kLetraTitulo, T::T("Reiniciar el juego", "Restart the game"), 1, 2);
  v2::Explicacion(dl, q, 400, 385, 1200,
                  g_reinicio_error ? g_reinicio_error
                  : g_reinicio == Reinicio::kAbrir
                      ? T::T("Guardado. El juego se cierra y vuelve a abrirse. No cierres la ventana de inicio.", "Saved. The game will close and open again. Keep the launcher window open.")
                  : g_reinicio == Reinicio::kEspera
                      ? T::T("Terminando de preparar tu héroe. Se reiniciará solo.", "Finishing your hero. It will restart by itself.")
                      : T::T("Tu héroe entra en combate al reiniciar. El juego vuelve solo a su ficha. Puede tardar varios minutos.",
                             "Your hero joins battle after a restart. The game returns to their sheet by itself. It can take several minutes."), 3);
  if (g_reinicio == Reinicio::kEspera)
    v2::Progreso(dl, q, 440, 505, 1160, frac >= 0 ? frac : 1 - std::exp((g_reinicio_t0 - t) / 20));
  if (g_reinicio == Reinicio::kPregunta)
    v2::BarraAyuda(dl, q, {{"A", T::T("Reiniciar ahora", "Restart now")}, {"B", T::T("Más tarde", "Later")}}, 1200, 555);
  else if (g_reinicio == Reinicio::kEspera)
    v2::BarraAyuda(dl, q, {{"B", T::T("Más tarde", "Later")}}, 1200, 555);
}

static void DibujarPantalla(ImDrawList* dl, const S::Area& a, float t, uint16_t pulsado);
void Dibujar(ImDrawList* dl, const S::Area& a, float t, uint16_t pulsado) {
  std::lock_guard<std::mutex> lk(g_mu);
  const bool antes = g_reinicio != Reinicio::kNo;   // la pulsacion que lo abre no contesta
  const int v0 = dl->VtxBuffer.Size;
  DibujarPantalla(dl, a, t, antes ? 0 : pulsado);
  // La pulsacion que cambia de pantalla no dibuja nada ese fotograma y se veia el fondo con el anfitrion solo.
  if (dl->VtxBuffer.Size == v0 && (g_vista != kCerrada || g_fin)) DibujarPantalla(dl, a, t, 0);
  if (dl->VtxBuffer.Size == v0) dl->AddRectFilled(ImVec2(0, 0), ImGui::GetIO().DisplaySize, IM_COL32_BLACK);
  if (g_reinicio != Reinicio::kNo) DibujarReinicio(dl, a, t, antes ? pulsado : 0);
}
static void DibujarPantalla(ImDrawList* dl, const S::Area& a, float t, uint16_t pulsado) {
  // Se puede volver a la ficha mientras se cierra el fondo. Espera al menú
  // nativo antes de que esa ficha pueda lanzar mapa, reto o combate.
  if (dbz3::heroe_creador_3d::SalaOcupada() && g_vista != kHeroeHabitacion && g_vista != kHeroeMoveset)
    pulsado = 0;
  if (g_rogue_fin.Activa()) return DibujarGuardadoRogue(dl, a, pulsado, g_rogue_fin);
  // ROG-06/07: Entrenamiento de Kami, reto diario y "ver mis mejoras" (rogue_resultado.cpp), encima de lo demas
  dbz3::rogue::CompraRegistrada compra;
  if (const auto e = dbz3::rogue::Pantalla(dl, a, t, pulsado, &g_zeni, PrepararMonedero, compra);
      e != dbz3::rogue::Accion::kNada) {
    if (e == dbz3::rogue::Accion::kZenie) {
      // La operación ya está anotada. Solo anunciamos el saldo tras escribir el monedero.
      if (GuardarRpg()) {
        REXLOG_INFO("dbz3 rogue: kami: compra {} por {} Zenie (quedan {})", compra.clave, compra.precio, g_zeni);
      } else {
        REXLOG_WARN("dbz3 rogue: kami: compra registrada, monedero pendiente ({}, {} Zenie)", compra.clave, compra.precio);
        g_aviso = AvisoGuardadoRogue();
      }
    }
    if (e == dbz3::rogue::Accion::kJugarDiario) {
      g_entrada = 5;
      g_jugador = dbz3::rogue::JugadorDiario(dbz3::rogue::DiaUtc());
      g_traje = 0;
      g_vista = kSelector;
      Empezar(M::kRogue);
      dbz3::rogue::CancelarPeticionDiario();
    }
    return;
  }
  if (g_fin) return DibujarFin(dl, a, t, pulsado);
  switch (g_vista) {
    case kSelector: return DibujarSelector(dl, a, t, pulsado);
    case kSimDia: return DibujarSim(dl, a, t, pulsado);
    case kHeroeP: return DibujarHeroe(dl, a, t, pulsado);
    case kHeroeIntro: {
      if (pulsado & (kA | kB)) {
        g_vista = kHeroeP;
        if (pulsado & kA) {
          g_intros.insert({dbz3::cac::SlotActivo(), H::Saga()});
          Empezar(M::kHeroe);
        }
        return;
      }
      std::vector<std::string> l;
      PartirLineas(H::SagaTextos(H::Saga(), true), l);
      return IntroV2(dl, a, H::NombreSaga(H::Saga()), l);
    }
    case kHeroeLista: {   // K: lista de fichas; A elige, X duplica, Y archiva, B vuelve
      const auto r = dbz3::heroe_ui::SlotsUI(dl, a, t, pulsado);
      if (r == dbz3::heroe_ui::Accion::kConfirmar) {
        H::Importar(dbz3::cac::SlotActivo());
        Guardar();
        g_vista = kHeroeP;
      } else if (r == dbz3::heroe_ui::Accion::kCrear) {   // C2: A en "Nueva partida": el heroe nuevo abre la creacion
        H::Importar(dbz3::cac::SlotActivo());
        Guardar();
        dbz3::heroe_ui::AbrirCrear(false);
        g_vista = kHeroeCrear;
      } else if (r == dbz3::heroe_ui::Accion::kVolver) {
        Guardar();   // persiste duplicar/archivar aunque no se elija otra ficha
        g_vista = kHeroeP;
      }
      return;
    }
    case kHeroeMapa: {   // studies 8 fase 2 (H5): A en la saga siguiente la empieza; B vuelve a la creacion
      const auto r = dbz3::heroe_ui::MapaUI(dl, a, t, pulsado);
      if (r == dbz3::heroe_ui::Accion::kNada) return;
      g_vista = kHeroeP;
      if (r == dbz3::heroe_ui::Accion::kConfirmar) {
        if (FaltaModelo(M::kHeroe)) return;
        if (H::ColeccionVueltasOn() && H::RutaCompletada() && H::DuDisponible()) {
          auto antes = dbz3::cac::Slot(dbz3::cac::SlotActivo());
          H::Exportar(antes);
          if (H::NuevaVueltaRuta()) {
            if (Guardar()) {
              H::GuardarRutaActual();
            } else {
              dbz3::cac::SlotEditable(dbz3::cac::SlotActivo()) = antes;
              H::ImportarProgreso(antes);
              REXLOG_WARN("dbz3 rpg: nueva vuelta revertida porque no se pudo guardar cac.toml");
              return;
            }
          }
        } else {
          Guardar();
        }
        // C3/NHER4: con dbz3_heroe_coleccion_vueltas ON, NuevaVueltaRuta() reabre etapa 0 tras etapa 5; OFF mantiene la regla previa.
        const bool entrar_du = (H::ColeccionVueltasOn() && H::Rutas()) ? (H::Tramo() >= 0) : (H::Saga() < H::SagasTotal());
        if (entrar_du && H::DuDisponible() && dbz3::hub::RequestDu(H::CasillaDu())) {
          REXLOG_INFO("dbz3 rpg: el Heroe entra en el mapa de Dragon Universe");
          g_a_mapa_ms = Ms();
          g_vista = kCerrada;
          return;
        }
        Empezar(M::kHeroe);
      }
      return;
    }
    case kHeroeCrear:
    case kHeroeMoveset:
    case kHeroeMaestro: {   // studies 8 H3/H4 (heroe_ui.cpp): Confirmar guarda la ficha; todas vuelven a la creacion
      namespace U = dbz3::heroe_ui;
      const U::Accion r = g_vista == kHeroeCrear     ? U::Crear(dl, a, t, pulsado, g_hab_mapa)
                          : g_vista == kHeroeMoveset ? U::MovesetsUI(dl, a, t, pulsado)
                                                     : U::Maestros(dl, a, t, pulsado);
      if (r == U::Accion::kConfirmar) Guardar();
      if (r != U::Accion::kNada) {
        g_vista = kHeroeP;
        if (g_hab) {   // abierta desde la Habitacion: vuelve a ella
          Guardar();
          dbz3::heroe_ui::AbrirHabitacion(true);
          g_vista = kHeroeHabitacion;
        }
      }
      return;
    }
    case kHeroeColeccion: {   // HEROE-REC: Coleccion (heroe_v2_coleccion.inl): B vuelve a la Habitacion
      if (dbz3::heroe_ui::Coleccion(dl, a, t, pulsado) != dbz3::heroe_ui::Accion::kNada) {
        dbz3::heroe_ui::AbrirHabitacion(true);
        g_vista = kHeroeHabitacion;
      }
      return;
    }
    case kHeroeEvolucion: {   // Evolucion por raza (heroe_v2_evolucion.inl): B vuelve a la Habitacion
      if (dbz3::heroe_ui::Evolucion(dl, a, t, pulsado) != dbz3::heroe_ui::Accion::kNada) {
        dbz3::heroe_ui::AbrirHabitacion(true);
        g_vista = kHeroeHabitacion;
      }
      return;
    }
    case kHeroeHabitacion: {   // Habitacion (heroe_v2_habitacion.inl): la casa del heroe; cada fila abre su pantalla y vuelve aqui
      namespace U = dbz3::heroe_ui;
      switch (U::Habitacion(dl, a, t, pulsado)) {
        case U::Hab::kCambio: Guardar(); break;
        case U::Hab::kVolver:
          Guardar();
          g_hab = false;
          if (g_hab_mapa) {   // abierta desde el mapa de DU: B vuelve al mapa, al mismo punto (el juego sigue ahi debajo)
            g_hab_mapa = false;
            g_vista = kCerrada;
          } else {
            g_vista = kHeroeP;   // abierta desde la ficha: vuelve a ella
          }
          break;
        case U::Hab::kAspecto: U::AbrirCrear(false); g_vista = kHeroeCrear; break;
        case U::Hab::kEvolucion: U::AbrirEvolucion(); g_vista = kHeroeEvolucion; break;
        case U::Hab::kMaestros: U::AbrirMaestros(); g_vista = kHeroeMaestro; break;
        case U::Hab::kTecnicas: U::AbrirMovesets(); g_vista = kHeroeMoveset; break;
        case U::Hab::kFicha: g_vista = kHeroeP; break;   // la ficha de siempre; B vuelve a la Habitacion (g_hab)
        case U::Hab::kColeccion: U::AbrirColeccion(); g_vista = kHeroeColeccion; break;   // HEROE-REC
        default: break;
      }
      return;
    }
    case kCuadro: return DibujarTorneo(dl, a, t, pulsado);
    case kMisionP: return DibujarM100(dl, a, t, pulsado);
    default: break;
  }
  const M::Estado st = M::Get();
  auto it = g_runs.find(st.tipo);
  if (st.propio && it != g_runs.end()) DibujarEntre(dl, a, t, pulsado, st, it->second);
}

// Durante la pelea de un reto propio, bajo el marcador (linea y del bloque del HUD de los modos, S::mode::kHud*):
// armadura del jefe y reglas del combate, con la misma letra que las lineas del marcador.
void Hud(ImDrawList* dl, const S::Area& a, float y) {
  std::lock_guard<std::mutex> lk(g_mu);
  const M::Estado st = M::Get();
  auto it = g_runs.find(st.tipo);
  if (it == g_runs.end()) return;
  const Run& r = it->second;
  if (r.modo == M::kHeroe) H::PruebaPerder(st.fase == M::kCombate);   // studies 8 H6: DBZ3_TEST_HEROE_PERDER
  if (r.modo == M::kHeroe && v2::Activa()) return HudV2(dl, st, r);   // HEROE-V04: esquinas (heroe_v2_hud.inl)
  std::string s;
  if (r.modo == M::kRogue && dbz3::rogue::nuevo::HudCombate(dl, a, y)) return;   // cartas que saltan y regla del jefe
  if ((r.modo == M::kJefes && kJefes[std::clamp(r.ganados, 0, 2)].armadura > 0) ||
      (r.modo == M::kRogue && dbz3::rogue::ReglasPartida(r.semilla, r.jugador, r.ganados).armadura > 0)) {   // POST/ROG 12/11: jefe de Rogue
    const bool on = M::ArmaduraActiva();
    S::MenuText(dl, a.At(600, y), 26 * a.s,
                on ? L("Armadura", "Armor", "Armure", "Panzerung", "Armatura") : L("¡Ahora!", "Now!", "Maintenant !",
                                                                                     "Jetzt!", "Ora!"),
                !on, on);
    return;
  }
  if (r.modo == M::kTorres) {
    const Torre& tr = kTorres[std::clamp(r.extra, 0, kNumTorres - 1)];
    s = L(tr.mod_es, tr.mod_en, tr.mod_fr, tr.mod_de, tr.mod_it);
  } else if (r.modo == M::kMision) {
    s = Lang("Misión ", "Mission ", "Mission ", "Mission ", "Missione ") + Num(r.extra + 1) + ": " + TituloMision(r.extra);
  } else {
    const M::Reglas g = ReglasDe(r);
    if (g.dano_hecho != 100) s += Lang("Daño ", "Damage ", "Dégâts ", "Schaden ", "Danni ") + Num(g.dano_hecho) + "%";
    if (g.dano_recibido != 100) {
      s += std::string(s.empty() ? "" : "  ") + Lang("Recibido ", "Taken ", "Subis ", "Erlitten ", "Subiti ") +
           Num(g.dano_recibido) + "%";
    }
    if (r.modo == M::kHeroe) {   // DS144: bajo el marcador se ve el estilo y el moveset con los que se pelea
      const int mov = H::MovesetId() < 0 ? H::EstiloId() : H::MovesetId();
      s += std::string(s.empty() ? "" : "  ") + T::T("Estilo: ", "Style: ") + M::Nombre(H::EstiloId()) + "  " +
           T::T("Golpes: ", "Moveset: ") + M::Nombre(mov);
    }
  }
  if (r.modo == M::kRogue) s = dbz3::rogue::TextoHud(r.ganados) + (s.empty() ? std::string() : "   " + s);   // r23 ROG-05: "Piso 4 - jefe en 1"
  if (!s.empty()) S::MenuText(dl, a.At(600, y), 24 * a.s, s.c_str(), true, false, 600 * a.s);
}

// C3: el Heroe gano el combate k de la saga `saga` en el mapa de Dragon Universe (campaigns.cpp): progreso al heroe y a disco.
static dbz3::cac::Heroe AntesDeEventoHeroe() {   // con g_mu: instantanea de lo que se va a confirmar
  auto h = dbz3::cac::Slot(dbz3::cac::SlotActivo());
  H::Exportar(h);
  return h;
}
static bool ConfirmarEventoHeroe(const dbz3::cac::Heroe& antes, bool reserva = false) {
  if (Guardar()) {
    H::GuardarRutaActual();   // nunca adelantar el cache de ruta si la ficha no se escribio
    return true;
  }
  dbz3::cac::SlotEditable(dbz3::cac::SlotActivo()) = antes;
  H::ImportarProgreso(antes);
  if (reserva) H::ShenronAparece();
  REXLOG_WARN("dbz3 heroe: evento revertido por fallo de escritura; conserva premio y decision anteriores");
  return false;
}
int ResolverRutaHeroe() {
  std::lock_guard<std::mutex> lk(g_mu);
  Cargar();
  const auto antes = AntesDeEventoHeroe();
  const int tramo = H::ResolverRuta();
  return ConfirmarEventoHeroe(antes) ? tramo : -3;   // fallo de escritura, nunca significa final ni Shenron
}
int ElegirCaminoHeroe(int tramo) {
  std::lock_guard<std::mutex> lk(g_mu);
  Cargar();
  const auto antes = AntesDeEventoHeroe();
  const int elegido = H::ElegirCamino(tramo);
  return ConfirmarEventoHeroe(antes) ? elegido : -3;
}
void DuVictoria(int saga, int k) {
  std::lock_guard<std::mutex> lk(g_mu);
  Cargar();
  const auto antes = AntesDeEventoHeroe();
  H::FotoGanado();
  H::DuVictoria(saga, k);
  ConfirmarEventoHeroe(antes);
}
// Lo que dio el ultimo cobro, para el aviso en vuelo (heroe_puntos.inl); premios = tambien retos y recompensas de la historia.
std::vector<std::string> GanadoHeroe(bool premios) {
  std::lock_guard<std::mutex> lk(g_mu);
  auto v = H::Ganado();
  if (premios)
    for (const H::InfoPremio& p : H::PremiosAviso())
      if (!p.repetido && v.size() < 5) v.push_back(EtiquetaPremioV2(p) + ": " + p.nombre);
  return v;
}
// Puntos de interes del mapa (heroe_puntos.inl): estado de la ficha y cobro de un paso, confirmado en disco o deshecho entero.
dbz3::heroe::puntos::Vista PuntosVer() {
  std::lock_guard<std::mutex> lk(g_mu);
  Cargar();
  auto v = H::puntos::Ver();
  v.zenie = g_zeni;
  return v;
}
bool PuntoGuardar(int n, int estado, const dbz3::heroe::puntos::Premio& p, int precio, int rival, int forma) {
  std::lock_guard<std::mutex> lk(g_mu);
  Cargar();
  if (n < 1 || n > H::puntos::kMax || estado < 1 || estado > 15 || precio < 0 || !g_cac_ok)
    return false;
  if (g_punto_monedero && !PrepararMonedero()) return false;
  const auto antes = AntesDeEventoHeroe();
  const int previo = H::puntos::Ver().estado[size_t(n)];
  if (previo >= estado) return true;
  H::FotoGanado();
  if (!precio && !p.zenie) {
    H::puntos::Cobrar(n, estado, p, rival, forma);
    return ConfirmarEventoHeroe(antes);
  }
  if (!PrepararMonedero() || precio > g_zeni || antes.id.empty()) return false;
  const int importe = p.zenie - precio;
  if (importe) {
    g_punto_monedero = PuntoMonedero{antes.id, n, previo, estado, importe};
    if (!GuardarRpg(false)) {
      g_punto_monedero.reset();
      return false;
    }
    // El segundo reemplazo guarda la misma intención también en .bak.
    if (!GuardarRpg(false)) return false;
  }

  H::puntos::Cobrar(n, estado, p, rival, forma);
  if (!GuardarFicha()) {
    dbz3::cac::SlotEditable(dbz3::cac::SlotActivo()) = antes;
    H::ImportarProgreso(antes);
    if (importe) GuardarRpg();
    return false;
  }
  H::GuardarRutaActual();
  GuardarRpg();
  return true;
}
// Evento 38 del mapa (la Esfera de la saga, campaigns.cpp): la de la saga en curso; si no se recoge, DuVictoria la da al acabarla.
void EsferaDelMapa(int evento) {
  std::lock_guard<std::mutex> lk(g_mu);
  Cargar();
  const auto antes = AntesDeEventoHeroe();
  if (H::Rutas()) {
    if (!H::EsferaMapaRuta(evento)) return;   // marcas antiguas y callbacks repetidos no fabrican Esferas
  } else H::GanarEsfera(H::Saga());
  ConfirmarEventoHeroe(antes);
}
int ViajeroDelMapa(int slot, int cual) {
  std::lock_guard<std::mutex> lk(g_mu);
  return H::AcompananteDu(slot, cual);
}
int EsferasDeCasilla(int casilla) {
  std::lock_guard<std::mutex> lk(g_mu);
  Cargar();   // se puede llegar al DU sin haber abierto el Modo Heroe
  return casilla == H::CasillaDu() ? H::Esferas() : -1;
}
// Shenron nativo: se reservan en memoria; el guardado conserva las siete hasta confirmar una fila.
void ShenronDeseo() {
  std::lock_guard<std::mutex> lk(g_mu);
  Cargar();
  if (H::ShenronAparece()) Guardar();
}
// POST3: "B Pensarlo" del menu de deseos (campaigns.cpp): no se concede nada y las Esferas no se pierden.
bool DeseoAplazado() {
  std::lock_guard<std::mutex> lk(g_mu);
  Cargar();
  const auto antes = AntesDeEventoHeroe();
  if (!H::EsferasDevueltas()) return false;
  return ConfirmarEventoHeroe(antes, true);
}
// Las filas de capsula tambien consumen la reserva, pero no conceden un cambio de raza.
bool DeseoCapsula() {
  std::lock_guard<std::mutex> lk(g_mu);
  Cargar();
  const auto antes = AntesDeEventoHeroe();
  if (!H::ConsumirEsferas()) return false;
  return ConfirmarEventoHeroe(antes, true);
}
// Fila "cambiar raza y cuerpo" del menu de deseos nativo: el deseo queda en la ficha.
bool DeseoRaza() {
  std::lock_guard<std::mutex> lk(g_mu);
  Cargar();
  const auto antes = AntesDeEventoHeroe();
  if (!H::ConcederDeseo()) return false;
  return ConfirmarEventoHeroe(antes, true);
}
bool DeseoHistoria(bool revivir) {
  std::lock_guard<std::mutex> lk(g_mu);
  Cargar();
  const auto antes = AntesDeEventoHeroe();
  if (!H::ConfirmarDeseoHistoria(revivir)) return false;
  return ConfirmarEventoHeroe(antes, true);
}

}  // namespace dbz3::rpg
