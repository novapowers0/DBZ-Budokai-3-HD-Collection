// dbz3 - Pasarela de modos (2): entrada "Pasarela" del HUB con contenido de Budokai 1 y 2 en el motor de B3.
//   - Saga de Vegeta en Namek (Budokai 1, ficha 04): los combates de la historia de B1 leidos de la ISO del jugador
//     (tabla del ELF, pasarela_b1.cpp), con Zarbon importado de B1 por el Mod Kit (personaje de su mod).
//   - Dragon World de Budokai 2 (ficha 17): port del tablero con sus graficos y reglas leidos de la ISO del jugador
//     (pasarela_b2.cpp); aqui solo se piden sus combates.
//   - ¡Fusion fallida! (ficha 20): mision original con Gotenks gordo (port de B2 instalado con el Mod Kit).
//   - Las absorciones de Super Bu (ficha 21): Bu absorbe a quien vence y antes de cada combate se elige con que
//     absorcion luchar (trajes de Bu absorbido); al salir, Bu vuelve a ser el de siempre en la seleccion.
//   - Misiones del Dragon de Infinite World (ficha 02 C): las 96 de la tabla del ELF de la copia del jugador
//     (pasarela_iw.cpp: rival, escenario, tiempo, condicion) con su titulo y texto (DATA_USA.AFS).
// Todo con piezas del juego: combate nativo (dbz3::hub::RequestBattleEx), caras del marcador, marco, bocadillo y
// letra de los menus (game_style). Textos propios (es/en). Nada de B1/B2 va en la version: la saga lee la ISO del
// jugador y los personajes importados son mods suyos; si falta algo, la entrada lo dice y no empieza.
// Frente 08 (nave de Babidi 1:1, studies 3): los combates de la nave llevan el escenario de B2 (registro del selector,
// negativo, como el tablero) y la prueba I encadena (sub_820FE9B0 + hub::ChainBattleEx): ver CombateNave y el gancho.
// Avance en user_data/dbz3/pasarela/progreso.toml (claves saga_b1, tablero_*, gotenks, buu*). US y EU.
// Sin ganchos propios. Docs: docs/16_pasarela_modos/04_misiones_y_tablero.md.
#include "reloj_prueba.h"
#include "pasarela.h"
#include "historia_b1_progreso.h"   // TRG1-F2: progreso de capitulos B1 (logica pura, verificable sin juego)
#include "historia_b1_regiones.h"   // region de la ISO aceptada para el plan PAL de la historia (logica pura)
#include "iw_nave_hud_b2.h"
#include "pasarela_iw.h"
#include "iw_mini_reglas.h"
#include "iw_minijuegos.h"
#include "iw_mini_vuelo.h"
#include "cinematica.h"
#include "video_sfd.h"
#include "mods_opcionales.h"
#include "mods.h"
#include "ingame/tutorial.h"

#include <rex/hook.h>
#include <rex/input/input_system.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/immediate_drawer.h>

#include <imgui.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <optional>
#include <vector>

#include "generated/dbz3_init.h"
#include "eu_map.h"
#include "ingame/game_style.h"
#include "launcher/i18n.h"
#include "launcher/launcher_state.h"
#include "launcher/settings.h"

#include <rex/cvar.h>
#include "diag_lista_dibujo.h"
REXCVAR_DEFINE_BOOL(dbz3_diag_lista_dibujo, false, "DBZ3/Dev", "Registro por dibujo para comparar con PS2 (pruebas.py)");
#include <future>
// OPUS-B1R (4/12): restos B1-10/11 de las escenas de B1, cada uno apagado hasta ser identico al par PCSX2 (fabrica/B1R).
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_escala, true, "DBZ3/Dev",
                   "Escenas de B1: aplica la pista de escala del #AMM (placas PEFT de fondo, polvo, nubes).");
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_bilineal, true, "DBZ3/Dev",
                   "Escenas de B1: filtro bilineal de texturas como el GS (nubes y placas sin pixelar).");
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_voz_ventana, true, "DBZ3/Dev",
                   "Escenas de B1: corta cada voz donde el guion SPX reusa su canal o al acabar el fundido final.");
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_roll_pal, true, "DBZ3/Dev",
                   "Escenas de B1: aplica el giro de la camara en la misma direccion que en PS2 PAL.");
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_salida_pal, true, "DBZ3/Dev",
                   "Escenas de B1: mezcla la imagen final sobre negro con el brillo de salida de PS2 PAL.");
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_pos_reposo, true, "DBZ3/Dev",
                   "Escenas de B1: la posicion de cada clave del #AMM se suma a la de reposo del modelo (escenarios en su sitio).");
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_cuaternion, true, "DBZ3/Dev",
                   "Escenas de B1: interpola el giro entre claves del #AMM como cuaternion (como el original), no por angulos.");
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_pantalla_pal, true, "DBZ3/Dev",
                   "Escenas de B1: coloca la imagen 1 px a la derecha y 2 px mas abajo, como la salida PAL de PS2.");
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_fundido_entrada, true, "DBZ3/Dev",
                   "Escenas de B1: fundido desde negro al empezar (fundido_entrada del guion, 1 cuadro PAL = +0,01).");
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_camara_pal, true, "DBZ3/Dev",
                   "Escenas de B1: cada camara empieza cuando acaba la anterior del mismo hilo (reloj PAL), no al plazo de la receta.");
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_hilos_pal, true, "DBZ3/Dev",
                   "Escenas de B1: luces y animaciones encadenadas en un hilo siguen el reloj PAL de su clip, como las camaras.");
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_retardo_pal, true, "DBZ3/Dev",
                   "Escenas de B1: la imagen va un cuadro PAL por detras del reloj, como la salida de PS2 (buffer anterior).");
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_capas, true, "DBZ3/Dev",
                   "Escenas de B1: capas de color a pantalla completa del guion (fundidos a negro y destellos blancos entre tomas).");
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_nodos, true, "DBZ3/Dev",
                   "Escenas de B1: el selector 0x38 tambien vale para nodos sin variantes (escenarios); un valor sin malla oculta el nodo.");
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_eje_cero, true, "DBZ3/Dev",
                   "Escenas de B1: piezas de huesos con escala de reposo 0 (efectos de luz) se animan desde su malla local, no quedan en un punto.");
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_ct32, true, "DBZ3/Dev",
                   "Escenas de B1: lee las texturas de 32 bits del #AMT (resplandores de efectos), antes quedaban sin textura.");
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_niebla_bgr, true, "DBZ3/Dev",
                   "Escenas de B1: el color de niebla del guion va en orden azul-verde-rojo, como lo carga el original en el GS.");
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_niebla_gs, true, "DBZ3/Dev",
                   "Escenas de B1: la niebla crece con la distancia y la densidad solo la recorta (como el VU1 del original).");
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_reloj_ee, false, "DBZ3/Dev",
                   "Escenas de B1: aplica el reloj EE a los hilos visuales compatibles (requiere hilos_pal y tiene prioridad sobre tics_spx). OFF: con ON 1985c26 y 1985c32 empeoran; solo se enciende si el juez de 91 cortes no empeora ninguno.");
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_sombra_pal, false, "DBZ3/Dev",
                   "Escena B1 1910: proyecta la sombra de Raditz desde el anclaje del modelo PAL.");
REXCVAR_DEFINE_BOOL(dbz3_b1_cine_rapido, true, "DBZ3/Dev",
                   "Escenas de B1: repartir el dibujo por franjas sin cambiar el reloj ni la resolucion.");
#define DBZ3_B1_CVARS
#include "escena_b1_perfil.h"
#if REX_PLATFORM_WIN32
#include <execution>
#include <immintrin.h>
#include "escena_b1_filtro.h"
#define DBZ3_B1_FRANJAS
#endif
namespace dbz3::pasarela::cine1910 {
inline bool EscalaB1() { return REXCVAR_GET(dbz3_historia_b1_escala); }
inline bool BilinealB1() { return REXCVAR_GET(dbz3_historia_b1_bilineal); }
inline bool VentanaVozB1() { return REXCVAR_GET(dbz3_historia_b1_voz_ventana); }
inline bool RollPalB1() { return REXCVAR_GET(dbz3_historia_b1_roll_pal); }
inline bool PosReposoB1() { return REXCVAR_GET(dbz3_historia_b1_pos_reposo); }
inline bool CuaternionB1() { return REXCVAR_GET(dbz3_historia_b1_cuaternion); }
inline bool PantallaPalB1() { return REXCVAR_GET(dbz3_historia_b1_pantalla_pal); }
inline bool FundidoEntradaB1() { return REXCVAR_GET(dbz3_historia_b1_fundido_entrada); }
inline bool CamaraPalB1() { return REXCVAR_GET(dbz3_historia_b1_camara_pal); }
inline bool HilosPalB1() { return REXCVAR_GET(dbz3_historia_b1_hilos_pal); }
inline bool RetardoPalB1() { return REXCVAR_GET(dbz3_historia_b1_retardo_pal); }
inline bool CapasB1() { return REXCVAR_GET(dbz3_historia_b1_capas); }
inline bool NodosB1() { return REXCVAR_GET(dbz3_historia_b1_nodos); }
inline bool EjeCeroB1() { return REXCVAR_GET(dbz3_historia_b1_eje_cero); }
inline bool Ct32B1() { return REXCVAR_GET(dbz3_historia_b1_ct32); }
inline bool NieblaBgrB1() { return REXCVAR_GET(dbz3_historia_b1_niebla_bgr); }
inline bool NieblaGsB1() { return REXCVAR_GET(dbz3_historia_b1_niebla_gs); }
inline bool RelojEeB1() { return REXCVAR_GET(dbz3_historia_b1_reloj_ee); }
inline bool SombraPalB1() { return REXCVAR_GET(dbz3_historia_b1_sombra_pal); }
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_tics_spx, true, "DBZ3/Dev",
                   "Escena B1 1985: usa los tics PAL del SPX para las cadenas contrastadas de camara y actores.");
inline bool TicsSpxB1() { return REXCVAR_GET(dbz3_historia_b1_tics_spx); }
}
#include "escena_b1_1910.inl"

namespace dbz3::net {
void InyectarPad(uint32_t usuario, int32_t botones);   // net/netplay_hooks.cpp (-1 = el mando de verdad)
}
namespace dbz3::hub {
bool RequestBattleIW(int id1, int id2, int stage, bool p2_com, int time_s, int hp1, int hp2,
                     int form1, int form2, std::vector<int> caps);
void CustomCapsulesNext(bool on);   // hub.cpp: el siguiente combate con la lista Custom del jugador 1
bool RequestBattleEx(int id1, int id2, int stage, bool p2_com, int time_s, int hp1, int hp2, int form1, int form2);
bool RequestBattleB2(int id1, int id2, int stage, int hp1, int hp2, int form1, int form2, int suit1, int suit2, int cap1);
void EditSkillsB2(bool activo);
bool ChainBattleEx(int id1, int id2, int stage, bool p2_com, int time_s, int hp1, int hp2, int form1, int form2);
void HoldChain(bool hold);
bool OwnBattle();
bool RegisterMode(const char* key, void (*open)(), bool (*busy)());   // hub_menu.cpp
bool RegisterGate(const char* key, bool (*ready)(), const char* (*why)());
}  // namespace dbz3::hub
namespace dbz3 {
bool GameDimmed();
bool OverlayOpen();
}  // namespace dbz3
namespace dbz3::modos {
void UltimoDuelo(int* id, int* traje);   // modos.h: luchador del ultimo Duelo
bool EsJugable(int id);
}  // namespace dbz3::modos
namespace dbz3::rpg {
void Premio(int zeni);   // Zenie al monedero del HUB (modos.h); IW: lo ganado en cada mision
}
namespace dbz3::ingame {
int GameScreen();   // online_panel.cpp
void PilotarAlDuelo(int fila);                                // tagteam_panel.h (piloto a la rueda del Duelo)
void RegistrarEleccion(void (*aviso)(int jugador, int id));  // tagteam_panel.h (personaje confirmado en la rueda)
}
#include "ingame/menu_pilot.h"
#include "iw_gs_traductor.h"
bool dbz3_select_live();   // select_ext.cpp: la rueda del select en pantalla
namespace dbz3::ingame {
uint32_t MainMenuObj();
void SetMainMenuRow(int row);
}
namespace dbz3::pasarela::b2 {   // Dragon World de B2 (pasarela_b2.cpp; todo con g_mu)
bool Disponible();
void Entrar();
int Dibujar(ImDrawList* dl, const dbz3::ingame::style::Area& a, float t, uint16_t pressed, bool auto_on, int out[14]);
void Mantenidos(uint16_t mantenidos);   // botones mantenidos (camara de R2 a 5 px por cuadro)
void Resultado(int ganador, int vida);
int FormaTableroB3(int id_b3, int forma_b2);
int ComRivalB2();        // orden 51: byte +0x18 del rival; -1 = sin orden (pasarela_b2.cpp)
int AtaqueRivalB2();     // +0x10 del rival (Kid Bu +10 de la IX); bonus sobre 100
bool CombateRechazado(); // R1: un pedido rechazado; true = se agotaron los reintentos y se solto el contacto
}  // namespace dbz3::pasarela::b2
namespace dbz3::pasarela::nave {   // Nave de Babidi de B2 (pasarela_nave.cpp; todo con g_mu)
bool Disponible();
bool Abierta();
void Entrar();
// out = {jugador, rival, mapa, vida inicial, tiempo, prueba, P2 humano} (7 enteros).
int Dibujar(ImDrawList* dl, const dbz3::ingame::style::Area& a, float t, uint16_t pressed, bool auto_on, int out[7]);
void Resultado(int ganador, int vida, int segundos, int golpes);
// Entrada por mando (pulsaciones de este cuadro) y si el mando 2 esta conectado. La pantalla 1P/2P del original
// (EU 0x264F60 / 0x260630) lee los dos mandos por separado y solo deja 2P si ambos estan conectados
// (0x3B43A0 / 0x3B4458 == 3). Como b2::Mantenidos: la llama pasarela_misiones.cpp antes de Dibujar.
void Mandos(uint16_t p1, uint16_t p2, bool dos_mandos);
void Mantenidos(uint16_t m);
bool DosJugadores();   // la partida de la nave va en 2P (humano contra humano)
// Prueba I encadenada (frente 08): el combate siguiente se pide en el fin del actual (gancho de abajo) y CombateNave
// lo arranca sin volver a pedirlo.
bool Siguiente(int out[7], int vida);
void Seguido(int vida);
bool Encadenado();
bool Seguir();
bool RivalKO();
void Levantado(bool contado);   // prueba I sin cadena: el rival se levanta en el mismo combate
int ListaCapsulas();   // 0 Normal, 1 Custom (menu de la rueda)
int DibujarPrincipalB2(ImDrawList* dl, const dbz3::ingame::style::Area& a, float t, uint16_t pressed, int& cursor);
}  // namespace dbz3::pasarela::nave

namespace dbz3::pasarela {
// DS135: datos de la tabla de IW que resuelve pasarela_iw.cpp (mismo namespace dbz3::pasarela).
int VarianteB3IW(int id_iw, int variante);                 // traje/variante de IW -> forma inicial de B3
int TecnicasMisionIW(int mision, int* salida, int max);    // tecnicas equipadas (IDs de capsula IW, SCD ya resueltos)
std::optional<std::vector<int>> TomarEquipoIW();
int PropiedadZeniCapsulaIW(int mision);                    // +5 de la capsula de Zeni equipada (0 = sin capsula)
}  // namespace dbz3::pasarela

// S3 (IW-A03 + IW-D01): resultado de mision con la formula original del ELF (rango con los contadores reales, Zenie
// con las 6 dificultades y la capsula de Zeni, sin SCORE inventado ni BEST SCORE). Apagada: de serie sigue el
// comportamiento anterior. Ver tools/iw_mips/mapa_recompensas.py (0 DIF contra el ELF EU y USA).
REXCVAR_DEFINE_BOOL(dbz3_iw_entreno5, false, "DBZ3/IW",
                    "Training No.5 con recuperacion de B3 (pruebas).");
REXCVAR_DEFINE_BOOL(dbz3_iw_resultado_original, true, "DBZ3/IW",
                    "IW resultado de mision: rango, Zenie (6 dificultades y capsula) y TIME/RANK con la logica del ELF");

REXCVAR_DEFINE_BOOL(dbz3_iw_vuelta_tras_resultado, true, "DBZ3/IW",
                    "IW experimental: arrancar la vuelta de Dragon Mission al cerrar el resultado de combate");

// HUECOS-08: ELF EU 0x2AC0D0 empieza en 40, no 39. Candidato; no cubre contadores RAMEvents.
REXCVAR_DEFINE_BOOL(dbz3_iw_rango_fight40, true, "DBZ3/IW",
                    "IW experimental: primer corte Fight en 40 por ciento; requiere resultado original");

// IWFIN/HUECOS-08: los cinco contadores que faltaban (palabras 1, 2, 3 y 16 y la racha de ki del jugador): formula
// completa de Char_ComputeStatGrade (EU 0x2AC0D0), 3488/3488 filas iguales al ELF (h08_rango_candidato40.json).
REXCVAR_DEFINE_BOOL(dbz3_iw_rango_contadores, true, "DBZ3/IW",
                    "IW rango de mision: cuenta esquivas, teletransportes y carga de ki como el original; requiere resultado original");

namespace dbz3::hub { void QueueSe(int); }
namespace dbz3::combate { int PalabraIW(int lado, int k); }   // combate.h
namespace dbz3::iwtrad { void LimpiarLatidoB2(); }             // iw_trad_bucle.cpp
namespace dbz3::pasarela {
#include "historia_b1_cache.inl"   // TRG1-ABRIR12: cache de escenas B1 desde la ISO del jugador
}  // namespace dbz3::pasarela
namespace dbz3::pasarela::misiones {
namespace {

namespace T = dbz3::i18n;
namespace S = dbz3::ingame::style;

constexpr int kMainScreen = 5;
constexpr uint16_t kUp = 0x0001, kDown = 0x0002, kLeft = 0x0004, kRight = 0x0008, kStart = 0x0010, kLB = 0x0100,
                   kRB = 0x0200, kA = 0x1000, kB = 0x2000;
constexpr float kAutoSeg = 3.0f;   // prueba (DBZ3_TEST_MISIONES=...,auto): segundos por pantalla
// Mapas de B3 (entrada de data_cmn del escenario; EscenarioPorMapa da el registro). Medidos 2026-10-15
// (DBZ3_TEST_MISIONES): 46 BUDO, 58 MIND & TIME, 56 ISLAND, 68 TOWN, 64 ROCK, 62 PLANE, 52 GOKU, 60 NAMEC, 50 CELL,
// 54 KAIOU, 48 BUU BODY, 66 TOWN B, 44 R&R BASE.
constexpr int kMapaCamara = 58, kMapaPradera = 62, kMapaRocas = 64, kMapaCiudad = 68, kMapaKaio = 54;
// IDs de B3
constexpr int kGoku = 0, kGohanJoven = 3, kGohan = 4, kGoten = 6, kKrilin = 10, kVegeta = 7, kPiccolo = 11, kRaditz = 18, kNappa = 19, kMajinBu = 34,
              kSuperBu = 35, kSaibaman = 42;

int64_t NowMs() { return dbz3::RelojMs(); }

// ---- Contenido ----
enum Modo : int { kSagaB1, kTablero, kGotenks, kBuu, kIW, kNave, kModos };
const char* const kClaves[kModos] = {"saga_b1", "tablero", "gotenks", "buu", "iw", "nave"};

struct Texto {
  const char *es = "", *en = "";
  const char* operator()() const { return T::T(es, en); }
};
REXCVAR_DEFINE_BOOL(dbz3_b2_menu_replica, false, "DBZ3/Dev",   // decision del usuario 12/12: el menu principal es el de B3
                    "Al salir de la Nave, mostrar la replica del menu principal de B2 (apagado: se vuelve a la Pasarela)");
REXCVAR_DEFINE_BOOL(dbz3_historia_b1, false, "DBZ3/Mods", "Budokai 1 story in the HUB Gateway (beta)");

REXCVAR_DEFINE_BOOL(dbz3_historia_b1_cine, true, "DBZ3/Dev",
                   "Escenas 3D de la historia de B1 (se rehacen desde tu ISO PAL); solo con dbz3_historia_b1.");

// TRG1-F2-PANO: la escena 3D de B1 llena la ventana 16:9 / 21:9 ensanchando el campo horizontal (misma FOV vertical, sin
// estirar); el 2D (subtitulos, titulos, fundidos) no cambia. Un corte con huecos en los bordes vuelve a 4:3 con pilares.
// Con la ventana en 4:3 (o el juez) el resultado es identico al de antes.
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_panoramico, true, "DBZ3/Dev",
                   "Escenas 3D de la historia de B1 en panoramico (ensancha el campo, no estira); apagado = 4:3 con pilares.");

// Historia B1 P1 (G7): la ISO PAL europea es la unica medida (43 registros, SLES_512.33).
// Otra region (USA...) puede traer otra tabla: solo se acepta si el jugador lo pide, y el
// plan de combates/escenas sigue siendo el PAL (se avisa en el registro).
REXCVAR_DEFINE_BOOL(dbz3_historia_b1_otra_region, false, "DBZ3/Dev",
                   "Historia de B1 con una ISO que no es la PAL europea (USA...): se acepta la lectura con aviso; el plan de combates y escenas solo esta verificado en PAL.");

// D1: la historia de B1 es una opcion BETA del jugador (apagada de serie).
bool HistoriaB1Activa() { return REXCVAR_GET(dbz3_historia_b1); }

enum TipoPaso : int { kCharla, kCombate, kEleccion, kFinal, kInforme };
struct Paso {
  int tipo = kCharla;
  std::shared_future<std::shared_ptr<cine1910::Player>> carga_cine_b1;
  std::shared_ptr<cine1910::Player> cine_b1;
  int cine_spx = 0;        // escena 3D B1 por cargar al llegar a este paso (TRG1-ABRIR12); 0 = ninguna
  int salto_cine = 0;      // pasos que se saltan tras la escena (Saiyan 1: sus 8 laminas de subtitulos)
  bool cine_fallo = false; // la escena no se pudo preparar: aviso en pantalla antes de seguir
  int lamina_b1 = -1;     // titulo o prologo B1; -1: charla habitual
  int quien = -1;          // charla/final: quien habla (su cara)
  bool derecha = false;    // charla: cara a la derecha (el rival)
  Texto texto;             // charla/final: lo que dice; combate: aviso de la tarjeta
  std::string texto_propio;   // en lugar de `texto` (charlas armadas con nombres)
  int jugador = 0, forma1 = 0, rival = 0, forma2 = 0, mapa = kMapaPradera, tiempo = 0, vida2 = 0;
  int vida1_b1 = 0;       // solo vida inicial, no cambia el maximo de B3
  bool arrastra_vida_b1 = false, arrastra_ki_b1 = false;   // B1: entra con lo que le quedo (0xFFFF, rivales seguidos)
  Reglas reglas;
  int desbloquea = -1;     // Bu: absorcion que gana al vencer (bit)
  int informe = -1;        // IW: mision (indice de g_iw) cuyo titulo y texto se ensenan
  int vida_minima = 0;     // IW, reto sin atacar: vida con la que hay que acabar
  int iw = 0;              // IW: 1 "Fight" (vale ganar o aguantar el tiempo), 2 dejar ganar al rival
  int escenario = -1;      // registro de escenario directo (altas de mods); -1 = el de `mapa`
  // Nave 2P: el rival lo lleva el mando 2 (humano). Camino nativo de B3: el registro de mando del lado 2 de la CFG
  // (rec+26 = 1; -1 = COM, docs/12_conectores/10_arranque_combate_nativo.md s2.2) via hub::RequestBattleEx(p2_com=false),
  // que es el mismo que usa el Duelo 1P VS 2P. Apagado = todo como antes.
  bool p2_humano = false;
  std::optional<std::vector<int>> equipo_iw;
  int musica_b1 = -1;      // B1: indice de tema del registro (0..16)
};

// --- Saga de B1: los combates de la historia de Budokai 1 de la ISO del jugador ---
// Hilo de la saga: los registros seguidos del mismo protagonista desde el primero contra Zarbon (B1 13): en B1 es la
// historia de Vegeta en Namek (Zarbon transformado, Recoome, Freezer y Freezer en su forma final).
constexpr int kZarbonB1 = 13, kDodoriaB1 = 14;
int LuchadorB1(int id_b1) {
  if (id_b1 == kZarbonB1 || id_b1 == kDodoriaB1) return IdPort("b1", std::to_string(id_b1));
  return B1aB3(id_b1);
}
std::vector<CombateB1> HiloSaga(const DatosB1& d) {
  std::vector<CombateB1> out;
  for (size_t i = 0; i < d.historia.size(); ++i) {
    if (d.historia[i].rival_b1 != kZarbonB1) continue;
    out.push_back(d.historia[i]);
    for (size_t j = i + 1; j < d.historia.size(); ++j) {
      const CombateB1& c = d.historia[j];
      if (c.jugador_b1 != out.back().jugador_b1 || c.capitulo != out.back().capitulo + 1) break;
      out.push_back(c);
    }
    break;
  }
  return out;
}
// Lo que dicen antes de cada combate (textos propios; las escenas de B1 no se copian).
struct Frases {
  int rival_b1, forma_b1;
  Texto jugador, rival;
};
const Frases kFrasesSaga[] = {
    {kZarbonB1, -1, {"Zarbon... Esta vez no me vas a pillar por sorpresa. ¡Enséñame esa cara de monstruo!",
                     "Zarbon... This time you won't catch me off guard. Show me that monster face!"},
     {"¿Has vuelto a por más, mono? Te mandaré al fondo del lago otra vez.",
      "Back for more, monkey? I'll send you to the bottom of the lake again."}},
    {12, -1, {"Las Fuerzas Especiales... ¡Apártate, payaso!", "The Special Squadron... Out of my way, clown!"},
     {"¡Recoome no ha perdido nunca! ¡Recoome... ultra fighting bomber!", "Recoome never loses! Recoome... ultra fighting bomber!"}},
    {15, 0, {"¡Freezer! Ahora soy mucho más fuerte. ¡Ha llegado tu hora!", "Frieza! I'm much stronger now. Your time has come!"},
     {"Qué pesado eres, Vegeta. Te recordaré cuál es tu sitio.", "You're so tiresome, Vegeta. Let me remind you of your place."}},
    {15, 1, {"¡Soy el príncipe de los Saiyans! ¡Ni tu forma final me detendrá!",
             "I'm the prince of all Saiyans! Not even your final form will stop me!"},
     {"Esta es mi forma final. Ya no tienes nada que hacer.", "This is my final form. You don't stand a chance."}}};

// --- ¡Fusion fallida! (Gotenks gordo, port de B2: origen b2 / XGXL) ---
int IdGotenksGordo() { return IdPort("b2", "XGXL"); }

// --- Absorciones de Super Bu ---
// Las absorciones de B3 son formas especiales de Super Bu (tipo 7, capsula 123 "Absorcion": modelos 84, 78, 79) que
// solo nacen en combate: pedidas como forma inicial el juego se cae al cargar (medido 2026-10-15). Por eso cada
// absorcion es un traje extra de Super Bu con el modelo del juego del Bu absorbido (traje.toml con "juego:N", mods de
// mod center hd/campanas/trajes_bu/): se elige en la seleccion como cualquier traje y el 1.o es el Bu de siempre.
struct Absorcion {
  const char* carpeta;   // mod del traje ("" = el traje normal)
  Texto nombre;
};
const Absorcion kAbsorciones[] = {{"", {"Súper Buu", "Super Buu"}},
                                  {"bu_absorbido_piccolo", {"Buu (Piccolo absorbido)", "Buu (Piccolo absorbed)"}},
                                  {"bu_absorbido_gotenks", {"Buu (Gotenks absorbido)", "Buu (Gotenks absorbed)"}},
                                  {"bu_absorbido_gohan", {"Buu (Gohan absorbido)", "Buu (Gohan absorbed)"}}};
constexpr int kNAbsorciones = int(std::size(kAbsorciones));
int TrajeBu(int k) { return k <= 0 ? 0 : TrajeExtra(kSuperBu, kAbsorciones[k].carpeta); }
constexpr int kFormaGotenSsj = 1, kFormaGohanDefinitivo = 3, kFormaGokuSsj3 = 4;   // tabla de formas (medida)

// --- Misiones del Dragon de Infinite World (ficha 02 C, ronda 3) ---
// Las 96 misiones de la tabla del ELF de la copia del jugador (pasarela_iw.cpp: jugador, rival, escenario, tiempo y
// condicion) con su titulo y texto de DATA_USA (entrada 131 + numero). "Endure": la vida minima de IW esta sin
// descifrar. El campo +0x04 de la tabla guarda barras x1000; `nivel` fija el umbral del reto (ver PasoIW, abajo).
std::mutex g_iw_mu;
std::shared_ptr<const DatosIW> g_iw;
std::vector<MisionTablaIW> g_iw_tabla;   // con g_iw_mu; se rellena junto con g_iw
std::atomic<bool> g_iw_leyendo{false};
std::atomic<uint32_t> g_iw_gen{0};
std::shared_ptr<const DragonMissionIW> g_dm;   // con g_iw_mu: mapa, iconos y piezas de Dragon Mission (P1)
std::shared_ptr<const DatosIW> IW() {
  std::lock_guard<std::mutex> lk(g_iw_mu);
  return g_iw;
}
std::shared_ptr<const DragonMissionIW> DM() {
  std::lock_guard<std::mutex> lk(g_iw_mu);
  return g_dm;
}
void LeerIW() {   // en un hilo; una vez (o otra vez si fallo)
  if (IW() || g_iw_leyendo.exchange(true)) return;
  std::thread([] {
    auto d = std::make_shared<DatosIW>();
    std::string error;
    const auto ruta = BuscarIW();
    std::vector<MisionTablaIW> tabla = ruta.empty() ? std::vector<MisionTablaIW>() : LeerTablaIW(ruta, error);
    std::vector<int> numeros;
    for (const auto& m : tabla) {
      numeros.push_back(m.numero - 1);
      REXLOG_INFO("dbz3 misiones: IW mision {}: condicion {}, jugador {} (forma {}) contra {} (forma {}), escenario {} "
                  "(mapa {}), tiempo {}", m.numero, m.condicion, m.jugador, m.forma1, m.rival, m.forma2, m.escenario,
                  MapaIW(m.escenario), m.tiempo);
    }
    const bool ok = !tabla.empty() && LeerMisionesIW(ruta, numeros, *d, error);
    auto dm = std::make_shared<DragonMissionIW>();
    std::string error_dm;
    const bool ok_dm = ok && LeerDragonMission(ruta, *dm, error_dm);
    REXLOG_INFO("dbz3 misiones: Dragon Mission: {}", ok_dm ? std::to_string(dm->casillas.size()) + " casillas, " +
                                                                std::to_string(dm->iconos.size()) + " iconos"
                                                          : error_dm);
    if (ok) {
      std::lock_guard<std::mutex> lk(g_iw_mu);
      g_iw = d;
      g_iw_tabla = std::move(tabla);
      if (ok_dm) g_dm = dm;
      ++g_iw_gen;
    }
    int imagenes = 0;
    for (const auto& mi : d->misiones) imagenes += (mi.titulo ? 1 : 0) + (mi.texto ? 1 : 0);
    REXLOG_INFO("dbz3 misiones: Infinite World {}: {}", ruta.empty() ? std::string("no esta") : ruta.filename().string(),
                ok ? std::to_string(d->misiones.size()) + " misiones, " + std::to_string(imagenes) + " imagenes" : error);
    g_iw_leyendo = false;
  }).detach();
}
// Por que una mision de IW no se juega en B3 (nullptr = jugable).
constexpr int kMisionesDM = 96;   // 97-201: Fighter's Road
int g_iw_luchador = 0;           // Fighter's Road: el luchador elegido (B3)
// El aviso dice a quien falta y como conseguirlo: la receta del Kit lo crea desde la copia de IW del jugador (Nova's Mods
// solo reparte recetas y retoques, nunca modelos de IW). Cadenas guardadas: el puntero vive lo que el juego.
const char* FaltaIW(int id_iw) {
  static const std::pair<int, const char*> kNombre[] = {{44, "Goku GT"}, {45, "Baby"}, {46, "Super 17"}, {47, "Janemba"},
                                                         {48, "Pikkon"}, {54, "Vegeta GT"}, {55, "Gran Saiyaman 2"},
                                                         {56, "Pan"}, {70, "Gogeta SS4"}};
  static std::mutex mu;
  static std::map<int, std::string> hechas;
  std::lock_guard<std::mutex> lk(mu);
  auto it = hechas.find(id_iw);
  if (it == hechas.end()) {
    const char* n = "?";
    for (const auto& [id, nombre] : kNombre)
      if (id == id_iw) n = nombre;
    char buf[256];
    std::snprintf(buf, sizeof(buf),
                  T::T("Necesita a %s: lanzador > Nova's Mods > Pack Infinite World > Instalar todos (usa tu ISO de IW, "
                       "elegida en Juego > Elegir ISO)",
                       "Needs %s: launcher > Nova's Mods > Infinite World pack > Install all (uses your IW ISO, "
                       "picked in Game > Pick ISO)"),
                  n);
    it = hechas.emplace(id_iw, buf).first;
  }
  return it->second.c_str();
}
// DATA_ENG 136. IW usa RollAndEvadeForward/Back/Left/Right (0x3E-0x41).
const char* AvisoEntreno5() {
  return T::T("Entrenamiento No.5 (3 veces: voltereta con G antes de tocar el suelo y voltereta con dirección): IW "
              "usa las acciones 0x3E-0x41; en B3 HD no se ha medido ninguna voltereta voluntaria (al caer salen "
              "22 → 33/0x090 → 34/0x12D → 18/19, la recuperación automática). Sin portar.",
              "Training No.5 (3 times: roll with G before landing and a directional roll): IW uses actions "
              "0x3E-0x41; no voluntary roll has been measured in Budokai 3 HD (on landing it plays 22 → 33/0x090 "
              "→ 34/0x12D → 18/19, the automatic recovery). Not ported.");
}
constexpr int kEntrenoObjetoBurla = 8, kEntrenoPersecuciones = 9, kEntrenoCarrera = 10;
const char* MotivoIW(const MisionTablaIW& t) {
  if (t.numero > kMisionesDM)   // Fighter's Road: el jugador es el elegido; solo cuenta el rival
    return IWaB3(t.rival) < 0 ? FaltaIW(t.rival) : nullptr;
  // Entrenamientos de mandos: 1 (30 golpes), 2 (guardia/esquiva/teletransporte), 4 (agarres), 6 (solo ki), 8 (Aura
  // Burning + 3 Dragon Rush, VigilarEntrenoIW(6): los 3 Dragon Rush se cuentan con el código 0x400-0x43F medido) y 9
  // (transformarse) se juegan. La 5 ofrece una adaptación opcional. Los entrenamientos 3, 7 y 10 usan las acciones nativas de B3.
  // DBZ3_R1_TRAZA permite abrir la misión 5 para medir con la sonda.
  if (t.condicion == -1 && t.numero == 5 && !REXCVAR_GET(dbz3_iw_entreno5) &&
      !std::getenv("DBZ3_R1_TRAZA"))
    return AvisoEntreno5();
  if (t.condicion < -1 || t.condicion > 3) return T::T("regla de IW sin descifrar", "IW rule not decoded");
  // R9 (cuarta y quinta vuelta): las definitivas de IW van sobre el guion del donante (roster_build iw_guion_donante,
  // IW_TECNICAS_DONANTE para Baby); Goku GT, Baby, Vegeta GT y Pan pasan combates con definitivas.
  if (IWaB3(t.jugador) < 0) return FaltaIW(t.jugador);
  if (IWaB3(t.rival) < 0) return FaltaIW(t.rival);
  return nullptr;
}
// Combate de una mision jugable de IW con las reglas de su condicion; `regla` = la condicion en el idioma del juego.
Paso PasoIW(const MisionTablaIW& t, std::string& regla) {
  char txt[256];
  if (t.numero > kMisionesDM) {   // Fighter's Road: combates seguidos con el luchador elegido (K.O.)
    std::snprintf(txt, sizeof(txt), T::T("Fighter's Road, combate %d de 105: deja K.O. al rival.",
                                         "Fighter's Road, battle %d of 105: knock out your opponent."),
                  t.numero - kMisionesDM);
  } else if (t.condicion == -1 && t.numero == 2) {   // "Training No.2" (DATA_USA 133): guardia, esquiva, teletransporte
    std::snprintf(txt, sizeof(txt), "%s", T::T("Para 5 golpes (G), esquiva 5 (G justo al golpe) y teletranspórtate 5 (G + izquierda/derecha justo al golpe) en 180 s.",
                                               "Guard 5 attacks (G), dodge 5 (G right at the hit) and teleport 5 times (G + left/right at the hit) in 180 s."));
  } else if (t.condicion == -1 && t.numero == 5 && REXCVAR_GET(dbz3_iw_entreno5)) {
    std::snprintf(txt, sizeof(txt), "%s", T::T("Pulsa G justo antes de tocar el suelo. Haz 3 recuperaciones sin dirección y 3 con dirección en 180 s.",
                                              "Tap G just before landing. Recover 3 times without a direction and 3 with a direction in 180 s."));
  } else if (t.condicion == -1 && t.numero == 3) {
    std::snprintf(txt, sizeof(txt), "%s",
                  T::T("Expulsa con P+K y encadena tres golpes de persecución con E. Completa tres series.",
                       "Use P+K to launch and chain three pursuit hits with E. Complete three sequences."));
  } else if (t.condicion == -1 && t.numero == 7) {
    std::snprintf(txt, sizeof(txt), "%s",
                  T::T("Toca dos veces hacia el rival y pulsa P, K, E o P+K durante la carrera. Encadena cinco ataques en 180 s.",
                       "Tap toward the opponent twice, then press P, K, E or P+K during the dash. Chain five attacks in 180 seconds."));
  } else if (t.condicion == -1 && t.numero == 10) {
    std::snprintf(txt, sizeof(txt), "%s",
                  T::T("Mantén G y toca abajo dos veces para usar el objeto. Repite el gesto para hacer tres burlas y derrota al rival en 180 s.",
                       "Hold G and tap down twice to use the item. Repeat the input for three taunts and defeat your opponent in 180 seconds."));
  } else if (t.condicion == -1 && t.numero == 4) {   // "Training No.4" (DATA_USA 135): agarres (VigilarEntrenoIW)
    std::snprintf(txt, sizeof(txt), "%s", T::T("Haz 3 agarres (P + G junto al rival) en 180 s.",
                                               "Perform 3 throws (P + G next to your opponent) in 180 s."));
  } else if (t.condicion == -1 && t.numero == 8) {   // "Training No.8" (DATA_USA 139): Aura Burning = modo hiper de B3
    std::snprintf(txt, sizeof(txt), "%s", T::T("Entra en modo híper (P + K + G + E) y haz 3 Dragon Rush en 180 s.",
                                               "Enter Hyper Mode (P + K + G + E) and perform 3 Dragon Rushes in 180 s."));
  } else if (t.condicion == -1 && t.numero == 6) {   // "Training No.6" (DATA_USA 137): solo ki, super y definitiva
    std::snprintf(txt, sizeof(txt), "%s", T::T("Solo valen las bolas de ki, los súper ataques y la definitiva: deja K.O. al rival en 180 s.",
                                               "Only Ki blasts, Super and Ultimate attacks count: knock out your opponent in 180 s."));
  } else if (t.condicion == -1 && t.numero == 9) {   // "Training No.9" (DATA_USA 140): transformarse y ganar
    std::snprintf(txt, sizeof(txt), "%s", T::T("Transfórmate (Kaioken) con 2 barras de ki o más y deja K.O. al rival en 180 s.",
                                               "Transform (Kaioken) with 2 or more Ki bars and knock out your opponent in 180 s."));
  } else if (t.condicion == -1) {   // "Training No.1": 30 golpes basicos en 180 s
    std::snprintf(txt, sizeof(txt), "%s", T::T("Da 30 golpes básicos (P y K) antes de que pasen 180 segundos.",
                                               "Land 30 basic attacks (P and K) before 180 seconds are up."));
  } else if (t.condicion == 0) {
    std::snprintf(txt, sizeof(txt), "%s", T::T("Deja K.O. al rival. No hay límite de tiempo.",
                                               "Knock out your opponent. There is no time limit."));
  } else if (t.condicion == 1) {
    std::snprintf(txt, sizeof(txt), T::T("Baja la vida del rival o aguanta sin caer hasta que acabe el tiempo (%d s).",
                                         "Wear your opponent down or hold out until time runs out (%d s)."),
                  t.tiempo);
  } else if (t.condicion == 2) {
    std::snprintf(txt, sizeof(txt), "%s", T::T("Deja que el rival te gane: que te saque del ring.",
                                               "Let your opponent win: get knocked out of the ring."));
  } else {
    std::snprintf(txt, sizeof(txt), T::T("No ataques y acaba los %d segundos con 1000 de vida o más.",
                                         "Don't attack and finish the %d seconds with 1000 health or more."),
                  t.tiempo);
  }
  regla = t.numero > kMisionesDM ? std::string(txt)
                                 : std::string(T::T("Misión ", "Mission ")) + std::to_string(t.numero) + ": " + txt;
  Paso x;
  x.tipo = kCombate;
  x.jugador = t.numero > kMisionesDM ? g_iw_luchador : IWaB3(t.jugador);
  x.rival = IWaB3(t.rival);
  if (t.numero <= kMisionesDM) {
    // s7 06: fusion nativa de B3 (0 si no lo es). DS135: si no es fusion, +0x16/+0x3C son la VARIANTE de modelo de IW
    // (tabla 0x3d0000, otra que la forma de char372) y su equivalente seguro en B3 es la forma de serie (0); se pasa
    // por la tabla para que el dato quede conectado y en el registro (no se inventa forma).
    x.forma1 = FormaFusionIW(t.jugador) ? FormaFusionIW(t.jugador) : VarianteB3IW(t.jugador, t.forma1);
    x.forma2 = FormaFusionIW(t.rival) ? FormaFusionIW(t.rival) : VarianteB3IW(t.rival, t.forma2);
    // CIERRE34 lote E: misiones que en IW empiezan transformadas (APOYO34/B variantes.tsv, vistas en video). Indice de
    // forma de B3: Goku SSJ 2 y SSJ2 3, Vegeta SSJ 1, Goku GT importado de IW SSJ4 3. El Buuhan de la 69 es un traje.
    switch (t.numero) {
      case 38: x.forma1 = 2; break;
      case 49: x.forma1 = 1; break;
      case 63: x.forma1 = 3; break;
      case 69: x.reglas.traje_rival = std::max(0, TrajeBu(3)); break;
      case 76: x.forma1 = 3; break;
    }
  }
  x.mapa = MapaIW(t.escenario);
  x.texto = {"Misión de Infinite World.", "Infinite World mission."};
  x.informe = t.numero - 1;
  x.tiempo = t.tiempo;   // -1 = sin limite
  if (t.condicion == -1 && t.numero == 2) {   // Training No.2: VigilarEntreno2 cuenta y, al cumplir, K.O. (Success)
    x.tiempo = std::getenv("DBZ3_R1_ENTRENO2_TIEMPO") ? std::atoi(std::getenv("DBZ3_R1_ENTRENO2_TIEMPO")) : 180;   // prueba
    x.reglas.nivel_com = 1;   // que ataque
    x.iw = 4;
  } else if (t.condicion == -1 && t.numero == 5 && REXCVAR_GET(dbz3_iw_entreno5)) {
    x.tiempo = 180;
    x.reglas.nivel_com = 2;
    x.iw = 7;
  } else if (t.condicion == -1 && (t.numero == 4 || t.numero == 8)) {   // Training No.4 / No.8: VigilarEntrenoIW
    x.tiempo = 180;
    x.reglas.nivel_com = 0;
    x.iw = t.numero == 4 ? 5 : 6;
  } else if (t.condicion == -1 && t.numero == 6) {   // Training No.6 (ficha DATA_USA 137): límite 180 s; B3 no tiene regla
    x.tiempo = 180;                           // para prohibir ataques básicos; Reglas::solo_ki reduce su daño al 25 %.
    x.reglas.nivel_com = 0;
    x.reglas.solo_ki = true;
  } else if (t.condicion == -1 && t.numero == 9) {   // Training No.9: gana si se transformo (VigilarFormaIW)
    x.tiempo = 180;
    x.reglas.nivel_com = 0;
    x.iw = 3;
  } else if (t.condicion == -1 && t.numero == 3) {
    x.reglas.nivel_com = 0;
    x.iw = kEntrenoPersecuciones;
  } else if (t.condicion == -1 && t.numero == 7) {
    x.reglas.nivel_com = 0;
    x.iw = kEntrenoCarrera;
  } else if (t.condicion == -1 && t.numero == 10) {
    x.iw = kEntrenoObjetoBurla;
  } else if (t.condicion == -1 && t.numero <= kMisionesDM) {
    x.tiempo = 180;
    x.reglas.golpes = 30;
    x.reglas.nivel_com = 0;
  } else if (t.condicion == 1) {   // "Fight": KO o aguantar el tiempo con la vida del nivel (+0x04 = barras x1000)
    x.iw = 1;
    x.vida_minima = t.nivel > 0 ? t.nivel * 1000 : 1000;
  } else if (t.condicion == 2) {
    x.iw = 2;
  } else if (t.condicion == 3) {
    x.reglas.sin_atacar = true;
    x.reglas.nivel_com = 0;   // COM Novato (mgr+35573: 0); la condición Endure fija el umbral de vida
    x.vida_minima = t.nivel > 0 ? t.nivel * 1000 : 3000;   // +0x04 son barras x1000; valor por defecto = 3000
  }
  return x;
}

// --- Tablero: Dragon World de B2 (pasarela_b2.cpp lee la ISO, lo dibuja y aplica sus reglas) ---

// ---- Estado (g_mu) ----
enum Fase : int { kNada = 0, kMenu, kPantalla, kLuchando, kPerdido, kTableroF, kMapaIW, kNaveF, kMenuB2, kContenidosF };
const char* const kFaseNombre[] = {"nada", "menu", "pantalla", "combate", "perdido", "tablero", "mapa de IW", "nave", "menu principal B2",
                                   "contents de B1"};
int g_cursor_b2 = 6;   // el original conserva la fila de la Nave al volver (FUN_0023F980)
bool g_desde_menu_b2 = false;

std::mutex g_mu;
int g_fase = kNada, g_modo = 0, g_cursor = 0, g_intentos = 0;
std::vector<Paso> g_pasos;
int g_paso = 0;
uint64_t g_cambio = 0;

// ---- Pantalla "Contents" de la historia de B1 (3 sagas, 29 capitulos) ----
// Arte (fondo, logos, titulos, miniaturas): DATA_<idioma>.AFS entrada 920 (#AMT) de la ISO de B1 del jugador, leido en
// marcha; nunca se reparte. Los titulos de capitulo son imagenes (3 bloques de lineas de 32 px, uno por saga).
// Capitulo -> combates: PROVISIONAL (por el argumento de cada capitulo, aun sin cruzar con la tabla del ELF de B1);
// numeros de registro de la tabla de la historia (1 = el primero; ver studies 5/ENTREGAS/R23/ESTUDIO_HISTORIA_B1.md).
constexpr int kEntContents = 920, kSagasB1 = 3, kCapsB1 = 29;
constexpr int kCapsSaga[kSagasB1] = {7, 10, 12}, kCapsBase[kSagasB1] = {0, 7, 17};
constexpr int kRegsCap[kCapsB1][3] = {
    // Saiyan
    {1, 0, 0}, {2, 6, 0}, {7, 0, 0}, {3, 0, 0}, {4, 0, 0}, {5, 0, 0}, {4, 0, 0},
    // Namekian
    {0, 0, 0}, {13, 0, 0}, {8, 0, 0}, {14, 0, 0}, {15, 16, 0}, {9, 0, 0}, {10, 0, 0}, {11, 0, 0}, {12, 0, 0}, {20, 0, 0},
    // Android
    {22, 0, 0}, {27, 0, 0}, {28, 0, 0}, {21, 0, 0}, {29, 0, 0}, {30, 0, 0}, {23, 0, 0}, {24, 0, 0}, {25, 0, 0}, {26, 0, 0},
    {31, 0, 0}, {32, 0, 0}};
bool g_b1_directo = false;       // prueba "directo": la saga de Vegeta de siempre, sin pasar por el Contents
int g_cont_saga = 0, g_cont_fila = 0, g_cont_scroll = 0;
int g_cap_actual = -1;           // capitulo en juego (global 0..28), -1 = ninguno
// D5: Namek 2..4, indices locales 1..3 (base cero).
bool PlanNamekD5(int c, const DatosB1& d);
std::vector<int> g_regs_cap;     // registros del capitulo en juego (vacio = la saga de Vegeta de siempre)
std::string ClaveCap(int saga) { return b1prog::ClaveAbiertos(saga); }
static_assert(b1prog::kCaps == kCapsB1 && b1prog::kSagas == kSagasB1, "historia_b1_progreso.h desfasado");
static_assert(b1prog::kCapsSaga[0] == kCapsSaga[0] && b1prog::kCapsSaga[1] == kCapsSaga[1] && b1prog::kCapsSaga[2] == kCapsSaga[2] &&
              b1prog::kBase[1] == kCapsBase[1] && b1prog::kBase[2] == kCapsBase[2], "historia_b1_progreso.h desfasado");

struct ArteContents {
  std::mutex mu;
  std::atomic<int> estado{0};   // 0 sin leer, 1 leyendo, 2 listo, 3 sin arte (sin ISO o entrada no valida)
  std::vector<Imagen> img;
  std::vector<std::unique_ptr<rex::ui::ImmediateTexture>> tex;
  std::vector<S::Pic> pic;
};
ArteContents g_arte;
ArteContents g_laminas_b1;

void LeerArteContents() {   // en un hilo; una vez
  int esperado = 0;
  if (!g_arte.estado.compare_exchange_strong(esperado, 1)) return;
  // dsREV: ruta de la ISO e idioma se copian aqui (hilo de UI) y no se leen desde el hilo suelto.
  std::thread([iso = IsoPs2(0), lc = std::string(T::LangCode())] {
    std::vector<Imagen> img;
    if (!iso.empty()) {
      const char* afs = lc == "es" ? "DATA_SP.AFS" : lc == "fr" ? "DATA_FR.AFS" : lc == "de" ? "DATA_GE.AFS"
                        : lc == "it" ? "DATA_IT.AFS" : "DATA_EN.AFS";
      for (const char* nombre : {afs, "DATA_EN.AFS"}) {
        AfsPs2 a;
        if (!a.Abrir(iso, nombre)) continue;
        const std::vector<uint8_t> amt = a.Entrada(kEntContents);
        const int n = CuantasAmt(amt);
        if (n < 50) continue;
        for (int j = 0; j < n; ++j) img.push_back(TexturaAmt(amt, j));
        if (REXCVAR_GET(dbz3_historia_b1_cine) && std::string_view(nombre) == "DATA_SP.AFS" && img.size() > 17)
          cine1910::ExpandirContentsCap1Es(img[17]);
        break;
      }
    }
    std::lock_guard<std::mutex> lk(g_arte.mu);
    g_arte.tex.clear();
    g_arte.pic.assign(img.size(), S::Pic{});
    g_arte.tex.resize(img.size());
    g_arte.img = std::move(img);
    REXLOG_INFO("dbz3 misiones: contents: arte {} ({} texturas)", g_arte.img.empty() ? "no disponible" : "leido", g_arte.img.size());
    g_arte.estado = g_arte.img.empty() ? 3 : 2;
  }).detach();
}
int PrepLaminasB1(int cap, bool prologo) {   // al entrar desde Contents, con g_mu
  const auto iso = IsoPs2(0);
  if (iso.empty()) return 0;
  const char* local = cine1910::BancoPal(dbz3::settings::Language());
  for (const char* banco : {local, "DATA_EN.AFS"}) {
    AfsPs2 afs;
    if (!afs.Abrir(iso, banco)) continue;
    const auto titulo = afs.Entrada(2376 + cap);   // titulos PAL comprobados por los SPX 2457..2485
    if (CuantasAmt(titulo) != 1) continue;
    std::vector<Imagen> img;
    if (prologo) {
      // AMB 1909, hijo 58: tipo 2/sub 1, sprite 0, en los cinco idiomas PAL.
      const auto subtitulos = HijoAmb(afs.Entrada(1909), 58);
      if (CuantasAmt(subtitulos) < 8) continue;
      for (int i = 0; i < 8; ++i) img.push_back(TexturaAmt(subtitulos, i));
    }
    img.push_back(TexturaAmt(titulo, 0));
    if (REXCVAR_GET(dbz3_historia_b1_cine) && cap == 0 && std::string_view(banco) == "DATA_SP.AFS") {
      const auto t3 = afs.Entrada(2378);
      if (CuantasAmt(t3) == 1) cine1910::ExpandirTituloCap1Es(img.back(), TexturaAmt(t3, 0));
    }
    if (std::any_of(img.begin(), img.end(), [](const auto& im) { return !im; })) continue;
    std::lock_guard<std::mutex> lk(g_laminas_b1.mu);
    g_laminas_b1.tex.clear();
    g_laminas_b1.pic.assign(img.size(), S::Pic{});
    g_laminas_b1.tex.resize(img.size());
    g_laminas_b1.img = std::move(img);
    g_laminas_b1.estado = 2;
    REXLOG_INFO("dbz3 misiones: historia B1: capitulo {} laminas {} ({})", cap + 1, g_laminas_b1.img.size(), banco);
    return int(g_laminas_b1.img.size());
  }
  return 0;
}

S::Pic ArteTex(int k, ArteContents& arte = g_arte) {
  auto& g_arte = arte;
  if (g_arte.estado.load() != 2) return {};
  std::lock_guard<std::mutex> lk(g_arte.mu);
  if (k < 0 || k >= int(g_arte.img.size())) return {};
  if (g_arte.pic[size_t(k)].tex) return g_arte.pic[size_t(k)];
  const Imagen& im = g_arte.img[size_t(k)];
  auto* drawer = dbz3::launcher::PreviewDrawer();
  if (!im || !drawer) return {};
  g_arte.tex[size_t(k)] = drawer->CreateTexture(uint32_t(im.w), uint32_t(im.h), rex::ui::ImmediateTextureFilter::kLinear,
                                                false, im.rgba.data());
  if (!g_arte.tex[size_t(k)]) return {};
  S::Pic p;
  p.tex = reinterpret_cast<ImTextureID>(g_arte.tex[size_t(k)].get());
  p.w = float(im.w);
  p.h = float(im.h);
  g_arte.pic[size_t(k)] = p;
  return p;
}
std::atomic<int> g_fase_pub{kNada};
std::atomic<bool> g_auto{false};
// marcador del reto en el combate (IW): 0 nada, 1 golpes (g_hud_golpes de g_hud_meta), 2 aguantar sin atacar
std::atomic<int> g_hud_tipo{0}, g_hud_meta{0}, g_hud_golpes{0};
std::atomic<bool> g_panel{false};
// tablero: vida que le queda al del jugador en el combate pedido (0 = llena)
int g_vida = 0;
int g_b1_vida = 0, g_b1_ki = -1;   // historia B1: lo que le quedo al ganar el combate anterior del capitulo
int g_nave_prueba = -1;   // prueba de la nave en curso (CombateNave c[5])
// B2-09: NaveReviveRival() lo llama el hilo del juego en cada golpe que hace dano (sub_8211A5A8) y en Tick; alli no
// se puede tomar g_mu (bloquearia el combate mientras el UI dibuja). Este atomico es la copia lista para leer.
std::atomic<bool> g_nave_revive{false};
void ActualizarReviveNave() { g_nave_revive = (g_modo == kNave && g_nave_prueba == 0 && g_fase == kLuchando); }
bool g_nave_armada = false;      // el fin del combate de la prueba I ya encadeno el siguiente (gancho sub_820FE9B0)
bool g_nave_encadenada = false;  // el combate de la nave lo pidio la cadena: Lanzar no vuelve a pedirlo
// Bu
int g_absorbidos = 1;    // bit por absorcion (la 0, Super Bu, siempre)
int g_forma_bu = 0;

std::atomic<bool> g_pausa_mision_iw{false};

void Publicar(int fase) {   // con g_mu
  if (fase != g_fase || fase == kPantalla) {
    std::string que;
    if (fase == kPantalla && g_paso < int(g_pasos.size())) {
      const Paso& p = g_pasos[size_t(g_paso)];
      que = p.tipo == kCharla ? " (charla)" : p.tipo == kCombate ? " (combate)" : p.tipo == kEleccion ? " (eleccion)"
            : p.tipo == kInforme ? " (informe)" : " (final)";
    }
    REXLOG_INFO("dbz3 misiones: {} paso {}/{}{}: {}", g_fase == kNada && fase == kMenu ? "menu" : kClaves[g_modo],
                g_paso + 1, g_pasos.size(), que, kFaseNombre[fase]);
  }
  g_fase = fase;
  g_pausa_mision_iw = fase == kLuchando && g_modo == kIW && g_paso >= 0 &&
      g_paso < int(g_pasos.size()) && g_pasos[size_t(g_paso)].informe >= 0;
  g_fase_pub = fase;
  ActualizarReviveNave();
  ++g_cambio;
}

// Disponible y por que no (para el menu).
bool Listo(int m, std::string* motivo) {
  auto no = [&](const char* es, const char* en) {
    if (motivo) *motivo = T::T(es, en);
    return false;
  };
  if (m == kSagaB1) {
    if (!HistoriaB1Activa()) return false;
    const auto d = DatosLeidos();
    if (!d && LeyendoDatosB1() && !IsoPs2(0).empty())
      return no("Leyendo tu ISO de Budokai 1...", "Reading your Budokai 1 ISO...");
    if (!d) return no("Necesita tu copia de Dragon Ball Z Budokai (PS2).",
                      "Needs your copy of Dragon Ball Z Budokai (PS2).");
    if (!g_b1_directo) {   // Contents: basta la ISO (cada capitulo comprueba sus luchadores)
      if (d->historia.empty()) return no("Tu ISO de Budokai 1 no trae la historia.", "Your Budokai 1 ISO has no story.");
    } else {
      if (HiloSaga(*d).empty()) return no("Tu ISO de Budokai 1 no trae la historia de Namek.", "Your Budokai 1 ISO has no Namek story.");
      if (IdPort("b1", std::to_string(kZarbonB1)) < 0)
        return no("Importa a Zarbon de Budokai 1 con el Mod Kit (Importar personaje > Budokai 1).",
                  "Import Zarbon from Budokai 1 with the Mod Kit (Import character > Budokai 1).");
    }
  }
  if (m == kNave && !nave::Disponible())
    return no("Necesita tu copia de Dragon Ball Z Budokai 2 (PS2).",
              "Needs your copy of Dragon Ball Z Budokai 2 (PS2).");
  if (m == kNave && !nave::Abierta())   // como en B2: se abre con un deseo a Shenron
    return no("Junta las 7 Bolas en el Dragon World y pídele a Shenron el portal de la nave de Babidi.",
              "Gather the 7 Dragon Balls in Dragon World and wish for the portal to Babidi's ship.");
  if (m == kTablero && !b2::Disponible())
    return no("Necesita tu copia de Dragon Ball Z Budokai 2 (PS2).",
              "Needs your copy of Dragon Ball Z Budokai 2 (PS2).");
  if (m == kBuu) {
    for (int k = 1; k < kNAbsorciones; ++k) {
      if (TrajeBu(k) < 0)
        return no("Instala los trajes de Buu absorbido (Mod Kit: mods de mod center hd/campanas/trajes_bu).",
                  "Install the absorbed Buu costumes (Mod Kit: mods in mod center hd/campanas/trajes_bu).");
    }
  }
  if (m == kIW && !IW()) {
    LeerIW();
    if (g_iw_leyendo.load())   // disco lento: la copia se esta leyendo, no falta
      return no("Leyendo tu copia de Infinite World...", "Reading your copy of Infinite World...");
    return no("Necesita tu copia de Dragon Ball Z Infinite World (PS2).",
              "Needs your copy of Dragon Ball Z Infinite World (PS2).");
  }
  if (m == kGotenks && IdGotenksGordo() < 0)
    return no("Importa a Gotenks gordo de Budokai 2 con el Mod Kit (Importar personaje > Budokai 2).",
              "Import Fat Gotenks from Budokai 2 with the Mod Kit (Import character > Budokai 2).");
  if (motivo) motivo->clear();
  return true;
}

const Texto kTitulos[kModos] = {{"Historia de Budokai 1 - BETA", "Budokai 1 Story - BETA"},
                                {"Dragon World (Budokai 2)", "Dragon World (Budokai 2)"},
                                {"¡Fusión fallida! (Gotenks gordo)", "Failed fusion! (Fat Gotenks)"},
                                {"Las absorciones de Súper Buu", "Super Buu's absorptions"},
                                {"Historia de Infinite World", "Infinite World Story"},
                                {"Nave de Babidi (Budokai 2) - BETA", "Babidi's Spaceship (Budokai 2) - BETA"}};
const Texto kAyudas[kModos] = {
    {"La historia de tu copia de Budokai 1, capitulo a capitulo. Las escenas necesitan la version europea.",
     "The story from your copy of Budokai 1, chapter by chapter. Cutscenes need the European version."},
    {"El tablero de Budokai 2 de tu copia: mueve a Goku y a su compañero casilla a casilla, busca objetos y lucha al tocar a un rival.",
     "The Budokai 2 board from your copy: move Goku and his partner space by space, search for items and fight when you touch a rival."},
    {"Una misión nueva: la fusión sale mal, pero la Tierra no puede esperar.",
     "A new mission: the fusion goes wrong, but the Earth can't wait."},
    {"Buu absorbe a quien vence. Antes de cada combate, elige con qué absorción luchar.",
     "Buu absorbs whoever he beats. Before each fight, choose which absorption to fight with."},
    {"El modo historia de tu copia de Infinite World: recorre el mapa y revive las sagas entre combates y minijuegos.",
     "The story mode from your copy of Infinite World: explore the map and relive the sagas through fights and minigames."},
    {"Las 4 pruebas de la nave de Budokai 2: gana Kili y consigue los premios de Babidi.",
     "The 4 trials of the Budokai 2 ship: earn Kili and get Babidi's prizes."}};

// Pasos lineales de cada modo (el tablero arma los suyos al llegar a una casilla).
std::vector<Paso> PasosDe(int m) {
  std::vector<Paso> p;
  auto charla = [&](int quien, bool der, Texto t) {
    Paso x;
    x.tipo = kCharla;
    x.quien = quien;
    x.derecha = der;
    x.texto = t;
    p.push_back(x);
  };
  auto combate = [&](int j, int f1, int r, int f2, int mapa, Texto aviso) {
    Paso x;
    x.tipo = kCombate;
    x.jugador = j;
    x.forma1 = f1;
    x.rival = r;
    x.forma2 = f2;
    x.mapa = mapa;
    x.texto = aviso;
    p.push_back(x);
    return &p.back();
  };
  auto final = [&](int quien, Texto t) {
    Paso x;
    x.tipo = kFinal;
    x.quien = quien;
    x.texto = t;
    p.push_back(x);
  };
  if (m == kSagaB1) {
    const auto d = DatosLeidos();
    if (!d) return p;
    const bool namek_d5 = PlanNamekD5(g_cap_actual, *d);
    std::vector<CombateB1> lista;
    if (g_regs_cap.empty()) {
      lista = HiloSaga(*d);
    } else {   // capitulo del Contents: sus registros (los que tienen luchador en B3)
      for (int rg : g_regs_cap)
        if (rg >= 1 && rg <= int(d->historia.size())) {
          const CombateB1& c = d->historia[size_t(rg - 1)];
          if (LuchadorB1(c.jugador_b1) >= 0 && LuchadorB1(c.rival_b1) >= 0) lista.push_back(c);
          else REXLOG_WARN("dbz3 misiones: contents: registro {} sin luchador de B3 (jugador {} rival {}): se salta", rg, c.jugador_b1, c.rival_b1);
        }
    }
    for (const CombateB1& c : lista) {
      const int j = LuchadorB1(c.jugador_b1), r = LuchadorB1(c.rival_b1);
      for (const auto& f : kFrasesSaga) {
        if (f.rival_b1 != c.rival_b1 || (f.forma_b1 >= 0 && f.forma_b1 != c.forma)) continue;
        charla(j, false, f.jugador);
        charla(r, true, f.rival);
      }
      for (int v = 0; v < std::max(1, c.cantidad); ++v) {   // Cell Jr.: rivales seguidos
        Paso* x = combate(j, FormaB3(j, c.forma_jugador), r, FormaB3(r, c.forma), 0, {});
        x->mapa = -1;   // el escenario de B1 (EscenarioB3 con su nombre)
        x->texto_propio = c.escenario_nombre;
        x->tiempo = c.tiempo > 0 ? (c.tiempo + 30) / 60 : c.tiempo == -1 ? -1 : 0;
        x->vida2 = c.vida_rival > 0 && c.vida_rival != 3000 ? c.vida_rival : 0;
        x->reglas.ki_rival = float(c.ki_rival) / 100.0f;
        // vida y ki iniciales del registro, en todos los capitulos (antes solo en Namek)
        if (c.vida_jugador > 0 && c.vida_jugador < 3000) x->vida1_b1 = -c.vida_jugador;
        if (c.ki_jugador > 0 && c.ki_jugador != 0xFFFF) x->reglas.ki_jugador = float(c.ki_jugador) / 100.0f;
        x->arrastra_vida_b1 = c.arrastra_vida || v > 0;
        x->arrastra_ki_b1 = c.ki_jugador == 0xFFFF || v > 0;
        x->musica_b1 = c.musica;   // CIERRE34 lote D
      }
    }
    if (g_regs_cap.empty())
      final(kVegeta, {"¡Kakarotto! Esto no ha terminado. El único que derrotará a Freezer seré yo...",
                      "Kakarot! This isn't over. I'm the only one who will defeat Frieza..."});
  } else if (m == kGotenks) {
    const int fat = IdGotenksGordo();
    charla(kPiccolo, true, {"¡Os habéis equivocado de postura! ¡Los dedos no se tocaban!",
                            "You got the pose wrong! Your fingers weren't touching!"});
    charla(fat, false, {"¡Uf, uf...! ¡Da igual! ¡Con este cuerpo también vamos a ganar a Buu!",
                        "Huff, huff...! Who cares! We'll beat Buu even with this body!"});
    combate(fat, 0, kMajinBu, 0, kMapaCiudad, {"¡Gotenks gordo contra Majin Buu en la ciudad!",
                                               "Fat Gotenks versus Majin Buu in the city!"});
    charla(kPiccolo, true, {"No me lo puedo creer... ¡Está aguantando! Pero Buu ha cambiado...",
                            "I can't believe it... He's holding on! But Buu has changed..."});
    charla(kSuperBu, true, {"Ji, ji. Buu quiere jugar con el gordito en la sala del tiempo.",
                            "Hee hee. Buu wants to play with the chubby one in the time chamber."});
    combate(fat, 0, kSuperBu, 0, kMapaCamara, {"¡Aguanta en la sala del espíritu y del tiempo!",
                                               "Hold on in the Hyperbolic Time Chamber!"});
    final(fat, {"¡Ja! ¡La fusión perfecta es para los flojos! ...Ahora la repetimos bien, ¿vale, Piccolo?",
                "Ha! Perfect fusions are for wimps! ...We'll do it properly now, okay, Piccolo?"});
  } else if (m == kIW) {
    // Las 96 Misiones del Dragon en su orden: cada una, su ficha (titulo y texto de IW + reglas) y su combate; las
    // que no se pueden jugar en B3, una ficha "no disponible" por cada tramo seguido con el mismo motivo.
    std::vector<MisionTablaIW> tabla;
    {
      std::lock_guard<std::mutex> lk(g_iw_mu);
      tabla = g_iw_tabla;
    }
    // (sin el mapa de Dragon Mission: con el, Entrar va a DrawMapaIW y cada mision arma su combate con PasoIW)
    const char* por = nullptr;
    int desde = 0, hasta = 0;
    auto avisar = [&] {
      if (!por) return;
      Paso x;
      x.tipo = kInforme;
      x.informe = desde - 1;   // titulo y texto de IW de la primera del tramo
      x.texto_propio = (desde == hasta ? T::T("No disponible: misión ", "Not available: mission ") + std::to_string(desde)
                                       : T::T("No disponibles: misiones ", "Not available: missions ") +
                                             std::to_string(desde) + "-" + std::to_string(hasta)) +
                       " (" + por + ").";
      p.push_back(x);
      por = nullptr;
    };
    for (size_t i = 0; i < tabla.size() && tabla[i].numero <= kMisionesDM; ++i) {
      const MisionTablaIW& t = tabla[i];
      if (const char* no = MotivoIW(t)) {
        if (por && std::strcmp(por, no) == 0 && t.numero == hasta + 1) {
          hasta = t.numero;
          continue;
        }
        avisar();
        por = no;
        desde = hasta = t.numero;
        continue;
      }
      avisar();
      Paso in;
      in.tipo = kInforme;
      in.informe = int(i);
      const Paso x = PasoIW(t, in.texto_propio);
      p.push_back(in);
      p.push_back(x);
    }
    avisar();
    final(kGoku, {"¡Misiones del Dragón completadas! Así se lucha en Infinite World.",
                  "Dragon Missions complete! That's how you fight in Infinite World."});
  } else if (m == kBuu) {
    Paso e;
    e.tipo = kEleccion;
    charla(kSuperBu, false, {"Buu tiene hambre... ¡Buu se va a comer a los más fuertes de la Tierra!",
                             "Buu is hungry... Buu is going to eat the strongest on Earth!"});
    charla(kPiccolo, true, {"No te dejaré pasar, monstruo. ¡Aquí se acaba todo!", "I won't let you through, monster. This ends here!"});
    combate(kSuperBu, 0, kPiccolo, 0, kMapaCamara, {"Vence a Piccolo y Buu lo absorberá.", "Beat Piccolo and Buu will absorb him."})
        ->desbloquea = 1;
    p.push_back(e);
    charla(kGoten, true, {"¡Trunks, la fusión! ...¡Demasiado tarde, ya está aquí!", "Trunks, the fusion! ...Too late, he's here!"});
    combate(kSuperBu, 0, kGoten, kFormaGotenSsj, kMapaPradera, {"Vence a Goten y Buu absorberá a Gotenks.",
                                                                "Beat Goten and Buu will absorb Gotenks."})
        ->desbloquea = 2;
    p.push_back(e);
    charla(kGohan, true, {"¡Buu! ¡Devuélveme a mis amigos ahora mismo!", "Buu! Give my friends back right now!"});
    combate(kSuperBu, 0, kGohan, kFormaGohanDefinitivo, kMapaRocas, {"Vence a Gohan y Buu lo absorberá.",
                                                                     "Beat Gohan and Buu will absorb him."})
        ->desbloquea = 3;
    p.push_back(e);
    charla(kGoku, true, {"Así que has absorbido a todos... Pues yo no me voy a dejar.",
                         "So you've absorbed everyone... Well, I won't let you have me."});
    combate(kSuperBu, 0, kGoku, kFormaGokuSsj3, kMapaKaio, {"El último: Goku en Súper Saiyan 3.", "The last one: Super Saiyan 3 Goku."});
    final(kSuperBu, {"¡Ja, ja! ¡Buu es el más fuerte! ...Buu tiene hambre otra vez.",
                     "Ha ha! Buu is the strongest! ...Buu is hungry again."});
  }
  return p;
}

// ---- Tablero ----
void VolverAlTablero() {   // con g_mu
  g_pasos.clear();
  g_paso = 0;
  Publicar(kTableroF);
}
// Combate que pide el tablero: c = {jugador, rival (IDs de B3), mapa de B3, vida que le queda al jugador, vida del
// rival, condicion de la casilla}. La condicion 2 solo permite poner a cero el ki del jugador con Reglas::ki_cero:
// el interfaz actual no ofrece un cero explicito para el rival (ki_rival=0 significa «valor de serie»). La condicion
// 3 drena la vida del jugador y la 5 desactiva su guardia; sus tasas exactas del B2 quedan [VERIFICAR] contra b2.c.
bool Lanzar();   // mas abajo
void CombateTablero(const int c[14]) {   // con g_mu
  g_pasos.clear();
  Paso x;
  x.tipo = kCombate;
  x.jugador = c[0];
  x.rival = c[1];
  // Forma inicial: el T2 de B2 no la trae (0 en las 9 fases). Cell y Freezer del tablero salen siempre
  // perfecto/final; una orden 52 explicita se traduce con FormaB3.
  x.forma1 = b2::FormaTableroB3(x.jugador, c[8]);
  x.forma2 = b2::FormaTableroB3(x.rival, c[10]);
  // DS26: absorciones de Bu (c47/48 -> id 35 forma 0 + traje del absorbido, mods trajes_bu). Solo para Super Bu: en
  // el resto, c[9]/c[11] es el indice crudo de B2 de la orden 52 y no es un traje de B3
  if (x.jugador == 35 && c[9] > 0) x.reglas.traje_jugador = c[9];
  if (x.rival == 35 && c[11] > 0) x.reglas.traje_rival = c[11];
  if (c[9] >= 1000) x.reglas.traje_jugador = c[9] - 1000;   // Freezer y Cell con la M de Majin (TrajeMajinB2)
  if (c[11] >= 1000) x.reglas.traje_rival = c[11] - 1000;
  if (x.jugador == 72 && c[8] == 2 && c[9] == 2) x.reglas.traje_jugador = 2;
  if (c[2] < 0) x.escenario = -c[2] - 1;   // pasarela_b2: el alta del escenario de B2 de la casilla
  else x.mapa = c[2];
  x.vida2 = c[4];
  // Ki inicial de las piezas (orden 53, +0x16 del registro; FUN_00276D10/FUN_00279050). Reglas lo pide en barras
  // (1 barra = kKiBarra = 1000 de B3); B2 usa 100 por barra como B1, analogia NO CONFIRMADA sin medir su HUD: el
  // log dice el valor crudo y VigilarCombate el ki real del luchador al empezar. <0 = esa pieza no trae la orden.
  if (c[12] > 0) x.reglas.ki_jugador = float(c[12]) / 100.0f;
  if (c[13] > 0) x.reglas.ki_rival = float(c[13]) / 100.0f;
  // COM del rival (orden 51: +0x18 -> 0x699365). B3 solo tiene tres niveles: mapa B2 0-7 -> 0/1/2 NO CONFIRMADO.
  if (const int com = b2::ComRivalB2(); com >= 0) x.reglas.nivel_com = com <= 1 ? 0 : com <= 4 ? 1 : 2;
  // Ataque del rival (Kid Bu +10 de la IX, ordenes 83/35 sobre +0x10): bonus sobre 100, como la daga del jugador.
  if (const int at = b2::AtaqueRivalB2(); at > 100) x.reglas.ataque_rival = float(at - 100) / 100.0f;
  REXLOG_INFO("dbz3 misiones: tablero combate B2: ki {} / {} (crudo) -> {:.1f} / {:.1f} barras, COM {}, ataque rival {}",
              c[12], c[13], x.reglas.ki_jugador, x.reglas.ki_rival, x.reglas.nivel_com, b2::AtaqueRivalB2());
  // sin condicion no hay aviso: la franja repetia la cinta del titulo (revision de R6)
  if (c[5] == 1) x.texto = {"Empezáis con media vida.", "Both start with half health."};
  if (c[5] == 2) {
    x.reglas.ki_rival = 0.01f;
    x.reglas.ki_cero = true;
    x.texto = {"Empiezas con 0 de ki.", "You start with 0 ki."};
  }
  if (c[5] == 3) {
    // B2-03 (b2.c:149665-149680): 1 de vida por cuadro (dt 1,0) a LOS DOS mientras tengan mas de 500; sobre 3000 de B2
    // (b2.c:145695) = 2 %/s y suelo 1/6. ponytail: con mas de 3000 de maximo el original va mas lento en proporcion.
    x.reglas.vida_baja = 60.0f / 3000.0f;
    x.reglas.vida_baja_suelo = 500.0f / 3000.0f;
    x.reglas.vida_baja_rival = true;
    x.texto = {"La vida se va gastando.", "Health keeps draining."};
  }
  if (c[5] == 4) {   // B2-03 (b2.c:149727 + FUN_001f0cc0): 0,24 de ki por cuadro a cada uno, sobre 700 de B2 (b2.c:145696)
    x.reglas.ki_baja = 0.24f * 60.0f / 700.0f;
    x.texto = {"El ki se va gastando.", "Ki keeps draining."};
  }
  if (c[5] == 5) x.reglas.sin_bloqueo = true;
  // dsSAIBAMAN (R20, decision del usuario): el Saibaman del tablero usa el nativo y, en los modos de color
  // del original (T2 +7: 1-4), el traje recolor que le toca (out[11]; generado desde los datos del jugador).
  // Ya no es un traje al azar: el modo de sprites de B2 es el que elige. Si la variante no esta montada,
  // out[11] vale 0 y entra el nativo.
  if (c[1] == 42) x.reglas.traje_rival = c[11] > 0 ? c[11] : 0;
  // c[6]/c[7] son las estadisticas absolutas del registro de pieza de B2 (+0x10/+0x12: la daga y la armadura las
  // suman; 100 = normal). Reglas las pide como bonus sobre 100.
  x.reglas.ataque = std::max(0.0f, float(c[6] - 100) / 100.0f);
  x.reglas.defensa = std::min(0.9f, std::max(0.0f, float(c[7] - 100) / 100.0f));
  // B2-03 (b2-reglas r23): fuera el ki_lento = 1 de la condicion 4 (el jugador no ganaba ki); el original solo suma el
  // gasto de 0,24 por cuadro a los dos (b2.c:149727), que ya hace ki_baja arriba.
  if (c[5] == 5) x.texto = {"Sin bloqueo.", "No blocking."};
  // FUN_0027EEF0: dato observado del motor B2; las tasas y los bandos del consumidor siguen sin medir.
  if (c[5] >= 3 && c[5] <= 5)
    REXLOG_INFO("dbz3 misiones: tablero condicion {} -> flag 0x69939A={} (motor B2, consumidor b2.c:149665/149727/135297)", c[5], c[5] - 2);
  g_pasos.push_back(x);
  g_vida = c[3];
  g_paso = 0;
  g_intentos = 0;
  // B2 no tiene tarjeta VS: del contacto ("!!" y pose, en pasarela_b2) va derecho al combate. La tarjeta solo si
  // el conector esta ocupado (la tarjeta lo reintenta).
  if (!Lanzar()) {
    // R1 (PLAN2/COMBATE_IDA_VUELTA): el conector puede rechazar el combate (hub ocupado, personaje o escenario
    // invalido). Los dos primeros rechazos dejan la tarjeta de reintento; al tercero pasarela_b2 suelta el contacto
    // y se vuelve al tablero, para que el turno no quede colgado esperando un combate que nunca se pidio.
    if (b2::CombateRechazado()) return Publicar(kTableroF);
    Publicar(kPantalla);
  }
}
// ---- Nave de Babidi (pasarela_nave.cpp): c = {jugador, rival, mapa, vida inicial, tiempo, prueba, P2 humano} ----
void VolverANave() {   // con g_mu
  g_pasos.clear();
  g_paso = 0;
  Publicar(kNaveF);
}
void CombateNave(const int c[7]) {   // con g_mu
  g_pasos.clear();
  Paso x;
  x.tipo = kCombate;
  x.jugador = c[0];
  x.rival = c[1];
  if (c[2] < 0) x.escenario = -c[2] - 1;   // alta de B2 (registro del selector), como el tablero
  else x.mapa = c[2];
  x.tiempo = c[4];
  // Nave 2P (EU 0x264F60/0x260630): el rival es el mando 2. Se apaga = exactamente el combate de antes (COM).
  x.p2_humano = c[6] != 0;
  if (!x.p2_humano) {
    if (c[5] == 0 || c[5] == 1) x.vida2 = 1000;   // B2 0x1D2620: el rival con una barra en I y II
    x.reglas.nivel_com = 2;                       // B2: COM al nivel mas alto en las 4 pruebas
    if (c[5] == 3) x.reglas.ki_rival = 5;         // Prueba IV: 5 barras para que el rival lance ondas [VERIFICAR] contra b2.c
  } else if (c[5] == 1) {
    x.vida2 = 1000;                               // 2P, prueba II: una barra para cada humano
  }
  static const Texto kAviso[4] = {{"Prueba I: hasta caer.", "Trial I: until you fall."},
                                  {"Prueba II: una sola barra de vida.", "Trial II: a single health bar."},
                                  {"Prueba III: golpea durante 99 s.", "Trial III: hit for 99 s."},
                                  {"Prueba IV: devuelve ondas de ki.", "Trial IV: deflect ki waves."}};
  x.texto = kAviso[std::clamp(c[5], 0, 3)];
  g_pasos.push_back(x);
  g_vida = c[3];
  g_nave_prueba = c[5];
  ActualizarReviveNave();
  g_paso = 0;
  g_intentos = 0;
  // Prueba I de B2: el rival se levanta y sigue el combate, sin pantalla VS. El combate siguiente ya lo pidio el
  // gancho sub_820FE9B0 (hub::ChainBattleEx + HoldChain): aqui solo se suelta y se pone su vigilante.
  if (nave::Encadenado()) {
    nave::Seguir();
    g_nave_encadenada = true;
    if (Lanzar()) return;
    g_nave_encadenada = false;
  }
  // B2 (medido en PCSX2, 31/10): tras elegir escenario el original carga y pelea; no hay tarjeta VS. Si el conector
  // esta ocupado (otro combate pendiente) queda la tarjeta como reintento.
  if (Lanzar()) return;
  Publicar(kPantalla);
}

// --- Dragon Mission de IW (frente P1): mapa -> ficha -> combate -> resultado -> mapa (pasarela_iw.cpp lo dibuja) ---
int g_iw_vista = 0;          // en kMapaIW: 0 mapa, 1 ficha, 2 resultado
std::atomic<bool> g_iw_vuelta_combate{false};   // H03: se vuelve de un combate/derrota; el mapa no repite la intro
int g_iw_mision = 0;         // mision donde poner el cursor (-1 = la abierta); 0 = donde estaba
std::atomic<int64_t> g_iw_t0{0}, g_iw_t1{0};   // TIME de las misiones sin tiempo: solo la pelea (estado 4)
ResultadoDM g_iw_res;
enum AccionPausaIW { kPausaContinuar, kPausaReintentar, kPausaMapa };
std::atomic<AccionPausaIW> g_iw_accion_pausa{kPausaContinuar};
bool g_iw_reintento_pausa = false;  // bajo g_mu; se lanza al recuperar el menú
bool g_iw_creditos_pendientes = false;   // Dragon Mission: tras el resultado y el epilogo de la 77
std::atomic<bool> g_iw_eligiendo{false};   // Fighter's Road: eligiendo en la rueda del juego (la pasarela se oculta)
std::atomic<int> g_iw_elegido{-1};
bool g_iw_road = false;     // en Fighter's Road (mapa del #DMD 1092)
int g_iw_dificultad = 2;    // la de la ficha (0 Very Easy .. 4 Very Hard) del combate en curso
Paso g_iw_tras_video;       // combate que se lanza al acabar el video de antes (EscenaIW)
bool g_iw_esperando_video = false;
int g_iw_despues = -1;      // video de la historia que va tras el resultado (EscenaIW); -1 ninguno
// Training No.9: si el jugador cambio de forma (X+2980, la forma de B3: Goku 1 = Kaioken) durante el combate.
std::atomic<bool> g_iw_transformo{false};
void VigilarFormaIW() {
  g_iw_transformo = false;
  std::thread([] {
    constexpr dbz3::GA kMgrPtr = 0x823D6CF4;
    constexpr uint32_t kX0 = 2096, kForma = 2980;
    rex::Runtime* rt = rex::Runtime::instance();
    uint8_t* base = rt ? rt->virtual_membase() : nullptr;
    bool en = false;
    for (int64_t fin = NowMs() + 400000; base && NowMs() < fin; std::this_thread::sleep_for(std::chrono::milliseconds(16))) {
      const bool own = dbz3::hub::OwnBattle();
      if (en && !own) break;
      en = en || own;
      const uint32_t mgr = own ? REX_LOAD_U32(kMgrPtr) : 0;
      if (mgr && REX_LOAD_U32(mgr + 35128) == 4 && REX_LOAD_U32(mgr + kX0 + kForma) != 0 && !g_iw_transformo.exchange(true))
        REXLOG_INFO("dbz3 misiones: iw: entrenamiento: transformado (forma {})", REX_LOAD_U32(mgr + kX0 + kForma));
    }
  }).detach();
}
// El reloj de TIME cuenta solo la pelea (mgr +35128 = 4): ni carga, ni entrada, ni pose de victoria.
void ArrancarRelojIW() {
  g_iw_t0 = g_iw_t1 = NowMs();
  std::thread([] {
    constexpr dbz3::GA kMgrPtr = 0x823D6CF4;
    rex::Runtime* rt = rex::Runtime::instance();
    uint8_t* base = rt ? rt->virtual_membase() : nullptr;
    bool visto = false;
    for (int64_t fin = NowMs() + 120000; base && NowMs() < fin; std::this_thread::sleep_for(std::chrono::milliseconds(50))) {
      const uint32_t mgr = dbz3::hub::OwnBattle() ? REX_LOAD_U32(kMgrPtr) : 0;
      const uint32_t estado = mgr ? REX_LOAD_U32(mgr + 35128) : 0;
      if (estado == 4) {
        const int64_t t = NowMs();
        if (!visto) g_iw_t0 = t, visto = true;
        g_iw_t1 = t;
        fin = t + 120000;
      } else if (visto && estado > 4) {
        break;
      }
    }
  }).detach();
}

// Training No.2 ("Guard 5 attacks, dodge 5 and teleport 5 times", DATA_USA 133): cuenta, por cambio de la ACCION del jugador
// (X+3244), lo que mide la sonda DBZ3_R1_ENTRENO2_SONDA (iw_fix, 2026-10-17: barrido del retraso y la direccion de G
// contra los ataques del rival): guardia = 26 (golpe parado), esquiva = 38 (la "Dodge_26" de IW: salio con G sola y con
// G + direccion segun el momento; sus animaciones 0B8-0C8 son variantes) y teletransporte = 39 (la "Teleportation_27" de
// IW, 0EC: G + derecha poco antes del golpe). Las medidas anteriores (38/0C5 esquiva, 38/0BE teletransporte) tomaban una
// animacion de la esquiva por el teletransporte: con 5 de cada la cuenta no llegaba nunca. Con 5 de cada la mision se
// cumple y el rival cae (vida a 0: el "Success" de IW acaba el combate). El ki del jugador se mantiene (el teletransporte
// lo gasta y B3 lo recupera despacio: sin esto no se pueden encadenar 5).
std::atomic<bool> g_iw_entreno2{false};
// Piloto de PRUEBA (DBZ3_R1_ENTRENO2_AUTO=1; con DBZ3_R1_ENTRENO2_SONDA=1 solo registra): juega el entrenamiento por el
// mando virtual de XInput (net::InyectarPad): guardia mantenida (A) hasta 5 golpes parados; luego, en cada ataque del rival
// (accion 15 o 50), toca A tras un retraso que va barriendo (esquiva sin direccion, teletransporte con la palanca hacia
// el rival, iwmini::PadPrueba) hasta tener 5 de cada. Registra lo que le pasa al jugador desde que empezo el ataque.
struct PilotoE2 {
  int64_t t_ataque = 0, t_pulsa = 0, t_suelta = 0, t_dir = 0;
  int ciclo = 0, retraso = 0, dir = 0;
  uint32_t riv_antes = ~0u, jug_antes = ~0u;
  bool activo = false, juega = false;
  void Paso(uint32_t x0, uint32_t x1, const int cuenta[3], uint8_t* base) {
    const int64_t ahora = NowMs();
    const uint32_t ra = REX_LOAD_U16(x1 + 3244), rc = REX_LOAD_U32(x1 + 2928) & 0xFFF;
    const uint32_t ja = REX_LOAD_U16(x0 + 3244), jc = REX_LOAD_U32(x0 + 2928) & 0xFFF;
    const int fase = cuenta[0] < 5 ? 0 : cuenta[1] < 5 ? 1 : cuenta[2] < 5 ? 2 : 3;
    if ((ra << 16 | rc) != riv_antes) {
      riv_antes = ra << 16 | rc;
      if (fase >= 1 && fase <= 2 && (ra == 15 || ra == 50) && ahora - t_ataque > 700 && !activo) {   // ataque nuevo del rival
        static const int kEsquiva[5] = {0, 60, 100, 140, 180}, kTele[7] = {120, 160, 80, 200, 40, 240, 0};
        t_ataque = ahora;
        retraso = fase == 1 ? kEsquiva[ciclo % 5] : kTele[ciclo % 7];
        {   // teletransporte: G con la palanca HACIA el rival (medido: 5 de 20 intentos; alejandose, 0 de 20), segun el lado
          // en pantalla (X+4960+48 / +56)
          uint32_t a = REX_LOAD_U32(x0 + 4960 + 48), b = REX_LOAD_U32(x0 + 4960 + 56);
          float jx, rx;
          std::memcpy(&jx, &a, 4);
          std::memcpy(&rx, &b, 4);
          dir = fase == 2 ? (rx >= jx ? 1 : -1) : 0;
        }
        ++ciclo;
        t_pulsa = ahora + retraso;
        t_dir = t_pulsa - 70;   // la direccion va ANTES que G (el teletransporte sale con la direccion ya pulsada, medido)
        t_suelta = t_pulsa + 140;
        activo = true;
        REXLOG_INFO("dbz3 e2: ataque del rival {}/{:03X}; fase {}: pulso G dir {} tras {} ms", ra, rc, fase, dir, retraso);
      }
    }
    if ((ja << 16 | jc) != jug_antes) {
      jug_antes = ja << 16 | jc;
      const uint32_t u = REX_LOAD_U32(x0 + 6100);
      float ki;
      std::memcpy(&ki, &u, 4);
      REXLOG_INFO("dbz3 e2: jugador {}/{:03X} a +{} ms (retraso {} dir {}) ki {:.0f}", ja, jc, ahora - t_ataque, retraso, dir,
                  ki);
    }
    if (!juega) return;
    if (fase == 0) {
      dbz3::net::InyectarPad(0, 0x1000);
    } else if (fase == 3) {
      dbz3::net::InyectarPad(0, 0);
    } else if (activo && ahora >= t_pulsa && ahora < t_suelta) {
      dbz3::iwmini::PadPrueba(dir);   // la palanca ya inclinada cuando se pulsa G (la cruceta no vale)
      dbz3::net::InyectarPad(0, 0x1000);
    } else if (activo && dir != 0 && ahora >= t_dir && ahora < t_pulsa) {
      dbz3::iwmini::PadPrueba(dir);
      dbz3::net::InyectarPad(0, 0);
    } else {
      dbz3::iwmini::PadPrueba(0);
      dbz3::net::InyectarPad(0, 0);
      if (activo && ahora > t_suelta + 450) activo = false;
    }
  }
};

void VigilarEntreno2() {
  g_iw_entreno2 = false;
  std::thread([] {
    constexpr dbz3::GA kMgrPtr = 0x823D6CF4;
    constexpr uint32_t kX0 = 2096, kXPaso = 8240, kVida = 6080, kKi = 6100, kKiMax = 6104;
    rex::Runtime* rt = rex::Runtime::instance();
    uint8_t* base = rt ? rt->virtual_membase() : nullptr;
    int cuenta[3] = {0, 0, 0};
    uint32_t antes = ~0u;
    bool en = false;
    static const bool sonda = std::getenv("DBZ3_R1_ENTRENO2_SONDA") != nullptr;
    static const bool auto_ = std::getenv("DBZ3_R1_ENTRENO2_AUTO") != nullptr;
    PilotoE2 piloto;
    piloto.juega = auto_ && !sonda;
    for (int64_t fin = NowMs() + 400000; base && NowMs() < fin; std::this_thread::sleep_for(std::chrono::milliseconds(8))) {
      const bool own = dbz3::hub::OwnBattle();
      if (en && !own) break;
      en = en || own;
      const uint32_t mgr = own ? REX_LOAD_U32(kMgrPtr) : 0;
      if (!mgr || REX_LOAD_U32(mgr + 35128) != 4) continue;
      const uint32_t x = mgr + kX0;
      if (sonda || auto_) piloto.Paso(x, x + kXPaso, cuenta, base);
      {   // vida: el entrenamiento no se pierde por K.O. (el rival pega fuerte y hay que fallar varias veces para aprender)
        uint32_t u = REX_LOAD_U32(x + kVida + 4), v = REX_LOAD_U32(x + kVida);
        float mx, vida;
        std::memcpy(&mx, &u, 4);
        std::memcpy(&vida, &v, 4);
        if (mx > 0 && vida < mx * 0.4f) REX_STORE_U32(x + kVida, u);
      }
      {   // ki: se mantiene lleno (el teletransporte lo gasta)
        uint32_t u = REX_LOAD_U32(x + kKiMax), v = REX_LOAD_U32(x + kKi);
        float mx, ki;
        std::memcpy(&mx, &u, 4);
        std::memcpy(&ki, &v, 4);
        if (mx > 0 && ki < mx * 0.5f) REX_STORE_U32(x + kKi, u);
      }
      const uint32_t ac = REX_LOAD_U16(x + 3244);
      if (ac == antes) continue;
      antes = ac;
      const int k = ac == 26 ? 0 : ac == 38 ? 1 : ac == 39 ? 2 : -1;
      if (k < 0) continue;
      ++cuenta[k];
      REXLOG_INFO("dbz3 misiones: iw: entrenamiento 2: guardia {} esquiva {} teletransporte {}", cuenta[0], cuenta[1], cuenta[2]);
      if (cuenta[0] >= 5 && cuenta[1] >= 5 && cuenta[2] >= 5 && !g_iw_entreno2.exchange(true)) {
        REXLOG_INFO("dbz3 misiones: iw: entrenamiento 2 cumplido: el rival cae");
        // Success: el combate acaba como un ring out ganado por el jugador (mgr+35569 = hueco del ganador + 1, igual que el
        // reto de los 30 golpes de pasarela.cpp). Poner solo la vida del rival a 0 no bastaba: B3 la mira al darle un
        // golpe y, tras el quinto teletransporte, el combate seguia (iw_fix, 2026-10-17)
        REX_STORE_U8(mgr + 35569, 1);
        REX_STORE_U32(mgr + kX0 + kXPaso + kVida, 0u);
      }
    }
    if (sonda || auto_) {
      dbz3::iwmini::PadPrueba(0);
      dbz3::net::InyectarPad(0, -1);
    }
  }).detach();
}
// Training No.4 (x.iw 5) y No.8 (x.iw 6), R7: cuenta por el codigo de animacion del jugador (X+2928 & 0xFFF, medido con
// PilotoSecuencia en iw_fix 2026-10-17, E:/DBZ3HD_trabajo/R7/iw/sonda*.toml):
// - No.4 "Regular Throw, Attack Throw y Charge Attack x3": el equivalente B3 disponible es su agarre comun (accion
//   0x480-0x48F; tentativa 0x357 -> agarre 0x488; P+G o LB). No se ha localizado un Attack Throw separado en B3;
//   E+G es guardia y P+K mantenido no produce un ataque cargado: el reto cuenta 3 agarres comunes [VERIFICAR].
// - No.8 "Aura Burning + 3 Pursuit Attacks seguidos x3": el modo hiper de B3 (P+K+G+E, X+8208) es el Aura Burning y su
//   Dragon Rush (el atacante pasa por 0x400-0x43F; la victima 0x440-0x47F) son las persecuciones seguidas: 3 Dragon Rush.
// Al cumplir, como el No.2: ring out ganado (mgr+35569) y vida del rival a 0. Vida y ki como en el No.2 (no se pierde).
std::atomic<bool> g_iw_entreno{false};
void VigilarEntrenoIW(int iw) {
  g_iw_entreno = false;
  std::thread([iw] {
    constexpr dbz3::GA kMgrPtr = 0x823D6CF4;
    constexpr uint32_t kX0 = 2096, kXPaso = 8240, kVida = 6080, kKi = 6100, kKiMax = 6104;
    rex::Runtime* rt = rex::Runtime::instance();
    uint8_t* base = rt ? rt->virtual_membase() : nullptr;
    dbz3::iw::Recuperacion rec;
    int cuenta = 0;
    bool en = false, dentro = false;
    for (int64_t fin = NowMs() + 400000; base && NowMs() < fin; std::this_thread::sleep_for(std::chrono::milliseconds(8))) {
      const bool own = dbz3::hub::OwnBattle();
      if (en && !own) break;
      en = en || own;
      const uint32_t mgr = own ? REX_LOAD_U32(kMgrPtr) : 0;
      if (!mgr || REX_LOAD_U32(mgr + 35128) != 4) continue;
      const uint32_t x = mgr + kX0;
      {   // vida: no se pierde por K.O.
        uint32_t u = REX_LOAD_U32(x + kVida + 4), v = REX_LOAD_U32(x + kVida);
        float mx, vida;
        std::memcpy(&mx, &u, 4);
        std::memcpy(&vida, &v, 4);
        if (mx > 0 && vida < mx * 0.4f) REX_STORE_U32(x + kVida, u);
      }
      if (iw == 6) {   // ki para el modo hiper (en IW el Aura Burning tambien pide ki)
        uint32_t u = REX_LOAD_U32(x + kKiMax), v = REX_LOAD_U32(x + kKi);
        float mx, ki;
        std::memcpy(&mx, &u, 4);
        std::memcpy(&ki, &v, 4);
        if (mx > 0 && ki < mx * 0.5f) REX_STORE_U32(x + kKi, u);
      }
      const uint32_t c = REX_LOAD_U32(x + 2928) & 0xFFF;
      if (iw == 7) {
        constexpr dbz3::GA pad = 0x8238B780;
        const bool g = (REX_LOAD_U16(pad + 12) & 0x4000) != 0;
        const uint16_t dd = REX_LOAD_U16(pad + 108) >> 12;
        const int ax = int(int8_t(REX_LOAD_U8(pad + 26)));
        const int ay = int(int8_t(REX_LOAD_U8(pad + 27)));
        const bool dir = ((dd ^ (dd >> 2)) & 3) || std::abs(ax) > 32 || std::abs(ay) > 32;
        if (rec.Paso(REX_LOAD_U16(x + 3244), c, g, dir, NowMs()))
          REXLOG_INFO("dbz3 misiones: iw: entrenamiento 5 simples {}/3 dirigidas {}/3", rec.simples, rec.dirigidas);
        if (rec.Completa() && !g_iw_entreno.exchange(true)) {
          REXLOG_INFO("dbz3 misiones: iw: entrenamiento 5 cumplido: el rival cae");
          REX_STORE_U8(mgr + 35569, 1);
          REX_STORE_U32(mgr + kX0 + kXPaso + kVida, 0u);
          break;
        }
        continue;
      }
      const bool ahora = REX_LOAD_U16(x + 3244) == 15 &&
                         (iw == 5 ? (c & 0xFF0) == 0x480 : (c & 0xFC0) == 0x400);
      static int64_t t_ultimo = 0;   // un Dragon Rush pasa por varios tramos de codigos: uno cada 3 s como mucho
      if (ahora && !dentro && (iw == 5 || NowMs() - t_ultimo > 3000)) {
        t_ultimo = NowMs();
        ++cuenta;
        REXLOG_INFO("dbz3 misiones: iw: entrenamiento {}: {} {} de 3 (codigo {:03X})", iw == 5 ? 4 : 8,
                    iw == 5 ? "agarre" : "Dragon Rush", cuenta, c);
        if (cuenta >= 3 && !g_iw_entreno.exchange(true)) {
          REXLOG_INFO("dbz3 misiones: iw: entrenamiento {} cumplido: el rival cae", iw == 5 ? 4 : 8);
          REX_STORE_U8(mgr + 35569, 1);
          REX_STORE_U32(mgr + kX0 + kXPaso + kVida, 0u);
        }
      }
      dentro = ahora;
    }
  }).detach();
}
// M03: el golpe P+K de Goku usa 0x23E (0x33E en el otro banco). La expulsión
// abre el permiso 8215 y deja al rival en 20. El motor cobra el ki al pasar por
// 40 e incrementa 8218 al empezar el golpe que sigue. Solo cuenta si impacta.
struct PersecucionesIW {
  int cadena = -2;   // -2 sin golpe, -1 P+K pendiente, 0..2 persecuciones que impactaron.
  float vida_ant = -1.f;
  float vida_antes_de_expulsar = -1.f;

  bool Paso(unsigned accion, unsigned clip, unsigned rival, bool permiso, unsigned numero,
            bool hiper, float vida) {
    const float previa = vida_ant;
    const bool impacto = previa >= 0.f && vida < previa;
    vida_ant = vida;
    if (hiper) {
      cadena = -2;
      return false;
    }
    const bool expulsion = accion == 15 && (clip & 0xEFF) == 0x23E && numero == 0;
    if (expulsion && cadena == -2) {
      vida_antes_de_expulsar = previa;
      cadena = -1;
    }
    if (cadena == -1) {
      if (permiso && rival == 20 && vida < vida_antes_de_expulsar && numero == 0) cadena = 0;
      else if (!expulsion && accion != 40) cadena = -2;
    }
    if (cadena < 0) return false;
    if (rival != 20 || int(numero) < cadena || int(numero) > cadena + 1) {
      cadena = -2;
      return false;
    }
    if (int(numero) != cadena + 1 || (accion != 15 && accion != 40) || !impacto) return false;
    if (++cadena != 3) return false;
    cadena = -2;
    return true;
  }
};

void VigilarPersecucionesIW(std::shared_ptr<std::atomic<int>> avance) {
  std::thread([avance] {
    constexpr dbz3::GA kMgrPtr = 0x823D6CF4;
    rex::Runtime* rt = rex::Runtime::instance();
    uint8_t* base = rt ? rt->virtual_membase() : nullptr;
    PersecucionesIW persecuciones;
    bool en = false;
    for (int64_t fin = NowMs() + 400000; base && NowMs() < fin && *avance >= 0;
         std::this_thread::sleep_for(std::chrono::milliseconds(8))) {
      const bool propio = dbz3::hub::OwnBattle();
      if (en && !propio) break;
      en = en || propio;
      const uint32_t mgr = propio ? REX_LOAD_U32(kMgrPtr) : 0;
      if (!mgr || REX_LOAD_U32(mgr + 35128) != 4) continue;
      const uint32_t x = mgr + 2096, rival = x + 8240;
      const uint32_t raw = REX_LOAD_U32(rival + 6080);
      float vida;
      std::memcpy(&vida, &raw, 4);
      if (!persecuciones.Paso(REX_LOAD_U16(x + 3244), REX_LOAD_U32(x + 2928) & 0xFFF,
                             REX_LOAD_U16(rival + 3244), REX_LOAD_U8(x + 8215) != 0,
                             REX_LOAD_U8(x + 8218), REX_LOAD_U8(x + 8208) != 0, vida))
        continue;
      int series = avance->load();
      if (series < 0 || !avance->compare_exchange_strong(series, series + 1)) break;
      REXLOG_INFO("dbz3 misiones: iw: entrenamiento 3: serie {}/3", series + 1);
      if (series == 2 && REX_LOAD_U32(mgr + 35128) == 4) {
        REX_STORE_U8(mgr + 35569, 1);
        REX_STORE_U32(rival + 6080, 0u);
        break;
      }
    }
  }).detach();
}

// M10: sub_8211ABB0 cambia el reloj del objeto (8180) al consumir el pendiente (8174).
// Una Senzu limpia el campo de efecto (8176) en la misma llamada. La burla es la
// acción 49 (sub_82108F98), que usa el mismo gesto con el objeto agotado.
void VigilarObjetoBurlaIW(std::shared_ptr<std::atomic<int>> avance) {
  std::thread([avance] {
    constexpr dbz3::GA kMgrPtr = 0x823D6CF4;
    rex::Runtime* rt = rex::Runtime::instance();
    uint8_t* base = rt ? rt->virtual_membase() : nullptr;
    bool en = false, objeto = false;
    uint16_t anterior = 0, objeto_pendiente = 0;
    uint32_t aplicacion = 0;
    for (int64_t fin = NowMs() + 400000; base && NowMs() < fin && *avance >= 0;
         std::this_thread::sleep_for(std::chrono::milliseconds(8))) {
      const bool propio = dbz3::hub::OwnBattle();
      if (en && !propio) break;
      en = en || propio;
      const uint32_t mgr = propio ? REX_LOAD_U32(kMgrPtr) : 0;
      if (!mgr || REX_LOAD_U32(mgr + 35128) != 4) continue;
      const uint32_t x = mgr + 2096;
      const uint16_t accion = REX_LOAD_U16(x + 3244);
      const uint16_t pendiente = REX_LOAD_U16(x + 8174);
      const uint32_t reloj = REX_LOAD_U32(x + 8180);
      if (accion == 48) {
        if (anterior != 48) aplicacion = reloj;
        if (pendiente) objeto_pendiente = pendiente;
      }
      if (objeto_pendiente && !pendiente && reloj != aplicacion) {
        objeto = true;
        REXLOG_INFO("dbz3 misiones: iw: entrenamiento 10: objeto {} aplicado", objeto_pendiente);
        objeto_pendiente = 0;
      }
      if (accion == 49 && anterior != 49 && objeto) {
        int burlas = avance->load();
        if (burlas < 0 || !avance->compare_exchange_strong(burlas, burlas + 1)) break;
        REXLOG_INFO("dbz3 misiones: iw: entrenamiento 10: burla {}/3", burlas + 1);
        if (burlas == 2) break;
      }
      if (accion != 48 && !pendiente) objeto_pendiente = 0;
      anterior = accion;
    }
  }).detach();
}

// M07: el motor conserva en 3246 la acción que se interrumpió al iniciar la 15.
void VigilarCarreraIW(std::shared_ptr<std::atomic<int>> avance) {
  std::thread([avance] {
    constexpr dbz3::GA kMgrPtr = 0x823D6CF4;
    rex::Runtime* rt = rex::Runtime::instance();
    uint8_t* base = rt ? rt->virtual_membase() : nullptr;
    bool en = false, dentro = false;
    for (int64_t fin = NowMs() + 400000; base && NowMs() < fin && *avance >= 0;
         std::this_thread::sleep_for(std::chrono::milliseconds(8))) {
      const bool propio = dbz3::hub::OwnBattle();
      if (en && !propio) break;
      en = en || propio;
      const uint32_t mgr = propio ? REX_LOAD_U32(kMgrPtr) : 0;
      if (!mgr || REX_LOAD_U32(mgr + 35128) != 4) continue;
      const uint32_t x = mgr + 2096;
      const uint16_t anterior = REX_LOAD_U16(x + 3246);
      const bool ataque = (anterior == 5 || anterior == 9) && REX_LOAD_U16(x + 3244) == 15;
      const bool nuevo = ataque && !dentro;
      dentro = ataque;
      if (!nuevo) continue;
      int cuenta = avance->load();
      if (cuenta < 0 || !avance->compare_exchange_strong(cuenta, cuenta + 1)) break;
      REXLOG_INFO("dbz3 misiones: iw: entrenamiento 7: ataque de carrera {}/5", cuenta + 1);
      if (cuenta == 4 && REX_LOAD_U32(mgr + 35128) == 4) {
        REX_STORE_U8(mgr + 35569, 1);
        REX_STORE_U32(x + 8240 + 6080, 0u);
        break;
      }
    }
  }).detach();
}

// SONDA de los entrenamientos 2-10 (DBZ3_R1_TRAZA=1): mientras dura el combate pedido, cada cambio de la accion
// (X+3244) y del codigo de animacion (X+2928 & 0xFFF) de los dos luchadores, con el estado del combate, al registro
// ("iw traza"): para saber que valores son guardia, esquiva, teletransporte, persecucion... y contarlos despues.
// PRUEBA R7 (con la sonda): DBZ3_R7_SEC = "PASO,PASO,..." en bucle mientras dura la pelea; PASO = [r|a]HEX@MS: botones
// XInput (A 1000 G, X 4000, Y 8000, B 2000, LB 100, RB 200) mantenidos MS ms, con la palanca hacia el rival (r) o
// alejandose (a). Para medir que accion (X+3244) da cada mando de los entrenamientos.
void PilotoSecuencia(const char* sec) {
  struct P { int dir; int32_t bot; int ms; };
  std::vector<P> pasos;
  for (const char* s = sec; *s;) {
    P p{0, 0, 100};
    if (*s == 'r' || *s == 'a') p.dir = *s++ == 'r' ? 1 : -1;
    char* e = nullptr;
    p.bot = int32_t(std::strtol(s, &e, 16));
    if (e && *e == '@') p.ms = std::atoi(e + 1);
    pasos.push_back(p);
    s = std::strchr(s, ',');
    if (!s) break;
    ++s;
  }
  std::thread([pasos] {
    constexpr dbz3::GA kMgrPtr = 0x823D6CF4;
    rex::Runtime* rt = rex::Runtime::instance();
    uint8_t* base = rt ? rt->virtual_membase() : nullptr;
    bool en = false;
    size_t i = 0;
    for (int64_t fin = NowMs() + 300000; base && !pasos.empty() && NowMs() < fin;) {
      const bool own = dbz3::hub::OwnBattle();
      if (en && !own) break;
      en = en || own;
      const uint32_t mgr = own ? REX_LOAD_U32(kMgrPtr) : 0;
      if (!mgr || REX_LOAD_U32(mgr + 35128) != 4) {
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
        continue;
      }
      const P& p = pasos[i++ % pasos.size()];
      for (int64_t t = NowMs() + 2500; p.bot && NowMs() < t;) {   // botones solo con el jugador libre (quieto o andando)
        const uint32_t ac = REX_LOAD_U16(mgr + 2096 + 3244);
        if (ac == 0 || ac == 2 || ac == 3 || REX_LOAD_U32(mgr + 35128) != 4) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
      }
      int dir = 0;
      if (p.dir) {   // hacia el rival segun el lado en pantalla (X+4960+48 / +56), como PilotoE2
        const uint32_t x0 = mgr + 2096;
        uint32_t a = REX_LOAD_U32(x0 + 4960 + 48), b = REX_LOAD_U32(x0 + 4960 + 56);
        float jx, rx;
        std::memcpy(&jx, &a, 4);
        std::memcpy(&rx, &b, 4);
        dir = (rx >= jx ? 1 : -1) * p.dir;
      }
      if (std::getenv("DBZ3_R7_KI")) REX_STORE_U32(mgr + 2096 + 6100, REX_LOAD_U32(mgr + 2096 + 6104));   // ki lleno
      REXLOG_INFO("dbz3 misiones: r7 sec: paso {} botones {:04X} dir {} {} ms (hiper {})", (i - 1) % pasos.size(), p.bot,
                  dir, p.ms, REX_LOAD_U8(mgr + 2096 + 8208));
      dbz3::iwmini::PadPrueba(dir);
      dbz3::net::InyectarPad(0, p.bot);
      std::this_thread::sleep_for(std::chrono::milliseconds(p.ms));
    }
    dbz3::iwmini::PadPrueba(0);
    dbz3::net::InyectarPad(0, -1);
  }).detach();
}
void SondaIW() {
  if (!std::getenv("DBZ3_R1_TRAZA")) return;
  if (const char* sec = std::getenv("DBZ3_R7_SEC")) PilotoSecuencia(sec);
  std::thread([] {
    constexpr dbz3::GA kMgrPtr = 0x823D6CF4;
    constexpr uint32_t kX0 = 2096, kXPaso = 8240, kAccion = 3244, kCodigo = 2928, kEstado = 35128;
    rex::Runtime* rt = rex::Runtime::instance();
    uint8_t* base = rt ? rt->virtual_membase() : nullptr;
    uint32_t visto[2] = {~0u, ~0u};
    bool en = false;
    for (int64_t fin = NowMs() + 300000; base && NowMs() < fin; std::this_thread::sleep_for(std::chrono::milliseconds(8))) {
      const bool own = dbz3::hub::OwnBattle();
      if (en && !own) break;   // el combate acabo
      en = en || own;
      const uint32_t mgr = own ? REX_LOAD_U32(kMgrPtr) : 0;
      if (!mgr) continue;
      const uint32_t st = REX_LOAD_U32(mgr + kEstado);
      for (uint32_t k = 0; k < 2; ++k) {
        const uint32_t x = mgr + kX0 + kXPaso * k;
        const uint32_t ac = REX_LOAD_U16(x + kAccion), an = REX_LOAD_U32(x + kCodigo) & 0xFFF;
        if ((ac << 16 | an) == visto[k]) continue;
        visto[k] = ac << 16 | an;
        REXLOG_INFO("dbz3 misiones: iw traza: estado {} lado {} accion {} codigo {:03X}", st, k + 1, ac, an);
      }
    }
  }).detach();
}
// Escena de MOTOR de IW volcada por studies 3/ENTREGAS/04_iw_escenas_motor/generar.py: forma compacta .cine (una
// linea por token; '#' comenta). La camara por cuadro y la duracion real llenan los campos que consume cinematica.cpp
// (Paso::cam_*, Paso::cuadros). El vinculo actor->modelo y las voces aun NO van (se marcan en el volcado).
bool LeerCineIW(const std::filesystem::path& ruta, dbz3::cinematica::Escena& e) {
  namespace C = dbz3::cinematica;
  std::ifstream f(ruta);
  if (!f) return false;
  C::Paso p;
  bool abierto = false;
  std::string tipo;
  while (f >> tipo) {
    if (tipo[0] == '#' || tipo == "mision") { std::string resto; std::getline(f, resto); continue; }
    if (tipo == "linea") { if (abierto) e.pasos.push_back(p); p = C::Paso{}; abierto = true; continue; }
    if (tipo == "cuadros") { f >> p.cuadros; continue; }
    if (tipo == "plano") { f >> p.plano; continue; }
    if (tipo == "anim0") { f >> p.anim[0]; continue; }
    if (tipo == "anim1") { f >> p.anim[1]; continue; }
    if (tipo == "cam") { int n; f >> n; continue; }
    if (tipo == "ojo" || tipo == "obj") {
      std::array<float, 4> v{};
      f >> v[0] >> v[1] >> v[2] >> v[3];
      (tipo == "ojo" ? p.cam_ojo : p.cam_obj).push_back(v);
      continue;
    }
    if (tipo == "fov" || tipo == "roll") {
      std::array<float, 2> v{};
      f >> v[0] >> v[1];
      (tipo == "fov" ? p.cam_fov : p.cam_roll).push_back(v);
      continue;
    }
    std::string resto;
    std::getline(f, resto);   // token desconocido: se ignora
  }
  if (abierto) e.pasos.push_back(p);
  return !e.pasos.empty();
}
// Escena de antes de una mision en el motor de B3 (cinematica.h, frente R3): los dos luchadores de la mision en su
// escenario y, abajo, cada linea del subtitulo del video de IW (tablas del ELF: VideoIW). ponytail: en IW es un video
// (SFD) con voz; quien habla y cuanto dura cada linea van en el video (no se leen): plano general y 3 s por linea.
// Respaldo del video original (video_sfd.h): solo si el video no se puede reproducir (ISO, falta el archivo).
// DBZ3_IW_ESCENA=<fichero .cine>: escena de MOTOR decodificada (generar.py) en vez del respaldo de B3.
dbz3::cinematica::Escena EscenaHistoriaIW(const DragonMissionIW& dm, int video) {
  namespace C = dbz3::cinematica;
  if (const char* r = std::getenv("DBZ3_IW_ESCENA")) {
    C::Escena c;
    if (LeerCineIW(r, c)) {
      REXLOG_INFO("dbz3 misiones: iw: escena de motor de IW leida de {} ({} pasos)", r, c.pasos.size());
      return c;
    }
    REXLOG_WARN("dbz3 misiones: iw: DBZ3_IW_ESCENA={} no se pudo leer; se usa el respaldo de B3", r);
  }
  C::Escena e;
  C::Paso p;
  p.segundos = 2.0f;
  e.pasos.push_back(p);   // los dos en el escenario
  for (const Imagen& l : dm.subtitulos[size_t(video)]) {
    p = C::Paso{};
    p.segundos = 3.0f;
    // letra blanca con borde oscuro, como sobre el video: cinematica.cpp elige el fondo por el brillo de los pixeles
    // de alfa > 64 y con el borde la tomaria por letra oscura (bocadillo claro); el borde baja a 64 -> franja oscura
    p.texto = l;
    for (size_t i = 0; i + 3 < p.texto.rgba.size(); i += 4) {
      const uint8_t* c = &p.texto.rgba[i];
      if (c[3] > 64 && c[0] + c[1] + c[2] < 3 * 128) p.texto.rgba[i + 3] = 64;
    }
    e.pasos.push_back(p);
  }
  return e;
}
// Musica de IW (R7): la pista del mapa (PantallaDM::Pista, ADX_CMN de la copia del jugador) mientras se ve el mapa; -1
// la corta. Solo corta la suya (la musica de PS2 es una a la vez y la usan tambien el tablero y la nave de B2).
// Volumen: el del lanzador (como pasarela_b2.cpp Dibujar).
void MusicaIW(int pista) {
  static int sonando = -1;
  if (pista == sonando) return;
  if (pista < 0) {
    CallarMusicaPs2();
  } else {
    const float vol = dbz3::settings::AudioMute() ? 0.0f : float(dbz3::settings::MasterVolume()) * 0.8f;
    REXLOG_INFO("dbz3 misiones: iw: musica ADX_CMN {} (volumen {:.2f})", pista, vol);
    // PRUEBA: DBZ3_TEST_MUSICA=1 la decodifica aunque el juego este en silencio (registro con su duracion)
    OirMusicaPs2(BuscarIW(), "ADX_CMN.AFS", pista, std::getenv("DBZ3_TEST_MUSICA") ? 0.001f : vol);
  }
  sonando = pista;
}
// M6 (mod opcional iw.musica_menus): las pistas de menu de IW (ADX_CMN, banco 2) con la lista verificada en
// iw_sles55347.c: 74 (LoadWaitStartGameSelection_DataLoad, :346407), 75 (pantalla VS, :365724), 77 (opciones,
// :356861/:357673), 80 (LoadWaitDragonMissionFunc, :456353), 81 (rueda de personajes, :362329/:362648), 82 (menu
// principal s_MAIN_MENU_UPDATE, :348255) y 83 (aparicion de la rueda, :340244). El toml trae esas claves en
// [pistas] (la 80 incluida); cual suena en cada pantalla del port es [H] (las pantallas del original no son las del
// port): ficha de mision (g_iw_vista 1) -> 74; resultado (2) -> 82; rueda de respaldo de Fighter's Road (3) -> 81.
// -1 = sin cambio (la pista del mapa): sin el mod, o si el toml no trae esa pista.
int PistaMenuIW(int vista) {
  if (!dbz3::opcional::Activo("iw.musica_menus")) return -1;
  std::vector<int> pistas;   // claves de [pistas]: las pistas de menu verificadas (74, 75, 77, 80, 81, 82, 83)
  for (const std::string& k : dbz3::opcional::Claves("iw.musica_menus", "pistas")) pistas.push_back(std::atoi(k.c_str()));
  auto usa = [&](std::initializer_list<int> quiero) {
    for (int q : quiero)
      if (std::find(pistas.begin(), pistas.end(), q) != pistas.end()) return q;
    return -1;
  };
  if (vista == 1) return usa({74, 82});
  if (vista == 2) return usa({82, 83});
  if (vista == 3) return usa({81, 83});
  return -1;
}
void VolverAlMapa() {   // con g_mu
  g_pasos.clear();
  g_paso = 0;
  Publicar(kMapaIW);
}
// Rango de un combate de IW (Char_ComputeStatGrade, EU 0x2AC0D0 + suma y cortes de Battle_ComputeRankAndRecord,
// EU 0x28A5E0) sobre el bloque de estadisticas que llena LoadWaitBattleMainExitEnd (EU 0x208EA0):
//  - +0x10 = % de vida del jugador (fVar12/max), +0x14 = % de vida del rival, +0x18 = segundos,
//    +0x40 = vida sobre el objetivo de la mision (+0x7d4), +0x44 = dano hecho sobre el objetivo.
//  - Contadores (DS135, traza exacta de EU 0x208EA0): +0x1c = jugador +0x8c56 (marca de golpe directo, la pone
//    HitCountFilter EU 0x233320), +0x20 = jugador +0x8c3c, +0x24 = RIVAL +0x8c44 (mayor racha de carga de ki,
//    Battle_KiChargeTick EU 0x2334F0), +0x28 = RIVAL +0x8c48 (mayor dano de un combo, HitCountFilter), +0x2c/+0x30/
//    +0x34 = jugador +0x8c20/+0x8c1e/+0x8c22, +0x38/+0x3c = jugador +0x8c44/+0x8c48. Los que no tienen escritor en el
//    decompilado (+0x20/+0x2c/+0x30/+0x34) solo los escribe RAMEvents (EU 0x22F9D0) desde los guiones MMI2; el port no
//    ejecuta esos guiones, asi que valen 0 (H8).
//  - Notas (`t.notas` = +0x06 del registro): 1 Defeat, 2 Fight, 3 Endure, 4 Fighter's Road.
//  - Defeat: vida (cortes 24/35/45/55/65/75/85 del decomp = 25/35/... al contar hacia arriba) + tiempo
//    (<60 -> 7, <75 -> 6 ... >=180 -> 1, exacto) + contadores.
//  - Fight: vida + dano hecho (39/50/60/70/80/90/100) + contadores (pesos 1/2/1/2/1).
//  - Endure: vida sobre el objetivo + vida del rival (40/70/75/85/90/95/100) + los cinco contadores DEL REVES
//    (+0x30 > 4, +0x2c < 3, +0x34 < 10, +0x38 < 5, +0x3c < 0x12D; pesos 0/1/1/2/2; ver el comentario de g2).
//  - Fighter's Road: SOLO dos notas (vida + contadores); la tercera llamada de Char_ComputeStatGrade con param_3 = 2
//    cae en el camino por defecto y vale 0. Cortes con param_1 == 1: 13/11/8/5.
//  - Los cuatro contadores exactos (H8): (+0x1c != 0) + 2*(+0x20 >= 1) + 2*(+0x24 >= 5) + 2*(+0x28 > 499) en
//    Defeat/FR, y (+0x1c != 0) + 2*(+0x2c >= 3) + 1*(+0x20 >= 1) + 2*(+0x24 >= 5) + 1*(+0x28 > 499) en Fight.
//    +0x1c = Fin::golpes > 0 (golpe directo), +0x24 = Fin::rival_ki_max (racha de carga del rival) y +0x28 =
//    Fin::rival_combo_dano_max (mayor combo del rival), medidos en pasarela.cpp. +0x20/+0x2c = 0 (guiones MMI2).
int RangoIW(const MisionTablaIW& t, const Fin& f, int segundos, bool exacto, std::array<int, 3>& notas) {
  if (t.notas < 1 || t.notas > 4) return -1;
  auto escala = [](int v, std::initializer_list<int> cortes) {
    int n = 0;
    for (const int c : cortes) n += v >= c;
    return n;
  };
  auto pct = [](int a, int b) { return b > 0 ? a * 100 / b : 0; };
  const int objetivo = t.nivel * 1000;
  const int vida = pct(std::max(0, f.vida[0]), f.vida_max[0]);
  const bool ki_rival = f.rival_ki_max >= 5, dano_rival = f.rival_combo_dano_max > 499;
  auto contadores = [&](bool fight) {
    int c = f.golpes > 0 ? 1 : 0;      // +0x1c != 0: marca de golpe directo (EU 0x233320) = Fin::golpes > 0
    if (fight) {
      // +0x2c (+0x8c20) y +0x20 (+0x8c3c) solo los escriben los guiones MMI2 (RAMEvents EU 0x22F9D0): 0 en el port.
      c += 2 * ki_rival;               // +0x24 >= 5: mayor racha de carga de ki del RIVAL (+0x8c44)
      c += 1 * dano_rival;             // +0x28 > 499: mayor dano de un combo del RIVAL (+0x8c48)
    } else {
      c += 2 * ki_rival;               // +0x24 >= 5 (rival)
      c += 2 * dano_rival;             // +0x28 > 499 (rival)
    }
    return c;
  };
  if (exacto && REXCVAR_GET(dbz3_iw_rango_contadores)) {   // IWFIN/HUECOS-08: los once contadores, cortes del ELF
    const int w30 = f.iw_palabra[0], w2c = f.iw_palabra[1], w34 = f.iw_palabra[2], w20 = f.iw_palabra[3];
    const int directo = f.golpes > 0, vida_n = escala(vida, {25, 35, 45, 55, 65, 75, 85});
    notas[0] = vida_n;
    if (t.notas == 1) {
      notas[1] = 7 - escala(segundos, {60, 75, 90, 120, 150, 180});
      notas[2] = directo + 2 * (w20 >= 1) + 2 * ki_rival + 2 * dano_rival;
    } else if (t.notas == 2) {
      notas[1] = escala(pct(f.vida_max[1] - std::max(0, f.vida[1]), f.vida_max[1] - objetivo), {40, 50, 60, 70, 80, 90, 100});
      notas[2] = directo + 2 * (w2c >= 3) + (w20 >= 1) + 2 * ki_rival + dano_rival;
    } else if (t.notas == 3) {
      notas[0] = 1 + escala(100 - pct(f.vida_max[0] - std::max(0, f.vida[0]), f.vida_max[0] - objetivo), {15, 30, 45, 60, 75, 90});
      notas[1] = escala(pct(std::max(0, f.vida[1]), f.vida_max[1]), {40, 70, 75, 85, 90, 95, 100});
      notas[2] = (w30 > 4) + (w2c >= 3) + (w34 >= 10) + 2 * (f.ki_max < 5) + 2 * (f.combo_dano_max < 301);
    } else if (t.notas == 4) {
      notas[2] = directo + 2 * (w20 >= 1) + 2 * ki_rival + 2 * dano_rival;
      const int suma = notas[0] + notas[2];
      return suma >= 13 ? 4 : suma >= 11 ? 3 : suma >= 8 ? 2 : suma >= 5 ? 1 : 0;
    } else {
      return -1;
    }
    const int suma = notas[0] + notas[1] + notas[2];
    REXLOG_INFO("dbz3 misiones: iw rango contadores: nota {} suma {} (esquivas {}, teletransportes {}, accion 1E {}, ataques tele {}, "
                "ki jugador {}, ki rival {}, combo {}/{}; rival: {} {} {} {})", t.notas, suma, w30, w2c, w34, w20, f.ki_max, f.rival_ki_max,
                f.combo_dano_max, f.rival_combo_dano_max, dbz3::combate::PalabraIW(1, 0), dbz3::combate::PalabraIW(1, 1),
                dbz3::combate::PalabraIW(1, 2), dbz3::combate::PalabraIW(1, 3));
    return suma >= 19 ? 4 : suma >= 16 ? 3 : suma >= 12 ? 2 : suma >= 7 ? 1 : 0;
  }
  int g0 = 0, g1 = 0, g2 = 3;
  if (t.notas == 1) {
    g0 = escala(vida, {25, 35, 45, 55, 65, 75, 85});
    g1 = 7 - escala(segundos, {60, 75, 90, 120, 150, 180});
    g2 = contadores(false);
  } else if (t.notas == 2) {
    g0 = escala(vida, {25, 35, 45, 55, 65, 75, 85});
    const int primer_corte = exacto && REXCVAR_GET(dbz3_iw_rango_fight40) ? 40 : 39;
    g1 = escala(pct(f.vida_max[1] - std::max(0, f.vida[1]), f.vida_max[1] - objetivo),
                {primer_corte, 50, 60, 70, 80, 90, 100});
    g2 = contadores(true);
  } else if (t.notas == 3) {
    g0 = 1 + escala(100 - pct(f.vida_max[0] - std::max(0, f.vida[0]), f.vida_max[0] - objetivo), {15, 30, 45, 60, 75, 90});
    g1 = escala(pct(std::max(0, f.vida[1]), f.vida_max[1]), {40, 70, 75, 85, 90, 95, 100});
    // Decomp EU 0x2AC0D0 (param_3 = 2): el +2 cae cuando el contador esta POR DEBAJO del corte, no por encima:
    //   (+0x30 > 4) + (+0x2c < 3) + (+0x34 < 10) + 2*(+0x38 < 5) + 2*(+0x3c < 0x12d).
    // +0x2c/+0x30/+0x34 solo los escriben los guiones MMI2 (RAMEvents EU 0x22F9D0): 0 en el port. +0x38 = mayor racha
    // de carga de ki del jugador (el port no la mide: 0, que cuenta como < 5). +0x3c = Fin::combo_dano_max (medido).
    // Con los no medidos a 0: 2 + 2*(combo_dano_max < 301). El valor medio 3 anterior no era el del ELF.
    g2 = exacto ? 2 + 2 * (f.combo_dano_max < 301) : 3;
  } else if (t.notas == 4) {   // Fighter's Road: vida + contadores (la 3.a nota vale 0 en Char_ComputeStatGrade)
    notas[0] = escala(vida, {25, 35, 45, 55, 65, 75, 85});
    notas[2] = contadores(false);
    const int suma = notas[0] + notas[2];
    return suma >= 13 ? 4 : suma >= 11 ? 3 : suma >= 8 ? 2 : suma >= 5 ? 1 : 0;
  } else {
    return -1;   // entrenamientos y "dejar ganar": el rango de los puntos
  }
  notas = {g0, g1, g2};
  const int suma = g0 + g1 + g2;
  return suma >= 19 ? 4 : suma >= 16 ? 3 : suma >= 12 ? 2 : suma >= 7 ? 1 : 0;
}
// Traduccion de capsula de IW -> de B3 por el EFECTO (misma tecnica con el mismo nombre y usuario o su misma
// transformacion). DS135: los campos del registro de mision no son IDs de capsula sino INDICES SCD; TablaMisionesIW
// (pasarela_iw.cpp, tabla EU 0x474340) los convierte antes de llegar aqui. Cotejo: hoja "Skill List" del .xlsx de IW
// (ID, nombre, usuario) con la lista de capsulas de B3 (Collector PAL, 580 registros ID/nombre/usuario; la de
// modding resources/Budokai_3_Capsules_IDs.txt coincide). Solo se pone una capsula de B3 cuando la tecnica es la
// misma; las de IW sin equivalente (objetos/transformaciones genericas, tecnicas de GT/Peliculas, justicias de
// Gran Saiyaman 2, Pan...) devuelven 0 y se quedan en el registro con su ID de IW ([H]). Cada caso lleva su nombre.
// Los 85 IDs que usan las 96 misiones dejan 51 con equivalente y 34 sin el (17 son los "Transform!" genericos 793-825).
int CapsulaIWAB3(int iw) {
  switch (iw) {
    // --- Kamehameha y derivadas (misma tecnica, por usuario) ---
    case 1: return 6;      // Kamehameha (Goku) -> B3 6 "Kamehameha (Goku)"
    case 13: return 6;     // Kamehameha (Goku GT) -> B3 6 (misma tecnica; Goku GT es port con moveset donante)
    case 34: return 20;    // Kamehameha (Teen Gohan) -> B3 20
    case 43: return 26;    // Kamehameha (Gohan) -> B3 26
    case 61: return 33;    // Kamehameha (Goten) -> B3 33
    case 106: return 54;   // Kamehameha (Krillin) -> B3 54
    case 133: return 66;   // Kamehameha (Yamcha) -> B3 66
    case 232: return 117;  // Kamehameha (Cell) -> B3 117
    case 415: return 28;   // Super Kamehameha (Teen Gohan) -> B3 28
    case 418: return 28;   // Super Kamehameha (Gohan) -> B3 28
    // --- tecnicas con el mismo nombre y usuario ---
    case 7: return 12;     // Super Dragon Fist (Goku) -> B3 12
    case 25: return 17;    // Masenko (Kid Gohan) -> B3 17
    case 64: return 34;    // Charge (Goten) -> B3 34
    case 67: return 38;    // Galick Gun (Vegeta) -> B3 38
    case 70: return 40;    // Final Impact (Vegeta) -> B3 40
    case 85: return 42;    // Final Flash (Vegeta GT) -> B3 42 (Vegeta)
    case 100: return 51;   // Double Buster (Kid Trunks) -> B3 51
    case 103: return 52;   // Final Cannon (Kid Trunks) -> B3 52
    case 112: return 55;   // Destructo-Disc (Krillin) -> B3 55
    case 115: return 59;   // Destructive Wave (Piccolo) -> B3 59
    case 121: return 60;   // Light Grenade (Piccolo) -> B3 60
    case 136: return 67;   // Wolf Fang Fist (Yamcha) -> B3 67
    case 145: return 74;   // Eagle Kick (Videl) -> B3 74
    case 148: return 75;   // Hawk Arrow (Videl) -> B3 75
    case 202: return 103;  // Rocket Punch (A16) -> B3 103
    case 208: return 105;  // Power Blitz (A17) -> B3 105
    case 211: return 106;  // Energy Field (A17) -> B3 106
    case 220: return 109;  // Destructo-Disc (A18) -> B3 109
    case 244: return 118;  // Energy Field (Cell) -> B3 118
    case 247: return 120;  // Innocence Cannon (Majin Buu) -> B3 120
    case 250: return 121;  // Innocence Express (Majin Buu) -> B3 121
    case 292: return 137;  // Riot Javelin (Bardock) -> B3 137
    case 295: return 138;  // Heat Phalanx (Bardock) -> B3 138
    case 376: return 10;   // Spirit Bomb (Goku) -> B3 10
    case 397: return 10;   // Spirit Bomb (Goku GT) -> B3 10 (misma tecnica)
    case 430: return 43;   // Big Bang Attack (Vegeta) -> B3 43
    case 445: return 43;   // Big Bang Attack (Vegeta GT) -> B3 43 (misma tecnica)
    case 451: return 49;   // Burning Slash (Trunks) -> B3 49
    case 466: return 62;   // Hellzone Grenade (Piccolo) -> B3 62
    case 469: return 61;   // Special Beam Cannon (Piccolo) -> B3 61
    case 475: return 68;   // Spirit Ball (Yamcha) -> B3 68 "Spirit Ball Attack"
    case 481: return 76;   // Videl's Close Call (Videl) -> B3 76
    case 508: return 104;  // Hell Flash (A16) -> B3 104
    case 511: return 107;  // Accel Dance (A17) -> B3 107
    case 526: return 122;  // Angry Explosion (Majin Buu) -> B3 122
    case 550: return 400;  // Saiyan Spirit (Bardock) -> B3 400
    case 885: return 254;  // Senzu Bean (todos) -> B3 254
    // --- transformaciones con la misma capsula ---
    case 384: return 175;  // Fusion (Gogeta SS4) -> B3 175 "Fusion <SS4 Gogeta> (Goku)"
    case 387: return 187;  // Potara (Vegito) -> B3 187 "Potara <Vegito> (Goku)"
    case 426: return 150;  // Fusion (Gotenks) -> B3 150 "Fusion <Gotenks> (Goten)"
    case 529: return 123;  // Absorption (Super Bu) -> B3 123 "Absorption"
    case 559: return 146;  // Minus Energy Power Ball (Omega) -> B3 146
    case 857: return 407;  // Babidi's Brainwashing (Vegeta) -> B3 407 "Babidi's Mind Control"
    default: return 0;
  }
}

// Mision ganada: puntos, record (iw_mejor_N), Zenie al monedero del HUB y avance (iw_hecho = la mas alta superada).
void GanarIW(const Paso& p, const Fin& f) {   // con g_mu
  const int n = p.informe + 1;
  const bool exacto = REXCVAR_GET(dbz3_iw_resultado_original);
  ResultadoDM r;
  r.mision = n;
  r.segundos = p.tiempo > 0 && f.segundos >= 0 ? p.tiempo - f.segundos : int((g_iw_t1.load() - g_iw_t0.load()) / 1000);
  // Los combates de la historia de IW NO tienen puntos: Battle_ComputeRankAndRecord (EU 0x28A5E0) llama a SetScore
  // (EU 0x2AE040) solo para elegir el hueco del record (param_1 == 1 -> +20) y guarda el mejor RANGO de la mision; el
  // resultado ensena TIME y RANK. Este `puntos` es del port (marcador propio; el umbral 3600 es el rango Z del #MSS)
  // y no se pinta en la ficha de mision (Resultado() solo anade SCORE/TOTAL a los minijuegos).
  r.puntos = std::clamp(std::max(0, f.vida[0]) * 4 / 5 + std::max(0, 180 - r.segundos) * 8, 0, 99999);
  r.score = r.puntos;   // DS108: el marcador del port tambien va por el campo SCORE (ficha: BEST SCORE)
  if (exacto) { r.puntos = 0; r.score = -1; }   // IW-A03: la historia no tiene SCORE; el resultado solo lleva TIME y RANK
  {
    std::lock_guard<std::mutex> lk(g_iw_mu);
    // Zenie de IW (descompilacion Ghidra, EU): Char_ComputeScaledStat 0x2ABB80 = +0x0E del registro de la mision x
    // 50/80/100/130/160 segun la dificultad (x200 la sexta; la 77, Gogeta contra Omega, x100 siempre; sin capsula
    // de Zenie: con ella x1,1..x2) y Char_RoundAndScaleStat 0x2ABD90 = + 20/40/60/100 % por el rango 1-4 (no en los
    // entrenamientos 1-10 ni en la 77) y redondeo a la centena. El rango es RangoIW() (Char_ComputeStatGrade
    // 0x2AC0D0 + cortes de Battle_ComputeRankAndRecord 0x28A5E0); los contadores que no expone el guest quedan
    // aproximados con Fin (ver el comentario de RangoIW).
    constexpr int kZeni[6] = {50, 80, 100, 130, 160, 200}, kExtra[5] = {0, 20, 40, 60, 100};
    constexpr int kZeniCapsula[6] = {100, 110, 120, 130, 150, 200};   // +5 del registro de capsulas (1..5)
    if (n >= 1 && n - 1 < int(g_iw_tabla.size())) {
      const auto& mision = g_iw_tabla[size_t(n - 1)];
      r.rango = RangoIW(mision, f, r.segundos, exacto, r.notas);
      if (r.rango >= 0) r.tipo_notas = mision.notas;
    }
    REXLOG_INFO("dbz3 iw resultado combate: mision {} tiempo {} tipo {} notas {} {} {} rango {}",
                r.mision, r.segundos, r.tipo_notas, r.notas[0], r.notas[1], r.notas[2], r.rango);
    const int rango = r.rango >= 0 ? r.rango : PantallaDM::Rango(r.score);
    if (n >= 1 && n - 1 < int(g_iw_tabla.size())) {
      if (exacto) {
        // Char_ComputeScaledStat (EU 0x2ABB80) + Char_RoundAndScaleStat (EU 0x2ABD90), enteros EXACTOS:
        //  77  -> modo 0x4C: premio x100, sin dificultad (la capsula si se aplica) y solo redondeo.
        //  resto -> premio x (50/80/100/130/160/200) [0..5]; capsula de Zeni: base = (base/100) x (110/120/130/150/200).
        //  misiones 1-10 -> sin bonus de rango, pero con el redondeo comun a la centena.
        //  resto -> + (base/100) x (0/20/40/60/100 %) por rango y redondeo a la centena.
        const int cap = PropiedadZeniCapsulaIW(n);
        int base = g_iw_tabla[size_t(n - 1)].premio *
                   (n == 77 ? 100 : kZeni[std::clamp(g_iw_dificultad, 0, 5)]);
        if (cap > 0) base = base / 100 * kZeniCapsula[std::clamp(cap, 1, 5)];
        if (n == 77 || n <= 10) {
          r.zeni = (base + 50) / 100 * 100;
        } else {
          const int extra = base / 100 * kExtra[std::clamp(rango, 0, 4)];
          r.zeni = (base + extra + 50) / 100 * 100;
        }
        if (cap > 0)
          REXLOG_INFO("dbz3 misiones: iw: capsula de Zenie nivel {} en la mision {}: Zenie {} (ELF 0x2ABB80)",
                      cap, n, r.zeni);
      } else {
        const int base = g_iw_tabla[size_t(n - 1)].premio * (n == 77 ? 100 : kZeni[std::clamp(g_iw_dificultad, 0, 4)]);
        const int extra = n <= 10 || n == 77 ? 0 : base / 100 * kExtra[std::clamp(rango, 0, 4)];
        r.zeni = (base + extra + 50) / 100 * 100;
      }
    }
  }
  // Como IW (Battle_ComputeRankAndRecord, EU 0x28A5E0): los combates guardan el mejor RANGO de cada mision (sin
  // puntos; los puntos son de los minijuegos). iw_rango_N = rango + 1 (0 = sin superar).
  {
    const std::string legado = "iw_rango_" + std::to_string(n);
    const std::string clave = ClaveRegistroIW("iw_rango_", n, g_iw_dificultad);
    const int antes = LeerProgreso(clave, 0), ahora = (r.rango >= 0 ? r.rango : PantallaDM::Rango(r.score)) + 1;
    r.nuevo_record = ahora > antes;
    if (r.nuevo_record) GuardarProgresoBatch({{clave, ahora}, {legado, std::max(ahora, LeerProgreso(legado, 0))}});
    REXLOG_INFO("dbz3 iw registro: mision {} dificultad {} rango {} -> {}", n, g_iw_dificultad, antes, std::max(antes, ahora));
    r.mejor = std::max(antes, ahora);
    RangoMejora("rango_iw_" + std::to_string(n), ahora, 30, 20);   // escalafon: 30 por rango mejorado, 20 la 1.a vez
    // DS108: BEST SCORE de la ficha (iw_mejor_N = mejor SCORE de la mision; 0 = sin marca -> guion). Es el marcador
    // que el registro del original guarda junto al rango (Battle_ApplyResultRewards EU 0x28A020, campos +0x14/+0x18
    // del bloque por mision; fama y valor exacto del original [H], ver informe). IW-A03: con el ajuste original NO se
    // escribe (la historia no tiene SCORE); las partidas viejas conservan su clave y la ficha sigue leyendola.
    const std::string clave_score = "iw_mejor_" + std::to_string(n);
    if (!exacto && r.score > LeerProgreso(clave_score, 0)) GuardarProgreso(clave_score, r.score);
  }
  // Zení a lo ganado: Battle_ApplyResultRewards (EU 0x28A020) suma el premio (pi[0x5a], el de Char_RoundAndScaleStat) a
  // DOS monederos de la campaña (iRam005c154c y iRam005c1550) con tope 0xF41DC = 999900. El monedero del port es el
  // común del proyecto (rpg.cpp, tope propio): `iw_zeni` lleva lo acumulado por la campaña de IW para no pasar del tope
  // del original; el resultado enseña el premio entero, como el juego, aunque ya no quepa.
  r.saldo = AbonarPremioIW(r.zeni);
  if (r.saldo < 0) REXLOG_WARN("dbz3 misiones: iw: premio sin confirmar");
  // Tecnicas/capsulas equipadas del jugador en la mision (DS135). El registro guarda 8 INDICES SCD por luchador
  // (+0x1E/+0x20/+0x22 y +0x2C..+0x34; EU 0x2AC9C0 DragonMissionCapsulesCapsuleActivation/SkillMenuCapsuleSelection)
  // y TablaMisionesIW los convierte a ID de capsula con la tabla EU 0x474340. NO son recompensas: Battle_ApplyResultRewards
  // (EU 0x28A020) no lee el registro; el Skill Edit de la mision (EU 0x2FAD10) usa esta lista como equipamiento del
  // jugador. El port no tiene inventario de capsulas de IW ni de B3 fuera de Edit Skills, asi que se guardan en
  // `iw_cap_<mision>_<k>` (IDs de IW) y se traducen a la capsula de B3 con el MISMO efecto (CapsulaIWAB3); las que no
  // existen en B3 se quedan con su ID de IW ([H]).
  if (n >= 1 && n <= kMisionesDM && n - 1 < int(g_iw_tabla.size())) {   // solo Dragon Mission (Road: el jugador es el elegido)
    int tec[8] = {};
    const int ntec = TecnicasMisionIW(n, tec, 8);
    std::string iw_caps, b3_caps;
    for (int k = 0; k < ntec; ++k) {
      const int c = tec[k];
      if (c <= 0) continue;
      iw_caps += (iw_caps.empty() ? "" : ",") + std::to_string(c);
      GuardarProgreso("iw_cap_" + std::to_string(n) + "_" + std::to_string(k), c);   // para el inventario futuro
      if (const int b3 = CapsulaIWAB3(c); b3 > 0)
        b3_caps += (b3_caps.empty() ? "" : ",") + std::to_string(b3);
      else
        REXLOG_INFO("dbz3 misiones: iw: tecnica {} de IW sin capsula equivalente en B3 [H]", c);
    }
    REXLOG_INFO("dbz3 misiones: iw: tecnicas equipadas de la mision {}: {} (en B3: {})", n,
                iw_caps.empty() ? "ninguna" : iw_caps, b3_caps.empty() ? "ninguna" : b3_caps);
  }
  // El premio normal de un combate de Dragon Mission (EU 0x28A020, tipo 1) no fuerza las siete Bolas.
  // Se conserva la Bola al azar del port y el guardado existente. Fighter's Road usa su propio avance.
  if (n >= 1 && n <= kMisionesDM) {
    static std::mt19937 azar{std::random_device{}()};
    const int bolas = (LeerProgreso("iw_bolas", 0) & 0x7F) | (1 << (azar() % 7));
    GuardarProgreso("iw_bolas", bolas);
    REXLOG_INFO("dbz3 misiones: iw: Bolas del dragon {:#04x} (mision {})", bolas, n);
  }
  if (const auto dm = DM()) g_iw_despues = VideoIW(*dm, 1, n - 1, true);   // FD02 tras la 11...
  const char* clave_hecho = n > kMisionesDM ? "iw_road_hecho" : "iw_hecho";   // Fighter's Road: su avance
  const int hecho = std::max(LeerProgreso(clave_hecho, n > kMisionesDM ? kMisionesDM : 0), n);
  if (n == 77 && LeerProgreso("iw_creditos", -1) != 2) {
    GuardarProgresoBatch({{clave_hecho, hecho}, {"iw_creditos", 1}});
    g_iw_creditos_pendientes = true;
  } else {
    GuardarProgreso(clave_hecho, hecho);
  }
  REXLOG_INFO("dbz3 misiones: iw: avance {} = {} (mision {})", clave_hecho, hecho, n);   // PAQ_MUNDO/2.B
  if (exacto)
    REXLOG_INFO("dbz3 misiones: iw: mision {} superada: {} s, rango {} (record {}), {} Zenie, hechas hasta la {}",
                n, r.segundos, r.rango >= 0 ? r.rango : PantallaDM::Rango(r.puntos), r.mejor, r.zeni, hecho);
  else
    REXLOG_INFO("dbz3 misiones: iw: mision {} superada: {} s, score {} (record {}), rango {}, {} Zenie, hechas hasta la {}",
                n, r.segundos, r.score, r.mejor, r.rango >= 0 ? r.rango : PantallaDM::Rango(r.score), r.zeni, hecho);
  g_iw_res = r;
  g_iw_vista = 2;
}

// ---- Avance ----
bool EnContents() { return g_modo == kSagaB1 && !g_b1_directo && g_cap_actual >= 0; }
void VolverAContents() {   // con g_mu: del capitulo al Contents
  g_pasos.clear();
  g_paso = 0;
  g_cap_actual = -1;
  g_regs_cap.clear();
  Publicar(kContenidosF);
}
void CapituloSuperado() {   // con g_mu: abre el siguiente capitulo de la saga
  const int c = g_cap_actual;
  if (c < 0 || c >= kCapsB1) return;
  const int s = b1prog::SagaDe(c), li = b1prog::Local(c);
  const int abiertos = b1prog::AbiertosTras(LeerProgreso(ClaveCap(s), 1), s, li);
  // TRG1-F2: ademas de abrir el siguiente, se anota el capitulo como superado (el ultimo de una saga no tiene "siguiente").
  GuardarProgresoBatch({{ClaveCap(s), abiertos}, {b1prog::ClaveHechos(s), b1prog::HechosTras(LeerProgreso(b1prog::ClaveHechos(s), 0), li)}});
  REXLOG_INFO("dbz3 misiones: contents: capitulo {} de la saga {} superado ({} abiertos)", li + 1, s + 1, abiertos);
}
// Filas (base 1) del ELF del jugador. Para las colas D0 resueltas hasta el
// retorno (pantalla 5/6), se conservan los combates normales en orden. En
// 1/2/22/27 solo se porta el primer combate: no se simulan sus salidas.
// Namekian 1 (global 8) usa reglas especiales: sin combate, escena 1930 (con dbz3_historia_b1_cine) y titulo.
constexpr int kPal[kCapsB1][3] = {
      {2}, {6}, {34, 7}, {3}, {4}, {5}, {35, 36, 37},
      {}, {13, 14}, {8, 9, 41}, {15}, {16}, {10}, {11}, {12}, {17, 18, 19}, {20},
      {42}, {27, 28}, {21}, {22}, {29}, {30}, {23}, {24}, {43, 25}, {26}, {31, 32}, {33}};

bool HistoriaPal(const DatosB1& d) {
  // Region aceptada (historia_b1_regiones.h): la PAL medida, u otra si el jugador lo pide.
  return dbz3::pasarela::HistoriaRegionAceptada(
      d.historia.size(), std::filesystem::path(d.elf).filename().string(),
      REXCVAR_GET(dbz3_historia_b1_otra_region));
}

bool PlanNamekD5(int c, const DatosB1& d) {
  return c >= kCapsBase[1] + 1 && c <= kCapsBase[1] + 3 &&
         REXCVAR_GET(dbz3_historia_b1) && HistoriaPal(d) && d.ruta == IsoPs2(0);
}

// DLC B1: un capitulo que necesita a Zarbon o Dodoria sin su mod generado queda bloqueado (no se regala).
bool CapituloFaltaDlc(int c, const DatosB1& d) {
  // D8: IdPort copia el mapa de ports; los dos ids se resuelven como mucho cada 0,5 s, no por fila y fotograma.
  static int z = -1, dd = -1;
  static std::chrono::steady_clock::time_point t_ids{};
  const auto ahora = std::chrono::steady_clock::now();
  if (t_ids == std::chrono::steady_clock::time_point{} || ahora - t_ids > std::chrono::milliseconds(500)) {
    z = LuchadorB1(kZarbonB1);
    dd = LuchadorB1(kDodoriaB1);
    t_ids = ahora;
  }
  if (z >= 0 && dd >= 0) return false;
  const auto falta = [&](int id) { return (id == kZarbonB1 && z < 0) || (id == kDodoriaB1 && dd < 0); };
  const auto requiere = [&](const int (&regs)[3]) {
    for (int r : regs) if (r > 0 && r <= int(d.historia.size())) {
      const auto& b = d.historia[size_t(r - 1)];
      if (falta(b.jugador_b1) || falta(b.rival_b1)) return true;
    }
    return false;
  };
  if (PlanNamekD5(c, d)) return requiere(kPal[c]);
  return requiere(kRegsCap[c]) || (REXCVAR_GET(dbz3_historia_b1) && HistoriaPal(d) && requiere(kPal[c]));
}

// TRG1-ABRIR12: escenas 3D de cada capitulo, sacadas del original sin juego (fabrica/TRG1/abrir12/cadena.py): b1.elf
// 0x34F420 guarda el SPX de entrada de los 29 capitulos (b1.c:124196, FUN_002171d0(8, spx)) y cada guion acaba con el
// builtin 208 `siguiente`: pantalla 8 = otro SPX, 9 = combate (fila n+1; n <= -3: fila 31-n), 33/6 = fin. Entradas
// {spx, combate de kPal ante el que va (-1 = tras el ultimo)}. Las filas de combate de la cadena coinciden con kPal.
struct CineCap { int spx = 0, antes = 0; };
constexpr CineCap kCinesB1[kCapsB1][3] = {
    {{1910, 0}}, {{1912, 0}}, {{1914, 0}, {1916, 1}, {1918, -1}}, {{1919, 0}}, {}, {{1923, 0}, {1925, -1}},
    {{1927, 0}, {1929, -1}},
    {{1930, -1}}, {{1933, 0}, {1936, 1}}, {{1939, 0}}, {{1943, 0}}, {{1945, 0}, {1946, -1}}, {{1950, 0}}, {{1952, 0}},
    {{1954, -1}}, {{1955, 0}}, {{1960, -1}},
    {{1962, 0}}, {{1964, 1}}, {{1965, 0}}, {{1969, 0}}, {{1971, 0}}, {{1973, 0}}, {{1974, 0}}, {{1978, 0}},
    {{1980, 0}, {1982, -1}}, {{1984, 0}, {1985, -1}, {1994, -1}}, {{1989, 0}}, {{1991, 0}, {1993, -1}}};

// Carga (en un hilo) la escena `spx`; si su cache no esta, antes la rehace desde la ISO del jugador con la receta de
// `mod center hd/historia_b1` (el release no lleva datos del juego).
std::shared_future<std::shared_ptr<cine1910::Player>> CargarCineB1(int spx, const std::filesystem::path& iso) {
  const std::string nombre = "escena_" + std::to_string(spx);
  const auto cache = dbz3::settings::UserDataRoot() / "cache_ps2" / "b1" / nombre;
  const auto recetas = dbz3::ModsRoot().parent_path() / "mod center hd" / "historia_b1";
  std::packaged_task<std::shared_ptr<cine1910::Player>()> cargar(
      [cache, nombre, recetas, spx, iso, idioma = dbz3::settings::Language()]() -> std::shared_ptr<cine1910::Player> {
        using Perfil = cine1910::PerfilB1;
        const auto inicio = Perfil::Reloj::now();
        std::error_code ec;
        if (!std::filesystem::is_regular_file(cache / (nombre + ".toml"), ec)) {
          std::string error;
          std::filesystem::create_directories(cache.parent_path(), ec);
          if (!dbz3::pasarela::GenerarCacheB1(iso, recetas, spx, cache, error)) {
            REXLOG_WARN("dbz3 historia B1: no se pudo preparar la escena {}: {}", spx, error);
            return {};
          }
          REXLOG_INFO("dbz3 historia B1: cache de la escena {} rehecha desde la ISO del jugador", spx);
        }
        const auto lectura = Perfil::Reloj::now();
        auto p = cine1910::Cargar(cache, iso, idioma, (nombre + ".toml").c_str());
        if (p && (p->perfil.activo = Perfil::Habilitado())) {
          size_t mascara = 0;
#if REX_PLATFORM_WIN32
          DWORD_PTR sistema = 0;
          GetProcessAffinityMask(GetCurrentProcess(), &mascara, &sistema);
#ifdef DBZ3_B1_FILTRO_FMA
          REXLOG_INFO("B1fma disponible={}", int(cine1910::FiltroFmaB1()));
#endif
#endif
          REXLOG_INFO("B1carga {} cache_ms={:.3f} recursos_ms={:.3f} salida_ms={:.3f} afinidad={}",
                      spx, Perfil::Ms(inicio,lectura), Perfil::Ms(lectura,Perfil::Reloj::now()),
                      p->salida*1000/cine1910::kRate, mascara);
        }
        return p;
      });
  auto f = cargar.get_future().share();
  std::thread(std::move(cargar)).detach();
  return f;
}

void EntrarCapitulo(int c) {   // con g_mu: lanza el capitulo c (global 0..28) desde el Contents
  c = std::clamp(c, 0, kCapsB1 - 1);
  const auto fuente = DatosLeidos();
  if (!fuente || CapituloFaltaDlc(c, *fuente)) return;
  const bool namek_d5 = PlanNamekD5(c, *fuente);
  g_cap_actual = c;
  GuardarProgreso(b1prog::ClaveUltimo(), c + 1);   // el Contents vuelve a este capitulo
  g_regs_cap.clear();
  for (int r : kRegsCap[c]) if (r > 0) g_regs_cap.push_back(r);
  const auto datos = REXCVAR_GET(dbz3_historia_b1) ? fuente : nullptr;
  const bool pal = datos && HistoriaPal(*datos) && datos->ruta == IsoPs2(0);
  const bool saiyan1 = c == 0 && pal &&
      datos->historia[1].jugador_b1 == 0 && datos->historia[1].rival_b1 == 9;
  int laminas = pal ? PrepLaminasB1(c, saiyan1) : 0;
  if (!laminas && saiyan1) laminas = PrepLaminasB1(c, false);
  // En Namek 2..4 el titulo es opcional, la cadena de combates no.
  if ((pal || namek_d5) && kPal[c][0] && (c != 0 || saiyan1)) {
    std::vector<int> plan;
    for (int r : kPal[c]) if (r) {
      const auto& b = datos->historia[size_t(r - 1)];
      if (b.modo != 0 || LuchadorB1(b.jugador_b1) < 0 || LuchadorB1(b.rival_b1) < 0) {
        plan.clear();
        break;
      }
      plan.push_back(r);
    }
    if (!plan.empty()) {
      REXLOG_INFO("dbz3 misiones: historia B1: capitulo {} plan PAL: {} combates, primer registro {}",
                  c + 1, plan.size(), plan.front());
      g_regs_cap = std::move(plan);
    } else if (namek_d5) {
      REXLOG_WARN("dbz3 misiones: historia B1: capitulo {} plan PAL incompleto; no se inicia", c + 1);
      return VolverAContents();
    }
  }
  g_intentos = 0;
  g_b1_vida = 0, g_b1_ki = -1;
  // No llamar a PasosDe con registros vacios: eso cargaria la saga directa de Vegeta.
  g_pasos = g_regs_cap.empty() ? std::vector<Paso>{} : PasosDe(kSagaB1);
  if (namek_d5 && std::count_if(g_pasos.begin(), g_pasos.end(),
                                [](const Paso& p) { return p.tipo == kCombate; }) < int(g_regs_cap.size())) {
    REXLOG_WARN("dbz3 misiones: historia B1: capitulo {} faltan pasos de combate", c + 1);
    return VolverAContents();
  }
  if (laminas) {
    std::vector<Paso> intro;
    for (int i = 0; i < laminas; ++i) {
      Paso p;
      p.lamina_b1 = i;
      intro.push_back(std::move(p));
    }
    const auto primer = std::find_if(g_pasos.begin(),g_pasos.end(),[](const Paso& p){return p.tipo == kCombate;});
    if (saiyan1 && laminas == 9 && primer != g_pasos.end() && !g_regs_cap.empty() && g_regs_cap.front() == 2 &&
        REXCVAR_GET(dbz3_historia_b1_cine)) {
      Paso cine;
      // PRUEBA: DBZ3_TEST_CINE_B1=<spx> pone otra escena B1 en lugar de la 1910.
      const char* prueba_cine = std::getenv("DBZ3_TEST_CINE_B1");
      cine.cine_spx = prueba_cine ? std::atoi(prueba_cine) : 1910;
      cine.salto_cine = 8;   // las 8 laminas de subtitulos: la escena ya los lleva
      intro.insert(intro.begin(),std::move(cine));
    }
    g_pasos.insert(g_pasos.begin(), intro.begin(), intro.end());
    if (laminas == 9) REXLOG_INFO("dbz3 misiones: historia B1: Saiyan 1, 8 subtitulos y titulo; combate registro 2");
  }
  // TRG1-ABRIR12: las escenas 3D de los demas capitulos, en su sitio respecto a los combates del plan PAL (kCinesB1).
  // Solo con el plan PAL completo (g_regs_cap == kPal[c]); Saiyan 1 ya lleva la suya delante (arriba).
  const int n_pal = int(std::count_if(std::begin(kPal[c]), std::end(kPal[c]), [](int r) { return r != 0; }));
  if (c != 0 && pal && REXCVAR_GET(dbz3_historia_b1_cine) && n_pal > 0 && int(g_regs_cap.size()) == n_pal &&
      std::equal(g_regs_cap.begin(), g_regs_cap.end(), std::begin(kPal[c]))) {
    std::vector<size_t> combates;
    for (size_t i = 0; i < g_pasos.size(); ++i) if (g_pasos[i].tipo == kCombate) combates.push_back(i);
    for (int k = 2; k >= 0 && !combates.empty(); --k) {   // de atras adelante: los indices anteriores siguen valiendo
      const auto& e = kCinesB1[c][k];
      if (!e.spx) continue;
      const size_t donde = e.antes == 0 ? 0
                         : e.antes > 0 && size_t(e.antes) <= combates.size() ? combates[size_t(e.antes) - 1] + 1
                                                                             : combates.back() + 1;
      Paso cine;
      cine.cine_spx = e.spx;
      g_pasos.insert(g_pasos.begin() + std::ptrdiff_t(donde), std::move(cine));
      REXLOG_INFO("dbz3 misiones: historia B1: capitulo {} escena {} en el paso {}", c + 1, e.spx, donde);
    }
  }
  // F1C (B1-03): camino "solo escena" para un capitulo sin combates portados (Namekian 1: sus filas 38-40 llevan reglas
  // especiales). La cadena del original (abrir12/cadena.json) es SPX 1930 -> titulo 2464 -> guiones de combate: la escena
  // de entrada va delante del titulo.
  if (pal && REXCVAR_GET(dbz3_historia_b1_cine) && n_pal == 0 && g_regs_cap.empty() && !g_pasos.empty() &&
      kCinesB1[c][0].spx) {
    Paso cine;
    cine.cine_spx = kCinesB1[c][0].spx;
    g_pasos.insert(g_pasos.begin(), std::move(cine));
    REXLOG_INFO("dbz3 misiones: historia B1: capitulo {} solo escena {}", c + 1, kCinesB1[c][0].spx);
  }
  if (g_regs_cap.empty()) {   // CIERRE34 lote D: capitulo sin combates (Namekian 1): se avisa antes de darlo por visto
    Paso aviso;
    aviso.texto = {"Este capítulo aún no tiene combates en esta versión.", "This chapter has no battles yet in this version."};
    g_pasos.push_back(aviso);
    REXLOG_INFO("dbz3 misiones: contents: capitulo {} sin combate: aviso", c + 1);
  }
  g_paso = 0;
  REXLOG_INFO("dbz3 misiones: contents: capitulo {} ({} pasos, registros {})", c + 1, g_pasos.size(), g_regs_cap.size());
  if (g_pasos.empty()) {   // ningun luchador disponible en B3: no se regala el capitulo (dsREV)
    REXLOG_WARN("dbz3 misiones: contents: capitulo {} sin luchadores importados en B3: no se marca superado", c + 1);
    return VolverAContents();
  }
  Publicar(kPantalla);
}
void Salir() {   // con g_mu: al menu de la pasarela (se guarda donde iba)
  if (EnContents()) return VolverAContents();
  if (g_modo == kIW && DM() && g_fase != kMapaIW && g_fase != kMenu) {   // IW: de la ficha o la derrota, al mapa
    g_iw_vuelta_combate = true;   // H03: la derrota vuelve al mapa sin repetir la intro de 100 cuadros
    g_iw_vista = 0;
    return VolverAlMapa();
  }
  if (g_modo != kTablero && g_fase != kMenu) GuardarProgreso(kClaves[g_modo], g_paso);
  g_pasos.clear();
  g_paso = 0;
  Publicar(kMenu);
}
void Terminar() {   // con g_mu: modo completado
  REXLOG_INFO("dbz3 misiones: {} completado", kClaves[g_modo]);
  // El Contents experimental solo usa las claves de desbloqueo b1_capN.
  // El indice de paso con laminas no pertenece a la saga directa de Vegeta.
  if (g_modo != kTablero && !EnContents())   // dsREV: Contents nunca pisa el progreso de la saga directa
    GuardarProgreso(kClaves[g_modo], 0);
  if (EnContents()) {
    CapituloSuperado();
    return VolverAContents();
  }
  if (g_modo == kBuu) {
    g_absorbidos = 1;
    GuardarProgreso("buu_absorbidos", 1);
  }
  g_pasos.clear();
  g_paso = 0;
  Publicar(kMenu);
}
void Siguiente() {   // con g_mu
  ++g_paso;
  g_intentos = 0;
  if (g_paso >= int(g_pasos.size())) {
    if (g_modo == kTablero) return VolverAlTablero();
    if (g_modo == kIW && DM()) return VolverAlMapa();
    return Terminar();
  }
  if (g_modo != kTablero && !EnContents())   // dsREV: Contents nunca pisa el progreso de la saga directa
    GuardarProgreso(kClaves[g_modo], g_paso);
  Publicar(kPantalla);
}

// G01-iw-iso B-04 (studies 2): la cache de video (user_data/dbz3/cache_ps2/iw) no llevaba sello de origen, asi que
// al cambiar de ISO se servia el SFD viejo. El sello guarda ruta, tamano, fecha y una huella FNV-1a de los extremos
// de la ISO; si no coincide, la cache se aparta a iw_viejo_<ticks> (no se borra) y se vuelve a extraer.
std::string HuellaFuente(const std::filesystem::path& p) {
  std::ifstream f(p, std::ios::binary);
  if (!f) return {};
  constexpr std::streamoff kMuestra = 64 * 1024;
  f.seekg(0, std::ios::end);
  const std::streamoff tam = f.tellg();
  if (tam < 0) return {};
  uint64_t h = 1469598103934665603ull;
  auto leer = [&](std::streamoff off, std::streamsize n) {
    std::vector<char> b(static_cast<size_t>(n));
    f.clear();
    f.seekg(off);
    f.read(b.data(), n);
    for (std::streamsize i = 0; i < f.gcount(); ++i) {
      h ^= uint8_t(b[size_t(i)]);
      h *= 1099511628211ull;
    }
  };
  leer(0, std::streamsize(std::min<std::streamoff>(kMuestra, tam)));
  if (tam > kMuestra) leer(tam - kMuestra, std::streamsize(kMuestra));
  char hex[17] = {};
  std::snprintf(hex, sizeof hex, "%016llx", static_cast<unsigned long long>(h));
  return std::string(hex);
}

std::string SelloFuenteIw(const std::filesystem::path& j) {
  std::error_code ec;
  if (j.empty() || std::filesystem::is_directory(j, ec)) return {};   // carpeta extraida: no hay cache
  const auto tam = std::filesystem::file_size(j, ec);
  if (ec) return {};
  const auto fecha = std::filesystem::last_write_time(j, ec);
  if (ec) return {};
  return j.string() + "|" + std::to_string(tam) + "|" + std::to_string(static_cast<long long>(fecha.time_since_epoch().count())) + "|" +
         HuellaFuente(j);
}

void PrepararCacheIw(const std::filesystem::path& j) {
  const std::string sello = SelloFuenteIw(j);
  if (sello.empty()) return;
  std::error_code ec;
  const std::filesystem::path cache = dbz3::settings::UserDataRoot() / "cache_ps2" / "iw";
  std::ifstream f(cache / ".fuente", std::ios::binary);
  const std::string previo((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  if (previo == sello) return;
  if (std::filesystem::exists(cache, ec)) {
    const auto ticks = std::chrono::system_clock::now().time_since_epoch().count();
    const std::filesystem::path viejo = cache.parent_path() / ("iw_viejo_" + std::to_string(ticks));
    std::filesystem::rename(cache, viejo, ec);
    if (ec)
      REXLOG_WARN("dbz3 misiones: iw: no se pudo apartar la cache vieja de video ({}); se reextrae igualmente",
                  ec.message());
    else
      REXLOG_INFO("dbz3 misiones: iw: la ISO de origen cambio; cache de video anterior en {}", viejo.string());
  }
  std::filesystem::create_directories(cache, ec);
}

void SellarCacheIw(const std::filesystem::path& j) {
  const std::string sello = SelloFuenteIw(j);
  if (sello.empty()) return;
  std::error_code ec;
  const std::filesystem::path cache = dbz3::settings::UserDataRoot() / "cache_ps2" / "iw";
  std::filesystem::create_directories(cache, ec);
  std::ofstream f(cache / ".fuente", std::ios::binary | std::ios::trunc);
  f << sello;
}

// M2 (mod opcional iw.video_apertura): la apertura de la copia de IW al entrar al modo, una vez por sesion. El
// original lo tiene junto a las etiquetas "# VS MODE #" y "# OPENING #" (R7/mapa_recursos/musica_video.md A5) y su
// pantalla exacta sigue sin resolver [H] (opcional.toml: "modo de arranque exacto sin confirmar"); aqui se usa la
// entrada al Dragon Mission, que es cuando el port abre IW. La ISO puede ser carpeta o .iso (cache con sello).
void VideoAperturaIW() {
  if (!dbz3::opcional::Activo("iw.video_apertura")) return;
  static bool hecho = false;
  if (hecho) return;
  // G01-iw-iso B-01: IW USA trae USR/OPENING2.SFD; la ISO EU solo trae USR/OPENING.SFD.
  // El ELF EU mide 3786800 B (SLES_553.47), frente a 3784752 B (SLUS_218.42).
  std::vector<std::string> rutas;
  const std::string config = dbz3::opcional::Texto("iw.video_apertura", "ruta_iso", "USR/OPENING2.SFD");
  if (!config.empty()) rutas.push_back(config);
  const auto elf = dbz3::pasarela::LeerElf(BuscarJuego("infinite world"));
  const bool europeo = elf.size() == 3786800;
  const char* preferida = europeo ? "USR/OPENING.SFD" : "USR/OPENING2.SFD";
  const char* alternativa = europeo ? "USR/OPENING2.SFD" : "USR/OPENING.SFD";
  for (const char* r : {preferida, alternativa})
    if (std::find(rutas.begin(), rutas.end(), r) == rutas.end()) rutas.emplace_back(r);
  const std::filesystem::path fuente = BuscarJuego("infinite world");
  if (fuente.empty()) {
    REXLOG_WARN("dbz3 misiones: iw: video de apertura: no hay copia de Infinite World en ps2_games");
    return;
  }
  PrepararCacheIw(fuente);
  std::filesystem::path p;
  std::string usado;
  for (const std::string& r : rutas) {
    p = dbz3::opcional::ArchivoDeJuegoPs2("iw", r);
    if (!p.empty()) {
      usado = r;
      break;
    }
    REXLOG_WARN("dbz3 misiones: iw: video de apertura: {} no esta en {}", r, fuente.string());
  }
  if (p.empty()) {   // sin copia de IW (o sin ninguno de los dos nombres): se reintenta al reentrar
    REXLOG_WARN("dbz3 misiones: iw: video de apertura: no se reproduce (faltan USR/OPENING2.SFD y USR/OPENING.SFD)");
    return;
  }
  SellarCacheIw(fuente);
  hecho = true;
  const bool ok = dbz3::video::Reproducir(p);
  REXLOG_INFO("dbz3 misiones: iw: video de apertura (mod iw.video_apertura): {} de {} ({})", usado, fuente.string(),
              ok ? "reproduciendo" : "no se pudo abrir");
}

void Entrar(int m) {   // con g_mu: desde el menu
  if (m == kSagaB1 && !HistoriaB1Activa()) return;
  g_modo = m;
  ActualizarReviveNave();
  g_intentos = 0;
  if (m == kTablero) {
    b2::Entrar();
    return VolverAlTablero();
  }
  if (m == kNave) {
    nave::Entrar();
    return VolverANave();
  }
  if (m == kIW && DM()) {   // Dragon Mission: el mapa del mundo de IW, con el cursor en la mision abierta
    g_iw_vista = 0;
    g_iw_mision = -1;
    const int hecho = LeerProgreso("iw_hecho", 0);
    const int creditos = LeerProgreso("iw_creditos", -1);
    // Las partidas anteriores no registraban el video. El rango de la 77 acredita la victoria;
    // iw_hecho puede ser mayor por haber ganado una mision extra antes de la 77.
    g_iw_creditos_pendientes = creditos == 1 || (creditos < 0 && hecho >= 77 && LeerProgreso("iw_rango_77", 0) > 0);
    REXLOG_INFO("dbz3 misiones: iw: mapa de Dragon Mission (hechas hasta la {})", hecho);
    VideoAperturaIW();   // M2 (mod opcional iw.video_apertura)
    return VolverAlMapa();
  }
  if (m == kSagaB1 && !g_b1_directo) {   // la historia de B1 se elige en su pantalla Contents
    LeerArteContents();
    g_cap_actual = -1;
    g_regs_cap.clear();
    g_cont_fila = g_cont_scroll = 0;
    {   // TRG1-F2: cursor en el ultimo capitulo elegido (recortado a lo abierto)
      const int ult = LeerProgreso(b1prog::ClaveUltimo(), 0);
      const int sg = ult >= 1 && ult <= kCapsB1 ? b1prog::SagaDe(ult - 1) : 0;
      const auto cur = b1prog::CursorDe(ult, LeerProgreso(ClaveCap(sg), 1));
      g_cont_saga = cur.saga;
      g_cont_fila = cur.fila;
      g_cont_scroll = std::clamp(cur.fila - 4, 0, std::max(0, kCapsSaga[cur.saga] - 5));
    }
    REXLOG_INFO("dbz3 misiones: contents: abierto (saga {})", g_cont_saga + 1);
    return Publicar(kContenidosF);
  }
  g_regs_cap.clear();
  g_pasos = PasosDe(m);
  g_paso = std::clamp(LeerProgreso(kClaves[m], 0), 0, std::max(0, int(g_pasos.size()) - 1));
  // se sigue desde la charla de antes del combate pendiente
  while (g_paso > 0 && g_pasos[size_t(g_paso)].tipo != kCharla && g_pasos[size_t(g_paso - 1)].tipo == kCharla) --g_paso;
  if (m == kBuu) {
    g_absorbidos = LeerProgreso("buu_absorbidos", 1) | 1;
    g_forma_bu = 0;
  }
  REXLOG_INFO("dbz3 misiones: {} ({} pasos) desde el paso {}", kClaves[m], g_pasos.size(), g_paso + 1);
  Publicar(kPantalla);
}

bool Lanzar() {   // con g_mu
  const Paso& p = g_pasos[size_t(g_paso)];
  // PRUEBA (R1): DBZ3_TEST_RECHAZO=N hace que el conector rechace N pedidos seguidos, para probar que un combate que
  // no arranca no deja el turno colgado (b2::CombateRechazado, pasarela_misiones.cpp: CombateTablero).
  static int rechazos = std::getenv("DBZ3_TEST_RECHAZO") ? std::atoi(std::getenv("DBZ3_TEST_RECHAZO")) : 0;
  if (rechazos > 0) {
    --rechazos;
    REXLOG_WARN("dbz3 misiones: prueba: se rechaza el combate a proposito (quedan {})", rechazos);
    return false;
  }
  int escenario = 0;
  if (p.escenario >= 0) {
    escenario = p.escenario;
  } else if (p.mapa < 0) {
    escenario = EscenarioB3(p.texto_propio);
  } else {
    escenario = EscenarioPorMapa(p.mapa);
  }
  const int forma1 = p.forma1;
  Reglas reglas = p.reglas;
  if (p.arrastra_ki_b1 && g_b1_ki >= 0) reglas.ki_jugador = float(g_b1_ki) / 1000.0f;   // 1000 de ki = 1 barra
  g_hud_golpes = 0;
  g_hud_tipo = p.reglas.golpes > 0 ? 1 : p.reglas.sin_atacar ? 2 : 0;
  g_hud_meta = p.reglas.golpes > 0 ? p.reglas.golpes : p.vida_minima;
  reglas.contador = &g_hud_golpes;
  if (g_modo == kBuu && p.jugador == kSuperBu) reglas.traje_jugador = std::max(0, TrajeBu(g_forma_bu));
  g_iw_t0 = NowMs();
  int vida1 = (g_modo == kTablero || g_modo == kNave) && g_vida > 0 ? -g_vida : 0;   // la vida que le quedo (tablero)
  if (p.vida1_b1 < 0) vida1 = p.vida1_b1;
  if (p.arrastra_vida_b1 && g_b1_vida > 0) vida1 = -g_b1_vida;
  if (g_modo == kNave && g_nave_prueba == 1) vida1 = 1000;   // Prueba II de B2: el jugador tambien con una sola barra
  if (p.p2_humano && g_modo == kNave) vida1 = g_nave_prueba == 1 ? 1000 : 0;   // 2P: cada pelea empieza entera
  // Nave 2P: P2 humano = el registro de mando del lado 2 (rec+26 = 1) en vez de COM (-1); es el camino nativo del
  // Duelo 1P VS 2P (hub::RequestBattleEx p2_com=false, docs/12_conectores/10_arranque_combate_nativo.md s2.2).
  const bool p2_com = !p.p2_humano;
  g_nave_armada = false;   // combate nuevo: la cadena de la prueba I se vuelve a armar en su fin (sub_820FE9B0)
  if (g_nave_encadenada) {   // nave: el combate ya lo encadeno el gancho (sub_820FE9B0); sale de la espera en negro
    g_nave_encadenada = false;
    dbz3::hub::HoldChain(false);
  } else if (g_modo == kTablero) {
    // El equipo y el traje viajan con el pedido: si se rechaza, no pasan a otro combate.
    const int cap = p.jugador == 72 && forma1 == 2 && reglas.traje_jugador == 2 ? 187 : 0;
    if (!dbz3::hub::RequestBattleB2(p.jugador, p.rival, escenario, vida1, p.vida2, forma1, p.forma2,
                                   reglas.traje_jugador, reglas.traje_rival, cap)) return false;
  } else if (g_modo == kIW && p.equipo_iw) {
    dbz3::hub::CustomCapsulesNext(false);
    if (!dbz3::hub::RequestBattleIW(p.jugador, p.rival, escenario, p2_com, p.tiempo, vida1, p.vida2,
                                  forma1, p.forma2, *p.equipo_iw))
      return false;
  } else if (dbz3::hub::CustomCapsulesNext(g_modo == kNave && nave::ListaCapsulas() == 1),
             !dbz3::hub::RequestBattleEx(p.jugador, p.rival, escenario, p2_com, p.tiempo, vida1, p.vida2, forma1, p.forma2)) {
    return false;
  }
  REXLOG_INFO("dbz3 misiones: {} combate: id {} (forma {}, traje {}) contra id {} (forma {}), escenario {}, tiempo {}, "
              "vida {} / {}, ki del rival {:.1f}, P2 {}{}", kClaves[g_modo], p.jugador, forma1, reglas.traje_jugador, p.rival,
              p.forma2, escenario, p.tiempo, vida1, p.vida2, reglas.ki_rival, p2_com ? "COM" : "humano",
              p.p2_humano ? " (2P)" : "");
  // CIERRE34 lote D: el tema del registro de B1, como su Duelo de la pasarela (pasarela.cpp, misma tabla BGM).
  // ponytail: copia de kBgm (17 entradas, fijas); si B1 usa mas sitios, exportarla en pasarela.h.
  if (g_modo == kSagaB1 && p.musica_b1 >= 0 && p.musica_b1 < 17) {
    constexpr int kBgm[17] = {70, 71, 72, 73, 74, 75, 76, 77, 78, 62, 63, 64, 79, 80, 81, 82, 83};
    const auto d = DatosLeidos();
    const float vol = dbz3::settings::AudioMute() ? 0.0f : float(dbz3::settings::MasterVolume()) * 0.8f;
    REXLOG_INFO("dbz3 misiones: historia B1: musica {} (ADX_JP {}, volumen {:.2f})", p.musica_b1, kBgm[p.musica_b1], vol);
    OirMusicaPs2(d ? d->ruta : IsoPs2(0), "ADX_JP.AFS", kBgm[p.musica_b1], std::getenv("DBZ3_TEST_MUSICA") ? 0.001f : vol);
  }
  // H7: el combate de mision de IW no trae musica de B3 (pasarela.cpp, S5-A3: 0 streams de musica en pelea). El
  // original sortea en MISSION START una variante (EU 0x1FC660) que indexa la lista de temas (EU 0x1FCE00) y suena en
  // ADX_CMN; se reproduce aqui y el mapa la corta al volver (MusicaIW).
  if (g_modo == kIW && p.informe >= 0) {
    const int pista = TemaBatallaIW();
    if (pista >= 0) MusicaIW(pista);
    else REXLOG_INFO("dbz3 misiones: iw: el combate de la mision {} no tiene tema sorteado (pista -1)", p.informe);
  }
  if (g_modo == kIW) ArrancarRelojIW();
  if (g_modo == kIW && p.iw == 7) VigilarEntrenoIW(7);
  std::shared_ptr<std::atomic<int>> objetivo;
  if (g_modo == kIW && (p.iw == kEntrenoObjetoBurla || p.iw == kEntrenoPersecuciones || p.iw == kEntrenoCarrera)) {
    objetivo = std::make_shared<std::atomic<int>>(0);
    if (p.iw == kEntrenoObjetoBurla) VigilarObjetoBurlaIW(objetivo);
    else if (p.iw == kEntrenoPersecuciones) VigilarPersecucionesIW(objetivo);
    else VigilarCarreraIW(objetivo);
  }
  g_iw_accion_pausa = kPausaContinuar;
  if (g_modo == kTablero) dbz3::iwtrad::LimpiarLatidoB2();
  Publicar(kLuchando);
  const uint64_t cambio = g_cambio;
  // en el registro, cada combate con su nombre (el tablero repite pasos: tambien el turno)
  const std::string quien = "misiones: " + std::string(kClaves[g_modo]) +
                            std::string() + " paso " +
                            std::to_string(g_paso + 1);
  VigilarCombate(quien.c_str(), reglas,
                 [cambio, objetivo](const Fin& f) {
    const int hechas = objetivo ? objetivo->exchange(-1) : 0;
    std::lock_guard<std::mutex> lk(g_mu);
    if (g_fase != kLuchando || g_cambio != cambio) return;
    if (g_modo == kSagaB1) CallarMusicaPs2();
    REXLOG_INFO("dbz3 misiones: fin del combate ({} paso {}): gana el lado {}, vida {}", kClaves[g_modo], g_paso + 1,
                f.ganador + 1, f.vida[0]);
    if (g_modo == kTablero) {   // Dragon World: el resultado lo aplica pasarela_b2.cpp y se vuelve al tablero
      b2::Resultado(f.ganador, f.vida[0]);
      return VolverAlTablero();
    }
    if (g_modo == kNave) {   // Nave de Babidi: el Kili lo cuenta pasarela_nave.cpp
      nave::Resultado(f.ganador, f.vida[0], f.segundos, f.golpes);
      return VolverANave();
    }
    // H03: al volver al mapa (resultado o derrota) no se repite Story_MapIntroDelayTick; las esperas del resultado
    // (Story_MapResultDelayTick y Story_MapReloadAfterDelayTick) las lleva PantallaDM::VolverDelCombate.
    if (g_modo == kIW && DM()) {
      g_iw_vuelta_combate = true;
      const auto accion = g_iw_accion_pausa.exchange(kPausaContinuar);
      if (accion == kPausaMapa) {
        REXLOG_INFO("dbz3 iw combate: salir desde pausa al mapa");
        return Salir();
      }
      if (accion == kPausaReintentar) {
        REXLOG_INFO("dbz3 iw combate: reintentar desde pausa");
        g_iw_reintento_pausa = true;
        return Publicar(kPerdido);
      }
    }
    const Paso& reto = g_pasos[size_t(g_paso)];
    bool gana = f.ganador == 0;
    if (reto.reglas.golpes > 0) gana = f.golpes >= reto.reglas.golpes;
    if (reto.reglas.sin_atacar) gana = !f.ataco && f.segundos == 0 && f.vida[0] >= reto.vida_minima;
    // IW "Fight" (Battle_DetermineResultD_, EU 0x20A060 L216525-216531): al agotarse el tiempo gana el jugador si
    // le queda al menos nivel x1000 de vida (nivel = +0x04; 1 = 1000 de 3000); si no, gana el rival.
    if (reto.iw == 1) gana = gana || (f.segundos == 0 && f.vida[0] >= reto.vida_minima);
    if (reto.iw == 2) gana = f.ganador == 1;                                // IW: dejar ganar al rival
    if (reto.iw == 3) gana = gana && g_iw_transformo.load();               // IW Training No.9: transformado
    if (reto.iw == 4) gana = g_iw_entreno2.load();                         // IW Training No.2: 5 + 5 + 5
    if (reto.iw == 5 || reto.iw == 6 || reto.iw == 7) gana = g_iw_entreno.load();          // IW Training No.4 / No.8 (R7)
    if (reto.iw == kEntrenoObjetoBurla) gana = gana && hechas >= 3 && (f.segundos > 0 || f.vida[1] <= 0);
    if (reto.iw == kEntrenoPersecuciones) gana = hechas >= 3;
    if (reto.iw == kEntrenoCarrera) gana = hechas >= 5;
    if (reto.reglas.golpes > 0 || reto.reglas.sin_atacar) {
      REXLOG_INFO("dbz3 misiones: reto {}: {} golpes, ataco {}, {} s de sobra, vida {} (minimo {})",
                  gana ? "cumplido" : "fallado", f.golpes, f.ataco, f.segundos, f.vida[0], reto.vida_minima);
    }
    if (!gana) {
      ++g_intentos;
      return Publicar(kPerdido);
    }
    if (g_modo == kSagaB1) g_b1_vida = f.vida[0], g_b1_ki = f.ki[0];
    const Paso& p = g_pasos[size_t(g_paso)];
    if (g_modo == kBuu && p.desbloquea > 0) {
      g_absorbidos |= 1 << p.desbloquea;
      GuardarProgreso("buu_absorbidos", g_absorbidos);
      REXLOG_INFO("dbz3 misiones: Bu absorbe: {} (absorciones {:#x})", kAbsorciones[p.desbloquea].nombre.es, g_absorbidos);
    }
    if (g_modo == kIW && DM()) GanarIW(p, f);
    Siguiente();
  });
  return true;
}

void CreatePanel();

}  // namespace

// ---- API (HUB y pruebas) ----
bool Start() {
  if (HistoriaB1Activa()) DatosLeidos();
  LeerIW();
  if (!g_panel.exchange(true)) dbz3::launcher::DeferUi(&CreatePanel);
  std::lock_guard<std::mutex> lk(g_mu);
  if (g_fase != kNada) return false;
  g_cursor = HistoriaB1Activa() ? kSagaB1 : kTablero;
  g_desde_menu_b2 = false;
  Publicar(kMenu);
  return true;
}
bool Busy() { return g_fase_pub.load() != kNada; }

namespace {

rex::input::InputSystem* Input() {
  auto* rt = rex::Runtime::instance();
  return rt ? static_cast<rex::input::InputSystem*>(rt->input_system()) : nullptr;
}
std::atomic<uint16_t> g_pad{0};
std::atomic<uint16_t> g_pad2{0};          // mando 2 (nave 2P): mismos bits que g_pad
std::atomic<bool> g_pad2_ok{false};       // el mando 2 esta conectado
std::atomic<bool> g_pad_pending{false};

float Ease(float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
}

class Panel : public rex::ui::ImGuiDialog {
 public:
  explicit Panel(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}
  ~Panel() override {
    std::lock_guard<std::mutex> lk(g_mu);
    nave::SoltarMarcadorB2();
  }

 protected:
  void OnDraw(ImGuiIO& io) override {
    const int fase = g_fase_pub.load();
    {
      std::lock_guard<std::mutex> lk(g_mu);
      nave::MarcadorCombateB2(io,
          g_fase == kLuchando && g_modo == kNave && dbz3::ingame::GameScreen() == 25,
          g_modo == kNave && g_nave_prueba == 2 ? nave::GolpesHudB2() : g_hud_golpes.load());
    }
    if (fase == kLuchando && g_hud_tipo.load() && dbz3::ingame::GameScreen() == 25 &&
        (EstadoCombate() == 3 || EstadoCombate() == 4)) {
      Marcador(io);   // solo con la pelea en marcha (no sobre el menu del final)
    }
    // sonnetB2 (cuelgue de la planta I): tras ganar un combate encadenado el HUB espera en negro (HoldChain) a que la nave pida el
    // siguiente; esa espera no es el menu principal (GameScreen != 5), asi que la nave no se dibujaba, nunca llegaba a
    // Seguir()/Lanzar() y la pantalla se quedaba negra para siempre. Con la cadena armada la nave se muestra igual.
    const bool menu = dbz3::ingame::GameScreen() == kMainScreen || (fase == kNaveF && nave::Encadenado());
    if (b2_nativo_) {
      if (!menu) b2_fuera_ = true;
      if (b2_fuera_ && menu && !dbz3::ingame::pilot::Busy()) {
        b2_nativo_ = b2_fuera_ = false;
        wait_release_ = true;
        alpha_ = 0;
        visto_ = ~0ull;   // el regreso nativo inicia de nuevo los relojes del menú B2
        if (fase == kTableroF) {
          dbz3::hub::EditSkillsB2(false);
          REXLOG_INFO("dbz3 tablero b2: vuelve al tablero desde Edit Skills");
        } else REXLOG_INFO("dbz3 misiones: vuelve al menu principal B2 desde el menu nativo");
      }
    }
    const bool show = !b2_nativo_ && fase != kNada && fase != kLuchando && menu && !dbz3::GameDimmed() && !dbz3::OverlayOpen() &&
                      !g_iw_eligiendo.load();   // Fighter's Road: la rueda del juego por debajo
    if (auto* in = Input(); in && show != blocked_) {
      if (show) in->AddUIInputBlocker(); else in->RemoveUIInputBlocker();
      blocked_ = show;
    }
    if (!show) {
      std::lock_guard<std::mutex> lk(g_mu);
      if (g_paso >= 0 && g_paso < int(g_pasos.size()))
        if (const auto& p = g_pasos[size_t(g_paso)].cine_b1) p->Pausa(true);
    }
    if (b2_nativo_) {   // el piloto y los menus B3 deben recibir el mando sin nuestra capa ni musica
      wait_release_ = true;
      alpha_ = 0;
      return;
    }
    // M6 (mod opcional iw.musica_menus): la rueda del juego (Fighter's Road) suena con la pista de rueda de IW
    // (81, Char_WheelOpenUpdate); la pasarela esta oculta mientras se elige y el mapa no manda su pista.
    const int rueda_iw = g_iw_eligiendo.load() ? PistaMenuIW(3) : -1;
    if (rueda_iw >= 0) MusicaIW(rueda_iw);
    else if (fase != kMapaIW) MusicaIW(-1);
    const float t = float(dbz3::RelojT(ImGui::GetTime())), dt = dbz3::RelojDt(std::min(io.DeltaTime, 0.1f));
    alpha_ =std::clamp(alpha_ + (show ? dt * 4.0f : -dt * 8.0f), 0.0f, 1.0f);
    if (!show) {
      wait_release_ = true;
      if (alpha_ <= 0.0f) return;
    }
    uint16_t pressed = Pad();
    uint16_t p1 = p1_press_, p2 = p2_press_;   // entrada por mando (la nave 2P decide cual manda en cada pantalla)
    if (wait_release_) {
      if (g_pad.load() == 0 && g_pad2.load() == 0 && alpha_ >= 1.0f) wait_release_ = false;
      pressed = p1 = p2 = 0;
    }
    if (!show) pressed = p1 = p2 = 0;
    if (g_auto.load()) {
      // El piloto no acepta entradas externas salvo R2 en la prueba inmovil del HUD B2.
      // Sin esta excepcion el escenario pulsa E, pero nunca puede abrir Display Status.
      const bool hud_b2 = g_fase == kTableroF && std::getenv("DBZ3_TEST_B2_HUD") &&
                          std::getenv("DBZ3_TEST_B2_SIN_MOVIMIENTO");
      pressed &= hud_b2 ? uint16_t(0x0400) : uint16_t(0);
      p1 = p2 = 0;
    }
    if (dbz3::ingame::tutorial::Abierto()) pressed = p1 = p2 = 0;   // F3: tutorial encima
    ent1_ = p1;
    ent2_ = p2;
    dos_mandos_ = p2_ok_;
    std::unique_lock<std::mutex> lk(g_mu);
    if (g_cambio != visto_) {
      visto_ = g_cambio;
      cambio_at_ = t;
    }
    const auto a = S::GameArea(io);
    auto* dl = ImGui::GetForegroundDrawList();
    if (g_fase == kPantalla && g_paso >= 0 && g_paso < int(g_pasos.size()) &&
        (g_pasos[size_t(g_paso)].cine_b1 || g_pasos[size_t(g_paso)].carga_cine_b1.valid() ||
         g_pasos[size_t(g_paso)].cine_spx)) {
      if (show) DrawB1Cine(dl,io.DisplaySize,pressed);
      return;
    }
    const int v0 = dl->VtxBuffer.Size;
    S::Backdrop(dl, a, S::Img("hub/fondo_mision") ? "hub/fondo_mision" : S::Img("hub/fondo") ? "hub/fondo" : "fondo_duelo");
    S::Sides(dl, a);
    const bool auto_on = g_auto.load() && t - cambio_at_ > kAutoSeg;
    if (g_fase == kMenu) {
      DrawMenu(dl, a, t, pressed, auto_on);
    } else if (g_fase == kContenidosF) {
      DrawContenidos(dl, a, t, pressed, auto_on);
    } else if (g_fase == kMenuB2) {
      DrawMenuB2(dl, a, t, pressed);
    } else if (g_fase == kTableroF) {
      DrawTablero(dl, a, t, pressed, auto_on);
    } else if (g_fase == kNaveF) {
      DrawNave(dl, a, t, pressed);
    } else if (g_fase == kMapaIW) {
      DrawMapaIW(dl, io, t, pressed, auto_on);
    } else if (g_fase == kPerdido) {
      if (g_modo == kIW && DM())
        DrawDerrotaIW(dl, a, pressed, auto_on);
      else
        DrawCombate(dl, a, t, pressed, auto_on, true);
    } else if (g_paso < int(g_pasos.size())) {
      const Paso& p = g_pasos[size_t(g_paso)];
      if (p.tipo == kCharla) DrawCharla(dl, a, t, pressed, auto_on);
      else if (p.tipo == kCombate) DrawCombate(dl, a, t, pressed, auto_on, false);
      else if (p.tipo == kEleccion) DrawEleccion(dl, a, t, pressed, auto_on);
      else if (p.tipo == kInforme) DrawInforme(dl, a, t, pressed, auto_on);
      else DrawFinal(dl, a, t, pressed, auto_on);
    }
    lk.unlock();
    if (alpha_ < 1.0f) {
      for (int i = v0; i < dl->VtxBuffer.Size; ++i) {
        ImU32& c = dl->VtxBuffer[i].col;
        c = (c & 0x00FFFFFF) | (ImU32(float(c >> 24) * alpha_) << 24);
      }
    }
  }

 private:
  uint16_t Pad() {
    if (!g_pad_pending.exchange(true)) {
      dbz3::launcher::DeferUi([]() {
        uint16_t b1 = 0, b2 = 0;
        bool dos = false;
        if (auto* in = Input()) {
          for (uint32_t user = 0; user < 2; ++user) {
            rex::input::X_INPUT_STATE st = {};
            if (in->GetStateForUI(user, &st) != 0) continue;   // X_ERROR_SUCCESS
            uint16_t b = static_cast<uint16_t>(st.gamepad.buttons);
            const int lx = int16_t(st.gamepad.thumb_lx), ly = int16_t(st.gamepad.thumb_ly);
            if (ly > 16000) b |= kUp;
            if (ly < -16000) b |= kDown;
            if (lx < -16000) b |= kLeft;
            if (lx > 16000) b |= kRight;
            if (st.gamepad.right_trigger > 150) b |= 0x0400;   // RT (bit libre de XInput): R2 «Display Status» del tablero B2
            if (user == 0) b1 = b; else { b2 = b; dos = true; }
          }
        }
        g_pad = b1;
        g_pad2 = b2;
        if (std::getenv("DBZ3_TEST_NAVE_CUADRO")) {
          static uint32_t anterior = ~0u;
          const uint32_t ahora = uint32_t(b1) | (uint32_t(b2) << 16);
          if (ahora != anterior) {
            anterior = ahora;
            REXLOG_INFO("dbz3 b2t: mando 1 {} mando 2 {} mnk {} fondo {} A '{}'", b1, b2,
                        rex::cvar::GetFlagByName("mnk_mode"), rex::cvar::GetFlagByName("mnk_background_input"),
                        rex::cvar::GetFlagByName("keybind_a"));
          }
        }
        g_pad2_ok = dos;
        g_pad_pending = false;
      });
    }
    const uint16_t b1 = g_pad.load(), b2 = g_pad2.load();
    p1_press_ = uint16_t(b1 & ~last1_);
    last1_ = b1;
    p2_press_ = uint16_t(b2 & ~last2_);
    last2_ = b2;
    p2_ok_ = g_pad2_ok.load();
    return p1_press_;   // el resto de pantallas sigue viendo lo de siempre (mando 1); la nave recibe los dos por Mandos
  }

  // Durante el combate de un reto de IW, bajo el reloj: "Golpes 12/30" o "Sin atacar - vida 1500 o más".
  static void Marcador(ImGuiIO& io) {
    const S::Area a = S::GameArea(io);
    char txt[96];
    if (g_hud_tipo.load() == 1) {
      std::snprintf(txt, sizeof(txt), T::T("Golpes %d/%d", "Hits %d/%d"), g_hud_golpes.load(), g_hud_meta.load());
    } else {
      std::snprintf(txt, sizeof(txt), T::T("Sin atacar - vida %d o más", "No attacking - health %d or more"),
                    g_hud_meta.load());
    }
    // DS138: tope de ancho (900 u) para que "Sin atacar - vida ..." no toque los bordes en de/it
    S::MenuText(ImGui::GetForegroundDrawList(), a.At(600, 172), 34 * a.s, txt, true, false, 900 * a.s);
  }

  void Ayuda(ImDrawList* dl, const S::Area& a, const std::vector<std::pair<const char*, const char*>>& items) {
    S::HelpLine(dl, a.At(600, 878), 34 * a.s, items);
  }
  void Bocadillo(ImDrawList* dl, const S::Area& a, float t, const char* texto, float cola) {
    const float in = Ease((t - cambio_at_) / 0.3f);
    S::Speech(dl, a.At(60, 640 + 30 * (1 - in)), a.At(1140, 850 + 30 * (1 - in)), a.s, texto, cola);
  }

  // Menu de la pasarela: los cuatro modos en el marco del juego; los que no estan listos, en gris con el motivo.
  void DrawMenu(ImDrawList* dl, const S::Area& a, float t, uint16_t pressed, bool auto_on) {
    S::Banner(dl, a, T::T("Pasarela", "Gateway"));
    // Kaio del Duelo, extraído de data_usi por native_ui.
    constexpr const char* anfitrion = "anfitrion_tagteam_a";
    const bool hay_anfitrion = bool(S::Img(anfitrion));
    if (hay_anfitrion) S::Host(dl, a, anfitrion, S::mode::kHostX, S::mode::kHostY, false);
    const float fx0 = hay_anfitrion ? S::mode::kX0 : 150.0f, fx1 = hay_anfitrion ? S::mode::kX1 : 1050.0f;
    // Las filas no son indices de progreso. El anuncio no es un modo jugable.
    constexpr int anuncio = kModos;
    constexpr int filas[] = {kSagaB1, kTablero, kIW, kNave, anuncio};
    const int primero = HistoriaB1Activa() ? 0 : 1;
    const int n = int(std::size(filas)) - primero;
    const float y0 = 140, paso = 470.0f / float(n);   // el marco acaba antes del bocadillo (640)
    S::Frame(dl, a.At(fx0, y0), a.At(fx1, y0 + 30 + paso * float(n)), a.s);
    std::string motivo[kModos];
    bool listo[kModos]{};
    int fila = 0;
    for (int i = 0; i < n; ++i) {
      const int m = filas[primero + i];
      if (m != anuncio) listo[m] = Listo(m, &motivo[m]);
      if (m == g_cursor) fila = i;
    }
    if (pressed & kUp) fila = (fila + n - 1) % n;
    if (pressed & kDown) fila = (fila + 1) % n;
    g_cursor = filas[primero + fila];
    for (int i = 0; i < n; ++i) {
      const int m = filas[primero + i];
      const float y = y0 + 15 + paso * (float(i) + 0.5f);
      if (m == g_cursor) S::Highlight(dl, a.At(fx0 + 15, y - paso * 0.5f + 6), a.At(fx1 - 15, y + paso * 0.5f - 6), t);
      if (m == anuncio) {
        const float x = (fx0 + fx1) * 0.5f, ancho = (fx1 - fx0 - 50) * a.s;
        S::MenuText(dl, a.At(x, y - 14), 36 * a.s, T::T("Dragon World GT", "Dragon World GT"), m == g_cursor, false, ancho);
        S::MenuText(dl, a.At(x, y + 20), 26 * a.s, T::T("Próximamente", "Coming soon"), true, false, ancho);
      } else {
        S::MenuText(dl, a.At((fx0 + fx1) * 0.5f, y), 40 * a.s, kTitulos[m](), m == g_cursor, !listo[m]);
      }
    }
    if (g_cursor == anuncio) {
      S::Speech(dl, a.At(60, 640), a.At(1140, 840), a.s,
                T::T("Dragon World GT estará disponible en una próxima versión.",
                     "Dragon World GT will be available in a future release."), hay_anfitrion ? 0.12f : -1.0f);
      Ayuda(dl, a, {{"B", T::T("Volver", "Back")}});
      if (pressed & kB) return Publicar(kNada);
      if (pressed & (kA | kStart)) dbz3::hub::QueueSe(5);
      return;
    }
    // sin la ISO de PS2 que pide la campana: A abre el dialogo para elegirla (en un hilo; el juego sigue)
    const int falta = listo[g_cursor] ? -1
                      : g_cursor == kSagaB1 ? (IsoPs2(0).empty() ? 0 : -1)
                      : g_cursor == kNave || g_cursor == kTablero ? (IsoPs2(1).empty() ? 1 : -1)
                      : g_cursor == kIW ? (IsoPs2(2).empty() ? 2 : -1) : -1;
    std::string texto = listo[g_cursor] ? std::string(kAyudas[g_cursor]()) : motivo[g_cursor];
    if (g_cursor == kSagaB1 && listo[g_cursor]) {
      if (const auto d = DatosLeidos(); d && !HistoriaPal(*d))
        texto = T::T("Tu ISO de Budokai 1 no es la europea (PAL): se juega sin escenas ni titulos.",
                     "Your Budokai 1 ISO is not the European (PAL) one: it plays without cutscenes or titles.");
    }
    if (falta >= 0) {
      texto += "\n";
      const std::string av = AvisoEleccionPs2();
      texto += av.empty() ? T::T("Pulsa A para elegir su ISO (no se copia nada).", "Press A to pick its ISO (nothing is copied).")
                          : av.c_str();
    }
    S::Speech(dl, a.At(60, 640), a.At(1140, 840), a.s, texto.c_str(), hay_anfitrion ? 0.12f : -1.0f);
    Ayuda(dl, a, {{"A", falta >= 0 ? T::T("Elegir ISO", "Pick ISO") : T::T("Elegir", "Select")},
                  {"B", T::T("Volver", "Back")}});
    if ((pressed & (kA | kStart)) && falta >= 0) ElegirIsoPs2EnSegundoPlano(falta);
    if (pressed & kB) {
      REXLOG_INFO("dbz3 misiones: fuera de la pasarela");
      return Publicar(kNada);
    }
    if ((pressed & (kA | kStart)) && listo[g_cursor]) Entrar(g_cursor);
    (void)auto_on;
  }

  // Pantalla "Contents" de la historia de B1 (recreada con el arte de la ISO del jugador: entrada 920). Las medidas son
  // las de la pantalla original de 640x448 (x1,875 en el area virtual de 1200 de ancho).
  void DrawContenidos(ImDrawList* dl, const S::Area& a, float t, uint16_t pressed, bool auto_on) {
    constexpr float K = 1.875f;
    const int saga = g_cont_saga, n = kCapsSaga[saga], base = kCapsBase[saga];
    // dsREV: LeerProgreso parsea progreso.toml entero; se relee como mucho cada 0,5 s por saga, no cada fotograma.
    static int cache_ab[8] = {};
    static std::chrono::steady_clock::time_point cache_t[8] = {};
    const auto ahora = std::chrono::steady_clock::now();
    if (cache_ab[saga] == 0 || ahora - cache_t[saga] > std::chrono::milliseconds(500)) {
      cache_ab[saga] = LeerProgreso(ClaveCap(saga), 1);
      cache_t[saga] = ahora;
    }
    const int abiertos = std::clamp(cache_ab[saga], 1, n);
    if (pressed & (kLeft | kLB)) { g_cont_saga = (saga + kSagasB1 - 1) % kSagasB1; g_cont_fila = g_cont_scroll = 0; }
    if (pressed & (kRight | kRB)) { g_cont_saga = (saga + 1) % kSagasB1; g_cont_fila = g_cont_scroll = 0; }
    if (g_cont_saga != saga) return;   // se redibuja en el siguiente fotograma con la saga nueva
    if (pressed & kUp) g_cont_fila = std::max(0, g_cont_fila - 1);
    if (pressed & kDown) g_cont_fila = std::min(abiertos - 1, g_cont_fila + 1);
    g_cont_fila = std::clamp(g_cont_fila, 0, abiertos - 1);
    if (g_cont_fila < g_cont_scroll) g_cont_scroll = g_cont_fila;
    if (g_cont_fila >= g_cont_scroll + 5) g_cont_scroll = g_cont_fila - 4;
    g_cont_scroll = std::clamp(g_cont_scroll, 0, std::max(0, n - 5));

    auto P = [&](float x, float y) { return a.At(x * K, y * K + 30.0f); };
    auto Img = [&](int k, float x, float y, float w, float h, float u0 = 0, float v0 = 0, float u1 = 1, float v1 = 1,
                   ImU32 col = IM_COL32_WHITE) {
      const S::Pic p = ArteTex(k);
      if (p.tex) dl->AddImage(p.tex, P(x, y), P(x + w, y + h), ImVec2(u0, v0), ImVec2(u1, v1), col);
      return bool(p.tex);
    };
    if (g_arte.estado.load() != 2) {   // sin ISO / aun leyendo: aviso sencillo (el menu ya avisa de la ISO que falta)
      S::Banner(dl, a, T::T("Historia de Budokai 1", "Budokai 1 story"));
      S::MenuText(dl, a.At(600, 430), 40 * a.s,
                  g_arte.estado.load() == 3 ? T::T("No se pudo leer el arte de tu ISO de Budokai 1.", "Could not read the art from your Budokai 1 ISO.")
                                            : T::T("Leyendo tu ISO de Budokai 1...", "Reading your Budokai 1 ISO..."), true, false);
      Ayuda(dl, a, {{"B", T::T("Volver", "Back")}});
      if (pressed & kB) Publicar(kMenu);
      return;
    }
    Img(0, 0, 0, 640, 448);                                              // fondo de piedra
    Img(7, 232, 30, 176, 72, 0, 0, 1, 0.5f);                             // Roshi (flecha izquierda)
    Img(8, 540, 34, 84, 66, 0, 0, 0.5f, 1);                              // Oolong (flecha derecha)
    Img(9, 310, 32, 264, 96);                                            // oval "Story Mode"
    Img(10 + saga, 314, 28, 256, 64);                                    // Saiyan / Namekan / Android
    Img(3, 30, 22, 200, 80);                                             // "Contents"
    Img(1, 39, 113, 173, 272);                                           // marco de pelicula (medido en el original)
    const int cap_sel = base + g_cont_fila;
    const auto datos_dlc = DatosLeidos();
    const auto falta_dlc = [&](int cap) { return datos_dlc && CapituloFaltaDlc(cap, *datos_dlc); };
    const bool bloqueado = falta_dlc(cap_sel);
    if (!Img(21 + cap_sel, 50, 147, 152, 203)) Img(20, 50, 147, 152, 203);   // miniatura del capitulo
    Img(2, 130, 353, 387, 82);                                           // DRAGONBALLZ
    for (int i = 0; i < 5; ++i) {
      const int li = g_cont_scroll + i;
      if (li >= n) break;
      const float cy = 165.0f + 36.0f * float(i);
      const bool abierto = li < abiertos && !falta_dlc(base + li), sel = li == g_cont_fila;
      if (sel) Img(13, 234, cy - 22, 362, 44, 0, 0, 1, 1, IM_COL32(255, 255, 255, 220 + int(35 * std::sin(t * 5.0f))));
      const ImU32 col = abierto ? IM_COL32_WHITE : IM_COL32(255, 255, 255, 110);
      const int celda = li;   // "#1".."#12" en 2 columnas de 72x32
      const float cu = float(celda % 2) * 72.0f / 144.0f, cv = float(celda / 2) * 32.0f / 192.0f;
      Img(16, 244, cy - 16, 72, 32, cu, cv, cu + 0.5f, cv + 32.0f / 192.0f, col);
      if (abierto) Img(17 + saga, 311, cy - 16, 272, 32, 0, float(li) * 32.0f / (saga == 0 ? 224.0f : saga == 1 ? 320.0f : 384.0f),
                       1, float(li + 1) * 32.0f / (saga == 0 ? 224.0f : saga == 1 ? 320.0f : 384.0f));
      if (abierto && li == abiertos - 1 && abiertos < n) Img(6, 578, cy - 18, 56, 48);   // sello New (ultimo abierto)
    }
    if (g_cont_scroll > 0) Img(5, 577, 120, 32, 32);
    if (g_cont_scroll + 5 < n) Img(4, 577, 372, 32, 32);
    Ayuda(dl, a, {{"A", bloqueado ? T::T("Falta Zarbon/Dodoria: instala el DLC de B1 (Juego > Contenido de tus juegos de PS2)", "Zarbon/Dodoria missing: install the B1 DLC (Game > Content of your PS2 games)")
                              : T::T("Elegir", "Select")},
                {"LB/RB", T::T("Saga", "Saga")}, {"B", T::T("Volver", "Back")}});
    (void)auto_on;
    if (pressed & kB) {
      REXLOG_INFO("dbz3 misiones: contents: fuera");
      return Publicar(kMenu);
    }
    if ((pressed & (kA | kStart)) && !bloqueado) EntrarCapitulo(base + g_cont_fila);
  }

  void Cara(ImDrawList* dl, const S::Area& a, int id, bool derecha, bool on, float t) {
    if (id < 0) return;
    // marco 170..450, nombre debajo (hasta ~500) y la franja del aviso desde 525: no se pisan
    DibujarCara(dl, a, id, derecha ? 800.0f : 120.0f, 170.0f, 280.0f, on, nullptr, t, derecha);
    S::MenuText(dl, a.At((derecha ? 800.0f : 120.0f) + 140.0f, 170.0f + 280.0f + 30.0f), 44 * a.s,
                NombreDe(id).c_str(), on, false);
  }

  void DrawB1Cine(ImDrawList* dl, ImVec2 pantalla, uint16_t pressed) {
    auto& paso = g_pasos[size_t(g_paso)];
    auto& p = paso.cine_b1;
    if (pressed & kB) return Salir();
    auto avanzar = [&](bool omitir_laminas) {
      paso.cine_fallo = false;
      paso.carga_cine_b1 = {};
      paso.cine_spx = 0;
      p.reset();
      if (omitir_laminas) g_paso += paso.salto_cine;  // Saiyan 1: el titulo PAL permanece, luego VS y el combate nativo
      Siguiente();
    };
    if (!REXCVAR_GET(dbz3_historia_b1) || !REXCVAR_GET(dbz3_historia_b1_cine)) return avanzar(false);
    if (paso.cine_fallo) {   // faltan datos para la escena: se dice, nunca una pantalla negra ni un salto mudo
      const S::Area a = S::GameArea(ImGui::GetIO());
      dl->AddRectFilled({}, pantalla, IM_COL32_BLACK);
      S::Speech(dl, a.At(60, 330), a.At(1140, 560), a.s,
                T::T("No se pudo preparar esta escena 3D: esta version del juego no trae sus datos o tu ISO de Budokai 1 no es la europea original. Puedes seguir sin ella.",
                     "Could not prepare this 3D cutscene: this version of the game does not include its data, or your Budokai 1 ISO is not the original European one. You can go on without it."), -1);
      Ayuda(dl, a, {{"A", T::T("Continuar", "Continue")}, {"B", T::T("Salir", "Quit")}});
      if (g_auto.load() || (pressed & (kA | kStart))) return avanzar(false);
      return;
    }
    if (pressed & kStart) return avanzar(true);
    if (!p && !paso.carga_cine_b1.valid()) {   // TRG1-ABRIR12: la escena se carga al llegar a su paso
      const auto fuente = DatosLeidos();
      if (!fuente || !paso.cine_spx) return avanzar(false);
      paso.carga_cine_b1 = CargarCineB1(paso.cine_spx, fuente->ruta);
    }
    if (!p) {
      if (paso.carga_cine_b1.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
        dl->AddRectFilled({},pantalla,IM_COL32_BLACK);
        dl->AddText({20,20}, IM_COL32_WHITE,T::T("Cargando escena...", "Loading scene..."));
        return;
      }
      try { p = paso.carga_cine_b1.get(); }
      catch (const std::exception& e) { REXLOG_WARN("dbz3 historia B1: {}",e.what()); }
      paso.carga_cine_b1 = {};
      if (!p) { paso.cine_fallo = true; return; }
    }
    if (!p->preparado) {
      if (!p->Preparar(dbz3::settings::AudioMute() ? 0.f : float(dbz3::settings::MasterVolume())))
      { p.reset(); paso.cine_fallo = true; return; }
      REXLOG_INFO("dbz3 historia B1: reproduciendo escena {}", p->escena);
    }
    p->perfil.Empezar();
    p->Pausa(false);
    {   // TRG1-F2-PANO: ancho del buffer 3D = 448 x aspecto de la ventana (640 si es 4:3 o mas estrecha; tope 1280 = ~2,86:1)
      const float asp = pantalla.y > 0 ? pantalla.x / pantalla.y : 0.f;
      p->ancho = REXCVAR_GET(dbz3_historia_b1_panoramico) && asp > 640.f / 448.f
                     ? std::min(1280, int(std::lround(448.f * asp)) & ~1) : 640;
    }
    double u = p->Reloj();
    p->perfil.Paso(cine1910::PerfilB1::Audio);
    // Captura de pruebas: A avanza de campo en una serie creciente.
    if (p->tic_cursor && (pressed & kA)) {
      const char* sig=std::strchr(p->tic_cursor,',');
      if (sig && std::atoi(sig+1)>std::atoi(p->tic_cursor)) p->tic_cursor=sig+1;
    }
    const int tic_prueba = p->tic_cursor ? std::atoi(p->tic_cursor) : 0;
    if (tic_prueba>0) u = std::min(p->fin,tic_prueba*6./5.);
    if (u >= p->salida) { p->perfil.Fin(p->escena,u,p->salida); p->Avanzar(u); return avanzar(true); }
    const double v = p->Visto(u);   // instante que se ve (retardo PAL opcional); la salida sigue al reloj real
    p->dibujo.rapido = REXCVAR_GET(dbz3_b1_cine_rapido);
    p->Pintar(dl,v,pantalla);
    p->perfil.Registrar(p->escena,p->toma,u,p->dibujo.W,p->dibujo.tris.size(),p->dibujo.rapido);
    if (tic_prueba>0) {
      if (p->ultimo_tic_prueba != tic_prueba && p->cuadro_3d) {
        p->ultimo_tic_prueba = tic_prueba;
        REXLOG_INFO("dbz3 B1 {}: prueba tic {} toma {} cvar {} pose7 {:.2f} pose26 {:.2f} pose28 {:.2f}",
                    p->escena,tic_prueba,p->toma,int(cine1910::TicsSpxB1()),
                    p->actores[7].Cuadro(v),p->actores[26].Cuadro(v),p->actores[28].Cuadro(v));
      }
    }
    if (p->subtitular && p->subtitulo >= 0 && size_t(p->subtitulo)<p->subs_tex.size()) {
      const auto& im = p->subs_tex[p->subtitulo];
      const float s = std::min(pantalla.x/640.f,pantalla.y/448.f);
      const float x = pantalla.x*.5f+(p->pos_sub.x-320.f)*s;
      const float y = pantalla.y*.5f+(p->pos_sub.y-224.f)*s;
      dl->AddImage(im.id(), {x-im.w*s*.5f,y-im.h*s*.5f}, {x+im.w*s*.5f,y+im.h*s*.5f});
    }
    if (const float negro = p->NegroEntrada(v); negro > 0.f)
      dl->AddRectFilled({},pantalla,IM_COL32(0,0,0,int(std::lround(255.f*negro))));
    if (v > p->fin) {
      const int alpha = int(255*std::clamp((v-p->fin)/p->fade,0.,1.));
      dl->AddRectFilled({},pantalla,IM_COL32(0,0,0,alpha));
    }
    // FUN_001556d0 copia PMODE del par de buffers al GS. Los estados PAL
    // medidos tienen 0xE5A1 (ALP 0xE5, sobre negro). Va tras todos los pases.
    if (REXCVAR_GET(dbz3_historia_b1_salida_pal))
      dl->AddRectFilled({},pantalla,IM_COL32(0,0,0,255-cine1910::kAlpSalidaPal));
  }

  void DrawCharla(ImDrawList* dl, const S::Area& a, float t, uint16_t pressed, bool auto_on) {
    const Paso& p = g_pasos[size_t(g_paso)];
    if (p.lamina_b1 >= 0) {
      const auto img = ArteTex(p.lamina_b1, g_laminas_b1);
      // PM-37: pantalla completa en negro (sin escena del HUB ni marco ni aviso de botones), la lamina centrada
      const ImVec2 pant = ImGui::GetIO().DisplaySize;
      dl->AddRectFilled(ImVec2(0, 0), pant, IM_COL32(0, 0, 0, 255));
      if (img.tex && img.w > 0 && img.h > 0) {
        const float escala = std::min(std::min(pant.x, pant.y * 4.0f / 3.0f) / img.w, pant.y / img.h);   // margen como el original: dentro del cuadro 4:3
        const float w = img.w * escala, h = img.h * escala;
        const ImVec2 p0((pant.x - w) * .5f, (pant.y - h) * .5f);
        dl->AddImage(img.tex, p0, ImVec2(p0.x + w, p0.y + h));
      } else {
        S::MenuText(dl, ImVec2(pant.x * .5f, pant.y * .5f), 34 * a.s,
                    T::T("Imagen no disponible", "Image unavailable"), true, false);
      }
      if (pressed & kB) return Salir();
      if (auto_on || (pressed & (kA | kStart))) Siguiente();
      return;
    }
    S::Banner(dl, a, kTitulos[g_modo]());
    Cara(dl, a, p.quien, p.derecha, true, t);
    Bocadillo(dl, a, t, p.texto_propio.empty() ? p.texto() : p.texto_propio.c_str(), p.derecha ? 0.78f : 0.22f);
    Ayuda(dl, a, {{"A", T::T("Siguiente", "Next")}, {"B", T::T("Salir", "Quit")}});
    if (auto_on) pressed |= kA;
    if (pressed & kB) return Salir();
    if (pressed & (kA | kStart)) Siguiente();
  }

  static const char* IdiomaIW(const char* es, const char* en, const char* fr, const char* de,
                              const char* it, const char* pt, const char* ja) {
    const std::string_view idioma = T::LangCode();
    return idioma == "es" ? es : idioma == "fr" ? fr : idioma == "de" ? de :
           idioma == "it" ? it : idioma == "pt" ? pt : idioma == "ja" ? ja : en;
  }

  static int MenuCombateIW(ImDrawList* dl, const S::Area& a, const char* titulo,
                           const char* const* opciones, int total, int seleccion, uint16_t pulsado) {
    if (pulsado & kUp) seleccion = (seleccion + total - 1) % total;
    if (pulsado & kDown) seleccion = (seleccion + 1) % total;
    const float y = 450.0f - 33.0f * (total - 1);
    dl->AddRectFilled(a.At(220,190), a.At(980,710), IM_COL32(9,24,42,255), 20*a.s);
    dl->AddRect(a.At(220,190), a.At(980,710), IM_COL32(96,182,214,220), 20*a.s, 0, 2*a.s);
    S::MenuText(dl, a.At(600,280), 53*a.s, titulo, true, false, 700*a.s);
    for (int i = 0; i < total; ++i) {
      const float fila = y + 66.0f*i;
      if (seleccion == i)
        dl->AddRectFilled(a.At(276,fila-29), a.At(924,fila+29), IM_COL32(33,88,122,255), 10*a.s);
      S::MenuText(dl, a.At(600,fila), 39*a.s, opciones[i], seleccion == i, false, 626*a.s);
    }
    S::mode::Help(dl, a, {{"A", IdiomaIW("Elegir", "Select", "Choisir", "Auswählen", "Scegli", "Escolher", "選択")}});
    return seleccion;
  }

  static const char* ReintentarIW() {
    return IdiomaIW("Reintentar", "Retry", "Réessayer", "Erneut versuchen", "Riprova", "Tentar de novo", "リトライ");
  }
  static const char* AlMapaIW() {
    return IdiomaIW("Volver al mapa", "Return to map", "Retour à la carte", "Zur Karte zurück",
                    "Torna alla mappa", "Voltar ao mapa", "マップに戻る");
  }

  void DrawDerrotaIW(ImDrawList* dl, const S::Area& a, uint16_t pulsado, bool auto_on) {
    if (g_iw_reintento_pausa) {
      g_iw_reintento_pausa = false;
      if (Lanzar()) return;
    }
    if (derrota_iw_cambio_ != g_cambio) {
      derrota_iw_cambio_ = g_cambio;
      opcion_derrota_iw_ = 0;
      REXLOG_INFO("dbz3 iw combate: resultado de derrota");
    }
    if (pulsado & (kUp | kDown)) opcion_derrota_iw_ = 1 - opcion_derrota_iw_;
    const char* opciones[] = {ReintentarIW(), AlMapaIW()};
    // El fondo de misión usa el centro 4:3. El oscurecido pertenece a la
    // ventana entera y mantiene los laterales bajo el mismo velo.
    dl->PushClipRectFullScreen();
    dl->AddRectFilled(ImVec2(), ImGui::GetIO().DisplaySize, IM_COL32(2, 6, 12, 208));
    dl->PopClipRect();
    S::Frame(dl, a.At(290, 270), a.At(910, 622), a.s);
    S::MenuText(dl, a.At(600, 346), 58 * a.s,
                IdiomaIW("Misión fallida", "Mission failed", "Mission échouée", "Mission gescheitert",
                         "Missione fallita", "Missão fracassada", "ミッション失敗"),
                true, false, 930 * a.s);
    dl->AddLine(a.At(381, 405), a.At(819, 405), IM_COL32(151, 185, 202, 180), 2 * a.s);
    for (int i = 0; i < 2; ++i) {
      const float y = 476.0f + 84.0f * i;
      const bool elegida = opcion_derrota_iw_ == i;
      if (elegida) S::Highlight(dl, a.At(360, y - 30), a.At(840, y + 30), float(ImGui::GetTime()));
      S::MenuText(dl, a.At(600, y), 38 * a.s, opciones[i], elegida, false, 550 * a.s);
    }
    S::mode::Help(dl, a, {{"A", IdiomaIW("Elegir", "Select", "Choisir", "Auswählen", "Scegli", "Escolher", "選択")}});
    if (pulsado & kB || ((pulsado & kA) && opcion_derrota_iw_ == 1)) return EjecutarDerrotaIW(false);
    if (auto_on || (pulsado & (kA | kStart))) EjecutarDerrotaIW(true);
  }

  void EjecutarDerrotaIW(bool reintentar) {
    if (reintentar) Lanzar();
    else Salir();
  }

  int opcion_derrota_iw_ = 0;
  uint64_t derrota_iw_cambio_ = ~0ull;

  // Tarjeta del combate (y la de reintentar tras perder): las dos caras, "VS" y el aviso.
  void DrawCombate(ImDrawList* dl, const S::Area& a, float t, uint16_t pressed, bool auto_on, bool perdido) {
    const Paso& p = g_pasos[size_t(g_paso)];
    S::Banner(dl, a, kTitulos[g_modo]());
    int j = p.jugador;
    Cara(dl, a, j, false, !perdido, t);
    Cara(dl, a, p.rival, true, true, t);
    const float in = Ease((t - cambio_at_) / 0.35f);
    S::MenuText(dl, a.At(600, 330), (110 + 40 * (1 - in)) * a.s, "VS", true, false);
    std::string aviso = p.mapa < 0 ? std::string() : std::string(p.texto());
    if (g_modo == kBuu && p.jugador == kSuperBu) aviso = std::string(kAbsorciones[g_forma_bu].nombre()) + ". " + aviso;
    if (g_modo == kTablero && g_vida > 0) {
      char v[64];
      std::snprintf(v, sizeof(v), T::T(" Vida: %d.", " Health: %d."), g_vida);
      aviso += v;
    }
    if (perdido) {
      const bool tablero = g_modo == kTablero;
      dl->AddRectFilled(a.At(150, 525), a.At(1050, 600), IM_COL32(8, 30, 48, 215), 10 * a.s);
      S::MenuText(dl, a.At(600, 562), 38 * a.s, tablero ? T::T("¡Fracaso!", "Failure!") : T::T("¡Derrota!", "Defeat!"),
                  true, false);
      S::Speech(dl, a.At(60, 640), a.At(1140, 790), a.s,
                tablero ? T::T("Has caído en el tablero: vuelves a Kame House y las casillas se reinician.",
                               "You fell on the board: back to Kame House, and the spaces reset.")
                        : T::T("¿Lo intentas otra vez?", "Want to try again?"),
                -1);
      Ayuda(dl, a, {{"A", tablero ? T::T("Al tablero", "To the board") : T::T("Reintentar", "Retry")},
                    {"B", T::T("Salir", "Quit")}});
      if (auto_on) pressed |= kA;
      if (pressed & kB) return Salir();
      if (pressed & kA) {
        if (tablero) return VolverAlTablero();
        Publicar(kPantalla);
      }
      return;
    }
    if (!aviso.empty()) {
      dl->AddRectFilled(a.At(150, 525), a.At(1050, 600), IM_COL32(8, 30, 48, 215), 10 * a.s);
      S::MenuText(dl, a.At(600, 562), 32 * a.s, aviso.c_str(), true, false);
    }
    std::string texto = NombreDe(j) + T::T(" contra ", " versus ") + NombreDe(p.rival) + ".";
    if (g_intentos > 0) {
      char k[48];
      std::snprintf(k, sizeof(k), T::T(" Intento %d.", " Try %d."), g_intentos + 1);
      texto += k;
    }
    S::Speech(dl, a.At(60, 640), a.At(1140, 790), a.s, texto.c_str(), -1);
    Ayuda(dl, a, {{"A", T::T("¡A luchar!", "Fight!")}, {"B", T::T("Salir", "Quit")}});
    if (auto_on) pressed |= kA;
    if (pressed & kB) return Salir();
    if ((pressed & kA) && !Lanzar()) {
      REXLOG_WARN("dbz3 misiones: el conector no acepto el combate (otro pendiente)");
      // R1: el reintento de la tarjeta tambien cuenta; al tercer rechazo se suelta el contacto y se vuelve al
      // tablero (solo Dragon World; los demas modos conservan su tarjeta tal cual).
      if (g_modo == kTablero && b2::CombateRechazado()) return Publicar(kTableroF);
    }
  }

  // Dragon Mission de IW (frente P1): mapa del mundo, ficha y resultado con los graficos de la copia del jugador
  // (pasarela_iw.cpp). Lo que no cambia en cada cuadro (tabla, motivos, records, avance) se rehace al cambiar de pantalla.
  void DrawMapaIW(ImDrawList* dl, ImGuiIO& io, float t, uint16_t pressed, bool auto_on) {
    const auto dm = DM();
    PantallaDM& pantalla_ = g_iw_road ? pantalla_road_ : pantalla_dm_;   // Fighter's Road: su propio cursor
    const auto textos = IW();
    if (!dm) return Salir();
    // EU 0x285F30 estado 2: la salida del resultado encola la vuelta.
    const bool resultado_combate = !g_iw_road && g_iw_vista == 2 && g_iw_res.mision > 0;
    const bool espera_resultado = resultado_combate && REXCVAR_GET(dbz3_iw_vuelta_tras_resultado);
    if (!espera_resultado && g_iw_vuelta_combate.exchange(false)) pantalla_.VolverDelCombate(resultado_combate);
    if (iw_cambio_ != g_cambio || iw_gen_ != g_iw_gen.load()) {
      iw_cambio_ = g_cambio;
      iw_gen_ = g_iw_gen.load();
      {
        std::lock_guard<std::mutex> lk(g_iw_mu);
        tabla_iw_ = g_iw_tabla;
      }
      info_.motivo.assign(size_t(tabla_iw_.size()) + 1, std::string());
      info_.mejor.assign(size_t(tabla_iw_.size()) + 1, 0);
      info_.puntaje.assign(size_t(tabla_iw_.size()) + 1, 0);
      info_.road = g_iw_road;
      info_.hecho = g_iw_road ? LeerProgreso("iw_road_hecho", kMisionesDM) : LeerProgreso("iw_hecho", 0);
      info_.abiertas = int(tabla_iw_.size());
      for (const MisionTablaIW& m : tabla_iw_) {
        if (m.numero < 1 || m.numero > int(tabla_iw_.size())) continue;
        if (const char* no = MotivoIW(m)) info_.motivo[size_t(m.numero)] = no;
        info_.mejor[size_t(m.numero)] = LeerProgreso("iw_rango_" + std::to_string(m.numero), 0);   // mejor rango + 1
        // DS108: marcador (BEST SCORE) de la ficha. En el original el SCORE es el valor del registro de la mision
        // (StoryMg_ScoreDigitSelect EU 0x32A980 lee +0x04 del bloque 0x5c1d8c; 0 = guion, como la captura de DS19).
        info_.puntaje[size_t(m.numero)] = LeerProgreso("iw_mejor_" + std::to_string(m.numero), 0);
      }
      // abiertas: hasta la primera sin hacer que sea jugable o que solo pida un personaje que el jugador puede crear
      // (Pack Infinite World): esa frena el avance, como en IW, y dice a quien falta. Las que aun no estan portadas
      // (entrenamientos de mandos) se saltan para no dejar la partida atascada. Antes se saltaba todo lo bloqueado y se
      // abrian misiones de mas adelante (informe R6: tras la 73 salia la 76).
      auto falta_pj = [](const MisionTablaIW& m) {
        return m.numero > kMisionesDM ? IWaB3(m.rival) < 0 : (IWaB3(m.jugador) < 0 || IWaB3(m.rival) < 0);
      };
      for (const MisionTablaIW& m : tabla_iw_) {
        if ((m.numero > kMisionesDM) != g_iw_road) continue;   // Dragon Mission o Fighter's Road
        if (m.numero > info_.hecho && (info_.motivo[size_t(m.numero)].empty() || falta_pj(m))) {
          info_.abiertas = m.numero;
          break;
        }
      }
    }
    info_.dm = dm.get();
    info_.textos = textos.get();
    info_.tabla = &tabla_iw_;
    if (g_iw_mision != 0) {
      pantalla_.Elegir(info_, g_iw_mision < 0 ? info_.abiertas : g_iw_mision);
      g_iw_mision = 0;
    }
    if (auto_on) pressed |= kA;
    if (dbz3::iwmini::Activo()) pressed = 0;   // minijuego en curso (frente P4): el mapa espera
    // video de la historia encima: lee A/START (y 0,4 s despues, que la A que lo salta no elija en el mapa)
    const bool en_video = dbz3::video::Activo();
    if (iw_en_video_ && !en_video) iw_mudo_hasta_ = NowMs() + 400;
    iw_en_video_ = en_video;
    if (en_video || NowMs() < iw_mudo_hasta_) pressed = 0;
    const int menu_iw = g_iw_vista != 0 ? PistaMenuIW(g_iw_vista) : -1;   // M6 (mod opcional iw.musica_menus)
    MusicaIW(dbz3::iwmini::Activo() ? PistaMinijuegoIW()
             : en_video || pantalla_.Contando() || g_iw_esperando_video ? -1
             : menu_iw >= 0 ? menu_iw : pantalla_.Pista(info_));
    if (!en_video && g_iw_esperando_video) {   // acabo el video de antes: su combate
      g_iw_esperando_video = false;
      SondaIW();   // (tambien tras el video de antes)
      if (g_iw_tras_video.iw == 3) VigilarFormaIW();
      if (g_iw_tras_video.iw == 5 || g_iw_tras_video.iw == 6) VigilarEntrenoIW(g_iw_tras_video.iw);
      g_pasos = {g_iw_tras_video};
      g_paso = 0;
      g_intentos = 0;
      if (!Lanzar()) Publicar(kPantalla);
      return;
    }
    dbz3::iwmini::Resultado mr;
    const int mini_prueba = pantalla_.TomarPruebaRegistroMini();
    if (mini_prueba) {
      mr.clave = mini_prueba;
      mr.dificultad = pantalla_.DificultadMiniLanzada();
      mr.superado = true;
      mr.score = mr.dificultad == 2 ? 234 : 123;
      mr.rango = mr.dificultad == 2 ? 3 : 1;
      mr.zeni = 0;
      REXLOG_INFO("dbz3 iw registro: prueba de persistencia, resultado controlado, dificultad {}", mr.dificultad);
    }
    if (mini_prueba || dbz3::iwmini::TomarResultado(mr)) {   // vuelta de un minijuego: su resultado
      // DS108: el mapa usa los campos separados de DS102 (score / zeni / saldo), no el historico `puntos`.
      // Origen (EU): Results_ComputeTotalsAndRewards 0x2E9AF0 escribe en el bloque de resultados la fila TOTAL SCORE
      // (+0x0C/+0x0D), el rango (+0x12) y el premio EARNED (+0x13); Battle_ApplyResultRewards 0x28A020 lo aplica
      // (SetScore con el marcador +0x04, monedero +0x5A con tope 0xF41DC y guardado del registro) y
      // LoadWaitRewardScreen 0x285F30 pinta EARNED con +0x168 y TOTAL con iRam005c154c (el monedero ya sumado).
      ResultadoDM r;
      r.segundos = mr.centesimas / 100;
      r.centesimas = mr.centesimas;   // TIME con centesimas (M'SS"CC), como +0x74 y Results_UpdateTally 0x2E9D40
      r.con_tiempo = mr.con_tiempo;
      r.puntos = mr.puntos;
      const int score = mr.score >= 0 ? mr.score : mr.puntos;
      const int zeni = mr.zeni >= 0 ? mr.zeni : mr.puntos;
      // fase 1 (7/11): -2 = fallo sin rango (vuelo, EU 0x33C420): llega INTACTO a la pantalla (sin letra; -1 seria "por
      // puntos") y no da progreso de rango (EU 0x28A020 se salta los premios con rango < 0)
      const int rango = mr.rango == -2 ? -2 : mr.rango >= 0 ? mr.rango : PantallaDM::Rango(score);
      r.score = score;
      r.zeni = zeni;
      r.rango = rango;   // el del minijuego (su formula de IW), no el recalculado por puntos (auditoria8/B)
      r.objetos = mr.objetos;
      r.objetos_total = mr.objetos_total;   // DS153: MSNMW pinta el % de objetos (EU 0x323150: +0x165c/+0x165a)
      r.great = mr.great, r.good = mr.good, r.normal = mr.normal;   // 0x7DA/0x7E1 (Results_*)
      r.offence = mr.offence, r.defence = mr.defence;               // QTE de dos carriles (panel propio: se omite)
      if (mr.clave == 0x7D3) r.ladrillos = mr.objetos;   // fila BRICKS DESTROYED (334/1 t17, fila 2)
      r.clave_mini = mr.clave;                           // s1 F04.3: titulo del minijuego arriba
      if (mr.superado)   // escalafon: 10 por rango mejorado del minijuego
        RangoMejora("rango_iw_mini_" + std::to_string(mr.clave), std::max(rango, -1) + 1, 10);
      // Marcador del minijuego: iw_mini_<clave> = mejor SCORE (Results_ComputeTotalsAndRewards: fila TOTAL SCORE;
      // SetScore 0x2AE040 elige el hueco del marcador en el registro de la mision). iw_rango_mini_<clave> = mejor
      // rango + 1 (Battle_ComputeRankAndRecord 0x28A5E0 guarda el rango; 0 = sin superar).
      const std::string clave = "iw_mini_" + std::to_string(mr.clave);
      const int antes = LeerProgreso(clave, 0);
      if (score > antes) GuardarProgreso(clave, score);
      const int dif = pantalla_.DificultadMiniLanzada();
      const bool tiempo = MarcaCronometradaIW(mr.clave);
      r.nuevo_record = GuardarMarcaMiniIW(mr.clave, dif, tiempo ? mr.centesimas : score, rango);
      r.mejor = tiempo ? std::max(antes, score) : LeerMarcaMiniIW(mr.clave, dif).score;
      const std::string clave_rango = "iw_rango_mini_" + std::to_string(mr.clave);
      if (std::max(rango, -1) + 1 > LeerProgreso(clave_rango, 0)) GuardarProgreso(clave_rango, std::max(rango, -1) + 1);
      // Monedero de IW: suma el premio +0x5A del bloque de resultados a las DOS bolsas de la campana
      // (iRam005c154c/iRam005c1550) con tope 0xF41DC = 999900. `iw_zeni` es la bolsa del port; a rpg::Premio entra solo
      // lo que cabe. `saldo` = lo que ensena la fila TOTAL (el monedero ya sumado).
      // EU 0x28A020 Battle_ApplyResultRewards
      r.saldo = AbonarPremioIW(rango < 0 ? 0 : zeni);
      if (r.saldo < 0) REXLOG_WARN("dbz3 misiones: iw: premio sin confirmar");
      pantalla_.GuardarRegistro(info_);   // Save_UpdateRecordIfChanged (EU 0x2B81D0): el bloque del registro, ya con el monedero
      for (const CasillaDM& c : dm->casillas) {   // su escena de despues (FD08B tras el 10, la nave de Namek)
        if (c.tipo == 0 && c.clave == mr.clave && mr.superado) g_iw_despues = VideoIW(*dm, 0, c.indice, true);
      }
      g_iw_res = r;
      g_iw_vuelta_combate = true;   // H03: vuelta de minijuego: el mapa no repite la intro de 100 cuadros
      g_iw_vista = 2;
      ++g_cambio;
      REXLOG_INFO("dbz3 misiones: iw: minijuego {:#x} acabado: {} (TIME {} cs, score {}, zeni {}, monedero {})",
                  mr.clave, mr.superado ? "superado" : "no superado", r.centesimas, score, zeni, r.saldo);
    }
    // PRUEBA (F5): DBZ3_TEST_IW_RESMINI=1 ensena una vez, al abrir el mapa, un resultado de minijuego de muestra. DS153:
    // 0x7D0 (MSNMW) porque es de los que NO tienen panel propio y usa el del mapa (TIME/RANK/OBJETOS %/SCORE/EARNED/TOTAL);
    // 0x7D3 ya pinta su propia tabla en iw_mini_disparo.cpp. No suma Zenie ni guarda nada.
    if (static bool hecho = false; !hecho && g_iw_vista == 0 && std::getenv("DBZ3_TEST_IW_RESMINI")) {
      hecho = true;
      ResultadoDM r;
      r.segundos = 95, r.centesimas = 9500;   // TIME con centesimas (M'SS"CC)
      r.puntos = r.score = r.zeni = 4200;    // SCORE/TOTAL SCORE y EARNED (premio)
      r.saldo = SaldoPrevistoIW(r.zeni);   // TOTAL ZENI (monedero + premio)
      r.rango = 3, r.objetos = 37, r.objetos_total = 100, r.nuevo_record = true;   // 37 % de objetos (0x7D0)
      r.clave_mini = 0x7D0;   // s1 F04.3: con su titulo (Go after Raditz!)
      g_iw_res = r;
      g_iw_vista = 2;
      ++g_cambio;
      REXLOG_INFO("dbz3 misiones: iw: prueba: resultado de minijuego de muestra");
    }
    if (g_iw_vista == 3) return DrawElegirRoad(dl, io, t, pressed);
    if (g_iw_vista == 0) {
      // EU 0x289E68: los creditos siguen al epilogo de la 77. Si falta el video, reintentar al volver al modo.
      if (g_iw_creditos_pendientes && !g_iw_road && !en_video && !pantalla_.Contando() && !dbz3::iwmini::Activo()) {
        g_iw_creditos_pendientes = false;
        const bool iniciado = dbz3::video::ReproducirIW(dbz3::video::kFinalIW);
        REXLOG_INFO("dbz3 misiones: iw: final de Dragon Mission: creditos (ENDING.SFD): {}",
                    iniciado ? "reproduciendo" : "no esta");
        if (iniciado) {
          GuardarProgreso("iw_creditos", 2);
          return;
        }
      }
      dbz3::iwmini::Dificultad(pantalla_.Dificultad());   // la ficha fija el nivel al arrancar el minijuego
      // R12: el personaje que se lleva en el mapa (IW: el de la ultima mision, DM+0x374; el vuelo lo compara con 2 / 9)
      dbz3::iwvuelo::PersonajeDelMapa(info_.hecho >= 1 && info_.hecho <= int(tabla_iw_.size()) ? tabla_iw_[size_t(info_.hecho - 1)].jugador : -1);
      if (dbz3::ingame::tutorial::Mostrar(g_iw_road ? "fighters_road" : "dragon_mission")) pressed = 0;   // F3
      const auto ac = pantalla_.Mapa(dl, io, t, pressed, info_);
      if (ac == PantallaDM::kSalir && g_iw_road) {   // B o Y en Fighter's Road: de vuelta a Dragon Mission
        g_iw_road = false;
        ++g_cambio;
        return;
      }
      if (ac == PantallaDM::kSalir) return Salir();
      if (ac == PantallaDM::kRoad) {   // Y: Fighter's Road, primero el luchador en la rueda del juego
        int traje = 0;
        dbz3::modos::UltimoDuelo(&g_iw_luchador, &traje);
        g_iw_luchador = LeerProgreso("iw_road_luchador", g_iw_luchador);
        REXLOG_INFO("dbz3 misiones: iw: Fighter's Road: eleccion del luchador ({}): rueda del juego", g_iw_luchador);
        EleccionRoadNativa();
        return;
      }
      if (ac == PantallaDM::kMinijuego) REXLOG_INFO("dbz3 misiones: iw: minijuego del mapa (frente P4)");
      if (ac == PantallaDM::kElegir) {
        g_iw_vista = 1;
        ++g_cambio;
        REXLOG_INFO("dbz3 misiones: iw: ficha de la mision {}", pantalla_.Mision(info_));
      }
    } else if (g_iw_vista == 1) {
      const int n = pantalla_.Mision(info_);
      Paso x;
      info_.regla.clear();
      if (n >= 1 && n <= int(tabla_iw_.size())) x = PasoIW(tabla_iw_[size_t(n - 1)], info_.regla);
      const auto ac = pantalla_.Ficha(dl, io, t, pressed, info_);
      if (ac == PantallaDM::kVolver || x.tipo != kCombate) {
        g_iw_vista = 0;
        ++g_cambio;
      } else if (ac == PantallaDM::kEmpezar) {
        // El paso conserva la selección aunque se redibuje el mapa durante el vídeo previo.
        x.equipo_iw = TomarEquipoIW();
        if (x.reglas.nivel_com < 0) x.reglas.nivel_com = pantalla_.NivelCom();
        g_iw_dificultad = pantalla_.Dificultad();
        g_pasos = {x};
        g_paso = 0;
        g_intentos = 0;
        g_iw_vista = 0;
        REXLOG_INFO("dbz3 misiones: iw: MISSION START mision {} (COM {})", n, x.reglas.nivel_com);
        if (const int v = VideoIW(*dm, 1, n - 1, false); v >= 0) {   // FD01B antes de la 11...
          REXLOG_INFO("dbz3 misiones: iw: escena de la historia antes de la mision {}: video {} ({} lineas)", n, v,
                      size_t(v) < dm->subtitulos.size() ? dm->subtitulos[size_t(v)].size() : 0);
          const auto ruta = RutaVideoIW(*dm, v);
          // DBZ3_IW_ESCENA: escena de MOTOR decodificada (generar.py) en vez del video/respaldo, para probarla.
          const bool forzar = std::getenv("DBZ3_IW_ESCENA") != nullptr;
          if (!forzar && dbz3::video::ReproducirEscenaIW(v, ruta, dm->raiz)) {   // el original
            REXLOG_INFO("dbz3 misiones: iw: video de la historia {} ({}): reproduciendo", v, ruta.filename().string());
            g_iw_tras_video = x;
            g_iw_esperando_video = true;
            ++g_cambio;
            return;
          }
          dbz3::cinematica::Empezar(EscenaHistoriaIW(*dm, v));   // respaldo: con los modelos de B3 (o la de motor)
        }
        SondaIW();
        if (x.iw == 3) VigilarFormaIW();
        if (x.iw == 4) VigilarEntreno2();
        if (x.iw == 5 || x.iw == 6) VigilarEntrenoIW(x.iw);
        if (!Lanzar()) Publicar(kPantalla);   // otro combate pendiente: la tarjeta lo reintenta
      }
    } else if (pantalla_.Resultado(dl, io, t, pressed, info_, g_iw_res,
                                   espera_resultado && g_iw_vuelta_combate.load())) {
      if (std::getenv("DBZ3_TEST_IW_FLUJO"))
        REXLOG_INFO("dbz3 niwa resultado cerrado mision={} mini={}", g_iw_res.mision, g_iw_res.clave_mini);
      g_iw_vista = 0;
      ++g_cambio;
      if (espera_resultado && g_iw_vuelta_combate.exchange(false)) pantalla_.VolverDelCombate(resultado_combate);
      if (g_iw_despues >= 0) {   // la escena de la historia de despues, sobre el mapa
        REXLOG_INFO("dbz3 misiones: iw: escena de la historia despues: video {} ({} lineas)", g_iw_despues,
                    size_t(g_iw_despues) < dm->subtitulos.size() ? dm->subtitulos[size_t(g_iw_despues)].size() : 0);
        pantalla_.Contar(g_iw_despues);
        g_iw_despues = -1;
      }
    }
  }

  // Fighter's Road como en IW (LoadWaitFightersRoadSelectionFunc: la rueda normal del select): el piloto del Tag Team
  // lleva al Duelo > 1P VS COM y a su rueda (la pasarela se oculta), el jugador elige, el aviso de select_ext.cpp da el
  // id, y el piloto vuelve atras (Y: menu de capsulas -> rueda -> Duelo -> menu principal) y abre el mapa del Road. Si
  // no se llega a la rueda o el jugador sale sin elegir, la eleccion de respaldo de abajo (o el mapa de Dragon Mission).
  static void EleccionRoadNativa() {   // con g_mu
    if (g_iw_eligiendo.exchange(true)) return;
    g_iw_elegido = -1;
    dbz3::ingame::RegistrarEleccion([](int jugador, int id) {
      if (jugador == 0 && g_iw_elegido.load() < 0) g_iw_elegido = id;
    });
    std::thread([] {
      namespace P = dbz3::ingame::pilot;
      constexpr uint16_t kYp = 0x8000;
      constexpr int kDuelo = 14;
      auto esperar = [](auto cond, int64_t ms) {
        for (const int64_t fin = NowMs() + ms; NowMs() < fin; std::this_thread::sleep_for(std::chrono::milliseconds(50)))
          if (cond()) return true;
        return false;
      };
      esperar([] { return !P::Busy() && dbz3::ingame::GameScreen() == kMainScreen; }, 3000);
      dbz3::ingame::PilotarAlDuelo(0);   // Duelo > 1P VS COM
      const bool rueda = esperar([] { return !P::Busy() && dbz3_select_live(); }, 15000);
      REXLOG_INFO("dbz3 misiones: iw: Fighter's Road: rueda del juego {} (pantalla {})", rueda ? "abierta" : "sin abrir",
                  dbz3::ingame::GameScreen());
      // elige, o sale (de vuelta al menu principal) sin elegir
      esperar([] { return g_iw_elegido.load() >= 0 || (!P::Busy() && dbz3::ingame::GameScreen() == kMainScreen); },
              rueda ? 180000 : 0);
      dbz3::ingame::RegistrarEleccion(nullptr);
      const int id = g_iw_elegido.load();
      if (id >= 0) {   // de vuelta: menu de capsulas -> rueda -> Duelo -> menu principal (Y; nunca en el menu
        esperar([] { return !P::Busy(); }, 3000);   // principal, que Y ahi va al titulo)
        std::this_thread::sleep_for(std::chrono::milliseconds(600));
        // un Y cada vez, mirando la pantalla despues de cada uno: se para en el menu principal (la rueda es parte de la
        // pantalla del Duelo, 14; PressUntilBrowse/PressToLeave seguian pulsando y llegaban al titulo)
        for (int i = 0; i < 10 && dbz3::ingame::GameScreen() != kMainScreen; ++i) {
          REXLOG_INFO("dbz3 misiones: iw: Fighter's Road: atras (Y) desde la pantalla {} (rueda {})",
                      dbz3::ingame::GameScreen(), dbz3_select_live());
          P::Run({P::Press(kYp)});
          esperar([] { return !P::Busy(); }, 2000);
          esperar([] { return dbz3::ingame::GameScreen() == kMainScreen; }, 900);
        }
        (void)kDuelo;
      }
      std::lock_guard<std::mutex> lk(g_mu);
      if (id >= 0) {
        g_iw_luchador = id;
        GuardarProgreso("iw_road_luchador", id);
        g_iw_road = true;
        g_iw_vista = 0;
        g_iw_mision = -1;
        REXLOG_INFO("dbz3 misiones: iw: Fighter's Road con el id {} (rueda del juego; hechos hasta el {})", id,
                    LeerProgreso("iw_road_hecho", kMisionesDM));
      } else {
        g_iw_vista = rueda ? 0 : 3;   // sin rueda: la eleccion de respaldo
        REXLOG_INFO("dbz3 misiones: iw: Fighter's Road: sin eleccion en la rueda ({})", rueda ? "salio" : "respaldo");
      }
      ++g_cambio;
      g_iw_eligiendo = false;
    }).detach();
  }

  // Fighter's Road: el luchador para los 105 combates (izquierda/derecha, A empieza, B vuelve). ponytail: en IW es la
  // rueda del select del juego (EU 0x2B1150, LoadWaitCharacterWheelFunc(2)); aqui, la cara del marcador y su nombre
  // como en los retos del HUB, con el del ultimo Duelo de partida (la rueda nativa: con el piloto del Tag Team).
  void DrawElegirRoad(ImDrawList* dl, ImGuiIO& io, float t, uint16_t pressed) {
    const auto a = S::GameArea(io);
    dl->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32(0, 0, 0, 235));
    for (int dir : {-1, 1}) {
      if (!(pressed & (dir < 0 ? kLeft : kRight))) continue;
      for (int k = 0, id = g_iw_luchador; k < 64; ++k) {
        id = (id + dir + 64) % 64;
        if (dbz3::modos::EsJugable(id)) {
          g_iw_luchador = id;
          break;
        }
      }
    }
    S::Banner(dl, a, "Fighter's Road");
    const ImVec2 g0 = a.At(S::mode::kX0, S::mode::kTop), g1 = a.At(S::mode::kX1, S::mode::kTop + 300);
    S::Frame(dl, g0, g1, a.s);
    if (ImTextureID c = CaraDe(g_iw_luchador))
      dl->AddImage(c, a.At(S::mode::kCx - 90, S::mode::kTop + 40), a.At(S::mode::kCx + 90, S::mode::kTop + 220));
    S::MenuText(dl, a.At(S::mode::kCx, S::mode::kTop + 260), S::mode::kHead * a.s, NombreDe(g_iw_luchador).c_str(),
                true, false, (g1.x - g0.x) * 0.9f);
    S::Arrows(dl, ImVec2(g0.x - 18 * a.s, g0.y), ImVec2(g1.x + 18 * a.s, g1.y), 40 * a.s, t);
    S::mode::Help(dl, a, {{"A", T::T("Empezar", "Start")}, {"B", T::T("Volver", "Back")}});
    if (pressed & kB) {
      g_iw_vista = 0;
      ++g_cambio;
    } else if (pressed & (kA | kStart)) {
      GuardarProgreso("iw_road_luchador", g_iw_luchador);
      g_iw_road = true;
      g_iw_vista = 0;
      g_iw_mision = -1;
      ++g_cambio;
      REXLOG_INFO("dbz3 misiones: iw: Fighter's Road con el id {} (hechos hasta el {})", g_iw_luchador,
                  LeerProgreso("iw_road_hecho", kMisionesDM));
    }
  }

  // Imagenes de las misiones de IW (titulo y texto de la copia del jugador) como texturas.
  void TexturasIW() {
    const auto d = IW();
    if (!d || tex_iw_gen_ == g_iw_gen.load()) return;
    auto* drawer = dbz3::launcher::PreviewDrawer();
    if (!drawer) return;
    tex_iw_gen_ = g_iw_gen.load();
    tex_iw_.clear();
    for (size_t i = 0; i < d->misiones.size(); ++i) {
      for (int k = 0; k < 2; ++k) {
        const Imagen& img = k == 0 ? d->misiones[i].titulo : d->misiones[i].texto;
        if (!img) continue;
        Tex t;
        t.tex = drawer->CreateTexture(uint32_t(img.w), uint32_t(img.h), rex::ui::ImmediateTextureFilter::kLinear, false,
                                      img.rgba.data());
        t.w = float(img.w);
        t.h = float(img.h);
        if (t.tex) tex_iw_[int(i) * 2 + k] = std::move(t);
      }
    }
  }

  // Mision de IW: su titulo y su texto (imagenes del juego de origen, en ingles) en una franja oscura, y en el
  // bocadillo las reglas en el idioma del juego.
  void DrawInforme(ImDrawList* dl, const S::Area& a, float t, uint16_t pressed, bool auto_on) {
    const Paso& p = g_pasos[size_t(g_paso)];
    S::Banner(dl, a, kTitulos[g_modo]());
    TexturasIW();
    const float in = Ease((t - cambio_at_) / 0.35f);
    S::Frame(dl, a.At(230, 150 + 20 * (1 - in)), a.At(970, 600 + 20 * (1 - in)), a.s);
    dl->AddRectFilled(a.At(250, 170), a.At(950, 580), IM_COL32(16, 22, 48, 235), 8 * a.s);
    auto img = [&](int k, float cx, float cy, float alto) {
      auto it = tex_iw_.find(p.informe * 2 + k);
      if (it == tex_iw_.end()) return false;
      const Tex& x = it->second;
      const float w = x.w * alto / x.h;
      dl->AddImage(reinterpret_cast<ImTextureID>(x.tex.get()), a.At(cx - w * 0.5f, cy - alto * 0.5f),
                   a.At(cx + w * 0.5f, cy + alto * 0.5f));
      return true;
    };
    if (!img(0, 600, 225, 66)) S::MenuText(dl, a.At(600, 225), 44 * a.s, T::T("Misión", "Mission"), true, false);
    img(1, 600, 410, 280);
    Bocadillo(dl, a, t, p.texto_propio.empty() ? p.texto() : p.texto_propio.c_str(), 0.5f);
    Ayuda(dl, a, {{"A", T::T("Aceptar", "OK")}, {"B", T::T("Salir", "Quit")}});
    if (auto_on) pressed |= kA;
    if (pressed & kB) return Salir();
    if (pressed & (kA | kStart)) Siguiente();
  }

  // Bu: con que absorcion lucha el siguiente combate (las que tiene; las demas, en gris).
  void DrawEleccion(ImDrawList* dl, const S::Area& a, float t, uint16_t pressed, bool auto_on) {
    S::Banner(dl, a, kTitulos[g_modo]());
    Cara(dl, a, kSuperBu, false, true, t);
    const int n = kNAbsorciones;
    const float y0 = 190, paso = 90;
    S::Frame(dl, a.At(470, y0), a.At(1110, y0 + 30 + paso * float(n)), a.s);
    if (pressed & kUp) {
      for (int k = 1; k <= n; ++k) {
        const int c = (g_forma_bu + n - k) % n;
        if (g_absorbidos & (1 << c)) {
          g_forma_bu = c;
          break;
        }
      }
    }
    if (pressed & kDown) {
      for (int k = 1; k <= n; ++k) {
        const int c = (g_forma_bu + k) % n;
        if (g_absorbidos & (1 << c)) {
          g_forma_bu = c;
          break;
        }
      }
    }
    for (int k = 0; k < n; ++k) {
      const float y = y0 + 15 + paso * (float(k) + 0.5f);
      const bool tiene = (g_absorbidos & (1 << k)) != 0;
      if (k == g_forma_bu) S::Highlight(dl, a.At(485, y - paso * 0.5f + 6), a.At(1095, y + paso * 0.5f - 6), t);
      S::MenuText(dl, a.At(790, y), 38 * a.s, tiene ? kAbsorciones[k].nombre() : "???", k == g_forma_bu, !tiene);
    }
    Bocadillo(dl, a, t, T::T("¿Con qué absorción lucha Buu en el siguiente combate?",
                             "Which absorption does Buu fight with in the next battle?"), 0.22f);
    Ayuda(dl, a, {{"A", T::T("Elegir", "Select")}, {"B", T::T("Salir", "Quit")}});
    if (auto_on) {   // prueba: la absorcion mas nueva
      for (int k = n - 1; k >= 0; --k) {
        if (g_absorbidos & (1 << k)) {
          g_forma_bu = k;
          break;
        }
      }
      pressed |= kA;
    }
    if (pressed & kB) return Salir();
    if (pressed & (kA | kStart)) {
      REXLOG_INFO("dbz3 misiones: Bu elige {} (traje {})", kAbsorciones[g_forma_bu].nombre.es, TrajeBu(g_forma_bu));
      Siguiente();
    }
  }

  void DrawFinal(ImDrawList* dl, const S::Area& a, float t, uint16_t pressed, bool auto_on) {
    const Paso& p = g_pasos[size_t(g_paso)];
    S::Banner(dl, a, kTitulos[g_modo]());
    Cara(dl, a, p.quien, false, true, t);
    S::MenuText(dl, a.At(850, 330), 56 * a.s, T::T("¡Completado!", "Complete!"), true, false);
    Bocadillo(dl, a, t, p.texto(), 0.22f);
    Ayuda(dl, a, {{"A", T::T("Volver", "Back")}});
    if (auto_on) pressed |= kA;
    if (pressed & (kA | kStart | kB)) Terminar();
  }

  // Tablero: Dragon World de B2 (pasarela_b2.cpp); aqui solo se piden sus combates.
  void DrawTablero(ImDrawList* dl, const S::Area& a, float t, uint16_t pressed, bool auto_on) {
    (void)auto_on;   // el tablero lleva su propio ritmo en la prueba automatica
    int c[14] = {};
    if (dbz3::ingame::tutorial::Mostrar("dragon_world")) pressed = 0;   // F3
    b2::Mantenidos(g_pad.load());
    const int r = b2::Dibujar(dl, a, t, pressed, g_auto.load(), c);
    if (r == 1) {
      if (g_desde_menu_b2) { g_cursor_b2 = 0; return Publicar(kMenuB2); }
      return Salir();
    }
    if (r == 2) CombateTablero(c);
    if (r == 3) {
      const uint32_t obj = dbz3::ingame::MainMenuObj();
      if (!obj) return;
      using namespace dbz3::ingame::pilot;
      b2_nativo_ = true;
      b2_fuera_ = false;
      dbz3::iwtrad::LimpiarLatidoB2();
      dbz3::hub::EditSkillsB2(true);
      dbz3::ingame::SetMainMenuRow(4);
      Run({Poke(obj + 150, uint8_t(4)), PressToLeave(kA, kMainScreen)});
    }
  }
  // Nave de Babidi de B2 (pasarela_nave.cpp); aqui solo se piden sus combates.
  void DrawNave(ImDrawList* dl, const S::Area& a, float t, uint16_t pressed) {
    int c[7] = {};   // {jugador, rival, mapa, vida, tiempo, prueba, P2 humano}
    if (dbz3::ingame::tutorial::Mostrar("nave_babidi")) pressed = 0;   // F3
    nave::Mantenidos(g_pad.load());
    nave::Mandos(ent1_, ent2_, dos_mandos_);   // entrada por mando (1P/2P y rueda del 2P)
    const int r = nave::Dibujar(dl, a, t, pressed, g_auto.load(), c);
    if (r == 1) {
      g_pasos.clear();
      g_paso = 0;
      if (!REXCVAR_GET(dbz3_b2_menu_replica)) {
        REXLOG_INFO("dbz3 misiones: salida de la nave a la Pasarela");
        return Salir();
      }
      g_cursor_b2 = 6;
      g_desde_menu_b2 = true;
      REXLOG_INFO("dbz3 misiones: salida de la nave al menu principal B2");
      return Publicar(kMenuB2);
    }
    if (r == 2) CombateNave(c);
  }

  void DrawMenuB2(ImDrawList* dl, const S::Area& a, float t, uint16_t pressed) {
    const int r = nave::DibujarPrincipalB2(dl, a, t - cambio_at_, pressed, g_cursor_b2);
    if (r < 0) {
      // Busy pasa a false: el conector que abrio la Pasarela recupera el HUB.
      REXLOG_INFO("dbz3 misiones: menu principal B2 -> HUB");
      g_desde_menu_b2 = false;
      return Publicar(kNada);
    }
    if (r == 1) { g_desde_menu_b2 = true; return Entrar(kTablero); }
    if (r == 7) { g_desde_menu_b2 = true; return Entrar(kNave); }
    if (r > 1 && r < 7) {
      // Inventario P5: Duelo, Torneo, Training (0x261540), Edit Skills y Options
      // no tienen escena B2 portada. Training nativo B3 no es una escena B2.
      // Tablero y Nave sí están portados y se resuelven arriba, nunca por B3.
      const uint32_t obj = dbz3::ingame::MainMenuObj();
      if (!obj) return;
      const int fila = r - 1;
      using namespace dbz3::ingame::pilot;
      b2_nativo_ = true;
      b2_fuera_ = false;
      dbz3::iwtrad::LimpiarLatidoB2();
      dbz3::ingame::SetMainMenuRow(fila);
      Run({Poke(obj + 150, uint8_t(fila)), PressToLeave(kA, kMainScreen)});
      REXLOG_INFO("dbz3 misiones: menu principal B2 fila {} -> equivalente nativo B3", g_cursor_b2);
    }
  }

  struct Tex {
    std::unique_ptr<rex::ui::ImmediateTexture> tex;
    float w = 0, h = 0;
  };
  std::map<int, Tex> tex_iw_;
  uint32_t tex_iw_gen_ = ~0u;
  PantallaDM pantalla_dm_;               // Dragon Mission (P1)
  PantallaDM pantalla_road_;             // Fighter's Road (R1)
  InfoDM info_;
  std::vector<MisionTablaIW> tabla_iw_;
  bool iw_en_video_ = false;
  int64_t iw_mudo_hasta_ = 0;
  uint64_t iw_cambio_ = ~0ull;
  uint32_t iw_gen_ = ~0u;
  bool blocked_ = false, wait_release_ = true;
  uint16_t last1_ = 0, last2_ = 0;              // para la pulsacion de cada mando
  uint16_t p1_press_ = 0, p2_press_ = 0;        // pulsaciones de este cuadro
  uint16_t ent1_ = 0, ent2_ = 0;                // las que ve la nave (nave::Mandos)
  bool p2_ok_ = false, dos_mandos_ = false;     // mando 2 conectado
  bool b2_nativo_ = false, b2_fuera_ = false;
  uint64_t visto_ = ~0ull;
  float cambio_at_ = 0, alpha_ = 0;
};

void CreatePanel() {
  static Panel* panel = nullptr;   // vive lo que el juego
  auto* rt = rex::Runtime::instance();
  if (!panel && rt && rt->imgui_drawer()) panel = new Panel(rt->imgui_drawer());
}

void Abrir() {
  if (!Start()) REXLOG_WARN("dbz3 misiones: no se pudo abrir la pasarela");
}
bool Lista() { return true; }   // US y EU
const char* Por() {
  return T::T("Historias y misiones de Budokai 2 e Infinite World. Algunas necesitan tu copia del juego: elige su ISO en la campaña (botón A) o en el lanzador (pestaña Juego).",
              "Stories and missions from Budokai 2 and Infinite World. Some need your copy of the game: pick its ISO in the campaign (A button) or in the launcher (Game tab).");
}
const bool g_hub = dbz3::hub::RegisterMode("pasarela", &Abrir, &Busy) && dbz3::hub::RegisterGate("pasarela", &Lista, &Por);

// El controlador de combate consulta el resultado de la pausa una vez por cuadro.
// Dejar en B3 todas las entradas, submenus, confirmaciones, sonidos y transiciones.
DBZ3_HOOK(sub_820DF568, dbz3eu_sub_820DF5C8) {
  const bool consulta = ctx.lr == dbz3::GuestAddr(0x821004B8, 0x821005B8);
  orig(ctx, base);
  if (!consulta || ctx.r3.s32 < 0 || !g_pausa_mision_iw.load() || !dbz3::hub::OwnBattle()) return;
  const int salida = ctx.r3.s32;
  if (salida != 0 && salida != 2 && salida != 3) return;
  const auto accion = salida == 2 ? kPausaReintentar : salida == 3 ? kPausaMapa : kPausaContinuar;
  g_iw_accion_pausa = accion;
  // El conector vuelve al mapa por la salida normal al menu en ambos casos.
  // El fin de combate consume la accion antes de evaluar premios y rango.
  if (salida == 3) ctx.r3.u64 = 2;
  REXLOG_INFO("dbz3 iw combate: accion de pausa {} (B3 {})", int(accion), salida);
}

// ---- Nave de Babidi: prueba I encadenada (frente 08). En B2 el rival cae y se levanta y el combate sigue, sin pantalla
// VS; aqui el combate siguiente se pide en el fin del actual. sub_820FE9B0 (b2.c: dentro del fin de combate de B3,
// corre antes que sub_821D3628) es lo unico que corre en el hilo del juego con el combate todavia nuestro
// (hub::OwnBattle, g_phase = 3), que es cuando hub::ChainBattleEx lo acepta. La nave arranca el encadenado en
// CombateNave (nave::Seguir) sin volver a pedirlo.
DBZ3_HOOK(sub_820FE9B0, dbz3eu_sub_820FEAB0) {
  if (dbz3::hub::OwnBattle() && g_modo == kNave && g_nave_prueba == 0 && g_fase == kLuchando && !g_nave_armada) {
    std::lock_guard<std::mutex> lk(g_mu);   // el estado de la nave tambien lo toca el hilo que dibuja
    const uint32_t mgr = REX_LOAD_U32(dbz3::GA(0x823D6CF4));
    const int ganador = mgr ? int32_t(REX_LOAD_U32(mgr + 35136)) : -1;   // mgr+35136 = hueco del ganador (0 = jugador)
    float vida_f = 0;
    if (mgr) {
      const uint32_t u = REX_LOAD_U32(mgr + 2096 + 6080);   // vida del jugador (X0 + 6080), como modos.cpp
      std::memcpy(&vida_f, &u, 4);
    }
    int out[7] = {};
    if (ganador == 0 && mgr && nave::Siguiente(out, int(vida_f))) {
      const int escenario = out[2] < 0 ? -out[2] - 1 : EscenarioPorMapa(out[2]);
      const int vida1 = out[3] > 0 ? -out[3] : 0;   // solo la inicial: la barra no se recupera
      dbz3::hub::CustomCapsulesNext(nave::ListaCapsulas() == 1);
      if (dbz3::hub::ChainBattleEx(out[0], out[1], escenario, true, out[4], vida1, 1000, 0, 0)) {
        nave::Seguido(int(vida_f));
        dbz3::hub::HoldChain(true);   // espera en negro hasta que la nave lo suelta (CombateNave -> Lanzar)
        g_nave_armada = true;
        REXLOG_INFO("dbz3 misiones: nave: prueba I: encadenado id {} contra id {} (escenario {}, vida {}, rival 1000)",
                    out[0], out[1], escenario, vida1);
      }
    }
  }
  orig(ctx, base);
}

// Prueba: formas de cada personaje (tabla de combate 0x82329CF0 + 372 * ID: +208 cuantas, +212 + 20 * f: capsula,
// ID del modelo, indice, tipo) y escenarios (0x82323760 + 92 * i: nombre, +0x10 mapa) en el registro.
void LogDatos() {
  uint8_t* base = rex::Runtime::instance() ? rex::Runtime::instance()->virtual_membase() : nullptr;
  if (!base) return;
  for (int id : {0, 4, 6, 7, 9, 11, 19, 21, 27, 34, 35, 42, 22, 23}) {
    const uint32_t c = dbz3::GA(0x82329CF0u) + 372u * uint32_t(id);
    const uint32_t n = REX_LOAD_U32(c + 208);
    std::string s;
    for (uint32_t f = 0; f < n && f < 8; ++f) {
      const uint32_t p = c + 212 + 20 * f;
      s += " [" + std::to_string(f) + ": capsula " + std::to_string(REX_LOAD_U16(p)) + ", modelo " +
           std::to_string(REX_LOAD_U16(p + 2)) + ":" + std::to_string(REX_LOAD_U16(p + 4)) + ", tipo " +
           std::to_string(REX_LOAD_U8(p + 6)) + "]";
    }
    REXLOG_INFO("dbz3 misiones: prueba: formas del id {} ({}): {}", id, n, s);
  }
  // modelos (char96 0x8234ABB8 + 96 * ID: +4 trajes, +5 modelos por traje, +7 formas, +8 tabla de 12 B: fid)
  for (int id : {35, 84, 78, 79, 11, 64, 4, 90}) {
    const uint32_t c = dbz3::GA(0x8234ABB8u) + 96u * uint32_t(id);
    const uint32_t trajes = REX_LOAD_U8(c + 4), per = REX_LOAD_U8(c + 5), tabla = REX_LOAD_U32(c + 8);
    std::string s;
    for (uint32_t k = 0; tabla && k < trajes * per && k < 24; ++k) s += " " + std::to_string(REX_LOAD_U32(tabla + 12 * k));
    std::string idx;
    for (uint32_t f = 0; f < 8; ++f) idx += " " + std::to_string(REX_LOAD_U8(c + 16 + 8 * f + 2));
    REXLOG_INFO("dbz3 misiones: prueba: modelo {}: {} trajes x {} modelos, formas {} [{}], fids{}", id, trajes, per,
                REX_LOAD_U8(c + 7), idx, s);
  }
  for (uint32_t i = 0; i < 17; ++i) {
    std::string nombre;
    for (uint32_t k = 0; k < 16 && REX_LOAD_U8(dbz3::GA(0x82323760u) + 92 * i + k); ++k) nombre += char(REX_LOAD_U8(dbz3::GA(0x82323760u) + 92 * i + k));
    REXLOG_INFO("dbz3 misiones: prueba: escenario {} '{}' mapa {}", i, nombre, REX_LOAD_U32(dbz3::GA(0x82323760u) + 92 * i + 0x10));
  }
}

// PRUEBA: DBZ3_TEST_MISIONES="<modo>[,auto][,desde=N]" (modo 0 saga B1, 1 tablero, 2 Gotenks gordo, 3 Bu; "menu" =
// solo el menu) abre la pasarela cuando el menu principal lleva 3 s y entra en ese modo. "reset" pone su avance a 0.
const bool g_test = [] {
  const char* t = std::getenv("DBZ3_TEST_MISIONES");
  if (!t) return false;
  g_auto = std::strstr(t, "auto") != nullptr;
  if (std::strncmp(t, "tecnica", 7) == 0) {
    // "tecnica,K1,K2...": combates seguidos de Goku (quieto, 7000 de vida para que dure) contra Super Bu del COM con
    // la absorcion K (traje; 0 = el Bu de siempre) y sus capsulas de serie, IA en Avanzado, 60 s: el registro dice
    // cuando alguien gasta ki de golpe (tecnica) y la vida/ki de los dos cada segundo.
    std::vector<int> ks;
    for (const char* c = std::strchr(t, ','); c; c = std::strchr(c + 1, ',')) ks.push_back(std::atoi(c + 1));
    std::thread([ks] {
      for (int quieto = 0; quieto < 20;) {
        quieto = dbz3::ingame::GameScreen() == kMainScreen ? quieto + 1 : 0;
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
      }
      for (size_t i = 0; i < ks.size(); ++i) {
        Reglas r;
        r.nivel_com = 2;
        r.traje_rival = std::max(0, TrajeBu(ks[i]));
        r.traza = true;
        const int caps[] = {3, 123, 124, 125};   // Absorcion (definitiva), Ill Flash, Ill Ball Attack
        std::copy(std::begin(caps), std::end(caps), r.capsulas_rival);
        static const int rival_t = std::getenv("DBZ3_TEST_TECNICA_RIVAL") ? std::atoi(std::getenv("DBZ3_TEST_TECNICA_RIVAL")) : kGoku;
        static const int bu_t = std::getenv("DBZ3_TEST_TECNICA_BU") ? std::atoi(std::getenv("DBZ3_TEST_TECNICA_BU")) : kSuperBu;
        if (bu_t != kSuperBu) {   // PRUEBA: Bu absorbido del COM con las capsulas que hereda (DBZ3_TEST_TECNICA_CAPS=a,b,c)
          std::fill(std::begin(r.capsulas_rival), std::end(r.capsulas_rival), 0);
          int n_cap = 0;
          for (const char* c = std::getenv("DBZ3_TEST_TECNICA_CAPS"); c && n_cap < 4; c = std::strchr(c, ','), c = c ? c + 1 : nullptr)
            r.capsulas_rival[n_cap++] = std::atoi(c);
        }
        const bool ok = dbz3::hub::RequestBattleEx(rival_t, bu_t, EscenarioPorMapa(kMapaCamara), true, 60, 7000, 0, 0, 0);
        REXLOG_INFO("dbz3 misiones: prueba: tecnica {}: {} (traje {}) {}", i + 1,
                    kAbsorciones[std::clamp(ks[i], 0, kNAbsorciones - 1)].nombre.es, r.traje_rival,
                    ok ? "pedido" : "no aceptado");
        std::atomic<bool> listo{false};
        VigilarCombate(("misiones: tecnica " + std::to_string(i + 1)).c_str(), r, [&listo](const Fin&) { listo = true; });
        while (!listo.load()) std::this_thread::sleep_for(std::chrono::milliseconds(50));
        for (int quieto = 0; quieto < 20;) {   // de vuelta en el menu principal
          quieto = dbz3::ingame::GameScreen() == kMainScreen ? quieto + 1 : 0;
          std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
      }
      REXLOG_INFO("dbz3 misiones: prueba: tecnicas acabadas");
    }).detach();
    return true;
  }
  const int modo = std::strncmp(t, "menu", 4) == 0 ? -1 : std::atoi(t);
  int desde = -1;
  if (const char* d = std::strstr(t, "desde=")) desde = std::atoi(d + 6);
  const bool reset = std::strstr(t, "reset") != nullptr;
  // B1 Contents: "directo" = la saga de Vegeta de siempre; "cap=N" (1..29) entra ya en ese capitulo; "todo" abre todos
  g_b1_directo = std::strstr(t, "directo") != nullptr;
  int cap_prueba = -1;
  if (const char* c = std::strstr(t, "cap=")) cap_prueba = std::atoi(c + 4) - 1;
  const bool abrir_todo = std::strstr(t, "todo") != nullptr;
  std::thread([modo, desde, reset, cap_prueba, abrir_todo, t_copia = std::string(t)] {
    for (int quieto = 0; quieto < 20;) {
      quieto = dbz3::ingame::GameScreen() == kMainScreen ? quieto + 1 : 0;
      std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    if (modo == kSagaB1 && !HistoriaB1Activa()) {
      REXLOG_WARN("dbz3 misiones: prueba B1 requiere dbz3_historia_b1=true");
      return;
    }
    LeerIW();
    // B1 (solo en su prueba): hasta 5 s. IW: hasta que acabe la lectura, tope 10 min.
    for (int i = 0; i < 24000 && ((modo == kSagaB1 && i < 200 && !DatosLeidos()) || g_iw_leyendo.load()); ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    LogDatos();
    if (modo >= 0 && modo < kModos) {
      if (reset) {
        GuardarProgreso(kClaves[modo], 0);
        if (modo == kTablero) {
          for (const char* k : {"tablero_b2_partida", "tablero_b2_fase", "tablero_b2_bolas"}) GuardarProgreso(k, 0);
          GuardarProgreso("tablero_b2_snap_version", 0);   // R21: sin esto un reset reanuda el tablero de la corrida anterior
          // deseos de Shenron ya pedidos (pasarela_b2.cpp SortearDeseos): la prueba empieza como una partida nueva
          auto borrar_deseo = [](int f) {
            GuardarProgresoBatch({{"tablero_b2_dw" + std::to_string(f), 0}, {"nave_b2_" + std::to_string(f), 0}});
          };
          for (int f : {503, 505, 506, 507, 508, 509, 237, 266, 279, 290, 301}) borrar_deseo(f);
          for (int f = 314; f <= 342; ++f) borrar_deseo(f);
          GuardarProgreso("tablero_b2_nave", 0);
        }
        if (modo == kBuu) GuardarProgreso("buu_absorbidos", 1);
        if (modo == kNave) GuardarProgreso("nave_kili", 0);
        if (modo == kNave) GuardarProgreso("tablero_b2_nave", 1);   // la prueba entra como si ya se hubiera pedido el deseo
        if (modo == kIW) {   // la campana de IW vuelve a empezar: Bolas del mapa, monedero y eventos de desbloqueo
          GuardarProgreso("iw_bolas", 0);
          GuardarProgreso("iw_creditos", 0);
          GuardarProgreso("iw_zeni", 0);
          GuardarProgreso("iw_eventos", 0);
          GuardarProgreso("iw_esferas", 0);
          GuardarProgreso("iw_guardado", 0);   // cRam005c1d88: partida nueva = menu START con 1 opcion
          for (int c = 0x7D0; c <= 0x7E1; ++c) GuardarProgreso("iw_rango_mini_" + std::to_string(c), 0);
        }
      }
      // IW: ",mini=CLAVE" (decimal, repetible) = minijuego ya superado (abre lo que pide, p. ej. 2000 -> esfera 0x850)
      if (modo == kIW && t_copia.find("mini=") != std::string::npos)
        for (size_t p = t_copia.find("mini="); p != std::string::npos; p = t_copia.find("mini=", p + 5))
          GuardarProgreso("iw_rango_mini_" + std::to_string(std::atoi(t_copia.c_str() + p + 5)), 1);
      if (desde >= 0) GuardarProgreso(modo == kTablero ? "tablero_b2_fase" : kClaves[modo], desde);
      if (modo == kIW && (reset || desde >= 0)) GuardarProgreso("iw_hecho", std::max(desde, 0));   // superadas hasta N
      // R23: prepara los requisitos de la tienda, nunca sus marcas de posesión ni la dificultad del selector.
      if (modo == kIW && reset && std::getenv("DBZ3_TEST_IWPROG_TIENDA")) {
        GuardarProgresoBatch({{"iw_zeni", 90000}, {"iw_rango_77", 1}, {"iw_rango_87", 1},
                              {"iw_compra_1258", 0}, {"iw_compra_1259", 0}, {"iw_compra_1260", 0}});
      }
      if (modo == kIW && reset && std::getenv("DBZ3_TEST_IWPROG_REG")) {
        GuardarProgresoBatch({{"iw_road_hecho", 96}, {"iw_rango_97", 5}, {"iw_rango_97_d0", 1}, {"iw_rango_97_d2", 0},
                              {"iw_mini_2004", 800}, {"iw_reg_mini_2004_d0_score", 0}, {"iw_reg_mini_2004_d0_rank", 0},
                              {"iw_reg_mini_2004_d2_score", 0}, {"iw_reg_mini_2004_d2_rank", 0}});
      }
    }
    const bool ok = Start();
    std::string motivo;
    if (modo >= 0 && modo < kModos) {
      std::lock_guard<std::mutex> lk(g_mu);
      const bool listo = Listo(modo, &motivo);
      REXLOG_INFO("dbz3 misiones: prueba: modo {} listo {} ({})", kClaves[modo], listo, motivo);
      g_cursor = modo;
      if (modo == kSagaB1 && !g_b1_directo) {
        for (int s = 0; s < kSagasB1; ++s) {
          if (reset) GuardarProgresoBatch({{ClaveCap(s), 1}, {b1prog::ClaveHechos(s), 0}, {b1prog::ClaveUltimo(), 0}});
          if (abrir_todo) GuardarProgreso(ClaveCap(s), kCapsSaga[s]);
        }
      }
      if (ok && listo) Entrar(modo);
      if (ok && listo && modo == kSagaB1 && !g_b1_directo && cap_prueba >= 0) {
        int s = kSagasB1 - 1;
        while (s > 0 && cap_prueba < kCapsBase[s]) --s;
        g_cont_saga = s;
        EntrarCapitulo(cap_prueba);
      }
    } else {   // solo el menu: lo que esta disponible y por que no (WL-20: falta un mod)
      std::lock_guard<std::mutex> lk(g_mu);
      for (int m = 0; m < kModos; ++m) {
        const bool listo = Listo(m, &motivo);
        REXLOG_INFO("dbz3 misiones: prueba: modo {} listo {} ({})", kClaves[m], listo, motivo);
      }
    }
    REXLOG_INFO("dbz3 misiones: prueba: {}", ok ? "abierta" : "no abre");
  }).detach();
  return true;
}();

}  // namespace

bool PausaNativaIW() {
  return g_pausa_mision_iw.load() && dbz3::hub::OwnBattle();
}

// Llamado por pasarela_b2.cpp; requiere enlace externo.
void PruebaShenronManual() {
  if (std::getenv("DBZ3_TEST_B2_SHENRON_MANUAL")) g_auto = false;
}

// Nave, prueba I en 1P (B2: el rival cae y se levanta ~2,5 s despues con la barra llena, en el mismo combate). El
// golpe y la levantada los hace tagteam.cpp (gancho sub_8211A5A8 y Tick, como el KO con compañero vivo); aqui solo
// se dice si toca y se cuenta el vencido. La cadena de sub_820FE9B0 queda para un fin de B3 que no pase por el golpe.
// Sin g_mu: solo atomos (g_nave_revive), se llama en el hilo del juego desde cada golpe.
bool NaveReviveRival() {
  return g_nave_revive.load() && dbz3::hub::OwnBattle() && !nave::DosJugadores();
}
// Sin g_mu: Levantado() solo suma su contador atomico y registra; antes tomaba g_mu y podia esperar al UI.
void NaveRivalLevantado(bool contado) { nave::Levantado(contado); }
bool NaveRivalKO() { return nave::RivalKO(); }
}  // namespace dbz3::pasarela::misiones
