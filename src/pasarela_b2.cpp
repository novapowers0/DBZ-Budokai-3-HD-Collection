// dbz3 - Dragon World de Budokai 2 (port con sus graficos originales; ver docs/14_frentes/PORT_EXACTO.md).
// El tablero de la Pasarela: pasarela_misiones.cpp solo llama a Entrar/Dibujar/Resultado (siempre con su g_mu).
// Todo se lee en marcha de la ISO de B2 del jugador (DATA_CMN.AFS con AfsPs2); nada de B2 va en la version.
//
// Fase k (0..8): tablero #YDW 387+k, mapa cenital 346+5k (piezas de 256x256 en filas de <ancho de textura>/256;
// la fase I son 5x3, la IX 5x5), fichas 342+5k (128x128 en parejas retrato + dorso con la Z; retrato = 2 * indice
// de la pieza; el impar, el dorso con la Z = peana), adornos 345+5k (sprites ya pintados, sus recortes en el #AMA
// 344+5k), interfaz 398 (comun: tramos verdes de vida, cifras, bolas, !!, ?!, radar, nubes de aturdido...), GAME OVER
// 404 #0; en el idioma del juego (DATA_UK/SP/FR/IT/DU.AFS, mismas entradas): 146+k sprites y textos de la fase
// ("Stage N", objetivo, Saibaman que asoma del agujero) y 155 (Goku de cuerpo entero, 64x88, el de la intro). Comprobado 2026-10-16 (P2) con E:/DBZ3HD_trabajo/P2/ (scan*.py, png/): la cabecera del #YDW da el tamano
// de la textura del mapa y cuadra con el numero de piezas de cada 346+5k, y las fichas de 342 son los 13 companeros
// en el orden de las piezas del #YDW + Raditz (indice 13) y Nappa (14).
// Formato #YDW: +0x0C ancho y alto visibles del mapa, +0x14 ancho y alto de su textura, +0x20 8 pares (cuantos, donde):
//   T1 casillas de 52 B: x, y (float, px del mapa), 4 vecinas (u16, 0 = ninguna), +0x10 tipo (2 Dende cura, 3 alfombra de
//      Mr. Popo que lleva a la casilla +0x14, 4 sitio al que lleva), +0x19 condicion del combate en esa casilla (1 empiezan
//      con media vida, 2 con 0 de ki, 3 la vida se va gastando, 4 el ki se va gastando, 5 sin bloqueo), +0x1C 0x0A =
//      casilla de combate (boton con el kanji), +0x18 escenario de B2 del combate (0-12, kEscenarioB2; medido en PCSX2, R7),
//      +0x1F (17, 1, 4, 6, 20, 21, 7, 15, 22 por fase) NO elige escenario (sin uso conocido); la 0 nula. Comprobado con los 9 mapas de la guia
//      de PAndrews (GameFAQs, "Maps and Charts"): mismas casillas, caminos, objetos, Dende, Popo y condiciones.
//   T2 piezas de 40 B: +0 personaje (ID de B2: los 25 primeros = orden de B1), +1 indice de ficha, +2 bando (0 companero
//      elegible, 4 del jugador, bit 2 rival), +6 barras, +0xB barras maximas, +0xC vida, +0x14 casilla (u16).
//   T7 adornos: punteros a {objeto (registro del #AMA 344+5k), tipo (2 fijo, 0 animado, 4 capa de fondo), x, y}.
//   T8 objetos: punteros a {u16 casilla, u8 enterrado, u8 a la vista, u8 tipo, u8 valor, u16 ?, i32 cuantas banderas,
//      banderas (como las de T4)}. ELF 0x27CD40: lo no enterrado sale al suelo si esta "a la vista" o si se cumplen sus
//      banderas (las capsulas de las fases III, VI y VIII); 0x27C090: cada busqueda saca el primer enterrado de la casilla
//      que aun queda y cumple sus banderas (la fase IX apila 5 o 6 por casilla: uno por busqueda).
//      Tipos (comprobados con los mapas de la guia): 0 sitio posible de Bola (ELF 0x27BD80: el juego pone
//      min(fase, 6) - Bolas que tienes + 1 Bolas, como mucho 3, en sitios al azar, cada una con un numero de Bola que aun
//      no tienes; "a la vista" = sobre el suelo, como la de la fase I), 1 daga (+valor % de ataque), 3 armadura (+valor % de defensa), 5 cebolla (mueve
//      2 casillas por turno), 7 capsula al azar, 8 zenie (valor x 100), 9 Radar del Dragon (a la vista), 6 Mr. Popo.
// #AMA (sprites): +8 cuantos, +0xC donde; registros de 0x40: rect x0,y0 (+0) x1,y1 (+0x10) respecto al ancla, +0x38/+0x3C
//   cuadros (0x30 B: +4 textura, +0x20 u0 v0 u1 v1 en px, inclusivos).
// Reglas (FAQ de GameFAQs, E:/DBZ3HD_trabajo/estudio_ports/b2_reglas.md): en tu turno cada personaje mueve 1 casilla
// (la cebolla da +1), buscar gasta el movimiento (una vez por casilla), tocar a un rival = combate 1 contra 1 (el que se
// movio contra el rival), ganar le quita una barra, la vida se conserva entre combates, Saibaman y Dr. Gero no se mueven.
#include "reloj_prueba.h"
#include "diag_lista_dibujo.h"
#include "b2_caja.h"
#include "escenarios.h"
#include "pasarela.h"
#include "tableros_hd.h"
#include "ps2_modelo.h"
#include "ps2_amp.h"
#include "iw_ap_boca.h"   // R23 BOCA-03: BancoAMK / Estado (motor de boca de Dimps)

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/immediate_drawer.h>

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <set>
#include <unordered_map>
#include <memory>
#include <mutex>
#include <limits>
#include <random>
#include <string>
#include <vector>
#include <array>
#include <atomic>
#include <cctype>
#include <functional>
#include <future>
#include <fstream>

#include "generated/dbz3_init.h"
#include "eu_map.h"
#include "ingame/game_style.h"
#include "launcher/i18n.h"
#include "launcher/launcher_state.h"
#include "launcher/settings.h"
#include "mods_opcionales.h"
#include "video_sfd.h"
#include "iw_mips.h"   // B2-TAB-02: interprete del ELF (logica original del tablero)
#include "datos.h"
#include "iw_gs_traductor.h"   // B2-TRAD: dbz3_b2_traducido (el original desde su ELF)
#include "iw_gs.h"             // R16 solB2: comic despues del tablero traducido (z=64)
#include "iw_midi.h"   // PUL-B2: sonido de la escena de Shenron (secuencia SCEI CMN 323 con el banco 321/322)

REXCVAR_DECLARE(bool, dbz3_b2_traducido);   // contraste T5; nunca habilita el pintor del ELF
REXCVAR_DEFINE_BOOL(dbz3_tablero_hd, false, "DBZ3/Mods",
                    "Tableros B2 e IW: fondos, paneles y dialogos panoramicos con las texturas del disco");
REXCVAR_DEFINE_BOOL(dbz3_b2_ayuda_paginada, true, "DBZ3/Mods",
                    "Dragon World: mostrar frases enteras en la ayuda panoramica sin cambiar el tablero clasico");
REXCVAR_DEFINE_BOOL(dbz3_b2_shenron_texto_pal, true, "DBZ3/Dev",
                    "B2: texto tras el campo 1251 de SLES-51839 (50 Hz).");
REXCVAR_DEFINE_BOOL(dbz3_b2_t7_iv_pal, true, "DBZ3/Dev",
                    "Dragon World IV: desplazamiento de la lista A de CMN 359, tipo 2");
REXCVAR_DEFINE_BOOL(dbz3_b2_adornos_pal, true, "DBZ3/Dev",
                    "Dragon World: reloj por adorno T7, listas A/B y profundidad de las piezas.");
REXCVAR_DEFINE_BOOL(dbz3_b2_paso_pal_50, true, "DBZ3/Dev",
                    "Dragon World: contador de 275EB0 a 50 Hz y ventanas del salto CMN 334/4.");
REXCVAR_DEFINE_BOOL(dbz3_b2_fichas_continuas, false, "DBZ3/Dev",
                    "Dragon World: paso entre huecos, volteo, elevacion y reloj local de las fichas.");
REXCVAR_DEFINE_BOOL(dbz3_b2_panel_continuo, true, "DBZ3/Dev",
                    "Dragon World: conservar el reloj de cada actor hasta la siguiente orden de cuerpo.");
REXCVAR_DEFINE_BOOL(dbz3_b2_panel_amo, false, "DBZ3/Dev",
                    "Dragon World: panel experimental con modelos AMO de B2 y mezcla esferica de pistas AMM.");
REXCVAR_DEFINE_BOOL(dbz3_b2_panel_indice, true, "DBZ3/Mods",
                    "Dragon World: indexar los bancos de historia una vez por copia de B2.");
REXCVAR_DEFINE_BOOL(dbz3_b2_texto_x2, false, "DBZ3/Mods",
                    "Dragon World: alisar los bordes de las letras de dialogo a doble resolucion.");
REXCVAR_DEFINE_BOOL(dbz3_b2_dialogo_clic, false, "DBZ3/Mods",
                    "Dragon World: clic izquierdo sobre la escena para pasar una frase.");
REXCVAR_DEFINE_BOOL(dbz3_b2_dialogo_voz, false, "DBZ3/Mods",
                    "Dragon World: avanzar las frases con voz al terminar el ADX; las mudas esperan al jugador.");
REXCVAR_DEFINE_BOOL(dbz3_b2_panel_prefijo, true, "DBZ3/Dev",
                    "B2-P09: buscar el banco del panel sin el marcador X del hueso raiz (experimental).");

// B2IW 27/11: ON de serie (banco ELF PAL 0 dif. + juego PASS, fabrica/B2IW_EQUIPO/cvars_b2.md)
REXCVAR_DEFINE_BOOL(dbz3_b2_paso_4px, true, "DBZ3/Dev",
                    "B2: pos de la ficha a 4 px por cuadro para pasos sin cambio de hueco (experimental).");
REXCVAR_DEFINE_BOOL(dbz3_b2_pasos_estrictos, true, "DBZ3/Dev",
                    "B2: paso de las fichas despues del cuadro 13 (PAL, experimental).");
REXCVAR_DEFINE_BOOL(dbz3_b2_popo_origen_pal, true, "DBZ3/Dev",
                    "B2: al aterrizar con Mr. Popo, usar el destino como origen de la ficha (PAL).");
// F1572 #15: ON de serie (FUN_0027A370 solo escribe los huecos de la ficha que viaja; prueba 20261127-155147_rb_b_f_b2_popo)
REXCVAR_DEFINE_BOOL(dbz3_b2_popo_hueco_pal, true, "DBZ3/Dev",
                    "B2: en un aterrizaje valido de Mr. Popo, reservar solo el hueco de la ficha que viaja (PAL).");
REXCVAR_DEFINE_BOOL(dbz3_b2_requisitos_inventario, true, "DBZ3/Dev",
                    "B2-P16: requisitos de deseos 461-489/253/220 desde el inventario de capsulas.");
REXCVAR_DEFINE_BOOL(dbz3_b2_capas_tablero_pal, true, "DBZ3/Dev",
                    "B2: capas PAL de las casillas del tablero y de las Bolas en el suelo.");
REXCVAR_DEFINE_BOOL(dbz3_b2_fx_nativo, true, "DBZ3/Dev",
                    "B2-FX-02: selector de aliados del tablero con los recursos del original (velo y fundidos del CMN 399, "
                    "flechas 29-34 y tiras de ayuda 0/27/39 de DATA 1145) y alfa de la lista B en las subidas de "
                    "ataque/defensa (CMN 397 #116-123, #77); experimental.");
// B2IW 27/11: ON de serie (banco ELF PAL 0 dif. + juego PASS, fabrica/B2IW_EQUIPO/cvars_b2.md)
REXCVAR_DEFINE_BOOL(dbz3_b2_color_ama_pal, true, "DBZ3/Dev",
                    "B2: interpolacion y reloj PAL del color flotante de #AMA lista B (experimental).");
REXCVAR_DEFINE_BOOL(dbz3_b2_tarjeta_cond_pal, true, "DBZ3/Dev",
                    "B2: usa la trayectoria original CMN 410 para el texto de condicion de Battle!.");
REXCVAR_DEFINE_BOOL(dbz3_b2_presentacion_pal, false, "DBZ3/Dev",
                    "B2: activa juntas las capas PAL, el avance de 4 px y los fundidos #AMA del tablero nativo (experimental).");
REXCVAR_DEFINE_BOOL(dbz3_b2_pm22_mecanica_pal, true, "DBZ3/Dev",
                    "G1: reloj PAL del radar y un solo alfa B en los objetos del tablero B2.");
// B2IW 27/11: ON de serie (banco ELF PAL 0 dif. + juego PASS, fabrica/B2IW_EQUIPO/cvars_b2.md)
REXCVAR_DEFINE_BOOL(dbz3_b2_radar_indicadores_pal, true, "DBZ3/Dev",
                    "B2: flechas y puntos del Radar solo para la ficha activa del jugador (PAL).");
REXCVAR_DEFINE_BOOL(dbz3_b2_pm23_slot_inicial_pal, true, "DBZ3/Dev",
                    "PM-23: conserva el hueco de carga PAL hasta que el guion o el movimiento lo recalculen.");
REXCVAR_DEFINE_BOOL(dbz3_b2_saibaman_reinicio, true, "DBZ3/Dev",
                    "T10: empieza la animacion de reposo del Saibaman en cero al acabar el brote.");
REXCVAR_DEFINE_BOOL(dbz3_b2_majin_hd, false, "DBZ3/Mods",
                    "Dragon World: usar los trajes extra con la marca de Majin Vegeta HD en las fichas Majin de V y VI.");
REXCVAR_DEFINE_BOOL(dbz3_b2_saibaman_b3_recolor, true, "DBZ3/Dev",
                    "B2: los Saibaman de colores del tablero son el Saibaman nativo de B3 con recolor (trajes extra).");
REXCVAR_DEFINE_BOOL(dbz3_b2_saibaman_ama, true, "DBZ3/Dev",
                    "R22: recorte y fundido originales del Saibaman del tablero.");
REXCVAR_DEFINE_BOOL(dbz3_b2_aliados_pal, true,  // 12/11 encendido de serie (HOJA_DECISIONES_0800 A)
    "DBZ3/Dev",
                    "B2-P07b: con dbz3_b2_fx_nativo, las anims del selector de aliados (CMN 399) avanzan en pasos PAL "
                    "(1,2 por campo de 50 Hz) y pasan a su bucle como FUN_002452a0/FUN_002459c0/FUN_002a0a60 "
                    "(contador 13->14, cifra 16->17, etiquetas 45->47/51->46/50->47, velo 0->1); experimental.");
REXCVAR_DEFINE_BOOL(dbz3_b2_tablero_2d_original, true,  // 12/11 encendido de serie (HOJA_DECISIONES_0800 A)
    "DBZ3/Dev",
                    "B2-P07b parte 2: al empezar la fase el marcador (rombo del turno, cifras, barra y radar del CMN 402) no "
                    "sale hasta que acaban los guiones del turno 1 (eleccion de aliados incluida), como FUN_00237f70 estado 2 "
                    "(FUN_0026fde0/FUN_0026fff0); experimental.");
REXCVAR_DEFINE_BOOL(dbz3_b2_tablero_logica_original, true,  // 12/11 de serie: 20/20 barras a 0,013 px y 3/3 cifras (B2_TABLERO_100.md)
    "DBZ3/Dev",
                    "B2-TAB-02: la logica del tablero de B2 la EJECUTA el ELF del original con el interprete (iw_mips): barras de "
                    "vida (FUN_00274210) y marcador/cifra de cada pieza (FUN_00274880, FUN_00278f90, FUN_00278ee0); el port solo "
                    "pone la entrada y el dibujo. Con un ELF que no sea el europeo sigue el dibujo del port.");
REXCVAR_DEFINE_BOOL(dbz3_b2_vineta_texto_pal, true, "DBZ3/Dev",
                    "#4: frase de las vinetas M como el original (ancla 0x45, fundido 0x47 y banderas 0x46 del guion; "
                    "M207 juzgada igual a PCSX2 29/11)");
REXCVAR_DEFINE_BOOL(dbz3_b2_tarjeta_camara_pal, true, "DBZ3/Dev",   // B2-20 ON 04/12: punos, encuadre y ayuda = PCSX2 10785 (OPUSB2T)
                    "G1572 #20: camara del luchador de la tarjeta Battle! desde la tabla del ELF 0x37ABD0 (FUN_002AE570: fov 5 grados, "
                    "centro (320+x1, 224+y), distancia camZ*512/448, giro de la tarea 1).");
REXCVAR_DEFINE_BOOL(dbz3_b2_anim_datos, false, "DBZ3/Dev",
                    "B2: leer res/datos/b2_animaciones.toml para cuadros de camara e iris (solo instrumentacion; OFF por defecto).");
REXCVAR_DEFINE_BOOL(dbz3_b2_vineta_next_nativo, true, "DBZ3/Dev",
                    "B2: tira localizada y franja original para el avance del dialogo M.");
REXCVAR_DEFINE_BOOL(dbz3_b2_vineta_retrato_t, true, "DBZ3/Dev",
                    "B2: retratos T desde b2_vinetas.toml, solo con datos medidos.");
REXCVAR_DEFINE_BOOL(dbz3_b2_vineta_selector_t_pal, true, "DBZ3/Dev",   // 12/12 ON: T084 y T098, 3 PASS seguidos
                    "B2: retrato T_CHARA y voz por imagen de texto en las charlas de contacto T (al cargar el guion).");
REXCVAR_DEFINE_INT32(dbz3_b2_vineta_demora_cuadros, 0, "DBZ3/Dev",
                     "B2: cuadros adicionales antes de la vineta (0 = sin cambio; demora original no confirmada).");
// Audio separado de los efectos visuales; sigue pendiente el cotejo audible con el original.
REXCVAR_DEFINE_BOOL(dbz3_b2_audio_fiel, true, "DBZ3/Dev",
                    "B2: efectos del perdedor, menus, selector y tablero, sin cambiar colores ni alpha.");
REXCVAR_DEFINE_BOOL(dbz3_b2_audio_fundido, true, "DBZ3/Dev",
                    "B2 PAL (Windows): funde la musica en curso sin reiniciarla. Al combatir corta de inmediato.");
REXCVAR_DEFINE_BOOL(dbz3_b2_audio_cierre11, true, "DBZ3/Dev",
                    "B2: el ADX del cierre 11 respeta el volumen de musica y se corta al dejar el resumen.");
REXCVAR_DEFINE_BOOL(dbz3_b2_resumen_bolas, true, "DBZ3/Dev",
                    "B2: mostrar Bolas y ranking antes de la capsula en el final con menos de siete.");
REXCVAR_DEFINE_BOOL(dbz3_b2_gameover_original, true, "DBZ3/Dev",
                    "B2: GAME OVER del original (escena 10 dato 0: letras y medallones de #AMA 403/404, fundido y panel del "
                    "ranking, FUN_0029F4E0/0x29DB20/0x29D950/0x29D760/0x29DC10). Apagado: rotulo del port.");
REXCVAR_DEFINE_BOOL(dbz3_b2_avisos, false, "DBZ3/Mods",
                    "B2: tiras de texto del port sobre el tablero (\"Dende te cura\", \"X pierde una barra\"...). El original no las tiene.");
REXCVAR_DEFINE_BOOL(dbz3_b2_dende_espera, true, "DBZ3/Dev",
                    "B2 PAL: Dende espera el final del efecto CMN 397 6-9 antes de dar la barra.");
REXCVAR_DEFINE_BOOL(dbz3_b2_dende_audio_original, true, "DBZ3/Dev",
                    "B2 PAL: usa el banco nativo del canal 3 y el reloj original para el efecto de Dende.");
REXCVAR_DEFINE_BOOL(dbz3_b2_dende_vida_pal, true, "DBZ3/Dev",
                    "B2 PAL: Dende gana una barra, conserva la vida de combate y recalcula su banda.");

namespace dbz3::rpg {
void Premio(int zeni);   // Zenie al monedero del HUB (modos.h)
}
namespace dbz3::pasarela::nave {
int CapsulaDeB2(int id_b2);   // pasarela_nave.cpp
bool PersonajeAbierto(int id_b2);   // pasarela_nave.cpp: luchador de tu partida (FUN_00245e70 sobre 0x699050)
// Orden 70 (studies 8, E): la misma ventana "Get skill!" que la nave (FUN_002a44c0 + FUN_002a4410)
int CapsulaAlAzar(int grupo, int personaje_b2);   // FUN_002835F0: 0 = ninguna
bool CapsulaNueva(int id_b2);
float AltoModeloB2(int id_b2);   // pasarela_nave.cpp
int BancoTarjetaB2(int id_b2);   // pasarela_nave.cpp (G1572 #20)
void GanarCapsula(int id_b2);
bool DibujarFiguraB2(ImDrawList* dl, int id_b2, ImVec2 pie, float alto_px, float giro, float t, int traje = 0, int pbank = 0, int panim = 0, const float* cb = nullptr);   // A2c: el luchador de B2 con su pose (FigDe)
bool DibujarFiguraB2En(dbz3::ps2::Escena* comp, ImDrawList* dl, int id_b2, ImVec2 pie, float alto_px, float giro, float t,
                      int traje, int pbank, int panim, const float* cb);
bool ModeloPendientePanelB2(int b3, int traje, int forma, const std::array<int, 2>& manos);
bool ActorPanelB2(ImDrawList*, const dbz3::ps2::Camara&, int pj, int traje, int cuerpo,
                  int b3, int traje_hd, int forma_hd, int izq, int der, int banco, int clip,
                  float tiempo, const float* ajuste, const std::array<float, 4>& luz,
                  const std::map<int, std::vector<uint8_t>>& bancos);
void PonerManosFiguraB2(int manos);   // B2-20 (pasarela_nave_rueda.inl): variante de mano de la figura B3 que se pinta
void PonerFormaFiguraB2(int forma);   // OPUS-B2T4 B2-27: forma de B3 de la figura que se pinta (-1 = la de serie)
void BocaB2(int id_b2, int pose);   // R23 BOCA-03 (pasarela_nave_rueda.inl): pose LIPS de la vineta
void DesbloquearEvento(int ev);   // pasarela_nave.cpp: sucesos de desbloqueo de b2.c (0x1CD..0x1E9 luchador, 0x1FE..0x206 escenario)
bool VentanaPremio(ImDrawList* dl, const dbz3::ingame::style::Area& a, int id_b2, float cuadros, uint16_t pressed, bool auto_on);
const std::vector<uint8_t>& ElfB2();   // S1-F01.2: el SLES/SLUS de la ISO del jugador (leido una vez)
bool PonerShenronB3(dbz3::ps2::Escena* esc, const dbz3::ps2::Camara& cam, const dbz3::ps2::Modelo& b2, const std::vector<uint8_t>& amo,
                    const dbz3::ps2::Anim& an, float t, dbz3::ps2::V3 pos);   // POST/B2-P13-HD: Shenron de B3 HD con la anim de B2
}
namespace dbz3::fusion { int IdBuAbsorbido(int c); }   // fusion.cpp: Bu absorbido del mod nova_bu_* (-1 sin el)
namespace dbz3::pasarela::misiones { void PruebaShenronManual(); }

namespace dbz3::pasarela::b2 {
// B2-03: partida desechable de fase IV. El guion NO usa reset ni desde=
// (misiones los persiste antes de entrar aqui). Solo se aislan las llamadas
// locales de esta unidad, incluida la incorporacion de aliados al ranking.
static bool PruebaSeleccionIV() {
  static const bool activa = [] {
    const char* prueba = std::getenv("DBZ3_TEST_B2_SELECCION_IV");
    const char* modo = std::getenv("DBZ3_TEST_MISIONES");
    return prueba && !std::strcmp(prueba, "1") && modo && !std::strcmp(modo, "1,auto") &&
           std::getenv("DBZ3_TEST_B2_SIN_MOVIMIENTO") && std::getenv("DBZ3_TEST_B2_HUD_FICHA");
  }();
  return activa;
}
static int LeerProgreso(const std::string& clave, int defecto) {
  if (!PruebaSeleccionIV()) return dbz3::pasarela::LeerProgreso(clave, defecto);
  return clave == "tablero_b2_fase" ? 3 : defecto;
}
static void GuardarProgreso(const std::string& clave, int valor) {
  if (!PruebaSeleccionIV()) dbz3::pasarela::GuardarProgreso(clave, valor);
}
static void GuardarProgresoBatch(const std::vector<std::pair<std::string, int>>& pares) {
  if (!PruebaSeleccionIV()) dbz3::pasarela::GuardarProgresoBatch(pares);
}

// ---- Azar del tablero: el LFSR de 32 bits del original (b2.c:29165-29176 FUN_0012E4E0) ----
// Un solo estado compartido por todos los consumidores, como el global uGpffff8018 (ELF 0x3A3D08) del original; semilla
// inicial 0x87654321 (B2_GUIA_INTEGRACION.md:123, B2_REGLAS_COMUNES_2201.md:919-925). Orden de consumo del tablero:
// Bolas (FUN_0027BD80, b2.c:224906 y :224942), IA tipos 7 y 3 (b2.c:220212 y :220271), capsula de la orden 70
// (FUN_002835F0, b2.c:229372) y frases de los paneles M/P/T (b2.c:210133 y :210156). El LCG/PCG FUN_00124EA8
// (b2.c:23426-23436) es OTRO generador y no se toca.
uint32_t g_b2_rng = 0x87654321u;   // uGpffff8018
// FUN_0012E4D0 (b2.c:29152-29162): cambia la semilla y devuelve la anterior.
uint32_t B2RngSemilla(uint32_t s) {
  const uint32_t viejo = g_b2_rng;
  g_b2_rng = s;
  return viejo;
}
// FUN_0012E4E0 (b2.c:29167-29175): avanza `bits` pasos y devuelve state - 1 (32 bits, con desbordamiento).
uint32_t B2Rng(uint32_t bits) {
  static const bool traza = std::getenv("DBZ3_TEST_B2_ORDENES") != nullptr;
  for (uint32_t i = 0; i < bits; ++i)
    g_b2_rng = (g_b2_rng << 1) | ((g_b2_rng >> 31) ^ ((g_b2_rng >> 4) & 1u));
  const uint32_t v = g_b2_rng - 1u;
  if (traza) REXLOG_INFO("dbz3 tablero b2: rng bits={} valor={} estado=0x{:08X}", bits, v, g_b2_rng);
  return v;
}
// Autocomprobacion de la secuencia: primeros 8 valores de FUN_0012E4E0(0x20) desde 0x87654321, calculados con el bucle
// literal del original. Corre una vez sobre una copia local (no consume el estado del juego) al cargar la fase.
bool B2RngAutocomprobacion() {
  static const bool ok = [] {
    static const uint32_t kEsperado[8] = {0x8B3CA610u, 0x03258A42u, 0x1BFA5886u, 0x22ED310Eu,
                                          0x582C5392u, 0xC61CB621u, 0xD098758Du, 0xA5B5DB53u};
    uint32_t s = 0x87654321u;
    for (int i = 0; i < 8; ++i) {
      for (int k = 0; k < 0x20; ++k) s = (s << 1) | ((s >> 31) ^ ((s >> 4) & 1u));
      if (s - 1u != kEsperado[i]) {
        REXLOG_WARN("dbz3 tablero b2: LFSR autocomprobacion FALLA en el valor {}: 0x{:08X} != 0x{:08X}", i, s - 1u,
                    kEsperado[i]);
        return false;
      }
    }
    if (std::getenv("DBZ3_TEST_B2_ORDENES"))
      REXLOG_INFO("dbz3 tablero b2: LFSR autocomprobacion ok (semilla 0x87654321, 8 valores de 0x20 bits)");
    return true;
  }();
  return ok;
}

namespace {

namespace T = dbz3::i18n;
namespace S = dbz3::ingame::style;

// ---- ARQ paso 1: espejo OBSERVADOR de la maquina del original (no mueve ninguna variable de juego) ----
// Estados del ELF: FUN_00237f70 (b2.c:190234), FUN_00235fd0 (b2.c:189174), FUN_00235e70 (b2.c:189120),
// FUN_00235c30 (b2.c:189049), FUN_00236420 (b2.c:189320), FUN_00235410/002360b0 (b2.c:188779/189214), FUN_00238250 (b2.c:190343).
enum class EstadoTurno : uint8_t {
  Orquestador_RomboEntra = 0, Orquestador_EsperaRombo, Orquestador_Recarga, Orquestador_EsperaSalida,
  Rival_Arranque, Rival_Camara25, Rival_Camara50, Rival_DecidePaso,
  Contacto_Cuenta20, Contacto_PreparaBatalla, Contacto_Tarjeta,
  Resultado_CodigoT5, Resultado_Reaccion, Resultado_Fuera, Resultado_SegundoContacto,
  Cesion_Guion, FinAccion, Cierre_Fase,
};
struct MaquinaTablero {
  EstadoTurno estado = EstadoTurno::Orquestador_RomboEntra;   // +0x30
  int subestado = 0;                                          // +0x38
  EstadoTurno retorno = EstadoTurno::Orquestador_RomboEntra;  // +0x48
  bool cedido = false;
  int contador_cuadros = 0;
};
MaquinaTablero g_maq;

// Solo REGISTRA (DBZ3_TEST_B2_MAQ). El log no cambia sin esa variable.
void MaquinaObservar(const char* hito) {
  static const bool traza = std::getenv("DBZ3_TEST_B2_MAQ") != nullptr;
  if (!traza) return;
  REXLOG_INFO("dbz3 tablero b2: maq hito={} estado={} sub={} retorno={} cedido={} cuadros={}", hito,
              int(g_maq.estado), g_maq.subestado, int(g_maq.retorno), g_maq.cedido ? 1 : 0, g_maq.contador_cuadros);
}

// El pase tardio tambien lee la escena: comparte el candado con las tres
// entradas que modifican el tablero, incluido el resultado del hilo de combate.
std::mutex g_escena_mu;

// R20 dsFLUIDEZ_1 (RENDIMIENTO §3.4 R10): las caches de #SPX y de texturas de B2 se atan a la copia del juego que
// las produjo. Si el jugador cambia de ISO (o de carpeta) entre dos visitas al tablero se vacian, para no servir
// datos de la copia anterior; las de texturas lo hacen desde su propio codigo de dibujo y diferidas.
uint64_t g_cache_iso_gen = 1;
void LimpiarCachesIso(const std::string& nueva);   // definida abajo, junto a g_voz_spx
void ComprobarFuenteB2();     // mira BuscarJuego y limpia si la copia es otra (una vez por entrada al tablero)

constexpr uint16_t kUp = 0x0001, kDown = 0x0002, kLeft = 0x0004, kRight = 0x0008, kStart = 0x0010, kBack = 0x0020,
                   kLB = 0x0100, kRB = 0x0200, kRT = 0x0400, kA = 0x1000, kB = 0x2000, kX = 0x4000, kY = 0x8000;
constexpr int kFases = 9;
int MusicaFaseB2(int fase);
constexpr int kGoku = 0, kSaibaman = 22, kGero = 25;   // IDs de B2

struct Texto {
  const char *es, *en;
  const char* operator()() const { return T::T(es, en); }
};
// Escenario de B3 (entrada de data_cmn de su mapa) para los combates de cada fase.
const int kMapaB3[kFases] = {64, 62, 60, 50, 64, 68, 58, 68, 54};

// Tabla de personajes de B2 (DS23): 53 registros de 712 B (0x2C8) en el ELF, VA 0x389540 -> fichero 0x289540; el
// nombre va en +0x80 del registro (ROMaji: GOKOU, KULILIN, FREEZA...). Los 25 primeros son el orden de B1; del 25 en
// adelante estan los de B2 (Dr. Gero, Goten, Bu, fusiones...). La tabla completa se lee de ahi, no se adivina.
constexpr int kB2Personajes = 53;
constexpr int kB2aB3[kB2Personajes] = {
    // 0-24: mismo orden que B1 (kB1aB3); se escribe entero para que la tabla sea la unica fuente.
    0, 2, 3, 7, 10, 8, 11, 12, 13, 18, 19, 20, 21, 38, 19, 27, 28, 29, 30, 32, 33, 14, 42, 43, 5,
    // 25 Dr.GERO -> 32; 26 GOTEN -> 6; 27 TRUNKS S -> 9; 28 GOHAN L -> 4; 29 BUU L -> 34; 30 BUU M -> 35;
    // 31 BUU S -> 36; 32 DABURA -> 37; 33 VIEDL -> 15; 34 M VEGETA -> 7 (Vegeta); 35 KAIO-SHIN -> 16;
    // 36 GOTENKS -> 64 (forma 3); 37 YAMHAN -> 12 (no existe en B3: Tien); 38 VEGITO (GOKOU) -> 72 (forma 2);
    // 39 GOTAN (GOKOU) -> 0 (no existe en B3: Goku); 40 KIBITO-SHIN -> 16 (forma 1); 41 VEGITO (VEGETA) -> 72;
    // 42 GOTAN (SATAN) -> 0; 43 KIBITO -> 16; 44 BABIDI -> 16; 45 GOTENKS L -> 64; 46 YAMHAN S -> 12;
    // 47-52 formas de Bu -> 35 (el traje del absorbido lo pone TrajeAbsorcionB2, ver Combate()).
    32, 6, 9, 4, 34, 35, 36, 37, 15, 7, 16, 64, 12, 72, 0, 16, 72, 0, 16, 16, 64, 12, 35, 35, 35, 35, 35, 35};
int B2aB3(int c) {
  if (c < 0 || c >= kB2Personajes) return -1;
  char k[64];
  std::snprintf(k, sizeof k, "personajes.b2_%d.b3", c);
  return int(dbz3::datos::Num("b2_combates", k, kB2aB3[c]));
}

// Nombre del registro de B2 (misma tabla). Solo se usa para los personajes que NO existen en B3 (Zarbon, Dodoria,
// Yamhan, Gotan, Babidi, Kibito, Gotenks gordo y las absorciones de Bu): los demas conservan el nombre de B3.
const std::string& NombreB2(int c) {
  static std::array<std::string, kB2Personajes> n;
  static bool leido = false;
  if (!leido) {
    leido = true;
    const auto& e = dbz3::pasarela::nave::ElfB2();
    for (int i = 0; i < kB2Personajes; ++i) {
      const size_t o = 0x2895C0 + size_t(i) * 0x2C8;   // 0x389540 - 0x100000 + 0x80
      if (o + 32 <= e.size()) {
        const char* p = reinterpret_cast<const char*>(&e[o]);
        n[size_t(i)].assign(p, strnlen(p, 32));
      }
    }
  }
  static const std::string vacio;
  return c >= 0 && c < kB2Personajes ? n[size_t(c)] : vacio;
}
bool SoloB2(int c) {   // el personaje no tiene equivalente en B3 (tabla de 44 + fusiones 64/70/72)
  switch (c) {
    case 13: case 14: case 37: case 39: case 42: case 43: case 44: case 45: case 46:
    case 47: case 48: case 49: case 50: case 51: case 52: return true;
  }
  return false;
}

// Forma inicial de B3 para una pieza del tablero. El T2 de B2 trae forma=0 en las 9 fases; sin una orden 52,
// Cell sale siempre perfecto (B3 2) y Freezer siempre en su forma final (B3 3), como en el tablero original.
// Si la orden 52 trae una forma explicita, se traduce con la tabla de B1/B3 (Freezer 2 = al 100 %, B3 4).
int FormaTableroB3Impl(int id_b3, int forma_b2) {
  if (id_b3 == 33) {   // Cell
    if (forma_b2 >= 0) return forma_b2 >= 2 ? 2 : forma_b2 == 1 ? 1 : 0;
    return 2;          // perfecto
  }
  if (id_b3 == 27) {   // Freezer
    if (forma_b2 >= 0) return forma_b2 == 2 ? 4 : forma_b2 >= 1 ? 3 : 0;
    return 3;          // forma final
  }
  if (id_b3 == 16 && forma_b2 == 1000) return 1;   // Kibitoshin (c40 de B2)
  if (id_b3 == 64) return 3;   // Gotenks (B3 64)
  if (id_b3 == 72) return 2;   // Vegito (B3 72)
  // Super Bu: las absorciones de B2 (tabla de personajes del ELF 0x2895C0) son c47 BUU (GOTENKS), c48 BUU (GOHAN L), c50
  // BUU (CELL) y c51 BUU (FREEZA). En B3 (tabla de transformaciones, docs/07_ports/GOHAN_FUTURO_EXPLORACION_2026-10-06/
  // 04_transformaciones/evid_tabla_b3.md) el 35 tiene forma 1 = modelo 84 Piccolo, 2 = 78 Gotenks y 3 = 79 Gohan; Cell y
  // Freezer no existen. Medido 2026-10-25: pedir el combate nativo con el 35 en forma 2 (Bu Gotenks) CRASHEA el juego al
  // cargar (0xC0000005, corrida 20261025-040549_ds21_fase8_bu47), igual que la forma 3 en pasarela_iw.cpp.
  // DS23: la via que funciona es la de los trajes (DS21 bloque 6): el 35 entra en forma 0 con el traje del absorbido
  // (TrajeAbsorcionB2). La forma inicial sigue siendo 0; no se depende del guard para elegir el modelo.
  if (id_b3 == 35) return 0;
  return forma_b2 > 0 ? FormaB3(id_b3, forma_b2) : 0;
}

// DS23, absorciones de Bu (c47/48/50/51 -> id 35 + traje del absorbido). Los mods de traje estan en
// mod center hd/campanas/trajes_bu/: Gotenks (modelo 107) y Gohan (104) existen; B3 no tiene Bu con Cell ni con
// Freezer, asi que esos dos devuelven -1 (se queda el traje 0, Bu de siempre) hasta que haya mod.
int TrajeAbsorcionB2(int c) {
  if (dbz3::fusion::IdBuAbsorbido(c) >= 0) return -1;   // con el mod nova_bu_*, su personaje (ver Combate)
  const char* carpeta = c == 47 ? "bu_absorbido_gotenks"
                        : c == 48 ? "bu_absorbido_gohan"
                        : c == 49 ? "bu_absorbido_vegeta"
                        : c == 50 ? "bu_absorbido_cell"
                        : c == 51 ? "bu_absorbido_freeza"
                        : c == 52 ? "bu_absorbido_tenyam"
                                  : nullptr;
  if (!carpeta) return -1;
  return dbz3::pasarela::TrajeExtra(35, carpeta);
}
// Traje 2 (tabla PAL, +0x84 Freezer 144 y +0x7C Cell 126). 2791A0 copia T2+7 a ficha+1E.
// VI tambien tiene dos fichas normales. Sin la receta HD respetar el mod anterior o el traje nativo.
int TrajeMajinB2(int fase, int c, int modo) {
  if (modo != 2 || (c != 15 && c != 20)) return -1;
  if ((fase == 5 || fase == 6) && REXCVAR_GET(dbz3_b2_majin_hd)) {
    const int hd = dbz3::pasarela::TrajeExtra(c == 15 ? 27 : 33, c == 15 ? "b2_freezer_majin_hd" : "b2_cell_majin_hd");
    if (hd > 0) {
      REXLOG_INFO("dbz3 B2 Majin HD: fase {} ficha {} traje {}", fase, c, hd);
      return 1000 + hd;
    }
  }
  const int t = dbz3::pasarela::TrajeExtra(c == 15 ? 27 : 33, c == 15 ? "nova_freezer_majin" : "nova_cell_majin");
  return t < 0 ? -1 : 1000 + t;
}
// dsSAIBAMAN (R20): modo de sprites del Saibaman de B2 (T2 +7) -> traje de B3 del rival.
// Modo 0 = Saibaman nativo. Los modos 1-4 son las otras filas de sprites del original (fase IV/IX); el
// usuario decidio que sean recolores del nativo, hechos como trajes extra generados en marcha desde los
// datos del jugador (launcher: `saibaman_rojo/azul/morado/dorado`, tono sobre el modelo 371; ver
// mod_pipeline.cpp EnsureSaibamanCostumes). -1 = esa variante no esta montada: se queda el nativo.
int TrajeSaibamanB2(int modo) {
  static const char* const kCarpeta[5] = {nullptr, "saibaman_rojo", "saibaman_azul",
                                          "saibaman_morado", "saibaman_dorado"};
  if (modo <= 0 || !REXCVAR_GET(dbz3_b2_saibaman_b3_recolor)) return 0;
  if (modo >= 5) return -1;
  // OJO: el ID del roster de B3 es 42 (kSaibaman es el ID de B2, 22).
  return dbz3::pasarela::TrajeExtra(42, kCarpeta[modo]);
}

// EU 0x273290 FUN_00273290 (las 4 vecinas de una casilla: +8..+0xE del registro de 0x34 B)
// EU 0x273A90 FUN_00273a90 (x, y del centro de la casilla: +0 y +4 del mismo registro)
struct Casilla {
  float x = 0, y = 0;
  int vec[4] = {};
  int tipo = 0, destino = 0, condicion = 0;   // ver T1 arriba
  int escenario = 0;                          // +0x18: escenario de B2 del combate (0-12)
  int musica = -1;                            // +0x1F: pista del combate de la casilla (M4): 17, 1, 4, 6, 20, 21,
                                              // 7, 15, 22 por fase I-IX; indice de la lista de PistaCombateB2
  bool lucha = false;
};
// EU 0x1B2790 FUN_001b2790
// Escenario de B2 (T1+0x18 -> 0x699391 -> FUN_001b2790) -> grupo de DATA_CMN que carga (tabla del ELF 0x372AB0 + 0x9C * i:
// +0 #MDD 8g+7, +4 #MAD, +8 #MAS; 9-12 = 0, 1, 4, 5 en su variante 1) -> carpeta del alta que monta mod center hd/campos_iw.py
// (B12) desde la ISO del jugador. Sin carpeta, el escenario de B3 de la fase (kMapaB3).
// DS127: el grupo 5 (el de la fase VII) NO se instala y se usa la entrada nativa 58 (kMapaB3[6]). Medido sobre la ISO y el
// data_cmn del jugador: el bin nativo 58 contiene las MISMAS 16 texturas que el #AMT del grupo 5 (permutacion exacta por
// media RGBA/alfa: 0->1, 1->2, 2->3, 3->4, 4->5, 5->6, 6->7, 7->8, 8->9, 9->10, 10->11, 11->12, 12->0, 13->13, 14->14,
// 15->15) y su region #AWO mide 413016 B frente a 413760 B del convertido: es la misma arena (Camara del Tiempo). El alta
// convertida del grupo 5 se probo y pinta el suelo/mar de nubes NEGRO (86 % de la mitad inferior frente a 0 % del nativo;
// X1esc §2-4): sus capas 9/10/14 son blancas con alfa 1-4 y el original las mezcla de forma aditiva, que B3 no reproduce con
// el material convertido. Instalarla empeoraria la fidelidad, asi que se mantiene el nativo 58, que ya es esa misma arena.
const char* const kEscenarioB2[13] = {"Llanura B2", "Calle de la ciudad B2", nullptr /* g5: nativo B3 58, misma arena */, "Torneo B2" /* g1, entrada 5001 de B12 */,
                                      "Base Red Ribbon B2", "Montanas nevadas", "Templo de Kami", "Islas B2", "Namek B2",
                                      "Llanura B2", "Calle de la ciudad B2", "Base Red Ribbon B2", "Montanas nevadas"};
struct Objeto {
  int casilla = 0, tipo = 0, valor = 0;
  bool visible = false, enterrado = false, hecho = false;
  bool colocado = false;   // 0x69BC20 == 1, no confundir con el byte «a la vista» de T8
  std::vector<int> banderas;   // las que pide (T8 +8); vacia = ninguna
};
// DS45: aqui habia una lista de marcas EU 0x... (0x277890/77A90/77AF0/77670 estados de dibujo, 0x278D40/78E20/78D60/784B0
// accesos de casilla y hueco, 0x279030/27A0D0/279FD0/276CF0 personaje y vidas, 0x2769E0/2768F0 copia y guardado de T2) que
// no estaba sobre el codigo que hace cada cosa. Las que el port SI modela quedan marcadas en su sitio (Cargar, Empezar,
// EmpezarPaso, RecalcularSlots, Orden 53/54, Coger); los estados de dibujo 0xB/0xF/0xC no se portaron y no llevan marca.
// Escenas de B2 y quien las sustituye en el port ( EU 0x232E10 FUN_00232E10(escena, dato) fija la siguiente; el administrador de escenas EU 0x231210 / EU 0x231800 / EU 0x231C90 (esperan a la carga y pasan a la tarea de la escena) y EU 0x232030 FUN_00232030 (la
// arranca: 3 combate 0x27EC80, 5 menu 0x2A5FB0, 6 Mundo Dragon 0x238870, 0xE Dueling 0x247E20, 0x11 Training 0x261540, 0x14 Torneo
// 0x242A30, 0x18 nave 0x265F20, 0x1B Edit Skills 0x287240, 0x1C Options 0x25E420). Indices del menu principal -> escena (b2.c:194000):
// 0 Dragon World = 5 (partida nueva) o 6, 1 = 0xE, 2 = 0x14, 3 = 0x11, 4 = 0x1B, 5 = 0x1C, 6 = 0x18 (nave, si esta abierta).
// El port no tiene administrador de escenas: el hub entra al tablero (b2::Entrar -> Dibujar) y a la nave (nave::Entrar -> Dibujar), y la
// vuelta del combate es `Resultado`. 0x232E40 / 0x232E50 habilitan el reinicio por pad (Select+Start -> FUN_0022ED40(3)),
// ya traducido con Back+Start en DibujarTablero. Las escenas de menu de B2 Torneo 0x242A30, Dueling 0x247E20, Options
// 0x25E420 y Training 0x261540 [H] no tienen pantalla propia en el port: el hub entra directo al Dragon World y a la nave,
// y ofrece sus equivalentes de B3 (Torneo de 4, Duelo, Opciones y Entrenamiento). Portarlas exige la maquina de escenas
// completa (0x231210/0x231800/0x231C90/0x232030) y sus recursos; no se inventan aqui.
// Registro de pieza del original (0x69B7A0 + 0x24 n, runtime; FUN_002769E0 copia aqui los 32 registros de T2 y FUN_002768F0 los
// guarda en un buffer = `Cargar`/`Preparar` y el reinicio de fase) y sus accesos, leidos uno a uno y puestos en el campo del port:
//   +0 estado de dibujo (0 quieta, 2 anda, 4/0xB/0xC/0xE/0xF..: ver las ordenes 58-62 y la reaccion tras el combate)
//   +1 vidas (barras - 1; EU 0x279F60 +1 hasta 5 EU 0x279FD0 -1 sin bajar de 1 EU 0x27A0D0 vale 1 si == 0) -> Ficha::barras
//   +2 / +3 movimientos / por turno del jugador, o acciones / tipo de movimiento del rival ( EU 0x278F90 EU 0x278EE0)
//   +4 personaje ( EU 0x279030 FUN_00279030) -> Ficha::c
//   +6 u16: & 0xF estado (0-1 fuera, 2 en juego; EU 0x27A090), & 0xF0 bando (0x10 jugador, 0x20 rival EU 0x278B00), & 0x100 bandera
//   +8 casilla actual y +0xA destino ( EU 0x278E20 FUN_00278E20 EU 0x278D60 FUN_00278D60 EU 0x2784B0 = han cambiado) -> `desde` y
//      `casilla` durante el paso; +0xC hueco y +0xD hueco destino ( EU 0x278D40 FUN_00278D40) -> Ficha::slot / slot_ant (el original tiene 6
//      huecos con desplazamientos (0,0), (+60,-20), (-60,-20), (-60,+20), (+60,+20), (0,+30) en 0x2739A8-0x273A80; solo se escriben 0 y 1
//      (FUN_00278A30), el port usa esos dos)
//   +0x10 ataque, +0x12 defensa ( EU 0x276E10, 0x276DE0), +0x14 vida ( EU 0x276CF0 FUN_00276CF0), +0x16 ki, +0x18 COM, +0x19 forma
//   +0x1A traje, +0x1C anim, +0x1F vida / 1000 ( EU 0x279F60)
// Anims del estado visual (DS53): EU 0x277890 (contacto: 0xB + anim 2), EU 0x277BB0 (perdedor tras el combate: 7/5
// golpeado u 8/4 KO), EU 0x277AF0 (inicio de la busqueda: anim 4) + EU 0x277860 (estado 0xC), EU 0x277A90 (rival enterrado
// encontrado: 0xB + anim 8), EU 0x277A30 (objeto sacado al buscar: 4 + anim 10), EU 0x277B50 (objeto recogido andando:
// 0xE + anim 9), EU 0x277670 (0xF). Todos pasan por `anim_estado`/`anim_b2` y la tabla 0x379010 de DibFicha3D/DibGoku3D
// (fichas CMN 334, Goku CMN 336). 0x232E40 / 0x232E50 (uRam006937a8 = 0 / 1) activan el reinicio por pad (FUN_002323D0: Select+Start ->
// FUN_0022ED40(3)); el port lo hace en DibujarTablero con Back+Start (misma pareja en XInput). 0x278E40 (funde el +0x64 de
// las piezas: 0 normal, 0,5 atenuada, 0,1 por cuadro) ya se dibuja (PasoFundido y el color de DibPieza); el
// +0x8A del registro visual (0 / 1 jugador / 2 bandera / 6 estado) sigue [H] sin lector identificado (la tabla 0x378FE0 no
// lo lee: B2-P07b, 11/11).
struct Ficha {
  int c = 0, idx = 0, bando = 0, barras = 1, barras_max = 1, vida_max = 3000, casilla = 0;
  int vida = 0;                   // la que le queda (0 = llena)
  int movs = 0, movs_turno = 1;
  bool fuera = false, jugador = false, rival = false, oculta = false;
  int marca_guion = -1;          // -1: lógica normal; 0/1/2: petición visual de la orden 85/86
  int slot = 0, slot_ant = 0;     // hueco en la casilla (+0xC del original): 0 centro, 1 desplazado (FUN_00273950)
  int aturdido = 0;               // RESERVADO, siempre 0: compatibilidad del guardado y del juez.
                                  // El aturdido real es anim_estado == 0x07; no bloquea movimientos.
  bool nube = false;              // +6 & 0x100 (FUN_002757C0 lo pone al perder con barras; FUN_00279EB0 lo quita al empezar
                                  // la fase de su bando). Sobrevive al contacto (0xB) y a ganar: EU 0x27A010 resta 2 si esta.
  int ataque = 0, defensa = 0;    // % de la daga y la armadura recogidas (valen hasta acabar la fase). Son los campos
                                  // +0x10 / +0x12 del registro de la pieza (0x69B7A0 + 0x24 * n): la daga y la armadura
                                  // los suben (FUN_0027A980 casos 1/3 -> FUN_00276E10/00276DE0, b2.c:224592-224601) y
                                  // tambien las ordenes 35/36 del guion tras un combate ganado (studies 8, E).
  int ki_b2 = -1;                 // orden 53: +0x16 del registro (ki con el que empieza su combate; -1 = sin tocar)
  int vida_b2 = -1;               // orden 54: +0x14 del registro (vida con la que empieza; -1 = sin tocar)
  int banda_dende = -1;           // +0x1F tras Dende PAL; -1 conserva el respaldo basado en T2
  // studies 2 G04 (ordenes 51/52 del guion; b2.c): campos del registro de la pieza que el combate de B2 copia a su
  // bloque. Se guardan como indices de B2; la forma se traduce con FormaTableroB3 y las absorciones de Bu (c47/48/50/51)
  // con TrajeAbsorcionB2 (DS23: id 35 + traje del absorbido; el consumidor debe aplicar el traje, ver INFORME).
  int forma_b2 = -1;              // orden 52: +0x19 (byte; a1 del guion)
  int traje_b2 = -1;              // orden 52: +0x1A (word; a0 del guion)
  int com_b2 = -1;                // +0x18 (byte; COM inicial del T2 +5, orden 51 lo cambia; va al COM del rival, 0x699365)
  // studies 2 G04 (ordenes 65/66, FUN_002774F0): la pieza va a un punto (x, y) del mapa a 4 px/cuadro sin tocar su
  // casilla logica. 0 = quieta, 1 = andando, 2 = llego (se queda en el punto hasta otra orden de colocacion).
  int punto = 0, punto_orden = 0;
  float punto_x = 0, punto_y = 0, punto_x0 = 0, punto_y0 = 0, punto_t0 = 0, punto_dur = 0;
  int n = 0;                      // indice de la pieza en el #YDW (el que usan los scripts)
  int mov = -1, mov_p = 0;        // tipo de movimiento (T2 +3/+4, o el que pone la orden 50) y su dato
  int modo = 0;                   // Saibaman: fila de sprites del #AMA (T2 +0x07 -> +0x1E; FUN_002791a0 b2.c:223478)
  int desde = 0;
  float corta = 0;                // px que se queda corto del centro de la casilla de destino (contacto: 60, FUN_002738A0); 0 = llega
  float t_mov = -10;              // animacion del ultimo paso
  // R7 (ELF 0x275EB0, 0x274720, 0x273630): la pieza gira hacia la casilla 0x800/0x10000 por cuadro (11,25 grados), anda
  // en linea recta a 4 px del mapa por cuadro y, al llegar, vuelve a mirar al frente (angulo 0) al mismo ritmo. La del
  // contacto (0x277DD0) empieza orientado. Paso normal (0x275eb0): se gira primero, incluso el jugador.
  float giro0 = 0, giro1 = 0, t_giro = 0, t_dur = 0.35f;
  // H02 (ordenes 61/62, FUN_00277630/FUN_002775f0): angulo +0x24 del registro visual, en 1/65536 de vuelta. Se gira a
  // 0x800 por cuadro (FUN_00274670) y se mantiene; 62 espera a llegar (tabla 0x37A020) y 61 no.
  bool giro_obj_activo = false;
  float giro_obj0 = 0, giro_obj1 = 0, giro_obj_t0 = -10, giro_obj_dur = 0;
  // H02 (ordenes 58-60, FUN_00277700/FUN_00277740/FUN_00277780): estado 0xF/0x10/0x11 y clip +0x1C del banco #AMM 334.
  // L01: el clip se carga bajo demanda y lo pinta DibFicha3D (antes se guardaba pero no se dibujaba).
  int anim_b2 = -1, anim_estado = 0;
  float anim_t0 = -10;
  int pose_sig = -1, estado_sig = 0;   // pose que sigue al acabar la actual (busqueda: 7 -> 8 o 10)
  float pose_fin = -1;                 // fin de la tarea del objeto: 0x277FA0 devuelve la pieza a reposo
  bool seleccionada = false;
  bool inicio_caida = false;
  int pasos_contacto = 0;             // solo el acercamiento entre dos fichas, no las ordenes de guion
  float reposo_t = 0;                  // origen del reloj de reposo: 0 al volver de cualquier accion
  float nube_t = -10;                  // las estrellas salen al acabar el estado 9, no con el golpe
  int acc_turno = 1;  // rival: +3 del registro (acciones por turno; 0x278EE0 las recarga)
  int acciones = 0;   // rival: acciones que le quedan en la fase enemiga (+2 del registro; 0x278EE0 las recarga a 1)
  int estado0 = 0;                // +5 del registro T2: COM inicial (FUN_002791A0 lo copia a +0x18; se cambio con la orden 51)
  float brote_t = -10;            // cuando aparecio (brota del suelo o se materializa)
  float salida_t = -10;           // orden 33, no prolonga la actividad de la pieza
  // columna de vida (FUN_00274210, b2.c:220302): +0x78 barras que se ven (van hacia `barras` de una en una, al acabar la
  // anim 0x36 ganar / 0x37 perder del #AMA 397) y +0x7C su temporizador (aqui, cuando empezo; < 0 = sin empezar)
  mutable int barras_vis = -1;
  mutable float vida_t0 = -1;
  // EU 0x278E40 FUN_00278e40: +0x64 del registro visual (0 = normal, 0,5 = atenuada). Se mueve 0,1 por cuadro hacia
  // PasoFundido marca el objetivo cada cuadro.
  float opac = 0.0f;
};
struct Datos {
  int fase = -1;
  float ancho = 0, alto = 0;
  int cols = 1;
  std::vector<Casilla> casillas;  // [0] nula
  std::vector<Objeto> objetos;
  std::vector<Ficha> piezas;
  // Scripts de la fase (#YDW T3 y T6, interprete del ELF 0x295F20): T3 = disparadores {pieza, otra, turno, script, ?}
  // (-1, 0, N: al empezar el turno N); T6 = scripts: u32 cuantas + ordenes de 24 B {espera, op, 4 datos}.
  std::vector<std::vector<int>> t3;   // {A, B, C, guion, N banderas, banderas...} (FUN_0027F9A0 / 0027F7E0)
  // T4 (ELF 0x27F510): contactos {pieza A (0 = cualquiera), pieza B, casilla (0 = cualquiera), script, ?, ?, cuantas banderas,
  // banderas...}: vale si los personajes de A y B son los de las dos fichas que se tocan; numero > 0 = encendida,
  // < 0 = apagada (bitfield del ELF 0x699260). T5 (0x27F3A0): {fila de T4 del ultimo contacto, suceso (5 = cualquiera),
  // script, cuantas banderas, banderas...}: lo que pasa tras ese combate.
  std::vector<std::vector<int>> t4, t5;
  // s9b: banderas de la fase (ELF 0x234930, b2.c:188418): al empezar la fase de cero, las banderas 0..cuantas-1 se ponen
  // al valor de la tabla de bytes del #YDW (+0xB0); las demas (hasta 960) siguen de las fases anteriores.
  std::vector<uint8_t> band_ini;
  std::vector<std::vector<std::array<int, 6>>> guiones;
  std::vector<Imagen> mapa, fichas, iconos, adornos, loc;
  std::vector<Imagen> shen_frases, shen_marco;   // Shenron: frases (DATA_<idioma> 537) y ventana (CMN 850)
  std::vector<Imagen> deseos;   // deseos de Shenron (DATA_<idioma> 540, 539, 538: los carga dw_shenglong.c, ELF 0x37A600)
  Imagen game_over, goku, hoyo, cabezas;   // Goku de cuerpo entero (155), agujero y cabezas de Saibaman (146 #13/#16)
  struct Sprite {
    int tex = -1;
    float u0 = 0, v0 = 0, u1 = 0, v1 = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    float px = 0, py = 0;   // sitio de reposo (ultimo fotograma de la lista A del #AMA, pantalla de 640x448)
    float ex = 1, ey = 1;   // su escala (la caja del menu va a 0,95 x 0,8)
    std::vector<std::array<float, 8>> claves;   // lista A: {cuadro, x, y, alfa, escala x, escala y, giro en grados, z (+0x18)}
    float dur = 0;                              // cuadros que dura (FUN_00245C00: max(+0x20, +0x24))
    // + color de la clave B (+0x10..0x1C); col = u32 de +0xC (0xAARRGGBB: color de las claves sin textura, p. ej. el velo
    // 45,40,145 del selector de aliados, CMN 399 #0/#1)
    struct Recorte { float cuadro; int tex; float u0, v0, u1, v1; float r = 1, g = 1, b = 1, a = 1; uint32_t col = 0xFFFFFFFFu;
                     uint32_t gs = 0x44; };   // +8: ALPHA del GS (0x44 mezcla normal, 0x48 suma: Cs*As + Cd)
    std::vector<Recorte> recortes;   // lista B; usada solo por las piezas nativas del encargo 01
    float dur_b = 0;                 // +0x24, independiente de A
    uint32_t flags_b = 0;            // +0x28, bit 4 = repetir lista B
    float dur_a = 0;                // +0x20, independiente de B
  };
  std::vector<Sprite> sprites;             // #AMA 344+5k: primer cuadro de cada objeto
  std::vector<Sprite> textos;              // #AMA 343+5k: ventanas de mensaje de la fase (texturas de 146+k)
  std::vector<Imagen> mpt_texturas;         // DATA_CMN 791 (#AMT), recursos de las escenas #SPX M/P/T
  std::vector<Sprite> mpt_ama;              // DATA_CMN 790 (#AMA), ventana de las escenas M/P/T
  std::vector<Sprite> shen_ama;            // Shenron: disposicion de su ventana (CMN 849)
  // Marcador y ventanas del tablero (ELF 0x2350C0: fijos CMN 402 = #AMA y DATA_<idioma> 188 = sus texturas, los
  // uRam00698dc8/db0 de las tareas D_TURN, D_RADAR, D_RADARBASE, D_CLEAR, D_DBGET, DBALL y del menu DWU_MMAIN/DWU_YN*):
  // 0-2 barra de madera, 3-5 "MUNDO DRAGON", 6-15 Bolas, 16-24 radar, 38-50 rombo del turno y cifras, 51-74 ventana de
  // mensaje (8 piezas: entrar 0x33+3k, reposo +1, salir +2), 87-89 flecha, punto y brillo del radar, 97-120 menu y Si/No.
  std::vector<Imagen> hud;
  std::vector<Sprite> hud_ama;
  std::vector<Sprite> life_ama;   // CMN 397 (uRam00698dcc): 0x34 celda vacia, 0x35 llena, 0x36 ganar (81), 0x37 perder (41)
  std::vector<Imagen> aliados;
  std::vector<Imagen> ayuda;         // DATA_<idioma> 1145: tiras de la barra de ayuda del original (texto+boton ya pintados)
  std::vector<Imagen> zenie;         // ventana de zenie: DATA_<idioma> 1147 (0 marco con "ZENIE", 1 cifras 24x32 y separador)
  std::vector<Sprite> zenie_ama;     // y su #AMA, DATA_CMN 930 (ELF 0x3A3EE0 = {0x1047B, 0x3A2}, cargados en FUN_002547a0)
  std::vector<Sprite> aliados_ama;   // B2 EU: tabla 0x3A4010 = DATA_<idioma> 184 + CMN 399 (NO 402)
  // s9: tarjeta "Battle!" que sale tras el contacto: DATA_<idioma> 190 (12 texturas: pergamino, titulo...) + 189 (los 6 textos
  // de condicion, uno por T1+0x19) y la disposicion en CMN 408 (7 = pergamino, 6 = titulo; CMN 410 = pose del texto)
  std::vector<Imagen> tarjeta, tarjeta_cond;
  std::vector<Sprite> tarjeta_ama, tarjeta_cond_ama;
  std::vector<Sprite> intro_ama;   // intro del Mundo Dragon (pantalla 5): #AMA CMN 396 con las 18 texturas de DATA_<idioma> 155
  std::vector<Sprite> resumen_ama;   // panel del resumen de Bolas (FUN_0029edd0): #AMA CMN 341 (0x155)
  std::vector<Sprite> gameover_ama;  // GAME OVER (escena 10 dato 0): #AMA CMN 403 (0x193), anims 1-8 letras, 9 y 10 medallones
  std::vector<Imagen> gameover_tex;  // #AMT CMN 404 (0x194): 0 tira "GAMEOVER", 1 Enma, 2 Goku con aureola...
  std::vector<Imagen> resumen_tex;   // sus texturas: DATA_<idioma> 145 (0x10091)
  std::vector<Imagen> fin_textos;  // escena 10 (b2.c:244657-244661): CMN 341/404/403 + idioma 145/289. NO CONFIRMADO que sean #AMT
  struct Adorno {
    int obj = 0, tipo = 0;
    float x = 0, y = 0;
    std::vector<int> conds;   // +0x10 cuantas, +0x14 banderas: n > 0 pide la bandera n puesta, -n pide la n apagada (0x238AF0)
    double reloj = 0;
    float ultimo = -1;
    bool visible = false;
  };
  std::vector<Adorno> colocados;           // T7 (todos los tipos; 4 = capa de fondo)
  int stage = -1, objetivo = -1;           // en loc: "Stage N" (240x72) y el objetivo (primer 560x128)
  int musica0 = -1;                        // primera orden 71 de los guiones (la del guion de inicio, 301)
};

enum Estado : int { kPrepara, kJuego, kGanada, kPerdida, kDeseo };

Datos g_d;
int g_estado = kPrepara, g_comp = 0, g_sel = 0, g_dest = -1, g_turno = 1, g_bolas = 0, g_jefe = -1;
std::vector<std::array<int, 2>> g_bolas_fase;   // Bolas puestas en esta fase: {casilla, numero de Bola 0..6}
int g_bolas_ini = 0;                           // las que tenias al empezar la fase
int g_bola_pend = -1;      // SHENRON §3.1: numero de Bola (0..6) cuya pose de recogida aun no ha terminado
float g_bola_pend_t = 0;   // instante en que se enciende el bit (110 cuadros, D_DBGET)
std::vector<Ficha> g_f;
std::vector<Objeto> g_obj;
bool g_turno_prepara = false;
std::vector<int> g_cand;            // piezas elegibles como companero
// Orden 69 {cuantos} (ELF 0x2938A0 -> 0x2A3DE0: tarea 0x2A2550 con el contador 0x8F2C = a0): el guion de inicio (301) abre
// la eleccion de aliados a mitad de la presentacion; cuantos = 1, y 2 en las fases IV, V y IX (medido en los 9 #YDW,
// igual que la FAQ). El guion espera hasta que se eligen todos.
int g_elegir = 0;
// A2 (studies 5), medido en PCSX2 (fases II-IX, savestates A2\sstates): la lista de aliados (FUN_002A1E30) NO saca al elegido: X lo
// marca (la casilla pasa de negra a naranja y el cursor se queda), Triangulo desmarca la fila del cursor marcada, y al marcar el
// ultimo sale la ventana "Is this okay?" (FUN_002A1640: "This is okay." / "No, wait a minute.", cursor en el No por defecto, arriba
// y abajo lo cambian). Solo "This is okay." (X) cierra la eleccion; el No (o Triangulo) desmarca el ultimo. g_elegir = aliados que
// hay que dejar marcados; quedan = g_elegir - g_marcadas.size().
std::vector<int> g_marcadas;   // indices de g_f marcados, en orden
int g_conf = -1;               // -1 sin ventana; 0 "This is okay." 1 "No, wait a minute."
float g_conf_t = 0;            // segundos desde que se abrio la ventana
// Orden 41 {fase} (0x294660: guarda a0 en la fase de la partida, 0x693A96) = fase superada, la siguiente es a0; orden 42
// (0x294510) = final del Mundo Dragon (fase IX); orden 43 (0x2944A0) = derrota (p. ej. fase I: Raditz o Nappa en la Bola).
int g_fase_sig = -1;
// Orden 41 -> 9; 42 -> 11 -> 10 dato 1; 43/Goku sin barras -> 10 dato 0.
// Estados dentro del tablero: equivalentes en logica, sin acreditar las pantallas originales.
enum class CierreEscena { kNinguno, kEscena9, kEscena11, kEscena10Dato1, kEscena10Dato0 };
CierreEscena g_cierre_esc = CierreEscena::kNinguno;
int g_cierre_paso = 0;
std::string g_msg;
int g_msg_icono = -1;
float g_msg_t = -10, g_ahora = 0;
float g_ahora_prev = -1.0f;   // R20 dsFLUIDEZ_3: reloj del cuadro anterior (clamp del salto tras alt-tab)
float g_fundido_campo = -1;
// Ventanas de mensaje de los scripts (orden 38 {a, b}: las animaciones a y b del #AMA 343+5k con las texturas de
// 146+k, como la ventana del ELF 0x26F280/0x26EFC0). Las que reposan fuera de la pantalla son las de salida: no se
// ponen. El original NO las quita por tiempo: se quedan hasta que el jugador pulsa X (la orden 39 que sigue al 38 en los
// 9 #YDW; medido 14 s en pantalla en fase I, LUNA17/INFORME.md bloque 7) y la tarea D_CLEAR traza sus piezas mientras
// tanto. El corte a los 3 s queda SOLO como respaldo del modo automatico de las pruebas (auto_on).
std::vector<std::array<int, 2>> g_mensajes;
// studies 8 (E), ordenes de guion que bloquean y no estaban portadas (RE en b2.c, ELF SLES-51839):
// - Orden 70 {grupo, pieza} (FUN_00293740, b2.c:238078): FUN_00278DE0 da el personaje de la pieza; FUN_002835F0 elige al
//   azar una capsula del #SKA (DATA_CMN 851) con +0x14 == grupo, usable por ese personaje (mascara +0 == 0 o con su bit)
//   y, si puede, de la que aun no tengas el maximo (+0x0D); 0 = ninguna y la orden acaba. Si hay, abre la ventana "Get
//   skill!" (FUN_002a44c0 + FUN_002a4410(nueva)) y espera a que se cierre (FUN_002a42b0 == -1); entonces suma 1 al
//   inventario si no esta al maximo. 403 usos: el premio de capsula tras los combates del tablero.
int g_premio_id = 0;
float g_premio_t = -10;
// - Orden 39 {0} (0x2947B0, sin funcion en Ghidra; desensamblada): la primera vez marca +0x34 = 1; despues espera a que
//   el mando del jugador (0x3B43AE + 0xB8 * puerto) traiga el bit 0x4000 (la X de PS2 = A) y acaba. Sin dibujo propio.
bool g_espera_x = false;
// - Ordenes 83/84 {pieza, signo, valor} (FUN_00292EA0 / FUN_00292C00, b2.c:237706-237851): el "攻 +N" / "防 +N" sobre la
//   pieza tras ganar un combate (van con las 35/36 que suben su ataque/defensa). Lanzan la tarea de la cifra
//   (FUN_0027BD00 -> FUN_0027BAB0: pose del #AMA 397 anim 0x4D; imagenes 0x5A a +48, unidades a +24, decenas a 0,
//   centenas a -24 y el signo 0x58 "+" / 0x59 "-" a -48) y dibujan las 4 animaciones de la tabla 0x37A080 (83: 116-119,
//   el kanji 攻) o 0x37A090 (84: 120-123, 防) hasta que las 4 llegan a su ultimo cuadro; el sonido canal 3 id 0x0C (83) /
//   0x12 (84) a los 110 cuadros. Con signo 0: sin las 4 animaciones, sonido 0x0D al empezar y 120 cuadros.
// Ventana de zenie del objeto tipo 8 (0x27A980 secuencia 0xFFFC): FUN_00254720(0xD001, 0) la crea y FUN_00254620(valor*100, 8) le da el
// importe y el paso. Tarea 0x254460 (carga) y dibujo 0x253F80: el contador (monedero 0x6937F8, tope 99.999.900) suma `paso` (8) por cuadro
// de 60 Hz mientras queda importe, con el sonido 0xE cada 6 cuadros y el 0xF al acabar; luego se mantiene 30 unidades de dt (0,5 s) y se
// cierra. El monedero de B2 (0x6937F8) se conserva en tablero_b2_zenie, como iw_zeni para IW; no es la suma de esta
// sesion ni el monedero de premios del HUB (tiene otro limite). Dibujo (b2.c:204004-204132): marco = sprite 0 (entrada) -> 1
// (reposo, mientras cuenta) -> 2 (salida) del #AMA CMN 930 con la textura 0 de DATA_<idioma> 1147; cada cifra k (0 = unidades)
// lleva el recorte del sprite 6+digito y la posicion del sprite 6+k, y tras 3 y 6 cifras el separador 16/17, todo sumado a la
// posicion del marco. La cuenta empieza al acabar la entrada (estado 2 -> 5).
constexpr int kTopeZenieB2 = 99999900;   // FUN_00253F80 / FUN_002545C0: 0x5F5E09C
struct VentanaZenie {
  bool abierta = false;
  int total = 0, resto = 0, paso = 8, cuadro = 0, tics = 0, estado = 0;   // estado 5 contando, 3 mantenida, 4 cerrando
  float t_ini = 0, t_cuenta = 0, t_fin = 0;
} g_vz;
void SonidoCanal3(int id);
struct Subida {
  int n = 0, signo = 1, valor = 0;
  bool defensa = false, sonado = false;
  float t0 = 0;
  // Objetos del suelo ( EU 0x27A980 FUN_0027A980, lista de animaciones por tipo en 0x379190 + 0x3791D0): `an0`/`nan` = animaciones del
  // #AMA 397 que se dibujan (-1 = las de ataque/defensa de siempre), `sin_cifra` = sin el "N %" de FUN_0027BAB0, sonidos a los 60
  // (0xA jugador / 0xD rival) y a los 110 cuadros (por tipo).
  int an0 = -1, nan = 4, snd60 = 0, snd110 = 0;
  int signo_cifra = 1;   // Solo el glifo de FUN_0027BAB0; signo conserva las animaciones y su duracion.
  bool sin_cifra = false, son60 = false;
  int AnBase() const { return an0 >= 0 ? an0 : (defensa ? 120 : 116); }
  int Nan() const { return signo ? (an0 >= 0 ? nan : 4) : 0; }
};
std::vector<Subida> g_subidas;
struct SonidoDif {
  float t;
  int id;
  int cuerpo;
};
std::vector<SonidoDif> g_son_dif;   // sonidos del canal 3 programados (objetos recogidos)
struct RecargaCombateB2 {
  int ficha = -1, siguiente = 0;
  float inicio = -1.0f;
} g_recarga_combate;
// B2-08: sonido diferido (como la tarea FUN_00246350 de FUN_002463d0); con DBZ3_TEST_B2T_AUDIO apunta el cuadro previsto.
void ProgramarSonido(float t, int id, int cuerpo = 142) {
  g_son_dif.push_back({t, id, cuerpo});
  if (std::getenv("DBZ3_TEST_B2T_AUDIO"))
    REXLOG_INFO("dbz3 b2t: audio programado cuadro {:.3f} para {:.3f} id {}", g_ahora * 60.0f, t * 60.0f, id);
}
// Banderas de la fase (ELF 0x699260; ordenes 1 encender, 2 apagar, 3 cambiar) que piden los disparadores T4/T5.
std::vector<uint32_t> g_banderas(64, 0);
constexpr int kFaseB2Terminada = 0xFF;
bool g_fusion_tablero = false;  // bit 4 de 0x6992DC, independiente de la variante del modelo en viñetas
// Se guardan con la fase superada (orden 41) y se recuperan al empezar la siguiente; el reinicio y la orden 42 las borran.
void AgregarBanderas(std::vector<std::pair<std::string, int>>& pares, bool borrar) {
  for (size_t i = 0; i < g_banderas.size(); ++i)
    pares.emplace_back("tablero_b2_band" + std::to_string(i), borrar ? 0 : int(g_banderas[i]));
}
void GuardarBanderas(bool borrar) {   // R20 dsFLUIDEZ_2: 64 claves en UNA escritura
  std::vector<std::pair<std::string, int>> pares;
  pares.reserve(g_banderas.size());
  AgregarBanderas(pares, borrar);
  pares.emplace_back("tablero_b2_partida", borrar ? 0 : 1);   // R21 FLUJO: borrar=1 cierra la partida (b2.c:238625); 41 la mantiene
  GuardarProgresoBatch(pares);
}
void LeerBanderas() {
  for (size_t i = 0; i < g_banderas.size(); ++i)
    g_banderas[i] = uint32_t(LeerProgreso("tablero_b2_band" + std::to_string(i), 0));
}
bool Bandera(int n) { return n >= 0 && n < 2048 && (g_banderas[size_t(n) >> 5] >> (n & 31) & 1u); }
// J0 (R20): volcado de estado para el juez diferencial, formato b2-state-v1 (studies 5/ENTREGAS/R19/PLAN/
// JUEZ_DIFERENCIAL.md §5). Solo se activa con la variable de entorno DBZ3_TEST_B2_STATE: con una ruta escribe una linea
// JSONL por hito en ese fichero; con "1" la escribe en el log. No se enciende por defecto y no cambia ninguna decision.
int g_orden_idx = 0;                       // ordenes de guion ejecutadas (reloj logico del volcado)
int g_ult_orden = -1, g_ult_guion = -1;    // ultima orden y guion en curso
int g_ult_codigo = -1;                     // ultimo codigo T5 calculado (1/2/3/4/5)
void VolcarEstado(const char* hito);
// EU 0x27D110 FUN_0027d110 (restaura las tablas 0x69BC20 = buscado, 0x69BC60 = casilla por objeto y 0x69BD38 = Bolas desde
// un guardado intermedio; las salva 0x27D010 dentro de 0x238320). Antes el port no reanudaba una fase a medias: Empezar
// volvia a colocar todo. Ahora se guarda al cerrar cada turno y se restaura al entrar otra vez en la misma fase.
// Copia en RAM de las 32 piezas (FUN_002768F0): el original la usa para reanudar la fase con el mismo estado de vida,
// barras, casillas y acciones. No va a disco: se pierde al reiniciar, igual que el buffer del juego.
std::vector<Ficha> g_snap_piezas;
uint64_t g_trad_entrada = 0;
bool g_trad_reanudada = false;
uint32_t HuellaOriginalB2(const uint8_t* p, size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 16777619u;
  return h;
}
// R20 dsFLUIDEZ_2: nombre por secuencia (no por reloj: si el reloj va hacia atras, "la mas reciente" dejaba de serlo)
// y solo se conservan las 3 ultimas versiones (antes: un .b2 por cambio de estado, sin tope).
uint64_t PrefijoVersionB2(const std::filesystem::path& ruta) {
  uint64_t v = 0;
  for (char c : ruta.stem().string()) {
    if (c < '0' || c > '9') break;
    if (v > (std::numeric_limits<uint64_t>::max() - 9) / 10) break;
    v = v * 10 + uint64_t(c - '0');
  }
  return v;
}
bool VersionB2MasNueva(const std::filesystem::path& a, const std::filesystem::path& b) {
  const uint64_t pa = PrefijoVersionB2(a), pb = PrefijoVersionB2(b);
  if (pa != pb) return pa > pb;
  return a.filename().string() > b.filename().string();
}
bool ArchivoOriginalB2(dbz3::iwtrad::PartidaB2& p, bool escribir) {
  const auto dir = dbz3::settings::UserDataRoot() / "pasarela" / "b2_original";
  std::error_code ec;
  if (escribir) {
    if (!p.guardado_valido) return false;
    std::filesystem::create_directories(dir, ec);
    if (ec) return false;
    static uint64_t secuencia = 0;
    if (secuencia == 0) {   // continua la numeracion de lo que ya habia (incluidas las versiones viejas por reloj)
      for (const auto& en : std::filesystem::directory_iterator(dir, ec))
        if (en.path().extension() == ".b2" && en.is_regular_file(ec))
          secuencia = std::max(secuencia, PrefijoVersionB2(en.path()));
    }
    const auto ruta = dir / (std::to_string(++secuencia) + ".b2");
    const uint32_t cab[3] = {0x53324232u, 1, HuellaOriginalB2(p.guardado, sizeof p.guardado)};
    std::ofstream f(ruta, std::ios::binary);
    f.write(reinterpret_cast<const char*>(cab), sizeof cab);
    f.write(reinterpret_cast<const char*>(p.guardado), sizeof p.guardado);
    f.flush();
    if (!f) return false;
    std::vector<std::filesystem::path> todas;
    for (const auto& en : std::filesystem::directory_iterator(dir, ec))
      if (en.path().extension() == ".b2" && en.is_regular_file(ec)) todas.push_back(en.path());
    std::sort(todas.begin(), todas.end(), VersionB2MasNueva);
    for (size_t i = 3; i < todas.size(); ++i) std::filesystem::remove(todas[i], ec);
    REXLOG_INFO("dbz3 b2trad: guardado ORIGINAL persistido: fase {} turno {} (historial incluido, {} versiones)", p.fase + 1,
                p.turno, std::min<size_t>(3, todas.size()));
    return true;
  }
  if (const char* test = std::getenv("DBZ3_TEST_MISIONES"); test && std::strstr(test, "reset")) return false;
  std::vector<std::filesystem::path> versiones;
  for (const auto& en : std::filesystem::directory_iterator(dir, ec))
    if (en.path().extension() == ".b2" && en.is_regular_file(ec)) versiones.push_back(en.path());
  std::sort(versiones.begin(), versiones.end(), VersionB2MasNueva);
  for (const auto& ruta : versiones) {
    uint32_t cab[3]{}; uint8_t datos[0xA78]{};
    std::ifstream f(ruta, std::ios::binary);
    f.read(reinterpret_cast<char*>(cab), sizeof cab); f.read(reinterpret_cast<char*>(datos), sizeof datos);
    if (!f || f.peek() != std::char_traits<char>::eof() || cab[0] != 0x53324232u || cab[1] != 1 ||
        cab[2] != HuellaOriginalB2(datos, sizeof datos)) continue;
    // La mas reciente es la unica autoridad: no resucitar otra fase de una version vieja.
    if (datos[0x28A] != p.fase) return false;
    std::copy_n(datos, sizeof datos, p.guardado);
    p.guardado_valido = true; p.reanudada = true;
    p.turno = uint16_t(datos[0x288]) | (uint16_t(datos[0x289]) << 8);
    return true;
  }
  return false;
}
// R17/TRAD2: solo datos logicos del registro 0x24 original; nunca guardar el objeto
// C++ (contiene relojes de animacion). El esquema se valida antes de aceptar una reanudacion.
constexpr int Ficha::* kCamposPieza[] = {
    &Ficha::n, &Ficha::c, &Ficha::idx, &Ficha::bando, &Ficha::barras, &Ficha::barras_max,
    &Ficha::vida_max, &Ficha::vida, &Ficha::casilla, &Ficha::movs, &Ficha::movs_turno,
    &Ficha::slot, &Ficha::slot_ant, &Ficha::aturdido, &Ficha::ataque, &Ficha::defensa,
    &Ficha::ki_b2, &Ficha::vida_b2, &Ficha::forma_b2, &Ficha::traje_b2, &Ficha::com_b2,
    &Ficha::mov, &Ficha::mov_p, &Ficha::modo, &Ficha::acc_turno, &Ficha::acciones};
void GuardarPiezasFase(std::vector<std::pair<std::string, int>>& pares) {
  pares.emplace_back("tablero_b2_snap_version", 0);   // un corte de escritura no publica media tabla
  pares.emplace_back("tablero_b2_snap_np", int(g_f.size()));
  pares.emplace_back("tablero_b2_snap_turno", g_turno);
  pares.emplace_back("tablero_b2_snap_sel", g_sel);
  pares.emplace_back("tablero_b2_snap_fusion", g_fusion_tablero);
  for (size_t i = 0; i < g_f.size(); ++i) {
    const Ficha& f = g_f[i];
    const std::string k = "tablero_b2_snap_p" + std::to_string(i) + "_";
    for (size_t j = 0; j < std::size(kCamposPieza); ++j)
      pares.emplace_back(k + std::to_string(j), f.*kCamposPieza[j]);
    pares.emplace_back(k + "banda_dende", f.banda_dende);
    pares.emplace_back(k + "flags", int(f.fuera) | (int(f.jugador) << 1) | (int(f.rival) << 2) | (int(f.oculta) << 3));
  }
}
bool LeerPiezasFase() {
  if (LeerProgreso("tablero_b2_snap_version", 0) != 1 ||
      LeerProgreso("tablero_b2_snap_np", -1) != int(g_f.size())) return false;
  std::vector<Ficha> piezas = g_f;
  for (size_t i = 0; i < piezas.size(); ++i) {
    Ficha& f = piezas[i];
    const std::string k = "tablero_b2_snap_p" + std::to_string(i) + "_";
    for (size_t j = 0; j < std::size(kCamposPieza); ++j)
      f.*kCamposPieza[j] = LeerProgreso(k + std::to_string(j), f.*kCamposPieza[j]);
    const int banda = LeerProgreso(k + "banda_dende", -1);
    f.banda_dende = banda >= 0 && banda <= 32 ? banda : -1;
    const int flags = LeerProgreso(k + "flags", -1);
    if (flags < 0 || flags > 15 || f.n != g_f[i].n || f.c < 0 || f.c >= kB2Personajes ||
        f.casilla < 0 || f.casilla >= int(g_d.casillas.size()) || f.barras_max < 1 || f.barras < 0 ||
        f.barras > std::max(5, f.barras_max)) return false;   // Dende puede superar el maximo inicial, hasta 5.
    f.fuera = (flags & 1) != 0; f.jugador = (flags & 2) != 0;
    f.rival = (flags & 4) != 0; f.oculta = (flags & 8) != 0;
  }
  g_snap_piezas = std::move(piezas);
  return true;
}
void BorrarEstadoFase() {
  g_snap_piezas.clear();
  GuardarProgresoBatch({{"tablero_b2_snap_version", 0}, {"tablero_b2_snap_fase", -1}, {"tablero_b2_snap_n", 0},
                        {"tablero_b2_snap_nb", 0}, {"tablero_b2_snap_nbus", 0}});
}
void GuardarEstadoFase() {
  if (g_d.fase < 0) return;
  // EU 0x2768F0 FUN_002768f0 (guarda las 32 piezas del registro 0x69B7A0 para reanudar la fase)
  g_snap_piezas = g_f;
  // R20 dsFLUIDEZ_2: TODO el estado de la fase en una sola escritura (antes, una por campo: ~900 reescrituras del
  // TOML entero por accion; ver R19/PLAN2/RENDIMIENTO.md §4 item 7).
  std::vector<std::pair<std::string, int>> pares;
  pares.reserve(24 + g_f.size() * (std::size(kCamposPieza) + 1) + g_banderas.size() + g_obj.size() * 5 +
                g_bolas_fase.size() * 2);
  GuardarPiezasFase(pares);
  AgregarBanderas(pares, false);
  pares.emplace_back("tablero_b2_snap_fase", g_d.fase);
  pares.emplace_back("tablero_b2_snap_n", int(g_obj.size()));
  for (size_t i = 0; i < g_obj.size(); ++i) {
    const std::string k = "tablero_b2_snap_o" + std::to_string(i);
    pares.emplace_back(k + "_c", g_obj[i].casilla);
    pares.emplace_back(k + "_v", g_obj[i].visible ? 1 : 0);
    pares.emplace_back(k + "_e", g_obj[i].enterrado ? 1 : 0);
    pares.emplace_back(k + "_h", g_obj[i].hecho ? 1 : 0);
    pares.emplace_back(k + "_s", g_obj[i].colocado ? 1 : 0);
  }
  pares.emplace_back("tablero_b2_snap_suelo", 1);
  pares.emplace_back("tablero_b2_snap_bolas", g_bolas);
  pares.emplace_back("tablero_b2_snap_pend", g_bola_pend);
  pares.emplace_back("tablero_b2_snap_nb", int(g_bolas_fase.size()));
  for (size_t i = 0; i < g_bolas_fase.size(); ++i) {
    pares.emplace_back("tablero_b2_snap_bola" + std::to_string(i) + "_c", g_bolas_fase[i][0]);
    pares.emplace_back("tablero_b2_snap_bola" + std::to_string(i) + "_n", g_bolas_fase[i][1]);
  }
  pares.emplace_back("tablero_b2_snap_version", 1);   // tabla completa, objetos y Bolas incluidos (ultima clave)
  GuardarProgresoBatch(pares);
}
bool RestaurarEstadoFase() {
  if (g_d.fase < 0 || LeerProgreso("tablero_b2_snap_fase", -1) != g_d.fase) return false;
  if (LeerProgreso("tablero_b2_snap_n", -1) != int(g_obj.size())) return false;
  if (!LeerPiezasFase()) return false;   // no mezclar objetos guardados con fichas iniciales
  if (g_snap_piezas.size() == g_f.size()) {   // EU 0x2768F0/0x27D110: mismas piezas que al cerrar la accion
    g_f = g_snap_piezas;
    for (Ficha& f : g_f) {   // los campos de animacion/posicion en curso no cruzan la reanudacion
      f.punto = 0; f.punto_orden = 0; f.punto_t0 = -10; f.punto_dur = 0; f.corta = 0;
      f.t_mov = -10; f.t_giro = 0; f.t_dur = 0.35f; f.giro_obj_activo = false; f.giro_obj_t0 = -10;
      f.anim_b2 = -1; f.anim_estado = 0; f.anim_t0 = -10; f.brote_t = f.salida_t = -10;
      f.opac = 0; f.barras_vis = -1; f.vida_t0 = -1;
    }
  }
  std::vector<bool> ocupada(g_d.casillas.size(), false);
  const bool suelo_guardado = LeerProgreso("tablero_b2_snap_suelo", 0) == 1;
  for (size_t i = 0; i < g_obj.size(); ++i) {
    const std::string k = "tablero_b2_snap_o" + std::to_string(i);
    g_obj[i].casilla = LeerProgreso(k + "_c", g_obj[i].casilla);
    g_obj[i].visible = LeerProgreso(k + "_v", g_obj[i].visible ? 1 : 0) != 0;
    g_obj[i].enterrado = LeerProgreso(k + "_e", g_obj[i].enterrado ? 1 : 0) != 0;
    g_obj[i].hecho = LeerProgreso(k + "_h", g_obj[i].hecho ? 1 : 0) != 0;
    Objeto& o = g_obj[i];
    if (suelo_guardado && !o.hecho && !o.enterrado && o.casilla > 0 && size_t(o.casilla) < ocupada.size() &&
        !ocupada[size_t(o.casilla)] && LeerProgreso(k + "_s", 0) == 1) {
      o.colocado = true;
      ocupada[size_t(o.casilla)] = true;
    }
  }
  g_bolas = LeerProgreso("tablero_b2_snap_bolas", g_bolas);
  g_fusion_tablero = LeerProgreso("tablero_b2_snap_fusion", 0) != 0;
  g_bola_pend = LeerProgreso("tablero_b2_snap_pend", -1);   // SHENRON §3.1d: no perder una Bola cogida a media pose
  if (g_bola_pend >= 0) g_bola_pend_t = g_ahora;
  g_bolas_fase.clear();
  const int nbola = LeerProgreso("tablero_b2_snap_nb", 0);
  for (int i = 0; i < nbola && i < 16; ++i)
    g_bolas_fase.push_back({LeerProgreso("tablero_b2_snap_bola" + std::to_string(i) + "_c", 0),
                            LeerProgreso("tablero_b2_snap_bola" + std::to_string(i) + "_n", 0)});
  REXLOG_INFO("dbz3 tablero b2: fase {} reanudada: {} objetos, {} Bolas", g_d.fase + 1, g_obj.size(), g_bolas_fase.size());
  return true;
}
// R21 FLUJO: el original decide "partida nueva" frente a "continuar" mirando cRam00693a96 == -1
// (b2.c:194000-194010) y carga con FUN_00238870(3) (b2.c:190612-190662). El port no tiene escenas 5/6:
// la decision la toma hoy el llamador (pasarela_misiones.cpp:2882-2926); esta clave solo la hace explicita.
bool HayPartidaB2() {
  return LeerProgreso("tablero_b2_fase", 0) != kFaseB2Terminada && LeerProgreso("tablero_b2_partida", 0) != 0;
}
void MarcarPartidaB2() { if (!HayPartidaB2()) GuardarProgreso("tablero_b2_partida", 1); }
bool Condiciones(const std::vector<int>& r, size_t desde) {   // todas las banderas de r[desde..] como se piden
  for (size_t k = desde; k < r.size(); ++k)
    if (r[k] > 0 ? !Bandera(r[k]) : Bandera(-r[k])) return false;
  return true;
}
bool EnSuelo(const Objeto& o) { return o.colocado && !o.hecho; }
// 0x27CD40: añade por orden de T8 a casillas libres. Nunca retira objetos ya colocados.
void ColocarSuelo(const char* hito) {
  std::vector<bool> ocupada(g_d.casillas.size(), false);
  for (const Objeto& o : g_obj) if (EnSuelo(o)) ocupada[size_t(o.casilla)] = true;
  for (Objeto& o : g_obj) {
    if (o.hecho || o.enterrado || o.casilla <= 0 || size_t(o.casilla) >= ocupada.size() || ocupada[size_t(o.casilla)] ||
        (!o.visible && !Condiciones(o.banderas, 0))) continue;
    o.colocado = true;
    ocupada[size_t(o.casilla)] = true;
    if (std::getenv("DBZ3_TEST_B2_SUELO"))
      REXLOG_INFO("dbz3 tablero b2: suelo {} turno {}: T8 {} casilla {}", hito, g_turno, &o - g_obj.data(), o.casilla);
  }
}
Objeto* ObjetoSuelo(int casilla) {
  for (Objeto& o : g_obj) if (o.casilla == casilla && EnSuelo(o)) return &o;
  return nullptr;
}
// EU 0x27C090 FUN_0027c090 (primer enterrado de la casilla cuyas banderas se cumplen)
bool Escondido(const Objeto& o) { return !o.hecho && o.enterrado && Condiciones(o.banderas, 0); }
int BolaEn(int casilla) {
  for (size_t i = 0; i < g_bolas_fase.size(); ++i)
    if (g_bolas_fase[i][0] == casilla) return int(i);
  return -1;
}
float g_mensaje_t = -10;
// D_CLEAR: la ventana del CMN 402 tiene tres juegos de 8 piezas (entrar 0x33+3k, reposo 0x34+3k, salir 0x35+3k). El
// original las anima con FUN_0026EFC0/0x26ED50/0x26EB00 usando la duracion de cada pieza (FUN_00245C00). El cierre
// empieza en el cuadro en que se pulsa A: se pinta la salida y la ventana desaparece al acabar su duracion.
bool g_msg_cerrando = false;
float g_msg_cierre = -10;
int g_pend_j = -1, g_pend_r = -1;   // combate pendiente (fichas de g_f)
Ficha g_precombate_j, g_precombate_r;
bool g_precombate_fusion = false;
void FijarPrecombate() {
  g_precombate_j = g_f[size_t(g_pend_j)];
  g_precombate_r = g_f[size_t(g_pend_r)];
  g_precombate_fusion = g_fusion_tablero;
}
int g_com_rival_b2 = -1;   // orden 51: +0x18 del rival (0x699365); -1 = sin orden (ver ComRivalB2)
int g_ataque_rival_b2 = 0; // +0x10 del rival de la pieza (base 100 = normal; Kid Bu +10 de la IX): bonus sumado (ver AtaqueRivalB2)
int g_combate_fallos = 0;  // R1: pedidos de combate rechazados seguidos por el conector (ver CombateRechazado)
bool g_combate_forzado = false;   // prueba DBZ3_TEST_B2_COMBATE: el contacto no viene de una ficha que anduvo (sin tarjeta)
// 0x235930 espera al final del paso antes de ejecutar el T4 entre aliados.
struct LlegadaAliadaB2 {
  int pieza = -1, aliado = -1;
  float apartar = 0.f, fin = 0.f;
};
LlegadaAliadaB2 g_llegada_aliada;
int g_ult_mov = -1;    // la ultima pieza que anduvo por casillas (uGpffff88d4 en el original)
int g_pend_mov = -1;   // la ficha que se movio al contacto (uGpffff88d4: la camara la sigue, FUN_00235780/0x236420)
float g_pend_t = 0;
bool g_luchando = false;
// Recolocacion andando tras el combate (EU 0x2778F0 / EU 0x2779D0 + EU 0x278400): la pieza que entro en la casilla
// (hueco 1) anda desde el punto de contacto hasta el centro de su hueco; el turno no sigue hasta que llega (0x277470:
// ninguna pieza en el estado 5 de recolocacion; aqui, `punto_orden` = 100).
bool g_vuelta = false;
int g_vuelta_pend = -1;   // pieza que debe empezar la vuelta en el primer cuadro del tablero (g_ahora al dia)
// B2-P05: EU 0x2360B0 FUN_002360b0 estado 0 lanza el guion T5 (FUN_002960C0) y la
// tarea pasa a FUN_00238250, que espera a que acabe; solo despues vuelve al estado 1 (FUN_00277BB0, reaccion del perdedor)
// y al 2 (fuera del tablero / Goku sin vidas -> escena 10). El port lo hacia todo a la vez y, en la derrota, borraba el guion.
struct ResultadoPendiente {
  bool activo = false;
  int pj = -1, pr = -1, mv = -1, ganador = -1, vida = 0;
};
ResultadoPendiente g_res;
int g_cierre_modo = 0;   // B2-FX-02: cierre del selector de aliados en curso (1 Si, 2 No; ver CierreAliadosCuadros)
float g_cierre_t = 0;
int g_2contacto = -1;   // segundo rival en la casilla del ganador (EU 0x278320): se encadena al acabar la vuelta
// Radar del Dragon recogido (bit 1 de 0x6992DC: D_RADAR solo dibuja con el), marcador de abajo escondido con L1 (bit 8,
// 0x2700E0) y menu del tablero (triangulo/Start, ELF 0x2A35F0: "Salir" y "Reiniciar Mundo Dragon", cada uno con su Si/No
// de 0x2A2C90; 0 cerrado, 1 menu, 2 Si/No).
bool g_radar = false, g_hud_oculto = false;
// Cuando entro o salio cada parte del marcador (entradas y salidas animadas de DibHud) y cuando se dibujo por ultima vez
float g_hud_t = -10, g_radar_t = -10, g_rombo_t = -10, g_hud_visto = -10;
// B2-P07b parte 2 (dbz3_b2_tablero_2d_original): fase recien empezada; el marcador espera a que acaben los guiones del turno 1.
bool g_hud_espera = false;
float g_rombo_fin = -1;   // el rombo del turno viejo empezo su salida (anim 40) en este instante (0x237F70 estado 0: FUN_0026FDD0); -1 = no sale

bool g_radar_visto = false;
float g_bola_t = -10;   // D_DBGET: la Bola recien cogida (g_bola_n, 0..6) entra en la barra
int g_bola_n = -1;
int g_menu = 0, g_menu_sel = 0, g_yn_sel = 1;
float g_menu_t = 0;
// PUL-B2: tipo de la marca de FUN_00274880 (+0x8A del registro visual = +0x3A de la pieza, FUN_00277060): 4 = busqueda con algo,
// 5 = busqueda sin nada (FUN_00236ad0 caso 1); y la pieza que busca (la marca va en su registro visual).
int g_marca_tipo = 0, g_marca_pieza = -1;
int g_marca = -1, g_marca_icono = 0;   // "?!" o "!!" sobre una casilla
float g_marca_t = -10;
// Alfombra de Mr. Popo (alfombra de la casilla tipo 3). Original: al acabar el paso, FUN_00236830 caso 3 llama a
// FUN_00272DA0, que crea la tarea de la tabla 0x378F40 = animaciones 12, 13, 14 y 15 del CMN 397 (uRam00698DCC) y el
// sonido canal 3 id 0x0E; al acabar (caso 4) FUN_0027A370 recoloca la pieza (hueco libre con FUN_00278A30) y el caso 5
// espera hasta superar 0x18: 25 cuadros. El port hacia el salto instantaneo al pisar la casilla.
struct Alfombra {
  int i = -1, dest = 0;
  float t_mueve = 0, t_fin = 0;
  bool dende = false;
  float x = 0, y = 0;
};
Alfombra g_alf;
float DuracionAlfombra() {   // max de las duraciones de 12..15 (FUN_00245C00 = max(+0x20,+0x24))
  float d = 0;
  for (int k = 12; k <= 15 && k < int(g_d.life_ama.size()); ++k) d = std::max(d, g_d.life_ama[size_t(k)].dur);   // CMN 397
  return d > 0 ? d / 60.0f : 0.4f;   // sin el #AMA (otra ISO), el minimo del paso
}
float g_cam_x = 0, g_cam_y = 0, g_auto_t = 0;
int g_test_cam_casilla = -1;   // PRUEBA (DBZ3_TEST_B2_DENDE): la camara mira esa casilla hasta g_test_cam_hasta
float g_test_cam_hasta = 0;
// R2 "Display Status" ( EU 0x237790 FUN_00237790 / EU 0x237730 FUN_00237730 / EU 0x23B080 FUN_0023B080): la camara se libera y las
// flechas la desplazan 5 px por cuadro de 60 Hz (limitada a [0, mapa - pantalla]); R2 otra vez sale. R2 = RT en el port.
// `g_mantenidos` = botones mantenidos (lo rellena `Mantenidos`, que debe llamar el hub cada cuadro; sin el, cada pulsacion mueve 60 px).
bool g_vista = false;
uint16_t g_mantenidos = 0;
bool g_mantenidos_ok = false;
std::string g_iso_b2, g_loc_afs;   // de Cargar: para leer escenas en marcha
bool g_b2_pal = false;             // solo el disco medido; independiente de idioma y region del nucleo HD
// Opciones > Sonido nativo de B3 HD (US 82194A60 / EU 821938C0).
float GananciaNativaB2(bool musica) {
  auto* rt = rex::Runtime::instance();
  uint8_t* base = rt ? rt->virtual_membase() : nullptr;
  if (!base) return 1.0f;
  constexpr dbz3::GA partida = 0x824BA110;
  const uint32_t bits = REX_LOAD_U32(partida + (musica ? 0x2C0BC : 0x2C0C0));
  float nivel;
  std::memcpy(&nivel, &bits, sizeof nivel);
  return std::isfinite(nivel) && nivel >= 0 && nivel <= 1 ? nivel : 1.0f;
}
float VolumenB2(bool musica, float factor) {
  return dbz3::settings::AudioMute() ? 0.0f : float(dbz3::settings::MasterVolume()) * factor * GananciaNativaB2(musica);
}
constexpr uint64_t kAdxCierreSlot = 0x4232434945ull, kAdxDeseoSlot = 0x4232444553ull;
dbz3::iwsonido::Handle g_adx_deseo = 0;
auto AdxCierreB2(int entrada, uint64_t slot, bool musica, bool esperar = false) {
  dbz3::iwiop::ConfigurarSalidaLauncher();
  return MezclarAdxPs2(g_iso_b2, "ADX_US.AFS", entrada, GananciaNativaB2(musica), slot, esperar);
}
void PararVozDeseo() {
  auto& m = dbz3::iwsonido::Salida().Mezcla();
  if (g_adx_deseo) {
    m.Parar(g_adx_deseo);
    m.OlvidarFin(g_adx_deseo);
    g_adx_deseo = 0;
  }
}
// R20 dsFLUIDEZ_3: la ISO de B2 ya resuelta por Cargar. Antes, varias sondas llamadas desde el dibujo (mensajes,
// caras, Goku 3D, ficha 3D, Shenron) repetian BuscarJuego, que recorre la carpeta entera del juego, en pleno cuadro.
std::filesystem::path IsoB2() { return g_iso_b2.empty() ? BuscarJuego("budokai 2") : std::filesystem::path(g_iso_b2); }
// Musica del tablero (R7, ELF 0x2460D0/0x246190): la pista es la variable 0x6992DB que pone la orden 71 de los guiones
// (0x293700), no la fase; indice -> tabla .data 0x377E90 (u32 0x20000 | entrada de ADX_US.AFS). Medido en el ELF y en
// los 9 #YDW: fases I-IX empiezan con 0, 2, 1, 3, 4 (luego 7), 7, 6, 5, 8.
int g_musica = -1;
int PistaB2(int i) {
  // las 19 entradas de la tabla (0x377E90; la 20.a es 0)
  static const int kTabla[19] = {265, 266, 267, 268, 269, 270, 271, 272, 273, 274, 262, 1158, 1159, 1155, 1133,
                                 1160, 1134, 1156, 1148};
  return i >= 0 && i < 19 ? kTabla[i] : -1;
}

// Audio de eventos del tablero. El original los pide con FUN_00147420(0x694060,3,0) (corta el anterior) +
// FUN_00147260(3,0,id,0): el mismo "tipo 3" que buscar y los pasos (b2.c:189927 contacto id 7, 189789 marcador id 3 y
// 223825 cursor id 0), que R7 midio en el banco general DATA_<idioma> 142 (cuerpo) + 143 (IECS, 26 sonidos) y que el port
// ya usa en SonidoCanal3. Antes se pedia al cuerpo 185 con tipo 5 (una conjetura del runbook); se corrige al medido.
void SonidoCanal3(int id);
void SonidoEventoB2(const char* evento, int id) {
  if (g_iso_b2.empty() || id < 0 || id >= 26) return;
  REXLOG_INFO("dbz3 tablero b2: audio evento {}: canal 3 id {}", evento, id);
  SonidoCanal3(id);
}
// Conservar el banco historico por defecto; los eventos medidos pueden indicar su cuerpo nativo.
void SonidoCanal(int canal, int id, int cuerpo = 142) {
  if (g_iso_b2.empty() || g_loc_afs.empty()) return;
  const bool prueba = std::getenv("DBZ3_TEST_MUSICA") != nullptr;
  const float vol = VolumenB2(false, 0.7f);
  REXLOG_INFO("dbz3 tablero b2: audio canal {}: cuerpo {} id {}", canal, cuerpo, id);
  if (std::getenv("DBZ3_TEST_B2T_AUDIO"))
    REXLOG_INFO("dbz3 b2t: audio cuadro {:.3f} canal {} id {}", g_ahora * 60.0f, canal, id);
  OirSonidoPs2(g_iso_b2, g_loc_afs, cuerpo, id, canal, prueba ? 1.0f : vol, 0, prueba);
}
void SonidoCanal3(int id) { SonidoCanal(3, id); }
// EU 0x2463D0 FUN_002463d0 (sonido por el canal 3 con su envoltorio FUN_00147260)
void SonidoBuscarB2(const Ficha& f) {
  // SLES_518.39: la busqueda con Cuadrado va por 0x236AD0 (0x2777C0 -> 0x277AF0 -> 0x277860),
  // no por el estado 3 de 0x277D40/0x275BE0. Este ultimo arranca al recargar el tablero con 0x3A45C8 != 0.
  // No reproducir el 0x15 de ese bucle en la busqueda normal. Conservar el comportamiento previo en otros discos.
  if (!g_b2_pal && f.c == kGoku) ProgramarSonido(g_ahora + 37.0f / 60.0f, 21);
}

// PAL 0x234BA0: el vencedor entra en la pose 3 al recargar tras el combate (0x238870 modo 1/2).
// 0x277D40 / 0x275BE0: Goku pide el sonido al entrar y en hasta dos vueltas del clip 6 de CMN 336.
void SonidoRecargaCombateB2(float t) {
  auto& r = g_recarga_combate;
  if (r.ficha < 0) return;
  if (g_estado != kJuego || size_t(r.ficha) >= g_f.size() || g_f[size_t(r.ficha)].anim_estado != 3 ||
      !REXCVAR_GET(dbz3_b2_audio_fiel)) {
    r = {};
    return;
  }
  if (r.inicio < 0) r.inicio = t;
  // El acumulador float del EE llega a 60 unidades en 51 campos PAL; la tarea de 37 unidades tarda 31.
  constexpr float kVuelta = 51.0f / 50.0f, kRetardo = 31.0f / 50.0f;
  while (r.siguiente < 3 && t >= r.inicio + float(r.siguiente) * kVuelta) {
    const float peticion = r.inicio + float(r.siguiente) * kVuelta;
    ProgramarSonido(peticion + kRetardo, 0x15);
    if (std::getenv("DBZ3_TEST_B2T_AUDIO"))
      REXLOG_INFO("dbz3 tablero b2: audio recarga postcombate, Goku peticion {} canal 3 id 21", r.siguiente + 1);
    ++r.siguiente;
  }
  if (r.siguiente == 3) r = {};
}
// FUN_00275EB0 (b2.c:221250-221299) emite por canal 3: Goku id 5 en los cuadros 5 y 23 (flag +0x46 evita repeticiones),
// el resto id 6 al superar 13. El mismo recurso de paso se conserva para cualquier longitud del recorrido.
// 275EB0: al terminar el giro +0x0E arranca en 1. Goku avanza
// en cada llamada, las cartas solo con 14 < reloj de pose < 38.
// CMN 334/1 dura 48 unidades: a 1,2 por campo son 40 llamadas.
bool PasoPal50(const Ficha& f) {
  return f.c != kSaibaman && REXCVAR_GET(dbz3_b2_paso_pal_50) && REXCVAR_GET(dbz3_b2_paso_4px);
}
// FUN_002762B0: sumar 1,2 con truncamiento EE y reiniciar a cero
// al alcanzar la duracion. El sobrante no pasa al bucle siguiente.
int CamposPal(float duracion) {
  float t = 0;
  int n = 0;
  do {
    t = dbz3::b2caja::Chop(double(t) + double(1.2f));
    ++n;
  } while (t < duracion && n < 4096);
  return n;
}
float TiempoClipB2(float s, int duracion) {
  const float d = float(std::max(1, duracion));
  if (!g_b2_pal) return std::fmod(std::max(0.f, s), d / 60.f);
  const float campo = std::fmod(std::max(0.f, s) * 50.f, float(CamposPal(d)));
  return std::min(campo * 1.2f, d - 1.f) / 60.f;
}
float ContadorPasoPal(bool goku, float campos, float delta = 1.2f, float duracion = 48.f) {
  if (campos < 0) return 0;
  if (goku) return 2 + campos;
  // 0x275EB0 comprueba el reloj *anterior* a 0x2762B0. En PAL son
  // las llamadas 12..31 de cada 40. En modo de 60 Hz son 15..37 de 48.
  const float largo = float(CamposPal(duracion));
  const float inicio = std::floor(14.f / delta);
  const float pasos = std::ceil(38.f / delta) - 1.f - inicio;
  const float ciclos = std::floor(campos / largo);
  return 1.f + ciclos * pasos + std::clamp(campos - ciclos * largo - inicio, 0.f, pasos);
}
float DuracionPasoPal(bool goku, int pasos) {
  // 273630 finaliza al rebasar la distancia. La carta acaba su clip.
  return (goku ? float(std::max(1, pasos - 1)) : float(CamposPal(48)) * std::max(1.f, std::ceil((pasos - 1) / 20.f))) / 50.f;
}

void SonidosPasosB2(float anterior, float ahora) {
  static bool informado = false;
  if (REXCVAR_GET(dbz3_b2_pasos_estrictos) && !informado) {
    REXLOG_INFO("dbz3 tablero b2: pasos estrictos activos (frontera >13; reloj pendiente de validar)");
    informado = true;
  }
  if (anterior < 0 || ahora < anterior) return;
  for (const Ficha& f : g_f) {
    if (f.fuera || f.oculta || (f.desde == f.casilla && !(f.punto == 1 && f.pasos_contacto))) continue;
    const float inicio = f.t_mov + f.t_giro;
    auto cruce = [&](float cuadro, int id, bool estricto = false) {
      const float cuando = inicio + cuadro / 60.0f;
      const bool cruzado = estricto ? anterior <= cuando && cuando < ahora : anterior < cuando && cuando <= ahora;
      if (cuadro / 60.0f < f.t_dur && cruzado) SonidoCanal3(id);
    };
    if (PasoPal50(f) && f.c != kGoku) {
      const float largo = float(CamposPal(48));
      const int ciclo = std::max(0, int((anterior - inicio) * 50.f / largo));
      for (int j = ciclo; j * largo < f.t_dur * 50.f && j * largo <= (ahora - inicio) * 50.f; ++j)
        cruce((j * largo + 11.f) * 1.2f, 6);
    } else if (f.c == kGoku) {
      if (PasoPal50(f)) {
        const float largo = float(CamposPal(36));
        for (int j = std::max(0, int((anterior - inicio)*50.f / largo)); j*largo < f.t_dur*50.f &&
             j*largo <= (ahora - inicio)*50.f; ++j) {
          cruce((j*largo + 5.f)*1.2f, 5);
          cruce((j*largo + 20.f)*1.2f, 5);
        }
      } else {
        cruce(5.f, 5);
        cruce(23.f, 5);
      }
    } else {
      // FUN_00275EB0: 13 < cuadro, no 13 <= cuadro. Mantener el comportamiento anterior con el ajuste apagado.
      cruce(13, 6, REXCVAR_GET(dbz3_b2_pasos_estrictos));
    }
  }
}

// FUN_0029EDD0 (resumen con menos de 7 Bolas): ranking de aliados. Indice 0..13 = cadena de FUN_0027A4F0 / b2.c:188573.
// 0x6992E0: ganador aliado; 0x6992EE: perdedor aliado. 0x6992DE: aliados incorporados.
constexpr int kRankPers[14] = {0, 6, 4, 7, 28, 26, 27, 3, 5, 35, 24, 33, 21, 8};
int RankIdx(int c) {
  for (int i = 0; i < 14; ++i)
    if (kRankPers[i] == c) return i;
  return -1;
}
int RankLeer(const char* p, int i) { return LeerProgreso(std::string("tablero_b2_rk_") + p + std::to_string(i), 0); }
void RankIncorporar(const Ficha& f) {
  const int i = f.jugador ? RankIdx(f.c) : -1;
  if (i < 0) return;
  const int m = LeerProgreso("tablero_b2_rk_m", 0);
  if (m >> i & 1) return;
  GuardarProgreso("tablero_b2_rk_m", m | (1 << i));
  if (std::getenv("DBZ3_TEST_B2_RANK"))
    REXLOG_INFO("dbz3 tablero b2: ranking incorpora pieza {} personaje {}: {} victorias, {} derrotas", f.n, f.c,
                RankLeer("a", i), RankLeer("b", i));
}
void RankContar(const Ficha& ficha, bool gana) {
  const int i = ficha.jugador ? RankIdx(ficha.c) : -1;   // 0x278B00 comprueba bando, no el personaje
  if (i < 0) return;
  const char* p = gana ? "a" : "b";
  const int n = (RankLeer(p, i) + 1) & 255;
  GuardarProgreso(std::string("tablero_b2_rk_") + p + std::to_string(i), n);
  if (std::getenv("DBZ3_TEST_B2_RANK"))
    REXLOG_INFO("dbz3 tablero b2: ranking retorno pieza {} personaje {}: {} {}", ficha.n, ficha.c,
                gana ? "victorias" : "derrotas", n);
}
void RankReset() {
  for (int i = 0; i < 14; ++i) {
    GuardarProgreso("tablero_b2_rk_a" + std::to_string(i), 0);
    GuardarProgreso("tablero_b2_rk_b" + std::to_string(i), 0);
  }
  GuardarProgreso("tablero_b2_rk_m", 0);
}
// Cabeza de la ordenacion de 0x29EDD0 (suma desc., luego 0x6992E0 desc.): el desempate compara con el 0x6992E0 del primero
// de la lista (pbVar12 no se actualiza tras un intercambio, b2.c:244282/244300).
int RankLider() {
  const int m = LeerProgreso("tablero_b2_rk_m", 0) | 1;
  int h = -1, e0 = 0, sh = 0;
  for (int i = 0; i < 14; ++i) {
    if (!(m >> i & 1)) continue;
    const int s = RankLeer("a", i) + RankLeer("b", i);
    if (h < 0) { h = i; e0 = RankLeer("a", i); sh = s; continue; }
    if (sh < s) { h = i; sh = s; }
    else if (sh == s && e0 < RankLeer("a", i)) h = i;
  }
  return h;
}
// Grupo de capsula del final con menos de 7 Bolas: tabla 0x37A7D8 (3 clases de lider), b2.c:244335-244368.
int RankGrupo(int bolas, int lider) {
  static constexpr int kClase[3][6] = {{0, 4, 5, 10, -1, -1}, {7, 6, 8, 1, 9, 14}, {2, 3, 13, 12, 11, -1}};
  int n = 0;
  for (int b = 0; b < 7; ++b) n += bolas >> b & 1;
  int clase = -1;
  for (int k = 0; k < 3 && clase < 0; ++k)
    for (int x : kClase[k]) {
      if (x < 0) break;
      if (x == lider) { clase = k; break; }
    }
  if (clase < 0 || n < 2) return 1;
  if (n < 5) return clase + 0x21;
  if (n < 7) return clase + 0x24;
  return 1;
}

struct RankFilaResumen {
  int indice, a, b;
  int Total() const { return a + b; }
};
// FUN_0029EDD0: comparar empates con la A original de cada pasada, incluso despues de intercambiar.
void OrdenarRankResumen(std::vector<RankFilaResumen>& filas) {
  for (size_t i = 0; i + 1 < filas.size(); ++i) {
    const int a_ini = filas[i].a;
    for (size_t j = i + 1; j < filas.size(); ++j) {
      if (filas[i].Total() < filas[j].Total() || (filas[i].Total() == filas[j].Total() && a_ini < filas[j].a))
        std::swap(filas[i], filas[j]);
    }
  }
}

std::vector<RankFilaResumen> LeerRankResumen() {
  std::vector<RankFilaResumen> filas;
  const unsigned m = unsigned(LeerProgreso("tablero_b2_rk_m", 0)) | 1u;
  for (int i = 0; i < 14; ++i)
    if (m >> i & 1u) filas.push_back({i, RankLeer("a", i) & 255, RankLeer("b", i) & 255});
  OrdenarRankResumen(filas);
  return filas;
}

std::vector<RankFilaResumen> g_rank_epilogo;
int g_lider_epilogo = -1;

void CerrarCampanaB2() {
  // 0x294510: invalida el guardado antes de la escena 11. Mantener los datos del resultado solo en RAM.
  g_lider_epilogo = RankLider();
  g_rank_epilogo = LeerRankResumen();
  std::vector<std::pair<std::string, int>> pares = {
      {"tablero_b2_fase", kFaseB2Terminada}, {"tablero_b2_partida", 0}, {"tablero_b2_bolas", 0},
      {"tablero_b2_rk_m", 0}, {"tablero_b2_snap_version", 0}, {"tablero_b2_snap_fase", -1},
      {"tablero_b2_snap_n", 0}, {"tablero_b2_snap_nb", 0}, {"tablero_b2_snap_nbus", 0}};
  AgregarBanderas(pares, true);
  for (int i = 0; i < 14; ++i) {
    pares.emplace_back("tablero_b2_rk_a" + std::to_string(i), 0);
    pares.emplace_back("tablero_b2_rk_b" + std::to_string(i), 0);
  }
  GuardarProgresoBatch(pares);
  g_snap_piezas.clear();
  g_bola_pend = -1;
  REXLOG_INFO("dbz3 tablero b2: campaña cerrada antes del epílogo (fase guardada 0xFF)");
}

void DarCapsulaB3(int c, bool solo_si_falta = false);   // abajo (inventario de capsulas de la partida)
void VarianteGoku();        // orden 82 (abajo): Goku del tablero con CMN 339/340
bool g_msg_aviso = false;   // B2-07: el texto vino de Aviso() (invencion del port, oculta sin dbz3_b2_avisos)
void Aviso(const std::string& m, int icono = -1) {
  g_msg = m;
  g_msg_aviso = true;
  g_msg_icono = icono;
  g_msg_t = g_ahora;
  REXLOG_INFO("dbz3 tablero b2: {}", m);
}
std::string NombreDeC(int c) {
  // DS23: los personajes sin modelo en B3 muestran el nombre de la tabla del ELF de B2 (c 13/14/37/39/42-52).
  if (SoloB2(c)) {
    const std::string& n = NombreB2(c);
    if (!n.empty()) return n;
  }
  const int id = B2aB3(c);
  return id >= 0 ? NombreDe(id) : "#" + std::to_string(c);
}
std::string Nombre(const Ficha& f) { return NombreDeC(f.c); }

// Inventario verificable de recursos (carril hyI_ASSETS_INVENTARIO). Solo con DBZ3_TEST_B2_INVENTARIO=1.
// El AFS no tiene tabla de nombres: se acredita entrada + magia de contenido, nunca un "hash".
static const char* MagiaB2(const std::vector<uint8_t>& e) {
  if (e.size() >= 4 && !std::memcmp(e.data(), "#YDW", 4)) return "#YDW";
  if (e.size() >= 4 && !std::memcmp(e.data(), "#AMT", 4)) return "#AMT";
  if (e.size() >= 4 && !std::memcmp(e.data(), "#AMA", 4)) return "#AMA";
  if (e.size() >= 4 && !std::memcmp(e.data(), "#SPX", 4)) return "#SPX";
  if (e.size() >= 4 && !std::memcmp(e.data(), "#SKA", 4)) return "#SKA";
  return "?";
}
static void TrazaEntrada(AfsPs2& afs, size_t entrada, const char* etiqueta) {
  const std::vector<uint8_t> e = afs.Entrada(entrada);
  const char* mg = MagiaB2(e);
  REXLOG_INFO("dbz3 b2 inv: {} entrada {} {} bytes magia {} tex/spr {}", etiqueta, entrada, e.size(), mg,
              std::strcmp(mg, "#AMT") == 0 ? CuantasAmt(e) : -1);
}
void VolcarInventarioB2(const Datos& d, const std::filesystem::path& iso, const std::string& loc);
// ---- Lectura de la ISO ----
bool Cargar(int fase) {
  if (g_d.fase == fase) return true;
  g_ahora_prev = -1.0f;   // R20 dsFLUIDEZ_3: fase nueva del tablero: el clamp de reloj empieza de cero
  const auto iso = BuscarJuego("budokai 2");
  AfsPs2 cmn;
  if (iso.empty() || !cmn.Abrir(iso, "DATA_CMN.AFS")) {
    REXLOG_WARN("dbz3 tablero b2: sin ISO de Budokai 2 ({})", iso.string());
    return false;
  }
  const std::vector<uint8_t> y = cmn.Entrada(387 + size_t(fase));
  auto u32 = [&](size_t o) -> uint32_t {
    return o + 4 <= y.size() ? y[o] | y[o + 1] << 8 | y[o + 2] << 16 | uint32_t(y[o + 3]) << 24 : 0;
  };
  auto u16 = [&](size_t o) -> int { return o + 2 <= y.size() ? y[o] | y[o + 1] << 8 : 0; };
  auto f32 = [&](size_t o) {
    float v = 0;
    if (o + 4 <= y.size()) std::memcpy(&v, &y[o], 4);
    return v;
  };
  const uint32_t n1 = u32(0x20), o1 = u32(0x24), n2 = u32(0x28), o2 = u32(0x2C), n8 = u32(0x58), o8 = u32(0x5C);
  if (y.size() < 0x70 || std::memcmp(y.data(), "#YDW", 4) != 0 || n1 < 3 || n1 > 128 || n2 > 128 ||
      size_t(o1) + 52 * n1 > y.size() || size_t(o2) + 40 * n2 > y.size() || size_t(o8) + 4 * n8 > y.size()) {
    REXLOG_WARN("dbz3 tablero b2: #YDW {} no valido", 387 + fase);
    return false;
  }
  Datos d;
  d.fase = fase;
  d.ancho = float(u32(0x0C));
  d.alto = float(u32(0x10));
  d.cols = std::max(1, int((u32(0x14) + 255u) / 256u));   // A4: ceil/256 (FUN_00239D70, b2.c:191258-191276)
  for (int k = 0, cuantas = u16(0x1C); k < cuantas && k < 960 && 0xB0 + size_t(k) < y.size(); ++k)
    d.band_ini.push_back(y[0xB0 + size_t(k)]);
  for (uint32_t k = 0; k < n1; ++k) {
    const size_t o = o1 + 52 * size_t(k);
    Casilla c;
    c.x = f32(o);
    c.y = f32(o + 4);
    for (int j = 0; j < 4; ++j) c.vec[j] = u16(o + 8 + 2 * j) < int(n1) ? u16(o + 8 + 2 * j) : 0;
    c.tipo = int(u32(o + 0x10));
    c.destino = int(u32(o + 0x14)) < int(n1) ? int(u32(o + 0x14)) : 0;
    c.escenario = y[o + 0x18];
    c.condicion = y[o + 0x19];
    c.musica = y[o + 0x1F];   // M4: la pista del combate de la casilla (ver PistaCombateB2)
    c.lucha = y[o + 0x1C] == 0x0A;
    d.casillas.push_back(c);
  }
  for (uint32_t p = 1; p < n2; ++p) {
    const size_t o = o2 + 40 * size_t(p);
    Ficha f;
    // EU 0x279030 FUN_00279030 (personaje de la pieza: +4 del registro 0x69B7A0 + 0x24 n)
    f.c = y[o];
    f.idx = y[o + 1];
    f.bando = y[o + 2];
    f.barras_max = std::max(1, int(y[o + 0xB]));
    f.barras = std::clamp(int(y[o + 6]), 1, f.barras_max);
    f.vida_max = u16(o + 0xC) > 0 ? u16(o + 0xC) : 3000;
    // +0x10/+0x12: ataque y defensa del registro T2, absolutos con 100 = normal (Kid Bu 100 -> 110/120/130 con las
    // ordenes 35/83 de la IX; fase VI piezas 14-16 a 120/90). El consumidor los pasa a bonus sobre 100.
    f.ataque = u16(o + 0x10) > 0 ? u16(o + 0x10) : 100;
    f.defensa = u16(o + 0x12) > 0 ? u16(o + 0x12) : 100;
    f.casilla = u16(o + 0x14);
    f.n = int(p);
    // +3/+4: tipo de movimiento inicial y su dato (ELF 0x2791A0 los copia a +0x1C/+0x1D, los mismos que cambia la orden 50)
    f.mov = y[o + 3] <= 8 ? y[o + 3] : 0;
    f.mov_p = y[o + 4];
    // EU 0x2791A0 FUN_002791a0: +5 del T2 -> +0x18 del registro (COM inicial); +8 -> +0x19 (forma inicial).
    // El COM de la pieza no es un estado de dibujo: la orden 51 lo cambia despues y el combate usa el +0x18.
    f.estado0 = y[o + 5];   // se conserva solo para el volcado de pruebas
    f.com_b2 = y[o + 5];    // +0x18: COM inicial de la pieza (FUN_002791a0 b2.c:223455)
    if (y[o + 8] > 0) f.forma_b2 = y[o + 8];   // +8 -> +0x19: forma inicial; 0 = la de por defecto de B3
    f.modo = y[o + 7];      // Saibaman: +0x07 del registro T2 (40 B), copiado a +0x1E por FUN_002791a0
                             // (b2.c:223478); elige su fila de sprites del #AMA (FUN_002762b0 b2.c:221416).
                             // La cambia la orden 56 (FUN_00276cd0 b2.c:221735). Antes se leia +0x2F, 7 bytes
                             // dentro del registro siguiente: los colores de fase IV/IX salian desplazados.
    if (f.c == 40) f.forma_b2 = 1000;   // Kibitoshin = Kaio-shin de B3 en su forma 1 (capsula 197; N100): marca para FormaTableroB3Impl
    if (f.casilla <= 0 || f.casilla >= int(n1)) continue;
    f.desde = f.casilla;
    d.piezas.push_back(f);
  }
  // DS23: la tabla kB2aB3 cubre los 53 personajes de B2 (0-52). Los que no tienen modelo en B3 usan el donante que
  // marca la tabla y conservan su nombre del ELF (SoloB2/NombreB2); aqui solo se avisa si el dato del #YDW trae un ID
  // fuera de la tabla (fichero alterado), que es el unico caso sin nombre ni combate.
  for (const Ficha& f : d.piezas) {
    if (f.c == kSaibaman || B2aB3(f.c) >= 0) continue;
    bool repetido = false;
    for (const Ficha& q : d.piezas) {
      if (&q == &f) break;
      if (q.c == f.c) repetido = true;
    }
    if (repetido) continue;
    REXLOG_WARN("dbz3 tablero b2: personaje B2 c={} (fase {}) fuera de la tabla 0-{}: sin nombre, retrato ni combate",
                f.c, fase + 1, kB2Personajes - 1);
  }
  for (uint32_t i = 0; i < n8; ++i) {
    const size_t p = u32(o8 + 4 * size_t(i));
    if (p + 12 > y.size()) continue;
    Objeto ob;
    ob.casilla = u16(p);
    ob.enterrado = y[p + 2] != 0;
    ob.visible = y[p + 3] != 0;
    ob.tipo = y[p + 4];
    ob.valor = y[p + 5];
    for (uint32_t b = 0; b < u32(p + 8) && b < 16 && p + 16 + 4 * size_t(b) <= y.size(); ++b)
      ob.banderas.push_back(int32_t(u32(p + 12 + 4 * size_t(b))));
    if (ob.casilla <= 0 || ob.casilla >= int(n1)) continue;
    d.objetos.push_back(ob);
  }
  {   // scripts (T3 disparadores y T6 ordenes)
    const uint32_t n3 = u32(0x30), o3 = u32(0x34), n6 = u32(0x48), o6 = u32(0x4C);
    for (uint32_t i = 0; i < n3 && i < 4096; ++i) {
      const size_t q = u32(o3 + 4 * size_t(i));
      std::vector<int> r(5, 0);
      for (int k = 0; k < 5 && q + 20 <= y.size(); ++k) r[size_t(k)] = int32_t(u32(q + 4 * size_t(k)));
      for (int k = 0; k < r[4] && k < 16 && q + 24 + 4 * size_t(k) <= y.size(); ++k)
        r.push_back(int32_t(u32(q + 20 + 4 * size_t(k))));
      d.t3.push_back(std::move(r));
    }
    const uint32_t n4 = u32(0x38), o4 = u32(0x3C);
    for (uint32_t i = 0; i < n4 && i < 4096; ++i) {
      const size_t q = u32(o4 + 4 * size_t(i));
      if (q + 28 > y.size()) continue;
      std::vector<int> r;
      for (int k = 0; k < 7; ++k) r.push_back(int32_t(u32(q + 4 * size_t(k))));
      for (int k = 0; k < r[6] && k < 16 && q + 28 + 4 * size_t(k) + 4 <= y.size(); ++k)
        r.push_back(int32_t(u32(q + 28 + 4 * size_t(k))));
      d.t4.push_back(std::move(r));
    }
    const uint32_t n5 = u32(0x40), o5 = u32(0x44);
    for (uint32_t i = 0; i < n5 && i < 4096; ++i) {
      const size_t q = u32(o5 + 4 * size_t(i));
      if (q + 16 > y.size()) continue;
      std::vector<int> r;
      for (int k = 0; k < 4; ++k) r.push_back(int32_t(u32(q + 4 * size_t(k))));
      for (int k = 0; k < r[3] && k < 16 && q + 16 + 4 * size_t(k) + 4 <= y.size(); ++k)
        r.push_back(int32_t(u32(q + 16 + 4 * size_t(k))));
      d.t5.push_back(std::move(r));
    }
    for (uint32_t i = 0; i < n6 && i < 4096; ++i) {
      const size_t q = u32(o6 + 4 * size_t(i));
      std::vector<std::array<int, 6>> g;
      const uint32_t cuantas = q + 4 <= y.size() ? u32(q) : 0;
      for (uint32_t c = 0; c < cuantas && c < 256 && q + 4 + 24 * (size_t(c) + 1) <= y.size(); ++c) {
        std::array<int, 6> o{};
        for (int k = 0; k < 6; ++k) o[size_t(k)] = int32_t(u32(q + 4 + 24 * size_t(c) + 4 * size_t(k)));
        g.push_back(o);
      }
      for (const auto& o : g)
        if (o[1] == 71 && d.musica0 < 0) d.musica0 = o[2];
      d.guiones.push_back(std::move(g));
    }
  }
  const uint32_t n7 = u32(0x50), o7 = u32(0x54);
  for (uint32_t i = 0; i < n7 && size_t(o7) + 4 * (size_t(i) + 1) <= y.size(); ++i) {
    const size_t p = u32(o7 + 4 * size_t(i));
    if (p + 16 > y.size()) continue;
    const int tipo = int(u32(p + 4));
    if (tipo < 0 || tipo > 4) continue;   // 0 animado, 1 grupo, 2 fijo, 3 fijo, 4 capa de fondo
    Datos::Adorno ad{int(u32(p)), tipo, f32(p + 8), f32(p + 12), {}};
    const uint32_t nc = p + 0x14 <= y.size() ? u32(p + 0x10) : 0;   // EU 0x238AF0 FUN_00238af0: lista de banderas de cada adorno
    for (uint32_t c = 0; c < nc && c < 16 && p + 0x14 + 4 * size_t(c) + 4 <= y.size(); ++c) ad.conds.push_back(int(u32(p + 0x14 + 4 * size_t(c))));
    if (!ad.conds.empty()) REXLOG_INFO("dbz3 tablero b2: adorno {} (tipo {}) con {} banderas, la primera {}", ad.obj, ad.tipo, ad.conds.size(), ad.conds[0]);
    d.colocados.push_back(std::move(ad));
  }
  // H02: diagnostico para medir el z-order de las capas T7 (no cambia el orden de dibujo). z = 0 es antes del mapa
  // (tipo 4) y z = 1 despues del mapa y antes de caminos y fichas (tipos 0-3); la x/y es la del registro del #YDW.
  for (const auto& ad : d.colocados) {
    if (ad.tipo != 1 && ad.tipo != 4) continue;
    REXLOG_INFO("dbz3_b2_t7 tipo={} obj={} z={} x={:.0f} y={:.0f} fase={}", ad.tipo, ad.obj, ad.tipo == 4 ? 0 : 1,
                ad.x, ad.y, fase + 1);
  }
  auto amt = [&](AfsPs2& afs, size_t k, std::vector<Imagen>& out) {
    const std::vector<uint8_t> e = afs.Entrada(k);
    for (int j = 0; j < std::min(CuantasAmt(e), 64); ++j) out.push_back(TexturaAmt(e, j));
  };
  amt(cmn, 346 + 5 * size_t(fase), d.mapa);
  amt(cmn, 342 + 5 * size_t(fase), d.fichas);
  amt(cmn, 345 + 5 * size_t(fase), d.adornos);
  // #AMA: 344+5k recortes de los adornos; 343+5k ventanas de mensaje de la fase (orden 38 de los scripts)
  auto leer_ama = [&](size_t k, std::vector<Datos::Sprite>& out) {
    const std::vector<uint8_t> am = cmn.Entrada(k);
    auto a32 = [&](size_t o) -> uint32_t {
      return o + 4 <= am.size() ? am[o] | am[o + 1] << 8 | am[o + 2] << 16 | uint32_t(am[o + 3]) << 24 : 0;
    };
    auto af = [&](size_t o) {
      float v = 0;
      if (o + 4 <= am.size()) std::memcpy(&v, &am[o], 4);
      return v;
    };
    if (am.size() < 0x10 || std::memcmp(am.data(), "#AMA", 4) != 0) return;
    for (uint32_t i = 0; i < a32(8) && size_t(a32(12)) + 0x40 * (size_t(i) + 1) <= am.size(); ++i) {
      const size_t o = a32(12) + 0x40 * size_t(i), q = a32(o + 0x3C);
      Datos::Sprite sp{-1, 0, 0, 0, 0, af(o), af(o + 4), af(o + 0x10) + 1, af(o + 0x14) + 1};
      if (a32(o + 0x38) > 0 && q + 0x30 <= am.size()) {
        sp.tex = int(a32(q + 4));
        sp.u0 = af(q + 0x20);
        sp.v0 = af(q + 0x24);
        sp.u1 = af(q + 0x28) + 1;
        sp.v1 = af(q + 0x2C) + 1;
      }
      const uint32_t nb = a32(o + 0x38);
      if (nb < 256 && q <= am.size() && size_t(nb) <= (am.size() - q) / 0x30) {
        for (uint32_t j = 0; j < nb; ++j) {
          const size_t b = q + 0x30 * size_t(j);
          sp.recortes.push_back({float(a32(b)), int32_t(a32(b + 4)), af(b + 0x20), af(b + 0x24),
                                 af(b + 0x28) + 1, af(b + 0x2C) + 1, af(b + 0x10), af(b + 0x14), af(b + 0x18), af(b + 0x1C)});
          sp.recortes.back().col = a32(b + 0xC);
          sp.recortes.back().gs = a32(b + 8);
        }
      }
      const uint32_t na = a32(o + 0x30), oa = a32(o + 0x34);
      if (na > 0 && na < 256 && oa + 0x20 * size_t(na) <= am.size()) {
        sp.px = af(oa + 0x20 * (size_t(na) - 1) + 0x10);
        sp.py = af(oa + 0x20 * (size_t(na) - 1) + 0x14);
        sp.ex = af(oa + 0x20 * (size_t(na) - 1) + 4);
        sp.ey = af(oa + 0x20 * (size_t(na) - 1) + 8);
        for (uint32_t c = 0; c < na; ++c) {
          const size_t q2 = oa + 0x20 * size_t(c);
          sp.claves.push_back({float(a32(q2)), af(q2 + 0x10), af(q2 + 0x14), af(q2 + 0x1C), af(q2 + 4), af(q2 + 8), af(q2 + 0xC), af(q2 + 0x18)});
        }
      }
      auto num = [&](size_t q) {   // float o entero, segun venga
        const float f = af(q);
        return f >= 0.5f && f < 100000.0f ? f : float(a32(q) < 100000 ? a32(q) : 0);
      };
      sp.dur_a = num(o + 0x20);
      sp.dur = std::max(sp.dur_a, num(o + 0x24));
      sp.dur_b = num(o + 0x24);
      sp.flags_b = a32(o + 0x28);
      out.push_back(sp);
    }
  };
  leer_ama(344 + 5 * size_t(fase), d.sprites);
  leer_ama(343 + 5 * size_t(fase), d.textos);
  const std::string lc = T::LangCode();
  AfsPs2 loc;
  const std::string pedido = lc == "es" ? "DATA_SP.AFS" : lc == "fr" ? "DATA_FR.AFS" : lc == "it" ? "DATA_IT.AFS"
                                  : lc == "de" ? "DATA_DU.AFS" : "DATA_UK.AFS";
  std::string localizado = pedido;
  if (!loc.Abrir(iso, pedido)) {
    localizado = "DATA_UK.AFS";
    if (pedido == localizado || !loc.Abrir(iso, localizado)) localizado.clear();
  }
  if (localizado != pedido)
    REXLOG_INFO("dbz3 tablero b2: idioma solicitado {}, efectivo {}", pedido, localizado.empty() ? "ninguno" : localizado);
  amt(loc, 146 + size_t(fase), d.loc);
  amt(loc, 184, d.aliados);
  // Barra de ayuda del tablero y de la tarjeta "Battle!": el original pinta tiras ya compuestas (texto + boton) de
  // DATA_<idioma> 1145 (FUN_002a81a0, b2.c:248596: FUN_0012d100(0x10479) = entrada 1145). No se redibuja con fuente.
  amt(loc, 1145, d.ayuda);
  amt(loc, 1147, d.zenie);
  leer_ama(930, d.zenie_ama);
  leer_ama(399, d.aliados_ama);
  amt(cmn, 791, d.mpt_texturas);
  leer_ama(790, d.mpt_ama);
  amt(loc, 190, d.tarjeta);
  amt(loc, 189, d.tarjeta_cond);
  leer_ama(408, d.tarjeta_ama);
  leer_ama(410, d.tarjeta_cond_ama);
  leer_ama(396, d.intro_ama);   // FUN_002a5fb0 (b2.c:247478): FUN_0012d100(0x18c) + (0x1009b)
  if (!g_iso_b2.empty() && g_iso_b2 != iso.string()) LimpiarCachesIso(iso.string());   // otra copia de B2
  const std::string serie = SeriePs2(iso);
  g_b2_pal = serie == "sles_518.39";
  REXLOG_INFO("dbz3 tablero b2: disco {} (perfil {})", serie, g_b2_pal ? "PAL" : "base");
  g_iso_b2 = iso.string();
  g_loc_afs = std::move(localizado);
  // Deseos de Shenron, en el orden de sus archivos: 540 (#0 "Portal de la nave de Babidi", trajes de Bulma), 539
  // (fusion y Pothala) y 538 ("Avance" de cada personaje).
  amt(loc, 540, d.deseos);
  amt(loc, 539, d.deseos);
  amt(loc, 538, d.deseos);
  amt(loc, 537, d.shen_frases);   // "Te concedere un deseo.", "Si, eso es aceptable.", ..., "Ahora debo irme..."
  amt(loc, 535, d.shen_frases);   // #6: "Tu, que has reunido las 7 Bolas..." (la pide el #SPX 329: builtin 0x157, loc 535)
  amt(cmn, 850, d.shen_marco);
  leer_ama(849, d.shen_ama);
  // Encargo 03/3: "Stage N" (240x72) y el primer objetivo (560x128) del #AMA 343+5k tienen su textura
  // en un indice FIJO dentro de DATA_<idioma> 146+k (medido: datos/ama343.json; record 0 = objetivo,
  // ultimos records = el rotulo de la fase). Antes se elegian por tamano y, con dos imagenes iguales
  // (fases IV/V/VI/VII tienen varias de 560x128), salia la primera en vez del indice de la fase.
  static const int kLocStage[kFases] = {35, 16, 22, 36, 16, 9, 7, 7, 31};
  static const int kLocObjetivo[kFases] = {28, 1, 0, 0, 0, 0, 0, 0, 0};
  auto elige = [&](int idx, int w, int h) {
    return idx >= 0 && idx < int(d.loc.size()) && d.loc[size_t(idx)].w == w && d.loc[size_t(idx)].h == h;
  };
  d.stage = elige(kLocStage[fase], 240, 72) ? kLocStage[fase] : -1;
  d.objetivo = elige(kLocObjetivo[fase], 560, 128) ? kLocObjetivo[fase] : -1;
  REXLOG_INFO("dbz3 tablero b2: fase {}: imagenes de fase: Stage {} (240x72), objetivo {} (560x128)", fase + 1,
              d.stage, d.objetivo);
  // M9 (mod opcional b2.goku_variante): con el mod activo, el tablero carga ya la variante de Goku CMN 339/340
  // (reutiliza VarianteGoku() del encargo 03; la orden 82 de los guiones sigue funcionando igual).
  if (std::getenv("DBZ3_TEST_B2_VARIANTE") || dbz3::opcional::Activo("b2.goku_variante"))
    VarianteGoku();   // PRUEBA: fuerza la variante de Goku (orden 82)
  if (d.stage < 0 || d.objetivo < 0)   // otra ISO/idioma: respaldo por tamano (como antes)
    for (size_t j = 0; j < d.loc.size(); ++j) {
      if (d.stage < 0 && d.loc[j].w == 240 && d.loc[j].h == 72) d.stage = int(j);
      if (d.objetivo < 0 && d.loc[j].w == 560 && d.loc[j].h == 128) d.objetivo = int(j);
    }
  // EU 0x2350C0 FUN_002350c0: recursos fijos del tablero (CMN 397/398/402, DL 188, Goku 337/339 + 338/340, CMN 334/335)
  if (g_d.iconos.empty()) {
    amt(loc, 188, d.hud);
    leer_ama(402, d.hud_ama);
    leer_ama(397, d.life_ama);
    amt(cmn, 398, d.iconos);
    std::vector<Imagen> v;
    amt(cmn, 404, v);
    if (!v.empty()) d.game_over = std::move(v[0]);
    v.clear();
    amt(loc, 146, v);   // el agujero y las cabezas verdes de la fase I valen para todas
    if (v.size() > 16 && v[13].w == 96 && v[13].h == 48 && v[16].w == 192 && v[16].h == 64) {
      d.hoyo = std::move(v[13]);
      d.cabezas = std::move(v[16]);
    }
    // Goku de cuerpo entero (DATA_<idioma> 155): se descodifica SOLO la textura de 64x88 que usa el respaldo 2D, en vez de
    // la entrada #AMT completa (antes se decodificaban todas y se tiraban; una vez por sesion). TexturaAmt no cachea.
    const std::vector<uint8_t> amt155 = loc.Entrada(155);
    for (int j = 0; j < std::min(CuantasAmt(amt155), 64); ++j) {
      Imagen im = TexturaAmt(amt155, j);
      if (im.w == 64 && im.h == 88) { d.goku = std::move(im); break; }
    }
  } else {
    d.iconos = std::move(g_d.iconos);
    d.hud = std::move(g_d.hud);
    d.hud_ama = std::move(g_d.hud_ama);
    d.life_ama = std::move(g_d.life_ama);
    d.game_over = std::move(g_d.game_over);
    d.goku = std::move(g_d.goku);
    d.hoyo = std::move(g_d.hoyo);
    d.cabezas = std::move(g_d.cabezas);
  }
  // Escena 10/11 (FUN_0029FCA0, b2.c:244657-244661; escena 11 b2.c:247759-247760). El bit 0x10000 del id del
  // original selecciona DATA_<idioma>: 0x155=CMN 341, 0x10091=loc 145, 0x10121=loc 289, 0x194=CMN 404, 0x193=CMN 403.
  // NO CONFIRMADO que las cinco entradas sean #AMT; amt() solo mete las que CuantasAmt reconoce, sin fallar.
  leer_ama(341, d.resumen_ama);
  amt(loc, 145, d.resumen_tex);
  leer_ama(403, d.gameover_ama);
  amt(cmn, 404, d.gameover_tex);
  if (d.fin_textos.empty()) {
    amt(cmn, 341, d.fin_textos);
    amt(loc, 145, d.fin_textos);
    amt(loc, 289, d.fin_textos);
    amt(cmn, 404, d.fin_textos);
    amt(cmn, 403, d.fin_textos);
  }
  REXLOG_INFO("dbz3 tablero b2: textos de escena 10/11: {} imagenes (341/145/289/404/403)", d.fin_textos.size());
  REXLOG_INFO("dbz3 tablero b2: fase {} leida de {}: mapa {}x{} ({} piezas en {} columnas), {} casillas, {} piezas, "
              "{} objetos, {} fichas, {} iconos, {} adornos ({} sprites), {} del idioma {}, Goku {}", fase + 1,
              iso.filename().string(), d.ancho, d.alto, d.mapa.size(), d.cols, d.casillas.size() - 1, d.piezas.size(),
              d.objetos.size(), d.fichas.size(), d.iconos.size(), d.colocados.size(), d.sprites.size(), d.loc.size(), lc,
              d.goku ? "si" : "no");
  if (std::getenv("DBZ3_TEST_B2_INVENTARIO")) VolcarInventarioB2(d, iso, g_loc_afs.empty() ? lc : g_loc_afs);
  // Cobertura de la fase (sin cambiar nada): los guiones y las tablas de combate que trae su #YDW. Las cifras
  // cuadran con studies 5/ENTREGAS/DS75/INFORME.md y sirven para detectar un #YDW recortado en la copia del jugador.
  REXLOG_INFO("dbz3 tablero b2: fase {} guiones {} (T3 {} disparadores, T4 {} contactos, T5 {} sucesos)", fase + 1,
              d.guiones.size(), d.t3.size(), d.t4.size(), d.t5.size());
  if (std::getenv("DBZ3_TEST_B2_DUMP")) {   // PRUEBA: vuelca piezas, disparadores y guiones de la fase
    for (size_t i = 1; i < d.casillas.size(); ++i)   // eB2e
      REXLOG_INFO("dbz3 b2 dump: casilla {} ({:.0f},{:.0f}) tipo {} dest {} cond {} lucha {} esc {}", i, d.casillas[i].x, d.casillas[i].y,
                  d.casillas[i].tipo, d.casillas[i].destino, d.casillas[i].condicion, d.casillas[i].lucha, d.casillas[i].escenario);
    for (const Ficha& f : d.piezas)
      REXLOG_INFO("dbz3 b2 dump: pieza {} pj {} ficha {} bando {} mov {} ({}) casilla {} estado0 {} barras {}", f.n, f.c,
                  f.idx, f.bando, f.mov, f.mov_p, f.casilla, f.estado0, f.barras_max);
    for (const auto& t : d.t3) {
      std::string l;
      for (int v : t) l += std::to_string(v) + " ";
      REXLOG_INFO("dbz3 b2 dump: t3 {}", l);
    }
    for (const auto& t : d.t4) {
      std::string l;
      for (int v : t) l += std::to_string(v) + " ";
      REXLOG_INFO("dbz3 b2 dump: t4 {}", l);
    }
    // DS23: la misma tabla con los nombres, para cotejar las parejas del original sin mirar indices (T4: pieza A,
    // pieza B, casilla, script; ver T4 arriba). Es el dato del #YDW, no una lista hecha a mano.
    for (size_t i = 1; i < d.t4.size(); ++i) {
      const auto& t = d.t4[i];
      if (t.size() < 4) continue;
      int ca = -1, cb = -1;
      for (const Ficha& p : d.piezas) {
        if (p.n == t[0]) ca = p.c;
        if (p.n == t[1]) cb = p.c;
      }
      REXLOG_INFO("dbz3 b2 dump: t4#{} {} vs {} casilla {} script {}", i, NombreDeC(ca), NombreDeC(cb), t[2], t[3]);
    }
    for (const auto& t : d.t5) {
      std::string l;
      for (int v : t) l += std::to_string(v) + " ";
      REXLOG_INFO("dbz3 b2 dump: t5 {}", l);
    }
    for (size_t k = 0; k < d.guiones.size(); ++k) {
      std::string l;
      for (const auto& o : d.guiones[k])
        l += "[" + std::to_string(o[0]) + ":" + std::to_string(o[1]) + " " + std::to_string(o[2]) + "," +
             std::to_string(o[3]) + "," + std::to_string(o[4]) + "," + std::to_string(o[5]) + "] ";
      REXLOG_INFO("dbz3 b2 dump: guion {} {}", k, l);
    }
  }
  if (d.mapa.empty() || d.iconos.size() < 30) {
    if (g_d.iconos.empty()) {   // devuelve lo prestado a la fase en curso
      g_d.iconos = std::move(d.iconos);
      g_d.hud = std::move(d.hud);
      g_d.hud_ama = std::move(d.hud_ama);
      g_d.life_ama = std::move(d.life_ama);
      g_d.game_over = std::move(d.game_over);
      g_d.goku = std::move(d.goku);
      g_d.hoyo = std::move(d.hoyo);
      g_d.cabezas = std::move(d.cabezas);
    }
    return false;
  }
  g_d = std::move(d);
  return true;
}

// ---- Pasos y giros de las piezas (R7) ---- EU 0x274670 FUN_00274670: 0x800 de 0x10000 por cuadro del juego, sin dt: se ejecuta una vez por cuadro de 60 Hz (el PAL va mas
// lento por su naturaleza; el port sigue el valor por cuadro del original).
// EU 0x274670 FUN_00274670
constexpr float kVelGiro = 0.19635f * 60.0f;
float Dif(float a, float b) { return std::remainder(b - a, 6.2831853f); }
float GiroDe(const Ficha& f, float t) {
  const float e = t - f.t_mov;
  if (e < 0) return f.giro0;
  if (e < f.t_giro) {
    if (PasoPal50(f) && !f.punto) {
      const float d = Dif(f.giro0, f.giro1);
      const float a = std::min(std::fabs(d), (e * 50.f + 1.f) * (6.28318531f / 32.f));
      return f.giro0 + std::copysign(a, d);
    }
    return f.giro0 + Dif(f.giro0, f.giro1) * (e / f.t_giro);
  }
  const float vel = PasoPal50(f) && !f.punto ? 50.f * (6.28318531f / 32.f) : kVelGiro;
  const float vuelta = std::fabs(Dif(f.giro1, 0.0f)) / vel, b = e - f.t_giro - f.t_dur;
  if (b <= 0) return f.giro1;
  return b >= vuelta ? 0.0f : f.giro1 + Dif(f.giro1, 0.0f) * (b / vuelta);
}
// Ordenes 61/62: angulo fijo del registro visual (no vuelve al frente). El paso es 0x800/0x10000 por cuadro, el mismo
// kVelGiro de los pasos normales. 62 devuelve lo que tarda en llegar; 61 no bloquea.
float GiroDeOrden(const Ficha& f, float t) {
  if (!f.giro_obj_activo) return GiroDe(f, t);
  const float e = (t - f.giro_obj_t0) * kVelGiro, d = Dif(f.giro_obj0, f.giro_obj1);
  if (e <= 0) return f.giro_obj0;
  if (e >= std::fabs(d)) return f.giro_obj1;
  return f.giro_obj0 + (d < 0 ? -e : e);
}

bool Andando(const Ficha& f, float t) {
  if (f.punto == 1) return true;   // ordenes 65/66: anda al punto aunque su casilla no cambie
  const float e = t - f.t_mov - f.t_giro;
  return f.desde != f.casilla && e >= 0 && e < f.t_dur;
}
// La flecha roja y la banda de ayuda solo existen mientras el jugador elige ficha (0x237990) o destino (0x236EA0): ni
// andando (0x2365D0) ni en el contacto (0x236420).
bool Eligiendo(float t) {
  if (g_llegada_aliada.pieza >= 0 || g_vuelta || g_vuelta_pend >= 0 || g_res.activo) return false;
  return g_pend_j < 0 && !(g_sel >= 0 && g_sel < int(g_f.size()) && Andando(g_f[size_t(g_sel)], t));
}
// EU 0x278970 FUN_00278970
// La pieza empieza a andar de su casilla a `dest`: gira (si no es del jugador) y anda L / 4 cuadros.
// A2b: dos fichas del mismo bando comparten casilla: la que llega va al hueco 1 (FUN_00278A30, b2.c:223092); con el hueco 1 ya
// ocupado la casilla esta llena y no se puede elegir como destino (FUN_00278970, b2.c:223062; lo usa FUN_002793E0).
// EU 0x2793E0 FUN_002793e0 (casillas llenas: no se ofrecen como destino)
// EU 0x278A30 FUN_00278a30 (hueco libre de la casilla: 1 la primera, -1 llena o del otro bando)
bool CasillaLlena(const Ficha& f, int casilla) {
  if (casilla <= 0 || size_t(casilla) >= g_d.casillas.size()) return true;
  for (const Ficha& o : g_f)
    if (&o != &f && !o.fuera && !o.oculta && o.casilla == casilla && o.rival == f.rival && o.slot >= 1) return true;
  return false;
}
// TOPE_NODO: FUN_00278A30 (b2.c:223092-223124). -1 bloqueada; 1 segundo hueco; 0 vacia.
// A diferencia de la seleccion de contacto, la busqueda de una casilla libre no admite rivales.
int HuecoLibre(const Ficha& f, int casilla) {
  if (casilla <= 0 || size_t(casilla) >= g_d.casillas.size()) return -1;
  bool aliado_en_0 = false;
  for (const Ficha& o : g_f) {
    if (&o == &f || o.fuera || o.oculta || o.casilla != casilla) continue;
    if (o.rival != f.rival || o.slot >= 1) return -1;
    aliado_en_0 = true;
  }
  return aliado_en_0 ? 1 : 0;
}
// EU 0x278D40 FUN_00278d40 (hueco +0xC) y EU 0x278A30 FUN_00278a30 (hueco libre de la casilla): el port lo recalcula en
// orden de tabla (2 huecos, los unicos que escribe el original).
void RecalcularSlots() {   // en orden de la tabla: la primera ficha de la casilla en el hueco 0, la siguiente en el 1
  for (size_t i = 0; i < g_f.size(); ++i) {
    g_f[i].slot = 0;
    if (g_f[i].fuera || g_f[i].oculta) continue;
    int hueco = 0;
    for (size_t j = 0; j < i; ++j)
      if (!g_f[j].fuera && !g_f[j].oculta && g_f[j].casilla == g_f[i].casilla && g_f[j].rival == g_f[i].rival) ++hueco;
    // El 2 denuncia estados invalidos heredados; no es un tercer hueco permitido.
    g_f[i].slot = std::min(hueco, 2);
    g_f[i].slot_ant = g_f[i].slot;
    if (hueco >= 2 && std::getenv("DBZ3_TEST_B2_SLOT"))
      REXLOG_WARN("dbz3 tablero b2: TOPE_NODO INVARIANTE ROTA casilla {} bando {} con {} fichas, hueco max {}",
                  g_f[i].casilla, g_f[i].rival ? 1 : 0, hueco + 1, g_f[i].slot);
  }
}
// EU 0x273800 FUN_00273800: pasos (cuadros de 60 Hz, 4 px cada uno) que dura el paso hasta una casilla = (int)(distancia entre los
// centros de las dos casillas / 4) + 1; es el contador +0xAE con el que FUN_00277ED0 pone a la pieza en el estado 2 (andar)
int PasosHasta(float dist) { return int(dist / 4.0f) + 1; }
// EU 0x2738A0 FUN_002738a0: igual cuando hay un rival en la casilla de destino (contacto): la pieza se queda a 60 px de el,
// (int)((distancia - 60) / 4) + 1 pasos (los llaman FUN_00235930 / FUN_00235C30 al pulsar X o decidir el rival)
int PasosContacto(float dist) { return int((dist - 60.0f) / 4.0f) + 1; }
void EmpezarPaso(Ficha& f, int dest, float ahora, bool contacto = false, int aliado = -1) {
  f.punto = 0;   // un paso por casillas anula el punto de las ordenes 65/66
  f.corta = 0;
  if (&f >= g_f.data() && &f < g_f.data() + g_f.size()) g_ult_mov = int(&f - g_f.data());
  const float g = GiroDeOrden(f, ahora);   // continua desde el angulo fijo de 61/62 si lo habia
  f.giro_obj_activo = false;   // andar vuelve a mandar sobre el angulo fijo de las ordenes 61/62
  const auto &a = g_d.casillas[size_t(f.casilla)], &b = g_d.casillas[size_t(dest)];
  const float dx = b.x - a.x, dy = b.y - a.y;
  f.giro0 = g;
  // 0x274720 / 0x275eb0: girar desde el hueco de origen hacia el
  // centro del destino. Cada campo resta 0x800 y solo avanza si falta
  // menos de 0x800. 0x277dd0 omite el giro solo al ir a combatir.
  const float ox = f.slot == 1 ? 60.f : 0.f, oy = f.slot == 1 ? -20.f : 0.f;
  const bool pal = PasoPal50(f);
  const float vx = dx - (pal ? ox : 0.f), vy = dy - (pal ? oy : 0.f);
  f.giro1 = vx != 0 || vy != 0 ? std::atan2(vx, vy) : 0.0f;
  if (pal) {
    constexpr float unidad = 6.28318531f / 65536.f;
    const int fijo = 0x4000 - int(std::atan2(vy, vx) / unidad);
    f.giro1 = float(fijo) * unidad;
    const int pasos = std::abs(int(std::lround(Dif(g, f.giro1) / unidad))) / 0x800;
    f.t_giro = contacto ? 0.f : float(pasos) / 50.f;
  } else {
    f.t_giro = f.jugador ? 0.0f : std::fabs(Dif(g, f.giro1)) / kVelGiro;
  }
  if (f.t_giro == 0.f) f.giro0 = f.giro1;
  // EU 0x273630 FUN_00273630
  f.t_dur = std::max(0.1f, float(PasosHasta(std::hypot(dx, dy))) / 60.0f);   // 0x273630 FUN_00273630: 4 px por cuadro, sin dt; 0x273800: pasos de la duracion
  f.anim_b2 = -1;   // andar vuelve al estado de reposo: la pose puntual (0x277B50/0x277A30/0x277A90...) no se arrastra
  f.anim_estado = 0;
  f.t_mov = ahora;
  f.desde = f.casilla;
  // EU 0x278D60 FUN_00278d60 (casilla destino: +0xA del registro de pieza)
  f.casilla = dest;
  // EU 0x2784B0 FUN_002784b0 (las dos casillas han cambiado: +8 != +0xA)
  const int ant = f.slot;   // el hueco sale del orden de la tabla (medido: Goku, p1, queda en el 0 y Gohan, p5, pasa al 1)
  RecalcularSlots();
  if (aliado >= 0) {
    // 0x278750 elige a quien ocupa el centro y 0x2779D0 lo aparta.
    // El orden de los personajes en la tabla no decide quien llega.
    f.slot = 0;
    Ficha& residente = g_f[size_t(aliado)];
    residente.slot = 1;
    residente.slot_ant = 0;
    residente.desde = residente.casilla;
    residente.punto = 0;
  }
  f.slot_ant = ant;
  if ((PasoPal50(f) || REXCVAR_GET(dbz3_b2_fichas_continuas)) && ant <= 1 && f.slot <= 1) {
    const float hueco = float(f.slot - ant);
    const int pasos = PasosHasta(std::hypot(dx + 60.f * hueco, dy - 20.f * hueco));
    f.t_dur = PasoPal50(f) ? DuracionPasoPal(f.c == kGoku, pasos) : float(pasos) / 60.f;
  }
  if (std::getenv("DBZ3_TEST_B2T_AUDIO"))
    REXLOG_INFO("dbz3 b2t: paso cuadro {:.3f} personaje {} origen {} destino {} giro {:.3f} duracion {:.3f}",
                ahora * 60.0f, f.c, f.desde, dest, f.t_giro * 60.0f, f.t_dur * 60.0f);
}
float TiempoPaso(const Ficha& f) { return f.t_giro + f.t_dur; }

// ---- Reglas ---- EU 0x27A090 FUN_0027A090 (estado del registro +6 & 0xF < 2 = fuera del tablero) y EU 0x27A1C0 FUN_0027A1C0 (en juego = (+6 & 0xF) == 2
// con +2 != 0) = Activa + movs/acciones; EU 0x278B00 FUN_00278B00 ((+6 & 0xF0) == 0x10 = bando del jugador) = Ficha::jugador.
// EU 0x27A090 FUN_0027a090
// EU 0x27A1C0 FUN_0027a1c0
// EU 0x278B00 FUN_00278b00
bool Activa(const Ficha& f) { return !f.fuera && !f.oculta; }
// EU 0x27A0D0 FUN_0027a0d0 (barras agotadas: +1 del registro == 0; 1 = sin vidas)
bool SinBarras(const Ficha& f) { return f.barras <= 0; }
// EU 0x278320 FUN_00278320: ocupante de la casilla; prefiere el hueco 0 (o el 2) y deja el 1 como ultimo recurso.
int FichaEn(int casilla, bool rival) {
  int otro = -1;
  for (size_t i = 0; i < g_f.size(); ++i) {
    if (!Activa(g_f[i]) || g_f[i].casilla != casilla || !(rival ? g_f[i].rival : g_f[i].jugador)) continue;
    if (g_f[i].slot == 0) return int(i);
    if (otro < 0) otro = int(i);
  }
  return otro;
}
// EU 0x278260 FUN_00278260: el contacto solo mira el hueco 0 (el del centro); una segunda pieza en el hueco 1 no inicia
// combate (eso lo encadena FUN_00278320 al acabar el primero, g_2contacto).
int FichaEnHueco0(int casilla, bool rival) {
  for (size_t i = 0; i < g_f.size(); ++i)
    if (Activa(g_f[i]) && g_f[i].casilla == casilla && (rival ? g_f[i].rival : g_f[i].jugador) && g_f[i].slot == 0)
      return int(i);
  return -1;
}
// EU 0x27A210 FUN_0027A210: hay alguna pieza en juego del bando con +2 (movimientos) != 0
bool QuedanMovs() {
  for (const Ficha& f : g_f) {
    if (Activa(f) && f.jugador && f.movs > 0) return true;
  }
  return false;
}
void SiguienteSel() {
  for (size_t k = 1; k <= g_f.size(); ++k) {
    const size_t i = (size_t(g_sel) + k) % g_f.size();
    if (Activa(g_f[i]) && g_f[i].jugador && g_f[i].movs > 0) {
      g_sel = int(i);
      g_dest = -1;
      return;
    }
  }
}

void Coger(Ficha& f, Objeto& o, bool buscando);
void ReiniciarPasoFaseB2();
void Preparar() {
  for (auto& ad : g_d.colocados) { ad.reloj = 0; ad.ultimo = -1; ad.visible = false; }
  ReiniciarPasoFaseB2();
  g_fusion_tablero = false;
  g_rank_epilogo.clear();
  g_lider_epilogo = -1;
  g_estado = kPrepara;
  g_recarga_combate = {};
  g_cand.clear();
  for (size_t i = 0; i < g_d.piezas.size(); ++i) {
    // OC1 B2-03: FUN_002a1230 (b2.c:245342) solo lista al aliado cuyo flag del inventario 0x699050 (tabla 0x377E40) es != 0,
    // es decir, el luchador que ya tienes (partida nueva: Gohan, Goten, Trunks, Piccolo, Krilin, Ten Shin Han); el resto no sale
    // en la eleccion (los .p2s de A2 de las 9 fases tienen justo ese conjunto: 0x1C0002D1).
    if (g_d.piezas[i].bando == 0 && g_d.piezas[i].c != kSaibaman && B2aB3(g_d.piezas[i].c) >= 0 &&
        dbz3::pasarela::nave::PersonajeAbierto(g_d.piezas[i].c))
      g_cand.push_back(int(i));
  }
  // s9: el panel del original recorre la tabla 0x37A830 (FUN_002a1230), no el orden del #YDW: Gohan, Goten, Kid Trunks,
  // Piccolo, Krillin... (medido en B2: la lista de la fase I empieza por Gohan)
  // EU 0x2A1230 FUN_002a1230 (orden de la lista de aliados: tabla 0x37A830)
  static constexpr int kOrdenAliados[] = {28, 26, 27, 6, 4, 7, 8, 3, 5, 35, 24, 21, 33, 2};
  auto rango = [&](int i) {
    for (int j = 0; j < 14; ++j)
      if (kOrdenAliados[j] == g_d.piezas[size_t(i)].c) return j;
    return 99;
  };
  std::stable_sort(g_cand.begin(), g_cand.end(), [&](int x, int y) { return rango(x) < rango(y); });
  g_comp = g_cand.empty() ? 0 : std::clamp(g_comp, 0, int(g_cand.size()) - 1);
  g_elegir = 0;
  g_marcadas.clear();
  g_conf = -1;
  g_fase_sig = -1;
  g_cierre_esc = CierreEscena::kNinguno;
  g_cierre_paso = 0;
  g_ult_codigo = -1;   // J0: el codigo T5 no cruza de una fase a otra en el volcado
  g_pend_j = g_pend_r = g_pend_mov = -1;
  g_luchando = false;
}

void Guion(int k, int prof);
void AbrirEscena(int letra, int n);
void Empezar() {
  g_vuelta = false;
  g_vuelta_pend = -1;
  g_res = {};
  g_cierre_modo = 0;
  g_2contacto = -1;
  // EU 0x2769E0 FUN_002769e0 (copia los 32 registros del T2 al registro de pieza 0x69B7A0)
  g_f = g_d.piezas;
  for (Ficha& f : g_f) f.opac = 0.0f;   // +0x64 arranca a 0 (normal)
  // EU 0x27CF00 FUN_0027cf00
  // El estado inicial de las entradas T8 (0x69BC20) y su ocupación (0x69BC60) se reconstruye al cambiar de fase.
  g_obj = g_d.objetos;
  g_jefe = -1;
  for (size_t i = 0; i < g_f.size(); ++i) {
    Ficha& f = g_f[i];
    f.rival = (f.bando & 2) != 0;
    f.jugador = f.bando == 4 && !f.rival;
    // las de estado 1/2/6 no estan en el tablero hasta que su guion las saca (sembrar, orden 32, orden 55)
    // A2b: FUN_002791A0 (b2.c:223450): el bit 4 de T2 +2 es el estado 2 (en el tablero) y el 2 el bando rival: bando 6 = rival ya
    // en el tablero (IX: los 5 Saibaman de colores y Kid Bu, medido en PCSX2 con la lista abierta); bando 2 = fuera hasta su guion.
    f.oculta = (f.bando == 0 && f.c == kSaibaman) || (f.rival && !(f.bando & 4));
    if (f.bando == 0 && f.c != kSaibaman) f.fuera = true;
    if (f.rival && (g_jefe < 0 || f.barras_max >= g_f[size_t(g_jefe)].barras_max)) g_jefe = int(i);
  }
  // FUN_002791A0 deja +0xC/+0xD a cero al cargar. Aparicion, movimiento y reanudacion
  // conservan su propio recalculo.
  if (!REXCVAR_GET(dbz3_b2_pm23_slot_inicial_pal)) RecalcularSlots();
  g_sel = 0;
  for (size_t i = 0; i < g_f.size(); ++i) {
    Ficha& f = g_f[i];
    f.reposo_t = g_ahora;
    if (f.jugador) f.movs = f.movs_turno = 1;
    if (f.jugador && f.c == kGoku && f.bando == 4) g_sel = int(i);
  }
  // EU 0x27BD80 FUN_0027bd80: coloca las Bolas de la fase (min(fase,6) - las que tienes + 1, como mucho 3)
  // EU 0x27D110 FUN_0027d110: si hay guardado de ESTA fase a medias, sus tablas mandan (objetos buscados, casillas y Bolas).
  const bool reanudada = RestaurarEstadoFase();
  ++g_trad_entrada;
  g_trad_reanudada = reanudada;
  if (reanudada) {
    g_bolas_ini = g_bolas;
    RecalcularSlots();   // las piezas restauradas pueden traer otro hueco/casilla
    if (g_sel < 0 || g_sel >= int(g_f.size()) || !Activa(g_f[size_t(g_sel)]) || g_f[size_t(g_sel)].c != kGoku) {
      for (size_t i = 0; i < g_f.size(); ++i)
        if (Activa(g_f[i]) && g_f[i].jugador && g_f[i].c == kGoku) { g_sel = int(i); break; }
    }
  } else {   // Bolas de la fase (ELF 0x27BD80)
    B2RngAutocomprobacion();
    std::vector<int> sitios, nums;
    for (const Objeto& o : g_obj)
      // EU 0x27BD80 (b2.c:224927): short[2]==0 (tipo 0) && short[0]!=0 (casilla no nula).
      if (o.tipo == 0 && o.casilla != 0) sitios.push_back(o.casilla);
    g_bolas &= 0x7F;
    g_bolas_ini = g_bolas;
    for (int b = 0; b < 7; ++b)
      if (!(g_bolas >> b & 1)) nums.push_back(b);
    const int tiene = 7 - int(nums.size()), n = tiene >= 7 ? 0 : std::clamp(std::min(g_d.fase, 6) - tiene + 1, 0, 3);
    // FUN_0027BD80 (b2.c:224887-224968): PRIMERO el numero de cada Bola (una llamada a FUN_0012E4E0(0x20) por Bola) y
    // DESPUES su sitio (otra llamada por Bola). Cada eleccion es el resto del valor entre los candidatos que quedan, en el
    // orden de la tabla (numeros de Bola ascendentes y objetos del T8 en su orden); no es un shuffle.
    std::vector<int> num_elegido, sitio_elegido;
    for (int k = 0; k < n && !nums.empty(); ++k) {
      const size_t i = size_t(B2Rng(0x20) % uint32_t(nums.size()));
      num_elegido.push_back(nums[i]);
      nums.erase(nums.begin() + std::ptrdiff_t(i));
    }
    // B2-03 (b2.c:224937-224966): el sitio NO es el r-esimo libre: r = azar % quedan y se avanza desde r hasta el primer
    // indice sin usar; ese indice cuenta entre TODOS los objetos validos (usados incluidos). Si se pasa del ultimo, -1 (esa
    // Bola no sale). Sin sitios que queden, sale sin colocar el resto (b2.c:224939).
    uint64_t usados = 0;   // ponytail: el original usa 1 << (i & 31); con mas de 32 objetos tipo 0 aliasaria (no pasa en las 9 fases)
    for (int k = 0, quedan = int(sitios.size()); k < n && quedan > 0; ++k, --quedan) {
      size_t u = size_t(B2Rng(0x20) % uint32_t(quedan));
      while (u < 64 && (usados >> u & 1u)) ++u;
      if (u < 64) usados |= uint64_t(1) << u;
      sitio_elegido.push_back(u < sitios.size() ? sitios[u] : -1);
    }
    g_bolas_fase.clear();
    for (size_t k = 0; k < num_elegido.size() && k < sitio_elegido.size(); ++k)
      if (sitio_elegido[k] > 0) g_bolas_fase.push_back({sitio_elegido[k], num_elegido[k]});
    for (const auto& b : g_bolas_fase) REXLOG_INFO("dbz3 tablero b2: Bola {} en la casilla {}", b[1] + 1, b[0]);
  }
  g_turno = reanudada ? std::max(1, LeerProgreso("tablero_b2_snap_turno", 1)) : 1;
  if (reanudada) {
    const int sel = LeerProgreso("tablero_b2_snap_sel", g_sel);
    if (sel >= 0 && sel < int(g_f.size()) && Activa(g_f[size_t(sel)]) && g_f[size_t(sel)].jugador) g_sel = sel;
  }
  g_radar = false;
  // EU 0x26F340 FUN_0026f340
  // R7: la banda (D_RADARBASE, bit 0x02 de 0x6992DC) no sale sola al empezar: solo si el jugador la dejo puesta con L1
  // (bit 0x08, guardado con la partida; FUN_0026FFF0 al empezar el turno), al coger una Bola (0x26F340) o el Radar
  g_hud_oculto = LeerProgreso("tablero_b2_marcador", 0) == 0;
  // PRUEBA: DBZ3_TEST_B2_RADAR=1 empieza con el Radar del Dragon; DBZ3_TEST_B2_BOLAS=N (7 bits) con esas Bolas en la barra
  if (std::getenv("DBZ3_TEST_B2_RADAR")) g_radar = true;
  if (const char* b = std::getenv("DBZ3_TEST_B2_BOLAS")) g_bolas |= std::atoi(b) & 0x7F;
  g_menu = 0;
  g_mensajes.clear();
  g_msg_cerrando = false;
  g_msg_cierre = -10;
  g_premio_id = 0;
  g_espera_x = false;
  g_subidas.clear();
  g_vz = VentanaZenie{};
  g_alf = Alfombra{};   // la alfombra pendiente no cruza de fase
  // EU 0x238870 FUN_00238870 (modo 3: copia a RAM el estado guardado; aqui, las banderas de las fases anteriores)
  LeerBanderas();   // R7: las de las fases anteriores siguen (FUN_00238870 copia 0x693A1C -> 0x699260)
  // s9b: ...salvo las 0..cuantas-1 de ESTA fase, que arrancan en el valor del #YDW (ELF 0x234930). Sin esto la 302 que
  // dejaba la fase IV hacia perder la V al segundo rival (script 306: orden 43).
  for (size_t k = 0; !reanudada && k < g_d.band_ini.size(); ++k) {
    uint32_t& w = g_banderas[k >> 5];
    if (g_d.band_ini[k]) w |= 1u << (k & 31);
    else w &= ~(1u << (k & 31));
  }
  if (!reanudada || LeerProgreso("tablero_b2_snap_suelo", 0) != 1) ColocarSuelo("carga");
  g_turno_prepara = !reanudada;
  for (const Ficha& f : g_f) if (Activa(f)) RankIncorporar(f);
  g_musica = g_d.musica0;
  // B2-P07b parte 2: fase nueva (EU 0x234520 FUN_00234520 con iRam003a45c8 == 0 y turno 0 -> FUN_00237f70): el rombo (D_TURN, LAB_0026e830)
  // y la barra siguen parados hasta su estado 2, tras los guiones del turno 1 (medido en los 9 savestates de aliados).
  g_hud_espera = !reanudada;   // FUN_00237F70: el marcador espera los guiones del primer turno
  for (const auto& t : g_d.t3)   // disparadores del turno 1 (al empezar la fase)
    if (!reanudada && t[0] == -1 && t[1] == 0 && t[2] == 1 && Condiciones(t, 5)) Guion(t[3], 0);
  if (const char* ev = std::getenv("DBZ3_TEST_B2_EVENTO")) {   // PRUEBA (X0e): arranca ademas el guion N de la fase
    REXLOG_INFO("dbz3 tablero b2: prueba: evento (guion) {} forzado", std::atoi(ev));
    Guion(std::atoi(ev), 0);
  }
  if (g_d.fase == 7 && std::getenv("DBZ3_TEST_B2_CPU_T8")) Guion(331, 0);   // bandera 201 antes de colocar el turno I
  g_dest = -1;
  g_estado = kJuego;
  g_msg.clear();
  if (!reanudada && g_d.fase == 0) AbrirEscena('T', 155);   // la intro no se repite al cargar
  if (reanudada) REXLOG_INFO("dbz3 tablero b2: partida restaurada: fase {} turno {} piezas {} bolas {:#x}",
                            g_d.fase + 1, g_turno, g_f.size(), g_bolas);
  // EU 0x23ACB0 FUN_0023acb0
  // EU 0x23AF30 FUN_0023af30
  // DS45: la camara se pone a (0,0) al ENTRAR en el Mundo Dragon (FUN_0023B290, b2.c:191905-191919, llamada por las tres
  // ramas de FUN_00238870), no al cargar cada fase: el reinicio va en Entrar/Resultado. La orden 9 del guion de inicio la
  // lleva luego a su casilla.
  REXLOG_INFO("dbz3 tablero b2: fase {} empieza: {}, {} candidatos a aliado, jefe {}", g_d.fase + 1,
              Nombre(g_f[size_t(g_sel)]), g_cand.size(), g_jefe >= 0 ? Nombre(g_f[size_t(g_jefe)]) : std::string("ninguno"));
  // Prueba del consumidor REAL de T8, tras terminar la carga asincrona. Usa el valor del objeto de la ISO.
  // B2-03: "<tipo>[,r]" (1 = 8, como antes); ",r" lo coge la primera pieza rival (0x27A980: el rival no cobra).
  if (const char* vz = std::getenv("DBZ3_TEST_B2_ZENIE"); vz && g_sel >= 0 && g_sel < int(g_f.size())) {
    const int tipo_z = std::atoi(vz) == 1 ? 8 : std::atoi(vz);
    size_t quien = size_t(g_sel);
    if (std::strchr(vz, 'r'))
      for (size_t q = 0; q < g_f.size(); ++q)
        if (g_f[q].rival) { quien = q; break; }
    auto it = std::find_if(g_obj.begin(), g_obj.end(), [tipo_z](const Objeto& o) { return o.tipo == tipo_z && !o.hecho; });
    if (it != g_obj.end()) Coger(g_f[quien], *it, false);
    else REXLOG_INFO("dbz3 tablero b2: prueba zenie: no hay objeto tipo 8 en esta fase");
  }
  {   // evidencia de los tipos de movimiento (R7/b2/re_ia.md §3: T2 +3/+4, tabla 0x378FE0): el rival no lleva paridad de turnos
    std::string tipos;
    for (const Ficha& f : g_f)
      if (f.rival) tipos += " c" + std::to_string(f.c) + "=" + std::to_string(f.mov) + "/" + std::to_string(f.mov_p);
    REXLOG_INFO("dbz3 tablero b2: rivales de la fase {} (tipo/dato):{}", g_d.fase + 1, tipos);
  }
  VolcarEstado("carga");   // J0: foto del estado al quedar el tablero cargado
}

void Guion(int k, int prof);
// Disparadores de contacto: T3 {pieza, pieza, 0, script} y T4 por personaje con banderas (el primero que vale).
int g_suceso = -1;   // fila de T4 del ultimo contacto (iGpffff8d8c del ELF)
int g_suceso_sel = -1;   // pieza elegida al abrir el contacto (solo traza desde R20 C1: el codigo T5 depende de
                         // quien gana, ganador==0, no de esta seleccion; se conserva por si la necesita un diagnostico).
// EU 0x278DE0 FUN_00278de0 (personaje de una pieza: +0 del registro de T2)
int PersonajeDe(int n) {   // personaje (+0 del registro de T2) de la pieza n
  for (const Ficha& f : g_d.piezas)
    if (f.n == n) return f.c;
  return -1;
}
// EU 0x27F510 FUN_0027f510 (T4: contactos por personaje/casilla/banderas tras un paso; no mira el bando)
int IndiceContacto(const Ficha& a, const Ficha& b) {
  for (size_t i = 1; i < g_d.t4.size(); ++i) {   // como el ELF, desde la fila 1
    const auto& r = g_d.t4[i];
    const int ca = r[0] ? PersonajeDe(r[0]) : -1, cb = r[1] ? PersonajeDe(r[1]) : -1;
    bool vale;
    if (ca < 0 && cb < 0) vale = false;   // solo A = 0 / B = 0 significan "cualquiera" (FUN_0027f510)
    else if (cb < 0) vale = ca == a.c || ca == b.c;
    else if (ca < 0) vale = cb == a.c || cb == b.c;
    else vale = (ca == a.c && cb == b.c) || (ca == b.c && cb == a.c);
    // r[2]: casilla del contacto (+0x0A de la pieza que se mueve, su destino); 0 = cualquiera
    if (!vale || (r[2] != 0 && r[2] != a.casilla && r[2] != b.casilla) || !Condiciones(r, 7)) continue;
    return int(i);
  }
  return -1;
}
void SucesosDeContacto(const Ficha& a, const Ficha& b) {
  g_suceso = IndiceContacto(a, b);
  g_suceso_sel = g_suceso >= 0 ? g_sel : -1;
  if (g_suceso < 0) return;
  const int guion = g_d.t4[size_t(g_suceso)][3];
  REXLOG_INFO("dbz3 tablero b2: contacto {} y {}: suceso {} (script {})", Nombre(a), Nombre(b), g_suceso, guion);
  Guion(guion, 0);
}
// Pose puntual de una pieza: estado visual (+0) y animacion (+0x1C) del registro de 0x69B7A0, con su tiempo de inicio.
// La usan 0x277890 (combate), 0x277A90 (golpeado), 0x277AF0 (KO), 0x277B50 (recoger), 0x277860 (buscar) y 0x277A30
// (objeto encontrado al buscar). DibPieza/DibFicha3D/DibGoku3D la pintan con la tabla 0x379010.
void PonerPose(Ficha& f, int anim, int estado) {
  f.anim_b2 = anim;
  f.anim_estado = estado;
  f.inicio_caida = f.c == kSaibaman && anim == 4 && estado == 8;
  f.anim_t0 = g_ahora;
  f.pose_sig = -1;
  f.pose_fin = -1;
  if (estado == 0x07 && !f.nube) f.nube_t = 1e9f;   // hasta que ActualizarPoses cierre la caida
}
float DurPose(const Ficha& f, int anim);   // segundos del clip nativo de esa pieza
// Donde empieza la tarea del objeto: al llegar, o al acabar la animacion 7 de la busqueda (0x277860).
float InicioObjeto(const Ficha& f) {
  return std::max({g_ahora, f.t_mov + TiempoPaso(f),
                   f.anim_b2 == 7 && f.anim_estado == 0x0B ? f.anim_t0 + DurPose(f, 7) : g_ahora});
}
// El original llama a FUN_00278E40 en su estado de cada cuadro: avanza 0,1 por cuadro hacia el objetivo.
// `actual` = la ficha elegida o que anda (uGpffff88d4): las demas van a 0,5; -1 = todas normales (contacto, guiones, R2).
void PasoFundido(int actual) {
  // FUN_00278E40 suma 0,1 POR CAMPO, sin multiplicar por dt PAL. El número
  // de llamadas del host (60/120/144 Hz) no puede acelerar esta transición.
  const float campo = std::floor(g_ahora * 50.0f + 0.001f);
  const float pasos = g_fundido_campo < 0 || campo < g_fundido_campo ? 0 : campo - g_fundido_campo;
  g_fundido_campo = campo;
  const float delta = std::min(5.0f, pasos) * 0.1f;
  for (size_t i = 0; i < g_f.size(); ++i) {
    Ficha& f = g_f[i];
    const float objetivo = actual < 0 || int(i) == actual ? 0.0f : 0.5f;
    f.opac = f.opac < objetivo ? std::min(f.opac + delta, objetivo) : std::max(f.opac - delta, objetivo);
  }
}
// EU 0x235410 FUN_00235410
// Tras el combate del contacto: T5 de esa fila con el suceso (ELF 0x235410 -> 0x27F3A0). R7: el codigo es 1 gana el
// jugador, 4 gana y el rival queda fuera (FUN_0027A0D0), 2 gana el rival, 3 gana el rival y la ficha del jugador queda
// fuera; 5 = cualquiera. Comprobado con los datos: fase IV, T4 #27 Goku contra Cell, suceso 4 -> guion 413 -> 306 (orden
// 41, fase superada).
// EU 27F3A0: contraste de la seleccion T5 tras el combate. R18: no arrancar
// el bucle traducido ni compartir su RAM con la partida o las barras de vida.
// La rutina es hoja: solo lee T5, las banderas y el suceso (lo borra al fallar).
bool ContrasteT5(int cod, int& guion) {
  static dbz3::iwmips::Ee e;
  static const bool compatible = [] {
    constexpr uint32_t ini = 0x27F3A0, fin = 0x27F510;
    if (!e.Cargar(dbz3::pasarela::nave::ElfB2(), ini, fin)) return false;
    uint32_t firma = 2166136261u;
    for (uint32_t p = ini; p < fin; p += 4) firma = (firma ^ e.R32(p)) * 16777619u;
    e.gp = 0x3ABCF0;
    return firma == 0x1A6E1BD8u;  // PAL, banco_t5.py, palabras de 32 bits
  }();
  if (!compatible || g_d.t5.empty() || g_d.t5.size() > 4096 || g_banderas.size() != 64) return false;
  constexpr uint32_t cab = 0x1700000, tabla = cab + 0x100;
  e.W32(e.gp - 0x7748, cab);
  e.W32(cab + 0x40, uint32_t(g_d.t5.size()));
  e.W32(cab + 0x44, tabla);
  for (uint32_t i = 0; i < g_d.t5.size(); ++i) {
    const auto& r = g_d.t5[i];
    if (r.size() < 4 || r.size() > 20 || r[3] != int(r.size() - 4)) return false;
    const uint32_t fila = 0x1710000 + 80*i;
    e.W32(tabla + 4*i, fila);
    for (uint32_t k = 0; k < r.size(); ++k) {
      if (k >= 4 && (r[k] <= -2048 || r[k] >= 2048)) return false;
      e.W32(fila + 4*k, uint32_t(r[k]));
    }
  }
  for (uint32_t i = 0; i < 64; ++i) e.W32(0x699260 + 4*i, g_banderas[i]);
  e.W32(e.gp - 0x7274, uint32_t(g_suceso));
  if (!e.Llamar(0x27F3A0, {uint32_t(cod)}, 200000)) return false;
  guion = int32_t(e.r[2]);
  return e.R32(e.gp - 0x7274) == uint32_t(guion == -1 ? -1 : g_suceso);
}

void SucesosDeCombate(bool gana, bool fuera) {
  if (g_suceso < 0) return;
  const int cod = gana ? (fuera ? 4 : 1) : (fuera ? 3 : 2);
  g_ult_codigo = cod;
  REXLOG_INFO("dbz3 tablero b2: resultado del suceso {}: codigo {} (banderas 301={} 302={} 305={})", g_suceso, cod,
              Bandera(301), Bandera(302), Bandera(305));
  MaquinaObservar("resultado");
  VolcarEstado("resultado");   // J0: codigo T5 y estado tras el combate
  const auto fila = std::find_if(g_d.t5.begin(), g_d.t5.end(), [cod](const auto& r) {
    return r[0] == g_suceso && (r[1] == 5 || r[1] == cod) && Condiciones(r, 4);
  });
  if (REXCVAR_GET(dbz3_b2_traducido)) {
    const int hd = fila == g_d.t5.end() ? -1 : (*fila)[2];
    int pal = -1;
    const bool ok = ContrasteT5(cod, pal);
    REXLOG_INFO("dbz3 B2 T5 contraste: suceso={} codigo={} HD={} PAL={} {}", g_suceso,cod,hd,pal,
                !ok ? "SIN_PAR" : hd == pal ? "IGUAL" : "DISTINTO");
  }
  if (fila != g_d.t5.end()) {
    REXLOG_INFO("dbz3 tablero b2: tras el suceso {}: script {}", g_suceso, (*fila)[2]);
    Guion((*fila)[2], 0);
  }
  g_suceso = -1;
  g_suceso_sel = -1;
}
// POST3/B2-TAB-09: EU 0x236420 FUN_00236420 cuenta 20 llamadas (estados 0..0x13, una por campo, solo FUN_00276FF0) con el
// "!!" y el tablero a la vista y en el estado 0x14 mira T4 y lanza su guion (FUN_002960C0). El port lo lanzaba en el mismo
// cuadro del contacto (medido: 15 ms). Lo demas de los ~235 campos del original es la lectura del DVD de los dos luchadores de
// la vineta (builtins 0x153/0x154/0x151 del #SPX: FUN_0012D100 y sondeo hasta estado 3), no logica.
bool g_t4_pend = false;
void Contacto(int j, int r) {
  // T4 (FUN_0027F510, arriba): lo mira TODO contacto; el segundo de la casilla del ganador tambien (0x236420 estado 0x14).
  g_suceso = -1;
  g_suceso_sel = -1;
  g_t4_pend = true;
  g_pend_j = j;
  g_pend_r = r;
  g_pend_t = g_ahora;
  // EU 0x277890 FUN_00277890 (contacto: estado 0xB y animacion 2 en las DOS piezas que luchan; +0x3A visual = 3)
  PonerPose(g_f[size_t(j)], 2, 0x0B);
  PonerPose(g_f[size_t(r)], 2, 0x0B);
  g_marca = g_f[size_t(r)].casilla;
  g_marca_icono = 8;   // "!!"
  g_marca_t = g_ahora;
  MaquinaObservar("contacto");
  VolcarEstado("contacto");   // J0: las dos fichas en contacto y el "!!" puestos
  if (B2aB3(g_f[size_t(r)].c) < 0 || B2aB3(g_f[size_t(j)].c) < 0) {
    g_t4_pend = false;
    SucesosDeContacto(g_f[size_t(j)], g_f[size_t(r)]);
    g_pend_j = g_pend_r = g_pend_mov = -1;
    g_f[size_t(j)].punto = 0;
    Aviso(Nombre(g_f[size_t(r)]) + T::T(" no puede luchar aquí (personaje solo de Budokai 2).",
                                         " can't fight here (Budokai 2-only character)."));
    return;
  }
  SonidoEventoB2("contacto", 7);   // FUN_00235780 (b2.c:188927-188928): efecto del contacto antes del combate
  Aviso(Nombre(g_f[size_t(j)]) + T::T(" contra ", " versus ") + Nombre(g_f[size_t(r)]) + "!", 8);
}
// Rival en la MISMA casilla que la pieza elegida: el original no abre el destino para esa pieza. En FUN_00236EA0
// (b2.c:189715) FUN_00278320(uGpffff88d4) devuelve el ocupante y, si no es 0, se salta FUN_00276F50 (el cursor de
// destino); al confirmar (cuadrado/circulo, casos 0x8000/0x2000 de b2.c:189865/189940) pasa a FUN_00236420 estado 0
// con uGpffff88bc = la pieza elegida y uGpffff88c0 = el ocupante: mismo T4 y mismo combate que un contacto normal.
// El port solo dejaba andar a otra casilla, asi que en la fase 3 (Vegeta y Freezer en la casilla 4 con Goku/Gohan)
// el piloto no podia atacar y se quedaba 128 turnos en "no tiene a donde ir".
// EU 0x236EA0 FUN_00236ea0
bool AtacarOcupante(int i) {
  if (i < 0 || i >= int(g_f.size())) return false;
  Ficha& f = g_f[size_t(i)];
  if (!f.jugador || f.movs <= 0) return false;
  // EU 0x278320 FUN_00278320: ocupante del bando contrario en la casilla actual (hueco 2/0 y, si no, el 1)
  const int r = FichaEn(f.casilla, true);
  if (r < 0) return false;
  --f.movs;                    // EU 0x27A180 FUN_0027a180 (la accion gasta un movimiento)
  g_pend_mov = i;              // uGpffff88d4 = la pieza elegida: la camara del contacto la sigue (FUN_00236420)
  g_dest = -1;
  REXLOG_INFO("dbz3 tablero b2: {} ataca al ocupante de la casilla {}: {}", Nombre(f), f.casilla, Nombre(g_f[size_t(r)]));
  Contacto(i, r);              // EU 0x236420 FUN_00236420 estado 0x14 (T4 y combate)
  return true;
}

std::vector<int> Distancias(int c);
// s9: coger la daga / la armadura. El original no pone ningun cartel (medido en PCSX2, savestate 3, casilla de la espada):
// la pieza muestra "!" y el objeto, y sobre ella sale "+010%" con el kanji 攻 (daga) / 防 (armadura): son las mismas
// animaciones de las ordenes 83/84 (tareas 0x27BAB0 y 0x27BD00); aqui se lanzan igual, con el sonido del 110.
// EU 0x27BD00 FUN_0027bd00 (crea la tarea de la cifra de las ordenes 83/84 y del objeto recogido)
void SubidaDeObjeto(const Ficha& f, int valor, bool defensa, int an0 = -1, int nan = 4, int snd110 = 0,
                    bool sin_cifra = false, int signo_cifra = 1) {
  Subida s;
  s.n = f.n;
  s.signo = 1;
  s.valor = valor & 0xFF;
  s.defensa = defensa;
  s.t0 = InicioObjeto(f);   // Coger se prepara al ordenar el paso; el objeto empieza al llegar
  s.an0 = an0;
  s.nan = nan;
  s.snd110 = snd110;
  s.sin_cifra = sin_cifra;
  s.signo_cifra = signo_cifra;
  s.snd60 = f.jugador ? 0x0A : 0x0D;   // FUN_00278B00 / FUN_0027A980: jugador 0xA, rival 0xD.
  g_subidas.push_back(s);
  REXLOG_INFO("dbz3 tablero b2: {}: {} {}{} % (animacion de las ordenes 83/84)", Nombre(f), defensa ? "armadura" : "daga",
              s.signo_cifra & 1 ? "+" : "-", valor);
}
// EU 0x27A140 FUN_0027a140
// EU 0x27C3E0 FUN_0027C3E0 + EU 0x27A980 FUN_0027A980: al recoger un objeto (tipo = +4 del registro T8, valor = +5) sale la tarea de
// 0x27A980: la pose 0x3C del #AMA 397 sobre la pieza, a los 60 cuadros el sonido 0xA (pieza del jugador) o 0xD (rival) y, a los 110, el
// del tipo (1: 0xC, 2 y 4: 0xD, 3: 0x12, 5: 0x10, 6: 0xF); al acabar la pose, segun el tipo: 0 Bola de Dragon (mensaje D_DBGET + sonido
// 0x11), 1-4 +-ataque / defensa (FUN_00276E10 / FUN_00276DE0), 5 +movimientos (FUN_0027A140), 6 -1 vida (FUN_00279FD0), 7 capsula
// (FUN_002835F0 + ventana "Get skill!"), 8 zenie (FUN_00254720 / FUN_00254620 = ventana con la cuenta valor x 100), 9 Radar (bit 0 de
// 0x6992DC + FUN_0026FFF0 + sonido 3).
void ProgramarSonidosObjeto(const Ficha& f, int tipo, bool buscando = false) {
  const auto& la = g_d.life_ama;
  const float inicio = InicioObjeto(f);
  // FUN_0027C3E0 usa 0x3C al andar; FUN_0027C830 usa 0x3A al desenterrar.
  const int clip = buscando ? 0x3A : 0x3C;
  const float pose = la.size() > size_t(clip) ? la[size_t(clip)].dur / 60.0f : 1.8f;
  if (std::getenv("DBZ3_TEST_B2_OBJETOS"))
    REXLOG_INFO("dbz3 tablero b2: prueba objeto programa: tipo {} pieza {} jugador {} ruta {} clip {:#x} duracion {:.1f} cuadros sonido60 {:#x}",
                tipo, f.n, f.jugador, buscando ? "buscar" : "andar", clip, pose * 60.0f, f.jugador ? 0x0A : 0x0D);
  // FUN_00236830 caso 0 pide el estado 4 del icono DESPUES de andar;
  // FUN_00274880 (0x274DD8) emite entonces 0x13. Traza PCSX2 B2T:
  // pasos 5/5 en 16687/16702 y objeto 19 en 16720; este ultimo faltaba.
  ProgramarSonido(inicio, 0x13);
  if (tipo == 0 || tipo >= 7) ProgramarSonido(inicio + 60.0f / 60.0f, f.jugador ? 0x0A : 0x0D);
  // EU 0x26FE80 FUN_0026fe80 (aviso D_DBGET de la Bola: sonido 0x11 al acabar la pose)
  if (tipo == 0 && f.jugador) ProgramarSonido(inicio + pose, 0x11);   // 0xFFFD: FUN_0026FE80 + sonido 0x11
  if (tipo == 9 && f.jugador && !g_radar) ProgramarSonido(inicio + pose, 0x03);   // 0xFFFA: radar por primera vez
}
// EU 0x27A980 FUN_0027a980 (secuencia de recoger objeto: pose 0x3C, sonidos 60/110 y efecto por tipo)
void Coger(Ficha& f, Objeto& o, bool buscando = false) {
  o.hecho = true;
  o.colocado = false;   // 0x27C3E0: marca FF y libera el único hueco de suelo de la casilla
  if (o.tipo == 0 && BolaEn(o.casilla) < 0) return;   // candidato T8 sin Bola asignada
  // EU 0x277B50 FUN_00277b50 (al recoger andando: estado 0xE y animacion 9; tabla 0x379010 -> clip 0x10)
  // EU 0x277A90 FUN_00277a90 (algo sale al buscar: animacion 8 cuando acaba la 7). 0x277FA0 vuelve a reposo con la tarea.
  const float inicio = InicioObjeto(f);
  const size_t tarea = buscando ? 0x3A : 0x3C;
  if (buscando) f.pose_sig = 8, f.estado_sig = 0x0B;
  else PonerPose(f, 9, 0x0E), f.anim_t0 = inicio;   // se ordena al salir; la pose, al llegar
  f.pose_fin = inicio + (g_d.life_ama.size() > tarea ? g_d.life_ama[tarea].dur / 60.0f : 1.8f);
  char t[160];
  ProgramarSonidosObjeto(f, o.tipo, buscando);
  switch (o.tipo) {
    case 0: {
      const int b = BolaEn(o.casilla);
      if (!f.jugador) {   // 0x27A980, 0xFFFD estado 5: se consume sin sumarse al marcador.
        if (b >= 0) g_bolas_fase.erase(g_bolas_fase.begin() + b);
        return;
      }
      if (b < 0) return Aviso(T::T("No hay nada.", "Nothing here."));
      g_bola_n = g_bolas_fase[size_t(b)][1];
      // EU 0x26F340 FUN_0026f340: estado 0 saca la banda; el bit se pone al TERMINAR la pose (b2.c:217107-217111).
      g_bola_pend = g_bola_n;
      g_bola_pend_t = inicio + 110.0f / 60.0f;
      g_bolas_fase.erase(g_bolas_fase.begin() + b);
      g_bola_t = g_ahora;   // D_DBGET: sin letrero; la Bola entra en la barra del marcador
      if (g_hud_oculto) {   // la banda entra con la Bola (0x26F340 -> 0x26FFF0)
        g_hud_oculto = false;
        g_hud_t = g_radar_t = g_ahora;
      }
      REXLOG_INFO("dbz3 tablero b2: ¡Una Bola de Dragón! (bolas {:#x})", g_bolas);
      return;
    }
    // EU 0x27A980 FUN_0027a980 (secuencia 0xFFFA del radar)
    // EU 0x26FFF0 FUN_0026fff0
    // 0x27A980 secuencia 0xFFFA (estado 1): si la pieza NO es del jugador (FUN_00278B00 == 0) no pasa nada; si lo es y el bit 0 de
    // 0x6992DC aun no estaba, se pone (g_radar), FUN_0026FFF0 saca la banda del radar en el marcador (animacion 0x10 del AMA
    // 0x698DC8 = g_hud_oculto/g_radar_t) y suena el 3 (ProgramarSonidosObjeto); estado 2 espera 30 unidades de dt y acaba.
    // DS45: no hay mensaje ni calculo de direccion en el original (eso era una invencion del port; 0x27CC30 es la marca de
    // objeto mas cercana de la IA, no el radar). Con el radar ya en la mano (bit 0 puesto) tampoco se reabre la banda.
    case 9: {
      if (f.jugador && !g_radar) {
        g_radar = true;   // el radar del marcador (D_RADAR) se enciende con sus flechas hacia las Bolas
        g_hud_oculto = false;
      }
      REXLOG_INFO("dbz3 tablero b2: Radar del Dragon recogido (radar {})", g_radar ? "encendido" : "ya lo tenia");
      return;
    }
    case 8: {   // monedero persistente de B2 y premio del HUB (auditoria8/C)
      // EU 0x254720 FUN_00254720
      // EU 0x254620 FUN_00254620
      // B2-03: 0xFFFC estado 0 -> FUN_00278B00: si la pieza no es del jugador, estado 5 (ni ventana ni monedero 0x6937F8).
      if (!f.jugador) {
        REXLOG_INFO("dbz3 tablero b2: zenie: {} es rival, no cobra (0x27A980 0xFFFC estado 5)", Nombre(f));
        return;
      }
      const int saldo = std::clamp(LeerProgreso("tablero_b2_zenie", 0), 0, kTopeZenieB2);
      const int premio = std::min(std::max(0, o.valor * 100), kTopeZenieB2 - saldo);
      g_vz = VentanaZenie{true, saldo, premio, 8, 0, 0, 5, g_ahora,   // la cuenta espera a la entrada del marco (sprite 0)
                          g_ahora + (g_d.zenie_ama.empty() ? 0.0f : g_d.zenie_ama[0].dur / 60.0f), 0};
      GuardarProgreso("tablero_b2_zenie", saldo + premio);
      dbz3::rpg::Premio(premio);
      REXLOG_INFO("dbz3 tablero b2: zenie: saldo {} + {} = {} (objeto {})", saldo, premio, saldo + premio, o.valor * 100);
      std::snprintf(t, sizeof(t), T::T("%d zenie.", "%d zenie."), o.valor * 100);
      return Aviso(t, 25);
    }
    case 5:   // 0x27A980 tipo 5 -> FUN_0027A140: +valor a los movimientos y a los de por turno; anims 130-132, sonido 0x10
      if (f.rival) {
        f.acciones += o.valor;
        f.acc_turno += o.valor;
      } else {
        f.movs += o.valor;
        f.movs_turno += o.valor;
      }
      SubidaDeObjeto(f, o.valor, false, 130, 3, 0x10, true);
      return Aviso(Nombre(f) + T::T(": cebolla, mueve mas casillas por turno.", ": onion, moves more spaces per turn."), 24);
    case 2:   // tipo 2 -> FUN_00276E10(-valor): ataque - valor; sin animaciones, con la cifra; sonido 0xD
      f.ataque = int16_t(f.ataque - o.valor);   // DS45: +0x10 es i16 en el original (FUN_00276e10, b2.c:221946)
      return SubidaDeObjeto(f, o.valor, false, 0, 0, 0x0D, false, 0);   // tipo 2: glifo menos, sin cambiar la duracion.
    case 4:   // tipo 4 -> FUN_00276DE0(-valor): defensa - valor; idem
      f.defensa = int16_t(f.defensa - o.valor);   // DS45: +0x12 i16 (FUN_00276de0, b2.c:221934)
      return SubidaDeObjeto(f, o.valor, true, 0, 0, 0x0D, false, 0);   // tipo 4: glifo menos.
    case 1:   // daga: +valor % al ataque (Reglas::ataque). RE exacta: FUN_0027A980, tipo 1/2 (b2.c:224592-224595) ->
              // FUN_00276E10 (+0x10 i16 = ataque), tipo 3/4 -> FUN_00276DE0 (+0x12 i16 = defensa), sin clamp ni caducidad;
              // FUN_00276E40/76E60 los leen y FUN_00277... los copia al bloque del combate (0x69933E/0x699340, b2.c:
              // 226683-226708). Se suman durante toda la fase y los gasta el combate al empezar.
      f.ataque = int16_t(f.ataque + o.valor);   // DS45: +0x10 es i16 en el original (FUN_00276e10)
      return SubidaDeObjeto(f, o.valor, false, -1, 4, 0x0C);   // DS45: sonido del tipo 1 a los 110 cuadros
    case 3:   // armadura: +valor % a la defensa (mismo FUN_0027A980, tipos 3/4 -> +0x12; el consumidor lo limita a 0,9)
      f.defensa = int16_t(f.defensa + o.valor);   // DS45: +0x12 i16 (FUN_00276de0)
      return SubidaDeObjeto(f, o.valor, true, -1, 4, 0x12);   // DS45: sonido del tipo 3 a los 110 cuadros
    // EU 0x27C830 FUN_0027c830
    case 7: {   // 0x27A980 (0xFFFB) / 0x27C830: FUN_002835F0(grupo = +5 del objeto, personajes de la pieza) elige la capsula y, si la
      // pieza es del jugador, sale la ventana "Get skill!" (FUN_002A44C0, 0xD001) igual que en las ordenes 8/70; al cerrarla se gana
      // (ver g_premio_id). Antes: capsula al azar sin ventana.
      // B2-03: 0x27A980 (0xFFFB estado 0) llama a FUN_002835F0(+0x43, FUN_00245DD0(0x699050)) SIEMPRE (tambien con un rival: gasta
      // el LFSR) y con la mascara de TODOS tus personajes (sin el AND con la pieza, que es de la orden 70); luego mira el bando.
      const int sorteo = dbz3::pasarela::nave::CapsulaAlAzar(o.valor, -1);
      const int id = f.jugador ? sorteo : 0;
      if (!f.jugador) {   // estado 4: sin ventana ni aviso
        REXLOG_INFO("dbz3 tablero b2: objeto capsula: sorteo {} gastado por un rival, sin premio (0x27A980)", sorteo);
        return;
      }
      REXLOG_INFO("dbz3 tablero b2: objeto capsula (grupo {}, pieza {} = personaje {}): capsula {}", o.valor, f.n, f.c, id);
      if (id > 0) {
        g_premio_id = id;
        g_premio_t = -10;
        return;
      }
      return Aviso(T::T("Cápsula: no hay ninguna que puedas ganar.", "Capsule: none you can win."), 22);
    }
    case 6:   // tipo 6 -> FUN_00279FD0: -1 a las vidas (+1) sin bajar de 1; anims 124-129, sonido 0xF (antes: un aviso "Mr. Popo")
      // EU 0x279FD0 FUN_00279fd0 (-1 barra sin bajar de 1)
      f.barras = std::max(1, f.barras - 1);
      SubidaDeObjeto(f, 0, false, 124, 6, 0x0F, true);
      return Aviso(Nombre(f) + T::T(" pierde una barra de vida.", " loses a life bar."), 24);
  }
  std::snprintf(t, sizeof(t), T::T("Objeto de tipo %d.", "Item of type %d."), o.tipo);
  Aviso(t);
}

// EU 0x273160 FUN_00273160 (rejilla de distancias: byte en iGpffff8d24 con el ancho de la tabla iGpffff88b8 +0x20)
// Casillas que hay de `c` a cada casilla por los caminos, sin mirar las fichas (la tabla n x n de bytes del original,
// iGpffff8d24 en el ELF europeo; 255 = sin camino).
std::vector<int> Distancias(int c) {
  std::vector<int> d(g_d.casillas.size(), 255);
  if (c <= 0 || size_t(c) >= d.size()) return d;
  std::vector<int> cola{c};
  d[size_t(c)] = 0;
  for (size_t q = 0; q < cola.size(); ++q) {
    for (int v : g_d.casillas[size_t(cola[q])].vec) {
      if (v <= 0 || size_t(v) >= d.size() || d[size_t(v)] != 255) continue;
      d[size_t(v)] = d[size_t(cola[q])] + 1;
      cola.push_back(v);
    }
    // EU 0x272B00 FUN_00272b00 (primer anillo): si la casilla de partida es una alfombra (+0x10 == 3), su destino (+0x14)
    // tambien cuenta como distancia 1. Solo para la fila de partida: en la expansion el original pide `== 0`, que no se da.
    const auto& c0 = g_d.casillas[size_t(c)];
    if (q == 0 && c0.tipo == 3 && c0.destino > 0 && size_t(c0.destino) < d.size() && d[size_t(c0.destino)] == 255) {
      d[size_t(c0.destino)] = 1;
      cola.push_back(c0.destino);
    }
  }
  return d;
}
// TOPE_NODO: FUN_00278C20 y FUN_00273210. El destino inicial puede ser de contacto;
// si esta lleno, se busca desde el origen por distancia y numero, sin entrar en otro rival.
int CasillaLibreCercana(const Ficha& f, int destino) {
  if (!CasillaLlena(f, destino)) return destino;
  const std::vector<int> d = Distancias(f.casilla);
  for (int dist = 0; dist < 255; ++dist)
    for (size_t c = 1; c < d.size(); ++c)
      if (d[c] == dist && HuecoLibre(f, int(c)) >= 0) return int(c);
  return -1;
}
// EU 0x273180 FUN_00273180
// EU 0x273F40 FUN_00273f40
// EU 0x276B80 FUN_00276b80
// Paso de un rival como el tipo 4 del original (ELF 0x273F40 + 0x273180 + 0x276B80): elige la ficha del jugador mas
// cercana por los caminos (la primera con menos casillas), va a la vecina (en el orden 0..3 de la casilla, la primera)
// que deja menos casillas hasta ella y, si en esa vecina hay otro rival, se queda. -1 = no se mueve.
int PasoA(int desde, int meta);
int PasoHacia(int desde) {
  const std::vector<int> dd = Distancias(desde);
  int meta = -1, mejor = 255;
  for (const Ficha& f : g_f) {
    if (Activa(f) && f.jugador && dd[size_t(f.casilla)] < mejor) {
      mejor = dd[size_t(f.casilla)];
      meta = f.casilla;
    }
  }
  return PasoA(desde, meta);
}
// Paso de `desde` hacia la casilla `meta` (ELF 0x273180): la primera vecina con menos casillas hasta ella; si en esa
// vecina hay otro rival, se queda (0x276B80). -1 = no se mueve.
int PasoA(int desde, int meta) {
  if (meta <= 0 || meta == desde) return -1;
  // FUN_00273180 lee la fila de la VECINA (tabla[v * n + meta]); con la alfombra la tabla no es simetrica.
  int paso = -1, menor = 255;
  for (int v : g_d.casillas[size_t(desde)].vec) {
    if (v <= 0) continue;
    const int dv = Distancias(v)[size_t(meta)];
    if (dv < menor) {
      menor = dv;
      paso = v;
    }
  }
  // La guarda de FUN_00276B80 se aplica en FaseRival, con la ficha real y para TODOS los tipos de IA.
  // `desde` es una CASILLA, no un indice de g_f (correccion del paquete TOPE_NODO §3.6).
  return paso;
}

// Turno de los rivales. En el original cada pieza tiene un tipo de movimiento (registro +0x1C, tabla 0x378FE0) y su dato
// (+0x1D): 0 quieto, 1 encara a una ficha del jugador vecina, 2 va a la casilla del dato, 3 al azar, 4 persigue a la ficha
// contraria mas cercana, 5 sigue a la pieza del dato, 6 va a la contraria con menos barras, 7/8 van a la marca de objeto
// mas cercana (8 solo del tipo del dato). El tipo viene en T2 +3/+4 y lo cambian los guiones con la orden 50 (pieza, tipo,
// dato; ELF 0x293EE0 -> 0x276D80), que el port ejecuta. Medido en R7/b2/re_ia.md §3: no hay contador de turnos ni paridad
// (cada rival en juego con accion actua en cada fase enemiga; FUN_00278EE0), el paso no mira la ocupacion (tipos 3 y 7) y el
// contacto se comprueba DESPUES de entrar en la casilla (FUN_00235780 -> FUN_00235930 -> FUN_00278260). El port ya hacia
// las tres cosas asi; Saibaman y Dr. Gero tienen tipo 0 en los datos y por eso no se mueven.
// Script k de la fase: de sus ordenes se portea la 50 (tipo de movimiento de una pieza: pieza, tipo, dato; ELF 0x293EE0)
// y la 44 (salta a otro script, 0x294450). Las demas (dialogos, camara, apariciones, combates, objetos) van por OrdenEscena
// y Sucesos*; su lista y lo que llama cada una: E:/DBZ3HD_trabajo/R2/scr_ops.txt.
bool EscenaAbierta();
float OrdenEscena(int k, const std::array<int, 6>& o);
ImVec2 PosFicha(const Ficha& f);
float IrAPunto(Ficha& f, int orden, float x, float y, float ahora);   // ordenes 65/66
void ActualizarPuntos();                                              // llegada de las ordenes 65/66
float OrdenInterno(int k, const std::array<int, 6>& o) {
  // X0 (studies 5): traza de TODA orden ejecutada, solo en pruebas; tools/comparar_modo.py b2 la compara con el original.
  static const bool traza_ordenes = std::getenv("DBZ3_TEST_B2_ORDENES") != nullptr;
  if (traza_ordenes) REXLOG_INFO("dbz3 tablero b2: orden ejecutada {}", o[1]);
  float espera = 0;
  {
    if (o[1] >= 1 && o[1] <= 3 && o[2] >= 0 && o[2] < 2048) {   // banderas
      uint32_t& w = g_banderas[size_t(o[2]) >> 5];
      const uint32_t b = 1u << (o[2] & 31);
      w = o[1] == 1 ? (w | b) : o[1] == 2 ? (w & ~b) : (w ^ b);
      if (g_d.fase == 7 && o[2] >= 201 && o[2] <= 203 && std::getenv("DBZ3_TEST_B2_SUELO")) {
        const int casilla = o[2] == 201 ? 12 : o[2] == 202 ? 8 : 20;
        REXLOG_INFO("dbz3 tablero b2: suelo script {} bandera {}={} casilla {} ocupada {}", k, o[2],
                    Bandera(o[2]), casilla, ObjetoSuelo(casilla) != nullptr);
      }
      return espera;
    }
    // 58-62 (ELF 0x293CE0/0x293CA0/0x293C60/0x293C20/0x293BE0, tabla de ordenes 0x379EC0): 58-60 fijan el estado de
    // dibujo 0xF/0x10/0x11 y el clip +0x1C (L01: se carga del banco 334 y lo pinta DibFicha3D); 61/62 el angulo +0x24
    // (1/65536 de vuelta) y giran 0x800 por cuadro. 62 espera a llegar (0x37A020[62] = 1); 61 no.
    // EU 0x293CE0 FUN_00293ce0
    // EU 0x293CA0 FUN_00293ca0
    // EU 0x293C60 FUN_00293c60
    // EU 0x293C20 FUN_00293c20
    // EU 0x293BE0 FUN_00293be0
    // EU 0x2775F0 FUN_002775f0 (orden 62, espera)
    // EU 0x277630 FUN_00277630 (orden 61, sin esperar)
    if (o[1] >= 58 && o[1] <= 62) {
      for (Ficha& f : g_f) {
        if (f.n != o[2]) continue;
        if (o[1] <= 60) {
          // EU 0x277700 FUN_00277700 (58) / EU 0x277740 FUN_00277740 (60) / EU 0x277780 FUN_00277780 (59)
          // EU 0x277740 FUN_00277740
          // EU 0x277780 FUN_00277780
          f.anim_estado = o[1] == 58 ? 0x0F : o[1] == 60 ? 0x10 : 0x11;
          f.anim_b2 = o[3];
          f.anim_t0 = g_ahora;
          static bool aviso[3] = {};
          if (!aviso[o[1] - 58]) {
            aviso[o[1] - 58] = true;
            REXLOG_INFO("dbz3 tablero b2: B2 orden {}: estado 0x{:X}, clip +0x1C={}", o[1], f.anim_estado, f.anim_b2);
          }
        } else {
          f.giro_obj0 = GiroDeOrden(f, g_ahora);
          f.giro_obj1 = float(o[3] & 0xFFFF) * 6.2831853f / 65536.0f;
          f.giro_obj_activo = true;
          f.giro_obj_t0 = g_ahora;
          f.giro_obj_dur = std::fabs(Dif(f.giro_obj0, f.giro_obj1)) / kVelGiro;
          REXLOG_INFO("dbz3 tablero b2: B2 orden {}: pieza={} gira a {}/65536 ({:.1f} grados, {:.0f} cuadros){}", o[1],
                      o[2], o[3], f.giro_obj1 * 57.29578f, f.giro_obj_dur * 60.0f, o[1] == 62 ? ", espera" : "");
          return o[1] == 62 ? f.giro_obj_dur : 0.0f;
        }
      }
      return espera;
    }
    // EU 0x293B60 FUN_00293b60
    // EU 0x293AD0 FUN_00293ad0
    // EU 0x277540 FUN_00277540
    // 63/64 {pieza, casilla}: la pieza va andando a esa casilla (ELF 0x277540; -1 = la suya). 58-62 animan el modelo 3D de
    // la pieza (58-60 animacion +0x1C, 61/62 la giran hacia un angulo +0x24 en pasos de 0x800/0x10000) y 65/66 la llevan
    // a un punto del mapa (abajo, studies 2 G04).
    // B2-03 (desensamblado 0x293B60/0x293AD0 -> 0x277670 + 0x277540 -> 0x2734A0): pose +0 = 0xF y el registro VISUAL anda
    // al hueco o[4] de la casilla o[3] hasta llegar; la casilla logica (+8) NO cambia (antes: EmpezarPaso, que la movia).
    // ponytail: hueco -1 = el suyo; el original, con hueco -1, pisa la casilla con el hueco (fallo suyo, sin uso medido).
    if (o[1] == 63 || o[1] == 64) {
      for (Ficha& f : g_f) {
        if (f.n != o[2]) continue;
        const int cas = o[3] == -1 ? f.casilla : o[3];
        if (cas <= 0 || cas >= int(g_d.casillas.size())) break;
        // FUN_00273950, tabla 0x3A2C20 (desensamblado 0x2739A8-0x273A78): huecos 0-5; la III usa el 2 (guion 304: 64 {17, 3, 2})
        static constexpr float kHx[6] = {0.0f, 60.0f, -60.0f, -60.0f, 60.0f, 0.0f};
        static constexpr float kHy[6] = {0.0f, -20.0f, -20.0f, 20.0f, 20.0f, 30.0f};
        const int h = std::clamp(o[4] == -1 ? f.slot : o[4], 0, 5);
        const auto& c = g_d.casillas[size_t(cas)];
        espera = IrAPunto(f, o[1], c.x + kHx[h], c.y + kHy[h], g_ahora);
        PonerPose(f, -1, 0x0F);   // FUN_00277670
        REXLOG_INFO("dbz3 tablero b2: script {}: orden {}: {} anda al hueco {} de la casilla {} (casilla logica {})", k, o[1],
                    Nombre(f), h, cas, f.casilla);
      }
      return espera;
    }
    // EU 0x293A50 FUN_00293a50
    // studies 2 G04: 65/66 {pieza, x, y} (FUN_002774F0): la pieza anda a un punto del mapa a 4 px por cuadro (240 px/s),
    // sin cambiar su casilla logica. 65 no bloquea (tabla 0x37A020[65] = 0); 66 bloquea hasta llegar. Al llegar la
    // funcion original devuelve 2; aqui, si ya esta en el punto, se esperan esos 2 cuadros.
    // EU 0x2939C0 FUN_002939c0
    if (o[1] == 65 || o[1] == 66) {
      for (Ficha& f : g_f) {
        if (f.n != o[2]) continue;
        const float resta = IrAPunto(f, o[1], float(o[3]), float(o[4]), g_ahora);
        REXLOG_INFO("dbz3 tablero b2: B2 orden {}: pieza={} va a ({}, {}){}{}", o[1], o[2], o[3], o[4],
                    o[1] == 66 ? ", espera" : "", resta > 0.0f ? " (" + std::to_string(resta) + " s)" : "");
        return o[1] == 66 ? resta : 0.0f;
      }
      return espera;
    }
    // EU 0x293940 FUN_00293940
    // EU 0x2775D0 FUN_002775d0
    if (o[1] == 68) {   // 0x293940 FUN_00293940 -> FUN_002775D0 {pieza, angulo}: +0x20 del registro visual = el angulo ACTUAL
      // (1/65536 de vuelta); FUN_00274670 lo acerca al objetivo +0x24 (las ordenes 61/62) a 0x800 por cuadro: la pieza salta a
      // ese angulo y gira de vuelta al objetivo que tenia
      for (Ficha& f : g_f) {
        if (f.n != o[2]) continue;
        const float objetivo = GiroDeOrden(f, g_ahora);
        f.giro_obj0 = float(o[3] & 0xFFFF) * 6.2831853f / 65536.0f;
        f.giro_obj1 = objetivo;
        f.giro_obj_activo = true;
        f.giro_obj_t0 = g_ahora;
        f.giro_obj_dur = std::fabs(Dif(f.giro_obj0, f.giro_obj1)) / kVelGiro;
      }
      return espera;
    }
    // EU 0x294A40 FUN_00294a40
    // EU 0x292BD0 FUN_00292bd0
    // EU 0x292BA0 FUN_00292ba0
    if (o[1] == 85 || o[1] == 86) {
      // 0x277400 / 0x277270 escriben +0x3A; 0x274880 lo lee como +0x8A desde la ficha anterior.
      for (Ficha& f : g_f) {
        if (f.n != o[2]) continue;
        f.marca_guion = 0;
        if (o[1] == 86) {
          const bool acciones = std::any_of(g_f.begin(), g_f.end(), [&](const Ficha& a) {
            return a.n > 0 && Activa(a) && (f.jugador ? a.jugador && a.movs != 0 : a.rival && a.acciones != 0);
          });
          f.marca_guion = f.nube ? 2 : acciones ? 1 : 0;
        }
        REXLOG_INFO("dbz3 tablero b2: script {}: orden {}: marca pieza {} -> {}", k, o[1], f.n, f.marca_guion);
      }
      return espera;
    }
    if (o[1] == 34) {   // 0x27A290: otro campo (+0x20 del registro lógico)
      REXLOG_INFO("dbz3 tablero b2: script {}: orden {} ({}, {}): campo sin lector, sin efecto", k, o[1], o[2], o[3]);
      return espera;
    }
    // EU 0x293980 FUN_00293980
    // EU 0x2776A0 FUN_002776a0
    if (o[1] == 67) {   // 0x293980 FUN_00293980 -> FUN_002776A0 {pieza, x, y}: estado 0xF (el de las ordenes 58-60) y su
      // posicion visual (+0/+4 del registro de 0x50 B) = el punto (x, y) del mapa, de golpe (sin andar: no toca su casilla)
      for (Ficha& f : g_f) {
        if (f.n != o[2]) continue;
        f.punto = 2;
        f.punto_orden = 67;
        f.punto_x = f.punto_x0 = float(o[3]);
        f.punto_y = f.punto_y0 = float(o[4]);
        f.punto_t0 = g_ahora;
        f.punto_dur = 0;
        // EU 0x277670 FUN_00277670 (estado visual 0xF: el de las ordenes 58-60)
        f.anim_estado = 0x0F;
        f.anim_t0 = g_ahora;
        REXLOG_INFO("dbz3 tablero b2: script {}: orden 67: {} en el punto ({}, {})", k, Nombre(f), o[3], o[4]);
      }
      return espera;
    }
    // EU 0x293370 FUN_00293370
    // EU 0x293330 FUN_00293330
    // EU 0x27A100 FUN_0027a100
    if (o[1] == 80 || o[1] == 81) {   // 0x293370 FUN_00293370 -> FUN_0027A140 / EU 0x293330 FUN_00293330 -> FUN_0027A100:
      // 80 {pieza, otra}: los bytes +2 y +3 del registro de la pieza (0x69B7A0 + 0x24 n) = los de la otra; 81 {pieza, n}: se
      // les suma n (char) a los dos. +2 = acciones y +3 = tipo de movimiento (T2; el port solo acepta 0-8)
      Ficha *pa = nullptr, *pb = nullptr;
      for (Ficha& f : g_f) {
        if (f.n == o[2]) pa = &f;
        if (f.n == o[3]) pb = &f;
      }
      // +2 / +3 segun el bando ( EU 0x278F90 FUN_00278F90: al empezar el turno del jugador +2 = +3 = sus movimientos por turno EU 0x278EE0: las acciones del rival). OJO: el tipo de movimiento del rival es el +0x1C del registro, no el +3 (FUN_002791A0))
      auto campo = [](Ficha& f, int c) -> int& { return f.jugador ? (c == 2 ? f.movs : f.movs_turno) : (c == 2 ? f.acciones : f.acc_turno); };
      if (pa && o[1] == 80 && pb) {
        campo(*pa, 2) = campo(*pb, 2);
        campo(*pa, 3) = campo(*pb, 3);
      } else if (pa && o[1] == 81) {
        const int d = int8_t(o[3] & 0xFF);
        campo(*pa, 2) = (campo(*pa, 2) + d) & 0xFF;
        const int m = (campo(*pa, 3) + d) & 0xFF;
        campo(*pa, 3) = m;
      }
      REXLOG_INFO("dbz3 tablero b2: script {}: orden {} ({}, {})", k, o[1], o[2], o[3]);
      return espera;
    }
    // EU 0x293DA0 FUN_00293da0
    // EU 0x293D60 FUN_00293d60
    // EU 0x2936C0 FUN_002936c0
    // EU 0x293680 FUN_00293680
    if (o[1] == 55 || o[1] == 57 || o[1] == 72 || o[1] == 73) {   // colocar pieza / cambiar su ficha (ELF 0x27A370,
      // EU 0x27A3F0 FUN_0027a3f0
      // EU 0x276B30 FUN_00276b30
      // EU 0x276AD0 FUN_00276ad0
      // 0x27A3F0, 0x276B30, 0x276AD0): 55 {pieza, casilla}, 57 {pieza, otra} a la casilla de la otra, 72 {pieza, ficha},
      // 73 {pieza, otra}: la ficha de la otra
      Ficha* pa = nullptr;
      const Ficha* pb = nullptr;
      for (Ficha& f : g_f) {
        if (f.n == o[2]) pa = &f;
        if (f.n == o[3]) pb = &f;
      }
      if (!pa) return espera;
      if (o[1] == 55 && o[3] > 0 && o[3] < int(g_d.casillas.size())) pa->casilla = pa->desde = o[3];
      if (o[1] == 57 && pb) pa->casilla = pa->desde = pb->casilla;
      if (o[1] == 55 || o[1] == 57) pa->punto = 0;   // una colocacion nueva anula el punto de las ordenes 65/66
      // 72 {pieza, v} ( EU 0x2936C0 FUN_002936C0 -> FUN_00276B30): +1 del registro = vidas (FUN_002791A0 lo carga del byte +6 del T2 =
      // `barras`; FUN_00279F60 lo sube hasta 5 y FUN_0027A0D0 mira si es 0) y refresca la columna de vida; 73 {pieza, otra} ( EU 0x293680 ->
      // FUN_00276AD0): las vidas de la otra. (Antes se tomaban por el indice de retrato `idx`: error.)
      if (o[1] == 72) pa->barras = std::clamp(o[3], 0, 5);
      if (o[1] == 73 && pb) pa->barras = pb->barras;
      REXLOG_INFO("dbz3 tablero b2: script {}: orden {} ({}, {}) a {}", k, o[1], o[2], o[3], Nombre(*pa));
      return espera;
    }
    // EU 0x294840 FUN_00294840
    // EU 0x270130 FUN_00270130
    // EU 0x270140 FUN_00270140
    if (o[1] == 38) {
      auto dentro = [](int k) {
        return k >= 0 && k < int(g_d.textos.size()) && g_d.textos[size_t(k)].tex >= 0 && g_d.textos[size_t(k)].py > 0 &&
               g_d.textos[size_t(k)].py < 448;
      };
      if (dentro(o[2]) || dentro(o[3])) {
        if (g_mensajes.empty()) {   // nueva ventana: D_CLEAR arranca su entrada
          g_mensaje_t = -10;
          g_msg_cerrando = false;
          g_msg_cierre = -10;
        }
        g_mensajes.push_back({o[2], o[3]});
        REXLOG_INFO("dbz3 tablero b2: script {}: mensaje {} y {}", k, o[2], o[3]);
      }
      return espera;
    }
    if (o[1] == 39) {   // espera a la X (A) del jugador (0x2947B0; ver g_espera_x)
      g_espera_x = true;
      REXLOG_INFO("dbz3 tablero b2: script {}: orden 39, espera a que pulses A", k);
      return espera;
    }
    // EU 0x293740 FUN_00293740 (orden 70: capsula para el personaje de la pieza)
    if (o[1] == 70 || o[1] == 8) {   // capsula de premio con su ventana (ver g_premio_id)
      // 8 {grupo} (FUN_00295C10, b2.c:239395): igual que la 70 pero sin pieza (mascara = todos tus personajes); la usan
      // los guiones de despues de vencer a un Saibaman (fase I: 62/64 -> grupo 35).
      const int pj = o[1] == 8 ? -1 : PersonajeDe(o[3]);
      // EU 0x2835F0 FUN_002835f0 (capsula al azar del #SKA del grupo, usable por el personaje y no al maximo)
      const int id = dbz3::pasarela::nave::CapsulaAlAzar(o[2], pj);
      REXLOG_INFO("dbz3 tablero b2: script {}: orden {} (grupo {}, pieza {} = personaje {}): capsula {}{}", k, o[1], o[2],
                  o[1] == 8 ? 0 : o[3], pj, id, id ? (dbz3::pasarela::nave::CapsulaNueva(id) ? " nueva" : "") : " (ninguna: no hay ventana)");
      if (id > 0) {
        g_premio_id = id;
        g_premio_t = -10;
      }
      return espera;
    }
    // EU 0x292EA0 FUN_00292ea0 (83, ataque) / EU 0x292C00 FUN_00292c00 (84, defensa)
    // EU 0x292C00 FUN_00292c00
    if (o[1] == 83 || o[1] == 84) {   // "攻/防 +N" sobre la pieza (ver Subida)
      Subida s;
      s.n = o[2];
      s.signo = o[3];
      s.signo_cifra = s.signo;   // Ordenes 83/84: conservan su propio signo y duracion.
      s.valor = o[4] & 0xFF;   // FUN_0027BD00: (u16)(a2 & 0xFF)
      s.defensa = o[1] == 84;
      s.snd110 = s.defensa ? 0x12 : 0x0C;   // 0x292EA0/0x292C00: sonido del canal 3 a los 110 cuadros (0x0C 攻 / 0x12 防)
      s.t0 = g_ahora;
      const auto& la = g_d.life_ama;
      float cuadros = 120;   // signo 0: 120 cuadros (b2.c:237739)
      if (s.signo != 0) {
        cuadros = 0;
        for (int j = 0; j < 4; ++j) {
          const int an = (s.defensa ? 120 : 116) + j;   // tablas 0x37A090 / 0x37A080 del ELF
          if (an < int(la.size())) cuadros = std::max(cuadros, la[size_t(an)].dur - 1);
        }
      } else {
        SonidoCanal3(13);   // 0x0D al empezar (b2.c:237736)
        s.sonado = true;
      }
      g_subidas.push_back(s);
      REXLOG_INFO("dbz3 tablero b2: script {}: orden {} ({} {}{}) en la pieza {}: {:.0f} cuadros", k, o[1],
                  s.defensa ? "defensa" : "ataque", s.signo ? "+" : "-", s.valor, s.n, cuadros);
      return cuadros / 60.0f;
    }
    // EU 0x294A80 FUN_00294a80
    // EU 0x294A00 FUN_00294a00
    // EU 0x2949C0 FUN_002949c0
    // EU 0x293E20 FUN_00293e20
    // EU 0x293DE0 FUN_00293de0
    if (o[1] == 33 || o[1] == 35 || o[1] == 36 || o[1] == 53 || o[1] == 54) {
      // EU 0x27A4B0 FUN_0027a4b0
      // EU 0x27A6E0 FUN_0027a6e0
      // EU 0x276D10 FUN_00276d10
      // EU 0x276E10 FUN_00276e10
      // EU 0x276DE0 FUN_00276de0
      // 33 {pieza} (FUN_0027A4B0): estado de la pieza (+6 & 0xF) = 1, fuera del tablero hasta que la 32 la vuelva a
      //   poner (= 2, FUN_0027A6E0). 35/36 {pieza, n} (FUN_00276E10/00276DE0): +0x10 / +0x12 += n (ataque / defensa, los
      //   mismos que la daga y la armadura). 53/54 {pieza, n} (FUN_00276D10/00276CF0): +0x16 / +0x14 = n (ki y vida del
      //   siguiente combate: FUN_00279050 los copia al bloque del combate 0x69932A/0x69932C, b2.c:223404). El combate de B3
      //   todavia no recibe el ki ni la vida de la pieza (el consumidor, pasarela_misiones.cpp, no es de este fichero): se
      //   guardan y viajan en out[8..13], pero nadie los aplica. Sin medir el campo +0x16 de B2 no se inventa su escala.
      for (Ficha& f : g_f) {
        if (f.n != o[2]) continue;
        if (o[1] == 33) {
          if (!f.oculta && !f.fuera && f.c != kSaibaman && REXCVAR_GET(dbz3_b2_fichas_continuas))
            f.salida_t = g_ahora;
          f.oculta = true;
          REXLOG_INFO("dbz3 tablero b2: script {}: orden 33: {} sale del tablero", k, Nombre(f));
        } else if (o[1] == 35 || o[1] == 36) {
          // DS45: +0x10/+0x12 son i16 y el original suma con desbordamiento de 16 bits (FUN_00276e10/00276de0)
          if (o[1] == 35) f.ataque = int16_t(f.ataque + int16_t(o[3]));
          else f.defensa = int16_t(f.defensa + int16_t(o[3]));
          REXLOG_INFO("dbz3 tablero b2: script {}: orden {}: {} {} {:+d} (ahora {})", k, o[1], Nombre(f),
                      o[1] == 35 ? "ataque" : "defensa", int16_t(o[3]), o[1] == 35 ? f.ataque : f.defensa);
        } else {
          // EU 0x276CF0 FUN_00276cf0 (vida +0x14; la 53 es EU 0x276D10, ki +0x16)
          (o[1] == 53 ? f.ki_b2 : f.vida_b2) = int16_t(o[3]);
          REXLOG_INFO("dbz3 tablero b2: script {}: orden {}: {} {} = {}", k, o[1], Nombre(f), o[1] == 53 ? "ki" : "vida",
                      int16_t(o[3]));
        }
      }
      return espera;
    }
    // EU 0x294660 FUN_00294660 (41, fase superada) / EU 0x294510 FUN_00294510 (42, final del Mundo Dragon) / 0x2944A0 (43)
    // EU 0x294510 FUN_00294510
    if (o[1] == 41 || o[1] == 42 || o[1] == 43) {   // fin de la fase (ver g_fase_sig)
      if (o[1] == 43) {
        g_estado = kPerdida;
        g_espera_x = false;   // DS131: la orden 39 pendiente no debe sobrevivir al fin de la fase
        BorrarEstadoFase();   // derrota: el reintento empieza la fase de cero
        g_cierre_esc = CierreEscena::kEscena10Dato0;
        g_cierre_paso = 0;
        REXLOG_INFO("dbz3 tablero b2: script {}: orden 43, fase {} perdida -> escena 10 dato 0", k, g_d.fase + 1);
      } else {
        g_fase_sig = o[1] == 41 ? std::clamp(o[2], 0, kFases - 1) : -1;
        g_estado = kGanada;
        if (o[1] == 41) {
          GuardarProgreso("tablero_b2_fase", g_fase_sig);
          GuardarBanderas(false);   // EU 0x238320 FUN_00238320
          BorrarEstadoFase();
        } else {
          CerrarCampanaB2();
        }
        g_cierre_esc = o[1] == 41 ? CierreEscena::kEscena9 : CierreEscena::kEscena11;
        g_cierre_paso = 0;
        // FUN_0029EDD0: el final con menos de 7 Bolas pide capsula del grupo 1, 0x21..0x23 o 0x24..0x26
        // segun el numero de Bolas y la clase del lider del ranking (RankGrupo); se sortea al pasar a la escena 10 dato 1.
        REXLOG_INFO("dbz3 tablero b2: script {}: orden {}, fase {} completada (siguiente {}, bolas {:#x}) -> escena {}", k, o[1],
                    g_d.fase + 1, g_fase_sig + 1, g_bolas, o[1] == 41 ? 9 : 11);
      }
      VolcarEstado("cierre");     // J0: orden 41/42/43 (fin de fase)
      VolcarEstado("desenlace");
      return espera;
    }
    // EU 0x2938A0 FUN_002938a0 (orden 69) -> EU 0x2A3DE0 FUN_002a3de0 (crea la tarea 0x2A2550 con el contador)
    // EU 0x2A3DE0 FUN_002a3de0
    if (o[1] == 69) {
      int libres = 0;
      for (int c : g_cand) libres += g_f[size_t(c)].fuera;
      g_elegir = std::min(o[2], libres);
      g_marcadas.clear();
      g_conf = -1;
      g_comp = 0;
      REXLOG_INFO("dbz3 tablero b2: script {}: eleccion de {} aliado(s) entre {}", k, g_elegir, libres);
      return espera;
    }
    // EU 0x2933B0 FUN_002933b0
    // EU 0x293630 FUN_00293630
    // 75 = 0x2935E0 (canal 3, una vez), 76 = 0x293590 (canal 4, una vez), 77 = 0x2934F0 (canal 0, en bucle cada a1 cuadros hasta el
    // fin de la escena), 78 = 0x293450 (canal 3, en bucle); 74 = 0x293630 y 79 = 0x2933B0 los otros dos de la tabla 0x379EC0
    // EU 0x2935E0 FUN_002935e0
    // EU 0x293590 FUN_00293590
    // EU 0x2934F0 FUN_002934f0
    // EU 0x293450 FUN_00293450
    if (o[1] >= 74 && o[1] <= 79 && !g_iso_b2.empty()) {   // sonido {id, cuadros}: ELF 0x293630..0x2933B0
      // 74/75/76 una vez, 77/78/79 en bucle cada a1 cuadros; tipo 0/3/4. Tipo 4 = banco de la fase (DATA_<idioma> 156+3k:
      // cuerpo, 157+3k indice de 19 sonidos); tipo 3 = banco general (142/143, 26 sonidos; el id 22 de la orden 75 no cabe
      // en los 19 de la fase). Tipo 0 (nunca aparece) = el de la fase. R7 b2_sonido.
      const int tipo = (o[1] - 74) % 3 == 1 ? 3 : (o[1] - 74) % 3 == 2 ? 4 : 0;
      const int cuerpo = tipo == 3 ? 142 : 156 + 3 * std::max(g_d.fase, 0);
      const float vol = VolumenB2(false, 0.7f);
      REXLOG_INFO("dbz3 tablero b2: script {}: orden {}: sonido tipo {} id {} ({})", k, o[1], tipo, o[2],
                  o[1] >= 77 ? "bucle" : "una vez");
      const bool prueba = std::getenv("DBZ3_TEST_MUSICA") != nullptr;
      // B2-P10: la misma linea de traza que SonidoCanal (DBZ3_TEST_B2T_AUDIO), para que los sonidos del guion entren en la
      // secuencia b2-sonidos (canal = tipo 0/3/4 de la orden).
      if (std::getenv("DBZ3_TEST_B2T_AUDIO"))
        REXLOG_INFO("dbz3 b2t: audio cuadro {:.3f} canal {} id {}", g_ahora * 60.0f, tipo, o[2]);
      OirSonidoPs2(g_iso_b2, g_loc_afs, cuerpo, o[2], tipo, prueba ? 1.0f : vol,
                   o[1] >= 77 ? std::max(o[3], 1) * 1000 / 60 : 0, prueba);
      return espera;
    }
    // EU 0x293700 FUN_00293700 (orden 71: pista de musica en 0x6992DB)
    if (o[1] == 71) {   // musica (uRam006992DB = a0)
      g_musica = o[2] >= 0 ? o[2] : MusicaFaseB2(g_d.fase);
      REXLOG_INFO("dbz3 tablero b2: script {}: musica {} (ADX_US {})", k, o[2], PistaB2(o[2]));
      return espera;
    }
    // EU 0x293140 FUN_00293140
    if (o[1] == 82) {   // variante del Goku del tablero (ELF 0x293140): CMN 339/340 + bit 0x04 de 0x6992DC
      g_fusion_tablero = true;
      VarianteGoku();
      REXLOG_INFO("dbz3 tablero b2: script {}: orden 82 (variante de Goku)", k);
      return espera;
    }
    // EU 0x276D30 FUN_00276d30
    // studies 2 G04: orden 52 {pieza, a0, a1} (FUN_00276D30): +0x19 (byte) = a1 (forma) y +0x1A (word) = a0 (traje),
    // los que el combate copia a 0x699322/0x699342. Se conserva la anchura del registro (byte/word); la forma se
    // traduce en Combate/FormaTableroB3 y las absorciones de Bu (c47/48/50/51) llevan su traje de B3
    // (TrajeAbsorcionB2), no el indice crudo de B2.
    // EU 0x293E60 FUN_00293e60
    if (o[1] == 52) {
      for (Ficha& f : g_f) {
        if (f.n != o[2]) continue;
        f.forma_b2 = o[4] & 0xFF;
        f.traje_b2 = o[3] & 0xFFFF;
        REXLOG_INFO("dbz3 tablero b2: B2 orden 52: pieza={} forma={} traje={}", o[2], f.forma_b2, f.traje_b2);
      }
      return espera;
    }
    // EU 0x276D60 FUN_00276d60
    // studies 2 G04: orden 51 {pieza, a} (FUN_00276D60): +0x18 (byte) = a. El combate copia el +0x18 del rival a
    // 0x699365 (COM del rival). Se guarda por ficha y se entrega a pasarela_misiones con b2::ComRivalB2().
    // EU 0x293EA0 FUN_00293ea0
    if (o[1] == 51) {
      for (Ficha& f : g_f) {
        if (f.n != o[2]) continue;
        f.com_b2 = o[3] & 0xFF;
        REXLOG_INFO("dbz3 tablero b2: B2 orden 51: pieza={} com={}", o[2], f.com_b2);
      }
      return espera;
    }
    // EU 0x276D80 FUN_00276d80 (orden 50: +0x1C/+0x1D del registro = tipo y dato de movimiento)
    // EU 0x293EE0 FUN_00293ee0 -> EU 0x276D80 FUN_00276d80: orden 50, tipo de movimiento y su dato
    if (o[1] == 50) {
      for (Ficha& f : g_f) {
        if (f.n != o[2]) continue;
        f.mov = o[3];
        f.mov_p = o[4];
        REXLOG_INFO("dbz3 tablero b2: script {}: {} pasa al movimiento {} ({})", k, Nombre(f), f.mov, f.mov_p);
      }
      return espera;
    }
    // EU 0x276CD0 FUN_00276cd0 (fila de sprites del Saibaman: +0x1E del registro)
    // EU 0x293D20 FUN_00293d20
    if (o[1] == 56) {   // modo del Saibaman (FUN_00293d20 -> FUN_00276cd0, b2.c:238336-238344): fila de sprites del #AMA
      for (Ficha& f : g_f) {
        if (f.n != o[2]) continue;
        f.modo = o[3];
        REXLOG_INFO("dbz3 tablero b2: script {}: {} pasa al modo de Saibaman {}", k, Nombre(f), f.modo);
      }
      return espera;
    }
    return OrdenEscena(k, o);
  }
}

// Los guiones corren como hilos (ELF 0x295F20): las ordenes con el mismo paso (primer campo) a la vez y el paso siguiente
// cuando acaban las que esperan (orden 7, efectos 28, andar, camara, ventanas). La 44 salta a otro guion sin volver.
struct Hilo {
  int guion = 0;
  size_t i = 0;
  float hasta = 0;
  // R20 dsFLUIDEZ_3: vigilante (un hilo parado no puede bloquear el turno para siempre)
  size_t i_vigilada = 0;
  float t_vigilada = 0;
  bool vigilado = false;
  int foco_aliado = -1;
};
std::vector<Hilo> g_hilos;
// EU 0x2960C0 FUN_002960c0 (arranque del interprete de guiones: fija la tabla y el hilo de entrada)
void Guion(int k, int prof) {
  (void)prof;
  if (k < 0 || k >= int(g_d.guiones.size()) || g_d.guiones[size_t(k)].empty()) return;
  if (g_hilos.size() < 32) g_hilos.push_back({k, 0, g_ahora});
}
bool HilosOcupados() { return !g_hilos.empty(); }

// ---- Escenas, efectos y camara de los guiones (escenas: tras Tex) ----
void AbrirEscena(int letra, int n);
void AbrirMensajeSpx(int orden, int a0);
bool SpxAvanzar(int id, int orden, bool prevision = false);   // R20 dsFLUIDEZ_3: avanza la VM del #SPX por cuadros (definida abajo)
// Efectos de los guiones (18/27 en una casilla, 19/28 en una pieza: los 29-43 y 59-73 son el Saibaman que brota) y la
// camara (9, 11: a una pieza). El banco SI es el del original: FUN_0023B900/FUN_0026ED50 dibujan sobre uRam00698DC4, que es
// el #AMA 343+5k de la fase (las texturas, uRam00698DA4, son DATA_<idioma> 146+k); d.textos es justo ese #AMA y PonerEfecto
// usa su animacion y duracion (max(+0x20,+0x24) = FUN_00245C00). La pieza sembrada sale de su agujero (DibPieza) y las demas
// aparecen con el destello de su brote.
// Camara de los guiones (ELF: ordenes 9-12 = 0x295BD0.. con paso lineal FUN_0023ACB0, 5 px por cuadro y por eje hasta
// llegar; 13-16 = suave FUN_0023AF30, 1/12 de la distancia por cuadro, durante a1 cuadros). 9/10/13/14 van a la casilla
// a0 (la tabla de 0x34 B de la cabecera +0x24 = T1), 11/12/15/16 a la pieza a0. Se queda alli mientras corren los guiones.
int g_cam_pieza = -1, g_cam_casilla = 0;
bool g_cam_script = false, g_cam_lineal = false;
ImVec2 g_cam_desv(0, 0);   // ordenes 10/12/14/16: el punto sale en (412, 200) de la pantalla en vez de en el centro (320, 224)
float g_cam_hasta = -10;
ImVec2 PosFicha(const Ficha& f);
// Efectos de los guiones (b2.c). Cada orden crea una tarea cuyo +0x34 = a0 (animacion del banco uRam00698DC4 = #AMA 343+5k),
// +0x38/+0x3C = a1/a2 y +0x40 = a3; el tiempo +0x30 sube fGpffff866c por cuadro. Familias (todas dibujan con el mismo
// parametro 0xB000/0xAA00 de 0x379EA0):
//   en un punto del mapa (a1, a2) FUN_0023B900:  17 EU 0x295860 una vez | 20 EU 0x295590 en bucle hasta la orden 37 
//     23 EU 0x2952A0 a3 veces | 26 EU 0x294FC0 una vez, bloquea | 29 EU 0x294CE0 a3 veces, bloquea
//   en la casilla a1 (FUN_00273AD0): 18 EU 0x295780 | 21 EU 0x2954A0 | 24 EU 0x2951B0 | 27 EU 0x294EE0 | 30 EU 0x294BE0
//   en la pieza a1 (FUN_0027A790):   19 EU 0x2956A0 | 22 EU 0x2953B0 | 25 EU 0x2950C0 | 28 EU 0x294E00 | 31 EU 0x294AE0
//   en un punto de la pantalla de 640x448 (a1, a2) FUN_0023B640: 45 EU 0x294360 | 46 EU 0x294250 | 47 EU 0x294140 
//     48 EU 0x294040 (bloquea) | 49 EU 0x293F20 (bloquea)
// "a3 veces": la tarea resta 1 a +0x40 en CADA cuadro con el tiempo ya pasado de la duracion (el tiempo no se reinicia), asi
// que dura la animacion + a3 cuadros (no es un retraso: el port lo usaba como retraso). Bloquean las ordenes con 1 en la
// tabla 0x37A020 (26-31, 48, 49): el guion espera a que la tarea ponga uGpffff8db8 = 1 al acabar.
struct Efecto {
  int k = 0;
  float x = 0, y = 0, t0 = 0, dur = 0;
  bool bucle = false, pantalla = false;   // bucle: hasta la orden 37; pantalla: x, y de la pantalla de 640x448 (sin camara)
  bool ama397 = false;   // R23 B2-07: anim del CMN 397 (uRam00698DCC), sin modulo: se pinta hasta su duracion (FUN_002729f0)
};
std::vector<Efecto> g_efectos;
bool EsSiembraB2(int patron) {
  // CMN 343/358/383, grupos del guion T6. Las cinco ternas de
  // cada color terminan con los patrones de la ficha en reposo.
  return (g_d.fase == 0 && ((patron >= 29 && patron <= 43) || (patron >= 59 && patron <= 73))) ||
         (g_d.fase == 3 && patron >= 6 && patron <= 80) ||
         (g_d.fase == 8 && patron >= 4 && patron <= 78);
}
float PonerEfecto(int k, float x, float y, float retraso, int extra = 0, bool bucle = false, bool pantalla = false) {
  if (k < 0 || k >= int(g_d.textos.size())) return 0;
  const float cuadros = std::max(1.0f, g_d.textos[size_t(k)].dur);
  const bool siembra = !pantalla && EsSiembraB2(k);
  const float dur = siembra && g_b2_pal && !bucle ? (CamposPal(cuadros) + extra) / 50.f :
                    (bucle ? 1e9f : cuadros + float(extra)) / 60.f;
  if (g_efectos.size() < 500) {
    Efecto ef{k, x, y, g_ahora + retraso, dur, bucle, pantalla};
    auto it = g_efectos.end();
    if (siembra) {
      // 0x23B900. En las ternas la Z es constante en todas sus claves.
      auto z = [](int id) {
        const auto& cl = g_d.textos[size_t(id)].claves;
        return cl.empty() ? 0.f : cl.front()[7];
      };
      while (it != g_efectos.begin()) {
        const auto& p = *std::prev(it);
        if (p.t0 != ef.t0 || p.x != x || p.y != y || p.ama397 || p.pantalla || !EsSiembraB2(p.k) || z(p.k) > z(k)) break;
        --it;
      }
    }
    g_efectos.insert(it, ef);
  }
  return bucle ? 0.0f : retraso + dur;
}
// R23 B2-07: EU 0x272DA0 FUN_00272da0 -> tarea EU 0x2729F0 FUN_002729f0: las anims de la tabla (0x378F20 Dende = 6-9,
// 0x378F40 alfombra = 12-15) del #AMA de uRam00698DCC (CMN 397, comprobado en el codigo: lw 0x698DCC en 0x272A3C/0x272E60;
// antes el port usaba el banco 343+5k) en la casilla; cada una hasta su duracion y la tarea acaba con la mas larga.
float PonerEfectos397(int k0, int k1, float x, float y, float retraso) {
  float dur = 0;
  for (int k = k0; k <= k1 && k < int(g_d.life_ama.size()); ++k) {
    const float c = std::max(1.0f, g_d.life_ama[size_t(k)].dur);
    dur = std::max(dur, c);
    if (g_efectos.size() < 500) g_efectos.push_back({k, x, y, g_ahora + retraso, c / 60.0f, false, false, true});
  }
  return dur;   // unidades de la animacion #AMA; el consumidor decide el reloj de la tarea
}
// EU 0x294970 FUN_00294970 orden 37: pone uGpffff8dd4 = 1 durante un cuadro (+0x34 pasa de 0 a 1 y al siguiente cuadro lo
// baja y se borra): las tareas en bucle (20-22, 46) lo ven y se borran.
void FinBucleEfectos() {
  g_efectos.erase(std::remove_if(g_efectos.begin(), g_efectos.end(), [](const Efecto& e) { return e.bucle; }), g_efectos.end());
}
void Aparecer(Ficha& f, const char* por) {
  if (!f.oculta) return;
  f.salida_t = -10;
  f.oculta = false;
  RecalcularSlots();
  f.brote_t = f.reposo_t = g_ahora;
  if (std::getenv("DBZ3_TEST_B2_ANIM")) REXLOG_INFO("dbz3 tablero b2: aparece {} mov={} modo={} brote_t={}", Nombre(f), f.mov, f.modo, f.brote_t);
  REXLOG_INFO("dbz3 tablero b2: aparece {} en la casilla {} ({})", Nombre(f), f.casilla, por);
}
float OrdenEscena(int k, const std::array<int, 6>& o) {
  (void)k;
  switch (o[1]) {
    // EU 0x2929A0 FUN_002929a0
    case 4: case 5: case 6:   // FUN_002929A0: #SPX de CMN 450 / 612 / 943 + a0 = ventana de mensaje M/P/T (AbrirMensajeSpx)
      // M11 (mod opcional b2.efectos_spx): las ventanas de mensaje de las ordenes 4/5/6 las ensena el port desde
      // R7/b2/INFORME_shenron.md; el mod solo las enciende o apaga. Sin el mod instalado vale el defecto del port
      // (salen); con el instalado manda su casilla (activado: salen; desactivado: no, se espera su tiempo).
      // (Para que el defecto sin mod sea no verlas: cambiar por `if (!dbz3::opcional::Activo("b2.efectos_spx")) return 0.3f;`.)
      if (dbz3::opcional::Desactivado("b2.efectos_spx")) return 0.3f;
      AbrirMensajeSpx(o[1], o[2]);
      return 0.3f;
    // EU 0x295D50 FUN_00295d50
    case 7:   // espera (cuadros de 60 Hz); DS45: el original suma el delta de cuadro hasta a0, sin tope
      return std::max(0.0f, float(o[2]) / 60.0f);
    // EU 0x295BD0 FUN_00295bd0
    // EU 0x295B90 FUN_00295b90
    // EU 0x295B50 FUN_00295b50
    // EU 0x295B10 FUN_00295b10
    // EU 0x295AA0 FUN_00295aa0
    // EU 0x295A30 FUN_00295a30
    // EU 0x2959C0 FUN_002959c0
    // EU 0x295950 FUN_00295950
    // EU 0x273050 FUN_00273050
    // EU 0x273000 FUN_00273000
    // EU 0x276EC0 FUN_00276ec0
    // EU 0x276E80 FUN_00276e80
    // EU 0x273100 FUN_00273100
    // EU 0x2730B0 FUN_002730b0
    // EU 0x276F10 FUN_00276f10
    case 9: case 10: case 11: case 12: case 13: case 14: case 15: case 16: {
      const bool pieza = o[1] == 11 || o[1] == 12 || o[1] == 15 || o[1] == 16;
      ImVec2 meta(-1, -1);
      g_cam_pieza = -1;
      if (pieza) {
        for (size_t i = 0; i < g_f.size(); ++i)
          if (g_f[i].n == o[2]) {
            g_cam_pieza = int(i);
            meta = PosFicha(g_f[i]);
          }
      } else if (o[2] > 0 && o[2] < int(g_d.casillas.size())) {
        g_cam_casilla = o[2];
        meta = ImVec2(g_d.casillas[size_t(o[2])].x, g_d.casillas[size_t(o[2])].y);
      }
      if (meta.x < 0) return 0;
      // 0x295BD0/0x295B90/0x295B50/0x295B10 (9-12, lineal FUN_0023ACB0) y 0x295AA0/0x295A30/0x2959C0/0x295950 (13-16, suave
      // FUN_0023AF30): 9, 11, 13, 15 centran el punto (FUN_00273050/00276EC0/00273100/00276FF0: esquina = punto - pantalla/2);
      // 10, 12, 14, 16 (FUN_00273000/00276E80/002730B0/00276F10) lo dejan en el sitio (412, 200) de la pantalla: esquina = punto - (412, 200)
      g_cam_desv = o[1] % 2 == 0 ? ImVec2(320.0f - 412.0f, 224.0f - 200.0f) : ImVec2(0, 0);
      meta.x += g_cam_desv.x;
      meta.y += g_cam_desv.y;
      g_cam_script = true;
      g_cam_lineal = o[1] <= 12;
      // DS45: el original espera a que la camara llegue (0x295BD0 -> FUN_00273050/00273000) o a que pasen a1 cuadros
      // (0x295AA0... suave); sin topes. 5 px por cuadro = 300 px/s.
      if (g_cam_lineal)
        return std::max(std::fabs(meta.x - g_cam_x), std::fabs(meta.y - g_cam_y)) / 300.0f;
      return std::max(0.0f, float(o[3]) / 60.0f);
    }
    // EU 0x295860 FUN_00295860
    // EU 0x295590 FUN_00295590
    // EU 0x2952A0 FUN_002952a0
    // EU 0x294FC0 FUN_00294fc0
    // EU 0x294CE0 FUN_00294ce0
    // EU 0x295780 FUN_00295780
    // EU 0x2954A0 FUN_002954a0
    // EU 0x2951B0 FUN_002951b0
    // EU 0x294EE0 FUN_00294ee0
    // EU 0x294BE0 FUN_00294be0
    // EU 0x2956A0 FUN_002956a0
    // EU 0x2953B0 FUN_002953b0
    // EU 0x2950C0 FUN_002950c0
    // EU 0x294E00 FUN_00294e00
    // EU 0x294AE0 FUN_00294ae0
    // EU 0x294360 FUN_00294360
    // EU 0x294250 FUN_00294250
    // EU 0x294140 FUN_00294140
    // EU 0x294040 FUN_00294040
    // EU 0x293F20 FUN_00293f20
    case 17: case 20: case 23: case 26: case 29: case 21: case 24: case 27: case 30: case 18: case 22: case 25: case 28: case 31:
    case 19: case 45: case 46: case 47: case 48: case 49: {
      const int op = o[1];
      const bool pant = op >= 45;
      const int fam = pant ? 3 : (op - 17) % 3;   // 0 punto, 1 casilla, 2 pieza (17-19, 20-22, ...: de tres en tres)
      const int var = pant ? (op == 45 ? 0 : op == 46 ? 1 : op == 47 ? 2 : op == 48 ? 3 : 4) : (op - 17) / 3;   // 0 una vez, 1 bucle, 2 a3 veces, 3 una vez+bloquea, 4 a3 veces+bloquea
      const bool bucle = var == 1, cuenta = var == 2 || var == 4, bloquea = var == 3 || var == 4;
      const int extra = cuenta ? std::max(1, o[5]) : 0;
      float x = float(o[3]), y = float(o[4]);
      bool hay = true;
      // EU 0x273AD0 FUN_00273ad0: centro (x, y) de la casilla de la tabla iGpffff88b8 +0x24
      if (fam == 1) {   // casilla a1 (FUN_00273AD0)
        hay = o[3] > 0 && o[3] < int(g_d.casillas.size());
        if (hay) x = g_d.casillas[size_t(o[3])].x, y = g_d.casillas[size_t(o[3])].y;
      } else if (fam == 2) {   // pieza a1 (FUN_0027A790)
        hay = false;
        for (Ficha& f : g_f)
          if (f.n == o[3]) {
            hay = true;
            // 0x2956A0 situa el efecto en la pieza. La alta la hace 32.
            if (f.c != kSaibaman && (op == 19 || op == 28)) Aparecer(f, "brota");
            x = PosFicha(f).x, y = PosFicha(f).y;
          }
      }
      // Orden 19 (EU 0x2956A0), ejecutada sin juego con tools/mips_perfil.py: NO bloquea el guion (0x37A020[19] = 0); su tarea
      // vive max(+0x20,+0x24) del efecto / 1,2 por cuadro (efectos 15/16/17: 110/118/126 cuadros = las 354 llamadas grabadas
      // en la fase 8). Es lo que hace PonerEfecto (dur/60 s) y bloquea = false: igual que el original, no hay que esperar mas.
      const float d = hay ? PonerEfecto(o[2], x, y, 0, extra, bucle, pant) : 0.0f;
      if (!bloquea) return 0.0f;   // DS45: el original espera la senal de fin de la tarea (no hay tope de 6 s)
      if (d > 8.0f) {   // R20 dsFLUIDEZ_3: tope de seguridad; estos efectos duran ~2 s (tabla de duraciones del #AMA)
        REXLOG_WARN("dbz3 tablero b2: efecto {} de la orden {} duraria {:.1f} s: se corta a 8 s", o[2], op, d);
        return 8.0f;
      }
      return d;
    }
    case 37:   // 0x294970 FUN_00294970: fin de los efectos en bucle
      FinBucleEfectos();
      return 0;
    // EU 0x294AB0 FUN_00294ab0
    case 32:
      for (Ficha& f : g_f)
        if (f.n == o[2]) {
          Aparecer(f, "orden 32");   // la charla de Raditz y Nappa es la orden 4 siguiente del guion 301 (M001 = loc 207)
          // 0x27A6E0 llama a 0x278030. La semilla y el brote ya los
          // dibujo el guion. La ficha entra con animacion 0 y tiempo 0.
          if (f.c == kSaibaman && REXCVAR_GET(dbz3_b2_saibaman_reinicio)) {
            PonerPose(f, -1, 0);
            f.reposo_t = g_ahora;
          }
          // A2b: FUN_0027A6E0 pone el estado 2 (en el tablero) tambien a las piezas de reserva del jugador (T2 +2 = 0): en la
          // fase III Goku y Vegeta salen asi en el guion 301 (medido en PCSX2: estado 0x12 con la lista abierta).
          if (!f.rival && f.fuera) {
            f.fuera = false;
            f.jugador = true;
            f.bando |= 4;   // eB2b: 0x12 = bando del jugador; sin el bit Goku (fase III) no se pintaba en 3D ni contaba como lider
            f.movs = f.movs_turno = 1;
            f.brote_t = g_ahora;
            RecalcularSlots();
            if (f.n == 1) g_sel = int(&f - g_f.data());
          }
          if (Activa(f)) RankIncorporar(f);
        }
      return 0;   // 0x37A020[32] = 0: la orden no bloquea el siguiente paso
  }
  return 0;
}
// J0 (R20): envoltorio del interprete que solo numera la orden y vuelca el estado antes y despues (DBZ3_TEST_B2_STATE).
// Sin la variable de entorno no hace nada y la orden se ejecuta igual que antes.
float Orden(int k, const std::array<int, 6>& o) {
  ++g_orden_idx;
  g_ult_orden = o[1];
  g_ult_guion = k;
  VolcarEstado("antes_orden");
  const float espera = OrdenInterno(k, o);
  VolcarEstado("despues_orden");
  return espera;
}

// EU 0x27F7E0 FUN_0027f7e0
// Disparadores de casilla (T3 {A, B, 0, guion, N, banderas}, ELF 0x27F7E0, tras mover la pieza activa, del jugador o
// rival): pieza A (0 = cualquiera) en la casilla B (0 = cualquiera). R7: las filas sin banderas tambien (fase I: una pieza
// del jugador en la casilla 15 de la Bola = guion 303 = orden 41, fase superada; Raditz o Nappa alli = 304, derrota).
void SucesosDeCasilla(const Ficha& f) {
  for (const auto& t : g_d.t3) {
    if (t[2] != 0 || t[0] < 0 || (t[0] != 0 && t[0] != f.n) || (t[1] != 0 && t[1] != f.casilla)) continue;
    if (!Condiciones(t, 5)) continue;
    REXLOG_INFO("dbz3 tablero b2: {} en la casilla {}: script {}", Nombre(f), f.casilla, t[3]);
    Guion(t[3], 0);
    break;
  }
}


// EU 0x295F20 FUN_00295f20 (bucle del guion: ordenes del mismo paso y espera a las que bloquean)
void CorrerHilos() {
  // R20 dsFLUIDEZ_3: el vigilante solo cuenta el tiempo en el que CorrerHilos se llama de verdad. En combate, menu o
  // preparacion no se llama y los guiones aparcados (T5, etc.) no deben contar como "parados".
  {
    static float ultima = -1.0f;
    if (ultima < 0.0f || g_ahora - ultima > 0.5f)
      for (Hilo& hh : g_hilos) {
        hh.i_vigilada = hh.i;
        hh.t_vigilada = g_ahora;
        hh.vigilado = false;
      }
    ultima = g_ahora;
  }
  struct Fin {   // registro: los guiones acaban (la prueba "tablero" espera a esto para mover)
    ~Fin() {
      if (antes && g_hilos.empty()) REXLOG_INFO("dbz3 tablero b2: guiones terminados (turno {})", g_turno);
      if (antes && g_hilos.empty()) VolcarEstado("fin_guion");
    }
    bool antes = !g_hilos.empty();
  } fin;
  for (size_t n = 0; n < g_hilos.size();) {
    if (g_ahora < g_hilos[n].hasta || !g_mensajes.empty() || EscenaAbierta() || g_elegir > 0 || g_premio_id > 0 ||
        g_espera_x) {
      // R20 dsFLUIDEZ_3: una espera legitima (escena, mensaje, eleccion) no cuenta para el vigilante
      g_hilos[n].i_vigilada = g_hilos[n].i;
      g_hilos[n].t_vigilada = g_ahora;
      ++n;
      continue;
    }
    Hilo h = g_hilos[n];
    // R20 dsFLUIDEZ_3 (fluidez): el original no deja tareas colgadas; si un guion lleva minutos sin avanzar se avisa
    // y, a los 5 min, se retira para que no bloquee el turno (antes: HilosOcupados() eterno).
    if (h.i != h.i_vigilada || h.t_vigilada <= 0.0f) {   // (t_vigilada = 0: hilo recien creado por Guion)
      h.i_vigilada = h.i;
      h.t_vigilada = g_ahora;
      h.vigilado = false;
    } else {
      const float parado = g_ahora - h.t_vigilada;
      if (parado > 30.0f && !h.vigilado) {
        h.vigilado = true;
        REXLOG_WARN("dbz3 tablero b2: el guion {} lleva {:.0f} s sin avanzar (orden {}: espera {:.0f} s mas)", h.guion, parado,
                    h.i, std::max(0.0f, h.hasta - g_ahora));
      }
      if (parado > 300.0f) {
        REXLOG_WARN("dbz3 tablero b2: el guion {} sigue parado a los {:.0f} s: se retira el hilo para no bloquear el turno", h.guion,
                    parado);
        g_hilos.erase(g_hilos.begin() + std::ptrdiff_t(n));
        continue;
      }
    }
    const auto& g = g_d.guiones[size_t(h.guion)];
    if (h.i >= g.size()) {
      g_hilos.erase(g_hilos.begin() + std::ptrdiff_t(n));
      continue;
    }
    const int paso = g[h.i][0];
    float espera = 0;
    bool espera_spx = false;
    for (int vueltas = 0; h.i < g.size() && g[h.i][0] == paso && vueltas < 256; ++vueltas) {
      // R20 dsFLUIDEZ_3 (fluidez): la ventana de mensaje (ordenes 4/5/6) no se consume hasta que su #SPX esta corrido.
      // La VM avanza 3 ms por fotograma en vez de bloquear el dibujo 1-3 s en el primer dialogo.
      {
        const std::array<int, 6>& peek = g[h.i];
        if ((peek[1] == 4 || peek[1] == 5 || peek[1] == 6) && !dbz3::opcional::Desactivado("b2.efectos_spx") &&
            !SpxAvanzar((peek[1] == 4 ? 450 : peek[1] == 5 ? 612 : 943) + peek[2], peek[1])) {
          espera_spx = true;
          break;
        }
      }
      const std::array<int, 6> o = g[h.i++];
      if (o[1] == 44) {   // salta (no vuelve)
        // Sesion C 8/11: la traza de pruebas tambien anota la 44 (no pasa por Orden(); el original la llama como las demas).
        static const bool traza44 = std::getenv("DBZ3_TEST_B2_ORDENES") != nullptr;
        if (traza44) REXLOG_INFO("dbz3 tablero b2: orden ejecutada 44");
        if (o[2] >= 0 && o[2] < int(g_d.guiones.size())) {
          h.guion = o[2];
          h.i = 0;
        } else {
          h.i = g.size();
        }
        break;
      }
      espera = std::max(espera, Orden(h.guion, o));
      if (g_estado != kJuego) {   // orden 41/42/43: la fase acabo
        g_hilos.clear();
        return;
      }
      if (g_elegir > 0 || g_premio_id > 0 || g_espera_x) break;
    }
    h.hasta = g_ahora + (espera_spx ? std::max(espera, 1.0f / 60.0f) : espera);
    g_hilos[n] = h;
    ++n;
  }
}
// EU 0x273C30 FUN_00273c30
// EU 0x273D60 FUN_00273d60
// Paso de un rival segun su tipo de movimiento (ELF 0x378FE0): 0 quieto, 2 a la casilla mov_p, 3 al azar, 4 persigue a la
// ficha del jugador mas cercana (los 9 tipos medidos en R7/b2/re_ia.md §3; ya no queda ninguno "por descifrar").
// R7 (ELF 0x274110, 0x273ED0, 0x273E00, 0x273D60, 0x273C30, 0x27CC30; desensamblado): 1 encara (si hay una ficha del
// jugador en una vecina, va a ella = contacto), 5 sigue a la pieza mov_p (o a la 1 si no esta en juego), 6 va a por la
// ficha contraria en juego con menos barras (+1 del registro, < 10; si no hay, la pieza 1), 7 va al
// objeto no enterrado y sin coger mas cercano (sin ninguno, paso al azar), 8 igual pero solo objetos de tipo mov_p y,
// sin ninguno, persigue a la ficha contraria mas cercana.
const Ficha* PorN(int n) {
  for (const Ficha& f : g_f)
    if (f.n == n) return &f;
  return nullptr;
}
// EU 0x27CC30 FUN_0027cc30 (casilla del objeto valido mas cercano, 0 = ninguno)
int Marca(int tipo, int desde) {
  const std::vector<int> d = Distancias(desde);
  int mejor = 0, cota = 255;
  for (const Objeto& o : g_obj) {
    // FUN_0027cc30: +2 == 0 y 0x69BC20[i] == 1 (puesto por FUN_0027cd40: +3 != 0 o sus banderas) = EnSuelo.
    // ponytail: EnSuelo mira las banderas al momento; el original las fija al colocar (inicio de fase y de turno del jugador).
    if (!EnSuelo(o) || (tipo >= 0 && o.tipo != tipo)) continue;
    if (d[size_t(o.casilla)] < cota) {
      cota = d[size_t(o.casilla)];
      mejor = o.casilla;
    }
  }
  return mejor;
}
int PasoAlAzar(int desde) {
  // FUN_00273D60 (b2.c:220212-220216): FUN_0012E4E0(0x20) & 3 y, si esa vecina no existe (0), no se mueve (4).
  const int v = g_d.casillas[size_t(desde)].vec[size_t(B2Rng(0x20) & 3u)];
  return v > 0 ? v : -1;
}
// FUN_00273ED0 (b2_fuera.c:174-191): tipo 5, sigue a la pieza del dato (+0x1D). Si esa pieza no esta en juego usa la
// pieza 1 (0x69B7C4); si ya esta en su casilla devuelve 4 (no moverse) y, si no, el vecino que mas acerca (FUN_00273180).
int PasoPiezaDato(int desde, int pieza) {
  const Ficha* o = PorN(pieza);
  if (!o || !Activa(*o)) o = PorN(1);
  if (!o) return -1;
  if (o->casilla == desde) return -1;
  return PasoA(desde, o->casilla);
}
int PasoRival(const Ficha& r) {
  if (r.mov == 0) return -1;
  if (r.mov == 1) {
    for (int v : g_d.casillas[size_t(r.casilla)].vec)
      if (v > 0 && FichaEn(v, false) >= 0) return v;
    return -1;
  }
  if (r.mov == 5) return PasoPiezaDato(r.casilla, r.mov_p);
  if (r.mov == 6) {
    const Ficha* best = PorN(1);
    int cota = 10;
    for (const Ficha& f : g_f)
      if (Activa(f) && f.jugador && f.barras < cota) {   // +1 del registro = T2 +6, las barras (FUN_002791A0)
        cota = f.barras;
        best = &f;
      }
    return best ? PasoA(r.casilla, best->casilla) : -1;
  }
  if (r.mov == 7 || r.mov == 8) {
    if (const int m = Marca(r.mov == 7 ? -1 : r.mov_p, r.casilla); m > 0) return PasoA(r.casilla, m);
    return r.mov == 7 ? PasoAlAzar(r.casilla) : PasoHacia(r.casilla);
  }
  if (r.mov == 2) return PasoA(r.casilla, r.mov_p);
  if (r.mov == 3) {
    // FUN_00274040 (b2.c:220260-220277): FUN_0012E4E0(0x20) & 3; si la vecina no existe, no se mueve (4).
    const int v = g_d.casillas[size_t(r.casilla)].vec[size_t(B2Rng(0x20) & 3u)];
    return v > 0 ? v : -1;
  }
  return PasoHacia(r.casilla);
}

// EU 0x235E70 FUN_00235e70
// EU 0x237F70 FUN_00237f70
// EU 0x279360 FUN_00279360
// EU 0x276FF0 FUN_00276ff0
// Fase enemiga como el original: una pieza rival tras otra, en el orden de sus registros (FUN_00279360/00279E30), la camara
// la sigue (0x235930 llama cada cuadro a 0x276FF0 = camara suave hacia ella), 25 cuadros mirandola antes de decidir
// (0x235E70), su paso (0x276B80) y la espera a que acabe de andar; si toca una ficha del jugador, combate y despues sigue
// con la siguiente. Al acabar, turno nuevo del jugador (0x237F70: contador + disparadores del turno).
bool g_fase_rival = false;
size_t g_rival_i = 0;
float g_rival_espera = 0;
int g_rival_lucha = -1;   // ficha del jugador en la casilla a la que entra el rival (combate al llegar)   // lo que tarda el paso del rival que se mueve (giro + andar)
int g_rival_paso = 0;
float g_rival_t = 0;
int g_cam_rival = -1;   // pieza que sigue la camara en la fase enemiga
float g_turno_t = -10;   // empieza el turno del jugador: el rombo entra con su numero y hasta entonces no se juega
// EU 0x279EB0 FUN_00279eb0: al empezar la fase de un bando, sus piezas pierden +6 & 0x100 y vuelven a pose 0.
// ponytail: solo las aturdidas en pie; el original pone +0 = 0 a todas las del bando (las demas ya estan en 0).
void RecuperarAturdidas(bool jugador) {
  for (Ficha& f : g_f) {
    if ((jugador ? !f.jugador : !f.rival) || !f.nube) continue;
    f.nube = false;
    if (!f.fuera) PonerPose(f, -1, 0);
    REXLOG_INFO("dbz3 tablero b2: aturdido: {} se recupera al empezar la fase de su bando (FUN_00279eb0)", Nombre(f));
  }
}
void TurnoRival() {
  g_fase_rival = true;
  g_rival_i = 0;
  // EU 0x235FD0 FUN_00235fd0
  g_rival_paso = -1;   // 0x235FD0: la fase enemiga arranca pasados 24 cuadros
  g_rival_t = g_ahora;
  RecuperarAturdidas(false);   // EU 0x279EB0 (0x235FD0, bando 0x20), antes de 0x278EE0
  for (Ficha& f : g_f)
    // EU 0x278EE0 FUN_00278ee0
    if (f.rival && f.c != kSaibaman) { f.acciones = f.acc_turno; f.marca_guion = -1; }   // 0x278EE0
  // Fixture de VIII: adelanta al rival al paso anterior al objeto T8 #13 del guion 334.
  // No llama a Coger ni altera su efecto, la casilla de destino o la resolución de T3.
  if (g_d.fase == 7 && g_turno == 1 && std::getenv("DBZ3_TEST_B2_CPU_T8")) {
    constexpr int destino = 12;
    const auto bu = std::find_if(g_f.begin(), g_f.end(), [](const Ficha& f) { return f.n == 14; });
    if (bu != g_f.end() && size_t(destino) < g_d.casillas.size()) {
      for (int v : g_d.casillas[destino].vec) {
        if (v <= 0 || size_t(v) >= g_d.casillas.size() || FichaEn(v, false) >= 0) continue;
        for (Ficha& f : g_f) if (f.rival) f.acciones = 0;
        bu->oculta = bu->fuera = false;
        bu->rival = true;
        bu->casilla = bu->desde = v;
        bu->acciones = 1;
        bu->mov = 8;
        bu->mov_p = 1;
        RecalcularSlots();
        break;
      }
    }
  }
  g_dest = -1;
  REXLOG_INFO("dbz3 tablero b2: fase enemiga del turno {}", g_turno);
  if (g_d.fase == 7 && g_turno == 1 && std::getenv("DBZ3_TEST_B2_SUELO")) {
    Guion(332, 0);
    Guion(333, 0);
  }
}
void TurnoJugador() {
  g_turno_prepara = true;
  g_fase_rival = false;
  g_cam_rival = -1;
  ++g_turno;
  g_rombo_t = g_turno_t = g_ahora;   // el rombo (D_TURN) vuelve a entrar con el turno nuevo (0x237F70 espera a que acabe)
  REXLOG_INFO("dbz3 tablero b2: turno {}", g_turno);
  MaquinaObservar("inicio_turno");
  VolcarEstado("inicio_turno");   // J0: turno sumado y fase del jugador
  // EU 0x27F9A0 FUN_0027f9a0: comprobador de disparadores del INICIO de turno (0x237F70 estado 1, tras sumar 1 al turno): devuelve el guion de
  // la PRIMERA fila de T3 que cumple: A = -1 y (B = 0 o hay una pieza en juego en la casilla B: FUN_00278800), o A != -1 y B = la casilla de
  // ESA pieza A (FUN_00278E20(A), no la de la pieza activa: desensamblado 0x27F9D8 `lw a0,0(s0)` -> `beq a0,-1` -> `jal 0x9e388` ->
  // 0x27F9E8 `lw s3,4(s0)` -> 0x27F9EC `beq v0,s3`); ademas turno de la fila (+8) = 0 o el actual,
  // y todas sus banderas. (Las filas con A = -1 no las mira FUN_0027F7E0, el de despues de cada paso: SucesosDeCasilla.) Antes solo valian las
  // de A = -1, B = 0 y turno exacto, y se lanzaban todas.
  {
    for (const auto& t : g_d.t3) {
      bool ok;
      if (t[0] == -1) {
        ok = t[1] == 0;
        for (const Ficha& f : g_f)
          // FUN_00278800(0, B) != 0: la pieza 0 tiene bando 0, asi que devuelve -1 si en B hay una pieza de otro bando y 1
          // si es del 0; en los dos casos != 0 = hay alguna pieza en juego en B (lo mismo que `Activa && casilla == B`).
          if (!ok && Activa(f) && f.casilla == t[1]) ok = true;
      } else {
        // EU 0x27F9A0 FUN_0027f9a0: A != -1 = "la pieza A esta en la casilla B" (FUN_00278E20 lee +8 del registro de ESA pieza;
        // el turno de la fila (+8) se mira aparte, 0 = cualquier turno).
        ok = false;
        for (const Ficha& f : g_f)
          if (f.n == t[0] && f.casilla == t[1]) { ok = true; break; }
      }
      if (ok && (t[2] == 0 || t[2] == g_turno) && Condiciones(t, 5)) {
        REXLOG_INFO("dbz3 tablero b2: turno {}: disparador de inicio de turno, script {}", g_turno, t[3]);
        Guion(t[3], 0);
        break;
      }
    }
  }
}
void CompletarTurnoJugador() {
  g_turno_prepara = false;
  RecuperarAturdidas(true);   // 0x237F70 estado 2, una vez terminado el guion del turno
  for (Ficha& f : g_f) {
    // EU 0x278F90 FUN_00278f90
    if (f.jugador) { f.movs = f.movs_turno; f.marca_guion = -1; }   // 0x278F90: +2 = +3
  }
  for (size_t i = 0; i < g_f.size(); ++i) {
    if (Activa(g_f[i]) && g_f[i].jugador && g_f[i].c == kGoku) g_sel = int(i);
  }
  g_dest = -1;
  ColocarSuelo("inicio");
}
bool ResolverTerrenoLlegada(int i, float demora);
// Un paso de la fase enemiga (cada cuadro, si no hay guion, escena ni combate pendiente).
void FaseRival() {
  // 0x235E70: 25 cuadros siguiendo al que acaba y 25 mas con el nuevo antes de decidir (0x32 en total)
  const float kMiraFrames = REXCVAR_GET(dbz3_b2_anim_datos)
      ? float(dbz3::datos::Num("b2_animaciones", "camara.rival_mira_cuadros", 50.0)) : 50.0f;
  const float kMira = kMiraFrames / 60.0f, kAnda = 0.40f;
  if (g_rival_paso < 0) {
    if (g_ahora - g_rival_t < 24.0f / 60.0f) return;
    g_rival_paso = 0;
  }
  for (;;) {
    if (g_rival_i >= g_f.size()) {
      // EU 0x26FDD0 FUN_0026fdd0 (0x237F70 estado 0: pone +0x40 = 0 en el rombo, que pasa a su salida, anim 0x28 = 40) y 0x237F70 estado 1:
      // espera a que el rombo este oculto (FUN_0026FDC0 == 0) antes de sumar el turno
      if (g_rombo_fin < 0) g_rombo_fin = g_ahora;
      const float d40 = g_d.hud_ama.size() > 40 ? std::max(1.0f, g_d.hud_ama[40].dur) : 10.0f;
      if (g_ahora - g_rombo_fin < d40 / 60.0f) return;
      g_rombo_fin = -1;
      return TurnoJugador();
    }
    Ficha& r = g_f[g_rival_i];
    // EU 0x279E30 FUN_00279e30
    // actua el rival en juego con acciones (+2 del registro): 0x278EE0 se las recarga a todos al empezar la fase enemiga
    // menos a los Saibaman (id 0x16), que no actuan (FUN_00279E30 pide estado 2 y +2 != 0)
    if (g_rival_paso == 0 && (!Activa(r) || !r.rival || r.c == kSaibaman || r.acciones <= 0)) {
      ++g_rival_i;
      continue;
    }
    if (g_rival_paso == 0) {   // 0x235E70: 25 cuadros mas en el anterior y luego la camara va a este
      if (std::getenv("DBZ3_TEST_B2_ANIM")) REXLOG_INFO("dbz3 tablero b2: camara rival: 25 cuadros cumplidos, objetivo {}", g_rival_i);
      g_rival_t = g_ahora;
      g_rival_paso = 1;
      g_rival_lucha = -1;
      return;
    }
    if (g_rival_paso == 1) {
      if (g_ahora - g_rival_t >= kMira * 0.5f) {
        g_cam_rival = int(g_rival_i);
        if (std::getenv("DBZ3_TEST_B2_ANIM")) REXLOG_INFO("dbz3 tablero b2: camara rival: 25 cuadros en el nuevo objetivo {}", g_rival_i);
      }
      if (g_ahora - g_rival_t < kMira) return;
      if (std::getenv("DBZ3_TEST_B2_ANIM")) REXLOG_INFO("dbz3 tablero b2: camara rival: 50 cuadros, mueve a {}", Nombre(r));
      const int candidato = PasoRival(r);
      // FUN_00276B80 (b2.c:221714-221718): no entrar si un aliado ocupa el hueco 1.
      const int p = candidato > 0 && !CasillaLlena(r, candidato) ? candidato : -1;
      g_rival_paso = 2;
      g_rival_t = g_ahora;
      g_rival_espera = 0;
      // EU 0x235C30 FUN_00235c30
      // s9b: el rival que no se mueve tambien pasa por el final de su accion (FUN_00235c30 -> FUN_00236830, caso 6 ->
      // FUN_0027F7E0): los disparadores de casilla (T3) se miran en la casilla en la que se queda. Asi el Cell de la fase V,
      // puesto en la 7 por el guion 303, arranca su patrulla (guion 333) y deja libre el unico paso hacia la 22.
      if (p <= 0) return;
      g_rival_lucha = FichaEnHueco0(p, false);   // entra en la casilla y, al llegar, combate (0x278260: hueco 0)
      EmpezarPaso(r, p, g_ahora, g_rival_lucha >= 0);
      if (g_rival_lucha >= 0) {   // contacto: FUN_00235C30 usa 0x2738A0 (se queda a 60 px del jugador) en vez de 0x273800
        const Casilla &ca = g_d.casillas[size_t(r.desde)], &cb = g_d.casillas[size_t(p)];
        r.t_dur = std::max(0.1f, float(PasosContacto(std::hypot(cb.x - ca.x, cb.y - ca.y))) / 60.0f);
        if (PasoPal50(r))
          r.t_dur = DuracionPasoPal(r.c == kGoku, PasosContacto(std::hypot(cb.x - ca.x, cb.y - ca.y)));
        r.corta = 60.0f;   // se para a 60 px del jugador (PosFicha); el combate la recoloca al resolverse
      }
      g_rival_espera = TiempoPaso(r);
      REXLOG_INFO("dbz3 tablero b2: {} a la casilla {}", Nombre(r), p);
      return;
    }
    if (g_ahora - g_rival_t < std::max(kAnda, g_rival_espera)) return;
    // 0x236830: objeto -> efecto de terreno -> T3, solo si no hay combate.
    if (g_rival_lucha < 0 && g_rival_paso == 2) {
      g_rival_paso = 3;
      if (Objeto* suelo = ObjetoSuelo(r.casilla)) {
        Objeto& o = *suelo;
        Coger(r, o);
        REXLOG_INFO("dbz3 tablero b2: rival pieza {} recoge tipo {} valor {} en casilla {} (ataque {}, defensa {})",
                    r.n, o.tipo, o.valor, r.casilla, r.ataque, r.defensa);
        const auto& ama = g_d.life_ama;
        g_rival_espera = ama.size() > 0x3C ? ama[0x3C].dur / 60.0f : 1.8f;
        g_rival_t = g_ahora;
        return;
      }
    }
    if (g_rival_lucha < 0 && g_rival_paso == 3) {
      g_rival_paso = 4;
      if (ResolverTerrenoLlegada(int(g_rival_i), 0.0f)) return;
    }
    if (g_rival_lucha < 0 && g_rival_paso == 4) {
      g_rival_paso = 5;
      SucesosDeCasilla(r);
      return;
    }
    // EU 0x27A180 FUN_0027a180
    if (r.acciones > 0) --r.acciones;   // 0x27A180 resta UNA accion (+2 del registro, si > 0); antes: a 0 (solo valia con 1 accion por turno)
    g_rival_paso = 0;
    g_rival_i = 0;   // FUN_00279360(0x20) vuelve a elegir la primera pieza rival en juego con acciones: la misma si le quedan
    if (g_rival_lucha >= 0) {
      const int j = g_rival_lucha;
      g_rival_lucha = -1;
      g_pend_mov = int(&r - g_f.data());   // se movio el rival: la camara del contacto lo sigue a el
      return Contacto(j, int(&r - g_f.data()));
    }
  }
}
// Ordenes del guion que cambian el registro de pieza, cada tarea leida (tabla 0x379EC0; las funciones van a EU 0x27xxxx):
//   32 EU 0x294AB0 -> FUN_0027A6E0 | 33 EU 0x294A80 -> FUN_0027A4B0 | 35 EU 0x294A00 -> FUN_00276E10 (ataque) | 36 EU 0x2949C0 -> FUN_00276DE0
//   (defensa) | 51 EU 0x293EA0 -> FUN_00276D60 (+0x18 COM) | 52 EU 0x293E60 -> FUN_00276D30 (+0x19 forma, +0x1A traje) | 53 EU 0x293E20 ->
//   FUN_00276D10 (+0x16 ki) | 54 EU 0x293DE0 -> FUN_00276CF0 (+0x14 vida) | 55 EU 0x293DA0 -> FUN_0027A370 | 56 EU 0x293D20 -> FUN_00276CD0
//   (+0x1E modo Saibaman) | 57 EU 0x293D60 -> FUN_0027A3F0 | 72 EU 0x2936C0 -> FUN_00276B30 (+1 vidas) | 73 EU 0x293680 -> FUN_00276AD0 (vidas de otra)
// y las que esperan: 66 EU 0x2939C0 (FUN_00277670 + FUN_002774F0 hasta llegar). Todas estan en `Orden` / `OrdenEscena` de abajo. EU 0x2360B0 FUN_002360B0 (resolucion tras un combate del tablero), estado a estado frente al port:
//   0 espera +0x38 y lanza los disparadores T5 y el guion (FUN_002960C0): equivale a SucesosDeCombate.
//     El codigo depende del bando ganador: 1/4 si gana el jugador, 2/3 si gana el rival; 4/3 si el perdedor
//     se queda sin vidas. La seleccion al abrir el contacto es solo diagnostica (ver Resultado, R20 C1).
//   1 FUN_00277BB0 (reaccion del perdedor): coincide con g_goku_reac_t / g_ficha_lucha (ver DibPieza).
//   2 espera al perdedor fuera del tablero; si la bandera 0x69B7C5 (+1 de la pieza 1 = vidas de Goku) llega a 0 va a la escena 10
//     (fin de partida, FUN_00232E10(10, 0)): COINCIDE con `kPerdida` ("Goku ha caido"); si no, elige la siguiente pieza activa
//     (FUN_00279360(0x10)) y recoloca al ganador: CERRADO con FUN_002778F0/00278400 -> la pieza del hueco 1 anda al 0
//     (EmpezarVuelta/ActualizarVuelta; FUN_00277470 = g_vuelta) y el turno espera a que llegue.
//   3 si la pieza que se movio cambio de casilla y hay un rival en su casilla (FUN_00278320: hueco 0/2) y es la activa, nuevo
//     contacto (FUN_00277890 a las dos; estado 0x236420): CERRADO con g_2contacto (FichaEn prefiere el hueco 0; el que acaba
//     de luchar queda en el 1 y no se repite). El segundo contacto vuelve a mirar T4 (FUN_00236420 estado 0x14) -> SegundoContacto.
void FinDeAccion() {
  if (g_res.activo) return;   // B2-P05: la reaccion del perdedor aun espera al guion T5
  if (g_vuelta || g_vuelta_pend >= 0 || g_2contacto >= 0) return;   // recolocacion andando / segundo contacto (0x277470, 0x2320): el turno espera
  if (g_pend_j >= 0 || g_estado != kJuego || g_fase_rival) return;
  GuardarEstadoFase();   // EU 0x27D010/0x27D110: guardado intermedio de objetos, buscados y Bolas al cerrar la accion
  if (!QuedanMovs()) TurnoRival();
  else if (g_f[size_t(g_sel)].movs <= 0) SiguienteSel();
}
// Alfombra de Mr. Popo (ver g_alf): recoloca la pieza al acabar la animacion de la alfombra y cierra la accion 25 cuadros
// despues (mismo orden que FUN_00236830: caso 4 recoloca, caso 5 espera 0x18 y sigue). Se llama cada cuadro.
// EU 0x27A370 FUN_0027a370 (recoloca la pieza en la casilla de la alfombra; el hueco libre lo elige FUN_00278A30 y
// FUN_00273950 lo pasa a x/y: en el port lo hacen RecalcularSlots y PosFicha con el mismo criterio de primer hueco)
void CurarDende(Ficha& f) {
  f.barras = std::min(5, f.barras + 1);
  if (g_b2_pal && REXCVAR_GET(dbz3_b2_dende_vida_pal)) {
    // FUN_00279F60: no escribe +0x14. El port guarda un override o la vida restante;
    // sin ninguno de los dos, solo conocemos el maximo del tablero.
    const int hp = f.vida_b2 >= 0 ? f.vida_b2 : f.vida > 0 ? f.vida : f.vida_max;
    f.banda_dende = hp >= 0 && hp <= 32767 ? hp / 1000 : -1;
    return;
  }
  f.banda_dende = -1;
  f.vida = 0;
  f.vida_b2 = -1;   // guardar la vida curada, no conservar el short anterior
}
void ActualizarAlfombra() {
  if (g_alf.i < 0) return;
  Ficha& f = g_f[size_t(g_alf.i)];
  if (g_alf.dende) {
    if (g_ahora < g_alf.t_fin) return;
    const float inicio = g_alf.t_mueve;
    g_alf = Alfombra{};
    // FUN_00236830 caso 4: FUN_00272ff0 ya es 0, entonces FUN_00279f60; despues, caso 6.
    CurarDende(f);
    REXLOG_INFO("dbz3 tablero b2: Dende termina y cura a {} en la casilla {}", Nombre(f), f.casilla);
    if (std::getenv("DBZ3_TEST_B2_DENDE")) {
      REXLOG_INFO("dbz3 tablero b2: Dende postefecto: pieza {} barras {} vida_b2 {} banda {}",
                  f.n, f.barras, f.vida_b2, f.banda_dende);
      REXLOG_INFO("dbz3 tablero b2: prueba Dende: fin a {:.3f} s de la llegada", g_ahora - inicio);
    }
    if (!g_fase_rival) {
      SucesosDeCasilla(f);
      FinDeAccion();
    }
    return;
  }
  if (g_ahora >= g_alf.t_mueve && f.casilla != g_alf.dest) {
    // FUN_0027A370 recoloca la ficha: el aterrizaje no es otro paso del tablero.
    f.desde = REXCVAR_GET(dbz3_b2_popo_origen_pal) ? g_alf.dest : f.casilla;
    // FUN_0027A2B0 devuelve el hueco de llegada; FUN_0027A370 escribe solo los dos huecos de esta ficha.
    // Si el destino dejo de ser valido durante el efecto, conservar el camino de respaldo del port.
    const int hueco = REXCVAR_GET(dbz3_b2_popo_hueco_pal) ? HuecoLibre(f, g_alf.dest) : -1;
    f.casilla = g_alf.dest;
    // 27A370 copia el destino y el hueco a ambas posiciones. Un punto
    // pendiente de 65/66 o la distancia de contacto no deben tapar la llegada.
    if (f.desde == f.casilla) {
      f.punto = 0;
      f.corta = 0;
      f.t_mov = -10;
      f.giro0 = f.giro1 = 0;
    }
    f.anim_b2 = -1;   // al bajar de la alfombra vuelve al reposo
    f.anim_estado = 0;
    if (hueco >= 0) f.slot = f.slot_ant = hueco;
    else RecalcularSlots();
    REXLOG_INFO("dbz3 tablero b2: Mr. Popo deja a {} en la casilla {}", Nombre(f), f.casilla);
    if (std::getenv("DBZ3_TEST_B2_ALFOMBRA")) {
      REXLOG_INFO("dbz3 tablero b2: prueba: Popo aterrizaje casilla={} desde={} hueco={} (FUN_0027A2B0: {})", f.casilla, f.desde, f.slot, hueco);
      for (const Ficha& o : g_f)
        if (&o != &f && !o.fuera && !o.oculta && o.casilla == f.casilla)
          REXLOG_INFO("dbz3 tablero b2: prueba: Popo aterrizaje, en la casilla tambien pieza {} hueco {}", o.n, o.slot);
    }
  }
  if (g_ahora < g_alf.t_fin) return;
  g_alf.i = -1;
  REXLOG_INFO("dbz3 tablero b2: Mr. Popo termina con {} en la casilla {}", Nombre(f), f.casilla);
  // EU 0x236830 FUN_00236830 caso 5 -> 6: tras recolocar solo se miran los disparadores (FUN_0027F7E0); los objetos se
  // recogen en el caso 0, en la casilla de llegada (antes de la alfombra), no en la de destino
  if (!g_fase_rival) {
    SucesosDeCasilla(f);
    FinDeAccion();
  }
}
// J0 (R20): volcado del estado del tablero en formato b2-state-v1 (studies 5/ENTREGAS/R19/PLAN/JUEZ_DIFERENCIAL.md §5).
// Los campos son los de Ficha/Objeto/Datos sin inventar nada: lo que el port no tiene (semilla comun, pc del guion, RNG
// del original) va null. Solo con DBZ3_TEST_B2_STATE (ruta = fichero JSONL; "1" = linea en el log).
void VolcarEstado(const char* hito) {
  static const char* destino = std::getenv("DBZ3_TEST_B2_STATE");
  if (!destino || !*destino) return;
  static std::ofstream fich;
  static long evento = 0;
  const bool a_log = std::strcmp(destino, "1") == 0;
  if (!a_log && !fich.is_open()) fich.open(destino, std::ios::app);
  if (!a_log && !fich.is_open()) return;
  const auto B = [](bool v) { return v ? "true" : "false"; };
  const auto N = [](int v) { return std::to_string(v); };
  std::string j = "{\"formato\":\"b2-state-v1\",\"carril\":\"nativo\",\"fuente\":\"port\"";
  j += ",\"fase\":" + N(g_d.fase + 1) + ",\"semilla\":null";
  const char* ent = std::getenv("DBZ3_TEST_B2_ENTRADA");
  bool ent_ok = ent && *ent;
  for (const char* p = ent; ent_ok && *p; ++p)
    ent_ok = std::isalnum(static_cast<unsigned char>(*p)) || *p == '_' || *p == '-' || *p == '/';
  // Con "fase" la misma sesión puede generar S1..S9. Conservar los identificadores
  // explícitos de las otras baterías y distinguir las reanudaciones del arranque limpio.
  if (ent_ok && std::strcmp(ent, "fase") == 0)
    j += ",\"entrada_id\":\"S" + N(g_d.fase + 1) + "\"";
  else
    j += ent_ok ? ",\"entrada_id\":\"" + std::string(ent) + "\"" : ",\"entrada_id\":null";
  j += std::string(",\"reanudada\":") + B(g_trad_reanudada);
  j += ",\"evento\":" + std::to_string(++evento) + ",\"hito\":\"" + hito + "\"";
  j += ",\"orden_idx\":" + N(g_orden_idx) + ",\"vblank\":" + N(int(std::floor(g_ahora * 50.0f)));
  // Estado del port, no el stock ni el identificador de la tarea PAL; 0 = sin premio pendiente.
  j += ",\"premio_pendiente\":" + N(g_premio_id);
  j += ",\"turno\":" + N(g_turno) + std::string(",\"fase_rival\":") + B(g_fase_rival) + ",\"fase_actual\":" + N(g_d.fase);
  if (std::strcmp(hito, "carga") == 0) {
    j += ",\"suelo\":[";
    for (size_t i = 0; i < g_obj.size(); ++i) {
      if (i) j += ',';
      j += B(EnSuelo(g_obj[i]));
    }
    j += "],\"colocadas\":[";
    for (size_t i = 0; i < g_bolas_fase.size(); ++i) {
      if (i) j += ',';
      j += "[" + N(g_bolas_fase[i][0]) + "," + N(g_bolas_fase[i][1]) + "]";
    }
    j += "]";
  }
  j += ",\"piezas\":[";
  for (size_t i = 0; i < g_f.size(); ++i) {
    const Ficha& f = g_f[i];
    // El PAL cuenta como fuera al rival de reserva mientras no se ha materializado.
    // No cambiar f.fuera: las ordenes de aparicion y la busqueda usan el estado interno oculta.
    const bool fuera_pal = f.fuera || (f.bando == 2 && f.oculta);
    if (i) j += ',';
    j += "{\"n\":" + N(f.n) + ",\"c\":" + N(f.c) + ",\"bando\":" + N(f.bando) + ",\"barras\":" + N(f.barras) +
         ",\"vida_b2\":" + N(f.vida_b2) +   // -1 = sin override, no equivale al short PAL con signo
         ",\"barras_max\":" + N(f.barras_max) + ",\"vida\":" + N(f.vida) + ",\"ki\":" + N(f.ki_b2) +
         ",\"ataque\":" + N(f.ataque) + ",\"defensa\":" + N(f.defensa) + ",\"casilla\":" + N(f.casilla) +
         ",\"slot\":" + N(f.slot) + ",\"desde\":" + N(f.desde) + std::string(",\"en_juego\":") + B(Activa(f)) +
         std::string(",\"fuera\":") + B(fuera_pal) + ",\"movs\":" + N(f.movs) + ",\"estado0\":" + N(f.anim_estado) +
         ",\"acciones\":" + N(f.acciones) + ",\"aturdido\":" + N(f.aturdido) + ",\"nube\":" + B(f.nube) + "}";
  }
  j += "],\"objetos\":[";
  for (size_t i = 0; i < g_obj.size(); ++i) {
    const Objeto& o = g_obj[i];
    if (i) j += ',';
    j += "{\"casilla\":" + N(o.casilla) + ",\"tipo\":" + N(o.tipo) + ",\"valor\":" + N(o.valor) +
         std::string(",\"visible\":") + B(o.visible) + std::string(",\"enterrado\":") + B(o.enterrado) +
         std::string(",\"hecho\":") + B(o.hecho) + "}";
  }
  j += "],\"bolas\":{\"mascara\":" + N(g_bolas & 0x7F) + ",\"fase\":" + N(g_d.fase) +
       std::string(",\"radar\":") + B(g_radar) + "}";
  j += ",\"script\":{\"id\":";
  j += g_ult_guion >= 0 ? N(g_ult_guion) : "null";
  j += ",\"pc\":null,\"op\":";
  j += g_ult_orden >= 0 ? N(g_ult_orden) : "null";
  j += ",\"suceso\":";
  j += g_suceso >= 0 ? N(g_suceso) : "null";
  j += ",\"codigo\":";
  j += g_ult_codigo >= 0 ? N(g_ult_codigo) : "null";
  j += ",\"guion_siguiente\":";
  j += g_fase_sig >= 0 ? N(g_fase_sig) : "null";
  j += "},\"banderas\":{";
  for (int n = 300; n <= 310; ++n) {
    if (n > 300) j += ',';
    j += "\"" + std::to_string(n) + "\":" + B(Bandera(n));
  }
  j += "},\"camara\":{\"x\":";
  char cb[32];
  std::snprintf(cb, sizeof cb, "%.2f", g_cam_x);
  j += cb;
  j += ",\"y\":";
  std::snprintf(cb, sizeof cb, "%.2f", g_cam_y);
  j += cb;
  j += "},\"rng_estado\":" + std::to_string(g_b2_rng) +
       ",\"estado_maq\":" + std::to_string(int(g_maq.estado)) + ",\"maq_sub\":" + std::to_string(g_maq.subestado) +
       ",\"maq_retorno\":" + std::to_string(int(g_maq.retorno)) + "}";
  if (a_log)
    REXLOG_INFO("dbz3 b2 state: {}", j);
  else
    fich << j << '\n', fich.flush();
}

int g_cont_j = -1, g_cont_r = -1;   // contacto pendiente: la pieza anda hasta pegarse al rival y entonces sale el guion
float g_cont_t = 0;
// Una orden 41/43 puede llegar durante el movimiento de la CPU o tras
// el combate. Sus índices son del YDW saliente. No llamar a TurnoJugador:
// adelantaría el turno y dispararía T3 antes de la carga de la fase nueva.
void ReiniciarPasoFaseB2() {
  g_llegada_aliada = {};
  g_fase_rival = false;
  g_cam_rival = g_rival_lucha = g_cont_j = g_cont_r = -1;
  g_rival_i = 0;
  g_rival_paso = 0;
  g_rival_t = g_rival_espera = g_cont_t = 0;
  g_turno_t = -10;
  g_ult_orden = g_ult_guion = g_suceso = -1;
}
// EU 0x235930 FUN_00235930 (tarea del paso del jugador: anda a la casilla, mira contacto con FUN_00278260 y lanza T4/T5)
void ResolverPasoJugadorB2(int i, float demora) {
  Ficha& f = g_f[size_t(i)];
  // 0x236830 caso 0 recoge los objetos antes de Dende y la alfombra.
  if (Objeto* o = ObjetoSuelo(f.casilla)) Coger(f, *o);
  if (ResolverTerrenoLlegada(i, demora)) return;
  SucesosDeCasilla(f);
  FinDeAccion();
}
void Mover(int i, int dest) {
  Ficha& f = g_f[size_t(i)];
  --f.movs;
  g_dest = -1;
  // EU 0x278260 FUN_00278260 (rival del bando contrario en la casilla de destino, en juego y en el hueco 0: el primero de la casilla por el orden de la tabla)
  // EU 0x2365D0 FUN_002365d0 (tarea del contacto del jugador: anda hasta el rival, lo encara y lanza el guion/combate)
  if (const int r = FichaEnHueco0(dest, true); r >= 0) {
    g_pend_mov = i;   // se movio el jugador: la camara del contacto lo sigue a el (FUN_002365D0 b2.c:189388)
    // A2c: en el original la pieza anda hasta pegarse al rival (a ~70 px de el) y SOLO entonces salen el "!!" y el guion de contacto
    const ImVec2 O = PosFicha(f), R = PosFicha(g_f[size_t(r)]);
    const float dx = R.x - O.x, dy = R.y - O.y, d = std::hypot(dx, dy);
    // 0x2738A0: la pieza anda PasosContacto(distancia entre los centros de las casillas) pasos de 4 px hacia el rival, o sea que se
    // queda a unos 60 px de el (antes: 70, a ojo del emulador)
    const Casilla &ca = g_d.casillas[size_t(f.casilla)], &cb = g_d.casillas[size_t(dest)];
    const int pasos = PasosContacto(std::hypot(cb.x - ca.x, cb.y - ca.y));
    if (d > 4.0f * float(pasos) + 1.0f && pasos > 0) {
      const float k = std::min(1.0f, 4.0f * float(pasos) / d), dur = IrAPunto(f, 65, O.x + dx * k, O.y + dy * k, g_ahora);
      g_cont_j = i;
      g_cont_r = r;
      if (PasoPal50(f)) {
        f.pasos_contacto = pasos;
        f.t_dur = f.punto_dur = DuracionPasoPal(f.c == kGoku, pasos);
        g_cont_t = g_ahora + f.punto_dur;
      } else g_cont_t = g_ahora + dur + 0.15f;
      return;
    }
    return Contacto(i, r);
  }
  // studies 8 (E): encuentro con un aliado. Los contactos de T4 van por personaje sin mirar el bando (FUN_0027F510) y los
  // #YDW traen filas entre dos piezas del jugador (fase I: {1, 2, 0, 401, .., -101}: Goku con Piccolo -> guion 401 =
  // giro, "攻 +10%" con las ordenes 35 + 83, bandera 101 para que no se repita). El original tambien lo dispara entre dos
  // piezas del jugador: FUN_0027F7E0 (b2.c:226915), el comprobador de T4 tras el paso (FUN_00236830 caso 6), filtra por
  // pieza/personaje y banderas, pero NO por bando. La comprobacion de contacto de combate (FUN_00278260) si exige bando
  // distinto, y por eso el aliado no inicia combate. La pieza sigue andando como antes.
  const int al = FichaEn(dest, false);
  const bool con_aliado = al >= 0 && al != i;
  const bool espera = con_aliado && g_b2_pal && PasoPal50(f);
  if (con_aliado && !espera) {
    SucesosDeContacto(f, g_f[size_t(al)]);
    g_suceso = -1;
  }
  EmpezarPaso(f, dest, g_ahora, false, espera ? al : -1);
  g_dest = -1;
  REXLOG_INFO("dbz3 tablero b2: turno {}: {} a la casilla {}", g_turno, Nombre(f), dest);
  if (espera) {
    // 0x273630 devuelve 1 al quedar menos de 60 px. En el campo
    // siguiente empieza el paso lateral de 0x2779D0 (estado 5).
    const auto& a = g_d.casillas[size_t(f.desde)];
    const auto& b = g_d.casillas[size_t(dest)];
    const float dx = b.x - a.x - (f.slot_ant == 1 ? 60.f : 0.f);
    const float dy = b.y - a.y + (f.slot_ant == 1 ? 20.f : 0.f);
    const int umbral = PasosContacto(std::hypot(dx, dy));
    int campo = 0;
    while (campo < int(std::ceil(f.t_dur * 50.f)) && ContadorPasoPal(f.c == kGoku, float(campo)) < umbral) ++campo;
    g_llegada_aliada = {i, al, g_ahora + f.t_giro + campo / 50.f, g_ahora + TiempoPaso(f)};
    return;
  }
  ResolverPasoJugadorB2(i, TiempoPaso(f));
}

bool ResolverTerrenoLlegada(int i, float demora) {
  Ficha& f = g_f[size_t(i)];
  const int dest = f.casilla;
  if (dest <= 0 || size_t(dest) >= g_d.casillas.size()) return false;
  const Casilla& c = g_d.casillas[size_t(dest)];
  // EU 0x279F60 FUN_00279f60: +1 barra con tope fijo 5, para ambos bandos.
  if (c.tipo == 2) {
    // B2-08: FUN_00272da0 tipo 2 -> FUN_002463d0(45.0f, 3, 0xb): tarea FUN_00246350 que resta dt (1 por cuadro de 60 Hz)
    // y suena al llegar a 0 = 45 cuadros despues (b2.c:219714, 197526).
    // R23 B2-07: FUN_00236830 caso 3 llama a FUN_00272da0 al LLEGAR (FUN_00276db0): efecto 6-9 del CMN 397 en la casilla
    // y el sonido 45 cuadros despues de la llegada (antes: desde que echaba a andar y sin efecto).
    const float llega = demora;
    // FUN_002729f0 -> FUN_00273950: usa el hueco de llegada, no siempre el centro.
    static constexpr float dx[] = {0, 60, -60, -60, 60, 0};
    static constexpr float dy[] = {0, -20, -20, 20, 20, 30};
    const int hueco = f.slot >= 0 && f.slot < 6 ? f.slot : 0;
    const float cuadros = PonerEfectos397(6, 9, c.x + dx[hueco], c.y + dy[hueco], llega);
    // PAL: FUN_002350C0/FUN_00234EC0 carga DATA_LOC 185/186/187 en el slot 3.
    // Su secuencia 11 toca VAG 11; la VAG 11 de 142/143 es un hueco sin audio.
    const bool dende_audio_pal = REXCVAR_GET(dbz3_b2_dende_audio_original);
    ProgramarSonido(g_ahora + llega + (dende_audio_pal ? 38.0f / 50.0f : 45.0f / 60.0f), 0x0B, dende_audio_pal ? 185 : 142);
    if (g_b2_pal && REXCVAR_GET(dbz3_b2_dende_espera) && g_d.life_ama.size() > 9 && cuadros > 0.0f) {
      // 0x2729F0: espera el maximo de +0x20/+0x24 de las cuatro animaciones, evaluado en campos PAL (dt=6/5).
      const float campos = std::ceil(double(cuadros) * 5.0 / 6.0);
      const float inicio = g_ahora + llega;
      g_alf = Alfombra{i, 0, inicio, inicio + campos / 50.0f, true};
      if (std::getenv("DBZ3_TEST_B2_DENDE"))
        REXLOG_INFO("dbz3 tablero b2: prueba Dende: espera PAL {:.0f} unidades, {:.0f} campos", cuadros, campos);
      return true;
    }
    CurarDende(f);
    if (f.jugador) Aviso(T::T("Dende te cura.", "Dende heals you."));
  // EU 0x272FB0 FUN_00272fb0: casilla tipo 3 (alfombra) -> +0x14 = su destino
  } else if (c.tipo == 3 && c.destino > 0) {   // alfombra de Mr. Popo
    // EU 0x27A2B0 FUN_0027A2B0 (desde FUN_0027A370, caso 4 de FUN_00236830): si la casilla de destino esta bloqueada
    // (FUN_00278A30 == -1: casilla 0, una pieza del otro bando o el hueco 1 ocupado) se prueban sus vecinas en orden
    // (FUN_00273210) hasta una libre. Antes: sin alfombra si habia un rival en el destino.
    int destino = c.destino;
    auto bloqueada = [&](int cas) { return HuecoLibre(f, cas) < 0; };
    // FUN_0027A2B0 / FUN_00273210: todas las distancias alcanzables, por indice a igual distancia.
    const std::vector<int> dd = Distancias(c.destino);
    for (int dist = 1; bloqueada(destino) && dist < 255; ++dist)
      for (size_t j = 1; j < dd.size(); ++j)
        if (dd[j] == dist && !bloqueada(int(j))) { destino = int(j); break; }
    if (bloqueada(destino)) {   // Datos alterados: no escribir un tercer hueco ni bloquear el host indefinidamente.
      REXLOG_WARN("dbz3 tablero b2: Mr. Popo sin casilla libre alcanzable desde {}", c.destino);
      return false;
    }
    if (destino != c.destino)
      REXLOG_INFO("dbz3 tablero b2: Mr. Popo: destino {} bloqueado, casilla libre mas cercana {}", c.destino, destino);
    // FUN_00272DA0: animaciones 12-15 en la casilla de la alfombra y sonido canal 3 id 0x0E; FUN_0027A370 recoloca y el
    // caso 5 de FUN_00236830 espera 25 cuadros. La pieza se queda en la alfombra hasta que acaba la animacion.
    const float anda = demora, d = DuracionAlfombra();
    // EU 0x272DA0 FUN_00272da0 (efectos 12-15 de la alfombra y sonido canal 3 0x0E; FUN_0027A370 recoloca)
    // FUN_002729f0 -> FUN_00273950: usa el hueco de llegada, no siempre el centro.
    static constexpr float dx[] = {0, 60, -60, -60, 60, 0};
    static constexpr float dy[] = {0, -20, -20, 20, 20, 30};
    const int hueco = f.slot >= 0 && f.slot < 6 ? f.slot : 0;
    PonerEfectos397(12, 15, c.x + dx[hueco], c.y + dy[hueco], anda);
    // FUN_00236830 espera FUN_00276db0 antes de FUN_00272da0: el id 0x0E acompana al inicio del efecto.
    ProgramarSonido(g_ahora + anda, 0x0E);
    g_alf.i = i;
    g_alf.dest = destino;
    g_alf.x = c.x + dx[hueco];
    g_alf.y = c.y + dy[hueco];
    g_alf.t_mueve = g_ahora + anda + d;
    g_alf.t_fin = g_alf.t_mueve + 25.0f / 60.0f;   // caso 5: +0x38 sube 1 por cuadro hasta pasar de 0x18 = 25 cuadros de 60 Hz
    if (f.jugador) Aviso(T::T("Mr. Popo te lleva en su alfombra.", "Mr. Popo carries you on his carpet."), 16);
    REXLOG_INFO("dbz3 tablero b2: Mr. Popo: {} a la alfombra de la casilla {} ({:.2f} s de animacion) y luego a la {} (+25 cuadros)",
                Nombre(f), dest, d, destino);
    return true;
  }
  return false;
}

// 0x236EA0 gasta la acción; 0x27C090/0x27C830 agotan entradas T8, nunca la casilla.
void Buscar(int i) {
  Ficha& f = g_f[size_t(i)];
  if (f.movs <= 0) return;
  --f.movs;
  g_dest = -1;   // sale del modo destino: la camara vuelve a la ficha (FUN_00236AD0 b2.c:189566)
  g_marca = f.casilla;
  g_marca_icono = 7;   // "?!"
  g_marca_t = g_ahora;
  g_marca_tipo = 4, g_marca_pieza = i;   // PUL-B2: 4 si algo sale (rival enterrado u objeto); abajo 5 si no
  // EU 0x277AF0 FUN_00277af0 (busqueda: animacion 7 entera; al acabar, 8 si sale algo o 10 si no hay nada)
  PonerPose(f, 7, 0x0B);
  SonidoBuscarB2(f);
  REXLOG_INFO("dbz3 tablero b2: turno {}: {} busca en la casilla {} (movimientos {} -> {})", g_turno, Nombre(f),
              f.casilla, f.movs + 1, f.movs);
  for (size_t k = 0; k < g_f.size(); ++k) {
    Ficha& s = g_f[k];
    if (s.oculta && !s.fuera && s.casilla == f.casilla) {
      s.oculta = false;
      s.rival = true;
      g_pend_mov = i;   // el que se movio (buscar) es el que sigue la camara del contacto
      // EU 0x277A90 FUN_00277a90 (estado 0xB y animacion 8 antes del contacto con el rival enterrado)
      PonerPose(f, 8, 0x0B);
      return Contacto(i, int(k));
    }
  }
  auto queda = [&](const Objeto& o) { return o.casilla == f.casilla && Escondido(o); };
  const auto it = std::find_if(g_obj.begin(), g_obj.end(), queda);
  const bool hallazgo = it != g_obj.end() && (it->tipo != 0 || BolaEn(f.casilla) >= 0);
  if (it != g_obj.end()) it->hecho = true;   // incluso un candidato a Bola vacío (0x27C830)
  if (hallazgo) {
    Coger(f, *it, true);
  } else {
    if (std::getenv("DBZ3_TEST_B2_BUSCAR"))
      REXLOG_INFO("dbz3 tablero b2: búsqueda vacía casilla {}, quedan {} movimientos", f.casilla, f.movs);
    Aviso(T::T("No hay nada.", "Nothing here."));
    g_marca_tipo = 5;
    // PUL-B2 (dbz3_b2_fx_nativo): FUN_00274880 tipo 5 pide el sonido 5 por el canal 3 (el 0x13 del tipo 4 ya sale con el objeto)
    if (REXCVAR_GET(dbz3_b2_audio_fiel)) SonidoCanal3(5);
    f.pose_sig = 10, f.estado_sig = 4;   // 0x277A30: gesto de "nada" y vuelta al reposo
  }
  FinDeAccion();
}

// s9b (solo para la prueba automatica): disparadores de casilla (T3) que ahora valen para la pieza n. Una "trampa" saca a
// la pieza del tablero o la recoloca (ordenes 33 / 55 / 57 de su propio guion: fase V, casilla 12 sin la bandera 305 =
// guion 312, vuelve a la 24); un "final" acaba la fase (ordenes 41 / 42, siguiendo los saltos 44: fase V, casilla 22 con
// la 305). El automatico las evita / las busca; sin esto la fase V daba vueltas hasta agotar la prueba.
bool GuionHace(int k, int n, int prof, bool final_) {
  if (k < 0 || k >= int(g_d.guiones.size()) || prof > 4) return false;
  for (const auto& o : g_d.guiones[size_t(k)]) {
    if (final_ ? (o[1] == 41 || o[1] == 42) : ((o[1] == 33 || o[1] == 55 || o[1] == 57) && o[2] == n)) return true;
    if (o[1] == 44 && GuionHace(o[2], n, prof + 1, final_)) return true;
  }
  return false;
}
// s9b: el combate de `a` contra el rival `r`, si lo gana, acaba en un guion que PIERDE la fase (orden 43)? (fase V: eliminar al
// tercer subordinado con las banderas 301 y 302 = guion 306, Majin Bu). El automatico no da ese golpe.
bool GuionPierde(int k, int prof) {
  if (k < 0 || k >= int(g_d.guiones.size()) || prof > 4) return false;
  for (const auto& o : g_d.guiones[size_t(k)]) {
    if (o[1] == 43) return true;
    if (o[1] == 44 && GuionPierde(o[2], prof + 1)) return true;
  }
  return false;
}
// Banderas cuyo conjunto hace perder: las de las condiciones de los sucesos de combate (T5) que acaban en un guion con orden 43.
// Un contacto "cuesta" si su guion enciende una de ellas (fase V: 301 y 302; el tercer contacto con un subordinado pierde).
// El lider (Goku) no acepta ese coste (los de los aliados solo cuentan al eliminar, T5 con codigo 4: que peleen ellos) y los
// aliados lo aceptan mientras quede otra bandera sin encender.
bool GuionEnciende(int k, const std::vector<int>& L, int prof) {
  if (k < 0 || k >= int(g_d.guiones.size()) || prof > 4) return false;
  for (const auto& o : g_d.guiones[size_t(k)]) {
    if (o[1] == 1 && std::find(L.begin(), L.end(), o[2]) != L.end() && !Bandera(o[2])) return true;
    if (o[1] == 44 && GuionEnciende(o[2], L, prof + 1)) return true;
  }
  return false;
}
bool Peligroso(const Ficha& a, const Ficha& r) {
  int suceso = -1;
  for (size_t i = 1; i < g_d.t4.size() && suceso < 0; ++i) {   // la misma busqueda que SucesosDeContacto
    const auto& t = g_d.t4[i];
    const int ca = t[0] ? PersonajeDe(t[0]) : -1, cb = t[1] ? PersonajeDe(t[1]) : -1;
    bool vale;
    if (ca < 0 && cb < 0) vale = false;
    else if (cb < 0) vale = ca == a.c || ca == r.c;
    else if (ca < 0) vale = cb == a.c || cb == r.c;
    else vale = (ca == a.c && cb == r.c) || (ca == r.c && cb == a.c);
    if (vale && (t[2] == 0 || t[2] == a.casilla || t[2] == r.casilla) && Condiciones(t, 7)) suceso = int(i);
  }
  if (suceso < 0) return false;
  const int cod = r.barras - 1 <= 0 ? 4 : 1;   // gana el jugador, con o sin eliminar al rival
  int guion = -1;
  for (const auto& t : g_d.t5)
    if (t[0] == suceso && (t[1] == 5 || t[1] == cod) && Condiciones(t, 4)) {
      guion = t[2];
      break;
    }
  if (guion < 0) return false;
  static std::string ultimo;   // s9b: traza (solo cuando cambia) de por que un contacto se da por peligroso
  const std::string clave = std::to_string(a.n) + ">" + std::to_string(r.n) + ":" + std::to_string(suceso) + "/" + std::to_string(guion) + "/" +
                            std::to_string(Bandera(301)) + std::to_string(Bandera(302));
  if (GuionPierde(guion, 0)) {
    if (ultimo != clave) REXLOG_INFO("dbz3 tablero b2: peligro: {} contra {}: suceso {} cod {} -> guion {} PIERDE", Nombre(a), Nombre(r), suceso, cod, guion);
    ultimo = clave;
    return true;
  }
  std::vector<int> L;   // banderas que juntas hacen perder
  for (const auto& t : g_d.t5)
    if (GuionPierde(t[2], 0))
      for (size_t k = 4; k < t.size(); ++k)
        if (t[k] > 0 && std::find(L.begin(), L.end(), t[k]) == L.end()) L.push_back(t[k]);
  if (L.empty() || !GuionEnciende(guion, L, 0)) return false;
  int sin_encender = 0;
  for (int b : L) sin_encender += !Bandera(b);
  const bool peligro = (a.c == kGoku && a.bando == 4) || sin_encender <= 1;
  if (peligro && ultimo != clave) REXLOG_INFO("dbz3 tablero b2: peligro: {} contra {}: suceso {} cod {} -> guion {} enciende banderas de derrota (sin encender {})", Nombre(a), Nombre(r), suceso, cod, guion, sin_encender);
  if (peligro) ultimo = clave;
  return peligro;
}
bool DisparadorDeCasilla(int c, const Ficha& f, bool final_) {
  for (const auto& t : g_d.t3) {
    if (t[2] != 0 || t[0] < 0 || (t[0] != 0 && t[0] != f.n) || t[1] != c || !Condiciones(t, 5)) continue;
    return GuionHace(t[3], f.n, 0, final_);   // el primero que vale es el que corre (SucesosDeCasilla)
  }
  return false;
}

// Prueba (auto): la ficha elegida del jugador va primero a la Bola de la fase (y la busca si esta enterrada), despues al
// jefe (por su casilla) y, si no se puede llegar, al rival mas cercano. DS23: la tabla kB2aB3 cubre los 53 de B2, asi
// que ya no se salta a nadie por "solo de B2" (los que no existen en B3 usan su donante y su nombre del ELF).
void Auto() {
  if (g_estado == kPrepara) return Empezar();
  if (g_estado != kJuego || g_pend_j >= 0 || g_fase_rival || g_elegir > 0) return;
  Ficha& f = g_f[size_t(g_sel)];
  if (!f.jugador || f.movs <= 0 || B2aB3(f.c) < 0) {
    f.movs = 0;
    return FinDeAccion();
  }
  // PRUEBA: DBZ3_TEST_B2_JEFE=1 va antes al jefe que a la Bola (para ver los guiones de vencerlo: orden 70)
  static const bool jefe_antes = std::getenv("DBZ3_TEST_B2_JEFE") != nullptr;
  const bool bola = !g_bolas_fase.empty() && !(jefe_antes && g_jefe >= 0 && Activa(g_f[size_t(g_jefe)]));
  if (bola && BolaEn(f.casilla) >= 0 && std::any_of(g_obj.begin(), g_obj.end(), [&](const Objeto& o) {
        return o.casilla == f.casilla && Escondido(o);
      })) return Buscar(g_sel);
  const bool jefe = g_jefe >= 0 && Activa(g_f[size_t(g_jefe)]) && B2aB3(g_f[size_t(g_jefe)].c) >= 0;
  // primer paso del camino mas corto hasta la primera casilla que cumple `meta` (-1 si no hay)
  auto paso = [&](auto meta) {
    const size_t n = g_d.casillas.size();
    std::vector<int> padre(n, -1);
    std::vector<int> cola{f.casilla};
    padre[size_t(f.casilla)] = f.casilla;
    for (size_t q = 0; q < cola.size(); ++q) {
      const int c = cola[q];
      if (c != f.casilla && meta(c)) {
        int p = c;
        // R20 dsFLUIDEZ_3: tope de la cadena (antes, un padre corrupto = bucle infinito)
        for (int guarda = 0; guarda <= int(n) && p >= 0 && p < int(n) && padre[size_t(p)] != f.casilla; ++guarda)
          p = padre[size_t(p)];
        if (p < 0 || p >= int(n) || padre[size_t(p)] != f.casilla) return -1;
        return p;
      }
      // s9b: pisar la alfombra de Mr. Popo (tipo 3) te lleva a su destino (Mover): desde ella solo se sigue por ahi. Sin esto el
      // camino mas corto de la fase IX pasaba por la 26 y volvia a la 11 para siempre.
      std::vector<int> alfombra;
      const Casilla& cc = g_d.casillas[size_t(c)];
      if (c != f.casilla && cc.tipo == 3 && cc.destino > 0 && FichaEn(cc.destino, true) < 0) alfombra.push_back(cc.destino);
      for (int v : alfombra.empty() ? std::vector<int>(std::begin(cc.vec), std::end(cc.vec)) : alfombra) {
        if (v <= 0 || v >= int(n) || padre[size_t(v)] >= 0 || DisparadorDeCasilla(v, f, false)) continue;
        // un rival que no se puede combatir (ID fuera de la tabla, o peligroso para esta pieza) tapa su casilla
        if (const int r = FichaEn(v, true); r >= 0 && (B2aB3(g_f[size_t(r)].c) < 0 || Peligroso(f, g_f[size_t(r)]))) continue;
        padre[size_t(v)] = c;
        cola.push_back(v);
      }
    }
    return -1;
  };
  int p = -1;
  // s9b: una casilla que acaba la fase para esta pieza (y cuyas banderas ya valen) va antes que nada
  if (!jefe_antes) p = paso([&](int c) { return DisparadorDeCasilla(c, f, true); });
  // s9b: los aliados despejan el camino del lider: el rival visible que tapa su ruta (sin contar rivales) hasta la casilla final
  const bool lider = f.c == kGoku && f.bando == 4;
  if (p < 0 && !lider && !jefe_antes) {
    const Ficha* gk = nullptr;
    for (const Ficha& x : g_f)
      if (Activa(x) && x.jugador && x.c == kGoku && x.bando == 4) gk = &x;
    int bloqueo = -1;
    if (gk) {
      const size_t n = g_d.casillas.size();
      std::vector<int> padre(n, -1), cola{gk->casilla};
      padre[size_t(gk->casilla)] = gk->casilla;
      int meta = -1;
      for (size_t q = 0; q < cola.size() && meta < 0; ++q) {
        const int c = cola[q];
        if (c != gk->casilla && DisparadorDeCasilla(c, *gk, true)) meta = c;
        for (int v : g_d.casillas[size_t(c)].vec)
          if (v > 0 && v < int(n) && padre[size_t(v)] < 0 && !DisparadorDeCasilla(v, *gk, false)) {
            padre[size_t(v)] = c;
            cola.push_back(v);
          }
      }
      for (int c = meta, guarda = 0; c > 0 && c < int(padre.size()) && c != gk->casilla && guarda <= int(padre.size());
           c = padre[size_t(c)], ++guarda) {   // R20 dsFLUIDEZ_3: con tope (cadena de padres corrupta)
        const int r = FichaEn(c, true);
        if (r >= 0 && B2aB3(g_f[size_t(r)].c) >= 0) bloqueo = c;   // el mas cercano al lider queda al final
      }
    }
    if (bloqueo > 0) p = paso([&](int c) { return c == bloqueo; });
  }
  if (p < 0 && bola) p = paso([](int c) { return BolaEn(c) >= 0; });
  if (p < 0 && jefe) p = paso([](int c) { return c == g_f[size_t(g_jefe)].casilla; });
  if (p < 0) p = paso([&](int c) {
    const int r = FichaEn(c, true);
    return r >= 0 && B2aB3(g_f[size_t(r)].c) >= 0 && !Peligroso(f, g_f[size_t(r)]);
  });
  // s9: sin Bola, jefe ni rival visible, el original obliga a BUSCAR: los rivales escondidos (Ginyu, Freezer en la fase 2)
  // solo salen al buscar en su casilla. Antes el automatico se quedaba quieto para siempre (128 turnos en la fase 2).
  if (p < 0) {
    // s9b: primero los escondidos de bando 6 (el "ayudante": Kaio-shin de la fase V, que abre el camino con su derrota); los
    // demas despues. Buscar antes al subordinado mas cercano llevaba a eliminar a los tres y perder la fase V (guion 306).
    for (int pasada = 0; pasada < 2 && p < 0; ++pasada) {
      auto escondido = [&](int c) {
        for (const Ficha& x : g_f)
          if (!x.jugador && x.oculta && !x.fuera && x.casilla == c && !Peligroso(f, x) && (pasada == 1 || x.bando == 6))
            return true;
        return false;
      };
      if (escondido(f.casilla)) return Buscar(g_sel);
      p = paso(escondido);
    }
    if (p < 0) {
      // Un rival en la casilla de la pieza elegida es un ataque, no un destino (EU 0x236EA0 FUN_00236ea0:
      // FUN_00278320 != 0 -> EU 0x236420 FUN_00236420). Es lo que hace un jugador y lo unico que cierra la
      // fase 3: con Freezer/Vegeta en la casilla 4, el destino solo se buscaba en otras casillas y no habia ninguno.
      // Se mantiene la guardia de las fases con trampa (V: un contacto que enciende 301/302 pierde la fase).
      const int ocup = FichaEn(f.casilla, true);
      if (ocup >= 0 && !Peligroso(f, g_f[size_t(ocup)]) && AtacarOcupante(g_sel)) return;
      std::string e;   // s9b: estado para saber por que (rivales y si son peligrosos para esta pieza)
      for (const Ficha& x : g_f)
        if (!x.fuera && (x.rival || x.oculta)) e += " " + Nombre(x) + "@" + std::to_string(x.casilla) + (x.oculta ? "(oculto)" : "") +
                                                 (x.rival && !x.oculta && Peligroso(f, x) ? "(peligro)" : "");
      REXLOG_INFO("dbz3 tablero b2: automatico: {} en {} no tiene a donde ir;{}", Nombre(f), f.casilla, e);
    }
  }
  if (p > 0) return Mover(g_sel, p);
  f.movs = 0;
  FinDeAccion();
}

// ---- Dibujo ----
struct Tex {
  std::unique_ptr<rex::ui::ImmediateTexture> t;
  float w = 0, h = 0;
  ImTextureID id() const { return reinterpret_cast<ImTextureID>(t.get()); }
  explicit operator bool() const { return t != nullptr; }
};
std::vector<Tex> g_tmapa, g_tfichas, g_ticonos, g_tadornos, g_tloc, g_thud, g_tmpt, g_tayuda, g_tzenie;
std::vector<Tex> g_terreno_hd;
// Columna donde empieza la frase de cada tira de ayuda (1145), tras "boton :". Los dos puntos son el primer bloque estrecho
// de columnas con dos manchas de igual alto; en tres tiras van pegados a la letra y vale la posicion comun (49).
std::vector<float> g_corte_ayuda;
float AyudaConBoton(ImDrawList* dl, int tira, float x, float cy, float s);   // definida abajo
float CorteAyuda(const Imagen& im) {
  if (im.w <= 0 || im.h <= 0 || im.rgba.size() < size_t(im.w) * im.h * 4) return 0;
  auto tinta = [&](int x, int y) { return im.rgba[(size_t(y) * im.w + x) * 4 + 3] > 40; };
  auto llena = [&](int x) { for (int y = 0; y < im.h; ++y) if (tinta(x, y)) return true; return false; };
  for (int x = 0; x < im.w;) {
    if (!llena(x)) { ++x; continue; }
    int e = x;
    while (e < im.w && llena(e)) ++e;
    int alto[2] = {}, n = 0;
    for (int y = 0; e - x <= 9 && y < im.h; ++y) {
      auto fila = [&](int f) { for (int c = x; c < e; ++c) if (tinta(c, f)) return true; return false; };
      if (!fila(y)) continue;
      const int y0 = y;
      while (y < im.h && fila(y)) ++y;
      if (n < 2) alto[n] = y - y0;
      ++n;
    }
    if (n == 2 && std::abs(alto[0] - alto[1]) <= 1) {
      while (e < im.w && !llena(e)) ++e;
      return float(e);
    }
    x = e;
  }
  return std::min(49.f, float(im.w));
}
Tex g_tgo, g_tgoku, g_thoyo, g_tcabezas;
std::vector<Tex> g_tresumen, g_tgameover;
// S1-F07.2: cierre intermitente al empezar el tablero (0xC0000005 en D3D12Core+0x8A119, RSI = texto "t\mods\o..."):
// la escena (T155, M207...) se cerraba A MITAD de cuadro (`g_esc = Escena{}` tras sus AddImage) y destruia sus
// ImmediateTexture; ImGui pintaba despues ese cuadro con el puntero ya liberado (D3D12ImmediateDrawer::Draw lee
// texture->resource() de memoria reutilizada -> CreateShaderResourceView con basura). Las texturas que se sueltan
// durante el dibujo van a esta papelera y se destruyen 3 cuadros despues, cuando ningun cuadro pendiente las usa.
std::vector<std::pair<uint64_t, std::vector<Tex>>> g_papelera;
uint64_t g_cuadro_b2 = 0;
void Diferir(std::vector<Tex>&& v) {
  if (!v.empty()) g_papelera.emplace_back(g_cuadro_b2, std::move(v));
}
void VaciarPapelera() {   // al principio de cada cuadro del tablero
  ++g_cuadro_b2;
  std::erase_if(g_papelera, [](const auto& p) { return g_cuadro_b2 - p.first >= 3; });
}
// ---- Escenas, efectos y camara de los guiones ----
// Escenas de texto de DATA_<idioma>.AFS del jugador (comprobado con la ISO europea): 155 = la intro del Mundo Dragon
// (narracion, Shenron, el mapa y Goku), 207 = la charla de Nappa y Raditz al llegar (5 lineas). Las ordenes 4/5/6 NO son
// escenas: FUN_002929A0 carga el #SPX de DATA_CMN (450 / 612 / 943 + id) y de su bytecode salen la entrada del texto y las
// caras de cada linea (AbrirMensajeSpx, abajo), asi que valen las M/P/T de las 9 fases sin tabla fija. El visor de sucesos
// de la orden 41 (FUN_00270A50, b2.c:217936-217950) es otra ventana y sigue sin portar; NO usa DATA_<idioma> 289
// (medido: 289 es el #AMT de mensajes de memory card, 53 textos). FUN_00270550/00270460/00270660 (b2.c:217677-217791)
// consumen el valor dinamico de 0x69b710+0x54 (y, en el visor triple, +0x714/+0x718) como argumento de FUN_0026e020
// y lo limpian. En el decomp no aparece una tabla fija de ids: los suministra el guion/VM; no se pueden listar desde una
// constante ni mapear a DATA 289. Nota estatica: localizar IDs requeriria seguir la VM y cada guion, no copiar una tabla.
// DS43: estado de una celda de la tabla 0x691CB0 que el guion #SPX deja montada (patron del #AMA, capa, posicion y
// banderas). Lo llena `spx::Maquina` al llegar al texto (ver `spx::Salida`) y lo pinta `DibEscena` en vez de la maqueta fija.
// Tiempos de la VM, en unidades de 1/60 s. La simulacion recorre todas las
// frases, pero la reproduccion solo avanza al recibir el mando del jugador.
struct LineaSpx {
  int voz = -1, quien = -1, imagen = -1;
  int t_voz = -1, t_texto = -1, t_boca = -1;
  float x = -1, y = -1;
};
struct CambioSpx { int t, bloque, entrada, patron; };
struct CierreSpx {
  int tecla = -1, cambio = -1, fin = -1, fundido = 0;
  bool negro = false;
  bool Valido() const { return tecla >= 0 && cambio >= tecla && fin > cambio && fundido > 0; }
};
struct ActorSpx {
  int pj = -1, traje = 0, forma = 0, camara = -1, t_camara = -1;
  float x = 0, y = 0;
};
struct LuzSpx {
  int t, lado, modo;
  float duracion, nivel;
  std::array<float,3> rgb;
};
struct RepartoSpx {
  std::array<ActorSpx,2> actor;
  std::vector<LuzSpx> luces;
  std::vector<std::array<int,4>> partes;   // t, actor, pieza, variante
};
struct MptCelda {
  int bloque = 0, entrada = 0, patron = 0, flags = 0;
  float ancho = 0, x = 0, y = 0, capa = 0;
  uint32_t prioridad_tarea = 0, orden_tarea = 0;
  int t_patron = 0;
};
// El #AMM contiene Euler ZYX en vueltas de 16 bits. Interpolar en S3
// entre claves, al cerrar el ciclo y al cambiar de orden, siempre en el
// hemisferio mas cercano. Las traslaciones se mezclan aparte.
using GiroPanel = std::array<float, 4>;   // w, x, y, z
GiroPanel UnitarioPanel(GiroPanel q) {
  float n = 0;
  for (float v : q) n += v*v;
  if (!std::isfinite(n) || n < 1.e-12f) return {1, 0, 0, 0};
  const float inv = 1.f / std::sqrt(n);
  for (float& v : q) v *= inv;
  return q;
}
GiroPanel GiroClavePanel(const std::array<uint16_t, 4>& a) {
  constexpr float k = 3.14159265359f / 65536.f;
  const float cx = std::cos(a[1]*k), sx = std::sin(a[1]*k);
  const float cy = std::cos(a[2]*k), sy = std::sin(a[2]*k);
  const float cz = std::cos(a[3]*k), sz = std::sin(a[3]*k);
  return UnitarioPanel({cz*cy*cx + sz*sy*sx, cz*cy*sx - sz*sy*cx,
                        cz*sy*cx + sz*cy*sx, sz*cy*cx - cz*sy*sx});
}
GiroPanel SlerpPanel(GiroPanel a, GiroPanel b, float u) {
  float d = 0;
  for (size_t j = 0; j < 4; ++j) d += a[j]*b[j];
  if (d < 0) { d = -d; for (float& v : b) v = -v; }
  u = std::clamp(u, 0.f, 1.f);
  float ca = 1-u, cb = u;
  if (d < .9995f) {
    const float ang = std::acos(d), inv = 1.f / std::sin(ang);
    ca = std::sin(ca*ang)*inv;
    cb = std::sin(cb*ang)*inv;
  }
  for (size_t j = 0; j < 4; ++j) a[j] = a[j]*ca + b[j]*cb;
  return UnitarioPanel(a);
}
struct EjePanel {
  GiroPanel q{1,0,0,0};
  std::array<float, 3> pos{};
};
EjePanel MezclarPanel(const EjePanel& a, const EjePanel& b, float f) {
  EjePanel p;
  p.q = SlerpPanel(a.q, b.q, f);
  for (size_t j = 0; j < 3; ++j) p.pos[j] = std::lerp(a.pos[j], b.pos[j], f);
  return p;
}
ps2::M34 MatrizPanel(const EjePanel& p) {
  const auto [w,x,y,z] = p.q;
  return {{1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w), p.pos[0],
           2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w), p.pos[1],
           2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y), p.pos[2]}};
}
template<class Pista, class F>
void ClavesPanel(const Pista& pista, float c, F usar) {
  if (pista.empty()) return;
  auto it = std::upper_bound(pista.begin(), pista.end(), c, [](float t, const auto& a){return t < float(a[0]);});
  const auto& a = it == pista.begin() ? *it : *std::prev(it);
  const auto& b = it == pista.end() ? a : *it;
  const float u = b[0] > a[0] ? (c - float(a[0])) / (float(b[0]) - float(a[0])) : 0.f;
  usar(a, b, u);
}
EjePanel MuestrearPanel(const ps2::Anim& an, size_t i, EjePanel reposo, float c) {
  auto en = [&](float t) {
    EjePanel p = reposo;
    ClavesPanel(an.ang[i], t, [&](const auto& a, const auto& b, float u) {
      p.q = SlerpPanel(GiroClavePanel(a), GiroClavePanel(b), u);
    });
    ClavesPanel(an.pos[i], t, [&](const auto& a, const auto& b, float u) {
      for (size_t j = 0; j < 3; ++j) p.pos[j] += std::lerp(a[j+1], b[j+1], u);
    });
    return p;
  };
  if (an.cuadros <= 1) return en(0);
  const float n = float(an.cuadros);
  c = std::fmod(std::max(0.f, c), n);
  EjePanel p = en(c);
  // Conservar las claves en bucles ya cerrados. En clips abiertos
  // reservar hasta seis cuadros para volver a la pose de partida.
  const float margen = std::min(6.f, n * .25f);
  if (c > n - margen) {
    const EjePanel ini = en(0), fin = en(n-1);
    if (ini.q != fin.q || ini.pos != fin.pos) {
      const float u = (c - n + margen) / margen;
      // Fijar ambos extremos evita cambiar de hemisferio a mitad del cierre.
      p = MezclarPanel(en(n - margen), ini, u*u*(3.f-2.f*u));
    }
  }
  return p;
}
struct TiempoPanel {
  int boca = -1, variante = 0;
  float ultima_boca = -1;
  std::vector<GiroPanel> labios;
  int orden = -2;
  float inicio = 0;
  std::vector<EjePanel> anterior, actual;
  float Segundos(int nueva, float t, float linea, bool quieto) {
    if (nueva != orden || t < inicio) {
      anterior = actual;
      orden = nueva;
      inicio = std::min(t, linea);
    }
    return quieto ? 0.f : std::max(0.f, t - inicio);
  }
  EjePanel Aplicar(size_t j, EjePanel pose, float t) {
    if (anterior.size() == actual.size()) {
      const float u = std::clamp((t - inicio)*10.f, 0.f, 1.f);
      pose = MezclarPanel(anterior[j], pose, u*u*(3-2*u));
    }
    // Tambien el signo almacenado debe ser continuo entre muestras.
    float d = 0;
    for (size_t k = 0; k < 4; ++k) d += actual[j].q[k]*pose.q[k];
    if (d < 0) for (float& v : pose.q) v = -v;
    return actual[j] = pose;
  }
};

struct Escena {
  bool abierta = false, teatro = false, comic = false, bustos = false;   // comic: panel de las ventanas P/T (CMN 793 + 791)
  std::vector<Tex> img;
  std::vector<int> textos, fondos;   // indices de img: lineas de texto y fondos (teatro)
  size_t paso = 0;
  float t0 = 0;
  int numero = 0;                 // entrada de DATA_<idioma>
  std::vector<LineaSpx> frases;
  std::vector<CambioSpx> cambios;
  RepartoSpx reparto;
  std::vector<int> t_cuerpo;
  CierreSpx cierre;
  float salida = -1;
  int t_inicio = 0;
  bool frases_pal = false;
  std::vector<int> hablan;        // charla: ID de B2 de quien dice cada linea (-1 = sin cara)
  std::vector<int> voces;         // entrada de ADX_US.AFS de la voz de cada linea (builtin 0x159 del #SPX; -1 = sin voz)
  int voz_paso = -1;              // linea cuya voz ya se mando
  float voz_inicio = 0;
  std::array<TiempoPanel, 2> panel;
  // DS43: celdas de sprite del guion (0x691CB0) y los recursos que pidio (ruta del .ama / .amt por bloque).
  std::vector<MptCelda> celdas;
  std::array<std::string, 8> recursos_ama, recursos_amt;
  std::array<int, 8> celda_ama{{-1, -1, -1, -1, -1, -1, -1, -1}}, celda_amt{{-1, -1, -1, -1, -1, -1, -1, -1}};
  float voz_fin = 0;              // segundos desde t0 en que acaba la voz (duracion real del ADX); 0 = sin voz
  // R23 BOCA-03: las ordenes de boca del guion (0x141, en orden) y la pista #AMK de la escena (P_AMK/P_nnn.AMK).
  std::vector<std::array<int, 5>> bocas;
  dbz3::anim::apev::boca::BancoAMK amk;
  bool amk_ok = false;
  std::map<int, std::vector<uint8_t>> bancos_panel;
  bool preparar_panel = false, iniciar_panel = false;
  std::vector<int> actores;   // banco #AMM (CMN) de cada actor de la escena (0x151)
  std::vector<std::array<int, 5>> cuerpos;   // B2-27: 0x144 {bocas antes, modo, clip, banco, actor}
  // PEND #4: ranura del texto en 0x68ED90 tal como la dejo el guion: ancla (0x42), banderas (0x46) y RGBA GS (0x43).
  bool txt_ok = false;
  float txt_x = 0, txt_y = 0;
  int txt_flags = 0;
  float txt_rgba[4] = {128, 128, 128, 128};
  int txt_fundido = 1;   // cuadros del fundido de entrada (0x47)
} g_esc;
// Tiempos medidos desde la primera orden del marco. Al avanzar cambia
// la base de tiempo, sin volver a lanzar la entrada de la escena.
struct RelojFrase {
  const LineaSpx* linea;
  float inicio, ahora;
  const CierreSpx* cierre;
  RelojFrase(const Escena& e, float desde)
      : linea(e.frases_pal && e.paso < e.frases.size() ? &e.frases[e.paso] : nullptr),
        inicio(linea ? float(e.paso ? linea->t_voz : e.t_inicio) : 0.f),
        ahora(inicio + desde * 60.f),
        cierre(linea && e.salida >= 0 ? &e.cierre : nullptr) {
    if (cierre) ahora = cierre->tecla + std::max(0.f, desde - e.salida) * 60.f;
  }
  float Salida() const {
    return cierre ? std::clamp((ahora - cierre->cambio) / cierre->fundido, 0.f, 1.f) : 0.f;
  }
  bool Voz() const { return !linea || ahora >= linea->t_voz; }
  bool Texto() const { return !linea || ahora >= linea->t_texto; }
  float Tinta() const { return linea ? ahora - linea->t_texto : ahora; }
  // La simulacion pulsa X para extraer las frases siguientes. En el
  // juego el estado de espera dura hasta que lo decide el jugador.
  float Ordenes() const { return linea && !cierre ? std::min(ahora, float(std::max(linea->t_texto, linea->t_boca))) : ahora; }
};
bool EscenaAbierta() { return g_esc.abierta; }


// Scale2x en la hoja de texto. Copiar RGBA juntos evita colorear las
// diagonales con el RGB del fondo transparente. No cambia la caja del AMT.
Imagen LetrasB2x2(const Imagen& im) {
  Imagen out{2 * im.w, 2 * im.h};
  out.rgba.resize(size_t(out.w) * out.h * 4);
  auto leer = [&](int x, int y) {
    uint32_t v;
    std::memcpy(&v, im.rgba.data() + 4 * (y * im.w + x), 4);
    return v;
  };
  for (int y = 0; y < im.h; ++y) for (int x = 0; x < im.w; ++x) {
    const uint32_t e = leer(x, y), b = leer(x, std::max(y - 1, 0)), h = leer(x, std::min(y + 1, im.h - 1));
    const uint32_t d = leer(std::max(x - 1, 0), y), f = leer(std::min(x + 1, im.w - 1), y);
    const bool borde = b != h && d != f;
    const uint32_t fila0[] = {borde && b == d ? b : e, borde && b == f ? b : e};
    const uint32_t fila1[] = {borde && h == d ? h : e, borde && h == f ? h : e};
    auto* p = out.rgba.data() + 8 * (y * out.w + x);
    std::memcpy(p, fila0, sizeof(fila0));
    std::memcpy(p + 4 * out.w, fila1, sizeof(fila1));
  }
  return out;
}

void AbrirEscenaLeida(int letra, int n, const std::vector<uint8_t>* precarga) {
  auto* dr = dbz3::launcher::PreviewDrawer();
  AfsPs2 loc;
  if (!dr || n <= 0 || g_iso_b2.empty() || (!precarga && !loc.Abrir(g_iso_b2, g_loc_afs))) return;
  const auto local = precarga ? std::vector<uint8_t>{} : loc.Entrada(size_t(n));
  const auto& e = precarga ? *precarga : local;
  const int cuantas = CuantasAmt(e);
  if (cuantas <= 0) {
    REXLOG_INFO("dbz3 tablero b2: escena {}{}: no es un #AMT (sin poner)", char(letra), n);
    return;
  }
  // M001/M002: una textura por linea, incluso si es corta. El indice
  // original del AMT tambien selecciona la cara y la voz del SPX.
  const bool hoja_m = letra == 'M' && ((n == 207 && cuantas == 6) || (n == 208 && cuantas == 1));
  Escena esc;
  bool solo_lineas = true;
  for (int j = 0; j < std::min(cuantas, 64); ++j) {
    const Imagen im = TexturaAmt(e, j);
    Tex x;
    if (hoja_m) esc.textos.push_back(j);
    if (im) {
      x.w = float(im.w);
      x.h = float(im.h);
      size_t opacos = 0;
      for (size_t q = 3; q < im.rgba.size(); q += 4) opacos += im.rgba[q] > 100;
      const float cubre = float(opacos) / float(std::max(1, im.w * im.h));
      if (REXCVAR_GET(dbz3_b2_texto_x2) && (letra == 'M' || letra == 'P' || letra == 'T') && n != 155 &&
          im.w <= 520 && im.h <= 130 && cubre < 0.45f && im.rgba.size() == size_t(im.w) * im.h * 4) {
        const Imagen doble = LetrasB2x2(im);
        x.t = dr->CreateTexture(uint32_t(doble.w), uint32_t(doble.h), rex::ui::ImmediateTextureFilter::kLinear, false, doble.rgba.data());
      }
      if (!x.t) x.t = dr->CreateTexture(uint32_t(im.w), uint32_t(im.h), rex::ui::ImmediateTextureFilter::kLinear, false, im.rgba.data());
      // textos: anchos y casi transparentes (letras); fondos: grandes y llenos (Shenron, el mapa, Goku). Las cintas,
      // el logo y las Bolas (anchos pero bajos, o pequenos) se quedan fuera.
      if (!hoja_m) {
        if (im.w >= 300 && im.h >= 40 && cubre < 0.45f) esc.textos.push_back(j);
        else if (im.w * im.h >= 100000 && cubre >= 0.4f) esc.fondos.push_back(j);
        if (im.h > 130 || im.w > 520) solo_lineas = false;
      }
    }
    esc.img.push_back(std::move(x));
  }
  // Las hojas P/T contienen las lineas en orden, incluidas las cortas que no
  // pasan el filtro de 300 px. Original P323 (capturas 03/04 de REFS): primero
  // "Gikhikhi!", despues la respuesta de Goku. Conservar solo la primera
  // adelantaba el combate y hacia imposible reproducir la segunda pose.
  if (solo_lineas && (esc.textos.empty() || letra == 'P' || letra == 'T')) {
    esc.textos.clear();
    for (size_t j = 0; j < esc.img.size(); ++j)
      if (esc.img[j]) esc.textos.push_back(int(j));
  }
  esc.teatro = !esc.fondos.empty() && !esc.textos.empty();
  esc.comic = !esc.teatro && (letra == 'P' || letra == 'T');
  esc.bustos = esc.comic && letra == 'P';   // las P llevan a Goku y al rival en 3D: modelo de B3 + banco de B2 y su #AMC (DS23)
  if (!esc.teatro && !solo_lineas) {
    REXLOG_INFO("dbz3 tablero b2: escena {}{}: {} imagenes que no son una charla (sin poner)", char(letra), n, cuantas);
    return;
  }
  if (esc.textos.empty()) return;
  esc.abierta = true;
  esc.t0 = g_ahora;
  esc.numero = n;
  // quien habla en la charla de la llegada (capturas del original: Raditz, Nappa, Nappa, Nappa, Nappa, Raditz)
  if (n == 207) esc.hablan = {9, 10, 10, 10, 10, 9};   // ID de B2: 9 Raditz, 10 Nappa
  if (std::getenv("DBZ3_TEST_B2PAN")) REXLOG_INFO("dbz3 tablero b2: escena {}{} leida de {}", char(letra), n, g_loc_afs);
  REXLOG_INFO("dbz3 tablero b2: escena {}{}: {} ({} lineas, {} fondos)", char(letra), n, esc.teatro ? "teatro" : "charla",
              esc.textos.size(), esc.fondos.size());
  Diferir(std::move(g_esc.img));   // S1-F07.2: la escena anterior pudo dibujarse en este mismo cuadro
  g_esc = std::move(esc);
  dbz3::pasarela::nave::BocaB2(-1, -1);
}
void AbrirEscena(int letra, int n) { AbrirEscenaLeida(letra, n, nullptr); }

// ======================================================================================================
// MAQUINA VIRTUAL #SPX (el interprete de guiones de las ventanas de mensaje M/P/T de B2)
// Traduccion de las 9 funciones de instancia (0x14C3F0-0x14C680), del bucle FUN_0014C740, del lanzador de hilos
// FUN_0014FA50, de los decodificadores de operandos (0x14F310-0x14F890) y de los 99 manejadores de operacion de las
// tablas 0x34D980.. (indice = op>>4, entrada = op&15). Un hilo es un bloque de 0x80 bytes: r0..r7 de proposito general,
// r8 = base del codigo, r9 = pc, r10 = destino (etiqueta de reinicio, op 0x90), r11 = SP, r12/r13 = punteros de
// variables del guion, r14 = zona de datos, r15 = fondo de pila; f0..f15 en +0x40. Los 71 builtins (op 0x80) son las
// funciones del juego (texto, voz, camara, modelos...); aqui solo se ejecutan los que dan los datos de la ventana
// (texto, voz, region) y los demas devuelven 1 sin hacer nada (se anotan en `sin_nativo`, mirar el log).
// Medido en los 187 guiones (89 M, 50 P, 48 T): todos llegan a su texto (builtin 0x157) y a su voz (0x159).
// Auditoria LUNA_B2R0 (DIFIERE estructurales de la VM): 0x14C3F0 reserva una instancia de 0x5C en un pool, 0x14C4F0
// libera sus recursos, 0x14C740 ejecuta hasta ceder, 0x14FA50 usa 16 ranuras fijas y 0x14F310 escribe en la memoria real
// del motor. El port reimplementa la VM con una Maquina por guion, hilos con pila propia y un mapa de memoria; mantiene
// la semantica observable (decodificacion, saltos, esperas y builtins), no el almacenamiento interno de PS2.
// ======================================================================================================
namespace spx {
constexpr uint32_t kBase = 0x24;           // FUN_0014C550: base del codigo = cabecera + *(cabecera+0x14)
constexpr uint32_t kPila = 0x1000;         // tamano de la pila de un hilo (manager+0x40)
// 0x14CD10 (opcode 7) usa la conversion float->entero de PowerPC (fctiwz): trunca hacia cero, satura fuera de rango y
// devuelve 0x80000000 con NaN. Un `int32_t(f)` de C++ no define esos casos (auditoria LUNA_B2R0).
static int32_t Fctiwz(float f) {
  if (std::isnan(f)) return INT32_MIN;
  if (f >= 2147483647.0f) return INT32_MAX;
  if (f <= -2147483648.0f) return INT32_MIN;
  return int32_t(f);
}
constexpr int kCuadrosMotor = 0;   // con la espera real del builtin 0x104 el ritmo ya sale bien (voces 483..488 en M001)
constexpr uint32_t kVars = 0x10000;        // r13 de los hilos (manager+0x28)
struct Hilo {
  int32_t r[16] = {};
  float f[16] = {};
  uint32_t pc = 0;
  int espera = 0;
  bool fin = false;
};
struct Dst {   // destino de un operando: registro entero (0), registro float (1) o memoria (2)
  int tipo = 0;
  uint32_t v = 0;
};
struct Salida {
  int texto = -1;                                  // builtin 0x157: entrada del AFS de idioma
  int texto_slot = -1;                             // ranura de 0x68ED90 donde 0x157 registra ese texto (a0)
  struct LineaT { int retrato = -1, voz = -1; };
  std::vector<LineaSpx> frases;
  std::vector<CambioSpx> cambios;
  RepartoSpx reparto;
  std::vector<int> t_cuerpo;
  CierreSpx cierre;
  int t_inicio = -1;
  std::vector<LineaT> lineas_t;                     // por indice de imagen de texto, no por turno de voz
  bool usa_chara_t = false;
  // PEND #4 (traza del #SPX 451, 29/11): las ranuras de texto reciben 0x46 (banderas E7), 0x45 (ancla x = a2, y = a1, floats)
  // y 0x47 (fundido a RGBA = a3,a2,a1,a0 en floats 0..1 en a4 cuadros). Primer valor de cada uno en el guion.
  int txt_flags = -1;
  float txt_ax = -1, txt_ay = -1;
  float txt_rgba[4] = {0, 0, 0, 0};
  int txt_fundido = 0;
  std::vector<int> caras;                          // [r13+4] por linea ([r13])
  std::vector<std::array<int, 3>> voces;           // builtin 0x159: {entrada, AFS, canal}
  std::vector<int> voz_linea;                      // entrada de ADX_US de cada linea ([r13] en el momento de la llamada)
  std::vector<int> nativos_ignorados;              // builtins que no se ejecutan
  // R23 BOCA-03: builtin 0x145 (EU 0x1E84E0 FUN_001e84e0): habla de la pieza a3 con el clip a1 (animacion del cuerpo del
  // banco a2+1 y boca FUN_001f1770(hablante, a1)), a0 vueltas. {linea ([r13]), vueltas, clip, banco, personaje}
  std::vector<std::array<int, 5>> bocas;
  // R23 BOCA-03: builtin 0x152 (EU 0x1E7AE0 FUN_001e7ae0): carga la entrada a0 del AFS a1 (1 = idioma) en el banco a2 del
  // actor a3 (en las P, el #AMK de la boca: P140 = DATA 468). {entrada, afs, banco, actor}
  std::vector<std::array<int, 4>> cargas;
  std::map<int, std::vector<uint8_t>> bancos_panel, localizados;
  std::string idioma_panel;
  std::vector<std::array<int, 5>> cuerpos;         // B2-27: builtin 0x144 (animacion del cuerpo), ver el case
  int cuadros = 0;
  // DS43: lo que el guion monta para pintar la ventana (no lo que el port dibujaba a mano).
  std::vector<MptCelda> celdas;                    // tabla 0x691CB0: celdas activas en el momento del texto
  std::array<std::string, 8> ama, amt;             // rutas que pide el guion para cada bloque (0x2257B0 / 0x225590)
  std::array<int, 8> id_ama{{-1, -1, -1, -1, -1, -1, -1, -1}};   // entradas que pide por numero (0x224AC0 / 0x224A30)
  std::array<int, 8> id_amt{{-1, -1, -1, -1, -1, -1, -1, -1}};
  struct SpriteEsp {                               // tabla 0x68ED90 (texto y caras de la ventana)
    int slot = 0, imagen = -1, cuadro0 = 0, cuadro1 = 0, flags = 0;
    float x = 320, y = 224, ancho = 0, alto = 0, recorte[4] = {0, 0, 0, 0};
    bool activo = false;
  };
  std::vector<SpriteEsp> sprites;
  std::vector<std::string> rutas;                  // recursos que pide el guion por ruta (0x228F60/0x228CB0/0x228AA0)
  int voz_espera = 0;                              // cuadros que el guion espero por 0x84 (fin real del ADX)
  int cuadro_texto = -1;                           // POST3: cuadro de la VM en que pide su texto (0x157): lo que tarda la entrada
  std::string esperas;                             // POST3: esperas 0x104 anteriores al texto ("cuadro:unidades ")
};

class Maquina {
 public:
  explicit Maquina(const std::vector<uint8_t>& guion) : d_(guion) {}
  Salida sal;
  bool PuedeAvanzar() const {
    // Solo para extraer datos. Una pulsacion mientras 0x11D aun espera la
    // ventana dejaba pendientes tareas de otras lineas y agotaba las 16 ranuras.
    if (sal.frases.empty()) return true;
    const auto& l = sal.frases.back();
    if (l.t_texto < 0) return sal.cuadros - l.t_voz > 600;
    return sal.cuadros >= l.t_texto + std::max(1, sal.txt_fundido) &&
           (!duracion_voz || sal.cuadros >= l.t_voz + duracion_voz(l.voz));
  }
  bool contacto_t = false;
  int id_guion = -1;   // R20 dsFLUIDEZ_3: CMN del #SPX (solo para los avisos del log)
  uint16_t pad = 0;   // botones pulsados en este cuadro (0x3B43AE+0xB8*jugador): lo lee el builtin 0x90
  // DS43: duracion en cuadros de una entrada de ADX_US.AFS (la pone SpxAvanzar, que si tiene la ISO). La usa el builtin
  // 0x84 (FUN_00227310, espera al fin de la voz) para esperar lo que dura el ADX de verdad, no un numero fijo.
  std::function<int(int)> duracion_voz;
  // El sondeo 0x11D consulta los finales de AMBAS pistas del patron.
  // Los bancos proceden del mismo disco que el guion de la ventana.
  std::function<std::vector<uint8_t>(int)> lee_ama;
  std::map<int, std::vector<uint8_t>> ama_vm;
  int EstadoAma(int banco, int patron, float cuadro) {
    if (!lee_ama || banco < 0 || patron < 0) return 0;
    auto [it, nuevo] = ama_vm.try_emplace(banco);
    if (nuevo) it->second = lee_ama(banco);
    const auto& d = it->second;
    if (d.size() < 16 || std::memcmp(d.data(), "#AMA", 4)) return 0;
    auto u = [&](size_t p) { uint32_t v; std::memcpy(&v, d.data()+p, 4); return v; };
    const size_t base = u(12);
    if (base > d.size() || uint32_t(patron) >= u(8) || size_t(patron) >= (d.size() - base) / 64) return 0;
    const size_t q = base + 64 * size_t(patron);
    // FUN_001A7DE0: negativo, en curso o al final con las banderas 2 y 4.
    if (cuadro < 0) return 1 | 8;
    const unsigned flags = u(q + 40);
    return (cuadro < float(int32_t(u(q+32))) - 1 ? 2 : (flags & 2) ? 4 : 0) |
           (cuadro < float(int32_t(u(q+36))) - 1 ? 16 : (flags & 4) ? 32 : 0);
  }

  // EU 0x14C3F0 FUN_0014c3f0
  // Reservar una instancia: aqui la instancia es la propia Maquina (estado 1 = en uso; el juego tiene un pool de 0x5C bytes).
  bool Reservar() {
    if (d_.size() < 0x28 || std::memcmp(d_.data(), "#SPX", 4) != 0) return false;
    estado_ = 1;
    return true;
  }
  // EU 0x14C4F0 FUN_0014c4f0
  void Parar() {   // FUN_00148650(...,1): mata las tareas de la instancia
    for (auto& h : hilos_) h.fin = true;
  }
  // EU 0x14C550 FUN_0014c550
  void PonerGuion() {   // instancia+4 = cabecera, +8 = base = cabecera + *(cabecera+0x14)
    base_ = U32(0x14);
  }
  // EU 0x14C590 FUN_0014c590
  void PonerTablaExt(int tabla) { tabla_ext_ = tabla; }   // 0x379640 en las ventanas de mensaje (las funciones se despachan en Nativo)
  // EU 0x14C5C0 FUN_0014c5c0
  void PonerGancho48(int g) { g48_ = g; }   // 0x281060 (M) / 0x280f90 (P, T): se llama antes de lanzar la entrada
  // EU 0x14C5F0 FUN_0014c5f0
  void PonerGancho4C(int g) { g4c_ = g; }   // 0x292920 (M) / 0x292960 (P, T): al morir el ultimo hilo
  // EU 0x14C620 FUN_0014c620
  void PonerGancho50(int g) { g50_ = g; }   // 0x280d70: al crear un hilo
  // EU 0x14C650 FUN_0014c650
  void PonerGancho54(int g) { g54_ = g; }   // 0x280d20: al terminar un hilo
  // EU 0x14C680 FUN_0014c680
  void Lanzar(int entrada) {   // hilo en cabecera+8+tabla[entrada]
    Crear(base_ + U32(0x20 + 4 * uint32_t(entrada)), 0);
    estado_ = 2;
  }

  // Un cuadro del juego: cada hilo ejecuta hasta que cede (FUN_0014c740 una vez por tarea).
  void Cuadro() {
    ++sal.cuadros;
    for (auto& b : bloques_)   // FUN_001a7ce0: cada cuadro avanza el fotograma de las celdas activas
      for (auto& e : b.ent)
        if (e.activa) e.cuadro += 1.0f;
    const size_t n = hilos_.size();   // los hilos nacidos en este cuadro empiezan en el siguiente
    for (size_t i = 0; i < n; ++i) {
      Hilo& h = hilos_[i];
      if (h.fin) continue;
      if (h.espera > 0) {
        --h.espera;
        continue;
      }
      Ejecutar(h);
    }
  }
  bool Vivo() const {
    for (const auto& h : hilos_)
      if (!h.fin) return true;
    return false;
  }

 private:
  // EU 0x14C740 FUN_0014c740
  void Ejecutar(Hilo& h) {
    int pasos = 0;
    for (;;) {
      if (h.pc >= d_.size() || ++pasos > 20000) {
        if (pasos > 20000) REXLOG_WARN("dbz3 spx: hilo sin ceder en {:#x} (#SPX CMN {})", h.pc, id_guion);
        h.fin = true;
        return;
      }
      const uint8_t op = d_[h.pc++];
      uint32_t cod = Op(h, op);
      while (cod != 1) {
        const uint32_t c = cod & 0xff, val = cod >> 8;
        switch (c) {
          case 2:   // espera `val` cuadros, pila vacia y vuelta a la etiqueta del hilo
            h.espera = int(val) + kCuadrosMotor;  
            h.r[11] = h.r[15] + int32_t(kPila);
            h.pc = uint32_t(h.r[10]);
            return;
          case 3:
            h.espera = int(val);
            return;
          // EU 0x14CAD0 FUN_0014cad0 (cola de FUN_0014CA20: el hilo termina y su ranura queda libre)
          case 4:   // FUN_001485f0: el hilo termina
            h.fin = true;
            return;
          case 5:   // 0x14C740: reinicia la instancia entera, no solo el hilo que pidio el cambio
            Parar();
            Crear(uint32_t(h.r[0]), h.r[1]);
            return;
          case 6:   // op 0x97: FUN_00148650 detiene todas las tareas de la instancia
            Parar();
            return;
          case 7:   // builtin (op 0x80): grupo = val>>4, indice = val&15
            cod = Nativo(h, int(val));
            break;
          default:
            return;
        }
      }
    }
  }
  // EU 0x14FA50 FUN_0014fa50
  void Crear(uint32_t pc, int32_t /*dato*/) {
    // 0x14FA50 / 0x14CA20: el indice se recupera al morir la tarea. Usar el
    // numero de tareas vivas pisaba la pila de otra al quedar un hueco.
    std::array<bool, 16> usadas{};
    for (const auto& x : hilos_) if (!x.fin) usadas[size_t((x.r[15] - 0x40000) / kPila)] = true;
    const auto libre = std::find(usadas.begin(), usadas.end(), false);
    if (libre == usadas.end() || hilos_.size() > 4000) {   // 16 ranuras de 0x80 bytes en manager+0x34
      REXLOG_WARN("dbz3 spx: sin ranuras para otro hilo (#SPX CMN {})", id_guion);
      return;
    }
    hilos_.emplace_back();
    Hilo& h = hilos_.back();
    const int ranura = int(libre - usadas.begin());
    for (uint32_t off = 0; off < 0x400; off += 4) mem_.erase(0x30000 + ranura * 0x400 + off);
    h.r[8] = int32_t(base_);
    h.r[12] = int32_t(kVars + 0x10000);
    h.r[13] = int32_t(kVars);
    h.r[14] = int32_t(0x30000 + ranura * 0x400);
    h.r[15] = int32_t(0x40000 + ranura * kPila);
    h.r[10] = int32_t(pc);
    h.r[11] = h.r[15] + int32_t(kPila);
    h.pc = pc;
  }

  uint32_t U32(uint32_t o) const {
    uint32_t v = 0;
    if (o + 4 <= d_.size()) std::memcpy(&v, &d_[o], 4);
    return v;
  }
  int32_t Rd(uint32_t a) const {
    auto it = mem_.find(a);
    return it == mem_.end() ? 0 : it->second;
  }
  // T084 +0x2B9 guarda el indice de imagen en [r13+4] y el switch escribe [r13+8].
  // 0x41 (+0x76A) usa ese indice en otro hilo. 0x11C puede omitir la actualizacion
  // si se repite el hablante. [r13] no cuenta lineas en T.
  Salida::LineaT* LineaContactoT() {
    const int i = Rd(kVars + 4);
    if (i < 0 || i >= 64 || !mem_.count(kVars + 4)) return nullptr;
    if (sal.lineas_t.size() <= size_t(i)) sal.lineas_t.resize(size_t(i) + 1);
    return &sal.lineas_t[size_t(i)];
  }
  void Wr(uint32_t a, int32_t v) {
    mem_[a] = v;
    if (contacto_t && a == kVars + 8 && v >= 0 && v < 55) {
      if (auto* l = LineaContactoT()) l->retrato = v;
    }
    // las lineas: [r13] = numero de linea, [r13+4] = cara (ID de B2 de la hoja T_CHARA en las M; "motion id" en las P)
    if (a == kVars + 4 && v != -1) {
      const int linea = std::max(0, Rd(kVars));
      if (linea > 63) return;
      if (size_t(linea) >= sal.caras.size()) sal.caras.resize(size_t(linea) + 1, -1);
      sal.caras[size_t(linea)] = v;
    }
  }
  static float AF(int32_t b) {
    float f;
    std::memcpy(&f, &b, 4);
    return f;
  }
  static int32_t AB(float f) {
    int32_t b;
    std::memcpy(&b, &f, 4);
    return b;
  }
  uint8_t Byte(Hilo& h) { return h.pc < d_.size() ? d_[h.pc++] : uint8_t(0); }
  int32_t Imm(Hilo& h, int n) {
    int64_t v = 0;
    for (int i = 0; i < n; ++i) v |= int64_t(Byte(h)) << (8 * i);
    if (n == 1) return int8_t(v);
    if (n == 2) return int16_t(v);
    return int32_t(v);
  }
  uint32_t Dir(Hilo& h, int modo, int n) {   // modos 4-7 (direccion de memoria)
    if (modo == 4) return uint32_t(h.r[n]);
    if (modo == 5) return uint32_t(h.r[n] + Imm(h, 1));
    if (modo == 6) return uint32_t(h.r[n] + Imm(h, 2));
    const int m = Byte(h) >> 4;
    return uint32_t(h.r[n] + h.r[m]);
  }
  // EU 0x14F340 FUN_0014f340
  int32_t LeeI(Hilo& h) {   // operando entero (valor)
    const uint8_t b = Byte(h);
    const int modo = b >> 4, n = b & 15;
    if (modo == 0) return h.r[n];
    if (modo == 1) return Imm(h, 1);
    if (modo == 2) return Imm(h, 2);
    if (modo == 3) return Imm(h, 4);
    return Rd(Dir(h, modo, n));
  }
  // EU 0x14F6D0 FUN_0014f6d0
  Dst DstI(Hilo& h) {   // operando entero (destino)
    const uint8_t b = Byte(h);
    const int modo = b >> 4, n = b & 15;
    if (modo == 0) return {0, uint32_t(n)};
    if (modo == 1) return {2, uint32_t(Imm(h, 1))};
    if (modo == 2) return {2, uint32_t(Imm(h, 2))};
    if (modo == 3) return {2, uint32_t(Imm(h, 4))};
    return {2, Dir(h, modo, n)};
  }
  // EU 0x14F4F0 FUN_0014f4f0
  float LeeF(Hilo& h) {   // operando flotante (valor). Leido del ensamblado: los modos 1/2/3 cargan el inmediato (i8/i16 con signo, i32) como BITS de float (sw + lwc1), no como numero
    const uint8_t b = Byte(h);
    const int modo = b >> 4, n = b & 15;
    if (modo == 0) return h.f[n];
    if (modo == 1) return AF(Imm(h, 1));
    if (modo == 2) return AF(Imm(h, 2));
    if (modo == 3) return AF(Imm(h, 4));
    return AF(Rd(Dir(h, modo, n)));
  }
  // EU 0x14F890 FUN_0014f890
  Dst DstF(Hilo& h) {   // operando flotante (destino)
    const uint8_t b = Byte(h);
    const int modo = b >> 4, n = b & 15;
    if (modo == 0) return {1, uint32_t(n)};
    if (modo == 1) return {2, uint32_t(Imm(h, 1))};
    if (modo == 2) return {2, uint32_t(Imm(h, 2))};
    if (modo == 3) return {2, uint32_t(Imm(h, 4))};
    return {2, Dir(h, modo, n)};
  }
  // EU 0x14F310 FUN_0014f310
  void Esc(Hilo& h, Dst d, int32_t bits) {   // copia de 4 bytes al destino
    if (d.tipo == 0) h.r[d.v & 15] = bits;
    else if (d.tipo == 1) h.f[d.v & 15] = AF(bits);
    else Wr(d.v, bits);
  }
  int32_t LeeD(Hilo& h, Dst d) {
    if (d.tipo == 0) return h.r[d.v & 15];
    if (d.tipo == 1) return AB(h.f[d.v & 15]);
    return Rd(d.v);
  }
  void Push(Hilo& h, int32_t v) {
    h.r[11] -= 4;
    Wr(uint32_t(h.r[11]), v);
  }
  int32_t Pop(Hilo& h) {
    const int32_t v = Rd(uint32_t(h.r[11]));
    h.r[11] += 4;
    return v;
  }
  bool PilaVacia(const Hilo& h) const { return uint32_t(h.r[11]) >= uint32_t(h.r[15]) + kPila; }
  // EU 0x14DD70/0x14DE30/0x14DEF0/0x14DFB0/0x14E070/0x14E130/0x14E1F0 usan la constante 6.2831855f del ELF
  // (no la de doble precision): con el mismo valor el truncado a entero coincide en los casos frontera.
  static constexpr float kDosPi = 6.2831855f;
  // EU 0x14CEF0 / EU 0x14CF60: 0x10/0x11 no suman al entero: recorren los 4 bytes del destino con acarreo/préstamo.
  void SumaBytes(Hilo& h, const Dst& d, int delta) {
    uint32_t v = uint32_t(LeeD(h, d));
    for (int i = 0; i < 4; ++i) {
      const uint32_t pos = uint32_t(i) * 8u;
      const uint32_t b = ((v >> pos) + uint32_t(delta)) & 0xFFu;
      v = (v & ~(0xFFu << pos)) | (b << pos);
      if (delta > 0 ? b != 0 : b != 0xFFu) break;
    }
    Esc(h, d, int32_t(v));
  }

  uint32_t Op(Hilo& h, uint8_t op) {
    const uint32_t base = uint32_t(h.r[8]);
    switch (op) {
      case 0x00: return 1;   // opcode 0: sin efecto (la liberacion de ranura de FUN_0014CAD0 va con el fin del hilo)
      // EU 0x14CAE0 FUN_0014cae0
      case 0x01: { const int32_t i = LeeI(h); Esc(h, DstI(h), i); return 1; }
      // EU 0x14CB50 FUN_0014cb50
      case 0x02: Esc(h, DstI(h), 0); return 1;
      // EU 0x14CB90 FUN_0014cb90
      case 0x03: { const float f = LeeF(h); Esc(h, DstF(h), AB(f)); return 1; }
      // EU 0x14CC00 FUN_0014cc00
      case 0x04: Esc(h, DstF(h), AB(0.0f)); return 1;
      // EU 0x14CC40 FUN_0014cc40
      case 0x05: Esc(h, DstF(h), AB(1.0f)); return 1;
      // EU 0x14CC90 FUN_0014cc90
      case 0x06: { const int32_t i = LeeI(h); Esc(h, DstF(h), AB(float(i))); return 1; }
      // EU 0x14CD10 FUN_0014cd10 (float -> entero con fctiwz: truncado hacia cero, saturacion y NaN = 0x80000000)
      case 0x07: { const float f = LeeF(h); Esc(h, DstI(h), Fctiwz(f)); return 1; }
      // EU 0x14CD90 FUN_0014cd90
      case 0x08: Push(h, LeeI(h)); return 1;
      // EU 0x14CDE0 FUN_0014cde0
      case 0x09: Push(h, AB(LeeF(h))); return 1;
      // EU 0x14CE30 FUN_0014ce30
      case 0x0A: Esc(h, DstI(h), Pop(h)); return 1;
      // EU 0x14CE90 FUN_0014ce90
      case 0x0B: Esc(h, DstF(h), Pop(h)); return 1;
      // EU 0x14CEF0 FUN_0014cef0 (0x10: +1 byte a byte con acarreo)
      case 0x10: { const Dst d = DstI(h); SumaBytes(h, d, +1); return 1; }
      // EU 0x14CF60 FUN_0014cf60 (0x11: -1 byte a byte con prestamo mientras el byte quede en 0xFF)
      case 0x11: { const Dst d = DstI(h); SumaBytes(h, d, -1); return 1; }
      // EU 0x14CFE0 FUN_0014cfe0
      case 0x12: { const int32_t i = LeeI(h); const Dst d = DstI(h); Esc(h, d, int32_t(uint32_t(LeeD(h, d)) + uint32_t(i))); return 1; }
      // EU 0x14D080 FUN_0014d080
      case 0x13: { const int32_t i = LeeI(h); const Dst d = DstI(h); Esc(h, d, int32_t(uint32_t(LeeD(h, d)) - uint32_t(i))); return 1; }
      // EU 0x14D120 FUN_0014d120
      case 0x14: { const int32_t i = LeeI(h); const Dst d = DstI(h); Esc(h, d, int32_t(uint32_t(LeeD(h, d)) * uint32_t(i))); return 1; }
      // EU 0x14D1C0 FUN_0014d1c0
      case 0x15: { const int32_t i = LeeI(h); const Dst d = DstI(h); const int32_t a = LeeD(h, d); Esc(h, d, i != 0 && !(a == INT32_MIN && i == -1) ? a / i : 0); return 1; }
      // EU 0x14D280 FUN_0014d280
      case 0x16: { const int32_t i = LeeI(h); const Dst d = DstI(h); const int32_t a = LeeD(h, d); Esc(h, d, i != 0 && !(a == INT32_MIN && i == -1) ? a % i : 0); return 1; }
      // EU 0x14D340 FUN_0014d340
      case 0x17: { const Dst d = DstI(h); Esc(h, d, int32_t(0u - uint32_t(LeeD(h, d)))); return 1; }
      // EU 0x14D3B0 FUN_0014d3b0
      case 0x18: { const int32_t i = LeeI(h); const Dst d = DstI(h); Esc(h, d, int32_t(std::pow(float(LeeD(h, d)), float(i)))); return 1; }   // FUN_0011d9d0 -> FUN_0011b128 = powf(base, exponente) (devuelve 1.0 si el exponente es 0)
      // EU 0x14D470 FUN_0014d470
      case 0x20: { const Dst d = DstF(h); Esc(h, d, AB(AF(LeeD(h, d)) + 1.0f)); return 1; }
      // EU 0x14D4F0 FUN_0014d4f0
      case 0x21: { const Dst d = DstF(h); Esc(h, d, AB(AF(LeeD(h, d)) - 1.0f)); return 1; }
      // EU 0x14D570 FUN_0014d570
      case 0x22: { const float f = LeeF(h); const Dst d = DstF(h); Esc(h, d, AB(f + AF(LeeD(h, d)))); return 1; }
      // EU 0x14D620 FUN_0014d620
      case 0x23: { const float f = LeeF(h); const Dst d = DstF(h); Esc(h, d, AB(AF(LeeD(h, d)) - f)); return 1; }
      // EU 0x14D6D0 FUN_0014d6d0
      case 0x24: { const float f = LeeF(h); const Dst d = DstF(h); Esc(h, d, AB(f * AF(LeeD(h, d)))); return 1; }
      // EU 0x14D780 FUN_0014d780
      case 0x25: { const float f = LeeF(h); const Dst d = DstF(h); Esc(h, d, AB(f != 0 ? AF(LeeD(h, d)) / f : 0.0f)); return 1; }
      // EU 0x14D840 FUN_0014d840
      case 0x26: { const float f = LeeF(h); const Dst d = DstF(h); const int32_t b = int32_t(f); Esc(h, d, AB(b != 0 ? float(int32_t(AF(LeeD(h, d))) % b) : 0.0f)); return 1; }
      // EU 0x14D930 FUN_0014d930
      case 0x27: { const Dst d = DstF(h); Esc(h, d, AB(-AF(LeeD(h, d)))); return 1; }
      // EU 0x14D9B0 FUN_0014d9b0
      case 0x28: { const float f = LeeF(h); const Dst d = DstF(h); Esc(h, d, AB(std::pow(AF(LeeD(h, d)), f))); return 1; }   // powf (FUN_0011d9d0)
      // EU 0x14DA60 FUN_0014da60
      case 0x29: { const Dst d = DstF(h); Esc(h, d, AB(std::sqrt(AF(LeeD(h, d))))); return 1; }
      // EU 0x14DAE0 FUN_0014dae0
      case 0x30: { const int32_t i = LeeI(h); const Dst d = DstI(h); Esc(h, d, LeeD(h, d) & i); return 1; }
      // EU 0x14DB90 FUN_0014db90
      case 0x31: { const int32_t i = LeeI(h); const Dst d = DstI(h); Esc(h, d, LeeD(h, d) | i); return 1; }
      // EU 0x14DC40 FUN_0014dc40
      case 0x32: { const int32_t i = LeeI(h); const Dst d = DstI(h); Esc(h, d, LeeD(h, d) ^ i); return 1; }
      // EU 0x14DCF0 FUN_0014dcf0
      case 0x33: { const Dst d = DstI(h); Esc(h, d, ~LeeD(h, d)); return 1; }
      // 0x40-0x46: trigonometria en vueltas de 65536. Identificadas por su cuerpo: FUN_0011d7e0 seno, d540 coseno, d8c8 tangente, d988 arcoseno
      // (serie de FUN_0011a7e0), d970 arcocoseno (pi/2 - asin), d270 arcotangente, d9a0 atan2(y, x) (FUN_0011ab80: devuelve pi para y=0,x<0)
      // EU 0x14DD70 FUN_0014dd70
      case 0x40: { const int32_t i = LeeI(h); Esc(h, DstF(h), AB(std::sin(float(uint16_t(i)) * kDosPi / 65536.f))); return 1; }
      // EU 0x14DE30 FUN_0014de30
      case 0x41: { const int32_t i = LeeI(h); Esc(h, DstF(h), AB(std::cos(float(uint16_t(i)) * kDosPi / 65536.f))); return 1; }
      // EU 0x14DEF0 FUN_0014def0
      case 0x42: { const int32_t i = LeeI(h); Esc(h, DstF(h), AB(std::tan(float(uint16_t(i)) * kDosPi / 65536.f))); return 1; }
      // EU 0x14DFB0 FUN_0014dfb0
      case 0x43: { const float f = LeeF(h); Esc(h, DstI(h), int32_t(std::asin(f) * 65536.f / kDosPi) & 0xFFFF); return 1; }
      // EU 0x14E070 FUN_0014e070
      case 0x44: { const float f = LeeF(h); Esc(h, DstI(h), int32_t(std::acos(f) * 65536.f / kDosPi) & 0xFFFF); return 1; }
      // EU 0x14E130 FUN_0014e130
      case 0x45: { const float f = LeeF(h); Esc(h, DstI(h), int32_t(std::atan(f) * 65536.f / kDosPi) & 0xFFFF); return 1; }
      // EU 0x14E1F0 FUN_0014e1f0
      // La funcion auxiliar de atan2 (FUN_0011ab80) es una utilidad de la biblioteca, no una funcion del modo; va aparte.
      case 0x46: { const float a = LeeF(h); const float b = LeeF(h); h.r[0] = int32_t(std::atan2(a, b) * 65536.f / kDosPi) & 0xFFFF; return 1; }
      // EU 0x14E2A0 FUN_0014e2a0
      case 0x50: { const int32_t a = LeeI(h); const int32_t b = LeeI(h); h.r[0] = -int32_t(b < a); return 1; }
      // EU 0x14E310 FUN_0014e310
      case 0x51: h.r[0] = -int32_t(LeeI(h) != 0); return 1;
      // EU 0x14E360 FUN_0014e360
      case 0x52: { const float a = LeeF(h); const float b = LeeF(h); h.r[0] = -int32_t(b < a); return 1; }
      // EU 0x14E3E0 FUN_0014e3e0
      case 0x53: h.r[0] = -int32_t(LeeF(h) != 0.0f); return 1;
      // EU 0x14E440 FUN_0014e440
      case 0x60: { const int32_t i = LeeI(h); const Dst d = DstI(h); Esc(h, d, int32_t(uint32_t(LeeD(h, d)) << (i & 31))); return 1; }
      // EU 0x14E4F0 FUN_0014e4f0
      case 0x61: { const int32_t i = LeeI(h); const Dst d = DstI(h); Esc(h, d, int32_t(uint32_t(LeeD(h, d)) >> (i & 31))); return 1; }
      // EU 0x14E5A0 FUN_0014e5a0
      case 0x62: { const int32_t i = LeeI(h); const Dst d = DstI(h); Esc(h, d, LeeD(h, d) >> (i & 31)); return 1; }
      // EU 0x14E650 FUN_0014e650
      case 0x63: { const int32_t i = LeeI(h); const Dst d = DstI(h); const uint32_t a = uint32_t(LeeD(h, d)); const int s = (i > 0 ? i : -i) & 31; if (i != 0 && s) Esc(h, d, int32_t(i > 0 ? (a << s | a >> (32 - s)) : (a >> s | a << (32 - s)))); return 1; }
      // EU 0x14E7D0 FUN_0014e7d0
      case 0x64: { const int32_t i = LeeI(h); const Dst d = DstI(h); const uint32_t a = uint32_t(LeeD(h, d)); const int s = (i > 0 ? i : -i) & 31; if (i != 0 && s) Esc(h, d, int32_t(i > 0 ? (a >> s | a << (32 - s)) : (a << s | a >> (32 - s)))); return 1; }
      // EU 0x14E950 FUN_0014e950
      case 0x70: h.pc = base + uint32_t(LeeI(h)); return 1;
      // EU 0x14E9A0 FUN_0014e9a0
      case 0x71: { const int32_t c = LeeI(h); const int32_t a = LeeI(h); if (c != 0) h.pc = base + uint32_t(a); return 1; }
      // EU 0x14EA20 FUN_0014ea20
      case 0x72: { const int32_t c = LeeI(h); const int32_t a = LeeI(h); if (c == 0) h.pc = base + uint32_t(a); return 1; }
      // EU 0x14EAA0 FUN_0014eaa0
      case 0x73: { const int32_t a = LeeI(h); Push(h, int32_t(h.pc)); h.pc = base + uint32_t(a); return 1; }
      // EU 0x14EB10 FUN_0014eb10
      case 0x74: { const int32_t c = LeeI(h); const int32_t a = LeeI(h); if (c != 0) { Push(h, int32_t(h.pc)); h.pc = base + uint32_t(a); } return 1; }
      // EU 0x14EBA0 FUN_0014eba0
      case 0x75: { const int32_t c = LeeI(h); const int32_t a = LeeI(h); if (c == 0) { Push(h, int32_t(h.pc)); h.pc = base + uint32_t(a); } return 1; }
      // EU 0x14EC30 FUN_0014ec30
      case 0x76:   // ret: con la pila vacia devuelve 2 (el hilo vuelve a su etiqueta al cuadro siguiente)
        if (PilaVacia(h)) return 2;
        h.pc = uint32_t(Pop(h));
        return 1;
      // EU 0x14EC90 FUN_0014ec90
      case 0x77: { const int32_t a = LeeI(h); if (PilaVacia(h)) return 2; h.pc = uint32_t(a); h.r[11] += 4; return 1; }
      // EU 0x14ED30 FUN_0014ed30
      case 0x78: { const int32_t c = LeeI(h); if (c != 0) { if (PilaVacia(h)) return 2; h.pc = uint32_t(Pop(h)); } return 1; }
      // EU 0x14EDE0 FUN_0014ede0
      case 0x79: { const int32_t c = LeeI(h); const int32_t a = LeeI(h); if (c != 0) { if (PilaVacia(h)) return 2; h.pc = uint32_t(a); h.r[11] += 4; } return 1; }
      // EU 0x14EEA0 FUN_0014eea0
      case 0x7A: { const int32_t c = LeeI(h); if (c == 0) { if (PilaVacia(h)) return 2; h.pc = uint32_t(Pop(h)); } return 1; }
      // EU 0x14EF50 FUN_0014ef50
      case 0x7B: { const int32_t c = LeeI(h); const int32_t a = LeeI(h); if (c == 0) { if (PilaVacia(h)) return 2; h.pc = uint32_t(a); h.r[11] += 4; } return 1; }
      // EU 0x14F010 FUN_0014f010
      case 0x80: return uint32_t(LeeI(h)) * 0x100u + 7u;   // builtin: el bucle despacha grupo = I>>4, indice = I&15
      // EU 0x14F040 FUN_0014f040
      case 0x90: h.r[10] = int32_t(base + uint32_t(LeeI(h))); return 1;
      // EU 0x14F090 FUN_0014f090
      case 0x91: { const int32_t a = LeeI(h); Crear(base + uint32_t(a), Rd(uint32_t(h.r[11]) + 4)); return 1; }
      // EU 0x14F120 FUN_0014f120
      case 0x98: { const int32_t a = LeeI(h); const int32_t dato = LeeI(h); Crear(base + uint32_t(a), dato); return 1; }
      // EU 0x14F1D0 FUN_0014f1d0
      case 0x92: return 3;
      // EU 0x14F1E0 FUN_0014f1e0
      case 0x93: { const int32_t i = LeeI(h); return 3u | uint32_t(std::max(i - 1, 0)) << 8; }
      // EU 0x14F220 FUN_0014f220
      case 0x94: return 2;
      // EU 0x14F230 FUN_0014f230
      case 0x95: return 4;
      // EU 0x14F240 FUN_0014f240
      case 0x96: { const int32_t a = LeeI(h); h.r[0] = int32_t(base + uint32_t(a)); h.r[1] = Rd(uint32_t(h.r[11]) + 4); return 5; }
      // EU 0x14F300 FUN_0014f300
      case 0x97: return 6;
      // EU 0x14F290 FUN_0014f290
      case 0x99: { const int32_t a = LeeI(h); h.r[0] = int32_t(base + uint32_t(a)); h.r[1] = LeeI(h); return 5; }
      default:
        REXLOG_INFO("dbz3 spx: operacion {:#04x} desconocida en {:#x}", op, h.pc - 1);
        h.fin = true;
        return 4;
    }
  }

  // Builtins (op 0x80): FUN_xxxx de las tablas 0x379210..0x3795a0 (despacho en FUN_0014c740 case 7). Argumentos = pila: a0 es el
  // ultimo empujado. Solo se ejecutan los que dan datos de la ventana; el resto es del motor del juego (modelos, camara, sonido)
  // y devuelve 1.
  uint32_t Nativo(Hilo& h, int cod) {
    const uint32_t sp = uint32_t(h.r[11]);
    auto a = [&](int k) { return Rd(sp + 4u * uint32_t(k)); };
    static const bool traza = std::getenv("DBZ3_TEST_B2_TRAZA_SPX") != nullptr;   // PRUEBA BOCA-03: cada builtin y sus argumentos
    if (traza && cod != 0x5 && cod != 0x4)   // 0x4/0x5 son `return 1` en bucles de espera: llenaban el log
      REXLOG_INFO("dbz3 spx traza: cuadro {} pc {:#x} builtin {:#x} a0-a6 {} {} {} {} {} {} {} r0 {} r1 {} r2 {} r3 {}", sal.cuadros, h.pc - uint32_t(h.r[8]), cod,
                  a(0), a(1), a(2), a(3), a(4), a(5), a(6), h.r[0], h.r[1], h.r[2], h.r[3]);
    switch (cod) {
      // EU 0x2249A0 FUN_002249a0
      case 0x157:   // texto: FUN_0012D100(a2<<16 | a1): entrada a1 del AFS a2 (1 = el de idioma); r0 = a3; espera a que cargue
        if (a(2) == 1 && sal.texto < 0) sal.texto = a(1), sal.texto_slot = a(0), sal.cuadro_texto = sal.cuadros;
        h.r[0] = a(3);
        // El original devuelve 3 y espera a que la entrada del AFS este lista: FUN_00228E30 (sondeo) mira el estado
        // (+4, short) == 3, y entonces registra la imagen en la tabla de sprites 0x68ED90 (FUN_00228D10), la suelta y
        // devuelve 1. Aqui la lectura es inmediata, asi que se espera el mismo cuadro que tarda en quedar lista (1).
        // NO es una espera por X: 0x228E30 no lee el mando.
        // DS43: FUN_00228D10(bank, a0, imagen = a1, datos) -> la ranura a0 de 0x68ED90 queda con esa imagen (texto).
        {
          SpriteEst& s = Sprite(a(0));
          s.activo = true;
          s.imagen = a(1);
          s.cuadro0 = 0;
          s.cuadro1 = 0;
        }
        if (!instantanea_ && sal.cuadros > 120) Instantanea();   // guion sin voz: la ventana ya esta montada
        // DS43: se devuelve 1 (carga hecha) y NO 3. En este VM un 3 duerme un cuadro y continua DESPUES del builtin, y con
        // esa espera el guion perdia las lineas 2+ (medido: M001 daba 2 caras en vez de 6); el sondeo 0x228E30 del original
        // solo existe por la carga asincrona, que aqui es inmediata.
        return 1;
      // EU 0x2248A0 FUN_002248a0
      case 0x159:   // voz: FUN_0012BA00(canal a2, a1<<16 | a0); r0 = manejador (aqui 1)
        sal.voces.push_back({a(0), a(1), a(2)});
        if (a(1) == 2 && sal.frases.size() < 64) {
          auto& l = sal.frases.emplace_back();
          l.voz = a(0);
          l.t_voz = sal.cuadros;
          // M: cara, T: cara tras el indice de frase, P: actor que habla.
          l.quien = Rd(kVars + (contacto_t ? 8 : 4));
        }
        if (contacto_t && a(1) == 2 && a(0) > 0) {
          if (auto* l = LineaContactoT(); l && l->voz < 0) l->voz = a(0);
        }
        if (const int l = Rd(kVars); l >= 0 && l < 64) {
          if (size_t(l) >= sal.voz_linea.size()) sal.voz_linea.resize(size_t(l) + 1, -1);
          if (sal.voz_linea[size_t(l)] < 0) sal.voz_linea[size_t(l)] = a(0);   // la primera de cada linea
        }
        ultima_voz_ = a(0);
        voz_canal_ = true;
        Instantanea();   // DS43: la ventana ya esta montada (celdas + recursos + sprites)
        h.r[0] = 1;
        // FUN_002248A0 devuelve 3 (arranca el ADX y el hilo espera un cuadro); aqui 1 por el mismo motivo que 0x157: el
        // arranque es inmediato y la espera real es 0x84, que dura lo que el ADX.
        return 1;
      // EU 0x228F60 FUN_00228f60 (0x24) / EU 0x228CB0 FUN_00228cb0 (0x25) / EU 0x228AA0 FUN_00228aa0 (0x26)
      // Carga un recurso por RUTA (base+a1) y lo registra en la tabla de sprites 0x68ED90 (sondeos 0x228E30/0x228B00/
      // 0x228880). En los guiones son la hoja del texto (P_MSG/M001MSG.AMT) y la voz (P_ADX/M001_NN.adx): los mismos
      // ficheros que ya entran por 0x157 y 0x159; aqui se anota la ruta y se sigue (la lectura es inmediata).
      case 0x24:
      case 0x25:
      case 0x26:
        sal.rutas.push_back(Cadena(a(1)));
        h.r[0] = a(2);
        return 1;
      // EU 0x1E84E0 FUN_001e84e0 (R23 BOCA-03): se anota; el cuerpo y la boca los pinta la vineta del port.
      // Es el 0x141, no el 0x145: grupo 0x14 -> tabla 0x379570 (puntero en 0x379690), entrada 1 = 0x1E84E0 (la 5 es
      // FUN_001e7950). En el #SPX 752: push [r13+4], 0, [r13+28], 1; 01 321 r2; 80 r2; pop 16 (cuatro argumentos).
      case 0x132:   // 0x1E9050: actor a3. #SPX conserva forma, traje y registro B2.
        if (unsigned(a(3)) < 2 && unsigned(a(2)) < 53 && unsigned(a(1)) < 16 && unsigned(a(0)) < 9) {
          auto& actor = sal.reparto.actor[size_t(a(3))];
          actor.pj = a(2); actor.traje = a(1); actor.forma = a(0);
        }
        h.r[0] = 1;
        return 1;
      case 0x154:
        if (unsigned(a(2)) < 2 && !a(1)) sal.reparto.actor[size_t(a(2))].camara = a(0);
        h.r[0] = 1;
        return 1;
      case 0x171:   // centro relativo a (320,224) de la pantalla del panel
        if (unsigned(a(2)) < 2) {
          auto& actor = sal.reparto.actor[size_t(a(2))];
          actor.t_camara = sal.cuadros;
          actor.x = std::bit_cast<float>(a(1));
          actor.y = std::bit_cast<float>(a(0));
        }
        h.r[0] = 1;
        return 1;
      case 0x13C:   // 0x1E8700: variante de cara, mano derecha o izquierda
        if (unsigned(a(2)) < 2 && sal.reparto.partes.size() < 512)
          sal.reparto.partes.push_back({sal.cuadros, a(2), a(1), a(0)});
        h.r[0] = 1;
        return 1;
      case 0x146:   // 0x1E7900 -> 0x1E7760: de/desde el color del guion
      case 0x147: { // 0x1E76E0: fija ese color en el actor
        const int base = cod == 0x146 ? 1 : 0;
        const int lado = base ? a(7) : a(5);
        const float dur = base ? std::bit_cast<float>(a(0)) : 0.f;
        const float nivel = std::bit_cast<float>(a(base));
        const auto canal = [&](int k) { return std::clamp(a(k+base),0,255)/255.f; };
        if (unsigned(lado) < 2 && std::isfinite(nivel) && std::isfinite(dur) && sal.reparto.luces.size() < 512)
          sal.reparto.luces.push_back({sal.cuadros,lado,base ? a(6) : -1,dur,nivel,
                                       {canal(4),canal(3),canal(2)}});
        h.r[0] = 1;
        return 1;
      }
      case 0x151:   // EU 0x1E8DC0 FUN_001e8dc0 (tabla 0x3795A0 entrada 1): banco #AMM a0 del AFS a1 para el actor a3 (P140: 827 Goku, 846 Vegeta)
      case 0x152:   // EU 0x1E7AE0 FUN_001e7ae0 (tabla 0x3795A0 entrada 2): r0 = a3, r1 = a2, espera la carga (aqui inmediata)
        sal.cargas.push_back({a(0), a(1), a(2), a(3)});
        h.r[0] = a(3);
        h.r[1] = a(2);
        return 1;
      // B2-27: EU 0x1E7BC0 FUN_001e7bc0 (tabla 0x379570 entrada 4): animacion del CUERPO del actor a3 = clip a1 del banco a2+1
      // (+0xBB4, valor (a2+1)<<16|a1), modo a0 (2 = desde el ultimo cuadro). {bocas ya dichas, modo, clip, banco, actor}
      case 0x144:
        sal.cuerpos.push_back({int(sal.bocas.size()), a(0), a(1), a(2), a(3)});
        sal.t_cuerpo.push_back(sal.cuadros);
        if (std::getenv("DBZ3_TEST_B2_ORDENES"))
          REXLOG_INFO("dbz3 spx: cuerpo tras {} bocas modo {} clip {} banco {} actor {}", sal.bocas.size(), a(0), a(1), a(2), a(3));
        h.r[0] = 1;
        return 1;
      case 0x141:
        sal.bocas.push_back({Rd(kVars), a(0), a(1), a(2), a(3)});
        if (!sal.frases.empty()) sal.frases.back().t_boca = sal.cuadros;
        if (std::getenv("DBZ3_TEST_B2_ORDENES"))
          REXLOG_INFO("dbz3 spx: boca linea {} vueltas {} clip {} banco {} pieza {}", Rd(kVars), a(0), a(1), a(2), a(3));
        h.r[0] = 1;
        return 1;
      // EU 0x227480 FUN_00227480
      case 0x83: {   // voz por ruta: FUN_0012B8C0(canal a1, base+a0, 0) + FUN_0012BEA0(handle, 1) (arranca el ADX)
        voz_ruta_ = Cadena(a(0));
        voz_canal_ = true;
        h.r[0] = 1;
        return 1;
      }
      // EU 0x227310 FUN_00227310
      case 0x84: {   // espera al fin de la voz del handle a0: FUN_0012BED0(handle) hasta que != 0
        // En este VM un nativo que devuelve 3 duerme N cuadros y sigue (el original vuelve a llamar al sondeo cada
        // cuadro): esperar de una vez la duracion real del ADX es equivalente.
        const int dur = duracion_voz ? std::max(duracion_voz(ultima_voz_), 0) : 0;
        sal.voz_espera += dur;
        voz_restante_ = dur;
        h.r[0] = 1;
        return dur > 0 ? 3u | uint32_t(dur - 1) << 8 : 1u;
      }
      // EU 0x227230 FUN_00227230
      case 0x85:   // corta la voz (FUN_0012BB70): deja el canal libre
        voz_restante_ = 0;
        voz_canal_ = false;
        h.r[0] = 1;
        return 1;
      // EU 0x2245C0 FUN_002245c0
      case 0x8C:   // r0 = FUN_0012BC60(a0): estado del canal de voz (0 libre; 1-4 cargando/listo; 5 acabado)
        // El estado es distinto de 0 desde que arranca la voz (0x159/0x83) hasta que se corta (0x85); al acabar NO pasa a
        // distinto de 0 por si solo (FUN_0015F870 devuelve el estado CRI y el guion avanza con el).
        h.r[0] = voz_canal_ ? 1 : 0;
        return 1;
      // EU 0x225990 FUN_00225990
      case 0x105:   // (solo #SPX 329, Shenron) como 0x104: FUN_002258B0, plazo = reloj + a0
        if (id_guion != 329) { h.r[0] = 1; return 1; }
        h.r[0] = 1;
        return 3u | uint32_t(std::max(a(0) - 1, 0)) << 8;
      case 0x104:   // espera a0 unidades del reloj del guion (suma dt por cuadro: unidades de 1/60 s); sondeo 0x225930: (reloj - inicio + 0.5) < a0
        h.r[0] = 1;
        // El ultimo 0x104 que precede al cierre empieza al aceptar
        // la ultima frase. El resto de esperas viene del mismo guion.
        if (a(0) == 10 && !sal.frases.empty()) sal.cierre.tecla = sal.cuadros;
        if (sal.texto < 0 && sal.esperas.size() < 200) sal.esperas += fmt::format("{}:{} ", sal.cuadros, a(0));
        return 3u | uint32_t(std::max(a(0) - 1, 0)) << 8;
      // ---------------- DS43: celdas de sprite del guion (tabla 0x691CB0) ----------------
      // EU 0x2257B0 FUN_002257b0  (y 0x2257b0 por la tabla 0x10c): carga un recurso (a1 = ruta en el guion) en la celda
      // del bloque a2; el original lo deja en +0x04/+0x0c (el #AMA de los patrones). Devuelve a2 y espera el sondeo.
      case 0x10C:
      case 0x110: {
        BloqueCelda& b = Bloque(a(2));
        b.creado = true;
        b.ama = Cadena(a(1));
        h.r[0] = a(2);
        return 3;
      }
      // EU 0x225590 FUN_00225590 (y 0x10e): igual con el segundo recurso (a1 = ruta del .amt), celda +0x00/+0x08.
      case 0x10E:
      case 0x112: {
        BloqueCelda& b = Bloque(a(2));
        b.creado = true;
        b.amt = Cadena(a(1));
        h.r[0] = a(2);
        return 3;
      }
      // EU 0x224AC0 FUN_00224ac0: carga el #AMA por NUMERO de entrada (los guiones del interfaz usan esto, no la ruta):
      // a0 no se usa, a1 = entrada del AFS, a2 = 0 DATA_CMN / 1 idioma, a3 = bloque de la celda; r0 = a3. Sondeo 0x225930.
      case 0x155: {
        BloqueCelda& b = Bloque(a(3));
        b.creado = true;
        b.id_ama = a(1);
        b.afs_ama = a(2);
        h.r[0] = a(3);
        return 3;
      }
      // EU 0x224A30 FUN_00224a30: igual con el #AMT (a1 = entrada, a3 = bloque), sondeo 0x225410.
      case 0x156: {
        BloqueCelda& b = Bloque(a(3));
        b.creado = true;
        b.id_amt = a(1);
        b.afs_amt = a(2);
        h.r[0] = a(3);
        return 3;
      }
      // EU 0x2253B0 FUN_002253b0: celda del bloque a2: +0x10 = a0 (prioridad), +0x14 = a1 (capa 0x7000/0x8000).
      case 0x114: {
        BloqueCelda& b = Bloque(a(2));
        b.prioridad = float(a(0));
        b.capa = float(a(1));
        return 1;
      }
      // EU 0x2252C0 FUN_002252c0: crea la celda del bloque a2: limpia las 16 entradas (+0x30..+0x330) y guarda las
      // banderas a0 en +0x20; arranca la tarea FUN_00225130 (aqui la celda se pinta cada cuadro desde DibEscena).
      case 0x115: {
        BloqueCelda& b = Bloque(a(2));
        b.creado = true;
        b.flags = a(0);
        // FUN_002252C0: prioridad de la tarea = base del guion + a1.
        b.prioridad_tarea = uint32_t(a(1));
        b.orden_tarea = ++orden_tareas_;
        for (auto& e : b.ent) e = CeldaEst{};
        return 1;
      }
      // EU 0x2250A0 FUN_002250a0: libera la celda del bloque a0 (FUN_001485f0 de su tarea).
      case 0x116: {
        BloqueCelda& b = Bloque(a(0));
        b.creado = false;
        for (auto& e : b.ent) e = CeldaEst{};
        return 1;
      }
      // EU 0x225000 FUN_00225000: libera las 8 celdas del banco.
      case 0x117:
        for (auto& b : bloques_) {
          b.creado = false;
          for (auto& e : b.ent) e = CeldaEst{};
        }
        return 1;
      // EU 0x224F80 FUN_00224f80: activa la entrada a0+1 del bloque a2 con el patron a1 (registro del #AMA) y cuadro 0.
      case 0x118: {
        if (sal.t_inicio < 0) sal.t_inicio = sal.cuadros;
        sal.cambios.push_back({sal.cuadros, a(2), a(0)+1, a(1)});
        CeldaEst& e = Entrada(a(2), a(0) + 1);
        e = CeldaEst{};
        e.activa = true;
        e.patron = a(1);
        e.cuadro = 0;
        return 1;
      }
      // EU 0x224F10 FUN_00224f10: desactiva la entrada a0+1 del bloque a1.
      case 0x119:
        sal.cambios.push_back({sal.cuadros, a(1), a(0)+1, -1});
        Entrada(a(1), a(0) + 1).activa = false;
        return 1;
      // EU 0x224E90 FUN_00224e90: desplazamiento (x = a1, y = a0) de la entrada a2+1 del bloque a3.
      case 0x11A: {
        CeldaEst& e = Entrada(a(3), a(2) + 1);
        e.x = float(a(1));
        e.y = float(a(0));
        return 1;
      }
      // EU 0x224E20 FUN_00224e20: banderas a0 de la entrada a1+1 del bloque a2 (+0x34).
      case 0x11B:
        Entrada(a(2), a(1) + 1).flags = a(0);
        return 1;
      // EU 0x224DA0 FUN_00224da0: +0x34 |= 4 y +0x38 = a0 (fila/variante del registro, no un ancho: FUN_001a7f40
      // lo usa como param+0x18). PAL: 0x691CB0 + instancia*0x1980 + a2*0x330 + a1*0x30 + 0x38.
      case 0x11C: {
        if (a(2) == 4 && a(1) == 0 && Bloque(4).id_amt == 1196) {
          if (contacto_t) sal.usa_chara_t = true;
          sal.cambios.push_back({sal.cuadros, -1, 0, a(0)});
        }
        CeldaEst& e = Entrada(a(2), a(1) + 1);
        e.flags |= 4;
        e.ancho = float(a(0));
        return 1;
      }
      // 0x224CE0: si nunca vuelve a cero, los hilos de caja y texto no terminan.
      case 0x11D: {
        const CeldaEst& e = Entrada(a(1), a(0) + 1);
        h.r[0] = e.activa ? EstadoAma(Bloque(a(1)).id_ama, e.patron, e.cuadro) : 0;
        return 1;
      }
      // EU 0x224470 FUN_00224470: libera la celda del bloque a0 (los dos recursos y la tarea).
      case 0x11E: {
        if (sal.cierre.cambio >= 0 && sal.cierre.fin < 0) sal.cierre.fin = sal.cuadros;
        BloqueCelda& b = Bloque(a(0));
        b.creado = false;
        b.ama.clear();
        b.amt.clear();
        for (auto& e : b.ent) e = CeldaEst{};
        return 1;
      }
      // ---------------- DS43: tabla de sprites del texto y las caras (0x68ED90) ----------------
      // EU 0x22C950 FUN_0022c950: activa/desactiva el bucle por cuadro de la instancia (callback 0x22C5F0) con el byte
      // a1; el original lo deja en la tarea (+0x14). Aqui solo se anota: la interpolacion es 0x47.
      case 0x40:   // EU 0x22C5F0 FUN_0022c5f0
        bucle_ = a(0) != 0;
        bucle_byte_ = a(1);
        return 1;
      // EU 0x22C450 FUN_0022c450: prepara la ranura a3 desde la tabla de imagenes del recurso: +0x08 = a2, +0x0c = a1,
      // +0x30/+0x34 = 0, ancho/alto de la imagen (+0x50/+0x54), anclas (+0x40/+0x44) y escalas 1. [H]: la tabla de
      // imagenes (+0x14 del recurso) es la del #AMT; aqui se guardan los argumentos sin resolver la imagen.
      case 0x41: {
        if ((a(3) == 0 || a(3) == 1) && !sal.frases.empty()) {
          auto& l = sal.frases.back();
          l.imagen = a(2);
          l.t_texto = sal.cuadros;
        }
        SpriteEst& s = Sprite(a(3));
        s.activo = true;
        s.cuadro0 = 0;
        s.cuadro1 = 0;
        return 1;
      }
      // EU 0x22C3B0 FUN_0022c3b0: posicion (x = a0, y = a1), fotogramas (a2, a3) e imagen de la ranura a6.
      case 0x42: {
        SpriteEst& s = Sprite(a(6));
        s.activo = true;
        s.x = float(a(0));
        s.y = float(a(1));
        s.cuadro0 = a(3);
        s.cuadro1 = a(2);
        return 1;
      }
      // EU 0x22C340 FUN_0022c340: recorte de origen (x0,y0,x1,y1) = a0..a3 de la ranura a4 (+0x90..+0x9c).
      case 0x43: {
        SpriteEst& s = Sprite(a(4));
        if (!s.activo) s.activo = true;
        for (int k = 0; k < 4; ++k) s.recorte[k] = float(a(k));
        return 1;
      }
      // EU 0x22C240 FUN_0022c240: tamano (ancho = a0, alto = a1) de la ranura a2 (+0x50/+0x54).
      case 0x44: {
        SpriteEst& s = Sprite(a(2));
        s.ancho = float(a(0));
        s.alto = float(a(1));
        return 1;
      }
      // EU 0x22C130 FUN_0022c130: anclas/recorte (a0 -> +0x68/+0x78, a1 -> +0x84, a2 -> +0x80) de la ranura a3.
      case 0x45: {
        SpriteEst& s = Sprite(a(3));
        s.activo = true;
        s.recorte[0] = float(a(0));
        if ((a(3) == 0 || a(3) == 1) && !sal.frases.empty()) {
          sal.frases.back().x = std::bit_cast<float>(a(2));
          sal.frases.back().y = std::bit_cast<float>(a(1));
        }
        if (sal.txt_ax < 0) sal.txt_ax = std::bit_cast<float>(a(2)), sal.txt_ay = std::bit_cast<float>(a(1));   // +0x80 / +0x84
        return 1;
      }
      // EU 0x22BF80 FUN_0022bf80: banderas de dibujo a0 de la ranura a1 (+0x14) y recalculo de los recortes:
      // bit 0/1 = centrado en x/y, 2/3 = espejo x/y, 4 = modo de color 0x48/0x44, 5 = mezcla 5.
      case 0x46: {
        SpriteEst& s = Sprite(a(1));
        s.activo = true;
        s.flags = a(0);
        if (sal.txt_flags < 0) sal.txt_flags = a(0);
        return 1;
      }
      // EU 0x22BDE0 FUN_0022bde0: interpolacion color/posicion de la ranura a0 gobernada por el sondeo 0x22BC00
      // (mientras el bucle de 0x40 este activo). Solo se anota la llamada; DibEscena pinta la ranura con su estado.
      case 0x47:
        interpolando_ = true;
        // M retira la frase y dispara los siete patrones de salida.
        // P/T funden el sprite negro 41 antes de soltar las tareas.
        if (sal.cierre.tecla >= 0 && (a(5) == 41 || (!a(0) && unsigned(a(5)) < 2))) {
          sal.cierre.cambio = sal.cuadros;
          sal.cierre.fundido = a(4);
          sal.cierre.negro = a(5) == 41;
        }
        // EU 0x22BDE0 (desensamblada 29/11): +0x1C = a4 cuadros, +0xA0..+0xAC = a3, a2, a1, a0 (RGBA destino), ranura a5.
        if (sal.txt_fundido == 0 && std::bit_cast<float>(a(0)) > 0.0f) {
          sal.txt_rgba[0] = std::bit_cast<float>(a(3));
          sal.txt_rgba[1] = std::bit_cast<float>(a(2));
          sal.txt_rgba[2] = std::bit_cast<float>(a(1));
          sal.txt_rgba[3] = std::bit_cast<float>(a(0));
          sal.txt_fundido = std::max(1, a(4));
        }
        return 1;
      // 0x22E670 FUN_0022e670 (Ghidra no la decompila; desensamblada con capstone el 11/11, B2-P07b): `jr ra; li v0, 1`.
      case 0x04:   // sin efecto: solo `return 1` (r0 no se toca)
        return 1;
      // 0x22E660 FUN_0022e660: idem (`jr ra; li v0, 1`), desensamblada.
      case 0x05:   // sin efecto: solo `return 1`
        return 1;
      // EU 0x227150 FUN_00227150
      case 0x90: {   // r0 = botones pulsados: modo a1 = 0 mando 1 (0x3B43AC), 1 mando 2 (0x3B4464), 0x100 el del jugador activo (+0x3B43AE), otro = los dos
        const int modo = a(1);
        // El port tiene una sola entrada fisica (`pad`): el mando 2 no existe y devuelve 0; el resto es la misma lectura.
        h.r[0] = modo == 1 ? 0 : int32_t(pad);
        return 1;
      }
      // EU 0x224440 FUN_00224440
      case 0x1A2:   // r0 = (a0 & 0x4000) != 0: ¿esta la X pulsada en la lectura de mando a0? (a0 viene del builtin 0x90)
        h.r[0] = (a(0) & 0x4000) != 0;
        return 1;
      // EU 0x27FC50 FUN_0027fc50
      case 0x173:   // r0 = 0x18 | (region PAL ? 2 : 0): bit 0x10 = el guion carga su texto; B2 EU es PAL
        h.r[0] = 0x18 | 2;
        return 1;
      default:
        if (std::find(sal.nativos_ignorados.begin(), sal.nativos_ignorados.end(), cod) == sal.nativos_ignorados.end())
          sal.nativos_ignorados.push_back(cod);
        h.r[0] = 1;
        return 1;
    }
  }

  // ---- DS43: tabla de celdas de sprite del guion (0x691CB0) y tabla de sprites del texto (0x68ED90) ----
  // 0x691CB0: 8 bloques de 0x330 B por banco (0x1980); cada bloque = cabecera + 16 entradas de 0x30 B. La entrada i se
  // direcciona con arg+1 (las funciones 0x118/0x119/0x11a/0x11b/0x11c/0x11d suman 0x30 sobre arg*0x30). Campos leidos en
  // FUN_00225130 (la tarea que la pinta) y escritos por 0x118-0x11c.
  struct CeldaEst {
    bool activa = false;
    int flags = 0;          // +0x04 (0x11b; 0x11c pone el bit 4 = escribe +0x08)
    int patron = 0;         // +0x20: indice del registro del #AMA que dibuja FUN_001a8d10
    float ancho = 0;        // +0x08: fila/variante del registro (FUN_001a7f40 lo usa en param+0x18); 0x11c lo pone
    float x = 0, y = 0;     // +0x10/+0x14: desplazamiento sobre la posicion del patron
    float cuadro = 0;       // +0x24: fotograma de la animacion del #AMA (avanza FUN_001a7ce0)
  };
  struct BloqueCelda {
    bool creado = false;
    float prioridad = 0;    // +0x10 (0x114 a0)
    float capa = 0;         // +0x14 (0x114 a1): 0x7000/0x8000 en los guiones = orden de dibujo
    uint32_t prioridad_tarea = 0, orden_tarea = 0;
    int flags = 0;          // +0x20 (0x115 a0): bit 0 = modo 2D, bit 1 = FUN_00132f70(2,..)
    std::string ama, amt;   // rutas que carga 0x110/0x112 (0x2257b0 / 0x225590)
    int id_ama = -1, id_amt = -1;   // numeros de entrada que cargan 0x155/0x156 (0x224ac0 / 0x224a30)
    int afs_ama = 0, afs_amt = 0;   // 0 = DATA_CMN, 1 = AFS del idioma
    std::array<CeldaEst, 16> ent{};
  };
  std::array<BloqueCelda, 8> bloques_{};
  uint32_t orden_tareas_ = 0;
  struct SpriteEst {        // 0x68ED90: 48 ranuras de 0xD0 B por banco (0x2700). Solo lo que el guion toca.
    bool activo = false;
    int imagen = -1;        // entrada del AFS de idioma que registro 0x157 (0x228D10)
    int cuadro0 = 0, cuadro1 = 0;
    int flags = 0;
    float x = 0, y = 0, ancho = 0, alto = 0;
    float recorte[4] = {0, 0, 0, 0};
  };
  std::array<SpriteEst, 48> sprites_{};
  int ultima_voz_ = -1;     // entrada de ADX_US de la ultima 0x159 (para la espera 0x84)
  bool instantanea_ = false;
  bool bucle_ = false, interpolando_ = false;
  int bucle_byte_ = 0;
  int voz_restante_ = 0;    // cuadros que quedan de la voz que espera 0x84
  bool voz_canal_ = false;  // canal de voz ocupado desde 0x159/0x83 hasta 0x85 (estado que consulta 0x8C)
  std::string voz_ruta_;    // ruta del .adx que pidio 0x83 (solo para el log)

  SpriteEst& Sprite(int i) {
    if (i < 0) i = 0;
    return sprites_[size_t(i % int(sprites_.size()))];
  }

  BloqueCelda& Bloque(int i) {
    if (i < 0 || i >= int(bloques_.size())) i = 0;
    return bloques_[size_t(i)];
  }
  CeldaEst& Entrada(int bloque, int entrada) {
    BloqueCelda& b = Bloque(bloque);
    if (entrada < 0 || entrada >= int(b.ent.size())) entrada = 0;
    return b.ent[size_t(entrada)];
  }
  // Cadena del guion (ruta de un recurso): FUN_0012D000 recibe `base + a1`. Las rutas de los 187 guiones son
  // "/CDROM/CMN/SYSTEM/SCR/PP/*.ama|.amt" y "/CDROM/US/SYSTEM/SCR/P_ADX/*.adx".
  std::string Cadena(int32_t off) const {
    const uint32_t o = base_ + uint32_t(off);
    std::string r;
    for (uint32_t i = o; i < d_.size() && d_[i] && r.size() < 96; ++i) r.push_back(char(d_[i]));
    return r;
  }
  // DS43: copia lo que el guion ha montado (celdas + recursos + sprites del texto) en `sal`. Se toma al aparecer la
  // primera voz (0x159), que es cuando la ventana ya esta montada y antes de que el guion empiece a desmontarla.
  void Instantanea() {
    if (instantanea_) return;
    instantanea_ = true;
    sal.celdas.clear();
    for (int b = 0; b < int(bloques_.size()); ++b) {
      sal.ama[size_t(b)] = bloques_[size_t(b)].ama;
      sal.amt[size_t(b)] = bloques_[size_t(b)].amt;
      sal.id_ama[size_t(b)] = bloques_[size_t(b)].id_ama;
      sal.id_amt[size_t(b)] = bloques_[size_t(b)].id_amt;
      if (!bloques_[size_t(b)].creado) continue;
      for (int i = 1; i < int(bloques_[size_t(b)].ent.size()); ++i) {
        const CeldaEst& e = bloques_[size_t(b)].ent[size_t(i)];
        if (!e.activa) continue;
        sal.celdas.push_back(MptCelda{b, i, e.patron, e.flags, e.ancho, e.x, e.y, bloques_[size_t(b)].capa,
                                       bloques_[size_t(b)].prioridad_tarea, bloques_[size_t(b)].orden_tarea});
      }
    }
    sal.sprites.clear();
    for (int i = 0; i < int(sprites_.size()); ++i) {
      const SpriteEst& s = sprites_[size_t(i)];
      if (!s.activo) continue;
      Salida::SpriteEsp x;
      x.slot = i;
      x.imagen = s.imagen;
      x.cuadro0 = s.cuadro0;
      x.cuadro1 = s.cuadro1;
      x.flags = s.flags;
      x.x = s.x;
      x.y = s.y;
      x.ancho = s.ancho;
      x.alto = s.alto;
      for (int k = 0; k < 4; ++k) x.recorte[k] = s.recorte[k];
      x.activo = true;
      sal.sprites.push_back(x);
    }
  }

  const std::vector<uint8_t>& d_;
  std::unordered_map<uint32_t, int32_t> mem_;
  std::deque<Hilo> hilos_;
  uint32_t base_ = kBase;
  int estado_ = 0, tabla_ext_ = 0, g48_ = 0, g4c_ = 0, g50_ = 0, g54_ = 0;
};}   // namespace spx

// Ejecuta el #SPX de una ventana de mensaje (CMN 450/612/943 + a0) como lo hace FUN_002929A0 (estado 1): instancia, guion, tabla
// de extensiones 0x379640, ganchos y arranque de la entrada 0. Devuelve el texto, las caras por linea y las voces.
// DS43: duracion en cuadros de una entrada de ADX_US.AFS (el canal de voz de las M/P/T). Sale del ADX de verdad:
// cabecera CRI, +8 frecuencia (BE u32) y +0xc numero de muestras; cuadros = muestras * 60 / frecuencia.
// La llaman el hilo del #SPX y el de dibujo: la cache va con cerrojo y por copia del juego.
int FramesVozAdx(int entrada, const std::filesystem::path& iso) {
  static std::mutex mu;
  static std::map<std::pair<std::filesystem::path, int>, int> cache;
  if (entrada < 0) return 0;
  std::lock_guard<std::mutex> lk(mu);
  if (const auto it = cache.find({iso, entrada}); it != cache.end()) return it->second;
  int cuadros = 0;
  AfsPs2 adx;
  if (!iso.empty() && adx.Abrir(iso, "ADX_US.AFS")) {
    const std::vector<uint8_t> d = adx.Entrada(size_t(entrada), 32);   // solo la cabecera: no hace falta el PCM
    if (d.size() >= 32 && d[0] == 0x80) {
      auto be32 = [&](size_t o) {
        return uint32_t(d[o]) << 24 | uint32_t(d[o + 1]) << 16 | uint32_t(d[o + 2]) << 8 | d[o + 3];
      };
      const int hz = int(be32(8));
      const uint32_t muestras = be32(12);
      if (hz > 0 && muestras > 0) cuadros = int((int64_t(muestras) * 60 + hz / 2) / hz);   // redondeo a medio cuadro
    }
  }
  cache[{iso, entrada}] = cuadros;
  REXLOG_INFO("dbz3 spx: voz ADX_US {} = {} cuadros ({:.2f} s)", entrada, cuadros, cuadros / 60.0);
  return cuadros;
}

void PatronSpx(const std::vector<uint8_t>& d, int orden, std::pair<int, std::vector<int>>& r);   // definida abajo
std::map<int, std::vector<int>> g_voz_spx;   // CMN del #SPX -> voz por linea

// R20 dsFLUIDEZ_3 (RENDIMIENTO §4-5): la VM del #SPX no corre en el cuadro de dibujo (congelaba el tablero 1-3 s).
// TABLERO26: va entera en un hilo aparte. Repartirla en trozos de 3 ms no bastaba: el builtin 0x84 lee del disco la
// duracion de cada voz y esa lectura paraba el dibujo 50-1300 ms. El hilo del guion espera SIN consumir la orden 4/5/6
// hasta que el #SPX esta corrido; lo que se memoiza (texto, caras, voces, celdas, sprites) es lo mismo.
bool FormaRegistroB2(int id_b2, int forma, int& cuerpo, int& personaje);
uint32_t UPanel(const std::vector<uint8_t>& b, size_t i);
// Solo lectura en el hilo del guion. El banco se entrega al dibujo
// despues de que el futuro este listo. Nunca tocar FigDe ni la GPU aqui.
int EntradaDeRutaMpt(const std::string& ruta);
void LeerBancosPanel(AfsPs2& cmn, spx::Salida& sal) {
  const auto& elf = dbz3::pasarela::nave::ElfB2();
  auto leer = [&](int id) {
    if (id <= 0 || size_t(id) >= cmn.Cuantas() || sal.bancos_panel.count(id)) return;
    auto d = cmn.Entrada(size_t(id));
    if (!d.empty()) sal.bancos_panel.emplace(id, std::move(d));
  };
  for (int lado = 0; lado < 2; ++lado) {
    const auto& a = sal.reparto.actor[size_t(lado)];
    int banco = -1;
    for (const auto& c : sal.cargas) if (!c[1] && c[3] == lado) banco = c[0];
    if (a.pj < 0 || banco <= 0 || a.camara != banco - 1) continue;
    leer(a.camara);
    leer(banco);
    // Mismo descriptor que FigDe. Las absorciones se enlazan a Super Bu.
    const bool bu = a.pj >= 47 && a.pj <= 52;
    const int pj = bu ? 30 : a.pj, traje = bu ? 0 : a.traje;
    int cuerpo = 0, personaje = pj;
    if (!bu) FormaRegistroB2(pj, a.forma, cuerpo, personaje);
    const size_t r = 0x2895C0 + size_t(pj) * 0x2C8;
    if (pj > 40 || r + 0x2C8 > elf.size() || traje < 0 || traje >= elf[r + 0x2E]) continue;
    const int nc = int(elf[r + 0x30]) | (int(elf[r + 0x31]) << 8);
    if (cuerpo < 0 || cuerpo >= nc) continue;
    const size_t o = r + 0x74 + 4 * size_t(traje * nc + cuerpo);
    if (o + 4 <= r + 0x114) leer(int(UPanel(elf, o)));
  }
  for (size_t i = 0; i < sal.ama.size(); ++i) {
    if (sal.id_ama[i] >= 0 || !sal.ama[i].empty())
      leer(sal.id_ama[i] >= 0 ? sal.id_ama[i] : EntradaDeRutaMpt(sal.ama[i]));
    if (sal.id_amt[i] >= 0 || !sal.amt[i].empty())
      leer(sal.id_amt[i] >= 0 ? sal.id_amt[i] : EntradaDeRutaMpt(sal.amt[i]));
  }
}
struct SpxTrabajo {
  std::vector<uint8_t> d;          // el #SPX (la Maquina guarda una referencia: el nodo del mapa no se mueve)
  std::unique_ptr<spx::Maquina> m;
  int orden = 4;
  int marco = 0;                   // cuadros simulados (la "X" de extraccion sigue el patron c%8==4)
  int llamadas = 0;                // cuadros de dibujo que ha esperado (para medir)
  double ms_total = 0;             // lo que tarda la VM en su hilo
  double ms_max = 0;               // lo mas que ha parado al hilo de dibujo
  RepartoSpx reparto;
  bool reservada = false;
  int t_inicio = 0;
  std::atomic<bool> reparto_listo{false};
  std::future<void> hilo;          // el ultimo: al destruirse espera al hilo antes de soltar d y m
};
std::map<int, SpxTrabajo> g_spx_trabajos;   // #SPX en curso
std::map<int, spx::Salida> g_spx_memo;      // #SPX ya corridos (lo que deja la VM)
void VolcarInventarioB2(const Datos& d, const std::filesystem::path& iso, const std::string& loc) {
  AfsPs2 cmn, locafs;
  cmn.Abrir(iso, "DATA_CMN.AFS");
  locafs.Abrir(iso, loc);
  REXLOG_INFO("dbz3 b2 inv: ISO {} AFS DATA_CMN.AFS + {}", iso.filename().string(), loc);
  TrazaEntrada(cmn, 387 + size_t(d.fase), "#YDW tablero");
  TrazaEntrada(cmn, 346 + 5 * size_t(d.fase), "#AMT mapa");
  TrazaEntrada(cmn, 342 + 5 * size_t(d.fase), "#AMT fichas");
  TrazaEntrada(cmn, 345 + 5 * size_t(d.fase), "#AMT adornos");
  TrazaEntrada(cmn, 344 + 5 * size_t(d.fase), "#AMA adornos");
  TrazaEntrada(cmn, 343 + 5 * size_t(d.fase), "#AMA mensajes fase");
  TrazaEntrada(cmn, 397, "#AMA barras/insignia"); TrazaEntrada(cmn, 398, "#AMT interfaz");
  TrazaEntrada(cmn, 402, "#AMA HUD"); TrazaEntrada(locafs, 188, "#AMT HUD texturas");
  TrazaEntrada(locafs, 146 + size_t(d.fase), "#AMT sprites fase"); TrazaEntrada(locafs, 155, "#AMT Goku 64x88");
  TrazaEntrada(locafs, 1145, "#AMT ayuda/X:Next"); TrazaEntrada(locafs, 142, "banco sonidos");
  TrazaEntrada(cmn, 791, "#AMT comic"); TrazaEntrada(cmn, 790, "#AMA comic");
  TrazaEntrada(cmn, 851, "#SKA capsulas"); TrazaEntrada(cmn, 404, "#AMT game over");
  REXLOG_INFO("dbz3 b2 inv: resueltos mapa {} fichas {} iconos {} hud {} life_ama {} loc {} spx_cache {}",
              d.mapa.size(), d.fichas.size(), d.iconos.size(), d.hud.size(), d.life_ama.size(),
              d.loc.size(), g_spx_memo.size());
}

// Lanza el #SPX `id` (orden 4/5/6) en su hilo y mira si ha acabado, sin esperar. true = ya esta en g_spx_memo (o no hay nada que correr).
bool PendientePanel(const RepartoSpx& reparto, int inicio);
bool SpxAvanzar(int id, int orden, bool prevision) {
  // La ventana pertenece al primer guion que pidio la vineta. Una
  // lectura rapida de otra frase no puede adelantarla en frio.
  for (const auto& [clave, otro] : g_spx_trabajos) {
    if (clave == id || !otro.reservada) continue;
    for (const auto& h : g_hilos) {
      if (static_cast<size_t>(h.guion) >= g_d.guiones.size()) continue;
      const auto& g = g_d.guiones[h.guion];
      if (h.i < g.size() && g[h.i][1] == 5 && 612 + g[h.i][2] == clave) return false;
    }
  }
  if (g_spx_memo.count(id)) return true;
  const auto t0 = std::chrono::steady_clock::now();
  const auto Ms = [](std::chrono::steady_clock::time_point t) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
  };
  auto it = g_spx_trabajos.find(id);
  if (it == g_spx_trabajos.end()) {
    it = g_spx_trabajos.try_emplace(id).first;
    SpxTrabajo& j = it->second;
    j.orden = orden;
    const bool contacto_t = orden == 6 && REXCVAR_GET(dbz3_b2_vineta_selector_t_pal);
    j.hilo = std::async(std::launch::async, [&j, id, contacto_t, Ms, iso = IsoB2(), idioma = g_loc_afs] {
      const auto t1 = std::chrono::steady_clock::now();
      AfsPs2 cmn;
      if (cmn.Abrir(iso, "DATA_CMN.AFS")) j.d = cmn.Entrada(size_t(id));
      if (j.d.size() <= 0x24 || std::memcmp(j.d.data(), "#SPX", 4) != 0) return;   // no es un guion: nada que correr
      auto m = std::make_unique<spx::Maquina>(j.d);
      if (!m->Reservar()) return;
      const bool es_m = j.orden == 4;
      m->contacto_t = contacto_t;
      m->id_guion = id;
      m->duracion_voz = [iso](int e) { return FramesVozAdx(e, iso); };   // DS43: 0x84 espera lo que dura el ADX (no un numero fijo)
      m->lee_ama = [&cmn](int banco) { return cmn.Entrada(size_t(banco)); };
      m->PonerGuion();
      m->PonerTablaExt(0x379640);
      m->PonerGancho48(es_m ? 0x281060 : 0x280f90);
      m->PonerGancho4C(es_m ? 0x292920 : 0x292960);
      m->PonerGancho50(0x280d70);
      m->PonerGancho54(0x280d20);
      m->Lanzar(0);
      // SOLO EXTRACCION (modo automatico/prueba, no es juego): el "jugador" pulsa X (0x4000) un cuadro de cada 8 para que
      // el guion recorra todas sus lineas y den sus datos (texto, caras, voces, celdas). En el juego la X la lee el port
      // (kA = X de PS2) en DibEscena y avanza la linea al pulsarla (el builtin 0x90 leeria `Maquina::pad`). 0x228E30 NO
      // espera la X: es el sondeo de carga de la imagen de texto (estado +4 == 3) y su registro en 0x68ED90; el builtin
      // 0x157 devuelve 3 (un cuadro de espera) y 0x159 igual al arrancar la voz, como el original.
      while (m->Vivo() && j.marco < 60000) {   // holgado: 0x84 espera la duracion real del ADX de cada linea
        m->pad = j.marco % 8 == 4 && m->PuedeAvanzar() ? 0x4000 : 0;
        m->Cuadro();
        ++j.marco;
      }
      m->lee_ama = {};
      m->ama_vm.clear();
      if (j.orden == 5 && m->sal.texto > 0) {
        auto& sal = m->sal;
        // Publicar solo los dos actores elegidos. El hilo de dibujo
        // inicia los modelos mientras este hilo lee los bancos y la caja.
        j.reparto = sal.reparto;
        j.t_inicio = sal.t_inicio;
        j.reparto_listo.store(true);
        LeerBancosPanel(cmn, sal);
        AfsPs2 loc;
        if (loc.Abrir(iso, idioma)) {
          sal.idioma_panel = idioma;
          sal.localizados[sal.texto] = loc.Entrada(size_t(sal.texto));
          for (const auto& c : sal.cargas)
            if (c[1] == 1 && c[2] == 0 && unsigned(c[0]) < loc.Cuantas())
              sal.localizados[c[0]] = loc.Entrada(size_t(c[0]));
        }
      }
      j.m = std::move(m);
      j.ms_total = Ms(t1);
    });
  }
  SpxTrabajo& j = it->second;
  if (!prevision && orden == 5) j.reservada = true;
  ++j.llamadas;
  const bool listo = j.hilo.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
  // No consumir la orden ni abrir el marco hasta tener modelos y bancos.
  // CorrerHilos vuelve en el cuadro siguiente, con el tablero aun animado.
  const bool pendiente = j.reparto_listo.load() && PendientePanel(j.reparto, j.t_inicio);
  j.ms_max = std::max(j.ms_max, Ms(t0));
  if (!listo || pendiente) return false;
  if (!j.m) {   // no era un guion
    g_spx_memo.emplace(id, spx::Salida{});
    g_spx_trabajos.erase(it);
    return true;
  }
  // Terminado: se memoiza y se dejan los MISMOS registros que ponia AbrirMensajeSpx al acabar la VM de una vez.
  const int marco = j.marco, llamadas = j.llamadas;
  const double ms_total = j.ms_total, ms_max = j.ms_max;
  spx::Salida sa = std::move(j.m->sal);
  std::vector<uint8_t> d = std::move(j.d);
  g_spx_trabajos.erase(it);
  spx::Salida& fin = g_spx_memo.emplace(id, std::move(sa)).first->second;
  std::pair<int, std::vector<int>> r{-1, {}};
  r.first = fin.texto;
  if (orden == 4) g_voz_spx[id] = fin.voz_linea;   // la voz por linea (solo M: en las P/T el contador [r13] no es la linea)
  if (orden == 4) r.second = fin.caras;   // solo las M llevan cara (ID de B2); en las P el valor es un "motion id"
  REXLOG_INFO("dbz3 tablero b2: #SPX CMN {}: VM {} cuadros en su hilo, {} cuadros de espera ({:.1f} ms en total, dibujo parado max {:.2f} ms), texto {}, "
              "{} lineas con cara, {} voces, {} celdas, {} sprites, voz {} cuadros",
              id, marco, llamadas, ms_total, ms_max, fin.texto, fin.caras.size(), fin.voces.size(), fin.celdas.size(),
              fin.sprites.size(), fin.voz_espera);
  if (ms_max > 50.0) REXLOG_WARN("dbz3 tablero b2: #SPX CMN {}: un avance costo {:.0f} ms de dibujo", id, ms_max);
  REXLOG_INFO("dbz3 tablero b2: #SPX CMN {}: texto pedido en el cuadro {} de la VM; esperas 0x104 antes: {}", id, fin.cuadro_texto, fin.esperas);
  for (const auto& rr : fin.rutas) REXLOG_INFO("dbz3 tablero b2: #SPX CMN {} pide recurso '{}'", id, rr);
  for (const auto& q : fin.sprites)
    REXLOG_INFO("dbz3 tablero b2: #SPX CMN {} sprite slot {} imagen {} cuadros {}-{} flags {:X} pos ({:.1f},{:.1f}) tam ({:.1f},{:.1f}) recorte ({:.1f},{:.1f},{:.1f},{:.1f})",
                id, q.slot, q.imagen, q.cuadro0, q.cuadro1, q.flags, q.x, q.y, q.ancho, q.alto, q.recorte[0], q.recorte[1], q.recorte[2], q.recorte[3]);
  for (size_t b = 0; b < fin.ama.size(); ++b)
    if (!fin.ama[b].empty() || !fin.amt[b].empty() || fin.id_ama[b] >= 0 || fin.id_amt[b] >= 0)
      REXLOG_INFO("dbz3 tablero b2: #SPX CMN {} celda {}: ama {} '{}' amt {} '{}'", id, b, fin.id_ama[b], fin.ama[b],
                  fin.id_amt[b], fin.amt[b]);
  if (r.first < 0) {
    REXLOG_INFO("dbz3 tablero b2: #SPX CMN {}: la VM no llego al texto (builtins sin ejecutar: {}), busqueda por patron", id,
                fin.nativos_ignorados.size());
    PatronSpx(d, orden, r);
  }
  if (fin.texto < 0) fin.texto = r.first;   // (por si lo saco la busqueda por patron)
  if (fin.caras.empty()) fin.caras = r.second;
  for (int cod : fin.nativos_ignorados) REXLOG_INFO("dbz3 spx: builtin {:#x} sin ejecutar (motor)", cod);
  return true;
}

// Busqueda por patron de bytes de antes de la VM: SOLO si la VM no llega al texto (opcode o builtin sin traducir), con aviso en el log.
void PatronSpx(const std::vector<uint8_t>& d, int orden, std::pair<int, std::vector<int>>& r) {
    {
      static const uint8_t txt[] = {0x08, 0x10, 0x01, 0x01, 0x20, 0x57, 0x01, 0x02, 0x80, 0x02};   // push #1; builtin 0x157
      static const uint8_t sw[] = {0x0a, 0x01, 0x0a, 0x00, 0x13, 0x01, 0x00, 0x51, 0x00, 0x33, 0x00, 0x08, 0x00, 0x0a,
                                   0x00, 0x01, 0x30};   // ...linea: comparacion y salto (i32) a la siguiente
      for (size_t i = 4; i + sizeof(txt) <= d.size() && r.first < 0; ++i)
        if (d[i - 4] == 0x08 && d[i - 3] == 0x20 && std::memcmp(&d[i], txt, sizeof(txt)) == 0)
          r.first = d[i - 2] | d[i - 1] << 8;   // push #id (i16)
      for (size_t i = 3; orden == 4 && i + sizeof(sw) + 14 <= d.size(); ++i) {
        if (d[i - 3] != 0x08 || d[i - 2] != 0x10 || std::memcmp(&d[i], sw, sizeof(sw)) != 0) continue;
        const uint8_t* c = &d[i + sizeof(sw) + 4];   // jz r0, r2; push #cara; pop r0
        if (c[0] == 0x02 && c[1] == 0x72 && c[4] == 0x08 && c[5] == 0x10 && c[7] == 0x0a && d[i - 1] == r.second.size())
          r.second.push_back(c[6]);
      }
    }
}

// FUN_0026E020 (los 12 tipos 0..0xB) NO es el #SPX ni una ventana del juego: es el sistema de mensajes de la TARJETA DE MEMORIA (guardar,
// cargar, formatear, "no hay tarjeta"). Pruebas: las tareas esperan el estado de la tarjeta (iGpffff8558 = 2 listo / 3 error, codigo en
// iGpffff855c con -5, -2, -1, 0 = resultados de la tarjeta), usan FUN_0013D130/FUN_0013D270 (E/S de ficheros de tarjeta, tabla por ranura
// 0x3B4288 + 0x40*n) y sus mensajes son los 53 textos de DATA_<idioma> 289 (el #AMT de "mensajes de memory card" medido antes); la etapa
// que FUN_002682D0 elige (4, 0x17, 0x1A, 0x25, 0x29, 10+n...) es el numero de mensaje. Los llaman los puntos de guardado del juego (orden 41
// de fin de fase, 0x270460/550/660/800, menus 0x285630/0x2857E0, 0x296DA0/0x2976E0, 0x299F20/0x29EA10, 0x2B1360). Tipos: 0 guardar en
// partida nueva (0x26D450), 1/3 cargar (0x26AF70), 2 (0x26D930), 4/5/8/9/10 mensaje por ficha (0x269770), 6 cerrar (0x26AA60), 7 (0x26A000),
// 0xB (0x26D930, etapa 0x29). El port no usa tarjeta (la partida se guarda en la copia del jugador con GuardarProgreso): sustituido, no se
// reconstruye (ver SUSTITUIDAS_B2_TABLERO.txt).
// Ordenes 4/5/6 (FUN_002929A0, a1 = 'M'/'P'/'T'): corren el #SPX de DATA_CMN 450/612/943 + a0, que es la ventana de
// mensaje de la escena M###/P###/T### (rutas /SCR/P_MSG/M001MSG.AMT, voz P_ADX/M001_00.adx). Del bytecode (VM del 05,
// medido 2026-10-18 en el emulador: M001 = CMN 451 = la charla de Raditz y Nappa) se sacan:
//  - el texto: `push #id; push #1; mov #343, r2; builtin r2` = builtin 0x157 (FUN_002249A0) de (1 << 16 | id) = la
//    entrada id del AFS de idioma (#AMT, una imagen por linea; M001 -> 207, M002 -> 208, M155 -> 281, T001 -> 1160);
//  - quien dice cada linea (solo M; en las P ese `switch` vale 0/1 por linea, el "motion id" de su escena 3D, no una
//    cara: van sin cara): el `switch` del guion `push #linea ... jz; push #cara; pop r0; mov r0, [r13+4]`
//    con la cara = ID de B2 de la hoja T_CHARA (CMN 1196): M001 = {9, 10, 10, 10, 10, 9}, M002 = {10}.
// La capa visual de M usa ahora la animacion #AMA 790 y las texturas #AMT 791 (abajo, DibEscena). Siguen pendientes la
// tabla de voces ADX_US.AFS y los modelos 3D de las escenas P ("motion id").
// R20 dsFLUIDEZ_1 (RENDIMIENTO §3.4 R10): vaciado de las caches de B2 atadas a la copia del juego. Las de texto/VM
// (g_voz_spx y la memo de AbrirMensajeSpx) se tiran aqui mismo; las de texturas (cabezas de CabezaB2 y cache de
// CmnTex) se comprueban con g_cache_iso_gen y se difieren desde su propio codigo de dibujo, para no destruirlas a
// mitad de cuadro. No se hace por fase: el #SPX se repite entre fases y la memo ahorra el arranque de la VM.
static std::string g_fuente_b2;   // ultima copia de B2 vista por ComprobarFuenteB2
void LimpiarCachesIso(const std::string& nueva) {
  ++g_cache_iso_gen;
  g_voz_spx.clear();
  g_spx_memo.clear();       // R20 dsFLUIDEZ_1: los #SPX ya corridos son de la copia anterior
  g_spx_trabajos.clear();   // (y los que estuvieran a medias)
  REXLOG_INFO("dbz3 tablero b2: copia anterior ({}) -> nueva ({}): caches de #SPX y texturas vaciadas (generacion {})",
              g_iso_b2, nueva, g_cache_iso_gen);
}
void ComprobarFuenteB2() {
  const std::string ahora = BuscarJuego("budokai 2").string();
  if (ahora.empty() || ahora == g_fuente_b2) return;
  const bool cambio = !g_fuente_b2.empty();   // la 1.a vez no hay nada que limpiar
  g_fuente_b2 = ahora;
  if (cambio) LimpiarCachesIso(ahora);
}
void AbrirMensajeSpx(int orden, int a0) {
  const int id = (orden == 4 ? 450 : orden == 5 ? 612 : 943) + a0;
  if (!SpxAvanzar(id, orden)) return;   // no deberia: CorrerHilos no consume la orden hasta que el #SPX esta corrido
  auto it = g_spx_memo.find(id);
  if (it == g_spx_memo.end()) return;
  REXLOG_INFO("dbz3 tablero b2: orden {} ({}): #SPX CMN {} -> mensaje loc {}, {} caras", orden, a0, id, it->second.texto,
              it->second.caras.size());
  if (it->second.texto <= 0) return;
  auto localizado = [&](int indice) -> const std::vector<uint8_t>* {
    const auto& sal = it->second;
    const auto p = sal.localizados.find(indice);
    return sal.idioma_panel == g_loc_afs && p != sal.localizados.end() && !p->second.empty() ? &p->second : nullptr;
  };
  AbrirEscenaLeida("MPT"[orden - 4], it->second.texto, localizado(it->second.texto));
  if (g_esc.abierta && g_esc.numero == it->second.texto) {
    g_esc.hablan = it->second.caras;
    if (auto v = g_voz_spx.find(id); v != g_voz_spx.end()) g_esc.voces = v->second;
    if (orden == 6 && g_esc.comic && it->second.usa_chara_t && REXCVAR_GET(dbz3_b2_vineta_selector_t_pal)) {
      // La hoja puede contener huecos. Usar el indice de la imagen, no la posicion entre las validas.
      const auto& lineas = it->second.lineas_t;
      for (size_t i = 0; i < g_esc.textos.size(); ++i) {
        const size_t img = size_t(g_esc.textos[i]);
        if (img >= lineas.size() || lineas[img].retrato < 0) continue;
        if (i >= g_esc.hablan.size()) g_esc.hablan.resize(i + 1, -1);
        g_esc.hablan[i] = lineas[img].retrato;
        if (lineas[img].voz > 0) {
          if (i >= g_esc.voces.size()) g_esc.voces.resize(i + 1, -1);
          g_esc.voces[i] = lineas[img].voz;
        }
        if (std::getenv("DBZ3_TEST_B2_ORDENES"))
          REXLOG_INFO("dbz3 tablero b2: T{} imagen {}: selector {} ADX {}", a0, img, lineas[img].retrato, lineas[img].voz);
      }
    }
    g_esc.celdas = it->second.celdas;   // DS43: celdas que el guion dejo montadas
    {
      const spx::Salida& o = it->second;
      g_esc.txt_ok = o.txt_ax >= 0 && o.txt_fundido > 0;
      g_esc.txt_x = o.txt_ax;
      g_esc.txt_y = o.txt_ay;
      g_esc.txt_flags = std::max(0, o.txt_flags);
      g_esc.txt_fundido = o.txt_fundido;
      for (int k = 0; k < 4; ++k) g_esc.txt_rgba[k] = o.txt_rgba[k] * 128.0f;   // 1,0 = 128 en el GS
      REXLOG_INFO("dbz3 tablero b2: escena {} texto ancla ({:.1f},{:.1f}) flags {:X} rgba {:.2f}/{:.2f}/{:.2f}/{:.2f} en {} cuadros",
                  g_esc.numero, o.txt_ax, o.txt_ay, o.txt_flags, o.txt_rgba[0], o.txt_rgba[1], o.txt_rgba[2], o.txt_rgba[3], o.txt_fundido);
    }
    for (const auto& c : g_esc.celdas)
      REXLOG_INFO("dbz3 tablero b2: escena {} celda bloque {} entrada {} patron {} flags {:X} ancho {:.1f} pos ({:.1f},{:.1f}) capa {:.0f}", g_esc.numero,
                  c.bloque, c.entrada, c.patron, c.flags, c.ancho, c.x, c.y, c.capa);
    g_esc.recursos_ama = it->second.ama;
    g_esc.recursos_amt = it->second.amt;
    g_esc.celda_ama = it->second.id_ama;
    g_esc.celda_amt = it->second.id_amt;
    g_esc.bocas = it->second.bocas;
    g_esc.cuerpos = it->second.cuerpos;
    const auto& guion = it->second;
    if (g_b2_pal && !g_esc.teatro && guion.t_inicio >= 0 && !guion.frases.empty() &&
        !guion.celdas.empty() && guion.cuerpos.size() == guion.t_cuerpo.size() &&
        std::all_of(guion.frases.begin(), guion.frases.end(), [](const LineaSpx& l) {
          return l.imagen >= 0 && l.imagen < int(g_esc.img.size()) && g_esc.img[size_t(l.imagen)] &&
                 l.t_texto >= l.t_voz && l.t_voz >= 0;
        })) {
      g_esc.frases_pal = true;
      g_esc.frases = guion.frases;
      g_esc.cambios = guion.cambios;
      g_esc.t_inicio = guion.t_inicio;
      g_esc.cierre = guion.cierre;
      g_esc.reparto = guion.reparto;
      if (orden == 5) {
        g_esc.bancos_panel = std::move(it->second.bancos_panel);
        g_esc.preparar_panel = true;
      }
      g_esc.t_cuerpo = guion.t_cuerpo;
      // 0x41 da la imagen exacta incluso para frases estrechas.
      g_esc.textos.clear();
      g_esc.voces.clear();
      if (orden != 6 || REXCVAR_GET(dbz3_b2_vineta_selector_t_pal)) g_esc.hablan.clear();
      for (const auto& l : guion.frases) {
        g_esc.textos.push_back(l.imagen);
        g_esc.voces.push_back(l.voz);
        if (orden != 6 || REXCVAR_GET(dbz3_b2_vineta_selector_t_pal)) g_esc.hablan.push_back(l.quien);
      }
    }
    g_esc.actores.clear();   // 0x151: banco #AMM del CMN de cada actor (827 = Goku, el mismo que pinta la vineta)
    for (const auto& c : it->second.cargas)
      if (c[1] == 0 && c[3] >= 0 && c[3] < 8) {
        if (size_t(c[3]) >= g_esc.actores.size()) g_esc.actores.resize(size_t(c[3]) + 1, -1);
        g_esc.actores[size_t(c[3])] = c[0];
      }
    // R23 BOCA-03: en las P cada linea dice UNA voz (0x83 por ruta P_ADX/Pnnn_0AL.adx + 0x159) y mueve UNA boca (0x141):
    // si las cuentas coinciden, la voz k es la de la linea k (antes las P no tenian voz en el port).
    if (orden == 5 && g_esc.voces.empty() && !it->second.voces.empty() && it->second.voces.size() == it->second.bocas.size())
      for (const auto& v : it->second.voces) g_esc.voces.push_back(v[0]);
    for (const auto& c : it->second.cargas) {   // la primera carga del AFS de idioma que sea un #AMK (banco 0 de la boca)
      AfsPs2 loc;
      if (c[1] != 1 || c[2] != 0) continue;
      const auto* amk = localizado(c[0]);
      if (!amk && !loc.Abrir(g_iso_b2, g_loc_afs)) continue;
      const auto local = amk ? std::vector<uint8_t>{} : loc.Entrada(size_t(c[0]));
      const auto& b = amk ? *amk : local;
      if (b.size() < 4 || std::memcmp(b.data(), "#AMK", 4) != 0) continue;
      g_esc.amk_ok = g_esc.amk.Cargar(b);
      REXLOG_INFO("dbz3 tablero b2: boca: escena {} pista #AMK = DATA {} ({} clips, {}), {} ordenes 0x141", g_esc.numero, c[0],
                  g_esc.amk.Cantidad(), g_esc.amk_ok ? "valida" : "NO valida", g_esc.bocas.size());
      for (const auto& b : g_esc.bocas)
        REXLOG_INFO("dbz3 tablero b2: boca: 0x141 linea {} vueltas {} clip {} banco {} personaje {}", b[0], b[1], b[2], b[3], b[4]);
      break;
    }
  }
}


// Cabeza de B2 del personaje `c` (ID de B2): CMN 1196, 55 de 136x136 en el orden de los ID (comprobado con la hoja).
ImTextureID CabezaB2(int c) {
  static std::vector<Tex> cabezas;
  static bool leidas = false;
  static uint64_t gen = 0;
  if (gen != g_cache_iso_gen) {   // R20 dsFLUIDEZ_1: caras de otra copia de B2; se difieren, no se destruyen aqui
    Diferir(std::move(cabezas));
    cabezas.clear();
    leidas = false;
    gen = g_cache_iso_gen;
  }
  if (!leidas) {
    auto* dr = dbz3::launcher::PreviewDrawer();
    AfsPs2 cmn;
    if (!dr) return ImTextureID{};
    leidas = true;
    if (cmn.Abrir(IsoB2(), "DATA_CMN.AFS")) {
      const std::vector<uint8_t> en = cmn.Entrada(1196);
      for (int j = 0; j < std::min(CuantasAmt(en), 64); ++j) {
        const Imagen im = TexturaAmt(en, j);
        Tex x;
        if (im && im.w > 16) {
          x.t = dr->CreateTexture(uint32_t(im.w), uint32_t(im.h), rex::ui::ImmediateTextureFilter::kLinear, false, im.rgba.data());
          x.w = float(im.w);
          x.h = float(im.h);
        }
        cabezas.push_back(std::move(x));
      }
    }
  }
  return c >= 0 && c < int(cabezas.size()) && cabezas[size_t(c)] ? cabezas[size_t(c)].id() : ImTextureID{};
}
bool g_esc_auto = false;   // modo automatico del tablero (DibujarTablero): las ventanas avanzan solas
bool DibGoku3DTarjeta(ImDrawList* dl, ImVec2 pie, float alto_px, float t, float giro);
ImVec2 g_foco_scr(0, 0);
bool g_foco_ok = false;
int g_v_ini = 0;
// sol-A: comparacion con el original aun por debajo del umbral en IV/IX. No activar en produccion hasta cerrarla.
bool PanelNativoPrueba() { return std::getenv("DBZ3_TEST_B2_PANEL_NATIVO") != nullptr; }
// Texturas de una entrada #AMT de DATA_CMN (CMN 793 = fondo comico y logo, 791 = emblema, caja, nube, logo pequeno).
ImTextureID CmnTex(int entrada, int j, ImVec2* tam = nullptr) {
  static std::map<int, std::vector<Tex>> cache;
  static uint64_t gen = 0;
  if (gen != g_cache_iso_gen) {   // R20 dsFLUIDEZ_1: texturas de otra copia de B2; se difieren (mover no destruye)
    for (auto& kv : cache) Diferir(std::move(kv.second));
    cache.clear();
    gen = g_cache_iso_gen;
  }
  auto it = cache.find(entrada);
  if (it == cache.end()) {
    std::vector<Tex> v;
    auto* dr = dbz3::launcher::PreviewDrawer();
    AfsPs2 cmn;
    if (dr && !g_iso_b2.empty() && cmn.Abrir(g_iso_b2, "DATA_CMN.AFS")) {
      const std::vector<uint8_t> en = cmn.Entrada(size_t(entrada));
      for (int k = 0; k < std::min(CuantasAmt(en), 16); ++k) {
        const Imagen im = TexturaAmt(en, k);
        Tex x;
        if (im && im.w > 8) {
          x.t = dr->CreateTexture(uint32_t(im.w), uint32_t(im.h), rex::ui::ImmediateTextureFilter::kLinear, false, im.rgba.data());
          x.w = float(im.w);
          x.h = float(im.h);
        }
        v.push_back(std::move(x));
      }
    }
    it = cache.emplace(entrada, std::move(v)).first;
  }
  if (j < 0 || j >= int(it->second.size()) || !it->second[size_t(j)]) return ImTextureID{};
  if (tam) *tam = ImVec2(it->second[size_t(j)].w, it->second[size_t(j)].h);
  return it->second[size_t(j)].id();
}
// DS23/24: banco de animaciones de historia y camara del rival no Saibaman de las P. El banco es el #AMM 801..848 cuyo
// segundo hueso tiene el prefijo del cuerpo de B2 (el mismo criterio que nave::BancoHistoria, A1c: Goku 827, Saibaman
// 844); la camara es el #AMC banco - 1. Se extraen ojo/objetivo/FOV del clip del propio #AMC, nunca se estiman. Goku
// usa clip 2 de 826 y Saibaman clip 0 de 843 (A1c); los demas rivales usan clip 0 de su propio #AMC. La pista viene de
// la tabla +0x14 del #AMC y los tracks 0/1/3, aunque falta verificacion visual individual.
// OPUS-B2T4 B2-27: registro de forma de B2 (EU FUN_001ea290, b2.c:147707): fila + 0x258 + 12 * forma; +2 = cuerpo dentro
// del traje (luchador +0x998, el modelo de +0xFB8) y +5 = personaje de esa forma. Vegeta forma 3 -> cuerpo 1 (XMVG), c34.
bool FormaRegistroB2(int id_b2, int forma, int& cuerpo, int& personaje) {
  const auto& elf = dbz3::pasarela::nave::ElfB2();
  const size_t r = 0x2895C0 + size_t(std::max(0, id_b2)) * 0x2C8 + 0x258 + 12 * size_t(std::max(0, forma));
  if (forma < 0 || forma > 8 || r + 12 > elf.size() || elf[r + 7] == 6) return false;
  cuerpo = int(int8_t(elf[r + 2]));
  personaje = int(int8_t(elf[r + 5]));
  return cuerpo >= 0;
}
std::string PrefijoCuerpoB2(int id_b2, int traje, int cuerpo = 0) {
  static std::map<std::tuple<int, int, int>, std::string> cache;
  static uint64_t gen = 0;
  if (gen != g_cache_iso_gen) { cache.clear(); gen = g_cache_iso_gen; }
  const auto clave = std::make_tuple(id_b2, traje, cuerpo);
  if (auto it = cache.find(clave); it != cache.end()) return it->second;
  std::string r;
  const auto& elf = dbz3::pasarela::nave::ElfB2();
  const size_t rec = 0x2895C0 + size_t(std::max(0, id_b2)) * 0x2C8;
  if (rec + 0x2C8 <= elf.size()) {
    const int nc = int(elf[rec + 0x30]) | int(elf[rec + 0x31]) << 8;
    const size_t o = rec + 0x74 + 4 * size_t(std::max(0, traje) * std::max(nc, 1) + std::clamp(cuerpo, 0, std::max(nc, 1) - 1));
    uint32_t cuerpo = 0;
    if (o + 4 <= elf.size()) std::memcpy(&cuerpo, &elf[o], 4);
    AfsPs2 cmn;
    if (cuerpo && cmn.Abrir(g_iso_b2.empty() ? BuscarJuego("budokai 2") : std::filesystem::path(g_iso_b2), "DATA_CMN.AFS")) {
      const std::vector<uint8_t> amo = HijoAmb(cmn.Entrada(cuerpo), 0);
      size_t ini = 0;
      for (size_t k = 0; k + 7 < amo.size(); ++k)
        if (std::memcmp(&amo[k], "_BODY", 5) == 0 && (amo[k + 5] == 0 || (amo[k + 5] == '_' && amo[k + 6] == '1' && amo[k + 7] == 0))) {
          ini = k;
          while (ini > 0 && ((amo[ini - 1] >= 'A' && amo[ini - 1] <= 'Z') || (amo[ini - 1] >= '0' && amo[ini - 1] <= '9') ||
                             amo[ini - 1] == '_'))
            --ini;
          break;
        }
      if (ini > 0 && ini < amo.size()) {
        const char* p = reinterpret_cast<const char*>(&amo[ini]);
        const std::string nm(p, strnlen(p, std::min<size_t>(32, amo.size() - ini)));
        const size_t u = nm.find('_');   // GOK_BODY -> GOK
        r = u == std::string::npos ? nm : nm.substr(0, u);
      }
    }
  }
  cache[clave] = r;
  return r;
}
int BancoHistoriaB2(std::string prefijo) {
  if (prefijo.empty()) return 0;
  if (REXCVAR_GET(dbz3_b2_panel_prefijo) && prefijo.front() != 'X') prefijo.insert(0, 1, 'X');
  // SPRINT/P09: el cuerpo usa XGOK_BODY, el banco GOK_WAIST. Solo se retira el marcador X;
  // no se inventa banco para los personajes sin candidato ni se acepta una coincidencia ambigua.
  // Cache separada: cambiar el ajuste en caliente no contamina el camino antiguo.
  if (REXCVAR_GET(dbz3_b2_panel_prefijo) && prefijo.size() > 1 && prefijo.front() == 'X') {
    // Guardar las coincidencias, no los bloques #AMM. Dos bancos con el
    // mismo prefijo siguen significando «sin banco inequívoco».
    static std::map<std::string, int> panel_cache;
    static uint64_t gen = 0;
    static bool indexado = false;
    const bool indice = REXCVAR_GET(dbz3_b2_panel_indice);
    if (gen != g_cache_iso_gen || indexado != indice) {
      panel_cache.clear(); gen = g_cache_iso_gen; indexado = indice;
    }
    if (auto it = panel_cache.find(prefijo); it != panel_cache.end()) return it->second;
    if (indice && !panel_cache.empty()) return 0;
    AfsPs2 panel_cmn;
    int candidato = 0, coincidencias = 0;
    if (!panel_cmn.Abrir(g_iso_b2.empty() ? BuscarJuego("budokai 2") : std::filesystem::path(g_iso_b2), "DATA_CMN.AFS")) return 0;
    bool completo = true;
    for (uint32_t e = 801; e <= 848; ++e) {
      const auto a = panel_cmn.Entrada(e);
      // PAL: 24 AMM, 23 AMC y un AML. Una lectura corta de un AMM no
      // demuestra que el prefijo del otro banco sea unico. Reintentar luego.
      if (a.size() < 0x80 || a[1] != 'A' || a[2] != 'M') { completo = false; continue; }
      if (a[3] != 'M') {
        if (a[3] != 'C' && a[3] != 'L') completo = false;
        continue;
      }
      uint32_t nb = 0, off = 0;
      std::memcpy(&nb, &a[0x18], 4);
      std::memcpy(&off, &a[0x1C], 4);
      if (nb < 2 || size_t(off) + 64 > a.size()) { completo = false; continue; }
      const char* p = reinterpret_cast<const char*>(&a[size_t(off) + 32]);
      const std::string nombre(p, strnlen(p, 32));
      const size_t u = nombre.find('_');
      if (u == std::string::npos || (indice && !u)) { completo = false; continue; }
      const auto clave = "X" + nombre.substr(0, u);
      if (indice) {
        auto [it, nuevo] = panel_cache.emplace(clave, int(e));
        if (!nuevo) it->second = 0;
      }
      if (clave == prefijo) candidato = int(e), ++coincidencias;
    }
    if (!completo) {
      panel_cache.clear();
      REXLOG_WARN("dbz3 B2 indice de historia: lectura incompleta, descartado");
      return 0;
    }
    const int resultado = coincidencias == 1 ? candidato : 0;
    panel_cache[prefijo] = resultado;
    if (indice) REXLOG_INFO("dbz3 B2 indice de historia: {} prefijos, generacion {}", panel_cache.size(), gen);
    REXLOG_INFO("dbz3 tablero b2: B2-P09: prefijo {} banco {} coincidencias {} (seleccion original sin validar)",
                prefijo, resultado, coincidencias);
    return resultado;
  }
  static std::map<std::string, int> cache;
  if (auto it = cache.find(prefijo); it != cache.end()) return it->second;
  int hallado = 0;
  AfsPs2 cmn;
  if (cmn.Abrir(g_iso_b2.empty() ? BuscarJuego("budokai 2") : std::filesystem::path(g_iso_b2), "DATA_CMN.AFS"))
    for (uint32_t e = 801; e <= 848 && !hallado; ++e) {
      const std::vector<uint8_t> a = cmn.Entrada(e);
      if (a.size() < 0x80 || a[1] != 'A' || a[2] != 'M' || a[3] != 'M') continue;   // #AMM o !AMM
      uint32_t nb = 0, off = 0;
      std::memcpy(&nb, &a[0x18], 4);
      std::memcpy(&off, &a[0x1C], 4);
      if (nb < 2 || off + 64 > a.size()) continue;
      const std::string n1(reinterpret_cast<const char*>(&a[off + 32]), strnlen(reinterpret_cast<const char*>(&a[off + 32]), 32));
      const size_t u = n1.find('_');
      if (u != std::string::npos && n1.substr(0, u) == prefijo) hallado = int(e);
    }
  cache[prefijo] = hallado;
  REXLOG_INFO("dbz3 tablero b2: banco de historia del rival ({}): {}", prefijo, hallado);
  return hallado;
}
struct CamB2 {
  float ojo[3] = {}, obj[3] = {}, fov = 0.6109f;
  bool ok = false;
  int duracion = 0;
  using Clave = std::array<float,4>;
  std::array<std::vector<Clave>,2> curvas;
  void Muestrear(float t, float* cam) const {
    for (size_t j = 0; j < curvas.size(); ++j) {
      const auto& v = curvas[j];
      if (v.empty()) continue;
      size_t i = 0;
      while (i+1 < v.size() && v[i+1][0] <= t) ++i;
      const auto& a = v[i];
      const auto& b = v[std::min(i+1, v.size()-1)];
      const float u = b[0] > a[0] ? std::clamp((t-a[0])/(b[0]-a[0]), 0.f, 1.f) : 0.f;
      for (int k = 0; k < 3; ++k) cam[3*j+k] = a[k+1] + (b[k+1]-a[k+1])*u;
    }
  }
};
const CamB2& CamaraDeBancoB2(int banco, int clip,
                            const std::map<int, std::vector<uint8_t>>* bancos = nullptr) {
  static std::map<std::pair<int, int>, CamB2> cache;
  static uint64_t gen = 0;
  if (gen != g_cache_iso_gen) { cache.clear(); gen = g_cache_iso_gen; }
  const auto clave = std::make_pair(banco, clip);
  if (auto it = cache.find(clave); it != cache.end()) return it->second;
  CamB2& c = cache[clave];
  AfsPs2 cmn;
  const auto* previa = bancos && bancos->count(banco - 1) ? &bancos->at(banco - 1) : nullptr;
  if (banco > 0 && (previa || cmn.Abrir(g_iso_b2.empty() ? BuscarJuego("budokai 2") : std::filesystem::path(g_iso_b2), "DATA_CMN.AFS"))) {
    const auto local = previa ? std::vector<uint8_t>{} : cmn.Entrada(uint32_t(banco - 1));
    const auto& a = previa ? *previa : local;
    auto u32 = [&](size_t o) {
      uint32_t v = 0;
      if (o + 4 <= a.size()) std::memcpy(&v, &a[o], 4);
      return v;
    };
    auto f32 = [&](size_t o) {
      float v = 0;
      if (o + 4 <= a.size()) std::memcpy(&v, &a[o], 4);
      return v;
    };
    if (a.size() >= 0x20 && std::memcmp(a.data(), "#AMC", 4) == 0) {
      const uint32_t ncl = u32(0x10), tbl = u32(0x14);
      if (!ncl || !tbl || tbl > a.size() || ncl > (a.size() - tbl) / 16) return c;
      if (clip < 0 || clip >= int(ncl)) clip = 0;
      const uint32_t off = u32(tbl + 16 * size_t(clip) + 12);
      if (!off || size_t(off) + 16 > a.size()) return c;
      auto clave3 = [&](int track, float* dst) {
        const uint32_t p = u32(off + 4 * size_t(track));
        if (!p || size_t(p) + 28 > a.size()) return false;
        for (int k = 0; k < 3; ++k) dst[k] = f32(p + 16 + 4 * size_t(k));   // clave 0: cuadro en +12, xyz en +16
        return true;
      };
      const bool e1 = clave3(0, c.ojo), t1 = clave3(1, c.obj);
      if (clip == 1) {
        c.duracion = int(u32(tbl + 16 * size_t(clip) + 8));
        for (size_t j = 0; j < c.curvas.size(); ++j) {
          const size_t p = u32(off + 4*j);
          if (!p || p+12 > a.size()) return c;
          const size_t n = u32(p+8);
          if (!n || n > (a.size()-p-12)/16) return c;
          for (size_t i = 0; i < n; ++i) {
            const size_t q = p+12+16*i;
            c.curvas[j].push_back({float(u32(q)), f32(q+4), f32(q+8), f32(q+12)});
          }
        }
      }
      const uint32_t pf = u32(off + 4 * 3);
      if (pf && size_t(pf) + 20 <= a.size()) c.fov = f32(size_t(pf) + 16);
      const float dx = c.obj[0]-c.ojo[0], dy = c.obj[1]-c.ojo[1], dz = c.obj[2]-c.ojo[2];
      c.ok = e1 && t1 && c.fov > 0 && c.fov < 3.14159265f &&
             std::isfinite(dx*dx+dy*dy+dz*dz) && dx*dx+dz*dz > 1.e-10f;
      REXLOG_INFO("dbz3 tablero b2: camara del rival: #AMC {} clip {} -> ojo ({:.2f}, {:.2f}, {:.2f}) objetivo ({:.2f}, {:.2f}, {:.2f}) fov {:.4f}",
                  banco - 1, clip, c.ojo[0], c.ojo[1], c.ojo[2], c.obj[0], c.obj[1], c.obj[2], c.fov);
    }
  }
  return c;
}

// DS43: las celdas de sprite del guion (#SPX) dibujan los patrones de su #AMA con las texturas de su #AMT. Estas son las
// rutas que piden los 187 guiones ("/CDROM/CMN/SYSTEM/SCR/PP/*.ama|.amt"): como la ISO no trae tabla de nombres (el AFS
// solo guarda tamaños), se mapea por nombre al bloque donde el juego los empaqueta, comprobado por contenido: PP_FIXBX =
// #AMA 788 (6 patrones) + #AMT 789 (2 texturas), PP_FIXCH = 790 (28) + 791 (8), PP_FIXST = 792 (8) + 793 (4) y las caras
// T_CHARA = #AMT 1196 (55 de 136x136). Cualquier otra ruta se registra en el log y no se pinta.
int EntradaDeRutaMpt(const std::string& ruta) {
  std::string s = ruta;
  for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
  if (s.find("PP_FIXBX.AMA") != std::string::npos) return 788;
  if (s.find("PP_FIXBX.AMT") != std::string::npos) return 789;
  if (s.find("PP_FIXCH.AMA") != std::string::npos) return 790;
  if (s.find("PP_FIXCH.AMT") != std::string::npos) return 791;
  if (s.find("PP_FIXST.AMA") != std::string::npos) return 792;
  if (s.find("PP_FIXST.AMT") != std::string::npos) return 793;
  if (s.find("T_CHARA.AMT") != std::string::npos) return 1196;
  if (std::getenv("DBZ3_TEST_B2_RUTAS"))
    REXLOG_WARN("dbz3 b2 inv: ruta de celda #SPX sin mapear '{}' -> -1 (no se pinta)", ruta);
  return -1;
}
// Parser de #AMA a `Datos::Sprite` (mismo formato que el lambda `leer_ama` de Cargar: copiado para no tocarlo).
void LeerAmaMpt(const std::vector<uint8_t>& am, std::vector<Datos::Sprite>& out) {
  auto a32 = [&](size_t o) -> uint32_t {
    return o + 4 <= am.size() ? am[o] | am[o + 1] << 8 | am[o + 2] << 16 | uint32_t(am[o + 3]) << 24 : 0;
  };
  auto af = [&](size_t o) {
    float v = 0;
    if (o + 4 <= am.size()) std::memcpy(&v, &am[o], 4);
    return v;
  };
  if (am.size() < 0x10 || std::memcmp(am.data(), "#AMA", 4) != 0) return;
  for (uint32_t i = 0; i < a32(8) && size_t(a32(12)) + 0x40 * (size_t(i) + 1) <= am.size(); ++i) {
    const size_t o = a32(12) + 0x40 * size_t(i), q = a32(o + 0x3C);
    Datos::Sprite sp{-1, 0, 0, 0, 0, af(o), af(o + 4), af(o + 0x10) + 1, af(o + 0x14) + 1};
    if (a32(o + 0x38) > 0 && q + 0x30 <= am.size()) {
      sp.tex = int(a32(q + 4));
      sp.u0 = af(q + 0x20);
      sp.v0 = af(q + 0x24);
      sp.u1 = af(q + 0x28) + 1;
      sp.v1 = af(q + 0x2C) + 1;
    }
    const uint32_t nb = a32(o + 0x38);
    if (nb < 256 && q <= am.size() && size_t(nb) <= (am.size() - q) / 0x30)
      for (uint32_t j = 0; j < nb; ++j) {
        const size_t b = q + 0x30 * size_t(j);
        // FUN_001a8100 copia el color completo de la clave B (+0x10..+0x1c).
        // Sin leerlo, TintB recibia blanco opaco aunque la caja fuera translucida.
        sp.recortes.push_back({float(a32(b)), int32_t(a32(b + 4)), af(b + 0x20), af(b + 0x24), af(b + 0x28) + 1,
                               af(b + 0x2C) + 1, af(b + 0x10), af(b + 0x14), af(b + 0x18), af(b + 0x1C)});
        sp.recortes.back().col = a32(b + 0xC);
      }
    const uint32_t na = a32(o + 0x30), oa = a32(o + 0x34);
    if (na > 0 && na < 256 && oa + 0x20 * size_t(na) <= am.size()) {
      sp.px = af(oa + 0x20 * (size_t(na) - 1) + 0x10);
      sp.py = af(oa + 0x20 * (size_t(na) - 1) + 0x14);
      sp.ex = af(oa + 0x20 * (size_t(na) - 1) + 4);
      sp.ey = af(oa + 0x20 * (size_t(na) - 1) + 8);
      for (uint32_t c = 0; c < na; ++c) {
        const size_t q2 = oa + 0x20 * size_t(c);
        sp.claves.push_back({float(a32(q2)), af(q2 + 0x10), af(q2 + 0x14), af(q2 + 0x1C), af(q2 + 4), af(q2 + 8), af(q2 + 0xC), af(q2 + 0x18)});
      }
    }
    auto num = [&](size_t q3) {
      const float f = af(q3);
      return f >= 0.5f && f < 100000.0f ? f : float(a32(q3) < 100000 ? a32(q3) : 0);
    };
    sp.dur = std::max(num(o + 0x20), num(o + 0x24));
    sp.dur_b = num(o + 0x24);
    sp.flags_b = a32(o + 0x28);
    out.push_back(sp);
  }
}
struct BancoMpt {
  std::vector<Datos::Sprite> ama;
  std::vector<Tex> tex;
};
void RegistrarCajaB2(ImTextureID id, const Imagen& im);
// Banco (patrones + texturas) de una celda. Cache por rutas: las texturas viven hasta cerrar el juego.
const BancoMpt* BancoMptDe(const Escena& e, int id_ama, const std::string& ruta_ama, int id_amt, const std::string& ruta_amt, int bloque) {
  const int ea = id_ama >= 0 ? id_ama : EntradaDeRutaMpt(ruta_ama);
  const int et = id_amt >= 0 ? id_amt : EntradaDeRutaMpt(ruta_amt);
  static std::map<std::pair<int, int>, BancoMpt> cache;
  const std::pair<int, int> clave{ea, et};
  if (const auto it = cache.find(clave); it != cache.end()) return it->second.ama.empty() ? nullptr : &it->second;
  BancoMpt b;
  auto* dr = dbz3::launcher::PreviewDrawer();
  AfsPs2 cmn;
  const std::filesystem::path iso = g_iso_b2.empty() ? BuscarJuego("budokai 2") : std::filesystem::path(g_iso_b2);
  const bool leido = e.bancos_panel.count(ea) && e.bancos_panel.count(et);
  if (dr && (leido || (!iso.empty() && cmn.Abrir(iso, "DATA_CMN.AFS")))) {
    if (ea < 0 || et < 0)
      REXLOG_INFO("dbz3 spx: celda {}: ruta sin mapear (ama {} '{}' amt {} '{}'), no se pinta", bloque, ea, ruta_ama, et, ruta_amt);
    else {
      LeerAmaMpt(leido ? e.bancos_panel.at(ea) : cmn.Entrada(size_t(ea)), b.ama);
      const auto amt = leido ? e.bancos_panel.at(et) : cmn.Entrada(size_t(et));
      for (int j = 0; j < std::min(CuantasAmt(amt), 64); ++j) {
        const Imagen im = TexturaAmt(amt, j);
        Tex x;
        if (im) {
          x.t = dr->CreateTexture(uint32_t(im.w), uint32_t(im.h), rex::ui::ImmediateTextureFilter::kLinear, false, im.rgba.data());
          x.w = float(im.w);
          x.h = float(im.h);
          if (ea == 788) RegistrarCajaB2(x.id(), im);
        }
        b.tex.push_back(std::move(x));
      }
      REXLOG_INFO("dbz3 spx: celda {}: {} patrones del #AMA {} + {} texturas del #AMT {}", bloque, b.ama.size(), ea, b.tex.size(), et);
    }
  }
  return (cache.emplace(clave, std::move(b)).first->second.ama.empty()) ? nullptr : &cache[clave];
}

void DibMptAma(ImDrawList* dl, int sprite, ImVec2 origen, float escala, float cuadro, ImU32 color);
ImU32 TintB(ImU32 col, const Datos::Sprite& sp, float c);
bool DibCeldasMpt(ImDrawList* dl, const Escena& e, ImVec2 lo, float ls, float desde, int cara, int bloque = -1,
                  ImU32 color = IM_COL32_WHITE);   // DS43 (definido tras Lienzo)
// Pantalla de 640x448 del original dentro del area: origen y escala.
struct Lienzo {
  ImVec2 o;
  float s = 1;
  float k = 1.0f;
  ImVec2 P(float x, float y) const { return ImVec2(o.x + x * s, o.y + y * s * k); }
};
uint32_t UPanel(const std::vector<uint8_t>& b, size_t i) {
  uint32_t v = 0;
  if (i <= b.size() && b.size() - i >= 4) std::memcpy(&v, &b[i], 4);
  return v;
}
std::string HuesoPanel(const std::string& n) {
  // Se elimina el identificador de personaje, no el prefijo de la
  // variante de malla ni el de la boca (M_JAW, L00_RHAND, BODY_1).
  const size_t u = n.find('_');
  if (u == std::string::npos || u < 3 || u > 4 || (u == 4 && n[0] != 'X') ||
      n.starts_with("L00_") || n.starts_with("S00_")) return n;
  return n.substr(u+1);
}
struct MapaPanel {
  int cabeza = -1;
  std::vector<int> pista;
  bool Vincular(const std::vector<uint8_t>& amo, const std::vector<uint8_t>& amm, size_t nb, bool boca = false) {
    if (amo.size() < 48 || amm.size() < 32 || !nb || nb > 255 ||
        std::memcmp(amo.data(), "#AMO", 4) || std::memcmp(amm.data(), "#AMM", 4)) return false;
    const size_t nt = UPanel(amm,24), tabla = UPanel(amm,28);
    if (!nt || nt > 255 || !tabla || tabla + nt*32 > amm.size()) return false;
    auto nombre = [boca](const auto& b, size_t i) {
      const auto* p = reinterpret_cast<const char*>(b.data()+i);
      std::string n(p, strnlen(p, 32));
      // La marca X puede variar incluso entre los huesos de una misma boca.
      // Conservar el código de actor para distinguir sus formas en +1B8.
      if (boca && n.size() > 5 && n[0] == 'X' && n[4] == '_') n.erase(0, 1);
      if (boca && n == "GTXVGT_M_LMOUTH2") n = "GTX_M_LMOUTH2";  // CMN 202/1
      return n;
    };
    size_t ini = 0;
    for (size_t j = 0; j + nb*32 <= amo.size(); j += 16) {
      const char* p = reinterpret_cast<const char*>(amo.data()+j);
      if (p[0] && (std::memcmp(p+3,"_BODY",5)==0 || std::memcmp(p+4,"_BODY",5)==0)) { ini = j; break; }
    }
    if (!ini) return false;
    std::map<std::string,int> por_nombre, por_sufijo;
    for (size_t i = 0; i < nt; ++i) {
      const auto n = nombre(amm, tabla + 32*i);
      if (n.empty()) continue;
      if (!por_nombre.emplace(n, int(i)).second) por_nombre[n] = -1;
      const auto suf = HuesoPanel(n);
      if (!por_sufijo.emplace(suf, int(i)).second) por_sufijo[suf] = -1;
    }
    cabeza = -1;
    pista.assign(nb, -1);
    bool pelvis = false, mandibula = false;
    for (size_t i = 0; i < nb; ++i) {
      const auto n = nombre(amo, ini + 32*i), suf = HuesoPanel(n);
      if (boca && !suf.starts_with("M_")) continue;
      if (auto it = por_nombre.find(n); it != por_nombre.end()) pista[i] = it->second;
      else if (boca) continue;  // el mismo registro puede contener bocas de varias formas
      else if (auto s = por_sufijo.find(suf); s != por_sufijo.end()) pista[i] = s->second;
      if (pista[i] < 0) continue;
      if (suf == "M_JAW") mandibula = true;
      if (suf == "HEAD") cabeza = int(i);
      if (suf == "WAIST") pelvis = true;
    }
    return boca ? mandibula : pelvis && cabeza >= 0;
  }
};
// Cada AMM de boca lleva su propio orden de huesos. El índice del visema
// procede del AMK de la voz, nunca del reloj de la animación corporal.
struct BocaPanel {
  std::vector<size_t> huesos;
  std::array<std::vector<GiroPanel>, 12> poses;
  bool Cargar(const std::vector<uint8_t>& amo, const std::vector<uint8_t>& amm, size_t nb) {
    MapaPanel m;
    if (amm.size() < 32 || UPanel(amm,16) != poses.size() || !m.Vincular(amo, amm, nb, true)) return false;
    BocaPanel b;
    for (size_t j = 0; j < nb; ++j) if (m.pista[j] >= 0) b.huesos.push_back(j);
    for (uint32_t k = 0; k < poses.size(); ++k) {
      auto a = ps2::LeerAnim(amm, k, UPanel(amm,24));
      if (!a) return false;
      for (size_t j : b.huesos) {
        const auto& g = a.ang[size_t(m.pista[j])];
        if (g.empty()) return false;
        b.poses[k].push_back(GiroClavePanel(g.front()));
      }
    }
    *this = std::move(b);
    return true;
  }
  void Aplicar(TiempoPanel& e, std::vector<ps2::M34>& local, float t) const {
    if (huesos.empty() || (e.boca < 0 && e.labios.empty())) return;
    const int pose = std::clamp(e.boca,0,11);
    if (e.labios.size() != huesos.size() || t < e.ultima_boca) {
      e.labios = poses[0];
      e.ultima_boca = t - 1.f/60.f;
      e.variante = 0;
    }
    // Equivalente a una mezcla 0.6/0.75 por cuadro nominal. Un repintado
    // con el mismo tiempo no vuelve a aplicar el avance de los labios.
    const float dt = std::max(0.f, t - e.ultima_boca);
    const float k = 1.f - std::pow(e.variante == pose/6 ? .4f : .25f, dt*60.f);
    if (dt > 0) e.variante = pose/6;
    e.ultima_boca = t;
    for (size_t i = 0; i < huesos.size(); ++i) {
      if (dt > 0) e.labios[i] = SlerpPanel(e.labios[i], poses[size_t(pose)][i], k);
      auto& l = local[huesos[i]];
      l = MatrizPanel({e.labios[i], {l.m[3], l.m[7], l.m[11]}});
    }
  }
};
bool PrepararClipPanel(ps2::Anim& a, const MapaPanel& mapa) {
  if (!a || a.cuadros > 65535 || a.pos.size() != a.ang.size() || mapa.cabeza < 0) return false;
  size_t giros = 0;
  for (int p : mapa.pista) {
    if (p < 0) continue;
    if (size_t(p) >= a.ang.size()) return false;
    const auto& g = a.ang[size_t(p)];
    if (!g.empty()) ++giros;
    auto antes = [](const auto& x, const auto& y) { return x[0] < y[0]; };
    const auto& v = a.pos[size_t(p)];
    if (!std::is_sorted(g.begin(), g.end(), antes) || !std::is_sorted(v.begin(), v.end(), antes)) return false;
    for (const auto& k : v) for (float x : k) if (!std::isfinite(x)) return false;
  }
  if (!giros) return false;
  // FRZ, 821/10: ambos huesos del pie se invierten durante UNA clave y
  // vuelven inmediatamente. Eliminar solo esos impulsos en la copia local.
  auto afinidad = [](auto a, auto b) {
    float d = 0;
    for (size_t j = 0; j < 4; ++j) d += a[j] * b[j];
    return std::abs(d);
  };
  for (auto& g : a.ang) {
    for (size_t j = 1; j + 1 < g.size(); ++j) {
      if (g[j-1][0]+1 != g[j][0] || g[j][0]+1 != g[j+1][0]) continue;
      const auto q = GiroClavePanel(g[j]), antes = GiroClavePanel(g[j-1]);
      if (afinidad(antes,q) > .05f) continue;
      const auto despues = GiroClavePanel(g[j+1]);
      if (afinidad(q,despues) < .05f && afinidad(antes,despues) > .999f)
        g.erase(g.begin() + j);
    }
  }
  return true;
}
std::vector<ps2::M34> PosePanel(const ps2::Esqueleto& esq, const MapaPanel& mapa, const ps2::Anim& a,
                                  TiempoPanel& estado, float segundos, float t) {
  auto local = esq.local;
  estado.actual.resize(local.size());
  // Dos extremos fijos durante el cruce. Una meta que rota mientras se
  // mezcla puede cruzar los 180 grados y cambiar de arco en pleno gesto.
  const bool cruce = estado.anterior.size() == local.size() && t - estado.inicio < .1f;
  const float cuadro = cruce && segundos > 0.f ? 6.f : segundos * 60.f;
  for (size_t i = 0; i < local.size(); ++i) {
    if (mapa.pista[i] < 0) continue;
    const size_t j = size_t(mapa.pista[i]);
    if (a.ang[j].empty() && a.pos[j].empty()) continue;
    const auto& m = esq.local[i].m;
    const EjePanel base{{1,0,0,0}, {m[3],m[7],m[11]}};
    const auto p = estado.Aplicar(i, MuestrearPanel(a, j, base, cuadro), t);
    if (!a.ang[j].empty()) local[i] = MatrizPanel(p);
    else for (int k = 0; k < 3; ++k) local[i].m[4*k+3] = p.pos[size_t(k)];
  }
  return local;
}
// El camino HD de nave acepta un numero de clip y segundos, sin acceso
// a sus ejes. Este camino optativo usa los modelos y texturas de la ISO.
// Si falta la pareja AMO/AMM o la camara se conserva el dibujante HD.
// Los cuatro bancos de Super Bu absorbido usan un AMB de transformación.
// En ellos el primer hijo es AMM y el par AMO/AMT ocupa los índices 1 y 2.
int BancoAbsorbidoPanel(int id) {
  switch (id) {
    case 50: return 803;  // BCL
    case 51: return 805;  // BFR
    case 48: return 807;  // BGH
    case 47: return 809;  // BGX
    default: return 0;
  }
}
struct ModeloPanel {
  uint64_t gen = 0;
  int id = -1, traje = 0, forma = 0, banco = 0, clip = -1;
  ps2::Modelo modelo, pelo;
  std::vector<ps2::Tex> tx, tx_pelo;
  std::vector<uint8_t> amm;
  MapaPanel mapa;
  BocaPanel boca;
  ps2::Anim anim;
  bool listo = false;
  void Retirar() {
    std::vector<Tex> viejas;
    for (auto* lista : {&tx, &tx_pelo})
      for (auto& x : *lista) viejas.push_back({std::move(x.t), x.w, x.h});
    Diferir(std::move(viejas));
    *this = ModeloPanel{};
  }
  bool Cargar() {
    const auto& elf = dbz3::pasarela::nave::ElfB2();
    if (id < 0 || traje < 0 || traje > 8 || banco < 801 || banco > 848) return false;
    const bool absorbido = banco == BancoAbsorbidoPanel(id) && traje == 0;
    if (id > 40 && !absorbido) return false;
    const size_t r = 0x2895C0 + size_t(id) * 0x2C8;
    if (r + 0x2C8 > elf.size()) return false;
    const int nc = int(UPanel(elf,r+0x30) & 65535), nh = int(UPanel(elf,r+0x32) & 65535);
    if (!absorbido && (!nc || forma < 0 || forma >= nc || traje*nc + forma >= 40 || traje*nh >= 40)) return false;
    const auto cuerpo = absorbido ? uint32_t(97 + banco - 803) : UPanel(elf,r+0x74+4*size_t(traje*nc+forma));
    const auto cabeza = UPanel(elf,r+0x114+4*size_t(traje*nh));
    AfsPs2 cmn;
    if (!cuerpo || !cmn.Abrir(g_iso_b2.empty() ? BuscarJuego("budokai 2") : std::filesystem::path(g_iso_b2), "DATA_CMN.AFS")) return false;
    const auto amb = cmn.Entrada(cuerpo), amo = HijoAmb(amb, absorbido ? 1 : 0);
    amm = cmn.Entrada(uint32_t(banco));
    modelo = ps2::CargarSuelto(amo, HijoAmb(amb, absorbido ? 2 : 1), true, true, true);
    if (!modelo.malla || !modelo.esq || !mapa.Vincular(amo, amm, modelo.esq->padre.size())) return false;
    if (absorbido) {
      boca.Cargar(amo, HijoAmb(amb, 6), modelo.esq->padre.size());
    } else {
      for (size_t k = 0; k < 9; ++k) {
        const uint32_t entrada = UPanel(elf, r + 0x1B8 + 4*k);
        if (!entrada || entrada == 0xFFFFFFFFu) break;
        if (boca.Cargar(amo, HijoAmb(cmn.Entrada(entrada), 1), modelo.esq->padre.size())) break;
      }
    }
    tx = ps2::Texturas(modelo);
    if (!absorbido && int8_t(elf[r+0x25B]) >= 0 && nh && cabeza) {
      const auto ac = cmn.Entrada(cabeza);
      pelo = ps2::CargarSuelto(HijoAmb(ac, 0), HijoAmb(ac, 1), true, true, true);
      if (!pelo.esq || !pelo.esq->crudo) return false;
      tx_pelo = ps2::Texturas(pelo);
      if (tx_pelo.empty()) return false;
    }
    return !tx.empty();
  }
};
bool CamaraPanel(const float* cb, ps2::Camara& cam) {
  if (!cb || !(cb[6] > 0 && cb[6] < 3.14159265f) || !(cb[9] > 0)) return false;
  for (int i = 0; i < 14; ++i) if (!std::isfinite(cb[i])) return false;
  const float x = cb[3]-cb[0], y = cb[4]-cb[1], z = cb[5]-cb[2];
  const float n = std::hypot(x,y,z), h = std::hypot(x,z);
  if (!(h > 1.e-5f) || !std::isfinite(n)) return false;
  const float ejes[3][3] = {{-z/h,0,x/h},{-(x/h)*(y/n),h/n,-(z/h)*(y/n)},{-x/n,-y/n,-z/n}};
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) cam.m[4*j+i] = ejes[i][j];
    cam.m[12+i] = -(cb[0]*ejes[i][0]+cb[1]*ejes[i][1]+cb[2]*ejes[i][2]);
  }
  cam.m[15] = 1;
  cam.c = {cb[7],cb[8]};
  cam.h = {cb[9],cb[9]};
  cam.fov = cb[6];
  cam.ok = true;
  return true;
}
bool DibPanelAmo(ImDrawList* dl, int lado, int id, int traje, int forma, int banco, int clip,
                 float segundos, float t, const float* cb, TiempoPanel& estado) {
  if (!REXCVAR_GET(dbz3_b2_panel_amo)) return false;
  ps2::Camara cam;
  if (!CamaraPanel(cb, cam)) return false;
  static ModeloPanel actores[2];
  auto& m = actores[lado];
  if (m.gen != g_cache_iso_gen || id != m.id || traje != m.traje || forma != m.forma || banco != m.banco) {
    m.Retirar();
    m.gen = g_cache_iso_gen;
    m.id = id; m.traje = traje; m.forma = forma; m.banco = banco;
    estado.anterior.clear();
    estado.actual.clear();
    estado.labios.clear();
    m.listo = m.Cargar();
  }
  if (!m.listo) return false;
  if (m.clip != clip) {
    const uint32_t n = UPanel(m.amm, 16);
    if (clip < 0 || uint32_t(clip) >= n) return false;
    auto anim = ps2::LeerAnim(m.amm, uint32_t(clip), UPanel(m.amm,24));
    if (!PrepararClipPanel(anim, m.mapa)) return false;
    m.anim = std::move(anim);
    m.clip = clip;
  }
  const auto& esq = *m.modelo.esq;
  auto local = PosePanel(esq, m.mapa, m.anim, estado, segundos, t);
  m.boca.Aplicar(estado, local, t);
  ps2::Malla pose;
  ps2::PosarMatrices(esq, local, true, pose);
  if (!pose) return false;
  ps2::Escena escena;
  escena.Empezar();
  ps2::Escena::Toon toon;
  toon.borde = .045f;
  const ps2::V3 pos{cb[13],cb[11],0};
  escena.Poner(cam, pose, m.tx, pos, cb[12], cb[10], toon);
  if (m.pelo.esq) {
    for (size_t i = 0; i < local.size(); ++i)
      if (esq.padre[i] >= 0) local[i] = local[size_t(esq.padre[i])] * local[i];
    const auto& w = local[size_t(m.mapa.cabeza)];
    ps2::Malla pelo = m.pelo.esq->crudo;
    for (auto& tr : pelo.tris) {
      for (int j = 0; j < 3; ++j) {
        tr.p[j] = w.por(tr.p[j]);
        tr.p[j].x -= esq.centro.x;
        tr.p[j].z -= esq.centro.z;
        tr.n[j] = w.gira(tr.n[j]);
      }
      if (id == 0 && tr.tex == 2) { tr.con_color = false; for (auto& col : tr.col) col = IM_COL32_WHITE; }
    }
    escena.Poner(cam, pelo, m.tx_pelo, pos, cb[12], cb[10], toon);
  }
  escena.Pintar(dl);
  return true;
}

struct Pose {
  float px, py, ex, ey, al;
};
Pose PoseDe(const Datos::Sprite& sp, float c);
void AyudaEscena(ImDrawList* dl, const S::Area& a, bool comic);
void AyudaMensajeM(ImDrawList* dl, const S::Area& a);
void DibDende(ImDrawList* dl, const Lienzo& L, float t, int condicion = 0);
// FUN_001E7760 usa un color inicial que desaparece (1), otro que
// permanece (0 + 0x147), o un pulso al tomar la palabra (2).
std::array<float,4> TinteActorB2(const RepartoSpx& reparto, int lado, const RelojFrase& reloj, float luz_desde) {
  const LuzSpx* cambio = nullptr;
  for (const auto& k : reparto.luces) {
    if (k.t > reloj.Ordenes()) break;
    if (k.lado == lado && (!cambio || k.t != cambio->t || cambio->modo != 0)) cambio = &k;
  }
  if (!cambio) return {};
  const auto& c = *cambio;
  if (reloj.ahora < luz_desde) return {};
  const float inicio = std::max(luz_desde, float(c.t));
  float u = c.duracion > 0 ? std::max(0.f, (reloj.ahora - inicio) / c.duracion) : 1.f;
  if (c.modo == 1) u = 1.f - u;
  if (c.modo == 2) u = std::min(u, 2.f - u);
  // El fundido termina en el nivel pedido. La escucha se queda en 0.6
  // (RAM de P323, campo 120), aunque se deje el texto en pantalla.
  return {c.rgb[0],c.rgb[1],c.rgb[2],std::clamp(u, 0.f, 1.f) * std::clamp(c.nivel, 0.f, 1.f)};
}
std::array<int, 4> ModeloHDPanel(const ActorSpx& a) {
  int cuerpo = 0, pj = a.pj;
  FormaRegistroB2(a.pj, a.forma, cuerpo, pj);
  const int b3 = B2aB3(a.pj);
  int forma = pj == 34 ? 4 : FormaTableroB3Impl(b3, a.forma > 0 ? a.forma : -1);
  int traje = a.traje;
  if (BancoAbsorbidoPanel(a.pj)) {
    const int extra = TrajeAbsorcionB2(a.pj);
    if (extra >= 0) traje = extra;
    else if (a.pj == 47 || a.pj == 48) forma = a.pj == 47 ? 2 : 3;
  }
  return {b3, traje, forma, cuerpo};
}
std::array<int, 2> ManosPanel(const RepartoSpx& reparto, int lado, float cuadro) {
  std::array<int, 2> manos{};
  for (const auto& v : reparto.partes) {
    if (v[0] > cuadro) break;
    if (v[1] == lado && (v[2] == 10 || v[2] == 11)) manos[v[2] - 10] = v[3];
  }
  return manos;
}
bool PendientePanel(const RepartoSpx& reparto, int inicio) {
  const auto& actores = reparto.actor;
  if (!g_b2_pal || !REXCVAR_GET(dbz3_b2_panel_prefijo) || REXCVAR_GET(dbz3_b2_panel_amo) ||
      actores[0].pj < 0 || actores[1].pj < 0) return false;
  bool pendiente = false;
  for (int lado = 0; lado < 2; ++lado) {
    const auto [b3, traje, forma, cuerpo] = ModeloHDPanel(actores[lado]);
    pendiente |= dbz3::pasarela::nave::ModeloPendientePanelB2(b3, traje, forma, ManosPanel(reparto, lado, float(inicio)));
  }
  return pendiente;
}
void ActoresPanelB2(ImDrawList* dl, Escena& e, const RelojFrase& reloj, float t, ImVec2 lo, float ls) {
  // 0x691490 y 0x691540 en SLES. El primer banco recorre #AMC 1
  // y fija 2. Solo entonces arranca el otro en 0. No adelantar el
  // fundido mientras el segundo actor aun no tiene camara activa.
  const auto& entrada = CamaraDeBancoB2(e.actores[0], 1, &e.bancos_panel);
  const int listo = e.reparto.actor[0].t_camara;
  const bool anima = entrada.ok && entrada.duracion > 0 && listo >= e.t_inicio;
  const float paso = 1.2f;
  const float inicio_cam = e.t_inicio + paso * std::floor((listo-e.t_inicio)/paso);
  const float fin_cam = anima ? inicio_cam + paso * std::ceil(entrada.duracion/paso) : 0.f;
  const float luz_desde = anima ? fin_cam + paso : 0.f;
  for (int lado = 0; lado < 2; ++lado) {
    const auto& a = e.reparto.actor[size_t(lado)];
    if (a.pj < 0 || size_t(lado) >= e.actores.size()) continue;
    const int banco = e.actores[size_t(lado)];
    int orden = -1;
    for (size_t j = 0; j < e.cuerpos.size(); ++j) {
      const auto& c = e.cuerpos[j];
      if (c[4] != lado || c[3] != 0) continue;
      if (e.t_cuerpo[j] > reloj.Ordenes() && orden >= 0) break;
      orden = int(j);
      if (e.t_cuerpo[j] > reloj.Ordenes()) break;
    }
    if (orden < 0 || banco <= 0 || a.camara != banco - 1) continue;
    const auto& c = e.cuerpos[size_t(orden)];
    const int inicio = e.t_cuerpo[size_t(orden)];
    // El segundo actor debuta con la luz 0x146. En el campo anterior
    // aun no hay tinte y se veria un destello del traje a todo color.
    const bool visible = reloj.ahora >= inicio && (!lado || reloj.ahora >= luz_desde);
    const float t0 = e.t0 + std::max(0.f, inicio - reloj.inicio) / 60.f;
    const float tiempo = visible ? e.panel[lado].Segundos(orden, t, t0, c[1] == 1) : 0.f;
    const auto [b3, traje, forma, cuerpo] = ModeloHDPanel(a);
    const auto [izq, der] = ManosPanel(e.reparto, lado, reloj.Ordenes());
    const auto& cam = CamaraDeBancoB2(banco, lado ? 0 : 2, &e.bancos_panel);
    if (!cam.ok) continue;
    // Se conservan las correcciones de anclaje B2 -> B3 HD de la
    // adaptacion existente solo en sus modelos. El centro viene de 0x171.
    const bool g = a.pj == 0, sai = a.pj == kSaibaman;
    float cb[14] = {cam.ojo[0],cam.ojo[1],cam.ojo[2],cam.obj[0],cam.obj[1],cam.obj[2],
        cam.fov,lo.x + (320.f+a.x)*ls,lo.y + (224.f+a.y)*ls,224.f*ls,1.f,
        g ? -1.20f : sai ? -.12f : 0.f, g ? -.25f : 0.f, g ? .25f : sai ? -.05f : 0.f};
    if (anima && !lado && reloj.ahora < fin_cam) {
      entrada.Muestrear(reloj.ahora-inicio_cam,cb);
      cb[6] = entrada.fov;
    }
    ps2::Camara vista;
    if (!CamaraPanel(cb,vista)) continue;
    const int v0 = dl->VtxBuffer.Size;
    const bool ok = dbz3::pasarela::nave::ActorPanelB2(visible ? dl : nullptr,vista,a.pj,a.traje,cuerpo,
        b3,traje,forma,izq,der,banco,c[2],tiempo,cb,TinteActorB2(e.reparto,lado,reloj,luz_desde),e.bancos_panel);
    if (std::getenv("DBZ3_TEST_B2_ORDENES")) {
      static int ultimo[2] = {-1,-1};
      const int marca = 100000 * e.numero + 100 * orden + (dl->VtxBuffer.Size > v0 ? 2 : ok ? 1 : 0);
      if (ultimo[lado] != marca) {
        ultimo[lado] = marca;
        REXLOG_INFO("dbz3 B2 panel P{} lado {} B2 {} traje {} forma {} B3 {} traje {} forma {} AMM {} clip {} AMC {} vertices {}",
                    e.numero,lado,a.pj,a.traje,a.forma,b3,traje,forma,banco,c[2],a.camara,dl->VtxBuffer.Size-v0);
      }
    }
  }
}

void DibEscena(ImDrawList* dl, const S::Area& a, float t, uint16_t& pressed, bool solo_dibujo = false,
               const Lienzo* dende = nullptr) {
  if (!g_esc.abierta) return;
  Escena& e = g_esc;
  const ImVec2 W = ImGui::GetIO().DisplaySize;
  // Voz de la linea (builtin 0x159 del #SPX, ADX_US.AFS): una vez por linea, cortando la anterior.
  // DS43: se apunta cuanto dura de verdad (cabecera del ADX) para que la espera de la linea acabe con la voz, como 0x84.
  // El pase diferido usa el mismo tiempo. Reanudar una sola vez, en
  // la siguiente actualizacion, sin consumir el marco durante la carga.
  if (!solo_dibujo && e.iniciar_panel) {
    e.iniciar_panel = false;
    if (e.paso == 0 && e.salida < 0) e.t0 = t;
  }
  const float desde = std::max(0.f, t - e.t0);
  const RelojFrase reloj(e, desde);
  if (!solo_dibujo && reloj.Voz() && e.paso < e.voces.size() && e.voz_paso != int(e.paso) && e.voces[e.paso] > 0 && !g_iso_b2.empty()) {
    e.voz_paso = int(e.paso);
    e.voz_inicio = t;
    const float vol = VolumenB2(false, 0.9f);
    dbz3::pasarela::CallarAdxPs2();
    dbz3::pasarela::OirAdxPs2(g_iso_b2, "ADX_US.AFS", e.voces[e.paso], std::getenv("DBZ3_TEST_MUSICA") ? 0.001f : vol);
    e.voz_fin = float(FramesVozAdx(e.voces[e.paso], IsoB2())) / 60.0f;
    if (std::getenv("DBZ3_TEST_B2_ORDENES"))
      REXLOG_INFO("dbz3 tablero b2: voz escena {} linea {}: ADX_US {} ({:.2f} s)", e.numero, int(e.paso), e.voces[e.paso], e.voz_fin);
  }
  const bool continuo = REXCVAR_GET(dbz3_b2_panel_continuo) || REXCVAR_GET(dbz3_b2_panel_amo);

  // El tablero traducido tiene su pase z=64. Aqui se actualiza la escena una
  // sola vez; su dibujo se difiere al pase 65 para que aquel no la tape.
  if (solo_dibujo || !e.comic || !dbz3::iwtrad::ActivoB2()) {
  // lienzo de 640x448 del original, centrado en el area
  const float ls = std::min(1200.0f / 640.0f, 900.0f / 448.0f) * a.s;
  const ImVec2 lo(a.p0.x + (1200.0f * a.s - 640.0f * ls) * 0.5f, a.p0.y + (900.0f * a.s - 448.0f * ls) * 0.5f);
  auto P = [&](float x, float y) { return ImVec2(lo.x + x * ls, lo.y + y * ls); };
  auto img = [&](int j, float x, float y, float w, float h, ImU32 col = IM_COL32_WHITE) {
    if (j < 0 || j >= int(e.img.size()) || !e.img[size_t(j)]) return;
    dl->AddImage(e.img[size_t(j)].id(), P(x, y), P(x + w, y + h), ImVec2(0, 0), ImVec2(1, 1), col);
  };
  const float alfa = std::clamp(desde * 2.0f, 0.0f, 1.0f);
  const ImU32 blanco = IM_COL32(255, 255, 255, int(255 * alfa));
  if (e.teatro && e.numero == 155 && e.img.size() >= 18 && g_d.intro_ama.size() >= 32) {
    // La intro del Mundo Dragon es la pantalla 5 del original (FUN_002a5f10/5fb0, b2.c:247462-247490): 32 objetos del #AMA
    // CMN 396 con las texturas de DATA_<idioma> 155, cada uno con su reloj (FUN_002a53b0/002a4a30, b2.c:246902-247160).
    // Guion (FUN_002a5c00 -> 5840 -> 5730 -> 55b0 -> 5490, b2.c:247184-247420): barras, postes y logo desde el cuadro 0;
    // a los 110 fondo 16, Shenron 17, Bola 8 y texto 26; las otras 6 Bolas a 154/186/215/250/288/310 (todo lo del primer
    // tramo muere a los 1200); mapa 19 + texto 29 (tramo de 600), Goku 23/nube 24/estela 25 + texto 30 (800), retrato 21
    // + texto 31 (600) y al tablero. Las Bolas 10-15 y los textos 29-31 llevan la imagen y el sitio de su objeto y el
    // color/alfa de la animacion 8 / 26 (las ramas fijas de FUN_002a4a30). Orden de dibujo: z de la lista A (+0x18).
    struct Obj { int k, ini, fin, anim; };
    static const Obj kObjs[] = {{16, 111, 1 << 20, 16}, {17, 111, 1 << 20, 17}, {19, 1211, 1 << 20, 19}, {25, 1811, 1 << 20, 25},
                                {24, 1811, 1 << 20, 24}, {23, 1811, 1 << 20, 23}, {0, 0, 1 << 20, 0}, {1, 0, 1 << 20, 1},
                                {2, 0, 1 << 20, 2}, {3, 0, 1 << 20, 3}, {4, 0, 1 << 20, 4}, {6, 0, 1 << 20, 6},
                                {8, 111, 1200, 8}, {10, 155, 1200, 8}, {11, 187, 1200, 8}, {12, 216, 1200, 8},
                                {13, 251, 1200, 8}, {14, 289, 1200, 8}, {15, 311, 1200, 8}, {21, 2611, 1 << 20, 21},
                                {26, 111, 1200, 26}, {29, 1211, 1800, 26}, {30, 1811, 2600, 26}, {31, 2611, 1 << 20, 26}};
    const auto& ia = g_d.intro_ama;
    const float c = desde * 60.0f;
    dl->AddRectFilled(ImVec2(0, 0), W, IM_COL32(0, 0, 0, 255));   // pantalla propia: lo que no pinta ningun objeto es negro
    Lienzo L;
    L.o = lo;
    L.s = ls;
    for (const Obj& o : kObjs) {
      if (c < float(o.ini) || c >= float(o.fin)) continue;
      const Datos::Sprite &sp = ia[size_t(o.k)], &an = ia[size_t(o.anim)];
      const float cl = std::min(c - float(o.ini), std::max(0.0f, an.dur - 1.0f));   // estado 2: se queda en dur - 1
      // color de la lista B de la animacion, lineal entre claves; recorte (textura/uv) del objeto, por pasos
      ImVec4 col(1, 1, 1, 1);
      for (size_t q = 0; q < an.recortes.size(); ++q) {
        const auto& r0 = an.recortes[q];
        col = ImVec4(r0.r, r0.g, r0.b, r0.a);
        if (q + 1 < an.recortes.size() && cl < an.recortes[q + 1].cuadro) {
          const auto& r1 = an.recortes[q + 1];
          const float f = r1.cuadro > r0.cuadro ? std::clamp((cl - r0.cuadro) / (r1.cuadro - r0.cuadro), 0.0f, 1.0f) : 1.0f;
          col = ImVec4(r0.r + (r1.r - r0.r) * f, r0.g + (r1.g - r0.g) * f, r0.b + (r1.b - r0.b) * f, r0.a + (r1.a - r0.a) * f);
          break;
        }
      }
      const ImU32 c32 = ImGui::ColorConvertFloat4ToU32(ImVec4(std::clamp(col.x, 0.0f, 1.0f), std::clamp(col.y, 0.0f, 1.0f),
                                                              std::clamp(col.z, 0.0f, 1.0f), std::clamp(col.w, 0.0f, 1.0f)));
      const Pose po = PoseDe(sp, o.k == o.anim ? cl : -1.0f);
      const ImVec2 p0 = L.P(po.px + sp.x0 * po.ex, po.py + sp.y0 * po.ey), p1 = L.P(po.px + sp.x1 * po.ex, po.py + sp.y1 * po.ey);
      const Datos::Sprite::Recorte* rec = nullptr;
      for (const auto& r : sp.recortes) {
        if (rec && r.cuadro > (o.k == o.anim ? cl : 0.0f)) break;
        rec = &r;
      }
      if (!rec || rec->tex < 0 || rec->tex >= int(e.img.size())) {
        dl->AddRectFilled(p0, p1, c32);   // objeto sin textura (16): rectangulo de su color
        continue;
      }
      const Tex& x = e.img[size_t(rec->tex)];
      if (x) dl->AddImage(x.id(), p0, p1, ImVec2(rec->u0 / x.w, rec->v0 / x.h), ImVec2(rec->u1 / x.w, rec->v1 / x.h), c32);
    }
  } else if (e.comic) {
    static const int kCeldas = std::getenv("DBZ3_TEST_B2_CELDAS") ? std::atoi(std::getenv("DBZ3_TEST_B2_CELDAS")) : 0;   // 1 = marco (bloque 0), 2 = caja (bloque 1)
    const bool panel_nativo = PanelNativoPrueba();
    if (std::getenv("DBZ3_TEST_B2_PANEL_LOG")) {
      static float ultimo = -10;
      if (t - ultimo > 1.0f) {
        ultimo = t;
        const int cas = g_pend_r >= 0 && g_pend_r < int(g_f.size()) ? g_f[size_t(g_pend_r)].casilla : 0;
        const Casilla& cr = g_d.casillas[size_t(cas)];
        REXLOG_INFO("dbz3 tablero b2: panel {}: camara ({:.3f},{:.3f}), rival casilla {} ({:.3f},{:.3f})", e.numero,
                    g_cam_x - 320.0f, g_cam_y - 224.0f, cas, cr.x, cr.y);
      }
    }
    // A2c: panel comico de las ventanas P/T (medido sobre original_fase9_p2.png, lienzo 640x448): fondo CMN 793 #3 (tablon con
    // llama y recuadro morado, hueco transparente), logo verde 793 #1, el tablero en el recuadro con la pieza del contacto en su
    // centro, emblema 791 #0 con la cabeza del que habla (CMN 1196), logo 791 #2, nubes 791 #4, caja blanca 791 #3, ":Next".
    // DS23: las P llevan a Goku y al rival en 3D. Los cuerpos son los de la tabla de personajes de B2 (CMN 74-317,
    // los #AMB del registro del ELF) dibujados con el modelo de B3 y animados con su banco de historia (#AMM 801-848);
    // cada rival usa su #AMC (banco - 1) (ver el bloque e.bustos).
    // sol-A: el fondo conserva la camara 2D del tablero, SIN otro zoom/centrado. Medido con PCSX2/PINE en P2:
    // IV (0;108,573), IX (372,652;47,052), lienzo 640x448; FUN_0023B900 resta esa camara a mapa/adornos.
    // El 1,25 anterior confundia el tamano de la figura 3D del dialogo con el del mapa y desplazaba todo el terreno.
    if (std::getenv("DBZ3_TEST_B2_PANEL_ZOOM_VIEJO")) {   // sonnetB2: el zoom 1,25 y el desplazamiento no existen en el original (camara 2D sin zoom, medido con PINE)
      const ImVec2 mover = g_foco_ok ? ImVec2(P(405, 158).x - g_foco_scr.x, P(405, 158).y - g_foco_scr.y) : ImVec2(85.0f * ls, -66.0f * ls);
      const ImVec2 fo = g_foco_ok ? g_foco_scr : ImVec2(P(320, 224).x, P(320, 224).y), fc(fo.x + mover.x, fo.y + mover.y);
      constexpr float kZoomPanel = 1.25f;
      for (int i = g_v_ini; i < dl->VtxBuffer.Size; ++i) {
        dl->VtxBuffer[i].pos.x = fc.x + (dl->VtxBuffer[i].pos.x - fo.x) * kZoomPanel;
        dl->VtxBuffer[i].pos.y = fc.y + (dl->VtxBuffer[i].pos.y - fo.y) * kZoomPanel;
      }
    }
    auto tx = [&](int ent, int j, float x0, float y0, float x1, float y1, ImU32 col = IM_COL32_WHITE) {
      if (const ImTextureID id = CmnTex(ent, j)) dl->AddImage(id, P(x0, y0), P(x1, y1), ImVec2(0, 0), ImVec2(1, 1), col);
    };
    // El lienzo del comic va centrado y en 4:3; en ventana 16:9 quedaban los laterales mostrando el tablero. El original
    // tiene la madera de 793 #3 a TODA la pantalla (medido en su frame sin texto del contacto de la fase II), asi que se
    // pinta su color de madera SOLO fuera del lienzo (el hueco del recuadro tiene que seguir mostrando el tablero).
    {
      const ImVec2 c0 = P(0, 0), c1 = P(640, 448);
      // Los laterales de la ventana son la misma madera del panel nativo CMN 793 #3 (640x448), no un color plano: se
      // muestrea una zona de tablon opaca del propio recurso (x 32-96, y 56-120; comprobado sin alfa) y se estira al
      // hueco. El centro lo tapa despues el panel completo, en su sitio.
      ImVec2 tam;
      const ImTextureID madera = CmnTex(793, 3, &tam);
      if (madera && tam.x == 640 && tam.y == 448 && ls > 0 && REXCVAR_GET(dbz3_tablero_hd)) {
        // Madera opaca, sin marco ni hueco. Repetir la veta a escala del lienzo.
        auto lateral = [&](float x0, float x1) {
          for (float x = x0; x < x1; x += 144 * ls) {
            const float dx = std::min(144.f, (x1 - x) / ls);
            for (int y = 0; y < 448; y += 112)
              dl->AddImage(madera, ImVec2(x, P(0, y).y), ImVec2(x + dx * ls, P(0, y + 112).y),
                           ImVec2(16 / tam.x, 40 / tam.y), ImVec2((16 + dx) / tam.x, 152 / tam.y));
          }
        };
        lateral(0, c0.x);
        lateral(c1.x, W.x);
      } else if (madera && tam.x > 0 && tam.y > 0) {
        const ImVec2 u0(32.0f / tam.x, 56.0f / tam.y), u1(96.0f / tam.x, 120.0f / tam.y);
        if (c0.x > 0) dl->AddImage(madera, ImVec2(0, 0), ImVec2(c0.x, W.y), u0, u1);
        if (c1.x < W.x) dl->AddImage(madera, ImVec2(c1.x, 0), W, u0, u1);
        if (c0.y > 0) dl->AddImage(madera, ImVec2(c0.x, 0), ImVec2(c1.x, c0.y), u0, u1);
        if (c1.y < W.y) dl->AddImage(madera, ImVec2(c0.x, c1.y), ImVec2(c1.x, W.y), u0, u1);
      } else {
        const ImU32 color = IM_COL32(185, 160, 95, 255);
        if (c0.x > 0) dl->AddRectFilled(ImVec2(0, 0), ImVec2(c0.x, W.y), color);
        if (c1.x < W.x) dl->AddRectFilled(ImVec2(c1.x, 0), W, color);
        if (c0.y > 0) dl->AddRectFilled(ImVec2(c0.x, 0), ImVec2(c1.x, c0.y), color);
        if (c1.y < W.y) dl->AddRectFilled(ImVec2(c0.x, c1.y), ImVec2(c1.x, W.y), color);
      }
    }
    // P: el guion ya trae PP_FIXST (bloque 0: marco/logo) y PP_FIXBX (1: caja) con SU #AMA.
    // DS43 extraia las celdas pero este camino las ignoraba. Se separan para dejar los actores ENTRE ambas capas.
    const bool marco_nativo = (e.frases_pal || ((panel_nativo || (kCeldas & 1)) && (e.bustos || (kCeldas & 4)))) && DibCeldasMpt(dl, e, lo, ls, desde, -1, 0);
    if (!marco_nativo) {
      tx(793, 3, 0, 0, 640, 448);
    }
    static const bool lg_env = std::getenv("DBZ3_TEST_B2_LOGO") != nullptr;
    // sonnetB2: logo medido con ORB original<->port en IV y IX (1087 puntos, transformacion identidad): 9,9 px mas a la izquierda y 9,2 px arriba, 5,8 % mas alto
    float lx0 = -31.9f, ly0 = -10.2f, lx1 = 352.1f, ly1 = 133.5f;
    if (lg_env) { float v[4] = {lx0, ly0, lx1, ly1}; std::sscanf(std::getenv("DBZ3_TEST_B2_LOGO"), "%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3]); lx0 = v[0]; ly0 = v[1]; lx1 = v[2]; ly1 = v[3]; }
    if (!(marco_nativo && (e.frases_pal || (kCeldas & 8)))) tx(793, 1, lx0, ly0, lx1, ly1);   // logo aparte del marco PP_FIXST (con celdas 8: el nativo)
    const bool reparto_pal = reloj.linea && e.bustos && e.actores.size() >= 2 &&
        e.reparto.actor[0].pj >= 0 && e.reparto.actor[1].pj >= 0 &&
        REXCVAR_GET(dbz3_b2_panel_prefijo) && !REXCVAR_GET(dbz3_b2_panel_amo);
    e.panel[0].boca = e.panel[1].boca = -1;
    if (e.bustos && e.amk_ok) {   // R23 BOCA-03: boca de quien habla (0x141 de la linea: clip = linea, actor = a3)
      static int ultimo = -2;
      dbz3::pasarela::nave::BocaB2(-1, -1);
      if (e.paso < e.bocas.size() && (!reloj.linea || reloj.ahora >= reloj.linea->t_boca)) {
        const auto& b = e.bocas[e.paso];
        const int actor = b[4];
        const int banco = actor >= 0 && actor < int(e.actores.size()) ? e.actores[size_t(actor)] : -1;
        const bool goku = banco == 827 || (continuo && actor == 0 && banco < 0);
        const int id = reparto_pal && unsigned(actor) < 2 ? e.reparto.actor[size_t(actor)].pj :
            goku ? 0 : (g_pend_r >= 0 && g_pend_r < int(g_f.size()) ? g_f[size_t(g_pend_r)].c : -1);
        dbz3::anim::apev::boca::Estado st;
        st.id = uint32_t(b[2]) | 0x10000u;
        const bool con_voz = continuo && e.voz_paso == int(e.paso);
        st.cuadro = reloj.linea ? reloj.ahora - reloj.linea->t_boca :
                    std::max(0.f, t - (con_voz ? e.voz_inicio : e.t0)) * 60.f;
        const auto* clip = e.amk.Obtener(uint32_t(b[2]));
        dbz3::anim::apev::boca::Seleccion sel;
        int pose = 0;   // fuera del clip: FUN_001f5d50 con +0x9E4 = -1 -> pose 0
        const bool activa = !reloj.cierre && (!con_voz || e.voz_fin <= 0 || t - e.voz_inicio < e.voz_fin);
        if (activa && clip && !clip->claves.empty() && st.cuadro < float(clip->duracion - 1) &&
            st.Seleccionar(e.amk, 12, sel)) pose = int(sel.pose);
        if (id >= 0 && actor >= 0 && (!continuo || actor < 2)) dbz3::pasarela::nave::BocaB2(id, pose);
        if (continuo && id >= 0 && actor >= 0 && actor < 2) e.panel[goku ? 0 : 1].boca = pose;
        static const bool reg = std::getenv("DBZ3_TEST_B2_BOCA") != nullptr;
        if (reg && pose != ultimo) {
          ultimo = pose;
          REXLOG_INFO("dbz3 boca b2: linea {} actor {} (banco {}) id {} cuadro {:.0f} pose {} (visema {} variante {})", e.paso, actor,
                      banco, id, st.cuadro, pose, pose % 6, pose / 6);
        }
      }
    }
    if (reparto_pal) {
      dl->PushClipRect(P(0, 0), P(640, 448), true);
      ActoresPanelB2(dl, e, reloj, t, lo, ls);
      if (e.preparar_panel) {
        e.preparar_panel = false;
        e.iniciar_panel = e.paso == 0 && reloj.ahora < reloj.linea->t_voz &&
                          !e.t_cuerpo.empty() && reloj.ahora < e.t_cuerpo.front();
        if (std::getenv("DBZ3_TEST_B2_ORDENES"))
          REXLOG_INFO("dbz3 B2 panel P{} bancos anticipados {} inicio pendiente {}",
                      e.numero, e.bancos_panel.size(), int(e.iniciar_panel));
      }
      dl->PopClipRect();
      if (solo_dibujo) dl = ImGui::GetForegroundDrawList();
    } else if (e.bustos && (!reloj.linea || e.t_cuerpo.empty() || reloj.ahora >= e.t_cuerpo.front())) {
      dl->PushClipRect(P(0, 0), P(640, 448), true);
      const int ij = g_pend_j >= 0 && g_pend_j < int(g_f.size()) ? g_f[size_t(g_pend_j)].c : 0;
      const int ir = g_pend_r >= 0 && g_pend_r < int(g_f.size()) ? g_f[size_t(g_pend_r)].c : -1;
      static const float gp = std::getenv("DBZ3_TEST_FIG_GIRO_P") ? float(std::atof(std::getenv("DBZ3_TEST_FIG_GIRO_P"))) : 0.5f;
      (void)ij;
      (void)gp;
      // A1c: Goku y el rival con la CAMARA de B2 (medido en PCSX2, fase IV p2: objetos de camara en 0x691490 / 0x691540): Goku = #AMC
      // 826 clip 2, rival Saibaman = #AMC 843 clip 0 (ojo, objetivo, fov 0,6109); centro de proyeccion = (320, 224) + (-240, 100) y
      // + (100, -10) en el lienzo de 640x448; los modelos van en el mundo a escala 1 (medido: Saibaman en (-0,05, -0,12, 0); Goku (0,25, -0,54, 0) girado -0,25 rad; cuadros: Goku 0 en la
      // 1a linea, Saibaman ~34 y en bucle).
      // DS23: la camara del rival no Saibaman sale de su #AMC (banco de historia - 1), no de la de 843. El banco es el
      // #AMM 801..848 con el prefijo de su cuerpo (A1c); Goku usa el clip 2 de 826 y Saibaman el 0 de 843 (medidos).
      static const float kEsc = std::getenv("DBZ3_TEST_CB_S") ? float(std::atof(std::getenv("DBZ3_TEST_CB_S"))) : 1.0f;
      const float hy = 224.0f * ls;
      const float cg[14] = {-5.377f, 7.024f, 21.458f, -0.046f, 3.923f, -0.328f, 0.6109f, P(80, 324).x, P(80, 324).y, hy, kEsc, -1.20f, -0.25f, 0.25f};
      const float cs[14] = {0.0f, 6.731f, 29.331f, 0.0f, 1.643f, -0.381f, 0.6109f, P(420, 214).x, P(420, 214).y, hy, kEsc, -0.12f, 0.0f, -0.05f};
      // PUL-B2 (B2-P09, solo registro y solo con dbz3_b2_fx_nativo): una linea por figura del panel que no sale con su banco
      static std::set<int> pul_caidas;
      auto pul_cae = [&](int id, const char* por) {
        if (!REXCVAR_GET(dbz3_b2_fx_nativo) || !pul_caidas.insert(id).second) return;
        REXLOG_INFO("dbz3 tablero b2: PUL-B2: figura {} cae al modelo de B2 ({})", id, por);
      };
      // B2-27 (con dbz3_b2_panel_prefijo): clip del cuerpo que el guion pone a cada actor con 0x144 (el ultimo antes de esta
      // linea, banco 0 = el #AMM que cargo 0x151). Sin orden: el clip medido de siempre (Goku 4). Modo 1 = quieto en el
      // cuadro 0 (P323 linea 0: Goku cuadro 0, medido), modo 0 = corre (P366: Goku clip 5 en el cuadro 49 de PAL).
      int modo_g = 0, modo_r = 0;
      int orden[2] = {-1,-1};
      auto clip_cuerpo = [&](int actor, int& modo) {
        int clip = -1;
        if (REXCVAR_GET(dbz3_b2_panel_prefijo))
          for (size_t j = 0; j < e.cuerpos.size(); ++j) {
            const auto& c = e.cuerpos[j];
            const bool vigente = reloj.linea ? e.t_cuerpo[j] <= reloj.Ordenes() : c[0] <= int(e.paso);
            if (c[4] == actor && c[3] == 0 && vigente) {
              orden[actor] = int(j);
              clip = c[2]; modo = c[1];
            }
          }
        return clip;
      };
      auto inicio_actor = [&](int actor) {
        return e.t0 + (reloj.linea && orden[actor] >= 0 ?
            std::max(0.f, e.t_cuerpo[size_t(orden[actor])] - reloj.inicio) / 60.f : 0.f);
      };
      const int clip_g = clip_cuerpo(0, modo_g);
      static int cuadro_diag_panel=0;
      const bool diag_panel=e.numero==366 && dbz3::dibdiag::Elegido("p366",cuadro_diag_panel);
      const int v_goku=diag_panel ? dl->VtxBuffer.Size : 0;
      const bool quieto = clip_g < 0 ? e.paso == 0 : modo_g == 1;
      const float t_g = continuo ? e.panel[0].Segundos(quieto && clip_g < 0 ? -3 : orden[0], t, inicio_actor(0), quieto)
                                 : (quieto ? 0.f : desde);
      if (std::getenv("DBZ3_TEST_GOKU_VIEJO") ||
          (!DibPanelAmo(dl, 0, 0, 0, 0, 827, clip_g >= 0 ? clip_g : 4, t_g, t, cg, e.panel[0]) &&
           !dbz3::pasarela::nave::DibujarFiguraB2(dl, 0, P(80, 610), 420.0f * ls, 0.0f,
              t_g, 0, 827, clip_g >= 0 ? clip_g : 4, cg))) {
        pul_cae(0, "sin el banco 827: tarjeta de antes");
        DibGoku3DTarjeta(dl, P(84, 566), 350.0f * ls, desde, 0.62f);   // sin el banco 827 (otra ISO): la tarjeta de antes
      }
      (void)ij; (void)gp;
      // OPUS-B2T4 B2-27 (con dbz3_b2_panel_prefijo): el cuerpo sale del registro de forma de la pieza (Vegeta forma 3 -> XMVG,
      // personaje 34 = Vegeta de B3 con el control de Babidi, forma 4) y el banco/camara, del actor 1 que carga el guion (0x151).
      int cuerpo_r = 0, pj_r = ir, forma_fig = -1;
      const bool panel_pal = REXCVAR_GET(dbz3_b2_panel_prefijo) && ir >= 0 && ir != kSaibaman;
      if (panel_pal && FormaRegistroB2(ir, g_f[size_t(g_pend_r)].forma_b2, cuerpo_r, pj_r) && pj_r == 34) forma_fig = 4;
      int banco_r = ir == kSaibaman ? 844 : (ir >= 0 ? BancoHistoriaB2(PrefijoCuerpoB2(ir, 0, panel_pal ? cuerpo_r : 0)) : 0);
      if (panel_pal && REXCVAR_GET(dbz3_b2_panel_amo) && BancoAbsorbidoPanel(ir))
        banco_r = BancoAbsorbidoPanel(ir);
      if (panel_pal && e.actores.size() > 1 && e.actores[1] > 0) banco_r = e.actores[1];
      if (panel_pal) {
        static int u_ir = -2, u_f = -2;
        if (u_ir != ir || u_f != g_f[size_t(g_pend_r)].forma_b2) {
          u_ir = ir, u_f = g_f[size_t(g_pend_r)].forma_b2;
          REXLOG_INFO("dbz3 tablero b2: B2-27 panel: rival {} forma {} -> cuerpo {} ({}) personaje {} forma B3 {} banco {}", ir, u_f,
                      cuerpo_r, PrefijoCuerpoB2(ir, 0, cuerpo_r), pj_r, forma_fig, banco_r);
        }
      }
      float cbr[14] = {};
      const float* cam_r = nullptr;
      if (ir >= 0 && ir != kSaibaman && banco_r > 0) {
        const CamB2& cb = CamaraDeBancoB2(banco_r, banco_r == 827 ? 2 : 0);
        if (cb.ok) {
          cbr[0] = cb.ojo[0]; cbr[1] = cb.ojo[1]; cbr[2] = cb.ojo[2];
          cbr[3] = cb.obj[0]; cbr[4] = cb.obj[1]; cbr[5] = cb.obj[2];
          cbr[6] = cb.fov; cbr[7] = P(420, 214).x; cbr[8] = P(420, 214).y; cbr[9] = hy;
          cbr[10] = kEsc; cbr[11] = 0.0f; cbr[12] = 0.0f; cbr[13] = 0.0f;   // sin los ajustes del Saibaman
          cam_r = cbr;
        }
      }
      if (ir >= 0 && ir != kSaibaman && !cam_r) pul_cae(ir, banco_r > 0 ? "banco sin camara" : "sin banco de historia 801-848");
      const int v_rival = dl->VtxBuffer.Size;
      dbz3::pasarela::nave::PonerFormaFiguraB2(forma_fig);
      const int clip_r = ((panel_pal && cam_r) || (reloj.linea && ir == kSaibaman)) ? clip_cuerpo(1, modo_r) : -1;
      {
        static int u_g = -9, u_r = -9;
        if (panel_pal && (u_g != clip_g || u_r != clip_r)) {
          u_g = clip_g, u_r = clip_r;
          REXLOG_INFO("dbz3 tablero b2: B2-27 cuerpo linea {}: Goku clip {} rival clip {} ({} ordenes 0x144)", e.paso, clip_g, clip_r, e.cuerpos.size());
        }
      }
      if (ir >= 0 && !std::getenv("DBZ3_TEST_SIN_FIG_RIVAL")) {
        const int traje = ir == kSaibaman ? g_f[size_t(g_pend_r)].modo : 0;
        const int banco = ir == kSaibaman ? 844 : (cam_r ? banco_r : 0);
        const float* camara = ir == kSaibaman ? cs : cam_r;
        const float tr = continuo ? e.panel[1].Segundos(orden[1], t, inicio_actor(1), modo_r == 1)
                                  : (modo_r == 1 ? 0.f : desde);
        const float tiempo = tr + (clip_r < 0 ? 34.f / 60.f : 0.f);
        if (!DibPanelAmo(dl, 1, ir, traje, cuerpo_r, banco, std::max(0,clip_r), tiempo, t, camara, e.panel[1]))
          dbz3::pasarela::nave::DibujarFiguraB2(dl, ir, P(424,378), 313.f*ls, 0.f, tiempo, traje, banco, std::max(0,clip_r), camara);
      }
      dbz3::pasarela::nave::PonerFormaFiguraB2(-1);
      // sonnetB2: el cuerpo del Saibaman de B2 es ~10 % mas ancho que el de B3 (ORB port->original: x 1,105 en el cuerpo, 1,08 en la cabeza,
      // y 0,99): se ensancha en x alrededor del eje de la figura. Solo el Saibaman (medido); los demas rivales no se tocan.
      {
        static const float sx = std::getenv("DBZ3_TEST_B2_RIVAL_SX") ? float(std::atof(std::getenv("DBZ3_TEST_B2_RIVAL_SX"))) : 1.1f;
        if (ir == kSaibaman && sx != 1.0f) {
          const float cx = P(424, 378).x;
          for (int i = v_rival; i < dl->VtxBuffer.Size; ++i) dl->VtxBuffer[i].pos.x = cx + (dl->VtxBuffer[i].pos.x - cx) * sx;
        }
      }
      dl->PopClipRect();
      if (diag_panel) {
        dbz3::dibdiag::Inicio("p366",cuadro_diag_panel,640,448);
        int n=0;
        auto figura=[&](int actor,int clip,int ini,int fin) {
          dbz3::dibdiag::Caja b;
          for(int i=ini;i<fin;++i) b.punto((dl->VtxBuffer[i].pos.x-lo.x)/ls,(dl->VtxBuffer[i].pos.y-lo.y)/ls);
          const auto caja=fin>ini ? fmt::format("[{},{},{},{}]",b.x0,b.y0,b.x1,b.y1) : "null";
          REXLOG_INFO("DIB1 {{\"id\":{},\"nombre\":\"actor/{}\",\"clip_pedido\":{},\"linea\":{},\"bbox\":{},\"desde_s\":{}}}",n++,actor,clip,e.paso,caja,desde);
        };
        figura(0,clip_g>=0?clip_g:4,v_goku,v_rival);
        if(ir>=0 && !std::getenv("DBZ3_TEST_SIN_FIG_RIVAL")) figura(1,clip_r>=0?clip_r:0,v_rival,dl->VtxBuffer.Size);
        dbz3::dibdiag::Fin(n);
      }
      if (solo_dibujo) dl = ImGui::GetForegroundDrawList();   // caja/texto sobre las tandas 3D
    } else if (!e.bustos && !reloj.linea) {
      tx(791, 4, -4, 361, 60, 401);
      tx(791, 4, 116, 387, 180, 427);
      tx(791, 0, 24, 295, 144, 407);
      int quien = e.paso < e.hablan.size() ? e.hablan[e.paso] : -1;
      if (REXCVAR_GET(dbz3_b2_vineta_retrato_t)) {
        const std::string clave = "retratos_t.T" + std::to_string(e.numero) + ".linea" + std::to_string(e.paso);
        const int medido = int(dbz3::datos::Num("b2_vinetas", clave.c_str(), -1.0));
        if (std::getenv("DBZ3_TEST_B2_ORDENES"))
          REXLOG_INFO("dbz3 tablero b2: retrato T{} linea {}: tabla {} (por defecto {})", e.numero, e.paso, medido, quien);
        if (medido >= 0 && medido < 55) quien = medido;
      }
      // solP4: el dorado IX P2 localiza CMN 1196/0 en (16,265), 137 px
      // tras remuestrear PS2 (correlacion 0,977); el recurso nativo mide 136.
      // Antes se encogia a 120 y se corria 8 px a la derecha (correlacion 0,995 del port).
      if (const ImTextureID cab = CabezaB2(quien)) dl->AddImage(cab, P(16, 265), P(152, 401));
      tx(791, 2, 32, 379, 144, 427);
    }
    // solP4: solo la caja PP_FIXBX, con la pose del guion y su alfa 0,9.
    // No activar el marco experimental completo. No multiplicar de nuevo por
    // 225/255: eso dejaba el papel demasiado transparente (0,79 en vez de 0,9).
    const bool retrato_t = reloj.linea && !e.bustos;
    const int cara = retrato_t && e.paso < e.hablan.size() ? e.hablan[e.paso] : -1;
    const bool caja_nativa = !std::getenv("DBZ3_TEST_B2_CAJA_VIEJA") &&
        DibCeldasMpt(dl, e, lo, ls, desde, cara, retrato_t ? -2 : 1, IM_COL32_WHITE);
    if (reloj.Texto() && (!reloj.linea || caja_nativa)) {
    // sonnetB2: la caja del original esta en y 289-297 (4:3) segun la fase (III 293, IV 289,5, IX 296,5): se usa la media, 4,7 px mas arriba
    if (!caja_nativa) tx(791, 3, 148, 273.3f, 620, 385.3f, IM_COL32(255, 255, 255, 225));
    const Tex& x = e.img[size_t(e.textos[e.paso])];
    if (x) {
      static const float kTxEsc = std::getenv("DBZ3_TEST_B2_TXESC") ? float(std::atof(std::getenv("DBZ3_TEST_B2_TXESC"))) : 1.0f;
      static const float kTxY = std::getenv("DBZ3_TEST_B2_TXY") ? float(std::atof(std::getenv("DBZ3_TEST_B2_TXY"))) : 327.4f;   // original: texto a caja + 58 px (4:3): IV 56,5, IX 59,5
      { static int u_n = -1; static size_t u_p = 99; if (u_n != e.numero || u_p != e.paso) { u_n = e.numero; u_p = e.paso; REXLOG_INFO("dbz3 tablero b2: texto P/T {} paso {}: textura {}x{}", e.numero, e.paso, x.w, x.h); } }
      const float esc = std::min(kTxEsc, std::min(440.0f / x.w, 90.0f / x.h));
      const float tx = reloj.linea && reloj.linea->x >= 0 ? reloj.linea->x : 382.5f;
      const float ty = reloj.linea && reloj.linea->y >= 0 ? reloj.linea->y : kTxY;
      const float opacidad = reloj.linea ? std::clamp(reloj.Tinta() / float(std::max(1,e.txt_fundido)), 0.f, 1.f) : 1.f;
      dl->AddImage(x.id(), P(tx - x.w * esc * .5f, ty - x.h * esc * .5f), P(tx + x.w * esc * .5f, ty + x.h * esc * .5f),
                   ImVec2(0, 0), ImVec2(1, 1), IM_COL32(40, 40, 50, int(255 * opacidad)));
    }
    // ":Next" = la tira nativa DATA_<idioma> 1145 (26, la misma de la tarjeta), 112x32 a su tamano; origen (464;393,5) del
    // lienzo medido por correlacion (0,95) en original_fase4/9_p2. Sin el banco, el dibujo propio de antes.
    if (g_tayuda.size() > 26 && g_tayuda[26]) {
      AyudaConBoton(dl, 26, P(464, 0).x, P(0, 409.5f).y, ls);
    } else {
      S::HelpLine(dl, P(520, 410), 24 * ls, {{"A", T::T("Siguiente", "Next")}});
    }
    }
  } else if (e.teatro) {
    dl->AddRectFilled(ImVec2(0, 0), W, IM_COL32(0, 0, 0, 255));
    const size_t nf = e.fondos.size(), nt = e.textos.size();
    const Tex& f = e.img[size_t(e.fondos[std::min(nf - 1, e.paso * nf / std::max<size_t>(1, nt))])];
    if (f) {
      const float esc = std::min(560.0f / f.w, 300.0f / f.h);
      dl->AddImage(f.id(), P(320 - f.w * esc * 0.5f, 200 - f.h * esc * 0.5f), P(320 + f.w * esc * 0.5f, 200 + f.h * esc * 0.5f),
                   ImVec2(0, 0), ImVec2(1, 1), blanco);
    }
    const Tex& x = e.img[size_t(e.textos[e.paso])];
    if (x) {
      const float esc = std::min(1.0f, std::min(560.0f / x.w, 90.0f / x.h));
      dl->AddImage(x.id(), P(320 - x.w * esc * 0.5f, 390 - x.h * esc * 0.5f), P(320 + x.w * esc * 0.5f, 390 + x.h * esc * 0.5f),
                   ImVec2(0, 0), ImVec2(1, 1), blanco);
    }
  } else {
    // M/P/T: DS43: si el guion dejo celdas montadas (tabla 0x691CB0) se pintan sus patrones con sus texturas, que es lo
    // que hace la tarea FUN_00225130; si no, la maqueta fija de siempre. El texto y la cara siguen con su dibujo medido
    // (la tabla de sprites 0x68ED90 y el gancho 0x281060 del texto quedan [H], ver INFORME DS43).
    const bool ama790 = g_d.mpt_ama.size() > 5 && g_tmpt.size() > 5 && g_tmpt[2] && g_tmpt[3] && g_tmpt[5];
    const int quien = e.paso < e.hablan.size() ? e.hablan[e.paso] : -1;
    const bool celdas = DibCeldasMpt(dl, e, lo, ls, desde, quien);
    if (e.numero == 208 && std::getenv("DBZ3_TEST_B2_M208_ARO") && desde * 60.0f >= 40.0f) {
      static int ultima_ruta = -1;
      if (ultima_ruta != int(celdas)) {
        ultima_ruta = int(celdas);
        REXLOG_INFO("dbz3 M208 G1: celdas={} retrato={}", celdas, quien);
      }
    }
    if (celdas) {
      // fondo liso: el guion pinta su propia franja/velo (patrones 0/5/14/19/25 del #AMA)
    } else if (ama790) {
      DibMptAma(dl, 5, lo, ls, desde * 60.0f, IM_COL32_WHITE);   // franja sombreada del lienzo (AMT791 #5, 640x196)
    } else {
      const float extra = REXCVAR_GET(dbz3_tablero_hd) ? std::max(0.f, lo.x) : 0.f;
      dl->AddRectFilled({lo.x - extra, P(0, 350).y}, {P(640, 448).x + extra, P(640, 448).y}, IM_COL32(64, 40, 120, 235));
      dl->AddRectFilled(P(150, 300), P(625, 398), IM_COL32(244, 244, 244, 250), 14 * ls);
      dl->AddRect(P(150, 300), P(625, 398), IM_COL32(200, 200, 210, 255), 14 * ls, 0, 1.5f * ls);
    }
    // R7: la cara es el retrato de B2 de esa pieza (su ficha, 342+5k #2*indice, de la ISO del jugador). Los bustos propios
    // de las charlas no estan localizados (R7/b2/INFORME.md: ni en DATA_CMN ni en DATA_<idioma> hay un banco de bustos)
    // R7: las cabezas de B2 (CMN 1196: 55 de 136x136, una por ID de personaje de B2: 0 Goku, 9 Raditz, 10 Nappa...)
    // DS43: si el guion pinto la cara (celda del banco T_CHARA) ya esta puesta con su textura; no se dobla.
    if (!celdas) {
      if (const ImTextureID cab = CabezaB2(quien)) {
        // CMN 791 #0: el RGB rojo esta en la CLUT; RGBAQ=0x80808080 en reposo.
        // Usar el mismo lienzo que el retrato; una segunda pasada aditiva no es ALPHA=0x44.
        if (const ImTextureID aro = CmnTex(791, 0)) {
          dl->AddImage(aro, P(15, 294), P(135, 406));
        } else {
          dl->AddCircleFilled(P(75, 350), 64 * ls, IM_COL32(200, 40, 40, 255));
          dl->AddCircle(P(75, 350), 64 * ls, IM_COL32(255, 220, 120, 255), 0, 3 * ls);
        }
        dl->AddImage(cab, P(18, 290), P(132, 404));
      }
    }
    if (!celdas && ama790) {
      // PM-22/Q4 (M001): el orden del original es franja, aro, retrato, nube trasera, LOGO, bocadillo, nube delantera: el logo y las
      // nubes van DELANTE del retrato (comprobado en b2_ref_usuario/ref_06_57.webp). No moverlos detras de la cara.
      const float cuadro = desde * 60.0f;
      if (!std::getenv("DBZ3_TEST_B2_SIN_VELO")) DibMptAma(dl, 0, lo, ls, cuadro, IM_COL32(210, 210, 210, 255));   // velo/modulacion de la nube: RGB 230 -> 190 medido en PCSX2
      DibMptAma(dl, 2, lo, ls, cuadro, IM_COL32_WHITE);   // logo Dragon Ball Z del banco 791, bajo la cara
    }
    // M255: en el margen solo se superpone el degradado. La casilla va
    // delante de el, fuera del retrato y antes de escribir la frase.
    if (dende) DibDende(dl, *dende, t);
    const Tex& x = e.img[size_t(e.textos[e.paso])];
    {   // G1572: una linea por cambio de frase de las M (quien habla y tamano del texto), para capturar la misma frase que el original
      static int u_n = -1; static size_t u_p = 99;
      if (u_n != e.numero || u_p != e.paso) { u_n = e.numero; u_p = e.paso; REXLOG_INFO("dbz3 tablero b2: texto M {} paso {} quien {} textura {}x{}", e.numero, e.paso, quien, int(x.w), int(x.h)); }
    }
    if (reloj.Texto() && (!reloj.linea || celdas) && REXCVAR_GET(dbz3_b2_vineta_texto_pal) && g_b2_pal && e.txt_ok && x) {
      // PEND #4: FUN_0022c5f0 pinta la ranura del texto a 1:1 en su ancla (0x42; bits 0/1 de 0x46 = centrado en x/y)
      // con el RGBA GS de la ranura (0x43, 128 = 1) y, con la bandera 0x80, dos pasadas mas a -1/+1 en Y con alfa x0,25
      // (truncado por 0x138A80). Datos del guion de cada ventana, no medidas de una frase.
      const float x0 = (e.txt_flags & 1) ? e.txt_x - x.w * 0.5f : e.txt_x;
      const float y0 = (e.txt_flags & 2) ? e.txt_y - x.h * 0.5f : e.txt_y;
      const auto canal = [](float v) { return unsigned(std::min(255.0f, std::max(0.0f, v) * 255.0f / 128.0f + 0.5f)); };
      const auto frase = [&](float dy, float alfa_gs) {
        dl->AddImage(x.id(), P(x0, y0 + dy), P(x0 + x.w, y0 + x.h + dy), ImVec2(0, 0), ImVec2((x.w - 0.5f) / x.w, 1),
                     IM_COL32(canal(e.txt_rgba[0]), canal(e.txt_rgba[1]), canal(e.txt_rgba[2]), canal(alfa_gs)));
      };
      const float alfa = std::floor(e.txt_rgba[3] * (1.f - reloj.Salida()) * std::clamp(reloj.Tinta() / float(e.txt_fundido), 0.0f, 1.0f));
      frase(0, alfa);
      if (e.txt_flags & 0x80) {
        frase(-1, std::floor(alfa * 0.25f));
        frase(1, std::floor(alfa * 0.25f));
      }
    } else if (reloj.Texto() && (!reloj.linea || celdas) && x && !reloj.cierre) {
      // G1572 #4: medido en la M207 de Nappa contra el video (mismo personaje y vineta): el original pinta la frase a 1:1
      // (bloque de 2 renglones de 258x36 px en el lienzo; el port la ampliaba a 1,3 -> 382 px) y en gris oscuro (nucleo
      // 42,40,45; antes 30,30,40). La tabla de sprites 0x68ED90 del texto sigue [H]: el tamano/color son medidos.
      const float tope = REXCVAR_GET(dbz3_b2_vineta_texto_pal) ? 1.0f : 1.3f;
      const ImU32 tinta = REXCVAR_GET(dbz3_b2_vineta_texto_pal) ? IM_COL32(44, 42, 48, 199) : IM_COL32(30, 30, 40, 255);   // nucleo 42 sobre globo 192: alfa 0,78
      const float esc = std::min(tope, std::min(450.0f / x.w, 80.0f / x.h));
      dl->AddImage(x.id(), P(388 - x.w * esc * 0.5f, 349 - x.h * esc * 0.5f), P(388 + x.w * esc * 0.5f, 349 + x.h * esc * 0.5f),
                   ImVec2(0, 0), ImVec2(1, 1), tinta);
    }
  }
  if (reloj.cierre && reloj.cierre->negro) {
    dl->AddRectFilled({0,0}, W, IM_COL32(0,0,0,int(reloj.Salida() * 255.f)));
  }
  if (reloj.Texto() && !reloj.cierre && !(e.teatro && e.numero == 155 && g_d.intro_ama.size() >= 32)) {
    if (e.comic) AyudaEscena(dl, a, true);
    else AyudaMensajeM(dl, a);
  }
  }
  if (solo_dibujo) return;   // ni entrada, ni voz, ni avance de linea duplicados
  const bool intro = e.teatro && e.numero == 155 && g_d.intro_ama.size() >= 32;
  // A2b: las ventanas M/P/T del original esperan a X (medido en PCSX2: la P de la fase IV sigue en pantalla 9 s despues del
  // contacto); solo la intro del Mundo Dragon (155) pasa sola y el modo automatico da su tiempo a cada linea.
  // DS43: la espera va sincronizada con el ADX de la linea (0x227310 / 0x227230): el avance automatico no entra hasta que
  // la voz ha terminado (duracion de su cabecera) y, si el jugador pasa de linea antes, se corta la voz como 0x227230.
  const float fin_voz = std::max(0.0f, e.voz_fin) +
      (reloj.linea && e.voz_paso == int(e.paso) ? std::max(0.f, e.voz_inicio - e.t0) : 0.f);
  const bool clic = !intro && REXCVAR_GET(dbz3_b2_dialogo_clic) && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
                    ImGui::IsMouseHoveringRect(a.p0, ImVec2(a.p0.x + 1200 * a.s, a.p0.y + 900 * a.s), false);
  const bool leida = !intro && REXCVAR_GET(dbz3_b2_dialogo_voz) && e.voz_paso == int(e.paso) &&
                     fin_voz > 0 && desde > std::max(1.5f, fin_voz + 0.35f);
  const bool sigue = (pressed & kA) || clic || leida || (g_esc_auto && desde > std::max(0.35f, fin_voz));
  if (intro) {   // FUN_002a5330: START (mascara 8 de 0x3B43AE) a partir del cuadro 100 la salta; si no, acaba a los 3200
    // P3 7/11: en la prueba automatica (g_esc_auto) las teclas no llegan (pasarela_misiones.cpp:1881 las anula): sin esto la intro dura 53 s y
    // las fases 1 y 2 de comparar_modo.py no llegaban a M207 en 30 s. Se salta como START al cuadro 100; el jugador no pasa por aqui.
    if (desde * 60.0f >= 3200.0f || ((pressed & kStart) && desde * 60.0f >= 100.0f) || (g_esc_auto && desde * 60.0f >= 100.0f)) e.paso = e.textos.size();
  } else if (pressed & kB) e.paso = e.textos.size();
  else if (reloj.cierre) {
    if (reloj.ahora >= reloj.cierre->fin) e.paso = e.textos.size();
  } else if (sigue && desde > 0.25f && (!reloj.linea || reloj.Tinta() >= e.txt_fundido)) {
    if (e.voz_paso >= 0 && desde < fin_voz) dbz3::pasarela::CallarAdxPs2();   // 0x227230: cortar la voz al pasar de linea
    if (std::getenv("DBZ3_TEST_B2_ORDENES"))
      REXLOG_INFO("dbz3 tablero b2: avance escena {} a la linea {} (voz_fin {:.2f} s, auto {})",
                  e.numero, int(e.paso) + 1, fin_voz, g_esc_auto ? 1 : 0);
    if (reloj.linea && e.paso + 1 == e.textos.size() && e.cierre.Valido()) {
      e.salida = desde;
    } else {
      ++e.paso;
      e.t0 = t;
    }
    e.voz_fin = 0;
  }
  pressed = 0;
  if (e.paso >= e.textos.size()) {   // S1-F07.2: sus AddImage de este cuadro aun no se han pintado
    if (!e.voces.empty()) dbz3::pasarela::CallarAdxPs2();
    Diferir(std::move(e.img));
    g_esc = Escena{};
    dbz3::pasarela::nave::BocaB2(-1, -1);
  }
}
// Contexto propio como el del traductor: incluye todas las tandas de modelos,
// no solo la lista principal (ImGui separa los modelos que superan 65535 vertices).
class PanelEscenaB2 final : public dbz3::iwgs::Drawer {
 public:
  void RegistrarCaja(ImTextureID id, const Imagen& im) { RegistrarTextura(id, im, true); }
  bool pendiente = false;
  S::Area area;
  float tiempo = 0;
 protected:
  bool Visible() const override { return pendiente; }
  void OnDraw(ImGuiIO& io) override {
    std::lock_guard<std::mutex> lk(g_escena_mu);
    pendiente = false;
    if (!g_esc.abierta || !g_esc.comic || g_esc.paso >= g_esc.textos.size()) return;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("##b2_comic_traducido", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
                 ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                 ImGuiWindowFlags_NoNav);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImDrawList* frente = ImGui::GetForegroundDrawList();
    const int v0 = dl->VtxBuffer.Size, vf = frente->VtxBuffer.Size;
    uint16_t sin_entrada = 0;
    DibEscena(dl, area, tiempo, sin_entrada, true);
    const float cy = area.p0.y + 450.0f * area.s, k = (900.0f / 448.0f) / (1200.0f / 640.0f);
    for (int i = v0; i < dl->VtxBuffer.Size; ++i) dl->VtxBuffer[i].pos.y = cy + (dl->VtxBuffer[i].pos.y - cy) * k;
    for (int i = vf; i < frente->VtxBuffer.Size; ++i) frente->VtxBuffer[i].pos.y = cy + (frente->VtxBuffer[i].pos.y - cy) * k;
    ImGui::End();
    // Los modelos HD grandes abren sus propias listas; mismo encuadre que la
    // lista principal, sin cambiar ni el clip B2 ni la escala de cada cuerpo.
    for (ImGuiWindow* w : ImGui::GetCurrentContext()->Windows) {
      // Solo las tandas de modelos (ps2_modelo.cpp: "##dt_tandaN"); el resto de ventanas
      // activas (avisos, menu rapido, capas del tablero) no pertenece a este encuadre.
      if (!w->Active || !w->Name || std::strncmp(w->Name, "##dt_", 5) != 0 ||
          w->DrawList == dl || w->DrawList == frente) continue;
      for (ImDrawVert& v : w->DrawList->VtxBuffer) v.pos.y = cy + (v.pos.y - cy) * k;
    }
    if (std::getenv("DBZ3_TEST_B2_VINETA_CAPA")) {
      static int numero = -1, paso = -1;
      if (numero != g_esc.numero || paso != int(g_esc.paso)) {
        numero = g_esc.numero; paso = int(g_esc.paso);
        REXLOG_INFO("dbz3 tablero b2: vineta ON pase 65 P{} linea {} bustos {} vertices {}+{}", numero, paso,
                    g_esc.bustos, dl->VtxBuffer.Size - v0, frente->VtxBuffer.Size - vf);
      }
    }
  }
};
PanelEscenaB2* PanelComicTraducido() {
  static PanelEscenaB2* panel = nullptr;
  if (!panel) {
    auto* rt = rex::Runtime::instance();
    auto* gs = rt ? rt->graphics_system() : nullptr;
    if (!gs || !gs->presenter()) return nullptr;
    panel = new PanelEscenaB2();
    gs->presenter()->AddUIDrawerFromUIThread(panel, 65);
  }
  return panel;
}
void RegistrarCajaB2(ImTextureID id, const Imagen& im) {
  if (auto* p = PanelComicTraducido()) p->RegistrarCaja(id, im);
}
// Goku del tablero en 3D, como en B2: los archivos fijos del tablero (ELF 0x2350C0, tabla 0x377C80) son CMN 335 (#AMO de
// 21 huesos) + 334 (sus 26 animaciones), 337 + 338 (Goku, #AMO de 44 huesos y 21 variantes; con la bandera 4 de
// 0x6992DC, 339 + 340) y 336 (las 19 animaciones de Goku). Los demas personajes del tablero de B2 son fichas (los
// retratos de 342+5k), como aqui. Animacion de espera y de andar: DBZ3_TEST_GOKU_ANIM="espera,andar" (indices de 336).
ps2::Modelo g_goku3d;
std::vector<ps2::Tex> g_goku3d_tx;
ps2::Anim g_goku_espera, g_goku_andar;
// R7: tabla DAT_00379010 (anim -> clip de CMN 336): 0 reposo -> 0, 1 andar -> 4, 2 combate -> 5 (contacto, estados
// 0x0B/0x0C: una vez y se queda), 3 alerta -> 6 (al buscar, 36 cuadros: FUN_00277D40)
ps2::Anim g_goku_lucha, g_goku_alerta;
// tras el combate (FUN_00277BB0, a la ficha que pierde): anim 5 -> clip 8 (golpeado) o, sin vidas, anim 4 -> clip 7
ps2::Anim g_goku_herido, g_goku_ko;
std::vector<uint8_t> g_goku_amm;                  // banco CMN 336 para las poses puntuales (tabla 0x379010)
std::map<int, ps2::Anim> g_goku_clips;            // cache de clips de Goku por indice de banco
float g_goku_reac_t = -10;
bool g_goku_reac_ko = false;
float g_goku_alto = 0, g_goku_giro = 0;
bool g_goku3d_cargado = false;
bool g_goku_variante = false;   // orden 82 (ELF 0x6992DC bit 0x04): Goku del tablero con CMN 339/340
// Ficha del tablero en 3D (CMN 335: #AMO de 21 huesos y 3 partes; su textura 0 es el retrato y la 1 el dorso con la Z de
// cada pieza, de 342+5k: 2 * indice y 2 * indice + 1) con sus 26 animaciones (CMN 334). Las texturas de las fichas de la
// fase como ps2::Tex (las mismas que g_tfichas). La espera es el clip 0 del CMN 334 y dura 72 cuadros (medido con LeerAnim:
// "ficha 3D: ... espera 72 cuadros" en la corrida 20261025-040826_ds21_fase8_bu47).
ps2::Modelo g_ficha3d;
ps2::Anim g_ficha_espera, g_ficha_andar, g_ficha_lucha, g_ficha_alerta;   // CMN 334: clips 0, 1, 2 y 3 (el slot manda)
std::vector<uint8_t> g_ficha_amm;                     // L01: banco #AMM 334 para el clip +0x1C de las ordenes 58-60
std::map<int, ps2::Anim> g_ficha_clips;               // cache de esos clips por indice
float g_ficha_alto = 0;
// R7: la carta del CMN 335 tiene el retrato hacia +-x (con giro 0 se veia de canto, "mirando de lado"); en B2 mira al
// frente en reposo. Giro de base = el que lleva la normal media de las caras del retrato (textura 0) a +z (la camara).
float g_ficha_base = 0;
std::vector<ps2::Tex> g_ps2_fichas;
int g_ps2_fichas_fase = -1;
// R16: oraculo PAL, 21 huesos/5 instantes (R16_solB2_contraste.py):
// R = pista ABSOLUTA; p = reposo + pista. La relativa anterior repetia el
// giro de reposo y doblaba la carta. Se normaliza el clip una sola vez,
// conservando la piel B2 y sin cambiar la semantica de otros modelos.
ps2::Anim LeerClipFicha(const std::vector<uint8_t>& banco, uint32_t clip) {
  const auto& esq = *g_ficha3d.esq;
  ps2::Anim an = ps2::LeerAnim(banco, clip, esq.padre.size());
  an.relativa = an.absoluta = true;
  an.cuaternion = true;
  // FUN_00145080 convierte los angulos enteros a cuaterniones usando
  // medio angulo (>> 1): el bit bajo no llega al seno/coseno original.
  // En CMN 334, 49153 debe producir -90 grados, no -89.9945 grados.
  for (auto& pista : an.ang)
    for (auto& clave : pista)
      for (int e = 1; e < 4; ++e) clave[size_t(e)] &= uint16_t(0xFFFE);
  for (size_t b = 0; b < an.pos.size() && b < esq.local.size(); ++b)
    for (auto& clave : an.pos[b])
      for (int e = 0; e < 3; ++e) clave[size_t(e + 1)] += esq.local[b].m[e * 4 + 3];
  return an;
}
void CargarGoku3D() {
  if (g_goku3d_cargado) return;
  g_goku3d_cargado = true;
  g_goku_alto = 0;
  AfsPs2 cmn;
  if (!cmn.Abrir(IsoB2(), "DATA_CMN.AFS")) return;
  // Encargo 03/2: con el bit 0x04 de 0x6992DC (orden 82) el cargador usa CMN 339/340 en vez de 337/338.
  const int goku_amo = g_goku_variante ? 339 : 337, goku_amt = g_goku_variante ? 340 : 338;
  g_goku3d = ps2::CargarSuelto(cmn.Entrada(goku_amo), cmn.Entrada(goku_amt), true, true);   // con colores: el pelo negro
  if (!g_goku3d.esq) return;
  int ie = 0, ia = 4;   // reposo (99 cuadros) y carrera (36), en absoluto (auditoria10/B: la 5 es una guardia)
  if (const char* v = std::getenv("DBZ3_TEST_GOKU_ANIM")) std::sscanf(v, "%d,%d", &ie, &ia);
  const std::vector<uint8_t> amm = cmn.Entrada(336);
  g_goku_amm = amm;   // poses puntuales: 0x277B50 (anim 9), 0x277A30 (anim 10), 0x277A90/AF0 (anim 5/4)
  g_goku_clips.clear();
  g_goku_espera = ps2::LeerAnim(amm, uint32_t(ie), g_goku3d.esq->padre.size());
  g_goku_andar = ps2::LeerAnim(amm, uint32_t(ia), g_goku3d.esq->padre.size());
  g_goku_lucha = ps2::LeerAnim(amm, 5, g_goku3d.esq->padre.size());
  g_goku_alerta = ps2::LeerAnim(amm, 6, g_goku3d.esq->padre.size());
  g_goku_herido = ps2::LeerAnim(amm, 8, g_goku3d.esq->padre.size());
  g_goku_ko = ps2::LeerAnim(amm, 7, g_goku3d.esq->padre.size());
  g_goku_lucha.relativa = g_goku_alerta.relativa = g_goku_herido.relativa = g_goku_ko.relativa = false;
  g_goku_espera.relativa = g_goku_andar.relativa = false;
  for (auto* an : {&g_goku_espera, &g_goku_andar, &g_goku_lucha, &g_goku_alerta, &g_goku_herido, &g_goku_ko})
    an->cuaternion = true;   // en relativo salia roto (un brazo arriba, de lado)
  for (const auto& tr : g_goku3d.malla.tris)
    for (const auto& v : tr.p) g_goku_alto = std::max(g_goku_alto, v.y);
  g_goku3d_tx = ps2::Texturas(g_goku3d);
  REXLOG_INFO("dbz3 tablero b2: Goku 3D: {} triangulos, alto {:.1f}, espera {} ({} cuadros), andar {} ({} cuadros)",
              g_goku3d.malla.tris.size(), g_goku_alto, ie, g_goku_espera.cuadros, ia, g_goku_andar.cuadros);
}
// Orden 82 (ELF 0x293140, guion 309 de la fase VIII): el tablero cambia el Goku 3D a la variante
// CMN 339 (#AMO) + 340 (#AMT) y enciende el bit 0x04 de 0x6992DC. El cargador del tablero elige
// 337/338 con ese bit apagado y 339/340 encendido; la marca g_goku_variante hace lo mismo.
void VarianteGoku() {
  if (g_goku_variante) return;
  g_goku_variante = true;
  g_goku3d_cargado = false;   // CargarGoku3D (DibGoku3D) la recarga con 339/340 al siguiente cuadro
  g_goku3d_tx.clear();
  REXLOG_INFO("dbz3 tablero b2: orden 82: Goku del tablero con la variante (CMN 339/340)");
}
void CargarFicha3D() {
  static bool hecho = false;
  if (!hecho) {
    hecho = true;
    AfsPs2 cmn;
    if (cmn.Abrir(IsoB2(), "DATA_CMN.AFS")) {
      g_ficha3d = ps2::CargarSuelto(cmn.Entrada(335), {}, true, true);   // B2: la carta opaca con el alfa del retrato
      if (g_ficha3d.esq) {
        // CMN 335: toda la geometria cuelga de la raiz 0. En las listas de
        // pesos de 2/9/11/13 hay 8 centros de base y 7 puntos del retrato
        // con peso 0. El resto (1-w) sigue al padre, tambien cuando w=0.
        // Si se quedan en la raiz, el salto estira el disco hasta el suelo.
        g_ficha3d.esq->peso0_al_padre = true;
        const int ie = std::getenv("DBZ3_TEST_FICHA_ANIM") ? std::atoi(std::getenv("DBZ3_TEST_FICHA_ANIM")) : 0;
        const std::vector<uint8_t> amm334 = cmn.Entrada(334);
        g_ficha_amm = amm334;   // L01: copia para cargar cualquier clip del banco bajo demanda
        g_ficha_clips.clear();
        g_ficha_espera = LeerClipFicha(amm334, uint32_t(ie));
        // R7 (b2.c:221432-221454): fuera de Goku el slot del registro (+0x1C) ES el clip del banco CMN 334; los estados
        // de la pieza piden 1 al andar (FUN_00275eb0 b2.c:221269), 2 al contacto (FUN_00277890 b2.c:222321) y 3 al
        // buscar (FUN_00277d40 b2.c:222532). Antes solo se cargaba el de reposo (las fichas no se movian al andar).
        // La tabla 0x379010 solo traduce los clips de Goku (CMN 336): en las fichas +0x1C es el indice directo.
        g_ficha_andar = LeerClipFicha(amm334, 1);
        g_ficha_lucha = LeerClipFicha(amm334, 2);
        g_ficha_alerta = LeerClipFicha(amm334, 3);
        if (const char* v = std::getenv("DBZ3_TEST_B2_FICHA_MATRICES")) {
          // Cuadros solicitados por el oraculo, sin alterar el reloj del juego.
          while (*v) {
            char* fin = nullptr;
            const float cuadro = std::strtof(v, &fin);
            if (fin == v) break;
            auto w = ps2::Locales(*g_ficha3d.esq, g_ficha_espera, cuadro / 60.0f);
            for (size_t b = 0; b < w.size(); ++b) {
              const int padre = g_ficha3d.esq->padre[b];
              if (padre >= 0) w[b] = w[size_t(padre)] * w[b];
              const float* m = w[b].m;
              REXLOG_INFO("dbz3 tablero b2: ficha oracle cuadro {:.6f} hueso {}: {} {} {} {} {} {} {} {} {} {} {} {}",
                          cuadro, b, m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8], m[9], m[10], m[11]);
            }
            v = *fin == ',' ? fin + 1 : fin;
          }
        }
      }
      for (const auto& tr : g_ficha3d.malla.tris)
        for (const auto& v : tr.p) g_ficha_alto = std::max(g_ficha_alto, v.y);
      // plano del retrato en la pose de espera (cuadro 0): normal geometrica CON SIGNO de sus triangulos (dice hacia
      // donde mira el retrato, no solo cual es su plano). La ficha se pinta girada `giro` (Escena::Poner: +giro lleva
      // +x hacia -z) con la camara en +z, asi que el giro de base es el que deja esa normal mirando a +z; el signo
      // importa: con el cuarto de vuelta al reves el retrato sale MIRADO DEL REVES (su cara por detras; se veia asi
      // hasta la ronda 4: el parche del 2026-10-17 solo miraba |nx| > |nz|).
      ps2::Malla p0;
      if (g_ficha3d.esq && g_ficha_espera) ps2::Posar(*g_ficha3d.esq, g_ficha_espera, 0.0f, p0);
      float nx = 0, nz = 0;
      for (const auto& tr : (p0 ? p0 : g_ficha3d.malla).tris) {
        if (tr.tex != 0) continue;
        const auto &a = tr.p[0], &b = tr.p[1], &c = tr.p[2];
        const float ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z, vx = c.x - a.x, vy = c.y - a.y, vz = c.z - a.z;
        nx += uy * vz - uz * vy;
        nz += ux * vy - uy * vx;
      }
      if (std::getenv("DBZ3_TEST_FICHA_BASE")) g_ficha_base = float(std::atof(std::getenv("DBZ3_TEST_FICHA_BASE")));
      else if (std::fabs(nx) >= std::fabs(nz)) g_ficha_base = nx < 0 ? 1.5707963f : -1.5707963f;   // de canto hacia +-x
      else g_ficha_base = nz < 0 ? 3.14159265f : 0.0f;                                             // ya mira a +-z
      REXLOG_INFO("dbz3 tablero b2: ficha 3D: normal del retrato ({:.2f}, {:.2f}), giro de base {:.2f}", nx, nz, g_ficha_base);
    }
    REXLOG_INFO("dbz3 tablero b2: ficha 3D: {} triangulos, alto {:.1f}, espera {} cuadros", g_ficha3d.malla.tris.size(),
                g_ficha_alto, g_ficha_espera.cuadros);
  }
  if (g_ps2_fichas_fase != g_d.fase) {   // las texturas de las fichas de esta fase
    g_ps2_fichas_fase = g_d.fase;
    g_ps2_fichas.clear();
    for (const Imagen& im : g_d.fichas) g_ps2_fichas.push_back(ps2::Crear(im));
  }
}
// Camara de las figuras del tablero con los datos del original (b2.c: FUN_0023A050 = Goku, FUN_0023A2E0 = ficha, con FUN_0023AB60):
// la camara por defecto (FUN_0012C0F0, en el origen mirando a -z) con la proyeccion normal (foco 512 px de la pantalla de 640x448
// por tangente: FUN_00131450 [0xF] = DAT_0033D170), el modelo a `dist` unidades por delante (FUN_0013CDF0(0,0,z): Goku uGpffff81a0 =
// -63,0 en el ELF 0x3A3E90; ficha 0xC2480000 = -50,0) y cabeceo de 0x1333 = 27 grados (FUN_0013C6A0: seno con 65536 por vuelta).
// `e` = px del area por px de la pantalla de 640x448. La proyeccion del original es cuadrada tras el 4:3; aqui se dibuja antes del
// estiramiento vertical de Dibujar(), asi que DibFigura3D aplana despues 1/k (ver abajo).
ps2::Camara CamaraFigura(ImVec2 pie, float dist, float e) {
  ps2::Camara cam;
  cam.c = pie;
  cam.h = ImVec2(450, 450);
  cam.fov = 2.0f * std::atan(450.0f / (512.0f * e));   // f = h.y / tan(fov / 2) = 512 e
  const float th = 4915.0f * 6.28318531f / 65536.0f, cth = std::cos(th), sth = std::sin(th);
  cam.m[0] = 1;
  cam.m[5] = cth, cam.m[9] = -sth;
  cam.m[6] = sth, cam.m[10] = cth;
  cam.m[15] = 1;
  cam.m[14] = -dist;
  cam.ok = true;
  return cam;
}
// El estiramiento 4:3 de Dibujar() multiplica y por k alrededor del centro del area; la figura (proyeccion cuadrada) se aplana
// antes 1/k alrededor de su pie para que quede cuadrada al final, como en el original.
void AplanarFigura(ImDrawList* dl, int v0, ImVec2 pie) {
  const float k = (900.0f / 448.0f) / (1200.0f / 640.0f);
  for (int i = v0; i < dl->VtxBuffer.Size; ++i) dl->VtxBuffer[i].pos.y = pie.y + (dl->VtxBuffer[i].pos.y - pie.y) / k;
}
// Ficha 3D de la pieza `idx` (su retrato y su dorso) de pie en `pie`. La animacion es el clip del CMN 334 que pide su
// estado (0 reposo, 1 andar, 2 combate y 3 buscar; el original usa el slot del registro como indice del banco).
// L01: clip del banco #AMM 334 pedido por la orden 58-60 (+0x1C). Se carga una vez y se cachea; si el indice no
// existe, nullptr y la ficha sigue con sus clips de estado (reposo/andar/combate/alerta).
static const int kAnimClip[28] = {0, 4, 5, 6, 7, 8, 9, 0xB, 0xA, 0x10, 0xC, 0xD, 0xE, 0x10, 1, 2, 3, 0x11, 0x12,
                                 0, 0, 0, 0, 0, 0, 1, 0, 0};
int ClipDeAnim(int id) { return (id >= 0 && id < int(std::size(kAnimClip))) ? kAnimClip[id] : -1; }   // tabla 0x379010 del ELF
const ps2::Anim* ClipFicha(int i) {   // indice directo de CMN 334, sin la tabla de Goku
  if (i < 0 || g_ficha_amm.empty() || !g_ficha3d.esq) return nullptr;
  auto it = g_ficha_clips.find(i);
  if (it != g_ficha_clips.end()) return it->second ? &it->second : nullptr;
  ps2::Anim a = LeerClipFicha(g_ficha_amm, uint32_t(i));
  ps2::Anim& e = g_ficha_clips[i];
  e = a;
  return e ? &e : nullptr;
}
// Clip de Goku (CMN 336) para una animacion +0x1C del registro visual, con la misma tabla 0x379010. Goku es el unico
// personaje del tablero que no usa la ficha 3D (CMN 335), asi que sus poses 0x277B50/0x277A30/0x277A90/0x277AF0 se
// cargan de su propio banco. Las animaciones de Goku son absolutas (no relativas), como las de CargarGoku3D.
const ps2::Anim* ClipGoku(int anim, bool directo = false) {
  const int i = directo ? anim : ClipDeAnim(anim);
  if (i < 0 || g_goku_amm.empty() || !g_goku3d.esq) return nullptr;
  auto it = g_goku_clips.find(i);
  if (it != g_goku_clips.end()) return it->second ? &it->second : nullptr;
  ps2::Anim a = ps2::LeerAnim(g_goku_amm, uint32_t(i), g_goku3d.esq->padre.size());
  a.relativa = false;
  a.cuaternion = true;
  ps2::Anim& e = g_goku_clips[i];
  e = a;
  return e ? &e : nullptr;
}
float DurPose(const Ficha& f, int anim) {
  const ps2::Anim* a = f.c == kGoku && f.bando == 4 ? ClipGoku(anim) : ClipFicha(anim);
  return a ? float(std::max(1, a->cuadros)) / 60.0f : 1.0f;
}
// Tabla 0x378F80: estados que repiten su clip; los demas acaban y se quedan o encadenan (ActualizarPoses).
bool PoseEnBucle(int estado) { return estado == 0 || estado == 3 || estado == 7 || estado == 0x10; }
// CMN 335: los triangulos de textura 0 son una lamina flexible. La
// textura 1 tambien cubre la peana. Elegir una sola cara por triangulo
// ya posado, sin descartar la peana ni superponer dos laminas con alfa.
void CarasFicha(ps2::Malla& m, int retrato, float giro, float distancia, bool doble, bool choque) {
  const float th = 4915.f * 6.28318531f / 65536.f;
  const float plano = distancia * std::cos(th);
  const ps2::V3 ojo{-std::sin(giro) * plano, distancia * std::sin(th), std::cos(giro) * plano};
  for (auto& tr : m.tris) {
    if (tr.tex != 0) { tr.tex = retrato + 1; continue; }
    tr.tex = retrato;
    // En el contacto, el giro de la pose no debe sustituir la cara por la Z.
    if (!doble || choque) continue;
    const auto &a = tr.p[0], &b = tr.p[1], &c = tr.p[2];
    const float ux = b.x-a.x, uy = b.y-a.y, uz = b.z-a.z, vx = c.x-a.x, vy = c.y-a.y, vz = c.z-a.z;
    const float lado = (uy*vz-uz*vy)*(ojo.x-a.x) + (uz*vx-ux*vz)*(ojo.y-a.y) + (ux*vy-uy*vx)*(ojo.z-a.z);
    if (lado >= 0) continue;
    tr.tex = retrato + 1;
    // La Z ocupa los 104 primeros texeles de la pagina de 128.
    for (auto& uv : tr.uv) { uv.x = (1.f - uv.x) * (104.f/128.f); uv.y *= 104.f/128.f; }
    for (auto& n : tr.n) n = {-n.x, -n.y, -n.z};
  }
}

// 0x23BAD0 / 0x23BBE0 (arg 2): luz de la pieza atenuada, sobre el color y sin tocar el alfa.
void Oscurecer(ImDrawList* dl, int v0, float luz) {
  if (luz >= 1.0f) return;
  const uint32_t l = uint32_t(luz * 256.0f);
  for (int i = v0; i < dl->VtxBuffer.Size; ++i) {
    ImU32& c = dl->VtxBuffer[i].col;
    c = (c & 0xFF000000u) | ((((c & 0xFF00FFu) * l) >> 8) & 0xFF00FFu) | ((((c & 0xFF00u) * l) >> 8) & 0xFF00u);
  }
}
bool DibFicha3D(ImDrawList* dl, int idx, ImVec2 pie, float e, float t, float giro = 0, bool anda = false,
                bool lucha = false, float busca = -1, int clip = -1, float clip_t = 0, int estado = 0, float alfa = 1.0f, float luz = 1.0f) {
  CargarFicha3D();
  const size_t r = size_t(idx) * 2, dorso = r + 1;
  if (!g_ficha3d.malla || g_ficha_alto <= 0 || dorso >= g_ps2_fichas.size() || !g_ps2_fichas[r] || !g_ps2_fichas[dorso])
    return false;
  // combate: una vez y se queda en el ultimo cuadro (estados 0x0B/0x0C, FUN_00277890 -> FUN_00275db0 b2.c:221205);
  // buscar: el clip en bucle mientras dure la alerta; andar: en bucle mientras anda
  const ps2::Anim* fan = &g_ficha_espera;
  float ta = t;
  if (const ps2::Anim* fc = ClipFicha(clip)) {   // L01: 0x10 = bucle, 0x0F/0x11 = se queda
    fan = fc;
    if (PoseEnBucle(estado)) ta = TiempoClipB2(clip_t, fc->cuadros);
    else ta = std::min(std::max(0.0f, clip_t), float(fc->cuadros - 1) / 60.0f);
  } else if (lucha && g_ficha_lucha) {
    fan = &g_ficha_lucha;
    ta = std::min(std::max(0.0f, g_ahora - g_pend_t), float(g_ficha_lucha.cuadros - 1) / 60.0f);
  } else if (busca >= 0 && g_ficha_alerta) {
    fan = &g_ficha_alerta;
    ta = std::fmod(busca, std::max(1.0f, float(g_ficha_alerta.cuadros)) / 60.0f);
  } else if (anda && g_ficha_andar) {
    fan = &g_ficha_andar;
  }
  static ps2::Malla pose;
  if (fan == &g_ficha_espera || fan == &g_ficha_andar) ta = TiempoClipB2(t, fan->cuadros);
  const bool anima = g_ficha3d.esq && bool(*fan);
  if (anima) ps2::Posar(*g_ficha3d.esq, *fan, ta, pose);
  ps2::Malla m = anima ? pose : g_ficha3d.malla;
  CarasFicha(m, int(r), g_ficha_base + giro, 50.f, REXCVAR_GET(dbz3_b2_fichas_continuas), lucha || clip == 2);
  const ps2::Camara cam = CamaraFigura(pie, 50.0f, e);
  ps2::Escena esc;
  esc.Empezar();
  ps2::Escena::Toon toon;   // cel shading y borde de P4 (la carta y la peana traen normales)
  toon.borde = g_ficha_alto * 0.009f;
  // FUN_0023a2e0 no vuelve a pegar el minimo animado al suelo: esa
  // correccion por cuadro anulaba la traslacion original de la ficha.
  esc.Poner(cam, m, g_ps2_fichas, {0, 0, 0}, g_ficha_base + giro, 1.0f, toon);
  const int v0 = dl->VtxBuffer.Size;
  esc.Pintar(dl);
  if (alfa < 1.0f)
    for (int i = v0; i < dl->VtxBuffer.Size; ++i) {
      ImU32& c = dl->VtxBuffer[i].col;
      c = (c & 0x00FFFFFFu) | (ImU32(float(c >> 24) * std::clamp(alfa, 0.0f, 1.0f)) << 24);
    }
  Oscurecer(dl, v0, luz);
  AplanarFigura(dl, v0, pie);
  return true;
}
// Goku 3D de pie en `pie` (pantalla), de `alto_px` de alto, mirando hacia (dx, dy) del mapa si anda.
// FUN_0013EA70 / 00145B70. En CMN 336 cada eje local es rigido. En
// particular, mezclar sus tres columnas por separado aplasta el modelo
// al cruzar media vuelta. Recuperar la rotacion por el componente mayor.
GiroPanel RotacionFicha(const ps2::M34& a) {
  const auto& m = a.m;
  const float tr = m[0] + m[5] + m[10];
  if (tr > 0) return UnitarioPanel({1+tr, m[9]-m[6], m[2]-m[8], m[4]-m[1]});
  if (m[0] >= m[5] && m[0] >= m[10])
    return UnitarioPanel({m[9]-m[6], 1+2*m[0]-tr, m[1]+m[4], m[2]+m[8]});
  if (m[5] >= m[10])
    return UnitarioPanel({m[2]-m[8], m[1]+m[4], 1+2*m[5]-tr, m[6]+m[9]});
  return UnitarioPanel({m[4]-m[1], m[2]+m[8], m[6]+m[9], 1+2*m[10]-tr});
}
void UnirPosesFicha(const std::vector<ps2::M34>& previa, std::vector<ps2::M34>& objetivo, float u) {
  if (previa.size() != objetivo.size() || u >= 1.f) return;
  for (size_t i = 0; i < objetivo.size(); ++i) {
    auto a = RotacionFicha(previa[i]), b = RotacionFicha(objetivo[i]);
    float dot = 0.f;
    for (int j = 0; j < 4; ++j) dot += a[j]*b[j];
    for (int j = 0; j < 4; ++j) a[j] = std::lerp(a[j], dot < 0.f ? -b[j] : b[j], u);
    EjePanel p;
    p.q = UnitarioPanel(a);
    for (int j = 0; j < 3; ++j)
      p.pos[j] = std::lerp(previa[i].m[4*j+3], objetivo[i].m[4*j+3], u);
    objetivo[i] = MatrizPanel(p);
  }
}
bool DibGoku3D(ImDrawList* dl, ImVec2 pie, float e, float t, bool anda, float dx, float dy, float alfa = 1.0f,
               int clip = -1, float clip_t = 0, int estado = 0, float luz = 1.0f) {
  CargarGoku3D();
  if (!g_goku3d.malla || g_goku_alto <= 0) return false;
  // dx > 0: pose de combate (dx s desde el contacto); dy > 0: alerta de la busqueda (dy s); si no, andar o reposo.
  // clip >= 0: pose puntual del registro (+0x1C) pedida por 0x277B50/0x277A30/0x277A90/0x277AF0 o por las ordenes 58-60.
  const bool lucha = dx > 0 && g_goku_lucha, alerta = !lucha && dy > 0 && g_goku_alerta;
  const ps2::Anim* pose_an = clip >= 0 ? ClipGoku(clip) : nullptr;
  const bool con_pose = pose_an && *pose_an;
  const ps2::Anim& reac = g_goku_reac_ko ? g_goku_ko : g_goku_herido;
  const float tr = g_ahora - g_goku_reac_t;
  const bool reacciona = !con_pose && !lucha && !alerta && !anda && reac && tr >= 0 && tr < float(reac.cuadros) / 60.0f + 0.5f;
  const ps2::Anim& an = con_pose ? *pose_an : lucha ? g_goku_lucha : alerta ? g_goku_alerta : reacciona ? reac : anda ? g_goku_andar : g_goku_espera;
  if (con_pose)
    t = PoseEnBucle(estado) ? TiempoClipB2(clip_t, pose_an->cuadros)
                       : std::min(std::max(0.0f, clip_t), float(pose_an->cuadros - 1) / 60.0f);
  else if (lucha || alerta) t = std::min(lucha ? dx : dy, float(an.cuadros - 1) / 60.0f);   // una vez y se queda en el ultimo
  if (reacciona) t = std::min(tr, float(an.cuadros - 1) / 60.0f);
  else if (!con_pose && !lucha && !alerta) t = TiempoClipB2(t, an.cuadros);
  static ps2::Malla pose;
  const bool anima = bool(an);
  if (anima) {
    // El EE actualiza desde el resultado anterior, con peso 0, .1, ... 1.
    // Conservar solo campos completos, sin sumar una mezcla por refresco
    // del monitor. Anular el historial al cambiar de fase, modelo o reloj.
    static std::vector<ps2::M34> ultima;
    static uint64_t entrada = 0;
    static int anterior = -1, campo = 10;
    static float cambio = -10, previo = -10;
    static bool variante = false;
    const int orden = con_pose ? clip : lucha ? 2 : alerta ? 3 :
                      reacciona ? (g_goku_reac_ko ? 4 : 5) : anda ? 1 : 0;
    if (entrada != g_trad_entrada || variante != g_goku_variante || g_ahora < previo ||
        g_ahora - previo > .25f || ultima.empty()) {
      entrada = g_trad_entrada;
      variante = g_goku_variante;
      cambio = g_ahora - 1.f;
      campo = 10;
    } else if (orden != anterior) {
      cambio = g_ahora;
      campo = 0;
    }
    anterior = orden;
    previo = g_ahora;
    const float transcurrido = (g_ahora - cambio) * (g_b2_pal ? 50.f : 60.f);
    auto loc = ps2::Locales(*g_goku3d.esq, an, t);
    if (transcurrido < 10.f) {
      while (campo < int(transcurrido)) {
        ++campo;
        const float antes = (transcurrido - campo) / (g_b2_pal ? 50.f : 60.f);
        auto muestra = ps2::Locales(*g_goku3d.esq, an, std::max(0.f, t - antes));
        UnirPosesFicha(ultima, muestra, .1f*campo);
        ultima = std::move(muestra);
      }
      UnirPosesFicha(ultima, loc, std::clamp(transcurrido - campo, 0.f, 1.f) * (.1f*(campo+1)));
    }
    ps2::PosarMatrices(*g_goku3d.esq, loc, an.relativa, pose);
    if (transcurrido >= 10.f) ultima = std::move(loc);
  }
  const ps2::Camara cam = CamaraFigura(pie, 63.0f, e);   // datos del original, ver CamaraFigura
  ps2::Escena esc;
  esc.Empezar();
  ps2::Escena::Toon toon;   // cel shading y borde negro de P4 (las partes de Goku traen normales, vtype & 1)
  toon.borde = g_goku_alto * 0.009f;
  esc.Poner(cam, anima ? pose : g_goku3d.malla, g_goku3d_tx, {0, 0, 0}, g_goku_giro, 1.0f, toon);
  const int v0 = dl->VtxBuffer.Size;
  esc.Pintar(dl);
  if (alfa < 1.0f)
    for (int i = v0; i < dl->VtxBuffer.Size; ++i) {
      ImU32& c = dl->VtxBuffer[i].col;
      c = (c & 0x00FFFFFFu) | (ImU32(float(c >> 24) * std::clamp(alfa, 0.0f, 1.0f)) << 24);
    }
  Oscurecer(dl, v0, luz);
  AplanarFigura(dl, v0, pie);
  return true;
}
// R16 FIG: orden del ELF, modelos pequenos de B2. Los modelos grandes B3 de la vineta/nave
// conservan su ruta aparte. No normalizar a una altura de luchador ni multiplicar por +0x14:
// FUN_0023a050 pasa ese campo a FUN_0013ea70 como mezcla de pose (puede ser CERO).
bool DibFiguraTableroNativa(ImDrawList* dl, const dbz3::iwtrad::FiguraTableroB2& f, ImVec2 pie, float e) {
  const bool goku = f.tipo == 4;
  if (goku) {
    if (g_goku_variante != f.variante) {
      g_goku_variante = f.variante;
      g_goku3d_cargado = false;
      g_goku3d_tx.clear();
    }
    CargarGoku3D();
  } else if (f.tipo == 3) CargarFicha3D();
  else return false;
  const ps2::Modelo& modelo = goku ? g_goku3d : g_ficha3d;
  if (!modelo.malla || !modelo.esq) return false;
  const int clip = int(f.anim & 0xFFFF);
  const ps2::Anim* an = goku ? ClipGoku(clip, true) : ClipFicha(clip);
  ps2::Malla m;
  if (an) ps2::Posar(*modelo.esq, *an, std::clamp(f.cuadro, 0.0f, float(an->cuadros - 1)) / 60.0f, m);
  else m = modelo.malla;
  const auto& tx = goku ? g_goku3d_tx : g_ps2_fichas;
  if (!goku) {
    const size_t retrato = size_t(f.idx) * 2;
    if (f.idx < 0 || retrato + 1 >= tx.size()) return false;
    // El ELF entrega el clip ya resuelto (animación 2 de contacto).
    CarasFicha(m, int(retrato), g_ficha_base + f.giro, f.distancia, REXCVAR_GET(dbz3_b2_fichas_continuas),
               clip == 2);
  }
  ps2::Escena esc;
  esc.Empezar();
  ps2::Escena::Toon toon;
  toon.borde = (goku ? g_goku_alto : g_ficha_alto) * 0.009f;
  // FUN_0023a050/23a2e0: foco 512, cabeceo 0x1333, distancias 63/50 y escala geometrica 1.
  // Aqui se pinta en pantalla final: no aplicar AplanarFigura (solo sirve antes del estiramiento de la ruta OFF).
  esc.Poner(CamaraFigura(pie, f.distancia, e), m, tx, {0, 0, 0}, f.giro + (goku ? 0.0f : g_ficha_base), 1.0f, toon);
  const int v0 = dl->VtxBuffer.Size;
  esc.Pintar(dl);
  const float alfa = 1.0f - std::clamp(f.atenuacion, 0.0f, 1.0f);
  for (int i = v0; i < dl->VtxBuffer.Size; ++i) {
    ImU32& c = dl->VtxBuffer[i].col;
    c = (c & 0x00FFFFFFu) | (ImU32(float(c >> 24) * alfa) << 24);
  }
  static std::set<std::pair<int, int>> vistas;
  if (esc.Pintados() && vistas.emplace(f.tipo, f.slot).second)
    REXLOG_INFO("dbz3 b2trad: ficha nativa tipo {} slot {} id B2 {} CMN {} retrato {} clip {} triangulos {}",
                f.tipo, f.slot, f.id, goku ? (f.variante ? 339 : 337) : 335, f.idx, clip, esc.Pintados());
  return esc.Pintados() != 0;
}
// Goku para la tarjeta "Battle!": el modelo de combate de B2 (CMN 171 = #AMB[#AMO de 42 huesos, #AMT]; el SPX 407 carga
// ER_GOK.amc/.amm = CMN 411/412, 42 huesos) con la animacion de ER_GOK, de frente a la camara y girado `giro`. B2 guarda el
// pelo y la cara en modelos aparte (CMN 176-179, #AMB[#AMO,#AMT]) en el espacio local del hueso de la cabeza: se atan al
// hueso mas alto del cuerpo en reposo (el #AMO no trae nombres de hueso).
ps2::Modelo g_goku_er, g_goku_er_cab;
std::vector<ps2::Tex> g_goku_er_tx;
ps2::Anim g_goku_er_an;
float g_goku_er_alto = 0;
int g_goku_er_hueso = -1;
bool g_goku_er_cargado = false;
std::vector<uint8_t> g_er_amm;   // banco de animaciones de la tarjeta (para el barrido de pruebas)
size_t g_er_nb = 0;
void CargarGokuER() {
  if (g_goku_er_cargado) return;
  g_goku_er_cargado = true;
  AfsPs2 cmn;
  if (!cmn.Abrir(IsoB2(), "DATA_CMN.AFS")) return;
  const std::vector<uint8_t> amb = cmn.Entrada(171);
  g_goku_er = ps2::CargarSuelto(HijoAmb(amb, 0), HijoAmb(amb, 1), true, true, true);
  if (!g_goku_er.esq) return;
  const int ia = std::getenv("DBZ3_TEST_ER_ANIM") ? std::atoi(std::getenv("DBZ3_TEST_ER_ANIM")) : 0;
  // la animacion: la postura de combate de la bolsa comun de B2 (CMN 134 hijo 0: 275 animaciones de los 42 huesos del
  // cuerpo; la 0 es la guardia en reposo, medido contra la tarjeta del original); el ER_GOK.amm (CMN 412) no encaja con
  // este esqueleto (la postura sale rota)
  const std::vector<uint8_t> amm = std::getenv("DBZ3_TEST_ER_AMM") ? std::atoi(std::getenv("DBZ3_TEST_ER_AMM")) == 412 ? cmn.Entrada(412) : HijoAmb(cmn.Entrada(size_t(std::atoi(std::getenv("DBZ3_TEST_ER_AMM")))), 0)
                                                                    : HijoAmb(cmn.Entrada(134), 0);
  g_er_amm = amm;
  g_er_nb = std::getenv("DBZ3_TEST_ER_NB") ? size_t(std::atoi(std::getenv("DBZ3_TEST_ER_NB"))) : g_goku_er.esq->padre.size();
  g_goku_er_an = ps2::LeerAnim(amm, uint32_t(ia), g_er_nb);
  g_goku_er_an.relativa = std::getenv("DBZ3_TEST_ER_REL") != nullptr;
  for (const auto& tr : g_goku_er.malla.tris)
    for (const auto& v : tr.p) g_goku_er_alto = std::max(g_goku_er_alto, v.y);
  g_goku_er_tx = ps2::Texturas(g_goku_er);
  const int cab = std::getenv("DBZ3_TEST_ER_CABEZA") ? std::atoi(std::getenv("DBZ3_TEST_ER_CABEZA")) : 176;
  if (cab > 0) {
    const std::vector<uint8_t> ac = cmn.Entrada(size_t(cab));
    g_goku_er_cab = ps2::CargarSuelto(HijoAmb(ac, 0), HijoAmb(ac, 1), true, true, true);
  }
  float ymax = -1e9f;
  const auto& esq = *g_goku_er.esq;
  {   // posicion de cada hueso en reposo (cadena de ejes locales; inv_mundo lleva escala y su inversa rigida no vale)
    std::vector<ps2::M34> wb(esq.padre.size());
    std::string tp;
    for (size_t b = 0; b < esq.padre.size(); ++b) {
      wb[b] = esq.padre[b] >= 0 ? wb[size_t(esq.padre[b])] * esq.local[b] : esq.local[b];
      const float y = wb[b].m[7];
      tp += std::to_string(b) + ":" + std::to_string(y).substr(0, 5) + " ";
      if (y > ymax) ymax = y, g_goku_er_hueso = int(b);
    }
    REXLOG_INFO("dbz3 er: y de reposo de cada hueso: {}", tp);
    if (g_goku_er_hueso >= 0 && esq.padre[size_t(g_goku_er_hueso)] >= 0) g_goku_er_hueso = esq.padre[size_t(g_goku_er_hueso)];   // 26 (la punta) -> 18 (la cabeza)
  }
  if (std::getenv("DBZ3_TEST_ER_HUESO")) g_goku_er_hueso = std::atoi(std::getenv("DBZ3_TEST_ER_HUESO"));
  if (g_goku_er_cab.esq)
    for (auto& x : ps2::Texturas(g_goku_er_cab)) g_goku_er_tx.push_back(std::move(x));
  REXLOG_INFO("dbz3 tablero b2: Goku de la tarjeta (CMN 171 + ER_GOK 412 anim {}): {} triangulos, {} huesos, alto {:.1f}, {} cuadros; "
              "cabeza {} triangulos, hueso {}",
              ia, g_goku_er.malla.tris.size(), esq.padre.size(), g_goku_er_alto, g_goku_er_an.cuadros,
              g_goku_er_cab.esq ? g_goku_er_cab.esq->crudo.tris.size() : 0, g_goku_er_hueso);
}
// Ejes de mundo de cada hueso en el cuadro de `an` en `t` (el mismo calculo que ps2::Posar, solo para colocar la cabeza)
std::vector<ps2::M34> EjesDeMundo(const ps2::Esqueleto& esq, const ps2::Anim& an, float t) {
  const size_t nb = esq.padre.size();
  const float fc = std::fmod(t * 60.0f, float(std::max(an.cuadros, 1)));
  std::vector<ps2::M34> w(nb);
  for (size_t i = 0; i < nb; ++i) {
    ps2::M34 l = esq.local[i];
    if (i < an.ang.size() && !an.ang[i].empty()) {
      const auto& ks = an.ang[i];
      size_t ia = 0;
      while (ia + 1 < ks.size() && float(ks[ia + 1][0]) <= fc) ++ia;
      const size_t ib = ia + 1 < ks.size() ? ia + 1 : ia;
      const float fa = float(ks[ia][0]), fb = float(ks[ib][0]);
      const float u = fb > fa ? std::clamp((fc - fa) / (fb - fa), 0.0f, 1.0f) : 0.0f;
      auto ang = [&](int e) {
        const int d = int(int16_t(uint16_t(ks[ib][size_t(e)] - ks[ia][size_t(e)])));
        return (float(ks[ia][size_t(e)]) + u * float(d)) * 9.5873799e-5f;
      };
      const float x = ang(1), y = ang(2), z = ang(3);
      const float cx = std::cos(x), sx = std::sin(x), cy = std::cos(y), sy = std::sin(y), cz = std::cos(z), sz = std::sin(z);
      const float r[9] = {cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx,
                          sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx,
                          -sy,     cy * sx,                cy * cx};
      if (an.relativa) {
        const ps2::M34& rep = esq.local[i];
        for (int f = 0; f < 3; ++f)
          for (int k = 0; k < 3; ++k)
            l.m[f * 4 + k] = rep.m[f * 4] * r[k] + rep.m[f * 4 + 1] * r[3 + k] + rep.m[f * 4 + 2] * r[6 + k];
      } else {
        for (int f = 0; f < 3; ++f)
          for (int k = 0; k < 3; ++k) l.m[f * 4 + k] = r[f * 3 + k];
      }
    }
    if (i < an.pos.size() && !an.pos[i].empty()) {
      const auto& ks = an.pos[i];
      size_t ia = 0;
      while (ia + 1 < ks.size() && ks[ia + 1][0] <= fc) ++ia;
      const size_t ib = ia + 1 < ks.size() ? ia + 1 : ia;
      const float u = ks[ib][0] > ks[ia][0] ? std::clamp((fc - ks[ia][0]) / (ks[ib][0] - ks[ia][0]), 0.0f, 1.0f) : 0.0f;
      float c[4];
      for (int e = 1; e < 4; ++e) c[e] = ks[ia][size_t(e)] + u * (ks[ib][size_t(e)] - ks[ia][size_t(e)]);
      if (an.relativa) {
        l.m[3] = esq.local[i].m[3] + c[1], l.m[7] = esq.local[i].m[7] + c[2], l.m[11] = esq.local[i].m[11] + c[3];
      } else {
        l.m[3] = c[1], l.m[7] = c[2], l.m[11] = c[3];
      }
    }
    w[i] = esq.padre[i] >= 0 ? w[size_t(esq.padre[i])] * l : l;
  }
  return w;
}
bool DibGokuER(ImDrawList* dl, ImVec2 pie, float alto_px, float t, float giro, const ps2::Anim& an) {
  CargarGokuER();
  if (!g_goku_er.malla || g_goku_er_alto <= 0) return false;
  static ps2::Malla pose;
  const bool anima = bool(an);
  if (anima) ps2::Posar(*g_goku_er.esq, an, t, pose);
  ps2::Malla m = anima ? pose : g_goku_er.malla;
  float ymin = 1e9f, ymax_p = -1e9f;
  for (const auto& tr : m.tris)
    for (const auto& v : tr.p) ymin = std::min(ymin, v.y), ymax_p = std::max(ymax_p, v.y);
  if (g_goku_er_cab.esq && g_goku_er_hueso >= 0 && anima) {   // la cabeza, atada al hueso
    const auto w = EjesDeMundo(*g_goku_er.esq, an, t);
    static const bool modo1 = std::getenv("DBZ3_TEST_ER_CABMODO") != nullptr;
    const ps2::M34 W = modo1 ? w[size_t(g_goku_er_hueso)] * g_goku_er.esq->inv_mundo[size_t(g_goku_er_hueso)] : w[size_t(g_goku_er_hueso)];
    const int base_tex = int(g_goku_er_tx.size()) - int(g_goku_er_cab.tex.size());
    for (const auto& tr0 : g_goku_er_cab.esq->crudo.tris) {
      ps2::Malla::Tri tr = tr0;
      for (int c = 0; c < 3; ++c) {
        tr.p[c] = W.por(tr0.p[c]);
        tr.p[c].x -= g_goku_er.esq->centro.x;
        tr.p[c].z -= g_goku_er.esq->centro.z;
        tr.n[c] = W.gira(tr0.n[c]);
      }
      tr.tex = tr0.tex + base_tex;
      m.tris.push_back(tr);
    }
  }
  ps2::Camara cam;
  cam.fov = 0.785f;
  cam.c = pie;
  cam.h = ImVec2(450, 450);
  const float f = 450.0f / std::tan(cam.fov * 0.5f), d = (ymax_p - ymin + 1.1f) * f / std::max(alto_px, 1.0f);   // alto_px = lo que mide la pose (con el pelo)
  cam.m[0] = cam.m[5] = cam.m[10] = cam.m[15] = 1;
  cam.m[14] = -d;
  cam.ok = true;
  ps2::Escena esc;
  esc.Empezar();
  ps2::Escena::Toon toon;
  toon.borde = g_goku_er_alto * 0.009f;
  esc.Poner(cam, m, g_goku_er_tx, {0, -ymin, 0}, giro, 1.0f, toon);
  esc.Pintar(dl);
  return true;
}
bool DibGoku3DTarjeta(ImDrawList* dl, ImVec2 pie, float alto_px, float t, float giro) {
  // la postura de la tarjeta es fija en B2 (se ve igual en las 10 capturas seguidas): el cuadro 0 de la animacion
  static const float fijo = std::getenv("DBZ3_TEST_ER_T") ? float(std::atof(std::getenv("DBZ3_TEST_ER_T"))) / 60.0f : 0.0f;
  (void)t;
  // PRUEBA (A2c): DBZ3_TEST_ER_ARCHIVO=fichero con el indice de animacion del banco (barrido de poses contra el original)
  if (const char* f = std::getenv("DBZ3_TEST_ER_ARCHIVO")) {
    static int ult = -1, cuenta = 0;
    if (++cuenta % 6 == 0) {
      int k = -1;
      if (FILE* fp = std::fopen(f, "r")) {
        if (std::fscanf(fp, "%d", &k) != 1) k = -1;
        std::fclose(fp);
      }
      if (k >= 0 && k != ult && !g_er_amm.empty()) {
        g_goku_er_an = k == 9999 ? ps2::Anim{} : ps2::LeerAnim(g_er_amm, uint32_t(k % 1000), g_er_nb);
        g_goku_er_an.relativa = k >= 1000;   // 1000+ = animacion relativa
        ult = k;
        REXLOG_INFO("dbz3 er barrido: animacion {} ({} cuadros)", k, g_goku_er_an.cuadros);
      }
    }
  }
  return DibGokuER(dl, pie, alto_px, fijo, giro, g_goku_er_an);
}
#include "pasarela_b2_shenron.inl"
int g_tfase = -1;

void Texturas() {
  static bool ultimo_hd = false;
  const bool hd = REXCVAR_GET(dbz3_tablero_hd);
  if (g_tfase == g_d.fase && hd == ultimo_hd) return;
  auto* dr = dbz3::launcher::PreviewDrawer();
  if (!dr) return;
  auto crear = [&](const Imagen& im) {
    Tex x;
    if (!im) return x;
    x.t = dr->CreateTexture(uint32_t(im.w), uint32_t(im.h), rex::ui::ImmediateTextureFilter::kLinear, false,
                            im.rgba.data());
    x.w = float(im.w);
    x.h = float(im.h);
    return x;
  };
  auto lista = [&](const std::vector<Imagen>& v, std::vector<Tex>& out) {
    // R20 dsFLUIDEZ_1 (RENDIMIENTO §3.4 R3): las texturas de la fase anterior NO se destruyen aqui, a mitad de
    // cuadro (era el camino del 0xC0000005 en D3D12Core que documenta el comentario de g_papelera): pasan a la
    // papelera y mueren 3 cuadros despues, cuando ningun cuadro pendiente las usa. Mover no destruye.
    Diferir(std::move(out));
    out.clear();
    for (const Imagen& im : v) out.push_back(crear(im));
  };
  Diferir(std::move(g_terreno_hd));
  g_terreno_hd.clear();
  if (hd) {
    auto atlas = crear(tableros::TerrenoB2(g_d.mapa, g_d.fase, g_d.cols, g_d.ancho, g_d.alto));
    if (atlas) g_terreno_hd.push_back(std::move(atlas));
  }
  if (g_terreno_hd.empty()) lista(g_d.mapa, g_tmapa);
  else {
    Diferir(std::move(g_tmapa));
    g_tmapa.clear();
  }
  ultimo_hd = hd;
  lista(g_d.fichas, g_tfichas);
  lista(g_d.adornos, g_tadornos);
  lista(g_d.resumen_tex, g_tresumen);
  lista(g_d.gameover_tex, g_tgameover);
  lista(g_d.loc, g_tloc);
  lista(g_d.mpt_texturas, g_tmpt);
  if (g_ticonos.empty()) {
    lista(g_d.hud, g_thud);
    lista(g_d.iconos, g_ticonos);
    g_tgo = crear(g_d.game_over);
    g_tgoku = crear(g_d.goku);
    g_thoyo = crear(g_d.hoyo);
    g_tcabezas = crear(g_d.cabezas);
    lista(g_d.deseos, g_tdeseos);
    lista(g_d.shen_frases, g_tshen_frases);
    lista(g_d.shen_marco, g_tshen_marco);
    g_corte_ayuda.clear();
    for (const Imagen& im : g_d.ayuda) g_corte_ayuda.push_back(CorteAyuda(im));
    lista(g_d.ayuda, g_tayuda);
    lista(g_d.zenie, g_tzenie);
  }
  g_tfase = g_d.fase;
}
const Tex* Icono(int k) { return k >= 0 && k < int(g_ticonos.size()) && g_ticonos[size_t(k)] ? &g_ticonos[size_t(k)] : nullptr; }
// Recorte (px de la textura) de un icono en p0..p1.
void DibIcono(ImDrawList* dl, int k, ImVec2 p0, ImVec2 p1, ImVec4 src = ImVec4(0, 0, 0, 0), ImU32 col = IM_COL32_WHITE) {
  const Tex* x = Icono(k);
  if (!x) return;
  if (src.z <= 0) src = ImVec4(0, 0, x->w, x->h);
  dl->AddImage(x->id(), p0, p1, ImVec2(src.x / x->w, src.y / x->h), ImVec2(src.z / x->w, src.w / x->h), col);
}

// El tablero ocupa la ventana, incluso si el presentador encaja la imagen
// del combate en 16:9. Mantener el centro PAL y ampliar solo los lados.
S::Area AreaTableroHD(const S::Area& base, ImVec2 ventana) {
  if (ventana.x <= 0 || ventana.y <= 0) return base;
  const float s = std::min(ventana.x / 1200.f, ventana.y / 900.f);
  const ImVec2 p((ventana.x - 1200.f * s) * .5f, (ventana.y - 900.f * s) * .5f);
  return {p, {ventana.x - p.x, ventana.y - p.y}, s};
}

Lienzo LienzoDe(const S::Area& a) {
  Lienzo L;
  // Dibujar() estira TODO lo del tablero (mundo, HUD, dialogos) en vertical x(900/448)/(1200/640) alrededor del centro del area
  // (la pantalla de 640x448 sale en 4:3: FB 512x512, FUN_00130410 / FUN_00133340; mismo factor que la nave). Por eso el lienzo es
  // uniforme y con las bandas de 30 unidades que el estiramiento quita; con k != 1 aqui el HUD se estiraba dos veces (LUNA28).
  const float ls = std::min(1200.0f / 640.0f, 900.0f / 448.0f) * a.s;
  L.s = ls;
  L.k = 1.0f;
  L.o = ImVec2(a.p0.x + (1200.0f * a.s - 640.0f * ls) * 0.5f, a.p0.y + (900.0f * a.s - 448.0f * ls) * 0.5f);
  return L;
}
// Tiras de la barra de ayuda del original: DATA_<idioma> 1145, cargadas en Cargar (FUN_002a81a0, b2.c:248596, pide
// FUN_0012d100(0x10479)). Cada tira ya lleva el texto y el boton pintados, asi que no se redibuja nada con fuente.
// El objeto de ayuda (FUN_002a72e0) dibuja las tiras a su tamano en el rectangulo 0x37A870[0] = (32,392)-(607,424) y
// FUN_002A72E0 espera 60 unidades (50 campos PAL); FUN_002A7180 avanza
// 1,5 px/campo PAL = 75 px/s. FUN_002A6970 deja 32 px antes de la primera tira.
// `t` es tiempo local de esta ayuda, nunca el reloj global del panel.
// El boton de PS2 va pintado en la tira, delante de la frase: se recorta y en su sitio va el del mando o teclado real.
const char* BotonDeTira(int tira) {
  switch (tira) {
    case 0: case 9: case 10: return "PAD";
    case 13: return "LB";
    case 15: return "RB";
    case 16: return "RT";
    case 23: return "X";
    case 24: case 31: return "START";
    case 26: case 27: case 29: case 30: return "A";
    case 32: case 39: return "B";
  }
  return nullptr;
}
float AyudaConBoton(ImDrawList* dl, int tira, float x, float cy, float s) {
  const Tex& tx = g_tayuda[size_t(tira)];
  const char* boton = BotonDeTira(tira);
  if (!boton) {
    if (dl) dl->AddImage(tx.id(), {x, cy - 16*s}, {x + tx.w*s, cy + 16*s});
    return tx.w * s;
  }
  const float c = g_corte_ayuda[size_t(tira)], w = S::Glyph(dl, boton, ImVec2(x, cy), 24.f * s) + 6.f * s;
  if (dl) dl->AddImage(tx.id(), {x + w, cy - 16*s}, {x + w + (tx.w - c)*s, cy + 16*s}, {c / tx.w, 0}, {1, 1});
  return w + (tx.w - c) * s;
}
bool DibAyudaTiras(ImDrawList* dl, const Lienzo& L, float t, const int* idx, int n, bool pinta) {
  if (!idx || n <= 0 || g_tayuda.empty()) return false;
  float total = 0;
  for (int k = 0; k < n; ++k) {
    const int j = idx[k];
    if (j < 0 || j >= int(g_tayuda.size()) || !g_tayuda[size_t(j)]) return false;
    total += AyudaConBoton(nullptr, j, 0, 0, L.s) / L.s + 32.0f;
  }
  if (total <= 0 || !pinta) return total > 0;
  const float x0 = L.P(32, 0).x, x1 = L.P(607, 0).x;   // ELF 0x37A870, no 40
  const float y0 = L.P(0, 392).y, y1 = L.P(0, 424).y;
  const float vel = 75.0f * L.s;
  const float visible = 607.0f - 32.0f + 1.0f - 64.0f;
  const bool desplaza = total - 32.0f > visible;
  const float off = desplaza ? std::fmod(std::max(0.0f, t - 1.0f) * vel, total * L.s)
                            : -(visible - (total - 32.0f)) * L.s;
  // B2-FX-02 (dbz3_b2_fx_nativo): Dibujar() estira en vertical los vertices (x1,0714 alrededor del centro) pero NO los
  // rectangulos de recorte: con el recorte justo (392-424) la tira, ya estirada mas abajo, salia cortada por la mitad.
  // El recorte del original solo limita a los lados; arriba y abajo se deja holgura.
  // 21/11: tambien sin fx_nativo la tira salia sin la mitad de abajo de las letras (captura de esc_n fase 6).
  const float holgura = 32.0f * L.s;
  dl->PushClipRect(ImVec2(x0, y0 - holgura), ImVec2(x1, y1 + holgura), true);
  float x = x0 + 32.0f * L.s - off;
  for (int vuelta = 0; vuelta < (desplaza ? 2 : 1); ++vuelta) {
    for (int k = 0; k < n; ++k) {
      const float w = AyudaConBoton(nullptr, idx[k], 0, 0, L.s);
      if (x + w > x0 && x < x1) AyudaConBoton(dl, idx[k], x, y0 + 16.0f * L.s, L.s);
      x += w + 32.0f * L.s;
    }
  }
  dl->PopClipRect();
  return true;
}

// Animacion k de un #AMA del original (texturas tx) en su sitio: c = cuadro de su lista A a 60 por segundo (< 0 = el de
// reposo; posicion lineal entre claves), (dx, dy) = desplazamiento, giro = radianes alrededor de su ancla.
// Pose de la animacion de un sprite en el cuadro c (< 0 = reposo): posicion, escala y alfa de la lista A, lineales entre
// claves; pasado el ultimo cuadro, el reposo (ultima clave).
float TiempoListaT7(float c, float dur, bool repetir);
Pose PoseDe(const Datos::Sprite& sp, float c) {
  Pose o{sp.px, sp.py, sp.ex, sp.ey, 1.0f};
  if (c >= 0 && sp.dur_a > 0 && !sp.claves.empty() && REXCVAR_GET(dbz3_b2_fichas_continuas)) {
    c = TiempoListaT7(c, sp.dur_a, (sp.flags_b & 2) != 0);
    o.al = sp.claves.back()[3];
  }
  for (size_t i = 1; c >= 0 && i < sp.claves.size(); ++i) {
    const auto &k0 = sp.claves[i - 1], &k1 = sp.claves[i];
    if (c >= k1[0]) continue;
    const float f = k1[0] > k0[0] ? std::clamp((c - k0[0]) / (k1[0] - k0[0]), 0.0f, 1.0f) : 1.0f;
    o.px = k0[1] + (k1[1] - k0[1]) * f;
    o.py = k0[2] + (k1[2] - k0[2]) * f;
    o.al = k0[3] + (k1[3] - k0[3]) * f;
    o.ex = k0[4] + (k1[4] - k0[4]) * f;
    o.ey = k0[5] + (k1[5] - k0[5]) * f;
    break;
  }
  return o;
}
// DS43: dibuja UN sprite (sin indice), para poder cambiarle la textura a una copia (la cara del guion).
void DibSpUno(ImDrawList* dl, const Datos::Sprite& sp, const std::vector<Tex>& tx, const Lienzo& L, float c, ImU32 col,
              float dx, float dy, float giro, int amt = -1) {
  if (sp.tex < 0 || sp.tex >= int(tx.size()) || !tx[size_t(sp.tex)]) return;
  const Tex& x = tx[size_t(sp.tex)];
  const Pose po = PoseDe(sp, c);
  float px = po.px + dx, py = po.py + dy;
  if (po.al < 1.0f)   // alfa de la clave (0..1) sobre el del color
    col = (col & 0x00FFFFFFu) | (ImU32(float(col >> 24) * std::clamp(po.al, 0.0f, 1.0f)) << 24);
  const ImVec2 uv0(sp.u0 / x.w, sp.v0 / x.h), uv1(sp.u1 / x.w, sp.v1 / x.h);
  const float x0 = sp.x0 * po.ex, x1 = sp.x1 * po.ex, y0 = sp.y0 * po.ey, y1 = sp.y1 * po.ey;
  if (amt == 791 && sp.tex == 5 && x.w == 8 && x.h == 192 && giro == 0 && REXCVAR_GET(dbz3_tablero_hd)) {
    // 790 p5/12/19: solo el degradado es de ancho completo. La columna 7 es transparente:
    // no interpolar contra ella. El bocadillo, su pico, el aro y el texto son piezas aparte.
    const float extra = std::max(0.f, (ImGui::GetIO().DisplaySize.x - 640 * L.s) * .5f) * po.ex;
    auto a = L.P(px + x0, py + y0), b = L.P(px + x1, py + y1);
    a.x -= extra;
    b.x += extra;
    return dl->AddImage(x.id(), a, b, ImVec2(2.5f / x.w, uv0.y), ImVec2(6.5f / x.w, uv1.y), col);
  }
  if (giro == 0) return dl->AddImage(x.id(), L.P(px + x0, py + y0), L.P(px + x1, py + y1), uv0, uv1, col);
  const float cs = std::cos(giro), sn = std::sin(giro);
  auto r = [&](float lx, float ly) { return L.P(px + lx * cs - ly * sn, py + lx * sn + ly * cs); };
  dl->AddImageQuad(x.id(), r(x0, y0), r(x1, y0), r(x1, y1), r(x0, y1), uv0, ImVec2(uv1.x, uv0.y), uv1, ImVec2(uv0.x, uv1.y), col);
}
void DibSp(ImDrawList* dl, const std::vector<Datos::Sprite>& v, const std::vector<Tex>& tx, int k, const Lienzo& L,
           float c = -1, ImU32 col = IM_COL32_WHITE, float dx = 0, float dy = 0, float giro = 0) {
  if (k < 0 || k >= int(v.size())) return;
  DibSpUno(dl, v[size_t(k)], tx, L, c, col, dx, dy, giro);
}
void DibMptAma(ImDrawList* dl, int sprite, ImVec2 origen, float escala, float cuadro, ImU32 color) {
  Lienzo L;
  L.o = origen;
  L.s = escala;
  if (sprite >= 0 && sprite < int(g_d.mpt_ama.size()))
    DibSpUno(dl, g_d.mpt_ama[size_t(sprite)], g_tmpt, L, cuadro, color, 0, 0, 0, 791);
}
// DS43: pinta las celdas que el guion dejo montadas. FUN_00225130 recorre las 16 entradas de cada celda y por cada una
// activa dibuja su patron (FUN_001a8d10(celda+0xc, entrada+0x20, entrada+0x24)) sumandole el desplazamiento
// (entrada+0x10/+0x14); el orden es la capa de la celda (+0x14: 0x7000 las del fondo, 0x8000 la cara). El fotograma
// avanza uno por cuadro (FUN_001a7ce0) y aqui sale del tiempo que lleva abierta la linea.
ImU32 TintB(ImU32 col, const Datos::Sprite& sp, float c);
void PulB2Log(int id, const char* txt);
bool DibCeldasMpt(ImDrawList* dl, const Escena& e, ImVec2 lo, float ls, float desde, int cara, int bloque, ImU32 color) {
  if (e.celdas.empty()) return false;
  std::vector<const MptCelda*> orden;
  orden.reserve(e.celdas.size());
  const RelojFrase reloj(e, desde);
  std::map<std::pair<int,int>, MptCelda> visibles;
  if (reloj.linea) {
    // 0x118 comienza un patron. 0x119 retira esa entrada. Una voz puede
    // arrancar mientras la cara anterior aun se esta retirando (0x11C).
    for (const auto& k : e.cambios) {
      if (k.t > reloj.Ordenes()) break;
      if (k.bloque < 0) {
        if (!e.comic || REXCVAR_GET(dbz3_b2_vineta_selector_t_pal)) cara = k.patron;
        continue;
      }
      if ((bloque >= 0 && k.bloque != bloque) || (bloque == -2 && k.bloque < 2)) continue;
      const auto par = std::make_pair(k.bloque, k.entrada);
      if (k.patron < 0) { visibles.erase(par); continue; }
      const MptCelda* plantilla = nullptr;
      for (const auto& c : e.celdas) if (c.bloque == k.bloque) {
        plantilla = &c;
        if (c.entrada == k.entrada) break;
      }
      if (!plantilla) continue;
      auto& c = visibles[par];
      c = *plantilla;
      c.entrada = k.entrada;
      c.patron = k.patron;
      c.t_patron = k.t;
    }
    for (const auto& par : visibles) orden.push_back(&par.second);
    if (orden.empty()) return false;
  } else {
    for (const auto& c : e.celdas) orden.push_back(&c);
  }
  std::stable_sort(orden.begin(), orden.end(), [](const MptCelda* a, const MptCelda* b) {
    if (a->capa != b->capa) return a->capa < b->capa;
    return a->bloque < b->bloque;
  });
  // PP_FIXCH: el selector 0x7000/0x8000 no es la prioridad de emision.
  // Mantener el orden anterior en otros bancos y en el panel comico.
  auto recurso = [](int id, const std::string& ruta) { return id >= 0 ? id : EntradaDeRutaMpt(ruta); };
  const bool fixch = bloque < 0 && !e.bustos && !g_d.mpt_ama.empty() &&
      std::all_of(orden.begin(), orden.end(), [&](const MptCelda* c) {
        if (c->bloque < 0 || c->bloque >= int(e.celda_ama.size()) || !c->orden_tarea ||
            c->patron < 0 || c->patron >= int(g_d.mpt_ama.size())) return false;
        const size_t n = size_t(c->bloque);
        const int tex = recurso(e.celda_amt[n], e.recursos_amt[n]);
        return recurso(e.celda_ama[n], e.recursos_ama[n]) == 790 && (tex == 791 || tex == 1196);
      });
  if (reloj.linea && bloque == 0) {
    // PP_FIXST comparte una tarea. 0x23B900 recorre su Z de mayor a
    // menor: la madera (10500) se pinta antes del logo (10100).
    const auto* b = BancoMptDe(e, e.celda_ama[0], e.recursos_ama[0], e.celda_amt[0], e.recursos_amt[0], 0);
    if (b) {
      auto z = [&](const MptCelda* c) {
        if (unsigned(c->patron) >= b->ama.size()) return 0.f;
        const auto& claves = b->ama[size_t(c->patron)].claves;
        return claves.empty() ? 0.f : claves.front()[7];
      };
      std::stable_sort(orden.begin(), orden.end(), [&](const MptCelda* a, const MptCelda* b) {
        return z(a) > z(b);
      });
    }
  }
  if (fixch) {
    std::sort(orden.begin(), orden.end(), [](const MptCelda* a, const MptCelda* b) {
      if (a->prioridad_tarea != b->prioridad_tarea) return a->prioridad_tarea < b->prioridad_tarea;
      if (a->orden_tarea != b->orden_tarea) return a->orden_tarea < b->orden_tarea;
      return a->entrada < b->entrada;
    });
    // FUN_001A89C0 vacia cada tarea por Z descendente, seleccionando el primer maximo.
    // Las claves A de PP_FIXCH tienen Z constante por patron (incluido el aro).
    auto z = [](const MptCelda* c) {
      const auto& claves = g_d.mpt_ama[size_t(c->patron)].claves;
      return claves.empty() ? 0.0f : claves.front()[7];
    };
    for (size_t ini = 0; ini < orden.size();) {
      size_t fin = ini + 1;
      while (fin < orden.size() && orden[fin]->bloque == orden[ini]->bloque) ++fin;
      for (size_t i = ini; i + 1 < fin; ++i) {
        size_t max_z = i;
        for (size_t j = i + 1; j < fin; ++j)
          if (z(orden[max_z]) < z(orden[j])) max_z = j;
        std::swap(orden[i], orden[max_z]);
      }
      ini = fin;
    }
  }
  Lienzo L;
  L.o = lo;
  L.s = ls;
  const float transcurrido = desde * 60.0f;
  static bool m208_trazado = false;
  const bool m208_traza = e.numero == 208 && bloque < 0 && transcurrido >= 40.0f && !m208_trazado && std::getenv("DBZ3_TEST_B2_M208_ARO");
  if (m208_traza) m208_trazado = true;
  bool algo = false;
  for (const MptCelda* c : orden) {
    if (bloque >= 0 && c->bloque != bloque) continue;
    if (c->bloque < 0 || c->bloque >= 8) continue;
    const BancoMpt* b = BancoMptDe(e, e.celda_ama[size_t(c->bloque)], e.recursos_ama[size_t(c->bloque)],
                                  e.celda_amt[size_t(c->bloque)], e.recursos_amt[size_t(c->bloque)], c->bloque);
    if (!b) continue;
    if (c->patron < 0 || c->patron >= int(b->ama.size())) continue;
    // T_CHARA: 0x11C sustituye el indice del retrato por el hablante, no por un fotograma de boca.
    // PP_FIXCH 6/13/20/23/24 solo animan la escala y el color de ese retrato fijo.
    const int amt_cara = e.celda_amt[size_t(c->bloque)] >= 0 ? e.celda_amt[size_t(c->bloque)]
                                                             : EntradaDeRutaMpt(e.recursos_amt[size_t(c->bloque)]);
    // Si falta la cara solicitada, la pagina original del patron no
    // identifica a quien habla. No poner un retrato de otro personaje.
    if (amt_cara == 1196 && (cara < 0 || size_t(cara) >= b->tex.size() ||
        !b->tex[size_t(cara)] || b->tex[size_t(cara)].w < 128.f)) continue;
    int patron = c->patron;
    const float cuadro = reloj.linea ? reloj.ahora - c->t_patron : transcurrido;
    // PP_FIXBX conserva la entrada de apertura en una ranura distinta
    // de la fija. Terminada su pista deja de contribuir al dibujo.
    if (reloj.linea && bloque == 1) {
      const auto& caja = b->ama[size_t(patron)];
      // LeerAmaMpt guarda en dur el maximo de A y B. En PP_FIXBX
      // 0/3 el color acaba en 15, pero la apertura dura hasta 20.
      if (!(caja.flags_b & 6) && cuadro >= caja.dur - 1.f) continue;
    }
    float cuadro_caja = cuadro;
    // Solo banco visual: fijar la pareja (patron, cuadro) tambien en PCSX2.
    // Sin la variable no cambia el reloj ni se abre ningun archivo.
    if (e.comic && bloque == 1 && amt_cara == 789) {
      if (const char* ruta = std::getenv("DBZ3_TEST_B2_CAJA_RELOJ")) {
        std::ifstream entrada(ruta);
        int p; float f;
        if ((entrada >> p >> f) && p >= 0 && p < int(b->ama.size()) && std::isfinite(f)) {
          patron = p; cuadro_caja = f;
          static int previo_p = -1;
          static float previo_f = -999;
          if (p != previo_p || f != previo_f) {
            REXLOG_INFO("dbz3 caja B2 prueba: patron={} cuadro={} escena={} linea={}", p, f, e.numero, e.paso);
            previo_p = p; previo_f = f;
          }
        }
      }
    }
    Datos::Sprite sp = b->ama[size_t(patron)];
    if (cara >= 0 && amt_cara == 1196 && cara < int(b->tex.size()) && b->tex[size_t(cara)] &&
        b->tex[size_t(cara)].w >= 128.0f)   // T_CHARA: 136x136 por cara (el indice 1 es una textura de 8x8)
      sp.tex = cara;
    if (m208_traza) {
      const bool tex_ok = sp.tex >= 0 && sp.tex < int(b->tex.size()) && bool(b->tex[size_t(sp.tex)]);
      REXLOG_INFO("dbz3 M208 G1: fijo={} tarea={} ranura={} amt={} patron={} tex={} disponible={} tintB={:#010x}",
                  fixch, c->prioridad_tarea, c->entrada, amt_cara, patron, sp.tex, tex_ok, TintB(color, sp, cuadro));
    }
    // PUL-B2 (dbz3_b2_fx_nativo): FUN_001a8d10 pinta el patron con el color de su lista B (p. ej. CMN 790: caja a alfa 0,9,
    // la cara que no habla a rgb 0,5, salidas a alfa 0). Sin el ajuste, solo el alfa de la lista A.
    // La caja del comic usa el alfa de su lista B tambien con los efectos opcionales apagados.
    if (e.comic && bloque == 1 && amt_cara == 789 && !sp.recortes.empty()) {
      // PP_FIXBX: FUN_001a8200 (incluido el redondeo VU), despues
      // FUN_00138150 (RGBAQ truncado a 128), TFX y ALPHA=0x44.
      const auto muestra = dbz3::b2caja::Evaluar(sp.recortes, cuadro_caja < 0 ? sp.dur_b : cuadro_caja, sp.dur_b, sp.flags_b);
      const auto& rec = sp.recortes[muestra.clave];
      sp.tex = rec.tex; sp.u0 = rec.u0; sp.v0 = rec.v0; sp.u1 = rec.u1; sp.v1 = rec.v1;
      ImU32 gs = dbz3::b2caja::RgbaGs(muestra.rgba);
#if defined(_WIN32)
      if (dbz3::iwtrad::ActivoB2()) {
        dl->AddCallback(dbz3::iwgs::Alfa128, nullptr);
        DibSpUno(dl, sp, b->tex, L, cuadro_caja, gs, c->x, c->y, 0);
        dl->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
      } else
#endif
      {
        // El renderer generico recibe /255: conservar primero el truncado GS.
        ImU32 normal = 0;
        for (int i = 0; i < 4; ++i) normal |= ImU32(std::min(255u, ((gs >> (8*i)) & 255u) * 255u / 128u)) << (8*i);
        DibSpUno(dl, sp, b->tex, L, cuadro_caja, normal, c->x, c->y, 0);
      }
    } else if (g_b2_pal && fixch && !sp.recortes.empty()) {
      // PP_FIXCH usa el mismo truncado RGBAQ que PP_FIXBX (0x1A8200 -> 0x138150,
      // ALPHA=0x44). Por ejemplo el bocadillo p0/p7 usa 115/128, no 1 ni 0,9 redondeado a /255.
      const auto muestra = dbz3::b2caja::Evaluar(sp.recortes, cuadro, sp.dur_b, sp.flags_b);
      const auto& rec = sp.recortes[muestra.clave];
      if (!(cara >= 0 && amt_cara == 1196)) sp.tex = rec.tex;  // conservar el override 0x11C
      sp.u0 = rec.u0; sp.v0 = rec.v0; sp.u1 = rec.u1; sp.v1 = rec.v1;
      const ImU32 gs = dbz3::b2caja::RgbaGs(muestra.rgba);
      ImU32 tint = 0;
      for (unsigned s = 0; s < 32; s += 8)
        tint |= std::min(255u, (((color >> s) & 255u) * ((gs >> s) & 255u) + 64u) / 128u) << s;
      // G1572 #4: globo (CMN 790 p0/p7, tex 3): interior 230 -> 190 medido en PCSX2 (el mismo velo 210/255 que la ruta sin
      // celdas); el codigo (FUN_001a8200 -> 0x138150, RGBAQ 128/128/128/115, sin niebla) no explica el x0,82: medido.
      if (REXCVAR_GET(dbz3_b2_vineta_texto_pal) && (c->patron == 0 || c->patron == 7)) {
        ImU32 t2 = tint & 0xFF000000u;
        for (unsigned s = 0; s < 24; s += 8) t2 |= (((tint >> s) & 255u) * 210u / 255u) << s;
        tint = t2;
      }
      DibSpUno(dl, sp, b->tex, L, cuadro, tint, c->x, c->y, 0, amt_cara);
    } else if (fixch && amt_cara == 791 && sp.tex == 0) {
      DibSpUno(dl, sp, b->tex, L, cuadro, TintB(color, sp, cuadro), c->x, c->y, 0);
    } else if (REXCVAR_GET(dbz3_b2_fx_nativo) || (e.comic && bloque == 1)) {
      PulB2Log(5, "celdas M/P/T y panel comico con el color de la lista B de cada patron (FUN_00225130 -> FUN_001a8d10)");
      DibSpUno(dl, sp, b->tex, L, cuadro, TintB(color, sp, cuadro), c->x, c->y, 0, amt_cara);
    } else {
      DibSpUno(dl, sp, b->tex, L, cuadro, color, c->x, c->y, 0, amt_cara);
    }
    algo = true;
  }
  return algo;
}
// B2-P07b parte 2 (solo pruebas, DBZ3_TEST_B2_QUADS): piezas del CMN 402 (marcador y rombo) del ultimo DibHud, que el
// volcado de DibAliados01 anade a los suyos (registro inclusivo, como tools/b2_quads_original.py).
struct QHud {
  int k;
  float c, x0, y0, x1, y1;
};
std::vector<QHud> g_vq_hud;
int g_vq_hud_listo = -1;   // cuadro de ImGui con el rombo ya asentado
bool VolcadoFicha() {
  static const bool activo = std::getenv("DBZ3_TEST_B2_HUD_FICHA") != nullptr;
  return activo;
}
int ImgHud(int k) {   // imagen = la primera entrada del CMN 402 con el mismo rect (igual que la herramienta del original)
  const auto& v = g_d.hud_ama;
  for (int i = 0; i < k; ++i)
    if (v[size_t(i)].x0 == v[size_t(k)].x0 && v[size_t(i)].y0 == v[size_t(k)].y0 && v[size_t(i)].x1 == v[size_t(k)].x1 &&
        v[size_t(i)].y1 == v[size_t(k)].y1)
      return i;
  return k;
}
void DibHudSp(ImDrawList* dl, int k, const Lienzo& L, float c = -1, ImU32 col = IM_COL32_WHITE, float dx = 0, float dy = 0,
              float giro = 0) {
  static const bool vq = std::getenv("DBZ3_TEST_B2_QUADS") != nullptr || std::getenv("DBZ3_TEST_B2_HUD") != nullptr;
  if (vq && k >= 0 && k < int(g_d.hud_ama.size())) {
    const Datos::Sprite& sp = g_d.hud_ama[size_t(k)];
    const Pose po = PoseDe(sp, c);
    g_vq_hud.push_back({k, c, po.px + dx + sp.x0 * po.ex, po.py + dy + sp.y0 * po.ey, po.px + dx + (sp.x1 - 1) * po.ex,
                        po.py + dy + (sp.y1 - 1) * po.ey});
  }
  DibSp(dl, g_d.hud_ama, g_thud, k, L, c, col, dx, dy, giro);
}
// PUL-B2 (dbz3_b2_fx_nativo): la pieza del CMN 402 con el color de su lista B (TintB); sin el ajuste, DibHudSp tal cual.
void DibHudSpB(ImDrawList* dl, int k, const Lienzo& L, float c = -1, ImU32 col = IM_COL32_WHITE, float dx = 0, float dy = 0,
               float giro = 0);

// Encargo 01: listas A (pose) y B (recorte) independientes. No cambia DibSp ni las barras de vida.
// `imagen` permite la composicion original: pose de 0x2D + etiqueta de 0x33+j en el panel.
// Evaluador optativo de color flotante de la lista B de #AMA.
// Las posiciones, recortes y la seleccion de clip conservan sus rutas de dibujo.
std::array<float, 4> ColorAmaPal(const Datos::Sprite& sp, float c) {
  const auto& r = sp.recortes;
  const auto color = [](const Datos::Sprite::Recorte& k) { return std::array<float, 4>{k.r, k.g, k.b, k.a}; };
  if (r.empty()) return {1, 1, 1, 1};
  if (r.size() == 1 || c <= r.front().cuadro) return color(r.front());
  // FUN_001A8200: +0x24 incluye el extremo. Bit 4 de +0x28 permite repetir;
  // el extremo exacto se conserva (el bucle original resta mientras c > fin).
  const float fin = sp.dur_b - 1.0f;
  if (fin <= 0.0f || (c >= fin && !(sp.flags_b & 4))) return color(r.back());
  if (c > fin) {
    c = std::fmod(c, fin);
    if (c == 0.0f) c = fin;
  }
  if (c <= r.front().cuadro) return color(r.front());
  for (size_t i = 1; i < r.size(); ++i) {
    if (c >= r[i].cuadro) continue;
    const auto lo = color(r[i - 1]), hi = color(r[i]);
    const float span = r[i].cuadro - r[i - 1].cuadro;
    if (span <= 0.0f) return hi;
    const float t = (c - r[i - 1].cuadro) / span;
    // VU0 en 0x1A8200: interpola dos veces hacia el destino con el mismo t (t*t).
    std::array<float, 4> out;
    for (size_t k = 0; k < out.size(); ++k) out[k] = lo[k] + (hi[k] - lo[k]) * (t * t);
    return out;
  }
  return color(r.back());
}
float AlfaB(const Datos::Sprite& sp, float c) {
  if (c >= 0.0f && (REXCVAR_GET(dbz3_b2_presentacion_pal) || REXCVAR_GET(dbz3_b2_color_ama_pal)))
    return ColorAmaPal(sp, c)[3];
  const auto& r = sp.recortes;
  if (r.empty()) return 1.0f;
  if (c <= r.front().cuadro) return r.front().a;
  for (size_t i = 1; i < r.size(); ++i)
    if (c < r[i].cuadro) {
      const float f = (c - r[i - 1].cuadro) / std::max(1e-3f, r[i].cuadro - r[i - 1].cuadro);
      return r[i - 1].a + (r[i].a - r[i - 1].a) * f;
    }
  return r.back().a;
}
// PUL-B2: color de la lista B (+0x10..0x1C). Con el opt-in usa la curva de FUN_001A8200.
// c < 0 sigue significando reposo en el port: se conserva la ultima clave.
ImU32 TintB(ImU32 col, const Datos::Sprite& sp, float c) {
  const auto& r = sp.recortes;
  if (r.empty()) return col;
  float k[4] = {r.back().r, r.back().g, r.back().b, r.back().a};
  if (c >= 0 && (REXCVAR_GET(dbz3_b2_presentacion_pal) || REXCVAR_GET(dbz3_b2_color_ama_pal))) {
    const auto v = ColorAmaPal(sp, c);
    std::copy(v.begin(), v.end(), k);
  } else if (c >= 0 && c <= r.front().cuadro) {
    k[0] = r.front().r, k[1] = r.front().g, k[2] = r.front().b, k[3] = r.front().a;
  } else if (c >= 0) {
    for (size_t i = 1; i < r.size(); ++i)
      if (c < r[i].cuadro) {
        const float f = (c - r[i - 1].cuadro) / std::max(1e-3f, r[i].cuadro - r[i - 1].cuadro);
        k[0] = r[i - 1].r + (r[i].r - r[i - 1].r) * f;
        k[1] = r[i - 1].g + (r[i].g - r[i - 1].g) * f;
        k[2] = r[i - 1].b + (r[i].b - r[i - 1].b) * f;
        k[3] = r[i - 1].a + (r[i].a - r[i - 1].a) * f;
        break;
      }
  }
  // FUN_001a8100 copia +0xC (color plano, su byte alto es la mezcla): FF000000 = silueta negra, la sombra de los objetos y de
  // las Bolas (CMN 397 #57/#59/#61, FUN_0027b740). Antes salia debajo una copia translucida con sus colores.
  if (r.front().col == 0xFF000000u) k[0] = k[1] = k[2] = 0;
  auto m = [&](int sh, float f) { return ImU32(std::clamp(float((col >> sh) & 0xFF) * std::clamp(f, 0.0f, 1.0f) + 0.5f, 0.0f, 255.0f)) << sh; };
  return m(0, k[0]) | m(8, k[1]) | m(16, k[2]) | m(24, k[3]);
}
// PUL-B2: una linea por elemento portado (la primera vez que se pinta con el ajuste)
void PulB2Log(int id, const char* txt) {
  static uint32_t vistos = 0;
  if (vistos >> id & 1u) return;
  vistos |= 1u << id;
  REXLOG_INFO("dbz3 tablero b2: PUL-B2: {}", txt);
}
void DibHudSpB(ImDrawList* dl, int k, const Lienzo& L, float c, ImU32 col, float dx, float dy, float giro) {
  if (REXCVAR_GET(dbz3_b2_fx_nativo) && k >= 0 && k < int(g_d.hud_ama.size())) col = TintB(col, g_d.hud_ama[size_t(k)], c);
  DibHudSp(dl, k, L, c, col, dx, dy, giro);
}
// B2-P07a (solo pruebas, DBZ3_TEST_B2_QUADS="campo;ruta"): volcado b2-quads-v1 (tools/comparar_modo.py b2-quads) de los
// sprites nativos de un cuadro, en coordenadas logicas de 640x448 (sin la escala del lienzo). Misma identidad que
// tools/b2_quads_original.py (savestate del original): cuadro del #AMA redondeado a 0,1 (en PAL avanza 1,2 por campo,
// FUN_002452a0), imagen = la primera entrada del #AMA con el mismo rect, instancia img<imagen>#k con k por (y0, x0).
struct VolcadoQuads {
  struct Q {
    int ama, anim, img;
    float cuadro, x0, y0, x1, y1;
  };
  bool grabando = false;
  std::vector<Q> quads;
};
VolcadoQuads g_vq;
bool DibNativa01(ImDrawList* dl, const std::vector<Datos::Sprite>& v, const std::vector<Tex>& tx,
                  int anim, const Lienzo& L, float cuadro, ImU32 col = IM_COL32_WHITE, float dy = 0, int imagen = -1,
                  bool alfa_b = false, float giro = 0) {
  if (anim < 0 || anim >= int(v.size())) return false;
  if (imagen < 0) imagen = anim;
  if (imagen >= int(v.size())) return false;
  const auto& sp = v[size_t(anim)];
  const auto& im = v[size_t(imagen)];
  const Datos::Sprite::Recorte* rec = nullptr;
  const float cb = cuadro >= 0 && im.dur_b > 0 && REXCVAR_GET(dbz3_b2_fichas_continuas)
                       ? TiempoListaT7(cuadro, im.dur_b, (im.flags_b & 4) != 0) : cuadro;
  for (const auto& r : im.recortes) {
    if (r.cuadro > cb && rec) break;
    rec = &r;
  }
  if (!rec || rec->tex < 0 || rec->tex >= int(tx.size()) || !tx[size_t(rec->tex)]) return false;
  const Tex& x = tx[size_t(rec->tex)];
  const Pose po = PoseDe(sp, cuadro);
  const float x0 = im.x0 * po.ex, x1 = im.x1 * po.ex, y0 = im.y0 * po.ey, y1 = im.y1 * po.ey;
  if (g_vq.grabando) {
    const int ama = &v == &g_d.aliados_ama ? 399 : &v == &g_d.life_ama ? 397 : &v == &g_d.tarjeta_ama ? 408 : 0;
    int img = imagen;
    for (int i = 0; i < imagen; ++i)
      if (v[size_t(i)].x0 == im.x0 && v[size_t(i)].y0 == im.y0 && v[size_t(i)].x1 == im.x1 && v[size_t(i)].y1 == im.y1) {
        img = i;
        break;
      }
    // B2-P07b parte 2: borde final INCLUSIVO, como el registro del #AMA que copia FUN_001a81a0 (y la herramienta del original)
    g_vq.quads.push_back({ama, anim, img, std::round(std::max(0.0f, cuadro) * 10.0f) / 10.0f, po.px + x0, po.py + dy + y0,
                          po.px + (im.x1 - 1) * po.ex, po.py + dy + (im.y1 - 1) * po.ey});
  }
  const float ab = alfa_b ? std::clamp(AlfaB(sp, cuadro), 0.0f, 1.0f) : 1.0f;   // B2-FX-02 (dbz3_b2_fx_nativo)
  col = (col & 0x00FFFFFFu) | (ImU32(float(col >> 24) * std::clamp(po.al, 0.0f, 1.0f) * ab) << 24);
  const ImVec2 uv0(rec->u0 / x.w, rec->v0 / x.h), uv1(rec->u1 / x.w, rec->v1 / x.h);
  if (giro == 0) {
    dl->AddImage(x.id(), L.P(po.px + x0, po.py + dy + y0), L.P(po.px + x1, po.py + dy + y1), uv0, uv1, col);
  } else {
    const float cs = std::cos(giro), sn = std::sin(giro);
    auto r = [&](float lx, float ly) { return L.P(po.px + lx * cs - ly * sn, po.py + dy + lx * sn + ly * cs); };
    dl->AddImageQuad(x.id(), r(x0, y0), r(x1, y0), r(x1, y1), r(x0, y1), uv0, ImVec2(uv1.x, uv0.y), uv1,
                     ImVec2(uv0.x, uv1.y), col);
  }
  return true;
}

// EU 0x239690 FUN_00239690
// FUN_00239690: tabla 0x377CC0 (condicion +0x19 de T1). Base 0x11 y emblemas 0x12..0x16.
bool DibCasilla01(ImDrawList* dl, const Lienzo& L, int condicion, float cuadro, ImU32 col) {
  if (condicion < 0 || condicion > 5 || g_d.life_ama.size() <= 22) return false;
  if (!DibNativa01(dl, g_d.life_ama, g_ticonos, 17, L, 0, col)) return false;
  if (condicion) {
    const int anim = 17 + condicion;
    const float c = std::fmod(std::max(0.0f, cuadro), std::max(1.0f, g_d.life_ama[size_t(anim)].dur));
    // FUN_001a8d10: color de la lista B del emblema siempre, tambien sin el resto de efectos experimentales.
    col = TintB(col, g_d.life_ama[size_t(anim)], c);
    PulB2Log(0, "emblema de la casilla de combate con el rgb de su lista B (CMN 397 #18-22, FUN_00239690)");
    DibNativa01(dl, g_d.life_ama, g_ticonos, anim, L, c, col);
  }
  return true;
}

// B2 PAL: comprobar todas las capas del conjunto antes de pintar. Si falta una
// textura necesaria, no pintar el resto: el llamante conserva el respaldo anterior.
struct CapaTableroPal {
  int anim, imagen;
  float cuadro = 0;
  bool aditiva = false;
};
template <size_t N>
bool DibCapasTableroPal(ImDrawList* dl, const Lienzo& L, CapaTableroPal (&capas)[N], float reloj, ImU32 color) {
  const auto& ama = g_d.life_ama;
  for (auto& q : capas) {
    if (q.anim < 0 || q.imagen < 0 || size_t(q.anim) >= ama.size() || size_t(q.imagen) >= ama.size()) return false;
    const auto& anim = ama[size_t(q.anim)];
    const auto& imagen = ama[size_t(q.imagen)];
    if (imagen.recortes.empty()) return false;
    q.cuadro = std::floor(std::fmod(std::max(0.0f, reloj), std::max(1.0f, anim.dur)));
    const auto* rec = &imagen.recortes.front();
    for (const auto& r : imagen.recortes) {
      if (r.cuadro > q.cuadro) break;
      rec = &r;
    }
    if (rec->tex < 0 || size_t(rec->tex) >= g_ticonos.size() || !g_ticonos[size_t(rec->tex)]) return false;
    if (rec->gs != 0x44 && rec->gs != 0x48) return false;
    q.aditiva = rec->gs == 0x48;
  }
  for (const auto& q : capas) {
    if (q.aditiva) dl->AddCallback(rex::ui::kImDrawBlendAdditive, nullptr);
    DibNativa01(dl, ama, g_ticonos, q.anim, L, q.cuadro, TintB(color, ama[size_t(q.anim)], q.cuadro), 0, q.imagen);
    if (q.aditiva) dl->AddCallback(rex::ui::kImDrawBlendAlpha, nullptr);
  }
  return true;
}

bool DibCasillaBasePal(ImDrawList* dl, const Lienzo& L, int tipo, int condicion, float reloj, ImU32 col) {
  if (condicion != 0) return false;
  // FUN_00239690, tabla 0x377D10: registro de animacion = registro de imagen.
  switch (tipo) {
    case 0: {
      CapaTableroPal capas[] = {{0, 0}};
      return DibCapasTableroPal(dl, L, capas, reloj, col);
    }
    case 2: {
      CapaTableroPal capas[] = {{1, 1}, {2, 2}, {3, 3}, {4, 4}, {5, 5}};
      return DibCapasTableroPal(dl, L, capas, reloj, col);
    }
    case 3: {
      CapaTableroPal capas[] = {{10, 10}, {11, 11}};
      return DibCapasTableroPal(dl, L, capas, reloj, col);
    }
    case 4: {
      CapaTableroPal capas[] = {{0, 0}, {16, 16}};
      return DibCapasTableroPal(dl, L, capas, reloj, col);
    }
  }
  return false;
}

void DibDende(ImDrawList* dl, const Lienzo& L, float t, int condicion) {
  // #AMA 397: disco (1) y Dende (5) en x +33, y -40. Mantener el reloj
  // y el ancla comunes incluso cuando el banco no trae las cinco capas.
  if ((REXCVAR_GET(dbz3_b2_presentacion_pal) || REXCVAR_GET(dbz3_b2_capas_tablero_pal)) &&
      DibCasillaBasePal(dl, L, 2, condicion, t * 60.f, IM_COL32_WHITE)) return;
  if (!DibNativa01(dl, g_d.life_ama, g_ticonos, 1, L, 0, IM_COL32_WHITE))
    DibIcono(dl, 11, L.P(-24, -16), L.P(24, 16));
  if (g_d.life_ama.size() > 5)
    DibNativa01(dl, g_d.life_ama, g_ticonos, 5, L,
                std::fmod(std::max(0.f, t) * 60.f, std::max(1.f, g_d.life_ama[5].dur)), IM_COL32_WHITE);
}

bool DibBolaSueloPal(ImDrawList* dl, const Lienzo& L, int numero, float reloj) {
  if (numero < 0 || numero > 6) return false;
  // FUN_0027B740 lee 1..7; el numero del snapshot del port empieza en cero.
  const int imagen = numero == 0 ? 56 : 61 + numero;
  CapaTableroPal capas[] = {{57, imagen}, {56, imagen}};
  return DibCapasTableroPal(dl, L, capas, reloj, IM_COL32_WHITE);
}

// Orden real del panel (DAT_0037A830, 14 bytes); no es FUN_0027CD40 (objetos T8).
constexpr int kAliados01[] = {28, 26, 27, 6, 4, 7, 8, 3, 5, 35, 24, 21, 33, 2};
// EU 0x2A1E30 FUN_002a1e30 (lista de aliados: casillas 0x27/0x2B, cursor y marco)
bool DibAliadosCuerpo(ImDrawList* dl, const S::Area& a, float t, const std::vector<int>& libres);
// B2-FX-02 (dbz3_b2_fx_nativo): cierre del "Is this okay?" y del selector como FUN_002a1640 estados 2-4 y FUN_002a1310:
// 1 = Si (salidas del dialogo #12/#70/#37, 16 cuadros; salidas del selector #5/#9/#15/#19/#49/#40/#44/#34/#31, 16; velo #2,
// 21; y solo entonces salen los aliados y sigue el guion), 2 = No (salidas del dialogo y despues se desmarca).
// g_cierre_modo / g_cierre_t estan junto a g_res (Empezar los pone a 0).
// B2-P07b (dbz3_b2_aliados_pal): una tarea #AMA del selector creada en modo 1 con la anim `entra`, `campo` campos PAL despues
// (FUN_00245ad0 + FUN_002452a0 / FUN_002459c0 / FUN_002a0a60 / FUN_002a0fc0): dibuja con el contador y DESPUES le suma
// fGpffff866c (gp-0x7994, 1,2 en PAL); al llegar a la duracion (FUN_00245c00: max(+0x20,+0x24)) pasa a `bucle` con el
// contador a 0 (no al resto), y el bucle vuelve a 0 igual. Devuelve la anim y deja el contador en `cuadro`.
int CamposPal(int anim) {   // campos que dura una pasada de la anim
  const float d = std::max(1.0f, g_d.aliados_ama[size_t(anim)].dur);
  float c = 0;
  int n = 0;
  while (c < d) c += 1.2f, ++n;
  return n;
}
int PasoPal(int campo, int entra, int bucle, float& cuadro) {
  int k = std::max(0, campo), anim = entra;
  const int ne = CamposPal(entra);
  if (k >= ne) k = (k - ne) % CamposPal(bucle), anim = bucle;
  cuadro = 0;
  for (int i = 0; i < k; ++i) cuadro += 1.2f;
  return anim;
}
float CierreAliadosCuadros(int modo) {
  auto d = [](int k) { return k < int(g_d.aliados_ama.size()) ? std::max(1.0f, g_d.aliados_ama[size_t(k)].dur) : 1.0f; };
  const float dialogo = std::max({d(12), d(70), d(37)});
  return modo == 1 ? dialogo + std::max({d(5), d(9), d(15), d(19), d(49), d(40), d(44)}) + d(2) : dialogo;
}
// B2-P07a: con DBZ3_TEST_B2_QUADS="campo;ruta" escribe una vez los quads del campo PAL `campo` (50 Hz desde que se abre la
// ventana; el #AMA avanza 1,2 cuadros por campo, asi que el cuerpo se dibuja ese cuadro en el instante exacto campo/50 s,
// no en el primer cuadro de 60 Hz que lo pasa) en b2-quads-v1. Sin la variable, solo llama al cuerpo.
bool DibAliados01(ImDrawList* dl, const S::Area& a, float t, const std::vector<int>& libres) {
  static const char* vq = std::getenv("DBZ3_TEST_B2_QUADS");
  if (!vq) return DibAliadosCuerpo(dl, a, t, libres);
  static float visto = -10, inicio = 0;
  static bool hecho = false;
  if (t - visto > 0.25f) inicio = t;
  visto = t;
  const int campo = std::max(0, std::atoi(vq));
  g_vq.grabando = !hecho && (t - inicio) * 50.0f >= float(campo);
  g_vq.quads.clear();
  const bool r = DibAliadosCuerpo(dl, a, g_vq.grabando ? inicio + float(campo) / 50.0f : t, libres);
  if (g_vq.grabando) {
    g_vq.grabando = false;
    hecho = true;
    auto& q = g_vq.quads;
    for (const QHud& h : g_vq_hud)   // B2-P07b parte 2: marcador y rombo (CMN 402) de este cuadro (DibHud va antes)
      q.push_back({402, h.k, ImgHud(h.k), std::round(std::max(0.0f, h.c) * 10.0f) / 10.0f, h.x0, h.y0, h.x1, h.y1});
    std::stable_sort(q.begin(), q.end(), [](const VolcadoQuads::Q& x, const VolcadoQuads::Q& y) {
      if (x.ama != y.ama) return x.ama < y.ama;
      if (x.anim != y.anim) return x.anim < y.anim;
      if (x.cuadro != y.cuadro) return x.cuadro < y.cuadro;
      if (x.img != y.img) return x.img < y.img;
      return x.y0 != y.y0 ? x.y0 < y.y0 : x.x0 < y.x0;
    });
    std::string js;
    char b[320];
    for (size_t i = 0, k = 0; i < q.size(); ++i) {
      k = i && q[i].ama == q[i - 1].ama && q[i].anim == q[i - 1].anim && q[i].cuadro == q[i - 1].cuadro && q[i].img == q[i - 1].img ? k + 1 : 0;
      std::snprintf(b, sizeof(b),
                    "%s{\"ama\":%d,\"anim\":%d,\"cuadro\":%.1f,\"instancia\":\"img%d#%zu\",\"xy\":[[%.3f,%.3f],[%.3f,%.3f],[%.3f,%.3f],[%.3f,%.3f]]}",
                    i ? "," : "", q[i].ama, q[i].anim, double(q[i].cuadro), q[i].img, k, double(q[i].x0), double(q[i].y0),
                    double(q[i].x1), double(q[i].y0), double(q[i].x1), double(q[i].y1), double(q[i].x0), double(q[i].y1));
      js += b;
    }
    const char* sep = std::strchr(vq, ';');
    const std::string ruta = sep ? sep + 1 : "b2_quads_port.json";
    if (std::FILE* f = std::fopen(ruta.c_str(), "wb")) {
      std::fprintf(f,
                   "{\"formato\":\"b2-quads-v1\",\"escena\":\"aliados_fase%d\",\"region\":\"PAL\",\"campo\":%d,\"plano\":[640,448],"
                   "\"viewport\":[0,0,640,448],\"completo\":true,\"origen\":\"port\",\"quads\":[%s]}\n",
                   g_d.fase + 1, campo, js.c_str());
      std::fclose(f);
      REXLOG_INFO("dbz3 tablero b2: B2-P07a: {} quads escritos en {} (campo PAL {})", q.size(), ruta, campo);
    } else {
      REXLOG_WARN("dbz3 tablero b2: B2-P07a: no se pudo escribir {}", ruta);
    }
  }
  return r;
}
bool DibAliadosCuerpo(ImDrawList* dl, const S::Area& a, float t, const std::vector<int>& libres) {
  static std::vector<Tex> tx;
  static int fase = -1;
  static float visto = -10, inicio = 0;
  if (fase != g_d.fase) {
    tx.clear();
    auto* dr = dbz3::launcher::PreviewDrawer();
    if (!dr) return false;
    for (const Imagen& im : g_d.aliados) {
      Tex x;
      if (im) {
        x.t = dr->CreateTexture(uint32_t(im.w), uint32_t(im.h), rex::ui::ImmediateTextureFilter::kLinear, false, im.rgba.data());
        x.w = float(im.w); x.h = float(im.h);
      }
      tx.push_back(std::move(x));
    }
    fase = g_d.fase;
    visto = -10;
  }
  if (g_d.aliados_ama.size() < 71 || tx.size() < 8 || !tx[0] || !tx[1] || !tx[6] || !tx[7]) return false;
  if (t - visto > 0.25f) inicio = t;
  visto = t;
  const bool fx = REXCVAR_GET(dbz3_b2_fx_nativo);   // B2-FX-02, apagado: igual que antes
  const float c0 = std::max(0.0f, (t - inicio) * 60.0f);
  // B2-FX-02: EU 0x2A2550 FUN_002a2550 estado 0 pone el velo (tarea uRam0069cfb0, anim 0 en modo 1: al acabar pasa a la 1 en
  // bucle) y el estado 1 no crea la nube, el marco, las filas ni el contador hasta que el velo acaba (FUN_00245BD0 == 2).
  const float dur_velo = std::max(1.0f, g_d.aliados_ama[0].dur);
  // B2-P07b (dbz3_b2_aliados_pal): pasos PAL (PasoPal). Campo 0 = el de FUN_002a2550 estado 0, que crea el velo (tarea base+10);
  // el gestor 0x1483B0 recorre la lista por prioridad (FUN_001484a0 inserta ordenado), asi que el velo dibuja ya en ese campo
  // y el gestor (base) corre ANTES que el: ve el modo 2 en el campo CamposPal(0) (14) y crea nube, marco, contador, cifra y
  // filas (base+0xB..0x1F), que se dibujan en ese mismo campo con el contador a 0. Antes: c0 - 16 (0,8 cuadros de mas).
  const bool pal = fx && REXCVAR_GET(dbz3_b2_aliados_pal);
  const int campos = int(std::floor((t - inicio) * 50.0f + 1e-3f));
  const int kc = pal ? campos - CamposPal(0) : 0;
  // FUN_002a2550 estado 2 (b2.c:245349-245357): espera a que acaben la nube (3, tareas 0x69cfb4 y 0x69cfb8), el marco (7), el
  // contador (13) y las etiquetas de fila (45); NO mira la cifra (16, 0x69cfc4) ni las casillas (38, 0x69d010). OC1 19/12: antes
  // incluia 16 y 38 (e2 = 39 en vez de 29) y la flecha y la fila del cursor arrancaban 10 campos tarde.
  const int e2 = pal ? std::max({CamposPal(3), CamposPal(7), CamposPal(13), CamposPal(45)}) : 0;
  const float c = pal ? (kc < 0 ? -1.0f : 1.2f * float(kc)) : fx ? c0 - dur_velo : c0;
  const Lienzo L = LienzoDe(a);
  auto dib = [&](int anim, float cuadro, float dy = 0, int im = -1, ImU32 col = IM_COL32_WHITE) {
    return DibNativa01(dl, g_d.aliados_ama, tx, anim, L, cuadro, col, dy, im, fx);
  };
  // B2-FX-02: cierre (ver g_cierre_modo): cuadros desde la confirmacion y tramos dialogo / selector / velo.
  auto dur = [&](int k) { return std::max(1.0f, g_d.aliados_ama[size_t(k)].dur); };
  const float sc_cierre = fx && g_cierre_modo ? (t - g_cierre_t) * 60.0f : -1.0f;
  const float fin_dialogo = std::max({dur(12), dur(70), dur(37)});
  const float fin_sel = fin_dialogo + std::max({dur(5), dur(9), dur(15), dur(19), dur(49), dur(40), dur(44)});
  const bool cerrando_sel = g_cierre_modo == 1 && sc_cierre >= fin_dialogo;
  if (fx) {
    // Velo del original: registro sin textura de 640x448 (CMN 399 #0 fundido 0 -> 0,7 en 15 cuadros, #1 fijo a 0,7) con su
    // color de la clave B (+0xC = 0xFF2D2891 -> 45,40,145). Cubre la pantalla entera, como el velo medido de antes.
    // Al cerrar (FUN_002a1310 estado 1 -> 2): #2, 0,7 -> 0 en 20 cuadros.
    const bool velo_sale = g_cierre_modo == 1 && sc_cierre >= fin_sel;
    int velo_an = velo_sale ? 2 : c0 < dur_velo ? 0 : 1;
    float velo_c = velo_sale ? sc_cierre - fin_sel : c0 < dur_velo ? c0 : 0.0f;
    if (pal && !velo_sale) {   // B2-P07b: FUN_002459c0, anim 0 en modo 1 -> 1 en bucle; quad 640x448 del #AMA en el volcado
      velo_an = PasoPal(campos, 0, 1, velo_c);
      if (g_vq.grabando) g_vq.quads.push_back({399, velo_an, 0, std::round(velo_c * 10.0f) / 10.0f, 0, 0, 640, 448});
    }
    const Datos::Sprite& velo = g_d.aliados_ama[size_t(velo_an)];
    const uint32_t k = velo.recortes.empty() ? 0xFF2D2891u : velo.recortes.front().col;
    const float al = std::clamp(AlfaB(velo, velo_c), 0.0f, 1.0f);
    if (t == inicio)
      REXLOG_INFO("dbz3 tablero b2: B2-FX-02: selector de aliados nativo (velo {},{},{} en {:.0f} cuadros; ayuda 0/27{})",
                  (k >> 16) & 0xFF, (k >> 8) & 0xFF, k & 0xFF, dur_velo, g_elegir >= 2 ? "/39" : "");
    dl->AddRectFilled(ImVec2(0, 0), ImGui::GetIO().DisplaySize,   // tambien los margenes 16:9 (el mapa se ve ahi)
                      IM_COL32((k >> 16) & 0xFF, (k >> 8) & 0xFF, k & 0xFF, int(255.0f * al)));
    if (c < 0) return true;   // estado 1 espera al velo
    if (velo_sale) return true;   // FUN_002a1310 estado 2: solo el velo
    if (cerrando_sel) {   // FUN_002a1310 estado 0 -> 1: salidas en modo 3 (se ocultan al acabar)
      const float s = sc_cierre - fin_dialogo;
      auto sale = [&](int an, float dy = 0, int im = -1, ImU32 col = IM_COL32_WHITE) {
        if (s < dur(an)) dib(an, s, dy, im, col);
      };
      sale(5);
      sale(5, 0, 64);
      sale(9);
      sale(15);
      const int q = std::max(0, g_elegir - int(g_marcadas.size()));
      sale(19, 0, 19 + std::clamp(q, pal ? 0 : 1, 2));
      const int primero = std::clamp(g_comp - 2, 0, std::max(0, int(libres.size()) - 5));
      for (int fila = 0; fila < 5 && primero + fila < int(libres.size()); ++fila) {
        const int i = primero + fila, id = g_f[size_t(libres[size_t(i)])].c;
        const bool marcada = std::find(g_marcadas.begin(), g_marcadas.end(), libres[size_t(i)]) != g_marcadas.end();
        sale(marcada ? 44 : 40, 32.0f * fila);
        // PUL-B2: FUN_002a1310 estado 0 pone 0x31 (modo 5) a TODAS las filas, tambien a la elegida (no hay 0x30): rgb 0,5 de su
        // lista B = 128, que es lo que se pinta (la duda de B2-FX-02 queda cerrada sin cambio).
        for (int j = 0; j < 14; ++j)   // etiqueta: 0x31 (49) en modo 5, el color del reposo (0,5)
          if (kAliados01[j] == id) sale(49, 32.0f * fila, 51 + j, IM_COL32(128, 128, 128, 255));
      }
      if (primero + 5 < int(libres.size())) sale(34);
      if (primero > 0) sale(31);
      return true;
    }
  } else {
    // 0 es un velo sin textura: se conserva el oscurecido local, no se inventa un sprite.
    dl->AddRectFilled(ImVec2(0, 0), ImGui::GetIO().DisplaySize, IM_COL32(0, 0, 125, 130));   // A2: velo azul medido (nieve 215 -> 105/100/175)
  }
  if (pal) {   // B2-P07b: nube y su frase (base+0xB/0xC: 3 -> 4), marco (base+0xD: 7 -> 8), contador (base+0xE: 13 -> 14)
    float q;
    const int nube = PasoPal(kc, 3, 4, q);
    dib(nube, q);
    dib(nube, q, 0, 64);
    const int marco = PasoPal(kc, 7, 8, q);
    dib(marco, q);
    const int cont = PasoPal(kc, 13, 14, q);
    dib(cont, q);
  } else {
  dib(c < 31 ? 3 : 4, c < 31 ? c : 0);
  // s9: la frase de la nube ("Please select an ally for a battle.") es la tarea de 0x2452a0 de FUN_002a2550: anim 3 (la
  // pose de la nube) con la imagen del registro 0x40 (tex 8, 392x48). Medido en B2 (PCSX2): su texto queda 11 px sobre
  // el centro de la nube; faltaba y la nube salia en blanco.
  dib(c < 31 ? 3 : 4, c < 31 ? c : 0, 0, 64);
  dib(c < 21 ? 7 : 8, c < 21 ? c : 0);
  dib(13, std::min(c, 33.0f));
  }
  const int quedan = std::max(0, g_elegir - int(g_marcadas.size()));
  // B2-FX-02: al marcar, FUN_002a1e30 pone la cifra en la anim 0x12 (18: escala 0 -> 1,2 -> 1 en 15 cuadros) con la
  // imagen 0x13 + las que quedan.
  static int marcadas_ant = -1;
  static float salto_t = -10;
  if (c0 < 1.0f) marcadas_ant = int(g_marcadas.size());
  if (int(g_marcadas.size()) > marcadas_ant && marcadas_ant >= 0) salto_t = t;
  marcadas_ant = int(g_marcadas.size());
  const float s18 = (t - salto_t) * 60.0f;
  if (pal) {
    // B2-P07b: FUN_002a0fc0 (base+0xF): 16 en modo 1 -> 17; al marcar (FUN_002a1e30) modo 4 con la 0x12 (18) -> 17 (0x12-1).
    // La imagen es 0x13 + las que quedan y se sigue pintando con 0 quedan (0x13) hasta el cierre.
    float q;
    const int an = salto_t >= inicio ? PasoPal(int(std::floor((t - salto_t) * 50.0f + 1e-3f)), 18, 17, q) : PasoPal(kc, 16, 17, q);
    dib(an, q, 0, 19 + std::clamp(quedan, 0, 2));
  } else if (quedan > 0 && fx && salto_t >= inicio && s18 < std::max(1.0f, g_d.aliados_ama[18].dur))
    dib(18, s18, 0, 19 + std::clamp(quedan, 1, 2));
  else if (quedan > 0) dib(16, std::min(c, 45.0f), 0, 19 + std::clamp(quedan, 1, 2));
  const int primero = std::clamp(g_comp - 2, 0, std::max(0, int(libres.size()) - 5));
  // B2-FX-02: color de la etiqueta = rgb de su lista B (1,0 = la textura tal cual): reposo #47 a 0,5; la elegida #51 (0,5 -> 1,0
  // en 5 cuadros) y la que deja de estarlo #50 (1,0 -> 0,5 en 7). Medido en la captura de la fase I: elegida 215, resto 105-107
  // (la textura 6 del 184 es 233: la mitad). El tinte de antes (170) era mas claro.
  static int comp_ant = -1, comp_prev = -1;
  static float comp_t = -10;
  if (comp_t < inicio || g_comp != comp_ant) {
    comp_prev = comp_t < inicio ? -1 : comp_ant;
    comp_ant = g_comp;
    comp_t = t;
  }
  auto rgb_b = [&](int an, float cc) {
    const auto& r = g_d.aliados_ama[size_t(an)].recortes;
    if (r.empty()) return 1.0f;
    if (cc <= r.front().cuadro) return r.front().r;
    for (size_t q = 1; q < r.size(); ++q)
      if (cc < r[q].cuadro) return r[q - 1].r + (r[q].r - r[q - 1].r) * (cc - r[q - 1].cuadro) / std::max(1e-3f, r[q].cuadro - r[q - 1].cuadro);
    return r.back().r;
  };
  for (int fila = 0; fila < 5 && primero + fila < int(libres.size()); ++fila) {
    const int i = primero + fila, id = g_f[size_t(libres[size_t(i)])].c;
    ImU32 color = i == g_comp ? IM_COL32_WHITE : IM_COL32(170, 170, 170, 255);
    if (fx) {
      const float sc = (t - comp_t) * 60.0f;
      const float k = i == g_comp ? rgb_b(51, sc) : i == comp_prev ? rgb_b(50, sc) : rgb_b(47, 0);
      const int v = std::clamp(int(255.0f * k + 0.5f), 0, 255);
      color = IM_COL32(v, v, v, 255);
    }
    {   // casilla: 0x27 (39) sin marcar / 0x2B (43) marcada (FUN_002A1E30); 38 es la entrada. El motor espera a que
        // FUN_00245BD0 termine la 0x2B, cuya duracion es FUN_00245C00: max(+0x20,+0x24) del registro #AMA.
      const bool marcada = std::find(g_marcadas.begin(), g_marcadas.end(), libres[size_t(i)]) != g_marcadas.end();
      const float ultima = g_d.aliados_ama.size() > 43 ? std::max(0.0f, g_d.aliados_ama[43].dur - 1.0f) : 0.0f;
      // B2-FX-02: las filas se crean con la nube (FUN_002a2550 estado 1: 0x26 = 38 y 0x2D = 45 en modo 1, fundido 20-25) y
      // al acabar pasan a su reposo (39 / 46). Sin el ajuste, el cuadro 0 de siempre (sin su alfa B).
      const float dur38 = std::max(1.0f, g_d.aliados_ama[38].dur);
      // B2-FX-02: marcar = 0x29 (41, la casilla se llena en 8 cuadros) y despues 0x2B (43); desmarcar = 0x2A (42, 3 cuadros)
      // (FUN_002a1e30). Sin el ajuste, 43 o 38 de golpe.
      static std::map<int, float> marca_t, desmarca_t;
      const int pieza = libres[size_t(i)];
      if (fx) {
        if (marcada) {
          // -1e9 = ya marcada al abrir (sin animacion); un tiempo de otra apertura se renueva
          if (!marca_t.count(pieza) || (marca_t[pieza] < inicio && marca_t[pieza] > -1e8f)) marca_t[pieza] = c0 > 1.0f ? t : -1e9f;
          desmarca_t.erase(pieza);
        } else if (marca_t.count(pieza)) {
          marca_t.erase(pieza);
          desmarca_t[pieza] = t;
        }
      }
      const float sm = fx && marca_t.count(pieza) ? (t - marca_t[pieza]) * 60.0f : 1e9f;
      const float sd = fx && desmarca_t.count(pieza) && desmarca_t[pieza] >= inicio ? (t - desmarca_t[pieza]) * 60.0f : 1e9f;
      if (marcada && sm < std::max(1.0f, g_d.aliados_ama[41].dur)) dib(41, sm, 32.0f * fila);
      else if (!marcada && sd < std::max(1.0f, g_d.aliados_ama[42].dur)) dib(42, sd, 32.0f * fila);
      else if (marcada) dib(43, ultima, 32.0f * fila);
      else if (pal) {   // B2-P07b: FUN_002a0540 (base+0x1C..): 0x26 en modo 1 -> 0x27 (modo 3)
        float q;
        const int an = PasoPal(kc, 38, 39, q);
        dib(an, q, 32.0f * fila);
      } else if (fx && c < dur38) dib(38, c, 32.0f * fila);
      else dib(fx ? 39 : 38, 0, 32.0f * fila);
    }
    int etiqueta = -1;
    for (int j = 0; j < 14; ++j) if (kAliados01[j] == id) etiqueta = 51 + j;
    int an_et = 45;
    float c_et = fx ? c : 0;
    if (pal) {
      // B2-P07b: FUN_002a0a60 (base+0x18..): 0x2D (45) en modo 1 -> 0x2F (47, modo 3). En el estado 2 de FUN_002a2550 la
      // fila del cursor pasa a modo 7 con la 0x33 (51) -> 0x2E (46, modo 2); al mover (FUN_002a1e30) la que se deja va a
      // modo 6 con la 0x32 (50) -> 47 y la nueva a modo 7 con la 51 -> 46. Color = rgb de la lista B de la anim que se pinta.
      an_et = PasoPal(kc, 45, 47, c_et);
      const int kcomp = int(std::floor((comp_t - inicio) * 50.0f + 1e-3f)) - CamposPal(0);
      const int desde = std::max(e2, kcomp);
      if (i == g_comp && kc >= desde) an_et = PasoPal(kc - desde, 51, 46, c_et);
      else if (i == comp_prev && kcomp >= e2 && kc >= kcomp) an_et = PasoPal(kc - kcomp, 50, 47, c_et);
      const int v = std::clamp(int(255.0f * rgb_b(an_et, c_et) + 0.5f), 0, 255);
      color = IM_COL32(v, v, v, 255);
    }
    if (etiqueta >= 0) dib(an_et, c_et, 32.0f * fila, etiqueta, color);
    else S::MenuText(dl, L.P(345, 207 + 32.0f * fila), 16 * L.s * L.k, Nombre(g_f[size_t(libres[size_t(i)])]).c_str(), true, false);
  }
  if (fx) {
    // B2-FX-02: flechas del original (FUN_002a2550 / FUN_002a1e30): abajo = tarea uRam0069cfcc, anim 0x20 (32, entra) -> 33
    // en bucle, si hay 6 o mas candidatos; arriba = uRam0069cfc8, anim 0x1D (29) -> 30 al bajar de la primera pagina. Al
    // dejar de hacer falta, la salida en modo 3 (abajo 0x22 = 34, arriba 0x1F = 31: alfa 1 -> 0 en 7 cuadros) y se oculta.
    static float abajo_t = -1, arriba_t = -1, abajo_fin = -1, arriba_fin = -1;
    auto flecha = [&](bool ver, float& desde, float& fin, int entra, int sale) {
      if (desde >= 0 && desde < inicio) desde = -1;   // otra apertura: vuelve a entrar
      if (fin >= 0 && fin < inicio) fin = -1;
      if (!ver) {
        if (desde >= 0) {
          desde = -1;
          fin = t;
        }
        const float s = fin >= 0 ? (t - fin) * 60.0f : 1e9f;
        if (s < std::max(1.0f, g_d.aliados_ama[size_t(sale)].dur)) dib(sale, s);
        else fin = -1;
        return;
      }
      fin = -1;
      if (desde < 0) desde = pal ? std::max(t, inicio + float(CamposPal(0) + e2) / 50.0f) : t;
      if (pal) {   // B2-P07b: las crea el estado 2 de FUN_002a2550 (campo e2); entra en modo 1 -> entra+1 en bucle, pasos PAL
        if (t < desde) return;
        float q;
        const int an = PasoPal(int(std::floor((t - desde) * 50.0f + 1e-3f)), entra, entra + 1, q);
        dib(an, q);
        return;
      }
      const float s = std::max(0.0f, (t - desde) * 60.0f), de = std::max(1.0f, g_d.aliados_ama[size_t(entra)].dur);
      if (s < de) dib(entra, s);
      else dib(entra + 1, std::fmod(s - de, std::max(1.0f, g_d.aliados_ama[size_t(entra) + 1].dur)));
    };
    flecha(primero + 5 < int(libres.size()), abajo_t, abajo_fin, 32, 34);
    flecha(primero > 0, arriba_t, arriba_fin, 29, 31);
  } else if (primero + 5 < int(libres.size())) {   // flecha naranja de "hay mas filas" bajo la lista (original: centro (320,378) de 448)
    const ImVec2 q = L.P(320, 380);
    const float r = 9 * L.s;
    dl->AddTriangleFilled(ImVec2(q.x - r, q.y - r * 0.7f), ImVec2(q.x + r, q.y - r * 0.7f), ImVec2(q.x, q.y + r * 0.7f), IM_COL32(235, 120, 30, 255));
  }
  if (g_conf >= 0 && fx && g_cierre_modo) {   // B2-FX-02: FUN_002a1640 estado 2: salidas en modo 3 (#12, #70, #37)
    if (sc_cierre < dur(12)) dib(12, sc_cierre);
    const float a70 = std::clamp(AlfaB(g_d.aliados_ama[70], sc_cierre), 0.0f, 1.0f);
    if (sc_cierre < dur(70))
      for (int k = 65; k <= 67; ++k) dib(k, 0, 0, k, IM_COL32(255, 255, 255, int(255.0f * a70)));
    if (sc_cierre < dur(37)) dib(37, sc_cierre, 40.0f * float(g_conf));
  } else if (g_conf >= 0) {   // "Is this okay?": marco 10, tres textos 65/66/67 con la animacion 68 y el cursor 35 sobre el elegido
    const float cc = std::max(0.0f, g_conf_t * 60.0f);
    dib(10, cc);
    // medido en CMN 399: 65 = titulo (320,140), 66 = "This is okay." (330,195), 67 = "No, wait a minute." (330,235), cada uno con su
    // propia pose; el cursor (35) esta en (180,195) y baja 40 hasta el No
    if (fx) {
      // B2-FX-02: FUN_002a1640 estado 0: los tres textos (imagenes 0x41-0x43) entran con la anim 0x44 (68: alfa 0 -> 1 entre
      // 20 y 25) y siguen en la 69; ninguno cambia de color (la eleccion la marca el cursor 0x23). Como en FUN_002a0a60, el
      // sitio sale del registro de la imagen y el alfa de la anim.
      const float a68 = std::clamp(AlfaB(g_d.aliados_ama[68], cc), 0.0f, 1.0f);
      for (int k = 65; k <= 67; ++k) dib(k, 0, 0, k, IM_COL32(255, 255, 255, int(255.0f * a68)));
    } else {
      dib(65, cc, 0, 65);
      dib(66, cc, 0, 66, g_conf == 0 ? IM_COL32_WHITE : IM_COL32(190, 190, 190, 255));
      dib(67, cc, 0, 67, g_conf == 1 ? IM_COL32_WHITE : IM_COL32(190, 190, 190, 255));
    }
    dib(35, cc, 40.0f * float(g_conf));
  }
  {   // barra de ayuda de abajo (original: x 40-565, y 394-424 de 448, negra al 30 %): Seleccionar / Confirmar / Cancelar
    const ImVec2 b0 = L.P(40, 394), b1 = L.P(580, 424);
    // B2-FX-02: con las tiras nativas no hay banda (original fase IV c00150: y 205-227 de 240 sin oscurecer); la banda
    // solo acompana a la ayuda de respaldo con fuente.
    if (!fx) dl->AddRectFilled(b0, b1, IM_COL32(0, 0, 0, 90));
    // B2-FX-02: FUN_002a2550 pide la ayuda FUN_002a7bd0(0, 0x8000001) si se elige 1 aliado (tiras 0 Select y 27 Confirm de
    // DATA_<idioma> 1145) y 0x8008000001 si son 2 (mas la 39, "Triangulo: Cancel"); FUN_002a1e30 la cambia a 0x8008000001
    // al pasar a "Is this okay?". La captura de la fase I (1 aliado) solo tiene Select y Confirm.
    static const int kAyuda1[2] = {0, 27}, kAyuda2[3] = {0, 27, 39};
    const bool cancelar = g_elegir >= 2 || g_conf >= 0;
    if (fx && g_cierre_modo == 1) return true;   // FUN_002a1640 (Si): FUN_002a7f50(0, 1) quita la ayuda
    if (fx && DibAyudaTiras(dl, L, 0, cancelar ? kAyuda2 : kAyuda1, cancelar ? 3 : 2, true)) return true;
    if (fx) dl->AddRectFilled(b0, b1, IM_COL32(0, 0, 0, 90));   // B2-FX-02: sin tiras, la ayuda de siempre con su banda
    // el original muestra siempre las tres: Select / Confirm / Cancel (medido en las listas de las fases I-IX; Triangle
    // desmarca la fila marcada y, sin marcas, no hace nada, pero la ayuda sale igual).
    S::HelpLine(dl, L.P(310, 409), 24 * L.s * L.k, {{"PAD", T::T("Seleccionar", "Select")}, {"A", T::T("Confirmar", "Confirm")}, {"B", T::T("Cancelar", "Cancel")}});
  }
  return true;
}

// ---- Tarjeta "Battle!" (s9) ----
// Tras el contacto B2 enseña esta pantalla (savestate 5 del emulador; textos y capas medidos con el CMN 408 / 410 y
// DATA_<idioma> 189-190): degradado azul (22,8,84) -> (63,91,209) de arriba a abajo; a los 60-80 cuadros el titulo (anim 6,
// textura 2) entra de la derecha hasta x = 5, y a los 70-80 el pergamino (anim 7, textura 0) entra de la izquierda hasta
// x = 258, y = 240, con el texto de la condicion (189 + condicion, 352x96) llegando a x = 234; abajo, la barra oscura
// (x 33-597, y 394-427, 30 % negro) con "X: Next / START: Start battle". El personaje del jugador va a la derecha (cabeza a
// y = 19, de pie hasta salirse por abajo). B3M resolvio la pose (guardia, anim 0 del banco de historia 801-848). Queda
// FUN_002ad940 (b2.c:251540-251654) inicializa tareas 3D #0 en x=161,y=346,z=1199.5 y #1 en x=480,y=346,z=1199.5
// (constantes IEEE del ELF). FUN_002b1ef0 estado 5 sube el alfa a +0xa0 por tick hasta fGpffff839c, con tasa
// fGpffff8398. El port usa el ancla #1 (x=480,y=346) para el modelo B3/B2. [VERIFICAR] la rampa alfa/instante:
// los globals son datos de runtime y DibujarFiguraB2 no expone alfa por figura.
void DibFicha(ImDrawList* dl, const Ficha& f, ImVec2 base, float w, float t, ImU32 col);
bool DibGoku3DTarjeta(ImDrawList* dl, ImVec2 pie, float alto_px, float t, float giro);
// H1572 #20: la figura de la tarjeta "Battle!" del tablero NO sale de las tareas gp-0x7028 (vacias en PCSX2, EU cuadro 10785 de
// b2_tablero_f4_contacto): es el luchador del combate (gp-0x783c, 0x9f50 por lado; lado 0 = el del jugador) con su propio par
// de DATA_CMN, tabla ELF 0x388410 (411..425): #AMC 411+2k (camara) y #AMM 412+2k (2 anims: 0 = entrada de 30 cuadros, 1 = bucle
// de 159), k por el prefijo de huesos: GHL, GOK, GSM, GTN, GTX, KLL, KOS. En RAM: instancia con anim 0x10001 (banco 414, anim 1).
// La camara del #AMC: clip 0 (30 cuadros, barrido) y clip 1 (fijo), fov vertical sobre media altura 224, centro (320, 224),
// modelo en el origen (medido contra PCSX2: cintura en y 239/480, figura centrada en x ~520).
bool TarjetaFiguraPal(ImDrawList* dl, const Lienzo& L, int id, float c) {
  static const std::map<std::string, int> kPar = {{"GHL", 411}, {"GOK", 413}, {"GSM", 415}, {"GTN", 417}, {"GTX", 419}, {"KLL", 421}, {"KOS", 423}};
  std::string pre = PrefijoCuerpoB2(id, 0);   // XGOK_BODY -> "XGOK": la X es el marcador del cuerpo
  if (!pre.empty() && pre[0] == 'X') pre.erase(0, 1);
  const auto it = kPar.find(pre);
  if (it == kPar.end()) return false;
  static std::map<int, std::vector<ClipCam>> camaras;
  auto& cl = camaras[it->second];
  if (cl.empty()) {
    AfsPs2 cmn;
    if (!cmn.Abrir(g_iso_b2.empty() ? BuscarJuego("budokai 2") : std::filesystem::path(g_iso_b2), "DATA_CMN.AFS")) return false;
    const std::vector<uint8_t> amc = cmn.Entrada(uint32_t(it->second));
    auto u32 = [&](size_t o) { uint32_t v = 0; if (o + 4 <= amc.size()) std::memcpy(&v, &amc[o], 4); return v; };
    auto f32 = [&](size_t o) { float v = 0; if (o + 4 <= amc.size()) std::memcpy(&v, &amc[o], 4); return v; };
    if (amc.size() > 0x40 && std::memcmp(amc.data(), "#AMC", 4) == 0)
      for (uint32_t k = 0, ncl = u32(0x10), tbl = u32(0x14); k < ncl && k < 8; ++k) {
        ClipCam cc;
        cc.nf = int(u32(tbl + 16 * k + 8));
        const uint32_t off = u32(tbl + 16 * k + 12);
        auto pista = [&](uint32_t idx, int dim, auto&& poner) {
          const uint32_t p = off ? u32(off + 4 * idx) : 0;
          for (uint32_t i = 0, n = p ? std::min<uint32_t>(u32(p + 8), 4096) : 0; i < n; ++i)
            poner(float(u32(p + 12 + size_t(4 * (1 + dim)) * i)), p + 16 + size_t(4 * (1 + dim)) * i);
        };
        pista(0, 3, [&](float f, size_t o) { cc.ojo.push_back({f, f32(o), f32(o + 4), f32(o + 8)}); });
        pista(1, 3, [&](float f, size_t o) { cc.obj.push_back({f, f32(o), f32(o + 4), f32(o + 8)}); });
        pista(2, 1, [&](float f, size_t o) { cc.giro.push_back({f, f32(o)}); });
        pista(3, 1, [&](float f, size_t o) { cc.fov.push_back({f, f32(o)}); });
        cl.push_back(std::move(cc));
      }
    REXLOG_INFO("dbz3 tarjeta b2: id {} prefijo {}: #AMC {} ({} clips) + #AMM {}", id, it->first, it->second, cl.size(), it->second + 1);
  }
  if (cl.size() < 2 || cl[0].ojo.empty() || cl[1].ojo.empty() || cl[0].obj.empty() || cl[1].obj.empty()) return false;
  // reloj de la figura en cuadros desde que sale (c >= 80); PRUEBA: DBZ3_TEST_TARJ_CUADRO fija el cuadro (comparar con PCSX2)
  static const float fijo = std::getenv("DBZ3_TEST_TARJ_CUADRO") ? float(std::atof(std::getenv("DBZ3_TEST_TARJ_CUADRO"))) : -1.0f;
  const float ta = fijo >= 0 ? fijo : std::max(0.0f, c - 80.0f);
  const bool entrada = ta < float(cl[0].nf);
  const ClipCam& cc = cl[entrada ? 0 : 1];
  const float f = entrada ? ta : 0.0f;
  auto en = [f](const auto& v, int dim, float* out) {
    for (int d = 0; d < dim; ++d) out[d] = v.back()[size_t(d + 1)];
    for (size_t i = 1; i < v.size(); ++i)
      if (f < v[i][0]) {
        const float u = v[i][0] > v[i - 1][0] ? (f - v[i - 1][0]) / (v[i][0] - v[i - 1][0]) : 1.0f;
        for (int d = 0; d < dim; ++d) out[d] = v[i - 1][size_t(d + 1)] + (v[i][size_t(d + 1)] - v[i - 1][size_t(d + 1)]) * u;
        break;
      }
  };
  float o[3], b[3], fv[1] = {0.6109f};
  en(cc.ojo, 3, o);
  en(cc.obj, 3, b);
  if (!cc.fov.empty()) en(cc.fov, 1, fv);
  const ImVec2 ce = L.P(320.0f, 224.0f);
  const float cb[14] = {o[0], o[1], o[2], b[0], b[1], b[2], fv[0], ce.x, ce.y, 224.0f * L.s, 1.0f, 0.0f, 0.0f, 0.0f};
  const int anim = entrada ? 0 : 1;
  const float tf = entrada ? ta : ta - float(cl[0].nf);
  const int v0 = dl->VtxBuffer.Size;
  // B2-20: el guion #SPX de la tarjeta llama al builtin 0x140 (EU 0x1E8700; Ghidra no lo tiene como funcion) con (1, ranura 10) y
  // (1, ranura 11) del luchador 0: arr[hueso info+0x14/+0x16 = 33/15] = 1 antes de poner la animacion 0x10000 (traza
  // SOL3/opusb2t_vigia.py desde el p2s PAL 10635, igual que 10645). Variante 1 = <pre>_L01_RHAND/LHAND de B3 = puno.
  dbz3::pasarela::nave::PonerManosFiguraB2(1);
  const bool ok = dbz3::pasarela::nave::DibujarFiguraB2(dl, id, ce, 433.0f * L.s, 0.0f, tf / 60.0f, 0, it->second + 1, anim, cb);
  dbz3::pasarela::nave::PonerManosFiguraB2(0);
  // B2-20: pista 2 del #AMC = giro de la camara alrededor de la vista (clip 1 de 413: -0,06999988 rad, igual que la RAM PAL
  // de 10785). Con centro de proyeccion ce y pixeles cuadrados, el giro alrededor de la vista equivale a girar lo proyectado
  // alrededor de ce: x = x0 c - y0 s, y = y0 c + x0 s en coordenadas de pantalla del GS (y hacia abajo). Con la base de
  // cine::Camara (y hacia arriba) el signo sale al reves: medido en la toma 200135, inclinacion del gi 0,79 -> -3,0 grados
  // frente a 4,84 PAL; el giro debe sumar +4,01 grados (|-0,07 rad|).
  float g[1] = {0.0f};
  if (!cc.giro.empty()) en(cc.giro, 1, g);
  // B2-20: la proyeccion PAL de la tarjeta (VU1 qw12-15 del p2s 10785: fov 0,6109 con 256 lineas / 192 px de FB por media pantalla)
  // es de pixel cuadrado en 640x480; el lienzo del tablero (640x448) se estira despues x(900/448)/(1200/640) solo en vertical, asi
  // que aqui la horizontal va ya por ese factor (medido antes: figura HD 5,5 % mas estrecha que PCSX2 10785). El giro se hace en
  // el espacio cuadrado: x = k (x0 c - y0 s), y = y0 c + x0 s.
  constexpr float kx = (900.0f / 448.0f) / (1200.0f / 640.0f);
  if (ok) {
    const float cg = std::cos(g[0]), sg = std::sin(g[0]);
    for (int i = v0; i < dl->VtxBuffer.Size; ++i) {
      ImVec2& p = dl->VtxBuffer[i].pos;
      const float x0 = p.x - ce.x, y0 = p.y - ce.y;
      p = ImVec2(ce.x + kx * (x0 * cg - y0 * sg), ce.y + y0 * cg + x0 * sg);
    }
    static const bool dicho = [&] { REXLOG_INFO("opusb2 tarjeta: giro de camara {:.6f} rad en {} vertices", g[0], dl->VtxBuffer.Size - v0); return true; }();
    (void)dicho;
  }
  return ok;
}
// B2-24/B2-20: salida PCRTC PAL. FUN_0014aea0 (b2.c:46660) pone PMODE = ALP<<8 | 0xA1 (EN1, MMOD=1, SLBG=1; BGCOLOR 0) con
// ALP = int(brillo*255), brillo = (255-op)/255*0,5+0,5; op = 0x33 de serie (FUN_002580e0) -> 0,9 -> ALP 0xE5, el valor de
// los volcados GS. El manejador de VSync (b2.c:46335) reescribe PMODE en cada cuadro: vale para TODAS las pantallas PAL.
// En el port solo se aplica en las pantallas medidas (Shenron y tarjeta): el resto del tablero mezcla arte de datos y
// colores medidos en PCSX2 (que ya llevan el ALP) sin auditar. Un negro con alfa 255-229 al cerrar la pantalla = C*229/255.
struct SalidaPal {
  ImDrawList* dl;
  explicit SalidaPal(ImDrawList* d) : dl(REXCVAR_GET(dbz3_b2_salida_alp) ? d : nullptr) {}
  ~SalidaPal() { if (dl) dl->AddRectFilled(ImVec2(0, 0), ImGui::GetIO().DisplaySize, IM_COL32(0, 0, 0, 255 - 0xE5)); }
};
// Colores medidos en capturas PCSX2: ya llevan el ALP; con la salida PAL activa se deshace (x255/229) para no aplicarlo dos veces.
ImU32 PreAlp(ImU32 c) {
  if (!REXCVAR_GET(dbz3_b2_salida_alp)) return c;
  auto k = [c](int s) { return ImU32(std::min(255, int(std::lround(float((c >> s) & 255) * 255.0f / 229.0f)))) << s; };
  return k(IM_COL32_R_SHIFT) | k(IM_COL32_G_SHIFT) | k(IM_COL32_B_SHIFT) | (c & IM_COL32_A_MASK);
}
// OJO (29/11): EU 0x2AD940 FUN_002ad940 NO es la tarjeta: es de sel_char.c (cadena 0x3A39A8), las figuras de la
// seleccion de personaje en (161,346,1199.5) y (480,346,1199.5). En la RAM PCSX2 de la tarjeta (cuadros 10352-11350)
// sus tareas (gp-0x7038/-0x7034) estan vacias. La figura de la tarjeta la pinta otra tarea, aun sin localizar.
bool DibTarjeta(ImDrawList* dl, const S::Area& a, float t, float c, int condicion, const Ficha& j) {
  static std::vector<Tex> tx, tc;
  static bool hecho = false;
  if (!hecho) {
    auto* dr = dbz3::launcher::PreviewDrawer();
    if (!dr) return false;
    hecho = true;
    auto crear = [&](const std::vector<Imagen>& v, std::vector<Tex>& out) {
      for (const Imagen& im : v) {
        Tex x;
        if (im) {
          x.t = dr->CreateTexture(uint32_t(im.w), uint32_t(im.h), rex::ui::ImmediateTextureFilter::kLinear, false, im.rgba.data());
          x.w = float(im.w);
          x.h = float(im.h);
        }
        out.push_back(std::move(x));
      }
    };
    crear(g_d.tarjeta, tx);
    crear(g_d.tarjeta_cond, tc);
  }
  if (g_d.tarjeta_ama.size() < 8 || tx.size() < 3 || !tx[0] || !tx[2]) return false;
  const Lienzo L = LienzoDe(a);
  const ImVec2 W = ImGui::GetIO().DisplaySize;
  const SalidaPal salida_pal(dl);
  dl->AddRectFilledMultiColor(ImVec2(0, 0), W, PreAlp(IM_COL32(22, 8, 84, 255)), PreAlp(IM_COL32(22, 8, 84, 255)),
                              PreAlp(IM_COL32(63, 91, 209, 255)), PreAlp(IM_COL32(63, 91, 209, 255)));
  DibNativa01(dl, g_d.tarjeta_ama, tx, 7, L, c);   // pergamino
  DibNativa01(dl, g_d.tarjeta_ama, tx, 6, L, c);   // titulo
  const size_t ic = size_t(std::clamp(condicion, 0, 5));
  if (ic < tc.size() && tc[ic]) {
    const float u = std::clamp((c - 70.0f) / 10.0f, 0.0f, 1.0f);
    float x = -252.0f + 486.0f * u, y = 240.0f;
    if (REXCVAR_GET(dbz3_b2_tarjeta_cond_pal) && !g_d.tarjeta_cond_ama.empty() && !g_d.tarjeta_cond_ama.front().claves.empty()) {
      const Pose pose = PoseDe(g_d.tarjeta_cond_ama.front(), c);
      x = pose.px; y = pose.py;  // CMN 410/0 incluye el rebote tras el cuadro 80; DATA loc 189 sigue eligiendo el texto.
    }
    dl->AddImage(tc[ic].id(), L.P(x - tc[ic].w * 0.5f, y - tc[ic].h * 0.5f), L.P(x + tc[ic].w * 0.5f, y + tc[ic].h * 0.5f));
  }
    if (c >= 80.0f) {
      // personaje: a la derecha, cabeza en y = 19 (448), pies fuera de la pantalla
      const ImVec2 pie = L.P(480.0f, 346.0f);   // FUN_002ad940: tarea #1, x=480,y=346,z=1199.5 (b2.c:251540-251654)
      // PRUEBA (solo con pruebas.py): DBZ3_TEST_B2_HOJA=N pinta uno a uno los ids 0..N-1 (2 s cada uno, con su linea de log);
      // varios Pintar en un cuadro se pisan, asi que la hoja del roster se arma con una captura por figura
      if (const char* hoja = std::getenv("DBZ3_TEST_B2_HOJA")) {
        static float h0 = -1;
        static int h_id = -1;
        if (h0 < 0) h0 = t;
        const int n = std::clamp(std::atoi(hoja), 1, 64), id = std::min(n - 1, int(std::max(0.0f, t - h0 - 1.0f) / 2.0f));
        if (id != h_id) {
          h_id = id;
          REXLOG_INFO("dbz3 hoja: id {}", id);
        }
        dl->AddRectFilled(ImVec2(0, 0), W, IM_COL32(40, 50, 90, 255));
        int hb = 0, ha = 0;   // PRUEBA: DBZ3_TEST_HOJA_ANIM="banco anim" fuerza el banco/animacion (la tabla de B2 da la de cada id)
        if (const char* e = std::getenv("DBZ3_TEST_HOJA_ANIM")) std::sscanf(e, "%d %d", &hb, &ha);
        dbz3::pasarela::nave::DibujarFiguraB2(dl, id, ImVec2(W.x * 0.5f, W.y * 0.95f), W.y * 0.7f * std::max(0.3f, dbz3::pasarela::nave::AltoModeloB2(id) / std::max(1.0f, dbz3::pasarela::nave::AltoModeloB2(0))), -0.45f, 0.0f, 0, hb, ha);
        return true;
      }
    // A2c: el modelo de B2 con la pose de B2 (el cargador de la rueda de la nave: registro 0x389540 + id * 0x2C8 y banco CMN 931)
    static const float giro_fig = std::getenv("DBZ3_TEST_FIG_GIRO") ? float(std::atof(std::getenv("DBZ3_TEST_FIG_GIRO"))) : -0.45f;
    static const float alto_fig = std::getenv("DBZ3_TEST_FIG_ALTO") ? float(std::atof(std::getenv("DBZ3_TEST_FIG_ALTO"))) : 433.0f;
    // B3M: la pose de la tarjeta NO es CMN 931 (sus 7 animaciones dan brazos arriba o el cuerpo plegado); es la guardia
    // (anim 0) del banco de historia del personaje (801..848; Goku 827, medido contra el original). 931 solo con
    // DBZ3_SEL_TARJ_931=1 o DBZ3_TEST_TARJ_BANCO, para comparar.
    static const bool fig_b2 = std::getenv("DBZ3_TEST_SIN_FIG_TARJETA") == nullptr;   // pose de 931 ya absoluta (medida en PCSX2, 23/10)
    // B3M: banco / animacion de la tarjeta (prueba: DBZ3_TEST_TARJ_BANCO="banco anim"; 0 = el banco de la rueda, CMN 931)
    static int tarj_banco = 0, tarj_anim = 0;
    static const bool tarj_leido = [] { if (const char* e = std::getenv("DBZ3_TEST_TARJ_BANCO")) std::sscanf(e, "%d %d", &tarj_banco, &tarj_anim); return true; }();
    (void)tarj_leido;
    const int id_tarjeta = std::getenv("DBZ3_TEST_B2_TARJ_CHAR") ? std::clamp(std::atoi(std::getenv("DBZ3_TEST_B2_TARJ_CHAR")), 0, 40) : j.c;
    // la camara de la tarjeta es fija: el tamano sale del alto real del modelo de B2 (Goku 14,05 = alto_fig), no del mismo alto para todos
    const float ref_alto = dbz3::pasarela::nave::AltoModeloB2(0), este_alto = dbz3::pasarela::nave::AltoModeloB2(id_tarjeta);
    const float rel = ref_alto > 1 && este_alto > 1 && !std::getenv("DBZ3_TEST_TARJ_ALTO_IGUAL") ? este_alto / ref_alto : 1.0f;
    // G1572 #20: EU 0x2AE570 FUN_002ae570 (tarea 1 = la derecha). Tabla 0x37ABD0 (modo 0): cabecera {fov 16 bits, giro tarea 0,
    // giro tarea 1, ...}; fila por id (desde +0x10, 0x2C B): x0, x1, y, camY, camZ. FUN_001315c0 pone el centro de proyeccion en
    // (x1, y) px logicos respecto a (320, 224); FUN_0013cdf0 traslada (0, camY, camZ * 512/448); FUN_0013c7c0 gira en Y.
    float cam[14];
    const float* cbt = nullptr;
    if (REXCVAR_GET(dbz3_b2_tarjeta_camara_pal) && id_tarjeta >= 0 && id_tarjeta < 0x3F) {
      const auto& elf = dbz3::pasarela::nave::ElfB2();
      const size_t o = 0x37ABD0 - 0x100000 + 0x80;
      if (elf.size() >= o + 0x10 + 0x2C * size_t(id_tarjeta + 1)) {
        auto u32 = [&](size_t k) { uint32_t v; std::memcpy(&v, elf.data() + k, 4); return v; };
        auto f32 = [&](size_t k) { float v; std::memcpy(&v, elf.data() + k, 4); return v; };
        auto ang = [](uint32_t v) { return float(int(((v + 0x8000u) & 0xFFFFu) * 2u) - 0xFFFF) / 65535.0f * 3.1415927f; };
        const float fov = std::clamp(ang(u32(o)), 0.08726647f, 3.0543263f);
        const size_t r = o + 0x10 + 0x2C * size_t(id_tarjeta);
        const float x1 = f32(r + 4), y = f32(r + 8), cam_y = f32(r + 12), cam_z = f32(r + 16) * 512.0f / 448.0f;
        static const float signo_y = std::getenv("DBZ3_TEST_TARJ_SIGNO_Y") ? float(std::atof(std::getenv("DBZ3_TEST_TARJ_SIGNO_Y"))) : -1.0f;
        const ImVec2 c = L.P(320.0f + x1, 224.0f + y);
        const float giro_t = ang(u32(o + 8));
        // Casi ortogonal (5 grados): origen del modelo en el centro de proyeccion, foco 224/tan(fov/2) px logicos a |camZ|.
        // ponytail: el factor fGpffff86cc (1,0667, RAM PAL) de este mismo FUN_002ae570 escala la proyeccion; [VERIFICAR] su eje.
        static const float k86cc = std::getenv("DBZ3_TEST_TARJ_K") ? float(std::atof(std::getenv("DBZ3_TEST_TARJ_K"))) : 1.0f;
        const float px_u = 224.0f / std::tan(fov * 0.5f) / std::fabs(cam_z) * k86cc * L.s;
        const float v[14] = {0, 0, cam_z, 0, 0, 0, -1.0f, c.x, c.y, px_u, std::fabs(cam_z), signo_y * cam_y * 0.0f, giro_t, 0};
        std::memcpy(cam, v, sizeof cam);
        cbt = cam;
        static int dicho = -1;
        if (dicho != id_tarjeta) {
          dicho = id_tarjeta;
          REXLOG_INFO("dbz3 tarjeta b2: camara PAL id {} fov {:.4f} centro ({:.1f},{:.1f}) camY {:.1f} camZ {:.1f} giro {:.3f}", id_tarjeta, fov,
                      320.0f + x1, 224.0f + y, cam_y, cam_z, giro_t);
        }
      }
    }
    // G1572 #20: FUN_002ae9b0 -> FUN_002ae010: anim = byte 0x37B8B0[modo * 0x25 + pj] (modo 0) del juego de animaciones del
    // personaje, el mismo que la rueda de la nave lee de CMN 931 (Goku: anim 1, la guardia; el +0x114 de 0x389540 es la cabeza).
    int anim_tarj = tarj_anim;
    if (cbt && !tarj_banco) {
      const auto& elf = dbz3::pasarela::nave::ElfB2();
      const size_t oa = 0x37B8B0 - 0x100000 + 0x80 + size_t(std::min(id_tarjeta, 0x24));
      anim_tarj = oa < elf.size() ? int(int8_t(elf[oa])) : 0;
    }
    (void)cbt;
    (void)anim_tarj;   // H1572 #20: la ruta G1572 (tareas gp-0x7028, CMN 931) no es la de la tarjeta: en PCSX2 esas ranuras estan vacias
    if (REXCVAR_GET(dbz3_b2_tarjeta_camara_pal) && fig_b2 && !tarj_banco && TarjetaFiguraPal(dl, L, id_tarjeta, c)) {
    } else if (!(fig_b2 && dbz3::pasarela::nave::DibujarFiguraB2(dl, id_tarjeta, pie, alto_fig * L.s * rel, giro_fig, 0.0f, 0, tarj_banco, tarj_anim)) &&
        (id_tarjeta != kGoku || !DibGoku3DTarjeta(dl, pie, 413.0f * L.s, t, std::getenv("DBZ3_TEST_ER_GIRO") ? float(std::atof(std::getenv("DBZ3_TEST_ER_GIRO"))) : -0.55f)))
      DibFicha(dl, j, pie, 300.0f * L.s, t, IM_COL32_WHITE);
    // B2-20: en PAL la ayuda (tarea 0x69D258, mascara 0x84000000 ya puesta) sigue en estado 0 (oculta) hasta que el guion #SPX
    // de la tarjeta la saca (builtin en 0x27FD08 -> 0x2A8084: estado 1, entra; 8 campos despues estado 2): traza
    // SOL3/opusb2t_vigia.py desde el p2s 10785 (figura en t = 141,6) -> 14 campos (x1,2) despues = figura en 158,4 = c 238,4.
    const float c_ayuda = REXCVAR_GET(dbz3_b2_tarjeta_camara_pal) ? 80.0f + 141.6f + 14.0f * 1.2f : 0.0f;
    // PRUEBA: con DBZ3_TEST_TARJ_CUADRO (cuadro fijo de la figura) la ayuda mira ese mismo instante (c = cuadro + 80)
    static const float c_fijo = std::getenv("DBZ3_TEST_TARJ_CUADRO") ? float(std::atof(std::getenv("DBZ3_TEST_TARJ_CUADRO"))) + 80.0f : -1.0f;
    if ((c_fijo >= 0 ? c_fijo : c) < c_ayuda) return true;
    // barra de ayuda: 30 % de negro con el borde izquierdo desvanecido
    const ImVec2 b0 = L.P(33, 394), b1 = L.P(597, 427), bm = L.P(66, 427);
    dl->AddRectFilledMultiColor(b0, ImVec2(bm.x, b1.y), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 77), IM_COL32(0, 0, 0, 77),
                                IM_COL32(0, 0, 0, 0));
    dl->AddRectFilled(ImVec2(bm.x, b0.y), b1, IM_COL32(0, 0, 0, 77));
    // La barra de ayuda de la tarjeta es la misma tarea que la del tablero (FUN_002ad940 -> FUN_002a81a0; mascara de
    // ayuda): sus frases son tiras de DATA_<idioma> 1145 (26 = "X : Next", 31 = "START : Start battle"). Solo si la
    // copia no trae el banco se conserva el dibujo propio de antes.
    static const int kAyudaTarjeta[2] = {26, 31};   // indices crudos de 1145 (25 = START:Save/Load, 30 = Final Selection...)
    const float ayuda_t = std::max(0.0f, c - c_ayuda) / 60.0f;   // la marquesina empieza con la ayuda, no con el reloj global
    if (DibAyudaTiras(dl, L, ayuda_t, kAyudaTarjeta, 2, false)) {
      DibAyudaTiras(dl, L, ayuda_t, kAyudaTarjeta, 2, true);
    } else {
      S::HelpLine(dl, L.P(400, 410), 24 * L.s * L.k, {{"A", T::T("Siguiente", "Next")}, {"START", T::T("Empezar combate", "Start battle")}});
    }
  }
  return true;
}

// Camara del original (FUN_0023ACB0 b2.c:191716, FUN_0023AF30 b2.c:191776): el tablero es 2D puro, SIN perspectiva ni
// zoom; el mapa va a pantalla como (mapa - camara) (FUN_0023B900 b2.c:192056; la resta esta en b2.c:190830-190856).
// 1 px del mapa = 1 px de la pantalla de 640x448 del original (FUN_00130410 b2.c:30597 fija 0x3A43B0/B4; la misma
// pantalla que usa el marcador del port, pasarela_b2.cpp:2599). Aqui `e` es la escala del port (alto de ventana /
// kTableroAlto) y `c`
// el centro de la ventana. Las constantes viejas (d=900, f=1800, sn=0.97, cs=0.24) eran un 3D falso puesto a ojo: no
// existen en el ELF.
constexpr float kTableroAlto = 448.0f;   // alto de la pantalla del original (0x3A43B4). Medido el 2026-10-25 con la sonda
                                         // sobre PCSX2 (PINE, instancia luna): 0x3A43B4 = 0x43E00000 = 448.0f y el flotante
                                         // siguiente (0x3A43B8) = 0x3F4CCCCD = 0.8. Si midiera otro valor, cambiar solo este.
struct Cam {
  float cx = 0, cy = 0, e = 1;
  ImVec2 c;
  bool P(float mx, float my, ImVec2& out, float* esc = nullptr) const {
    out = ImVec2(c.x + (mx - cx) * e, c.y + (my - cy) * e);
    if (esc) *esc = e;
    return true;
  }
};

// Representacion de piezas medida en original_fase1_p1.png: Goku jugador = mini 3D; aliados/rivales = retrato hexagonal
// sobre peana (342+5k); Saibaman = cabeza animada sobre hoyo (#AMA 343+5k). No sustituir por modelos de cuerpo entero.
void DibFicha(ImDrawList* dl, const Ficha& f, ImVec2 base, float w, float t, ImU32 col) {
  if (f.c == kSaibaman) {
    const int k = int(t * 5) % 3;
    const float h = w * 80.0f / 104.0f;
    DibIcono(dl, 10, ImVec2(base.x - w * 0.5f, base.y - h), ImVec2(base.x + w * 0.5f, base.y),
             ImVec4(104.0f * float(k), 0, 104.0f * float(k + 1), 80), col);
    return;
  }
  const size_t r = size_t(f.idx) * 2;
  if (!(f.c == kGoku && f.bando == 4) && r < g_tfichas.size() && g_tfichas[r]) {
    dl->AddImage(g_tfichas[r].id(), ImVec2(base.x - w * 0.5f, base.y - w), ImVec2(base.x + w * 0.5f, base.y), ImVec2(0, 0),
                 ImVec2(1, 1), col);
    return;
  }
  const ImVec2 c(base.x, base.y - w * 0.43f);
  const float R = w * 0.40f;
  ImVec2 v[6];
  for (int k = 0; k < 6; ++k) {
    const float a = 3.14159265f / 3.0f * float(k);
    v[k] = ImVec2(c.x + R * std::cos(a), c.y + R * std::sin(a) * 0.95f);
  }
  dl->AddConvexPolyFilled(v, 6, IM_COL32(70, 150, 230, (col >> 24) & 0xFF));
  // DS23: los personajes que no existen en B3 muestran su propio retrato de B2 (CMN 1196); el resto, la cara de B3.
  if (ImTextureID cara = SoloB2(f.c) ? CabezaB2(f.c) : CaraDe(B2aB3(f.c))) {
    dl->PushTexture(ImTextureRef(cara));
    dl->PrimReserve(18, 7);
    const ImDrawIdx b = ImDrawIdx(dl->_VtxCurrentIdx);
    auto uv = [&](ImVec2 p) { return ImVec2(0.5f + (p.x - c.x) / (2.3f * R), 0.5f + (p.y - c.y) / (2.3f * R)); };
    dl->PrimWriteVtx(c, uv(c), col);
    for (int k = 0; k < 6; ++k) dl->PrimWriteVtx(v[k], uv(v[k]), col);
    for (int k = 0; k < 6; ++k) {
      dl->PrimWriteIdx(b);
      dl->PrimWriteIdx(ImDrawIdx(b + 1 + k));
      dl->PrimWriteIdx(ImDrawIdx(b + 1 + (k + 1) % 6));
    }
    dl->PopTexture();
  }
  dl->AddPolyline(v, 6, IM_COL32(40, 50, 220, (col >> 24) & 0xFF), ImDrawFlags_Closed, std::max(2.0f, w * 0.05f));
}

// Tramos de vida (398 #9: 16x16 verde claro y oscuro) apilados en vertical junto a la ficha: uno por barra.
void Barras(ImDrawList* dl, const Ficha& f, ImVec2 base, float e) {
  // R7: columna contigua de 5 bloques (las vidas, +1 del registro, van de 0 a 5: FUN_00279F60), llenos los que le quedan;
  // celdas de 398 #9 (16x16, llena / vacia) a su tamano del original
  // aplicar_estudios (entrega 17 sec. 6): la celda que cambia hace la anim 0x36 (sube, 81 cuadros) o 0x37 (baja, 41)
  // del #AMA 397 y la barra se cuenta al acabar (FUN_00274210 b2.c:220366-220390); las demas, 0x35 llena / 0x34 vacia.
  const auto& la = g_d.life_ama;
  const bool ama = la.size() > 0x37;
  // PRUEBA: DBZ3_TEST_B2_VIDA=1 quita y devuelve una barra (solo en pantalla) cada 3 s para ver las dos animaciones
  static const bool prueba = std::getenv("DBZ3_TEST_B2_VIDA") != nullptr;
  const int meta = prueba ? std::max(0, f.barras - int(g_ahora / 3.0f) % 2) : f.barras;
  if (f.barras_vis < 0 || !ama) f.barras_vis = meta;
  int anim = 0, cambia = -1;
  float c = 0;
  if (f.barras_vis != meta) {
    anim = meta > f.barras_vis ? 0x36 : 0x37;
    cambia = anim == 0x36 ? f.barras_vis : f.barras_vis - 1;
    if (f.vida_t0 < 0) f.vida_t0 = g_ahora;
    c = (g_ahora - f.vida_t0) * 60.0f;
    if (REXCVAR_GET(dbz3_b2_fichas_continuas)) {
      const float dur = std::max(1.f, la[size_t(anim)].dur);
      while (c >= dur && f.barras_vis != meta) {
        f.barras_vis += anim == 0x36 ? 1 : -1;
        f.vida_t0 += dur / 60.f;
        c -= dur;
      }
      if (f.barras_vis == meta) f.vida_t0 = -1, cambia = -1;
      else cambia = anim == 0x36 ? f.barras_vis : f.barras_vis - 1;
    } else if (c > la[size_t(anim)].dur) {
      f.barras_vis += anim == 0x36 ? 1 : -1;
      f.vida_t0 = -1, anim = 0, cambia = -1;
    }
  }
  for (int k = 0; k < 5; ++k) {
    const float y1 = base.y - float(k) * 12 * e;   // las celdas traen 2 px de margen: pegadas, sin hueco
    ImVec2 p0(base.x - 6 * e, y1 - 16 * e), p1(base.x + 10 * e, y1);
    if (!ama) {
      DibIcono(dl, 9, p0, p1, k < f.barras ? ImVec4(0, 0, 16, 16) : ImVec4(16, 0, 32, 16));
      continue;
    }
    const Datos::Sprite& sp = la[size_t(k == cambia ? anim : k < f.barras_vis ? 0x35 : 0x34)];
    if (k == cambia) {   // escala y sacudida de las claves, alrededor del centro de la celda
      const Pose po = PoseDe(sp, c);
      const ImVec2 m((p0.x + p1.x) * 0.5f + (po.px - sp.px) * e, (p0.y + p1.y) * 0.5f + (po.py - sp.py) * e);
      const float hx = (p1.x - p0.x) * 0.5f * po.ex, hy = (p1.y - p0.y) * 0.5f * po.ey;
      p0 = ImVec2(m.x - hx, m.y - hy), p1 = ImVec2(m.x + hx, m.y + hy);
    }
    DibIcono(dl, sp.tex >= 0 ? sp.tex : 9, p0, p1, ImVec4(sp.u0, sp.v0, sp.u1, sp.v1));
  }
}
// Cifras azules del original (398 #6: "123450"); las que no tiene (6-9), con las de 398 #29.
void CifrasAzules(ImDrawList* dl, int n, ImVec2 c, float h) {
  const std::string s = std::to_string(std::max(0, n));
  float x = c.x - float(s.size()) * h * 0.4f;
  for (char ch : s) {
    const int d = ch - '0';
    if (d <= 5) {
      const int celda = d == 0 ? 5 : d - 1;
      DibIcono(dl, 6, ImVec2(x - h * 0.1f, c.y - h * 0.5f), ImVec2(x + h * 0.9f, c.y + h * 0.5f),
               ImVec4(32.0f * float(celda), 0, 32.0f * float(celda + 1), 32));
    } else {
      DibIcono(dl, 29, ImVec2(x + h * 0.1f, c.y - h * 0.6f), ImVec2(x + h * 0.85f, c.y + h * 0.4f),
               ImVec4(24.0f * float(d), 0, 24.0f * float(d + 1), 32), IM_COL32(120, 160, 255, 255));
    }
    x += h * 0.8f;
  }
}
// B2-TAB-01 (solo pruebas, DBZ3_TEST_B2_HUD): sprites del CMN 397 puestos en el mapa en este cuadro, en px de pantalla; el
// volcado de DibHud los pasa al plano de 640x448 (borde inclusivo, como tools/b2_quads_original.py --antes).
struct QMapa {
  int anim, img;
  float c, x0, y0, x1, y1;
};
std::vector<QMapa> g_vq_mapa;
// CMN 359 tipo 2 se proyecta una vez. Tipo 0 pasa por otra cola y suma A dos veces.
struct RectIV { float x0, y0, x1, y1; };
RectIV PosicionIV(const Datos::Sprite& sp, const Pose& po, bool corregir) {
  const float dx = corregir ? po.px : 0.f, dy = corregir ? po.py : 0.f;
  return {dx + sp.x0 * po.ex, dy + sp.y0 * po.ey, dx + sp.x1 * po.ex, dy + sp.y1 * po.ey};
}
struct TomaIV {
  int ficha = -1, banda = -1, indice = -1;
  float cx = 0, cy = 0;
  std::vector<QMapa> capas;
};
TomaIV g_toma_iv;
Lienzo g_log_lienzo;         // B2-TAB-02 (solo pruebas): plano de 640x448 de este cuadro, para el volcado
bool g_log_cuadro = false;   // B2-TAB-02: este cuadro las barras y la cifra las pone el ELF (logica::Cuadro)
// EU 0x23B900 FUN_0023b900 + EU 0x23A620 FUN_0023a620: sprite del CMN 397 en el punto `p` de la pieza (pantalla; e = escala del
// mapa): pose de la anim en el cuadro c + rect y recorte de la imagen, con la y corrida dy px del mapa (el original la suma
// dos veces: al encolar y al dibujar; aqui dy ya es el total).
void Mapa397(ImDrawList* dl, int anim, int img, float c, ImVec2 p, float e, float dy, ImU32 col = IM_COL32_WHITE) {
  const auto& la = g_d.life_ama;
  if (anim < 0 || img < 0 || anim >= int(la.size()) || img >= int(la.size())) return;
  Lienzo L;
  L.o = p;
  L.s = e;
  DibNativa01(dl, la, g_ticonos, anim, L, c, col, dy, img);
  static const bool vq = std::getenv("DBZ3_TEST_B2_HUD") != nullptr;
  if (vq && g_vq_mapa.size() < 4096) {
    const Pose po = PoseDe(la[size_t(anim)], c);
    const auto& im = la[size_t(img)];
    g_vq_mapa.push_back({anim, img, c, p.x + (po.px + im.x0 * po.ex) * e, p.y + (po.py + dy + im.y0 * po.ey) * e,
                         p.x + (po.px + (im.x1 - 1) * po.ex) * e, p.y + (po.py + dy + (im.y1 - 1) * po.ey) * e});
  }
}
// Cifras: 398 #28 (0-9 de 24x24).
void Cifras(ImDrawList* dl, int n, ImVec2 p, float h) {
  const std::string s = std::to_string(std::max(0, n));
  for (size_t i = 0; i < s.size(); ++i) {
    const int d = s[i] - '0';
    DibIcono(dl, 28, ImVec2(p.x + float(i) * h * 0.85f, p.y), ImVec2(p.x + float(i) * h * 0.85f + h, p.y + h),
             ImVec4(24.0f * float(d), 0, 24.0f * float(d + 1), 24));
  }
}

// Fila de sprites del Saibaman en el #AMA 343+5k. ELF: tabla 0x379080 (fase I: 2 filas), 0x3790B0 (fase IV: 5) y
// 0x379110 (fase IX: 5); FUN_0027a820 (b2.c:224266-224281) elige la tabla por la fase y FUN_002762b0
// selecciona la fila por modo (+0x1E). Los tres primeros forman el
// reposo y los cuatro siguientes la caida de 0x277BB0 (animacion 4).
const int* FilaSaibaman(int fase, int modo, int& n_reposo, int& n_caida) {
  static const int kFI[2][7] = {{43, 42, 41, 47, 46, 45, 44}, {73, 72, 71, 77, 76, 75, 74}};
  static const int kFIV[5][7] = {{20, 19, 18, 159, 158, 157, 156}, {35, 34, 33, 163, 162, 161, 160},
                                 {50, 49, 48, 167, 166, 165, 164}, {65, 64, 63, 171, 170, 169, 168},
                                 {80, 79, 78, 175, 174, 173, 172}};
  static const int kFIX[5][7] = {{18, 17, 16, 82, 81, 80, 79}, {33, 32, 31, 86, 85, 84, 83},
                                 {48, 47, 46, 90, 89, 88, 87}, {63, 62, 61, 94, 93, 92, 91},
                                 {78, 77, 76, 98, 97, 96, 95}};
  const int(*t)[7] = fase == 0 ? kFI : fase == 3 ? kFIV : fase == 8 ? kFIX : nullptr;
  const int n = fase == 0 ? 2 : 5;
  if (!t || modo < 0 || modo >= n) return nullptr;
  n_reposo = 3;
  n_caida = 4;
  return t[modo];
}
float DurCaidaSaibaman(const Ficha& f) {
  int nr = 0, nb = 0;
  const int* fila = FilaSaibaman(g_d.fase, f.modo, nr, nb);
  if (!fila || size_t(fila[nr]) >= g_d.textos.size()) return 0.f;
  const float d = g_d.textos[size_t(fila[nr])].dur;
  return g_b2_pal ? CamposPal(d) / 50.f : d / 60.f;
}
// R22: la rama Saibaman de FUN_002762b0 encola patron y animacion iguales.
// FUN_0023b900 envuelve por capa y guarda el cuadro entero. FUN_001a8200
// elige el recorte B anterior y aplica la rampa de color VU (f*f).
bool DibCapaSaibaman(ImDrawList* dl, const Datos::Sprite& sp, const Lienzo& L, float reloj, ImU32 col) {
  if (sp.recortes.empty()) return false;
  const float c = std::floor(std::fmod(std::max(0.0f, reloj), std::max(1.0f, sp.dur)));
  const Pose po = PoseDe(sp, c);
  float cb = c;
  const float fin_b = sp.dur_b - 1.0f;
  if (sp.recortes.size() == 1 || (cb >= fin_b && !(sp.flags_b & 4))) {
    cb = cb > 0.0f ? sp.recortes.back().cuadro : sp.recortes.front().cuadro;
  } else if (fin_b > 0.0f && cb > fin_b) {
    cb = std::fmod(cb, fin_b);
    if (cb == 0.0f) cb = fin_b;
  }
  const auto& claves = sp.recortes;
  size_t i = 0;
  while (i + 1 < claves.size() && claves[i + 1].cuadro <= cb) ++i;
  const auto& r = claves[i];
  if (r.gs != 0x44 || r.tex < 0 || r.tex >= int(g_tloc.size()) || !g_tloc[size_t(r.tex)]) return false;
  const auto& tx = g_tloc[size_t(r.tex)];
  const float u0 = r.u0, v0 = r.v0, u1 = r.u1, v1 = r.v1;
  if (!(u0 >= 0 && v0 >= 0 && u1 <= tx.w && v1 <= tx.h && u1 - u0 >= 1 && v1 - v0 >= 1)) return false;
  const auto& sig = claves[std::min(i + 1, claves.size() - 1)];
  const float f = sig.cuadro > r.cuadro ? std::clamp((cb - r.cuadro) / (sig.cuadro - r.cuadro), 0.0f, 1.0f) : 0.0f;
  auto mod = [&](int sh, float a, float b) {
    const float nivel = float(int(128.0f * std::clamp(a + (b - a) * f * f, 0.0f, 1.0f))) / 128.0f;
    return ImU32(float((col >> sh) & 255u) * nivel + 0.5f) << sh;
  };
  col = mod(0, r.r, sig.r) | mod(8, r.g, sig.g) | mod(16, r.b, sig.b) | mod(24, r.a, sig.a);
  if ((col >> 24) == 0 || po.ex <= 0 || po.ey <= 0) return true;
  // FUN_001a81a0 escala los extremos inclusivos ANTES de que FUN_001a7020
  // desplace los bordes por -/+0,5. El lector general ya sumo 1 a x1/y1.
  const ImVec2 p0 = L.P(po.px + sp.x0 * po.ex - 0.5f, po.py + sp.y0 * po.ey - 0.5f);
  const ImVec2 p1 = L.P(po.px + (sp.x1 - 1) * po.ex + 0.5f, po.py + (sp.y1 - 1) * po.ey + 0.5f);
  // El GS aplica REGION_CLAMP al recorte B, no a toda la tira. Repetir
  // medio texel en cada borde interior conserva la pendiente UV central
  // y evita mezclar caras vecinas con el sampler lineal del nivel base.
  struct Eje { float p[4], uv[4]; int n; };
  auto eje = [](float a, float b, float lo, float hi, float dim) -> Eje {
    Eje out{{a}, {lo / dim}, 1};
    const float medio = (b - a) * 0.5f / (hi - lo);
    if (lo > 0) {
      out.uv[0] = (lo + 0.5f) / dim;
      out.p[out.n] = a + medio;
      out.uv[out.n++] = out.uv[0];
    }
    if (hi < dim) {
      out.p[out.n] = b - medio;
      out.uv[out.n++] = (hi - 0.5f) / dim;
    }
    out.p[out.n] = b;
    out.uv[out.n++] = (hi < dim ? hi - 0.5f : hi) / dim;
    return out;
  };
  const Eje x = eje(p0.x, p1.x, u0, u1, tx.w), y = eje(p0.y, p1.y, v0, v1, tx.h);
  for (int j = 1; j < y.n; ++j)
    for (int k = 1; k < x.n; ++k)
      if (x.p[k] > x.p[k-1] && y.p[j] > y.p[j-1])
        dl->AddImage(tx.id(), ImVec2(x.p[k-1], y.p[j-1]), ImVec2(x.p[k], y.p[j]),
                     ImVec2(x.uv[k-1], y.uv[j-1]), ImVec2(x.uv[k], y.uv[j]), col);
  return true;
}

// Capas del Saibaman para este cuadro, en el orden de su fila (el que usa FUN_0023b900 al encolarlas).
struct CapaSai {
  float z;
  int q;
  float ama, cuadro;
};
std::vector<CapaSai> CapasSaibaman(const Ficha& f) {
  int nr = 0, nb = 0;
  const int* fila = FilaSaibaman(g_d.fase, f.modo, nr, nb);
  auto en_ama = [&](int q) { return q >= 0 && q < int(g_d.textos.size()); };
  if (!fila || !en_ama(fila[nr])) return {};
  if (!en_ama(fila[0])) return {};
  const bool cae = f.anim_b2 == 4;
  const bool contacto = g_pend_r >= 0 && size_t(g_pend_r) < g_f.size() && &f == &g_f[size_t(g_pend_r)];
  const float inicio = cae ? f.anim_t0 : contacto ? g_pend_t : f.reposo_t;
  const float dur = std::max(1.f, g_d.textos[size_t(fila[cae ? nr : 0])].dur);
  float cuadro = std::max(0.f, g_ahora - inicio);
  if (g_b2_pal) {
    const int periodo = CamposPal(dur);
    const int campo = int(cuadro * 50.f);
    const int n = (cae || contacto) ? std::min(campo, periodo - 1) : campo % periodo;
    cuadro = 0.f;
    for (int k = 0; k < n; ++k) cuadro = dbz3::b2caja::Chop(double(cuadro) + double(1.2f));
  } else cuadro = (cae || contacto) ? std::min(dur-1, cuadro*60.f) : std::fmod(cuadro*60.f, dur);
  const int desde = cae ? nr : 0, cuantas = cae ? nb : nr;
  // Orden nativo (FUN_0023b900, b2.c:192083-192089): la cola se ordena por la z de la pose de cada capa (mayor = antes) y,
  // a igual z, la encolada despues sale antes. Con la lista tal cual, el crater (fila I) quedaba encima de la capsula.
  std::vector<CapaSai> ord;
  for (int j = 0; j < cuantas; ++j) {
    const int q = fila[desde + j];
    if (!en_ama(q)) continue;
    // La duracion del grupo viene de la tierra. Las capas cortas de
    // caida se apagan por separado. CMN 358/164..167: 36, 59, 59, 66.
    // No envolver el tiempo de la cabeza cuando ya ha desaparecido.
    const auto& capa = g_d.textos[size_t(q)];
    if (cae && !(capa.flags_b & 6u) && cuadro >= capa.dur) continue;
    const auto& cl = g_d.textos[size_t(q)].claves;
    float z = 0;
    if (!cl.empty()) {
      const float cq = std::floor(std::fmod(cuadro, std::max(1.0f, g_d.textos[size_t(q)].dur)));
      z = cl.back()[7];
      for (size_t i = 1; i < cl.size(); ++i) {
        if (cq >= cl[i][0]) continue;
        const float fz = cl[i][0] > cl[i - 1][0] ? std::clamp((cq - cl[i - 1][0]) / (cl[i][0] - cl[i - 1][0]), 0.0f, 1.0f) : 1.0f;
        z = cl[i - 1][7] + (cl[i][7] - cl[i - 1][7]) * fz;
        break;
      }
    }
    ord.push_back({z, q, cuadro, cuadro});
  }
  return ord;
}
void DibCapaSai(ImDrawList* dl, const CapaSai& c, ImVec2 p, float e, ImU32 col) {
  Lienzo L;
  L.o = p;
  L.s = e;
  const auto& sp = g_d.textos[size_t(c.q)];
  if (REXCVAR_GET(dbz3_b2_saibaman_ama) && DibCapaSaibaman(dl, sp, L, c.ama, col)) return;
  if (sp.tex >= 0) DibSp(dl, g_d.textos, g_tloc, c.q, L, c.cuadro, col, -sp.px, -sp.py);
}

// Una pieza sobre el tablero; devuelve la y de pantalla de su parte de arriba.
//   Saibaman: sus capas de sprites del #AMA 343+5k (fila de la fase y el modo; ver FilaSaibaman).
//   Goku: mini 3D del tablero (con sprite 155 como respaldo); aliados/rivales: retrato hexagonal sobre la peana 3D de ficha;
//   Saibaman: cabeza del #AMA sobre el hoyo. Corroborado por original_fase1_p1.png; no usar cuerpos enteros aqui.
float SuaveB2(float u) {
  u = std::clamp(u, 0.f, 1.f);
  return u * u * (3.f - 2.f * u);
}
float ArcoB2(float u) {
  u = std::clamp(u, 0.f, 1.f);
  return 4.f * u * (1.f - u);
}
float VueloPopo(const Ficha& f) {
  if (g_alf.dende || g_alf.i < 0 || size_t(g_alf.i) >= g_f.size() || &g_f[size_t(g_alf.i)] != &f ||
      g_ahora < g_alf.t_mueve || f.casilla != g_alf.dest) return -1;
  return std::clamp((g_ahora - g_alf.t_mueve) / std::max(.001f, g_alf.t_fin - g_alf.t_mueve), 0.f, 1.f);
}
// Solo para el dibujo y la camara. La logica recibe el aterrizaje de
// 27A370 en el mismo instante, incluso con la opcion de vuelo activada.
ImVec2 PosVista(const Ficha& f) {
  const ImVec2 p = PosFicha(f);
  if (!REXCVAR_GET(dbz3_b2_fichas_continuas)) return p;
  const float v = VueloPopo(f);
  if (v < 0) return p;
  return {std::lerp(g_alf.x, p.x, SuaveB2(v)), std::lerp(g_alf.y, p.y, SuaveB2(v))};
}

float DibPieza(ImDrawList* dl, const Cam& k, const Ficha& f, ImVec2 pos, float t, bool sin_capas = false) {
  ImVec2 p;
  float e = 1;
  if (!k.P(pos.x, pos.y, p, &e)) return -1;
  // EU 0x278E40: el +0x64 es la atenuacion (0 normal, 0,5 a la mitad); oscurece Goku y las fichas
  // (0x23BAD0/0x23BBE0; medido 0,49), sin transparencia; el Saibaman (0x23BAC0), los numeros y la vida no la reciben.
  const bool continua = REXCVAR_GET(dbz3_b2_fichas_continuas) && f.c != kSaibaman;
  const bool sale = continua && f.oculta && f.salida_t >= 0;
  const float entrada = continua && f.brote_t >= 0 ? SuaveB2((g_ahora - f.brote_t) * 3.f) : 1.f;
  const float salida = sale ? SuaveB2((g_ahora - f.salida_t) * 4.f) : 0.f;
  const float giro = GiroDeOrden(f, g_ahora) + (1.f - entrada + salida) * 3.14159265f;
  const float alfa = 1.f - salida;
  const float andado = std::max(0.f, g_ahora - (f.punto == 1 ? f.punto_t0 : f.t_mov + f.t_giro));
  const bool paso = Andando(f, g_ahora);
  const bool ciclo_pal = PasoPal50(f);
  const float vuelo = continua ? VueloPopo(f) : -1.f;
  const float salto = vuelo >= 0 ? 72.f * ArcoB2(vuelo) :
      paso && continua && !ciclo_pal ? 10.f * ArcoB2(andado / std::max(.001f, f.punto == 1 ? f.punto_dur : f.t_dur)) : 0.f;
  const ImVec2 suelo = p;
  p.y -= e * salto;
  const float luz = f.c == kSaibaman ? 1.f : std::clamp(1.f - f.opac, 0.f, 1.f);
  const int gris = int(255.f * luz);
  const ImU32 col = IM_COL32(gris, gris, gris, int(255.f * alfa));
  float arriba = p.y - 68 * e;
  // FUN_002762b0 + FUN_00245c00 (b2.c:221429, 197231): la duracion la trae el #AMA 343+5k de la fase.
  const float brote = std::clamp((g_ahora - f.brote_t) / (48.f / 60.f), 0.0f, 1.0f);
  if (brote < 1.0f && f.c != kSaibaman) {   // aparece: destello que se cierra sobre la pieza
    const float r = (1.0f - brote) * 70.0f * e;
    dl->AddCircleFilled(ImVec2(p.x, p.y - 30 * e), r, IM_COL32(255, 255, 220, int(160 * (1.0f - brote))));
  }
  // estado para las animaciones de las fichas (CMN 334): en combate (FUN_00277890 b2.c:222312) y buscando
  // (FUN_00277d40 b2.c:222523; el "?!" sobre su casilla)
  const bool en_lucha = size_t(g_pend_j) < g_f.size() && size_t(g_pend_r) < g_f.size() &&
                        (&f == &g_f[size_t(g_pend_j)] || &f == &g_f[size_t(g_pend_r)]);
  int pose_b2 = g_ahora >= f.anim_t0 ? f.anim_b2 : -1;
  // PAL 0x2759E0 descuenta el avance de 0x2762B0 durante el iris.
  // El retroceso del perdedor empieza al pasar del estado 6 al 7.
  float tiempo_pose = f.anim_estado == 6 && f.jugador && !g_fase_rival && f.punto == 2 ? 0.f : g_ahora - f.anim_t0;
  const float reposo_t = std::max(0.0f, g_ahora - f.reposo_t);
  if (f.seleccionada && !paso && !en_lucha && pose_b2 < 0) {
    // 0x278120, 0x275C70. Solo Goku alterna 25/0. Las demas repiten 25.
    pose_b2 = 25;
    tiempo_pose = reposo_t;
    if (f.c == kGoku && f.bando == 4) {
      CargarGoku3D();
      if (const auto* sel = ClipGoku(25)) {
        const float a = float(CamposPal(float(sel->cuadros)));
        const float b = float(CamposPal(float(g_goku_espera.cuadros)));
        float campo = std::fmod(reposo_t * 50.f, a+b);
        if (campo >= a) { campo -= a; pose_b2 = 0; }
        tiempo_pose = campo / 50.f;
      }
    }
  }
  if (f.c == kSaibaman) {
    // Las capas del personaje son independientes de los efectos de T6.
    auto capas = CapasSaibaman(f);
    if (!capas.empty()) {
      std::reverse(capas.begin(), capas.end());   // a igual z, la encolada despues sale antes
      std::stable_sort(capas.begin(), capas.end(), [](const CapaSai& a, const CapaSai& b) { return a.z > b.z; });
      if (!sin_capas)
        for (const CapaSai& c : capas) DibCapaSai(dl, c, p, e, col);
    } else if (g_thoyo && g_tcabezas) {   // sin el #AMA (otra ISO): los sprites propios de antes
      dl->AddImage(g_thoyo.id(), ImVec2(p.x - 36 * e, p.y - 18 * e), ImVec2(p.x + 36 * e, p.y + 18 * e));
      const int n = int(t * 3) % 3;
      const float alto = 56 * e * brote;
      dl->AddImage(g_tcabezas.id(), ImVec2(p.x - 28 * e, p.y + 8 * e - alto), ImVec2(p.x + 28 * e, p.y + 8 * e),
                   ImVec2(float(n) / 3, 0), ImVec2(float(n + 1) / 3, brote), col);
      if (brote < 1.0f)
        for (int q = 0; q < 6; ++q) {
          const float an = float(q) * 1.047f + brote * 2.0f, d = brote * 40 * e;
          dl->AddCircleFilled(ImVec2(p.x + std::cos(an) * d, p.y - std::fabs(std::sin(an)) * d * 0.6f),
                              4 * e * (1.0f - brote), IM_COL32(120, 80, 40, 220));
        }
    }
    arriba = p.y - 48 * e;
  } else if (f.c == kGoku && f.bando == 4 && (g_tgoku || (CargarGoku3D(), g_goku3d.malla))) {   // eB2b: sin el sprite de la fase (g_tgoku) el 3D no se cargaba nunca y Goku salia como carta
    dl->AddEllipseFilled(suelo, ImVec2(22 * e, 7 * e), IM_COL32(0, 0, 0, int(90 * (1.f - salida))));
    // en 3D (su modelo del tablero de B2, andando durante el paso); sin el, el sprite de la intro
    g_goku_giro = GiroDeOrden(f, g_ahora);
    if (!DibGoku3D(dl, p, e, paso ? andado : reposo_t, Andando(f, g_ahora), en_lucha ? std::max(0.001f, g_ahora - g_pend_t) : 0,
                   0, alfa,
                   pose_b2, tiempo_pose, f.anim_estado, luz) && g_tgoku)
      dl->AddImage(g_tgoku.id(), ImVec2(p.x - 29 * e, p.y - 80 * e), ImVec2(p.x + 29 * e, p.y), ImVec2(0, 0), ImVec2(1, 1), col);
    arriba = p.y - 90 * e;   // 13,33 u x 512/63 x cos 27 grados, entre k
  } else if (DibFicha3D(dl, f.idx, p, e, paso ? andado : reposo_t, giro, Andando(f, g_ahora), en_lucha,
                        -1, pose_b2, tiempo_pose, f.anim_estado, alfa, luz)) {
    arriba = p.y - 104 * e;   // (11 u x 512/50 x cos 27 grados, entre k) la ficha 3D del original (CMN 335) con el retrato y el dorso de su pieza
  } else {
    const size_t dorso = size_t(f.idx) * 2 + 1;
    ImVec2 v[7];
    bool ok = f.c != kSaibaman && dorso < g_tfichas.size() && g_tfichas[dorso] && k.P(pos.x, pos.y, v[0]);
    for (int i = 0; ok && i < 6; ++i) {
      const float an = 3.14159265f / 3.0f * float(i);
      ok = k.P(pos.x + 30 * std::cos(an), pos.y + 22 * std::sin(an), v[i + 1]);
    }
    if (ok) {   // el hexagono de la Z (centro 0.41, radio 0.36 de la textura 128x128)
      dl->PushTexture(ImTextureRef(g_tfichas[dorso].id()));
      dl->PrimReserve(18, 7);
      const ImDrawIdx b = ImDrawIdx(dl->_VtxCurrentIdx);
      dl->PrimWriteVtx(v[0], ImVec2(0.41f, 0.41f), col);
      for (int i = 0; i < 6; ++i) {
        const float an = 3.14159265f / 3.0f * float(i);
        dl->PrimWriteVtx(v[i + 1], ImVec2(0.41f + 0.36f * std::cos(an), 0.41f + 0.36f * std::sin(an)), col);
      }
      for (int i = 0; i < 6; ++i) {
        dl->PrimWriteIdx(b);
        dl->PrimWriteIdx(ImDrawIdx(b + 1 + i));
        dl->PrimWriteIdx(ImDrawIdx(b + 1 + (i + 1) % 6));
      }
      dl->PopTexture();
    }
    DibFicha(dl, f, ImVec2(p.x, p.y - 6 * e), 49 * e, t, col);   // B2: 0,7x el hexágono; el modelo alto debe medir ~1,4x su altura
  }
  if (PruebaSeleccionIV() && !sale && alfa > 0 && g_sel >= 0 && g_sel < int(g_f.size()) &&
      &f == &g_f[size_t(g_sel)]) {
    g_toma_iv.ficha = ImGui::GetFrameCount();
    g_toma_iv.indice = g_sel;
  }
  if (sale) return arriba;
  if (!g_log_cuadro) Barras(dl, f, ImVec2(p.x - 40 * e, p.y), e);   // B2-TAB-02: con la logica original las pone FUN_00274210
  if (!f.fuera && f.nube && g_ahora >= f.nube_t && g_d.life_ama.size() > 40) {   // FUN_002781B0: el ganador aturdido la conserva
    // FUN_00274880 caso 2 (b2.c:220529-220554,220669-220671): tres capas del AMA 397.
    // Ancladas al pie (sus claves ya llevan +52/-90), no a la altura variable de la ficha.
    const auto& ama = g_d.life_ama;
    Lienzo L;
    L.o = p;
    L.s = e;
    const float c = std::max(0.0f, g_ahora - f.nube_t) * 60.0f;
    auto dib = [&](int entrada, int bucle, float t0) {
      const float d = std::max(1.0f, ama[size_t(entrada)].dur);
      const int k = t0 < d ? entrada : bucle;
      const float q = t0 < d ? t0 : std::fmod(t0 - d, std::max(1.0f, ama[size_t(k)].dur));
      const auto& claves = ama[size_t(k)].claves;
      float grados = claves.empty() ? 0.0f : claves.back()[6];
      for (size_t i = 1; i < claves.size(); ++i) {
        const auto &a = claves[i - 1], &b = claves[i];
        if (q >= b[0]) continue;
        grados = std::lerp(a[6], b[6], std::clamp((q - a[0]) / std::max(0.001f, b[0] - a[0]), 0.0f, 1.0f));
        break;
      }
      DibNativa01(dl, ama, g_ticonos, k, L, q, IM_COL32_WHITE, 0, -1, true, grados * 0.01745329252f);
    };
    dib(26, 27, c);
    dib(29, 30, c);
    dib(39, 40, c);
  }
  return arriba;
}

// EU 0x27A790 FUN_0027a790 (posicion de la pieza en el mapa, ya con el desplazamiento de su hueco)
ImVec2 PosFicha(const Ficha& f) {
  if (f.punto != 0) {   // ordenes 65/66: punto del mapa, sin tocar la casilla logica
    float k = f.punto_dur > 0 ? std::clamp((g_ahora - f.punto_t0) / f.punto_dur, 0.0f, 1.0f) : 1.0f;
    if (f.punto == 1 && f.pasos_contacto > 0)
      k = std::min(1.f, ContadorPasoPal(f.c == kGoku, (g_ahora - f.punto_t0)*50.f) / f.pasos_contacto);
    return ImVec2(f.punto_x0 + (f.punto_x - f.punto_x0) * k, f.punto_y0 + (f.punto_y - f.punto_y0) * k);
  }
  const Casilla &a = g_d.casillas[size_t(f.desde)], &b = g_d.casillas[size_t(f.casilla)];
  // lineal, tras el giro (0x273630: inicio + direccion * 4 * cuadros)
  float k = std::clamp((g_ahora - f.t_mov - f.t_giro) / std::max(f.t_dur, 0.01f), 0.0f, 1.0f);
  // EU 0x273950 FUN_00273950 (x, y de la casilla + el desplazamiento del hueco: tabla 0x3A2C20 -> 0x2739A8..; solo el 0 y el 1 se usan)
  // hueco 1 de la casilla: (+60, -20) (FUN_00273950 -> 0x2739A8)
  // Huecos 2-5: red de seguridad de dibujo, nunca capacidad adicional del nodo.
  static constexpr float kSlotX[6] = {0.0f, 60.0f, -60.0f, -60.0f, 60.0f, 0.0f};
  static constexpr float kSlotY[6] = {0.0f, -20.0f, -20.0f, 20.0f, 20.0f, 30.0f};
  if (size_t(g_llegada_aliada.aliado) < g_f.size() && &f == &g_f[size_t(g_llegada_aliada.aliado)]) {
    // Estado 5. Desplazamiento de 4 px por campo, sin dar otro salto.
    const float avance = (g_ahora - g_llegada_aliada.apartar) * 50.f * 4.f;
    const float u = std::clamp(avance / std::hypot(kSlotX[1], kSlotY[1]), 0.f, 1.f);
    return ImVec2(b.x + kSlotX[1] * u, b.y + kSlotY[1] * u);
  }
  const int sa = std::clamp(f.slot_ant, 0, 5), sb = std::clamp(f.slot, 0, 5);
  const float ax = a.x + kSlotX[sa], ay = a.y + kSlotY[sa];
  float bx = b.x + kSlotX[sb], by = b.y + kSlotY[sb];
  // FUN_00273630: 4 px por avance, no distancia / duracion total. El cuadro extra de
  // FUN_00273800 es para terminar el paso, no para repartir el avance. Se preservan
  // el plazo, los contactos y las recolocaciones entre huecos.
  if ((REXCVAR_GET(dbz3_b2_presentacion_pal) || REXCVAR_GET(dbz3_b2_paso_4px)) &&
      f.desde != f.casilla && f.corta == 0 && sa == sb && sa <= 1) {
    const float dist = std::hypot(bx - ax, by - ay);
    if (dist > 0.0f)
      k = std::clamp((g_ahora - f.t_mov - f.t_giro) * (4.0f * 60.0f) / dist, 0.0f, 1.0f);
  }
  if ((PasoPal50(f) || REXCVAR_GET(dbz3_b2_fichas_continuas)) && f.desde != f.casilla &&
      (REXCVAR_GET(dbz3_b2_presentacion_pal) || REXCVAR_GET(dbz3_b2_paso_4px))) {
    // 273630: normalizar despues de aplicar AMBOS huecos. El contacto
    // se detiene en el paso de 2738A0, sin volver al centro al cambiar de estado.
    const float d = std::hypot(bx - ax, by - ay);
    float pasos = std::max(0.f, (g_ahora - f.t_mov - f.t_giro) * 60.f);
    if (PasoPal50(f)) pasos = ContadorPasoPal(f.c == kGoku, (g_ahora - f.t_mov - f.t_giro) * 50.f);
    if (f.corta > 0) pasos = std::min(pasos, float(std::max(0, PasosContacto(std::hypot(b.x - a.x, b.y - a.y)))));
    k = d > 0 ? std::min(1.f, 4.f * pasos / d) : 1.f;
    return ImVec2(std::lerp(ax, bx, k), std::lerp(ay, by, k));
  }
  if (f.corta > 0) {   // contacto: se queda a `corta` px del centro de destino, sobre la recta de llegada
    const float dx = bx - ax, dy = by - ay, d = std::hypot(dx, dy);
    if (d > f.corta) {
      bx -= dx / d * f.corta;
      by -= dy / d * f.corta;
    }
  }
  return ImVec2(ax + (bx - ax) * k, ay + (by - ay) * k);
}

// studies 2 G04: ordenes 65/66 (FUN_002774F0). Arranca el movimiento al punto (x, y) a 4 px por cuadro (240 px/s) o,
// si ya va a ese mismo punto, devuelve lo que le queda. El hilo de la orden 66 espera a que FUN_002774F0 diga que llego;
// la 65 lo ignora y la pieza sigue andando sola. DS45: si ya esta en el punto, el original termina la tarea en el acto
// (FUN_002774F0 devuelve != 0), no espera 2 cuadros.
// EU 0x2774F0 FUN_002774f0 (anda a un punto del mapa a 4 px por cuadro; ordenes 65/66)
float IrAPunto(Ficha& f, int orden, float x, float y, float ahora) {
  if (f.punto == 1 && f.punto_orden == orden && f.punto_x == x && f.punto_y == y) {
    const float resta = f.punto_t0 + f.punto_dur - ahora;
    return resta > 0.0f ? resta : 0.0f;   // DS45: ya en el punto -> la tarea acaba en el acto
  }
  const ImVec2 p = PosFicha(f);
  const float dx = x - p.x, dy = y - p.y, d = std::hypot(dx, dy);
  const float g_ant = GiroDeOrden(f, ahora);   // continua desde el angulo fijo de 61/62 si lo habia
  f.giro_obj_activo = false;   // andar al punto vuelve a mandar sobre el angulo de 61/62
  f.punto = 1;
  f.pasos_contacto = 0;
  f.punto_orden = orden;
  f.punto_x = x;
  f.punto_y = y;
  f.punto_x0 = p.x;
  f.punto_y0 = p.y;
  f.punto_t0 = ahora;
  f.anim_b2 = -1;   // andar al punto tambien vuelve al reposo (ordenes 65/66 y la vuelta del combate)
  f.anim_estado = 0;
  // EU 0x2733B0 FUN_002733b0
  f.punto_dur = d / 240.0f;   // 0x2733B0 FUN_002733B0 (de FUN_002774F0): 4 px por llamada = por cuadro de 60 Hz
  if (d > 0.001f) {   // mira hacia el punto y anda (el giro del original es el mismo de los pasos por casilla)
    const float g = g_ant;
    f.giro0 = g;
    f.giro1 = std::atan2(dx, dy);
  // EU 0x277DD0 FUN_00277dd0 (la pieza del jugador se pone mirando al destino sin girar)
  f.t_giro = f.jugador ? 0.0f : std::fabs(Dif(g, f.giro1)) / kVelGiro;
    if (f.jugador) f.giro0 = f.giro1;
    f.t_mov = ahora;
    f.t_dur = f.punto_dur;
  }
  return d > 0.001f ? f.punto_dur : 0.0f;   // DS45: ya en el punto -> sin espera
}

// Pasa a "llego" las piezas de las ordenes 65/66 y deja el registro una sola vez. Se llama cada cuadro antes de los
// guiones, asi la 66 se libera en el primer cuadro en que ya esta en el punto (y no antes).
void ActualizarPuntos() {
  for (Ficha& f : g_f) {
    if (f.punto != 1 || g_ahora < f.punto_t0 + f.punto_dur) continue;
    f.punto = 2;
    REXLOG_INFO("dbz3 tablero b2: B2 orden {}: pieza={} llego a ({:.0f}, {:.0f})", f.punto_orden, f.n, f.punto_x,
                f.punto_y);
  }
}

// Recolocacion andando tras el combate. EU 0x2778F0 FUN_002778f0 (hueco destino 0) / EU 0x2779D0 FUN_002779d0 (hueco 1)
// ponen el estado 5 de la pieza con su destino = su casilla; FUN_00277470 espera a que ninguna pieza este en el estado 5.
// EU 0x278400 FUN_00278400 elige la pieza del hueco 1/2 de la casilla del ganador: la que entro a luchar (el que se movio).
// El paso es el mismo de las ordenes 65/66 (4 px por cuadro): desde el punto de contacto (60 px antes) al centro del hueco.
void EmpezarVuelta(int i) {
  if (i < 0 || i >= int(g_f.size()) || !Activa(g_f[size_t(i)])) {
    g_vuelta = true;   // nada que recolocar: ActualizarVuelta cierra la accion (o encadena el segundo contacto)
    return;
  }
  Ficha& f = g_f[size_t(i)];
  const Casilla& dest = g_d.casillas[size_t(f.casilla)];
  ImVec2 c(dest.x, dest.y);
  const bool retrocede = g_b2_pal && f.jugador && !g_fase_rival && f.anim_estado == 7 && f.punto == 2 && f.punto_orden == 65;
  if (retrocede && f.slot == 1) { c.x += 60.f; c.y -= 20.f; }   // 0x273950
  const ImVec2 p = PosFicha(f);
  const float d = std::hypot(c.x - p.x, c.y - p.y);
  if (d < 0.5f) {
    f.punto = 0;
    f.corta = 0;
    g_vuelta = true;   // ya esta en el centro: ActualizarVuelta cierra la accion (o encadena el segundo contacto)
    return;
  }
  const bool golpeada = f.anim_estado == 0x07;
  IrAPunto(f, 100, c.x, c.y, g_ahora);   // 100 = marca interna de la vuelta (no es una orden del guion)
  if (golpeada) f.anim_b2 = 5, f.anim_estado = 0x07;   // 0x2758E0: retrocede con el clip 5 en bucle
  f.corta = 0;
  if (retrocede) {
    // 0x2758E0 / 0x2734A0: de espaldas, 4 px por campo PAL, tambien para las cartas.
    f.giro0 = f.giro1 = f.t_giro = 0.f;
    f.t_dur = f.punto_dur = d / (4.f * 50.f);
  } else f.slot = f.slot_ant = 0;   // 0x2778F0: hueco destino = 0
  g_vuelta = true;
  REXLOG_INFO("dbz3 tablero b2: recolocacion andando de {} a la casilla {} ({:.0f} px)", Nombre(f), f.casilla, d);
}

// EU 0x236420 FUN_00236420 (estado 0x14, b2.c:189347-189380; aqui, la parte de T4 + guion de contacto: el resto del estado,
// FUN_0027EEF0/FUN_00279050, son los datos del combate y los pone pasarela_misiones)
// Segundo rival de la casilla del ganador (EU 0x278320 FUN_00278320, estado 3 de EU 0x2360B0 FUN_002360b0). El original
// encadena el contacto con la MISMA maquina de estados que el primero (FUN_00236420) y en su estado 0x14 vuelve a llamar a
// FUN_0027F510 con las dos piezas (uGpffff88bc = la elegida, uGpffff88c0 = el segundo rival): el suceso T4 se recalcula y
// su guion de contacto se lanza (FUN_002960C0) igual que en un contacto normal. Despues, al acabar el combate, FUN_0027F3A0
// (T5) busca la fila con ese suceso y su codigo. El port se saltaba ese T4: g_suceso quedaba en -1, T5 no arrancaba ningun
// guion y el KO de un jefe encadenado no cerraba la fase. DS136 (fase 2): tras caer Ginyu, Gohan lucho contra Freezer como
// segundo rival de la casilla 17, Freezer cayo... y no salio el guion 222 (T5 suceso 22 codigo 4) -> 303 -> orden 41, asi
// que la fase se quedo en "fase enemiga del turno N" para siempre.
void SegundoContacto(int segundo) {
  Contacto(g_sel, segundo);   // con T4 (FUN_0027F510), como FUN_00236420 estado 0x14
}

// Maquina de estados de las poses (tabla 0x378F80). Sin ella cada pose se clavaba en su ultimo cuadro.
void ActualizarPoses() {
  for (size_t i = 0; i < g_f.size(); ++i) {
    Ficha& f = g_f[i];
    // El resultado del combate puede llegar mientras el tablero no se dibuja.
    if (f.inicio_caida) {
      if (std::getenv("DBZ3_TEST_B2_ORDENES"))
        REXLOG_INFO("dbz3 B2 Saibaman KO inicio {:.3f}, modo {}, duracion {:.3f}", g_ahora, f.modo, DurCaidaSaibaman(f));
      f.anim_t0 = g_ahora;
      f.inicio_caida = false;
    }
    const float el = g_ahora - f.anim_t0;
    if (f.anim_b2 >= 0 && el >= 0) {
      if (f.pose_fin >= 0 && g_ahora >= f.pose_fin) PonerPose(f, -1, 0);   // 0x277FA0
      else if (f.c == kSaibaman) {
        if (f.anim_b2 == 4 && el >= DurCaidaSaibaman(f)) {
          if (std::getenv("DBZ3_TEST_B2_ORDENES"))
            REXLOG_INFO("dbz3 B2 Saibaman KO fin {:.3f}", g_ahora);
          PonerPose(f, -1, 0);
          if (f.fuera) f.punto = f.corta = 0;
        } else if (f.anim_b2 != 4 && f.anim_estado >= 7 && f.anim_estado <= 9) PonerPose(f, -1, 0);
      } else if (f.anim_estado == 0x07) {   // 0x2758E0: hasta volver a su hueco
        if (g_vuelta_pend != int(i) && f.punto != 1) PonerPose(f, 4, 0x08);
      } else if (el >= DurPose(f, f.anim_b2)) {
        const int sig = f.pose_sig;
        const float fin = f.pose_fin;
        if (sig >= 0) PonerPose(f, sig, f.estado_sig), f.pose_fin = fin;
        else if (f.anim_estado == 0x04) PonerPose(f, -1, 0);   // 0x275AE0
        else if (f.anim_estado == 0x08) {                      // 0x275860: fuera del tablero o levantarse
          PonerPose(f, f.fuera ? -1 : 6, f.fuera ? 0 : 0x09);
          if (f.fuera) f.punto = f.corta = 0;
        } else if (f.anim_estado == 0x09) PonerPose(f, f.nube ? 0x0B : -1, 0);   // 0x2757C0: aturdida, en bucle
      }
    }
    if (f.nube && f.nube_t > g_ahora && (f.anim_estado < 7 || f.anim_estado > 9)) f.nube_t = g_ahora;
    const bool en_contacto = int(i) == g_pend_j || int(i) == g_pend_r;
    const bool gira = f.desde != f.casilla && g_ahora < f.t_mov + f.t_giro;
    const bool ocupada = (f.anim_b2 >= 0 && el >= 0) || en_contacto || gira || Andando(f, g_ahora);
    const bool seleccion = g_b2_pal && g_estado == kJuego && !g_hud_espera && !g_fase_rival &&
        int(i) == g_sel && f.jugador && f.movs > 0 && !ocupada && g_pend_j < 0 &&
        !HilosOcupados() && !EscenaAbierta() && !g_elegir;
    if ((ocupada && !gira) || seleccion != f.seleccionada) f.reposo_t = g_ahora;
    f.seleccionada = seleccion;
  }
}
void ActualizarVuelta() {
  if (!g_vuelta || g_vuelta_pend >= 0) return;
  for (const Ficha& f : g_f)
    if (f.punto_orden == 100 && (f.punto == 1 ||
        (g_b2_pal && f.jugador && !g_fase_rival && f.punto == 2 && (f.anim_estado == 8 || f.anim_estado == 9)))) return;
  for (Ficha& f : g_f)
    if (f.punto == 2 && f.punto_orden == 100) {
      // PAL 0x2735B4 fija la posicion al llegar. Al soltar el punto,
      // PosFicha no debe repetir el trayecto desde la casilla de partida.
      if (f.jugador && !g_fase_rival) {
        f.desde = f.casilla;
        f.slot_ant = f.slot;
      }
      f.punto = 0;
    }
  g_vuelta = false;
  if (g_2contacto >= 0) {
    const int segundo = g_2contacto;
    g_2contacto = -1;
    SegundoContacto(segundo);   // 0x2360B0 estado 3 -> FUN_00236420 estado 0x14 (con T4)
    return;
  }
  FinDeAccion();
}

// B2-TAB-02 (dbz3_b2_tablero_logica_original): en vez de traducir FUN_00274880 (marcador de cada pieza: cifra, entradas y
// salidas) y FUN_00274210 (columna de vida), se EJECUTAN del ELF de B2 (EU) con el interprete del port (iw_mips, el mismo de
// los minijuegos de IW). El port solo hace de puente:
//   entrada: registro de cada pieza (0x69B7A0 + 0x24 n: +1 vidas, +2 / +3 movimientos o acciones, +4 personaje, +6 estado y
//            bando), su punto del mapa (registro visual, +0 / +4), el paso de tiempo (gp-0x7994) y los avisos de fase
//            (EU 0x278F90 FUN_00278f90 al empezar la del jugador, EU 0x278EE0 FUN_00278ee0 la enemiga) y de pieza ocupada
//            (EU 0x277060 FUN_00277060: 0 mientras anda o esta en un contacto o una busqueda, 1 al acabar);
//   dibujo:  cada sprite que el original encola (EU 0x23B900 FUN_0023b900) lo pinta Mapa397 en su punto;
//   datos:   la duracion de cada anim (EU 0x245C00 FUN_00245c00) sale del CMN 397 ya cargado; los sonidos, mudos.
// El estado del marcador vive en la memoria del invitado (registro visual +0x28..+0x40), como en el original. Si el ELF no
// es el europeo o una llamada se sale del interprete, se avisa una vez y vuelve el dibujo del port.
// 238AF0: el contador pertenece a la colocacion T7, incluso si varias
// comparten el mismo registro. Solo corre mientras pasa las banderas.
// t ya esta en segundos: un campo a 50 Hz aporta 1,2 y a 60 Hz aporta 1.
float RelojT7(Datos::Adorno& ad, float t, bool visible, float dur) {
  if (ad.ultimo >= 0 && t < ad.ultimo) ad.reloj = 0;
  if (ad.ultimo >= 0 && t >= ad.ultimo && ad.visible)
    ad.reloj += (double(t) - ad.ultimo) * 60.0;
  ad.ultimo = t;
  ad.visible = visible;
  if (!(dur > 0) || !std::isfinite(ad.reloj)) return 0;
  ad.reloj = std::fmod(ad.reloj, double(dur));
  // Estabilizar fronteras de rectangulo al convertir segundos float a cuadros.
  const double entero = std::round(ad.reloj);
  const double c = std::abs(ad.reloj - entero) < 0.0005 ? entero : ad.reloj;
  return c >= dur ? 0.f : float(c);
}
// 1A86E0 / 1A8200: el extremo derecho es inclusivo. Se repite
// duracion-1 solo para la lista que tiene su bit, tras el modulo exterior.
float TiempoListaT7(float c, float dur, bool repetir) {
  const float fin = dur - 1;
  if (!(fin > 0) || !(c > 0)) return 0;
  if (c <= fin || !repetir) return std::min(c, fin);
  const float r = std::fmod(c, fin);
  return r == 0 ? fin : r;
}
std::array<float, 8> PoseT7(const Datos::Sprite& sp, float c) {
  if (sp.claves.empty()) return {0, 0, 0, 1, 1, 1, 0, 0};
  c = TiempoListaT7(c, sp.dur_a, (sp.flags_b & 2) != 0);
  auto it = std::upper_bound(sp.claves.begin(), sp.claves.end(), c,
                             [](float t, const auto& k) { return t < k[0]; });
  if (it == sp.claves.begin()) return *it;
  auto a = *std::prev(it);
  if (it == sp.claves.end()) return a;
  const auto& b = *it;
  const float u = (c - a[0]) / (b[0] - a[0]);
  for (size_t j = 1; j < a.size(); ++j) a[j] += (b[j] - a[j]) * u;
  return a;
}
const Datos::Sprite::Recorte* RecorteT7(const Datos::Sprite& sp, float c) {
  if (sp.recortes.empty()) return nullptr;
  c = TiempoListaT7(c, sp.dur_b, (sp.flags_b & 4) != 0);
  const auto it = std::upper_bound(sp.recortes.begin(), sp.recortes.end(), c,
                                   [](float t, const auto& r) { return t < r.cuadro; });
  return &*(it == sp.recortes.begin() ? it : std::prev(it));
}
struct DibujoT7 {
  const Datos::Sprite* sp;
  float cuadro, x, y, z;
};
ImVec2 VerticeT7(const std::array<float, 8>& a, float x, float y) {
  const float rad = a[6] * 0.01745329252f, cs = std::cos(rad), sn = std::sin(rad);
  return {a[1] + x * a[4] * cs - y * a[5] * sn, a[2] + x * a[4] * sn + y * a[5] * cs};
}
void DibujarT7(ImDrawList* dl, const Cam& cam, const DibujoT7& d) {
  // 238AF0 suma la pose al ancla para la cola. 23Axxx vuelve a
  // sumar A al dibujar el sprite. 23BA74 guarda f21 con SWC1, sin truncar.
  const auto& sp = *d.sp;
  const float c = d.cuadro;
  const auto* r = RecorteT7(sp, c);
  if (!r || r->tex < 0 || size_t(r->tex) >= g_tadornos.size()) return;
  const auto& tex = g_tadornos[size_t(r->tex)];
  if (!tex || !(tex.w > 0 && tex.h > 0)) return;
  const auto a = PoseT7(sp, c);
  const auto rgba = ColorAmaPal(sp, c);
  auto canal = [](float v) { return int(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f); };
  const ImU32 col = IM_COL32(canal(rgba[0]), canal(rgba[1]), canal(rgba[2]), canal(rgba[3] * a[3]));
  ImVec2 p;
  float e = 1;
  if (!cam.P(d.x, d.y, p, &e)) return;
  auto punto = [&](float x, float y) {
    const ImVec2 v = VerticeT7(a, x, y);
    return ImVec2(p.x + e * v.x, p.y + e * v.y);
  };
  auto uv = [&](float u, float v) {
    return ImVec2(std::clamp(u / tex.w, 0.f, 1.f), std::clamp(v / tex.h, 0.f, 1.f));
  };
  if (r->gs == 0x48) dl->AddCallback(rex::ui::kImDrawBlendAdditive, nullptr);
  dl->AddImageQuad(tex.id(), punto(sp.x0, sp.y0), punto(sp.x1, sp.y0), punto(sp.x1, sp.y1), punto(sp.x0, sp.y1),
                   uv(r->u0, r->v0), uv(r->u1, r->v0), uv(r->u1, r->v1), uv(r->u0, r->v1), col);
  if (r->gs == 0x48) dl->AddCallback(rex::ui::kImDrawBlendAlpha, nullptr);
}

namespace logica {
constexpr uint32_t kGp = 0x3ABCF0, kCab = 0x1700000, kVis = 0x1700100, kReg = 0x69B7A0, kAma = 0x1600000;
struct Cmd {
  int anim, img;
  float c, dy, x, y, z;   // z de la pose; Cuadro suma la profundidad relativa a la camara.
  int ficha = -1;
  uint32_t origen = 0;
};
struct Est {
  dbz3::iwmips::Ee ee;
  int cargado = 0;   // 0 sin probar, 1 listo, -1 no vale
  size_t n = 0;
  int fase = -1;
  bool rival = false;
  float ult = -1;
  std::vector<int> pide;
  std::vector<char> vista;
  std::vector<ImVec2> pos;
  std::vector<Cmd> cola;
};
Est& St() {
  static Est* s = new Est;   // la imagen del invitado (32 MB) solo se reserva si el ajuste se enciende
  return *s;
}
float Fpr(const dbz3::iwmips::Ee& e, int i) {
  const uint32_t b = e.F(i);
  float f;
  std::memcpy(&f, &b, 4);
  return f;
}
bool Lista() {
  if (!REXCVAR_GET(dbz3_b2_tablero_logica_original) || g_d.life_ama.size() <= 0x85) return false;
  Est& s = St();
  if (s.cargado == 0) {
    s.cargado = -1;
    auto& e = s.ee;
    if (e.Cargar(dbz3::pasarela::nave::ElfB2(), 0x100000, 0x2A4100) && e.R32(0x274880) == 0x27BDFEA0 &&
        e.R32(0x274210) == 0x27BDFEB0 && e.R32(0x23B900) == 0x27BDFF50 && e.R32(0x278F90) == 0x8F8388B8 &&
        e.R32(0x278EE0) == 0x8F8388B8) {
      e.gp = kGp;
      e.puentes[0x23B900] = [](dbz3::iwmips::Ee& c) {   // (cuadro f12, dy f13, anim a0, imagen a1, punto a2, #AMA a3, ...)
        const auto& la = g_d.life_ama;
        const int anim = int(uint32_t(c.r[4])), img = int(uint32_t(c.r[5]));
        const uint32_t pt = uint32_t(c.r[6]);
        float cuadro = Fpr(c, 12);
        if (anim >= 0 && anim < int(la.size()) && la[size_t(anim)].dur >= 1.0f) {   // el original lo reduce a la duracion
          const float d = float(int(la[size_t(anim)].dur));
          cuadro -= float(int(cuadro / d)) * d;
        }
        // FUN_0023b900 toma el z de la pose (FUN_001a86e0, clave +0x18).
        const float y = c.Rf(pt + 4);
        float z = 0;
        if (anim >= 0 && anim < int(la.size())) {
          const auto& cl = la[size_t(anim)].claves;
          if (!cl.empty()) z = cl.back()[7];
          for (size_t i = 1; cuadro >= 0 && i < cl.size(); ++i) {
            if (cuadro >= cl[i][0]) continue;
            const float f = cl[i][0] > cl[i - 1][0] ? std::clamp((cuadro - cl[i - 1][0]) / (cl[i][0] - cl[i - 1][0]), 0.0f, 1.0f) : 1.0f;
            z = cl[i - 1][7] + (cl[i][7] - cl[i - 1][7]) * f;
            break;
          }
        }
        St().cola.push_back({anim, img, cuadro, Fpr(c, 13), c.Rf(pt), y, z, -1, pt});
      };
      e.puentes[0x245C00] = [](dbz3::iwmips::Ee& c) {   // FUN_00245c00(#AMA, anim): cuadros que dura
        const auto& la = g_d.life_ama;
        const uint32_t a = uint32_t(c.r[5]);
        c.r[2] = uint64_t(int64_t(a < la.size() ? int(la[a].dur) : 0));
      };
      e.puentes[0x147420] = [](dbz3::iwmips::Ee&) {};   // sonidos de los estados 4 / 5: los pone la marca del port
      e.puentes[0x147260] = [](dbz3::iwmips::Ee&) {};
      s.cargado = 1;
      REXLOG_INFO("dbz3 tablero b2: B2-TAB-02: logica original activa (FUN_00274880 / FUN_00274210 del ELF en el interprete)");
    } else {
      REXLOG_WARN("dbz3 tablero b2: B2-TAB-02: el ELF de B2 no es el europeo o no se pudo cargar ({}): sigue el port", e.error());
    }
  }
  return s.cargado == 1;
}
void Empieza() {
  Est& s = St();
  s.vista.assign(g_f.size(), 0);
  s.pos.assign(g_f.size(), ImVec2(0, 0));
}
void Vista(int ficha, ImVec2 pos) {
  Est& s = St();
  if (ficha < 0 || size_t(ficha) >= s.vista.size()) return;
  s.vista[size_t(ficha)] = 1;
  s.pos[size_t(ficha)] = pos;
}
void Cuadro(ImDrawList* dl, const Cam& k, float t, const std::vector<DibujoT7>& adornos) {
  Est& s = St();
  auto& e = s.ee;
  const size_t n = g_f.size();
  auto dib_ficha = [&](size_t i, bool sin_capas = false) {
    const auto& f = g_f[i];
    DibPieza(dl, k, f, s.pos[i], t, sin_capas);
  };
  auto dib_respaldo = [&] {
    for (const auto& d : adornos) DibujarT7(dl, k, d);
    if (s.vista.size() != n) return;
    for (size_t i = 0; i < n; ++i)
      if (s.vista[i]) dib_ficha(i);
  };
  if (!n || n > 60 || s.vista.size() != n) return dib_respaldo();
  auto reg = [](size_t i) { return kReg + 0x24u * uint32_t(i); };
  auto vis = [](size_t i) { return kVis + 0x50u * uint32_t(i); };
  const bool nueva = n != s.n || g_d.fase != s.fase || t + 0.5f < s.ult;   // otra fase o la misma desde el principio
  e.W32(kGp - 0x7748, kCab);
  e.W32(kCab + 0x28, uint32_t(n) + 1);
  e.W32(kGp - 0x72D0, kVis);
  e.W32(0x698DCC, kAma);
  if (nueva) e.Cero(kVis, 0x50u * uint32_t(n + 2));
  auto cuenta = [](const Ficha& f) { return uint8_t(std::clamp(f.rival ? f.acciones : f.movs, 0, 9)); };
  for (size_t i = 1; i <= n; ++i) {
    const Ficha& f = g_f[i - 1];
    const uint32_t r = reg(i), v = vis(i);
    e.W8(r, 0);
    e.W8(r + 1, uint8_t(std::clamp(f.barras, 0, 5)));
    e.W8(r + 2, cuenta(f));
    e.W8(r + 3, uint8_t(std::clamp(f.rival ? f.acc_turno : f.movs_turno, 0, 9)));
    e.W16(r + 4, uint16_t(f.c));
    e.W16(r + 6, uint16_t((s.vista[i - 1] && !f.fuera ? 2 : 0) | (f.rival ? 0x20 : 0x10)));   // bando: rival 0x20, el resto (reserva incluida) 0x10
    // FUN_00275120 lee los shorts de ataque/defensa de la pieza, no del registro visual.
    e.W16(r + 0x10, uint16_t(f.ataque));
    e.W16(r + 0x12, uint16_t(f.defensa));
    if (nueva) {   // EU 0x2766D0 FUN_002766d0: registro visual a cero; la columna de vida ya en su valor y el marcador sin nada
      e.W16(v + 0x28, uint16_t(std::clamp(f.barras, 0, 5)));
      e.W16(v + 0x2A, 2);
      e.W16(v + 0x3C, 0x4000);
    }
    e.Wf(v, s.pos[i - 1].x);
    e.Wf(v + 4, s.pos[i - 1].y);
  }
  bool ok = true;
  if (nueva || s.rival != g_fase_rival) {   // empieza una fase: el original pide la cifra a las piezas del bando que juega
    s.rival = g_fase_rival;
    s.pide.assign(n + 1, -1);
    ok = e.Llamar(g_fase_rival ? 0x278EE0 : 0x278F90, {});
    for (size_t i = 1; i <= n; ++i) e.W8(reg(i) + 2, cuenta(g_f[i - 1]));   // la cuenta la lleva el port
  }
  for (size_t i = 1; i <= n; ++i) {
    const Ficha& f = g_f[i - 1];
    if (f.c == kSaibaman) continue;
    // EU 0x277060 FUN_00277060: 3 a las dos piezas de un contacto (EU 0x235930 / 0x235C30 / 0x236EA0: el "!!", hasta que vuelven
    // del combate); a la pieza del bando que juega, 0 al echar a andar (EU 0x236EA0) o con la marca de busqueda en su casilla
    // (4 / 5, que pinta el port) y 1 al acabar (EU 0x236AD0). Grabacion b2_tablero_f4_mov (sel_a, m00-m190).
    const int yo = int(i) - 1;
    const bool suya = g_fase_rival == f.rival;
    int pide = s.pide[i];
    if (g_pend_j >= 0 && (yo == g_pend_j || yo == g_pend_r)) {
      pide = 3;
    } else if (suya) {
      const bool ocupada = Andando(f, g_ahora) || (g_marca > 0 && t - g_marca_t < 1.2f && g_marca == f.casilla) ||
                           yo == g_pend_mov || yo == g_cont_j || yo == g_cont_r;
      pide = ocupada ? 0 : 1;
    } else if (pide == 3 || pide == 6) {
      pide = 0;   // contacto terminado o salida de Display Status de una pieza del otro bando
    }
    // FUN_00237790 -> FUN_00277420: R2 pide las cajas de ataque/defensa (tipo 6).
    // Al cerrar, no conservar el 6 heredado en las piezas del bando que no juega.
    if (g_vista) pide = 6;
    else if (f.marca_guion >= 0 && pide != 3) pide = f.marca_guion;
    if (pide != s.pide[i]) {
      if (pide >= 0) e.W16(vis(i) + 0x3A, uint16_t(pide));
      s.pide[i] = pide;
    }
  }
  e.Wf(kGp - 0x7994, nueva || s.ult < 0 ? 0.0f : std::clamp((t - s.ult) * 60.0f, 0.0f, 6.0f));
  s.n = n, s.fase = g_d.fase, s.ult = t;
  s.cola.clear();
  ok = ok && e.Llamar(0x274880, {}, 400000) && e.Llamar(0x274210, {}, 400000);
  if (!ok) {
    REXLOG_WARN("dbz3 tablero b2: B2-TAB-02: la logica original se sale del interprete ({}): sigue el port", e.error());
    s.cargado = -1;
    dib_respaldo();
    return;
  }
  if (std::getenv("DBZ3_TEST_B2_MARCA")) {
    static std::set<std::pair<int, int>> observadas;
    for (size_t i = 1; i <= n; ++i) {
      const Ficha& f = g_f[i - 1];
      if (!s.vista[i - 1] || f.marca_guion < 0 || e.R16(vis(i) + 0x38) != f.marca_guion) continue;
      const auto sprites = std::count_if(s.cola.begin(), s.cola.end(), [&](const Cmd& c) {
        return c.origen == vis(i) && c.anim >= 0x17 && c.anim <= 0x2F;
      });
      if ((sprites > 0) == (f.marca_guion > 0) && observadas.emplace(f.n, f.marca_guion).second)
        REXLOG_INFO("dbz3 tablero b2: dibujo marca pieza {} estado {}: {} sprites en cola PAL", f.n, f.marca_guion, sprites);
    }
  }
  static const bool traza = std::getenv("DBZ3_TEST_B2_HUD") != nullptr;
  static int trazas = 0;
  if (traza && (nueva || trazas < 3) && trazas < 40) {
    ++trazas;
    REXLOG_INFO("dbz3 tablero b2: B2-TAB-02: cuadro del ELF: {} piezas, {} sprites, fase rival {}", n, s.cola.size(), g_fase_rival);
  }
  if (traza) {
    static int cajas_antes = -1;
    const int cajas = int(std::count_if(s.cola.begin(), s.cola.end(), [](const Cmd& c) {
      return c.anim == 0x6B || c.anim == 0x6C || c.anim == 0x6D;
    }));
    if (cajas != cajas_antes) {
      REXLOG_INFO("dbz3 tablero b2: prueba HUD: vista {} cajas {}", g_vista, cajas);
      cajas_antes = cajas;
    }
  }
  // FUN_00276600 llama al HUD antes de encolar Goku y los retratos en el orden de las fichas.
  // FUN_0023BAD0 (Goku) / FUN_0023BBE0 (retrato) usan +50; FUN_0023B900 (HUD) usa el z de #AMA.
  const float cam_y = k.cy - kTableroAlto * 0.5f;
  auto profundidad = [&](float y, float z) { return 90000.0f - 100.0f * std::max(0.0f, y - cam_y) + z; };   // SWC1 en +0x18
  for (size_t i = 0; i < adornos.size(); ++i) {
    const auto& d = adornos[i];
    s.cola.push_back({-2, int(i), d.cuadro, 0, d.x, d.y, d.z});
  }
  for (Cmd& c : s.cola) c.z = profundidad(c.y, c.z);
  size_t retratos = 0;
  std::vector<std::vector<CapaSai>> capas(n);
  for (size_t i = 0; i < n; ++i) {
    if (!s.vista[i]) continue;
    const ImVec2 p = s.pos[i];
    if (g_f[i].c == kSaibaman) {   // FUN_0023b900: cada capa #AMA (tierra 60, cuerpo 55, cabeza 50) con su z
      capas[i] = CapasSaibaman(g_f[i]);
      for (size_t j = 0; j < capas[i].size(); ++j)
        s.cola.push_back({-3, int(j), 0.0f, 0.0f, p.x, p.y, profundidad(p.y, capas[i][j].z), int(i)});
      if (!capas[i].empty()) {   // estrellas de aturdido, delante de la cabeza
        s.cola.push_back({-4, 0, 0.0f, 0.0f, p.x, p.y, profundidad(p.y, 40.0f), int(i)});
        continue;
      }
    }
    s.cola.push_back({-1, -1, 0.0f, 0.0f, p.x, p.y, profundidad(p.y, 50.0f), int(i)});
    ++retratos;
  }
  // EU 0x238A70: mayor z primero. Un empate con la cabeza no la desplaza; tras la cabeza se inserta antes del primer empate.
  std::vector<size_t> orden;
  orden.reserve(s.cola.size());
  for (size_t i = 0; i < s.cola.size(); ++i) {
    auto it = orden.begin();
    if (it != orden.end() && s.cola[*it].z >= s.cola[i].z) {
      do { ++it; } while (it != orden.end() && s.cola[*it].z > s.cola[i].z);
    }
    orden.insert(it, i);
  }
  bool caja_dibujada = false, intercala = false;
  for (size_t i : orden) {
    const Cmd& c = s.cola[i];
    if (c.anim == -2) { DibujarT7(dl, k, adornos[size_t(c.img)]); continue; }
    if (c.anim == -3) {
      const Ficha& f = g_f[size_t(c.ficha)];
      ImVec2 p;
      float esc = 1;
      if (k.P(c.x, c.y, p, &esc))
        DibCapaSai(dl, capas[size_t(c.ficha)][size_t(c.img)], p, esc,
                   IM_COL32_WHITE);
      continue;
    }
    if (c.ficha >= 0) {
      dib_ficha(size_t(c.ficha), c.anim == -4);
      intercala |= caja_dibujada;
      continue;
    }
    ImVec2 p;
    float esc = 1;
    if (k.P(c.x, c.y, p, &esc)) Mapa397(dl, c.anim, c.img, c.c, p, esc, 2.0f * c.dy);   // dy: al encolar y al dibujar
    caja_dibujada |= c.anim >= 0x6B && c.anim <= 0x6D;
  }
  if (traza) {
    static bool probado = false;
    if (intercala && !probado) {
      probado = true;
      REXLOG_INFO("dbz3 tablero b2: prueba HUD: cola z comun, {} fichas, una caja se pinta antes de otra ficha", retratos);
    }
  }
  // solo pruebas (DBZ3_TEST_B2_HUD=ruta + DBZ3_TEST_B2_HUD_CADA=s): los sprites del mapa de este cuadro en <ruta>.mNNN, tambien
  // cuando el marcador no se pinta (contacto, escenas), en el plano de 640x448 y con el borde inclusivo
  static const char* vh = std::getenv("DBZ3_TEST_B2_HUD");
  static const float cada = std::getenv("DBZ3_TEST_B2_HUD_CADA") ? float(std::atof(std::getenv("DBZ3_TEST_B2_HUD_CADA"))) : 0.0f;
  static float ult = -100;
  static int nv = 0;
  if (vh && cada > 0 && t - ult >= cada && nv < 400) {
    ult = t;
    std::string js;
    char b[320];
    const Lienzo& L = g_log_lienzo;
    for (const QMapa& h : g_vq_mapa) {
      std::snprintf(b, sizeof(b), "%s{\"ama\":397,\"anim\":%d,\"cuadro\":%.1f,\"instancia\":\"img%d#0\",\"xy\":[[%.3f,%.3f],[0,0],[%.3f,%.3f],[0,0]]}",
                    js.empty() ? "" : ",", h.anim, double(h.c), h.img, double((h.x0 - L.o.x) / L.s), double((h.y0 - L.o.y) / L.s),
                    double((h.x1 - L.o.x) / L.s), double((h.y1 - L.o.y) / L.s));
      js += b;
    }
    std::snprintf(b, sizeof(b), "%s.m%03d", vh, nv++);
    if (std::FILE* f = std::fopen(b, "wb")) {
      std::fprintf(f, "{\"formato\":\"b2-quads-v1\",\"origen\":\"port\",\"turno\":%d,\"fase_rival\":%d,\"t\":%.3f,\"quads\":[%s]}\n", g_turno,
                   g_fase_rival ? 1 : 0, double(t), js.c_str());
      std::fclose(f);
    }
  }
}
}   // namespace logica
void DibTablero(ImDrawList* dl, const S::Area& a, float t, bool prepara, Lienzo* dende = nullptr) {
  g_vq_mapa.clear();   // B2-TAB-01 (solo pruebas): los sprites del mapa de este cuadro
  g_log_cuadro = !prepara && logica::Lista();
  if (g_log_cuadro) logica::Empieza();
  g_log_lienzo = LienzoDe(a);
  const ImVec2 W = ImGui::GetIO().DisplaySize;
  // Camara (RE sobre b2.elf, tabla de ordenes 0x379EC0): la del guion mientras corre (ordenes 9 y 11, los dos casos
  // lineales que usan los 9 #YDW: FUN_00295BD0 b2.c:239377 y FUN_00295B50 b2.c:239345); eligiendo destino, el punto
  // medio entre la ficha y la casilla resaltada (FUN_00276F50 b2.c:221885, llamado en FUN_00236EA0 b2.c:189750); en la
  // fase enemiga y mientras una ficha anda, la ficha que se mueve (FUN_00276FF0 b2.c:221903; FUN_00235E70 b2.c:189142,
  // FUN_002365D0 b2.c:189388); en el contacto, la ficha que se movio (FUN_00235780 b2.c:188931 y FUN_00236420
  // b2.c:189366), no el punto medio. La camara del original es su esquina superior izquierda y esta acotada cada cuadro
  // a [0, mapa - vista] (FUN_0023ACB0 b2.c:191749-191766); aqui g_cam_x/y es el centro de la vista.
  ImVec2 obj(g_d.ancho * 0.5f, g_d.alto * 0.5f);
  if (!HilosOcupados()) g_cam_script = false;
  if (!prepara && g_sel >= 0 && g_sel < int(g_f.size())) obj = PosVista(g_f[size_t(g_sel)]);
  // EU 0x276F50 FUN_00276f50 (camara al punto medio entre la ficha y la casilla elegida)
  if (!prepara && g_dest > 0 && g_dest < int(g_d.casillas.size())) {   // eligiendo destino (FUN_00276F50)
    const ImVec2 a = PosFicha(g_f[size_t(g_sel)]);
    const Casilla& c = g_d.casillas[size_t(g_dest)];
    obj = ImVec2((a.x + c.x) * 0.5f, (a.y + c.y) * 0.5f);
  }
  if (!prepara && !g_fase_rival) {
    for (const Hilo& h : g_hilos) {
      if (size_t(h.foco_aliado) >= g_f.size()) continue;
      const Ficha& f = g_f[size_t(h.foco_aliado)];
      if (Activa(f)) obj = PosVista(f);
      break;
    }
  }
  if (!prepara && g_cam_rival >= 0 && g_cam_rival < int(g_f.size())) obj = PosVista(g_f[size_t(g_cam_rival)]);
  if (!prepara && g_pend_j >= 0 && g_pend_r >= 0 && g_pend_mov >= 0 && g_pend_mov < int(g_f.size()))
    obj = PosFicha(g_f[size_t(g_pend_mov)]);   // el contacto sigue a la ficha que se movio (uGpffff88d4)
  if (!prepara && g_cam_script) {
    if (g_cam_pieza >= 0 && g_cam_pieza < int(g_f.size())) obj = PosVista(g_f[size_t(g_cam_pieza)]);
    else if (g_cam_casilla > 0 && g_cam_casilla < int(g_d.casillas.size()))
      obj = ImVec2(g_d.casillas[size_t(g_cam_casilla)].x, g_d.casillas[size_t(g_cam_casilla)].y);
    obj = ImVec2(obj.x + g_cam_desv.x, obj.y + g_cam_desv.y);
  }
  if (g_ahora < g_test_cam_hasta && g_test_cam_casilla > 0 && g_test_cam_casilla < int(g_d.casillas.size()))
    obj = ImVec2(g_d.casillas[size_t(g_test_cam_casilla)].x, g_d.casillas[size_t(g_test_cam_casilla)].y);
  // Camara libre del port: el original entra en la vista con 0x237790 (R2 "Display Status", FUN_00237790) y sale con
  // 0x237730 (FUN_00237730); dentro, el control es 0x23B080 (FUN_0023B080, 5 px/cuadro). El port reproduce las tres:
  // el estado `g_vista` es la tarea de entrada/salida y el movimiento con flechas es 0x23B080.
  // EU 0x23B080 FUN_0023B080
  if (g_vista) {   // 0x23B080 FUN_0023B080: +-5 px por cuadro de 60 Hz con las flechas
    const float v = 5.0f * 60.0f * std::clamp(ImGui::GetIO().DeltaTime, 0.0f, 0.1f);
    float px = 0, py = 0;
    if (g_mantenidos_ok) {
      px = float(!!(g_mantenidos & kRight)) - float(!!(g_mantenidos & kLeft));
      py = float(!!(g_mantenidos & kDown)) - float(!!(g_mantenidos & kUp));
    }
    g_cam_x += px * v;
    g_cam_y += py * v;
    obj = ImVec2(g_cam_x, g_cam_y);
  }
  Cam k;
  // I01 (studies 4): el mundo usa el MISMO lienzo que el marcador, la ayuda y los menus (640x448 del
  // original centrado en el area 4:3, ver LienzoDe(a)). Antes usaba la ventana entera: en 16:9 se veian
  // 796 px de mapa en vez de 640 (+24 %) y el mapa salia un 7 % mas grande que su propio HUD.
  k.c = ImVec2(a.p0.x + 600.0f * a.s, a.p0.y + 450.0f * a.s);
  k.e = 1200.0f * a.s / 640.0f;
  // Vista en px del mapa = la pantalla del original (640x448), no la ventana: mismo campo de vision que
  // el original. Los laterales que sobran en 16:9 los rellena el propio mapa con las copias en espejo de
  // abajo (ox = -1..1), y la esquina se acota a [0, mapa - vista] (FUN_0023ACB0 b2.c:191754-191765).
  const float vista_x = 640.0f, vista_y = kTableroAlto;
  const float max_x = std::max(0.0f, g_d.ancho - vista_x), max_y = std::max(0.0f, g_d.alto - vista_y);
  obj.x = std::clamp(obj.x - vista_x * 0.5f, 0.0f, max_x) + vista_x * 0.5f;
  obj.y = std::clamp(obj.y - vista_y * 0.5f, 0.0f, max_y) + vista_y * 0.5f;
  float dt = dbz3::RelojDt(std::clamp(ImGui::GetIO().DeltaTime, 0.0f, 0.1f));
  // sonnetB2 (IV/IX): con una ventana P/T abierta el original deja de mover la camara tras ~10 cuadros. Medido con PINE (camara del
  // original en p2: IV (0;108,573), IX (372,652;47,052)) contra la del port ya convergida: la fraccion recorrida entre la
  // camara al abrir la ventana y la destino es 0,58 en x e y en las dos fases = 1 - (11/12)^10 de FUN_0023AF30.
  if (!prepara && g_esc.abierta && g_esc.comic && !std::getenv("DBZ3_TEST_B2_CAM_LIBRE")) {
    static float gastados = 0, t0_visto = -1;
    if (t0_visto != g_esc.t0) t0_visto = g_esc.t0, gastados = 0;
    dt = std::min(dt, std::max(0.0f, 10.0f / 60.0f - gastados));
    gastados += dt;
  }
  if (g_cam_script && g_cam_lineal) {   // FUN_0023ACB0: 5 px por cuadro y por eje, y se pega al llegar
    const float v = 300.0f * dt;
    g_cam_x = std::fabs(obj.x - g_cam_x) <= v ? obj.x : g_cam_x + (obj.x > g_cam_x ? v : -v);
    g_cam_y = std::fabs(obj.y - g_cam_y) <= v ? obj.y : g_cam_y + (obj.y > g_cam_y ? v : -v);
  } else {   // FUN_0023AF30: 1/12 de lo que falta en cada cuadro de 60 Hz
    const float f = 1.0f - std::pow(11.0f / 12.0f, dt * 60.0f);
    g_cam_x += (obj.x - g_cam_x) * f;
    g_cam_y += (obj.y - g_cam_y) * f;
  }
  // el original acota la camara cada cuadro (no solo el destino): mientras viaja tampoco sale del mapa
  g_cam_x = std::clamp(g_cam_x - vista_x * 0.5f, 0.0f, max_x) + vista_x * 0.5f;
  g_cam_y = std::clamp(g_cam_y - vista_y * 0.5f, 0.0f, max_y) + vista_y * 0.5f;
  k.cx = g_cam_x;
  k.cy = g_cam_y;
  if (PruebaSeleccionIV()) {
    g_toma_iv.capas.clear();
    g_toma_iv.ficha = g_toma_iv.banda = -1;
    g_toma_iv.cx = k.cx - vista_x / 2;
    g_toma_iv.cy = k.cy - vista_y / 2;
  }
  // M255 (Babidi): encuadrar el disco y la figura en el margen izquierdo.
  // Solo cambia la proyeccion de este plano, nunca la camara del guion ni
  // la casilla de juego. Desplazar tambien caminos, radar y suelo.
  const Casilla* delante = nullptr;
  if (dende && !prepara && g_d.fase == 5 && g_esc.abierta && g_esc.numero == 255 &&
      !g_esc.comic && !g_esc.teatro && REXCVAR_GET(dbz3_tablero_hd) && k.e > 0) {
    const float margen = k.c.x / k.e - 320.f;
    for (const auto& c : g_d.casillas) {
      if (c.tipo != 2 || c.condicion ||
          !tableros::EncuadrarDende(margen, c.x, c.y, g_d.ancho, g_d.alto, k.cx, k.cy)) continue;
      delante = &c;
      break;
    }
  }
  g_foco_ok = g_pend_r >= 0 && g_pend_r < int(g_f.size());
  if (g_foco_ok) {
    const Casilla& cf = g_d.casillas[size_t(g_f[size_t(g_pend_r)].casilla)];
    k.P(cf.x, cf.y, g_foco_scr);
  }
  dl->AddRectFilledMultiColor(ImVec2(0, 0), W, IM_COL32(18, 36, 80, 255), IM_COL32(18, 36, 80, 255),
                              IM_COL32(6, 14, 34, 255), IM_COL32(6, 14, 34, 255));
  // T7 tipo 4: capa de fondo a pantalla completa, DEBAJO del mapa (las fases I, III, V, VI y VII la traen).
  // El mapa es opaco salvo en sus huecos; si el original la pinta encima, se ve el efecto en las capturas.
  if (!std::getenv("DBZ3_TEST_B2_NO_CAPAS")) {
    for (const auto& ad : g_d.colocados) {
      if (ad.tipo != 4 || ad.obj < 0 || ad.obj >= int(g_d.sprites.size()) || !Condiciones(ad.conds, 0)) continue;
      const Datos::Sprite& sp = g_d.sprites[size_t(ad.obj)];
      if (sp.tex < 0 || sp.tex >= int(g_tadornos.size()) || !g_tadornos[size_t(sp.tex)]) continue;
      const Tex& x = g_tadornos[size_t(sp.tex)];
      const float u0 = std::clamp(sp.u0, 0.0f, x.w), v0 = std::clamp(sp.v0, 0.0f, x.h);
      const float u1 = std::clamp(sp.u1, u0, x.w), v1 = std::clamp(sp.v1, v0, x.h);
      if (REXCVAR_GET(dbz3_tablero_hd)) {
        // T7 se compuso para llenar el lienzo PAL. Escalar ambos ejes por
        // igual y dejar que la ventana recorte el excedente vertical.
        // Dibujar() ya aplica la correccion vertical de PS2 al final.
        const Lienzo L = LienzoDe(a);
        const float semiancho = std::max(W.x * .5f, 320.f * L.s);
        const float semialto = semiancho * (224.f / 320.f);
        const ImVec2 centro = L.P(320, 224);
        dl->AddImage(x.id(), {centro.x - semiancho, centro.y - semialto},
                     {centro.x + semiancho, centro.y + semialto},
                     {u0 / x.w, v0 / x.h}, {u1 / x.w, v1 / x.h});
      } else {
        dl->AddImage(x.id(), ImVec2(0, 0), W, ImVec2(u0 / x.w, v0 / x.h), ImVec2(u1 / x.w, v1 / x.h));
      }
    }
  }
  // EU 0x238AF0 FUN_00238af0 (adornos T7 con su lista de banderas: n > 0 pide la bandera n puesta, -n apagada; tipo 4 z 100030, 3 z 100010, 2 z 99990)
  // adornos de la fase (345+5k con su recorte del #AMA 344+5k) en sus sitios de la tabla 7; bajo los caminos.
  // Tipos 0/2/3 y 1 (grupo): se dibujan todos; 0/1/2/3 usan la lista A (pose) y la lista B (fotograma/textura).
  const bool t7_pal = REXCVAR_GET(dbz3_b2_adornos_pal);
  std::vector<DibujoT7> adornos;
  // El mapa va a z 100000 (EU 0x239D70): el tipo 3 queda DETRAS y asoma por sus huecos (playa de la fase IV, fase VI).
  auto pinta_adornos = [&](bool tras_mapa) {
  for (auto& ad : g_d.colocados) {
    if (ad.tipo == 4 || (ad.tipo == 3) != tras_mapa) continue;
    if (ad.obj < 0 || ad.obj >= int(g_d.sprites.size())) continue;
    const Datos::Sprite& sp = g_d.sprites[size_t(ad.obj)];
    const bool visible = Condiciones(ad.conds, 0);
    if (t7_pal && ad.tipo == 0 && !sp.recortes.empty()) {
      const float c = RelojT7(ad, g_ahora, visible, sp.dur);
      if (visible) {
        const auto a = PoseT7(sp, c);
        adornos.push_back({&sp, c, ad.x + a[1], ad.y + a[2], a[7]});
      }
      continue;
    }
    if (!visible) continue;
    const float cuadro = sp.dur > 0 ? std::fmod(std::max(0.0f, t) * 60.0f, sp.dur) : -1.0f;
    const Datos::Sprite::Recorte* rec = nullptr;
    for (const auto& r : sp.recortes) {
      if (r.cuadro > cuadro) break;   // recorte ya empezado; el +1 de u1/v1 del #AMA es inclusivo (datos medidos)
      rec = &r;
    }
    const int tex = rec ? rec->tex : sp.tex;
    if (tex < 0 || tex >= int(g_tadornos.size()) || !g_tadornos[size_t(tex)]) continue;
    const Tex& x = g_tadornos[size_t(tex)];
    ImVec2 p;
    float e = 1;
    if (!k.P(ad.x, ad.y, p, &e)) continue;
    const Pose po = PoseDe(sp, cuadro);
    // H02: dejar el recorte dentro de la textura (datos de las 9 fases medidos; el clamp es defensa para otras ISOs).
    const float u0 = std::clamp(rec ? rec->u0 : sp.u0, 0.0f, x.w);
    const float v0 = std::clamp(rec ? rec->v0 : sp.v0, 0.0f, x.h);
    const float u1 = std::clamp(rec ? rec->u1 : sp.u1, u0, x.w);
    const float v1 = std::clamp(rec ? rec->v1 : sp.v1, v0, x.h);
    const bool tipo2iv = g_d.fase == 3 && ad.tipo == 2;
    const auto [x0, y0, x1, y1] = PosicionIV(sp, po, tipo2iv && REXCVAR_GET(dbz3_b2_t7_iv_pal));
    if (tipo2iv && PruebaSeleccionIV()) {
      // Mismo rectangulo de AddImage, con borde inclusivo como b2_quads_original.
      int img = ad.obj;
      for (int j = 0; j < ad.obj; ++j) {
        const auto& q = g_d.sprites[size_t(j)];
        if (q.x0 == sp.x0 && q.y0 == sp.y0 && q.x1 == sp.x1 && q.y1 == sp.y1) { img = j; break; }
      }
      g_toma_iv.capas.push_back({ad.obj, img, cuadro, p.x + x0 * e, p.y + y0 * e,
                                 p.x + (x1 - po.ex) * e, p.y + (y1 - po.ey) * e});
    }
    if (!tras_mapa) {
      dl->AddImage(x.id(), ImVec2(p.x + x0 * e, p.y + y0 * e), ImVec2(p.x + x1 * e, p.y + y1 * e),
                   ImVec2(u0 / x.w, v0 / x.h), ImVec2(u1 / x.w, v1 / x.h));
      continue;
    }
    // El original acota la camara al mapa (FUN_0023ACB0) y nunca ensena mas alla. En lo que sobra de la ventana el terreno
    // va en espejo con sus huecos: lo que asoma por ellos (el mar de la fase IV) va en el mismo espejo. La linea del espejo
    // entra 3 px en el mapa: el agua nativa acaba 2 px antes del borde y el filtro mezcla uno mas, y cada copia se corta en ella. El corte es
    // por vertices: Dibujar() estira despues los vertices en vertical, no los recortes.
    ImVec2 lo, hi;
    if (!k.P(3.0f, 3.0f, lo) || !k.P(g_d.ancho - 3.0f, g_d.alto - 3.0f, hi)) continue;
    struct Tramo { float a, b, ta, tb; };
    auto copia = [](int lado, float a, float b, float ta, float tb, float l, float h) {
      if (lado) {
        const float eje = lado < 0 ? l : h;
        const float na = 2 * eje - b, nb = 2 * eje - a;
        a = na, b = nb;
        std::swap(ta, tb);
      }
      const float d = b > a ? (tb - ta) / (b - a) : 0.0f, a_ = a, ta_ = ta;
      a = std::max(a, lado < 0 ? -1e6f : lado > 0 ? h : l);
      b = std::min(b, lado < 0 ? l : lado > 0 ? 1e6f : h);
      return Tramo{a, b, ta_ + (a - a_) * d, ta_ + (b - a_) * d};
    };
    for (int oy = -1; oy <= 1; ++oy)
      for (int ox = -1; ox <= 1; ++ox) {
        const Tramo h = copia(ox, p.x + x0 * e, p.x + x1 * e, u0 / x.w, u1 / x.w, lo.x, hi.x);
        const Tramo v = copia(oy, p.y + y0 * e, p.y + y1 * e, v0 / x.h, v1 / x.h, lo.y, hi.y);
        if (h.b > h.a && v.b > v.a && h.b > 0 && h.a < W.x && v.b > 0 && v.a < W.y)
          dl->AddImage(x.id(), {h.a, v.a}, {h.b, v.b}, {h.ta, v.ta}, {h.tb, v.tb});
      }
  }
  };
  pinta_adornos(true);
  // terreno: las piezas del mapa en 4x4 trozos (la perspectiva de AddImageQuad es por triangulo). Con la camara
  // inclinada se ve mas ancho arriba que abajo: alrededor del mapa van copias en espejo (izquierda, derecha y detras)
  // para que no asomen esquinas vacias; los bordes casan porque el espejo repite el mismo pixel.
  constexpr int kTrozos = 4;
  // dsB2_MAPA (R16, solo pruebas): traza por cuadro del dibujo del mapa recreado. "trozos"
  // cuenta los quads de terreno que llegan a AddImageQuad; 0 = cuadro sin mapa.
  const bool traza_mapa = std::getenv("DBZ3_TEST_B2_MAPA_TRAZA") != nullptr;
  int piezas_mapa = 0, trozos_dib = 0, trozos_cull = 0;
  if (!g_terreno_hd.empty()) {
    // Cam::P es afin. Una sola superficie para que el filtro cruce entre piezas reales.
    const auto& atlas = g_terreno_hd.front();
    ImVec2 p0, p1;
    k.P(-tableros::kAla, 0, p0);
    k.P(g_d.ancho + tableros::kAla, g_d.alto, p1);
    dl->AddImage(atlas.id(), p0, p1);
    // Mas alla de 21:9, fundir a negro dentro del ala, nunca repetir una columna.
    const float rampa = 48.f * k.e;
    const ImU32 negro = IM_COL32(0, 0, 0, 255);
    if (p0.x > .5f) {
      dl->AddRectFilled({0, 0}, {p0.x, W.y}, negro);
      dl->AddRectFilledMultiColor({p0.x, 0}, {p0.x + rampa, W.y}, negro, 0, 0, negro);
    }
    if (p1.x < W.x - .5f) {
      dl->AddRectFilled({p1.x, 0}, W, negro);
      dl->AddRectFilledMultiColor({p1.x - rampa, 0}, {p1.x, W.y}, 0, negro, negro, 0);
    }
    piezas_mapa = trozos_dib = 1;
  }
  for (int oy = -1; oy <= 1 && g_terreno_hd.empty(); ++oy)
  for (int ox = -1; ox <= 1; ++ox)
  for (size_t j = 0; j < g_tmapa.size(); ++j) {
    if (!g_tmapa[j]) continue;
    ++piezas_mapa;
    const float x0 = 256.0f * float(int(j) % g_d.cols), y0 = 256.0f * float(int(j) / g_d.cols);
    const float pw = std::min(256.0f, g_d.ancho - x0), ph = std::min(256.0f, g_d.alto - y0);
    if (pw <= 0 || ph <= 0) continue;
    auto espejo = [&](float mx, float my, ImVec2& out) {
      mx = ox < 0 ? -mx : ox > 0 ? 2 * g_d.ancho - mx : mx;
      my = oy < 0 ? -my : oy > 0 ? 2 * g_d.alto - my : my;
      return k.P(mx, my, out);
    };
    for (int a = 0; a < kTrozos; ++a) {
      for (int b = 0; b < kTrozos; ++b) {
        const float u0 = pw * float(a) / kTrozos, u1 = pw * float(a + 1) / kTrozos;
        const float v0 = ph * float(b) / kTrozos, v1 = ph * float(b + 1) / kTrozos;
        ImVec2 p[4];
        if (!espejo(x0 + u0, y0 + v0, p[0]) || !espejo(x0 + u1, y0 + v0, p[1]) || !espejo(x0 + u1, y0 + v1, p[2]) ||
            !espejo(x0 + u0, y0 + v1, p[3])) {
          ++trozos_cull;
          continue;
        }
        if (std::max({p[0].y, p[1].y, p[2].y, p[3].y}) < 0 || std::min({p[0].y, p[1].y, p[2].y, p[3].y}) > W.y ||
            std::max({p[0].x, p[1].x, p[2].x, p[3].x}) < 0 || std::min({p[0].x, p[1].x, p[2].x, p[3].x}) > W.x) {
          ++trozos_cull;
          continue;
        }
        dl->AddImageQuad(g_tmapa[j].id(), p[0], p[1], p[2], p[3], ImVec2(u0 / 256, v0 / 256), ImVec2(u1 / 256, v0 / 256),
                         ImVec2(u1 / 256, v1 / 256), ImVec2(u0 / 256, v1 / 256));
        ++trozos_dib;
      }
    }
  }
  if (traza_mapa) {   // dsB2_MAPA: un cuadro sin mapa (trozos 0) se registra siempre
    static int n_cuadro = 0;
    ++n_cuadro;
    if (trozos_dib == 0 || n_cuadro % 30 == 0)
      REXLOG_INFO("dbz3 b2mapa recreo: cuadro {} fase {} ancho {:.0f} alto {:.0f} cols {} tex {}/{} piezas {} trozos {} cull {} cam ({:.1f},{:.1f}) vista {:.0f}x{:.0f} W {:.0f}x{:.0f} area ({:.0f},{:.0f}) s {:.3f} trad {}",
                  n_cuadro, g_d.fase + 1, g_d.ancho, g_d.alto, g_d.cols, piezas_mapa, int(g_tmapa.size()), piezas_mapa,
                  trozos_dib, trozos_cull, g_cam_x, g_cam_y, vista_x, vista_y, W.x, W.y, a.p0.x, a.p0.y, a.s,
                  dbz3::iwtrad::ActivoB2() ? 1 : 0);
  }
  pinta_adornos(false);
  const int sel_c = prepara || g_sel < 0 || g_sel >= int(g_f.size()) ? -1 : g_f[size_t(g_sel)].casilla;
  // caminos. s9, medido en B2 (PCSX2, capturas del slot 3/4): banda de ~8 px del mapa, verde (85,255,138) al ~48 % en el
  // centro con borde suave (FWHM 5 px, pie 11 px); el camino que vas a recorrer, blanco menta (245,255,250), 7 px, ~50 %,
  // sin pulso. Antes: 3 px, (150,255,200), muy fina.
  // eB2e: los caminos SUMAN color (mezcla aditiva), medido en PCSX2 sobre mar, arena y hierba: el no activo suma (0,62,52); el elegido (rojo pulsante
  // 41..88, 69, 112); si en el destino hay un rival, (137,69,116). Tres anchos (11, 8, 5 px) en 20/30/50 % de la suma (FWHM 5, pie 11).
  dl->AddCallback(rex::ui::kImDrawBlendAdditive, nullptr);
  for (size_t i = 1; i < g_d.casillas.size(); ++i) {
    for (int v : g_d.casillas[i].vec) {
      if (v <= int(i)) continue;
      ImVec2 a, b;
      float ea = 1, eb = 1;
      if (!k.P(g_d.casillas[i].x, g_d.casillas[i].y, a, &ea) || !k.P(g_d.casillas[size_t(v)].x, g_d.casillas[size_t(v)].y, b, &eb))
        continue;
      const bool activo = (int(i) == sel_c && v == g_dest) || (v == sel_c && int(i) == g_dest);
      const float e = (ea + eb) * 0.5f;
      float sr = 0, sg = 62, sb = 52;
      if (activo) {
        const int dest_c = int(i) == sel_c ? v : int(i);
        const bool enemigo = FichaEn(dest_c, true) >= 0;
        sr = enemigo ? 137.0f : 65.0f + 24.0f * std::sin(t * 6.2832f);
        sg = 69;
        sb = enemigo ? 116.0f : 112.0f;
      }
      const float pesos[3] = {0.2f, 0.3f, 0.5f}, anchos[3] = {11.0f, 8.0f, 5.0f};
      for (int q = 0; q < 3; ++q)
        dl->AddLine(a, b, IM_COL32(int(sr * pesos[q]), int(sg * pesos[q]), int(sb * pesos[q]), 255), anchos[q] * e);
    }
  }
  dl->AddCallback(rex::ui::kImDrawBlendAlpha, nullptr);
  // eB2e: halo bajo la casilla destino (fase III, PCSX2): elipse tostada translucida de ~35 x 16 px del mapa centrada en la casilla
  if (!prepara && g_dest > 0 && g_dest < int(g_d.casillas.size()) && g_estado == kJuego && !g_fase_rival && !HilosOcupados() && !EscenaAbierta()) {
    const Casilla& c = g_d.casillas[size_t(g_dest)];
    ImVec2 p;
    float e = 1;
    if (k.P(c.x, c.y, p, &e)) {
      dl->AddEllipseFilled(p, ImVec2(36 * e, 17 * e), IM_COL32(235, 170, 115, 70), 0, 32);
      dl->AddEllipseFilled(p, ImVec2(28 * e, 12 * e), IM_COL32(235, 170, 115, 40), 0, 32);
    }
    // vecinas libres a las que tambien se puede ir (las mismas que recorre la cruceta, ver `cand` de paso 2): anillo cian (PCSX2 fase III p3: disco
    // de abajo a la izquierda; fase III p1: disco de arriba)
    if (sel_c > 0 && g_sel < int(g_f.size()))
      for (int vv : g_d.casillas[size_t(sel_c)].vec) {
        if (vv <= 0 || vv == g_dest || CasillaLlena(g_f[size_t(g_sel)], vv)) continue;
        const Casilla& n = g_d.casillas[size_t(vv)];
        ImVec2 q;
        float en = 1;
        if (!k.P(n.x, n.y, q, &en)) continue;
        dl->AddEllipseFilled(q, ImVec2(30 * en, 13 * en), IM_COL32(150, 235, 240, 55), 0, 32);
        dl->AddEllipse(q, ImVec2(30 * en, 13 * en), IM_COL32(120, 230, 240, 170), 0, 32, 2.0f * en);
      }
  }
  // casillas (398): disco azul pequeno (#0), Dende (#11), Mr. Popo en su alfombra (#16, #18), combate (#14 con el icono de
  // su condicion).
  for (size_t i = 1; i < g_d.casillas.size(); ++i) {
    const Casilla& c = g_d.casillas[i];
    ImVec2 p;
    float e = 1;
    if (!k.P(c.x, c.y, p, &e)) continue;
    const ImU32 col = IM_COL32_WHITE;
    if (c.tipo == 2) {
      Lienzo L{p, e};
      if (&c == delante) *dende = L;
      else DibDende(dl, L, t, c.condicion);
      continue;
    }
    if (REXCVAR_GET(dbz3_b2_presentacion_pal) || REXCVAR_GET(dbz3_b2_capas_tablero_pal)) {
      Lienzo L;
      L.o = p;
      L.s = e;
      if (DibCasillaBasePal(dl, L, c.tipo, c.condicion, t * 60.0f, col)) continue;
    }
    if (c.tipo == 3) {   // Mr. Popo sobre su alfombra (4 cuadros de 104x56)
      const int n = int(t * 6) % 4;
      DibIcono(dl, 18, ImVec2(p.x - 52 * e, p.y - 28 * e), ImVec2(p.x + 52 * e, p.y + 28 * e), ImVec4(0, 56.0f * float(n), 104, 56.0f * float(n + 1)), col);
      DibIcono(dl, 16, ImVec2(p.x - 30 * e, p.y - 84 * e), ImVec2(p.x + 30 * e, p.y - 6 * e), ImVec4(0, 0, 0, 0), col);
    // eB2e: FUN_00239690 (b2.c:191066) dibuja el hexagono (anim 17) SOLO con condicion 1-5; con condicion 0 usa la tabla 0x377D10 por tipo
    // (disco). La casilla del radar de la fase III es lucha con condicion 0 y el original no le pone hexagono (PCSX2 fase III p1-final).
    } else if (c.condicion || (c.lucha && g_d.life_ama.size() <= 22)) {   // casilla de combate: boton morado, kanji y en el hexagono su condicion
      Lienzo L; L.o = p; L.s = e;
      if (DibCasilla01(dl, L, c.condicion, t * 60.0f, col)) continue;
      DibIcono(dl, 14, ImVec2(p.x - 24 * e, p.y - 10 * e), ImVec2(p.x + 48 * e, p.y + 70 * e), ImVec4(0, 0, 0, 0), col);
      // 1 media vida (corazon a medias), 2 ki a 0 (el 0 con llama), 3 vida que baja (corazon gris), 4 ki que baja
      // (llama), 5 sin bloqueo (la X roja): corazones 398 #15 (32x32, 8 niveles) y 398 #19 (filas de 32x32)
      const ImVec4 src[6] = {ImVec4(0, 0, 0, 0), ImVec4(96, 0, 128, 32), ImVec4(0, 64, 32, 96), ImVec4(96, 32, 128, 64),
                             ImVec4(128, 64, 160, 96), ImVec4(160, 32, 192, 64)};
      if (c.condicion >= 1 && c.condicion <= 5)
        DibIcono(dl, c.condicion == 1 || c.condicion == 3 ? 15 : 19, ImVec2(p.x + 10 * e, p.y + 20 * e),
                 ImVec2(p.x + 38 * e, p.y + 48 * e), src[c.condicion], col);
    } else {
      DibIcono(dl, 0, ImVec2(p.x - 12 * e, p.y - 12 * e), ImVec2(p.x + 12 * e, p.y + 12 * e), ImVec4(0, 0, 0, 0), col);
    }
  }
  // objetos a la vista y piezas, de atras adelante
  struct Cosa {
    float y;
    int ficha, objeto;
    int adorno = -1;
  };
  std::vector<Cosa> cosas;
  if (!g_log_cuadro)
    for (size_t i = 0; i < adornos.size(); ++i)
      cosas.push_back({adornos[i].y - adornos[i].z * 0.01f, -1, -1, int(i)});
  if (!prepara) {
    for (size_t i = 0; i < g_obj.size(); ++i) {
      if (EnSuelo(g_obj[i])) cosas.push_back({g_d.casillas[size_t(g_obj[i].casilla)].y - 1, -1, int(i)});
    }
    for (size_t i = 0; i < g_f.size(); ++i) {
      // Las P dibujan sus propios actores grandes; el original no duplica las fichas ni sus barras sobre el mapa.
      if (g_esc.abierta && g_esc.bustos && !std::getenv("DBZ3_TEST_B2_PANEL_ZOOM_VIEJO")) continue;
      const auto& f = g_f[i];
      const bool cae = f.fuera && f.anim_estado == 0x08 && f.anim_b2 >= 0;   // 0x275860
      if (Activa(f) || cae) cosas.push_back({PosVista(f).y, int(i), -1});
      else if (f.oculta && !f.fuera && f.salida_t >= 0 && g_ahora - f.salida_t < .25f && REXCVAR_GET(dbz3_b2_fichas_continuas))
        DibPieza(dl, k, f, PosVista(f), t);
    }
  } else {
    for (size_t i = 0; i < g_d.piezas.size(); ++i) {
      const Ficha& f = g_d.piezas[i];
      if (f.bando != 0) cosas.push_back({g_d.casillas[size_t(f.casilla)].y, -2 - int(i), -1});
    }
  }
  std::sort(cosas.begin(), cosas.end(), [](const Cosa& a, const Cosa& b) { return a.y < b.y; });
  auto casilla_de = [&](const Cosa& q) {
    if (q.adorno >= 0) return -1;
    return q.objeto >= 0 ? -1 : q.ficha <= -2 ? g_d.piezas[size_t(-2 - q.ficha)].casilla : g_f[size_t(q.ficha)].casilla;
  };
  std::vector<int> cuantas(g_d.casillas.size(), 0);
  for (const Cosa& q : cosas) {
    if (casilla_de(q) >= 0) ++cuantas[size_t(casilla_de(q))];
  }
  std::vector<int> vistas(g_d.casillas.size(), 0);
  for (const Cosa& q : cosas) {
    if (q.adorno >= 0) { DibujarT7(dl, k, adornos[size_t(q.adorno)]); continue; }
    if (q.objeto >= 0) {   // de pie junto a la casilla, a su tamano del original (398)
      const Objeto& o = g_obj[size_t(q.objeto)];
      const Casilla& c = g_d.casillas[size_t(o.casilla)];
      ImVec2 p;
      float e = 1;
      if (!k.P(c.x, c.y, p, &e)) continue;
      if (o.tipo == 0) {
        const int b = BolaEn(o.casilla);
        if (b < 0) continue;
        const int n = g_bolas_fase[size_t(b)][1];
        if (REXCVAR_GET(dbz3_b2_presentacion_pal) || REXCVAR_GET(dbz3_b2_capas_tablero_pal)) {
          Lienzo L;
          L.o = p;
          L.s = e;
          if (DibBolaSueloPal(dl, L, n, g_ahora * 60.0f)) continue;
        }
        DibIcono(dl, 2, ImVec2(p.x - 18 * e, p.y - 40 * e), ImVec2(p.x + 18 * e, p.y - 4 * e), ImVec4(40.0f * float(n), 0, 40.0f * float(n + 1), 40));
        continue;
      }
      // #AMA 397, registro 0x43 + tipo (FUN_0027B740) -> textura de 398: 1 daga 20, 3 armadura 21, 5 cebolla 24, 6 "-1 barra" (no Mr. Popo)
      // 23, 7 capsula 22, 8 zenie 25, 9 radar 26 (su primer cuadro; la daga y la armadura, la mitad izquierda)
      // PM-22: FUN_0027b740 dibuja DOS animaciones del #AMA 397, la 0x39 y la 0x38, con la imagen 0x43+tipo (medido en los
      // volcados del original q_m*.json: anim 56/57 con img68/img75); su lista A mueve y escala el icono por cuadro (la flotacion).
      {
        const int img = 0x43 + o.tipo;
        const auto& la = g_d.life_ama;
        if (img < int(la.size()) && la.size() > 57 && (la[56].dur > 0 || la[57].dur > 0)) {
          Lienzo Lo;
          Lo.o = p;
          Lo.s = e;
          if (std::getenv("DBZ3_TEST_B2_ORDENES")) {
            static std::set<int> v;
            if (v.insert(o.tipo).second)
              for (int an : {56, 57}) {
                std::string kk;
                for (const auto& c : la[size_t(an)].claves) kk += fmt::format(" [{:.0f}:{:.1f},{:.1f},a{:.2f},e{:.2f},{:.2f}]", c[0], c[1], c[2], c[3], c[4], c[5]);
                REXLOG_INFO("dbz3 tablero b2: objeto tipo {} anim {} dur {} claves{}", o.tipo, an, la[size_t(an)].dur, kk);
              }
          }
          bool dib = false;
          const bool pal = REXCVAR_GET(dbz3_b2_pm22_mecanica_pal);
          for (int an : {57, 56}) {
            const auto& sp = la[size_t(an)];
            const float fase = sp.dur > 0 ? std::fmod(std::max(0.0f, g_ahora) * 60.0f, sp.dur) : 0.0f;
            // FUN_0023b900 guarda el cuadro entero; FUN_0023a620 aplica B una vez.
            const float cu = pal ? std::floor(fase) : fase;
            dib |= DibNativa01(dl, la, g_ticonos, an, Lo, cu, TintB(IM_COL32_WHITE, sp, cu), 0, img, !pal);
          }
          if (dib) continue;
        }
      }
      const int ic = o.tipo == 9 ? 26 : o.tipo == 1 ? 20 : o.tipo == 3 ? 21 : o.tipo == 8 ? 25 : o.tipo == 7 ? 22 : o.tipo == 6 ? 23 : o.tipo == 5 ? 24 : 17;
      const Tex* x = Icono(ic);
      if (!x) continue;
      const float w = (ic == 20 || ic == 21) ? x->w * 0.5f : x->w, h = x->h;   // daga y armadura: la primera de dos
      // el rect del #AMA va centrado en el punto de la casilla (p. ej. la daga -20..19 x -28..27)
      DibIcono(dl, ic, ImVec2(p.x - w * 0.5f * e, p.y - h * 0.5f * e), ImVec2(p.x + w * 0.5f * e, p.y + h * 0.5f * e), ImVec4(0, 0, w, h));
      continue;
    }
    const bool en_prep = q.ficha <= -2;
    const Ficha& f = en_prep ? g_d.piezas[size_t(-2 - q.ficha)] : g_f[size_t(q.ficha)];
    ImVec2 pos = en_prep ? ImVec2(g_d.casillas[size_t(f.casilla)].x, g_d.casillas[size_t(f.casilla)].y) : PosVista(f);
    const int n_aqui = cuantas[size_t(f.casilla)], k_aqui = vistas[size_t(f.casilla)]++;
    // En partida PosFicha ya aplica 273950. El desplazamiento de la
    // preparacion duplicaba el hueco y movia al aliado que estaba quieto.
    if (en_prep || (!PasoPal50(f) && !REXCVAR_GET(dbz3_b2_fichas_continuas)))
      pos.x += (float(k_aqui) - float(n_aqui - 1) * 0.5f) * 40.0f;
    if (g_log_cuadro && !en_prep) {
      logica::Vista(q.ficha, pos);
      continue;   // todas las piezas, con las capas del Saibaman, se pintan en la cola comun.
    }
    const float arriba = DibPieza(dl, k, f, pos, t);
    ImVec2 p;
    float e = 1;
    // cifra azul junto a cada pieza (como en las capturas del original): las del jugador, los movimientos que le quedan;
    // las rivales, sus acciones de la fase enemiga (+2). La elegida da saltitos.
    if (!g_log_cuadro && !en_prep && f.marca_guion != 0 && f.c != kSaibaman && arriba >= 0 && k.P(pos.x, pos.y, p, &e)) {
      const float bote = q.ficha == g_sel ? 3 * e * std::sin(t * 4.0f) : 0.0f;
      CifrasAzules(dl, f.jugador ? f.movs : f.acciones, ImVec2(p.x + 34 * e, arriba + 6 * e + bote), 26 * e);
    }
  }
  if (g_log_cuadro) logica::Cuadro(dl, k, t, adornos);   // fichas, T7, barras y cifras en orden z.
  if (!prepara && dbz3::iwtrad::ActivoB2()) {   // empezar con la partida ya cargada, nunca desde la pantalla de preparacion
    static bool puesta = false;
    if (!puesta) {
      puesta = true;
      // Las fichas pequenas usan los recursos del tablero de B2; la vineta y nave siguen con B3.
      dbz3::iwtrad::PonerFigurasB2(+[](const std::vector<dbz3::iwtrad::FiguraTableroB2>& figuras) {
        const ImGuiIO& io = ImGui::GetIO();
        float caja = io.DisplaySize.x, ox = 0;
        dbz3::iwtrad::CajaX(io.DisplaySize.x, io.DisplaySize.y, caja, ox);
        // FUN_0023ab60 usa centro (320,224) y ventana (640,448). Solo el GS trabaja en 512x512:
        // tratar las ordenes de actor como pixeles GS separaba los pies de las casillas al mover la camara.
        const float sx = caja / 640.0f, sy = io.DisplaySize.y / 448.0f;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        for (const auto& f : figuras) {
          if (!std::isfinite(f.x) || !std::isfinite(f.y) || !std::isfinite(f.cuadro) ||
              !std::isfinite(f.distancia) || f.distancia <= 0 || !std::isfinite(f.atenuacion)) continue;
          // FUN_0023a2e0 limita las cartas; FUN_0023a050 no aplica ese corte a Goku.
          if (f.tipo == 3 && (f.x < -50 || f.x > 690 || f.y < -80 || f.y > 528)) continue;
          const int v0 = dl->VtxBuffer.Size;
          DibFiguraTableroNativa(dl, f, ImVec2(ox + f.x * sx, f.y * sy), sx);
          if (f.tipo == 4 && std::getenv("DBZ3_TEST_B2TRAD_MEDIR") && ImGui::GetFrameCount() % 60 == 0) {
            ImVec2 minimo(1e9f, 1e9f), maximo(-1e9f, -1e9f);
            for (int i = v0; i < dl->VtxBuffer.Size; ++i) {
              const auto& v = dl->VtxBuffer[i];
              minimo.x = std::min(minimo.x, v.pos.x); minimo.y = std::min(minimo.y, v.pos.y);
              maximo.x = std::max(maximo.x, v.pos.x); maximo.y = std::max(maximo.y, v.pos.y);
            }
            REXLOG_INFO("dbz3 b2trad medir: jugador nativo clip {} cuadro {:.1f} orden ({:.1f},{:.1f}) vertices {} caja ({:.1f},{:.1f})-({:.1f},{:.1f})",
                        f.anim & 0xFFFF, f.cuadro, f.x, f.y, dl->VtxBuffer.Size - v0, minimo.x, minimo.y, maximo.x, maximo.y);
          }
        }
      });
    }
    // Una copia inmutable para el hilo de arranque. Los offsets son los que serializan
    // 2768F0/27D010 y restaura 238870(3), no una imagen de los objetos C++.
    static dbz3::iwtrad::PartidaB2 partida;
    if (partida.entrada != g_trad_entrada) {
      partida = {};
      partida.entrada = g_trad_entrada; partida.reanudada = g_trad_reanudada;
      partida.fase = uint8_t(g_d.fase); partida.turno = uint16_t(g_turno);
      partida.bolas = uint8_t(g_bolas & 0x7F);
      partida.radar = uint8_t((g_radar ? 1 : 0) | (!g_hud_oculto ? 8 : 0));
      partida.musica = uint8_t(g_musica);
      std::copy_n(g_banderas.begin(), 30, partida.banderas);
      std::fill(std::begin(partida.casillas), std::end(partida.casillas), uint8_t(0xFF));
      auto w16 = [](uint8_t* p, int v) { p[0] = uint8_t(v); p[1] = uint8_t(uint16_t(v) >> 8); };
      for (const Ficha& f : g_f) {
        if (f.n <= 0 || f.n >= 32) continue;
        uint8_t* p = partida.piezas + size_t(f.n) * 0x24;
        p[1] = uint8_t(f.barras); p[2] = uint8_t(f.rival ? f.acciones : f.movs);
        p[3] = uint8_t(f.rival ? f.acc_turno : f.movs_turno);
        w16(p + 4, f.c); w16(p + 6, (f.rival ? 0x20 : 0x10) | (f.fuera ? 0 : f.oculta ? 1 : 2));
        w16(p + 8, f.casilla); w16(p + 10, f.casilla); p[12] = uint8_t(f.slot); p[13] = p[12];
        w16(p + 0x10, f.ataque); w16(p + 0x12, f.defensa);
        w16(p + 0x14, f.vida_b2 >= 0 ? f.vida_b2 : f.vida > 0 ? f.vida : f.vida_max);
        w16(p + 0x16, f.ki_b2 >= 0 ? f.ki_b2 : 0);
        p[0x18] = uint8_t(std::max(0, f.com_b2)); p[0x19] = uint8_t(std::max(0, f.forma_b2));
        w16(p + 0x1A, std::max(0, f.traje_b2)); p[0x1C] = uint8_t(f.mov); p[0x1D] = uint8_t(f.mov_p);
        p[0x1E] = uint8_t(f.modo); p[0x1F] = uint8_t(f.vida_max / 1000);
        p[0x20] = uint8_t(f.idx);
      }
      for (size_t i = 0; i < g_obj.size() && i < 64; ++i) {
        const Objeto& o = g_obj[i];
        partida.objetos[i] = o.hecho ? 0xFF : EnSuelo(o) ? 1 : 0;
        if (partida.objetos[i] == 1 && o.casilla > 0 && o.casilla < 64) w16(partida.casillas + o.casilla * 2, int(i));
      }
      for (size_t b = 0; b < g_bolas_fase.size() && b < 3; ++b)
        for (size_t i = 0; i < g_d.objetos.size() && i < 64; ++i)
          if (g_d.objetos[i].tipo == 0 && g_d.objetos[i].casilla == g_bolas_fase[b][0]) {
            partida.bolas_fase[b * 2] = uint8_t(i);
            partida.bolas_fase[b * 2 + 1] = uint8_t(g_bolas_fase[b][1] + 1);
            break;
          }
      ArchivoOriginalB2(partida, false);
      // R18: punto dirigido de prueba ANTES del ultimo combate, nunca un WIN
      // inyectado. El combate HD y T4/T5 del ELF siguen decidiendo el resultado.
      if (std::getenv("DBZ3_TEST_B2_FINAL") && std::getenv("DBZ3_TEST_MISIONES") &&
          (g_d.fase == 3 || g_d.fase == 8)) {
        const int jefe = g_d.fase == 3 ? 20 : 31;
        const auto it = std::find_if(g_d.piezas.begin(), g_d.piezas.end(),
                                    [=](const Ficha& f) { return f.c == jefe; });
        if (it != g_d.piezas.end() && it->casilla > 0 && it->casilla < int(g_d.casillas.size())) {
          int vecina = 0;
          for (int v : g_d.casillas[size_t(it->casilla)].vec) if (v > 0) { vecina = v; break; }
          if (vecina) {
            for (int n = 1; n < 32; ++n) w16(partida.piezas + n * 0x24 + 6, 0);
            auto poner = [&](int n, int casilla, int bando) {
              uint8_t* q = partida.piezas + n * 0x24;
              q[0] = 0; q[1] = 1; q[2] = q[3] = 1;
              w16(q + 6, bando | 2); w16(q + 8, casilla); w16(q + 10, casilla);
              q[12] = q[13] = 0; q[0x1C] = 0;
            };
            poner(1, vecina, 0x10); poner(it->n, it->casilla, 0x20);
            partida.reanudada = true; partida.turno = 1; partida.guardado_valido = false;
            REXLOG_INFO("dbz3 b2trad: prueba ultimo combate fase {}: Goku {} jefe {} casilla {} (una barra)",
                        g_d.fase + 1, vecina, it->n, it->casilla);
          }
        }
      }
    }
    const uint16_t m = g_mantenidos_ok ? g_mantenidos : uint16_t(0);   // mando del port -> botones del PS2
    dbz3::iwtrad::CuadroB2(uint16_t((m & kUp ? 0x0010 : 0) | (m & kDown ? 0x0040 : 0) | (m & kLeft ? 0x0080 : 0) | (m & kRight ? 0x0020 : 0) |
                                    (m & kStart ? 0x0008 : 0) | (m & kBack ? 0x0001 : 0) | (m & kA ? 0x4000 : 0) | (m & kB ? 0x2000 : 0) |
                                    (m & kX ? 0x8000 : 0) | (m & kY ? 0x1000 : 0) | (m & kLB ? 0x0400 : 0) | (m & kRB ? 0x0800 : 0)),
                            g_d.fase, g_esc.abierta && g_esc.comic, &partida);
  }
  // efectos de los guiones, en su punto del mapa (1 px del #AMA = 1 px del mapa)
  for (size_t i = 0; i < g_efectos.size();) {
    const Efecto& ef = g_efectos[i];
    if (t > ef.t0 + ef.dur) {
      g_efectos.erase(g_efectos.begin() + std::ptrdiff_t(i));
      continue;
    }
    ImVec2 p;
    float e = 1;
    // 0x23B900 / 0x23B640: el tiempo se reduce a la duracion del #AMA (modulo), asi que pasada la duracion (a3 cuadros
    // extra, o el bucle) la animacion vuelve a empezar
    // EU 0x23B900 FUN_0023b900
    // EU 0x23B640 FUN_0023b640
    if (ef.ama397) {   // FUN_002729f0: sin modulo, en su punto del mapa como el resto de sprites del 397
      // R23 B2-3: FUN_0023b900 -> FUN_001a8de0: FUN_001a8200 interpola SIEMPRE el color de la lista B (Dende 6-9: la columna
      // se apaga de 100 a 150, los destellos 0 -> 1 -> 0) y FUN_001a8100 copia su +8 al ALPHA del GS: 0x48 = suma (los
      // destellos y la columna de Dende/Popo), 0x44 = normal. Antes se pintaban opacos y con mezcla normal todo el rato.
      const float c = (t - ef.t0) * 60.0f;
      if (t >= ef.t0 && k.P(ef.x, ef.y, p, &e)) {
        const auto& sp = g_d.life_ama[size_t(ef.k)];
        const Datos::Sprite::Recorte* rec = nullptr;
        for (const auto& r : sp.recortes) {
          if (r.cuadro > c && rec) break;
          rec = &r;
        }
        const bool suma = rec && rec->gs == 0x48;
        if (suma) dl->AddCallback(rex::ui::kImDrawBlendAdditive, nullptr);
        Mapa397(dl, ef.k, ef.k, c, p, e, 0, TintB(IM_COL32_WHITE, sp, c));
        if (suma) dl->AddCallback(rex::ui::kImDrawBlendAlpha, nullptr);
      }
      ++i;
      continue;
    }
    const float durc = std::max(1.0f, g_d.textos[size_t(ef.k)].dur);
    const bool suelo = !ef.pantalla && EsSiembraB2(ef.k);
    // Las siembras que terminan en la ultima clave no pueden volver a
    // mostrar la primera aunque el ultimo campo PAL pase de la duracion.
    const float avance = std::max(0.f, t - ef.t0);
    const float cuadro = suelo && !ef.bucle
        ? std::min(durc - 1.f, g_b2_pal ? std::floor(avance * 50.f) * 1.2f : avance * 60.f)
        : std::fmod(avance * 60.f, durc);
    const Lienzo Lp = LienzoDe(a);
    if (t >= ef.t0 && (ef.pantalla ? (p = Lp.P(ef.x, ef.y), e = Lp.s, true) : k.P(ef.x, ef.y, p, &e))) {
      Lienzo L;
      L.o = p;
      L.s = e;
      const Datos::Sprite& sp = g_d.textos[size_t(ef.k)];
      if (!(suelo && REXCVAR_GET(dbz3_b2_saibaman_ama) && DibCapaSaibaman(dl, sp, L, cuadro, IM_COL32_WHITE)))
        DibSp(dl, g_d.textos, g_tloc, ef.k, L, cuadro, IM_COL32_WHITE, -sp.px, -sp.py);
    }
    ++i;
  }
  // studies 8 (E), ordenes 83/84: "攻/防 +N%" sobre la pieza (ver Subida). El #AMA 397 se dibuja con las texturas de 398
  // (uRam00698DCC / uRam00698DB4), con su ancla en el punto de la pieza en el mapa (FUN_0027A790), como el original.
  for (size_t i = 0; i < g_son_dif.size();) {   // sonidos programados de los objetos recogidos
    if (t >= g_son_dif[i].t) {
      SonidoCanal(3, g_son_dif[i].id, g_son_dif[i].cuerpo);
      g_son_dif.erase(g_son_dif.begin() + std::ptrdiff_t(i));
    } else {
      ++i;
    }
  }
  if (g_vz.abierta) {   // EU 0x253F80 FUN_00253f80: contador de la ventana de zenie
    VentanaZenie& v = g_vz;
    if (v.estado == 5) {
      const int debidos = int((t - v.t_cuenta) * 60.0f) - v.cuadro;   // cuadros de 60 Hz pasados desde el ultimo avance
      for (int q = 0; q < debidos && v.estado == 5; ++q) {
        ++v.cuadro;
        const int paso = std::min(v.paso, v.resto);
        v.total = std::min(v.total + paso, kTopeZenieB2);
        v.resto -= paso;
        if (++v.tics > 5) {   // FUN_00147420 + FUN_00147260(0, 0, 0xE): cada 6 cuadros
          v.tics = 0;
          SonidoCanal(0, 0xE);   // B2-08: FUN_00253f80 b2.c FUN_00147260(0,0,0xe,0): canal 0, no 3
        }
        if (v.resto <= 0) {   // se acaba el importe: se suma lo que sobra, tope 99.999.900, sonido 0xF y se mantiene
          v.total = std::min(v.total + v.resto, kTopeZenieB2);
          v.resto = 0;
          v.estado = 3;
          v.t_fin = t;
          SonidoCanal(0, 0xF);   // B2-08: FUN_00253f80 canal 0
        }
      }
    } else if (v.estado == 3 && t - v.t_fin > 0.5f) {   // 0x27A980 caso 3: 30 unidades de dt (0,5 s) y se cierra
      v.estado = 4;   // FUN_00254560: sprite 2 (salida) hasta su duracion
      v.t_fin = t;
    } else if (v.estado == 4 && (g_d.zenie_ama.size() < 3 || (t - v.t_fin) * 60.0f >= g_d.zenie_ama[2].dur)) {
      v.abierta = false;
    }
    const auto& za = g_d.zenie_ama;
    if (v.abierta && za.size() >= 18 && g_tzenie.size() >= 2 && g_tzenie[0] && g_tzenie[1]) {
      const Lienzo Lp = LienzoDe(a);
      const float ce = (t - v.t_ini) * 60.0f;
      const int k = v.estado == 4 ? 2 : ce < za[0].dur ? 0 : 1;
      const float c = k == 2 ? (t - v.t_fin) * 60.0f : k == 0 ? ce : -1.0f;
      DibSp(dl, za, g_tzenie, k, Lp, c);
      const Pose m = PoseDe(za[size_t(k)], c);
      int val = std::min(v.total, kTopeZenieB2);
      for (int i = 0; i < 8; ++i) {
        if (i > 0 && i % 3 == 0) DibSpUno(dl, za[size_t(16 + (i > 3))], g_tzenie, Lp, -1, IM_COL32_WHITE, m.px, m.py, 0);
        Datos::Sprite s = za[size_t(6 + i)];
        const Datos::Sprite& d = za[size_t(6 + val % 10)];
        s.tex = d.tex;
        s.u0 = d.u0;
        s.u1 = d.u1;
        s.v0 = d.v0;
        s.v1 = d.v1;
        DibSpUno(dl, s, g_tzenie, Lp, -1, IM_COL32_WHITE, m.px, m.py, 0);
        val /= 10;
        if (val <= 0) break;
      }
    } else if (v.abierta) {   // sin los recursos del original: el panel propio de antes
      const Lienzo Lp = LienzoDe(a);
      const ImVec2 p0 = Lp.P(448, 40), p1 = Lp.P(624, 88);
      dl->AddRectFilled(p0, p1, IM_COL32(20, 24, 60, 220), 6 * Lp.s);
      dl->AddRect(p0, p1, IM_COL32(255, 220, 120, 255), 6 * Lp.s, 0, 2 * Lp.s);
      char tx[32];
      std::snprintf(tx, sizeof(tx), "%d", v.total);
      dl->AddText(ImGui::GetFont(), 22 * Lp.s, Lp.P(460, 52), IM_COL32(255, 255, 255, 255), tx);
      dl->AddText(ImGui::GetFont(), 12 * Lp.s, Lp.P(580, 66), IM_COL32(255, 220, 120, 255), "ZENIE");
    }
  }
  const bool fx_nativo = REXCVAR_GET(dbz3_b2_fx_nativo);
  for (size_t i = 0; i < g_subidas.size();) {
    Subida& s = g_subidas[i];
    const auto& la = g_d.life_ama;
    const float c = (t - s.t0) * 60.0f;
    float fin = s.signo ? 0.0f : 120.0f;
    for (int j = 0; j < s.Nan(); ++j) {
      const int an = s.AnBase() + j;
      if (an < int(la.size())) fin = std::max(fin, la[size_t(an)].dur - 1);
    }
    const float dur_cifra = !s.sin_cifra && la.size() > 0x4D ? la[0x4D].dur : 0.0f;   // FUN_0027BD00: +0x34 = FUN_00245C00(397, 0x4D)
    // DS45: 0x27A980 lanza el sonido del tipo a los 110 cuadros (>110) en la misma tarea; la tarea no puede borrarse antes o
    // el sonido no sale (daga sin 0xD/armadura sin 0x12 si la animacion dura menos).
    const float fin_snd = s.snd110 ? 111.0f : 0.0f;   // el sonido sale cuando el tiempo PASA de 110 (cuadro 111)
    if (c > std::max(std::max(fin, dur_cifra), fin_snd) || (la.size() <= 123 && !s.snd60 && !s.snd110)) {
      g_subidas.erase(g_subidas.begin() + std::ptrdiff_t(i));
      continue;
    }
    ++i;
    if (s.snd60 && !s.son60 && c >= 60) {   // FUN_0027A980: a los 60 cuadros 0xA (jugador) o 0xD (rival).
      SonidoCanal3(s.snd60);
      s.son60 = true;
    }
    if (!s.sonado && c >= 110) {   // b2.c:237756-237759 / 237832-237835
      SonidoCanal3(s.snd110 ? s.snd110 : s.defensa ? 0x12 : 0x0C);
      s.sonado = true;
    }
    const Ficha* f = PorN(s.n);
    ImVec2 p;
    float e = 1;
    if (!f || !k.P(PosFicha(*f).x, PosFicha(*f).y, p, &e)) continue;
    Lienzo L;
    L.o = p;
    L.s = e;
    for (int j = 0; j < s.Nan(); ++j) {
      const int an = s.AnBase() + j;
      // B2-FX-02 (dbz3_b2_fx_nativo): CMN 397 #116-123 entran y salen con el alfa de su lista B (p. ej. #116: 0 -> 1 en
      // 130 cuadros y a 0 en el 165); sin el ajuste se pintaban a alfa 1 y desaparecian de golpe.
      if (an < int(la.size()))
        DibNativa01(dl, la, g_ticonos, an, L, std::min(c, la[size_t(an)].dur - 1), IM_COL32_WHITE, 0, -1, fx_nativo);
    }
    if (c < dur_cifra) {   // EU 0x27BAB0 FUN_0027bab0: la pose de 0x4D con cada imagen en su sitio
      auto pieza = [&](float dx, int imagen) {
        Lienzo l2 = L;
        l2.o.x += dx * e;
        DibNativa01(dl, la, g_ticonos, 0x4D, l2, c, IM_COL32_WHITE, 0, imagen, fx_nativo);   // #77: alfa 0 -> 1 (90-95) -> 0 (170-180)
      };
      pieza(48, 0x5A);   // "%"
      int v = s.valor;
      for (int d = 1; d < 4; ++d) {
        pieza(-(float(d) * 24.0f - 48.0f), 0x4E + v % 10);
        v /= 10;
      }
      pieza(-48, 0x59 - (s.signo_cifra & 1));   // FUN_0027BAB0: 0x58 "+", 0x59 "-".
    }
  }
  // EU 0x275440 FUN_00275440
  // cursor del original (FUN_00275440, medido en PCSX2 R7): la flecha roja = animacion 92 del #AMA 402 (textura
  // DATA_<idioma> 188 #26), sin giro, en la casilla elegida (el destino o, si no hay, la del personaje); su punto se le
  // acerca 1/6 por cuadro y la lista A la balancea (30,-30) -> (24,-25) en 20 cuadros con escala x -1 (volteada: apunta
  // abajo a la izquierda, a la casilla, como en la captura flecha_roja_fase1.png).
  static float cur_x = -1, cur_y = 0, cur_t = 0;
  const int cur_c = prepara || !Eligiendo(t) || g_estado != kJuego || g_fase_rival || HilosOcupados() || EscenaAbierta() ? -1
                    : g_dest > 0 ? g_dest : sel_c;
  if (cur_c > 0 && cur_c < int(g_d.casillas.size()) && g_d.hud_ama.size() > 92) {
    const Casilla& c = g_d.casillas[size_t(cur_c)];
    const float f = cur_x < 0 ? 1.0f : 1.0f - std::pow(5.0f / 6.0f, std::clamp(t - cur_t, 0.0f, 0.5f) * 60.0f);
    cur_x += (c.x - cur_x) * f;
    cur_y += (c.y - cur_y) * f;
    const Datos::Sprite& sp = g_d.hud_ama[92];
    ImVec2 p;
    float e = 1;
    if (sp.tex >= 0 && sp.tex < int(g_thud.size()) && g_thud[size_t(sp.tex)] && k.P(cur_x, cur_y, p, &e)) {
      const Tex& x = g_thud[size_t(sp.tex)];
      const Pose po = PoseDe(sp, std::fmod(t * 60.0f, std::max(1.0f, sp.dur - 1)));
      const float ex = po.ex, ey = po.ey;   // ex = -1: la textura va volteada (como en el original)
      dl->AddImage(x.id(), ImVec2(p.x + (po.px + sp.x0 * ex) * e, p.y + (po.py + sp.y0 * ey) * e),
                   ImVec2(p.x + (po.px + sp.x1 * ex) * e, p.y + (po.py + sp.y1 * ey) * e), ImVec2(sp.u0 / x.w, sp.v0 / x.h),
                   ImVec2(sp.u1 / x.w, sp.v1 / x.h));
    }
  } else if (cur_c <= 0) {
    cur_x = -1;   // al volver, aparece ya en su casilla
  }
  cur_t = t;
  // "!!" del contacto o "?!" de la busqueda (398 #8 / #7)
  // solP4: el dorado IX conserva "!!" durante la charla T. FUN_00274880
  // mantiene el estado 3 en bucle; el corte fijo a 1,2 s lo quitaba a mitad del contacto.
  const bool marca_en_charla = g_marca_icono == 8 && g_esc.abierta && g_esc.comic && !g_esc.bustos;
  // b2.c:220640-220648: el icono de contacto sigue en bucle mientras siga vivo; NO hay corte de 1,2 s.
  // g_t4_pend/g_pend_j son el retardo de 20 cuadros y la ficha que choco (Contacto :1778/:1781).
  const bool sigue_contacto = g_marca_icono == 8 && (g_t4_pend || g_pend_j >= 0);
  // B2-TAB-02: con la logica original el "!!" del contacto (estado 3) lo pone FUN_00274880 en las dos piezas
  if (!prepara && g_marca > 0 && (t - g_marca_t < 1.2f || sigue_contacto || marca_en_charla) && !(g_log_cuadro && g_marca_icono == 8)) {
    ImVec2 p;
    float e = 1;
    // FUN_00274880 pasa el registro VISUAL de la pieza, no el centro de la
    // casilla. En un contacto la pieza se detiene antes (corta) y puede tener hueco.
    const ImVec2 marca = g_marca_icono == 8 && g_pend_mov >= 0 && g_pend_mov < int(g_f.size())
                            ? PosFicha(g_f[size_t(g_pend_mov)])
                            : ImVec2(g_d.casillas[size_t(g_marca)].x, g_d.casillas[size_t(g_marca)].y);
    if (k.P(marca.x, marca.y, p, &e)) {
      // FUN_00274880 estado 3: entrada 0x2A (51 cuadros), bucle 0x2B (21). El evento conserva su vida local.
      bool puesto = false;
      if (g_marca_icono == 8 && g_d.life_ama.size() > 43) {
        const float c = std::max(0.0f, (t - g_marca_t) * 60.0f), entrada = g_d.life_ama[42].dur;
        Lienzo L; L.o = p; L.s = e;
        // El estado tiene DOS objetos: !! 0x2A->0x2B y estrella 0x20->0x85.
        // Faltaba esta segunda capa (amarilla), que va detras de los signos.
        if (g_d.life_ama.size() > 133) {
          const int an = c < entrada ? 32 : 133;
          const auto& rec = g_d.life_ama[size_t(an)].recortes;
          float alfa = 1.0f;
          for (size_t i = 0; i < rec.size(); ++i) {
            alfa = rec[i].a;
            if (i + 1 < rec.size() && c < rec[i + 1].cuadro) {
              const float d = rec[i + 1].cuadro - rec[i].cuadro;
              const float f = d > 0 ? std::clamp((c - rec[i].cuadro) / d, 0.0f, 1.0f) : 1.0f;
              alfa += (rec[i + 1].a - alfa) * f;
              break;
            }
          }
          DibNativa01(dl, g_d.life_ama, g_ticonos, an, L, c, IM_COL32(255, 255, 255, int(255 * std::clamp(alfa, 0.0f, 1.0f))));
        }
        puesto = DibNativa01(dl, g_d.life_ama, g_ticonos, c < entrada ? 42 : 43, L,
                             c < entrada ? c : std::fmod(c - entrada, std::max(1.0f, g_d.life_ama[43].dur)));
      }
      // PUL-B2 (dbz3_b2_fx_nativo): marca de la busqueda como FUN_00274880 tipos 4/5 (+0x8E / +0x90 del registro visual):
      // tipo 4 = CMN 397 #33 + #23 (entrada), #34 + #24 (reposo), #35 + #25 (salida); tipo 5 = #36/#37/#38 + #23/#24/#25. Cada
      // fase dura lo que la mas larga de sus dos anims (cada una se para en su ultimo cuadro) y la salida acaba la marca. Va en
      // la pieza que busca. Sin el ajuste, el icono "?!" entero (DATA 398 #7) escalado a mano.
      if (!puesto && REXCVAR_GET(dbz3_b2_fx_nativo) && g_marca_icono == 7 && (g_marca_tipo == 4 || g_marca_tipo == 5) &&
          g_d.life_ama.size() > 38) {
        const auto& la = g_d.life_ama;
        const int a0 = g_marca_tipo == 4 ? 33 : 36;
        float c = std::max(0.0f, (t - g_marca_t) * 60.0f);
        ImVec2 q = p;
        float eq = e;
        if (g_marca_pieza >= 0 && g_marca_pieza < int(g_f.size()) && !k.P(PosFicha(g_f[size_t(g_marca_pieza)]).x,
                                                                          PosFicha(g_f[size_t(g_marca_pieza)]).y, q, &eq))
          q = p, eq = e;
        Lienzo L;
        L.o = q;
        L.s = eq;
        for (int fz = 0; fz < 3; ++fz) {
          const float da = std::max(1.0f, la[size_t(a0 + fz)].dur), db = std::max(1.0f, la[size_t(23 + fz)].dur);
          const float fin = std::max(da, db);
          if (c < fin || fz == 2) {
            if (c < fin) {
              DibNativa01(dl, la, g_ticonos, 23 + fz, L, std::min(c, db - 1), IM_COL32_WHITE, 0, -1, true);
              DibNativa01(dl, la, g_ticonos, a0 + fz, L, std::min(c, da - 1), IM_COL32_WHITE, 0, -1, true);
            }
            break;
          }
          c -= fin;
        }
        PulB2Log(11, "marca de la busqueda: tipos 4/5 de FUN_00274880 (CMN 397 #33-38 + #23-25), sonido 5 si no hay nada");
        puesto = true;
      }
      if (!puesto) {
        const float s = 46 * e * (1.0f + 0.3f * std::max(0.0f, 0.2f - (t - g_marca_t)) * 5.0f);
        DibIcono(dl, g_marca_icono, ImVec2(p.x - s * 0.5f + 30 * e, p.y - 66 * e - s * 1.4f), ImVec2(p.x + s * 0.5f + 30 * e, p.y - 66 * e - s * 0.4f));
      }
    }
  }
}

// Marcador del original (CMN 402 + DATA_<idioma> 188), en la pantalla de 640x448. El port lo compone con sprites y
// temporizadores propios, mas abajo; por eso estas rutinas (0x26E6F0, 0x26EA10, 0x26F5D0, 0x26F940) no se citan como
// traducidas: son aproximaciones [VERIFICAR] (auditoria R3).
//   D_TURN (ELF 0x26E830/0x26E6F0): rombo (anim 39) con el turno (hasta 99): cifra d = anim 41+d, puesta en el sitio de la
//   41 (una cifra) o de la 42 (unidades) y la 43 (decenas).
//   D_RADARBASE / DBALL: barra de madera (1), "MUNDO DRAGON" (4) y cada Bola conseguida en su hueco (Bola 1 = 8, las
//   demas 9+n). D_DBGET: la recien cogida entra con las claves de la 7 (20 cuadros).
//   D_RADAR (0x26F940, solo con el Radar del Dragon recogido): radar (17), brillo (89) y, por cada Bola de la fase, la
//   flecha (87) girada hacia ella si esta a mas de 300 px del mapa o el punto (88) a 1/10 de la distancia.
//   L1 esconde y saca la barra y el radar (0x2700E0).
//   Entradas y salidas (60 cuadros por segundo, claves del #AMA): barra 0 entra (20) / 1 reposo / 2 sale (15) y "MUNDO
//   DRAGON" 3 / 4 / 5 (D_RADARBASE, 0x26F5D0; los huecos de las Bolas van con la barra), radar 16 entra (20) / 17 / 18 sale
//   (15) y el rombo del turno, 38 al llegar al tablero (10: de nada a 1,3 y a 1; D_TURN 0x26EA10). Todo entra al empezar
//   el tablero o volver de un combate y al sacar el marcador con L1. El radar roto (24-37, "BOOM": estado 5 de D_RADAR) no
//   lo pide ninguna parte del juego (ninguna escritura de ese estado en el ELF europeo): sin portar.
// Sin los archivos (otra ISO), el marcador de antes con colores propios.
// PRUEBA: DBZ3_TEST_B2_LENTO=N alarga N veces las entradas y salidas del marcador y del menu para verlas en una captura
float Lento() {
  static const float l = std::getenv("DBZ3_TEST_B2_LENTO") ? std::max(1.0f, float(std::atof(std::getenv("DBZ3_TEST_B2_LENTO")))) : 1.0f;
  return l;
}
void VolcarHud(const Lienzo& L, float t, bool listo) {
  // B2-P07b parte 2 (solo pruebas, DBZ3_TEST_B2_HUD=ruta): con el rombo ya en reposo (39) escribe una vez los quads del
  // CMN 402 de este cuadro en b2-quads-v1 (campo 0; tools/b2_quads_original.py sobre tablero_fase4_turno1.p2s).
  static const char* vh = std::getenv("DBZ3_TEST_B2_HUD");
  static bool vh_hecho = false;
  // B2-TAB-01: DBZ3_TEST_B2_HUD_CADA=s repite el volcado cada s segundos en <ruta>.NNN (con los sprites del mapa)
  static const float vh_cada = std::getenv("DBZ3_TEST_B2_HUD_CADA") ? float(std::atof(std::getenv("DBZ3_TEST_B2_HUD_CADA"))) : 0.0f;
  static float vh_ult = -100;
  static int vh_n = 0;
  const bool vh_rep = vh && vh_hecho && vh_cada > 0 && t - vh_ult >= vh_cada && vh_n < 400;
  if ((vh && !vh_hecho && listo) || vh_rep) {
    vh_hecho = true;
    vh_ult = t;
    std::string js;
    char b[320];
    if (PruebaSeleccionIV()) {
      for (const auto& h : g_toma_iv.capas) {
        const double x0 = (h.x0 - L.o.x) / L.s, y0 = (h.y0 - L.o.y) / L.s;
        const double x1 = (h.x1 - L.o.x) / L.s, y1 = (h.y1 - L.o.y) / L.s;
        std::snprintf(b, sizeof(b),
            "{\"ama\":359,\"anim\":%d,\"cuadro\":%.6f,\"instancia\":\"img%d#0\",\"xy\":[[%.3f,%.3f],[%.3f,%.3f],[%.3f,%.3f],[%.3f,%.3f]]},",
            h.anim, double(h.c), h.img, x0, y0, x1, y0, x1, y1, x0, y1);
        js += b;
      }
    }
    for (size_t i = 0; i < g_vq_mapa.size(); ++i) {
      const QMapa& h = g_vq_mapa[i];
      auto lx = [&](float x) { return double((x - L.o.x) / L.s); };
      auto ly = [&](float y) { return double((y - L.o.y) / L.s); };
      int img = h.img;
      const auto& la = g_d.life_ama;
      for (int q = 0; q < h.img; ++q)
        if (la[size_t(q)].x0 == la[size_t(h.img)].x0 && la[size_t(q)].y0 == la[size_t(h.img)].y0 &&
            la[size_t(q)].x1 == la[size_t(h.img)].x1 && la[size_t(q)].y1 == la[size_t(h.img)].y1) {
          img = q;
          break;
        }
      std::snprintf(b, sizeof(b),
                    "{\"ama\":397,\"anim\":%d,\"cuadro\":%.1f,\"instancia\":\"img%d#%zu\",\"xy\":[[%.3f,%.3f],[%.3f,%.3f],[%.3f,%.3f],[%.3f,%.3f]]},",
                    h.anim, double(std::round(std::max(0.0f, h.c) * 10.0f) / 10.0f), img, i, lx(h.x0), ly(h.y0), lx(h.x1),
                    ly(h.y0), lx(h.x1), ly(h.y1), lx(h.x0), ly(h.y1));
      js += b;
    }
    if (g_vq_hud.empty() && !js.empty()) js.pop_back();
    for (size_t i = 0; i < g_vq_hud.size(); ++i) {
      const QHud& h = g_vq_hud[i];
      std::snprintf(b, sizeof(b),
                    "%s{\"ama\":402,\"anim\":%d,\"cuadro\":%.1f,\"instancia\":\"img%d#0\",\"xy\":[[%.3f,%.3f],[%.3f,%.3f],[%.3f,%.3f],[%.3f,%.3f]]}",
                    i ? "," : "", h.k, double(std::round(std::max(0.0f, h.c) * 10.0f) / 10.0f), ImgHud(h.k), double(h.x0),
                    double(h.y0), double(h.x1), double(h.y0), double(h.x1), double(h.y1), double(h.x0), double(h.y1));
      js += b;
    }
    // El log de cada corrida conserva sus propios datos sin compartir ficheros entre pruebas.
    if (PruebaSeleccionIV() && !std::strcmp(vh, "@log")) {
      REXLOG_INFO("dbz3 tablero b2: B2-03 toma cuadro={} ficha={} banda={} hud={} indice={} scroll={:.6f}/{:.6f}",
                  ImGui::GetFrameCount(), g_toma_iv.ficha, g_toma_iv.banda, g_vq_hud_listo,
                  g_toma_iv.indice, g_toma_iv.cx, g_toma_iv.cy);
      REXLOG_INFO("dbz3 tablero b2: B2-03 seleccion fase={} turno={} ficha={} casilla={} rng={} quads=[{}]",
                  g_d.fase + 1, g_turno, g_sel, g_f[size_t(g_sel)].casilla, g_b2_rng, js);
      return;
    }
    char ruta[600];
    if (vh_rep) std::snprintf(ruta, sizeof(ruta), "%s.%03d", vh, vh_n++);
    else std::snprintf(ruta, sizeof(ruta), "%s", vh);
    if (std::FILE* f = std::fopen(ruta, "wb")) {
      std::fprintf(f,
                   "{\"formato\":\"b2-quads-v1\",\"escena\":\"tablero_fase%d\",\"region\":\"PAL\",\"campo\":0,\"plano\":[640,448],"
                   "\"viewport\":[0,0,640,448],\"completo\":true,\"origen\":\"port\",\"turno\":%d,\"fase_rival\":%d,\"t\":%.3f,"
                   "\"quads\":[%s]}\n",
                   g_d.fase + 1, g_turno, g_fase_rival ? 1 : 0, double(t), js.c_str());
      std::fclose(f);
    }
    if (vh_rep) REXLOG_INFO("dbz3 tablero b2: B2-TAB: hud {} escrito ({} + {} quads, turno {}, fase rival {})", vh_n - 1,
                            g_vq_hud.size(), g_vq_mapa.size(), g_turno, g_fase_rival);
    else REXLOG_INFO("dbz3 tablero b2: B2-P07b2: hud escrito ({} quads del CMN 402, turno {})", g_vq_hud.size(), g_turno);
  }
}

void DibHud(ImDrawList* dl, const S::Area& a, float t) {
  g_vq_hud.clear();
  if (g_f.empty()) return;
  // B2-P07b parte 2 (dbz3_b2_tablero_2d_original): EU 0x237F70 FUN_00237f70 estado 2 llama a FUN_0026fde0 (rombo) y, con el bit 8,
  // a FUN_0026fff0 (barra) solo cuando vuelven los guiones del turno 1 (0x238250); hasta entonces D_TURN esta en LAB_0026e830 y
  // D_RADARBASE/D_RADAR con +0x3C = 0: en los 9 savestates de la eleccion de aliados el original no pinta ni un quad del CMN 402.
  // Al acabar: g_hud_visto viejo -> "todo entra" abajo, y el turno (0x237F70 estado 3) cuenta desde ahi.
  if (g_hud_espera) {
    if (HilosOcupados() || EscenaAbierta() || g_elegir > 0 || !g_mensajes.empty()) return;
    g_hud_espera = false;
    g_hud_visto = -10;
    g_turno_t = t;
    REXLOG_INFO("dbz3 tablero b2: B2-P07b: acaban los guiones del turno 1, entra el marcador (FUN_00237f70 estado 2)");
  }
  if (g_d.hud_ama.size() > 89 && g_thud.size() > 23) {
    const Lienzo L = LienzoDe(a);
    const float lento = Lento();
    if (t - g_hud_visto > 0.4f) {   // el tablero empieza o vuelve de un combate: todo entra (el marcador escondido sigue asi)
      g_rombo_t = t;
      if (!g_hud_oculto) g_hud_t = g_radar_t = t;
    }
    g_hud_visto = t;
    if (g_radar && !g_radar_visto) g_radar_t = t;   // recien cogido el Radar del Dragon
    g_radar_visto = g_radar;
    // EU 0x2929A0 FUN_002929a0 estado 0: la escena del contacto (20 cuadros PAL despues, 0x235780) esconde la barra, el radar y
    // el rombo (FUN_0026ff10 + FUN_0026fdd0); vuelven a entrar al regresar al tablero.
    const float t_escena = g_pend_t + 0.4f;
    const bool a_escena = g_pend_j >= 0 && t >= t_escena, oculto = g_hud_oculto || a_escena;
    const float ch = (t - (a_escena && !g_hud_oculto ? t_escena : g_hud_t)) * 60.0f / lento;
    const float cr = (t - (a_escena && !g_hud_oculto ? t_escena : g_radar_t)) * 60.0f / lento;
    // PUL-B2 (dbz3_b2_fx_nativo): D_RADARBASE (0x26F5D0) y D_RADAR (0x26F940) pintan con el reloj y lo suben DESPUES: cambian de
    // estado cuando la duracion del #AMA (FUN_00245C00) <= reloj, o sea tras `dur` cuadros: entradas 0/3/7/16 = 21, salidas
    // 2/5/18 = 16. Sin el ajuste, los 20 / 15 de antes (un cuadro menos).
    const bool fxh = REXCVAR_GET(dbz3_b2_fx_nativo);
    auto dh = [&](int k, float antes) { return fxh ? std::max(1.0f, g_d.hud_ama[size_t(k)].dur) : antes; };
    if (fxh) PulB2Log(12, "marcador: entradas y salidas con la duracion de su #AMA (21 / 16 cuadros; antes 20 / 15)");
    if (!oculto || ch < dh(2, 15)) {
      // barra y titulo: entrando, en reposo o saliendo; las Bolas se mueven con la barra (posicion de ahora - reposo)
      // EU 0x26F5D0 FUN_0026f5d0 (D_RADARBASE: barra 0 entrar / 1 reposo / 2 salir, "MUNDO DRAGON" 3/4/5 y las Bolas)
      const int ab = oculto ? 2 : ch < dh(0, 20) ? 0 : 1;
      const float cb = ab == 1 ? -1.0f : ch;
      DibHudSp(dl, ab, L, cb);
      DibHudSp(dl, ab + 3, L, cb);
      const float bx = PoseDe(g_d.hud_ama[size_t(ab)], cb).px - g_d.hud_ama[1].px;
      for (int n = 0; n < 7; ++n) {
        if (!(g_bolas >> n & 1)) continue;
        const int k = n == 0 ? 8 : 9 + n;
        const float c = (t - g_bola_t) * 60.0f;
        if (n == g_bola_n && c < dh(7, 20)) {   // entra desde la izquierda (claves de la 7, llevadas a su hueco)
          const Datos::Sprite& e = g_d.hud_ama[7];
          DibHudSp(dl, k, L, -1, IM_COL32_WHITE, bx + PoseDe(e, c).px - e.px, 0);
          continue;
        }
        DibHudSp(dl, k, L, -1, IM_COL32_WHITE, bx, 0);
      }
      // EU 0x26F940 FUN_0026f940 (D_RADAR: radar 16/17/18, brillo 89 y por Bola la flecha 87 o el punto 88)
      if (g_radar && g_sel < int(g_f.size())) {
        // CMN 402 PAL: #16 dura 21 (18 campos) y #89 dura 121 (101 campos).
        const bool pal = fxh && REXCVAR_GET(dbz3_b2_pm22_mecanica_pal) && dh(16, 20) == 21.0f && g_d.hud_ama[89].dur == 121.0f;
        const int campo = pal ? int(std::floor(std::max(0.0f, cr) / 1.2f)) : 0;
        const bool entrando = pal ? campo < 18 : cr < dh(16, 20);
        const float rc = oculto ? ch : pal ? float(campo) * 1.2f : cr;   // 18 sale, 16 entra
        if (oculto || entrando) {
          DibHudSp(dl, oculto ? 18 : 16, L, rc);
        } else {
          DibHudSp(dl, 17, L);
          // PUL-B2 (dbz3_b2_fx_nativo): FUN_0026f940 estado 3 pinta el brillo 0x59 y, por Bola, la flecha 0x57 o el punto 0x58
          // con +0x44 y el color de su lista B: brillo alfa
          // 0,2 -> 0 en 100, flecha visible 0-30 y oculta 31-45 (parpadea), punto naranja (1; 0,3; 0) alfa 1 -> 0 en 50.
          // Sin el ajuste: brillo a 120 cuadros sin su alfa, flecha y punto blancos y fijos.
          const bool fxr = REXCVAR_GET(dbz3_b2_fx_nativo);
          const int activo = pal ? campo - 18 : 0, b89 = activo % 101;
          const float c44 = pal ? float(b89) * 1.2f :
              fxr ? std::fmod(std::max(0.0f, cr - dh(16, 20)), std::max(1.0f, g_d.hud_ama[89].dur)) : std::fmod(t * 60.0f, 120.0f);
          // FUN_0026f940 dibuja #89, incrementa/reinicia +0x44 y solo entonces dibuja #87/#88.
          const float c_ind = pal ? float((b89 + 1) % 101) * 1.2f : c44;
          if (fxr) PulB2Log(1, "radar del marcador: brillo #89, flecha #87 y punto #88 del CMN 402 con su lista B y el reloj +0x44 (FUN_0026f940)");
          // PUL-B2: pitido del radar, FUN_0026f940: id 4 por el canal 3 al pasar del estado 2 al 3 (acaba la entrada; +0x4C = 0) y
          // cada vez que +0x44 llega a la duracion de 0x59 (121) mientras +0x4C < 2: 3 pitidos por entrada del radar.
          static float ping_t = -1;
          static int pings = 0;
          if (fxr) {
            if (ping_t != g_radar_t) ping_t = g_radar_t, pings = 0;
            const int ciclos = pal ? (activo + 1) / 101 : int(std::max(0.0f, cr - dh(16, 20)) / std::max(1.0f, g_d.hud_ama[89].dur));
            const int toca = 1 + std::min(2, ciclos);
            for (; pings < toca; ++pings) SonidoCanal3(4);
          }
          // CMN 402 #89, lista B: ALPHA GS 0x48 (aditiva); #87 y #88 siguen con 0x44.
          if (fxr) dl->AddCallback(rex::ui::kImDrawBlendAdditive, nullptr);
          DibHudSpB(dl, 89, L, c44);
          if (fxr) dl->AddCallback(rex::ui::kImDrawBlendAlpha, nullptr);
          const Datos::Sprite& centro = g_d.hud_ama[89];
          const Casilla& yo = g_d.casillas[size_t(g_f[size_t(g_sel)].casilla)];
           // FUN_0026F940 llama a FUN_00278B00 tras el brillo y antes de consultar las Bolas.
           // FUN_00235FD0 conserva la ficha anterior durante la espera inicial del turno rival.
           const bool indicadores = !REXCVAR_GET(dbz3_b2_radar_indicadores_pal) ||
               (g_f[size_t(g_sel)].jugador && (!g_fase_rival || g_rival_paso < 0));
           for (size_t i = 0; indicadores && i < g_bolas_fase.size() && i < 3; ++i) {
            const Casilla& b = g_d.casillas[size_t(g_bolas_fase[i][0])];
            const float dx = b.x - yo.x, dy = b.y - yo.y;
            if (dx * dx + dy * dy > 90000.0f)
              DibHudSpB(dl, 87, L, fxr ? c_ind : -1, IM_COL32_WHITE, centro.px - g_d.hud_ama[87].px, centro.py - g_d.hud_ama[87].py,
                        std::atan2(dx, -dy));
            else
              DibHudSpB(dl, 88, L, fxr ? c_ind : -1, IM_COL32_WHITE, centro.px - g_d.hud_ama[88].px + dx / 10,
                        centro.py - g_d.hud_ama[88].py + dy / 10);
          }
        }
      }
    }
    // EU 0x26FDE0 FUN_0026fde0 (arranca la tarea del rombo: +0x3C = 1, +0x40 = 2)
    // EU 0x26EA10 FUN_0026ea10 (estado 1: anim 0x26 = 38 hasta que acaba su duracion)
    // EU 0x26E910: #39 mientras +0x40 != 0; FUN_0026fdd0 pone +0x40 = 0 al cierre del turno (FUN_00237f70).
    const float cd = (t - g_rombo_t) * 60.0f / lento;
    const float d38 = g_d.hud_ama.size() > 38 ? std::max(1.0f, g_d.hud_ama[38].dur) : 10.0f;
    // EU 0x26E840 FUN_0026e840 (estado 3: salida, anim 0x28 = 40, cuando 0x237F70 pone +0x40 = 0 al acabar el turno enemigo)
    const float d40 = g_d.hud_ama.size() > 40 ? std::max(1.0f, g_d.hud_ama[40].dur) : 10.0f;
    const bool sale = g_rombo_fin >= 0 || a_escena;
    const float c40 = (t - (g_rombo_fin >= 0 ? g_rombo_fin : t_escena)) * 60.0f / lento;
    // PUL-B2 (dbz3_b2_fx_nativo): la salida 0x28 (40) lleva en su lista B alfa 1 -> 0 en 15 cuadros (antes solo encogia)
    if (sale && REXCVAR_GET(dbz3_b2_fx_nativo)) PulB2Log(2, "salida del rombo del turno #40 del CMN 402 con el alfa de su lista B (FUN_0026e840)");
    if (!sale || c40 < d40) DibHudSpB(dl, sale ? 40 : cd < d38 ? 38 : 39, L, sale ? c40 : cd < d38 ? cd : -1.0f);
    if (sale && c40 >= d40) return;   // oculto: tampoco hay cifras
    // EU 0x26E6F0 FUN_0026e6f0 (cifras del turno, hasta 99: unidades anim 0x29 + d en el sitio de la 41 o la 42, decenas en el de la 43)
    const int n = std::clamp(g_turno, 0, 99);
    auto cifra = [&](int d, int sitio) {
      const Datos::Sprite &s = g_d.hud_ama[size_t(41 + d)], &p = g_d.hud_ama[size_t(sitio)];
      DibHudSp(dl, 41 + d, L, -1, IM_COL32_WHITE, p.px - s.px, p.py - s.py);
    };
    if (n < 10) cifra(n, 41);
    else {
      cifra(n % 10, 42);
      cifra(n / 10, 43);
    }
    if (VolcadoFicha()) {
      if (!sale && cd >= d38 + 30.0f && g_elegir == 0) g_vq_hud_listo = ImGui::GetFrameCount();
    } else {
      VolcarHud(L, t, !sale && cd >= d38 + 30.0f && g_elegir == 0);
    }
    return;
  }
  const ImVec2 c = a.At(1110, 84);
  const float r = 54 * a.s;
  const ImVec2 q[4] = {ImVec2(c.x, c.y - r), ImVec2(c.x + r, c.y), ImVec2(c.x, c.y + r), ImVec2(c.x - r, c.y)};
  dl->AddQuadFilled(q[0], q[1], q[2], q[3], IM_COL32(238, 228, 206, 245));
  dl->AddQuad(q[0], q[1], q[2], q[3], IM_COL32(160, 36, 30, 255), 9 * a.s);
  dl->AddQuad(q[0], q[1], q[2], q[3], IM_COL32(90, 16, 12, 255), 2 * a.s);
  CifrasAzules(dl, g_turno, c, 46 * a.s);
  dl->AddRectFilled(a.At(70, 800), a.At(560, 858), IM_COL32(150, 96, 48, 240), 26 * a.s);
  dl->AddRect(a.At(70, 800), a.At(560, 858), IM_COL32(70, 40, 16, 255), 26 * a.s, 0, 4 * a.s);
  for (int b = 0; b < 7; ++b) {
    const bool tiene = (g_bolas >> b) & 1;
    const float x = 175 + 52.0f * float(b);
    dl->AddCircleFilled(a.At(x, 829), 21 * a.s, IM_COL32(90, 56, 26, 255));
    if (tiene) DibIcono(dl, 2, a.At(x - 21, 808), a.At(x + 21, 850), ImVec4(40.0f * float(b), 0, 40.0f * float(b + 1), 40));
  }
  DibIcono(dl, 26, a.At(16, 720), a.At(116, 860));
  S::MenuText(dl, a.At(320, 880), 30 * a.s, T::T("MUNDO DRAGÓN", "DRAGON WORLD"), true, false);
}

void DibAviso(ImDrawList* dl, const S::Area& a, float t) {
  if (g_msg.empty() || t - g_msg_t > 4.0f || (g_msg_aviso && !REXCVAR_GET(dbz3_b2_avisos))) return;
  // DS138: 696..764 (antes 702..770); la banda de ayuda del tablero empieza en 769 y se tocaba en 1 u.
  dl->AddRectFilled(a.At(250, 696), a.At(950, 764), IM_COL32(10, 24, 70, 215), 12 * a.s);
  dl->AddRect(a.At(250, 696), a.At(950, 764), IM_COL32(120, 170, 255, 220), 12 * a.s, 0, 2 * a.s);
  float x = 600;
  // Solo la esfera y la alfombra son un dibujo suelto; los demas iconos son hojas enteras (8 corazones) y se veian como manchas.
  if (g_msg_icono == 2 || g_msg_icono == 16) {
    if (g_msg_icono == 2) {
      const int n = g_d.fase % 7;
      DibIcono(dl, 2, a.At(266, 708), a.At(310, 752), ImVec4(40.0f * float(n), 0, 40.0f * float(n + 1), 40));
    } else {
      DibIcono(dl, g_msg_icono, a.At(266, 708), a.At(310, 752));
    }
    x = 620;
  }
  S::MenuTextB3(dl, a.At(x, 730), 30 * a.s, g_msg.c_str(), false, false, 600 * a.s);
}

void AyudaMensajeM(ImDrawList* dl, const S::Area& a) {
  if (!REXCVAR_GET(dbz3_b2_vineta_next_nativo) || g_tayuda.size() <= 26 || !g_tayuda[26]) {
    AyudaEscena(dl, a, false);
    return;
  }
  const float ls = std::min(1200.0f / 640.0f, 900.0f / 448.0f) * a.s;
  const ImVec2 lo(a.p0.x + (1200.0f * a.s - 640.0f * ls) * 0.5f,
                  a.p0.y + (900.0f * a.s - 448.0f * ls) * 0.5f);
  const Tex& nx = g_tayuda[26];
  // R23 B2-07: el objeto de ayuda (EU 0x2A6970 FUN_002a6970) pinta antes de la tira su fondo: color 0x37A8F0 = negro de alfa
  // 0,3 dentro de su rectangulo de 0x37A870; el de la vineta es el 2, (320,392)-(607,424). Faltaba (franja tras "X: Next").
  auto p = [&](float x, float y) { return ImVec2(lo.x + x * ls, lo.y + y * ls); };
  const float x = std::getenv("DBZ3_TEST_B2_M_NEXT_X") ? float(std::atof(std::getenv("DBZ3_TEST_B2_M_NEXT_X")))
                                                        : g_b2_pal ? 576.0f - nx.w : 464.0f;
  const float y = std::getenv("DBZ3_TEST_B2_M_NEXT_Y") ? float(std::atof(std::getenv("DBZ3_TEST_B2_M_NEXT_Y")))
                                                        : g_b2_pal ? 392.0f : 402.0f;
  if (!g_b2_pal) {
    dl->AddRectFilled(p(320, 392), p(608, 425), IM_COL32(0, 0, 0, 77));
    AyudaConBoton(dl, 26, p(x, 0).x, p(0, y + 16).y, ls);
    return;
  }
  // 0x2A7760/0x2A6970: ancho inclusivo, 32 de margen, toma todo el ancho del AMT de idioma.
  // La segunda pasada de 0x2A6970 deja los 32 px exteriores con una rampa horizontal.
  constexpr ImU32 negro = IM_COL32(0, 0, 0, 76);  // trunc(0,3 * 128) / 128
  dl->AddRectFilledMultiColor(p(320, 392), p(352, 425), 0, negro, negro, 0);
  dl->AddRectFilled(p(352, 392), p(576, 425), negro);
  dl->AddRectFilledMultiColor(p(576, 392), p(608, 425), negro, 0, 0, negro);
  AyudaConBoton(dl, 26, p(576, 0).x - AyudaConBoton(nullptr, 26, 0, 0, ls), p(0, y + 16.5f).y, ls);
}

void AyudaEscena(ImDrawList* dl, const S::Area& a, bool comic) {
  if (comic) return;
  const float h = 34.0f * a.s;
  S::HelpLine(dl, a.At(600, 835), h, {{"A", T::T("Siguiente", "Next")}, {"B", T::T("Saltar", "Skip")}});
}

// R21: overrides explicitos; los campos ausentes conservan el registro vivo de la ISO.
struct CombateB2 {
  int fase = -1, casilla = -1, rival_b2 = -1;
  int condicion = -1, escenario = -1, musica = -1, musica_combate = -1;
  int com = -1, ki_j = -1, ki_r = -1, vida_j = -1, vida_r = -1, ataque_r = -1;
  int j_b3 = -1, r_b3 = -1, forma_j = -1, forma_r = -1, traje_j = -1, traje_r = -1;
  std::string nota;
};

int MusicaFaseB2(int fase) {
  static const int kActual[9] = {0, 2, 1, 3, 4, 7, 6, 5, 8};
  if (fase < 0 || fase >= kFases) return -1;
  char k[64];
  std::snprintf(k, sizeof k, "fase.%d.musica", fase);
  return int(dbz3::datos::Num("b2_combates", k, kActual[fase]));
}

int NumCombate(int i, const char* campo, int defecto = -1) {
  char k[96];
  std::snprintf(k, sizeof k, "combate.%02d.%s", i, campo);
  return int(dbz3::datos::Num("b2_combates", k, defecto));
}

bool BuscarCombateB2(int fase, int casilla, int rival_b2, CombateB2& s) {
  // Especificidad: casilla+rival > casilla > rival. No dejar que el comodin 08 oculte el 09.
  int mejor = -1, prioridad = -1;
  for (int i = 1; i <= 80; ++i) {
    if (NumCombate(i, "fase") != fase) continue;
    const int c = NumCombate(i, "casilla"), r = NumCombate(i, "rival_b2");
    if ((c >= 0 && c != casilla) || (r >= 0 && r != rival_b2) || (c < 0 && r < 0)) continue;
    const int p = (c >= 0 ? 2 : 0) + (r >= 0 ? 1 : 0);
    if (p > prioridad) { mejor = i; prioridad = p; }
  }
  if (mejor < 0) return false;
  s.fase = fase; s.casilla = casilla; s.rival_b2 = rival_b2;
  s.condicion = NumCombate(mejor, "condicion");
  s.escenario = NumCombate(mejor, "escenario");
  s.musica = NumCombate(mejor, "musica");
  s.musica_combate = NumCombate(mejor, "musica_combate");
  s.com = NumCombate(mejor, "com");
  s.ki_j = NumCombate(mejor, "ki_j"); s.ki_r = NumCombate(mejor, "ki_r");
  s.vida_j = NumCombate(mejor, "vida_j"); s.vida_r = NumCombate(mejor, "vida_r");
  s.ataque_r = NumCombate(mejor, "ataque_r");
  s.j_b3 = NumCombate(mejor, "jugador_b3"); s.r_b3 = NumCombate(mejor, "rival_b3");
  s.forma_j = NumCombate(mejor, "forma_j"); s.forma_r = NumCombate(mejor, "forma_r");
  s.traje_j = NumCombate(mejor, "traje_j"); s.traje_r = NumCombate(mejor, "traje_r");
  char k[96];
  std::snprintf(k, sizeof k, "combate.%02d.nota", mejor);
  s.nota = dbz3::datos::Str("b2_combates", k, "");
  auto fase_num = [&](const char* campo) {
    std::snprintf(k, sizeof k, "fase.%d.%s", fase, campo);
    return int(dbz3::datos::Num("b2_combates", k, -1));
  };
  if (s.escenario < 0) s.escenario = fase_num("escenario");
  if (s.musica < 0) s.musica = fase_num("musica");
  if (s.musica_combate < 0) s.musica_combate = fase_num("musica_combate");
  return true;
}

void AplicarIdentidadTabla(const CombateB2& s, int out[14]) {
  if (s.j_b3 >= 0) out[0] = s.j_b3;
  if (s.r_b3 >= 0) out[1] = s.r_b3;
  if (s.forma_j >= 0) out[8] = s.forma_j;
  if (s.forma_r >= 0) out[10] = s.forma_r;
  if (s.traje_j >= 0) out[9] = s.traje_j;
  if (s.traje_r >= 0) out[11] = s.traje_r;
  REXLOG_INFO("dbz3 tablero b2: TABLA fase {} casilla {} rival {}: B3 {}/{}, cond {}, esc {}, musica {}/{}, COM {}, "
              "ki {}/{}, vida {}/{} [{}]", s.fase + 1, s.casilla, s.rival_b2, out[0], out[1], out[5], out[2],
              s.musica, s.musica_combate, g_com_rival_b2, out[12], out[13], out[3], out[4], s.nota);
}

// Composicion unica del bloque de combate B2 -> B3 (guia 4; la usan la ruta nativa y la traducida). Autoridad del
// original: FUN_00279050 (b2.c:223395-223425) copia la vida +0x14 y el ki +0x16 de cada registro de pieza al bloque
// del combate. El rival corrige su vida a (byte +0x1F + 1)*1000 cuando vida/1000 no cuadra con el byte (b2.c:223410-223412);
// la condicion 1 deja a los dos a media vida sin tocar el ki (b2.c:223420-223423). El COM de la orden 51 (+0x18 del
// rival) y el ataque del rival (+0x10) no caben en los 14 enteros: se entregan por ComRivalB2()/AtaqueRivalB2().
void ComponerVidaKi(const Ficha& j, const Ficha& r, int condicion, int out[14], const CombateB2* tabla = nullptr) {
  if (tabla && tabla->condicion >= 0 && tabla->condicion <= 5) condicion = tabla->condicion;
  out[5] = condicion;
  const int vida_j = j.vida_b2 >= 0 ? j.vida_b2 : j.vida;   // orden 54 (+0x14) o la que le queda (0 = llena)
  out[3] = vida_j;
  if (r.vida_b2 > 0) {   // orden 54 del rival, con la correccion de coherencia del original
    int vida_r = r.vida_b2;
    const int byte_1f = g_b2_pal && REXCVAR_GET(dbz3_b2_dende_vida_pal) && r.banda_dende >= 0
                           ? r.banda_dende
                           : std::max(0, r.vida_max) / 1000;   // respaldo de carga sin Dende
    if (vida_r / 1000 != byte_1f) vida_r = (byte_1f + 1) * 1000;
    out[4] = -vida_r;   // < 0: solo la inicial (la maxima, la de serie)
  } else {
    out[4] = r.vida_max != 3000 ? r.vida_max : 0;   // jefes con mas vida (T2 +0xC)
  }
  if (tabla) {
    if (tabla->vida_j > 0) out[3] = tabla->vida_j;
    if (tabla->vida_r > 0) out[4] = -tabla->vida_r;
  }
  if (condicion == 1) {   // media vida de los dos (b2.c:223420-223423); el ki no se toca
    const int base_j = out[3] > 0 ? out[3] : j.vida_max;
    const int base_r = out[4] < 0 ? -out[4] : out[4] > 0 ? out[4] : r.vida_max;
    out[3] = base_j / 2;
    out[4] = -(base_r / 2);
  }
  out[12] = j.ki_b2;   // orden 53 (+0x16); -1 = esa pieza no trae orden
  out[13] = r.ki_b2;
  if (tabla) {
    if (tabla->ki_j >= 0) out[12] = tabla->ki_j;
    if (tabla->ki_r >= 0) out[13] = tabla->ki_r;
  }
  // FUN_00279050 aplica la condicion DESPUES de copiar los registros, tambien con overrides.
  if (condicion == 2) out[12] = out[13] = 0;
  g_com_rival_b2 = r.com_b2;     // orden 51 (+0x18 -> 0x699365)
  g_ataque_rival_b2 = r.ataque;  // +0x10 del rival, absoluto (100 = normal; Kid Bu 110/120/130 tras las ordenes 35)
  if (tabla) {
    if (tabla->com >= 0) g_com_rival_b2 = tabla->com;
    if (tabla->ataque_r >= 0) g_ataque_rival_b2 = tabla->ataque_r;
  }
  REXLOG_INFO("dbz3 tablero b2: combate: vida {} / {}, ki {}/{}, COM rival {}, ataque rival {} (100 = normal)",
              out[3], out[4], out[12], out[13], g_com_rival_b2, g_ataque_rival_b2);
}

}  // namespace

// Forma inicial B3 de una pieza del tablero (Cell perfecto / Freezer final por defecto; orden 52 si la hay).
int FormaTableroB3(int id_b3, int forma_b2) { return FormaTableroB3Impl(id_b3, forma_b2); }

// studies 2 G04: COM del rival de la orden 51 (+0x18 del rival -> 0x699365). -1 = ese combate no trae orden 51.
// pasarela_misiones.cpp lo declara en su propio ambito (no se toca pasarela.h) y lo lleva a Reglas::nivel_com.
int ComRivalB2() { return g_com_rival_b2; }

// Ataque del rival del combate pendiente (u16 +0x10 de su registro; absoluto, 100 = normal). Kid Bu sube +10 tres
// veces en la IX (ordenes 83/35; b2.c:221818-221832, 226707-226708); la fase VI trae rivales a 120. El consumidor lo
// lleva a Reglas::ataque_rival como bonus sobre 100 (110 = +10 %).
int AtaqueRivalB2() { return g_ataque_rival_b2; }

// R1 (PLAN2/COMBATE_IDA_VUELTA.md): Lanzar() puede devolver false (hub ocupado, personaje o escenario invalido). Con
// el contacto pendiente y g_luchando puesto, Dibujar no vuelve a pedirlo y el turno queda colgado. Se cuentan los
// rechazos: los dos primeros dejan la tarjeta de reintento viva; al tercero se suelta el contacto y el tablero sigue.
bool CombateRechazado() {
  ++g_combate_fallos;
  REXLOG_WARN("dbz3 tablero b2: el conector rechazo el combate (intento {}): pieza {} contra {}", g_combate_fallos,
              g_pend_j, g_pend_r);
  if (g_combate_fallos < 3) {
  g_msg_aviso = false;
    g_msg = T::T("El combate no ha podido empezar. Pulsa A para reintentarlo.",
                 "The fight could not start. Press A to try again.");
    g_msg_t = g_ahora;
    g_msg_icono = -1;
    return false;
  }
  REXLOG_WARN("dbz3 tablero b2: combate abandonado tras {} rechazos: se suelta el contacto", g_combate_fallos);
  g_luchando = false;
  g_pend_j = g_pend_r = g_pend_mov = -1;
  g_t4_pend = false;
  g_combate_fallos = 0;
  g_msg_aviso = false;
  g_msg = T::T("No se pudo empezar el combate.", "The fight could not start.");
  g_msg_t = g_ahora;
  g_msg_icono = -1;
  return true;
}

// Cabeza de B2 (CMN 1196) del luchador `id_b3` de B3 (el primer ID de B2 que le corresponde); nada si no hay.
// DS23: se saltan los personajes que solo son de B2 (SoloB2), para que el donante (p.ej. Zarbon -> 38) no le preste
// su cara a Cooler.
ImTextureID CabezaDeB3(int id_b3) {
  for (int c = 0; c < kB2Personajes; ++c)
    if (!SoloB2(c) && B2aB3(c) == id_b3) return CabezaB2(c);
  return ImTextureID{};
}

// P3 7/11: ficha de B2 (indice de personaje) que corresponde a un ID de B3; -1 si no hay. Para el IK de suelo por personaje.
int FichaDeB3(int id_b3) {
  // 7/11 revision: B3 32 es el Dr. Gero; la ficha 19 (Androide 19, sin B3) tambien apunta a 32 en kB2aB3 y saldria primero.
  if (id_b3 == 32) return 25;
  for (int c = 0; c < kB2Personajes; ++c)
    if (!SoloB2(c) && B2aB3(c) == id_b3) return c;
  return -1;
}

// ---- API (pasarela_misiones.cpp, con su g_mu) ----
bool Disponible() {
  // una vez encontrada, se queda; mientras falte se vuelve a mirar cada 2 s (el jugador la puede elegir con el juego
  // abierto: ElegirIsoPs2)
  static std::atomic<bool> hay{false};
  static std::atomic<int64_t> visto{-1000000};
  if (hay) return true;
  const int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                         std::chrono::steady_clock::now().time_since_epoch()).count();
  if (ms - visto.load() < 2000) return false;
  visto = ms;
  hay = !BuscarJuego("budokai 2").empty();
  return hay;
}

// M1 (mod opcional b2.video_mundo_dragon): el video de entrada al Mundo Dragon. El original lanza
// /USR/MOVIE_EU.SFD al abrir el tablero (FUN_002a47a0 lo reproduce con FUN_001461f0(.., 0x3a3770, 1), b2.c:246837;
// se salta con START, mascara 0x8 en FUN_002a46f0, b2.c:246769-246777). Una vez por sesion. El fichero sale de la
// copia del jugador (carpeta o .iso: opcional::ArchivoDeJuegoPs2 extrae de la ISO a la cache). A/START lo saltan
// (lo lee el reproductor, video_sfd.h).
void VideoMundoDragon() {
  if (!dbz3::opcional::Activo("b2.video_mundo_dragon")) return;
  static bool hecho = false;
  if (hecho) return;
  const std::string ruta = dbz3::opcional::Texto("b2.video_mundo_dragon", "ruta_iso", "USR/MOVIE_EU.SFD");
  const std::filesystem::path p = dbz3::opcional::ArchivoDeJuegoPs2("b2", ruta);
  if (p.empty()) return;   // sin copia de B2 (o sin el fichero): no se da por hecho (se reintenta al reentrar)
  hecho = true;
  const bool ok = dbz3::video::Reproducir(p);
  REXLOG_INFO("dbz3 tablero b2: video de entrada (mod b2.video_mundo_dragon): {} ({})", ruta,
              ok ? "reproduciendo" : "no se pudo abrir");
}

void Entrar() {
  std::lock_guard<std::mutex> lk(g_escena_mu);
  if (PruebaSeleccionIV()) {
    B2RngSemilla(0x87654321u);
    REXLOG_INFO("dbz3 tablero b2: B2-03 fase 4 sin progreso persistente");
  }
  // B2 guarda el deseo al concederlo. Si se salio sin guardar B3, Shenron
  // ya no lo ofrece y puede faltar la Potara en la partida nativa.
  constexpr int kVegetto = 7;
  if (LeerProgreso("tablero_b2_dw" + std::to_string(DeseoBandera(kVegetto)), 0) == 1 && DeseoB3(kVegetto) == 192)
    DarCapsulaB3(192, true);
  const int guardada = LeerProgreso("tablero_b2_fase", 0);
  const bool terminada = guardada == kFaseB2Terminada;
  g_bolas = LeerProgreso("tablero_b2_bolas", 0);
  const int fase = terminada ? 0 : std::clamp(guardada, 0, kFases - 1);
  // R21 FLUJO: equivalente nativo del par escena 5 / escena 6-dato-3 (b2.c:194003 / :194009).
  // No se crea ninguna pantalla nueva: el original no tiene selector de fase ni de dificultad.
  // DBZ3_TEST_MISIONES=...,desde=N es un hook de PRUEBA, no una pantalla del juego.
  const bool continuar = HayPartidaB2();
  REXLOG_INFO("dbz3 tablero b2: entrada al Mundo Dragon: {} (fase {}, bolas {:#x})",
              continuar ? "continuar partida (escena 6, dato 3)" : "partida nueva (escena 5)", fase + 1, g_bolas);
  if (terminada) GuardarProgresoBatch({{"tablero_b2_fase", 0}, {"tablero_b2_partida", 1}});
  else if (!continuar) MarcarPartidaB2();
  // EU 0x23B290 FUN_0023b290 (desde FUN_00238870): al entrar en el Mundo Dragon la camara vuelve a (0,0)
  g_cam_x = g_cam_y = 0;
  if (g_luchando) {   // se salio desde la tarjeta del combate
    g_luchando = false;
    g_pend_j = g_pend_r = g_pend_mov = -1;
  }
  // R20 dsFLUIDEZ_1 (RENDIMIENTO §3.4 R10): si el jugador cambio la copia de B2 desde la ultima visita (aqui es donde
  // puede hacerlo: salir al hub, elegir otra ISO y volver), las caches de #SPX/texturas de la anterior no valen.
  // Se mira al ENTRAR, no por cuadro: BuscarJuego recorre ps2_games.
  ComprobarFuenteB2();
  if (!terminada && g_estado == kJuego && g_d.fase == fase) return;   // sigue la partida de esta sesion
  if (Cargar(fase)) Preparar();
  if (std::getenv("DBZ3_TEST_B2_DESEO") && !std::getenv("DBZ3_TEST_B2_CIERRE") &&
      !std::getenv("DBZ3_TEST_B2_EVENTO") && !g_trad_reanudada) {   // PRUEBA: directo a deseos salvo cierre/evento o partida reanudada
    g_estado = kDeseo;
    g_deseo = 0;
    g_shen = 0;
    SortearDeseos();
  }
  VideoMundoDragon();   // M1 (mod opcional b2.video_mundo_dragon), una vez por sesion
}

std::atomic<bool> g_iris_pend{false};   // S1-F01.2: el iris de la Bola al volver del combate (lo dibuja DibIris)
void ResultadoResto(int pj, int pr, int mv, int ganador, int vida);
// EU 0x27A010 (sin descompilar; la llama el fundido 0x2382A0 al volver del combate): -1 barra y, si la pieza tiene +6 & 0x100
// (aturdida) y aun le quedan, otra -1. FUN_00279FD0 es la trampa tipo 6, no el combate (R22_B2_ATURDIDO.md).
static constexpr bool kAturdidoDos = true;
void Resultado(int ganador, int vida) {
  std::lock_guard<std::mutex> lk(g_escena_mu);
  if (dbz3::iwtrad::ActivoB2()) {
    if (!dbz3::iwtrad::ResultadoTableroB2(ganador, vida))
      REXLOG_WARN("dbz3 b2trad: resultado sin combate original pendiente (ganador {})", ganador);
    g_luchando = false;
    g_pend_j = g_pend_r = g_pend_mov = -1;
    return;
  }
  g_iris_pend = true;   // S1-F01.2 (B2: FUN_0024A080(0xB, 0x2382A0) al volver del combate)
  // EU 0x23B290 FUN_0023b290: la rama de vuelta del combate de FUN_00238870 vuelve a poner la camara en (0,0)
  g_cam_x = g_cam_y = 0;
  g_2contacto = -1;
  g_luchando = false;
  const int pj = g_pend_j, pr = g_pend_r, mv = g_pend_mov;
  // EU 0x2360B0 FUN_002360b0 estado 2: la pieza que entro a luchar (hueco 1) vuelve al centro andando (0x278400 ->
  // 0x2778F0); no se le quita el recorte de 60 px hasta que EmpezarVuelta lo usa como punto de partida.
  for (Ficha& f : g_f) {
    if (int(&f - g_f.data()) == mv) continue;
    f.corta = 0;
  }
  g_pend_j = g_pend_r = g_pend_mov = -1;
  // R20 dsFLUIDEZ_3: cotas tambien por arriba (los indices vienen de dentro, pero un contrato roto era UB)
  const bool pj_ok = pj >= 0 && pj < int(g_f.size()), pr_ok = pr >= 0 && pr < int(g_f.size());
  if (pj_ok && pj != mv) g_f[size_t(pj)].punto = 0;   // vuelve a su casilla (andaba hasta el rival)
  if (pj_ok && pr_ok && ganador >= 0) {
    const Ficha &fj = g_f[size_t(pj)], &fr = g_f[size_t(pr)];
    RankContar(ganador == 0 ? fj : fr, true);
    RankContar(ganador == 0 ? fr : fj, false);
    // R20 C1: el codigo T5 depende de QUIEN GANA, no de la fase ni de la pieza elegida. En TODO combate del
    // tablero el jugador es el lado 1 (out[0] = pj), asi que ganador==0 = gana el jugador, tanto atacando como
    // defendiendo (turno rival, FUN_00235410 b2.c:188857-188879; turno jugador, FUN_002360B0 b2.c:189292-189314).
    // 1 = gana el jugador sin baja, 4 = gana y el rival queda fuera; 2 = gana el rival sin baja, 3 = gana y la
    // ficha del jugador queda fuera (FUN_0027A0D0). Antes se invertia solo en IV/IX, asi que una victoria
    // defensiva en I-III/V-VIII abria el guion de derrota (302) y "Goku gana pero esta elegido Gohan" daba 3.
    const bool gana_jugador = ganador == 0;
    if (g_b2_pal) {
      const int gana = gana_jugador ? pj : pr;
      Ficha& vencedor = g_f[size_t(gana)];
      PonerPose(vencedor, 3, 3);
      if (vencedor.c == kGoku) g_recarga_combate = {gana};
    }
    const int quita_r = kAturdidoDos && !fr.fuera && fr.nube ? 2 : 1;
    const int quita_j = kAturdidoDos && !fj.fuera && fj.nube ? 2 : 1;
    SucesosDeCombate(gana_jugador, gana_jugador ? fr.barras - quita_r <= 0 : fj.barras - quita_j <= 0);
  }
  if (!pj_ok || !pr_ok || ganador < 0) return FinDeAccion();
  if (HilosOcupados() || g_b2_pal) {
    // 0x249cb0 ejecuta 0x2382a0 solo al abrirse el iris por completo.
    // 0x235410 / 0x2360b0 esperan ese aviso y el eventual guion T5
    // antes de poner la caida y su sonido (0x277bb0).
    g_res = {true, pj, pr, mv, ganador, vida};
    if (g_b2_pal) PonerPose(g_f[size_t(ganador == 0 ? pr : pj)], 5, 6);
    REXLOG_INFO("dbz3 tablero b2: B2-P05: la reaccion del perdedor espera al iris y al guion T5");
    return;
  }
  ResultadoResto(pj, pr, mv, ganador, vida);
}
// EU 0x2360B0 FUN_002360b0 estados 1-3: reaccion del perdedor (FUN_00277BB0), fuera del tablero / Goku sin vidas y la vuelta.
void ResultadoResto(int pj, int pr, int mv, int ganador, int vida) {
  Ficha &j = g_f[size_t(pj)], &r = g_f[size_t(pr)];
  // Capturar la pose previa antes de que ambos vuelvan a reposo.
  // El contacto ya puso 0xB en las dos: el aturdido es la marca aparte (+6 & 0x100), que el ganador conserva (0x2781B0).
  const bool j_aturdida_antes = !j.fuera && j.nube;
  const bool r_aturdida_antes = !r.fuera && r.nube;
  // AUDIO: FUN_00277bb0, canal 3: sin vidas 0x14 Goku / 9 resto; con vidas 8.
  auto voz_perdedor = [](const Ficha& f) {
    if (!REXCVAR_GET(dbz3_b2_audio_fiel) || f.fuera) return;
    SonidoCanal3(SinBarras(f) ? (f.c == kGoku ? 0x14 : 9) : 8);
    REXLOG_INFO("dbz3 tablero b2: audio perdedor {}: canal 3 id {} (FUN_00277bb0)",
                Nombre(f), SinBarras(f) ? (f.c == kGoku ? 0x14 : 9) : 8);
    PulB2Log(8, "sonido del perdedor tras el combate: 0x14 Goku / 9 sin vidas, 8 con vidas (FUN_00277bb0)");
  };
  PonerPose(j, -1, 0);   // el ganador vuelve a reposo
  PonerPose(r, -1, 0);
  REXLOG_INFO("dbz3 tablero b2: combate {} contra {}: gana {}, vida {}", Nombre(j), Nombre(r), ganador == 0 ? "el jugador" : "el rival", vida);
  if (ganador == 0) {
    j.vida = vida > 0 && vida < j.vida_max ? vida : 0;
    const int r_antes = r.barras;
    r.barras = std::max(0, r.barras - (kAturdidoDos && r_aturdida_antes ? 2 : 1));   // EU 0x27A010
    REXLOG_INFO("dbz3 tablero b2: barras de {}: {} -> {} (aturdida {}, EU 0x27A010)", Nombre(r), r_antes, r.barras,
                r_aturdida_antes ? 1 : 0);
    voz_perdedor(r);
    // EU 0x277BB0 FUN_00277bb0 (reaccion del perdedor: sin vidas -> KO; con vidas -> golpeado)
    if (SinBarras(r)) {
      // EU 0x277BB0 FUN_00277bb0 (perdedor sin vidas: +0 = 8 y animacion 4; tabla 0x379010 -> clip 7)
      PonerPose(r, 4, 0x08);
      r.fuera = true;
      Aviso(Nombre(r) + T::T(" ha caído.", " is down."));
    } else {
      // EU 0x277BB0 FUN_00277bb0 (perdedor con vidas: +0 = 7 y animacion 5; tabla 0x379010 -> clip 8)
      PonerPose(r, 5, 0x07);
      r.nube = true;   // FUN_002757C0 (pose 9 de la derrota con barras): +6 |= 0x100
      REXLOG_INFO("dbz3 tablero b2: aturdido: {} se queda con {} barras y nube (pose 7, FUN_00277bb0 b2.c:222492)",
                  Nombre(r), r.barras);
      if (kAturdidoDos && r_aturdida_antes)
        Aviso(Nombre(r) + T::T(" pierde dos barras y sigue sin moverse.", " loses two bars and is stunned."), 4);
      else
        Aviso(Nombre(r) + T::T(" pierde una barra.", " loses a bar."), 4);
    }
  } else {   // Regla del tablero: una derrota quita una barra a la ficha propia; si sobrevive, vuelve con vida llena.
    if (j.c == kGoku && j.bando == 4) {   // FUN_00277BB0: la pieza que pierde, golpeada o derribada
      g_goku_reac_t = g_ahora;
      g_goku_reac_ko = j.barras - (kAturdidoDos && j_aturdida_antes ? 2 : 1) <= 0;
    }
    j.vida = 0;
    const int j_antes = j.barras;
    j.barras = std::max(0, j.barras - (kAturdidoDos && j_aturdida_antes ? 2 : 1));   // EU 0x27A010
    REXLOG_INFO("dbz3 tablero b2: barras de {}: {} -> {} (aturdida {}, EU 0x27A010)", Nombre(j), j_antes, j.barras,
                j_aturdida_antes ? 1 : 0);
    voz_perdedor(j);
    if (SinBarras(j)) {
      // EU 0x277BB0 FUN_00277bb0 (perdedor sin vidas: +0 = 8 y animacion 4)
      PonerPose(j, 4, 0x08);
      j.fuera = true;
      // EU 0x27A7B0 FUN_0027a7b0 (la pieza 1, Goku, sin vidas: cRam0069b7c5 == 0)
      bool queda = false;
      for (const Ficha& f : g_f) queda |= Activa(f) && f.jugador && f.c == kGoku;
      if (!queda) {
        g_estado = kPerdida;
        g_cierre_esc = CierreEscena::kEscena10Dato0;
        g_cierre_paso = 0;
        // DS131: la derrota cierra la fase. CorrerHilos solo corre en kJuego, asi que el guion de derrota que abrio
        // SucesosDeCombate (script 302) se quedaba en g_hilos para siempre: HilosOcupados() bloqueaba el reintento
        // automatico y la prueba se quedaba 10 min en GAME OVER. El original no deja la tarea del combate viva.
        g_hilos.clear();
        g_espera_x = false;
        BorrarEstadoFase();   // derrota: el reintento empieza la fase de cero
        REXLOG_INFO("dbz3 tablero b2: fase {} perdida", g_d.fase + 1);
        return Aviso(T::T("Goku ha caído.", "Goku is down."));
      }
      Aviso(Nombre(j) + T::T(" queda fuera del tablero.", " is out of the board."));
    } else {
      // EU 0x277BB0 FUN_00277bb0 (perdedor con vidas: +0 = 7 y animacion 5; tabla 0x379010 -> clip 8)
      PonerPose(j, 5, 0x07);
      j.nube = true;   // FUN_002757C0 (pose 9 de la derrota con barras): +6 |= 0x100
      REXLOG_INFO("dbz3 tablero b2: aturdido: {} se queda con {} barras y nube (pose 7, FUN_00277bb0 b2.c:222492)",
                  Nombre(j), j.barras);
      if (kAturdidoDos && j_aturdida_antes)
        Aviso(Nombre(j) + T::T(" pierde dos barras y sigue sin moverse.", " loses two bars and is stunned."), 15);
      else
        Aviso(Nombre(j) + T::T(" pierde una barra.", " loses a bar."), 15);
    }
  }
  if (g_sel >= 0 && !Activa(g_f[size_t(g_sel)])) SiguienteSel();
  // PRUEBA dirigida: preparar un destino lleno antes de la recolocacion real, sin sustituirla.
  // Solo por env y una vez: dos aliados ya activos, nunca crear fichas ni un tercer hueco.
  static bool tope_vuelta_probado = false;
  if (!tope_vuelta_probado && std::getenv("DBZ3_TEST_B2_TOPE_VUELTA") && mv == pj && Activa(j)) {
    int aliados[2] = {-1, -1}, cuantos = 0;
    for (size_t i = 0; i < g_f.size() && cuantos < 2; ++i)
      if (int(i) != pj && Activa(g_f[i]) && g_f[i].rival == j.rival) aliados[cuantos++] = int(i);
    if (cuantos == 2 && j.casilla != r.casilla) {
      for (int i : aliados) {
        g_f[size_t(i)].casilla = r.casilla;
        g_f[size_t(i)].desde = r.casilla;
        g_f[size_t(i)].punto = g_f[size_t(i)].corta = 0;
      }
      RecalcularSlots();
      VolcarEstado("prueba_tope_destino_lleno");
      REXLOG_INFO("dbz3 tablero b2: prueba TOPE_NODO: destino {} lleno con piezas {} y {} antes de volver {}",
                  r.casilla, g_f[size_t(aliados[0])].n, g_f[size_t(aliados[1])].n, j.n);
    } else {
      REXLOG_WARN("dbz3 tablero b2: prueba TOPE_NODO: no se pudo preparar destino lleno (aliados {}, origen {}, destino {})",
                  cuantos, j.casilla, r.casilla);
    }
    tope_vuelta_probado = true;
  }
  // 0x278C20: si el atacante pierde y conserva vidas, retrocede a su origen.
  // Al atacar desde otra casilla, Mover conservo el origen y avanzo al punto 65.
  if (mv >= 0 && mv < int(g_f.size()) && Activa(g_f[size_t(mv)])) {
    Ficha& m = g_f[size_t(mv)];
    const bool retrocede = g_b2_pal && m.anim_estado == 7 && m.punto == 2 && m.punto_orden == 65;
    if (mv == pj && pr >= 0 && !retrocede) {
      const int destino = g_f[size_t(pr)].casilla;
      const int libre = CasillaLibreCercana(m, destino);
      m.desde = m.casilla;
      // Si el tablero no tiene sitio, conservar el origen: nunca caer a un destino ya lleno.
      if (libre >= 0) m.casilla = libre;
      if (m.casilla != destino)
        REXLOG_INFO("dbz3 tablero b2: vuelta de combate: {} recolocado de {} a {} (tope de 2 por nodo)",
                    Nombre(m), destino, m.casilla);
    }
    g_ult_mov = mv;
    RecalcularSlots();
    VolcarEstado("vuelta_tope_nodo");
  } else if (mv >= 0 && mv < int(g_f.size()) && g_f[size_t(mv)].c == kSaibaman) {
    g_f[size_t(mv)].corta = 0;
    g_f[size_t(mv)].punto = 0;
  }   // las demas caen donde lucharon: ActualizarPoses las suelta al acabar el clip
  // EU 0x278320 FUN_00278320: segundo rival en la casilla del ganador (hueco 0/2; el 1 no cuenta) si el ganador es la
  // pieza elegida: nuevo contacto al acabar la vuelta (0x2360B0 estado 3). El que acaba de luchar esta en el 1, no cuenta.
  g_2contacto = -1;
  if (ganador == 0 && g_estado == kJuego && g_sel == pj && Activa(g_f[size_t(pj)])) {
    // Se excluye al que acaba de luchar (pr) aunque su hueco sea el 0: el segundo contacto es con OTRO rival de la casilla.
    int segundo = -1;
    for (size_t i = 0; i < g_f.size(); ++i) {
      const Ficha& f = g_f[i];
      if (int(i) == pr || !Activa(f) || !f.rival || f.casilla != g_f[size_t(pj)].casilla) continue;
      if (f.slot == 0) {
        segundo = int(i);
        break;
      }
      if (segundo < 0) segundo = int(i);
    }
    if (segundo >= 0) {
      g_2contacto = segundo;
      REXLOG_INFO("dbz3 tablero b2: segundo rival en la casilla {}: {} (0x278320)", g_f[size_t(pj)].casilla,
                  Nombre(g_f[size_t(segundo)]));
    }
  }
  if (mv >= 0 && mv < int(g_f.size()) && Activa(g_f[size_t(mv)]))
    g_vuelta_pend = mv;   // el paso empieza al volver al tablero, con g_ahora al dia y tras el guion T5
  if (g_vuelta_pend >= 0 || g_2contacto >= 0) return;   // el turno sigue en DibujarTablero (vuelta) o en ActualizarVuelta
  FinDeAccion();
}

// En HD paginar por frases completas. Medir tambien los botones y conservar
// la escala PAL salvo si una sola frase supera el hueco junto al marcador.
template<class Medir, class Pintar>
void PaginasAyudaHD(ImDrawList* dl, const Lienzo& L, float ventana, bool marcador, float t,
                    int n, Medir medir, Pintar pintar) {
  const float s = L.s;
  const float margen = std::max(16.f * s, ventana * .03f);
  const float izq = marcador ? std::max(margen, L.P(272, 0).x) : margen;
  const float der = ventana - margen;
  const float disponible = der - izq - 40.f * s;
  constexpr int maxFrases = 8;   // kDest es la mascara mas larga.
  if (s <= 0 || disponible <= 0 || n <= 0 || n > maxFrases) return;
  const float hueco = 24.f * s;
  float anchos[maxFrases], largos[maxFrases]{};
  int inicios[maxFrases + 1]{}, paginas = 1;
  for (int i = 0; i < n; ++i) {
    anchos[i] = medir(i);
    if (i && largos[paginas - 1] + hueco + anchos[i] > disponible) {
      inicios[paginas++] = i;
    } else if (i) {
      largos[paginas - 1] += hueco;
    }
    largos[paginas - 1] += anchos[i];
  }
  inicios[paginas] = n;
  const int activa = int(std::fmod(t / 4.f, float(paginas)));
  const float ancho = largos[activa];
  const float escala = ancho > disponible ? disponible / ancho : 1.f;
  const float cx = (izq + der) * .5f, cy = L.P(0, 408).y;
  const float y0 = cy - 19.f * s, y1 = cy + 19.f * s;
  // Cinta de tinta con remates oblicuos y filete naranja de los menus B3.
  const ImU32 tinta = IM_COL32(15, 21, 43, 211), oro = IM_COL32(255, 183, 54, 255);
  dl->AddQuadFilled({izq + 12*s, y0}, {der, y0}, {der - 12*s, y1}, {izq, y1}, tinta);
  dl->AddQuadFilled({izq + 12*s, y0}, {izq + 16*s, y0}, {izq + 4*s, y1}, {izq, y1}, oro);
  dl->AddQuadFilled({der - 4*s, y0}, {der, y0}, {der - 12*s, y1}, {der - 16*s, y1}, oro);
  const float paso = 18.f * s;
  for (int i = 0; i < paginas; ++i) {
    const float x = cx + (i - paginas * .5f) * paso;
    dl->AddRectFilled({x + s, y1 - 2*s}, {x + paso - s, y1},
                      i == activa ? oro : IM_COL32(255, 255, 255, 85));
  }
  float x = cx - ancho * escala * .5f;
  for (int i = inicios[activa]; i < inicios[activa + 1]; ++i) {
    pintar(i, x, cy, escala);
    x += (anchos[i] + hueco) * escala;
  }
}

// s9b: la ayuda de abajo del tablero del original (medida en PCSX2, savestates 3 y 4 de la fase I): una banda oscura y
// difuminada de ~24 px de alto (y 394-417 del lienzo de 448) a todo el ancho, con las frases en blanco que pasan de derecha a
// izquierda sin parar (~72 px/s = 1,2 px por cuadro; medido: 125 px en 1,7 s) y su boton delante. Cambia con el modo: elegir
// ficha o elegir casilla destino. El marcador de madera ("DRAGON WORLD") la tapa por la izquierda cuando esta puesto.
void AyudaMarquesina(ImDrawList* dl, const S::Area& a, float t, uint16_t pressed) {
  const Lienzo L = LienzoDe(a);
  const bool destino = g_dest > 0;
  const auto pantalla = ImGui::GetIO().DisplaySize;
  // DibHud mantiene la madera durante la salida (#2) incluso sin radar.
  const bool hd = REXCVAR_GET(dbz3_tablero_hd) ||
                  (REXCVAR_GET(dbz3_b2_ayuda_paginada) && pantalla.y > 0 && pantalla.x > pantalla.y * 1.5f);
  const bool marcador = hd && (!g_hud_oculto || g_d.hud_ama.size() <= 89 || g_thud.size() <= 23 ||
      (t - g_hud_t) * 60.f / Lento() < (REXCVAR_GET(dbz3_b2_fx_nativo) ? std::max(1.f, g_d.hud_ama[2].dur) : 15.f));
  // FUN_002A7DB0 reinicia offset y espera al cambiar la máscara; al reaparecer
  // tras una escena vuelve a entrar. La fase de la marquesina no depende del
  // arranque del exe ni de cuánto se haya tardado en elegir aliados (las 9 fases).
  static float ayuda_desde = 0, ultimo = -1;
  static bool anterior = false;
  if (ultimo < 0 || t < ultimo || t - ultimo > 0.25f || destino != anterior) {
    ayuda_desde = t;
    anterior = destino;
    if (std::getenv("DBZ3_TEST_B2_PANEL_LOG"))
      REXLOG_INFO("dbz3 tablero b2: ayuda fase {} mascara {} reloj local {:.3f}", g_d.fase + 1, destino ? "destino" : "ficha", t);
  }
  // Retirar solo la ayuda en reposo. El reloj de las paginas sigue
  // corriendo, para que al pulsar no se vuelva siempre a la primera.
  static float actividad = 0;
  if (ayuda_desde == t || pressed || (g_mantenidos_ok && g_mantenidos)) actividad = t;
  ultimo = t;
  if (!destino && t - actividad >= 4.f) return;
  t = std::max(0.0f, t - ayuda_desde);
  // Indices de DATA_<idioma> 1145 (una tira por frase del original; orden de las mascaras de ayuda del tablero).
  // PINE (IV/VI/IX/II) y FUN_00237990: máscara 0x4101A400.
  // El índice 14 está vacío: la lista antigua provocaba siempre el fallback.
  static const int kSel[6] = {10, 13, 15, 16, 24, 30};
  // FUN_00236EA0: 0x12091A200, incluida la octava tira Cancel (32).
  // La letra es la de la tira nativa (en su idioma); el boton de PS2 dibujado delante se cambia por el real.
  // Al elegir destino el port vuelve atras con B y no tiene "quedarse quieto" (20).
  static const int kDest[7] = {9, 13, 15, 16, 23, 29, 32};
  const int* nativas = destino ? kDest : kSel;
  const int nnat = destino ? 7 : 6;
  const float ventana = pantalla.x;
  // I01 (studies 4): la banda va del borde izquierdo al derecho de la pantalla del original (640), no de la
  // ventana: en 16:9 el texto asomaba fuera del area 4:3 (a la izquierda del marcador).
  const float xl = (!g_hud_oculto && g_radar) ? L.P(272, 0).x : L.P(0, 0).x;
  const float xr = L.P(640, 0).x;
  if (DibAyudaTiras(dl, L, t, nativas, nnat, false)) {
    if (PruebaSeleccionIV() && !destino) g_toma_iv.banda = ImGui::GetFrameCount();
    if (hd) {
      PaginasAyudaHD(dl, L, ventana, marcador, t, nnat,
          [&](int i) { return AyudaConBoton(nullptr, nativas[i], 0, 0, L.s); },
          [&](int i, float x, float cy, float escala) { AyudaConBoton(dl, nativas[i], x, cy, L.s * escala); });
      return;
    }
    // La banda es la del port (medida); las frases ya son las tiras nativas de 1145, no fuente.
    const float y0 = 392.0f, y1 = 424.0f, h = 34.0f * L.s * L.k;
    const float ya = L.P(0, y0).y, yb = L.P(0, y1).y, borde = 3.0f * L.s * L.k;
    dl->PushClipRect(ImVec2(xl, ya - h), ImVec2(xr, yb + h), true);
    dl->AddRectFilledMultiColor(ImVec2(xl, ya - borde), ImVec2(xr, ya + borde), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 96), IM_COL32(0, 0, 0, 96));
    dl->AddRectFilled(ImVec2(xl, ya + borde), ImVec2(xr, yb - borde), IM_COL32(0, 0, 0, 96));
    dl->AddRectFilledMultiColor(ImVec2(xl, yb - borde), ImVec2(xr, yb + borde), IM_COL32(0, 0, 0, 96), IM_COL32(0, 0, 0, 96), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
    DibAyudaTiras(dl, L, t, nativas, nnat, true);
    dl->PopClipRect();
    return;
  }
  struct Frase {
    const char* boton;
    std::string texto;
  };
  // A2c: las frases del original (capturas): paso 1 "Select a Play Character / L1 button : Dragon Radar on/off / R1 button : Set up
  // Skills / R2 button : Display Status / START : Menu"; paso 2 "Select the Map Point Where You are Going" y las mismas, mas
  // "(O) No Activity but Standing by", "([]) Search Map Points", "(X) Final Selection on the Map Point where You are Going".
  std::vector<Frase> frases =
      destino ? std::vector<Frase>{{"PAD", T::T("Elegir la casilla a la que ir", "Select the Map Point Where You are Going")},
                                   {"LB", T::T("Radar del Dragón sí/no", "Dragon Radar on/off")},
                                   {"RB", T::T("Preparar habilidades", "Set up Skills")},
                                   {"RT", T::T("Ver estado", "Display Status")},
                                   {"B", T::T("Quedarse quieto", "No Activity but Standing by")},
                                   {"X", T::T("Buscar en la casilla", "Search Map Points")},
                                   {"A", T::T("Ir a la casilla elegida", "Final Selection on the Map Point where You are Going")}}
              : std::vector<Frase>{{"PAD", T::T("Elegir ficha", "Select a Play Character")},
                                   {"LB", T::T("Radar del Dragón sí/no", "Dragon Radar on/off")},
                                   {"RB", T::T("Preparar habilidades", "Set up Skills")},
                                   {"RT", T::T("Ver estado", "Display Status")},
                                   {"START", T::T("Menú", "Menu")},
                                   {"A", T::T("Elegir la ficha", "Final Selection on a Play Character")}};
  const float y0 = 394.0f, y1 = 418.0f, h = 20.0f * L.s * L.k;
  ImFont* fuente = ImGui::GetFont();
  const float tam = 18.0f * L.s * L.k;
  if (hd) {
    PaginasAyudaHD(dl, L, ventana, marcador, t, int(frases.size()),
        [&](int i) {
          const Frase& f = frases[i];
          return fuente->CalcTextSizeA(tam, FLT_MAX, 0, f.texto.c_str()).x +
                 (f.boton[0] ? S::Glyph(nullptr, f.boton, ImVec2(), h) + 4.f * L.s : 0.f);
        },
        [&](int i, float x, float cy, float escala) {
          const Frase& f = frases[i];
          if (f.boton[0]) x += S::Glyph(dl, f.boton, {x, cy}, h * escala) + 4.f * L.s * escala;
          dl->AddText(fuente, tam * escala, {x, cy - tam * escala * .5f}, IM_COL32_WHITE, f.texto.c_str());
        });
    return;
  }
  // banda: 3 franjas (borde de arriba, centro, borde de abajo) para el difuminado
  const float ya = L.P(0, y0).y, yb = L.P(0, y1).y, borde = 3.0f * L.s * L.k;
  // 25/10 (clip del tablero B2, revisado por Opus: el texto de la marquesina salia cortado por la mitad de abajo; la fuente
  // dibuja las letras mas abajo que el centro de su caja): el recorte solo limita a los lados, no por arriba ni por abajo
  dl->PushClipRect(ImVec2(xl, ya - h), ImVec2(xr, yb + h), true);
  dl->AddRectFilledMultiColor(ImVec2(xl, ya - borde), ImVec2(xr, ya + borde), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 96), IM_COL32(0, 0, 0, 96));
  dl->AddRectFilled(ImVec2(xl, ya + borde), ImVec2(xr, yb - borde), IM_COL32(0, 0, 0, 96));
  dl->AddRectFilledMultiColor(ImVec2(xl, yb - borde), ImVec2(xr, yb + borde), IM_COL32(0, 0, 0, 96), IM_COL32(0, 0, 0, 96), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
  // largo de una vuelta
  const float hueco = 70.0f * L.s;
  std::vector<float> ancho;
  float total = 0;
  for (const Frase& f : frases) {
    float w = fuente->CalcTextSizeA(tam, FLT_MAX, 0, f.texto.c_str()).x;
    if (f.boton[0]) w += S::Glyph(nullptr, f.boton, ImVec2(), h) + 4.0f * L.s;
    ancho.push_back(w);
    total += w + hueco;
  }
  const float vel = 72.0f * L.s;
  const float visible = xr - xl;
  const float desde = xr - std::fmod(t * vel, total + visible);
  const float cy = L.P(0, (y0 + y1) * 0.5f).y;
  for (int vuelta = 0; vuelta < 2; ++vuelta) {
    float x = desde + float(vuelta) * (total + visible);
    for (size_t i = 0; i < frases.size(); ++i) {
      const Frase& f = frases[i];
      float xt = x;
      if (x + ancho[i] > xl && x < xr) {
        if (f.boton[0]) xt += S::Glyph(dl, f.boton, ImVec2(x, cy), h) + 4.0f * L.s;
        const ImVec2 ts = fuente->CalcTextSizeA(tam, FLT_MAX, 0, f.texto.c_str());
        const ImVec2 pos(xt, cy - ts.y * 0.5f);
        dl->AddText(fuente, tam, ImVec2(pos.x + 1.2f * L.s, pos.y + 1.2f * L.s * L.k), IM_COL32(0, 0, 0, 200), f.texto.c_str());
        dl->AddText(fuente, tam, pos, IM_COL32(245, 245, 245, 255), f.texto.c_str());
      }
      x += ancho[i] + hueco;
    }
  }
  dl->PopClipRect();
}

// s9b: el menu del tablero (DWU_MMAIN, ELF 0x2A35F0) y su Si/No (DWU_YN*, 0x2A2C90), piezas del CMN 402. Sale de la funcion de
// dibujo para poder abrirse en CUALQUIER momento de la fase (guiones, ventanas, eleccion de aliados, fase enemiga, tarjeta del
// combate): antes solo se abria con el tablero libre y el jugador se quedaba sin poder salir. 1 = salir del modo.
// EU 0x2A35F0 FUN_002a35f0 (menu del tablero: Salir / Reiniciar Mundo Dragon) y EU 0x2A2C90 (Si/No)
// PUL-B2 (dbz3_b2_fx_nativo): color de una fila de DWU_MMAIN / DWU_YN (FUN_002a0750: imagen fija, color de la anim):
// 0x64 (100) al abrir; acabada la entrada (21 cuadros) la elegida 0x6A (106: 0,5 -> 1 en 5) y luego 0x65 (101: 1), la que se
// deja 0x69 (105: 1 -> 0,5 en 5) y luego 0x66 (102: 0,5), el resto 0x66.
struct FilasB2 {
  float abierto = -1, cambio = 0;
  int sel_ant = -1, sel_prev = -1;
  ImU32 Col(int i, int sel, float t, float c) {
    if (abierto != g_menu_t) abierto = g_menu_t, sel_ant = sel, sel_prev = -1, cambio = g_menu_t + 21.0f * Lento() / 60.0f;
    if (sel != sel_ant) sel_prev = sel_ant, sel_ant = sel, cambio = t;
    const float cc = (t - cambio) * 60.0f / Lento();
    const int an = c < 21 ? 100 : i == sel ? (cc < 6 ? 106 : 101) : i == sel_prev && cc < 6 ? 105 : 102;
    return TintB(IM_COL32_WHITE, g_d.hud_ama[size_t(an)], an == 100 ? c : an == 101 || an == 102 ? -1.0f : std::max(0.0f, cc));
  }
};
int MenuTablero(ImDrawList* dl, const S::Area& a, float t, uint16_t pressed) {
    const Lienzo L = LienzoDe(a);
    const float c = (t - g_menu_t) * 60.0f / Lento();
    const ImU32 apagado = IM_COL32(110, 110, 130, 255);
    // DWU_MMAIN (CMN 402): el original no oscurece el fondo al abrir este panel. Ver comparativa directa de fase I
    // (captura original antes/despues de Start, `capturas_luna/coord_b2_e3.png` y `luna17_e3_menu.png`).
    const bool fxm = REXCVAR_GET(dbz3_b2_fx_nativo) && g_d.hud_ama.size() > 118;   // PUL-B2
    const bool recursos = g_d.hud_ama.size() > 118;
    const auto dura_caja = [&](int an) { return recursos ? std::max(1.0f, g_d.hud_ama[size_t(an)].dur) : 0.0f; };
    const float entrada = std::max(dura_caja(g_menu == 2 ? 110 : 97), dura_caja(100));
    static float apertura = -1, cierre = -1;
    static bool activo = false;
    if (apertura != g_menu_t) { apertura = g_menu_t; cierre = -1; activo = false; }
    const float cc = (t - cierre) * 60.0f / Lento();
    const bool saliendo = cierre >= 0;
    if (fxm && g_menu == 2) {   // FUN_002a35f0 estado 3: el menu padre sigue dibujado debajo del Si/No.
      DibHudSp(dl, 98, L);
      for (int i = 0; i < 2; ++i)
        DibHudSp(dl, 106 + i, L, -1, TintB(IM_COL32_WHITE, g_d.hud_ama[i == g_menu_sel ? 101 : 102], 0));
    }
    if (saliendo) {
      DibHudSp(dl, g_menu == 2 ? 112 : 99, L, cc);
      if (fxm) {
        const int sel = g_menu == 2 ? g_yn_sel : g_menu_sel;
        for (int i = 0; i < 2; ++i)
          DibHudSp(dl, (g_menu == 2 ? 116 : 106) + i, L, -1,
                   TintB(IM_COL32_WHITE, g_d.hud_ama[i == sel ? 103 : 104], cc));
        if (g_menu == 2) DibHudSp(dl, 113 + g_menu_sel, L, -1, TintB(IM_COL32_WHITE, g_d.hud_ama[103], cc));
      }
    } else if (g_menu == 1 && c < dura_caja(97)) {   // FUN_00245c00 cuenta 11, incl. el cuadro 10.
      DibHudSp(dl, 97, L, c);
    } else if (g_menu == 2 && c < dura_caja(110)) {
      DibHudSp(dl, 110, L, c);
    } else if (g_menu == 1) {   // caja (98) con "Salir" (106) y "¿Reiniciar Mundo Dragon?" (107)
      DibHudSp(dl, 98, L);
      // PUL-B2 (dbz3_b2_fx_nativo): color de las filas como FUN_002a35f0 + FUN_002a0750 (imagen 0x6A+i, color de la anim):
      // entran con 0x64 (100: rgb 0,5, alfa 0 -> 1 entre 10 y 20); al acabar la elegida pasa a 0x6A (106: 0,5 -> 1 en 5
      // cuadros) y luego 0x65 (101: 1), la que se deja a 0x69 (105: 1 -> 0,5 en 5) y el resto a 0x66 (102: 0,5).
      // Sin el ajuste, el blanco / gris azulado (110,110,130) de antes.
      static FilasB2 menu;
      if (fxm) PulB2Log(4, "filas del menu del tablero con el rgb de las anims 100/106/101/105/102 del CMN 402 (FUN_002a35f0, FUN_002a0750)");
      for (int i = 0; i < 2; ++i) DibHudSp(dl, 106 + i, L, -1, fxm ? menu.Col(i, g_menu_sel, t, c) : i == g_menu_sel ? IM_COL32_WHITE : apagado);
    } else {   // caja (111), pregunta (113 + mensaje: salir / empezar de nuevo), "Si" (116), "No" (117) y la flecha (118)
      DibHudSp(dl, 111, L);
      // PUL-B2 (dbz3_b2_fx_nativo): FUN_002a2c90 crea la pregunta (imagen 0x71+mensaje) y "Si"/"No" (0x74/0x75) con 0x64 (100)
      // como las filas del menu; al acabar la pregunta y la elegida (+0x44, al abrir 1 = "No") pasan a 0x6A -> 0x65 y al
      // cambiar 0x69 / 0x6A. Mismo color que el menu (FilasB2).
      static FilasB2 sn;
      if (fxm) PulB2Log(6, "Si/No del menu del tablero con el rgb de las anims 100/106/101/105/102 del CMN 402 (FUN_002a2c90)");
      static FilasB2 pregunta;   // sin cambio de eleccion: 100 y luego 106 -> 101
      DibHudSp(dl, 113 + g_menu_sel, L, -1, fxm ? pregunta.Col(0, 0, t, c) : IM_COL32_WHITE);
      for (int i = 0; i < 2; ++i) DibHudSp(dl, 116 + i, L, -1, fxm ? sn.Col(i + 1, g_yn_sel + 1, t, c) : i == g_yn_sel ? IM_COL32_WHITE : apagado);
      // El original muestra la opcion activa por su iluminacion y no presenta una flecha separada en el panel DWU_YN
      // (confirmado en PCSX2/PINE, captura luna17_e3_confirm2.png con "No" activo y luna17_e3_confirm_yes.png con "Yes").
    }
    if (g_d.hud_ama.size() <= 118 || g_thud.size() < 1) {   // sin las piezas del CMN 402 (otra ISO): el menu en texto,
      // si no se abria invisible y el jugador no veia como salir
      const bool si_no = g_menu == 2;
      const char* op[2] = {si_no ? T::T("Sí", "Yes") : T::T("Salir", "Quit"),
                           si_no ? T::T("No", "No") : T::T("Reiniciar Mundo Dragón", "Restart Dragon World")};
      if (si_no) S::MenuText(dl, a.At(600, 360), 38 * a.s, g_menu_sel == 0 ? T::T("¿Salir del Mundo Dragón?", "Quit Dragon World?")
                                                                         : T::T("¿Empezar de nuevo?", "Start over?"), true, false);
      for (int i = 0; i < 2; ++i)
        S::MenuText(dl, a.At(600, 440 + 70 * i), 44 * a.s, op[i], i == (si_no ? g_yn_sel : g_menu_sel), i != (si_no ? g_yn_sel : g_menu_sel));
      // 845 y no 878: Dibujar() estira en vertical y las 30 ultimas unidades caen fuera de la ventana
      S::HelpLine(dl, a.At(600, 845), 38 * a.s, {{"A", T::T("Aceptar", "OK")}, {"Y", T::T("Volver", "Back")}});
    }
    // PUL-B2 (dbz3_b2_fx_nativo): sonidos de DWU_MMAIN (FUN_002a35f0) y DWU_YN (FUN_002a2c90), canal 0 del banco 142: abrir
    // 0x15, mover 2, "Si" 3, "No" y cancelar 5 (en el Si/No cancelar pide 0x16 y en el acto 5, que lo corta; al abrir el Si/No
    // el 3 de la X lo corta el 0x15). Sin el ajuste, en silencio como antes.
    const bool son = REXCVAR_GET(dbz3_b2_audio_fiel);
    static float son_abierto = -1;
    if (son && son_abierto != g_menu_t) {
      son_abierto = g_menu_t;
      SonidoCanal(0, 0x15);
      PulB2Log(7, "sonidos del menu del tablero y del Si/No: abrir 0x15, mover 2, Si 3, No/cancelar 5 (FUN_002a35f0, FUN_002a2c90)");
    }
    if (saliendo) {
      if (cc >= std::max(dura_caja(g_menu == 2 ? 112 : 99), dura_caja(103))) {
        g_menu = g_menu == 2 ? 1 : 0;
        cierre = -1;
        activo = g_menu == 1;
        if (std::getenv("DBZ3_TEST_B2PAN")) REXLOG_INFO("dbz3 tablero b2: pausa salida completa a {} cuadro {:.1f}", g_menu, cc);
      }
      return 0;
    }
    if (!activo) {
      if (c < entrada) {
        if (pressed && std::getenv("DBZ3_TEST_B2PAN"))
          REXLOG_INFO("dbz3 tablero b2: pausa {} entrada ignora {:#x} cuadro {:.1f}/{}", g_menu, pressed, c, entrada);
        return 0;
      }
      activo = true;
      if (std::getenv("DBZ3_TEST_B2PAN")) REXLOG_INFO("dbz3 tablero b2: pausa {} acepta mando cuadro {:.1f}", g_menu, c);
    }
    if (pressed & (kUp | kDown)) {
      (g_menu == 1 ? g_menu_sel : g_yn_sel) ^= 1;
      if (son) SonidoCanal(0, 2);
    } else if (pressed & kA) {
      if (son) SonidoCanal(0, g_menu == 2 && g_yn_sel == 1 ? 5 : 3);
      if (g_menu == 1) {
        g_menu = 2;
        g_yn_sel = 1;   // el original empieza en "No" (+0x44 = 1)
        g_menu_t = t;
      } else if (g_yn_sel == 1) {
        cierre = t;
        if (std::getenv("DBZ3_TEST_B2PAN")) REXLOG_INFO("dbz3 tablero b2: pausa Si/No inicia salida (No)");
      } else if (g_menu_sel == 0) {
        REXLOG_INFO("dbz3 tablero b2: menu: salir del Mundo Dragon");
        GuardarEstadoFase();   // R21 FLUJO: el snap de la accion en curso sobrevive a la salida (0x27D010)
        VolcarEstado("salir"); // J0: con DBZ3_TEST_B2_STATE deja el hito "salir" para comparar al reanudar
        g_menu = 0;
        return 1;
      } else {   // empezar de nuevo: el original borra la partida del Mundo Dragon (0x693A1C, 0x9C bytes)
        REXLOG_INFO("dbz3 tablero b2: menu: reiniciar el Mundo Dragon");
        g_menu = 0;
        g_bolas = 0;
        RankReset();
        GuardarProgreso("tablero_b2_bolas", 0);
        GuardarProgreso("tablero_b2_fase", 0);  GuardarBanderas(true);  BorrarEstadoFase();
        if (Cargar(0)) Preparar();
      }
    } else if (pressed & (kY | kStart | kB)) {
      if (son) SonidoCanal(0, 5);
      cierre = t;
      if (std::getenv("DBZ3_TEST_B2PAN")) REXLOG_INFO("dbz3 tablero b2: pausa {} inicia salida (cancelar)", g_menu);
    }
    return 0;
}

// 0 nada, 1 salir, 2 combate: out = {jugador, rival (IDs de B3), mapa de B3, vida que le queda al jugador, vida del
// rival (< 0 = solo la inicial), condicion de la casilla (1-5, ver T1)}.
bool IrisActivo(float t);   // S1-F01.2 (mas abajo, con DibIris)
void DibIris(ImDrawList* dl, const S::Area& a, float t);
bool g_iris_cierra = false;
void IrisCerrar(float t);   // S1-F01.1
bool IrisCerrado(float t);  // S1-F01.1
// R18: el tablero traducido avanza SOLO con la RAM del ELF. g_f es una vista para
// convertir los luchadores al combate HD y para el piloto, nunca otra simulacion.
int TableroOriginal(ImDrawList* dl, const S::Area& a, float t, bool auto_on, int out[14]) {
  g_hilos.clear(); g_mensajes.clear(); g_esc.abierta = false; g_elegir = 0; g_espera_x = false;
  DibTablero(dl, a, t, false);
  dbz3::iwtrad::EstadoTableroB2 s;
  if (!dbz3::iwtrad::LeerTableroB2(s)) return 0;
  const auto& p = s.partida;
  auto r16 = [](const uint8_t* q) { return int(int16_t(uint16_t(q[0]) | (uint16_t(q[1]) << 8))); };
  if (p.fase < kFases && p.fase != g_d.fase) {
    if (!Cargar(p.fase)) return 0;
    g_f = g_d.piezas; g_obj = g_d.objetos;
    REXLOG_INFO("dbz3 b2trad: retorno al tablero ORIGINAL de fase {}", p.fase + 1);
  }
  g_turno = p.turno; g_bolas = p.bolas;
  std::copy_n(p.banderas, 30, g_banderas.begin());
  g_sel = -1; g_jefe = -1;
  for (size_t i = 0; i < g_f.size(); ++i) {
    Ficha& f = g_f[i];
    if (f.n < 0 || f.n >= 32) continue;
    const uint8_t* q = p.piezas + f.n * 0x24;
    const int flags = r16(q + 6), estado = flags & 15;
    f.c = r16(q + 4); f.barras = q[1]; f.movs = f.acciones = q[2];
    f.movs_turno = f.acc_turno = q[3]; f.casilla = r16(q + 8); f.desde = r16(q + 10);
    f.slot = q[12]; f.fuera = estado == 0; f.oculta = estado == 1;
    f.jugador = (flags & 0xF0) == 0x10; f.rival = (flags & 0xF0) == 0x20;
    f.ataque = r16(q + 0x10); f.defensa = r16(q + 0x12); f.vida_b2 = r16(q + 0x14);
    f.ki_b2 = r16(q + 0x16); f.com_b2 = q[0x18]; f.forma_b2 = q[0x19]; f.traje_b2 = r16(q + 0x1A);
    f.vida_max = (int(q[0x1F]) + 1) * 1000;
    if (f.n == s.seleccion) g_sel = int(i);
    if (f.rival && !f.fuera && (g_jefe < 0 || f.barras > g_f[size_t(g_jefe)].barras)) g_jefe = int(i);
  }
  g_bolas_fase.clear();
  for (int b = 0; b < 3; ++b) {
    const int obj = p.bolas_fase[b * 2], numero = p.bolas_fase[b * 2 + 1];
    if (obj < int(g_d.objetos.size()) && numero > 0) g_bolas_fase.push_back({g_d.objetos[size_t(obj)].casilla, numero - 1});
  }
  static int victoria = 0;
  static uint64_t entrada_victoria = 0;
  if (entrada_victoria != p.entrada) {
    entrada_victoria = p.entrada;
    victoria = 0; // Una victoria de una partida anterior no debe ocultar la nueva.
  }
  // R18 dsB2_VINETA: el tablero del port ya no ejecuta sus guiones; el aviso de fin de guiones
  // (el que esperan las pruebas) sale del mismo umbral con el que el original da el mando.
  static uint64_t entrada_guiones = 0;
  static bool guiones_dichos = false;
  if (entrada_guiones != p.entrada) { entrada_guiones = p.entrada; guiones_dichos = false; }
  if (!s.combate && s.funcion == 0x237990 && s.paso >= 26 && p.turno > 0) {
    if (!guiones_dichos) {
      guiones_dichos = true;
      REXLOG_INFO("dbz3 tablero b2: guiones terminados (turno {}, original)", p.turno);
    }
    static uint32_t guardada = 0;
    const uint32_t h = HuellaOriginalB2(p.piezas, sizeof p.piezas) ^
        HuellaOriginalB2(reinterpret_cast<const uint8_t*>(p.banderas), sizeof p.banderas) ^
        HuellaOriginalB2(p.objetos, sizeof p.objetos) ^ (uint32_t(p.turno) << 16) ^ p.fase;
    if (h != guardada) {
      auto copia = p;
      if (dbz3::iwtrad::GuardarTableroB2(copia) && ArchivoOriginalB2(copia, true)) {
        guardada = h;
        GuardarProgreso("tablero_b2_fase", p.fase); GuardarProgreso("tablero_b2_bolas", p.bolas);
      }
    }
  }
  if (s.victoria && victoria != s.victoria) {
    victoria = s.victoria;
    GuardarProgreso("tablero_b2_fase", std::min(s.victoria, kFases - 1));
    GuardarProgreso("tablero_b2_bolas", g_bolas);
    REXLOG_INFO("dbz3 b2trad: port reconoce victoria ORIGINAL fase {}", s.victoria);
  }
  if (s.combate && !g_luchando) {
    auto ficha = [&](int n) -> const Ficha* { for (const auto& f : g_f) if (f.n == n) return &f; return nullptr; };
    const Ficha *j = ficha(s.jugador), *r = ficha(s.rival);
    if (!j || !r || s.casilla_combate <= 0 || s.casilla_combate >= int(g_d.casillas.size())) return 0;
    const auto& cc = g_d.casillas[size_t(s.casilla_combate)];
    CombateB2 tabla;
    const bool hay_tabla = BuscarCombateB2(g_d.fase, s.casilla_combate, r->c, tabla);
    out[0] = B2aB3(j->c); out[1] = B2aB3(r->c);
    if (const int id = dbz3::fusion::IdBuAbsorbido(j->c); id >= 0) out[0] = id;
    if (const int id = dbz3::fusion::IdBuAbsorbido(r->c); id >= 0) out[1] = id;
    const int e = hay_tabla && tabla.escenario >= 0 ? tabla.escenario : cc.escenario;
    const int reg = e >= 0 && e < 13 && kEscenarioB2[e] ? dbz3::escenarios::PorMod(kEscenarioB2[e]) : -1;
    out[2] = reg >= 0 ? -(reg + 1) : kMapaB3[g_d.fase];
    // misma composicion de vida/ki/COM/ataque que la ruta nativa (guia 4; FUN_00279050)
    ComponerVidaKi(*j, *r, cc.condicion, out, hay_tabla ? &tabla : nullptr);
    out[6] = j->ataque; out[7] = j->defensa;
    out[8] = j->forma_b2; out[10] = r->forma_b2;
    const int tj = TrajeAbsorcionB2(j->c), tr = TrajeAbsorcionB2(r->c);
    out[9] = tj >= 0 ? tj : j->traje_b2; out[11] = tr >= 0 ? tr : r->traje_b2;
    if (hay_tabla) AplicarIdentidadTabla(tabla, out);
    g_combate_fallos = 0;
    g_combate_forzado = false;
    g_luchando = true;
    return 2;
  }
  if (auto_on && !s.combate && t - g_auto_t > 0.4f) {
    g_auto_t = t;
    // El recorrido es una decision del piloto. Las reglas y todos sus efectos los
    // decide 236EA0 leyendo su cursor y pulsacion; ninguna ficha se escribe aqui.
    int destino = -1; uint16_t boton = 0x4000;
    if (s.funcion == 0x236EA0 && g_sel >= 0) {
      const Ficha& f = g_f[size_t(g_sel)];
      const bool piloto_jefe = std::getenv("DBZ3_TEST_B2_JEFE") != nullptr;
      if (piloto_jefe && f.c != kGoku) boton = 0x2000; // Circulo: pasar la accion, FUN_00236EA0
      else if (BolaEn(f.casilla) >= 0 && !piloto_jefe) boton = 0x8000;
      else {
        auto paso = [&](auto meta) {
          std::vector<int> padre(g_d.casillas.size(), -1), cola{f.casilla};
          if (f.casilla <= 0 || f.casilla >= int(padre.size())) return -1;
          padre[size_t(f.casilla)] = f.casilla;
          for (size_t k = 0; k < cola.size(); ++k) {
            const int c = cola[k];
            if (c != f.casilla && meta(c)) {
              int v = c;
              for (int guarda = 0; guarda <= int(padre.size()) && v >= 0 && padre[size_t(v)] != f.casilla; ++guarda)
                v = padre[size_t(v)];
              return v >= 0 && padre[size_t(v)] == f.casilla ? v : -1;
            }
            std::array<int, 5> vecinos{};
            std::copy_n(g_d.casillas[size_t(c)].vec, 4, vecinos.begin());
            if (piloto_jefe && g_d.casillas[size_t(c)].tipo == 3)
              for (int& v : vecinos) if (v == 0) { v = g_d.casillas[size_t(c)].destino; break; }
            for (int v : vecinos)
              if (v > 0 && v < int(padre.size()) && padre[size_t(v)] < 0 && !CasillaLlena(f, v) && !DisparadorDeCasilla(v, f, false)) {
                padre[size_t(v)] = c; cola.push_back(v);
              }
          }
          return -1;
        };
        // La prueba completa busca al rival cuyo T5 lleva a 41/42. No altera
        // vidas ni posiciones; el ELF valida cada paso y cada combate.
        if (piloto_jefe) {
          for (const Ficha& rival : g_f) {
            if (!rival.rival || rival.fuera || rival.oculta) continue;
            int contacto = -1;
            for (size_t i = 1; i < g_d.t4.size(); ++i) {
              const auto& r = g_d.t4[i];
              const int ca = r[0] ? PersonajeDe(r[0]) : -1, cb = r[1] ? PersonajeDe(r[1]) : -1;
              const bool vale = ca < 0 ? cb == rival.c || cb == f.c : cb < 0 ? ca == f.c || ca == rival.c :
                  (ca == f.c && cb == rival.c) || (ca == rival.c && cb == f.c);
              if (vale && (r[2] == 0 || r[2] == rival.casilla) && Condiciones(r, 7)) { contacto = int(i); break; }
            }
            for (const auto& r : g_d.t5)
              if (r[0] == contacto && (r[1] == 4 || r[1] == 5) && Condiciones(r, 4)) {
                if (GuionHace(r[2], f.n, 0, true)) destino = paso([&](int c) { return c == rival.casilla; });
                break;
              }
            if (destino >= 0) break;
          }
        }
        if (destino < 0) destino = paso([&](int c) { return DisparadorDeCasilla(c, f, true); });
        if (destino < 0 && !piloto_jefe) destino = paso([](int c) { return BolaEn(c) >= 0; });
        if (destino < 0 && g_jefe >= 0) destino = paso([&](int c) { return c == g_f[size_t(g_jefe)].casilla; });
        if (destino < 0) destino = paso([&](int c) { return FichaEn(c, true) >= 0; });
        if (destino < 0 && FichaEn(f.casilla, true) < 0) boton = 0x8000;
      }
    }
    if (s.funcion == 0x237990 || s.funcion == 0x236EA0) dbz3::iwtrad::PilotoTableroB2(destino, boton);
    else dbz3::iwtrad::PilotoTableroB2(-1, 0); // dialogos: flancos en el reloj de scePadRead
  }
  return s.salida ? 1 : 0;
}
// CIERRES: los ids AFS siguen sin medir. Las filas no acreditadas quedan vacias;
// el rotulo de respaldo es interfaz del port, no una transcripcion del original.
std::vector<Tex> g_filas_cierre;
std::string g_filas_cierre_clave;
void DibFilasCierre(ImDrawList* dl, const S::Area& a, int n, const char* prefijo, bool derrota) {
  std::array<int, 5> ids{}, texs{};
  std::string clave = g_iso_b2 + ":" + g_loc_afs + ":" + prefijo;
  for (int i = 0; i < 5; ++i) {
    const std::string base = std::string(prefijo) + ".fila" + std::to_string(i + 1);
    ids[size_t(i)] = int(dbz3::datos::Num("b2_cierres", (base + ".afs").c_str(), 0));
    texs[size_t(i)] = int(dbz3::datos::Num("b2_cierres", (base + ".tex").c_str(), 0));   // PM-21/S8: indice de textura del #AMT
    clave += ":" + std::to_string(ids[size_t(i)]) + "/" + std::to_string(texs[size_t(i)]);
  }
  if (g_filas_cierre_clave != clave) {
    Diferir(std::move(g_filas_cierre));   // no destruir texturas usadas por cuadros pendientes
    g_filas_cierre.clear();
    g_filas_cierre.resize(5);            // conservar el hueco de cada fila sin AFS
    if (auto* dr = dbz3::launcher::PreviewDrawer()) {
      AfsPs2 loc;
      if (std::any_of(ids.begin(), ids.end(), [](int id) { return id > 0; }) && loc.Abrir(g_iso_b2, g_loc_afs)) {
        for (int i = 0; i < 5; ++i) {
          if (ids[size_t(i)] <= 0) continue;
          const Imagen im = TexturaAmt(loc.Entrada(size_t(ids[size_t(i)])), texs[size_t(i)]);
          if (!im) continue;
          Tex& q = g_filas_cierre[size_t(i)];
          q.t = dr->CreateTexture(uint32_t(im.w), uint32_t(im.h), rex::ui::ImmediateTextureFilter::kLinear, false, im.rgba.data());
          q.w = float(im.w);
          q.h = float(im.h);
        }
      }
      g_filas_cierre_clave = std::move(clave);
    }
  }
  dl->AddRectFilled(ImVec2(0, 0), ImGui::GetIO().DisplaySize, IM_COL32(0, 0, 0, 200));
  bool alguna = false;
  for (int i = 0; i < n; ++i) {
    const float y = 250.0f + float(i) * 78.0f;
    if (i < int(g_filas_cierre.size()) && g_filas_cierre[size_t(i)]) {
      const Tex& q = g_filas_cierre[size_t(i)];
      dl->AddImage(q.id(), a.At(600 - q.w * 0.5f, y), a.At(600 + q.w * 0.5f, y + q.h));
      alguna = true;
    } else {
      const std::string base = std::string(prefijo) + ".fila" + std::to_string(i + 1) + ".texto";
      const std::string texto = dbz3::datos::Str("b2_cierres", base.c_str(), "");
      if (!texto.empty()) {
        S::MenuText(dl, a.At(600, y), 30 * a.s, texto.c_str(), true, false);
        alguna = true;
      }
    }
  }
  if (!alguna) {
    if (derrota && g_tgo) {
      const float w = 860, h = w * g_tgo.h / g_tgo.w;
      dl->AddImage(g_tgo.id(), a.At(600 - w * 0.5f, 380 - h * 0.5f), a.At(600 + w * 0.5f, 380 + h * 0.5f));
    } else {
      S::MenuText(dl, a.At(600, 380), 64 * a.s, derrota ? "GAME OVER" : T::T("¡Fase completada!", "Stage complete!"), true, false);
    }
  }
  S::HelpLine(dl, a.At(600, 845), 34 * a.s, {{"A", T::T("Siguiente", "Next")}});
}

// Presentacion compacta del port: mismas Bolas y orden que en PAL, sin copiar la animacion horizontal.
// Panel nativo (FUN_0029EDD0 y sus tareas 0x29E420/0x29D1C0, b2.c:243364-244010): #AMA CMN 341 con las texturas de DATA_<idioma>
// 145. Capas: #2 fondo; fila k (paso 88, y0 = 94): retrato 0x22+c (34+c, en (70,70)), nombre 0x31+c (49+c, en (130,60)), rotulos
// 0x1F..0x21 (31..33, en (200|364|528, 96)) y cifras 0x15+d (21+d) alineadas a la derecha en x 186/350/514, 22 px por cifra, y = fila+94
// (Combates = victorias + derrotas, Victorias, Derrotas). Barras 12-14/15-17 (color 0x8C5A1E sin textura), lineas 6-8/9-11, nube 3-5 y
// "Show Results" 18-20; reposo = anim + 1. Bolas: 64 + 5*bit (+1 en reposo). Con mas de 4 filas el original las desplaza (1,87 px/campo).
void DibResumenNativo(ImDrawList* dl, const S::Area& a, const std::vector<RankFilaResumen>& filas, float t, bool gameover = false,
                      float desplazado = -1) {
  const auto& v = g_d.resumen_ama;
  const auto& tx = g_tresumen;
  const Lienzo L = LienzoDe(a);
  auto en = [&](int an, float x, float y, float c = 0) {   // x, y: posicion absoluta de la capa (la que fija el original)
    if (an < 0 || an >= int(v.size())) return;
    const Pose p = PoseDe(v[size_t(an)], c);
    Lienzo L2 = L;
    L2.o.x += (x - p.px) * L.s;
    DibNativa01(dl, v, tx, an, L2, c, IM_COL32_WHITE, y - p.py);
  };
  auto fija = [&](int an, float c = 0) { DibNativa01(dl, v, tx, an, L, c); };
  auto barra = [&](int an) {
    if (an >= int(v.size()) || v[size_t(an)].recortes.empty()) return;
    const auto& s = v[size_t(an)];
    const Pose p = PoseDe(s, 0);
    const uint32_t k = s.recortes.back().col;
    dl->AddRectFilled(L.P(p.px + s.x0 * p.ex, p.py + s.y0 * p.ey), L.P(p.px + s.x1 * p.ex, p.py + s.y1 * p.ey),
                      IM_COL32((k >> 16) & 0xFF, (k >> 8) & 0xFF, k & 0xFF, 255));
  };
  dl->PushClipRect(L.P(0, 0), L.P(640, 448), true);   // las lineas doradas se pasan del cuadro de 640x448
  fija(2);
  const int n = int(filas.size());
  float off = 0;
  if (n > 4) off = std::min(0.0f, -float(n - 4) * 88.0f + (desplazado < 0 ? 112.0f * t : desplazado));
  for (int i = 0; i < n; ++i) {
    const float y = off + 88.0f * float(i);
    if (y + 94.0f <= 0 || y >= 448.0f) continue;
    const int c = std::clamp(filas[size_t(i)].indice, 0, 13);
    en(34 + c, 70, 70 + y);
    en(49 + c, 130, 60 + y);
    en(31, 200, 96 + y);
    en(32, 364, 96 + y);
    en(33, 528, 96 + y);
    const int val[3] = {filas[size_t(i)].Total(), filas[size_t(i)].a, filas[size_t(i)].b};
    const float x0[3] = {186, 350, 514};
    for (int col = 0; col < 3; ++col) {
      int w = val[col];
      for (int k = 0; k < 3; ++k) {
        en(21 + w % 10, x0[col] - 22.0f * float(k), 94 + y);
        w /= 10;
        if (!w) break;
      }
    }
  }
  barra(13);
  barra(16);
  fija(7);
  fija(10);
  fija(4, std::fmod(t * 60.0f, 31.0f));
  fija(19);
  for (int b = 0; b < 7 && !gameover; ++b)   // FUN_0029E420: las Bolas (FUN_0029D0C0) solo con el dato 1
    if (g_bolas >> b & 1) fija(65 + 5 * b);
  dl->PopClipRect();
  dl->AddRectFilled(L.P(330, 396), L.P(600, 426), IM_COL32(0, 0, 0, 90));
  if (gameover) S::HelpLine(dl, L.P(465, 410), 34 * a.s, {{"A", T::T("Reintentar", "Retry")}, {"Y", T::T("Salir", "Quit")}});
  else S::HelpLine(dl, L.P(465, 410), 34 * a.s, {{"A", T::T("Siguiente", "Next")}});
}

// Epilogo (escena 11, FUN_002A6460/FUN_002A60B0/FUN_002A6140, b2.c:247638, 247520-247560): #AMA CMN 341 capa 0 (fondo, 641x449) y capa 1
// (texto final = DATA_<idioma> 145 #1, 536x376 en (320,224)) que sube desde y+380 a 0,498 px/campo (448/900) hasta pasar -376.
// Devuelve true al acabar el desplazamiento (el original pasa solo a la escena siguiente).
float g_e11_t0 = -1;
bool DibEpilogoNativo(ImDrawList* dl, const S::Area& a, float t, bool& hecho) {
  const auto& v = g_d.resumen_ama;
  if (v.size() < 99 || g_tresumen.size() < 25 || !g_tresumen[0] || !g_tresumen[1]) return false;
  if (g_e11_t0 < 0) g_e11_t0 = t;
  const Lienzo L = LienzoDe(a);
  const float off = 380.0f - 448.0f / 900.0f * 60.0f * (t - g_e11_t0);
  dl->AddRectFilled(ImVec2(0, 0), ImGui::GetIO().DisplaySize, IM_COL32(0, 0, 0, 255));
  dl->PushClipRect(L.P(0, 0), L.P(640, 448), true);
  DibNativa01(dl, v, g_tresumen, 0, L, 0);
  DibNativa01(dl, v, g_tresumen, 1, L, 0, IM_COL32_WHITE, off);
  dl->PopClipRect();
  hecho = off < -376.0f;
  return true;
}

// GAME OVER del original (escena 10 dato 0, FUN_0029F4E0 rama else). f = cuadros desde que entra (60 por segundo).
// - 0x29DB20 (prio 0x650): anims 1..8 de #AMA 403 (letras de la tira 404 #0) con el reloj de la anim 1; al acabarla (181 cuadros)
//   crea 0x29DC10: velo negro de alfa 0->1 en 90 cuadros y pasa al panel del ranking (ee4 = 2 -> FUN_0029F3A0).
// - 0x29D950 (prio 0x647/0x648): medallones anim 10 (Goku, 404 #2) y anim 9 (Enma, 404 #1) vistos por un DISCO de radio 88/128
//   por el factor de 0x29D760 (20 cuadros 0->1, 100 quieto, 20 1->0; shorts 0x3A4000), aplastado 0,94 en y: 0x29DB10 rellena el
//   Z de toda la pantalla (FUN_00133340(NULL,-1): sprite que solo escribe Z) y el abanico de 65 vertices (FUN_00137B40 tipo 2 =
//   PRIM 5, TEST 0x30002 = Z siempre) abre el agujero por el que pasa el retrato. 0x29D710 los borra a los 140 cuadros.
// Devuelve false si faltan los recursos (rotulo del port).
float g_go_t0 = -1;   // GAME OVER original: momento de entrada (-1 = rotulo del port o aun no empieza)
bool DibGameOverNativo(ImDrawList* dl, const S::Area& a, float f) {
  const auto& v = g_d.gameover_ama;
  const auto& tx = g_tgameover;
  if (v.size() < 11 || tx.size() < 3 || !tx[0] || !tx[1] || !tx[2]) return false;
  const Lienzo L = LienzoDe(a);
  dl->AddRectFilled(ImVec2(0, 0), ImGui::GetIO().DisplaySize, IM_COL32(0, 0, 0, 255));
  dl->PushClipRect(L.P(0, 0), L.P(640, 448), true);
  if (f < 140.0f) {
    const float k = f < 20.0f ? f / 20.0f : f < 120.0f ? 1.0f : std::max(0.0f, (140.0f - f) / 20.0f);
    for (const auto [anim, radio] : {std::pair{10, 88.0f}, std::pair{9, 128.0f}}) {
      const auto& sp = v[size_t(anim)];
      if (sp.recortes.empty()) continue;
      const auto& rec = sp.recortes.front();
      if (rec.tex < 0 || rec.tex >= int(tx.size()) || !tx[size_t(rec.tex)] || k <= 0.0f) continue;
      const Tex& x = tx[size_t(rec.tex)];
      const Pose p = PoseDe(sp, 0);
      const float x0 = sp.x0 * p.ex, x1 = sp.x1 * p.ex, y0 = sp.y0 * p.ey, y1 = sp.y1 * p.ey;
      auto uv = [&](float lx, float ly) {   // posicion local -> texel del recorte
        return ImVec2((rec.u0 + (rec.u1 - rec.u0) * (lx - x0) / (x1 - x0)) / x.w,
                      (rec.v0 + (rec.v1 - rec.v0) * (ly - y0) / (y1 - y0)) / x.h);
      };
      dl->PushTexture(x.id());
      dl->PrimReserve(64 * 3, 65);
      const ImDrawIdx base = ImDrawIdx(dl->_VtxCurrentIdx);
      dl->PrimWriteVtx(L.P(p.px, p.py), uv(0, 0), IM_COL32_WHITE);
      for (int i = 0; i < 64; ++i) {
        const float ang = float(i) * 3.1415927f * 2.0f / 64.0f;
        const float lx = std::cos(ang) * radio * k, ly = std::sin(ang) * radio * k * 0.94f;
        dl->PrimWriteVtx(L.P(p.px + lx, p.py + ly), uv(lx, ly), IM_COL32_WHITE);
      }
      for (int i = 0; i < 64; ++i) {
        dl->PrimWriteIdx(base);
        dl->PrimWriteIdx(ImDrawIdx(base + 1 + i));
        dl->PrimWriteIdx(ImDrawIdx(base + 1 + (i + 1) % 64));
      }
      dl->PopTexture();
    }
  }
  if (f < 181.0f)
    for (int anim = 1; anim <= 8; ++anim) DibNativa01(dl, v, tx, anim, L, f);
  dl->PopClipRect();
  return true;
}

void DibResumenBolas(ImDrawList* dl, const S::Area& a, const std::vector<RankFilaResumen>& filas, float t, float desplazado) {
  dl->AddRectFilled(ImVec2(0, 0), ImGui::GetIO().DisplaySize, IM_COL32(0, 0, 0, 255));
  if (g_d.resumen_ama.size() >= 99 && g_tresumen.size() >= 25 && g_tresumen[2]) return DibResumenNativo(dl, a, filas, t, false, desplazado);
  dl->AddRectFilled(ImVec2(0, 0), ImGui::GetIO().DisplaySize, IM_COL32(0, 0, 0, 230));
  S::MenuText(dl, a.At(600, 52), 44 * a.s, T::T("Resumen", "Summary"), true, false);
  int n = 0;
  for (int b = 0; b < 7; ++b) n += g_bolas >> b & 1;
  float x = 600 - 32.0f * float(n);
  for (int b = 0; b < 7; ++b) {
    if (!(g_bolas >> b & 1)) continue;
    DibIcono(dl, 2, a.At(x + 4, 118), a.At(x + 60, 174), ImVec4(40.0f * float(b), 0, 40.0f * float(b + 1), 40));
    x += 64;
  }
  S::MenuText(dl, a.At(600, 206), 30 * a.s, T::T("Combates", "Battles"), true, false);
  S::MenuText(dl, a.At(800, 206), 30 * a.s, T::T("Victorias", "Wins"), true, false);
  S::MenuText(dl, a.At(1000, 206), 30 * a.s, T::T("Derrotas", "Losses"), true, false);
  float y = 252;
  for (const auto& f : filas) {
    const std::string nombre = NombreDeC(kRankPers[f.indice]);
    S::MenuText(dl, a.At(110, y), 30 * a.s, nombre.c_str(), false, false);
    S::MenuText(dl, a.At(600, y), 30 * a.s, std::to_string(f.Total()).c_str(), true, false);
    S::MenuText(dl, a.At(800, y), 30 * a.s, std::to_string(f.a).c_str(), true, false);
    S::MenuText(dl, a.At(1000, y), 30 * a.s, std::to_string(f.b).c_str(), true, false);
    y += 39;
  }
  S::HelpLine(dl, a.At(600, 850), 34 * a.s, {{"A", T::T("Siguiente", "Next")}});
}

// Una sola maquina de cierre: la musica se decide fuera del candado en Dibujar.
float g_resumen_t0 = 0;
float g_resumen_prev = 0, g_resumen_px = 0, g_resumen_fin = -1;
int DibujarCierre(ImDrawList* dl, const S::Area& a, float t, uint16_t pressed) {
  if (g_premio_id > 0) {   // premio del resumen (FUN_0029EDD0): el cierre espera a que se cierre la ventana
    if (g_premio_t < 0) g_premio_t = t;
    const bool prueba = std::getenv("DBZ3_TEST_B2_CIERRE") != nullptr && t - g_premio_t > 2.8f;
    if (dbz3::pasarela::nave::VentanaPremio(dl, a, g_premio_id, (t - g_premio_t) * 60.0f, pressed, prueba)) {
      dbz3::pasarela::nave::GanarCapsula(g_premio_id);
      dbz3::pasarela::nave::DesbloquearEvento(g_premio_id);
      REXLOG_INFO("dbz3 tablero b2: resumen: ventana cerrada, capsula {} al inventario", g_premio_id);
      g_premio_id = 0;
      g_premio_t = -10;
    }
    return 0;
  }
  if (g_cierre_esc == CierreEscena::kEscena9) {
    if (g_cierre_paso == 0) {
      IrisCerrar(t);
      g_cierre_paso = 1;
      REXLOG_INFO("dbz3 tablero b2: CIERRES escena 9 (orden 41): iris cierra; visor 0x1500 = tarjeta de memoria "
                  "(b2.c:238628, espera FUN_00270920 0/3/4/5): sustituido por el guardado de tablero_b2_fase");
      VolcarEstado("escena9");
    }
    if (g_cierre_paso == 1 && IrisCerrado(t)) {
      const int sig = g_fase_sig;   // Preparar reinicia este campo
      g_cierre_paso = 2;
      REXLOG_INFO("dbz3 tablero b2: CIERRES escena 9 -> escena 6 dato 3 -> FUN_0027ec80: Cargar({})", sig + 1);
      if (sig >= 0 && sig < kFases && Cargar(sig)) {
        Preparar();
        g_iris_pend = true;
      } else {
        // El guardado de 41 ya apunta a la fase siguiente. No dejar al
        // jugador atrapado tras el iris ni volver a conceder el cierre.
        REXLOG_WARN("dbz3 tablero b2: fallo de carga tras orden 41, fase {}", sig + 1);
        g_iris_pend = true;
        return 1;
      }
    }
    return 0;
  }
  const bool esc11 = g_cierre_esc == CierreEscena::kEscena11;
  const bool derrota = g_cierre_esc == CierreEscena::kEscena10Dato0;
  if ((esc11 || derrota) && g_cierre_paso == 0) {
    IrisCerrar(t);
    if (IrisCerrado(t)) {
      g_iris_pend = true;
      g_cierre_paso = 1;
      if (esc11) {
        const int afs = int(dbz3::datos::Num("b2_cierres", "escena11.adx_afs", 0));
        // FUN_002a6460 aplica la ganancia BGM al canal 0 y pide 0x20107 (banco 2, entrada 263 PAL).
        // Sin bucle: conservar la via ADX de una sola pasada, independiente de CallarMusicaPs2.
        const float vol = !REXCVAR_GET(dbz3_b2_audio_cierre11) ? 1.0f : VolumenB2(true, 0.8f);
        if (afs > 0) {
          if (!g_iso_b2.empty()) OirAdxPs2(g_iso_b2, "ADX_US.AFS", afs, vol);
        } else {
          REXLOG_INFO("dbz3 tablero b2: CIERRES sonido 0x20107 sin entrada ADX_US.AFS configurada");
        }
        REXLOG_INFO("dbz3 tablero b2: CIERRES escena 11 (orden 42): recursos de b2_cierres, iris abre");
        VolcarEstado("escena11");
      } else {
        g_go_t0 = -1;
        // 0x29FBC0: ADX del canal 0, en estereo. El 4 de 0x29EDD0 pide una escena, no otro ADX.
        if (g_b2_pal) AdxCierreB2(0x113, kAdxCierreSlot, true);
        REXLOG_INFO("dbz3 tablero b2: CIERRES escena 10 dato 0 (GAME OVER){}", REXCVAR_GET(dbz3_b2_gameover_original)
                    ? ": original (#AMA 403 letras + medallones, fundido 90, panel del ranking)" : ": rotulo del port");
        VolcarEstado("escena10_dato0");
      }
    }
    return 0;
  }
  // Paso 0 = escena 10 legada (incluida la prueba directa 10-1); 1..3 = entrada, panel y premio consumido.
  const bool resumen_bolas = g_cierre_esc == CierreEscena::kEscena10Dato1 && g_cierre_paso > 0;
  if (resumen_bolas) {
    static std::vector<RankFilaResumen> filas;
    if (g_cierre_paso == 1) {
      filas = g_rank_epilogo.empty() ? LeerRankResumen() : g_rank_epilogo;
      // 0x29EDD0 encamina a escena 12 (siete bolas) o 13 (sin las siete). Conservar la
      // musica de resultados existente solo en la segunda rama; no inventar una pista 12.
      CallarAdxPs2();
      if (!g_iso_b2.empty() && (g_bolas & 0x7F) != 0x7F)
        OirAdxPs2(g_iso_b2, "ADX_US.AFS", PistaB2(13), VolumenB2(true, 0.8f));
      g_cierre_paso = 2;
      g_resumen_t0 = t;
      g_resumen_prev = t + 90.0f / 60.0f;
      g_resumen_px = 0;
      g_resumen_fin = -1;
      REXLOG_INFO("dbz3 tablero b2: resumen panel abierto: bolas {:#x}, {} filas", g_bolas & 0x7F, filas.size());
      DibResumenBolas(dl, a, filas, 0, 0);
      return 0;
    }
    if (g_cierre_paso == 2) {
      const float recorrido = float(std::max(0, int(filas.size()) - 4)) * 88.0f;
      const float dt = std::max(0.0f, t - g_resumen_prev);
      const int velocidad = g_mantenidos_ok && (g_mantenidos & kA) ? 3 : 1;
      static int anterior = 1;
      if (dt > 0 && g_resumen_px < recorrido) {
        g_resumen_prev = t;
        if (velocidad != anterior && std::getenv("DBZ3_TEST_B2PAN"))
          REXLOG_INFO("dbz3 tablero b2: resumen scroll x{} desde {:.1f} de {:.1f} px", velocidad, g_resumen_px, recorrido);
        anterior = velocidad;
        g_resumen_px = std::min(recorrido, g_resumen_px + 112.0f * dt * velocidad);
      }
      if (g_resumen_fin < 0 && t >= g_resumen_prev && g_resumen_px >= recorrido) g_resumen_fin = t;
      DibResumenBolas(dl, a, filas, t - g_resumen_t0, g_resumen_px);
      if (std::getenv("DBZ3_TEST_B2_RESUMEN_FIJO") && t - g_resumen_t0 < 6.0f) return 0;   // PRUEBA: deja el panel para capturarlo
      if (g_resumen_fin < 0 || (!(pressed & kA) && t - g_resumen_fin < 5.0f)) return 0;
      g_cierre_paso = 3;
      if ((g_bolas & 0x7F) == 0x7F) {
        REXLOG_INFO("dbz3 tablero b2: resumen 0x7f cerrado sin premio");
      } else {
        const int lider = filas.empty() ? 0 : filas.front().indice;
        const int grupo = RankGrupo(g_bolas, lider);
        g_premio_id = dbz3::pasarela::nave::CapsulaAlAzar(grupo, -1);
        g_premio_t = -10;
        REXLOG_INFO("dbz3 tablero b2: resumen bolas {:#x}: {} filas, lider {}, grupo {}, capsula {}",
                    g_bolas & 0x7F, filas.size(), lider, grupo, g_premio_id);
        if (g_premio_id > 0) return 0;
      }
    }
  } else {
    bool e11_fin = false;
    if (esc11 && DibEpilogoNativo(dl, a, t, e11_fin)) {
      const Lienzo Le = LienzoDe(a);
      dl->AddRectFilled(Le.P(330, 396), Le.P(600, 426), IM_COL32(0, 0, 0, 120));
      S::HelpLine(dl, LienzoDe(a).P(465, 410), 34 * a.s, {{"A", T::T("Siguiente", "Next")}});
      if (e11_fin) pressed |= kA;   // el original sigue solo al acabar el texto
    } else if (derrota && g_cierre_paso >= 1 && REXCVAR_GET(dbz3_b2_gameover_original) && g_d.gameover_ama.size() >= 11 &&
               g_tgameover.size() >= 3 && g_tgameover[2] && g_d.resumen_ama.size() >= 99 && g_tresumen.size() >= 25 &&
               g_tresumen[2]) {
      // E1572: GAME OVER del original (ver DibGameOverNativo): 181 cuadros de letras y medallones, 90 de fundido a negro
      // (0x29DC10) y el panel del ranking (FUN_0029EDD0/0x29E420 sin las Bolas, que son del dato 1). El original sale
      // solo tras el panel (0x29E740: 300 cuadros o X); el port ofrece ahi reintentar o salir.
      static std::vector<RankFilaResumen> go_filas;
      if (g_go_t0 < 0) {
        g_go_t0 = t;
        go_filas = LeerRankResumen();
      }
      const float f = (t - g_go_t0) * 60.0f;
      if (f < 271.0f) {
        DibGameOverNativo(dl, a, f);
        if (f >= 181.0f)
          dl->AddRectFilled(ImVec2(0, 0), ImGui::GetIO().DisplaySize, IM_COL32(0, 0, 0, int(255.0f * std::min(1.0f, (f - 181.0f) / 90.0f))));
        pressed = 0;
      } else {
        dl->AddRectFilled(ImVec2(0, 0), ImGui::GetIO().DisplaySize, IM_COL32(0, 0, 0, 255));
        DibResumenNativo(dl, a, go_filas, (f - 271.0f) / 60.0f, true);
        if (std::getenv("DBZ3_TEST_B2_RESUMEN_FIJO") && f < 271.0f + 360.0f) pressed = 0;   // PRUEBA: deja el panel para capturarlo
        if (g_cierre_paso == 1) {
          g_cierre_paso = 2;
          pressed = 0;
          // Transicion a escena 4: 0x231600 -> 0x23F9D0 -> 0x2462B0 corta los ADX.
          dbz3::iwsonido::Salida().Mezcla().PararSlot(kAdxCierreSlot);
          REXLOG_INFO("dbz3 tablero b2: GAME OVER original: panel del ranking con {} filas", go_filas.size());
        }
      }
    } else {
    DibFilasCierre(dl, a, esc11 ? 2 : 5, esc11 ? "escena11" : derrota ? "escena10_dato0" : "escena10_dato1", derrota);
    }
  }
  if (derrota) {
    if (g_cierre_paso == 1) {
      if (pressed & (kA | kStart | kY)) g_cierre_paso = 2;   // descubrir filas antes del reintento
    } else {
      if (g_go_t0 < 0) S::HelpLine(dl, a.At(600, 820), 30 * a.s, {{"A", T::T("Reintentar", "Retry")}, {"Y", T::T("Salir", "Quit")}});
      if (pressed & kY) return 1;
      if (pressed & (kA | kStart)) {
        const int fase = g_d.fase;
        REXLOG_INFO("dbz3 tablero b2: reintento de la fase {} (A en GAME OVER)", fase + 1);
        if (Cargar(fase)) {
          Preparar();
          g_iris_pend = true;
        }
      }
    }
    return 0;
  }
  if (!resumen_bolas && !(pressed & (kA | kStart))) return 0;
  if (esc11) {
    const bool menos_de_siete = (g_bolas & 0x7F) != 0x7F;
    const bool abrir_resumen = REXCVAR_GET(dbz3_b2_resumen_bolas);
    if (menos_de_siete && !abrir_resumen) {   // FUN_0029EDD0: sorteo con el grupo del ranking y ventana "Get skill!" (FUN_002A44C0, 0x699)
      const int lider = g_lider_epilogo >= 0 ? g_lider_epilogo : RankLider();
      const int grupo = RankGrupo(g_bolas, lider);
      const int id = dbz3::pasarela::nave::CapsulaAlAzar(grupo, -1);
      REXLOG_INFO("dbz3 tablero b2: resumen con {:#x} bolas: lider del ranking {}, grupo {}, capsula {}", g_bolas & 0x7F, lider, grupo, id);
      if (id > 0) {
        g_premio_id = id;
        g_premio_t = -10;
      }
    }
    g_e11_t0 = -1;
    g_cierre_esc = CierreEscena::kEscena10Dato1;
    g_cierre_paso = abrir_resumen ? 1 : 0;
    REXLOG_INFO("dbz3 tablero b2: CIERRES escena 11 -> escena 10 dato 1");
    VolcarEstado("escena10_dato1");
  } else if ((g_bolas & 0x7F) == 0x7F) {
    // FUN_002313d0 -> FUN_002a6650 corta el canal 0 al salir del estado 10.
    if (REXCVAR_GET(dbz3_b2_audio_cierre11)) CallarAdxPs2();
    g_estado = kDeseo;
    g_deseo = 0;
    g_shen = 0;
    g_cierre_esc = CierreEscena::kNinguno;
    g_cierre_paso = 0;
    SortearDeseos();
    REXLOG_INFO("dbz3 tablero b2: Shenron: {} deseos", g_tdeseos.size());
    dbz3::pasarela::misiones::PruebaShenronManual();
  } else {
    g_bolas = 0;
    RankReset();
    GuardarProgreso("tablero_b2_bolas", 0);
    GuardarProgreso("tablero_b2_fase", 0);
    GuardarBanderas(true);
    BorrarEstadoFase();
    REXLOG_INFO("dbz3 tablero b2: CIERRES escena 10 dato 1 -> escena 6 dato 3 -> fase I");
    if (resumen_bolas || REXCVAR_GET(dbz3_b2_audio_cierre11)) CallarAdxPs2();
    if (Cargar(0)) {
      Preparar();
      g_iris_pend = true;
    } else if (resumen_bolas) {
      REXLOG_WARN("dbz3 tablero b2: no se pudo cargar la fase I tras el resumen");
      return 1;
    }
  }
  return 0;
}

int DibujarTablero(ImDrawList* dl, const S::Area& a, float t, uint16_t pressed, bool auto_on, int out[14], bool& iris_dibujado) {
  // R20 dsFLUIDEZ_3 (fluidez): tras alt-tab/reanudacion el reloj de pared da un salto grande y un solo cuadro
  // consumia decenas de cuadros de animacion y todas las esperas de golpe. El reloj del tablero (g_ahora)
  // conserva los intervalos normales hasta 1 s; ante una pausa mayor recupera como mucho 0,25 s por cuadro.
  if (g_b2_pal && g_res.activo && g_iris_pend) {
    // El combate no es tiempo de animacion del tablero. Los estados de
    // victoria y golpe entran al volver (0x277d40 / 0x277ce0).
    g_ahora_prev = -1.f;
    for (int i : {g_res.pj, g_res.pr})
      if (size_t(i) < g_f.size()) g_f[size_t(i)].anim_t0 = t;
  }
  if (g_ahora_prev >= 0.0f && t - g_ahora_prev > 1.0f) {
    static int avisos = 0;
    if (avisos < 8) {
      ++avisos;
      REXLOG_INFO("dbz3 tablero b2: salto de reloj de {:.2f} s (reanudacion o alt-tab): el tablero avanza 0,25 s por cuadro",
                  t - g_ahora_prev);
    }
    g_ahora = g_ahora_prev + 0.25f;
  } else {
    g_ahora = t;
  }
  g_ahora_prev = g_ahora;
  if (dbz3::iwtrad::ActivoB2() && g_estado == kJuego) return TableroOriginal(dl, a, t, auto_on, out);
  SonidoRecargaCombateB2(t);
  // EU 0x278E40, llamado por campo al elegir ficha o destino (0x237990/0x236EA0), al andar (0x235C30) y con el rival (0x235E70);
  // 0 en el contacto, los guiones, R2 (0x237790) y el cambio de turno (0x235FD0). Grabacion b2_tablero_f4_mov.
  PasoFundido(g_estado != kJuego || g_vista || g_pend_j >= 0 || HilosOcupados() ? -1
              : !g_fase_rival ? g_sel : g_rival_paso >= 1 ? int(g_rival_i) : -1);
  // EU 0x2360B0 estado 2-3: primero acaba el guion T5 (g_hilos), luego la vuelta andando y, al llegar, el segundo contacto.
  const bool libre_t5 = !HilosOcupados() && !EscenaAbierta() && g_mensajes.empty() && g_elegir == 0 && g_premio_id == 0 &&
                        !g_espera_x;
  // El estado 8 confirma la baja al acabar el ultimo cuadro
  // (0x275860 -> 0x238300). Hasta entonces el vencedor sigue quieto.
  const bool cae_pieza = g_b2_pal && std::any_of(g_f.begin(), g_f.end(), [](const Ficha& f) {
    return f.fuera && f.anim_estado == 8 && f.anim_b2 >= 0;
  });
  if (g_estado == kJuego && libre_t5 && !cae_pieza && g_vuelta_pend >= 0) {
    const int i = g_vuelta_pend;
    g_vuelta_pend = -1;
    EmpezarVuelta(i);
  }
  if (g_estado == kJuego && libre_t5 && !cae_pieza && !g_vuelta && g_vuelta_pend < 0 && g_2contacto >= 0) {
    const int segundo = g_2contacto;
    g_2contacto = -1;
    SegundoContacto(segundo);   // 0x2360B0 estado 3 -> FUN_00236420 estado 0x14 (con T4)
  }
  ActualizarPuntos();   // ordenes 65/66: llegada (libera la 66 en el cuadro exacto)
  ActualizarPoses();   // tabla 0x378F80: fin de cada pose y vuelta al reposo
  ActualizarVuelta();   // EU 0x277470: recolocacion andando tras el combate; al llegar sigue el turno
  ActualizarAlfombra();   // alfombra de Mr. Popo: recolocacion y espera de 25 cuadros
  // R20 dsFLUIDEZ_1 (RENDIMIENTO §3.4 R11): VaciarPapelera() se llama UNA vez por cuadro al principio de Dibujar(),
  // para que tambien se drene en la ruta TableroOriginal (que sale antes por arriba, sin pasar por aqui).
  if (g_d.fase < 0) {
    S::MenuText(dl, a.At(600, 400), 40 * a.s, T::T("No se pudo leer el tablero de tu Budokai 2.",
                                                   "Couldn't read the board from your Budokai 2."), true, false, 1000 * a.s);
    S::MenuText(dl, a.At(600, 470), 30 * a.s, T::T("Comprueba que has elegido bien la ISO de Budokai 2.",
                                                   "Check that you picked the right Budokai 2 ISO."), false, true, 1000 * a.s);
    S::HelpLine(dl, a.At(600, 845), 34 * a.s, {{"B", T::T("Salir", "Quit")}});
    return (pressed & kB) ? 1 : 0;
  }
  Texturas();
  // EU 0x232E40 FUN_00232e40 (uRam006937A8 = 0: habilita el reinicio por mando mientras se juega)
  // EU 0x232E50 FUN_00232e50 (uRam006937A8 = 1: mismo reinicio durante la fase enemiga/guion)
  // FUN_002323D0: Select+Start (PS2 0x1|0x8; en XInput, Back+Start = 0x20|0x10) -> FUN_0022ED40(3), que desmonta la
  // escena y vuelve al menu. Aqui, salir del tablero.
  if (g_mantenidos_ok && (g_mantenidos & (kBack | kStart)) == (kBack | kStart)) {
    REXLOG_INFO("dbz3 tablero b2: reinicio por mando (Select+Start, 0x232E40/E50)");
    return 1;
  }
  if (const char* v = std::getenv("DBZ3_TEST_B2_TARJETA")) {   // PRUEBA: ensena solo la tarjeta "Battle!" (condicion v)
    static float t0 = -1;
    if (t0 < 0) t0 = t;
    Ficha goku;
    DibTarjeta(dl, a, t, (t - t0) * 60.0f, std::atoi(v), goku);
    return 0;
  }
  // PRUEBA dirigida de T8: objetos sinteticos declarados; Mover/Buscar/Coger y sus animaciones/sonidos son los reales.
  // No es evidencia de que los tipos 2/4 aparezcan naturalmente, ni se usa para equivalencia del tablero.
  static int test_objeto_paso = 0;
  static float test_objeto_siguiente = -1;
  // B2-06: DBZ3_TEST_B2_OBJETOS=10 recoge andando los tipos 1..9 (la Bola, tipo 0, tiene sus guiones b2_fN_bolas).
  const bool test_diez = std::getenv("DBZ3_TEST_B2_OBJETOS") && std::atoi(std::getenv("DBZ3_TEST_B2_OBJETOS")) == 10;
  const int test_pasos = test_diez ? 9 : 6;
  if (std::getenv("DBZ3_TEST_B2_OBJETOS") && test_objeto_paso < test_pasos && g_ahora >= test_objeto_siguiente &&
      g_estado == kJuego && !g_menu && !g_fase_rival && !g_luchando && !HilosOcupados() && !EscenaAbierta() &&
      g_mensajes.empty() && g_elegir == 0 && g_premio_id == 0 && g_alf.i < 0 && g_pend_j < 0 && g_subidas.empty()) {
    const bool rival = !test_diez && test_objeto_paso == 5;
    auto it = std::find_if(g_f.begin(), g_f.end(), [&](const Ficha& f) {
      return Activa(f) && (rival ? f.rival : f.jugador && f.c == kGoku);
    });
    if (it != g_f.end()) {
      const int i = int(it - g_f.begin());
      for (size_t c = 1; c < g_d.casillas.size(); ++c) {
        if (g_d.casillas[c].tipo > 1 || FichaEn(int(c), false) >= 0 || FichaEn(int(c), true) >= 0 ||
            DisparadorDeCasilla(int(c), *it, false) ||
            std::any_of(g_f.begin(), g_f.end(), [&](const Ficha& f) { return !f.fuera && f.casilla == int(c); })) continue;
        int desde = -1;
        for (int v : g_d.casillas[c].vec)
          if (v > 0 && FichaEn(v, false) < 0 && FichaEn(v, true) < 0) { desde = v; break; }
        if (desde < 0) continue;
        const bool buscando = !test_diez && test_objeto_paso == 2;
        const int tipos[] = {2, 4, 9, 6, 6, 9};
        Objeto o;
        o.casilla = int(c);
        o.tipo = test_diez ? test_objeto_paso + 1 : tipos[test_objeto_paso];
        o.valor = 10;
        o.visible = !buscando;
        o.enterrado = buscando;
        // VI tiene objetos en casi todas las casillas: convertir uno del fixture en vez de exigir un hueco inexistente.
        auto objeto = std::find_if(g_obj.begin(), g_obj.end(), [&](const Objeto& x) { return x.casilla == int(c) && !x.hecho; });
        const size_t oi = size_t(objeto - g_obj.begin());
        if (o.visible) {
          if (Objeto* anterior = ObjetoSuelo(int(c))) anterior->colocado = false;
          o.colocado = true;
        }
        if (objeto == g_obj.end()) g_obj.push_back(o);
        else *objeto = o;
        it->casilla = it->desde = buscando ? int(c) : desde;
        it->punto = false;
        it->movs = std::max(2, it->movs);
        if (!test_diez && test_objeto_paso == 3) it->barras = 2;
        if (!test_diez && test_objeto_paso == 4) it->barras = 1;
        if (test_diez && o.tipo == 6) it->barras = 2;
        const int ataque = it->ataque, defensa = it->defensa, barras = it->barras;
        RecalcularSlots();
        VolcarEstado("prueba_objeto_antes");
        if (buscando) Buscar(i);
        else if (rival) Coger(*it, g_obj[oi]);
        else Mover(i, int(c));
        VolcarEstado("prueba_objeto_despues");
        REXLOG_INFO("dbz3 tablero b2: prueba objeto {}: tipo {} ataque {} -> {} defensa {} -> {} barras {} -> {} hecho {}",
                    test_objeto_paso, o.tipo, ataque, it->ataque, defensa, it->defensa, barras, it->barras, g_obj[oi].hecho);
        ++test_objeto_paso;
        test_objeto_siguiente = g_ahora + 6.0f;
        if (test_objeto_paso == 6 && !test_diez) REXLOG_INFO("dbz3 tablero b2: prueba objetos dirigida: seis recogidas completadas");
        if (test_objeto_paso == 9 && test_diez) REXLOG_INFO("dbz3 tablero b2: prueba objetos dirigida: nueve tipos recogidos");
        break;
      }
    }
  }
  // PRUEBA dirigida: prepara la llegada a una casilla real de Dende; Mover conserva la curacion y el guardado reales.
  static bool test_dende_done = false;
  static float test_dende_quieto = -1.0f;   // PRUEBA: espera el efecto y, si se pide, el cambio de musica
  if (!test_dende_done && std::getenv("DBZ3_TEST_B2_DENDE") && g_estado == kJuego && !g_menu && !g_fase_rival &&
      !g_luchando && !HilosOcupados() && !EscenaAbierta() && g_mensajes.empty() && g_elegir == 0 && g_premio_id == 0 &&
      g_alf.i < 0 && g_pend_j < 0) {
    for (size_t c = 1; c < g_d.casillas.size(); ++c) {
      if (g_d.casillas[c].tipo != 2 || FichaEn(int(c), false) >= 0 || FichaEn(int(c), true) >= 0) continue;
      int desde = -1, i = -1;
      for (int v : g_d.casillas[c].vec)
        if (v > 0 && FichaEn(v, false) < 0 && FichaEn(v, true) < 0) { desde = v; break; }
      for (size_t k = 0; k < g_f.size(); ++k)
        if (Activa(g_f[k]) && g_f[k].jugador && g_f[k].c == kGoku) { i = int(k); break; }
      if (desde < 0 || i < 0) continue;
      Ficha& f = g_f[size_t(i)];
      f.casilla = f.desde = desde;
      f.barras = 4;
      f.vida = -500;
      f.vida_b2 = 500;
      f.movs = std::max(1, f.movs);
      RecalcularSlots();
      test_dende_done = true;
      test_dende_quieto = g_ahora + 6.0f;
      g_test_cam_casilla = int(c), g_test_cam_hasta = g_ahora + 6.0f;   // que se vea la casilla de Dende
      VolcarEstado("prueba_dende_antes");
      Mover(i, int(c));
      // PRUEBA: pide otra pista real del tablero mientras Dende retiene el turno. Evita usar el corte de combate como fundido.
      if (const char* p = std::getenv("DBZ3_TEST_B2_FUNDIDO"); p && std::strcmp(p, "cambio") == 0) {
        // Se deja acabar la cura y la transicion antes del corte inmediato de combate.
        test_dende_quieto = g_ahora + 8.0f;
        g_musica = g_musica == 8 ? 7 : 8;
        REXLOG_INFO("dbz3 tablero b2: prueba: cambia la musica del tablero a ADX_US {}", PistaB2(g_musica));
      }
      VolcarEstado("prueba_dende_despues");
      REXLOG_INFO("dbz3 tablero b2: prueba Dende: barras 4 -> {} (max inicial {}), vida {}, short {}",
                  f.barras, f.barras_max, f.vida, f.vida_b2);
      break;
    }
  }
  // PRUEBA: DBZ3_TEST_B2_ALFOMBRA=1 lleva a Goku a una alfombra real. "ocupada" coloca un rival real en el destino.
  // Mide la animacion 12-15 y los 25 cuadros de espera; nunca usar estos fixtures para equivalencia con el original.
  static bool test_alf_done = false;
  if (!test_alf_done && std::getenv("DBZ3_TEST_B2_ALFOMBRA") && g_estado == kJuego && !g_fase_rival && !g_luchando &&
      !HilosOcupados() && !EscenaAbierta() && g_mensajes.empty() && g_elegir == 0 && g_premio_id == 0 && g_alf.i < 0 &&
      g_pend_j < 0 && (!std::getenv("DBZ3_TEST_B2_DENDE") || test_dende_done)) {
    for (size_t c = 1; c < g_d.casillas.size(); ++c) {
      if (g_d.casillas[c].tipo != 3 || g_d.casillas[c].destino <= 0) continue;
      if (FichaEn(int(c), false) >= 0 || FichaEn(int(c), true) >= 0) continue;
      int desde = -1;
      for (int v : g_d.casillas[c].vec)
        if (v > 0 && FichaEn(v, false) < 0 && FichaEn(v, true) < 0) { desde = v; break; }
      int i = -1;
      for (size_t k = 0; k < g_f.size(); ++k)
        if (g_f[k].jugador && !g_f[k].fuera && g_f[k].c == kGoku) { i = int(k); break; }
      if (desde < 0 || i < 0) continue;
      if (std::strcmp(std::getenv("DBZ3_TEST_B2_ALFOMBRA"), "ocupada") == 0) {
        const int destino = g_d.casillas[c].destino;
        if (destino <= 0 || destino >= int(g_d.casillas.size())) continue;
        auto rival = std::find_if(g_f.begin(), g_f.end(), [](const Ficha& f) { return Activa(f) && f.rival; });
        if (rival == g_f.end() || destino == desde) continue;
        rival->casilla = rival->desde = destino;
        REXLOG_INFO("dbz3 tablero b2: prueba alfombra ocupada: pieza {} bloquea casilla {}", rival->n, destino);
      }
      if (std::strcmp(std::getenv("DBZ3_TEST_B2_ALFOMBRA"), "aliada") == 0) {   // F1572 #15: aliado en el destino
        const int destino = g_d.casillas[c].destino;
        if (destino <= 0 || destino >= int(g_d.casillas.size()) || destino == desde) continue;
        if (FichaEn(destino, false) >= 0 || FichaEn(destino, true) >= 0) continue;
        auto aliado = std::find_if(g_f.begin(), g_f.end(), [](const Ficha& f) { return Activa(f) && f.jugador && f.c != kGoku; });
        if (aliado == g_f.end()) continue;
        aliado->casilla = aliado->desde = destino;
        REXLOG_INFO("dbz3 tablero b2: prueba alfombra aliada: pieza {} espera en la casilla {}", aliado->n, destino);
      }
      g_f[size_t(i)].casilla = g_f[size_t(i)].desde = desde;
      g_f[size_t(i)].movs = std::max(1, g_f[size_t(i)].movs);
      RecalcularSlots();
      test_alf_done = true;
      REXLOG_INFO("dbz3 tablero b2: prueba: alfombra: Goku de la casilla {} a la {}", desde, c);
      Mover(i, int(c));
      VolcarEstado("prueba_alfombra_programada");
      break;
    }
  }
  uint16_t mando = pressed;   // s9b: con el menu abierto el resto de la pantalla no recibe pulsaciones ni avanza
  if (g_menu > 0) pressed = 0;
  if (g_vuelta) pressed = 0;   // recolocacion andando (0x277470): sin mandos hasta que la pieza llega al centro
  if (g_llegada_aliada.pieza >= 0) {
    const auto p = g_llegada_aliada;
    if (g_estado != kJuego || size_t(p.pieza) >= g_f.size() || size_t(p.aliado) >= g_f.size()) {
      g_llegada_aliada = {};
    } else if (g_ahora >= p.fin && !g_menu) {
      g_llegada_aliada = {};
      Ficha& a = g_f[size_t(p.pieza)];
      Ficha& b = g_f[size_t(p.aliado)];
      if (Activa(a) && Activa(b) && a.casilla == b.casilla) {
        const size_t previos = g_hilos.size();
        SucesosDeContacto(a, b);
        // EU 0x236848 y 0x236A10: durante el T4 la camara sigue
        // a la pieza que llego, aunque FinDeAccion cambie g_sel.
        if (g_hilos.size() > previos) g_hilos[previos].foco_aliado = p.pieza;
        g_suceso = -1;
      }
      ResolverPasoJugadorB2(p.pieza, 0.f);
    }
    pressed = mando = 0;
  }
  if (g_cont_j >= 0 && g_ahora >= g_cont_t) {
    const int cj = g_cont_j, cr = g_cont_r;
    g_cont_j = g_cont_r = -1;
    Contacto(cj, cr);
  }
  const bool iris_resultado = g_b2_pal && g_res.activo && IrisActivo(t);
  if (!iris_resultado && g_estado == kJuego && g_menu == 0 && !g_vuelta && !std::getenv("DBZ3_TEST_B2_ALIADO")) CorrerHilos();
  // B2-P05: acabado el guion T5, FUN_00238250 devuelve la tarea a FUN_002360B0 estado 1.
  if (g_res.activo && (g_estado != kJuego || (!iris_resultado && !HilosOcupados()))) {
    const ResultadoPendiente rp = g_res;
    g_res = {};
    const bool valido = rp.pj < int(g_f.size()) && rp.pr < int(g_f.size());
    REXLOG_INFO("dbz3 tablero b2: B2-P05: guion T5 acabado; reaccion del perdedor{}",
                g_estado == kJuego && valido ? "" : " omitida (el guion cerro la fase)");
    if (g_estado == kJuego && valido) ResultadoResto(rp.pj, rp.pr, rp.mv, rp.ganador, rp.vida);
  }
  // PRUEBA de imagen (solo con DBZ3_TEST_B2_MENU=1): abre el DWU cuando el tablero ya esta libre, sin inyectar una
  // tecla al guest. Permite comparar el panel en el mismo punto con PCSX2 sin que el auto-movimiento empiece un combate.
  static bool test_menu_abierto = false;
  if (!test_menu_abierto && std::getenv("DBZ3_TEST_B2_MENU") && g_estado == kJuego && !g_luchando && !g_fase_rival &&
      !HilosOcupados() && !EscenaAbierta() && g_mensajes.empty() && g_premio_id == 0 && g_elegir == 0) {
    test_menu_abierto = true;
    g_menu = std::getenv("DBZ3_TEST_B2_MENU_CONFIRM") ? 2 : 1;
    g_menu_sel = 0;
    g_yn_sel = 1;
    g_menu_t = t;
    REXLOG_INFO("dbz3 tablero b2: menu abierto (prueba{})", g_menu == 2 ? ", confirmacion" : "");
  }
  // PRUEBA heredada de la ruta de audio base (no representa Cuadrado en PAL).
  static bool test_buscar_sonido = false;
  if (!g_b2_pal && !test_buscar_sonido && std::getenv("DBZ3_TEST_B2_BUSCAR") && g_estado == kJuego && !g_menu && !g_luchando &&
      !g_fase_rival && !HilosOcupados() && !EscenaAbierta() && g_mensajes.empty() && g_premio_id == 0 && g_elegir == 0 &&
      g_sel >= 0 && g_sel < int(g_f.size()) && g_f[size_t(g_sel)].c == kGoku) {
    test_buscar_sonido = true;
    SonidoBuscarB2(g_f[size_t(g_sel)]);
    REXLOG_INFO("dbz3 tablero b2: prueba: sonido de buscar de Goku verificado");
  }
  // PRUEBA (dsSAIBAMAN, solo DBZ3_TEST_B2_SAIBAMAN=N): choque con el primer Saibaman del #YDW cuyo
  // modo de sprites sea N (1 = la variante de color de la fase I; 0-4 en IV/IX). Es el mismo Contacto
  // que un choque normal, con su T4/T5 y su combate: no inventa el rival ni su color.
  static bool test_saibaman = false;
  if (!test_saibaman && std::getenv("DBZ3_TEST_B2_SAIBAMAN") && g_estado == kJuego && !g_menu && !g_luchando &&
      !g_fase_rival && !HilosOcupados() && !EscenaAbierta() && g_pend_j < 0 && g_elegir == 0 &&
      g_sel >= 0 && g_sel < int(g_f.size()) && g_f[size_t(g_sel)].jugador) {
    const int want = std::atoi(std::getenv("DBZ3_TEST_B2_SAIBAMAN"));
    for (size_t i = 0; i < g_f.size(); ++i) {
      Ficha& r = g_f[i];
      if (r.c == kSaibaman && r.modo == want && !r.fuera) {
        test_saibaman = true;
        if (r.oculta) {   // pieza que aun no ha salido por su guion: se saca solo para esta prueba
          r.oculta = false;
          r.bando |= 4;
          REXLOG_INFO("dbz3 tablero b2: prueba: pieza {} (Saibaman modo {}) estaba oculta: se activa para el choque",
                      int(i), want);
        }
        g_pend_mov = g_sel;
        REXLOG_INFO("dbz3 tablero b2: prueba: contacto con el Saibaman modo {} (pieza {})", want, int(i));
        Contacto(g_sel, int(i));
        break;
      }
    }
  }
  // Prueba dirigida de transiciones: una vez por proceso, tras los guiones iniciales.
  // No acredita el recorrido hasta la orden de cierre ni el resultado de sus combates.
  static bool cierre_probado = false;
  if (!cierre_probado && g_estado == kJuego && !HilosOcupados() && !EscenaAbierta() &&
      g_elegir == 0 && !g_luchando && g_pend_j < 0 && g_mensajes.empty()) {
    if (const char* v = std::getenv("DBZ3_TEST_B2_CIERRE")) {
      const std::string s = v;
      if (s == "9" || s == "11" || s == "10-1" || s == "10-0") {
        cierre_probado = true;
        g_estado = s == "10-0" ? kPerdida : kGanada;
        g_fase_sig = s == "9" ? std::min(g_d.fase + 1, kFases - 1) : -1;
        g_cierre_esc = s == "9" ? CierreEscena::kEscena9 : s == "11" ? CierreEscena::kEscena11 :
                       s == "10-1" ? CierreEscena::kEscena10Dato1 : CierreEscena::kEscena10Dato0;
        g_cierre_paso = 0;
        REXLOG_INFO("dbz3 tablero b2: prueba CIERRES dirigida: {} (sin acreditar recorrido)", s);
      }
    }
  }
  // DS131: en las pantallas de fin de partida (GAME OVER / fase completada) la A del piloto no puede depender de los
  // guiones: si quedo algun hilo del combate, HilosOcupados() la bloqueaba y la prueba se quedaba en GAME OVER.
  const bool fin_partida = g_estado == kPerdida || g_estado == kGanada;
  if (std::getenv("DBZ3_TEST_B2_OBJETOS") && test_objeto_paso > 0) auto_on = false;
  if (g_ahora < test_dende_quieto) auto_on = false;
  if (auto_on && g_menu == 0 && !g_vuelta && (fin_partida || (!HilosOcupados() && !EscenaAbierta())) &&
      t - g_auto_t > 1.4f) {
    g_auto_t = t;
    // EU 0x294660 FUN_00294660 prepara la salida de fase completada; en derrota no
    // se debe reutilizar ese avance. La prueba encadenada escoge explícitamente
    // "Reintentar" (la acción A del menú de resultado del port) para reiniciar esta fase.
    if (g_estado == kPerdida) pressed |= kA;
    else if (g_estado == kGanada) {
      if (!(std::getenv("DBZ3_TEST_B2_E11_FIJO") && g_cierre_esc == CierreEscena::kEscena11)) pressed |= kA;   // PRUEBA: deja correr el epilogo
    }
    // Pruebas visuales: conservar el piloto de dialogos/aliados, pero esperar
    // las teclas del escenario en el tablero, sin iniciar un contacto antes.
    else if (g_estado == kPrepara || (!g_vista && !std::getenv("DBZ3_TEST_B2_SIN_MOVIMIENTO"))) Auto();
  }
  // B2 no tiene pantalla de preparacion: entra con las piezas ocultas y su guion abre la ventana "Stage N" del disco.
  if (g_estado == kPrepara && !g_d.piezas.empty()) Empezar();
  const bool prepara = g_estado == kPrepara;
  Lienzo dende{ImVec2(), 0};
  DibTablero(dl, a, t, prepara, &dende);
  // La apertura revela el mundo (incluido Goku). El texto del nuevo
  // dialogo y el selector van encima. El cierre sigue cubriendo todo.
  if (REXCVAR_GET(dbz3_tablero_hd) && (g_iris_pend || !g_iris_cierra) && IrisActivo(t) &&
      (g_esc.abierta || g_elegir > 0 || !g_mensajes.empty())) {
    DibIris(dl, a, t);
    iris_dibujado = true;
  }
  if ((g_estado == kGanada || g_estado == kPerdida) && g_cierre_esc != CierreEscena::kNinguno &&
      !std::getenv("DBZ3_TEST_B2_ROTULO")) return DibujarCierre(dl, a, t, pressed);
  // PRUEBA de imagen: mantiene la eleccion de aliados visible y no avanza guiones/partida. "lista" deja la ventana tal
  // cual (sin marcar ni confirmar), para parear con los savestates de A2, que estan en ese estado.
  if (const char* modo_aliado = std::getenv("DBZ3_TEST_B2_ALIADO")) {
   if (g_estado == kJuego && !prepara && g_d.aliados_ama.size() >= 71) {
    std::vector<int> lista;
    for (int k : g_cand)
      if (k >= 0 && k < int(g_f.size()) && g_f[size_t(k)].fuera) lista.push_back(k);
    if (!lista.empty()) {
      auto_on = false;
      g_esc_auto = false;
      const bool solo_lista = std::string(modo_aliado) == "lista";
      const size_t marcado = std::min<size_t>(4, lista.size() - 1);   // fila visible de Krillin en fase I
      g_comp = solo_lista ? 0 : int(marcado);   // la lista original arranca con el cursor en la primera fila
      if (solo_lista) {
        g_marcadas.clear();
        g_conf = -1;
        if (g_elegir <= 0) g_elegir = (g_d.fase == 3 || g_d.fase == 4 || g_d.fase == 8) ? 2 : 1;
      } else {
        g_elegir = 1;
        g_marcadas.assign(1, lista[marcado]);
        g_conf = 1;
        g_conf_t = 1.0f;
      }
      DibAliados01(dl, a, t, lista);
      static bool trazado = false;
      if (!trazado) {
        REXLOG_INFO("dbz3 tablero b2: prueba: confirmacion de aliado dibujada {}", Nombre(g_f[size_t(lista[marcado])]));
        trazado = true;
      }
      return 0;
    }
   }
  }
  if (!prepara && !g_mensajes.empty()) {   // ventana de mensaje del script, en la pantalla de 640x448 del original
    if (g_mensaje_t < 0) g_mensaje_t = t;
    const Lienzo L = LienzoDe(a);
    // D_CLEAR (ELF 0x26F280 -> 0x26EFC0 -> 0x26ED50 -> 0x26EB00): la ventana del CMN 402 tiene tres juegos de 8 piezas
    // (entrar 0x33+3k, reposo 0x34+3k, salir 0x35+3k). Cada pieza dura lo que dice su lista A (FUN_00245C00); el juego
    // de cada fase se pinta hasta la duracion MAXIMA de sus 8 piezas, avanzando el fotograma por cuadro de 60 Hz. La 8.a
    // no tiene textura y oscurece la pantalla (velo negro del port). Antes solo se pintaba la pieza de entrada y se
    // borraba la ventana de golpe; ahora entra, reposa y sale como la tarea original.
    const float c = (t - g_mensaje_t) * 60.0f;
    const bool hay = g_d.hud_ama.size() > 74;
    auto dur_pieza = [&](int i) {
      return i >= 0 && i < int(g_d.hud_ama.size()) ? std::max(1.0f, g_d.hud_ama[size_t(i)].dur) : 10.0f;
    };
    auto dur_juego = [&](int base) {
      float d = 1.0f;
      for (int p = 0; p < 8; ++p) d = std::max(d, dur_pieza(base + 3 * p));
      return d;
    };
    const float dur_sal = dur_juego(0x35);
    if (hay) {
      // PUL-B2 (dbz3_b2_fx_nativo): la 8.a pieza (0x48/0x49/0x4A = 72/73/74, sin textura, caja 644x452 en 320,224) ES el velo:
      // color +0xC = 0xFF141414 (20,20,20) con el alfa de su lista B: entra 0 -> 0,5 en 30 cuadros, reposa a 0,5 y sale
      // 0,5 -> 0 en 20. Las demas piezas, con el color de su lista B (#51-53 alfa 0, #69-71 alfa 0,8). Sin el ajuste, el velo
      // negro de antes (alfa 100/255 en 20 cuadros, fijo al cerrar) y las piezas sin lista B.
      const bool fxm = REXCVAR_GET(dbz3_b2_fx_nativo);
      const float dur_ent = dur_juego(0x33);
      const float cs = (t - g_msg_cierre) * 60.0f;
      if (fxm) {
        const int pv = g_msg_cerrando ? 0x4A : c < dur_ent ? 0x48 : 0x49;
        const Datos::Sprite& velo = g_d.hud_ama[size_t(pv)];
        const float cv = g_msg_cerrando ? std::min(cs, dur_pieza(pv) - 1.0f) : c < dur_ent ? std::min(c, dur_pieza(pv) - 1.0f) : -1.0f;
        const uint32_t k = velo.recortes.empty() ? 0xFF141414u : velo.recortes.front().col;
        const ImU32 col = TintB(IM_COL32((k >> 16) & 0xFF, (k >> 8) & 0xFF, k & 0xFF, 255), velo, cv);
        dl->AddRectFilled(ImVec2(0, 0), ImGui::GetIO().DisplaySize, col);
        PulB2Log(3, "ventana de mensaje del tablero: velo = pieza #72-74 del CMN 402 (20,20,20; alfa 0 -> 0,5 en 30, salida en 20) "
                    "y piezas con su lista B (FUN_0026efc0 / 0026ed50 / 0026eb00)");
      } else {
        dl->AddRectFilled(ImVec2(0, 0), ImGui::GetIO().DisplaySize,
                          IM_COL32(0, 0, 0, g_msg_cerrando ? 100 : int(100 * std::min(1.0f, c / 20.0f))));
      }
      // PUL-B2: FUN_0023b640 mete cada pieza en la lista de dibujo ordenada por z (FUN_00238a70, mayor z primero) y
      // FUN_0023a9f0 la recorre desde la cabeza: velo 800, panel 700, marco 600, piezas 500 y 400 = de la 7.a a la 0.
      // Con el ajuste, ese orden (antes 0 -> 7: el panel de alfa 0,8 tapaba la pieza 1). La 7.a no tiene textura: DibSpUno no
      // pinta nada (sp.tex < 0) y el velo va arriba con AddRectFilled.
      if (!g_msg_cerrando) {
        if (c < dur_ent) {
          // EU 0x26EFC0 FUN_0026efc0 (entrada: piezas 0x33+3k; el fotograma se para en el ultimo)
          for (int q = 0, p; q < 8 && (p = fxm ? 7 - q : q, true); ++q) DibHudSpB(dl, 0x33 + 3 * p, L, std::min(c, dur_pieza(0x33 + 3 * p) - 1.0f));
        } else {
          // EU 0x26ED50 FUN_0026ed50 (reposo: piezas 0x34+3k)
          for (int q = 0, p; q < 8 && (p = fxm ? 7 - q : q, true); ++q) DibHudSpB(dl, 0x34 + 3 * p, L, c - dur_ent);
        }
      } else {
        // EU 0x26EB00 FUN_0026eb00 (salida: piezas 0x35+3k; al acabar su duracion la ventana desaparece)
        for (int q = 0, p; q < 8 && (p = fxm ? 7 - q : q, true); ++q) DibHudSpB(dl, 0x35 + 3 * p, L, std::min(cs, dur_pieza(0x35 + 3 * p) - 1.0f));
      }
    }
    if (!g_msg_cerrando)
      for (int k : g_mensajes.front()) DibSp(dl, g_d.textos, g_tloc, k, L, c);
    // s9: en B2 la ventana de fase ("Stage 1 / Get the Dragon Balls before Nappa!") se queda hasta que pulsas X: la orden
    // 39 que le sigue en el guion es esa espera (medido: 14 s en pantalla hasta pulsar). Si el guion sigue con una 39, la
    // ventana no se quita sola y esa misma X la cierra y acaba la espera; el temporizador de 3 s queda para la prueba
    // automatica y para las ventanas sin 39.
    bool sigue39 = false;
    for (const Hilo& h : g_hilos) {
      const auto& g = g_d.guiones[size_t(h.guion)];
      if (h.i < g.size() && g[h.i][1] == 39) sigue39 = true;
    }
    // EU 0x26F280 FUN_0026f280 (arranque del cierre: la tarea pasa por 0x26EFC0/0x26ED50 y, con +0x40 = 1, por 0x26EB00)
    if (!g_msg_cerrando && ((pressed & kA) || (t - g_mensaje_t > 3.0f && (!sigue39 || auto_on)))) {
      if (pressed & kA)
        for (Hilo& h : g_hilos) {
          const auto& g = g_d.guiones[size_t(h.guion)];
          if (h.i < g.size() && g[h.i][1] == 39) ++h.i;
        }
      g_msg_cerrando = true;
      g_msg_cierre = t;
      pressed &= uint16_t(~kA);
    } else if (g_msg_cerrando && t - g_msg_cierre >= dur_sal / 60.0f) {
      g_mensajes.erase(g_mensajes.begin());
      g_msg_cerrando = false;
      g_msg_cierre = -10;
      g_mensaje_t = g_mensajes.empty() ? -10 : t;   // si hay otra, entra con su propia D_CLEAR
    }
  }
  if (!prepara && g_mensajes.empty() && g_premio_id > 0 && !IrisActivo(t)) {   // orden 70: ventana "Get skill!" (la de la nave); S1-F01.2: tras el iris
    if (g_premio_t < 0) {
      g_premio_t = t;
      if (std::getenv("DBZ3_TEST_B2_ORDENES")) REXLOG_INFO("dbz3 tablero b2: prueba: premio visible");
      // S1-F01.4, PRUEBA: DBZ3_TEST_B2_PREMIO=<ID de B2> cambia la capsula del premio (193 = la ficha dorada)
      if (const char* p = std::getenv("DBZ3_TEST_B2_PREMIO")) g_premio_id = std::max(1, std::atoi(p));
    }
    const float c = (t - g_premio_t) * 60.0f / Lento();   // S1-F01.4: DBZ3_TEST_B2_LENTO tambien la frena (capturas)
    // s9b: cartel "Get skill!" y despues la ficha de la capsula (Skill Z Sheet), como en el original (medido en PCSX2): A salta el
    // cartel, X / cruceta da la vuelta a la ficha y A / Y la cierran. Los 30 cuadros NO son un bloqueo de la entrada: es
    // el segundo sonido del cartel (FUN_002A3E90: con 30.0 < contador y +0x3C == 0 reproduce tipo 0 id 1 una sola vez).
    // PRUEBA: DBZ3_TEST_B2_VENTANA=s deja la ventana s segundos en la prueba automatica (para capturarla; 4 por defecto)
    static const float auto_s = std::getenv("DBZ3_TEST_B2_VENTANA") ? float(std::atof(std::getenv("DBZ3_TEST_B2_VENTANA")))
                                                                     : 4.0f;
    const bool cierra = dbz3::pasarela::nave::VentanaPremio(dl, a, g_premio_id, c, pressed, (auto_on || test_diez) && t - g_premio_t > auto_s - 1.2f);   // B2-06: la prueba de 10 la cierra como A
    if (cierra) {
      dbz3::pasarela::nave::GanarCapsula(g_premio_id);
      dbz3::pasarela::nave::DesbloquearEvento(g_premio_id);   // A-nave: el tablero dispara los sucesos de desbloqueo (FUN_002831F0)
      REXLOG_INFO("dbz3 tablero b2: orden 8/70: ventana cerrada, capsula {} al inventario", g_premio_id);
      g_premio_id = 0;
      g_premio_t = -10;
      pressed &= uint16_t(~kA);
    }
  }
  if (!prepara && g_mensajes.empty() && g_premio_id == 0 && g_espera_x) {   // orden 39: espera a A, sin dibujo
    static float desde = -10;
    if (desde < 0) desde = t;
    if ((pressed & kA) || (auto_on && t - desde > 1.0f)) {
      g_espera_x = false;
      desde = -10;
      pressed &= uint16_t(~kA);
      REXLOG_INFO("dbz3 tablero b2: orden 39: A pulsado, sigue el guion");
    }
  }
  if (!(g_esc.abierta && g_esc.comic)) {   // el panel comico no lleva el marcador ni los avisos
    DibHud(dl, a, t);
    DibAviso(dl, a, t);
  }
  g_esc_auto = auto_on;
  const bool intro = g_esc.abierta && g_esc.teatro && g_esc.numero == 155;   // en la intro START es saltarla (FUN_002a5330)
  DibEscena(dl, a, t, pressed, false, dende.s > 0 ? &dende : nullptr);
  if (g_estado == kJuego && !g_luchando) {   // s9b: salida siempre posible: Y (triangulo) abre el menu en cualquier momento;
    // START tambien donde no es "aceptar" (guiones, ventanas, fase enemiga)
    const bool start_libre = !intro && (g_fase_rival || HilosOcupados() || EscenaAbierta() || !g_mensajes.empty() ||
                                        g_premio_id > 0 || g_espera_x);
    if (g_menu == 0 && ((mando & kY) || ((mando & kStart) && start_libre)) && t - g_turno_t >= 0.6f) {
      g_menu = 1;
      g_menu_sel = 0;
      g_menu_t = t;
      REXLOG_INFO("dbz3 tablero b2: menu abierto");
      pressed = 0;
      mando = 0;
    }
    if (g_menu > 0) return MenuTablero(dl, a, t, mando) ? 1 : 0;
  }
  // EU 0x2A2550 FUN_002a2550 (tarea de eleccion de aliados de la orden 69)
  if (g_estado == kJuego && g_elegir > 0 && !EscenaAbierta() && g_mensajes.empty()) {
    // orden 69: como el original (tarea 0x2A2550), las fichas libres en fila y "quedan N"; A elige, las elegidas salen
    // al tablero en su casilla del #YDW. El panel y el cursor son los del original: dib() usa el #AMA 399 (aliados_ama) y
    // las texturas DATA_<idioma> 184 (0-2 marco, 35 cursor, 38/43 casilla, 45+51 etiquetas), medido en LUNA17/INFORME.md
    // bloque 4 (marca de aliado, animacion 0x2B) y bloque 3 (cursor del "Is this okay?").
    std::vector<int> libres;
    for (int c : g_cand)
      if (g_f[size_t(c)].fuera) libres.push_back(c);
    if (libres.empty()) {
      g_elegir = 0;
      return 0;
    }
    const int n = int(libres.size());
    g_comp = std::clamp(g_comp, 0, n - 1);
    // Encargo 01: la ventana de CMN 399 + DATA_<idioma> 184 sustituye al recuadro propio. Si el banco no esta
    // (otra ISO), DibAliados01 devuelve false y se queda el panel de antes: nunca se pierde la eleccion.
    const bool nativo01 = DibAliados01(dl, a, t, libres);
    if (!nativo01) {
      if (REXCVAR_GET(dbz3_tablero_hd))
        dl->AddRectFilled({0, 0}, ImGui::GetIO().DisplaySize, IM_COL32(45, 40, 145, 179));
      dl->AddRectFilled(a.At(90, 300), a.At(1110, 700), IM_COL32(8, 18, 54, 225), 16 * a.s);
      dl->AddRect(a.At(90, 300), a.At(1110, 700), IM_COL32(120, 170, 255, 230), 16 * a.s, 0, 3 * a.s);
      for (int i = 0; i < n; ++i) {
        const float w = i == g_comp ? 118.0f : 70.0f, x = 600 + (float(i) - float(g_comp)) * 76.0f +
                                                           (i > g_comp ? 26.0f : i < g_comp ? -26.0f : 0.0f);
        if (x < 170 || x > 1030) continue;
        DibFicha(dl, g_f[size_t(libres[size_t(i)])], a.At(x, i == g_comp ? 565.0f : 540.0f), w * a.s, t,
                 i == g_comp ? IM_COL32_WHITE : IM_COL32(150, 150, 170, 230));
      }
    }
    char q[96];
    std::snprintf(q, sizeof(q), T::T("Elige aliado (quedan %d)", "Choose an ally (%d left)"), g_elegir);
    // s9: con la ventana nativa el aviso va ya en la nube (frase + "quedan N"): el texto propio la tapaba
    if (!nativo01) S::MenuText(dl, a.At(600, 350), 38 * a.s, q, true, false);
    if (!nativo01)
      S::MenuText(dl, a.At(600, 640), 36 * a.s, Nombre(g_f[size_t(libres[size_t(g_comp)])]).c_str(), true, false);
    if (!nativo01) S::HelpLine(dl, a.At(600, 845), 34 * a.s, {{"LB", ""}, {"RB", T::T("Aliado", "Ally")}, {"A", T::T("Elegir", "Choose")}});
    const bool marcado = std::find(g_marcadas.begin(), g_marcadas.end(), libres[size_t(g_comp)]) != g_marcadas.end();
    const int quedan = g_elegir - int(g_marcadas.size());
    if (g_conf >= 0) {                                   // EU 0x2A1640 FUN_002a1640: "Is this okay?"
      g_conf_t += 1.0f / 60.0f;
      // B2-FX-02 (dbz3_b2_fx_nativo): FUN_002a1640 estado 1 no lee mandos hasta que entran el marco y los textos (#10, #68);
      // al elegir, las salidas (g_cierre_modo) corren sin mandos y solo al acabar se hace lo de antes (Si / No).
      const bool fx_conf = REXCVAR_GET(dbz3_b2_fx_nativo);
      bool repite = false;
      if (fx_conf && g_cierre_modo) {
        if ((t - g_cierre_t) * 60.0f < CierreAliadosCuadros(g_cierre_modo)) return 0;
        repite = true;
        pressed = g_cierre_modo == 2 ? kB : kA;
        if (g_cierre_modo == 1) g_conf = 0;
        g_cierre_modo = 0;
        REXLOG_INFO("dbz3 tablero b2: B2-FX-02: cierre del selector de aliados acabado ({})", pressed == kA ? "si" : "no");
      } else if (fx_conf && g_conf_t * 60.0f < std::max(g_d.aliados_ama[10].dur, g_d.aliados_ama[68].dur)) {
        pressed = 0;
      }
      if (!repite && (pressed & (kUp | kDown | kLeft | kRight))) {
        g_conf = 1 - g_conf;
        if (fx_conf && !auto_on) SonidoCanal(0, 2);   // PUL-B2: FUN_002a1640 estado 2, mover = 2
      }
      if (!repite && auto_on && g_conf_t > 0.8f) g_conf = 0, pressed |= kA;
      if (fx_conf && !repite && (pressed & (kA | kB | kStart))) {
        g_cierre_modo = ((pressed & kB) || g_conf == 1) ? 2 : 1;
        g_cierre_t = t;
        // PUL-B2: FUN_002a1640: "This is okay." = 0, "No" o Triangulo = 5 (canal 0)
        if (!auto_on) SonidoCanal(0, g_cierre_modo == 1 ? 0 : 5);
        return 0;
      }
      if ((pressed & kB) || ((pressed & (kA | kStart)) && g_conf == 1)) {   // No / cancelar: se desmarca el ultimo
        g_marcadas.pop_back();
        g_conf = -1;
      } else if (pressed & (kA | kStart)) {              // This is okay.
        g_conf = -1;
        std::vector<int> ms;
        ms.swap(g_marcadas);
        g_elegir = 0;
        g_comp = 0;
        int orden_aliado = 0;
        for (int im : ms) {
          Ficha& c = g_f[size_t(im)];
          // A2b: el aliado sale en la casilla 1, 2... SEGUN EL ORDEN EN QUE SE ELIGIO, no en la de su T2 (medido en PCSX2 en las
          // fases IV-VII: Gohan 2 -> 1, Goten 2 -> 2; fase VII Gohan 3 -> 1)
          if (++orden_aliado < int(g_d.casillas.size())) c.casilla = c.desde = orden_aliado;
          c.fuera = false;
          c.jugador = true;
          c.movs = c.movs_turno = 1;
          c.brote_t = t;
          RankIncorporar(c);
          REXLOG_INFO("dbz3 tablero b2: aliado elegido: {} (casilla {}), quedan {}", Nombre(c), c.casilla, 0);
          // A2: S5-A1 disparaba aqui el contacto {Goku, aliado} y dejaba a Goku sin movimientos; era un error de lectura del
          // savestate 3 (Goku ya se habia movido). Medido en las fases I-IX (A2\sstates): al confirmar, ningun guion; Goku, con su
          // "1" y la flecha roja, es la ficha seleccionada; el contacto sale cuando una ficha se mueve a la casilla de la otra.
        }
        RecalcularSlots();
        {   // R21 FLUJO: traza agregada del orden de eleccion (ms esta vivo en este ambito)
          std::string s_aliados;
          for (size_t i = 0; i < ms.size(); ++i) {
            if (i) s_aliados += ", ";
            s_aliados += Nombre(g_f[size_t(ms[i])]);
          }
          REXLOG_INFO("dbz3 tablero b2: aliados confirmados en orden: {}", s_aliados);
        }
        for (size_t i = 0; i < g_f.size(); ++i)
          if (g_f[i].n == 1 && !g_f[i].fuera) g_sel = int(i);
      }
      return 0;
    }
    // lista: arriba/abajo (tambien izquierda/derecha y LB/RB), sin dar la vuelta; X marca, Triangulo desmarca la fila marcada
    // PUL-B2 (dbz3_b2_fx_nativo): sonidos de FUN_002a1e30 por el canal 0: mover 2, en el tope 6; X sin marcar 3 y marcada 6;
    // Triangulo marcada 5 y sin marcar 6. Sin el ajuste, en silencio como antes.
    const bool son_sel = REXCVAR_GET(dbz3_b2_audio_fiel) && !auto_on;
    if (son_sel) {
      const bool sube = pressed & (kLeft | kLB | kUp), baja = pressed & (kRight | kRB | kDown);
      if (sube || baja) SonidoCanal(0, (sube && g_comp == 0) || (baja && g_comp == n - 1) ? 6 : 2);
      else if (pressed & (kA | kStart)) SonidoCanal(0, !marcado && quedan > 0 ? 3 : 6);
      else if (pressed & kB) SonidoCanal(0, marcado ? 5 : 6);
      if (pressed & (kUp | kDown | kLeft | kRight | kLB | kRB | kA | kStart | kB))
        PulB2Log(9, "sonidos del selector de aliados: mover 2 / tope 6, marcar 3, desmarcar 5, no se puede 6, okay 0 (FUN_002a1e30, FUN_002a1640)");
    }
    if ((pressed & (kLeft | kLB | kUp)) && g_comp > 0) --g_comp;
    if ((pressed & (kRight | kRB | kDown)) && g_comp < n - 1) ++g_comp;
    // PRUEBA (auto): con 2+ aliados, si el cursor esta en una fila ya marcada baja a la primera sin marcar; si no, la A
    // automatica no marcaba la segunda y las fases IV, V y IX se quedaban en la eleccion (log "quedan 1" y 5 min parado).
    if (auto_on && quedan > 0) {
      auto marcada_en = [&](int idx) { return std::find(g_marcadas.begin(), g_marcadas.end(), idx) != g_marcadas.end(); };
      if (marcada_en(libres[size_t(g_comp)])) {
        for (int k = 1; k < n; ++k) {
          const int j = (g_comp + k) % n;
          if (!marcada_en(libres[size_t(j)])) { g_comp = j; break; }
        }
      }
    }
    if (auto_on) pressed |= kA;
    if ((pressed & (kA | kStart)) && !marcado && quedan > 0) {
      g_marcadas.push_back(libres[size_t(g_comp)]);
      REXLOG_INFO("dbz3 tablero b2: aliado marcado: {}, quedan {}", Nombre(g_f[size_t(libres[size_t(g_comp)])]), g_elegir - int(g_marcadas.size()));
      if (int(g_marcadas.size()) == g_elegir) {
        g_conf = 1;
        g_conf_t = 0;
      }
    } else if ((pressed & kB) && marcado) {
      g_marcadas.erase(std::find(g_marcadas.begin(), g_marcadas.end(), libres[size_t(g_comp)]));
    }
    return 0;
  }
  if (g_estado == kJuego && (HilosOcupados() || EscenaAbierta() || g_alf.i >= 0)) return 0;   // el guion o la alfombra mandan
  if (g_estado == kJuego && g_turno_prepara) CompletarTurnoJugador();
  if (g_estado == kJuego && g_d.fase == 3 && std::getenv("DBZ3_TEST_B2_MARCA")) {
    static bool pedida = false;
    if (!pedida && g_turno == 1) {
      // Arranca IV/304 en su reparto real de escena sin recorrer el combate y guion anteriores.
      pedida = true;
      for (Ficha& f : g_f) {
        if (f.n == 3) { f.jugador = true; f.fuera = f.oculta = false; f.movs = 1; RankIncorporar(f); }
        if (f.n == 23) { f.fuera = f.oculta = false; f.casilla = 7; f.acciones = 1; }
      }
      RecalcularSlots();
      Guion(304, 0);
      return 0;
    }
  }
  if (g_estado == kJuego && g_fase_rival && g_pend_j < 0 && g_menu == 0 && !g_vuelta && !HilosOcupados() &&
      g_vuelta_pend < 0 && g_2contacto < 0) {
    FaseRival();
    if (g_turno_prepara) return 0;
    if (g_fase_rival && g_pend_j < 0) return 0;
  }
  // Cartel legado solo para DBZ3_TEST_B2_ROTULO o un desenlace sin escena asignada.
  if (g_estado == kGanada || g_estado == kPerdida) {
    const bool gana = g_estado == kGanada;
    dl->AddRectFilled(ImVec2(0, 0), ImGui::GetIO().DisplaySize, IM_COL32(0, 0, 0, 120));
    if (!gana && g_tgo) {   // "GAME OVER" del original (404 #0)
      const float w = 860, h = w * g_tgo.h / g_tgo.w;
      dl->AddImage(g_tgo.id(), a.At(600 - w * 0.5f, 380 - h * 0.5f), a.At(600 + w * 0.5f, 380 + h * 0.5f));
    } else {
      S::MenuText(dl, a.At(600, 380), 64 * a.s, gana ? T::T("¡Fase completada!", "Stage complete!") : "GAME OVER", true, false);
    }
    if (gana) {   // las Bolas conseguidas en esta fase
      float x = 560;
      for (int n = 0; n < 7; ++n) {
        if (!((g_bolas & ~g_bolas_ini) >> n & 1)) continue;
        DibIcono(dl, 2, a.At(x, 440), a.At(x + 80, 520), ImVec4(40.0f * float(n), 0, 40.0f * float(n + 1), 40));
        x += 90;
      }
    }
    S::HelpLine(dl, a.At(600, 845), 34 * a.s, {{"A", gana ? T::T("Siguiente fase", "Next stage") : T::T("Reintentar", "Retry")},
                                               {"Y", T::T("Salir", "Quit")}});
    if (pressed & kY) return 1;
    if (pressed & (kA | kStart)) {
      if (gana && g_fase_sig < 0 && (g_bolas & 0x7F) == 0x7F) {   // orden 42 (fase IX) con las 7 Bolas   // las 7 Bolas tras la fase IX: Shenron
        g_estado = kDeseo;
        g_deseo = 0;
        g_shen = 0;
        SortearDeseos();
        REXLOG_INFO("dbz3 tablero b2: Shenron: {} deseos", g_tdeseos.size());
        return 0;
      }
      if (gana && g_fase_sig < 0) {   // orden 42 sin las 7 Bolas: el original borra la partida del Mundo Dragon
        g_bolas = 0;
        GuardarProgreso("tablero_b2_bolas", 0);
        GuardarProgreso("tablero_b2_fase", 0);  GuardarBanderas(true);  BorrarEstadoFase();
      }
      const int f = gana ? (g_fase_sig >= 0 ? g_fase_sig : 0) : g_d.fase;
      if (!gana) REXLOG_INFO("dbz3 tablero b2: reintento de la fase {} (A en GAME OVER)", f + 1);
      if (Cargar(f)) Preparar();
    }
    return 0;
  }
  // SHENRON §3.1c: el bit de la Bola se enciende al terminar la pose de recogida, no al pulsar (b2.c:217107-217111).
  if (g_bola_pend >= 0 && g_ahora >= g_bola_pend_t) {
    g_bolas |= 1 << g_bola_pend;
    GuardarProgreso("tablero_b2_bolas", g_bolas);
    REXLOG_INFO("dbz3 tablero b2: Bola {} guardada al terminar la pose (bolas {:#x})", g_bola_pend + 1, g_bolas);
    g_bola_pend = -1;
  }
  if (g_estado == kDeseo) {   // Shenron (dw_shenglong.c): su ventana (CMN 850 en el sitio del #AMA 849) con sus frases
    // (537) y la lista de deseos en las 3 filas del #AMA (284, 320, 356), delante de Shenron en 3D (modelo de B2, CMN 327).
    // DS23: los #SPX 329/331/332 NO son efectos cargables de esta copia. Se leyeron sus cadenas: son scripts de escena
    // que apuntan a "/CDROM/JP/SYSTEM/SCR/SH/SHB01*.adx", ".../B_01.AMB", ".../BSE01.*", y esas rutas no existen en la
    // ISO EU (solo trae los 7 AFS, el .SFD y los .IRX); en b2.c no se localizaron referencias directas a las entradas
    // 329/331/332 (0x149/0x14B/0x14C). La escena real de B2 es 327/328, que ya se carga aqui (sitio hijo 0, Bolas
    // 7/8/9, animacion 3).
    if (!g_shen_cargado) {   // una vez: Shenron (CMN 327: #AMO 0 + #AMT 1) con su animacion (CMN 328 hijo 3, #AMM de 8
      // huesos: 290, 240 y 400 cuadros; la 2, la de 400, en bucle) y el cielo de la escena del deseo (CMN 328 hijo 1, #AMT
      // del sitio: nubes y suelo)
      g_shen_cargado = true;
      if (std::getenv("DBZ3_TEST_B2_SPX329"))   // PRUEBA: en que cuadro pide el #SPX 329 sus textos
        for (int k = 0; k < 20000 && !SpxAvanzar(329, 5); ++k) {}
      AfsPs2 cmn;
      if (cmn.Abrir(IsoB2(), "DATA_CMN.AFS")) {
        const std::vector<uint8_t> a327 = cmn.Entrada(327), a328 = cmn.Entrada(328);
        const bool cuerpo_gs = REXCVAR_GET(dbz3_b2_shenron_cuerpo_pal);
        g_shen_mod = ps2::CargarSuelto(HijoAmb(a327, 0), HijoAmb(a327, 1), true, false, false, false, false, cuerpo_gs);
        g_shen_amo = HijoAmb(a327, 0);   // POST/B2-P13-HD: nombres de los huesos
        for (int l = 0; l < 2 && g_shen_mod.esq; ++l) {   // los bigotes no van en el modelo del cuerpo: son otro #AMO cada uno
          g_shen_hige[l] = ps2::CargarSuelto(HijoAmb(a327, uint32_t(2 + l)), HijoAmb(a327, 1), true);
          if (!g_shen_hige[l].esq) continue;
          g_shen_hige[l].esq->centro = g_shen_mod.esq->centro;   // mismo origen que el cuerpo
          g_shen_hige[l].esq->peso0_al_padre = true;   // el anillo de la raiz trae peso 0 y sigue a la cabeza
          for (int k = 0; k < 3; ++k) {
            g_shen_hige_anim[l][k] = ps2::LeerAnim(HijoAmb(a328, uint32_t(4 + l)), uint32_t(k), g_shen_hige[l].esq->padre.size());
            g_shen_hige_anim[l][k].relativa = true;
          }
          REXLOG_INFO("dbz3 tablero b2: bigote {}: {} triangulos, anim {} cuadros", l, g_shen_hige[l].malla.tris.size(),
                      g_shen_hige_anim[l][2].cuadros);
        }
        // Las claves de B2 van sobre el eje de reposo (Anim::relativa; sustituyendo, el cuerpo quedaba en columna: medido
        // 2026-10-16, RONDA4_PULIDO R2 octava vuelta). La 2 (400 cuadros) en bucle. PRUEBA: DBZ3_TEST_SHEN_ANIM=N (-1 quieto)
        const int na = std::getenv("DBZ3_TEST_SHEN_ANIM") ? std::atoi(std::getenv("DBZ3_TEST_SHEN_ANIM")) : 2;
        if (g_shen_mod.esq && na >= 0) {
          g_shen_mod.anim = ps2::LeerAnim(HijoAmb(a328, 3), uint32_t(na), g_shen_mod.esq->padre.size());
          g_shen_mod.anim.relativa = true;
          // #SPX 329: anims 0 (290 cuadros, a los 881) y 1 (240, a los 1169) antes de la 2 en bucle (1411); medida de extension
          for (int k = 0; k < 3; ++k) {
            g_shen_anim[k] = ps2::LeerAnim(HijoAmb(a328, 3), uint32_t(k), g_shen_mod.esq->padre.size());
            g_shen_anim[k].relativa = true;
            if (!g_shen_anim[k]) continue;
            float ext[3] = {0, 0, 0};
            for (int q = 0; q < 4; ++q) {
              ps2::Malla pm;
              ps2::Posar(*g_shen_mod.esq, g_shen_anim[k], float(g_shen_anim[k].cuadros) * float(q) / 4.0f / 60.0f, pm);
              float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
              for (const auto& tr : pm.tris)
                for (const auto& v : tr.p) {
                  lo[0] = std::min(lo[0], v.x); hi[0] = std::max(hi[0], v.x);
                  lo[1] = std::min(lo[1], v.y); hi[1] = std::max(hi[1], v.y);
                  lo[2] = std::min(lo[2], v.z); hi[2] = std::max(hi[2], v.z);
                }
              for (int c = 0; c < 3; ++c) ext[c] = std::max(ext[c], hi[c] - lo[c]);
            }
            REXLOG_INFO("dbz3 tablero b2: Shenron anim {}: {} cuadros, extension max {:.1f} x {:.1f} x {:.1f}", k,
                        g_shen_anim[k].cuadros, ext[0], ext[1], ext[2]);
          }
        }
        if (g_shen_mod.esq) {   // instrumento: listas de pesos sin peso (con Posar iban al origen) y huesos fuera de rango
          const auto& e = *g_shen_mod.esq;
          size_t sin_peso = 0, fuera = 0, verts = 0, usados = 0;
          for (const auto& l : e.pesos) {
            float sw = 0;
            for (const auto& q : l) {
              sw += q.w;
              fuera += q.hueso >= e.padre.size();
            }
            sin_peso += sw <= 1e-6f;
          }
          for (int32_t lp : e.pesos_de) {
            ++verts;
            usados += lp >= 0 && e.pesos[size_t(lp)].size() > 0;
          }
          REXLOG_INFO("dbz3 tablero b2: Shenron 3D: {} listas de pesos ({} sin peso, {} pesos con hueso fuera), {} de {} "
                      "vertices pesados", e.pesos.size(), sin_peso, fuera, usados, verts);
        }
        g_shen_tx = ps2::Texturas(g_shen_mod);
        const std::vector<uint8_t> sitio = HijoAmb(a328, 1);
        const bool gs_bolas = REXCVAR_GET(dbz3_b2_shenron_bolas_suma);
        const bool gs_sitio = gs_bolas || cuerpo_gs || REXCVAR_GET(dbz3_b2_shenron_sitio_anim) || REXCVAR_GET(dbz3_b2_shenron_luz_mezcla_pal);
        if (CuantasAmt(sitio) > 0) g_shen_nubes = ps2::Crear(TexturaAmt(sitio, 0));
        // el sitio sin centrar y movido como Shenron (Posar le quita a el su centro x/z): quedan en el mismo sitio que en B2
        if (REXCVAR_GET(dbz3_b2_shenron_sitio_anim) && g_shen_mod.esq) {
          g_shen_sitio.esq = std::make_shared<ps2::Esqueleto>();
          if (ps2::LeerAmo(HijoAmb(a328, 0), 0, g_shen_sitio.malla, g_shen_sitio.esq.get(), true, false, 0, false, gs_sitio)) {
            g_shen_sitio.esq->centro = g_shen_mod.esq->centro;
            for (auto& tr : g_shen_sitio.malla.tris)
              for (auto& v : tr.p) v = {v.x - g_shen_mod.esq->centro.x, v.y, v.z - g_shen_mod.esq->centro.z};
            for (int k = 0; k < 5; ++k) {
              g_shen_sitio_anim[k] = ps2::LeerAnim(HijoAmb(a328, 2), uint32_t(k), g_shen_sitio.esq->padre.size());
              g_shen_sitio_anim[k].relativa = true;
            }
            for (int j = 0, n = CuantasAmt(sitio); j < n; ++j) g_shen_sitio.tex.push_back(TexturaAmt(sitio, j));
            g_shen_sitio_tx = ps2::Texturas(g_shen_sitio);
            REXLOG_INFO("dbz3 tablero b2: NB2G: cielo nocturno animado CMN 328/2 (5 clips #AMM, {} huesos)", g_shen_sitio.esq->padre.size());
          }
        } else if (ps2::LeerAmo(HijoAmb(a328, 0), 0, g_shen_sitio.malla, nullptr, true, false, 0, false, gs_sitio) && g_shen_mod.esq) {
          for (auto& tr : g_shen_sitio.malla.tris)
            for (auto& v : tr.p) v = {v.x - g_shen_mod.esq->centro.x, v.y, v.z - g_shen_mod.esq->centro.z};
          for (int j = 0, n = CuantasAmt(sitio); j < n; ++j) g_shen_sitio.tex.push_back(TexturaAmt(sitio, j));
          g_shen_sitio_tx = ps2::Texturas(g_shen_sitio);
        }
        // F7: bolas con color de material (estrellas rojas) y alfa real de sus texturas (dbz3_b2_shenron).
        // Al apagarlo se conserva la carga historica (sin color, texturas opacas y cupulas alfa 110).
        const bool shen_bolas = ShenBolasB2();
        g_shen_bolas = ps2::CargarSuelto(HijoAmb(a328, 7), HijoAmb(a328, 8), true, shen_bolas, false, !shen_bolas, false, gs_bolas);
        if (shen_bolas) REXLOG_INFO("dbz3 tablero b2: Shenron: Bolas con estrellas y alfa real (dbz3_b2_shenron)");
        if (g_shen_bolas.esq) {
          g_shen_bolas.anim = ps2::LeerAnim(HijoAmb(a328, 9), 0, g_shen_bolas.esq->padre.size());
          g_shen_bolas.anim.relativa = true;
          // H1572 #22: los giros del #AMM 328/9 son ABSOLUTOS (Bolas 1-6/56: clave (76,8, -139,1, -82,3) grados = la misma
          // rotacion que su reposo (-103,3, -40,9, 97,7)); componerlos con el reposo giraba dos veces los discos y las
          // estrellas (salian de canto). Las posiciones si son desplazamientos (claves 0): se suman al reposo aqui.
          if (REXCVAR_GET(dbz3_b2_shenron_bolas_suma)) {
            auto& an = g_shen_bolas.anim;
            const auto& loc = g_shen_bolas.esq->local;
            an.absoluta = true;
            an.escala = true;   // y su pista de escala: los brillos (huesos 8-27, 37-55) van a x4..x6
            for (size_t j = 0; j < an.pos.size() && j < loc.size(); ++j)
              for (auto& c : an.pos[j]) c[1] += loc[j].m[3], c[2] += loc[j].m[7], c[3] += loc[j].m[11];
            REXLOG_INFO("dbz3 tablero b2: Shenron: Bolas con giros absolutos (H1572 #22)");
          }
        }
        g_shen_bolas_tx = ps2::Texturas(g_shen_bolas);
        // astraIW: EU144D60/144E60 enlazan por nombre y aplican las claves.
        // EU141B70: estado negativo conserva la transformacion pero omite
        // el dibujo de ese hueso; 0 selecciona su primera variante.
        g_shen_bolas_amp = ps2::LeerAmp(HijoAmb(a328, 10), HijoAmb(a328, 7));
        g_shen_luz_amp = ps2::LeerAmp(HijoAmb(a328, 14), HijoAmb(a328, 11));
        if (REXCVAR_GET(dbz3_b2_fx_nativo)) {   // PUL-B2: sonido del #SPX 329 (ver g_shen_son en pasarela_b2_shenron.inl)
          try {
            dbz3::iwmidi::Banco banco;
            banco.Cargar(cmn.Entrada(321), cmn.Entrada(322));
            auto audio = dbz3::iwmidi::Renderizar(banco, dbz3::iwmidi::Leer(cmn.Entrada(323)));
            g_shen_son = std::move(audio.pcm);
            g_shen_son_rutas = uint8_t(audio.rutas & 3);   // ponytail: solo seco; el envio a reverb del SPU2 de B2 no esta medido
            REXLOG_INFO("PUL-B2: Shenron sonido: secuencia CMN 323 + banco 321/322, {} eventos, {:.2f} s",
                        audio.plan.eventos.size(), double(g_shen_son.size()) / 2 / 48000);
          } catch (const std::exception& e) {
            g_shen_son.clear();
            REXLOG_INFO("PUL-B2: Shenron sonido no disponible: {}", e.what());
          }
        }
        if (kShenAmpValidado && ShenLuzB2()) {
          const bool alfa_pal = REXCVAR_GET(dbz3_b2_shenron_luz_alfa_pal);
          // La paleta de CMN 328/12 lleva alfa PS2 aunque las texturas no marquen el bit alto de #AMT.
          g_shen_luz = ps2::CargarSuelto(HijoAmb(a328, 11), HijoAmb(a328, 12), true, true, false, !alfa_pal,
                                         false, REXCVAR_GET(dbz3_b2_shenron_luz_mezcla_pal));
          if (g_shen_luz.esq) {
            g_shen_luz.anim = ps2::LeerAnim(HijoAmb(a328, 13), 0, g_shen_luz.esq->padre.size());
            g_shen_luz.anim.relativa = true;
            // Como las Bolas (H1572 #22): giros absolutos, pista de escala y posiciones sumadas al reposo.
            if (REXCVAR_GET(dbz3_b2_shenron_luz_mezcla_pal)) {
              auto& an = g_shen_luz.anim;
              const auto& loc = g_shen_luz.esq->local;
              an.absoluta = true;
              an.escala = true;
              for (size_t j = 0; j < an.pos.size() && j < loc.size(); ++j)
                for (auto& c : an.pos[j]) c[1] += loc[j].m[3], c[2] += loc[j].m[7], c[3] += loc[j].m[11];
            }
          }
          g_shen_luz_tx = ps2::Texturas(g_shen_luz);
          if (alfa_pal) REXLOG_INFO("dbz3 tablero b2: Shenron alfa PAL de la luz: {} texturas", g_shen_luz_tx.size());
        }
        REXLOG_INFO("dbz3 tablero b2: AMP: bolas {} huesos/{} cuadros, luz {} huesos/{} cuadros; dibujo pendiente",
                    g_shen_bolas_amp.huesos.size(), g_shen_bolas_amp.cuadros,
                    g_shen_luz_amp.huesos.size(), g_shen_luz_amp.cuadros);
        // Firma de los estados discretos de la secuencia completa, para cotejar
        // el lector con EU13F0F0 sin confundirlo con una validacion visual.
        auto firma_amp = [](const ps2::Amp& amp) {
          uint32_t hash = 2166136261u;
          if (amp.cuadros > 65536) return uint32_t(0);
          for (uint32_t f = 0; f < amp.cuadros; ++f)
            for (size_t h = 0; h < amp.huesos.size(); ++h) {
              int16_t valor = 0;
              amp.Estado(h, float(f), valor);
              const auto bits = uint16_t(valor);
              hash = (hash ^ uint8_t(bits)) * 16777619u;
              hash = (hash ^ uint8_t(bits >> 8)) * 16777619u;
            }
          return hash;
        };
        REXLOG_INFO("dbz3 tablero b2: AMP firma estados: bolas {} luz {}", firma_amp(g_shen_bolas_amp), firma_amp(g_shen_luz_amp));
        {
          const std::vector<uint8_t> amc = HijoAmb(a328, 18);
          auto u32 = [&](size_t o) { uint32_t v = 0; if (o + 4 <= amc.size()) std::memcpy(&v, &amc[o], 4); return v; };
          auto f32 = [&](size_t o) { float v = 0; if (o + 4 <= amc.size()) std::memcpy(&v, &amc[o], 4); return v; };
          if (amc.size() > 0x40 && std::memcmp(amc.data(), "#AMC", 4) == 0)
            for (uint32_t k = 0, ncl = u32(0x10), tbl = u32(0x14); k < ncl && k < 16; ++k) {
              ClipCam c;
              c.nf = int(u32(tbl + 16 * k + 8));
              const uint32_t off = u32(tbl + 16 * k + 12);
              auto pista = [&](uint32_t idx, int dim, auto&& poner) {
                const uint32_t p = off ? u32(off + 4 * idx) : 0;
                for (uint32_t i = 0, n = p ? std::min<uint32_t>(u32(p + 8), 4096) : 0; i < n; ++i)
                  poner(float(u32(p + 12 + size_t(4 * (1 + dim)) * i)), p + 16 + size_t(4 * (1 + dim)) * i);
              };
              pista(0, 3, [&](float f, size_t o) { c.ojo.push_back({f, f32(o), f32(o + 4), f32(o + 8)}); });
              pista(1, 3, [&](float f, size_t o) { c.obj.push_back({f, f32(o), f32(o + 4), f32(o + 8)}); });
              pista(3, 1, [&](float f, size_t o) { c.fov.push_back({f, f32(o)}); });
              g_shen_cam.push_back(std::move(c));
            }
          REXLOG_INFO("dbz3 tablero b2: Shenron: camara #AMC (hijo 18) {} clips", g_shen_cam.size());
        }
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
        for (const auto& tr : g_shen_bolas.malla.tris)
          for (const auto& v : tr.p) {
            x0 = std::min(x0, v.x); x1 = std::max(x1, v.x); y0 = std::min(y0, v.y); y1 = std::max(y1, v.y);
            z0 = std::min(z0, v.z); z1 = std::max(z1, v.z);
          }
        if (g_shen_bolas.esq) {   // G1572 #22: huesos cartel (eje +0x30 & 0xC000, FUN_00140e60)
          int nc = 0; std::string l;
          for (size_t h = 0; h < g_shen_bolas.esq->banderas.size(); ++h)
            if (g_shen_bolas.esq->banderas[h] & 0xC000u) { ++nc; if (l.size() < 200) l += std::to_string(h) + ":" + std::to_string(g_shen_bolas.esq->banderas[h] >> 12) + " "; }
          REXLOG_INFO("dbz3 tablero b2: Shenron: Bolas: {} huesos cartel de {} ({})", nc, g_shen_bolas.esq->banderas.size(), l);
        }
        REXLOG_INFO("dbz3 tablero b2: Shenron: Bolas 3D {} triangulos, x {:.1f}..{:.1f} y {:.1f}..{:.1f} z {:.1f}..{:.1f}, anim {} cuadros",
                    g_shen_bolas.malla.tris.size(), x0, x1, y0, y1, z0, z1, g_shen_bolas.anim.cuadros);
      }
      REXLOG_INFO("dbz3 tablero b2: Shenron 3D: {} triangulos, {} texturas, animacion de {} cuadros, nubes {}, sitio {} "
                  "triangulos", g_shen_mod.malla.tris.size(), g_shen_tx.size(), g_shen_mod.anim.cuadros, bool(g_shen_nubes),
                  g_shen_sitio.malla.tris.size());
    }
    // La aparicion (dw_shenglong.c + #SPX 329; medida en el emulador 2026-10-18, PCSX2 + savestate en "Show Results" con
    // las 7 Bolas, capturas en E:\DBZ3HD_trabajo\R7\b2\shenron): tiempos desde la pantalla 0xC sin su carga. 1,5-11 s las
    // 7 Bolas en el suelo del sitio (CMN 328 hijo 0) vistas desde arriba, saliendo de un blanco y brillando cada vez mas;
    // 9-13 s una columna de luz amarilla verdosa que acaba en blanco; 13-17 s blanco; 17-24 s Shenron entre niebla, sin
    // suelo: de lado junto a la cabeza, de frente muy cerca y alejandose hasta el plano final (cabeza arriba, el cuerpo
    // llenando la pantalla, fondo azul noche); desde 25 s (1500 cuadros) la frase 535 y luego la 537 #0 y la lista. START a partir de 1,5 s
    // salta al plano final (FUN_0029B020: cuenta < 1410 y boton). DS23: la luz/brillo que el comentario viejo atribuia al
    // emisor 0x100 del #SPX 329 no se puede cargar (329 es un script con rutas /CDROM ausentes y sin referencia en b2.c,
    // ver arriba); el brillo 2D es lo unico que hay en esta copia. La camara son 3 planos medidos, no la timeline.
    // PUL-B2 (11/11): el builtin 0x100 del #SPX 329 NO es un emisor de particulas: es FUN_00225A80, que crea la tarea
    // FUN_00225A10 = el reloj del guion (gp-0x77A8[instancia] += 1,0 por cuadro; 1,2 con gp-0x7978 == 3), el que leen las
    // esperas 0x104/0x105. Las luces y brillos son las ranuras 5/6 (#AMP) de abajo; no falta ningun emisor.
    // 0x29B020 resta 1.2f por campo. Tras 1250 restas aún queda 0.012, el texto arranca en 1251.
    const float kShenTexto = REXCVAR_GET(dbz3_b2_shenron_texto_pal) ? 1251.f / 50.f : 1500.f / 60.f;
    static float shen_t0 = 0, shen_visto = -10;
    static bool shen_535 = true;   // "Tu, que has reunido las 7 Bolas..." antes de la 537 #0
    static int frase_agotada = -1;
    static float t_agotado = -1;
    static bool voz_pedida = false;
    static bool shen_son_pend = false;   // PUL-B2: sonido de la escena por lanzar
    constexpr uint64_t kShenSonSlot = 0x4232534845ull;   // "B2SHE": canal propio en el mezclador de iw_sonido
    if (t - shen_visto > 0.5f) {   // entrada en la escena
      // PRUEBA: DBZ3_TEST_B2_DESEO=1 (prueba r2_deseo) empieza en la frase 537 #0, sin la aparicion; =2 con ella
      const char* p = std::getenv("DBZ3_TEST_B2_DESEO");
      const bool directo = p && p[0] == '1';
      shen_t0 = directo ? t - kShenTexto : t;
      shen_535 = !directo;
      frase_agotada = -1;
      t_agotado = -1;
      voz_pedida = false;
      PararVozDeseo();
      shen_son_pend = !directo && !g_shen_son.empty();
    }
    shen_visto = t;
    float te = t - shen_t0;
    // PUL-B2: la secuencia sale con 0xC5 en el cuadro 1 del guion (ver g_shen_son); START no la corta (ninguna orden lo hace)
    if (shen_son_pend && te >= 1.0f / 60.0f) {
      shen_son_pend = false;
      dbz3::iwiop::ConfigurarSalidaLauncher();
      dbz3::iwsonido::Opciones o;
      o.canal = dbz3::iwsonido::Salida().Mezcla().Slot(kShenSonSlot);
      o.rutas = g_shen_son_rutas;
      o.ganancia = GananciaNativaB2(false);
      const auto h = dbz3::iwsonido::Salida().Enviar(g_shen_son, 48000, o);
      REXLOG_INFO("PUL-B2: Shenron sonido en el cuadro {:.0f} (handle {})", te * 60.0f, h);
    }
    // PRUEBA: DBZ3_TEST_SHEN_T="s[:giro],..." congela la escena en esos segundos (giro = grados de la camara); A pasa al
    // siguiente sin tocar la logica (para capturas de cada fase con la prueba r2_deseo)
    static std::vector<std::pair<float, float>> fijos = [] {
      std::vector<std::pair<float, float>> v;
      if (const char* e = std::getenv("DBZ3_TEST_SHEN_T"))
        for (const char* q = e; *q;) {
          char* fin = nullptr;
          const float s0 = std::strtof(q, &fin);
          float g = -1000;
          if (fin && *fin == ':') g = std::strtof(fin + 1, &fin);
          if (!fin || fin == q) break;
          v.push_back({s0, g});
          q = *fin == ',' ? fin + 1 : fin;
        }
      return v;
    }();
    static size_t fijo = 0;
    float giro_prueba = -1000;
    if (fijo < fijos.size()) {
      te = fijos[fijo].first;
      giro_prueba = fijos[fijo].second;
      if (pressed & (kA | kStart)) ++fijo;
      pressed = 0;
      shen_535 = te < kShenTexto;
    } else if (te < kShenTexto) {   // FUN_0029B020: cuenta de 1500 que START corta cuando baja de 1410 (a los 90 cuadros)
      if (te > 1.5f && (pressed & kStart)) shen_t0 = t - kShenTexto;
      pressed &= uint16_t(~(kA | kStart));
    }
    auto tramo = [](float x, float x0, float x1) { return std::clamp((x - x0) / (x1 - x0), 0.0f, 1.0f); };
    const ImVec2 ds = ImGui::GetIO().DisplaySize;
    const SalidaPal salida_pal(dl);
    const int campo_shen = int(CampoShenPal(te));
    const bool reloj_cuerpo = REXCVAR_GET(dbz3_b2_shenron_cuerpo_pal) &&
                              REXCVAR_GET(dbz3_b2_shenron_original) && !REXCVAR_GET(dbz3_b2_shenron_hd);
    const bool reloj_luz = REXCVAR_GET(dbz3_b2_shenron_luz_mezcla_pal) && ShenLuzB2();
    // Clip 1: 351..650 inclusive. El último campo tiene aún luz (358,79785).
    const bool bolas = reloj_luz ? campo_shen <= 650 : te < 13.0f;
    const bool ve_shen = reloj_cuerpo ? campo_shen >= 734 : te >= 881.0f / 60.0f;
    bool bolas_pal = false;
    {   // fondo: oscuro sobre las Bolas; con Shenron niebla gris que pasa a azul noche (con las nubes del sitio, 328 hijo 1)
      const float n = bolas ? 0.0f : tramo(te, 20.0f, 23.0f);
      auto mezcla = [&](int c0, int c1) { return int(float(c0) + (float(c1) - float(c0)) * n); };
      const ImU32 base = PreAlp(bolas ? IM_COL32(16, 20, 30, 255) : IM_COL32(mezcla(47, 15), mezcla(58, 21), mezcla(68, 32), 255));   // fondo medido en PCSX2 (31/10): (47,58,68) con la cabeza de lado, (14,20,31) con la frase
      dl->AddRectFilled(ImVec2(0, 0), ds, base);
    }
    if (g_shen_mod.malla) {   // encuadre (una vez): del 2 % al 98 % de los vertices; Shenron llena la escena por encima de la
      // ventana (alto ~ 520 de los 900 del area), sin salirse
      static float cy = 0, dist = 0;
      if (dist <= 0) {
        std::vector<float> ys, xs;
        ps2::Malla p0;
        if (g_shen_mod.esq && g_shen_mod.anim) ps2::Posar(*g_shen_mod.esq, g_shen_mod.anim, 0.0f, p0);
        for (const auto& tr : (p0 ? p0 : g_shen_mod.malla).tris)
          for (const auto& v : tr.p) {
            ys.push_back(v.y);
            xs.push_back(std::max(std::abs(v.x), std::abs(v.z)));
          }
        auto q = [](std::vector<float>& v, float f) {
          const size_t k = size_t(f * float(v.size() - 1));
          std::nth_element(v.begin(), v.begin() + std::ptrdiff_t(k), v.end());
          return v[k];
        };
        const float y0 = q(ys, 0.02f), y1 = q(ys, 0.98f), xr = q(xs, 0.98f), tg = std::tan(0.785f * 0.5f);
        cy = (y0 + y1) * 0.5f;
        // alto (y1 - y0) en 480 px del area de 900 (f = 450 / tg) y ancho (2 xr) en 1000 px
        dist = std::max((y1 - y0) * 450.0f / (480.0f * tg), 2.0f * xr * 450.0f / (1000.0f * tg));
        REXLOG_INFO("dbz3 tablero b2: Shenron 3D: alto {:.1f}..{:.1f}, radio {:.1f}, distancia {:.1f}", y0, y1, xr, dist);
      }
      (void)cy;
      ps2::Camara cam;
      cam.fov = 0.785f;
      cam.c = ImVec2(a.p0.x + 600 * a.s, a.p0.y + 450 * a.s);
      cam.h = ImVec2(600 * a.s, 450 * a.s);
      // camara mirando a `obj` desde `giro` grados alrededor de y (0 = desde +z), `alza` grados por encima, a `d`
      auto mirar_de = [&cam](ps2::V3 ojo, ps2::V3 obj) {
        ps2::V3 f{obj.x - ojo.x, obj.y - ojo.y, obj.z - ojo.z};
        const float lf = std::sqrt(f.x * f.x + f.y * f.y + f.z * f.z);
        f = {f.x / lf, f.y / lf, f.z / lf};
        ps2::V3 r{-f.z, 0, f.x};   // f x (0, 1, 0)
        const float lr = std::max(1e-5f, std::sqrt(r.x * r.x + r.z * r.z));
        r = {r.x / lr, 0, r.z / lr};
        const ps2::V3 u{r.y * f.z - r.z * f.y, r.z * f.x - r.x * f.z, r.x * f.y - r.y * f.x};
        auto pt = [](const ps2::V3& p, const ps2::V3& q) { return p.x * q.x + p.y * q.y + p.z * q.z; };
        const float m[16] = {r.x, u.x, -f.x, 0, r.y, u.y, -f.y, 0, r.z, u.z, -f.z, 0, -pt(r, ojo), -pt(u, ojo), pt(f, ojo), 1};
        std::memcpy(cam.m, m, sizeof(m));
        cam.ok = true;
      };
      auto mirar = [&mirar_de](ps2::V3 obj, float giro, float alza, float d) {
        const float g = giro * 0.0174533f, h = alza * 0.0174533f;
        mirar_de({obj.x + d * std::sin(g) * std::cos(h), obj.y + d * std::sin(h), obj.z + d * std::cos(g) * std::cos(h)}, obj);
      };
      // la camara del juego (#AMC hijo 18) en el cuadro del guion; todo va en coordenadas del mundo de B2 (abajo, `centro`)
      const float cg = te * 60.0f;
      const bool subida = reloj_luz ? campo_shen >= 351 : cg >= 421.f;
      const bool plano_inicial_pal = bolas && reloj_luz;
      const int plano_cuerpo = campo_shen >= 1175 ? 4 : campo_shen >= 975 ? 3 : 2;
      const bool cam_juego = g_shen_cam.size() >= 5 && giro_prueba < -999 && !std::getenv("DBZ3_TEST_SHEN_CAM_VIEJA");
      const bool camara_pal = cam_juego && ve_shen && REXCVAR_GET(dbz3_b2_shenron_camara_pal) &&
                              REXCVAR_GET(dbz3_b2_shenron_original) && !REXCVAR_GET(dbz3_b2_shenron_hd);
      if (cam_juego) {
        static const int kIni[5] = {1, 421, 881, 1171, 1411};
        int k = 0;
        // El cambio de plano y su primera muestra usan el mismo plazo PAL.
        // 22B070: el frontal empieza en el campo 975 y el final en 1175.
        if (plano_inicial_pal) {
          k = subida ? 1 : 0;
        } else if (camara_pal) {
          k = plano_cuerpo;
        } else {
          while (k < 4 && cg >= float(kIni[k + 1])) ++k;
        }
        const ClipCam& cc = g_shen_cam[size_t(k)];
        const float f = camara_pal || plano_inicial_pal ? CuadroCamaraShenPal(float(campo_shen), kIni[k], cc.nf)
                                   : std::clamp(cg - float(kIni[k]), 0.0f, float(std::max(cc.nf - 1, 0)));
        auto en = [f](const auto& v, int dim, float* out) {
          for (int d = 0; d < dim; ++d) out[d] = v.empty() ? 0 : v.back()[size_t(d + 1)];
          for (size_t i = 1; i < v.size(); ++i)
            if (f < v[i][0]) {
              const float u = v[i][0] > v[i - 1][0] ? (f - v[i - 1][0]) / (v[i][0] - v[i - 1][0]) : 1.0f;
              for (int d = 0; d < dim; ++d) out[d] = v[i - 1][size_t(d + 1)] + (v[i][size_t(d + 1)] - v[i - 1][size_t(d + 1)]) * u;
              break;
            }
        };
        float o[3], b3[3], fv[1] = {0.785f};
        en(cc.ojo, 3, o);
        en(cc.obj, 3, b3);
        if (!cc.fov.empty()) en(cc.fov, 1, fv);
        cam.fov = fv[0];   // medido: x1,0 da el encuadre del original (x1,4 y x2,0 lo alejan)
        if (std::getenv("DBZ3_TEST_SHEN_T")) {   // G1572 #22: ojo/objetivo/fov del #AMC 18 en el cuadro capturado
          static float dicho = -1;
          if (std::fabs(dicho - cg) > 30) { dicho = cg; REXLOG_INFO("dbz3 tablero b2: camara Shenron clip {} cuadro {:.0f}: ojo ({:.2f},{:.2f},{:.2f}) objetivo ({:.2f},{:.2f},{:.2f}) fov {:.3f}", k, f, o[0], o[1], o[2], b3[0], b3[1], b3[2], fv[0]); }
        }
        mirar_de({o[0], o[1], o[2]}, {b3[0], b3[1], b3[2]});
        // F2C #22: en PAL la vertical sale a 480/512 de la horizontal (ajuste medido 0,934 contra PCSX2 20835).
        if (REXCVAR_GET(dbz3_b2_shenron_bolas_suma)) cam.foco_x = cam.h.y, cam.foco_y = cam.h.y * 480.0f / 512.0f;
      }
      // de frente = giro 0 (medido con DBZ3_TEST_SHEN_T: 90 = de perfil, 180 = la cara tapada por el cuerpo)
      static const float frente = std::getenv("DBZ3_TEST_SHEN_GIRO") ? float(std::atof(std::getenv("DBZ3_TEST_SHEN_GIRO"))) : 0.0f;
      const float gf = giro_prueba > -999 ? giro_prueba : frente;
      const bool pide_bolas_pal = bolas && (reloj_luz ? campo_shen >= 1 : cg >= 1.f) &&
                                  !subida && ShenBolasB2() && REXCVAR_GET(dbz3_b2_shenron_bolas_suma);
      const float cuadro_bolas = plano_inicial_pal ? CuadroCamaraShenPal(float(campo_shen),1,420)
                                                   : std::clamp(cg - 1.f, 0.f, 419.f);
      static ps2::Malla pose_bolas;
      if (bolas) {   // las 7 Bolas (centradas por CargarSuelto) desde arriba, acercandose
        // su animacion (420 cuadros, con el brillo de las Bolas) empieza en el cuadro 1 del guion (0x3A y 0x33 sobre la ranura 5)
        if (g_shen_bolas.esq && g_shen_bolas.anim)
          ps2::Posar(*g_shen_bolas.esq, g_shen_bolas.anim,
                    plano_inicial_pal ? cuadro_bolas / 60.f :
                    std::clamp(te - 1.0f / 60.0f, 0.0f, pide_bolas_pal ? 419.0f / 60.0f : 6.9f), pose_bolas);
        // PRUEBA: DBZ3_TEST_SHEN_BOLAS=d distancia de la camara a las Bolas
        static const float prueba_d = std::getenv("DBZ3_TEST_SHEN_BOLAS") ? float(std::atof(std::getenv("DBZ3_TEST_SHEN_BOLAS"))) : 45.0f;
        if (!cam_juego) mirar({0, 1.0f, 0}, gf, 55.0f, prueba_d * (1.0f - 0.15f * tramo(te, 1.5f, 11.0f)));
      } else {   // de lado junto a la cabeza (17 s), de frente muy cerca (21 s) y el plano final (24 s)
        const float k1 = tramo(te, 17.0f, 21.0f), k2 = tramo(te, 21.0f, 24.0f);
        // la cabeza esta en (-1, 14.9, 0) mirando hacia +z y abajo: los planos van desde debajo de ella
        const float giro = gf + 75.0f * (1 - k1), alto = 14.5f - 1.2f * k2, d = 8.0f - 1.0f * k1 + 3.0f * k2;
        if (!cam_juego) mirar({-1.0f, alto, 0}, giro, -10.0f - 20.0f * k1 + 10.0f * k2, d);   // plano final: la cabeza arriba
      }
      // La visibilidad es local al hueso; no se propaga a sus hijos:
      // EU141B70 sigue recorriendo la jerarquia incluso con estado -1.
      auto aplicar_amp = [](ps2::Malla& m, const ps2::Amp& amp, float cuadro) {
        m.tris.erase(std::remove_if(m.tris.begin(), m.tris.end(), [&](const auto& tr) {
          int16_t estado = 0;
          // Las piezas de efecto son rigidas. No inferir el dueño de una
          // cara con pesos: su identidad de objeto necesita el consumidor AMO.
          return tr.hueso[0] == tr.hueso[1] && tr.hueso[0] == tr.hueso[2] &&
                 amp.Estado(tr.hueso[0], cuadro, estado) && estado < 0;
        }), m.tris.end());
      };
      if (kShenAmpValidado && pose_bolas)
        aplicar_amp(pose_bolas, g_shen_bolas_amp, cuadro_bolas);
      if (static int sonda8 = 0; pose_bolas && std::getenv("DBZ3_TEST_Z22_SONDA_DISCO") && sonda8++ % 120 == 0)
        for (int hb : {8, 20, 1}) {   // PRUEBA B2-22: normal y medio ancho del disco de brillo (hueso 8) frente a la RAM PAL
          ps2::V3 c0{0, 0, 0}, nrm{0, 0, 0};
          int nv = 0;
          float r = 0;
          for (const auto& tr : pose_bolas.tris)
            if (tr.hueso[0] == hb) {
              for (const auto& v : tr.p) c0 = {c0.x + v.x, c0.y + v.y, c0.z + v.z}, ++nv;
              const ps2::V3 a{tr.p[1].x - tr.p[0].x, tr.p[1].y - tr.p[0].y, tr.p[1].z - tr.p[0].z},
                            b{tr.p[2].x - tr.p[0].x, tr.p[2].y - tr.p[0].y, tr.p[2].z - tr.p[0].z};
              nrm = {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
            }
          if (!nv) continue;
          c0 = {c0.x / nv, c0.y / nv, c0.z / nv};
          for (const auto& tr : pose_bolas.tris)
            if (tr.hueso[0] == hb)
              for (const auto& v : tr.p) r = std::max(r, std::sqrt((v.x - c0.x) * (v.x - c0.x) + (v.y - c0.y) * (v.y - c0.y) + (v.z - c0.z) * (v.z - c0.z)));
          const float ln = std::sqrt(nrm.x * nrm.x + nrm.y * nrm.y + nrm.z * nrm.z) + 1e-9f;
          REXLOG_INFO("dbz3 b2 #22 sonda disco hueso {} cuadro {:.1f}: centro ({:.2f},{:.2f},{:.2f}) normal ({:.3f},{:.3f},{:.3f}) radio max {:.2f}",
                      hb, cg - 1.0f, c0.x, c0.y, c0.z, nrm.x / ln, nrm.y / ln, nrm.z / ln, r);
        }
      static ps2::Malla pose, pose_hige[2];
      const bool anima = g_shen_mod.esq && g_shen_mod.anim;
      // PUL-B2 (11/11), cerrada la duda de las anims: guion del #SPX 329 (DATA_CMN EU) en la VM del port con el hilo de
      // cada orden. Hilo 11: 0x105 880 (FUN_002258B0: plazo = reloj + 880 = cuadro 881) y 0x33 (FUN_0022D3D0) sobre la
      // ranura 1 (= id 1 de CMN 327: el cuerpo; #AMM 328/3) con las anims 0, 1 y -1/2 (bucle). 0x33 suma la duracion del
      // clip al plazo del hilo y espera (sondeo 0x22D130): anim 0 881-1170, anim 1 desde 881 + 290 = 1171 y la 2 desde
      // 1171 + 240 = 1411. Hilos 13/14: lo mismo en las ranuras 2/3 (bigotes, #AMM 328/4 y 328/5) tras 0x172 (FUN_00224530,
      // ranura +0x10F4 = 1: visible). El 0x60 (FUN_0022A9F0) NO es de Shenron: anima las luces #AML 328/19-20 (tabla
      // 0x691750). Los 1169 de antes no salen del guion; con dbz3_b2_fx_nativo se usa 1171 (la camara ya usaba 1171).
      // El reloj del #SPX nace con la escena, no con el proceso. Usar t daba
      // otra pose en el mismo instante de la invocacion segun lo jugado antes.
      if (anima) {
        // #SPX 329 hilo 3D: anim 0 a los 881 cuadros (se queda en el ultimo), anim 1 a los 1171, la 2 en bucle desde 1411.
        // DBZ3_TEST_SHEN_ANIM fija una sola (comportamiento anterior).
        const float f = te * 60.0f;
        static const bool fx_shen = [] {
          const bool on = REXCVAR_GET(dbz3_b2_fx_nativo);
          if (on) REXLOG_INFO("PUL-B2: Shenron anims del #SPX 329: 0 a los 881, 1 a los 1171 (antes 1169), 2 a los 1411");
          return on;
        }();
        const float k1 = fx_shen ? 1171.0f : 1169.0f;
        int k = f < k1 ? 0 : f < 1411.0f ? 1 : 2;
        float tl = k == 0 ? f - 881.0f : k == 1 ? f - k1 : f - 1411.0f;
        if (reloj_cuerpo && ve_shen) {
          k = plano_cuerpo - 2;
          tl = TiempoShenEE(campo_shen - (k == 0 ? 734 : k == 1 ? 975 : 1175));
        }
        const ps2::Anim* an = &g_shen_anim[k];
        if ((std::getenv("DBZ3_TEST_SHEN_ANIM") && std::atoi(std::getenv("DBZ3_TEST_SHEN_ANIM")) != 2) || !*an) {
          an = &g_shen_mod.anim;
          tl = f;
        } else if (k < 2) {
          tl = std::clamp(tl, 0.0f, float(an->cuadros - 1));
        }
        ps2::Posar(*g_shen_mod.esq, *an, tl / 60.0f, pose);
        g_shen_anim_uso = an, g_shen_t_uso = tl / 60.0f;
        for (int l = 0; l < 2; ++l)
          if (g_shen_hige[l].esq && g_shen_hige_anim[l][k]) {
            const float tb = (an == &g_shen_anim[k] ? tl : f) / 60.0f;
            ps2::Posar(*g_shen_hige[l].esq, g_shen_hige_anim[l][k], tb, pose_hige[l]);
          }
      }
      ps2::Escena esc;
      esc.Empezar();
      // con la camara del juego, cada modelo vuelve a su sitio del mundo (Posar y la carga le quitan el centro x/z)
      auto centro = [cam_juego](const ps2::Modelo& m) {
        return cam_juego && m.esq ? ps2::V3{m.esq->centro.x, 0, m.esq->centro.z} : ps2::V3{0, 0, 0};
      };
      static ps2::Malla pose_sitio;
      bool sitio_posado = false;
      if (REXCVAR_GET(dbz3_b2_shenron_sitio_anim) && g_shen_sitio.esq && (bolas || (ve_shen && REXCVAR_GET(dbz3_b2_shenron_original)))) {
        static const int kSitioIni[5] = {1, 421, 881, 1171, 1411};
        int ks = 0;
        while (ks < 4 && cg >= float(kSitioIni[ks + 1])) ++ks;
        if (plano_inicial_pal) ks = subida ? 1 : 0;
        if (reloj_cuerpo && ve_shen) ks = plano_cuerpo;
        if (g_shen_sitio_anim[ks]) {
          const int nf = g_shen_sitio_anim[ks].cuadros;
          float ts = std::clamp(cg - float(kSitioIni[ks]), 0.0f, float(std::max(nf - 1, 0)));
          if (plano_inicial_pal || (reloj_cuerpo && ve_shen)) {
            ts = ks == 4 ? BucleSitioShenEE(campo_shen-1175,nf)
                                   : CuadroCamaraShenPal(float(campo_shen), kSitioIni[ks], nf);
          }
          ps2::Posar(*g_shen_sitio.esq, g_shen_sitio_anim[ks], ts / 60.0f, pose_sitio);
          sitio_posado = bool(pose_sitio);
        }
      }
      const auto& ms = sitio_posado ? pose_sitio : g_shen_sitio.malla;
      if (pide_bolas_pal && g_shen_mod.esq)
        bolas_pal = bolas22::Pintar(dl, cam, ms, g_shen_sitio, centro(g_shen_mod), g_shen_mod.esq->centro,
                                    pose_bolas, &g_shen_bolas, centro(g_shen_bolas));
      // Durante la subida, el #SPX conserva el sitio y añade el modelo de luz
      // (ranura 6). No separar su cola ni forzar aditivo en partes 0x44.
      const bool hay_luz = kShenAmpValidado && ShenLuzB2() && subida && cg < 781.0f &&
                           g_shen_luz.esq && g_shen_luz.anim && g_shen_luz_amp;
      bool luz_pal = false;
      ps2::Malla luz;
      if (hay_luz) {
        const float tl = reloj_luz ? CuadroCamaraShenPal(float(campo_shen),421,360) : cg - 421.f;
        ps2::Posar(*g_shen_luz.esq, g_shen_luz.anim, tl / 60.0f, luz);
        aplicar_amp(luz, g_shen_luz_amp, tl);
        if (REXCVAR_GET(dbz3_b2_fx_nativo)) {
          const float n = std::min(std::floor(cg - 421.0f) + 1.0f, 180.0f);
          const auto uv_pal = UVLuzShen(campo_shen);
          const float du = reloj_luz ? uv_pal[0] : 0.1f * n - std::floor(0.1f * n);
          const float dv = reloj_luz ? uv_pal[1] : 0.01f * n - std::floor(0.01f * n);
          if (reloj_luz && std::getenv("DBZ3_TEST_SHEN_T")) {
            static int ultimo_campo = -1;
            if (ultimo_campo != campo_shen)
              REXLOG_INFO("dbz3 b2 luz PAL: campo={} cuadro={:.4f} UV={:.6f}/{:.6f}",campo_shen,tl,du,dv);
            ultimo_campo = campo_shen;
          }
          for (auto& tr : luz.tris)
            if (tr.tex == 4 && (tr.hueso[0] == 24 || tr.hueso[0] == 25))
              for (auto& uv : tr.uv) uv = ImVec2(uv.x + du, uv.y + dv);
          static const bool dicho_uv = [] { REXLOG_INFO("PUL-B2: Shenron UV 0xF0 en la luz (huesos 24/25, textura 4)"); return true; }();
          (void)dicho_uv;
        }
        if (cam_juego && bolas && luz && g_shen_mod.esq && REXCVAR_GET(dbz3_b2_shenron_luz_mezcla_pal))
          luz_pal = bolas22::Pintar(dl, cam, ms, g_shen_sitio, centro(g_shen_mod), g_shen_mod.esq->centro,
                                     luz, &g_shen_luz, centro(g_shen_luz), true);
      }
      bolas22::g_hige = pose_hige;
      const bool cuerpo_pal = !bolas_pal && !luz_pal && cam_juego && ve_shen && anima && !bolas &&
          REXCVAR_GET(dbz3_b2_shenron_original) && REXCVAR_GET(dbz3_b2_shenron_cuerpo_pal) &&
          !REXCVAR_GET(dbz3_b2_shenron_hd) && !std::getenv("DBZ3_TEST_SHEN_TOON") &&
          bolas22::Pintar(dl, cam, ms, g_shen_sitio, centro(g_shen_mod), g_shen_mod.esq->centro,
                          {}, nullptr, {}, false, &pose, &g_shen_mod.tex);
      const bool sitio_pal = cuerpo_pal || (!bolas_pal && !luz_pal && cam_juego && ve_shen && sitio_posado &&
                              g_shen_mod.esq && REXCVAR_GET(dbz3_b2_shenron_original) &&
                              bolas22::Pintar(dl, cam, ms, g_shen_sitio, centro(g_shen_mod), g_shen_mod.esq->centro, {}, nullptr, {}));
      if (!bolas_pal) {
        if (!sitio_pal && !luz_pal && (bolas || (ve_shen && REXCVAR_GET(dbz3_b2_shenron_original))) && g_shen_sitio.malla)
          esc.Poner(cam, ms, g_shen_sitio_tx, centro(g_shen_mod), 0.0f, 1.0f);
        // El pintor histórico oculta los reflejos. El pase local usa las partes originales, incluido el grupo 28.
        if (bolas && !subida && g_shen_bolas.malla) {
          if (pose_bolas && g_shen_bolas.esq && !std::getenv("DBZ3_TEST_SHEN_REFLEJO")) {
            const auto& pd = g_shen_bolas.esq->padre;
            pose_bolas.tris.erase(std::remove_if(pose_bolas.tris.begin(), pose_bolas.tris.end(), [&](const auto& tr) {
              return tr.hueso[0] < pd.size() && pd[tr.hueso[0]] == 28 && tr.hueso[0] != 35;
            }), pose_bolas.tris.end());
          }
          if (pose_bolas && ShenBolasB2()) {
            if (REXCVAR_GET(dbz3_b2_shenron_bolas_suma)) {
              const char* solo = std::getenv("DBZ3_TEST_SHEN_SUMA_TEX");
              for (auto& tr : pose_bolas.tris)
                if ((tr.gs_alpha & 0xFF) == 0x48 && (!solo || !*solo || std::strchr(solo, '0' + tr.tex))) tr.suma = true;
            } else {
              pose_bolas.tris.erase(std::remove_if(pose_bolas.tris.begin(), pose_bolas.tris.end(), [](const auto& tr) {
                return tr.tex == 2 || tr.tex == 3;
              }), pose_bolas.tris.end());
            }
          }
          esc.Poner(cam, pose_bolas ? pose_bolas : g_shen_bolas.malla, g_shen_bolas_tx, centro(g_shen_bolas), 0.0f, 1.0f);
        }
      }
      // sin toon: con el toon de P4 (Toon{}, borde 0.15) Shenron animado salia roto (triangulos enormes por toda la
      // pantalla; captura D:/DBZ3HD/_pruebas/20261016-074244_escenarios_test3_r2_deseo). Avisado a P4 en RONDA4_PULIDO.
      // PRUEBA (P4): DBZ3_TEST_SHEN_TOON=1 lo pinta con el toon de ps2_modelo (normales basura de B2 -> sin normal)
      static const char* toon_prueba = std::getenv("DBZ3_TEST_SHEN_TOON");   // "2": sin borde
      ps2::Escena::Toon toon_p;
      if (toon_prueba && toon_prueba[0] == '2') toon_p.borde = 0;
      // POST/B2-P13-HD: el modelo de B3 HD con la misma anim y el mismo instante (sin bigotes de B2: los de B3 son huesos suyos)
      const bool shen_hd = ve_shen && anima && REXCVAR_GET(dbz3_b2_shenron_hd) && g_shen_anim_uso &&
                           pasarela::nave::PonerShenronB3(&esc, cam, g_shen_mod, g_shen_amo, *g_shen_anim_uso, g_shen_t_uso, centro(g_shen_mod));
      if (!ve_shen || shen_hd || cuerpo_pal) {
      } else if (toon_prueba) {
        esc.Poner(cam, anima ? pose : g_shen_mod.malla, g_shen_tx, centro(g_shen_mod), 0.0f, 1.0f, toon_p);
      } else {
        esc.Poner(cam, anima ? pose : g_shen_mod.malla, g_shen_tx, centro(g_shen_mod), 0.0f, 1.0f);
      }
      if (ve_shen && !shen_hd)
        for (int l = 0; l < 2; ++l)
          if (pose_hige[l]) esc.Poner(cam, pose_hige[l], g_shen_tx, centro(g_shen_mod), 0.0f, 1.0f);
      if (!bolas_pal) {
        static int cuadro_diag=0;
        const bool diag=bolas && dbz3::dibdiag::Elegido("bolas-historico",cuadro_diag);
        const int ini=diag?dl->IdxBuffer.Size:0;
        // El raster ya termina en cam.c +/- cam.h. Los bigotes van por Escena y necesitan la misma ventana.
        if (camara_pal) dl->PushClipRect({cam.c.x - cam.h.x, cam.c.y - cam.h.y}, {cam.c.x + cam.h.x, cam.c.y + cam.h.y}, true);
        esc.Pintar(dl);
        if (camara_pal) dl->PopClipRect();
        if (diag) {
          dbz3::dibdiag::Inicio("bolas-historico",cuadro_diag,640,448);
          const auto nombre=[&](ImTextureID id) {
            for(size_t i=0;i<g_shen_sitio_tx.size();++i) if(g_shen_sitio_tx[i].id()==id) return fmt::format("sitio/tex{}",i);
            for(size_t i=0;i<g_shen_bolas_tx.size();++i) if(g_shen_bolas_tx[i].id()==id) return fmt::format("bolas/tex{}",i);
            return std::string("sin-identificar");
          };
          dbz3::dibdiag::Fin(dbz3::dibdiag::Comandos(dl,ini,nombre,ImVec2(cam.c.x-cam.h.x,cam.c.y-cam.h.y),cam.h.x/320.f,cam.h.y/224.f));
        }
      }
      if (static int sonda = 0; std::getenv("DBZ3_TEST_SHEN_T") && sonda++ % 120 == 0)
        REXLOG_INFO("dbz3 b2 shenron: SONDA escena {} triangulos, {} vertices, {} tandas (hd {})", esc.Cuantos(), esc.Vertices(), esc.Tandas(), shen_hd);
      if (hay_luz && !luz_pal) {
        ps2::Escena efecto;
        efecto.Empezar();
        efecto.Poner(cam, luz, g_shen_luz_tx, centro(g_shen_luz), 0.0f, 1.0f);
        dl->AddCallback(rex::ui::kImDrawBlendAdditive, nullptr);
        efecto.Pintar(dl);
        dl->AddCallback(rex::ui::kImDrawBlendAlpha, nullptr);
      }
    }
    {   // blancos y negro de la carga (2D, sobre la escena). El brillo de las Bolas y la columna de luz son la ranura 5/6
      // (CMN 328 hijos 7-14) con #AMP, ya dibujadas arriba; los circulos y el haz 2D que habia eran inventados y se quitaron.
      const ImVec2 c(ds.x * 0.5f, ds.y * 0.5f); (void)c;
      // #SPX 329 (builtin 0x47 = FUN_0022BDE0 sobre el sprite blanco de 640x448): a blanco en 3 cuadros a los 778, se
      // mantiene 100 y vuelve a 0 en 60 (878-938)
      // En PAL 20715/20835 el fundido común está a 0 y el sprite blanco del guion no se habilita hasta 778.
      // No superponer el fundido de respaldo del pintor a la fase Bolas dibujada por el pase PAL.
      const float blanco = std::max(bolas_pal ? 0.0f : 1 - tramo(te, 1.5f, 3.5f), tramo(te, 778.0f / 60.0f, 781.0f / 60.0f) * (1 - tramo(te, 878.0f / 60.0f, 938.0f / 60.0f)));
      if (!bolas_pal && te < 1.5f)
        dl->AddRectFilled(ImVec2(0, 0), ds, IM_COL32(0, 0, 0, 255));
      else if (blanco > 0)
        dl->AddRectFilled(ImVec2(0, 0), ds, IM_COL32(255, 255, 255, int(255 * blanco)));
    }
    const float s = std::min(1200.0f / 640.0f, 900.0f / 448.0f) * a.s;
    const ImVec2 o0(a.p0.x + (1200.0f * a.s - 640.0f * s) * 0.5f, a.p0.y + (900.0f * a.s - 448.0f * s) * 0.5f);
    auto P = [&](float x, float y) { return ImVec2(o0.x + x * s, o0.y + y * s); };
    // el original solo pone la ventana con la lista; las frases van sueltas abajo, en blanco (capturas del emulador)
    if (te >= kShenTexto && g_shen == 1 && !g_d.shen_ama.empty() && !g_tshen_marco.empty() && g_tshen_marco[0]) {
      const Datos::Sprite& m = g_d.shen_ama[0];
      Lienzo L;
      L.o = o0;
      L.s = s;
      // FUN_0029a720: FUN_001a8d10 con la pose, recorte y color de CMN 849 #0.
      DibSpUno(dl, m, g_tshen_marco, L, 0, TintB(IM_COL32_WHITE, m, 0), 0, 0, 0);
    }
    Lienzo ayuda = LienzoDe(a);
    auto texto = [&](const Tex& x, float cy, float alto, ImU32 col) {   // imagen centrada en x 320, como mucho 344 de ancho
      const float esc = std::min(alto / x.h, 344.0f / x.w);
      // PS2 estira los 448 de alto a toda la pantalla (frase 535: paso de linea 30/480 = 28/448).
      const float yk = 900.0f / 448.0f * a.s, mx = x.w * esc * s * 0.5f, cx = o0.x + 320.0f * s;
      // Mantener la frase PAL en su centro. La banda, el icono y su
      // recorte quedan juntos por encima de la textura de cada idioma.
      const float arriba = a.p0.y + (cy - x.h * esc * 0.5f) * yk;
      ayuda.o.y += std::min(0.f, arriba - 6.f * ayuda.s - ayuda.P(0, 426).y);
      dl->AddImage(x.id(), ImVec2(cx - mx, arriba), ImVec2(cx + mx, a.p0.y + (cy + x.h * esc * 0.5f) * yk),
                   ImVec2(0, 0), ImVec2(1, 1), col);
    };
    const int n = int(g_filas.size());
    if (te >= kShenTexto && g_shen == 0 && !shen_535 && !voz_pedida) {
      voz_pedida = true;
      if (n == 0) {
        frase_agotada = LeerProgreso("tablero_b2_shen_agotado", 0) ? 4 : 2;
        REXLOG_INFO("dbz3 tablero b2: Shenron agotado: frase 537 #{}", frase_agotada);
      } else if (g_b2_pal && REXCVAR_GET(dbz3_b2_audio_fiel)) {
        g_adx_deseo = AdxCierreB2(0x459, kAdxDeseoSlot, false, true);
      }
    }
    if (te < kShenTexto) {
      // PS2 (F2C 21795, shenron_b2_S02c): la 535 sale ya con el plano de frente (clip 3 de la camara, cuadro 1171), no a los 1500.
      if (shen_535 && te >= 1171.0f / 60.0f && g_tshen_frases.size() > 6 && g_tshen_frases[6])
        texto(g_tshen_frases[6], 392.0f, g_tshen_frases[6].h, IM_COL32_WHITE);
    } else if (g_shen == 1 && n > 0) {
      if (pressed & (kUp | kDown)) {
        g_deseo = (g_deseo + (pressed & kUp ? n - 1 : 1)) % n;
        if (n > 1 && REXCVAR_GET(dbz3_b2_audio_fiel)) SonidoCanal(0, 2);
        pressed &= uint16_t(~(kA | kStart));
      }
      // FUN_0029a720/0029a5c0 (b2.c:241938-242013), #AMA CMN 849: filas fijas = sprite base+i (base 1 con 3 deseos, 4 con
      // 2, 2 con 1; FUN_0029aa30), la barra = el sprite cursor+base sin textura con su color (0,1;0,4;0,8), y el texto de
      // cada fila a su tamano con ese mismo tinte, salvo la elegida, que va a 0,82 (0x3f51eb85). Las filas son las del
      // sorteo (SortearDeseos, 1-3); el cursor da la vuelta (FUN_0029a820).
      const auto& sa = g_d.shen_ama;
      const int filas = std::min(n, 3), base = filas == 3 ? 1 : filas == 2 ? 4 : 2;
      if (int(sa.size()) > base + filas - 1) {
        const Datos::Sprite& br = sa[size_t(base + g_deseo)];
        dl->AddRectFilled(P(br.px + br.x0, br.py + br.y0), P(br.px + br.x1, br.py + br.y1), IM_COL32(26, 102, 204, 255));
        for (int k = 0; k < filas; ++k) {
          const int i = k;
          if (g_filas[size_t(k)] >= int(g_tdeseos.size())) continue;
          const Tex& x = g_tdeseos[size_t(g_filas[size_t(k)])];
          const Datos::Sprite& f = sa[size_t(base + k)];
          const float cy = f.py + (f.y0 + f.y1) * 0.5f;
          if (x) dl->AddImage(x.id(), P(f.px - x.w * 0.5f, cy - x.h * 0.5f), P(f.px + x.w * 0.5f, cy + x.h * 0.5f), ImVec2(0, 0),
                              ImVec2(1, 1), i == g_deseo ? IM_COL32(209, 209, 209, 255) : IM_COL32(26, 102, 204, 255));
        }
      }
    } else {
      // tras pedir: "Si, eso es aceptable." (#1) o, si el deseo no se puede cumplir aqui, la frase del original "No puedo
      // conceder ese deseo..." (537 #3; antes un aviso propio en letra de ImGui y despues el #1, que se contradecian)
      const int f = frase_agotada >= 0 ? frase_agotada : g_shen == 0 ? (shen_535 ? 6 : 0) : g_shen == 2 ? 1 : 5;
      if (f < int(g_tshen_frases.size()) && g_tshen_frases[size_t(f)])
        texto(g_tshen_frases[size_t(f)], 392.0f, g_tshen_frases[size_t(f)].h, IM_COL32_WHITE);   // PS2 F2C 21795/22035: las dos frases centradas en 392.
    }
    if (g_shen == 0 && shen_535 && te >= kShenTexto && (pressed & (kA | kStart))) {
      shen_535 = false;
      pressed = 0;
    }
    // FUN_0029a720 dibuja marco, seleccion y filas; la lista original no tiene una tira de ayuda.
    // B2-22: mientras las Bolas y la aparicion (antes del texto) PAL lleva la tira nativa "X : Next" (DATA_<idioma> 1145 #26,
    // la misma ayuda que la tarjeta; PCSX2 20715, 20835 y 21075), no la linea de ayuda del port.
    static const int kAyudaSiguiente[1] = {26};
    const bool ayuda_pal = (te < kShenTexto || g_shen != 1) && REXCVAR_GET(dbz3_b2_shenron_bolas_suma) && 26 < int(g_tayuda.size()) && g_tayuda[26];
    if (ayuda_pal) {   // banda de la ayuda (PCSX2 20835: negro ~30 % desde 32 px antes de la tira hasta x 607, borde izquierdo desvanecido)
      const Lienzo& L = ayuda;
      const float x1 = 607.0f, xa = 322.0f, xb = 352.0f, xc = 577.0f, y0 = 394.0f, y1 = 426.0f;   // PS2 20835/21075/22035: x 322..607, desvanecida en los dos extremos
      const ImU32 no = IM_COL32(0, 0, 0, 0), si = IM_COL32(0, 0, 0, 77);
      dl->AddRectFilledMultiColor(L.P(xa, y0), L.P(xb, y1), no, si, si, no);
      dl->AddRectFilled(L.P(xb, y0), L.P(xc, y1), si);
      dl->AddRectFilledMultiColor(L.P(xc, y0), L.P(x1, y1), si, no, no, si);
    }
    if (ayuda_pal && DibAyudaTiras(dl, ayuda, te, kAyudaSiguiente, 1, true)) {
    } else if (g_shen != 1 || te < kShenTexto || n == 0 || g_d.shen_ama.empty() || g_tshen_marco.empty() || !g_tshen_marco[0])
      S::HelpLine(dl, ayuda.P(320, 408), 38 * a.s, {{g_adx_deseo ? "START" : "A", g_shen == 1 ? T::T("Pedir", "Wish") : T::T("Seguir", "Continue")},
                                                 {"Y", T::T("Salir", "Quit")}});
    const char* deseo_prueba = std::getenv("DBZ3_TEST_B2_DESEO");
    const bool ver_aparicion = deseo_prueba && std::strcmp(deseo_prueba, "2") == 0;
    if (auto_on && !ver_aparicion && te < kShenTexto && fijo >= fijos.size()) shen_t0 = t - kShenTexto;
    // R21 dsB2_D: el piloto automatico de pruebas pulsa A una vez cada 1,4 s (como una persona), no en cada cuadro:
    // antes la lista de deseos, el "Si, eso es aceptable" y la despedida pasaban en tres cuadros y no se podian ver
    // ni capturar. Solo afecta a las pruebas (auto_on = DBZ3_TEST_MISIONES=...,auto); el jugador no cambia.
    if (auto_on && te >= kShenTexto) {
      static float shen_auto_t = -100.0f;
      if (t - shen_auto_t >= 1.4f) { shen_auto_t = t; pressed |= g_shen == 3 ? kStart : kA; }
    }
    if (pressed & kY) {
      PararVozDeseo();
      if (REXCVAR_GET(dbz3_b2_fx_nativo)) dbz3::iwsonido::Salida().Mezcla().PararSlot(kShenSonSlot);   // PUL-B2: al salir
      REXLOG_INFO("dbz3 tablero b2: salida de Shenron con Y");
      return 1;
    }
    if (te < kShenTexto || shen_535 || !voz_pedida) return 0;
    if (n == 0) {   // 0x29AC10 -> 0x29A380: dos frases consecutivas con Cruz, sin abrir lista.
      if (g_shen < 3 && (pressed & kA)) {
        if (g_shen++ == 0) {
          ++frase_agotada;
          REXLOG_INFO("dbz3 tablero b2: Shenron agotado: frase 537 #{}", frase_agotada);
          return 0;
        }
        GuardarProgreso("tablero_b2_shen_agotado", 1);
        REXLOG_INFO("dbz3 tablero b2: Shenron agotado: marca 1, cierre sin premio");
        g_shen = 3;
        t_agotado = t;
        return 0;
      }
    } else if (g_shen == 0 || g_shen == 2) {
      const bool start = (pressed & kStart) != 0;
      if (!start && !dbz3::iwsonido::Salida().Terminado(g_adx_deseo)) return 0;
      PararVozDeseo();
      REXLOG_INFO("dbz3 tablero b2: Shenron voz {}: {}", g_shen == 0 ? "intro" : "confirmacion", start ? "Start" : "fin");
      ++g_shen;
      REXLOG_INFO("dbz3 tablero b2: Shenron {}", g_shen == 1 ? "lista activa" : "confirmacion terminada");
      return 0;
    } else if (g_shen == 1 && (pressed & kA)) {
        if (REXCVAR_GET(dbz3_b2_audio_fiel)) SonidoCanal(0, 3);
        if (g_deseo < 0 || g_deseo >= int(g_filas.size())) return 0;
        const int k = g_filas[size_t(g_deseo)];
        // SLES 0x299F68: el deseo seleccionado se anota en el inventario de B2.
        // Las 40 entradas tienen maximo 1 en #SKA. La marca dw conserva partidas anteriores.
        const int id = DeseoBandera(k);
        std::vector<std::pair<std::string, int>> cambios = {
            {"tablero_b2_shen_agotado", 0}, {"tablero_b2_dw" + std::to_string(id), 1},
            {"nave_b2_" + std::to_string(id), 1}};
        if (k == 0) cambios.emplace_back("tablero_b2_nave", 1);
        GuardarProgresoBatch(cambios);
        REXLOG_INFO("dbz3 tablero b2: deseo {} concedido (bandera {})", k, id);
        if (k == 0) {
          REXLOG_INFO("dbz3 tablero b2: deseo: portal de la nave de Babidi (Nave abierta)");
        } else {
          const int cap = DeseoB3(k);
          if (cap > 0) DarCapsulaB3(cap);
          else REXLOG_INFO("dbz3 tablero b2: deseo {} sin equivalente en B3", k);
        }
        g_shen = 2;
        if (g_b2_pal && REXCVAR_GET(dbz3_b2_audio_fiel)) g_adx_deseo = AdxCierreB2(0x45A, kAdxDeseoSlot, false, true);
        return 0;
    }
    if (t_agotado >= 0) {
      const float alfa = std::clamp((t - t_agotado) * 60.0f / 90.0f, 0.0f, 1.0f);
      dl->AddRectFilled(ImVec2(0, 0), ds, IM_COL32(0, 0, 0, int(255.0f * alfa)));
      if (alfa < 1 || !(pressed & kStart)) return 0;
    }
    if (g_shen == 3 && (pressed & (kA | kStart))) {
      dbz3::iwsonido::Salida().Mezcla().PararSlot(kShenSonSlot);
      if (n == 0) REXLOG_INFO("dbz3 tablero b2: Shenron agotado: vuelta a fase I");
      g_shen = 0;
      g_bolas = 0;   // las Bolas se dispersan y se vuelve a la fase I
      GuardarProgreso("tablero_b2_bolas", 0);
      GuardarProgreso("tablero_b2_fase", 0);  GuardarBanderas(true);  BorrarEstadoFase();
      if (Cargar(0)) Preparar();
    }
    return 0;
  }

  // PRUEBA (PLAN2/COMBATE_PRUEBAS.md §7.1): DBZ3_TEST_B2_COMBATE=<piezaA>,<piezaB> fuerza el contacto de esas dos
  // piezas del #YDW (su indice `n`) sin recorrer el tablero. El despacho de out[] y el combate son los de verdad;
  // sirve para probar una pareja concreta de una fase en una corrida corta. Una vez por carga de fase.
  // Un tercer numero repite el combate N veces en el mismo turno (B2-01: la segunda derrota de una aturdida quita 2).
  static bool forzado_hecho = false;   // una sola vez por corrida (si no, tras abortar el combate lo volveria a pedir)
  static bool r1_pedido = false;   // la prueba dirigida solo puede pelear al volver del editor nativo
  static int forzado_veces = 1, forzado_n = 0;
  const char* combate_prueba = std::getenv("DBZ3_TEST_B2_COMBATE");
  const bool tras_dende = combate_prueba && std::strcmp(combate_prueba, "tras_dende") == 0;
  if (!forzado_hecho && combate_prueba && (!tras_dende || (test_dende_done && g_alf.i < 0 && g_ahora >= test_dende_quieto)) &&
      g_pend_j < 0 && !g_luchando && g_estado == kJuego &&
       (forzado_n == 0 || (!HilosOcupados() && !EscenaAbierta()))) {
    static int fj = -2, fr = -2;
    if (fj == -2) {
      fj = fr = -1;
      if (tras_dende) {
        // Usa el mismo Goku y un rival activo que no altera el HP inicial ni lo drena al entrar.
        for (const Ficha& f : g_f) {
          if (!Activa(f)) continue;
          if (f.jugador && f.c == kGoku) fj = f.n;
          if (fr < 0 && f.rival && f.casilla >= 0 && size_t(f.casilla) < g_d.casillas.size()) {
            CombateB2 tabla;
            const bool tiene_tabla = BuscarCombateB2(g_d.fase, f.casilla, f.c, tabla);
            const int cond = tiene_tabla && tabla.condicion >= 0 && tabla.condicion <= 5
                                 ? tabla.condicion : g_d.casillas[size_t(f.casilla)].condicion;
            if (cond != 1 && cond != 3 && (!tiene_tabla || tabla.vida_j <= 0)) fr = f.n;
          }
        }
      } else {
        std::sscanf(combate_prueba, "%d,%d,%d", &fj, &fr, &forzado_veces);
      }
    }
    int ij = -1, ir = -1;
    for (size_t k = 0; k < g_f.size(); ++k) {
      if (g_f[k].n == fj) ij = int(k);
      if (g_f[k].n == fr) ir = int(k);
    }
    // Prueba dirigida de orden 53: esperar el ki vivo del rival, sin modificar sus datos ni el guion.
    const char* ki_prueba = std::getenv("DBZ3_TEST_B2_COMBATE_KI");
    const bool ki_listo = ir >= 0 && (!ki_prueba || g_f[size_t(ir)].ki_b2 == std::atoi(ki_prueba));
    const bool fusion_lista = !std::getenv("DBZ3_TEST_B2_COMBATE_TRAS_FUSION") || g_fusion_tablero;
    const bool editor_listo = !std::getenv("DBZ3_TEST_B2_COMBATE_TRAS_R1") || r1_pedido;
    if (ij >= 0 && ir >= 0 && ki_listo && fusion_lista && editor_listo) {
      if (tras_dende && LeerPiezasFase() && g_snap_piezas[size_t(ij)].n == fj) {
        const Ficha& guardada = g_snap_piezas[size_t(ij)];
        REXLOG_INFO("dbz3 tablero b2: prueba Dende: releida de disco pieza {} barras {} vida_b2 {} banda {}",
                    guardada.n, guardada.barras, guardada.vida_b2, guardada.banda_dende);
      }
      g_pend_j = ij; g_pend_r = ir; g_pend_mov = ij; g_pend_t = t - 1.0f; g_t4_pend = false;
      if (std::getenv("DBZ3_TEST_B2_COMBATE_T4")) {
        if (g_d.fase == 2 && forzado_n == 0) g_banderas[302 >> 5] |= 1u << (302 & 31);  // prerrequisito de III/T4 #28
        Contacto(ij, ir);   // mismo contacto y selección T4 que en juego
      } else {
        FijarPrecombate();
      }
      g_combate_forzado = true;
      REXLOG_INFO("dbz3 tablero b2: prueba: combate forzado {} (pieza {}) contra {} (pieza {})", Nombre(g_f[size_t(ij)]),
                  fj, Nombre(g_f[size_t(ir)]), fr);
      forzado_hecho = ++forzado_n >= forzado_veces;
    } else if ((ij < 0 || ir < 0) && fj != -2) {
      REXLOG_WARN("dbz3 tablero b2: prueba: combate forzado: piezas {} y {} no estan en la fase", fj, fr);
      forzado_hecho = true;
    }
  }

  // combate pendiente: el "!!" se ve un momento y se pide el combate
  if (g_pend_j >= 0 && !g_luchando) {
    if (g_t4_pend) {   // POST3/B2-TAB-09: T4 y su guion a los 20 campos del contacto (0x236420 estado 0x14)
      if (t - g_pend_t < 20.0f / 50.0f) return 0;
      g_t4_pend = false;
      // 0x236420 / 0x235780 preparan 0x27EEF0 y 0x279050 antes de despachar T4.
      FijarPrecombate();
      SucesosDeContacto(g_f[size_t(g_pend_j)], g_f[size_t(g_pend_r)]);
    }
    // La espera de ~235 campos de la captura PS2 no es una constante: 0x235780 y 0x236420
    // lanzan T4 en 0x14; si hay guion, 0x238250/0x2381F0 espera su fin. No sumar la latencia del DVD.
    const float demora = std::max(0, REXCVAR_GET(dbz3_b2_vineta_demora_cuadros)) / 60.0f;
    if (t - g_pend_t < 0.5f + demora || HilosOcupados() || EscenaAbierta()) return 0;   // ~30 cuadros (0x235780)
    const Ficha &j = g_precombate_j, &r = g_precombate_r;
    CombateB2 tabla;
    const bool hay_tabla = BuscarCombateB2(g_d.fase, int(r.casilla), r.c, tabla);
    {   // s9: la tarjeta "Battle!" del original (condicion de la casilla; START o A empieza el combate)
      static const int cond_forzada = std::getenv("DBZ3_TEST_B2_CONDICION") ? std::atoi(std::getenv("DBZ3_TEST_B2_CONDICION")) : 0;
      static float t_tarjeta = -1;
      if (t_tarjeta < 0) t_tarjeta = t;
      const float c = (t - t_tarjeta) * 60.0f;
      const int cond = hay_tabla && tabla.condicion >= 0 && tabla.condicion <= 5 ? tabla.condicion
                       : cond_forzada > 0 ? cond_forzada : g_d.casillas[size_t(r.casilla)].condicion;
      if (!g_combate_forzado && DibTarjeta(dl, a, t, c, cond, j)) {
        // la prueba automatica la acepta cuando ya esta asentada (cuadro 80 + medio segundo)
        if (c < 80.0f || !((pressed & (kStart | kA)) || (auto_on && c > 110.0f))) return 0;
      }
      t_tarjeta = -1;
      pressed = 0;
    }
    out[0] = B2aB3(j.c);
    out[1] = B2aB3(r.c);
    // Bu absorbido: en B2 estas piezas empiezan ya en la forma absorbida (FUN_001e7570, misma tabla que la definitiva)
    if (const int id = dbz3::fusion::IdBuAbsorbido(j.c); id >= 0) out[0] = id;
    if (const int id = dbz3::fusion::IdBuAbsorbido(r.c); id >= 0) out[1] = id;
    // PRUEBA: DBZ3_TEST_B2_PIEZA=c -> el rival de este combate es esa pieza de Bu absorbido (las de c50/c51 tardan en salir en auto)
    if (const char* e = std::getenv("DBZ3_TEST_B2_PIEZA"))
      if (const int id = dbz3::fusion::IdBuAbsorbido(std::atoi(e)); id >= 0) {
        out[1] = id;
        REXLOG_INFO("dbz3 tablero b2: absorcion de Bu: prueba: rival pieza {} -> id {}", e, id);
      }
    if (dbz3::fusion::IdBuAbsorbido(j.c) >= 0 || dbz3::fusion::IdBuAbsorbido(r.c) >= 0)
      REXLOG_INFO("dbz3 tablero b2: absorcion de Bu: pieza {} -> id {}, pieza {} -> id {}", j.c, out[0], r.c, out[1]);
    {   // escenario de B2 de la casilla (alta instalada: -(registro + 1); si no, el mapa de B3 de la fase)
      static const int forzado = std::getenv("DBZ3_TEST_B2_ESCENARIO") ? std::atoi(std::getenv("DBZ3_TEST_B2_ESCENARIO")) : -1;
      const int e = hay_tabla && tabla.escenario >= 0 ? tabla.escenario
                    : forzado >= 0 ? forzado : g_d.casillas[size_t(r.casilla)].escenario;
      const int reg = e >= 0 && e < 13 && kEscenarioB2[e] ? dbz3::escenarios::PorMod(kEscenarioB2[e]) : -1;
      out[2] = reg >= 0 ? -(reg + 1) : kMapaB3[g_d.fase];
      REXLOG_INFO("dbz3 tablero b2: combate en el escenario {} de B2 ({}) -> {}", e, e >= 0 && e < 13 && kEscenarioB2[e] ?
                  kEscenarioB2[e] : "sin alta", reg >= 0 ? "registro " + std::to_string(reg) : "mapa B3 " + std::to_string(out[2]));
    }
    // PRUEBA: DBZ3_TEST_B2_CONDICION=N fuerza la condicion N (1-5) en todos los combates del tablero
    static const int forzada = std::getenv("DBZ3_TEST_B2_CONDICION") ? std::atoi(std::getenv("DBZ3_TEST_B2_CONDICION")) : 0;
    const int cond = hay_tabla && tabla.condicion >= 0 && tabla.condicion <= 5 ? tabla.condicion
                     : forzada > 0 ? forzada : g_d.casillas[size_t(r.casilla)].condicion;
    // Vida, ki, COM del rival y ataque del rival: composicion unica con la ruta traducida (guia 4).
    ComponerVidaKi(j, r, cond, out, hay_tabla ? &tabla : nullptr);
    // EU 0x276E40 FUN_00276e40 (ataque de la pieza: u16 en +0x10 del registro 0x69B7A0 + 0x24 n)
    out[6] = j.ataque;
    // EU 0x276E60 FUN_00276e60 (defensa de la pieza: u16 en +0x12)
    out[7] = j.defensa;
    // studies 2 G04: contrato ampliado a 14 enteros (0-7 conservan su significado). El consumidor debe reservar
    // int[14] (pasarela_misiones.cpp). DS23: la forma sale ya traducida con FormaTableroB3; el traje de las
    // absorciones de Bu (c47/48/50/51) sale con TrajeAbsorcionB2 (indice de traje de B3); el resto sigue siendo el
    // indice crudo de B2 de la orden 52.
    const int tj_abs = TrajeAbsorcionB2(j.c), tr_abs = TrajeAbsorcionB2(r.c);
    out[8] = j.forma_b2;    // orden 52: +0x19 (byte)
    const int tj_maj = TrajeMajinB2(g_d.fase + 1, j.c, j.modo), tr_maj = TrajeMajinB2(g_d.fase + 1, r.c, r.modo);
    out[9] = tj_abs >= 0 ? tj_abs : tj_maj >= 0 ? tj_maj : j.traje_b2;    // orden 52: +0x1A (word; absorciones -> traje de B3)
    out[10] = r.forma_b2;
    out[11] = tr_abs >= 0 ? tr_abs : tr_maj >= 0 ? tr_maj : r.traje_b2;
    // dsSAIBAMAN: el Saibaman del tablero entra con el traje de su modo de sprites (0 nativo; 1-4 recolores).
    if (r.c == kSaibaman) {
      const int traje_sb = TrajeSaibamanB2(r.modo);
      out[11] = traje_sb > 0 ? traje_sb : 0;
      REXLOG_INFO("dbz3 tablero b2: Saibaman: modo {} -> traje B3 {}{}", r.modo, out[11],
                  traje_sb < 0 ? " (variante no montada: nativo)" : "");
    }
    if (tj_maj >= 0 || tr_maj >= 0) REXLOG_INFO("dbz3 tablero b2: M de Majin: {} traje B3 {}, {} traje B3 {}", Nombre(j), tj_maj, Nombre(r), tr_maj);
    if (tj_abs >= 0 || tr_abs >= 0)
      REXLOG_INFO("dbz3 tablero b2: absorcion de Bu: {} traje B3 {}, {} traje B3 {} (forma 0, id 35)", Nombre(j), tj_abs,
                  Nombre(r), tr_abs);
    if ((j.c == 50 || j.c == 51 || r.c == 50 || r.c == 51) && tj_abs < 0 && tr_abs < 0)
      REXLOG_WARN("dbz3 tablero b2: Bu con Cell/Freezer (c50/c51) sin traje en B3: id 35 forma 0 (Bu de siempre)");
    if (hay_tabla) AplicarIdentidadTabla(tabla, out);
    if (g_precombate_fusion && j.c == kGoku) {
      // 0x27ECF0: la ficha y el resultado siguen siendo de Goku; solo se sustituye el atacante del combate.
      out[0] = B2aB3(0x26);
      out[8] = out[9] = 2;
      REXLOG_INFO("dbz3 tablero b2: Vegetto (B2 0x26 forma/traje 2 capsula 0xFD) -> id {}", out[0]);
    }
    g_combate_fallos = 0;   // R1: contacto nuevo, cuenta de rechazos a cero
    g_combate_forzado = false;
    g_luchando = true;
    REXLOG_INFO("dbz3 tablero b2: combate: {} (id {}) contra {} (id {}), turno {}, condicion {}", Nombre(j), out[0],
                Nombre(r), out[1], g_turno, out[5]);
    // forma con la que entra cada uno (la del tablero; el consumidor la pide con FormaTableroB3, pasarela_misiones.cpp:662)
    REXLOG_INFO("dbz3 tablero b2: combate: formas de B3 {}={} {}={} (B2 {}/{})", Nombre(j),
                FormaTableroB3Impl(out[0], out[8]), Nombre(r), FormaTableroB3Impl(out[1], out[10]), j.c, r.c);
    return 2;
  }
  if (g_pend_j >= 0 || g_llegada_aliada.pieza >= 0 || g_vuelta_pend >= 0) return 0;
  if (g_menu > 0) return 0;   // el menu ya se atendio arriba (MenuTablero)
  // botones de B2 (ELF, control del tablero): cruz mueve, cuadrado busca, circulo (B) pasa, triangulo o Start (Y) abren el
  // menu, L1 esconde o saca el marcador de abajo. RB cambia de ficha (propio).
  if (Eligiendo(t)) AyudaMarquesina(dl, a, t, pressed);
  // EU 0x237990 FUN_00237990: el contador +0x30 cuenta 0..0x18 sin mandos (FUN_00276FF0 sigue a la pieza) y en 0x19 saca el cursor; los
  // mandos se leen desde el cuadro 27 (0x1A en adelante): 26 cuadros de 60 Hz (antes 0,6 s a ojo). Botones del original (mascara
  // de PS2: 0x4000 cruz = elegir, 0x0008 Start = menu, 0x0400 L1 = marcador/radar, 0x0800 R1 = "Set up Skills" (FUN_0028EBC0),
  // 0x0200 R2 = "Display Status" (FUN_00237790)). El port usa mascaras propias (kLB/kRB...), no las de PS2; R1 y R2 aun sin
  // portar [H: panel de habilidades 0x2976E0 / 0x296DA0 / 0x28BEF0-0x28E910].
  // EU 0x26FDC0 FUN_0026fdc0 (estado del rombo: 2 = entrada acabada, 0 = oculto)
  // EU 0x237F70 FUN_00237f70 caso 3: espera a que el rombo (FUN_0026FDC0 == 2) acabe su entrada (anim 38) y solo entonces cede a 0x237990
  // (los 26 cuadros de arriba): sin mandos durante duracion(38) + 26 cuadros (antes solo 26)
  if (t - g_turno_t < ((g_d.hud_ama.size() > 38 ? std::max(1.0f, g_d.hud_ama[38].dur) : 10.0f) + 26.0f) / 60.0f) return 0;   // asi no se encadenan turnos con B
  // B2-03: ya se dibujo la banda de ESTE cuadro y se aceptan mandos.
  // Un dialogo, un contacto, el menu o la seleccion de destino no acreditan el paso 1.
  if (VolcadoFicha() && g_vq_hud_listo == ImGui::GetFrameCount() && g_dest <= 0 && !g_vista &&
      !g_fase_rival && !IrisActivo(t) && !HilosOcupados() && !EscenaAbierta() && g_mensajes.empty() &&
      g_sel >= 0 && g_sel < int(g_f.size()) && g_f[size_t(g_sel)].jugador && Activa(g_f[size_t(g_sel)])) {
    if (PruebaSeleccionIV() && (g_toma_iv.ficha != ImGui::GetFrameCount() ||
        g_toma_iv.banda != ImGui::GetFrameCount() || g_toma_iv.indice != g_sel)) return 0;
    VolcarHud(LienzoDe(a), t, true);
    if (PruebaSeleccionIV()) return 0;
  }
  if (std::getenv("DBZ3_TEST_B2_ORDENES") && !IrisActivo(t)) {
    static int ultimo_cuadro = -2;
    const int cuadro = ImGui::GetFrameCount();
    if (cuadro > ultimo_cuadro + 1)
      REXLOG_INFO("dbz3 tablero b2: prueba: mandos del tablero listos (turno {})", g_turno);
    ultimo_cuadro = cuadro;
  }
  if (pressed & (kY | kStart)) {
    g_menu = 1;
    g_menu_sel = 0;
    g_menu_t = t;
    REXLOG_INFO("dbz3 tablero b2: menu abierto");
    return 0;
  }
  Ficha& f = g_f[size_t(g_sel)];
  if (g_d.fase == 7 && std::getenv("DBZ3_TEST_B2_BUSCAR")) {
    static bool posicionado = false;
    if (!posicionado) {
      posicionado = true;
      f.casilla = f.desde = 11;   // T8 #11 y #12 enterrados de VIII, ambos con datos reales
      f.movs = 4;
      RecalcularSlots();
      REXLOG_INFO("dbz3 tablero b2: prueba búsqueda lista en casilla 11");
    }
  }
  // EU 0x2700E0 FUN_002700e0 (L1: si la banda esta puesta (estado 2) la esconde con FUN_0026FF10, si no la saca con FUN_0026FFF0)
  // EU 0x26FF10 FUN_0026ff10 (esconder: el radar (iGpffff8cd4) pasa al estado 4 con la anim 0x12 (18, salida) y la barra (iGpffff8cd8) al 3 con la anim 2)
  // EU 0x26FFF0 FUN_0026fff0 (sacar: el radar al estado 2 con la anim 0x10 (16, entrada, solo si ya tiene el Radar) y la barra al 1 con la anim 0)
  if (pressed & kLB) {
    SonidoEventoB2("marcador", 3);   // FUN_00236EA0 (b2.c:189786-189789)
    // FUN_002700E0 consulta la BARRA: al entrar (estado 1) vuelve a pedir mostrar, sin reiniciar.
    // El bit de obtencion solo condiciona la tarea del radar, no el mostrar/ocultar de la barra.
    const float entrada = REXCVAR_GET(dbz3_b2_fx_nativo) && !g_d.hud_ama.empty()
                              ? std::max(1.0f, g_d.hud_ama[0].dur) : 20.0f;
    if (g_hud_oculto || (t - g_hud_t) * 60.0f / Lento() >= entrada) {
      g_hud_oculto = !g_hud_oculto;
      g_hud_t = g_radar_t = t;
      GuardarProgreso("tablero_b2_marcador", g_hud_oculto ? 0 : 1);
    }
  }
  if (g_vista) {   // vista de estado: mientras dura no se elige nada
    // EU 0x237730 FUN_00237730 (salida de la vista: 0x200 de PS2 = RT en el port; devuelve el mando al tablero)
    if (pressed & kRT) {
      g_vista = false;
      if (std::getenv("DBZ3_TEST_B2_HUD")) REXLOG_INFO("dbz3 tablero b2: prueba HUD: Display Status cerrado");
      SonidoCanal(0, 0x16);   // FUN_00237730 -> FUN_00147260(0,0,0x16,0): salida de Display Status
    }
    return 0;
  }
  // EU 0x237790 FUN_00237790 (entrada en la vista de estado: R2 0x0200 de PS2 = RT; los mandos mueven la camara)
  if (pressed & kRT) {   // R2 "Display Status" (EU 0x237990: 0x0200)
    g_vista = true;
    if (std::getenv("DBZ3_TEST_B2_HUD")) REXLOG_INFO("dbz3 tablero b2: prueba HUD: Display Status abierto");
    SonidoCanal(0, 0x15);   // FUN_00237790 -> FUN_00147260(0,0,0x15,0): entrada a Display Status
    return 0;
  }
  // R1 "Set up Skills" ( EU 0x237990: 0x0800 -> FUN_0028EBC0 + FUN_0028E910 + FUN_0028E830, tarea 0x236D60): el panel de B2 reparte 7
  // puntos (7 - (byte +8 & 7) de cada capsula, tabla #SKA 0x6942A8; FUN_0028E4B0) entre hasta 7 capsulas por personaje. En el port
  // los combates son de B3 y las capsulas, las de B3, asi que el panel que tiene efecto es el Edit Skills NATIVO de B3 (el mismo que
  // abre la nave): se reutiliza en vez de duplicar la lista de capsulas de B2 [H: la disposicion del panel de B2 no se copia].
  // (ADICION PROPIA retirada por decision del coordinador: RB era "siguiente pieza"; el codigo queda debajo por si el usuario lo quiere.)
  // if (pressed & kRB) SiguienteSel();
  if (pressed & kRB) {
    r1_pedido = true;
    REXLOG_INFO("dbz3 tablero b2: R1 Set up Skills: Edit Skills nativo pedido (destino {})", g_dest);
    return 3;
  }
  // Una sola prediccion por turno. Usar la primera casilla que
  // ofreceria el selector, sin tocar la ficha ni lanzar su guion.
  // El contacto real volvera a comprobar T4 y todas sus banderas.
  if (g_b2_pal && REXCVAR_GET(dbz3_b2_panel_prefijo) && !REXCVAR_GET(dbz3_b2_panel_amo) &&
      Eligiendo(t)) {
    static float turno = -100.f;
    static int previsto = -1;
    if (turno != g_turno_t && g_dest <= 0 && f.movs > 0 && Activa(f) &&
        f.casilla > 0 && size_t(f.casilla) < g_d.casillas.size()) {
      turno = g_turno_t;
      previsto = -1;
      for (int v : g_d.casillas[size_t(f.casilla)].vec) {
        if (v <= 0 || CasillaLlena(f, v)) continue;
        const int rival = FichaEnHueco0(v, true);
        if (rival < 0) break;
        const int fila = IndiceContacto(f, g_f[size_t(rival)]);
        if (fila < 0) break;
        const int guion = g_d.t4[size_t(fila)][3];
        if (static_cast<size_t>(guion) >= g_d.guiones.size()) break;
        const auto& g = g_d.guiones[size_t(guion)];
        if (!g.empty() && g[0][1] == 5 && !dbz3::opcional::Desactivado("b2.efectos_spx")) previsto = 612 + g[0][2];
        break;
      }
    }
    if (previsto >= 0 && SpxAvanzar(previsto, 5, true)) previsto = -1;
  }
  // A2: el original tiene DOS pasos (FUN_002798A0 y FUN_002793E0, medido en PCSX2): "Select a Play Character" (las flechas pasan a
  // la ficha del jugador mas cercana en esa direccion; X la elige) y "Select the Map Point Where You are Going" (el destino arranca
  // en la primera vecina de la casilla, las flechas cambian a otra vecina, X mueve, Circulo/Triangulo vuelve al paso 1).
  // g_dest > 0 = paso 2.
  const bool paso2 = g_dest > 0;
  // EU 0x236EA0 FUN_00236ea0 (la maquina de los dos pasos; el codigo que la ejecuta empieza aqui)
  // EU 0x2798A0 FUN_002798a0 / EU 0x2793E0 FUN_002793e0: elegir ficha o casilla por la direccion pulsada (mas cercana en
  // el eje; sin ninguna, la mas lejana) y no ofrecer casillas llenas
  if (pressed & (kUp | kDown | kLeft | kRight)) {
    const int h = (pressed & kRight) ? 1 : (pressed & kLeft) ? -1 : 0;
    const int v = (pressed & kDown) ? 1 : (pressed & kUp) ? -1 : 0;
    // A2b: la regla exacta de FUN_002798A0 / FUN_002793E0 (b2.c:223522, 223682): el candidato mas cercano EN EL EJE pulsado
    // (dx2 / dy2, o (dx2+dy2)/2 en diagonal); sin ninguno en esa direccion, el mas lejano en ese eje (vuelta). En el paso 2 las
    // distancias se miden desde el destino ACTUAL (no desde la ficha) y los candidatos son las vecinas menos el destino actual.
    // El filtro de "+0xC == 1" del original no cambia nada: FUN_002791A0 deja +0xC a 0 al cargar y no hay ninguna escritura a
    // 1 en b2.c (R7/b2/re_ia.md §3 y §9; la unica comprobacion, FUN_00276B80, nunca descarta).
    auto elegir = [&](int actual, const std::vector<int>& cand, auto pos, bool dest) {
      const ImVec2 p0 = pos(actual);
      float mejor = 1e7f, lejos = 0;
      int ib = actual, il = actual;
      for (int id : cand) {
        const ImVec2 p = pos(id);
        const float dx = p.x - p0.x, dy = p.y - p0.y;
        const bool hm = (h > 0 && dx > 0) || (h < 0 && (dest ? dx <= 0 : dx < 0));
        const bool vm = (v > 0 && dy > 0) || (v < 0 && (dest ? dy <= 0 : dy < 0));
        const bool vs = (v > 0 && dy > 0) || (v < 0 && dy < 0);
        float s = -1;
        if (hm) s = (dest ? vm : vs) ? (dx * dx + dy * dy) / 2 : dx * dx;
        else if (vs) s = dy * dy;
        if (s >= 0 && (dest ? s < mejor : s <= mejor)) {
          mejor = s;
          ib = id;
        }
        const float lj = v == 0 ? dx * dx : h == 0 ? dy * dy : dx * dx + dy * dy;
        if (lj > lejos) {
          lejos = lj;
          il = id;
        }
      }
      return ib == actual ? il : ib;
    };
    if (!paso2) {   // otra ficha del jugador
      std::vector<int> cand;
      for (size_t i = 0; i < g_f.size(); ++i)
        if (int(i) != g_sel && Activa(g_f[i]) && g_f[i].jugador && g_f[i].casilla > 0) cand.push_back(int(i));
      const int nueva = elegir(g_sel, cand, [&](int i) {
        const Casilla& c = g_d.casillas[size_t(g_f[size_t(i)].casilla)];
        return ImVec2(c.x, c.y);
      }, false);
      if (nueva != g_sel) {
        g_sel = nueva;
        SonidoEventoB2("cursor", 0);   // FUN_002798A0 (b2.c:223825-223827)
      }
    } else {
      std::vector<int> cand;
      for (int vv : g_d.casillas[size_t(f.casilla)].vec)
        if (vv > 0 && vv != g_dest && !CasillaLlena(f, vv)) cand.push_back(vv);
      const int nuevo = elegir(g_dest, cand, [&](int i) { return ImVec2(g_d.casillas[size_t(i)].x, g_d.casillas[size_t(i)].y); }, true);
      if (nuevo != g_dest) {
        g_dest = nuevo;
        SonidoEventoB2("cursor", 0);
      }
    }
  }
  // PUL-B2 (dbz3_b2_fx_nativo): sonidos del tablero libre. FUN_00237990 (paso 1): X con la pieza en juego y con movimiento
  // (FUN_0027a1c0 != 0) = 3, si no 6, canal 0. FUN_00236ea0 (paso 2): volver al paso 1 (Triangulo en PS2; en el port B) = 2
  // por el canal 3. Sin el ajuste, como antes.
  const bool son_tab = REXCVAR_GET(dbz3_b2_audio_fiel) && !auto_on;
  if (son_tab && (pressed & kA) && !paso2) {
    SonidoCanal(0, Activa(f) && f.movs > 0 ? 3 : 6);
    PulB2Log(10, "sonidos del tablero libre: elegir pieza 3 / no puede 6 (FUN_00237990), volver al paso 1 = 2 canal 3 (FUN_00236ea0)");
  }
  if (son_tab && (pressed & kB) && paso2 && !(pressed & kA)) SonidoCanal3(2);
  if ((pressed & kA) && paso2 && f.movs > 0) Mover(g_sel, g_dest);
  else if ((pressed & kA) && !paso2 && f.movs > 0) {   // paso 1 -> 2: el destino empieza en la primera vecina
    // EU 0x236EA0 FUN_00236ea0: con un rival en la casilla de la pieza elegida (FUN_00278320 != 0) no hay destino;
    // confirmar ataca a ese ocupante por FUN_00236420 estado 0 (T4 + combate). Lo mismo que el piloto automatico.
    if (AtacarOcupante(g_sel)) return 0;
    for (int v : g_d.casillas[size_t(f.casilla)].vec)
      if (v > 0 && !CasillaLlena(f, v)) {   // FUN_00278970: sin casillas llenas (dos fichas del mismo bando)
        g_dest = v;
        break;
      }
    if (g_dest > 0) SonidoEventoB2("cursor", 0);
  } else if ((pressed & kX) && f.movs > 0) Buscar(g_sel);
  else if (pressed & kB) {
    if (paso2) {
      g_dest = -1;
    } else {
      f.movs = 0;
      FinDeAccion();
    }
  }
  return 0;
}

// ---- Mods opcionales de audio del tablero (encargo 13) ----
// M4 (mod opcional b2.musica_combate): la pista del combate de una casilla. La lista de 24 posiciones (20 pistas
// validas; -1 = sin musica) es la del ELF (tabla PTR_DAT_003749A4 -> VA 0x3888A0, valores 68..87, 0 al final;
// b2.c:137069-137071) y el indice es el byte T1+0x1F de la casilla: 17, 1, 4, 6, 20, 21, 7, 15, 22 en las fases
// I-IX (medido en los 9 #YDW, 2026-10-18). Si el opcional.toml no trae la lista, vale la de aqui (verificada).
int PistaCombateB2(int indice) {
  if (!dbz3::opcional::Activo("b2.musica_combate") || indice < 0) return -1;
  static const int kLista[24] = {68, 69, 70, 71, 72, 73, 74, 75, 76, -1, -1, -1, 83, 84, 85, 86, 87, 77, 78, 79, 80,
                                 81, 82, 0};
  std::vector<int> lista = dbz3::opcional::Lista("b2.musica_combate", "lista");
  if (lista.size() < 24) lista.assign(kLista, kLista + 24);
  return indice < int(lista.size()) ? lista[size_t(indice)] : -1;
}
// M5, optativo y apagado de serie: 13/15/17 son entradas reales de 0x377E90 (1155/1160/1156), pero
// pertenecen a las tareas BGM de 0x23F4B0/0x2422A0/0x25DB40, no al reparto pausa/aliados/deseos de este mod.
// En particular el menu DWU de pausa (0x2A35F0) conserva la pista del tablero, no arranca 13.
// -1 = sin menu (la pista de la fase de siempre).
int PistaMenuB2() {
  if (!dbz3::opcional::Activo("b2.musica_menus")) return -1;
  std::vector<int> idx = dbz3::opcional::Lista("b2.musica_menus", "indices_menu");
  if (idx.size() < 3) idx = {13, 15, 17};
  if (g_menu > 0) return idx[0];
  if (g_estado == kJuego && g_elegir > 0 && !EscenaAbierta() && g_mensajes.empty()) return idx[1];
  if (g_estado == kDeseo) return idx[2];
  return -1;
}

// La musica del Mundo Dragon: la pista de cada fase de la tabla de B2 (ELF .data 0x377E90, u32 0x20000 | entrada de
// ADX_US.AFS: los indices 0-9 -> 265..274, que el tablero pide por fase; R6 2026-10-17). Se corta al ir a un combate o al
// salir y vuelve al regresar al tablero. R7: el indice lo pone la orden 71 (g_musica), no la fase (ver PistaB2).
// ---- S1-F01.2: iris de la Bola de Dragon al volver de un combate (y al empezar la fase) ----
// B2 abre el tablero con FUN_0024A080(0xB, ...) (b2.c: vuelta del combate 0x2382A0 y entrada de la fase): tipo 0xB = al
// azar 1..8 (rand & 7) + 1, dibujado por FUN_00248990 (tabla 0x377EE0) con p de 1 a 0 a 0,01 por cuadro (100 cuadros,
// FUN_00249CB0). En el lienzo de 640x448, centro (320, 224), y por 0,94:
//  - la Bola: abanico de radio 551 (1 - p); centro naranja (1, 0,5, 0) con alfa p; borde (k, k/2, k/10) (tope 1) con
//    k = (cos(2 pi i / 64) * 0,5 + 0,5) * 1,5 + 0,75 (claro arriba a la izquierda) y alfa min(1, 2p);
//  - tipos 1-7: tantas estrellas de 5 puntas (radios R y R * 0,381966, primera punta a 260 grados) de color (1, 0,5, 0) y
//    alfa min(1, 2p); R y los centros de la tabla del ELF (PTR 0x377F2C: {R, x0, y0, ...}) * 1,5 * (1 - p), girando
//    -0,5 grados por cuadro; tipo 8: la "Z" (tira de 16 puntos de la misma tabla), sin girar;
//  - el brillo: abanico blanco de radio 60 (1 - p), centro alfa min(1, 2p) y borde p / 2, desplazado
//    ((1 - p) + (1 - p)^2) * 100 arriba a la izquierda;
//  - fuera de la Bola, negro (el cuadro de toda la pantalla con z = 3 detras de las figuras).
// Las tablas se leen del ELF del jugador buscando la de 2 estrellas {75, -75, -75, 75, 75}; sin ellas, la Bola sin estrellas.
struct IrisTablas {
  bool ok = false;
  std::vector<float> t[9];   // t[n] = {R, x0, y0, ...}; t[8] = 16 puntos (la Z)
};
const IrisTablas& TablasIris() {
  static const IrisTablas it = [] {
    IrisTablas r;
    const std::vector<uint8_t>& e = dbz3::pasarela::nave::ElfB2();
    if (e.size() < 0x100 || std::memcmp(e.data(), "\x7F" "ELF", 4) != 0) return r;
    auto u32 = [&](size_t o) -> uint32_t { return o + 4 <= e.size() ? uint32_t(e[o]) | uint32_t(e[o + 1]) << 8 | uint32_t(e[o + 2]) << 16 | uint32_t(e[o + 3]) << 24 : 0; };
    const uint32_t phoff = u32(0x1C);
    const int phn = e[0x2C] | e[0x2D] << 8;
    auto va2off = [&](uint32_t va) -> size_t {   // direccion virtual -> posicion en el fichero (PT_LOAD)
      for (int i = 0; i < phn; ++i) {
        const size_t h = phoff + 32 * size_t(i);
        const uint32_t off = u32(h + 4), v = u32(h + 8), fs = u32(h + 16);
        if (u32(h) == 1 && va >= v && va < v + fs) return off + (va - v);
      }
      return SIZE_MAX;
    };
    auto off2va = [&](size_t o) -> uint32_t {
      for (int i = 0; i < phn; ++i) {
        const size_t h = phoff + 32 * size_t(i);
        const uint32_t off = u32(h + 4), v = u32(h + 8), fs = u32(h + 16);
        if (u32(h) == 1 && o >= off && o < size_t(off) + fs) return uint32_t(v + (o - off));
      }
      return 0;
    };
    auto f = [&](size_t o) { const uint32_t u = u32(o); float x; std::memcpy(&x, &u, 4); return x; };
    const float firma[5] = {75, -75, -75, 75, 75};
    const auto* fb = reinterpret_cast<const uint8_t*>(firma);
    const auto it2 = std::search(e.begin(), e.end(), fb, fb + sizeof(firma));
    if (it2 == e.end()) return r;
    const uint32_t va2 = off2va(size_t(it2 - e.begin()));
    for (size_t o = 0; va2 && o + 4 <= e.size(); o += 4) {   // la tabla de punteros: [2] apunta a la de 2 estrellas
      if (u32(o) != va2 || o < 8) continue;
      bool bien = true;
      for (int n = 1; n <= 8 && bien; ++n) {
        const size_t q = va2off(u32(o + 4 * size_t(n - 2)));
        const int cuantos = n == 8 ? 32 : 1 + 2 * n;
        if (q == SIZE_MAX || q + 4 * size_t(cuantos) > e.size()) { bien = false; break; }
        r.t[n].clear();
        for (int k = 0; k < cuantos; ++k) r.t[n].push_back(f(q + 4 * size_t(k)));
      }
      if (bien && r.t[1][0] > 0 && r.t[1][0] < 1000) { r.ok = true; break; }
    }
    REXLOG_INFO("dbz3 tablero b2: iris: tablas de estrellas del ELF {}", r.ok ? "leidas" : "no encontradas (Bola sin estrellas)");
    return r;
  }();
  return it;
}
float g_iris_t0 = -1, g_iris_ang = 0, g_iris_ult = -1;
int g_iris_tipo = 1;
bool IrisActivo(float t) {
  return g_iris_pend || (g_iris_t0 >= 0 && (g_iris_cierra || (t - g_iris_t0) * 60.0f / Lento() < 100.0f));
}
void IrisTipo() {
  static std::mt19937 rng{std::random_device{}()};
  g_iris_tipo = int(rng() & 7) + 1;
  if (const char* v = std::getenv("DBZ3_TEST_B2_IRIS")) g_iris_tipo = std::clamp(std::atoi(v), 1, 8);   // PRUEBA
}
// S1-F01.1: empieza el cierre (orden 41); IrisCerrado dice cuando ha llegado al negro (100 cuadros).
void IrisCerrar(float t) {
  if (g_iris_cierra && g_iris_t0 >= 0) return;
  g_iris_pend = false;
  g_iris_cierra = true;
  g_iris_t0 = t;
  g_iris_ult = -1;
  IrisTipo();
  REXLOG_INFO("dbz3 tablero b2: iris de la Bola que cierra (tipo {})", g_iris_tipo);
}
bool IrisCerrado(float t) { return g_iris_cierra && g_iris_t0 >= 0 && (t - g_iris_t0) * 60.0f / Lento() >= 100.0f; }
void DibIris(ImDrawList* dl, const S::Area& a, float t) {
  if (g_iris_pend.exchange(false)) {
    g_iris_t0 = t;
    g_iris_ult = -1;
    g_iris_cierra = false;
    IrisTipo();
    REXLOG_INFO("dbz3 tablero b2: iris de la Bola (tipo {})", g_iris_tipo);
  }
  if (g_iris_t0 < 0) return;
  const float cuadros = (t - g_iris_t0) * 60.0f / Lento();
  const float p = g_iris_cierra ? std::min(1.0f, cuadros * 0.01f) : 1.0f - cuadros * 0.01f;
  if (p <= 0 && !g_iris_cierra) {
    g_iris_t0 = -1;
    return;
  }
  if (g_iris_ult >= 0) g_iris_ang -= 0.008726644f * std::max(0.0f, (t - g_iris_ult) * 60.0f / Lento());
  g_iris_ult = t;
  const ImVec2 W = ImGui::GetIO().DisplaySize;
  const float ls = std::min(1200.0f / 640.0f, 900.0f / 448.0f) * a.s;
  const ImVec2 lo(a.p0.x + (1200.0f * a.s - 640.0f * ls) * 0.5f, a.p0.y + (900.0f * a.s - 448.0f * ls) * 0.5f);
  auto P = [&](float x, float y) { return ImVec2(lo.x + x * ls, lo.y + y * ls); };
  auto col = [](float r, float g, float b, float al) {
    return IM_COL32(int(255 * std::clamp(r, 0.0f, 1.0f)), int(255 * std::clamp(g, 0.0f, 1.0f)), int(255 * std::clamp(b, 0.0f, 1.0f)),
                    int(255 * std::clamp(al, 0.0f, 1.0f)));
  };
  const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
  auto tri = [&](ImVec2 p0, ImU32 c0, ImVec2 p1, ImU32 c1, ImVec2 p2, ImU32 c2) {
    dl->PrimReserve(3, 3);
    dl->PrimVtx(p0, uv, c0);
    dl->PrimVtx(p1, uv, c1);
    dl->PrimVtx(p2, uv, c2);
  };
  const float q = 1.0f - p, a2 = std::min(1.0f, 2.0f * p), cx = 320, cy = 224;
  // El radio de 4:3 no llega a las esquinas de 21:9 al acabar la apertura.
  const float radio = REXCVAR_GET(dbz3_tablero_hd) && ls > 0
      ? std::max(551.f, std::hypot(W.x * .5f / ls, 224.f / .94f) + 2.f) : 551.f;
  const float R = q * radio;
  constexpr float kPi = 3.141592f;
  // la Bola
  if (p < 1.0f) {
    const ImU32 centro = col(1, 0.5f, 0, p);
    ImVec2 ant;
    ImU32 cant = 0;
    for (int i = 0; i <= 64; ++i) {
      const float an = float(i) * kPi * 2.0f / 64.0f + 3.92699f;
      const float k = (std::cos(float(i) * kPi * 2.0f / 64.0f) * 0.5f + 0.5f) * 1.5f + 0.75f;
      const ImVec2 v = P(cx + std::cos(an) * R, cy + std::sin(an) * R * 0.94f);
      const ImU32 c = col(k, k * 0.5f, k * 0.1f, a2);
      if (i > 0) tri(P(cx, cy), centro, ant, cant, v, c);
      ant = v;
      cant = c;
    }
    // las estrellas (1-7) o la Z (8)
    const IrisTablas& tb = TablasIris();
    const ImU32 naranja = col(1, 0.5f, 0, a2);
    if (tb.ok && g_iris_tipo == 8) {
      const std::vector<float>& z = tb.t[8];
      std::array<ImVec2, 16> pz;
      for (int i = 0; i < 16; ++i) pz[size_t(i)] = P(cx + z[size_t(2 * i)] * 1.5f * q, cy + z[size_t(2 * i + 1)] * 1.5f * q * 0.94f);
      for (int i = 0; i + 2 < 16; ++i) tri(pz[size_t(i)], naranja, pz[size_t(i + 1)], naranja, pz[size_t(i + 2)], naranja);
    } else if (tb.ok) {
      const std::vector<float>& s = tb.t[g_iris_tipo];
      const float re = s[0] * 1.5f * q, ca = std::cos(g_iris_ang), sa = std::sin(g_iris_ang);
      for (int n = 0; n < g_iris_tipo; ++n) {
        const float X = s[size_t(1 + 2 * n)] * 1.5f, Y = s[size_t(2 + 2 * n)] * 1.5f;
        const float ex = cx + (X * ca - Y * sa) * q, ey = cy + (Y * ca + X * sa) * q * 0.94f;
        ImVec2 ant2;
        for (int i = 0; i <= 10; ++i) {
          const float an = float(i) * kPi * 2.0f / 10.0f + 4.537855f, rr = (i & 1) ? re * 0.381966f : re;
          const ImVec2 v = P(ex + std::cos(an) * rr, ey + std::sin(an) * rr * 0.94f);
          if (i > 0) tri(P(ex, ey), naranja, ant2, naranja, v, naranja);
          ant2 = v;
        }
      }
    }
    // el brillo
    const float d = (q + q * q) * 100.0f, rb = q * 60.0f, bx = cx - d, by = cy - d * 0.94f;
    const ImU32 bc = col(1, 1, 1, a2), bb = col(1, 1, 1, p * 0.5f);
    for (int i = 0; i < 32; ++i) {
      const float a0 = float(i) * kPi * 2.0f / 32.0f + 3.92699f, a1 = float(i + 1) * kPi * 2.0f / 32.0f + 3.92699f;
      tri(P(bx, by), bc, P(bx + std::cos(a0) * rb, by + std::sin(a0) * rb * 0.94f), bb,
          P(bx + std::cos(a1) * rb, by + std::sin(a1) * rb * 0.94f), bb);
    }
  }
  // negro fuera de la Bola: 64 cuadrilateros del borde a lo lejos (toda la pantalla si aun no ha crecido)
  const ImU32 negro = IM_COL32(0, 0, 0, 255);
  if (R < 1.0f) {
    dl->AddRectFilled(ImVec2(0, 0), W, negro);
    return;
  }
  const float lejos = 4000.0f;
  for (int i = 0; i < 64; ++i) {
    const float a0 = float(i) * kPi * 2.0f / 64.0f, a1 = float(i + 1) * kPi * 2.0f / 64.0f;
    const ImVec2 c0 = P(cx + std::cos(a0) * R, cy + std::sin(a0) * R * 0.94f), c1 = P(cx + std::cos(a1) * R, cy + std::sin(a1) * R * 0.94f);
    const ImVec2 f0 = P(cx + std::cos(a0) * lejos, cy + std::sin(a0) * lejos), f1 = P(cx + std::cos(a1) * lejos, cy + std::sin(a1) * lejos);
    tri(c0, negro, f0, negro, f1, negro);   // sin suavizado: AddQuadFilled dejaba rayas entre los trozos
    tri(c0, negro, f1, negro, c1, negro);
  }
}

// CM 24/10 ("se solapa una musica con la otra"): el menu principal de B3 sigue sonando por debajo del tablero (medido: la
// mezcla del juego mantiene ~0,3 de pico en todo el tablero) y se mezcla con la ADX de B2. Mientras el tablero esta en
// pantalla se calla la mezcla del juego (audio_gain 0, como video_sfd.cpp); la musica y los efectos del tablero salen por
// winmm y no se ven afectados. Al salir o ir a un combate se devuelve el volumen general.
static bool g_mezcla_callada = false;
static void MezclaB3(bool callada) {
  bool& puesta = g_mezcla_callada;
  if (callada == puesta) return;
  puesta = callada;
  rex::cvar::SetFlagByName("audio_gain", std::to_string(callada ? 0.0 : std::clamp(dbz3::settings::MasterVolume(), 0.0, 1.0)));
  REXLOG_INFO("dbz3 tablero b2: mezcla de B3 {} (audio_gain)", callada ? "callada" : "devuelta");
}

// Botones mantenidos (mascara de la entrada del hub, con RT = 0x0400): el hub la llama cada cuadro antes de Dibujar.
void Mantenidos(uint16_t mantenidos) {
  g_mantenidos = mantenidos;
  g_mantenidos_ok = true;
}

int Dibujar(ImDrawList* dl, const S::Area& base, float t, uint16_t pressed, bool auto_on, int out[14]) {
  const S::Area a = REXCVAR_GET(dbz3_tablero_hd) ? AreaTableroHD(base, ImGui::GetIO().DisplaySize) : base;
  // R23 B2-07: el tablero del original no corre mientras hay combate (ni con la ventana parada). Antes el hueco llegaba
  // entero y dsFLUIDEZ_3 lo recuperaba a 0,25 s por cuadro: tras cada combate el tablero corria ~38 s en 2,5 s (el
  // piloto volvia a chocar antes de que se viera la nube). Un hueco de mas de 1 s se descuenta del reloj del tablero.
  {
    static float previo = -1.0f, desfase = 0.0f;
    if (previo >= 0.0f && t - previo > 1.0f) desfase += t - previo - 1.0f / 60.0f;
    previo = t;
    t -= desfase;
  }
  static int sonando = -1;
  static bool usando_fundido = false;
  static float audio_anterior = -1;
  // R20 dsFLUIDEZ_1 (RENDIMIENTO §3.5 "Mutex"): el candado g_escena_mu cubre SOLO el estado y el dibujo del tablero.
  // La musica (decodificar el ADX y arrancar/pasar winmm) queda FUERA: un Resultado() que llegue de otro hilo no tiene
  // que esperar a que suene la pista del fotograma. La decision se toma dentro, con el estado ya bloqueado, y se guarda
  // en locales (nada de leer g_f/g_d/g_iso_b2 despues de soltar el candado).
  int r = 0, pista = -1, pista_casilla = -1, pista_menu = -2, fase_musica = -1;
  bool callar = false, callar_efectos = false, fundido_pal = false, corte = false;
  std::string iso_musica;
  {
    std::lock_guard<std::mutex> lk(g_escena_mu);
    VaciarPapelera();   // R20 dsFLUIDEZ_1 (RENDIMIENTO §3.4 R11): una vez por cuadro, tambien en la ruta TableroOriginal
    if (IrisActivo(t)) pressed = 0;   // S1-F01.2: mientras se abre el iris no se juega
    const int v_ini = dl->VtxBuffer.Size, c_ini = std::max(0, dl->CmdBuffer.Size - 1);
    g_v_ini = v_ini;
    bool iris_dibujado = false;
    r = DibujarTablero(dl, a, t, pressed, auto_on, out, iris_dibujado);
    if (dbz3::iwtrad::ActivoB2()) {
      if (auto* panel = PanelComicTraducido()) {
        panel->pendiente = r == 0 && g_esc.abierta && g_esc.comic && !dbz3::video::Activo();
        panel->area = a;
        panel->tiempo = t;
      }
    }
    if (r == 0 && !iris_dibujado) DibIris(dl, a, t);   // S1-F01.2
    // A2c: la pantalla de 640x448 del original sale en 4:3 (PS2 la estira): cada punto es 900/448 alto y 1200/640 ancho. El port dibuja
    // con escala uniforme; este estiramiento vertical (medido por correlacion de bordes original/port: sy 1,05-1,07) lo iguala y quita las
    // bandas de arriba y abajo.
    {
      const float cy = a.p0.y + 450.0f * a.s, k = (900.0f / 448.0f) / (1200.0f / 640.0f);
      for (int i = v_ini; i < dl->VtxBuffer.Size; ++i) dl->VtxBuffer[i].pos.y = cy + (dl->VtxBuffer[i].pos.y - cy) * k;
      // DT1: los recortes se estiran igual. Sin esto, a los rotulos (dos mitades recortadas) les faltaba el relleno de abajo.
      const ImVec4 fuera = dl->_CmdHeader.ClipRect;
      for (int i = c_ini; i < dl->CmdBuffer.Size; ++i) {
        ImVec4& c = dl->CmdBuffer[i].ClipRect;
        if (c.y > fuera.y) c.y = std::clamp(cy + (c.y - cy) * k, fuera.y, fuera.w);
        if (c.w < fuera.w) c.w = std::clamp(cy + (c.w - cy) * k, fuera.y, fuera.w);
      }
    }
    if (r == 0 && g_estado == kJuego && !EscenaAbierta()) SonidosPasosB2(audio_anterior, t);
    audio_anterior = r == 0 ? t : -1;
    const bool en_video = dbz3::video::Activo();   // M1: su video va encima y deja sin musica al port mientras dura
    if (en_video) g_mezcla_callada = false;   // el video calla y devuelve la mezcla por su cuenta: al acabar se vuelve a callar
    else MezclaB3(r == 0);
    corte = r != 0 || en_video;
    callar = corte || g_estado == kGanada || g_estado == kPerdida;
    callar_efectos = corte;
#if REX_PLATFORM_WIN32
    fundido_pal = g_b2_pal && REXCVAR_GET(dbz3_b2_audio_fundido);
#endif
    if (fundido_pal) iso_musica = g_iso_b2;
    if (callar) {
      iso_musica = g_iso_b2;   // capturar bajo el candado tambien para el fundido a silencio
      // M4 (mod opcional b2.musica_combate): al pedirse un combate de casilla (r == 2) suena su pista (T1+0x1F);
      // la de la fase vuelve sola al volver al tablero (sonando != pista de la fase).
      if (r == 2 && g_pend_r >= 0 && g_pend_r < int(g_f.size())) {
        const size_t casilla = size_t(g_f[size_t(g_pend_r)].casilla);
        const int p = casilla < g_d.casillas.size() ? PistaCombateB2(g_d.casillas[casilla].musica) : -1;
        if (p > 0 && !g_iso_b2.empty()) {
          pista = p;
          pista_casilla = int(casilla);
          iso_musica = g_iso_b2;
        }
      }
    } else if (const int menu = PistaMenuB2(); menu >= 0 || g_estado == kJuego || g_estado == kPrepara) {
      // M5 (mod opcional b2.musica_menus): con un menu abierto suena su indice (13/15/17); sin menu o sin mod, la
      // pista de la fase como siempre. El menu de los deseos (kDeseo) solo suena con el mod.
      // EU 0x246190 FUN_00246190 (pone la pista de 0x6992DB; aqui, OirMusicaPs2 del índice de PistaB2)
      const int p = PistaB2(menu >= 0 ? menu : (g_estado == kJuego ? g_musica : g_d.musica0));
      if (g_d.fase >= 0 && p > 0 && (fundido_pal || sonando != p) && !g_iso_b2.empty()) {
        pista = p;
        pista_menu = menu;
        fase_musica = g_d.fase;
        iso_musica = g_iso_b2;
      }
    }
  }
  // El combate corta inmediatamente (0x2460D0(-2)); solo los cambios de pista del tablero se difieren.
  if ((usando_fundido && (!fundido_pal || corte)) || (sonando > 0 && (corte || (!fundido_pal && callar)))) {
    CallarMusicaPs2();
    if (fundido_pal && r == 2 && std::getenv("DBZ3_TEST_B2_FUNDIDO"))
      REXLOG_INFO("dbz3 tablero b2: corte PAL inmediato para combate (ADX_US {})", sonando);
    sonando = -1;
  }
  // Un cierre calla la musica, pero no debe cancelar el ADX de la escena 11.
  if (callar_efectos) {
    CallarSonidosPs2();
    dbz3::iwsonido::Salida().Mezcla().PararSlot(kAdxCierreSlot);
  }
  usando_fundido = fundido_pal && !corte;
  const float vol = VolumenB2(true, 0.8f);
  if (pista > 0 && pista != sonando) {
    if (pista_casilla >= 0)
      REXLOG_INFO("dbz3 tablero b2: musica del combate de la casilla {}: ADX_US {} (volumen {:.2f}, mod b2.musica_combate)",
                  pista_casilla, pista, vol);
    else if (pista_menu >= 0)
      REXLOG_INFO("dbz3 tablero b2: musica del menu {} (indice de la tabla de B2): ADX_US {} (volumen {:.2f}, mod b2.musica_menus)",
                  pista_menu, pista, vol);
    else
      REXLOG_INFO("dbz3 tablero b2: musica de la fase {}: ADX_US {} (volumen {:.2f})", fase_musica + 1, pista, vol);
    if (!usando_fundido)
      OirMusicaPs2(iso_musica, "ADX_US.AFS", pista, std::getenv("DBZ3_TEST_MUSICA") ? 0.001f : vol);
    sonando = pista;
  }
  if (usando_fundido) {
    MusicaTableroPal(iso_musica, pista, vol, t);
    sonando = pista;
  }
  return r;
}

float CorteAyudaB2(const Imagen& im) { return CorteAyuda(im); }   // la Nave usa las mismas tiras
}  // namespace dbz3::pasarela::b2
